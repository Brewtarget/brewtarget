/*======================================================================================================================
 * utils/NamedEntityMerge.cpp is part of Brewtarget, and is copyright the following authors 2026-2027:
 *   • Matt Young <mfsy@yahoo.com>
 *
 * Brewtarget is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
 * version.
 *
 * Brewtarget is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not, see
 * <http://www.gnu.org/licenses/>.
 =====================================================================================================================*/
#include "utils/NamedEntityMerge.h"

#include <algorithm>
#include <functional>
#include <map>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <QDebug>
#include <QList>
#include <QMetaObject>
#include <QMetaProperty>
#include <QMetaType>
#include <QSqlDatabase>
#include <QStringList>
#include <QVariant>

#include "database/Database.h"
#include "database/DbTransaction.h"
#include "database/ObjectStoreWrapper.h"
#include "model/Boil.h"
#include "model/BoilStep.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Fermentation.h"
#include "model/FermentationStep.h"
#include "model/Folder.h"
#include "model/Hop.h"
#include "model/Ingredient.h"
#include "model/LockablePropertyBase.h" // For IsLockable
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Misc.h"
#include "model/OwnedSet.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/RecipeUtils.h"
#include "model/StepBase.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/Style.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "utils/PropertyHelper.h"
#include "utils/TypeLookup.h"

namespace {
   //! \brief \c Mash, \c Boil, \c Fermentation
   template <typename T> concept HasSteps = requires (T const & t) { t.steps(); };

   template<class NE> bool isLocked([[maybe_unused]] NE const & item) {
      if constexpr (IsLockable<NE>) {
         return item.locked();
      } else {
         return false;
      }
   }

   /**
    * \brief For something that holds the ID of an ingredient -- ie a \c RecipeAddition or \c StockPurchase -- change
    *        all the ones using one ingredient to use another
    *
    * \tparam IngredientUser Eg \c RecipeAdditionHop or \c StockPurchaseHop
    */
   template<class IngredientUser, class NE>
   void replaceIngredient(NE const & toRemove, NE const & toKeep) {
      int const idToRemove = toRemove.key();
      auto const ingredientUsers = ObjectStoreWrapper::findAllMatching<IngredientUser>(
         [idToRemove](std::shared_ptr<IngredientUser> const ingredientUser) {
            return ingredientUser->ingredientId() == idToRemove;
         }
      );
      qInfo() <<
         Q_FUNC_INFO << "Changing" << ingredientUsers.size() << IngredientUser::staticMetaObject.className() <<
         "from" << toRemove << "to" << toKeep;
      //
      // By default, the name of one of these objects is based on the name of the ingredient -- eg "Addition of Cascade
      // hop".  So, unless it has been changed to something else, it needs to change too.
      //
      QString const oldDefaultName = IngredientUser::instanceNameTemplate().arg(toRemove.name());
      QString const newDefaultName = IngredientUser::instanceNameTemplate().arg(toKeep  .name());
      for (auto const & ingredientUser : ingredientUsers) {
         ingredientUser->setIngredientId(toKeep.key());
         if (ingredientUser->name() == oldDefaultName) {
            ingredientUser->setName(newDefaultName);
         }
      }
      return;
   }

   /**
    * \brief For things that a \c Recipe refers to directly
    */
   template<class NE>
   void replaceInRecipes(NE const & toRemove, std::shared_ptr<NE> const & toKeep) {
      auto const recipes = ObjectStoreWrapper::findAllMatching<Recipe>(
         [&toRemove](std::shared_ptr<Recipe> const recipe) { return recipe->uses(toRemove); }
      );
      qInfo() << Q_FUNC_INFO << "Changing" << recipes.size() << "recipes from" << toRemove << "to" << *toKeep;
      for (auto const & recipe : recipes) {
         if constexpr (std::is_same_v<NE, Water>) {
            //
            // A Recipe can have two Waters, and we should only change the one(s) that we are replacing.  In particular,
            // we can't use Recipe::set here, as, for Water, it always sets the target profile.
            //
            // NB: We need to get both IDs before we change anything
            //
            bool const replaceBase   = recipe->getWaterBaseId  () == toRemove.key();
            bool const replaceTarget = recipe->getWaterTargetId() == toRemove.key();
            if (replaceBase  ) { recipe->setWaterBase  (toKeep); }
            if (replaceTarget) { recipe->setWaterTarget(toKeep); }
         } else {
            recipe->set(toKeep);
         }
      }
      return;
   }

