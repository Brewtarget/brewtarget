/*======================================================================================================================
 * unitTests/SerializationTests.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Matt Young <mfsy@yahoo.com>
 *   • Rodrigo F Andreoli <rodrigoandriollo@gmail.com>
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
#include "unitTests/SerializationTests.h"

#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <sstream>

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QString>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTextStream>
#include <QtTest/QtTest>

#include <boost/json.hpp>

#include "config.h"
#include "database/BtSqlQuery.h"
#include "database/Database.h"
#include "database/DefaultContentLoader.h"
#include "database/ObjectStoreWrapper.h"
#include "measurement/Unit.h"
#include "model/Boil.h"
#include "model/BoilStep.h"
#include "model/BrewLog.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Fermentation.h"
#include "model/FermentationStep.h"
#include "model/Folder.h"
#include "model/Hop.h"
#include "model/Instruction.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Misc.h"
#include "model/RecipeAdditionMisc.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionYeast.h"
#include "model/RecipeUtils.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/StockUseIngredient.h"
#include "model/Style.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "serialization/NullSentinel.h"
#include "serialization/json/beerJson/BeerJson.h"
#include "serialization/json/dotBeer/DotBeer.h"
#include "serialization/json/JsonUtils.h"
#include "serialization/xml/BeerXml.h"
#include "unitTests/TestData.h"
#include "unitTests/TestEnvironment.h"
#include "unitTests/TestRegistry.h"
#include "utils/FuzzyCompare.h"
#include "utils/OptionalHelpers.h"

REGISTER_TEST_CLASS(SerializationTests)

namespace {
   using UnitTests::fuzzyComp;

   bool importDotBeerFile(QString const & filePath, QString & message) {
      QString userMessage;
      QTextStream userMessageAsStream{&userMessage};
      bool const result = DotBeer::import("", filePath, userMessageAsStream);
      userMessageAsStream.flush();
      message = userMessage;
      return result;
   }

   //! \brief Create a brew log for the supplied recipe, the same way MainWindow does
   std::shared_ptr<BrewLog> makeBrewLog(Recipe & recipe, QString const & name) {
      auto brewLog = std::make_shared<BrewLog>(recipe);
      brewLog->populateNote(&recipe);
      brewLog->setName(name);
      ObjectStoreWrapper::insert(brewLog);
      return brewLog;
   }

   //
   // Our model allows either end of a range to be set without the other, but both dotBeer and BeerJSON require both
   // ends.  These are the names of objects with half-set ranges that addHalfSetRanges() creates.
   //
   QString const halfRangeHopName  {"Test Hop With Only Alpha Min"   };
   QString const halfRangeYeastName{"Test Yeast With Only Min Temp"  };
   QString const halfRangeStyleName{"Test Style With Only ABV Max"   };

   void addHalfSetRanges() {
      auto hop = std::make_shared<Hop>(halfRangeHopName);
      hop->setAlpha_pct(5.0);
      hop->setAlphaMin_pct(4.0);
      ObjectStoreWrapper::insert(hop);

      auto yeast = std::make_shared<Yeast>(halfRangeYeastName);
      yeast->setMinTemperature_c(15.0);
      yeast->setAttenuationMin_pct(70.0);
      yeast->setAttenuationMax_pct(80.0);
      ObjectStoreWrapper::insert(yeast);

      auto style = std::make_shared<Style>(halfRangeStyleName);
      style->setCategory("Test");
      style->setStyleGuide("Test");
      style->setAbvMax_pct(6.0);
      ObjectStoreWrapper::insert(style);
      return;
   }

   //! \brief Find the record with the given name in the given top-level list of an exported file
   boost::json::object const * findExported(boost::json::object const & root,
                                            char const * const listName,
                                            QString const & name) {
      for (auto const & record : root.at(listName).as_array()) {
         if (record.at("name").as_string() == name.toStdString()) {
            return &record.as_object();
         }
      }
      return nullptr;
   }

   //! \brief The exported record named \c name, or a message saying it is missing
   boost::json::object const * exportedNamed(boost::json::object const & root,
                                             char const * const listName,
                                             QString const & name,
                                             QString & error) {
      if (!root.contains(listName)) {
         error = QString{"Missing list %1"}.arg(listName);
         return nullptr;
      }
      auto const * const record = findExported(root, listName, name);
      if (!record) {
         error = QString{"%1 not exported"}.arg(name);
      }
      return record;
   }

   //! \brief Check one BeerJSON or dotBeer document exported from the empty-optional fixture
   QString checkOmitEmptyJson(boost::json::object const & root,
                               char const * const hopListName,
                               char const * const miscListName) {
      QString error;
      auto const * const hopWithNotes = exportedNamed(root, hopListName, "Hop With Real Notes", error);
      if (!hopWithNotes) {
         return error;
      }
      if (!hopWithNotes->contains("notes") || hopWithNotes->at("notes").as_string() != "kept hop note") {
         return "Hop notes that are set were not written";
      }
      auto const * const hopBlank = exportedNamed(root, hopListName, "Hop With Blank Notes", error);
      if (!hopBlank) {
         return error;
      }
      if (hopBlank->contains("notes")) {
         return "Blank hop notes were written";
      }
      auto const * const hopWhitespace = exportedNamed(root, hopListName, "Hop With Whitespace Notes", error);
      if (!hopWhitespace) {
         return error;
      }
      if (hopWhitespace->contains("notes")) {
         return "Whitespace-only hop notes were written";
      }
      auto const * const hopWithoutName = exportedNamed(root, hopListName, "", error);
      if (!hopWithoutName) {
         return "Hop with a blank name was not exported";
      }
      if (!hopWithoutName->contains("name") || hopWithoutName->at("name").as_string() != "") {
         return "Blank required name was not written";
      }

      auto const * const unrated = exportedNamed(root, "recipes", "Unrated Empty Optionals", error);
      if (!unrated) {
         return error;
      }
      if (unrated->contains("notes") || unrated->contains("coauthor")) {
         return "Unset recipe notes or coauthor were written";
      }
      // taste/notes is always written, and, when taste is present, rating is required, so an unset rating is written
      // as its null sentinel (0).
      if (!unrated->contains("taste")) {
         return "Taste was omitted when the rating is unset and the notes are blank";
      }
      auto const & unratedTaste = unrated->at("taste").as_object();
      if (!unratedTaste.contains("notes") || unratedTaste.at("notes").as_string() != "" ||
          !unratedTaste.contains("rating") || unratedTaste.at("rating").to_number<double>() != 0.0) {
         return "Taste with a blank notes and unset rating was not written as notes \"\" and rating 0";
      }
      if (!unrated->contains("author") || unrated->at("author").as_string() != "") {
         return "Blank author was not written";
      }
      if (!unrated->contains("ingredients")) {
         return "Recipe ingredients were not written";
      }
      auto const & unratedIngredients = unrated->at("ingredients").as_object();
      if (unratedIngredients.contains("hop_additions")) {
         return "Empty hop additions were written";
      }
      if (!unratedIngredients.contains("fermentable_additions") ||
          !unratedIngredients.at("fermentable_additions").as_array().empty()) {
         return "Empty fermentable additions were not written";
      }
      if (!unratedIngredients.contains(miscListName) ||
          unratedIngredients.at(miscListName).as_array().size() != 1) {
         return "Non-empty misc additions were not written";
      }

      auto const * const rated = exportedNamed(root, "recipes", "Rated With Blank Taste Notes", error);
      if (!rated) {
         return error;
      }
      if (rated->contains("notes")) {
         return "Whitespace-only recipe notes were written";
      }
      if (!rated->contains("taste")) {
         return "Taste was omitted when a rating is set";
      }
      auto const & ratedTaste = rated->at("taste").as_object();
      if (!ratedTaste.contains("notes") || ratedTaste.at("notes").as_string() != "" ||
          !ratedTaste.contains("rating") || ratedTaste.at("rating").to_number<double>() != 35.0) {
         return "Taste with a rating and blank notes was not written as notes \"\" and rating 35";
      }

      auto const * const noted = exportedNamed(root, "recipes", "Noted With Unset Rating", error);
      if (!noted) {
         return error;
      }
      if (!noted->contains("taste")) {
         return "Taste was omitted when notes are set";
      }
      auto const & notedTaste = noted->at("taste").as_object();
      if (!notedTaste.contains("notes") || notedTaste.at("notes").as_string() != "clean" ||
          !notedTaste.contains("rating") || notedTaste.at("rating").to_number<double>() != 0.0) {
         return "Taste with notes and an unset rating was not written as notes and rating 0";
      }
      return {};
   }

   //! \brief The <\c recordTag> element whose NAME is \c name
   QString namedXmlRecord(QString const & xml, QString const & recordTag, QString const & name) {
      QString const nameMarker = QString{"<NAME>%1</NAME>"}.arg(name);
      int const nameAt = xml.indexOf(nameMarker);
      if (nameAt < 0) {
         return {};
      }
      QString const open = QString{"<%1>"}.arg(recordTag);
      QString const close = QString{"</%1>"}.arg(recordTag);
      int const start = xml.lastIndexOf(open, nameAt);
      int const end = xml.indexOf(close, nameAt);
      if (start < 0 || end < 0) {
         return {};
      }
      return xml.mid(start, end + close.size() - start);
   }
}

class SerializationTests::impl {
public:
   impl() = default;
   ~impl() = default;

   //! Set to \c false if other test classes have already put things in the database
   bool m_databaseInitiallyEmpty = true;
};

SerializationTests::SerializationTests() : UnitTests::TestClassBase(), pimpl{std::make_unique<impl>()} {
   return;
}

SerializationTests::~SerializationTests() = default;

void SerializationTests::initTestClass() {
   this->pimpl->m_databaseInitiallyEmpty = ObjectStoreWrapper::getAllRaw<Recipe>().isEmpty();
   QString errorMessage;
   QVERIFY2(UnitTests::importDotBeerExamples(errorMessage), qPrintable(errorMessage));
   return;
}

void SerializationTests::testDotBeerImportedRecipeCalcs() {
   //
   // Check that calculated values on an imported Recipe are right, ie were worked out once all its ingredients were
   // there, rather than (as used to happen) when it was first stored in the database without them.  These are just
   // sanity checks -- the file says OG 1.052 and 38 IBUs, but we don't expect Recipe's calculations to match exactly.
   //
   {
      auto const recipe = ObjectStoreWrapper::findFirstMatching<Recipe>(
         [](std::shared_ptr<Recipe> rec) { return rec->name() == "Cascade Pale Ale"; }
      );
      QVERIFY2(recipe, "Could not find Cascade Pale Ale recipe");
      qInfo() << Q_FUNC_INFO << "Cascade Pale Ale: OG" << recipe->og() << ", IBU" << recipe->IBU();
      QVERIFY2(recipe->og() > 1.040 && recipe->og() < 1.065, "Wrong OG for imported recipe");
      QVERIFY2(recipe->IBU() > 10.0                        , "Wrong IBU for imported recipe");
   }
   //
   // These recipes have, respectively, a boil with no pre-boil size and no boil at all.  Boil gravity used to come out
   // at 2.33 SG in such cases, which gave near-zero IBUs.
   //
   for (QString const recipeName : {"Cold Crash Pils", "Cascade SMaSH"}) {
      auto const recipe = ObjectStoreWrapper::findFirstMatching<Recipe>(
         [&recipeName](std::shared_ptr<Recipe> rec) { return rec->name() == recipeName; }
      );
      QVERIFY2(recipe, qPrintable(QString{"Could not find %1 recipe"}.arg(recipeName)));
      qInfo() << Q_FUNC_INFO << recipeName << ": boil gravity" << recipe->boilGrav() << ", IBU" << recipe->IBU();
      QVERIFY2(recipe->boilGrav() > 1.01 && recipe->boilGrav() < 1.1, qPrintable(QString{"Wrong boil gravity for %1"}.arg(recipeName)));
      QVERIFY2(recipe->IBU() > 5.0, qPrintable(QString{"Wrong IBU for %1"}.arg(recipeName)));
   }
   return;
}

void SerializationTests::testDotBeerAdditionStepCorrection() {
   //
   // AdditionStepOutOfRange.beer has a mash addition for step 3 of a 1-step mash and a culture addition for step 2 of
   // a fermentation that doesn't exist.  We accept the file, but correct the steps.
   //
   auto const recipe = ObjectStoreWrapper::findFirstMatching<Recipe>(
      [](std::shared_ptr<Recipe> rec) { return rec->name() == "Step Confusion"; }
   );
   QVERIFY2(recipe, "Could not find Step Confusion recipe");
   auto const fermentableAdditions = recipe->fermentableAdditions();
   QVERIFY(fermentableAdditions.size() == 1);
   QVERIFY2(fermentableAdditions.first()->step() == 1, "Mash addition step not corrected");
   auto const yeastAdditions = recipe->yeastAdditions();
   QVERIFY(yeastAdditions.size() == 1);
   QVERIFY2(!yeastAdditions.first()->step(), "Fermentation addition step not unset");
   return;
}

void SerializationTests::testBrewLogCalcs() {
   //
   // Check brew log calculations don't give nonsense (or NaN) when gravities have not all been measured
   //
   auto const recipe = ObjectStoreWrapper::findFirstMatching<Recipe>(
      [](std::shared_ptr<Recipe> rec) { return rec->name() == "Cascade Pale Ale"; }
   );
   QVERIFY(recipe);
   auto brewLog = makeBrewLog(*recipe, "Test Brew Log");

   // populateNote pre-fills measured values with expected ones, so clear them to simulate "not yet measured"
   brewLog->setMeasuredOriginalGravity_sg(0.0);
   brewLog->setMeasuredFinalGravity_sg(0.0);

   // FG before OG
   brewLog->setMeasuredFinalGravity_sg(1.010);
   QVERIFY2(std::isfinite(brewLog->computedAlcoholByVolume_pct()) && brewLog->computedAlcoholByVolume_pct() == 0.0,
            "ABV should be 0 until OG measured");
   QVERIFY2(std::isfinite(brewLog->computedAttenuation_pct()) && brewLog->computedAttenuation_pct() == 0.0,
            "Attenuation should be 0 until OG measured");
   brewLog->setMeasuredFinalGravity_sg(0.0);

   // OG but no FG
   brewLog->setMeasuredVolumeIntoFv_l(21.0);
   brewLog->setMeasuredOriginalGravity_sg(1.050);
   QVERIFY2(brewLog->computedAlcoholByVolume_pct() == 0.0, "ABV should be 0 until FG measured");
   QVERIFY2(brewLog->computedAttenuation_pct()     == 0.0, "Attenuation should be 0 until FG measured");
   qInfo() << Q_FUNC_INFO << "Brewhouse efficiency" << brewLog->computedBrewhouseEfficiency_pct();
   QVERIFY2(brewLog->computedBrewhouseEfficiency_pct() > 40.0 && brewLog->computedBrewhouseEfficiency_pct() < 100.0,
            "Wrong brewhouse efficiency");

   // Both
   brewLog->setMeasuredFinalGravity_sg(1.010);
   qInfo() <<
      Q_FUNC_INFO << "ABV" << brewLog->computedAlcoholByVolume_pct() << ", attenuation" <<
      brewLog->computedAttenuation_pct();
   QVERIFY2(fuzzyComp(brewLog->computedAlcoholByVolume_pct(),  5.25, 0.2), "Wrong ABV");
   QVERIFY2(fuzzyComp(brewLog->computedAttenuation_pct()    , 80.0 , 0.1), "Wrong attenuation");

   // FG more than OG must be a mistake, so we shouldn't get negative results.  (If we did, then we wouldn't be able to
   // read back in a dotBeer file containing the brew log.)
   brewLog->setMeasuredFinalGravity_sg(1.055);
   QVERIFY2(brewLog->computedAlcoholByVolume_pct() == 0.0, "ABV should be 0 if FG more than OG");
   QVERIFY2(brewLog->computedAttenuation_pct()     == 0.0, "Attenuation should be 0 if FG more than OG");
   brewLog->setMeasuredFinalGravity_sg(1.010);
   return;
}

void SerializationTests::testDotBeerVersionHandling() {
   //
   // Check we give a helpful message for files written with a newer version of dotBeer than we support.  A file from a
   // newer minor version can still be read if it doesn't use anything we don't know about; a newer major version can't.
   //
   auto writeMinimalFile = [](QString const & fileName, QString const & version, QString const & extra) {
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath(fileName);
      QFile file{filePath};
      if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
         file.write(
            QString{"{\"DotBeer\": {\"version\": \"%1\", \"output_by\": \"Test\", "
                    "\"timestamp\": \"2026-10-24T10:00:00Z\"%2}}"}.arg(version).arg(extra).toUtf8()
         );
      }
      return filePath;
   };
   QString const hops{
      ", \"hops\": [{\"name\": \"Version Test Hop\", \"alpha_acid\": {\"unit\": \"%\", \"value\": 5.0}}]"
   };
   QString message;
   QVERIFY2(importDotBeerFile(writeMinimalFile("newerMinor.beer", "1.9.0", hops), message),
            qPrintable(QString{"Failed to read file from newer minor version: %1"}.arg(message)));
   QVERIFY2(!importDotBeerFile(writeMinimalFile("newerMajor.beer", "2.0.0", hops), message),
            "Should not read file from newer major version");
   QVERIFY2(message.contains("1.3.0") && message.contains("2.0.0"), qPrintable(message));
   QVERIFY2(!importDotBeerFile(writeMinimalFile("newerMinorUnknownField.beer",
                                         "1.9.0",
                                         hops + ", \"some_future_field\": true"),
                        message),
            "Should not read file with unknown field");
   QVERIFY2(message.contains("1.9.0"), qPrintable(message));
   return;
}

void SerializationTests::testDotBeerExport() {
   //
   // Add some things that are possible with our internal data structures, but which used to give an invalid dotBeer
   // file on export -- ie things that should be cleaned up for export.
   //
   {
      // We don't want the changes below to create new versions of Recipes
      RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

      // grain_group is only allowed for grains
      auto sugar = std::make_shared<Fermentable>();
      sugar->setName("Test Sugar With Leftover Grain Group");
      sugar->setType(Fermentable::Type::Grain);
      sugar->setGrainGroup(Fermentable::GrainGroup::Base);
      sugar->setType(Fermentable::Type::Sugar);
      sugar->setFineGrindYield_pct(100.0);
      sugar->setColor_srm(0.0);
      ObjectStoreWrapper::insert(sugar);
      QVERIFY2(!sugar->grainGroup(), "Grain group should not be returned for non-grain");

      // Water agents must have a water agent type
      auto untypedWaterAgent = std::make_shared<Misc>();
      untypedWaterAgent->setName("Test Water Agent Without Type");
      untypedWaterAgent->setType(Misc::Type::WaterAgent);
      ObjectStoreWrapper::insert(untypedWaterAgent);

      // Percent acid is allowed for "other" water agents (and needs to be kept)
      auto otherAcid = std::make_shared<Misc>();
      otherAcid->setName("Test Other Acid");
      otherAcid->setType(Misc::Type::WaterAgent);
      otherAcid->setWaterAgentType(Misc::WaterAgentType::Other);
      otherAcid->setWaterAgentPercentAcid(40.0);
      ObjectStoreWrapper::insert(otherAcid);
      QVERIFY2(otherAcid->waterAgentPercentAcid() && fuzzyComp(*otherAcid->waterAgentPercentAcid(), 40.0, 0.001),
               "Percent acid lost for Other water agent");

      // BrewLog::calculateActualABV_pct sets NaN if FG is not less than OG (eg if neither has been measured yet)
      auto const nanRecipe = UnitTests::findByName<Recipe>("Cascade Pale Ale");
      QVERIFY(nanRecipe);
      auto const nanBrewLog = makeBrewLog(*nanRecipe, "Test Brew Log With NaN ABV");
      nanBrewLog->setComputedAlcoholByVolume_pct(std::numeric_limits<double>::quiet_NaN());

      // Calculated efficiencies can be more than 100%, eg if there was an error in measuring gravity or volume
      nanBrewLog->setComputedBrewhouseEfficiency_pct(104.5);
      nanBrewLog->setComputedGrainToKettleEfficiency_pct(103.5);

      // Wort clarity (expected on the recipe, measured on the brew log) and krausen handling (on the fermentation) were
      // added in dotBeer 1.1.0
      nanRecipe->setWortClarity(Measurement::Qualitative::WortClarity::Cloudy);
      nanBrewLog->setMeasuredWortClarity(Measurement::Qualitative::WortClarity::VeryCloudy);
      auto blowOff = std::make_shared<Fermentation>("Test Fermentation With Krausen Blown Off");
      blowOff->setKrausenHandling(Fermentation::KrausenHandling::BlownOffVigorousFermentation);
      ObjectStoreWrapper::insert(blowOff);
      auto blowOffStep = std::make_shared<FermentationStep>("Primary");
      blowOffStep->setStartTemp_c(19.0);
      blowOff->add(blowOffStep);

      // Optional vessels with zero volume are treated as not present, so their other attributes are not kept
      auto vessels = std::make_shared<Equipment>("Test Equipment With Unused Lauter Tun");
      vessels->setKettleBoilSize_l(30.0);
      vessels->setHltVolume_l(40.0);
      vessels->setHltNotes("Real HLT");
      vessels->setLauterTunVolume_l(0.0);
      vessels->setLauterTunDeadspaceLoss_l(2.0);
      vessels->setLauterTunNotes("Leftover notes");
      vessels->setLauterTunType("Leftover type");
      // Hop absorption (added in dotBeer 1.2.0): we set the pellet rate but leave the leaf rate unset
      vessels->setHopAbsorptionPellet_LKg(6.5);
      ObjectStoreWrapper::insert(vessels);
      // Ditto packaging vessel.  (We check below that the export omits both, because their volumes are 0, even
      // though we haven't called Equipment::clearUnusedOptionalVessels.)
      vessels->setPackagingVesselVolume_l(0.0);
      vessels->setPackagingVesselLoss_l(1.0);

      // A Mash must have at least one step
      auto mash = std::make_shared<Mash>("Test Mash Without Steps");
      ObjectStoreWrapper::insert(mash);

      // A fermentable must have a yield
      auto noYield = std::make_shared<Fermentable>();
      noYield->setName("Test Fermentable Without Yield");
      noYield->setType(Fermentable::Type::Other_Adjunct);
      noYield->setColor_srm(1.0);
      ObjectStoreWrapper::insert(noYield);

      // An addition can have at most one of time, gravity and pH
      auto const recipe = ObjectStoreWrapper::findFirstMatching<Recipe>(
         [](std::shared_ptr<Recipe> rec) { return rec->name() == "Cascade Pale Ale"; }
      );
      QVERIFY(recipe);
      std::shared_ptr<RecipeAdditionHop> timedHopAddition;
      for (auto const & hopAddition : recipe->hopAdditions()) {
         if (hopAddition->addAtTime_mins()) {
            timedHopAddition = hopAddition;
            break;
         }
      }
      QVERIFY2(timedHopAddition, "No hop addition with a time");
      timedHopAddition->setAddAtGravity_sg(1.020);

      // Ranges must have both minimum and maximum
      addHalfSetRanges();
   }
   //
   // Now export everything in the database, and check we can read it back in -- which includes validating it against
   // the schema.  Set DOTBEER_EXPORT_FILE to keep the exported file (eg to check it with DotBeer's validate.py).
   //
   QString exportFilePath = qEnvironmentVariable("DOTBEER_EXPORT_FILE");
   if (exportFilePath.isEmpty()) {
      exportFilePath = UnitTests::TestEnvironment::tempDir().filePath("dotBeerRoundTrip.beer");
   }
   {
      QFile outFile{exportFilePath};
      QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      QString userMessage;
      QTextStream userMessageAsStream{&userMessage};
      DotBeer::Exporter exporter{outFile, userMessageAsStream};
      exporter.add("", UnitTests::allConst<Fermentable>());
      exporter.add("", UnitTests::allConst<Hop>());
      exporter.add("", UnitTests::allConst<Misc>());
      exporter.add("", UnitTests::allConst<Yeast>());
      exporter.add("", UnitTests::allConst<Style>());
      exporter.add("", UnitTests::allConst<Equipment>());
      exporter.add("", UnitTests::allConst<Water>());
      exporter.add("", UnitTests::allConst<Mash>());
      exporter.add("", UnitTests::allConst<Boil>());
      exporter.add("", UnitTests::allConst<Fermentation>());
      exporter.add("", UnitTests::allConst<Recipe>());
      QVERIFY2(exporter.close(), qPrintable(userMessage));
      outFile.close();
   }
   qInfo() << Q_FUNC_INFO << "Exported database to" << exportFilePath;

   // Check that percent acid was written for the "Other" water agent
   {
      QFile exportedFile{exportFilePath};
      QVERIFY(exportedFile.open(QIODevice::ReadOnly));
      boost::json::value const exported = boost::json::parse(exportedFile.readAll().toStdString());
      bool foundOtherAcid = false;
      for (auto const & misc : exported.at("DotBeer").at("miscs").as_array()) {
         if (misc.at("name").as_string() == "Test Other Acid") {
            foundOtherAcid = true;
            QVERIFY2(misc.as_object().contains("water_agent_percent_acid"), "Percent acid not written for Other water agent");
         }
      }
      QVERIFY2(foundOtherAcid, "Test Other Acid not exported");

      // Mash without steps should have been given one
      bool foundMash = false;
      for (auto const & mash : exported.at("DotBeer").at("mashes").as_array()) {
         if (mash.at("name").as_string() == "Test Mash Without Steps") {
            foundMash = true;
            QVERIFY2(mash.at("mash_steps").as_array().size() == 1, "Mash without steps not given one");
         }
      }
      QVERIFY2(foundMash, "Test Mash Without Steps not exported");

      // Fermentable without yield should have been given one
      bool foundNoYield = false;
      for (auto const & fermentable : exported.at("DotBeer").at("fermentables").as_array()) {
         if (fermentable.at("name").as_string() == "Test Fermentable Without Yield") {
            foundNoYield = true;
            QVERIFY2(fermentable.as_object().contains("yield_fine_grind"), "Fermentable without yield not given one");
         }
      }
      QVERIFY2(foundNoYield, "Test Fermentable Without Yield not exported");

      // No addition should have more than one of time, gravity and pH
      for (auto const & recipe : exported.at("DotBeer").at("recipes").as_array()) {
         for (auto const & [listName, additions] : recipe.at("ingredients").as_object()) {
            for (auto const & addition : additions.as_array()) {
               auto const & schedule = addition.at("schedule").as_object();
               int const count = (schedule.contains("time") ? 1 : 0) +
                                 (schedule.contains("specific_gravity") ? 1 : 0) +
                                 (schedule.contains("pH") ? 1 : 0);
               QVERIFY2(count <= 1, "Addition with more than one of time, gravity and pH");
            }
         }
      }

      // Equipment with only a kettle should not have other (zero-volume) vessels written
      bool foundMinimalKettle = false;
      for (auto const & equipment : exported.at("DotBeer").at("equipments").as_array()) {
         if (equipment.at("name").as_string() == "Minimal Kettle") {
            foundMinimalKettle = true;
            for (char const * const vessel : {"hlt", "mash_tun", "lauter_tun", "fermentation_vessel", "aging_vessel",
                                              "packaging_vessel"}) {
               QVERIFY2(!equipment.as_object().contains(vessel), vessel);
            }
            QVERIFY(equipment.as_object().contains("kettle"));
         }
      }
      QVERIFY2(foundMinimalKettle, "Minimal Kettle not exported");

      // Optional vessels with zero volume should not be written, even if they have other attributes set
      bool foundVessels = false;
      for (auto const & equipment : exported.at("DotBeer").at("equipments").as_array()) {
         if (equipment.at("name").as_string() == "Test Equipment With Unused Lauter Tun") {
            foundVessels = true;
            QVERIFY2(equipment.as_object().contains("hlt")              , "HLT should be written");
            QVERIFY2(!equipment.as_object().contains("lauter_tun")      , "Zero-volume lauter tun should not be written");
            QVERIFY2(!equipment.as_object().contains("packaging_vessel"), "Zero-volume packaging vessel should not be written");
            // Hop absorption was added in dotBeer 1.2.0.  Only the rate that is set should be written.
            QVERIFY2(equipment.as_object().contains("hop_absorption_rate"), "Hop absorption rate not written");
            auto const & hopAbsorption = equipment.at("hop_absorption_rate").as_object();
            QVERIFY2(hopAbsorption.contains("pellet"), "Pellet hop absorption rate not written");
            QVERIFY(fuzzyComp(hopAbsorption.at("pellet").at("value").to_number<double>(), 6.5, 0.0001));
            QVERIFY2(!hopAbsorption.contains("leaf"), "Unset leaf hop absorption rate should not be written");
         }
      }
      QVERIFY2(foundVessels, "Test Equipment With Unused Lauter Tun not exported");

      // Half-set ranges should be omitted, but complete ones kept
      auto const & root = exported.at("DotBeer").as_object();
      auto const * const hop = findExported(root, "hops", halfRangeHopName);
      QVERIFY2(hop, "Hop with half-set range not exported");
      QVERIFY2(!hop->contains("alpha_acid_range"), "Half-set alpha acid range written");
      auto const * const yeast = findExported(root, "cultures", halfRangeYeastName);
      QVERIFY2(yeast, "Yeast with half-set range not exported");
      QVERIFY2(!yeast->contains("temperature_range"), "Half-set temperature range written");
      QVERIFY2( yeast->contains("attenuation_range"), "Complete attenuation range not written");
      auto const * const style = findExported(root, "styles", halfRangeStyleName);
      QVERIFY2(style, "Style with half-set range not exported");
      QVERIFY2(!style->contains("alcohol_by_volume"), "Half-set ABV range written");

      // Target mash pH (added in dotBeer 1.1.0) should be written if set (as it is for this recipe from the examples)
      auto const * const recipe = findExported(root, "recipes", "Cascade Pale Ale");
      QVERIFY2(recipe, "Cascade Pale Ale not exported");
      QVERIFY2(recipe->contains("target_mash_pH"), "Target mash pH not written");
      QVERIFY(fuzzyComp(recipe->at("target_mash_pH").at("value").to_number<double>(), 5.35, 0.0001));
      // But "keep water in sync" is deliberately not part of dotBeer
      QVERIFY2(!recipe->contains("water_kept_in_sync"), "Keep water in sync should not be written");
      // Nor is "use mash profile in FG calculation"
      QVERIFY2(!recipe->contains("fg_calc_uses_mash"), "Use mash profile in FG calculation should not be written");

      // Wort clarity and krausen handling (added in dotBeer 1.1.0) should be written if set
      QVERIFY2(recipe->contains("wort_clarity"), "Wort clarity not written");
      QVERIFY(recipe->at("wort_clarity").as_string() == "cloudy");
      bool foundClarityBrewLog = false;
      for (auto const & brewLog : recipe->at("brew_logs").as_array()) {
         if (brewLog.at("batch_number").as_string() == "Test Brew Log With NaN ABV") {
            foundClarityBrewLog = true;
            QVERIFY2(brewLog.as_object().contains("measured_wort_clarity"), "Measured wort clarity not written");
            QVERIFY(brewLog.at("measured_wort_clarity").as_string() == "very cloudy");
         }
      }
      QVERIFY2(foundClarityBrewLog, "Test Brew Log With NaN ABV not exported");
      auto const * const blowOff = findExported(root, "fermentations", "Test Fermentation With Krausen Blown Off");
      QVERIFY2(blowOff, "Test Fermentation With Krausen Blown Off not exported");
      QVERIFY2(blowOff->contains("krausen_handling"), "Krausen handling not written");
      QVERIFY(blowOff->at("krausen_handling").as_string() == "blown off, vigorous fermentation");
   }
   QString message;
   bool const reimportOk = importDotBeerFile(exportFilePath, message);
   QVERIFY2(reimportOk, qPrintable(QString{"Could not re-import exported file %1: %2"}.arg(exportFilePath).arg(message)));
   return;
}

void SerializationTests::testClearUnusedOptionalVessels() {
   // Optional vessels with zero volume are treated as not present, so their other attributes should be cleared
   auto vessels = std::make_shared<Equipment>("Test Equipment For Clearing Unused Vessels");
   vessels->setKettleBoilSize_l(30.0);
   vessels->setHltVolume_l(40.0);
   vessels->setHltNotes("Real HLT");
   vessels->setLauterTunVolume_l(0.0);
   vessels->setLauterTunDeadspaceLoss_l(2.0);
   vessels->setLauterTunNotes("Leftover notes");
   vessels->setLauterTunType("Leftover type");
   vessels->setPackagingVesselVolume_l(0.0);
   vessels->setPackagingVesselLoss_l(1.0);
   ObjectStoreWrapper::insert(vessels);

   QVERIFY2(vessels->clearUnusedOptionalVessels(), "Should have cleared unused vessels");
   QVERIFY2(vessels->lauterTunDeadspaceLoss_l() == 0.0 &&
            vessels->lauterTunNotes().isEmpty() &&
            vessels->lauterTunType().isEmpty(), "Unused lauter tun not cleared");
   QVERIFY2(vessels->packagingVesselLoss_l() == 0.0, "Unused packaging vessel not cleared");
   QVERIFY2(vessels->hltVolume_l() == 40.0 && vessels->hltNotes() == "Real HLT", "HLT should not be cleared");
   QVERIFY2(!vessels->clearUnusedOptionalVessels(), "Nothing more to clear");
   return;
}

void SerializationTests::testBeerXmlNullYield() {
   // Fermentables should always have a yield (see Fermentable::hasYield), but check we write a valid file if not
   auto noYield = std::make_shared<Fermentable>();
   noYield->setName("BeerXML Test Fermentable Without Yield");
   noYield->setType(Fermentable::Type::Other_Adjunct);
   noYield->setColor_srm(1.0);
   ObjectStoreWrapper::insert(noYield);

   //
   // YIELD is required in BeerXML but fineGrindYield_pct is optional for us.  If it's not set, we should write YIELD
   // of 0.  When reading, we should treat YIELD of 0 as not set if there is another yield, and at face value otherwise.
   //
   QVERIFY(noYield && !noYield->fineGrindYield_pct());
   QString const beerXmlFilePath = UnitTests::TestEnvironment::tempDir().filePath("nullYield.xml");
   QString munichName;
   {
      QFile beerXmlFile{beerXmlFilePath};
      QVERIFY(beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      BeerXML::getInstance().createXmlFile(beerXmlFile);
      // Munich Malt (from AmericanPaleAle.beer) has only a potential yield, which we write as an extension tag
      auto const munich = ObjectStoreWrapper::findFirstMatching<Fermentable>(
         [](std::shared_ptr<Fermentable> f) {
            // Other tests might have read in other fermentables with the same name, in which case this one gets a suffix
            return f->name().startsWith("Munich Malt") && !f->fineGrindYield_pct() && f->potentialYield_sg();
         }
      );
      QVERIFY(munich);
      munichName = munich->name();
      BeerXML::getInstance().toXml("", QList<Fermentable const *>{noYield.get(), munich.get()}, beerXmlFile);
   }
   QString beerXml;
   {
      QFile beerXmlFile{beerXmlFilePath};
      QVERIFY(beerXmlFile.open(QIODevice::ReadOnly));
      beerXml = QString::fromUtf8(beerXmlFile.readAll());
   }
   QVERIFY2(beerXml.contains("<YIELD>0</YIELD>"), qPrintable(beerXml));
   QVERIFY2(beerXml.contains("<POTENTIAL_YIELD>1.035</POTENTIAL_YIELD>"), qPrintable(beerXml));
   // Rename so the re-read fermentables aren't treated as duplicates
   beerXml.replace("BeerXML Test Fermentable Without Yield", "BeerXML Test Fermentable Without Yield Reread");
   beerXml.replace(QString{"<NAME>%1</NAME>"}.arg(munichName), "<NAME>Munich Malt From BeerXML</NAME>");
   {
      QFile beerXmlFile{beerXmlFilePath};
      QVERIFY(beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      beerXmlFile.write(beerXml.toUtf8());
   }
   QString beerXmlMessage;
   QTextStream beerXmlMessageStream{&beerXmlMessage};
   QVERIFY2(BeerXML::getInstance().importFromXML("", beerXmlFilePath, beerXmlMessageStream),
            qPrintable(beerXmlMessage));
   auto const reread = ObjectStoreWrapper::findFirstMatching<Fermentable>(
      [](std::shared_ptr<Fermentable> f) { return f->name() == "BeerXML Test Fermentable Without Yield Reread"; }
   );
   QVERIFY2(reread, "Fermentable not read back from BeerXML");
   QVERIFY2(reread->fineGrindYield_pct() && *reread->fineGrindYield_pct() == 0.0,
            "YIELD of 0 should be read as 0 if there is no other yield");
   auto const rereadMunich = ObjectStoreWrapper::findFirstMatching<Fermentable>(
      [](std::shared_ptr<Fermentable> f) { return f->name() == "Munich Malt From BeerXML"; }
   );
   QVERIFY2(rereadMunich, "Munich Malt not read back from BeerXML");
   QVERIFY2(!rereadMunich->fineGrindYield_pct(), "YIELD of 0 should be read as not set if there is another yield");
   QVERIFY2(rereadMunich->potentialYield_sg() && fuzzyComp(*rereadMunich->potentialYield_sg(), 1.035, 0.0001),
            "Potential yield lost in BeerXML round trip");
   QVERIFY2(rereadMunich->effectiveFineGrindYield_pct() &&
            fuzzyComp(*rereadMunich->effectiveFineGrindYield_pct(), 76.1, 0.1),
            "Wrong effective yield after BeerXML round trip");
   return;
}

void SerializationTests::testNullSentinel() {
   //
   // Check that a null sentinel substituted on write survives the "remove optional wrapper" step that JsonRecord does
   // straight afterwards.  (QVariant cannot convert plain double to std::optional<double>, so, if the sentinel were
   // substituted without the wrapper, the value would be silently dropped.)
   //
   Serialization::NullSentinel const sentinel{0.0};
   QVariant unsetValue = QVariant::fromValue(std::optional<double>{});
   QVERIFY(sentinel.replaceNullWithSentinel<double>(unsetValue));
   QVERIFY(Optional::removeOptionalWrapperIfPresent<double>(unsetValue, true));
   QCOMPARE(unsetValue.toDouble(), 0.0);
   QVariant setValue = QVariant::fromValue(std::optional<double>{42.0});
   QVERIFY(!sentinel.replaceNullWithSentinel<double>(setValue));
   QVERIFY(Optional::removeOptionalWrapperIfPresent<double>(setValue, true));
   QCOMPARE(setValue.toDouble(), 42.0);
   return;
}

void SerializationTests::testBeerJsonRoundTrip() {
   // BeerJSON ranges, like dotBeer ones, must have both minimum and maximum
   addHalfSetRanges();

   QString exportFilePath = qEnvironmentVariable("BEERJSON_EXPORT_FILE");
   if (exportFilePath.isEmpty()) {
      exportFilePath = UnitTests::TestEnvironment::tempDir().filePath("beerJsonRoundTrip.json");
   }
   {
      QFile outFile{exportFilePath};
      QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      QString userMessage;
      QTextStream userMessageAsStream{&userMessage};
      BeerJson::Exporter exporter{outFile, userMessageAsStream};
      exporter.add(UnitTests::allConst<Fermentable>());
      exporter.add(UnitTests::allConst<Hop>());
      exporter.add(UnitTests::allConst<Misc>());
      exporter.add(UnitTests::allConst<Yeast>());
      exporter.add(UnitTests::allConst<Style>());
      exporter.add(UnitTests::allConst<Equipment>());
      exporter.add(UnitTests::allConst<Water>());
      exporter.add(UnitTests::allConst<Mash>());
      exporter.add(UnitTests::allConst<Boil>());
      exporter.add(UnitTests::allConst<Fermentation>());
      exporter.add(UnitTests::allConst<Recipe>());
      QVERIFY2(exporter.close(), qPrintable(userMessage));
      outFile.close();
   }
   qInfo() << Q_FUNC_INFO << "Exported database to" << exportFilePath;
   QString message;
   QTextStream messageStream{&message};
   bool const reimportOk = BeerJson::import("", exportFilePath, messageStream);
   messageStream.flush();
   QVERIFY2(reimportOk, qPrintable(QString{"Could not re-import exported file %1: %2"}.arg(exportFilePath).arg(message)));
   return;
}
namespace {
   //! \brief Write \c contents to a file in the test temporary directory and return its path
   QString writeTempFile(QString const & fileName, QString const & contents) {
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath(fileName);
      QFile file{filePath};
      if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
         file.write(contents.toUtf8());
      }
      return filePath;
   }

   QString readFile(QString const & filePath) {
      QFile file{filePath};
      if (!file.open(QIODevice::ReadOnly)) {
         return "";
      }
      return QString::fromUtf8(file.readAll());
   }

   std::shared_ptr<Equipment> equipmentNamed(QString const & name) {
      return ObjectStoreWrapper::findFirstMatching<Equipment>(
         [&name](std::shared_ptr<Equipment> e) { return e->name() == name; }
      );
   }
}

void SerializationTests::testAbsorptionRatesImport() {
   // AmericanPaleAle.beer was imported in initTestClass
   auto const cooler = equipmentNamed("25 L All-Grain Cooler System");
   QVERIFY2(cooler, "Equipment not imported from AmericanPaleAle.beer");
   QVERIFY(cooler->grainAbsorption_LKg    () && fuzzyComp(*cooler->grainAbsorption_LKg    (), 1.0   , 0.0001));
   QVERIFY(cooler->hopAbsorptionPellet_LKg() && fuzzyComp(*cooler->hopAbsorptionPellet_LKg(), 7.0   , 0.0001));
   // 4.8 floz/oz in the file
   QVERIFY(cooler->hopAbsorptionLeaf_LKg  () && fuzzyComp(*cooler->hopAbsorptionLeaf_LKg  (), 5.0072, 0.0001));
   return;
}

void SerializationTests::testUnitsImport() {
   struct TestUnit {
      char const * name;
      double       expected; // For one of the unit in question
   };

   // See MeasurementTests::testUnitsAgainstReferences for where these numbers come from
   std::vector<TestUnit> const volumes_l {
      {"ml"   , 0.001           }, {"l"    , 1.0             }, {"tsp"  , 0.00492892159375}, {"tbsp" , 0.01478676478125},
      {"floz" , 0.0295735295625 }, {"cup"  , 0.2365882365    }, {"pt"   , 0.473176473     }, {"qt"   , 0.946352946     },
      {"gal"  , 3.785411784     }, {"bbl"  , 117.347765304   }, {"ifloz", 0.0284130625    }, {"ipt"  , 0.56826125      },
      {"iqt"  , 1.1365225       }, {"igal" , 4.54609         }, {"ibbl" , 163.65924       },
   };
   std::vector<TestUnit> dotBeerVolumes_l {volumes_l};
   dotBeerVolumes_l.insert(dotBeerVolumes_l.end(), {
      {"itsp" , 0.0035516328125 }, {"itbsp", 0.01420653125   }, {"icup" , 0.284130625     },
   });
   std::vector<TestUnit> const masses_kg {
      {"mg", 0.000001}, {"g", 0.001}, {"kg", 1.0}, {"lb", 0.45359237}, {"oz", 0.028349523125},
   };
   std::vector<TestUnit> const volumesPerMass_LKg {
      {"l/kg" , 1.0           }, {"l/g"    , 1000.0         }, {"m^3/kg" , 1000.0         }, {"floz/oz", 1.0431755565   },
      {"qt/lb", 2.086351113   }, {"gal/lb" , 8.345404452    }, {"gal/oz" , 133.526471232  }, {"ft^3/lb", 62.42796058    },
   };
   std::vector<TestUnit> const dotBeerSpecificHeats_calGC {
      {"c/g·C"    , 1.0}, {"J/kg·K"  , 1.0 / 4184.0}, {"BTU/lb·F"  , 1.0},
   };
   std::vector<TestUnit> const beerJsonSpecificHeats_calGC {
      {"Cal/(g C)", 1.0}, {"J/(kg K)", 1.0 / 4184.0}, {"BTU/(lb F)", 1.0},
   };
   // To keep things simple, we use one amount for each of these, rather than working out the size of "one" unit
   double constexpr color        = 100.0;
   std::vector<TestUnit> const colors_srm {
      {"SRM", 100.0}, {"EBC", 50.8}, {"Lovi", 134.7},
   };
   double constexpr diastaticPower = 300.0;
   std::vector<TestUnit> const diastaticPowers_lintner {
      {"Lintner", 300.0}, {"WK", 90.29},
   };

   for (bool const isDotBeer : {true, false}) {
      QString const prefix = isDotBeer ? "dotBeer" : "BeerJSON";
      auto const & volumes       = isDotBeer ? dotBeerVolumes_l           : volumes_l;
      auto const & specificHeats = isDotBeer ? dotBeerSpecificHeats_calGC : beerJsonSpecificHeats_calGC;

      auto const amount = [](TestUnit const & unit, double const value) {
         return QString{R"({"unit": "%1", "value": %2})"}.arg(unit.name).arg(value);
      };

      //
      // We need one piece of equipment for each volume unit.  There aren't as many units for the other things, so we just
      // cycle through them more than once.
      //
      QStringList equipments;
      for (size_t ii = 0; ii < volumes.size(); ++ii) {
         QString const volume       = amount(volumes[ii], 10.0);
         QString const mass         = amount(masses_kg         [ii % masses_kg         .size()], 10.0);
         QString const absorption   = amount(volumesPerMass_LKg[ii % volumesPerMass_LKg.size()],  2.0);
         QString const specificHeat = amount(specificHeats     [ii % specificHeats     .size()],  0.5);
         equipments.append(
            (isDotBeer ?
               QString{R"({
                  "name": "%1 Units %2",
                  "local_id": "equip_units_%2",
                  "grain_absorption_rate": %5,
                  "mash_tun": {
                     "max_volume": %3,
                     "loss": { "unit": "l", "value": 0 },
                     "weight": %4,
                     "specific_heat_capacity": %6
                  },
                  "kettle": {
                     "max_volume": { "unit": "l", "value": 50 },
                     "loss": { "unit": "l", "value": 0 }
                  }
               })"} :
               QString{R"({
                  "name": "%1 Units %2",
                  "equipment_items": [
                     {
                        "name": "Mash Tun",
                        "form": "Mash Tun",
                        "maximum_volume": %3,
                        "loss": { "unit": "l", "value": 0 },
                        "weight": %4,
                        "grain_absorption_rate": %5,
                        "specific_heat": %6
                     },
                     {
                        "name": "Kettle",
                        "form": "Brew Kettle",
                        "maximum_volume": { "unit": "l", "value": 50 },
                        "loss": { "unit": "l", "value": 0 }
                     }
                  ]
               })"}).arg(prefix).arg(ii).arg(volume, mass, absorption, specificHeat)
         );
      }
      QStringList fermentables;
      for (size_t ii = 0; ii < colors_srm.size(); ++ii) {
         fermentables.append(
            (isDotBeer ?
               QString{R"({
                  "name": "%1 Units %2",
                  "local_id": "ferm_units_%2",
                  "fermentable_type": "grain",
                  "yield_fine_grind": { "unit": "%", "value": 80 },
                  "color": %3,
                  "diastatic_power": %4
               })"} :
               QString{R"({
                  "name": "%1 Units %2",
                  "type": "grain",
                  "yield": { "fine_grind": { "unit": "%", "value": 80 } },
                  "color": %3,
                  "diastatic_power": %4
               })"}).arg(prefix).arg(ii).arg(amount(colors_srm[ii], color),
                                             amount(diastaticPowers_lintner[ii % diastaticPowers_lintner.size()],
                                                    diastaticPower))
         );
      }

      QString const contents =
         (isDotBeer ?
            QString{R"({
               "DotBeer": {
                  "version": "1.0.0",
                  "output_by": "Brewken unit tests",
                  "timestamp": "2026-12-26T12:00:00Z",
                  "equipments": [%1],
                  "fermentables": [%2]
               }
            })"} :
            QString{R"({"beerjson": {"version": 2.06, "equipments": [%1], "fermentables": [%2]}})"}
         ).arg(equipments.join(","), fermentables.join(","));
      QString const filePath = writeTempFile(isDotBeer ? "units.beer" : "units.json", contents);
      QString message;
      QTextStream messageAsStream{&message};
      bool const succeeded =
         isDotBeer ? DotBeer::import("", filePath, messageAsStream) : BeerJson::import("", filePath, messageAsStream);
      messageAsStream.flush();
      QVERIFY2(succeeded, qPrintable(message));

      QStringList problems;
      auto const check = [&](TestUnit const & unit, std::optional<double> const actual, double const expected) {
         if (!actual || std::abs(*actual - expected) > expected * 0.0001) {
            problems.append(QString{"%1 %2: %3 but should be %4"}.arg(prefix, unit.name)
                                                                 .arg(actual ? QString::number(*actual, 'g', 10) : "Not set")
                                                                 .arg(expected, 0, 'g', 10));
         }
         return;
      };
      for (size_t ii = 0; ii < volumes.size(); ++ii) {
         auto const equipment = UnitTests::findByName<Equipment>(QString{"%1 Units %2"}.arg(prefix).arg(ii));
         QVERIFY(equipment);
         auto const & mass         = masses_kg         [ii % masses_kg         .size()];
         auto const & absorption   = volumesPerMass_LKg[ii % volumesPerMass_LKg.size()];
         auto const & specificHeat = specificHeats     [ii % specificHeats     .size()];
         check(volumes[ii]  , equipment->mashTunVolume_l()          , volumes[ii].expected   * 10.0);
         check(mass         , equipment->mashTunWeight_kg()         , mass.expected          * 10.0);
         check(absorption   , equipment->grainAbsorption_LKg()      , absorption.expected    *  2.0);
         check(specificHeat , equipment->mashTunSpecificHeat_calGC(), specificHeat.expected  *  0.5);
      }
      for (size_t ii = 0; ii < colors_srm.size(); ++ii) {
         auto const fermentable = UnitTests::findByName<Fermentable>(QString{"%1 Units %2"}.arg(prefix).arg(ii));
         QVERIFY(fermentable);
         auto const & diastaticPowerUnit = diastaticPowers_lintner[ii % diastaticPowers_lintner.size()];
         check(colors_srm[ii]    , fermentable->color_srm()             , colors_srm[ii].expected    );
         check(diastaticPowerUnit, fermentable->diastaticPower_lintner(), diastaticPowerUnit.expected);
      }
      QVERIFY(UnitTests::noProblems(problems));
   }
   return;
}

void SerializationTests::testAllInOneEquipmentImport() {
   // AllInOneBrewingSystems.beer was imported (into the root folder) in initTestClass
   auto const g30 = equipmentNamed("Grainfather G30 (v3)");
   QVERIFY2(g30, "Grainfather G30 not imported from AllInOneBrewingSystems.beer");
   QVERIFY(fuzzyComp(g30->foundationVolume_l()         , 3.5, 0.0001));
   QVERIFY(g30->grainAbsorption_LKg() && fuzzyComp(*g30->grainAbsorption_LKg(), 0.8, 0.0001));
   // There's no mash tun in the file, so the mash happens in the kettle
   QVERIFY(fuzzyComp(g30->mashTunVolume_l()            ,  0.0, 0.0001));
   QVERIFY(fuzzyComp(g30->mashTunLoss_l()              ,  0.0, 0.0001));
   QVERIFY(g30->mashesInKettle());
   QVERIFY(fuzzyComp(g30->kettleVolume_l()             , 30.0, 0.0001));
   QVERIFY(fuzzyComp(g30->mashVesselVolume_l()         , 30.0, 0.0001));
   QVERIFY(g30->mashVesselHeatCapacity_kcalC() && fuzzyComp(*g30->mashVesselHeatCapacity_kcalC(), 0.0, 0.0001));
   QVERIFY(fuzzyComp(g30->strikeWaterAllowance_l()     ,  3.5, 0.0001));
   QVERIFY(fuzzyComp(g30->getLauteringDeadspaceLoss_l(),  0.0, 0.0001));
   // Default batch size is in the file; default pre-boil volume is calculated from it plus kettle loss (2 l) plus an
   // hour's boil-off (3 l/h)
   QVERIFY(fuzzyComp(g30->fvBatchSize_l()              , 25.0, 0.0001));
   QVERIFY(fuzzyComp(g30->kettleBoilSize_l()           , 30.0, 0.0001));
   // There's no fermentation vessel in the file, so we use the batch size as the best guess for its capacity
   QVERIFY(fuzzyComp(g30->fvVolume_l()                 , 25.0, 0.0001));
   // NB: Folder paths we get back from objects don't have a leading slash
   QCOMPARE(g30->containedInFolderPath(), QString{"All-in-one systems/Grainfather"});

   auto const g70 = equipmentNamed("Grainfather G70 (v2)");
   QVERIFY(g70 && fuzzyComp(g70->foundationVolume_l(), 6.8, 0.0001));
   // Default batch size is capped below the manufacturer's 58 L so that the pre-boil volume fits in the 60 L kettle
   QVERIFY(fuzzyComp(g70->fvBatchSize_l(), 52.5, 0.0001));

   //
   // For every profile in the file, the default pre-boil volume we calculate (for a 60 minute boil) should fit in the
   // kettle.  (DotBeer's validate.py makes the same check.)
   //
   int numAllInOne = 0;
   for (Equipment const * equipment : ObjectStoreWrapper::getAllRaw<Equipment>()) {
      if (!equipment->containedInFolderPath().startsWith("All-in-one systems")) {
         continue;
      }
      ++numAllInOne;
      QVERIFY2(equipment->kettleBoilSize_l() <= equipment->kettleVolume_l() + 0.0001,
               qPrintable(QString("%1: default pre-boil %2 L is more than kettle volume %3 L").arg(
                  equipment->name()).arg(equipment->kettleBoilSize_l()).arg(equipment->kettleVolume_l())));
   }
   QVERIFY(numAllInOne >= 27);

   // Explicitly 0 in the file
   auto const g40 = equipmentNamed("Grainfather G40");
   QVERIFY(g40 && fuzzyComp(g40->foundationVolume_l(), 0.0, 0.0001));

   // Not in the file
   auto const brewMonk = equipmentNamed("Brew Monk B40");
   QVERIFY(brewMonk && fuzzyComp(brewMonk->foundationVolume_l(), 0.0, 0.0001));

   // US units should be converted
   auto const anvil = equipmentNamed("Anvil Foundry 18 gal");
   QVERIFY(anvil && fuzzyComp(anvil->kettleVolume_l(), 18.0 * 3.785411784, 0.0001));
   return;
}

void SerializationTests::testBeerXmlFoundationVolume() {
   auto equipment = std::make_shared<Equipment>("BeerXML Foundation Volume Test");
   equipment->setKettleBoilSize_l(30.0);
   equipment->setFvBatchSize_l(23.0);
   equipment->setMashTunVolume_l(30.0);
   equipment->setFoundationVolume_l(3.5);
   equipment->setMashTunLoss_l(0.25);
   ObjectStoreWrapper::insert(equipment);

   QString const filePath = UnitTests::TestEnvironment::tempDir().filePath("foundationVolume.xml");
   {
      QFile beerXmlFile{filePath};
      QVERIFY(beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      BeerXML::getInstance().createXmlFile(beerXmlFile);
      BeerXML::getInstance().toXml("", QList<Equipment const *>{equipment.get()}, beerXmlFile);
   }
   QString beerXml = readFile(filePath);
   QVERIFY2(beerXml.contains("<FOUNDATION_VOLUME_L>3.5</FOUNDATION_VOLUME_L>"), qPrintable(beerXml));
   QVERIFY2(beerXml.contains("<MASH_TUN_LOSS_L>0.25</MASH_TUN_LOSS_L>"), qPrintable(beerXml));
   // Equipment is in the root folder, so we shouldn't write a folder path
   QVERIFY2(!beerXml.contains("FOLDER_PATH"), qPrintable(beerXml));

   // Rename so the re-read equipment isn't treated as a duplicate
   beerXml.replace("BeerXML Foundation Volume Test", "BeerXML Foundation Volume Test Reread");
   writeTempFile("foundationVolume.xml", beerXml);
   QString message;
   QTextStream messageStream{&message};
   QVERIFY2(BeerXML::getInstance().importFromXML("", filePath, messageStream), qPrintable(message));
   auto const reread = equipmentNamed("BeerXML Foundation Volume Test Reread");
   QVERIFY2(reread, "Equipment not read back from BeerXML");
   QVERIFY(fuzzyComp(reread->foundationVolume_l(), 3.5 , 0.0001));
   QVERIFY(fuzzyComp(reread->mashTunLoss_l()            , 0.25, 0.0001));
   return;
}

void SerializationTests::testBeerXmlMashTunFigures() {
   //
   // Minimal BeerXML for a recipe with the supplied equipment and mash tun figures.  (Using the same equipment name and
   // figures in two files means the equipment in the second will be found as a duplicate of the one in the first.)
   //
   auto makeBeerXml = [](QString const & recipeName,
                         QString const & equipmentName,
                         double  const   equipmentTunVolume_l,
                         QString const & equipmentTunFields,
                         QString const & mashTunFields) {
      return QString{
         "<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?>\n"
         "<RECIPES>\n"
         " <RECIPE>\n"
         "  <NAME>%1</NAME><VERSION>1</VERSION><TYPE>All Grain</TYPE><BREWER>Test</BREWER>\n"
         "  <BATCH_SIZE>20</BATCH_SIZE><BOIL_SIZE>25</BOIL_SIZE><BOIL_TIME>60</BOIL_TIME><EFFICIENCY>70</EFFICIENCY>\n"
         "  <STYLE>\n"
         "   <NAME>BeerXML Mash Tun Test Style</NAME><VERSION>1</VERSION><CATEGORY>Test</CATEGORY>\n"
         "   <CATEGORY_NUMBER>1</CATEGORY_NUMBER><STYLE_LETTER>A</STYLE_LETTER><STYLE_GUIDE>Test</STYLE_GUIDE>\n"
         "   <TYPE>Ale</TYPE><OG_MIN>1.040</OG_MIN><OG_MAX>1.060</OG_MAX><FG_MIN>1.008</FG_MIN><FG_MAX>1.014</FG_MAX>\n"
         "   <IBU_MIN>20</IBU_MIN><IBU_MAX>40</IBU_MAX><COLOR_MIN>4</COLOR_MIN><COLOR_MAX>10</COLOR_MAX>\n"
         "  </STYLE>\n"
         "  <EQUIPMENT>\n"
         "   <NAME>%2</NAME><VERSION>1</VERSION><BOIL_SIZE>25</BOIL_SIZE><BATCH_SIZE>20</BATCH_SIZE>\n"
         "   <TUN_VOLUME>%3</TUN_VOLUME>%4\n"
         "  </EQUIPMENT>\n"
         "  <HOPS></HOPS><FERMENTABLES></FERMENTABLES><MISCS></MISCS><YEASTS></YEASTS><WATERS></WATERS>\n"
         "  <MASH>\n"
         "   <NAME>%1 Mash</NAME><VERSION>1</VERSION><GRAIN_TEMP>20</GRAIN_TEMP><MASH_STEPS></MASH_STEPS>%5\n"
         "  </MASH>\n"
         " </RECIPE>\n"
         "</RECIPES>\n"
      }.arg(recipeName, equipmentName, QString::number(equipmentTunVolume_l), equipmentTunFields, mashTunFields);
   };
   QString const mashTunFields{"<TUN_WEIGHT>5</TUN_WEIGHT><TUN_SPECIFIC_HEAT>0.12</TUN_SPECIFIC_HEAT>"};

   auto importBeerXml = [](QString const & fileName, QString const & beerXml) {
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath(fileName);
      {
         QFile beerXmlFile{filePath};
         if (!beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return false;
         }
         beerXmlFile.write(beerXml.toLatin1());
      }
      QString message;
      QTextStream messageStream{&message};
      bool const succeeded = BeerXML::getInstance().importFromXML("", filePath, messageStream);
      if (!succeeded) {
         qCritical() << Q_FUNC_INFO << "Import of" << fileName << "failed:" << message;
      }
      return succeeded;
   };

   //
   // Equipment with a mash tun but no tun figures, used only by this recipe: should get the figures from the MASH
   //
   QVERIFY(importBeerXml(
      "mashTunFiguresUnshared.xml",
      makeBeerXml("BeerXML Mash Tun Test Unshared", "BeerXML Mash Tun Test Equipment Unshared", 40.0, "", mashTunFields)
   ));
   {
      auto const equipment = equipmentNamed("BeerXML Mash Tun Test Equipment Unshared");
      QVERIFY2(equipment, "Equipment not read in from BeerXML");
      QVERIFY2(equipment->mashTunWeight_kg() && fuzzyComp(*equipment->mashTunWeight_kg(), 5.0, 0.0001),
               "TUN_WEIGHT on MASH not copied to equipment");
      QVERIFY2(equipment->mashTunSpecificHeat_calGC() &&
               fuzzyComp(*equipment->mashTunSpecificHeat_calGC(), 0.12, 0.0001),
               "TUN_SPECIFIC_HEAT on MASH not copied to equipment");
      auto const recipe = ObjectStoreWrapper::findFirstMatching<Recipe>(
         [](std::shared_ptr<Recipe> rec) { return rec->name() == "BeerXML Mash Tun Test Unshared"; }
      );
      QVERIFY2(recipe, "Recipe not read in from BeerXML");
      QVERIFY(fuzzyComp(recipe->mashTunHeatCapacity_kcalC(), 5.0 * 0.12, 0.0001));
   }

   //
   // Equipment already used by another recipe: should be left alone.  The first import here sets up the shared
   // equipment (with a MASH that has no tun figures), and, in the second, the equipment is a duplicate of it.
   //
   QVERIFY(importBeerXml(
      "mashTunFiguresShared1.xml",
      makeBeerXml("BeerXML Mash Tun Test Shared 1", "BeerXML Mash Tun Test Equipment Shared", 40.0, "", "")
   ));
   QVERIFY(importBeerXml(
      "mashTunFiguresShared2.xml",
      makeBeerXml("BeerXML Mash Tun Test Shared 2", "BeerXML Mash Tun Test Equipment Shared", 40.0, "", mashTunFields)
   ));
   {
      QList<std::shared_ptr<Equipment>> const equipments = ObjectStoreWrapper::findAllMatching<Equipment>(
         [](std::shared_ptr<Equipment> eq) { return eq->name() == "BeerXML Mash Tun Test Equipment Shared"; }
      );
      QCOMPARE(equipments.size(), 1);
      QVERIFY2(!equipments.first()->mashTunWeight_kg() && !equipments.first()->mashTunSpecificHeat_calGC(),
               "Mash tun figures wrongly copied to shared equipment");
   }

   //
   // Equipment with no separate mash tun (so the mash happens in the kettle): should be left alone
   //
   QVERIFY(importBeerXml(
      "mashTunFiguresKettle.xml",
      makeBeerXml("BeerXML Mash Tun Test Kettle", "BeerXML Mash Tun Test Equipment Kettle", 0.0, "", mashTunFields)
   ));
   {
      auto const equipment = equipmentNamed("BeerXML Mash Tun Test Equipment Kettle");
      QVERIFY2(equipment, "Equipment not read in from BeerXML");
      QVERIFY2(!equipment->mashTunWeight_kg() && !equipment->mashTunSpecificHeat_calGC(),
               "Mash tun figures wrongly copied to equipment with no mash tun");
   }

   //
   // Equipment that has its own tun figures: these should be kept
   //
   QVERIFY(importBeerXml(
      "mashTunFiguresOwn.xml",
      makeBeerXml("BeerXML Mash Tun Test Own",
                  "BeerXML Mash Tun Test Equipment Own",
                  40.0,
                  "<TUN_WEIGHT>3</TUN_WEIGHT><TUN_SPECIFIC_HEAT>0.2</TUN_SPECIFIC_HEAT>",
                  mashTunFields)
   ));
   {
      auto const equipment = equipmentNamed("BeerXML Mash Tun Test Equipment Own");
      QVERIFY2(equipment, "Equipment not read in from BeerXML");
      QVERIFY2(equipment->mashTunWeight_kg() && fuzzyComp(*equipment->mashTunWeight_kg(), 3.0, 0.0001),
               "Equipment's own TUN_WEIGHT overwritten");
      QVERIFY2(equipment->mashTunSpecificHeat_calGC() &&
               fuzzyComp(*equipment->mashTunSpecificHeat_calGC(), 0.2, 0.0001),
               "Equipment's own TUN_SPECIFIC_HEAT overwritten");
   }

   //
   // Equipment with only one tun figure: on its own, it wouldn't be used, so both figures from the MASH should replace it
   //
   QVERIFY(importBeerXml(
      "mashTunFiguresPartialEquipment.xml",
      makeBeerXml("BeerXML Mash Tun Test Partial Equipment",
                  "BeerXML Mash Tun Test Equipment Partial",
                  40.0,
                  "<TUN_WEIGHT>3</TUN_WEIGHT>",
                  mashTunFields)
   ));
   {
      auto const equipment = equipmentNamed("BeerXML Mash Tun Test Equipment Partial");
      QVERIFY2(equipment, "Equipment not read in from BeerXML");
      QVERIFY2(equipment->mashTunWeight_kg() && fuzzyComp(*equipment->mashTunWeight_kg(), 5.0, 0.0001),
               "Equipment's lone TUN_WEIGHT not replaced by MASH one");
      QVERIFY2(equipment->mashTunSpecificHeat_calGC() &&
               fuzzyComp(*equipment->mashTunSpecificHeat_calGC(), 0.12, 0.0001),
               "TUN_SPECIFIC_HEAT on MASH not copied to equipment with only TUN_WEIGHT");
   }

   //
   // MASH with only one tun figure: doesn't give a heat capacity, so should not be combined with the equipment's
   //
   QVERIFY(importBeerXml(
      "mashTunFiguresPartialMash.xml",
      makeBeerXml("BeerXML Mash Tun Test Partial Mash",
                  "BeerXML Mash Tun Test Equipment Partial Mash",
                  40.0,
                  "<TUN_WEIGHT>3</TUN_WEIGHT>",
                  "<TUN_SPECIFIC_HEAT>0.12</TUN_SPECIFIC_HEAT>")
   ));
   {
      auto const equipment = equipmentNamed("BeerXML Mash Tun Test Equipment Partial Mash");
      QVERIFY2(equipment, "Equipment not read in from BeerXML");
      QVERIFY2(equipment->mashTunWeight_kg() && fuzzyComp(*equipment->mashTunWeight_kg(), 3.0, 0.0001),
               "Equipment's TUN_WEIGHT changed");
      QVERIFY2(!equipment->mashTunSpecificHeat_calGC(),
               "Lone TUN_SPECIFIC_HEAT on MASH wrongly combined with equipment's TUN_WEIGHT");
   }
   return;
}

void SerializationTests::testFolderPaths() {
   //
   // FolderCommon::subPath should work on path, not string, prefixes
   //
   QCOMPARE(FolderCommon::subPath("/foo/bar" , "/foo/bar/hum/bug"), QString{"/hum/bug"   });
   QCOMPARE(FolderCommon::subPath("/foo/bar/", "/foo/bar/hum/bug"), QString{"/hum/bug"   });
   QCOMPARE(FolderCommon::subPath("/foo/bar" , "/foo/bar"        ), QString{""           });
   QCOMPARE(FolderCommon::subPath("/foo/bar" , "/foo/barbie"     ), QString{"/foo/barbie"});
   QCOMPARE(FolderCommon::subPath("/"        , "/foo/bar"        ), QString{"/foo/bar"   });
   // Leading slashes (or lack of them) shouldn't matter
   QCOMPARE(FolderCommon::subPath("foo/bar"  , "/foo/bar/hum/bug"), QString{"/hum/bug"   });
   QCOMPARE(FolderCommon::subPath("/foo/bar" , "foo/bar/hum/bug" ), QString{"/hum/bug"   });
   QCOMPARE(FolderCommon::subPath("/foo/bar" , "foo/barbie"      ), QString{"foo/barbie" });
   QCOMPARE(FolderCommon::subPath(""         , "/foo/bar"        ), QString{"/foo/bar"   });

   //
   // A folder must not be moved into itself or one of its subfolders.  See
   // https://github.com/Brewtarget/brewtarget/issues/1157
   //
   {
      Folder<Equipment> const * const outer   = Folder<Equipment>::ensure("/Loop Test");
      Folder<Equipment> const * const inner   = Folder<Equipment>::ensure("/Loop Test/Inner/Innermost");
      Folder<Equipment> const * const sibling = Folder<Equipment>::ensure("/Loop Test Sibling");
      QVERIFY(outer && inner && sibling);
      QVERIFY2( outer  ->isSelfOrAncestorOf(*outer  ), "Folder should count as its own ancestor");
      QVERIFY2( outer  ->isSelfOrAncestorOf(*inner  ), "Grandparent not recognised as ancestor");
      QVERIFY2(!inner  ->isSelfOrAncestorOf(*outer  ), "Subfolder treated as ancestor");
      QVERIFY2(!sibling->isSelfOrAncestorOf(*inner  ), "Unrelated folder treated as ancestor");
      QVERIFY2(!outer  ->isSelfOrAncestorOf(*sibling), "Prefix of folder name treated as ancestor");
   }

   //
   // dotBeer: a folder_path in the file is relative to the folder we are importing into.  (Previously, when importing
   // into anything other than the root folder, the folder_path in the file was lost.)
   //
   QString const dotBeerFilePath = writeTempFile("folderPaths.beer", R"({
      "DotBeer": {
         "version": "1.0.0",
         "output_by": "Brewken unit tests",
         "timestamp": "2026-10-26T12:00:00Z",
         "equipments": [
            {
               "name": "dotBeer Folder Path Test",
               "local_id": "equip_folder_test",
               "folder_path": "Kit/All-in-one",
               "foundation_volume": { "unit": "l", "value": 3.5 },
               "kettle": {
                  "max_volume": { "unit": "l", "value": 30 },
                  "loss": { "unit": "l", "value": 2 }
               }
            }
         ]
      }
   })");
   {
      QString message;
      QTextStream messageStream{&message};
      QVERIFY2(DotBeer::import("/Imported dotBeer", dotBeerFilePath, messageStream), qPrintable(message));
   }
   auto const fromDotBeer = equipmentNamed("dotBeer Folder Path Test");
   QVERIFY2(fromDotBeer, "Equipment not imported from dotBeer");
   QCOMPARE(fromDotBeer->containedInFolderPath(), QString{"Imported dotBeer/Kit/All-in-one"});
   QVERIFY(fuzzyComp(fromDotBeer->foundationVolume_l(), 3.5, 0.0001));

   //
   // BeerXML: we write folder paths relative to the folder being exported...
   //
   auto equipment = std::make_shared<Equipment>("BeerXML Folder Path Test Equipment");
   equipment->setKettleBoilSize_l(30.0);
   equipment->setFvBatchSize_l(23.0);
   ObjectStoreWrapper::insert(equipment);
   equipment->setContainedInFolderPath("/Export Base/Kit");
   QCOMPARE(equipment->containedInFolderPath(), QString{"Export Base/Kit"});

   auto fermentable = std::make_shared<Fermentable>("BeerXML Folder Path Test Fermentable");
   fermentable->setType(Fermentable::Type::Grain);
   fermentable->setColor_srm(3.0);
   fermentable->setFineGrindYield_pct(80.0);
   ObjectStoreWrapper::insert(fermentable);
   fermentable->setContainedInFolderPath("/Export Base/Malts/Base Malts");

   // An object that is in the folder being exported has no folder path written
   auto fermentableInBase = std::make_shared<Fermentable>("BeerXML Folder Path Test Fermentable In Base");
   fermentableInBase->setType(Fermentable::Type::Grain);
   fermentableInBase->setColor_srm(3.0);
   fermentableInBase->setFineGrindYield_pct(80.0);
   ObjectStoreWrapper::insert(fermentableInBase);
   fermentableInBase->setContainedInFolderPath("/Export Base");

   QString const beerXmlFilePath = UnitTests::TestEnvironment::tempDir().filePath("folderPaths.xml");
   {
      QFile beerXmlFile{beerXmlFilePath};
      QVERIFY(beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      BeerXML::getInstance().createXmlFile(beerXmlFile);
      BeerXML::getInstance().toXml("/Export Base", QList<Fermentable const *>{fermentable.get(), fermentableInBase.get()}, beerXmlFile);
      BeerXML::getInstance().toXml("/Export Base", QList<Equipment   const *>{equipment.get()  }, beerXmlFile);
   }
   QString beerXml = readFile(beerXmlFilePath);
   QVERIFY2(beerXml.contains("<FOLDER_PATH>/Kit</FOLDER_PATH>"            ), qPrintable(beerXml));
   QVERIFY2(beerXml.contains("<FOLDER_PATH>/Malts/Base Malts</FOLDER_PATH>"), qPrintable(beerXml));
   QCOMPARE(beerXml.count("<FOLDER_PATH>"), 2);

   //
   // ...and read them relative to the folder being imported into
   //
   beerXml.replace("BeerXML Folder Path Test", "BeerXML Folder Path Reread");
   writeTempFile("folderPaths.xml", beerXml);
   {
      QString message;
      QTextStream messageStream{&message};
      QVERIFY2(BeerXML::getInstance().importFromXML("/Imported BeerXML", beerXmlFilePath, messageStream),
               qPrintable(message));
   }
   auto const rereadEquipment = equipmentNamed("BeerXML Folder Path Reread Equipment");
   QVERIFY2(rereadEquipment, "Equipment not read back from BeerXML");
   QCOMPARE(rereadEquipment->containedInFolderPath(), QString{"Imported BeerXML/Kit"});
   auto const rereadFermentable = ObjectStoreWrapper::findFirstMatching<Fermentable>(
      [](std::shared_ptr<Fermentable> f) { return f->name() == "BeerXML Folder Path Reread Fermentable"; }
   );
   QVERIFY2(rereadFermentable, "Fermentable not read back from BeerXML");
   QCOMPARE(rereadFermentable->containedInFolderPath(), QString{"Imported BeerXML/Malts/Base Malts"});
   auto const rereadFermentableInBase = ObjectStoreWrapper::findFirstMatching<Fermentable>(
      [](std::shared_ptr<Fermentable> f) { return f->name() == "BeerXML Folder Path Reread Fermentable In Base"; }
   );
   QVERIFY2(rereadFermentableInBase, "Fermentable not read back from BeerXML");
   QCOMPARE(rereadFermentableInBase->containedInFolderPath(), QString{"Imported BeerXML"});
   return;
}

void SerializationTests::testEquipmentComparison() {
   auto const original = std::make_shared<Equipment>("Equipment Comparison Test");
   original->setMashTunVolume_l(30.0);
   auto const same = std::make_shared<Equipment>(*original);
   QVERIFY(*original == *same);

   auto const differentLoss = std::make_shared<Equipment>(*original);
   differentLoss->setMashTunLoss_l(1.0);
   QVERIFY2(!(*original == *differentLoss), "Mash tun loss ignored when comparing equipment");

   auto const differentFoundation = std::make_shared<Equipment>(*original);
   differentFoundation->setFoundationVolume_l(3.5);
   QVERIFY2(!(*original == *differentFoundation), "Foundation volume ignored when comparing equipment");

   auto const differentLauterTun = std::make_shared<Equipment>(*original);
   differentLauterTun->setLauterTunVolume_l(40.0);
   QVERIFY2(!(*original == *differentLauterTun), "Lauter tun volume ignored when comparing equipment");
   return;
}

namespace {
   /**
    * \brief Add everything we can export to \c exporter, in the order needed for things to be able to refer to each other.
    *
    * \param exporter
    * \param firstArg For dotBeer, this is the base folder path.  For BeerJSON there is no such parameter.
    */
   template<class Exporter, class... FirstArg> void addEverything(Exporter & exporter, FirstArg... firstArg) {
      exporter.add(firstArg..., UnitTests::allConst<Fermentable >());
      exporter.add(firstArg..., UnitTests::allConst<Hop         >());
      exporter.add(firstArg..., UnitTests::allConst<Misc        >());
      exporter.add(firstArg..., UnitTests::allConst<Yeast       >());
      exporter.add(firstArg..., UnitTests::allConst<Style       >());
      exporter.add(firstArg..., UnitTests::allConst<Equipment   >());
      exporter.add(firstArg..., UnitTests::allConst<Water       >());
      exporter.add(firstArg..., UnitTests::allConst<Mash        >());
      exporter.add(firstArg..., UnitTests::allConst<Boil        >());
      exporter.add(firstArg..., UnitTests::allConst<Fermentation>());
      exporter.add(firstArg..., UnitTests::allConst<Recipe      >());
      return;
   }

   //! \return \c false if there was an error, in which case \c message says what it was
   bool exportEverythingToDotBeer(QString const & filePath, QString & message) {
      QFile outFile{filePath};
      if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
         message = QString{"Unable to open %1"}.arg(filePath);
         return false;
      }
      QTextStream messageAsStream{&message};
      DotBeer::Exporter exporter{outFile, messageAsStream};
      addEverything(exporter, QString{""});
      return exporter.close();
   }
}

