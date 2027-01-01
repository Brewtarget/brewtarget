/*======================================================================================================================
 * unitTests/ModelPropertyTests.cpp is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#include "unitTests/ModelPropertyTests.h"

#include <cmath>
#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <QDate>
#include <QDebug>
#include <QFile>
#include <QMap>
#include <QMetaEnum>
#include <QMetaObject>
#include <QMetaProperty>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <QVariant>
#include <QtTest/QtTest>

#include "database/ObjectStoreTyped.h"
#include "database/ObjectStoreWrapper.h"
#include "measurement/Unit.h"
#include "model/Boil.h"
#include "model/BoilStep.h"
#include "model/BrewLog.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Fermentation.h"
#include "model/FermentationStep.h"
#include "model/Hop.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/Style.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "serialization/json/beerJson/BeerJson.h"
#include "serialization/json/dotBeer/DotBeer.h"
#include "unitTests/TestData.h"
#include "unitTests/TestEnvironment.h"
#include "unitTests/TestRegistry.h"
#include "utils/FuzzyCompare.h"
#include "utils/NamedEntityMerge.h"

REGISTER_TEST_CLASS(ModelPropertyTests)

namespace {
   /**
    * \brief Properties we don't look at in any of the tests, because they say where an object is stored, what it belongs
    *        to, etc, rather than being part of its content.
    */
   QSet<QString> const notContent {
      "objectName"           , // From QObject
      "key"                  ,
      "deleted"              ,
      "name"                 , // Compared separately, if at all -- see NamedEntity::namesHaveToMatch.  Also, we use it to find
                               // objects after re-reading
      "outline"              , // Only used during import
      "locked"               , // See LockablePropertyBase::doCompareWith
      "containedInFolderId"  ,
      "containedInFolderPath",
      "ownerId"              ,
      "sequenceNumber"       ,
      "recipeId"             ,
      "ingredientId"         ,
      "ancestorId"           ,
      "calcsEnabled"         ,
      // IDs of things the object uses.  These need to be IDs of real objects, so they don't fit in with our approach here.
      "boilId"               ,
      "equipmentId"          ,
      "fermentationId"       ,
      "mashId"               ,
      "styleId"              ,
      "waterBaseId"          ,
      "waterTargetId"        ,
      // Calculated by Recipe from everything else, so there is no point trying to set them
      "og"                   ,
      "fg"                   ,
   };

   //
   // The following are the exceptions for each test, ie the properties that we know don't get compared, copied, or stored.
   //
   // If you add a new property and one of the tests fails, it is probably because you have forgotten something (eg to add
   // the property to compareWith or to the copy constructor).  Only add the property here if you are sure that's not so!
   //
   // The tests also fail if something is here that does not need to be.
   //
   QSet<QString> const notCompared {
      // An absorption rate that is not set is treated as equal to anything -- see comments in Equipment.cpp
      "Equipment::hopAbsorptionLeaf_LKg", "Equipment::hopAbsorptionPellet_LKg",
      // Settings for how we do calculations, etc, rather than things that affect the beer
      "Mash::keptInSync",
      "MashStep::amountFixed", "MashStep::infuseTempFixed",
      "Recipe::fgCalcUsesMash", "Recipe::waterKeptInSync",
      // This is about the brewer's equipment rather than about the mash -- see comment in Mash.h
      "Mash::initialTunTemp_c",
      // Who, when, and what they thought of it
      "Recipe::assistantBrewer", "Recipe::brewer", "Recipe::date", "Recipe::notes", "Recipe::tasteNotes",
      "Recipe::tasteRating",
      // Only an estimate that came with the recipe
      "Recipe::apparentAttenuation_pct",
      // For now at least, we don't think a difference in one of these is enough to make something not a duplicate.  We
      // might want to review this in future, eg for yeast attenuation, carbonation, and the percentages of RO water.
      "Mash::notes",
      "MashStep::liquorToGristRatio_lKg",
      "Recipe::beerAcidity_pH", "Recipe::carbonationTemp_c", "Recipe::carbonation_vols", "Recipe::forcedCarbonation",
      "Recipe::kegPrimingFactor", "Recipe::primingSugarEquiv", "Recipe::primingSugarName", "Recipe::roWaterMash_pct",
      "Recipe::roWaterSparge_pct", "Recipe::roWaterTopUp_pct", "Recipe::targetMashAcidity_pH",
      "RecipeAdditionYeast::attenuation_pct", "RecipeAdditionYeast::cellCountBillions",
      "RecipeAdditionYeast::timesCultured",
      "Water::alkalinityAsHCO3", "Water::alkalinity_ppm",
      // How the brewer manages their stock, rather than anything about the ingredient -- see Ingredient.h
      "Fermentable::assumeAlwaysOnHand", "Hop::assumeAlwaysOnHand", "Misc::assumeAlwaysOnHand",
      "Yeast::assumeAlwaysOnHand",
   };

   QSet<QString> const notCopied {
      // A copy of a recipe gets today's date -- see comment in Recipe.cpp
      "Recipe::date",
   };

   QSet<QString> const notInDotBeer {
      // Deliberately not stored in dotBeer -- see comments in DotBeer.cpp
      "Mash::keptInSync",
      // This is about the brewer's equipment, and how they use it, rather than about the mash -- see comment in Mash.h
      "Mash::initialTunTemp_c",
      "Recipe::fgCalcUsesMash", "Recipe::waterKeptInSync",
      // We only have these for BeerXML -- see comments in Recipe.h
      "Recipe::carbonationTemp_c", "Recipe::forcedCarbonation", "Recipe::kegPrimingFactor", "Recipe::primingSugarEquiv",
      "Recipe::primingSugarName",
      // kettleBoilSize_l is calculated on import (see comments in DotBeer.cpp), and evapRate_pctHr depends on it
      "Equipment::evapRate_pctHr", "Equipment::kettleBoilSize_l",
   };

   // As notInDotBeer, but for things such as steps and additions that are part of something else
   QSet<QString> const notInDotBeerForOwned {
      // Deliberately not stored in dotBeer, as for Mash::keptInSync
      "MashStep::amountFixed", "MashStep::infuseTempFixed",
   };

   QSet<QString> const notInBeerJson = notInDotBeer + QSet<QString>{
      // BeerJSON has an integer for this, whereas we allow any text
      "Style::categoryNumber",
      // We don't store the following in BeerJSON, as it generally has nowhere for them
      "Equipment::foundationVolume_l", "Equipment::fvBatchSize_l",
      "Equipment::hopAbsorptionLeaf_LKg", "Equipment::hopAbsorptionPellet_LKg", "Equipment::hopUtilization_pct",
      "Fermentable::fermentableFraction_pct", "Fermentable::lacticAcidByWeight_pct",
      "Fermentation::krausenHandling",
      "Hop::alphaMax_pct", "Hop::alphaMin_pct", "Hop::betaMax_pct", "Hop::betaMin_pct",
      "Misc::waterAgentPercentAcid", "Misc::waterAgentType",
      "Recipe::ageTemp_c", "Recipe::age_days", "Recipe::roWaterMash_pct", "Recipe::roWaterSparge_pct",
      "Recipe::roWaterTopUp_pct",
      "Recipe::targetMashAcidity_pH", "Recipe::topUpPreFermentation_l", "Recipe::topUpPreBoil_l", "Recipe::waterTreatedSeparately",
      "Recipe::wortClarity",
      "Water::alkalinityAsHCO3", "Water::alkalinity_ppm",
      "Yeast::cellsPerPacket_billions", "Yeast::packetSizeQuantity",
      // Our own extension (in dotBeer but not BeerJSON) -- see comment in Ingredient.h
      "Fermentable::assumeAlwaysOnHand", "Hop::assumeAlwaysOnHand", "Misc::assumeAlwaysOnHand",
      "Yeast::assumeAlwaysOnHand",
   };

   /**
    * \return A sensible value for the property that is different from the one it has now, or an invalid \c QVariant if it
    *         is a type of property we don't handle (eg pointers to other objects)
    */
   QVariant differentValue(QObject const & object, QMetaProperty const & property) {
      QVariant const current = property.read(&object);
      QString  const typeName    {property.metaType().name()};
      QString  const propertyName{property.name()           };

      auto differentDouble = [&propertyName](double const val) {
         // For things that only make sense in a narrow range, we need to pick a value in that range
         if (propertyName.endsWith("_sg") || propertyName.startsWith("og") || propertyName.startsWith("fg")) {
            return val < 1.05 ? 1.0625 : 1.0375;
         }
         if (propertyName.endsWith("ph", Qt::CaseInsensitive)) {
            return val < 5.0 ? 5.25 : 4.75;
         }
         return val < 20.0 ? val + 2.5 : val - 2.5;
      };

      if (typeName == "double" ) { return differentDouble(current.toDouble()); }
      if (typeName == "int"    ) { return current.toInt() + 1; }
      if (typeName == "bool"   ) { return !current.toBool(); }
      // Single letter because, eg, it's all that's allowed for a Style's letter
      if (typeName == "QString") { return QString{current.toString() == "B" ? "C" : "B"}; }
      if (typeName == "QDate"  ) { return QDate{2026, 5, 17}; }
      if (typeName == "std::optional<double>") {
         return QVariant::fromValue(
            std::optional<double>{differentDouble(current.value<std::optional<double>>().value_or(10.0))}
         );
      }
      if (typeName == "std::optional<bool>") {
         return QVariant::fromValue(
            std::optional<bool>{!current.value<std::optional<bool>>().value_or(false)}
         );
      }
      if (typeName == "std::optional<int>") {
         // These include optional enums.  All of those have values 1 and 2.
         return QVariant::fromValue(
            std::optional<int>{current.value<std::optional<int>>().value_or(0) == 1 ? 2 : 1}
         );
      }
      if (typeName == "std::optional<QDate>") {
         return QVariant::fromValue(std::optional<QDate>{QDate{2026, 5, 17}});
      }
      if (property.isEnumType()) {
         QMetaEnum const metaEnum = property.enumerator();
         for (int ii = 0; ii < metaEnum.keyCount(); ++ii) {
            if (metaEnum.value(ii) != current.toInt()) {
               return metaEnum.value(ii);
            }
         }
      }
      return QVariant{};
   }

   //! \return Text for logging a property value.  Eg \c QVariant::toString does not work for \c std::optional types
   QString toText(QVariant const & value) {
      auto optionalToText = [](auto const & optionalValue) {
         return optionalValue ? QVariant{*optionalValue}.toString() : QString{"not set"};
      };
      QString const typeName{value.metaType().name()};
      if (typeName == "std::optional<double>") { return optionalToText(value.value<std::optional<double>>()); }
      if (typeName == "std::optional<int>"   ) { return optionalToText(value.value<std::optional<int   >>()); }
      if (typeName == "std::optional<bool>"  ) { return optionalToText(value.value<std::optional<bool  >>()); }
      if (typeName == "std::optional<QDate>" ) { return optionalToText(value.value<std::optional<QDate >>()); }
      return value.toString();
   }

   bool sameValue(QVariant const & lhs, QVariant const & rhs) {
      QString const typeName{lhs.metaType().name()};
      if (typeName == "double") {
         return Utils::FuzzyCompare(lhs.toDouble(), rhs.toDouble());
      }
      if (typeName == "std::optional<double>") {
         return Utils::FuzzyCompare(lhs.value<std::optional<double>>(), rhs.value<std::optional<double>>());
      }
      return toText(lhs) == toText(rhs);
   }

   /**
    * \brief Create an object with whatever needs to be set for all its other properties to be allowed (eg only a
    *        water agent can have a water agent type) and written to file (eg we only write a range if both ends are set).
    */
   template<class NE> std::shared_ptr<NE> makeObject(QString const & name) {
      return std::make_shared<NE>(name);
   }
   template<> std::shared_ptr<Equipment> makeObject(QString const & name) {
      auto equipment = std::make_shared<Equipment>(name);
      equipment->setFvBatchSize_l          (11.0);
      equipment->setKettleBoilSize_l       (12.0);
      equipment->setKettleVolume_l         (13.0);
      equipment->setHltVolume_l            (14.0);
      equipment->setMashTunVolume_l        (15.0);
      equipment->setLauterTunVolume_l      (16.0);
      equipment->setFvVolume_l             (17.0);
      equipment->setAgingVesselVolume_l    (18.0);
      equipment->setPackagingVesselVolume_l(19.0);
      return equipment;
   }
   template<> std::shared_ptr<Fermentable> makeObject(QString const & name) {
      auto fermentable = std::make_shared<Fermentable>(name);
      fermentable->setType(Fermentable::Type::Grain);
      fermentable->setFineGrindYield_pct(77.0);
      return fermentable;
   }
   template<> std::shared_ptr<Hop> makeObject(QString const & name) {
      auto hop = std::make_shared<Hop>(name);
      hop->setAlphaMin_pct(3.0);
      hop->setAlphaMax_pct(8.0);
      hop->setBetaMin_pct (4.0);
      hop->setBetaMax_pct (9.0);
      return hop;
   }
   template<> std::shared_ptr<Misc> makeObject(QString const & name) {
      auto misc = std::make_shared<Misc>(name);
      misc->setType(Misc::Type::WaterAgent);
      misc->setWaterAgentType(Misc::WaterAgentType::LacticAcid);
      return misc;
   }
   template<> std::shared_ptr<Style> makeObject(QString const & name) {
      auto style = std::make_shared<Style>(name);
      style->setCategoryNumber("1");
      style->setOgMin       (1.040);
      style->setOgMax       (1.060);
      style->setFgMin       (1.008);
      style->setFgMax       (1.016);
      style->setIbuMin      (20.0 );
      style->setIbuMax      (30.0 );
      style->setColorMin_srm( 5.0 );
      style->setColorMax_srm(10.0 );
      style->setCarbMin_vol ( 2.0 );
      style->setCarbMax_vol ( 3.0 );
      style->setAbvMin_pct  ( 4.0 );
      style->setAbvMax_pct  ( 6.0 );
      return style;
   }
   template<> std::shared_ptr<Water> makeObject(QString const & name) {
      auto water = std::make_shared<Water>(name);
      // Otherwise there is no point saying how it is expressed
      water->setAlkalinity_ppm(100.0);
      return water;
   }
   template<> std::shared_ptr<Yeast> makeObject(QString const & name) {
      auto yeast = std::make_shared<Yeast>(name);
      yeast->setMinTemperature_c  (14.0);
      yeast->setMaxTemperature_c  (22.0);
      yeast->setAttenuationMin_pct(71.0);
      yeast->setAttenuationMax_pct(79.0);
      return yeast;
   }

   template<class NE> QString fullName(QMetaProperty const & property) {
      return QString{"%1::%2"}.arg(NE::staticMetaObject.className(), property.name());
   }

   //! \brief Call \c function for every property of \c NE that we want to test
   template<class NE> void forEachProperty(std::function<void(QMetaProperty const &)> const & function) {
      QMetaObject const & metaObject = NE::staticMetaObject;
      for (int ii = 0; ii < metaObject.propertyCount(); ++ii) {
         QMetaProperty const property = metaObject.property(ii);
         // Properties marked "STORED false" are alternate ways of getting (and sometimes setting) other properties
         if (property.isWritable() && property.isStored() && !notContent.contains(property.name())) {
            function(property);
         }
      }
      return;
   }

   /**
    * \brief Set \c property to a different value than it currently has
    *
    * \return \c false if we don't know how to do this for this property, in which case the caller should skip it
    */
   bool change(QObject & object, QMetaProperty const & property) {
      QVariant const newValue = differentValue(object, property);
      if (!newValue.isValid()) {
         qInfo() << Q_FUNC_INFO << "Skipping" << property.name() << "of type" << property.metaType().name();
         return false;
      }
      QVariant const oldValue = property.read(&object);
      return property.write(&object, newValue) && !sameValue(oldValue, property.read(&object));
   }

   /**
    * \brief Collects everything that goes wrong in a test, so that we can report it all in one go rather than stopping at
    *        the first problem.
    */
   class Problems {
   public:
      /**
       * \param exceptions Full names (eg "Hop::alpha_pct") of the properties that we expect to have a problem.
       */
      explicit Problems(QSet<QString> const & exceptions) : m_exceptions{exceptions}, m_unusedExceptions{exceptions} {
         return;
      }

      void addTested() {
         ++this->m_numTested;
         return;
      }

      void add(QString const & propertyFullName, QString const & description) {
         if (this->m_exceptions.contains(propertyFullName)) {
            this->m_unusedExceptions.remove(propertyFullName);
            return;
         }
         // If the same property has a problem more than once, the first description is usually enough
         if (!this->m_problems.contains(propertyFullName)) {
            this->m_problems.insert(propertyFullName, description);
         }
         return;
      }

      //! \return Descriptions of all the problems, or empty list if there weren't any
      QStringList descriptions() const {
         QStringList results;
         for (auto ii = this->m_problems.cbegin(); ii != this->m_problems.cend(); ++ii) {
            results.append(QString{"%1 %2"}.arg(ii.key(), ii.value()));
         }
         for (QString const & propertyFullName : this->m_unusedExceptions) {
            results.append(QString{"%1 is in list of exceptions but does not need to be"}.arg(propertyFullName));
         }
         // Make sure we fail, rather than silently test nothing, if we somehow don't find the properties
         if (this->m_numTested < 100) {
            results.append(QString{"Only tested %1 properties"}.arg(this->m_numTested));
         }
         return results;
      }

   private:
      QSet<QString> const    m_exceptions;
      QSet<QString>          m_unusedExceptions;
      QMap<QString, QString> m_problems;
      int                    m_numTested = 0;
   };

   template<class NE> void checkSameProperties(NE const & expected,
                                               NE const & actual,
                                               QMetaProperty const & changedProperty,
                                               Problems & problems) {
      forEachProperty<NE>([&](QMetaProperty const & property) {
         QVariant const expectedValue = property.read(&expected);
         QVariant const actualValue   = property.read(&actual  );
         if (!sameValue(expectedValue, actualValue)) {
            problems.add(
               fullName<NE>(property),
               QString{"should be \"%1\" but is \"%2\" (after changing %3)"}.arg(toText(expectedValue),
                                                                                toText(actualValue),
                                                                                changedProperty.name())
            );
         }
         return;
      });
      return;
   }

   template<class NE> void checkComparison(Problems & problems) {
      forEachProperty<NE>([&](QMetaProperty const & property) {
         auto original = makeObject<NE>("Comparison Test");
         auto modified = makeObject<NE>("Comparison Test");
         if (!(*original == *modified)) {
            problems.add(fullName<NE>(property), "test is broken as two newly-created objects are not equal");
            return;
         }
         if (!change(*modified, property)) {
            return;
         }
         problems.addTested();
         if (*original == *modified) {
            problems.add(fullName<NE>(property), "ignored when comparing objects");
         }
         return;
      });
      return;
   }

   /**
    * \brief For each property, if we merge two objects that differ only in that property, the user should be offered the
    *        choice of which value to use, and choosing the value from the object we are not keeping should work.
    */
   template<class NE> void checkMerging(Problems & problems) {
      // By the end, this should have everything that could be shown to the user as a field that differs.  We don't change
      // the name, folder or steps below, so they are here from the start.
      QSet<QString> fieldNames{"name", "containedInFolderPath"};
      if constexpr (requires (NE const & ne) { ne.steps(); }) {
         fieldNames.insert("steps");
      }
      forEachProperty<NE>([&](QMetaProperty const & property) {
         auto toKeep   = makeObject<NE>("Merging Test");
         auto toRemove = makeObject<NE>("Merging Test");
         ObjectStoreWrapper::insert(toKeep  );
         ObjectStoreWrapper::insert(toRemove);
         if (!change(*toRemove, property)) {
            return;
         }
         problems.addTested();
         QList<std::shared_ptr<NE>> const items{toKeep, toRemove};
         QList<NamedEntityMerge::Choice> choices;
         for (NamedEntityMerge::Field const & field : NamedEntityMerge::fieldsThatDiffer(items)) {
            choices.append({.propertyName = field.propertyName, .item = 1});
            fieldNames.insert(**field.propertyName);
         }
         if (choices.isEmpty()) {
            problems.add(fullName<NE>(property), "difference would not be shown to the user when merging");
            return;
         }
         if (!NamedEntityMerge::merge(items, choices)) {
            problems.add(fullName<NE>(property), "merge failed");
            return;
         }
         checkSameProperties(*toRemove, *toKeep, property, problems);
         return;
      });
      if (fieldNames.size() != NamedEntityMerge::numFieldsCompared<NE>()) {
         problems.add(
            NE::staticMetaObject.className(),
            QString{"numFieldsCompared is %1, but should be %2: %3"}.arg(NamedEntityMerge::numFieldsCompared<NE>()).arg(
               fieldNames.size()
            ).arg(QStringList{fieldNames.cbegin(), fieldNames.cend()}.join(", "))
         );
      }
      return;
   }

   template<class NE> void checkCopying(Problems & problems) {
      forEachProperty<NE>([&](QMetaProperty const & property) {
         auto original = makeObject<NE>("Copying Test");
         if (!change(*original, property)) {
            return;
         }
         problems.addTested();
         NE const copy{*original};
         checkSameProperties(*original, copy, property, problems);
         return;
      });
      return;
   }

   template<class NE> void checkDatabase(Problems & problems) {
      std::vector<std::pair<QMetaProperty, std::shared_ptr<NE>>> changedObjects;
      forEachProperty<NE>([&](QMetaProperty const & property) {
         auto object = makeObject<NE>(QString{"Database Test %1"}.arg(property.name()));
         ObjectStoreWrapper::insert(object);
         if (change(*object, property)) {
            changedObjects.emplace_back(property, object);
         }
         return;
      });

      ObjectStoreTyped<NE> & objectStore = ObjectStoreTyped<NE>::getInstance();
      objectStore.reloadAll();
      for (auto const & [property, object] : changedObjects) {
         auto const reloadedObject = objectStore.getById(object->key());
         if (!reloadedObject || reloadedObject == object) {
            problems.add(fullName<NE>(property), "object was not read back from database");
            continue;
         }
         problems.addTested();
         checkSameProperties(*object, *reloadedObject, property, problems);
      }
      return;
   }

   //! \brief Lets us use the same code for testing dotBeer and BeerJSON
   //! @{
   struct DotBeerFormat {
      static constexpr char const * name = "dotBeer";
      template<class NE> static bool write(NE const & object, QFile & file, QTextStream & message) {
         DotBeer::Exporter exporter{file, message};
         if constexpr (std::same_as<NE, Recipe>) {
            // In dotBeer, a recipe has references to its ingredients etc, so they need to be in the file too
            addIngredients(exporter, object.fermentableAdditions());
            addIngredients(exporter, object.        hopAdditions());
            addIngredients(exporter, object.       miscAdditions());
            addIngredients(exporter, object.      yeastAdditions());
            if (object.boil        ()) { exporter.add("", QList<Boil         const *>{object.boil        ().get()}); }
            if (object.fermentation()) { exporter.add("", QList<Fermentation const *>{object.fermentation().get()}); }
         }
         exporter.add("", QList<NE const *>{&object});
         return exporter.close();
      }
      static bool read(QString const & filePath, QTextStream & message) {
         return DotBeer::import("", filePath, message);
      }
   private:
      template<class RA> static void addIngredients(DotBeer::Exporter & exporter, QList<std::shared_ptr<RA>> const & additions) {
         for (auto const & addition : additions) {
            exporter.add("", QList<typename RA::IngredientClassType const *>{addition->ingredientRaw()});
         }
         return;
      }
   };
   struct BeerJsonFormat {
      static constexpr char const * name = "BeerJSON";
      template<class NE> static bool write(NE const & object, QFile & file, QTextStream & message) {
         BeerJson::Exporter exporter{file, message};
         exporter.add(QList<NE const *>{&object});
         return exporter.close();
      }
      static bool read(QString const & filePath, QTextStream & message) {
         return BeerJson::import("", filePath, message);
      }
   };
   //! @}

   /**
    * \brief Export \c original to a file, change its name in the file so that it does not get treated as a duplicate,
    *        and read it back in.
    *
    * \param original
    * \param rereadName What to call the version we read back in
    * \param message OUT Description of what went wrong, if anything
    *
    * \return What we read back in, or \c nullptr if there was a problem
    */
   template<class Format, class NE> std::shared_ptr<NE> exportAndReread(NE const & original,
                                                                       QString const & rereadName,
                                                                       QString & message) {
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath("modelPropertyRoundTrip.json");
      QTextStream messageAsStream{&message};
      {
         QFile file{filePath};
         if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || !Format::write(original, file, messageAsStream)) {
            messageAsStream << "(export failed)";
            return nullptr;
         }
      }

      {
         QFile file{filePath};
         if (!file.open(QIODevice::ReadWrite)) {
            messageAsStream << "(could not re-open exported file)";
            return nullptr;
         }
         QString const contents = QString::fromUtf8(file.readAll()).replace(original.name(), rereadName);
         file.resize(0);
         file.write(contents.toUtf8());
      }

      if (!Format::read(filePath, messageAsStream)) {
         messageAsStream << "(import failed)";
         return nullptr;
      }
      return UnitTests::findByName<NE>(rereadName);
   }

   template<class Format, class NE> QString roundTripName(QMetaProperty const & property) {
      return QString{"%1 %2 %3"}.arg(Format::name, NE::staticMetaObject.className(), property.name());
   }

   template<class Format, class NE> void checkRoundTrip(Problems & problems) {
      forEachProperty<NE>([&](QMetaProperty const & property) {
         auto original = makeObject<NE>("Written " + roundTripName<Format, NE>(property));
         if (!change(*original, property)) {
            return;
         }
         ObjectStoreWrapper::insert(original);
         problems.addTested();

         QString message;
         auto const reread = exportAndReread<Format>(*original,
                                                     "Reread " + roundTripName<Format, NE>(property),
                                                     message);
         if (!reread) {
            problems.add(fullName<NE>(property), QString{"was not read back in: %1"}.arg(message));
            return;
         }
         checkSameProperties(*original, *reread, property, problems);
         return;
      });
      return;
   }

   /**
    * \brief As \c checkRoundTrip, but for things that only exist as part of something else, eg \c MashStep
    *
    * \param addNewItem Function to create an item and add it to the supplied owner
    * \param getItems   Function to get all the items from the owner
    */
   template<class Format, class Owner, class Item> void checkOwnedRoundTrip(
      Problems & problems,
      std::function<std::shared_ptr<Item>       (Owner       & owner)> const & addNewItem,
      std::function<QList<std::shared_ptr<Item>>(Owner const & owner)> const & getItems
   ) {
      forEachProperty<Item>([&](QMetaProperty const & property) {
         auto owner = makeObject<Owner>("Written " + roundTripName<Format, Item>(property));
         ObjectStoreWrapper::insert(owner);
         auto original = addNewItem(*owner);
         if (!change(*original, property)) {
            return;
         }
         problems.addTested();

         QString message;
         auto const rereadOwner = exportAndReread<Format>(*owner,
                                                          "Reread " + roundTripName<Format, Item>(property),
                                                          message);
         if (!rereadOwner || getItems(*rereadOwner).size() != 1) {
            problems.add(fullName<Item>(property), QString{"was not read back in: %1"}.arg(message));
            return;
         }
         checkSameProperties(*original, *getItems(*rereadOwner).first(), property, problems);
         return;
      });
      return;
   }

   template<class Format, class Owner, class Step> void checkStepRoundTrip(Problems & problems) {
      checkOwnedRoundTrip<Format, Owner, Step>(
         problems,
         [](Owner & owner) {
            auto step = std::make_shared<Step>("Round Trip Test Step");
            step->setStepTime_mins(30.0);
            step->setStartTemp_c(20.0);
            return owner.add(step);
         },
         [](Owner const & owner) { return owner.steps(); }
      );
      return;
   }

   template<class Format, class RA> void checkAdditionRoundTrip(
      Problems & problems,
      QList<std::shared_ptr<RA>> (Recipe::*getAdditions)() const
   ) {
      checkOwnedRoundTrip<Format, Recipe, RA>(
         problems,
         [](Recipe & recipe) {
            auto ingredient = makeObject<typename RA::IngredientClassType>("Round Trip Test Ingredient");
            ObjectStoreWrapper::insert(ingredient);
            auto addition = std::make_shared<RA>(recipe, *ingredient);
            return recipe.addAddition(addition);
         },
         [getAdditions](Recipe const & recipe) { return (recipe.*getAdditions)(); }
      );
      return;
   }

   template<class Format> QStringList checkRoundTripForAll(QSet<QString> const & exceptions) {
      Problems problems{exceptions};
      checkRoundTrip<Format, Boil        >(problems);
      checkRoundTrip<Format, Equipment   >(problems);
      checkRoundTrip<Format, Fermentable >(problems);
      checkRoundTrip<Format, Fermentation>(problems);
      checkRoundTrip<Format, Hop         >(problems);
      checkRoundTrip<Format, Mash        >(problems);
      checkRoundTrip<Format, Misc        >(problems);
      checkRoundTrip<Format, Recipe      >(problems);
      checkRoundTrip<Format, Style       >(problems);
      checkRoundTrip<Format, Water       >(problems);
      checkRoundTrip<Format, Yeast       >(problems);
      return problems.descriptions();
   }
}

