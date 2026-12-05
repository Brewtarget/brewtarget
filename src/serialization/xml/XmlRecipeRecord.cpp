/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/xml/XmlRecipeRecord.cpp is part of Brewtarget, and is copyright the following authors 2020-2026:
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#include "serialization/xml/XmlRecipeRecord.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>

#include "model/Boil.h"
#include "model/BrewLog.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Fermentation.h"
#include "model/Hop.h"
#include "model/Instruction.h"
#include "model/Misc.h"
#include "model/Style.h"
#include "model/Yeast.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/RecipeUtils.h"
#include "serialization/xml/XmlMashRecord.h"

XmlRecord::ProcessingResult XmlRecipeRecord::normaliseAndStoreInDb(QString const & targetFolderPath,
                                                                   std::shared_ptr<NamedEntity> const containingEntity,
                                                                   QTextStream & userMessage,
                                                                   ImportRecordCount & stats) {
   Q_ASSERT(this->m_namedEntity);
   auto const recipe = static_pointer_cast<Recipe>(this->m_namedEntity);

   //
   // We need to turn the Recipe's calculations off temporarily.  They are not meaningful until we have stored all the
   // child objects such as ingredient additions, mash, boil etc, and trying to run them before all these things are
   // set causes crashes.
   //
   RecipeUtils::SuspendRecipeCalcs suspendRecipeCalcs{recipe};

   //
   // This call to the base class function will store the Recipe and all the objects it contains (via call to
   // normaliseAndStoreChildRecordsInDb), as well as link the Recipe to its Style and Equipment.
   //
   XmlRecord::ProcessingResult result = XmlRecord::normaliseAndStoreInDb(targetFolderPath,
                                                                         containingEntity,
                                                                         userMessage,
                                                                         stats);
   if (XmlRecord::ProcessingResult::Succeeded == result) {
      // See comment in JsonRecord::normaliseAndStoreInDb.  (BeerXML doesn't have steps for additions, but our STEP
      // extension tag does.)
      recipe->correctAdditionSteps();
   }
   if (XmlRecord::ProcessingResult::Failed != result) {
      this->handleMashTunFigures(*recipe, XmlRecord::ProcessingResult::FoundDuplicate == result);
   }
   if (XmlRecord::ProcessingResult::FoundDuplicate == result) {
      //
      // If the Recipe we read in turns out to be a duplicate, then (courtesy of
      // Serialization::NamedEntityRecordBase::doResolveDuplicates) this->m_namedEntity will now point to the existing
      // Recipe the newly read-in one was a duplicate of.  However, our local variable `recipe` still points to the
      // newly read-in object (which is to be discarded).  This is good, because we need to discard any Boil and
      // Fermentation objects we created for the Recipe in XmlRecipeRecord::normaliseAndStoreChildRecordsInDb.
      //
      auto boil = recipe->boil();
      if (boil) {
         qDebug() << Q_FUNC_INFO << "Deleting boil #" <<boil->key() << "from duplicate Recipe #" << recipe->key();
         recipe->setBoilId(-1);
         //
         // It's a coding error if the boil we're about to delete is used by any other Recipe, but one from which we can
         // recover.
         //
         auto firstRecipeUsingBoil = Recipe::findFirstThatUses(*boil);
         if (!firstRecipeUsingBoil) {
            ObjectStoreWrapper::hardDelete(*boil);
         } else {
            qCritical() << Q_FUNC_INFO << "Boil" << *boil << "to be deleted is used by" << *firstRecipeUsingBoil;
         }
      }
      auto fermentation = recipe->fermentation();
      if (fermentation) {
         qDebug() <<
            Q_FUNC_INFO << "Deleting fermentation #" <<fermentation->key() << "from duplicate Recipe #" <<
            recipe->key();
         recipe->setFermentationId(-1);
         //
         // As above, it's a coding error if the fermentation we're about to delete is used by any other Recipe, but one
         // from which we can recover.
         //
         auto firstRecipeUsingFermentation = Recipe::findFirstThatUses(*fermentation);
         if (!firstRecipeUsingFermentation) {
            ObjectStoreWrapper::hardDelete(*fermentation);
         } else {
            qCritical() <<
               Q_FUNC_INFO << "Fermentation" << *fermentation << "to be deleted is used by" <<
               *firstRecipeUsingFermentation;
         }
      }
   }

   //
   // Previously we always returned Succeeded here, which meant that a failure to store one of the Recipe's child
   // records was not reported.  We still treat finding a duplicate as success.
   //
   if (XmlRecord::ProcessingResult::Failed == result) {
      return XmlRecord::ProcessingResult::Failed;
   }
   return XmlRecord::ProcessingResult::Succeeded;
}

