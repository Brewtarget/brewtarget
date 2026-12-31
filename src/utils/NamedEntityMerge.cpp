/*======================================================================================================================
 * utils/NamedEntityMerge.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include <type_traits>
#include <utility>

#include <QDebug>
#include <QList>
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
    * \brief For something that holds the ID of an ingredient -- ie a \c RecipeAddition or \c StockPurchase -- change all
    *        the ones using one ingredient to use another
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
    * \brief Properties that \c NamedEntity::getPropertiesThatDiffer ignores, but that we don't want to.  (There's no need
    *        to include whether something is locked, as we never delete anything that is.)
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
    * \brief Describe one step of a \c Mash, \c Boil or \c Fermentation -- eg "1. Sacch Rest (65.0 °C, 60 min)"
    *
    * \param step
    * \param otherStep The corresponding step in the item we are comparing with, if there is one
    */
   template<class StepClass>
   QString describeStep(StepClass const & step, StepClass const * const otherStep) {
      // Either of these can be blank, eg on a boil step
      QStringList details{simpleValueFor(step, PropertyNames::StepBase::startTemp_c  ),
                          simpleValueFor(step, PropertyNames::StepBase::stepTime_mins)};
      details.removeAll(QString{});

      if (otherStep) {
         for (BtStringConst const * propertyName : step.getPropertiesThatDiffer(*otherStep)) {
            if (*propertyName == PropertyNames::NamedEntity::name           ||
                *propertyName == PropertyNames::StepBase::startTemp_c       ||
                *propertyName == PropertyNames::StepBase::stepTime_mins     ||
                *propertyName == PropertyNames::EnumeratedBase::sequenceNumber) {
               // We already show these
               continue;
            }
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
}

template<class NE>
void NamedEntityMerge::chooseWhichToKeep(std::shared_ptr<NE> & toKeep, std::shared_ptr<NE> & toRemove) {
   bool const keepIsLocked   = isLocked(*toKeep  );
   bool const removeIsLocked = isLocked(*toRemove);
   bool const shouldSwap =
      (keepIsLocked == removeIsLocked) ? toRemove->numRecipesUsedIn() > toKeep->numRecipesUsedIn() : removeIsLocked;
   if (shouldSwap) {
      std::swap(toKeep, toRemove);
   }
   return;
}

template<class NE>
bool NamedEntityMerge::merge(std::shared_ptr<NE> toKeep, std::shared_ptr<NE> toRemove) {
   // It's a coding error to try to merge something with itself, or with something not in the DB
   Q_ASSERT(toKeep  ->key() > 0);
   Q_ASSERT(toRemove->key() > 0);
   Q_ASSERT(toKeep->key() != toRemove->key());

   qInfo() <<
      Q_FUNC_INFO << "Merging" << *toRemove << "(used in" << toRemove->numRecipesUsedIn() << "recipes) into" <<
      *toKeep << "(used in" << toKeep->numRecipesUsedIn() << "recipes)";

   if (isLocked(*toRemove)) {
      qWarning() << Q_FUNC_INFO << "Not merging as" << *toRemove << "is locked";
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

   if constexpr (std::is_base_of_v<Ingredient, NE>) {
      replaceIngredient<typename NE::RecipeAdditionClass>(*toRemove, *toKeep);
      replaceIngredient<typename NE::StockPurchaseClass >(*toRemove, *toKeep);
   } else {
      if constexpr (std::is_same_v<NE, Mash>) {
         //
         // A mash that automatically adjusts to its recipe can't be shared between recipes (see comment in model/Mash.h).
         // We need to do this before changing the recipes, as giving a recipe such a mash triggers an adjustment.
         //
         if (toKeep->keptInSync() && toKeep->numRecipesUsedIn() + toRemove->numRecipesUsedIn() > 1) {
            qInfo() << Q_FUNC_INFO << "Turning off automatic adjustment of" << *toKeep << "as it will be shared";
            toKeep->setKeptInSync(false);
         }
      }
      replaceInRecipes(*toRemove, toKeep);
   }

   //
   // If there was a DB error above, we mustn't carry on to the delete, because marking the item as deleted in memory, and
   // telling the UI about it, are not things that get undone when the DB transaction is rolled back.
   //
   if (!dbTransaction.isOk()) {
      qWarning() << Q_FUNC_INFO << "DB error, so not deleting" << *toRemove;
      return false;
   }

   //
   // Item we are about to delete should no longer be used in any recipes.  It would be a coding error if it were, but,
   // as deleting it would leave those recipes in a mess, we don't want to rely on just an assert.
   //
   if (int const numRecipesUsedIn = toRemove->numRecipesUsedIn(); numRecipesUsedIn != 0) {
      qCritical() << Q_FUNC_INFO << *toRemove << "is still used in" << numRecipesUsedIn << "recipes, so not deleting";
      Q_ASSERT(false);
      return false;
   }

   qInfo() << Q_FUNC_INFO << "Deleting" << *toRemove;
   ObjectStoreWrapper::softDelete(*toRemove);

   return dbTransaction.commit();
}

template<class NE>
QList<BtStringConst const *> NamedEntityMerge::differencesBetween(NE const & lhs, NE const & rhs) {
   QList<BtStringConst const *> differences = lhs.getPropertiesThatDiffer(rhs);
   for (BtStringConst const * propertyName : extraPropertiesToCompare<NE>()) {
      // It's good enough here to compare what we'd show the user, as there's no use showing two values that look the same
      if (simpleValueFor(lhs, *propertyName) != simpleValueFor(rhs, *propertyName)) {
         differences.append(propertyName);
      }
   }
   return differences;
}

template<class NE>
QString NamedEntityMerge::labelFor(BtStringConst const & propertyName) {
   if constexpr (HasSteps<NE>) {
      // By default we'd get the rather generic "Items" here
      if (propertyName == PropertyNames::OwnedSet::items) {
         return NE::localisedName_steps();
      }
   }
   return NE::typeLookup.getType(propertyName).localisedName();
}

template<class NE>
QString NamedEntityMerge::valueFor(NE const & item,
                                   [[maybe_unused]] NE const & other,
                                   BtStringConst const & propertyName) {
   if constexpr (HasSteps<NE>) {
      if (propertyName == PropertyNames::OwnedSet::items) {
         // Steps are returned in order
         auto const steps      = item .steps();
         auto const otherSteps = other.steps();
         QStringList descriptions;
         for (qsizetype ii = 0; ii < steps.size(); ++ii) {
            descriptions.append(describeStep(*steps[ii], ii < otherSteps.size() ? otherSteps[ii].get() : nullptr));
         }
         return descriptions.join("\n");
      }
   }
   return simpleValueFor(item, propertyName);
}

//
// Instantiate the above template functions for the types that are going to use them
// (This is all just a trick to allow the template definitions to be here in the .cpp file and not in the header.)
//
#define INSTANTIATE_NAMED_ENTITY_MERGE(NeName)                                                                 \
   template void    NamedEntityMerge::chooseWhichToKeep(std::shared_ptr<NeName> &, std::shared_ptr<NeName> &); \
   template bool    NamedEntityMerge::merge(std::shared_ptr<NeName>, std::shared_ptr<NeName>);                 \
   template QList<BtStringConst const *> NamedEntityMerge::differencesBetween(NeName const &, NeName const &); \
   template QString NamedEntityMerge::labelFor<NeName>(BtStringConst const &);                                 \
   template QString NamedEntityMerge::valueFor(NeName const &, NeName const &, BtStringConst const &);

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