   /**
    * \brief Get the value of a simple (ie not a list of steps) property in the form we would display it
    */
   template<class NE>
   QString simpleValueFor(NE const & item, BtStringConst const & propertyName) {
      return PropertyHelper::readDataFromPropertyValue(item.property(*propertyName),
                                                       NE::typeLookup.getType(propertyName),
                                                       Qt::DisplayRole).toString();
   }

   /**
    * \return \c true if \c propertyName is in \c propertyNames.  (We can't use \c QList::contains as that would compare
    *         the pointers.)
    */
   bool contains(QList<BtStringConst const *> const & propertyNames, BtStringConst const & propertyName) {
      return std::ranges::any_of(propertyNames, [&propertyName](BtStringConst const * ii) {
         return *ii == propertyName;
      });
   }

   /**
    * \brief Properties that \c NamedEntity::getPropertiesThatDiffer ignores, but that we don't want to.  (There's no
    *        need to include whether something is locked, as we never delete anything that is.)
    */
   template<class NE>
   QList<BtStringConst const *> extraPropertiesToCompare() {
      if constexpr (std::is_base_of_v<Ingredient, NE>) {
         return {&PropertyNames::Ingredient::assumeAlwaysOnHand};
      } else if constexpr (std::is_same_v<NE, Mash>) {
         return {&PropertyNames::Mash::notes, &PropertyNames::Mash::initialTunTemp_c, &PropertyNames::Mash::keptInSync};
      } else if constexpr (std::is_same_v<NE, Water>) {
         return {&PropertyNames::Water::alkalinity_ppm, &PropertyNames::Water::alkalinityAsHCO3};
      } else {
         return {};
      }
   }

   /**
    * \brief Used by \c NamedEntityMerge::numFieldsCompared to skip properties that we'd never show to the user as a
    *        separate field
    */
   bool isIgnored(QString const & propertyName) {
      static QList<BtStringConst const *> const ignoredProperties{
         &PropertyNames::NamedEntity::key,
         &PropertyNames::NamedEntity::deleted,
         &PropertyNames::LockablePropertyBase::locked,
         &PropertyNames::FolderPropertyBase::containedInFolderId, // We show containedInFolderPath
         &PropertyNames::Equipment::evapRate_pctHr              , // We show kettleEvaporationPerHour_l
         &PropertyNames::Fermentable::color_srm                 , // We show color_lovibond
         &PropertyNames::Yeast::packetSizeUnit                  , // We show this and packetSizeQuantity as packetSize
      };
      return std::ranges::any_of(ignoredProperties, [&propertyName](BtStringConst const * ii) {
         return propertyName == **ii;
      });
   }