void SerializationTests::testStepDuplicates() {
   // Each version of this file has a boil and a fermentation with the same names, and a recipe that uses them
   auto importVersion = [](QString const & recipeName, double const boilTime_mins, double const fermentationTemp_c) {
      QString const filePath = writeTempFile(
         "stepDuplicates.beer",
         QString{R"({
            "DotBeer": {
               "version": "1.0.0",
               "output_by": "Brewken unit tests",
               "timestamp": "2026-12-24T12:00:00Z",
               "boils": [
                  {
                     "name": "Step Duplicates Test Boil",
                     "local_id": "boil_1",
                     "boil_steps": [
                        {
                           "name": "Boil",
                           "step_time": { "unit": "min", "value": %2 }
                        }
                     ]
                  }
               ],
               "fermentations": [
                  {
                     "name": "Step Duplicates Test Fermentation",
                     "local_id": "fermentation_1",
                     "fermentation_steps": [
                        {
                           "name": "Primary",
                           "start_temperature": { "unit": "C", "value": %3 },
                           "step_time": { "unit": "day", "value": 7 }
                        }
                     ]
                  }
               ],
               "recipes": [
                  {
                     "name": "%1",
                     "recipe_type": "all grain",
                     "author": "Test",
                     "batch_size": { "unit": "l", "value": 20 },
                     "efficiency": { "brewhouse": { "unit": "%", "value": 70 } },
                     "boil_id": "boil_1",
                     "fermentation_id": "fermentation_1",
                     "ingredients": { "fermentable_additions": [] }
                  }
               ]
            }
         })"}.arg(recipeName).arg(boilTime_mins).arg(fermentationTemp_c)
      );
      QString message;
      bool const succeeded = importDotBeerFile(filePath, message);
      if (!succeeded) {
         qCritical() << Q_FUNC_INFO << message;
      }
      return succeeded ? UnitTests::findByName<Recipe>(recipeName) : nullptr;
   };

   auto const original = importVersion("Step Duplicates Test Recipe 1", 60.0, 18.0);
   QVERIFY(original && original->boil() && original->fermentation());
   QCOMPARE(original->boil()->boilTime_mins(), 60.0);

   // Different boil time and fermentation temperature: must not be treated as duplicates
   auto const different = importVersion("Step Duplicates Test Recipe 2", 90.0, 12.0);
   QVERIFY(different && different->boil() && different->fermentation());
   QCOMPARE(different->boil()->boilTime_mins(), 90.0);
   QCOMPARE(different->fermentation()->steps().first()->startTemp_c().value_or(0.0), 12.0);
   // Of course, importing the second file must not have changed what we got from the first
   QCOMPARE(original->boil()->boilTime_mins(), 60.0);
   QCOMPARE(original->fermentation()->steps().first()->startTemp_c().value_or(0.0), 18.0);

   // Same boil time and fermentation temperature: should be treated as duplicates
   auto const same = importVersion("Step Duplicates Test Recipe 3", 60.0, 18.0);
   QVERIFY(same && same->boil() && same->fermentation());
   QCOMPARE(same->boil()        ->key(), original->boil()        ->key());
   QCOMPARE(same->fermentation()->key(), original->fermentation()->key());

   //
   // In BeerXML, there is no separate boil record, so we create a boil for each recipe we read in.  This used to get its
   // starting temperature from the mash of a randomly-chosen recipe with no boil (of which there are a few in the files read
   // in by initTestClass).
   //
   QString const beerXmlFilePath = UnitTests::TestEnvironment::tempDir().filePath("stepDuplicates.xml");
   for (int ii = 0; ii < 10; ++ii) {
      QString const recipeName = QString{"Step Duplicates Test BeerXML Recipe %1"}.arg(QChar{'A' + ii});
      {
         QFile beerXmlFile{beerXmlFilePath};
         QVERIFY(beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
         beerXmlFile.write(
            QString{R"(<?xml version="1.0" encoding="UTF-8"?>
               <RECIPES>
                  <RECIPE>
                     <NAME>%1</NAME>
                     <VERSION>1</VERSION>
                     <TYPE>All Grain</TYPE>
                     <STYLE>
                        <NAME>Step Duplicates Test Style</NAME>
                        <VERSION>1</VERSION>
                        <CATEGORY>Test</CATEGORY>
                        <CATEGORY_NUMBER>1</CATEGORY_NUMBER>
                        <STYLE_LETTER>A</STYLE_LETTER>
                        <STYLE_GUIDE>Test</STYLE_GUIDE>
                        <TYPE>Ale</TYPE>
                        <OG_MIN>1.040</OG_MIN>
                        <OG_MAX>1.050</OG_MAX>
                        <FG_MIN>1.008</FG_MIN>
                        <FG_MAX>1.012</FG_MAX>
                        <IBU_MIN>20</IBU_MIN>
                        <IBU_MAX>30</IBU_MAX>
                        <COLOR_MIN>5</COLOR_MIN>
                        <COLOR_MAX>10</COLOR_MAX>
                     </STYLE>
                     <BREWER>Test</BREWER>
                     <EFFICIENCY>70.0</EFFICIENCY>
                     <BATCH_SIZE>20.0</BATCH_SIZE>
                     <BOIL_SIZE>24.0</BOIL_SIZE>
                     <BOIL_TIME>75.0</BOIL_TIME>
                     <HOPS></HOPS>
                     <FERMENTABLES></FERMENTABLES>
                     <MISCS></MISCS>
                     <YEASTS></YEASTS>
                     <WATERS></WATERS>
                     <MASH>
                        <NAME>Step Duplicates Test Mash</NAME>
                        <VERSION>1</VERSION>
                        <GRAIN_TEMP>20.0</GRAIN_TEMP>
                        <MASH_STEPS>
                           <MASH_STEP>
                              <NAME>Mash In</NAME>
                              <VERSION>1</VERSION>
                              <TYPE>Infusion</TYPE>
                              <INFUSE_AMOUNT>15.0</INFUSE_AMOUNT>
                              <STEP_TEMP>71.5</STEP_TEMP>
                              <STEP_TIME>60.0</STEP_TIME>
                           </MASH_STEP>
                        </MASH_STEPS>
                     </MASH>
                  </RECIPE>
               </RECIPES>)"}.arg(recipeName).toUtf8()
         );
      }
      QString message;
      QTextStream messageAsStream{&message};
      QVERIFY2(BeerXML::getInstance().importFromXML("", beerXmlFilePath, messageAsStream), qPrintable(message));
      auto const recipe = UnitTests::findByName<Recipe>(recipeName);
      QVERIFY(recipe && recipe->boil());
      QCOMPARE(recipe->boil()->boilTime_mins(), 75.0);
      QCOMPARE(recipe->boil()->steps().first()->name(), QString{"Pre-boil for %1"}.arg(recipeName));
      QCOMPARE(recipe->boil()->steps().first()->startTemp_c().value_or(0.0), 71.5);
      // Read the same file in again
      auto const numRecipes = ObjectStoreWrapper::getAllRaw<Recipe>().size();
      QVERIFY2(BeerXML::getInstance().importFromXML("", beerXmlFilePath, messageAsStream), qPrintable(message));
      QCOMPARE(ObjectStoreWrapper::getAllRaw<Recipe>().size(), numRecipes);
   }
   return;
}