void XmlRecipeRecord::handleMashTunFigures(Recipe const & recipe, bool const recipeIsDuplicate) const {
   //
   // Find the MASH record, if any.  (There should be at most one, as enforced by the XSD.)
   //
   XmlMashRecord const * mashRecord = nullptr;
   for (auto const & childRecordSet : this->m_childRecordSets) {
      for (auto const & childRecord : childRecordSet.records) {
         mashRecord = dynamic_cast<XmlMashRecord const *>(childRecord.get());
         if (mashRecord) {
            break;
         }
      }
      if (mashRecord) {
         break;
      }
   }
   if (!mashRecord || !mashRecord->hasTunFigures()) {
      return;
   }

   std::optional<double> const mashTunWeight_kg          = mashRecord->tunWeight_kg();
   std::optional<double> const mashTunSpecificHeat_calGC = mashRecord->tunSpecificHeat_calGC();
   auto logIgnoring = [&recipe](char const * const fieldName, double const value, QString const & reason) {
      qInfo() <<
         Q_FUNC_INFO << "Ignoring" << fieldName << "of" << value << "on MASH in RECIPE" << recipe.name() << "as" <<
         reason;
      return;
   };
   auto logIgnoringAll = [&](QString const & reason) {
      if (mashTunWeight_kg) {
         logIgnoring("TUN_WEIGHT", *mashTunWeight_kg, reason);
      }
      if (mashTunSpecificHeat_calGC) {
         logIgnoring("TUN_SPECIFIC_HEAT", *mashTunSpecificHeat_calGC, reason);
      }
      return;
   };

   if (recipeIsDuplicate) {
      logIgnoringAll("the recipe is a duplicate of one we already have");
      return;
   }

   auto const equipment = recipe.equipment();
   if (!equipment) {
      logIgnoringAll("the recipe has no equipment on which to set it");
      return;
   }
   if (equipment->mashesInKettle()) {
      logIgnoringAll(QString{"the recipe's equipment (%1) has no separate mash tun"}.arg(equipment->name()));
      return;
   }

   bool const equipmentHasBothFigures = equipment->mashTunWeight_kg() && equipment->mashTunSpecificHeat_calGC();
   bool const equipmentIsShared = !ObjectStoreWrapper::findAllMatching<Recipe>(
      [&recipe, &equipment](Recipe const * other) {
         return other->key() != recipe.key() && !other->deleted() && other->getEquipmentId() == equipment->key();
      }
   ).isEmpty();

   auto handleFigure = [&](char const * const fieldName,
                           std::optional<double> const mashValue,
                           std::optional<double> const equipmentValue,
                           auto setter) {
      if (!mashValue) {
         return;
      }
      if (equipmentValue && *equipmentValue > 0.0) {
         if (std::abs(*equipmentValue - *mashValue) > 1e-9 * std::max(1.0, std::abs(*mashValue))) {
            logIgnoring(
               fieldName,
               *mashValue,
               QString{"the recipe's equipment (%1) has a different value (%2), which we use instead"}.arg(
                  equipment->name(), QString::number(*equipmentValue)
               )
            );
         }
         return;
      }
      if (equipmentHasBothFigures) {
         // The equipment has a zero value for this figure, but, because it has both figures, it's what we use
         logIgnoring(
            fieldName,
            *mashValue,
            QString{"the recipe's equipment (%1) has both tun figures set, which we use instead"}.arg(equipment->name())
         );
         return;
      }
      if (equipmentIsShared) {
         logIgnoring(
            fieldName,
            *mashValue,
            QString{"the recipe's equipment (%1), which has no value for this, is also used by other recipes"}.arg(
               equipment->name()
            )
         );
         return;
      }
      qInfo() <<
         Q_FUNC_INFO << "Using" << fieldName << "of" << *mashValue << "from MASH in RECIPE" << recipe.name() <<
         "on its equipment (" << equipment->name() << ")";
      std::invoke(setter, *equipment, mashValue);
      return;
   };
   handleFigure("TUN_WEIGHT",
                mashTunWeight_kg,
                equipment->mashTunWeight_kg(),
                &Equipment::setMashTunWeight_kg);
   handleFigure("TUN_SPECIFIC_HEAT",
                mashTunSpecificHeat_calGC,
                equipment->mashTunSpecificHeat_calGC(),
                &Equipment::setMashTunSpecificHeat_calGC);
   return;
}