   /**
    * \brief Describe one step of a \c Mash, \c Boil or \c Fermentation -- eg "1. Sacch Rest (65.0 °C, 60 min)"
    *
    * \param step
    * \param otherSteps The corresponding steps in the items we are comparing with.  We don't want to list every field
    *                   of every step, so we show the main ones plus any others that differ.
    */
   template<class StepClass>
   QString describeStep(StepClass const & step, QList<std::shared_ptr<StepClass>> const & otherSteps) {
      // Either of these can be blank, eg on a boil step
      QStringList details{simpleValueFor(step, PropertyNames::StepBase::startTemp_c  ),
                          simpleValueFor(step, PropertyNames::StepBase::stepTime_mins)};
      details.removeAll(QString{});

      QList<BtStringConst const *> alreadyShown{&PropertyNames::NamedEntity::name,
                                                &PropertyNames::StepBase::startTemp_c,
                                                &PropertyNames::StepBase::stepTime_mins,
                                                &PropertyNames::EnumeratedBase::sequenceNumber};
      for (auto const & otherStep : otherSteps) {
         for (BtStringConst const * propertyName : step.getPropertiesThatDiffer(*otherStep)) {
            if (contains(alreadyShown, *propertyName)) {
               continue;
            }
            alreadyShown.append(propertyName);
            QString const value = simpleValueFor(step, *propertyName);
            details.append(QString{"%1: %2"}.arg(StepClass::typeLookup.getType(*propertyName).localisedName(),
                                                 value.isEmpty() ? "-" : value));
         }
      }

      QString description = QString{"%1. %2"}.arg(step.sequenceNumber()).arg(step.name());
      if (!details.isEmpty()) {
         description.append(QString{" (%1)"}.arg(details.join(", ")));
      }
      return description;
   }

   template<class NE>
   QString labelFor(BtStringConst const & propertyName) {
      if constexpr (HasSteps<NE>) {
         // By default we'd get the rather generic "Items" here
         if (propertyName == PropertyNames::OwnedSet::items) {
            return NE::localisedName_steps();
         }
      }
      if (propertyName == PropertyNames::FolderPropertyBase::containedInFolderPath) {
         // This is shorter than the localisedName of the property
         return Folder<NE>::localisedName();
      }
      return NE::typeLookup.getType(propertyName).localisedName();
   }

   /**
    * \return The value of the property on each item
    */
   template<class NE>
   QStringList valuesFor(QList<std::shared_ptr<NE>> const & items, BtStringConst const & propertyName) {
      QStringList values;
      for (auto const & item : items) {
         if constexpr (HasSteps<NE>) {
            if (propertyName == PropertyNames::OwnedSet::items) {
               QStringList descriptions;
               // Steps are returned in order
               for (auto const & step : item->steps()) {
                  auto otherSteps = decltype(item->steps()){};
                  for (auto const & other : items) {
                     if (auto const otherStep = other->stepAt(step->sequenceNumber()); otherStep && other != item) {
                        otherSteps.append(otherStep);
                     }
                  }
                  descriptions.append(describeStep(*step, otherSteps));
               }
               values.append(descriptions.join("\n"));
               continue;
            }
         }
         if (propertyName == PropertyNames::FolderPropertyBase::containedInFolderPath) {
            // PropertyHelper::readDataFromPropertyValue can't handle this property, as we don't display it anywhere
            // else We'd get "/" for something that's not in a folder, but it's clearer to show nothing
            values.append(item->containedInFolderId() > 0 ? item->containedInFolderPath() : QString{});
            continue;
         }
         values.append(simpleValueFor(*item, propertyName));
      }
      return values;
   }