void SerializationTests::testJsonNumberPrecision() {
   auto serialized = [](double const value) {
      std::ostringstream output;
      // Two things to note here: braces instead of parentheses on boost::json::value would give us an array; and we need
      // to specify a tab string (as our exporters do), as otherwise JsonUtils::serialize uses Boost.JSON's own format
      JsonUtils::serialize(output, boost::json::value(value), "  ");
      return QString::fromStdString(output.str()).trimmed();
   };
   // 4 US gallons in litres.  This used to be written as 15.1416
   QCOMPARE(serialized(4.0 * 3.785411784), QString{"15.141647136"});
   // Rounding errors should not be shown
   QCOMPARE(serialized(0.1 + 0.2), QString{"0.3"  });
   QCOMPARE(serialized(1.052    ), QString{"1.052"});
   QCOMPARE(serialized(20.0     ), QString{"20"   });
   QCOMPARE(serialized(-0.5     ), QString{"-0.5" });
   for (double const value : {1.0 / 3.0, 1234567.891, 0.000012345678901, 1.0592203947105721}) {
      double const reread = boost::json::parse(serialized(value).toStdString()).to_number<double>();
      QVERIFY2(Utils::FuzzyCompare(value, reread), qPrintable(serialized(value)));
   }
   return;
}

void SerializationTests::testExportWithoutSteps() {
   auto mash         = std::make_shared<Mash        >("Without Steps Test Mash"        );
   auto boil         = std::make_shared<Boil        >("Without Steps Test Boil"        );
   auto fermentation = std::make_shared<Fermentation>("Without Steps Test Fermentation");
   ObjectStoreWrapper::insert(mash        );
   ObjectStoreWrapper::insert(boil        );
   ObjectStoreWrapper::insert(fermentation);

   //
   // In BeerJSON, a recipe contains its mash, boil and fermentation.  So, here, we export the recipe on its own, as it
   // would not be a valid test if we had already exported (and thus corrected) them.
   //
   auto recipe = std::make_shared<Recipe>("Without Steps Test Recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setMash        (mash        );
   recipe->setBoil        (boil        );
   recipe->setFermentation(fermentation);

   auto exportToBeerJson = [](QString const & filePath, auto const &... lists) {
      QFile outFile{filePath};
      if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
         return false;
      }
      QString message;
      QTextStream messageAsStream{&message};
      BeerJson::Exporter exporter{outFile, messageAsStream};
      (exporter.add(lists), ...);
      return exporter.close();
   };
   auto checkCanImportBeerJson = [](QString const & filePath) {
      QString message;
      QTextStream messageAsStream{&message};
      bool const succeeded = BeerJson::import("", filePath, messageAsStream);
      messageAsStream.flush();
      QVERIFY2(succeeded, qPrintable(message));
      return;
   };
   QString const recipeFilePath = UnitTests::TestEnvironment::tempDir().filePath("recipeWithoutSteps.json");
   QVERIFY(exportToBeerJson(recipeFilePath, QList<Recipe const *>{recipe.get()}));
   checkCanImportBeerJson(recipeFilePath);

   // Now the same things on their own.  (The ones above have been corrected, so we need some new ones.)
   auto mash2         = std::make_shared<Mash        >("Without Steps Test Mash 2"        );
   auto boil2         = std::make_shared<Boil        >("Without Steps Test Boil 2"        );
   auto fermentation2 = std::make_shared<Fermentation>("Without Steps Test Fermentation 2");
   ObjectStoreWrapper::insert(mash2        );
   ObjectStoreWrapper::insert(boil2        );
   ObjectStoreWrapper::insert(fermentation2);
   QString const othersFilePath = UnitTests::TestEnvironment::tempDir().filePath("othersWithoutSteps.json");
   QVERIFY(exportToBeerJson(othersFilePath,
                            QList<Mash         const *>{mash2        .get()},
                            QList<Boil         const *>{boil2        .get()},
                            QList<Fermentation const *>{fermentation2.get()}));
   checkCanImportBeerJson(othersFilePath);

   // And similarly for dotBeer
   auto mash3         = std::make_shared<Mash        >("Without Steps Test Mash 3"        );
   auto boil3         = std::make_shared<Boil        >("Without Steps Test Boil 3"        );
   auto fermentation3 = std::make_shared<Fermentation>("Without Steps Test Fermentation 3");
   ObjectStoreWrapper::insert(mash3        );
   ObjectStoreWrapper::insert(boil3        );
   ObjectStoreWrapper::insert(fermentation3);
   QString const dotBeerFilePath = UnitTests::TestEnvironment::tempDir().filePath("withoutSteps.beer");
   QString message;
   QVERIFY2(exportEverythingToDotBeer(dotBeerFilePath, message), qPrintable(message));
   QVERIFY2(importDotBeerFile(dotBeerFilePath, message), qPrintable(message));
   return;
}