bool XmlRecipeRecord::normaliseAndStoreChildRecordsInDb(QString const & targetFolderPath,
                                                        QTextStream & userMessage,
                                                        ImportRecordCount & stats) {
   // Base class processing is all still needed and valid
   bool result = XmlRecord::normaliseAndStoreChildRecordsInDb(targetFolderPath, userMessage, stats);
   if (!result) {
      return false;
   }

   auto recipe = static_pointer_cast<Recipe>(this->m_namedEntity);

   //
   // We have to go through and handle a few things that it is hard to do generically.  Eg, in BeerXML, there is no
   // separate Boil object, but various parameters such as BOIL_SIZE and BOIL_TIME exist directly on Recipe and we use
   // property paths (eg {PropertyNames::Recipe::boil, PropertyNames::Boil::boilTime_mins}) to map them to our internal
   // structure.
   //
   // At this point, the Recipe is stored in the database (so it has a valid ID), and we still have all the parameters
   // read in from the RECIPE record (which NamedParameterBundle will have grouped into sub-bundles for us), so it's
   // straightforward finish things off.
   //
   if (this->m_namedParameterBundle.containsBundle(PropertyNames::Recipe::boil)) {
      // It's a coding error if the recipe already has a boil
      Q_ASSERT(!recipe->boil());

      auto boilBundle = this->m_namedParameterBundle.getBundle(PropertyNames::Recipe::boil);
      boilBundle.insertIfNotPresent(PropertyNames::NamedEntity::name, QObject::tr("Boil for %1").arg(recipe->name()));
      boilBundle.insertIfNotPresent(PropertyNames::Boil::description, QObject::tr("Automatically created by BeerXML import"));
      auto boil = std::make_shared<Boil>(boilBundle);
      // This call will also ensure the boil gets saved in the DB
      recipe->setBoil(boil);

      qDebug() << Q_FUNC_INFO << "Created Boil #" << boil->key() << "on Recipe" << *recipe;
   }
   if (this->m_namedParameterBundle.containsBundle(PropertyNames::Recipe::fermentation)) {
      // It's a coding error if the recipe already has a fermentation
      Q_ASSERT(!recipe->fermentation());

      auto fermentationBundle = this->m_namedParameterBundle.getBundle(PropertyNames::Recipe::fermentation);
      fermentationBundle.insertIfNotPresent(PropertyNames::NamedEntity::name,
                                            QObject::tr("Fermentation for %1").arg(recipe->name()));
      fermentationBundle.insertIfNotPresent(PropertyNames::Fermentation::description,
                                            QObject::tr("Automatically created by BeerXML import"));
      auto fermentation = std::make_shared<Fermentation>(fermentationBundle);
      // This call will also ensure the fermentation gets saved in the DB
      recipe->setFermentation(fermentation);

      qDebug() << Q_FUNC_INFO << "Created Fermentation #" << fermentation->key() << "on Recipe" << *recipe;

      //
      // Now we handle RECIPE > PRIMARY_AGE / PRIMARY_TEMP / SECONDARY_AGE / SECONDARY_TEMP / TERTIARY_AGE /
      // TERTIARY_TEMP.
      //
      // To keep things simple we make the (hopefully quite reasonable) assumptions that we should ignore secondary if
      // primary is not present, and ignore tertiary if secondary is not present.
      //
      // The call to fermentation->add automatically handles saving the step in the DB
      //
      if (fermentationBundle.containsBundle(PropertyNames::Fermentation::primary)) {
         auto primaryBundle {fermentationBundle.getBundle(PropertyNames::Fermentation::primary)};
         qDebug() << Q_FUNC_INFO << primaryBundle;
         primaryBundle.insertIfNotPresent(PropertyNames::NamedEntity::name,
                                          QObject::tr("Primary Fermentation Step for %1").arg(recipe->name()));
         primaryBundle.insertIfNotPresent(PropertyNames::Step::description,
                                          QObject::tr("Automatically created by BeerXML import"));
         fermentation->add(std::make_shared<FermentationStep>(primaryBundle));
         if (fermentationBundle.containsBundle(PropertyNames::Fermentation::secondary)) {
            auto secondaryBundle {fermentationBundle.getBundle(PropertyNames::Fermentation::secondary)};
            secondaryBundle.insertIfNotPresent(PropertyNames::NamedEntity::name,
                                               QObject::tr("Secondary Fermentation Step for %1").arg(recipe->name()));
            secondaryBundle.insertIfNotPresent(PropertyNames::Step::description,
                                               QObject::tr("Automatically created by BeerXML import"));
            fermentation->add(std::make_shared<FermentationStep>(secondaryBundle));
            if (fermentationBundle.containsBundle(PropertyNames::Fermentation::tertiary)) {
               auto tertiaryBundle {fermentationBundle.getBundle(PropertyNames::Fermentation::tertiary)};
               tertiaryBundle.insertIfNotPresent(PropertyNames::NamedEntity::name,
                                                 QObject::tr("Tertiary Fermentation Step for %1").arg(recipe->name()));
               tertiaryBundle.insertIfNotPresent(PropertyNames::Step::description,
                                                 QObject::tr("Automatically created by BeerXML import"));
               fermentation->add(std::make_shared<FermentationStep>(tertiaryBundle));
            }
         }
      }
   }

   return true;
}