   /**
    * \brief See comment on \c NamedEntityMerge::Field::linkedGroup.  Each element of the list we return is a group.
    */
   template<class NE>
   QList<QList<BtStringConst const *>> linkedProperties() {
      if constexpr (std::is_same_v<NE, Fermentable>) {
         return {{&PropertyNames::Fermentable::type, &PropertyNames::Fermentable::grainGroup}};
      } else if constexpr (std::is_same_v<NE, Hop>) {
         return {{&PropertyNames::Hop::alphaMin_pct, &PropertyNames::Hop::alphaMax_pct},
                 {&PropertyNames::Hop::betaMin_pct , &PropertyNames::Hop::betaMax_pct }};
      } else if constexpr (std::is_same_v<NE, Misc>) {
         return {{&PropertyNames::Misc::type,
                  &PropertyNames::Misc::waterAgentType,
                  &PropertyNames::Misc::waterAgentPercentAcid}};
      } else if constexpr (std::is_same_v<NE, Style>) {
         return {{&PropertyNames::Style::ogMin       , &PropertyNames::Style::ogMax       },
                 {&PropertyNames::Style::fgMin       , &PropertyNames::Style::fgMax       },
                 {&PropertyNames::Style::ibuMin      , &PropertyNames::Style::ibuMax      },
                 {&PropertyNames::Style::colorMin_srm, &PropertyNames::Style::colorMax_srm},
                 {&PropertyNames::Style::carbMin_vol , &PropertyNames::Style::carbMax_vol },
                 {&PropertyNames::Style::abvMin_pct  , &PropertyNames::Style::abvMax_pct  }};
      } else if constexpr (std::is_same_v<NE, Water>) {
         return {{&PropertyNames::Water::alkalinity_ppm, &PropertyNames::Water::alkalinityAsHCO3}};
      } else if constexpr (std::is_same_v<NE, Yeast>) {
         return {{&PropertyNames::Yeast::minTemperature_c  , &PropertyNames::Yeast::maxTemperature_c  },
                 {&PropertyNames::Yeast::attenuationMin_pct, &PropertyNames::Yeast::attenuationMax_pct}};
      } else {
         return {};
      }
   }

   /**
    * \brief Whether a value is one that we'd rather not use if there is an alternative
    */
   template<class NE>
   bool isBlank([[maybe_unused]] NE const & item,
                [[maybe_unused]] BtStringConst const & propertyName,
                QString const & value) {
      if constexpr (std::is_base_of_v<Ingredient, NE>) {
         if (propertyName == PropertyNames::Ingredient::assumeAlwaysOnHand) {
            // This is off unless the user has turned it on, so the only interesting value is true
            return !item.assumeAlwaysOnHand();
         }
      }
      return value.trimmed().isEmpty();
   }

   /**
    * \brief Work out which item's values we should suggest for one or more linked fields
    *
    * \param fields All in the same linked group, or just one field if it's not in a group
    */
   template<class NE>
   qsizetype suggestedItem(QList<std::shared_ptr<NE>> const & items,
                           QList<NamedEntityMerge::Field const *> const & fields) {
      if (*fields.first()->propertyName == PropertyNames::NamedEntity::name) {
         // If we have, eg, "Cascade (1)" and "Cascade", we'd rather use the latter
         QString const strippedName = items.first()->strippedName();
         for (qsizetype ii = 0; ii < items.size(); ++ii) {
            if (items.at(ii)->name() == strippedName) {
               return ii;
            }
         }
         return 0;
      }

      // Otherwise we want the fewest blank values.  Where it's a tie, the first item wins.
      std::vector<qsizetype> numBlank;
      for (qsizetype ii = 0; ii < items.size(); ++ii) {
         numBlank.push_back(std::ranges::count_if(fields, [&](auto const * field) {
            return isBlank(*items.at(ii), *field->propertyName, field->values.at(ii));
         }));
      }
      return std::ranges::distance(numBlank.begin(), std::ranges::min_element(numBlank));
   }

   /**
    * \brief Update one field of the item we are keeping
    *
    * \return \c false if there was a problem
    */
   template<class NE>
   bool applyChoice(QList<std::shared_ptr<NE>> const & items, NamedEntityMerge::Choice const & choice) {
      NE & toKeep = *items.first();
      BtStringConst const & propertyName = *choice.propertyName;
      if (choice.text) {
         qInfo() << Q_FUNC_INFO << "Setting" << propertyName << "on" << toKeep << "to user-supplied text";
         return toKeep.setProperty(*propertyName, *choice.text);
      }

      // It's a coding error if the item doesn't exist
      Q_ASSERT(choice.item >= 0 && choice.item < items.size());
      if (choice.item == 0) {
         // Nothing to do, as we already have this value
         return true;
      }
      NE const & source = *items.at(choice.item);
      qInfo() << Q_FUNC_INFO << "Copying" << propertyName << "from" << source << "to" << toKeep;

      if (propertyName == PropertyNames::FolderPropertyBase::containedInFolderPath) {
         // It's more robust to use the ID than to have to parse the path
         toKeep.setContainedInFolderId(source.containedInFolderId());
         return true;
      }

      if constexpr (HasSteps<NE>) {
         if (propertyName == PropertyNames::OwnedSet::items) {
            // A step can't have two owners, so we need to make copies
            auto newSteps = decltype(source.steps()){};
            for (auto const & step : source.steps()) {
               auto newStep = std::make_shared<typename decltype(newSteps)::value_type::element_type>(*step);
               newStep->setOwnerId(-1);
               newSteps.append(newStep);
            }
            toKeep.setSteps(newSteps);
            return true;
         }
      }

      return toKeep.setProperty(*propertyName, source.property(*propertyName));
   }
}