void SerializationTests::testReimport() {
   if (!this->pimpl->m_databaseInitiallyEmpty) {
      // ModelPropertyTests, eg, creates things with properties that dotBeer cannot store, so of course they would not be the
      // same when read back in.  This does not affect Meson or CTest, as they run each test on its own.
      QSKIP("This test can't be run in the same process as other test classes");
   }

   //
   // The dotBeer examples, which we imported in initTestClass, plus the default content give us a good mixture of
   // things to export
   //
   {
      QString message;
      QTextStream messageAsStream{&message};
      QDir const dataDir{QDir{CONFIG_TEST_DATA_DIR}.filePath("../data")};
      QStringList const contentFiles = dataDir.entryList({"DefaultContent*"}, QDir::Files, QDir::Name);
      QVERIFY(contentFiles.size() >= 6);
      for (QString const & contentFile : contentFiles) {
         QVERIFY2(DotBeer::import("", dataDir.filePath(contentFile), messageAsStream), qPrintable(message));
      }
   }

   // We also want things that were created in the program, as these can have different default values
   auto fermentable = std::make_shared<Fermentable>("Reimport Test Fermentable");
   fermentable->setFineGrindYield_pct(80.0);
   ObjectStoreWrapper::insert(fermentable);
   auto equipment = std::make_shared<Equipment>("Reimport Test Equipment");
   equipment->setKettleEvaporationPerHour_l(3.0);
   // When we read equipment from dotBeer, we use the batch size if there is no fermenter volume, and we always calculate
   // the pre-boil size, as there is no field for it.
   equipment->setFvVolume_l(25.0);
   equipment->setKettleBoilSize_l(equipment->calculatedPreBoilSize_l());
   ObjectStoreWrapper::insert(equipment);
   auto insertNew = [](auto object) {
      ObjectStoreWrapper::insert(object);
      return;
   };
   insertNew(std::make_shared<Hop         >("Reimport Test Hop"         ));
   insertNew(std::make_shared<Misc        >("Reimport Test Misc"        ));
   insertNew(std::make_shared<Yeast       >("Reimport Test Yeast"       ));
   insertNew(std::make_shared<Style       >("Reimport Test Style"       ));
   insertNew(std::make_shared<Water       >("Reimport Test Water"       ));
   insertNew(std::make_shared<Mash        >("Reimport Test Mash"        ));
   insertNew(std::make_shared<Boil        >("Reimport Test Boil"        ));
   insertNew(std::make_shared<Fermentation>("Reimport Test Fermentation"));
   insertNew(std::make_shared<Recipe      >("Reimport Test Recipe"      ));

   QString const filePath = UnitTests::TestEnvironment::tempDir().filePath("reimport.beer");
   QString message;
   QVERIFY2(exportEverythingToDotBeer(filePath, message), qPrintable(message));
   // We count after the export because, eg, exporting a mash with no steps will add one
   QString const countsBefore = UnitTests::countEverything();
   QVERIFY2(importDotBeerFile(filePath, message), qPrintable(message));
   QVERIFY2(UnitTests::countEverything() == countsBefore,
            qPrintable(QString{"Before: %1\nAfter:  %2\n%3"}.arg(countsBefore, UnitTests::countEverything(), message)));

   return;
}

void SerializationTests::testEquipmentVolumes() {
   //
   // dotBeer: max_volume is the capacity of a vessel; default_batch_size is the default batch size; there is no
   // default pre-boil volume, so we calculate one.  No mash tun means the mash happens in the kettle.
   //
   QString const dotBeerFilePath = writeTempFile("equipmentVolumes.beer", R"({
      "DotBeer": {
         "version": "1.0.0",
         "output_by": "Brewken unit tests",
         "timestamp": "2026-10-27T12:00:00Z",
         "equipments": [
            {
               "name": "dotBeer Volumes Test",
               "local_id": "equip_volumes_test",
               "default_batch_size": { "unit": "l", "value": 23 },
               "grain_absorption_rate": { "unit": "l/kg", "value": 0.8 },
               "foundation_volume": { "unit": "l", "value": 3.5 },
               "kettle": {
                  "max_volume": { "unit": "l", "value": 35 },
                  "loss": { "unit": "l", "value": 2 },
                  "boil_rate_per_hour": { "unit": "l", "value": 4 }
               },
               "fermentation_vessel": {
                  "max_volume": { "unit": "l", "value": 30 },
                  "loss": { "unit": "l", "value": 1 }
               }
            },
            {
               "name": "dotBeer Volumes Test No Batch Size",
               "local_id": "equip_volumes_test_no_batch_size",
               "mash_tun": {
                  "max_volume": { "unit": "l", "value": 40 },
                  "loss": { "unit": "l", "value": 1.5 }
               },
               "kettle": {
                  "max_volume": { "unit": "l", "value": 50 },
                  "loss": { "unit": "l", "value": 2 },
                  "boil_rate_per_hour": { "unit": "l", "value": 4 }
               },
               "fermentation_vessel": {
                  "max_volume": { "unit": "l", "value": 30 },
                  "loss": { "unit": "l", "value": 1 }
               }
            }
         ]
      }
   })");
   {
      QString message;
      QTextStream messageStream{&message};
      QVERIFY2(DotBeer::import("", dotBeerFilePath, messageStream), qPrintable(message));
   }
   auto const allInOne = equipmentNamed("dotBeer Volumes Test");
   QVERIFY2(allInOne, "Equipment not imported from dotBeer");
   QVERIFY(fuzzyComp(allInOne->kettleVolume_l()    , 35.0, 0.0001));
   QVERIFY(fuzzyComp(allInOne->fvVolume_l()        , 30.0, 0.0001));
   QVERIFY(fuzzyComp(allInOne->fvBatchSize_l()     , 23.0, 0.0001));
   // 23 l batch + 2 l kettle loss + 4 l boil-off in an hour
   QVERIFY(fuzzyComp(allInOne->kettleBoilSize_l()  , 29.0, 0.0001));
   QVERIFY(allInOne->mashesInKettle());
   QVERIFY(fuzzyComp(allInOne->mashVesselVolume_l(), 35.0, 0.0001));
   QVERIFY(fuzzyComp(allInOne->foundationVolume_l(),  3.5, 0.0001));
   QVERIFY(allInOne->grainAbsorption_LKg() && fuzzyComp(*allInOne->grainAbsorption_LKg(), 0.8, 0.0001));

   auto const noBatchSize = equipmentNamed("dotBeer Volumes Test No Batch Size");
   QVERIFY2(noBatchSize, "Equipment not imported from dotBeer");
   QVERIFY(!noBatchSize->mashesInKettle());
   QVERIFY(fuzzyComp(noBatchSize->mashVesselVolume_l(), 40.0, 0.0001));
   // With no default_batch_size, we fall back to the fermentation vessel capacity (which is what we used to do)
   QVERIFY(fuzzyComp(noBatchSize->fvBatchSize_l()     , 30.0, 0.0001));
   QVERIFY(fuzzyComp(noBatchSize->kettleBoilSize_l()  , 36.0, 0.0001));

   //
   // dotBeer export: no mash tun written when there isn't one; top-level grain absorption and foundation volume;
   // capacities as max_volume; default batch size but not default pre-boil volume.
   //
   QString const exportFilePath = UnitTests::TestEnvironment::tempDir().filePath("equipmentVolumesExport.beer");
   {
      QFile outFile{exportFilePath};
      QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      QString userMessage;
      QTextStream userMessageAsStream{&userMessage};
      DotBeer::Exporter exporter{outFile, userMessageAsStream};
      exporter.add("", QList<Equipment const *>{allInOne.get(), noBatchSize.get()});
      QVERIFY2(exporter.close(), qPrintable(userMessage));
      outFile.close();
   }
   {
      boost::json::value const exported = boost::json::parse(readFile(exportFilePath).toStdString());
      auto const & equipments = exported.at("DotBeer").at("equipments").as_array();
      QCOMPARE(equipments.size(), std::size_t{2});
      for (auto const & equipmentValue : equipments) {
         auto const & equipment = equipmentValue.as_object();
         auto const valueOf = [](boost::json::value const & measurement) {
            return measurement.at("value").to_number<double>();
         };
         if (equipment.at("name").as_string() == "dotBeer Volumes Test") {
            QVERIFY2(!equipment.contains("mash_tun"), "Mash tun written when mash happens in kettle");
            QVERIFY(fuzzyComp(valueOf(equipment.at("foundation_volume"    )),  3.5, 0.0001));
            QVERIFY(fuzzyComp(valueOf(equipment.at("grain_absorption_rate")),  0.8, 0.0001));
            QVERIFY(fuzzyComp(valueOf(equipment.at("default_batch_size"   )), 23.0, 0.0001));
            QVERIFY(fuzzyComp(valueOf(equipment.at("kettle"             ).at("max_volume")), 35.0, 0.0001));
            QVERIFY(fuzzyComp(valueOf(equipment.at("fermentation_vessel").at("max_volume")), 30.0, 0.0001));
         } else {
            QVERIFY2(equipment.contains("mash_tun"), "Mash tun not written");
            QVERIFY(fuzzyComp(valueOf(equipment.at("mash_tun").at("max_volume")), 40.0, 0.0001));
         }
      }
   }

   //
   // BeerXML: BOIL_SIZE and BATCH_SIZE are the defaults; capacities are extension tags...
   //
   QString const beerXmlFilePath = UnitTests::TestEnvironment::tempDir().filePath("equipmentVolumes.xml");
   {
      QFile beerXmlFile{beerXmlFilePath};
      QVERIFY(beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      BeerXML::getInstance().createXmlFile(beerXmlFile);
      BeerXML::getInstance().toXml("", QList<Equipment const *>{allInOne.get()}, beerXmlFile);
   }
   QString beerXml = readFile(beerXmlFilePath);
   QVERIFY2(beerXml.contains("<BOIL_SIZE>29</BOIL_SIZE>"                  ), qPrintable(beerXml));
   QVERIFY2(beerXml.contains("<BATCH_SIZE>23</BATCH_SIZE>"                ), qPrintable(beerXml));
   QVERIFY2(beerXml.contains("<KETTLE_VOLUME_L>35</KETTLE_VOLUME_L>"      ), qPrintable(beerXml));
   QVERIFY2(beerXml.contains("<FERMENTER_VOLUME_L>30</FERMENTER_VOLUME_L>"), qPrintable(beerXml));
   QVERIFY2(beerXml.contains("<TUN_VOLUME>0</TUN_VOLUME>"                 ), qPrintable(beerXml));
   {
      QString reread = beerXml;
      reread.replace("dotBeer Volumes Test", "BeerXML Volumes Reread");
      writeTempFile("equipmentVolumes.xml", reread);
      QString message;
      QTextStream messageStream{&message};
      QVERIFY2(BeerXML::getInstance().importFromXML("", beerXmlFilePath, messageStream), qPrintable(message));
      auto const fromBeerXml = equipmentNamed("BeerXML Volumes Reread");
      QVERIFY2(fromBeerXml, "Equipment not read back from BeerXML");
      QVERIFY(fuzzyComp(fromBeerXml->kettleVolume_l()  , 35.0, 0.0001));
      QVERIFY(fuzzyComp(fromBeerXml->fvVolume_l()      , 30.0, 0.0001));
      QVERIFY(fuzzyComp(fromBeerXml->fvBatchSize_l()   , 23.0, 0.0001));
      QVERIFY(fuzzyComp(fromBeerXml->kettleBoilSize_l(), 29.0, 0.0001));
      QVERIFY(fromBeerXml->mashesInKettle());
   }
   //
   // ...so, for a BeerXML file from another program, which won't have the extension tags, we use the default volumes
   // as the best guess for the capacities.
   //
   {
      QString reread = beerXml;
      reread.replace("dotBeer Volumes Test", "BeerXML Volumes Without Extension Tags");
      reread.remove(QRegularExpression{"<KETTLE_VOLUME_L>[^<]*</KETTLE_VOLUME_L>"});
      reread.remove(QRegularExpression{"<FERMENTER_VOLUME_L>[^<]*</FERMENTER_VOLUME_L>"});
      writeTempFile("equipmentVolumes.xml", reread);
      QString message;
      QTextStream messageStream{&message};
      QVERIFY2(BeerXML::getInstance().importFromXML("", beerXmlFilePath, messageStream), qPrintable(message));
      auto const fromBeerXml = equipmentNamed("BeerXML Volumes Without Extension Tags");
      QVERIFY2(fromBeerXml, "Equipment not read back from BeerXML");
      QVERIFY(fuzzyComp(fromBeerXml->kettleVolume_l()  , 29.0, 0.0001));
      QVERIFY(fuzzyComp(fromBeerXml->fvVolume_l()      , 23.0, 0.0001));
      QVERIFY(fuzzyComp(fromBeerXml->fvBatchSize_l()   , 23.0, 0.0001));
      QVERIFY(fuzzyComp(fromBeerXml->kettleBoilSize_l(), 29.0, 0.0001));
   }
   return;
}