ModelPropertyTests::ModelPropertyTests() = default;

ModelPropertyTests::~ModelPropertyTests() = default;

void ModelPropertyTests::testComparison() {
   Problems problems{notCompared};
   checkComparison<Boil                    >(problems);
   checkComparison<BoilStep                >(problems);
   checkComparison<Equipment               >(problems);
   checkComparison<Fermentable             >(problems);
   checkComparison<Fermentation            >(problems);
   checkComparison<FermentationStep        >(problems);
   checkComparison<Hop                     >(problems);
   checkComparison<Mash                    >(problems);
   checkComparison<MashStep                >(problems);
   checkComparison<Misc                    >(problems);
   checkComparison<Recipe                  >(problems);
   checkComparison<RecipeAdditionFermentable>(problems);
   checkComparison<RecipeAdditionHop       >(problems);
   checkComparison<RecipeAdditionMisc      >(problems);
   checkComparison<RecipeAdditionYeast     >(problems);
   checkComparison<StockPurchaseFermentable>(problems);
   checkComparison<StockPurchaseHop        >(problems);
   checkComparison<StockPurchaseMisc       >(problems);
   checkComparison<StockPurchaseYeast      >(problems);
   checkComparison<Style                   >(problems);
   checkComparison<Water                   >(problems);
   checkComparison<Yeast                   >(problems);
   QVERIFY(UnitTests::noProblems(problems.descriptions()));

   //
   // The rest of this function covers a couple of things about comparing recipes that the code above does not
   //
   auto salt = std::make_shared<Misc>("Comparison Test Salt");
   auto acid = std::make_shared<Misc>("Comparison Test Acid");
   ObjectStoreWrapper::insert(salt);
   ObjectStoreWrapper::insert(acid);
   auto makeRecipe = [&](Measurement::PhysicalQuantity const acidMeasure) {
      auto recipe = std::make_shared<Recipe>("Comparison Test Recipe");
      ObjectStoreWrapper::insert(recipe);
      auto addMisc = [&recipe](Misc & misc, Measurement::PhysicalQuantity const measure) {
         auto addition = std::make_shared<RecipeAdditionMisc>("Comparison Test Addition");
         addition->setMisc(&misc);
         // The name of an addition should not matter, so we make it different each time
         static int counter = 0;
         addition->setName(QString{"Comparison Test Addition %1"}.arg(++counter));
         addition->setStage(RecipeAddition::Stage::Mash);
         addition->setMeasure(measure);
         addition->setQuantity(0.002);
         recipe->addAddition(addition);
         return;
      };
      addMisc(*salt, Measurement::PhysicalQuantity::Mass);
      addMisc(*acid, acidMeasure);
      return recipe;
   };
   auto const recipe = makeRecipe(Measurement::PhysicalQuantity::Volume);
   QCOMPARE(recipe->miscAdditions().size(), 2);
   //
   // A mass and a volume can't be put in order, but this should not affect whether two recipes are the same.  The order in
   // which we get the additions back from the recipe is random, so we need to do this a few times to be sure of finding
   // any problem.
   //
   for (int ii = 0; ii < 20; ++ii) {
      QVERIFY2(*recipe == *makeRecipe(Measurement::PhysicalQuantity::Volume), "Recipes should be equal");
   }
   QVERIFY2(!(*recipe == *makeRecipe(Measurement::PhysicalQuantity::Mass)),
            "Recipes with different additions should not be equal");

   auto const differentFermentation = makeRecipe(Measurement::PhysicalQuantity::Volume);
   auto fermentation = std::make_shared<Fermentation>("Comparison Test Fermentation");
   ObjectStoreWrapper::insert(fermentation);
   differentFermentation->setFermentation(fermentation);
   QVERIFY2(!(*recipe == *differentFermentation), "Recipes with different fermentations should not be equal");
   return;
}