template<class NE>
void NamedEntityMerge::chooseWhichToKeep(QList<std::shared_ptr<NE>> & items) {
   // Working out how many recipes use something can be a bit slow, so we only want to do it once per item
   std::map<int, int> numRecipesById;
   for (auto const & item : items) {
      numRecipesById[item->key()] = item->numRecipesUsedIn();
   }
   std::ranges::sort(items, std::ranges::greater{}, [&numRecipesById](std::shared_ptr<NE> const & item) {
      return std::make_tuple(isLocked(*item), numRecipesById.at(item->key()), item->key());
   });
   return;
}

template<class NE>
qsizetype NamedEntityMerge::numFieldsCompared() {
   qsizetype numFields = 0;
   QMetaObject const & metaObject = NE::staticMetaObject;
   // Skip the properties of QObject itself
   for (int ii = QObject::staticMetaObject.propertyCount(); ii < metaObject.propertyCount(); ++ii) {
      QMetaProperty const property = metaObject.property(ii);
      // Properties marked "STORED false" are alternate ways of getting (and sometimes setting) other properties
      if (property.isWritable() && property.isStored() && !isIgnored(property.name())) {
         ++numFields;
      }
   }
   if constexpr (HasSteps<NE>) {
      // All the steps together count as one field
      ++numFields;
   }
   return numFields;
}

template<class NE>
qsizetype NamedEntityMerge::numRecipesUsingAny(QList<std::shared_ptr<NE>> const & items) {
   return ObjectStoreWrapper::numMatching<Recipe>([&items](Recipe const * recipe) {
      return !recipe->deleted() &&
             std::ranges::any_of(items, [recipe](auto const & item) { return recipe->uses(*item); });
   });
}