void SerializationTests::testClearUnusedMashTun() {
   //
   // The mash tun is now an "optional" vessel, like the HLT and lauter tun.  If it has no volume, its loss etc are
   // cleared, but grain absorption and foundation volume (which apply to whichever vessel the mash happens in) are not.
   //
   auto equipment = std::make_shared<Equipment>("Test Equipment With Unused Mash Tun");
   equipment->setKettleVolume_l(30.0);
   equipment->setMashTunVolume_l(0.0);
   equipment->setMashTunLoss_l(1.0);
   equipment->setMashTunWeight_kg(5.0);
   equipment->setMashTunSpecificHeat_calGC(0.12);
   equipment->setMashTunNotes("Leftover notes");
   equipment->setFoundationVolume_l(3.5);
   equipment->setGrainAbsorption_LKg(0.8);
   //
   // Even before we clear them, the mash tun's loss and heat capacity should be ignored in calculations, because, with
   // no mash tun, the mash happens in the kettle.  (This is the case for equipment from before we treated a zero mash
   // tun volume this way, as we don't zero such fields in the DB migration.)
   //
   QVERIFY(equipment->mashesInKettle());
   QVERIFY(fuzzyComp(equipment->strikeWaterAllowance_l()     , 3.5, 0.0001));
   QVERIFY(fuzzyComp(equipment->getLauteringDeadspaceLoss_l(), 0.0, 0.0001));
   QVERIFY(equipment->mashVesselHeatCapacity_kcalC() && fuzzyComp(*equipment->mashVesselHeatCapacity_kcalC(), 0.0, 0.0001));
   QVERIFY(equipment->clearUnusedOptionalVessels());
   QVERIFY(fuzzyComp(equipment->mashTunLoss_l(), 0.0, 0.0001));
   QVERIFY(!equipment->mashTunWeight_kg());
   QVERIFY(!equipment->mashTunSpecificHeat_calGC());
   QVERIFY(equipment->mashTunNotes().isEmpty());
   QVERIFY(fuzzyComp(equipment->foundationVolume_l(), 3.5, 0.0001));
   QVERIFY(equipment->grainAbsorption_LKg() && fuzzyComp(*equipment->grainAbsorption_LKg(), 0.8, 0.0001));
   QVERIFY(fuzzyComp(equipment->strikeWaterAllowance_l(), 3.5, 0.0001));
   return;
}

void SerializationTests::testDotBeerLocked() {
   QString const filePath{
      QDir{CONFIG_TEST_DATA_DIR}.filePath("dotBeer/examples/recipes/AmericanPaleAle.beer")
   };
   QString message;
   QVERIFY2(importDotBeerFile(filePath, message), qPrintable(message));

   // In this example file, the mash is locked and the boil is explicitly not locked
   auto const mash = UnitTests::findByName<Mash>("Single Infusion, Medium Body, Batch Sparge");
   QVERIFY(mash);
   QVERIFY(mash->locked());
   auto const boil = UnitTests::findByName<Boil>("60 Minute Boil with Whirlpool");
   QVERIFY(boil);
   QVERIFY(!boil->locked());
   return;
}

void SerializationTests::testDotBeerTargetMashPh() {
   QString const filePath{
      QDir{CONFIG_TEST_DATA_DIR}.filePath("dotBeer/examples/recipes/AmericanPaleAle.beer")
   };
   QString message;
   QVERIFY2(importDotBeerFile(filePath, message), qPrintable(message));

   // This example recipe has a target mash pH; others don't
   auto const withTarget = UnitTests::findByName<Recipe>("Cascade Pale Ale");
   QVERIFY(withTarget);
   QVERIFY(withTarget->targetMashAcidity_pH());
   QCOMPARE(*withTarget->targetMashAcidity_pH(), 5.35);
   auto const withoutTarget = UnitTests::findByName<Recipe>("Cold Crash Pils");
   QVERIFY(withoutTarget);
   QVERIFY(!withoutTarget->targetMashAcidity_pH());

   // Writing it out is checked in testDotBeerExport
   return;
}

void SerializationTests::testOmitEmptyOptionalFields() {
   auto hopWithNotes = std::make_shared<Hop>("Hop With Real Notes");
   hopWithNotes->setAlpha_pct(5.0);
   hopWithNotes->setNotes("kept hop note");
   auto hopBlank = std::make_shared<Hop>("Hop With Blank Notes");
   hopBlank->setAlpha_pct(5.0);
   hopBlank->setNotes("");
   auto hopWhitespace = std::make_shared<Hop>("Hop With Whitespace Notes");
   hopWhitespace->setAlpha_pct(5.0);
   hopWhitespace->setNotes("   ");
   // BeerJSON and dotBeer accept name: "".  BeerXML NAME is a NonBlankString, so this hop is left out of that file.
   auto hopWithoutName = std::make_shared<Hop>("");
   hopWithoutName->setAlpha_pct(5.0);
   ObjectStoreWrapper::insert(hopWithNotes);
   ObjectStoreWrapper::insert(hopBlank);
   ObjectStoreWrapper::insert(hopWhitespace);
   ObjectStoreWrapper::insert(hopWithoutName);

   auto unrated = std::make_shared<Recipe>("Unrated Empty Optionals");
   // Whitespace-only is the same as blank for a required string: the field stays, with an empty value.
   unrated->setBrewer("   ");
   unrated->setAssistantBrewer("");
   unrated->setNotes("");
   unrated->setTasteNotes("");
   unrated->setTasteRating(std::nullopt);

   auto rated = std::make_shared<Recipe>("Rated With Blank Taste Notes");
   rated->setBrewer("");
   rated->setAssistantBrewer("");
   rated->setNotes("   ");
   rated->setTasteNotes("");
   rated->setTasteRating(35.0);

   auto noted = std::make_shared<Recipe>("Noted With Unset Rating");
   noted->setBrewer("");
   noted->setAssistantBrewer("");
   noted->setNotes("");
   noted->setTasteNotes("clean");
   noted->setTasteRating(std::nullopt);

   ObjectStoreWrapper::insert(unrated);
   ObjectStoreWrapper::insert(rated);
   ObjectStoreWrapper::insert(noted);

   // This recipe's hop list stays empty, but BeerXML requires HOPS anyway
   auto coriander = std::make_shared<Misc>("Coriander");
   ObjectStoreWrapper::insert(coriander);
   auto const corianderAddition = std::make_shared<RecipeAdditionMisc>(*unrated, *coriander);
   corianderAddition->setAddAtTime_mins(5.0);
   unrated->addAddition(corianderAddition);

   QList<Hop const *> const hops{hopWithNotes.get(), hopBlank.get(), hopWhitespace.get(), hopWithoutName.get()};
   // BeerXML cannot round-trip a hop with no name, so that hop stays in the JSON exports only.
   QList<Hop const *> const beerXmlHops{hopWithNotes.get(), hopBlank.get(), hopWhitespace.get()};
   QList<Recipe const *> const recipes{unrated.get(), rated.get(), noted.get()};

   auto const readJsonExport = [](QString const & fileName) {
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath(fileName);
      QFile exportedFile{filePath};
      if (!exportedFile.open(QIODevice::ReadOnly)) {
         return boost::json::value{};
      }
      return boost::json::parse(exportedFile.readAll().toStdString());
   };

   {
      QFile outFile{UnitTests::TestEnvironment::tempDir().filePath("omitEmpty.beerjson")};
      QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      QString userMessage;
      QTextStream userMessageAsStream{&userMessage};
      BeerJson::Exporter exporter{outFile, userMessageAsStream};
      exporter.add(hops);
      // The recipe's misc addition refers to this record by id, so it has to be in the file for re-import.
      exporter.add(QList<Misc const *>{coriander.get()});
      exporter.add(recipes);
      QVERIFY2(exporter.close(), qPrintable(userMessage));
   }
   boost::json::value const beerJson = readJsonExport("omitEmpty.beerjson");
   QVERIFY2(beerJson.is_object(), "BeerJSON export did not parse");
   QString const beerJsonError = checkOmitEmptyJson(beerJson.as_object().at("beerjson").as_object(),
                                                    "hop_varieties",
                                                    "miscellaneous_additions");
   QVERIFY2(beerJsonError.isEmpty(), qPrintable(beerJsonError));

   {
      QFile outFile{UnitTests::TestEnvironment::tempDir().filePath("omitEmpty.beer")};
      QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      QString userMessage;
      QTextStream userMessageAsStream{&userMessage};
      DotBeer::Exporter exporter{outFile, userMessageAsStream};
      exporter.add("", hops);
      // The recipe's misc addition refers to this record by id, so it has to be in the file for re-import.
      exporter.add("", QList<Misc const *>{coriander.get()});
      exporter.add("", recipes);
      QVERIFY2(exporter.close(), qPrintable(userMessage));
   }
   boost::json::value const dotBeer = readJsonExport("omitEmpty.beer");
   QVERIFY2(dotBeer.is_object(), "dotBeer export did not parse");
   QString const dotBeerError = checkOmitEmptyJson(dotBeer.as_object().at("DotBeer").as_object(),
                                                   "hops",
                                                   "misc_additions");
   QVERIFY2(dotBeerError.isEmpty(), qPrintable(dotBeerError));

   QString const beerXmlFilePath = UnitTests::TestEnvironment::tempDir().filePath("omitEmpty.xml");
   {
      QFile beerXmlFile{beerXmlFilePath};
      QVERIFY(beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      BeerXML::getInstance().createXmlFile(beerXmlFile);
      BeerXML::getInstance().toXml("", beerXmlHops, beerXmlFile);
      // STYLE, BOIL_SIZE, BOIL_TIME and MASH are required on a BeerXML recipe.  They are attached after the JSON
      // exports: a mash with no steps is valid BeerXML, and BeerJSON mash_steps has minItems 1.
      auto style = std::make_shared<Style>("Style With Blank Letter");
      style->setCategory("Test");
      style->setStyleGuide("Test");
      // Category number and style letter stay blank.  OG range is set; FG, IBU and color ranges are not set, so their
      // null sentinels should be written.  (Specific gravity below 0.90 is rejected by the BeerXML schema.)
      style->setOgMin(1.040);
      style->setOgMax(1.050);
      ObjectStoreWrapper::insert(style);
      auto boil = std::make_shared<Boil>("Boil For Omit Empty");
      boil->setPreBoilSize_l(20.0);
      ObjectStoreWrapper::insert(boil);
      auto mash = std::make_shared<Mash>("Mash Without Steps");
      ObjectStoreWrapper::insert(mash);
      // An instruction with no interval.  We no longer write the unused hasTimer, timervalue and completed fields, and
      // interval is optional.  A freestanding INSTRUCTION is not valid BeerXML, so it lives on a recipe.
      auto instruction = std::make_shared<Instruction>("Instruction With Blank Timer");
      instruction->setDirections("Heat the water");
      ObjectStoreWrapper::insert(instruction);
      noted->add(instruction);
      for (auto const & recipe : {unrated, rated, noted}) {
         recipe->setStyle(style);
         recipe->setBoil(boil);
         recipe->setMash(mash);
      }
      BeerXML::getInstance().toXml("", recipes, beerXmlFile);
      // CATEGORY_NUMBER and STYLE_LETTER are required BeerXML elements even when blank.
      BeerXML::getInstance().toXml("", QList<Style const *>{style.get()}, beerXmlFile);
      // MASH_STEPS is required even when the mash has no steps.
      BeerXML::getInstance().toXml("", QList<Mash const *>{mash.get()}, beerXmlFile);
      // Mash and mash step NAME are required BeerXML elements, and empty text is valid for both.
      auto unnamedMash = std::make_shared<Mash>("");
      ObjectStoreWrapper::insert(unnamedMash);
      auto unnamedStep = std::make_shared<MashStep>("");
      unnamedStep->setStartTemp_c(65.0);
      unnamedStep->setStepTime_mins(60.0);
      unnamedMash->add(unnamedStep);
      BeerXML::getInstance().toXml("", QList<Mash const *>{unnamedMash.get()}, beerXmlFile);
   }
   QString const beerXml = readFile(beerXmlFilePath);
   QVERIFY2(!beerXml.isEmpty(), "BeerXML export was empty");

   QString const hopWithNotesXml = namedXmlRecord(beerXml, "HOP", "Hop With Real Notes");
   QVERIFY2(hopWithNotesXml.contains("<NOTES>kept hop note</NOTES>"), qPrintable(hopWithNotesXml));
   QString const hopBlankXml = namedXmlRecord(beerXml, "HOP", "Hop With Blank Notes");
   QVERIFY2(!hopBlankXml.contains("<NOTES"), qPrintable(hopBlankXml));
   QString const hopWhitespaceXml = namedXmlRecord(beerXml, "HOP", "Hop With Whitespace Notes");
   QVERIFY2(!hopWhitespaceXml.contains("<NOTES"), qPrintable(hopWhitespaceXml));
   QVERIFY2(namedXmlRecord(beerXml, "HOP", "").isEmpty(), "Hop with a blank name was written to BeerXML");

   // An empty expectedTasteRating means TASTE_RATING (which is optional in BeerXML) should not be written
   auto const recipeXmlError = [](QString const & recipeXml,
                                  QString const & expectedTasteRating,
                                  bool const expectTasteNotes,
                                  bool const expectMiscs) {
      if (recipeXml.isEmpty()) {
         return QString{"Recipe was not exported"};
      }
      if (recipeXml.contains("<NOTES")) {
         return QString{"Recipe notes were written: %1"}.arg(recipeXml);
      }
      if (recipeXml.contains("<ASST_BREWER")) {
         return QString{"Blank assistant brewer was written: %1"}.arg(recipeXml);
      }
      if (!recipeXml.contains("<BREWER></BREWER>")) {
         return QString{"Blank brewer was not written: %1"}.arg(recipeXml);
      }
      if (!recipeXml.contains("<MISCS>") || !recipeXml.contains("<WATERS>")) {
         return QString{"A list that BeerXML requires, even when it's empty, was omitted: %1"}.arg(recipeXml);
      }
      if (expectMiscs && !recipeXml.contains("<NAME>Coriander</NAME>")) {
         return QString{"Misc addition was not written: %1"}.arg(recipeXml);
      }
      if (!recipeXml.contains("<HOPS>") || !recipeXml.contains("<FERMENTABLES>") || !recipeXml.contains("<YEASTS>")) {
         return QString{"A required empty ingredient list was omitted: %1"}.arg(recipeXml);
      }
      bool const tasteRatingOk = expectedTasteRating.isEmpty() ?
         !recipeXml.contains("<TASTE_RATING>") :
         recipeXml.contains(QString{"<TASTE_RATING>%1</TASTE_RATING>"}.arg(expectedTasteRating));
      if (!tasteRatingOk || recipeXml.contains("<TASTE_NOTES>") != expectTasteNotes) {
         return QString{"Taste tags were wrong: %1"}.arg(recipeXml);
      }
      if (expectTasteNotes && !recipeXml.contains("<TASTE_NOTES>clean</TASTE_NOTES>")) {
         return QString{"Taste notes were not written: %1"}.arg(recipeXml);
      }
      return QString{};
   };
   QString const unratedXmlError = recipeXmlError(namedXmlRecord(beerXml, "RECIPE", "Unrated Empty Optionals"), "", false, true);
   QVERIFY2(unratedXmlError.isEmpty(), qPrintable(unratedXmlError));
   QString const ratedXmlError = recipeXmlError(namedXmlRecord(beerXml, "RECIPE", "Rated With Blank Taste Notes"), "35", false, false);
   QVERIFY2(ratedXmlError.isEmpty(), qPrintable(ratedXmlError));
   QString const notedXmlError = recipeXmlError(namedXmlRecord(beerXml, "RECIPE", "Noted With Unset Rating"), "", true, false);
   QVERIFY2(notedXmlError.isEmpty(), qPrintable(notedXmlError));

   QString const styleXml = namedXmlRecord(beerXml, "STYLE", "Style With Blank Letter");
   QVERIFY2(styleXml.contains("<CATEGORY_NUMBER></CATEGORY_NUMBER>"), qPrintable(styleXml));
   QVERIFY2(styleXml.contains("<STYLE_LETTER></STYLE_LETTER>"), qPrintable(styleXml));
   QVERIFY2(styleXml.contains("<OG_MIN>1.04</OG_MIN>") && styleXml.contains("<OG_MAX>1.05</OG_MAX>"), qPrintable(styleXml));
   QVERIFY2(styleXml.contains("<FG_MIN>1</FG_MIN>"   ) && styleXml.contains("<FG_MAX>1</FG_MAX>"   ), qPrintable(styleXml));
   QVERIFY2(styleXml.contains("<IBU_MIN>0</IBU_MIN>" ) && styleXml.contains("<IBU_MAX>0</IBU_MAX>" ), qPrintable(styleXml));
   QVERIFY2(styleXml.contains("<COLOR_MIN>0</COLOR_MIN>") && styleXml.contains("<COLOR_MAX>0</COLOR_MAX>"), qPrintable(styleXml));
   QString const instructionXml = namedXmlRecord(beerXml, "INSTRUCTION", "Instruction With Blank Timer");
   QVERIFY2(instructionXml.contains("<directions>Heat the water</directions>"), qPrintable(instructionXml));
   QVERIFY2(!instructionXml.contains("<timervalue") && !instructionXml.contains("<hasTimer") &&
            !instructionXml.contains("<completed") && !instructionXml.contains("<interval"), qPrintable(instructionXml));
   QString const mashXml = namedXmlRecord(beerXml, "MASH", "Mash Without Steps");
   QVERIFY2(mashXml.contains("<MASH_STEPS>"), qPrintable(mashXml));
   QString const unnamedMashXml = namedXmlRecord(beerXml, "MASH", "");
   QVERIFY2(unnamedMashXml.contains("<NAME></NAME>"), qPrintable(unnamedMashXml));
   int const unnamedStepAt = unnamedMashXml.indexOf("<MASH_STEP>");
   QVERIFY2(unnamedStepAt >= 0 && unnamedMashXml.mid(unnamedStepAt).contains("<NAME></NAME>"),
            qPrintable(unnamedMashXml));

   // Rename before re-import so the records are not treated as duplicates of the ones this test just stored.
   auto const renameForReimport = [](QString const & fileName) {
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath(fileName);
      QString contents = readFile(filePath);
      for (QString const & name : {
              QString{"Hop With Real Notes"},
              QString{"Hop With Blank Notes"},
              QString{"Hop With Whitespace Notes"},
              QString{"Unrated Empty Optionals"},
              QString{"Rated With Blank Taste Notes"},
              QString{"Noted With Unset Rating"},
              QString{"Style With Blank Letter"},
              QString{"Instruction With Blank Timer"},
              QString{"Mash Without Steps"},
              QString{"Coriander"},
           }) {
         contents.replace(name, name + " Reread");
      }
      // The nameless hop is only in the JSON files.  Give it a name so it is not a duplicate of the stored one.
      contents.replace(QString{"\"name\": \"\""}, QString{"\"name\": \"Nameless Hop Reread\""});
      QFile file{filePath};
      if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
         return QString{"Could not rewrite %1"}.arg(fileName);
      }
      file.write(contents.toUtf8());
      return QString{};
   };
   auto const reimportFile = [&renameForReimport](QString const & fileName, auto const & importFile) {
      QString const rewriteError = renameForReimport(fileName);
      if (!rewriteError.isEmpty()) {
         return rewriteError;
      }
      QString message;
      QTextStream messageStream{&message};
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath(fileName);
      if (!importFile(filePath, messageStream)) {
         messageStream.flush();
         return QString{"Could not re-import %1: %2"}.arg(fileName, message);
      }
      return QString{};
   };

   QString const beerJsonReimport = reimportFile("omitEmpty.beerjson", [](QString const & filePath, QTextStream & message) {
      return BeerJson::import("", filePath, message);
   });
   QVERIFY2(beerJsonReimport.isEmpty(), qPrintable(beerJsonReimport));
   QString const dotBeerReimport = reimportFile("omitEmpty.beer", [](QString const & filePath, QTextStream & message) {
      return DotBeer::import("", filePath, message);
   });
   QVERIFY2(dotBeerReimport.isEmpty(), qPrintable(dotBeerReimport));
   QString const beerXmlReimport = reimportFile("omitEmpty.xml", [](QString const & filePath, QTextStream & message) {
      return BeerXML::getInstance().importFromXML("", filePath, message);
   });
   QVERIFY2(beerXmlReimport.isEmpty(), qPrintable(beerXmlReimport));
   return;
}

void SerializationTests::testJsonIntegerRange_data() {
   QTest::addColumn<QString>("valueInFile");
   QTest::addColumn<bool>("shouldImport");
   QTest::addColumn<int>("expectedValue"); // Ignored if we expect the import to fail

   QTest::newRow("zero"                 ) << QString{"0"                   } << true  << 0;
   QTest::newRow("small"                ) << QString{"5"                   } << true  << 5;
   QTest::newRow("decimal-point"        ) << QString{"5.0"                 } << true  << 5;
   QTest::newRow("exponent"             ) << QString{"5e0"                 } << true  << 5;
   QTest::newRow("int-max"              ) << QString{"2147483647"          } << true  << 2147483647;
   QTest::newRow("above-int-max"        ) << QString{"2147483648"          } << false << 0;
   // This is 2³² + 5, so it is 5 if we just discard the top 32 bits
   QTest::newRow("wraps-to-small-number") << QString{"4294967301"          } << false << 0;
   // Boost.JSON stores this one as std::uint64_t...
   QTest::newRow("above-int64-max"      ) << QString{"9223372036854775808" } << false << 0;
   // ...and these ones as double
   QTest::newRow("above-uint64-max"     ) << QString{"18446744073709551616"} << false << 0;
   QTest::newRow("huge"                 ) << QString{"1e30"                } << false << 0;
   // Negative numbers are only possible in BeerJSON, as the dotBeer schema doesn't allow them
   QTest::newRow("negative"             ) << QString{"-5"                  } << true  << -5;
   QTest::newRow("below-int-min"        ) << QString{"-2147483649"         } << false << 0;
   return;
}

void SerializationTests::testJsonIntegerRange() {
   QFETCH(QString, valueInFile);
   QFETCH(bool, shouldImport);
   QFETCH(int, expectedValue);

   auto const checkImport = [&](QString const & formatName, QString const & fileTemplate, auto const & importFile) {
      QString const yeastName = QString{"Integer Range %1 %2"}.arg(formatName, QTest::currentDataTag());
      QString const filePath = writeTempFile(QString{"integerRange.%1"}.arg(formatName),
                                             fileTemplate.arg(yeastName, valueInFile));
      QString message;
      QTextStream messageStream{&message};
      bool const succeeded = importFile(filePath, messageStream);
      messageStream.flush();
      auto const yeast = UnitTests::findByName<Yeast>(yeastName);
      if (shouldImport) {
         QVERIFY2(succeeded, qPrintable(message));
         QVERIFY2(yeast, "Yeast not read in");
         QCOMPARE(yeast->maxReuse(), std::optional<int>{expectedValue});
      } else {
         QVERIFY2(!succeeded, "Should not read in a number that is out of range");
         QVERIFY2(!yeast, "Yeast stored despite failed import");
         // User needs to be able to tell what is wrong with the file
         QVERIFY2(message.contains("max_reuse"), qPrintable(message));
      }
      return;
   };

   checkImport(
      "beerjson",
      R"({"beerjson": {"version": 2.06, "cultures": [
         {"name": "%1", "type": "ale", "form": "dry", "max_reuse": %2}
      ]}})",
      [](QString const & filePath, QTextStream & message) { return BeerJson::import("", filePath, message); }
   );
   if (QTest::currentTestFailed() || valueInFile.startsWith('-')) {
      return;
   }
   checkImport(
      "beer",
      R"({"DotBeer": {"version": "1.3.0", "output_by": "Test", "timestamp": "2026-12-26T12:00:00Z", "cultures": [
         {"name": "%1", "culture_type": "ale", "form": "dry", "max_reuse": %2}
      ]}})",
      [](QString const & filePath, QTextStream & message) { return DotBeer::import("", filePath, message); }
   );
   return;
}

void SerializationTests::testBeerJsonHopAdditionTiming() {
   auto recipe = std::make_shared<Recipe>("Hop timing recipe");
   ObjectStoreWrapper::insert(recipe);
   auto hop = std::make_shared<Hop>("Timing test hop");
   ObjectStoreWrapper::insert(hop);
   auto addition = std::make_shared<RecipeAdditionHop>("Timed hop addition");
   addition->setHop(hop.get());
   addition->setStage(RecipeAddition::Stage::Boil);
   addition->setQuantity(0.020);
   addition->setMeasure(Measurement::PhysicalQuantity::Mass);
   addition->setAddAtTime_mins(0.5);
   recipe->addAddition(addition);

   QString const path = UnitTests::TestEnvironment::tempDir().filePath("hopAdditionTiming.beerjson");
   double const infinity = std::numeric_limits<double>::infinity();
   for (double const duration_mins : {1.0, std::numeric_limits<double>::quiet_NaN(), infinity, -infinity}) {
      addition->setDuration_mins(duration_mins);
      {
         QFile file{path};
         QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
         QString message;
         QTextStream stream{&message};
         BeerJson::Exporter exporter{file, stream};
         exporter.add(QList<Hop const *>{hop.get()});
         exporter.add(QList<Recipe const *>{recipe.get()});
         QVERIFY2(exporter.close(), qPrintable(message));
      }
      auto const json = boost::json::parse(readFile(path).toStdString());
      auto const & ingredients = json.at("beerjson").at("recipes").as_array().at(0).at("ingredients");
      auto const & timing = ingredients.at("hop_additions").as_array().at(0).at("timing");
      auto const & time = timing.at("time");
      QVERIFY(time.at("unit").as_string() == "sec");
      QVERIFY(time.at("value").is_int64());
      QCOMPARE(time.at("value").as_int64(), 30);

      if (!std::isfinite(duration_mins)) {
         QVERIFY(!timing.as_object().contains("duration"));
         continue;
      }
      auto const & duration = timing.at("duration");
      QVERIFY(duration.at("unit").as_string() == "min");
      QVERIFY(duration.at("value").is_int64());
      QCOMPARE(duration.at("value").as_int64(), 1);
   }
}