void ModelPropertyTests::testMerging() {
   Problems problems{{}};
   checkMerging<Boil        >(problems);
   checkMerging<Equipment   >(problems);
   checkMerging<Fermentable >(problems);
   checkMerging<Fermentation>(problems);
   checkMerging<Hop         >(problems);
   checkMerging<Mash        >(problems);
   checkMerging<Misc        >(problems);
   checkMerging<Style       >(problems);
   checkMerging<Water       >(problems);
   checkMerging<Yeast       >(problems);
   QVERIFY(UnitTests::noProblems(problems.descriptions()));
   return;
}

void ModelPropertyTests::testCopying() {
   Problems problems{notCopied};
   checkCopying<Boil                    >(problems);
   checkCopying<BoilStep                >(problems);
   checkCopying<Equipment               >(problems);
   checkCopying<Fermentable             >(problems);
   checkCopying<Fermentation            >(problems);
   checkCopying<FermentationStep        >(problems);
   checkCopying<Hop                     >(problems);
   checkCopying<Mash                    >(problems);
   checkCopying<MashStep                >(problems);
   checkCopying<Misc                    >(problems);
   checkCopying<Recipe                  >(problems);
   checkCopying<RecipeAdditionFermentable>(problems);
   checkCopying<RecipeAdditionHop       >(problems);
   checkCopying<RecipeAdditionMisc      >(problems);
   checkCopying<RecipeAdditionYeast     >(problems);
   checkCopying<StockPurchaseFermentable>(problems);
   checkCopying<StockPurchaseHop        >(problems);
   checkCopying<StockPurchaseMisc       >(problems);
   checkCopying<StockPurchaseYeast      >(problems);
   checkCopying<Style                   >(problems);
   checkCopying<Water                   >(problems);
   checkCopying<Yeast                   >(problems);
   QVERIFY(UnitTests::noProblems(problems.descriptions()));
   return;
}