template<class NE>
QList<NamedEntityMerge::Field> NamedEntityMerge::fieldsThatDiffer(QList<std::shared_ptr<NE>> const & items) {
   //
   // First, get all the properties that might differ.  We always check the ones that getPropertiesThatDiffer ignores.
   // This includes the name, as getPropertiesThatDiffer thinks, eg, "Cascade" and "Cascade (1)" are the same.
   //
   QList<BtStringConst const *> propertyNames{&PropertyNames::NamedEntity::name,
                                              &PropertyNames::FolderPropertyBase::containedInFolderPath};
   for (qsizetype ii = 1; ii < items.size(); ++ii) {
      for (BtStringConst const * propertyName : items.first()->getPropertiesThatDiffer(*items.at(ii))) {
         if (!contains(propertyNames, *propertyName)) {
            propertyNames.append(propertyName);
         }
      }
   }
   propertyNames.append(extraPropertiesToCompare<NE>());

   // Make sure linked properties are together, by moving each one to be next to the first one in its group
   QList<QList<BtStringConst const *>> const linkedGroups = linkedProperties<NE>();
   auto const groupOf = [&linkedGroups](BtStringConst const & propertyName) {
      auto const match = std::ranges::find_if(linkedGroups, [&](auto const & group) {
         return contains(group, propertyName);
      });
      // Group numbers start from 1, because 0 means not in a group
      return match == linkedGroups.end() ? 0 : static_cast<int>(std::distance(linkedGroups.begin(), match)) + 1;
   };
   QList<Field> fields;
   for (BtStringConst const * propertyName : propertyNames) {
      Field field{
         .propertyName = propertyName,
         .label        = labelFor<NE>(*propertyName),
         .values       = valuesFor(items, *propertyName),
         .suggested    = 0,
         .isText       = items.first()->property(**propertyName).typeId() == QMetaType::QString &&
                         *propertyName != PropertyNames::FolderPropertyBase::containedInFolderPath,
         .linkedGroup  = groupOf(*propertyName)
      };
      // There's no use offering a choice between things that look the same
      if (std::ranges::all_of(field.values, [&](QString const & value) { return value == field.values.first(); })) {
         continue;
      }
      auto position = fields.end();
      if (field.linkedGroup != 0) {
         auto const lastInGroup = std::find_if(fields.rbegin(), fields.rend(), [&](Field const & ii) {
            return ii.linkedGroup == field.linkedGroup;
         });
         if (lastInGroup != fields.rend()) {
            position = lastInGroup.base();
         }
      }
      fields.insert(position, field);
   }

   for (Field & field : fields) {
      QList<Field const *> linkedFields{&field};
      if (field.linkedGroup != 0) {
         linkedFields.clear();
         for (Field const & ii : std::as_const(fields)) {
            if (ii.linkedGroup == field.linkedGroup) {
               linkedFields.append(&ii);
            }
         }
      }
      field.suggested = suggestedItem(items, linkedFields);
   }
   return fields;
}

template<class NE>
bool NamedEntityMerge::merge(QList<std::shared_ptr<NE>> const & items, QList<Choice> const & choices) {
   // It's a coding error to try to merge something with itself, or with something not in the DB
   Q_ASSERT(items.size() >= 2);
   for (qsizetype ii = 0; ii < items.size(); ++ii) {
      Q_ASSERT(items.at(ii)->key() > 0);
      Q_ASSERT(items.indexOf(items.at(ii)) == ii);
   }

   std::shared_ptr<NE> const toKeep = items.first();
   QList<std::shared_ptr<NE>> const itemsToRemove = items.sliced(1);
   for (auto const & toRemove : itemsToRemove) {
      qInfo() <<
         Q_FUNC_INFO << "Merging" << *toRemove << "(used in" << toRemove->numRecipesUsedIn() << "recipes) into" <<
         *toKeep << "(used in" << toKeep->numRecipesUsedIn() << "recipes)";
   }

   if (isLocked(*toKeep) && !choices.isEmpty()) {
      qWarning() << Q_FUNC_INFO << "Not merging as" << *toKeep << "is locked, so we can't change it";
      return false;
   }
   if (auto const locked = std::ranges::find_if(itemsToRemove, [](auto const & item) { return isLocked(*item); });
       locked != itemsToRemove.end()) {
      qWarning() << Q_FUNC_INFO << "Not merging as" << **locked << "is locked, so we can't delete it";
      return false;
   }

   // See comment in header file for why we don't want new versions of recipes
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   // By the magic of RAII, everything in the DB will be rolled back if we return without successfully calling commit()
   Database & database = Database::instance();
   QSqlDatabase connection = database.sqlDatabase();
   DbTransaction dbTransaction{database,
                               connection,
                               QString{"Merge %1"}.arg(NE::staticMetaObject.className()),
                               DbTransaction::SpecialBehaviour::TELL_USER_ON_FAILURE};
   if (!dbTransaction.isOk()) {
      return false;
   }

   for (Choice const & choice : choices) {
      if (!applyChoice(items, choice)) {
         // This would be a coding error, eg the property is read-only
         qCritical() << Q_FUNC_INFO << "Could not set" << *choice.propertyName << "on" << *toKeep;
         Q_ASSERT(false);
         return false;
      }
   }

   if constexpr (std::is_same_v<NE, Mash>) {
      //
      // A mash that automatically adjusts to its recipe can't be shared between recipes (see comment in model/Mash.h).
      // We need to do this before changing the recipes, as giving a recipe such a mash triggers an adjustment.
      //
      int numRecipes = 0;
      for (auto const & item : items) {
         numRecipes += item->numRecipesUsedIn();
      }
      if (toKeep->keptInSync() && numRecipes > 1) {
         qInfo() << Q_FUNC_INFO << "Turning off automatic adjustment of" << *toKeep << "as it will be shared";
         toKeep->setKeptInSync(false);
      }
   }

   for (auto const & toRemove : itemsToRemove) {
      if constexpr (std::is_base_of_v<Ingredient, NE>) {
         replaceIngredient<typename NE::RecipeAdditionClass>(*toRemove, *toKeep);
         replaceIngredient<typename NE::StockPurchaseClass >(*toRemove, *toKeep);
      } else {
         replaceInRecipes(*toRemove, toKeep);
      }

      //
      // If there was a DB error above, we mustn't carry on to the delete below, because marking the items as deleted in
      // memory, and telling the UI about it, are not things that get undone when the DB transaction is rolled back.
      //
      if (!dbTransaction.isOk()) {
         qWarning() << Q_FUNC_INFO << "DB error, so not deleting anything";
         return false;
      }

      //
      // Item we are about to delete should no longer be used in any recipes.  It would be a coding error if it were,
      // but, as deleting it would leave those recipes in a mess, we don't want to rely on just an assert.
      //
      if (int const numRecipesUsedIn = toRemove->numRecipesUsedIn(); numRecipesUsedIn != 0) {
         qCritical() <<
            Q_FUNC_INFO << *toRemove << "is still used in" << numRecipesUsedIn << "recipes, so not deleting";
         Q_ASSERT(false);
         return false;
      }
   }

   for (auto const & toRemove : itemsToRemove) {
      qInfo() << Q_FUNC_INFO << "Deleting" << *toRemove;
      ObjectStoreWrapper::softDelete(*toRemove);
   }

   return dbTransaction.commit();
}