void SerializationTests::testBeerJsonIntegerTimes_data() {
   QTest::addColumn<double>("stepTime_mins");
   QTest::addColumn<QString>("expectedUnit");
   QTest::addColumn<int>("expectedValue");

   QTest::newRow("zero")                 << 0.0                 << QString{"min"}  << 0;
   QTest::newRow("half-minute")          << 0.5                 << QString{"sec"}  << 30;
   QTest::newRow("one-minute")           << 1.0                 << QString{"min"}  << 1;
   QTest::newRow("fractional-minutes")   << 7.5                 << QString{"sec"}  << 450;
   QTest::newRow("round-to-second")      << 7.01                << QString{"sec"}  << 421;
   QTest::newRow("subsecond-round-up")   << 0.01                << QString{"sec"}  << 1;
   QTest::newRow("one-hour")             << 60.0                << QString{"hr"}   << 1;
   QTest::newRow("ninety-minutes")       << 90.0                << QString{"min"}  << 90;
   QTest::newRow("one-day")              << 1440.0              << QString{"day"}  << 1;
   QTest::newRow("one-week")             << 10080.0             << QString{"week"} << 1;
   QTest::newRow("minute-before-week")   << 10079.0             << QString{"min"}  << 10079;
   QTest::newRow("minute-after-week")    << 10081.0             << QString{"min"}  << 10081;
   QTest::newRow("second-before-week")   << 10080.0 - 1.0 / 60.0 << QString{"sec"}  << 604799;
   QTest::newRow("second-after-week")    << 10080.0 + 1.0 / 60.0 << QString{"sec"}  << 604801;
   QTest::newRow("floating-point-noise") << 60.0 + 1e-6          << QString{"hr"}   << 1;
   QTest::newRow("exceeds-int64-weeks")  << 1e24                 << QString{}       << 0;
   return;
}

void SerializationTests::testBeerJsonIntegerTimes() {
   QFETCH(double, stepTime_mins);
   QFETCH(QString, expectedUnit);
   QFETCH(int, expectedValue);

   auto makeMash = [](QString const & name, double const stepTime_mins) {
      auto mash = std::make_shared<Mash>(name);
      mash->setGrainTemp_c(20.0);
      ObjectStoreWrapper::insert(mash);
      auto step = std::make_shared<MashStep>(name + " step");
      step->setType(MashStep::Type::Infusion);
      step->setStartTemp_c(65.0);
      step->setStepTime_mins(stepTime_mins);
      mash->add(step);
      return mash;
   };
   QString const mashName = QString{"Integer Time Mash %1"}.arg(QTest::currentDataTag());
   auto const mash = makeMash(mashName, stepTime_mins);
   QList<Mash const *> const mashes{mash.get()};

   auto const stepTime = [](boost::json::object const & root,
                            QString const & mashName) -> boost::json::value const * {
      if (!root.contains("mashes")) {
         return nullptr;
      }
      for (auto const & mash : root.at("mashes").as_array()) {
         if (mash.at("name").as_string() != mashName.toStdString()) {
            continue;
         }
         auto const & steps = mash.at("mash_steps").as_array();
         if (steps.empty() || !steps.front().as_object().contains("step_time")) {
            return nullptr;
         }
         return &steps.front().at("step_time");
      }
      return nullptr;
   };

   QString const beerJsonPath = UnitTests::TestEnvironment::tempDir().filePath("integerTimes.beerjson");
   if (expectedUnit.isEmpty()) {
      auto const verifyFailedExport = [](QString const & path, auto const & records, QString const & field) {
         QByteArray const original{"Existing BeerJSON export"};
         {
            QFile file{path};
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(original), original.size());
         }
         {
            QSaveFile outFile{path};
            QVERIFY(outFile.open(QIODevice::WriteOnly));
            QString message;
            QTextStream stream{&message};
            BeerJson::Exporter exporter{outFile, stream};
            exporter.add(records);
            QVERIFY(!exporter.close());
            stream.flush();
            QVERIFY2(message.contains(field), qPrintable(message));
            QCOMPARE(outFile.pos(), 0);
         }
         QFile savedFile{path};
         QVERIFY(savedFile.open(QIODevice::ReadOnly));
         QCOMPARE(savedFile.readAll(), original);
      };

      auto const validMash = makeMash(mashName + " valid", 60.0);
      verifyFailedExport(beerJsonPath, QList<Mash const *>{validMash.get(), mash.get()}, "step_time");

      auto boil = std::make_shared<Boil>("Out-of-range boil time");
      ObjectStoreWrapper::insert(boil);
      boil->setBoilTime_mins(stepTime_mins);
      QCOMPARE(boil->boilTime_mins(), stepTime_mins);
      verifyFailedExport(beerJsonPath, QList<Boil const *>{boil.get()}, "boil_time");
      return;
   }
   {
      QSaveFile outFile{beerJsonPath};
      QVERIFY(outFile.open(QIODevice::WriteOnly));
      QString userMessage;
      QTextStream userMessageAsStream{&userMessage};
      BeerJson::Exporter exporter{outFile, userMessageAsStream};
      exporter.add(mashes);
      QVERIFY2(exporter.close(), qPrintable(userMessage));
      QVERIFY(outFile.commit());
   }
   boost::json::value beerJson;
   {
      QFile exportedFile{beerJsonPath};
      QVERIFY(exportedFile.open(QIODevice::ReadOnly));
      beerJson = boost::json::parse(exportedFile.readAll().toStdString());
   }
   QVERIFY2(beerJson.is_object(), "BeerJSON export did not parse");
   auto const & beerJsonRoot = beerJson.as_object().at("beerjson").as_object();
   auto const * const beerJsonTime = stepTime(beerJsonRoot, mashName);
   QVERIFY2(beerJsonTime && beerJsonTime->is_object(), "BeerJSON step time missing");
   QCOMPARE(QString::fromStdString(std::string{beerJsonTime->as_object().at("unit").as_string()}), expectedUnit);
   QVERIFY2(beerJsonTime->as_object().at("value").is_int64(), "BeerJSON time was not written as an integer");
   QCOMPARE(beerJsonTime->as_object().at("value").to_number<int>(), expectedValue);

   // dotBeer preserves fractional minutes at the writer's supported precision.
   if (stepTime_mins == 7.5) {
      QString const path = UnitTests::TestEnvironment::tempDir().filePath("integerTimes.beer");
      {
         QFile outFile{path};
         QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
         QString userMessage;
         QTextStream userMessageAsStream{&userMessage};
         DotBeer::Exporter exporter{outFile, userMessageAsStream};
         exporter.add("", mashes);
         QVERIFY2(exporter.close(), qPrintable(userMessage));
      }
      QFile exportedFile{path};
      QVERIFY(exportedFile.open(QIODevice::ReadOnly));
      auto const dotBeer = boost::json::parse(exportedFile.readAll().toStdString());
      auto const * const dotBeerTime = stepTime(dotBeer.at("DotBeer").as_object(), mashName);
      QVERIFY2(dotBeerTime && dotBeerTime->is_object(), "dotBeer step time missing");
      QVERIFY(dotBeerTime->at("unit").as_string() == "min");
      QCOMPARE(dotBeerTime->at("value").to_number<double>(), stepTime_mins);
   }

   QString beerJsonText;
   {
      QFile exportedFile{beerJsonPath};
      QVERIFY(exportedFile.open(QIODevice::ReadOnly));
      beerJsonText = QString::fromUtf8(exportedFile.readAll());
   }
   QString const rereadName = mashName + " Reread";
   beerJsonText.replace(mashName, rereadName);
   QString const rereadPath = UnitTests::TestEnvironment::tempDir().filePath("integerTimesReread.beerjson");
   {
      QFile rereadFile{rereadPath};
      QVERIFY(rereadFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      rereadFile.write(beerJsonText.toUtf8());
   }
   QString message;
   QTextStream messageStream{&message};
   QVERIFY2(BeerJson::import("", rereadPath, messageStream), qPrintable(message));
   auto const reread = UnitTests::findByName<Mash>(rereadName);
   QVERIFY2(reread && !reread->mashSteps().isEmpty(), "Mash not read back");
   QVERIFY(fuzzyComp(reread->mashSteps().first()->stepTime_mins(), std::round(stepTime_mins * 60.0) / 60.0, 0.0001));
   return;
}

void SerializationTests::testYeastPacketSize() {
   //
   // One yeast whose packet size is measured by mass, one by volume, and one whose packet size isn't known
   //
   QString const dryName    {"Packet Size Test Dry Yeast"    };
   QString const liquidName {"Packet Size Test Liquid Yeast" };
   QString const unknownName{"Packet Size Test Unknown Yeast"};
   auto dryYeast = std::make_shared<Yeast>(dryName);
   dryYeast->setForm(Yeast::Form::Dry);
   dryYeast->setPacketSize(Measurement::Amount{11.5, Measurement::Units::grams});
   auto liquidYeast = std::make_shared<Yeast>(liquidName);
   liquidYeast->setForm(Yeast::Form::Liquid);
   liquidYeast->setPacketSize(Measurement::Amount{125.0, Measurement::Units::milliliters});
   liquidYeast->setCellsPerPacket_billions(187.5);
   auto unknownYeast = std::make_shared<Yeast>(unknownName);
   ObjectStoreWrapper::insert(dryYeast);
   ObjectStoreWrapper::insert(liquidYeast);
   ObjectStoreWrapper::insert(unknownYeast);

   // Packet size is held in canonical units
   QVERIFY(dryYeast->packetSizeQuantity());
   QVERIFY(fuzzyComp(*dryYeast->packetSizeQuantity(), 0.0115, 0.000001));
   QVERIFY(dryYeast->packetSizeUnit() == &Measurement::Units::kilograms);
   QVERIFY(liquidYeast->packetSizeQuantity());
   QVERIFY(fuzzyComp(*liquidYeast->packetSizeQuantity(), 0.125, 0.000001));
   QVERIFY(liquidYeast->packetSizeUnit() == &Measurement::Units::liters);
   QVERIFY(!unknownYeast->packetSize());

   // Two yeasts that differ only in packet size are not the same (eg for duplicate detection on import)
   {
      Yeast otherPacketSize{*dryYeast};
      otherPacketSize.setPacketSize(Measurement::Amount{10.0, Measurement::Units::grams});
      QVERIFY2(!(otherPacketSize == *dryYeast), "Yeasts with different packet sizes treated as the same");
      otherPacketSize.setPacketSize(dryYeast->packetSize());
      QVERIFY2(otherPacketSize == *dryYeast, "Yeasts with the same packet size treated as different");
      otherPacketSize.setCellsPerPacket_billions(115.0);
      QVERIFY2(!(otherPacketSize == *dryYeast), "Yeasts with different cells per packet treated as the same");
   }

   //
   // Only recipes that measure the yeast in packets are affected by a change to its packet size
   //
   auto addYeastToNewRecipe = [](QString const & recipeName,
                                 Yeast & yeast,
                                 double const quantity,
                                 Measurement::PhysicalQuantity const measure) {
      auto recipe = std::make_shared<Recipe>(recipeName);
      ObjectStoreWrapper::insert(recipe);
      auto addition = std::make_shared<RecipeAdditionYeast>(recipeName + " Yeast Addition");
      addition->setYeast(&yeast);
      addition->setStage(RecipeAddition::Stage::Fermentation);
      addition->setQuantity(quantity);
      addition->setMeasure(measure);
      recipe->addAddition(addition);
      return recipe;
   };
   QCOMPARE(dryYeast->numRecipesMeasuringInPackets(), 0);
   addYeastToNewRecipe("Packet Size Test Recipe By Packet", *dryYeast, 2.0  , Measurement::PhysicalQuantity::Count);
   addYeastToNewRecipe("Packet Size Test Recipe By Mass"  , *dryYeast, 0.023, Measurement::PhysicalQuantity::Mass );
   QCOMPARE(dryYeast->numRecipesMeasuringInPackets(), 1);
   QCOMPARE(liquidYeast->numRecipesMeasuringInPackets(), 0);

   //
   // dotBeer: check what we write, and that we read it back.  (Re-reading also validates against the schema.)
   //
   QList<Yeast const *> const yeasts{dryYeast.get(), liquidYeast.get(), unknownYeast.get()};
   QString const dotBeerFilePath = UnitTests::TestEnvironment::tempDir().filePath("yeastPacketSize.beer");
   {
      QFile outFile{dotBeerFilePath};
      QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      QString userMessage;
      QTextStream userMessageAsStream{&userMessage};
      DotBeer::Exporter exporter{outFile, userMessageAsStream};
      exporter.add("", yeasts);
      QVERIFY2(exporter.close(), qPrintable(userMessage));
      outFile.close();
   }
   {
      QString const dotBeer = readFile(dotBeerFilePath);
      boost::json::value const exported = boost::json::parse(dotBeer.toStdString());
      auto const & root = exported.at("DotBeer").as_object();
      auto const * const dry = findExported(root, "cultures", dryName);
      QVERIFY2(dry, "Dry yeast not exported");
      QVERIFY2(dry->contains("packet_size"), "Packet size not written for dry yeast");
      QVERIFY(dry->at("packet_size").at("unit").as_string() == "kg");
      QVERIFY(fuzzyComp(dry->at("packet_size").at("value").to_number<double>(), 0.0115, 0.000001));
      auto const * const liquid = findExported(root, "cultures", liquidName);
      QVERIFY2(liquid, "Liquid yeast not exported");
      QVERIFY2(liquid->contains("packet_size"), "Packet size not written for liquid yeast");
      QVERIFY(liquid->at("packet_size").at("unit").as_string() == "l");
      QVERIFY(fuzzyComp(liquid->at("packet_size").at("value").to_number<double>(), 0.125, 0.000001));
      QVERIFY2(!dry->contains("cells_per_packet_billions"), "Unset cells per packet written");
      QVERIFY2(liquid->contains("cells_per_packet_billions"), "Cells per packet not written");
      QVERIFY(fuzzyComp(liquid->at("cells_per_packet_billions").to_number<double>(), 187.5, 0.000001));
      auto const * const unknown = findExported(root, "cultures", unknownName);
      QVERIFY2(unknown, "Yeast with no packet size not exported");
      QVERIFY2(!unknown->contains("packet_size"), "Unset packet size written");

      // Rename so the re-read yeasts aren't treated as duplicates
      writeTempFile("yeastPacketSize.beer", QString{dotBeer}.replace("Packet Size Test", "Packet Size dotBeer Reread"));
      QString message;
      QVERIFY2(importDotBeerFile(dotBeerFilePath, message), qPrintable(message));
      auto const dryReread     = UnitTests::findByName<Yeast>("Packet Size dotBeer Reread Dry Yeast"    );
      auto const liquidReread  = UnitTests::findByName<Yeast>("Packet Size dotBeer Reread Liquid Yeast" );
      auto const unknownReread = UnitTests::findByName<Yeast>("Packet Size dotBeer Reread Unknown Yeast");
      QVERIFY2(dryReread && liquidReread && unknownReread, "Yeasts not read back from dotBeer");
      QVERIFY(dryReread   ->packetSize() == dryYeast   ->packetSize());
      QVERIFY(liquidReread->packetSize() == liquidYeast->packetSize());
      QVERIFY(!unknownReread->packetSize());
      QVERIFY(liquidReread->cellsPerPacket_billions() == liquidYeast->cellsPerPacket_billions());
      QVERIFY(!dryReread->cellsPerPacket_billions());
   }

   //
   // We deliberately don't write packet size to BeerXML, as BeerXML has no concept of packets.  (But see
   // BeerXmlTests::testAmounts for how we write amounts that are measured in packets.)
   //
   {
      QString const beerXmlFilePath = UnitTests::TestEnvironment::tempDir().filePath("yeastPacketSize.xml");
      {
         QFile beerXmlFile{beerXmlFilePath};
         QVERIFY(beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
         BeerXML::getInstance().createXmlFile(beerXmlFile);
         BeerXML::getInstance().toXml("", yeasts, beerXmlFile);
      }
      QString const beerXml = readFile(beerXmlFilePath);
      QVERIFY2(!namedXmlRecord(beerXml, "YEAST", dryName).isEmpty(), qPrintable(beerXml));
      QVERIFY2(!beerXml.contains("PACKET"), qPrintable(beerXml));
   }
   return;
}

void SerializationTests::testDotBeerStockPurchases() {
   //
   // Ingredients, and a recipe with a brew log, for the stock purchases to refer to
   //
   auto hop = std::make_shared<Hop>("SP Test Hop");
   hop->setAlpha_pct(5.5);
   ObjectStoreWrapper::insert(hop);
   auto fermentable = std::make_shared<Fermentable>("SP Test Fermentable");
   fermentable->setFineGrindYield_pct(80.0);
   fermentable->setColor_srm(3.0);
   ObjectStoreWrapper::insert(fermentable);
   auto misc = std::make_shared<Misc>("SP Test Misc");
   ObjectStoreWrapper::insert(misc);
   auto yeast = std::make_shared<Yeast>("SP Test Yeast");
   yeast->setForm(Yeast::Form::Dry);
   ObjectStoreWrapper::insert(yeast);
   auto recipe = std::make_shared<Recipe>("SP Test Recipe");
   ObjectStoreWrapper::insert(recipe);
   auto brewLog = makeBrewLog(*recipe, "SP Test Brew");

   QDate const dateOrdered {2026, 4,  2};
   QDate const dateReceived{2026, 4,  6};
   QDate const dateUsed1   {2026, 5,  9};
   QDate const dateUsed2   {2026, 6, 15};

   //
   // Hop purchase: received, with per-batch details, prices and two uses, one of them in the recipe's brew log
   //
   auto hopPurchase = std::make_shared<StockPurchaseHop>("SP Test Hop Purchase");
   hopPurchase->setIngredient(*hop);
   hopPurchase->setName("SP Test Hop Purchase");
   hopPurchase->setDateOrdered (dateOrdered );
   hopPurchase->setDateReceived(dateReceived);
   hopPurchase->setSupplier("SP Test Supplier");
   hopPurchase->setAmount(Measurement::Amount{0.102, Measurement::Units::kilograms});
   hopPurchase->setAmountOrdered(Measurement::Amount{0.100, Measurement::Units::kilograms});
   hopPurchase->setYear("2025");
   hopPurchase->setAlpha_pct(6.8);
   hopPurchase->setForm(Hop::Form::Pellet);
   // 7.90 is a value that would get truncated to 789 cents if we didn't round when converting from units to cents
   hopPurchase->setPurchasePrice(CurrencyAmount{"EUR", 7.90});
   hopPurchase->setShippingCost (CurrencyAmount{"EUR", 3.50});
   ObjectStoreWrapper::insert(hopPurchase);
   auto addHopUse = [&](QDate const date,
                        double const amount_kg,
                        StockUse::Reason const reason,
                        QString const & comment,
                        std::shared_ptr<BrewLog> const brewLog) {
      auto hopUse = std::make_shared<StockUseHop>();
      hopUse->setDate(date);
      hopUse->setReason(reason);
      hopUse->setComment(comment);
      if (brewLog) {
         hopUse->setBrewLog(brewLog);
      }
      hopPurchase->add(hopUse);
      hopUse->setAmountUsed(Measurement::Amount{amount_kg, Measurement::Units::kilograms});
   };
   addHopUse(dateUsed1, 0.030, StockUse::Reason::Used, "SP Test brew"   , brewLog);
   addHopUse(dateUsed2, 0.010, StockUse::Reason::Lost, "SP Test spilled", nullptr);
   QCOMPARE(hopPurchase->changes().size(), 2);

   //
   // Fermentable purchase: ordered but not yet received, so the amount received is zero
   //
   auto fermentablePurchase = std::make_shared<StockPurchaseFermentable>("SP Test Fermentable Purchase");
   fermentablePurchase->setIngredient(*fermentable);
   fermentablePurchase->setName("SP Test Fermentable Purchase");
   fermentablePurchase->setDateOrdered(dateOrdered);
   fermentablePurchase->setAmount(Measurement::Amount{0.0, Measurement::Units::kilograms});
   fermentablePurchase->setAmountOrdered(Measurement::Amount{25.0, Measurement::Units::kilograms});
   QVERIFY(fermentablePurchase->isOnOrder());
   fermentablePurchase->setColor_srm(3.5);
   ObjectStoreWrapper::insert(fermentablePurchase);

   //
   // Misc purchase with no dates, which can't be exported
   //
   auto miscPurchase = std::make_shared<StockPurchaseMisc>("SP Test Misc Purchase");
   miscPurchase->setIngredient(*misc);
   miscPurchase->setName("SP Test Misc Purchase");
   miscPurchase->setAmount(Measurement::Amount{0.5, Measurement::Units::kilograms});
   ObjectStoreWrapper::insert(miscPurchase);

   //
   // Yeast purchase measured in packets
   //
   auto yeastPurchase = std::make_shared<StockPurchaseYeast>("SP Test Yeast Purchase");
   yeastPurchase->setIngredient(*yeast);
   yeastPurchase->setName("SP Test Yeast Purchase");
   yeastPurchase->setDateReceived(dateReceived);
   yeastPurchase->setAmount(Measurement::Amount{3.0, Measurement::Units::numberOf});
   // Yen have no minor units, so this checks we don't get the amount out by a factor of 100
   yeastPurchase->setPurchasePrice(CurrencyAmount{"JPY", 1500.0});
   ObjectStoreWrapper::insert(yeastPurchase);

   //
   // Export everything, as ImportExport::exportToFile would (ie with the ingredients the purchases refer to)
   //
   auto exportFile = [&](QString const & fileName, bool const includeRecipe, QString & userMessage) {
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath(fileName);
      QFile outFile{filePath};
      if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
         return QString{};
      }
      QTextStream userMessageAsStream{&userMessage};
      DotBeer::Exporter exporter{outFile, userMessageAsStream};
      exporter.add("", QList<Fermentable const *>{fermentable.get()});
      exporter.add("", QList<Hop         const *>{hop        .get()});
      exporter.add("", QList<Misc        const *>{misc       .get()});
      exporter.add("", QList<Yeast       const *>{yeast      .get()});
      if (includeRecipe) {
         exporter.add("", QList<Recipe const *>{recipe.get()});
      }
      exporter.add("", QList<StockPurchaseFermentable const *>{fermentablePurchase.get()});
      exporter.add("", QList<StockPurchaseHop         const *>{hopPurchase        .get()});
      exporter.add("", QList<StockPurchaseMisc        const *>{miscPurchase       .get()});
      exporter.add("", QList<StockPurchaseYeast       const *>{yeastPurchase      .get()});
      if (!exporter.close()) {
         return QString{};
      }
      userMessageAsStream.flush();
      return filePath;
   };

   QString userMessage;
   QString const filePath = exportFile("stockPurchases.beer", true, userMessage);
   QVERIFY(!filePath.isEmpty());
   QVERIFY2(userMessage.contains("SP Test Misc Purchase"), qPrintable(userMessage));
   QString const dotBeer = readFile(filePath);
   {
      boost::json::value const exported = boost::json::parse(dotBeer.toStdString());
      auto const & root = exported.at("DotBeer").as_object();

      QVERIFY2(!root.contains("misc_stock_purchases"), "Undated misc stock purchase should not be exported");

      auto const * const hopPurchaseJson = findExported(root, "hop_stock_purchases", "SP Test Hop Purchase");
      QVERIFY2(hopPurchaseJson, qPrintable(dotBeer));
      QVERIFY(hopPurchaseJson->at("hop_id").as_string() == QString{"Hop_%1"}.arg(hop->key()).toStdString());
      QVERIFY(hopPurchaseJson->at("date_ordered" ).as_string() == "2026-04-02");
      QVERIFY(hopPurchaseJson->at("date_received").as_string() == "2026-04-06");
      QVERIFY(hopPurchaseJson->at("year").as_string() == "2025");
      QVERIFY(hopPurchaseJson->at("form").as_string() == "pellet");
      QVERIFY(fuzzyComp(hopPurchaseJson->at("alpha_acid").at("value").to_number<double>(), 6.8, 0.0001));
      QVERIFY(fuzzyComp(hopPurchaseJson->at("amount_ordered" ).at("value").to_number<double>(), 0.100, 0.0000001));
      QVERIFY(fuzzyComp(hopPurchaseJson->at("amount_received").at("value").to_number<double>(), 0.102, 0.0000001));
      QVERIFY(hopPurchaseJson->at("purchase_price").at("iso_alphabetic_code").as_string() == "EUR");
      QVERIFY(fuzzyComp(hopPurchaseJson->at("purchase_price").at("amount").to_number<double>(), 7.90, 0.0001));
      QVERIFY(!hopPurchaseJson->contains("purchase_tax"));
      auto const & hopUses = hopPurchaseJson->at("stock_uses").as_array();
      QCOMPARE(hopUses.size(), 2);
      QVERIFY(hopUses.at(0).at("reason").as_string() == "used");
      QVERIFY(hopUses.at(0).at("note").as_string() == "SP Test brew");
      QVERIFY(hopUses.at(0).at("brew_log_id").as_string() == QString{"BrewLog_%1"}.arg(brewLog->key()).toStdString());
      QVERIFY(hopUses.at(1).at("reason").as_string() == "lost");
      QVERIFY(!hopUses.at(1).as_object().contains("brew_log_id"));

      // The brew log the stock use refers to must have that local ID
      auto const * const recipeJson = findExported(root, "recipes", "SP Test Recipe");
      QVERIFY2(recipeJson, qPrintable(dotBeer));
      QVERIFY(recipeJson->at("brew_logs").at(0).at("local_id") == hopUses.at(0).at("brew_log_id"));

      // Not received, so amount received is zero
      auto const * const fermentablePurchaseJson =
         findExported(root, "fermentable_stock_purchases", "SP Test Fermentable Purchase");
      QVERIFY2(fermentablePurchaseJson, qPrintable(dotBeer));
      QVERIFY(fermentablePurchaseJson->contains("amount_ordered"));
      QVERIFY(fermentablePurchaseJson->contains("amount_received"));
      QVERIFY(fuzzyComp(fermentablePurchaseJson->at("amount_received").at("value").to_number<double>(), 0.0, 0.0000001));
      QVERIFY(!fermentablePurchaseJson->contains("date_received"));
      QVERIFY(fermentablePurchaseJson->contains("color"));

      auto const * const yeastPurchaseJson = findExported(root, "culture_stock_purchases", "SP Test Yeast Purchase");
      QVERIFY2(yeastPurchaseJson, qPrintable(dotBeer));
      QVERIFY(yeastPurchaseJson->at("amount_received").at("unit").as_string() == "count");
      QVERIFY(fuzzyComp(yeastPurchaseJson->at("amount_received").at("value").to_number<double>(), 3.0, 0.0001));
      QVERIFY(yeastPurchaseJson->at("purchase_price").at("iso_alphabetic_code").as_string() == "JPY");
      QVERIFY(fuzzyComp(yeastPurchaseJson->at("purchase_price").at("amount").to_number<double>(), 1500.0, 0.0001));
   }

   //
   // Without the recipe, the reference to its brew log can't be written
   //
   {
      QString userMessageNoRecipe;
      QString const filePathNoRecipe = exportFile("stockPurchasesNoRecipe.beer", false, userMessageNoRecipe);
      QVERIFY2(userMessageNoRecipe.contains("brew log"), qPrintable(userMessageNoRecipe));
      QString const dotBeerNoRecipe = readFile(filePathNoRecipe);
      QVERIFY2(!dotBeerNoRecipe.contains("brew_log_id"), qPrintable(dotBeerNoRecipe));
      // And the file should still be readable (which includes being valid against the schema)
      QString message;
      writeTempFile("stockPurchasesNoRecipe.beer", QString{dotBeerNoRecipe}.replace("SP Test", "SP NoRecipe"));
      QVERIFY2(importDotBeerFile(filePathNoRecipe, message), qPrintable(message));
   }

   //
   // Read the first file back in, with names changed so that the ingredients and recipe aren't treated as duplicates
   //
   writeTempFile("stockPurchases.beer", QString{dotBeer}.replace("SP Test", "SP Reread"));
   QString message;
   QVERIFY2(importDotBeerFile(filePath, message), qPrintable(message));

   auto const rereadHop = UnitTests::findByName<Hop>("SP Reread Hop");
   QVERIFY(rereadHop);
   auto const rereadHopPurchase = ObjectStoreWrapper::findFirstMatching<StockPurchaseHop>(
      [&rereadHop](StockPurchaseHop const * sp) { return sp->ingredientId() == rereadHop->key(); }
   );
   QVERIFY2(rereadHopPurchase, "Hop stock purchase not read back");
   QCOMPARE(rereadHopPurchase->name(), QString{"SP Reread Hop Purchase"});
   QVERIFY(rereadHopPurchase->dateOrdered () == std::optional<QDate>{dateOrdered });
   QVERIFY(rereadHopPurchase->dateReceived() == std::optional<QDate>{dateReceived});
   QCOMPARE(rereadHopPurchase->supplier(), QString{"SP Reread Supplier"});
   QCOMPARE(rereadHopPurchase->year(), QString{"2025"});
   QVERIFY(rereadHopPurchase->form() == std::optional<Hop::Form>{Hop::Form::Pellet});
   QVERIFY(rereadHopPurchase->alpha_pct() && fuzzyComp(*rereadHopPurchase->alpha_pct(), 6.8, 0.0001));
   QVERIFY(rereadHopPurchase->amountReceived() == hopPurchase->amountReceived());
   QVERIFY(rereadHopPurchase->amountOrdered () == hopPurchase->amountOrdered ());
   std::optional<CurrencyAmount> const expectedPrice   {CurrencyAmount{"EUR", 790}};
   std::optional<CurrencyAmount> const expectedShipping{CurrencyAmount{"EUR", 350}};
   QVERIFY(rereadHopPurchase->purchasePrice() == expectedPrice   );
   QVERIFY(rereadHopPurchase->shippingCost () == expectedShipping);
   QVERIFY(!rereadHopPurchase->purchaseTax());
   auto const rereadHopUses = rereadHopPurchase->changes();
   QCOMPARE(rereadHopUses.size(), 2);
   QVERIFY(rereadHopUses.at(0)->date() == dateUsed1);
   QVERIFY(rereadHopUses.at(0)->reason() == StockUse::Reason::Used);
   QCOMPARE(rereadHopUses.at(0)->comment(), QString{"SP Reread brew"});
   QVERIFY(fuzzyComp(rereadHopUses.at(0)->quantityUsed(), 0.030, 0.0000001));
   auto const rereadBrewLog = rereadHopUses.at(0)->brewLog();
   QVERIFY2(rereadBrewLog, "Stock use not linked to brew log");
   QVERIFY(rereadBrewLog->key() != brewLog->key());
   auto const rereadRecipe = UnitTests::findByName<Recipe>("SP Reread Recipe");
   QVERIFY(rereadRecipe);
   QCOMPARE(rereadBrewLog->recipeId(), rereadRecipe->key());
   QVERIFY(rereadHopUses.at(1)->reason() == StockUse::Reason::Lost);
   QVERIFY(!rereadHopUses.at(1)->brewLog());
   QVERIFY(fuzzyComp(rereadHopPurchase->amountRemaining().quantity, 0.062, 0.0000001));

   auto const rereadFermentable = UnitTests::findByName<Fermentable>("SP Reread Fermentable");
   QVERIFY(rereadFermentable);
   auto const rereadFermentablePurchase = ObjectStoreWrapper::findFirstMatching<StockPurchaseFermentable>(
      [&rereadFermentable](StockPurchaseFermentable const * sp) { return sp->ingredientId() == rereadFermentable->key(); }
   );
   QVERIFY2(rereadFermentablePurchase, "Fermentable stock purchase not read back");
   QVERIFY(!rereadFermentablePurchase->dateReceived());
   QVERIFY(rereadFermentablePurchase->isOnOrder());
   QVERIFY(rereadFermentablePurchase->amountReceived() == fermentablePurchase->amountReceived());
   QVERIFY(rereadFermentablePurchase->amountOrdered () == fermentablePurchase->amountOrdered ());
   QVERIFY(rereadFermentablePurchase->color_srm() && fuzzyComp(*rereadFermentablePurchase->color_srm(), 3.5, 0.01));

   auto const rereadYeast = UnitTests::findByName<Yeast>("SP Reread Yeast");
   QVERIFY(rereadYeast);
   auto const rereadYeastPurchase = ObjectStoreWrapper::findFirstMatching<StockPurchaseYeast>(
      [&rereadYeast](StockPurchaseYeast const * sp) { return sp->ingredientId() == rereadYeast->key(); }
   );
   QVERIFY2(rereadYeastPurchase, "Yeast stock purchase not read back");
   QVERIFY(rereadYeastPurchase->amountReceived() == yeastPurchase->amountReceived());
   QVERIFY(rereadYeastPurchase->purchasePrice() == yeastPurchase->purchasePrice());

   //
   // If we delete the re-read hop purchase and read the file in again, then the recipe is a duplicate, so its brew log
   // is not stored, but we should still read in the (no longer duplicate) hop purchase, just without the link to the
   // brew log.
   //
   ObjectStoreWrapper::hardDelete(*rereadHopPurchase);
   QVERIFY2(importDotBeerFile(filePath, message), qPrintable(message));
   auto const rereadAgainHopPurchase = ObjectStoreWrapper::findFirstMatching<StockPurchaseHop>(
      [&rereadHop](StockPurchaseHop const * sp) { return sp->ingredientId() == rereadHop->key(); }
   );
   QVERIFY2(rereadAgainHopPurchase, "Hop stock purchase not read back second time");
   QCOMPARE(rereadAgainHopPurchase->changes().size(), 2);
   QVERIFY(!rereadAgainHopPurchase->changes().at(0)->brewLog());
   QVERIFY2(rereadAgainHopPurchase->changes().at(0)->brewLogId() <= 0,
            qPrintable(QString{"Stock use refers to brew log #%1"}.arg(rereadAgainHopPurchase->changes().at(0)->brewLogId())));

   //
   // Before dotBeer 1.3.0, amount_received was optional.  When it's missing, we should take it to be the amount ordered
   // if there is a date received, and zero otherwise.
   //
   {
      QString const oldDotBeer{R"({
  "DotBeer": {
    "version": "1.2.0",
    "output_by": "SerializationTests",
    "timestamp": "2026-01-01T12:00:00Z",
    "hops": [ { "name": "SP Old Hop", "local_id": "hop_1", "alpha_acid": { "unit": "%", "value": 5.0 } } ],
    "hop_stock_purchases": [
      {
        "name": "SP Old Received",
        "hop_id": "hop_1",
        "date_ordered": "2025-03-01",
        "date_received": "2025-03-05",
        "amount_ordered": { "unit": "g", "value": 200 }
      },
      {
        "name": "SP Old On Order",
        "hop_id": "hop_1",
        "date_ordered": "2025-04-01",
        "amount_ordered": { "unit": "oz", "value": 4 }
      }
    ]
  }
})"};
      QString const oldFilePath = writeTempFile("stockPurchasesOld.beer", oldDotBeer);
      QVERIFY2(importDotBeerFile(oldFilePath, message), qPrintable(message));
      auto const oldReceived = UnitTests::findByName<StockPurchaseHop>("SP Old Received");
      auto const oldOnOrder  = UnitTests::findByName<StockPurchaseHop>("SP Old On Order" );
      QVERIFY(oldReceived);
      QVERIFY(oldOnOrder );
      QVERIFY(fuzzyComp(oldReceived->amountReceived().quantity, 0.200, 0.0000001));
      QVERIFY(!oldReceived->isOnOrder());
      QVERIFY(fuzzyComp(oldOnOrder->amountReceived().quantity, 0.0, 0.0000001));
      QVERIFY(oldOnOrder->isOnOrder());
      QVERIFY(oldOnOrder->amountOrdered());
      QVERIFY(fuzzyComp(oldOnOrder->amountOrdered()->quantity, 0.1133980925, 0.0000001));
   }
   return;
}