template<typename RecipeChildGetter>
bool XmlRecipeRecord::childrenToXml(QString const & baseFolderPath,
                                    XmlRecordDefinition::FieldDefinition const & fieldDefinition,
                                    XmlRecord const & subRecord,
                                    Recipe const & recipe,
                                    QTextStream & out,
                                    int const indentLevel,
                                    char const * const indentString,
                                    BtStringConst const & propertyNameForGetter,
                                    RecipeChildGetter getter) const {
   if (fieldDefinition.propertyPath.asXPath() != propertyNameForGetter) {
      return false;
   }
   auto children = std::invoke(getter, recipe);
   if (children.size() == 0) {
      this->writeNone(subRecord, recipe, out, indentLevel, indentString);
   } else {
      for (auto child : children) {
         subRecord.toXml(baseFolderPath, *child, out, true, indentLevel, indentString);
      }
   }
   return true;
}

void XmlRecipeRecord::subRecordToXml(QString const & baseFolderPath,
                                     XmlRecordDefinition::FieldDefinition const & fieldDefinition,
                                     XmlRecord const & subRecord,
                                     NamedEntity const & namedEntityToExport,
                                     QTextStream & out,
                                     int indentLevel,
                                     char const * const indentString) const {
   //
   // This cast should be safe because Recipe & should be what's passed to XmlRecipeRecord::toXml() (which invokes the
   // base class member function which ultimately calls this one with the same parameter).
   //
   Recipe const & recipe = static_cast<Recipe const &>(namedEntityToExport);

   if (this->childrenToXml(baseFolderPath, fieldDefinition, subRecord, recipe, out, indentLevel, indentString, PropertyNames::Recipe::hopAdditions        , &Recipe::hopAdditions        )) { return; }
   if (this->childrenToXml(baseFolderPath, fieldDefinition, subRecord, recipe, out, indentLevel, indentString, PropertyNames::Recipe::fermentableAdditions, &Recipe::fermentableAdditions)) { return; }
   if (this->childrenToXml(baseFolderPath, fieldDefinition, subRecord, recipe, out, indentLevel, indentString, PropertyNames::Recipe::miscAdditions       , &Recipe::miscAdditions       )) { return; }
   if (this->childrenToXml(baseFolderPath, fieldDefinition, subRecord, recipe, out, indentLevel, indentString, PropertyNames::Recipe::yeastAdditions      , &Recipe::yeastAdditions      )) { return; }
   if (this->childrenToXml(baseFolderPath, fieldDefinition, subRecord, recipe, out, indentLevel, indentString, PropertyNames::Recipe::instructions        , &Recipe::instructions        )) { return; }
   if (this->childrenToXml(baseFolderPath, fieldDefinition, subRecord, recipe, out, indentLevel, indentString, PropertyNames::Recipe::brewLogs            , &Recipe::brewLogs            )) { return; }

   // It's a coding error if we get here
   qCritical() << Q_FUNC_INFO << "Don't know how to export Recipe property " << fieldDefinition.propertyPath.asXPath();
   Q_ASSERT(false); // Stop in a debug build
   return;          // Soldier on in a production build
}