void ModelPropertyTests::testDatabase() {
   // Steps, additions and stock purchases are not included here as they can't be stored without their owner etc
   Problems problems{{}};
   checkDatabase<Boil        >(problems);
   checkDatabase<Equipment   >(problems);
   checkDatabase<Fermentable >(problems);
   checkDatabase<Fermentation>(problems);
   checkDatabase<Hop         >(problems);
   checkDatabase<Mash        >(problems);
   checkDatabase<Misc        >(problems);
   checkDatabase<Recipe      >(problems);
   checkDatabase<Style       >(problems);
   checkDatabase<Water       >(problems);
   checkDatabase<Yeast       >(problems);
   QVERIFY(UnitTests::noProblems(problems.descriptions()));
   return;
}

void ModelPropertyTests::testDotBeerRoundTrip() {
   QVERIFY(UnitTests::noProblems(checkRoundTripForAll<DotBeerFormat>(notInDotBeer)));

   //
   // We are also interested in the things that are inside mashes, recipes, etc.  (We don't do this for BeerJSON, as the
   // differences from our model are bigger there.)
   //
   Problems problems{notInDotBeerForOwned};
   checkStepRoundTrip<DotBeerFormat, Mash        , MashStep        >(problems);
   checkStepRoundTrip<DotBeerFormat, Boil        , BoilStep        >(problems);
   checkStepRoundTrip<DotBeerFormat, Fermentation, FermentationStep>(problems);
   checkAdditionRoundTrip<DotBeerFormat>(problems, &Recipe::fermentableAdditions);
   checkAdditionRoundTrip<DotBeerFormat>(problems, &Recipe::        hopAdditions);
   checkAdditionRoundTrip<DotBeerFormat>(problems, &Recipe::       miscAdditions);
   checkAdditionRoundTrip<DotBeerFormat>(problems, &Recipe::      yeastAdditions);
   checkOwnedRoundTrip<DotBeerFormat, Recipe, BrewLog>(
      problems,
      [](Recipe & recipe) {
         auto brewLog = std::make_shared<BrewLog>(recipe);
         brewLog->populateNote(&recipe);
         recipe.setBrewLogs({brewLog});
         return brewLog;
      },
      [](Recipe const & recipe) { return recipe.brewLogs(); }
   );
   QVERIFY(UnitTests::noProblems(problems.descriptions()));
   return;
}

void ModelPropertyTests::testBeerJsonRoundTrip() {
   QVERIFY(UnitTests::noProblems(checkRoundTripForAll<BeerJsonFormat>(notInBeerJson)));
   return;
}