void SerializationTests::testFermentableYieldRequiredOnImport() {
   auto fermentablesNamed = [](QString const & name) {
      return ObjectStoreWrapper::findAllMatching<Fermentable>(
         [&name](Fermentable const * fermentable) { return fermentable->name() == name; }
      );
   };
   auto hasZeroFineGrindYield = [](Fermentable const & fermentable) {
      return fermentable.fineGrindYield_pct() && *fermentable.fineGrindYield_pct() == 0.0;
   };

   //
   // BeerXML
   //
   auto makeFermentableXml = [](QString const & name, QString const & type, QString const & yieldFields) {
      return QString{
         " <FERMENTABLE>\n"
         "  <NAME>%1</NAME><VERSION>1</VERSION><TYPE>%2</TYPE><AMOUNT>1</AMOUNT>%3<COLOR>2</COLOR>\n"
         " </FERMENTABLE>\n"
      }.arg(name, type, yieldFields);
   };
   auto importBeerXml = [](QString const & fermentablesXml, QString & message) {
      QString const filePath = writeTempFile(
         "fermentableYields.xml",
         "<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?>\n<FERMENTABLES>\n" + fermentablesXml + "</FERMENTABLES>\n"
      );
      message.clear();
      QTextStream messageStream{&message};
      return BeerXML::getInstance().importFromXML("", filePath, messageStream);
   };
   QString const beerXmlFermentables =
      makeFermentableXml("Yield Test Hulls"      , "Adjunct", "<YIELD>0</YIELD>") +
      makeFermentableXml("Yield Test Zero Grain" , "Grain"  , "<YIELD>0</YIELD>") +
      makeFermentableXml("Yield Test Normal"     , "Grain"  , "<YIELD>80</YIELD>") +
      makeFermentableXml("Yield Test Coarse Only", "Grain"  , "<YIELD>0</YIELD>"
                                                              "<COARSE_GRIND_YIELD>78</COARSE_GRIND_YIELD>");
   QString message;
   QVERIFY2(importBeerXml(beerXmlFermentables, message), qPrintable(message));

   for (char const * const name : {"Yield Test Hulls", "Yield Test Zero Grain"}) {
      auto const matches = fermentablesNamed(name);
      QCOMPARE(matches.size(), 1);
      QVERIFY2(hasZeroFineGrindYield(*matches.first()), qPrintable(QString{"Yield of %1 should be 0"}.arg(name)));
   }
   {
      auto const matches = fermentablesNamed("Yield Test Coarse Only");
      QCOMPARE(matches.size(), 1);
      QVERIFY2(!matches.first()->fineGrindYield_pct(), "Fine grind yield should not be set when there is a coarse one");
      QVERIFY(matches.first()->coarseGrindYield_pct() &&
              fuzzyComp(*matches.first()->coarseGrindYield_pct(), 78.0, 0.001));
   }
   // The user should be told about the grain (as a yield of 0 is suspicious), but not about anything else
   QVERIFY2( message.contains("Yield Test Zero Grain" ), qPrintable(message));
   QVERIFY2(!message.contains("Yield Test Hulls"      ), qPrintable(message));
   QVERIFY2(!message.contains("Yield Test Normal"     ), qPrintable(message));
   QVERIFY2(!message.contains("Yield Test Coarse Only"), qPrintable(message));

   // Reading the same file again should find only duplicates, and so should not give any warnings
   QVERIFY2(importBeerXml(beerXmlFermentables, message), qPrintable(message));
   QVERIFY2(!message.contains("Yield Test"), qPrintable(message));
   for (char const * const name : {"Yield Test Hulls",
                                   "Yield Test Zero Grain",
                                   "Yield Test Normal",
                                   "Yield Test Coarse Only"}) {
      QVERIFY2(fermentablesNamed(QString{"%1 (1)"}.arg(name)).isEmpty(),
               qPrintable(QString{"%1 duplicated"}.arg(name)));
   }

   //
   // dotBeer: writing out something with a yield of 0 and reading it back in should give us a duplicate.  (This didn't
   // work when we treated BeerXML YIELD of 0 as "not set", because "not set" is not the same as 0.)
   //
   QString const dotBeerFilePath = UnitTests::TestEnvironment::tempDir().filePath("fermentableYields.beer");
   {
      QFile dotBeerFile{dotBeerFilePath};
      QVERIFY(dotBeerFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      QTextStream messageStream{&message};
      DotBeer::Exporter exporter{dotBeerFile, messageStream};
      exporter.add("", QList<Fermentable const *>{fermentablesNamed("Yield Test Hulls").first()});
      QVERIFY(exporter.close());
   }
   message.clear();
   {
      QTextStream messageStream{&message};
      QVERIFY2(DotBeer::import("", dotBeerFilePath, messageStream), qPrintable(message));
   }
   QCOMPARE(fermentablesNamed("Yield Test Hulls").size(), 1);
   QVERIFY2(fermentablesNamed("Yield Test Hulls (1)").isEmpty(),
            "Fermentable with yield of 0 duplicated by dotBeer import");

   //
   // BeerJSON: fine_coarse_difference on its own is valid but isn't enough for us
   //
   QString const beerJsonFilePath = writeTempFile("fermentableYields.json", R"({
      "beerjson": {
         "version": 2.06,
         "fermentables": [
            {
               "name": "Yield Test Difference Only",
               "type": "other",
               "yield": { "fine_coarse_difference": { "unit": "%", "value": 1.2 } },
               "color": { "unit": "SRM", "value": 2 }
            },
            {
               "name": "Yield Test Potential Only",
               "type": "grain",
               "yield": { "potential": { "unit": "sg", "value": 1.037 } },
               "color": { "unit": "SRM", "value": 2 }
            }
         ]
      }
   })");
   message.clear();
   {
      QTextStream messageStream{&message};
      QVERIFY2(BeerJson::import("", beerJsonFilePath, messageStream), qPrintable(message));
   }
   {
      auto const matches = fermentablesNamed("Yield Test Difference Only");
      QCOMPARE(matches.size(), 1);
      QVERIFY(hasZeroFineGrindYield(*matches.first()));
      QVERIFY(matches.first()->coarseFineDiff_pct() && fuzzyComp(*matches.first()->coarseFineDiff_pct(), 1.2, 0.001));
   }
   {
      auto const matches = fermentablesNamed("Yield Test Potential Only");
      QCOMPARE(matches.size(), 1);
      QVERIFY(!matches.first()->fineGrindYield_pct() && matches.first()->potentialYield_sg());
   }
   // Even though the type is "other", the difference implies that the yield isn't 0, so the user should be told
   QVERIFY2( message.contains("Yield Test Difference Only"), qPrintable(message));
   QVERIFY2(!message.contains("Yield Test Potential Only" ), qPrintable(message));

   // Check long lists of names get cut short
   QString manyFermentables;
   for (int ii = 1; ii <= 13; ++ii) {
      manyFermentables += makeFermentableXml(QString{"Yield Test Many #%1#"}.arg(ii), "Grain", "<YIELD>0</YIELD>");
   }
   QVERIFY2(importBeerXml(manyFermentables, message), qPrintable(message));
   QVERIFY2( message.contains("Yield Test Many #10#"), qPrintable(message));
   QVERIFY2(!message.contains("Yield Test Many #11#"), qPrintable(message));
   QVERIFY2( message.contains("and 3 more"          ), qPrintable(message));
   return;
}

namespace {
   //! \brief How many of each type of object we have in memory (for those that are used in \c testFailedImport)
   std::map<QString, int> objectCounts() {
      std::map<QString, int> counts;
      auto const addCount = [&counts]<class NE>() {
         counts.emplace(NE::staticMetaObject.className(), ObjectStoreTyped<NE>::getInstance().size());
         return;
      };
      addCount.operator()<Boil                     >();
      addCount.operator()<BoilStep                 >();
      addCount.operator()<BrewLog                  >();
      addCount.operator()<Equipment                >();
      addCount.operator()<Fermentable              >();
      addCount.operator()<Fermentation             >();
      addCount.operator()<FermentationStep         >();
      addCount.operator()<Hop                      >();
      addCount.operator()<Mash                     >();
      addCount.operator()<MashStep                 >();
      addCount.operator()<Misc                     >();
      addCount.operator()<Recipe                   >();
      addCount.operator()<RecipeAdditionFermentable>();
      addCount.operator()<RecipeAdditionHop        >();
      addCount.operator()<RecipeAdditionMisc       >();
      addCount.operator()<RecipeAdditionYeast      >();
      addCount.operator()<Style                    >();
      addCount.operator()<Water                    >();
      addCount.operator()<Yeast                    >();
      counts.emplace("Folder<Hop>"   , ObjectStoreTyped<Folder<Hop   >>::getInstance().size());
      counts.emplace("Folder<Recipe>", ObjectStoreTyped<Folder<Recipe>>::getInstance().size());
      return counts;
   }

   //! \brief How many rows there are in each table in the database
   std::map<QString, int> tableRowCounts() {
      std::map<QString, int> counts;
      QSqlDatabase db = Database::instance().sqlDatabase();
      for (QString const & tableName : db.tables()) {
         BtSqlQuery query{db};
         query.prepare(QString{"SELECT COUNT(*) FROM %1"}.arg(tableName));
         counts.emplace(tableName, query.exec() && query.next() ? query.value(0).toInt() : -1);
      }
      return counts;
   }

   bool runSql(QString const & sql) {
      QSqlDatabase db = Database::instance().sqlDatabase();
      BtSqlQuery query{db};
      query.prepare(sql);
      return query.exec();
   }
}

void SerializationTests::testFailedImport() {
   //
   // Start with a file that uses most of the features of dotBeer, and change the names in it so that things don't get
   // skipped as duplicates of ones we already read in.
   //
   QString const nameSuffix{" - Failed Import Test"};
   boost::json::value document = boost::json::parse(
      readFile(QDir{CONFIG_TEST_DATA_DIR}.filePath("dotBeer/examples/recipes/AmericanPaleAle.beer")).toStdString(),
      {},
      boost::json::parse_options{.allow_comments = true}
   );
   for (auto & [sectionName, section] : document.at("DotBeer").as_object()) {
      if (section.is_array()) {
         for (auto & record : section.as_array()) {
            record.at("name") = std::string{record.at("name").as_string()} + nameSuffix.toStdString();
         }
      }
   }

   //
   // Now add a second recipe, and then make a copy of the file where that recipe refers to a hop that isn't in the file.
   // This is something that the JSON schema can't catch, so we won't find the problem until after everything else in the
   // file has been read in and stored.
   //
   boost::json::array & recipes = document.at("DotBeer").at("recipes").as_array();
   // NB: Brace initialisation here would give us an array containing a copy of the recipe
   boost::json::value const recipeCopy = recipes.at(0);
   recipes.push_back(recipeCopy);
   recipes.at(1).at("name") = "Second Recipe" + nameSuffix.toStdString();
   QString const goodFile = writeTempFile("failedImportGood.beer",
                                          QString::fromStdString(boost::json::serialize(document)));
   recipes.at(1).at("ingredients").at("hop_additions").at(0).at("hop_id") = "no_such_hop";
   QString const badFile = writeTempFile("failedImportBad.beer",
                                         QString::fromStdString(boost::json::serialize(document)));

   auto const recipeNamed = [&nameSuffix](QString const & name) {
      return UnitTests::findByName<Recipe>(name + nameSuffix);
   };

   auto cleanup = qScopeGuard([]() {
      runSql("DROP TRIGGER IF EXISTS refuse_second_recipe");
      return;
   });

   auto const objectCountsBefore   = objectCounts();
   auto const tableRowCountsBefore = tableRowCounts();
   QString const targetFolder{"/Failed Import Test"};
   auto const importFile = [&targetFolder](QString const & filePath, QString & message) {
      message.clear();
      QTextStream messageStream{&message};
      return DotBeer::import(targetFolder, filePath, messageStream);
   };
   QString message;

   //
   // Undoing things in memory should not result in any attempt to update things that are no longer in the database.  We
   // can't easily check for this directly, but, if there were one, ObjectStore would log an error, so we look out for
   // that.  (We can't use QTest::failOnWarning because we are not using Qt Test's message handler -- see
   // TestEnvironment::useApplicationLogging.)
   //
   static int numFailedUpdates = 0;
   static QtMessageHandler previousMessageHandler = nullptr;
   numFailedUpdates = 0;
   previousMessageHandler = qInstallMessageHandler(
      [](QtMsgType type, QMessageLogContext const & context, QString const & logMessage) {
         if (logMessage.contains("affected 0 rows")) {
            ++numFailedUpdates;
         }
         previousMessageHandler(type, context, logMessage);
         return;
      }
   );
   auto restoreMessageHandler = qScopeGuard([]() { qInstallMessageHandler(previousMessageHandler); return; });

   //
   // Problem with the file.  The first recipe will have been stored, so we also check that the UI gets told to remove it.
   //
   QSignalSpy insertedSpy{&ObjectStoreTyped<Recipe>::getInstance(), &ObjectStoreTyped<Recipe>::signalObjectInserted};
   QSignalSpy deletedSpy {&ObjectStoreTyped<Recipe>::getInstance(), &ObjectStoreTyped<Recipe>::signalObjectDeleted };
   QVERIFY(!importFile(badFile, message));
   QVERIFY2( message.contains("no_such_hop"), qPrintable(message));
   QVERIFY2(!message.contains(Database::writeFailureMessage()), qPrintable(message));
   QCOMPARE(insertedSpy.count(), 1);
   QCOMPARE(deletedSpy .count(), 1);
   QVERIFY(objectCounts()   == objectCountsBefore  );
   QVERIFY(tableRowCounts() == tableRowCountsBefore);
   QVERIFY(!recipeNamed("Cascade Pale Ale"));
   QVERIFY(!Folder<Recipe>::get(targetFolder));

   //
   // Problem with the database, but nothing wrong with the file.  Here we also need to ask the user to restart.
   //
   QVERIFY(runSql(
      "CREATE TEMP TRIGGER refuse_second_recipe BEFORE INSERT ON recipe WHEN NEW.name LIKE 'Second Recipe%' "
      "BEGIN SELECT RAISE(ABORT, 'Insert refused for unit test'); END"
   ));
   QVERIFY(!importFile(goodFile, message));
   QVERIFY2(message.contains(Database::writeFailureMessage()), qPrintable(message));
   QVERIFY(objectCounts()   == objectCountsBefore  );
   QVERIFY(tableRowCounts() == tableRowCountsBefore);

   // Same thing with BeerXML
   QString const beerXmlRecipe{
      "<RECIPE>\n"
      " <NAME>%1</NAME><VERSION>1</VERSION><TYPE>All Grain</TYPE><BREWER>Test</BREWER>\n"
      " <BATCH_SIZE>20</BATCH_SIZE><BOIL_SIZE>25</BOIL_SIZE><BOIL_TIME>60</BOIL_TIME><EFFICIENCY>70</EFFICIENCY>\n"
      " <STYLE>\n"
      "  <NAME>%1 Style</NAME><VERSION>1</VERSION><CATEGORY>Test</CATEGORY>\n"
      "  <CATEGORY_NUMBER>1</CATEGORY_NUMBER><STYLE_LETTER>A</STYLE_LETTER><STYLE_GUIDE>Test</STYLE_GUIDE>\n"
      "  <TYPE>Ale</TYPE><OG_MIN>1.040</OG_MIN><OG_MAX>1.060</OG_MAX><FG_MIN>1.008</FG_MIN><FG_MAX>1.014</FG_MAX>\n"
      "  <IBU_MIN>20</IBU_MIN><IBU_MAX>40</IBU_MAX><COLOR_MIN>4</COLOR_MIN><COLOR_MAX>10</COLOR_MAX>\n"
      " </STYLE>\n"
      " <HOPS></HOPS><FERMENTABLES></FERMENTABLES><MISCS></MISCS><YEASTS></YEASTS><WATERS></WATERS>\n"
      " <MASH>\n"
      "  <NAME>%1 Mash</NAME><VERSION>1</VERSION><GRAIN_TEMP>20</GRAIN_TEMP><MASH_STEPS></MASH_STEPS>\n"
      " </MASH>\n"
      "</RECIPE>\n"
   };
   QString const beerXmlFile = writeTempFile(
      "failedImport.xml",
      QString{"<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?>\n<RECIPES>\n%1%2</RECIPES>\n"}.arg(
         beerXmlRecipe.arg("First BeerXML Recipe"  + nameSuffix),
         beerXmlRecipe.arg("Second Recipe BeerXML" + nameSuffix)
      )
   );
   auto const importBeerXml = [&]() {
      message.clear();
      QTextStream messageStream{&message};
      return BeerXML::getInstance().importFromXML(targetFolder, beerXmlFile, messageStream);
   };
   QVERIFY(!importBeerXml());
   QVERIFY2(message.contains(Database::writeFailureMessage()), qPrintable(message));
   QVERIFY(objectCounts()   == objectCountsBefore  );
   QVERIFY(tableRowCounts() == tableRowCountsBefore);

   //
   // Once the problem is fixed, we should be able to import both files, without restarting
   //
   QVERIFY(runSql("DROP TRIGGER refuse_second_recipe"));
   QVERIFY2(importFile(goodFile, message), qPrintable(message));
   QVERIFY2(importBeerXml(), qPrintable(message));
   for (QString const & name : {QString{"Cascade Pale Ale"}, QString{"Second Recipe"},
                                QString{"First BeerXML Recipe"}, QString{"Second Recipe BeerXML"}}) {
      auto const recipe = recipeNamed(name);
      QVERIFY2(recipe, qPrintable(name));
      QVERIFY(recipe->key() > 0);
      QVERIFY(recipe->style());
   }
   auto const secondRecipe = recipeNamed("Second Recipe");
   QCOMPARE(secondRecipe->hopAdditions().size(), recipeNamed("Cascade Pale Ale")->hopAdditions().size());
   QVERIFY(secondRecipe->hopAdditions().size() > 0);
   for (auto const & addition : secondRecipe->hopAdditions()) {
      QVERIFY(addition->hop());
   }
   QVERIFY(Folder<Recipe>::get(targetFolder));
   QVERIFY(objectCounts() != objectCountsBefore);
   // Every recipe in memory should be in the database, and vice versa
   QCOMPARE(tableRowCounts().at("recipe"), objectCounts().at("Recipe"));

   QCOMPARE(numFailedUpdates, 0);
   return;
}