//
// Instantiate the above template functions for the types that are going to use them
// (This is all just a trick to allow the template definitions to be here in the .cpp file and not in the header.)
//
#define INSTANTIATE_NAMED_ENTITY_MERGE(NeName)                                                                    \
   template void NamedEntityMerge::chooseWhichToKeep(QList<std::shared_ptr<NeName>> &);                           \
   template QList<NamedEntityMerge::Field> NamedEntityMerge::fieldsThatDiffer(                                    \
      QList<std::shared_ptr<NeName>> const &                                                                      \
   );                                                                                                             \
   template qsizetype NamedEntityMerge::numFieldsCompared<NeName>();                                              \
   template qsizetype NamedEntityMerge::numRecipesUsingAny(QList<std::shared_ptr<NeName>> const &);               \
   template bool NamedEntityMerge::merge(QList<std::shared_ptr<NeName>> const &, QList<Choice> const &);

INSTANTIATE_NAMED_ENTITY_MERGE(Boil        )
INSTANTIATE_NAMED_ENTITY_MERGE(Equipment   )
INSTANTIATE_NAMED_ENTITY_MERGE(Fermentable )
INSTANTIATE_NAMED_ENTITY_MERGE(Fermentation)
INSTANTIATE_NAMED_ENTITY_MERGE(Hop         )
INSTANTIATE_NAMED_ENTITY_MERGE(Mash        )
INSTANTIATE_NAMED_ENTITY_MERGE(Misc        )
INSTANTIATE_NAMED_ENTITY_MERGE(Style       )
INSTANTIATE_NAMED_ENTITY_MERGE(Water       )
INSTANTIATE_NAMED_ENTITY_MERGE(Yeast       )