void SerializationTests::testDefaultContentEncoding() {
   //
   // Same way of finding the data directory as in RecipeCalcTests::testDefaultRecipes
   //
   QDir const dataDir{QDir{CONFIG_TEST_DATA_DIR}.filePath("../data")};
   QFileInfoList const files = dataDir.entryInfoList({"DefaultContent*"}, QDir::Files, QDir::Name);
   QVERIFY(!files.isEmpty());
   for (QFileInfo const & fileInfo : files) {
      QFile file{fileInfo.absoluteFilePath()};
      QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(fileInfo.fileName()));
      QByteArray const contents = file.readAll();
      QStringDecoder decoder{QStringDecoder::Utf8};
      QString const text = decoder(contents);
      QVERIFY2(!decoder.hasError(), qPrintable(fileInfo.fileName() + " is not valid UTF-8"));
      for (QString const & damage : {QString{QChar{QChar::ReplacementCharacter}}, QString{"ï¿½"}}) {
         qsizetype const position = text.indexOf(damage);
         QVERIFY2(position < 0,
                  qPrintable(QString{"Damaged character in %1, near: %2"}.arg(fileInfo.fileName(),
                                                                              text.mid(qMax(0, position - 40), 80))));
      }
   }
   return;
}

void SerializationTests::testYeastTypes() {
   //
   // We export yeasts with one name, and then change the name in the file, so that they don't get skipped as duplicates when
   // we read them back in
   //
   QString const originalName{"Yeast Type Test Original"};
   auto yeastName = [](QString const & prefix, int const type) { return QString{"%1 [%2]"}.arg(prefix).arg(type); };
   int const numTypes = Yeast::typeStringMapping.size();
   QCOMPARE(Yeast::typeDisplayNames.size(), numTypes);
   QList<Yeast const *> yeasts;
   for (int type = 0; type < numTypes; ++type) {
      auto yeast = std::make_shared<Yeast>(yeastName(originalName, type));
      yeast->setType(static_cast<Yeast::Type>(type));
      ObjectStoreWrapper::insert(yeast);
      yeasts.append(yeast.get());
   }

   for (QString const extension : {"beer", "xml", "json"}) {
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath("yeastTypes." + extension);
      QString const newName = "Yeast Type Test " + extension;
      QString message;
      QTextStream messageAsStream{&message};
      {
         QFile outFile{filePath};
         QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
         if (extension == "beer") {
            DotBeer::Exporter exporter{outFile, messageAsStream};
            exporter.add("", yeasts);
            QVERIFY2(exporter.close(), qPrintable(message));
         } else if (extension == "json") {
            BeerJson::Exporter exporter{outFile, messageAsStream};
            exporter.add(yeasts);
            QVERIFY2(exporter.close(), qPrintable(message));
         } else {
            BeerXML::getInstance().createXmlFile(outFile);
            BeerXML::getInstance().toXml("", yeasts, outFile);
         }
      }
      QString contents = readFile(filePath);
      QVERIFY(contents.contains(originalName));
      contents.replace(originalName, newName);
      {
         QFile outFile{filePath};
         QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
         outFile.write(contents.toUtf8());
      }
      bool const succeeded =
         extension == "beer" ? DotBeer ::import("", filePath, messageAsStream) :
         extension == "json" ? BeerJson::import("", filePath, messageAsStream) :
                               BeerXML::getInstance().importFromXML("", filePath, messageAsStream);
      QVERIFY2(succeeded, qPrintable(message));

      for (int type = 0; type < numTypes; ++type) {
         auto const yeast = UnitTests::findByName<Yeast>(yeastName(newName, type));
         QVERIFY2(yeast, qPrintable(yeastName(newName, type)));
         auto const originalType = static_cast<Yeast::Type>(type);
         auto const expectedType =
            (extension == "json" && originalType == Yeast::Type::Wheat) ? Yeast::Type::Ale : originalType;
         QVERIFY2(yeast->type() == expectedType,
                  qPrintable(QString{"%1 yeast was read back from .%2 file as %3"}.arg(
                     Yeast::typeStringMapping[originalType], extension, Yeast::typeStringMapping[yeast->type()]
                  )));
      }
   }
   return;
}

void SerializationTests::testBeerXmlEncodings() {
   //
   // The BeerXML 1.0 standard does not explicitly say which encoding to use, but the XML header line it shows has
   // ISO-8859-1.  However, UTF-8 is more usual these days, and is what we use in our own default content.  We should honour
   // whatever the XML declaration says.  (In XML, no encoding in the declaration means UTF-8.)
   //
   QString const accentedNotes{"Kölsch, Bière de Garde, Nøgne Ø, 15°C, ½"};
   struct Encoding {
      QString                     fermentableName;
      QString                     declaration;
      QStringConverter::Encoding  encoding;
   };
   for (auto const & [fermentableName, declaration, encoding] : {
      Encoding{"Mälz ISO-8859-1" , "<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?>", QStringConverter::Latin1},
      Encoding{"Mälz UTF-8"      , "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"     , QStringConverter::Utf8  },
      Encoding{"Mälz no encoding", "<?xml version=\"1.0\"?>"                        , QStringConverter::Utf8  },
   }) {
      QString const xml = declaration + QString{
         "\n<FERMENTABLES>\n"
         " <FERMENTABLE>\n"
         "  <NAME>%1</NAME><VERSION>1</VERSION><TYPE>Grain</TYPE><AMOUNT>1</AMOUNT><YIELD>80</YIELD><COLOR>2</COLOR>\n"
         "  <NOTES>%2</NOTES>\n"
         " </FERMENTABLE>\n"
         "</FERMENTABLES>\n"
      }.arg(fermentableName, accentedNotes);
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath("beerXmlEncoding.xml");
      {
         QFile file{filePath};
         QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
         QStringEncoder encoder{encoding};
         QByteArray const encodedXml = encoder(xml);
         QVERIFY(!encoder.hasError());
         QCOMPARE(file.write(encodedXml), encodedXml.size());
      }
      QString message;
      QTextStream messageStream{&message};
      QVERIFY2(BeerXML::getInstance().importFromXML("", filePath, messageStream), qPrintable(message));
      auto const matches = ObjectStoreWrapper::findAllMatching<Fermentable>(
         [&name = fermentableName](Fermentable const * fermentable) { return fermentable->name() == name; }
      );
      QVERIFY2(matches.size() == 1, qPrintable(QString{"Name wrong for %1"}.arg(declaration)));
      QCOMPARE(matches.first()->notes(), accentedNotes);
   }
   return;
}

void SerializationTests::testBeerXmlExportNonAscii() {
   // One character in ISO-8859-1, one in the rest of the Basic Multilingual Plane, one outside it
   QString const name {"Kölsch Žatec 🍺 & <Co>"};
   QString const notes{"15°C, ⭐, ï¿½"};
   auto fermentable = std::make_shared<Fermentable>(name);
   fermentable->setType(Fermentable::Type::Grain);
   fermentable->setColor_srm(3.0);
   fermentable->setFineGrindYield_pct(80.0);
   fermentable->setNotes(notes);
   ObjectStoreWrapper::insert(fermentable);
   // This is the same folder that we use for default content
   fermentable->setContainedInFolderPath("/New ⭐");

   QString const filePath = UnitTests::TestEnvironment::tempDir().filePath("nonAscii.xml");
   {
      QFile beerXmlFile{filePath};
      QVERIFY(beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      BeerXML::getInstance().createXmlFile(beerXmlFile);
      BeerXML::getInstance().toXml("", QList<Fermentable const *>{fermentable.get()}, beerXmlFile);
   }
   QByteArray contents;
   {
      QFile beerXmlFile{filePath};
      QVERIFY(beerXmlFile.open(QIODevice::ReadOnly));
      contents = beerXmlFile.readAll();
   }
   QVERIFY2(std::all_of(contents.cbegin(), contents.cend(), [](char const c) { return static_cast<unsigned char>(c) < 0x80; }),
            contents.constData());
   QVERIFY2(contents.contains("<NAME>K&#246;lsch &#381;atec &#127866; &amp; &lt;Co&gt;</NAME>"), contents.constData());
   QVERIFY2(contents.contains("<FOLDER_PATH>New &#11088;</FOLDER_PATH>"), contents.constData());

   //
   // Check we can read back what we wrote.  We change the ASCII part of the name so that it's not treated as a duplicate.
   //
   contents.replace("&lt;Co&gt;", "Reread");
   {
      QFile beerXmlFile{filePath};
      QVERIFY(beerXmlFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      QCOMPARE(beerXmlFile.write(contents), contents.size());
   }
   QString message;
   QTextStream messageStream{&message};
   QVERIFY2(BeerXML::getInstance().importFromXML("", filePath, messageStream), qPrintable(message));
   auto const reread = ObjectStoreWrapper::findFirstMatching<Fermentable>(
      [](std::shared_ptr<Fermentable> f) { return f->name() == "Kölsch Žatec 🍺 & Reread"; }
   );
   QVERIFY2(reread, contents.constData());
   QCOMPARE(reread->notes(), notes);
   QCOMPARE(reread->containedInFolderPath(), fermentable->containedInFolderPath());
   return;
}

void SerializationTests::testBeerXmlTopUpWater() {
   auto makeEquipment = [](QString const & name, QString const & topUpFields) {
      return QString{
         "<EQUIPMENT>\n"
         " <NAME>%1</NAME><VERSION>1</VERSION><BOIL_SIZE>25</BOIL_SIZE><BATCH_SIZE>20</BATCH_SIZE>%2\n"
         " <BOILING_POINT>95</BOILING_POINT>\n" // Written by older versions of our software, but now ignored
         "</EQUIPMENT>\n"
      }.arg(name, topUpFields);
   };
   auto makeRecipe = [&](QString const & name, QString const & topUpFields) {
      return QString{
         "<RECIPE>\n"
         " <NAME>%1</NAME><VERSION>1</VERSION><TYPE>Extract</TYPE><BREWER>Test</BREWER>\n"
         " <BATCH_SIZE>20</BATCH_SIZE><BOIL_SIZE>25</BOIL_SIZE><BOIL_TIME>60</BOIL_TIME><EFFICIENCY>70</EFFICIENCY>\n"
         " <STYLE>\n"
         "  <NAME>BeerXML Top-Up Test Style</NAME><VERSION>1</VERSION><CATEGORY>Test</CATEGORY>\n"
         "  <CATEGORY_NUMBER>1</CATEGORY_NUMBER><STYLE_LETTER>A</STYLE_LETTER><STYLE_GUIDE>Test</STYLE_GUIDE>\n"
         "  <TYPE>Ale</TYPE><OG_MIN>1.040</OG_MIN><OG_MAX>1.060</OG_MAX><FG_MIN>1.008</FG_MIN><FG_MAX>1.014</FG_MAX>\n"
         "  <IBU_MIN>20</IBU_MIN><IBU_MAX>40</IBU_MAX><COLOR_MIN>4</COLOR_MIN><COLOR_MAX>10</COLOR_MAX>\n"
         " </STYLE>\n"
         " %2"
         " <HOPS></HOPS><FERMENTABLES></FERMENTABLES><MISCS></MISCS><YEASTS></YEASTS><WATERS></WATERS>\n"
         " <MASH>\n"
         "  <NAME>BeerXML Top-Up Test Mash</NAME><VERSION>1</VERSION><GRAIN_TEMP>20</GRAIN_TEMP><MASH_STEPS></MASH_STEPS>\n"
         " </MASH>\n"
         "</RECIPE>\n"
      }.arg(name, makeEquipment("BeerXML Top-Up Test Equipment", topUpFields));
   };
   auto importBeerXml = [](QString const & contents) {
      QString const filePath = writeTempFile("topUpWater.xml",
                                             "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" + contents);
      QString message;
      QTextStream messageStream{&message};
      bool const succeeded = BeerXML::getInstance().importFromXML("", filePath, messageStream);
      if (!succeeded) {
         qCritical() << Q_FUNC_INFO << "Import failed:" << message;
      }
      return succeeded;
   };
   auto recipeNamed = [](QString const & name) {
      return ObjectStoreWrapper::findFirstMatching<Recipe>(
         [&name](std::shared_ptr<Recipe> rec) { return rec->name() == name; }
      );
   };

   //
   // Read in three recipes whose equipment differs only in its top-up water
   //
   QVERIFY(importBeerXml(
      "<RECIPES>\n" +
      makeRecipe("BeerXML Top-Up Test A", "<TOP_UP_KETTLE>12.5</TOP_UP_KETTLE><TOP_UP_WATER>7.25</TOP_UP_WATER>") +
      makeRecipe("BeerXML Top-Up Test B", "<TOP_UP_KETTLE>15</TOP_UP_KETTLE>") +
      makeRecipe("BeerXML Top-Up Test C", "") +
      "</RECIPES>\n"
   ));
   auto const recipeA = recipeNamed("BeerXML Top-Up Test A");
   auto const recipeB = recipeNamed("BeerXML Top-Up Test B");
   auto const recipeC = recipeNamed("BeerXML Top-Up Test C");
   QVERIFY(recipeA && recipeB && recipeC);
   QCOMPARE(recipeA->topUpPreBoil_l().value_or(-1.0), 12.5 );
   QCOMPARE(recipeA->topUpPreFermentation_l().value_or(-1.0),  7.25);
   QCOMPARE(recipeB->topUpPreBoil_l().value_or(-1.0), 15.0 );
   QVERIFY(!recipeB->topUpPreFermentation_l());
   QVERIFY(!recipeC->topUpPreBoil_l());
   QVERIFY(!recipeC->topUpPreFermentation_l());

   // Since they no longer differ, there should only be one copy of the equipment
   QCOMPARE(ObjectStoreWrapper::findAllMatching<Equipment>(
      [](std::shared_ptr<Equipment> eq) { return eq->name().startsWith("BeerXML Top-Up Test Equipment"); }
   ).size(), 1);
   QCOMPARE(recipeA->getEquipmentId(), recipeB->getEquipmentId());
   QCOMPARE(recipeA->getEquipmentId(), recipeC->getEquipmentId());

   //
   // When we write the recipes out, the top-up water should be inside the equipment
   //
   QString const exportFilePath = UnitTests::TestEnvironment::tempDir().filePath("topUpWaterExport.xml");
   {
      QFile outFile{exportFilePath};
      QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      BeerXML::getInstance().createXmlFile(outFile);
      BeerXML::getInstance().toXml("", QList<Recipe const *>{recipeA.get(), recipeB.get(), recipeC.get()}, outFile);
      BeerXML::getInstance().toXml("", QList<Equipment const *>{recipeA->equipment().get()}, outFile);
   }
   QString const exported = readFile(exportFilePath);
   // Order of recipes is as above, then there is the free-standing equipment
   QStringList const equipmentXml = [&exported]() {
      QStringList results;
      static QRegularExpression const regExp{"<EQUIPMENT>.*?</EQUIPMENT>", QRegularExpression::DotMatchesEverythingOption};
      for (auto const & match : regExp.globalMatch(exported)) {
         results.append(match.captured());
      }
      return results;
   }();
   QCOMPARE(equipmentXml.size(), 4);
   QVERIFY2(equipmentXml.at(0).contains("<TOP_UP_KETTLE>12.5</TOP_UP_KETTLE>"), qPrintable(equipmentXml.at(0)));
   QVERIFY2(equipmentXml.at(0).contains("<TOP_UP_WATER>7.25</TOP_UP_WATER>"  ), qPrintable(equipmentXml.at(0)));
   QVERIFY2(equipmentXml.at(1).contains("<TOP_UP_KETTLE>15</TOP_UP_KETTLE>"  ), qPrintable(equipmentXml.at(1)));
   QVERIFY2(!equipmentXml.at(1).contains("<TOP_UP_WATER"), qPrintable(equipmentXml.at(1)));
   for (int const ii : {2, 3}) {
      QVERIFY2(!equipmentXml.at(ii).contains("<TOP_UP_"), qPrintable(equipmentXml.at(ii)));
   }
   QCOMPARE(exported.count("<TOP_UP_"), 3);
   QVERIFY(!exported.contains("BOILING_POINT"));

   //
   // Reading them back in should not give us anything new
   //
   auto const numRecipes    = ObjectStoreWrapper::getAll<Recipe   >().size();
   auto const numEquipments = ObjectStoreWrapper::getAll<Equipment>().size();
   {
      QString message;
      QTextStream messageStream{&message};
      QVERIFY2(BeerXML::getInstance().importFromXML("", exportFilePath, messageStream), qPrintable(message));
   }
   QCOMPARE(ObjectStoreWrapper::getAll<Recipe   >().size(), numRecipes   );
   QCOMPARE(ObjectStoreWrapper::getAll<Equipment>().size(), numEquipments);

   //
   // Free-standing equipment should still be read in OK
   //
   QVERIFY(importBeerXml(
      "<EQUIPMENTS>\n" +
      makeEquipment("BeerXML Top-Up Test Free-Standing", "<TOP_UP_KETTLE>12.5</TOP_UP_KETTLE>") +
      "</EQUIPMENTS>\n"
   ));
   QVERIFY(equipmentNamed("BeerXML Top-Up Test Free-Standing"));

   //
   // Brew logs have their own top-up water fields.  We change the name of the recipe in the file, so that it doesn't get
   // ignored as a duplicate when we read it in.
   //
   auto const brewLog = makeBrewLog(*recipeA, "BeerXML Top-Up Test Batch");
   brewLog->setMeasuredTopUpPreBoil_l(13.5);
   brewLog->setMeasuredTopUpPreFermentation_l(std::nullopt);
   {
      QFile outFile{exportFilePath};
      QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      BeerXML::getInstance().createXmlFile(outFile);
      BeerXML::getInstance().toXml("", QList<Recipe const *>{recipeA.get()}, outFile);
   }
   QString brewLogXml = readFile(exportFilePath);
   brewLogXml.replace("BeerXML Top-Up Test A", "BeerXML Top-Up Test D");
   {
      QString message;
      QTextStream messageStream{&message};
      QVERIFY2(BeerXML::getInstance().importFromXML("",
                                                    writeTempFile("topUpWaterBrewLog.xml", brewLogXml),
                                                    messageStream),
               qPrintable(message));
   }
   auto const recipeD = recipeNamed("BeerXML Top-Up Test D");
   QVERIFY(recipeD);
   QCOMPARE(recipeD->brewLogs().size(), 1);
   auto const readBrewLog = recipeD->brewLogs().first();
   QCOMPARE(readBrewLog->expectedTopUpPreBoil_l().value_or(-1.0), 12.5 );
   QCOMPARE(readBrewLog->measuredTopUpPreBoil_l().value_or(-1.0), 13.5 );
   QCOMPARE(readBrewLog->expectedTopUpPreFermentation_l().value_or(-1.0),  7.25);
   QVERIFY(!readBrewLog->measuredTopUpPreFermentation_l());
   return;
}

void SerializationTests::testBeerXmlSpargeFields() {
   //
   // Mash with no sparge step, followed by one with two, of which the first is the one whose figures should get written
   //
   auto addStep = [](Mash & mash, MashStep::Type const type, double const temp_c, std::optional<double> const pH) {
      auto step = std::make_shared<MashStep>(QString{"Step at %1"}.arg(temp_c));
      step->setType(type);
      step->setStartTemp_c(temp_c);
      step->setStepTime_mins(15.0);
      step->setStartAcidity_pH(pH);
      mash.add(step);
      return;
   };
   auto noSparge = std::make_shared<Mash>("BeerXML Sparge Test - no sparge");
   ObjectStoreWrapper::insert(noSparge);
   addStep(*noSparge, MashStep::Type::Infusion, 66.0, 5.4);
   auto twoSparges = std::make_shared<Mash>("BeerXML Sparge Test - two sparges");
   ObjectStoreWrapper::insert(twoSparges);
   addStep(*twoSparges, MashStep::Type::Infusion   , 67.0, 5.4);
   addStep(*twoSparges, MashStep::Type::BatchSparge, 77.0, 5.8);
   addStep(*twoSparges, MashStep::Type::BatchSparge, 78.0, 6.0);
   // If we know the temperature of the sparge water, that's what should be written, rather than the target for the
   // grain bed
   auto waterTemp = std::make_shared<Mash>("BeerXML Sparge Test - water temperature");
   ObjectStoreWrapper::insert(waterTemp);
   addStep(*waterTemp, MashStep::Type::FlySparge, 76.0, std::nullopt);
   waterTemp->mashSteps().at(0)->setInfuseTemp_c(81.0);

   QString const filePath = UnitTests::TestEnvironment::tempDir().filePath("spargeFields.xml");
   {
      QFile outFile{filePath};
      QVERIFY(outFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
      BeerXML::getInstance().createXmlFile(outFile);
      BeerXML::getInstance().toXml("", QList<Mash const *>{noSparge.get(), twoSparges.get(), waterTemp.get()}, outFile);
   }
   QString const exported = readFile(filePath);
   QCOMPARE(exported.count("<SPARGE_TEMP>"), 2);
   QCOMPARE(exported.count("<PH>"         ), 1);
   QVERIFY2(exported.contains("<SPARGE_TEMP>77</SPARGE_TEMP>"), qPrintable(exported));
   QVERIFY2(exported.contains("<SPARGE_TEMP>81</SPARGE_TEMP>"), qPrintable(exported));
   QVERIFY2(exported.contains("<PH>5.8</PH>"                 ), qPrintable(exported));

   //
   // Files from other programs can have these fields in a mash that, as far as we can tell, has no sparge step.  Check
   // we can read this OK, and that we don't make up a sparge step.
   //
   QString const importFilePath = writeTempFile(
      "spargeFieldsImport.xml",
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      "<MASHS>\n"
      " <MASH>\n"
      "  <NAME>BeerXML Sparge Test - import</NAME><VERSION>1</VERSION><GRAIN_TEMP>20</GRAIN_TEMP>\n"
      "  <MASH_STEPS>\n"
      "   <MASH_STEP>\n"
      "    <NAME>Conversion</NAME><VERSION>1</VERSION><TYPE>Infusion</TYPE><INFUSE_AMOUNT>15</INFUSE_AMOUNT>\n"
      "    <STEP_TEMP>66</STEP_TEMP><STEP_TIME>60</STEP_TIME>\n"
      "   </MASH_STEP>\n"
      "  </MASH_STEPS>\n"
      "  <SPARGE_TEMP>74</SPARGE_TEMP><PH>5.8</PH>\n"
      " </MASH>\n"
      "</MASHS>\n"
   );
   QString message;
   QTextStream messageStream{&message};
   QVERIFY2(BeerXML::getInstance().importFromXML("", importFilePath, messageStream), qPrintable(message));
   auto const imported = ObjectStoreWrapper::findFirstMatching<Mash>(
      [](std::shared_ptr<Mash> mash) { return mash->name() == "BeerXML Sparge Test - import"; }
   );
   QVERIFY(imported);
   QCOMPARE(imported->mashSteps().size(), 1);
   QCOMPARE(imported->mashSteps().at(0)->startTemp_c(), 66.0);
   QVERIFY(!imported->mashSteps().at(0)->startAcidity_pH());
   QVERIFY(!imported->firstSpargeTemp_c());
   QVERIFY(!imported->firstSpargePh());
   return;
}
