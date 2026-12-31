/*======================================================================================================================
 * unitTests/RecipeCalcTests.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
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
#include "unitTests/RecipeCalcTests.h"

#include <array>
#include <cmath>
#include <limits>
#include <numbers> // For std::numbers::pi
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QMap>
#include <QRandomGenerator>
#include <QString>
#include <QScopeGuard>
#include <QStringList>
#include <QTableView>
#include <QTextStream>
#include <QtTest/QtTest>

#include <algorithm>

#include "config.h"
#include "database/ObjectStoreWrapper.h"
#include "calculations/Algorithms.h"
#include "calculations/OgCorrection.h"
#include "calculations/IbuMethods.h"
#include "measurement/Measurement.h"
#include "measurement/PhysicalConstants.h"
#include "measurement/Unit.h"
#include "model/Boil.h"
#include "model/BrewLog.h"
#include "model/BoilStep.h"
#include "model/Equipment.h"
#include "model/Fermentation.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/IngredientRequirement.h"
#include "model/Instruction.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/RecipeStockStatus.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/RecipeUtils.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/StockOverview.h"
#include "model/Style.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "qtModels/tableModels/RecipeAdditionFermentableTableModel.h"
#include "qtModels/tableModels/StockCheckTableModel.h"
#include "RecipeFormatter.h"
#include "serialization/json/dotBeer/DotBeer.h"
#include "StockFormatter.h"
#include "tools/ScaleRecipeTool.h"
#include "unitTests/TestData.h"
#include "unitTests/TestRegistry.h"
#include "trees/NamedEntityTreeView.h"
#include "widgets/CommonContextMenus.h"
#include "trees/RecipeTreeView.h"

REGISTER_TEST_CLASS(RecipeCalcTests)

namespace {
   using UnitTests::fuzzyComp;
}

class RecipeCalcTests::impl {
public:
   impl() = default;
   ~impl() = default;

   //================================================ MEMBER VARIABLES =================================================
   std::shared_ptr<Equipment> m_equipFiveGalNoLoss;
   //! \brief Cascade pellets at 4% AA
   std::shared_ptr<Hop>       m_cascade_4pct;
   //! \brief 70% yield, no moisture, 2 SRM
   std::shared_ptr<Fermentable> m_twoRow;

   /**
    * \brief The fixtures need to be in the object store for a \c Recipe or \c RecipeAddition to refer to them (by ID), but
    *        other tests might already have put them there
    */
   void ensureFixturesStored() {
      if (this->m_equipFiveGalNoLoss->key() <= 0) { ObjectStoreWrapper::insert(this->m_equipFiveGalNoLoss); }
      if (this->m_cascade_4pct      ->key() <= 0) { ObjectStoreWrapper::insert(this->m_cascade_4pct      ); }
      if (this->m_twoRow            ->key() <= 0) { ObjectStoreWrapper::insert(this->m_twoRow            ); }
      return;
   }
};

RecipeCalcTests::RecipeCalcTests() : UnitTests::TestClassBase(), pimpl{std::make_unique<impl>()} {
   return;
}

RecipeCalcTests::~RecipeCalcTests() = default;

void RecipeCalcTests::initTestClass() {
   this->pimpl->m_equipFiveGalNoLoss = UnitTests::makeEquipment_FiveGalNoLoss();
   this->pimpl->m_cascade_4pct       = UnitTests::makeHop_Cascade();
   this->pimpl->m_twoRow             = UnitTests::makeFermentable_TwoRow();
   return;
}

void RecipeCalcTests::recipeCalcTest_allGrain() {
   //
   // The expected values here are worked out from first principles, or from published equations other than the ones we use
   // in the main code, so this is an independent check on the numbers that the user cares most about.  In contrast,
   // testDefaultRecipes covers a lot more recipes, but only checks that the results have not changed.
   //
   this->pimpl->ensureFixturesStored();
   double const grain_kg = 5.0;
   double const conversion_l = grain_kg * 2.8; // 2.8 L/kg mash thickness
   auto rec = std::make_shared<Recipe>("TestRecipe");
   ObjectStoreWrapper::insert(rec);

   // Basic recipe parameters
   rec->setBatchSize_l(this->pimpl->m_equipFiveGalNoLoss->fvBatchSize_l());
   rec->nonOptBoil()->setPreBoilSize_l(this->pimpl->m_equipFiveGalNoLoss->kettleBoilSize_l());
   rec->nonOptBoil()->setBoilTime_mins(60.0); // This also ensures the standard boil profile
   rec->setBrewhouseEfficiency_pct(70.0);

   // Single conversion, single sparge
   auto singleConversion = std::make_shared<Mash>();
   ObjectStoreWrapper::insert(singleConversion);
   singleConversion->setName("Single Conversion");
   singleConversion->setGrainTemp_c(20.0);
   auto singleConversion_convert = std::make_shared<MashStep>();
   singleConversion_convert->setName("Conversion");
   singleConversion_convert->setType(MashStep::Type::Infusion);
   singleConversion_convert->setAmount_l(conversion_l);
   singleConversion->add(singleConversion_convert);
   auto singleConversion_sparge = std::make_shared<MashStep>();
   singleConversion_sparge->setName("Sparge");
   singleConversion_sparge->setType(MashStep::Type::BatchSparge);
   singleConversion_sparge->setAmount_l(
      rec->boil()->preBoilSize_l().value_or(0.0)
      + this->pimpl->m_equipFiveGalNoLoss->grainAbsorption_LKg().value_or(Equipment::default_grainAbsorption_LKg) * grain_kg // Grain absorption
      - conversion_l // Water we already added
   );
   singleConversion->add(singleConversion_sparge);

   // Add equipment
   rec->setEquipment(this->pimpl->m_equipFiveGalNoLoss);

   // Add hops (85g)
   auto cascadeHopAddition = std::make_shared<RecipeAdditionHop>("Cascade 4% Hop Addition");
   cascadeHopAddition->setHop(this->pimpl->m_cascade_4pct.get());
   cascadeHopAddition->setStage(RecipeAddition::Stage::Boil);
   cascadeHopAddition->setStep(2); // Main boil step in standard profile
   cascadeHopAddition->setAddAtTime_mins(60);
   cascadeHopAddition->setQuantity(0.085);
   cascadeHopAddition->setMeasure(Measurement::PhysicalQuantity::Mass);
   rec->addAddition(cascadeHopAddition);

   // Add grain
   auto twoRowFermentableAddition = std::make_shared<RecipeAdditionFermentable>("Two Row Grain Addition");
   twoRowFermentableAddition->setFermentable(this->pimpl->m_twoRow.get());
   twoRowFermentableAddition->setStage(RecipeAddition::Stage::Mash);
   twoRowFermentableAddition->setQuantity(grain_kg);
   twoRowFermentableAddition->setMeasure(Measurement::PhysicalQuantity::Mass);
   rec->addAddition(twoRowFermentableAddition);

   // Add yeast
   double const attenuation_pct = 75.0;
   auto yeast = std::make_shared<Yeast>("75% Attenuation Yeast");
   yeast->setAttenuationMin_pct(attenuation_pct);
   yeast->setAttenuationMax_pct(attenuation_pct);
   ObjectStoreWrapper::insert(yeast);
   auto yeastAddition = std::make_shared<RecipeAdditionYeast>("Yeast Addition");
   yeastAddition->setYeast(yeast.get());
   yeastAddition->setStage(RecipeAddition::Stage::Fermentation);
   yeastAddition->setQuantity(0.0115);
   yeastAddition->setMeasure(Measurement::PhysicalQuantity::Mass);
   rec->addAddition(yeastAddition);

   // Add mash
   rec->setMash(singleConversion);

   //
   // Volumes
   //
   QVERIFY2(fuzzyComp(rec->calculatedPreBoilVolume_l(), rec->boil()->preBoilSize_l().value_or(0.0), 0.1),
            "Wrong boil volume calculation");
   QVERIFY2(fuzzyComp(rec->finalVolume_l(), rec->batchSize_l(), 0.1), "Wrong final volume calculation" );

   //
   // OG: 5 kg of grain at 70% yield and 70% efficiency gives 2.45 kg of extract in 20 litres of wort.
   //
   // To convert between SG and Plato, we use a best-fit polynomial for the ASBC tables (as given at
   // https://www.brewersfriend.com/plato-to-sg-conversion-chart), whereas the main code interpolates USDA data.  The mass
   // of the wort depends on its SG, so we need to iterate, but it converges quickly.
   //
   auto sgToPlato = [](double const sg) {
      return -616.868 + 1111.14 * sg - 630.272 * sg * sg + 135.997 * sg * sg * sg;
   };
   double constexpr waterDensity_kgL = 0.9982; // At 20°C
   double const extract_kg =
      grain_kg * *this->pimpl->m_twoRow->fineGrindYield_pct() / 100.0 * rec->brewhouseEfficiency_pct() / 100.0;
   double og = 1.050;
   for (int ii = 0; ii < 50; ++ii) {
      double const plato = 100.0 * extract_kg / (rec->batchSize_l() * og * waterDensity_kgL);
      // Slope of the polynomial above is about 250 Plato per 1.0 SG in this range
      og += (plato - sgToPlato(og)) / 250.0;
   }
   QVERIFY2(fuzzyComp(og, 1.0474, 0.0005), "Test's own calculation is wrong");
   QVERIFY2(fuzzyComp(rec->og(), og, 0.0005), qPrintable(QString{"Wrong OG calculation: %1"}.arg(rec->og())));

   //
   // FG: apparent attenuation is, by definition, the percentage reduction in gravity points
   //
   double const fg = 1.0 + (og - 1.0) * (1.0 - attenuation_pct / 100.0);
   QVERIFY2(fuzzyComp(rec->fg(), fg, 0.0005), qPrintable(QString{"Wrong FG calculation: %1"}.arg(rec->fg())));

   //
   // ABV: Balling's observation that 2.0665 g of extract makes 1 g of alcohol (plus 0.9565 g of carbon dioxide and 0.11 g
   // of yeast).  In the main code, we use the HMRC tables, so we have to allow for a small difference.
   //
   double const originalExtract_plato = sgToPlato(og);
   double const apparentExtract_plato = sgToPlato(fg);
   double const realExtract_plato     = 0.1808 * originalExtract_plato + 0.8192 * apparentExtract_plato;
   double const abw_pct = (originalExtract_plato - realExtract_plato) / (2.0665 - 1.0665 * originalExtract_plato / 100.0);
   double constexpr ethanolSg = 0.7907; // At 20°C/20°C
   double const abv_pct = abw_pct * fg / ethanolSg;
   QVERIFY2(fuzzyComp(rec->ABV_pct(), abv_pct, 0.2),
            qPrintable(QString{"Wrong ABV calculation: %1, expected %2"}.arg(rec->ABV_pct()).arg(abv_pct)));

   //
   // Energy: 6.9 kcal per gram of alcohol and 4 kcal per gram of what's left of the extract
   //
   double const energy_kcalL = (6.9 * abw_pct + 4.0 * realExtract_plato) * fg * waterDensity_kgL * 10.0;
   QVERIFY2(fuzzyComp(rec->energyContent_kcalL(), energy_kcalL, energy_kcalL * 0.02),
            qPrintable(QString{"Wrong energy calculation: %1, expected %2"}.arg(rec->energyContent_kcalL()).arg(energy_kcalL)));

   //
   // Color: Morey formula (see TestEnvironment), from malt color units
   //
   double const mcus =
      ((this->pimpl->m_twoRow->color_srm() + 0.76) / 1.3546) // Lovibond
      * (grain_kg * 2.20462)                                 // Grain in lb
      / (rec->batchSize_l() * 0.264172);                     // Batch size in US gal
   double const srm = 1.4922 * std::pow(mcus, 0.6859);
   QVERIFY2(fuzzyComp(rec->color_srm(), srm, srm * 0.01),
            qPrintable(QString{"Wrong color calculation: %1, expected %2"}.arg(rec->color_srm()).arg(srm)));

   //
   // IBU: Tinseth formula (see TestEnvironment), as given at https://realbeer.com/hops/research.html, plus 10% because the
   // hops are pellets.  The wort gravity is the average over the boil, which starts with 24 litres and ends with 20.
   //
   double const boilStart_sg = 1.0 + (og - 1.0) * rec->batchSize_l() / *rec->boil()->preBoilSize_l();
   double const averageBoil_sg = (boilStart_sg + og) / 2.0;
   double const utilization =
      1.65 * std::pow(0.000125, averageBoil_sg - 1.0) * (1.0 - std::exp(-0.04 * 60.0)) / 4.15;
   double const ibus =
      cascadeHopAddition->quantity() * 1e6                 // Hops in mg
      * this->pimpl->m_cascade_4pct->alpha_pct() / 100.0   // AA ratio
      * utilization
      * 1.10
      / rec->batchSize_l();
   QVERIFY2(fuzzyComp(rec->IBU(), ibus, ibus * 0.01),
            qPrintable(QString{"Wrong IBU calculation: %1, expected %2"}.arg(rec->IBU()).arg(ibus)));
   return;
}

void RecipeCalcTests::postBoilLossOgTest() {
   this->pimpl->ensureFixturesStored();
   double const grain_kg = 5.0;
   auto recNoLoss = std::make_shared<Recipe>("TestRecipe_noLoss");
   auto recLoss   = std::make_shared<Recipe>("TestRecipe_loss"  );
   ObjectStoreWrapper::insert(recNoLoss);
   ObjectStoreWrapper::insert(recLoss  );
   auto eLoss = std::make_shared<Equipment>(*this->pimpl->m_equipFiveGalNoLoss.get());
   ObjectStoreWrapper::insert(eLoss);

   // Only difference between the recipes:
   // - 2 L of post-boil loss
   // - 2 L extra of boil size (to hit the same batch size)
   eLoss->setKettleTrubChillerLoss_l(2.0);
   eLoss->setKettleBoilSize_l(this->pimpl->m_equipFiveGalNoLoss->kettleBoilSize_l() + eLoss->kettleTrubChillerLoss_l());

   // Basic recipe parameters
   recNoLoss->setBatchSize_l(this->pimpl->m_equipFiveGalNoLoss->fvBatchSize_l());
   recNoLoss->nonOptBoil()->setPreBoilSize_l(this->pimpl->m_equipFiveGalNoLoss->kettleBoilSize_l());
   recNoLoss->nonOptBoil()->setBoilTime_mins(60.0); // This also ensures the standard boil profile
   recNoLoss->setBrewhouseEfficiency_pct(70.0);

   recLoss->setBatchSize_l(eLoss->fvBatchSize_l() - eLoss->kettleTrubChillerLoss_l()); // Adjust for trub losses
   recLoss->nonOptBoil()->setPreBoilSize_l(eLoss->kettleBoilSize_l() - eLoss->kettleTrubChillerLoss_l());
   recLoss->nonOptBoil()->setBoilTime_mins(60.0);
   // Both recipes have the same amount of sugar in the kettle.  As efficiency is about how much gets into the fermenter,
   // it is lower for the recipe that leaves some of the wort behind.
   recLoss->setBrewhouseEfficiency_pct(70.0 * recLoss->batchSize_l() / (recLoss->batchSize_l() + eLoss->kettleTrubChillerLoss_l()));

   double mashWaterNoLoss_l = *recNoLoss->nonOptBoil()->preBoilSize_l()
      + this->pimpl->m_equipFiveGalNoLoss->grainAbsorption_LKg().value_or(Equipment::default_grainAbsorption_LKg) * grain_kg
   ;
   double mashWaterLoss_l = *recLoss->nonOptBoil()->preBoilSize_l()
      + eLoss->grainAbsorption_LKg().value_or(Equipment::default_grainAbsorption_LKg) * grain_kg
   ;

   // Add equipment
   recNoLoss->setEquipment(this->pimpl->m_equipFiveGalNoLoss);
   recLoss->setEquipment(eLoss);

   // Add grain
   auto twoRowFermentableAddition1 = std::make_shared<RecipeAdditionFermentable>("Two Row Grain Addition 1");
   auto twoRowFermentableAddition2 = std::make_shared<RecipeAdditionFermentable>("Two Row Grain Addition 2");
   twoRowFermentableAddition1->setFermentable(this->pimpl->m_twoRow.get());
   twoRowFermentableAddition2->setFermentable(this->pimpl->m_twoRow.get());
   twoRowFermentableAddition1->setStage(RecipeAddition::Stage::Mash);
   twoRowFermentableAddition2->setStage(RecipeAddition::Stage::Mash);
   twoRowFermentableAddition1->setQuantity(grain_kg);
   twoRowFermentableAddition2->setQuantity(grain_kg);
   twoRowFermentableAddition1->setMeasure(Measurement::PhysicalQuantity::Mass);
   twoRowFermentableAddition2->setMeasure(Measurement::PhysicalQuantity::Mass);
   recNoLoss->addAddition(twoRowFermentableAddition1);
   recLoss  ->addAddition(twoRowFermentableAddition2);

   // Single conversion, no sparge
   auto singleConversion = std::make_shared<Mash>();
   ObjectStoreWrapper::insert(singleConversion);
   singleConversion->setName("Single Conversion");
   singleConversion->setGrainTemp_c(20.0);

   auto singleConversion_convert = std::make_shared<MashStep>();
   singleConversion_convert->setName("Conversion");
   singleConversion_convert->setType(MashStep::Type::Infusion);
   singleConversion->add(singleConversion_convert);

   // Infusion for recNoLoss
   singleConversion_convert->setAmount_l(mashWaterNoLoss_l);
   recNoLoss->setMash(singleConversion);

   // Infusion for recLoss
   singleConversion_convert->setAmount_l(mashWaterLoss_l);
   recLoss->setMash(singleConversion);

   // Verify we hit the right boil/final volumes (that the test is sane)
   QVERIFY2(fuzzyComp(recNoLoss->calculatedPreBoilVolume_l(), *recNoLoss->nonOptBoil()->preBoilSize_l(), 0.1),
            "Wrong boil volume calculation (recNoLoss)");
   QVERIFY2(fuzzyComp(recLoss->calculatedPreBoilVolume_l(), *recLoss->nonOptBoil()->preBoilSize_l(), 0.1),
            "Wrong boil volume calculation (recLoss)");
   QVERIFY2(fuzzyComp(recNoLoss->finalVolume_l(), recNoLoss->batchSize_l(), 0.1), "Wrong final volume calculation (recNoLoss)");
   QVERIFY2(fuzzyComp(  recLoss->finalVolume_l(),   recLoss->batchSize_l(), 0.1), "Wrong final volume calculation (recLoss)"  );

   // The OG calc itself is verified in recipeCalcTest_*(), so just verify that
   // the two OGs are the same
   QVERIFY2( fuzzyComp(recLoss->og(), recNoLoss->og(), 0.00001), "OG of recipe with post-boil loss is different from no-loss recipe" );
   // Nothing is added after the boil, so there should be no difference between gravity at the end of the boil and OG
   QVERIFY(fuzzyComp(recNoLoss->endOfBoilGravity_sg(), recNoLoss->og(), 0.00001));
   QVERIFY(fuzzyComp(recLoss  ->endOfBoilGravity_sg(), recLoss  ->og(), 0.00001));
}

namespace {
   /**
    * \brief One of the columns in the file read by \c testDefaultRecipes
    */
   struct RecipeResult {
      char const * const  name;
      double     (Recipe::*getter)() const;
      int           const decimalPlaces;
      //! \brief How much we allow for differences in rounding between compilers, processors, etc
      double        const tolerance;
   };
   std::vector<RecipeResult> const recipeResults {
      {.name = "og"          , .getter = &Recipe::og                 , .decimalPlaces = 5, .tolerance = 0.00002},
      {.name = "fg"          , .getter = &Recipe::fg                 , .decimalPlaces = 5, .tolerance = 0.00002},
      {.name = "abv_pct"     , .getter = &Recipe::ABV_pct            , .decimalPlaces = 3, .tolerance = 0.002  },
      {.name = "ibu"         , .getter = &Recipe::IBU                , .decimalPlaces = 2, .tolerance = 0.02   },
      {.name = "color_srm"   , .getter = &Recipe::color_srm          , .decimalPlaces = 2, .tolerance = 0.02   },
      {.name = "energy_kcalL", .getter = &Recipe::energyContent_kcalL, .decimalPlaces = 1, .tolerance = 0.2    },
      {.name = "boilGrav"    , .getter = &Recipe::boilGrav           , .decimalPlaces = 5, .tolerance = 0.00002},
      {.name = "postBoil_l"  , .getter = &Recipe::postBoilVolume_l   , .decimalPlaces = 3, .tolerance = 0.002  },
      {.name = "final_l"     , .getter = &Recipe::finalVolume_l      , .decimalPlaces = 3, .tolerance = 0.002  },
      {.name = "endOfBoil_sg", .getter = &Recipe::endOfBoilGravity_sg, .decimalPlaces = 5, .tolerance = 0.00002},
   };
}

void RecipeCalcTests::testDefaultRecipes() {
   //
   // Read in the default content files that have recipes in them
   //
   QDir const dataDir{QDir{CONFIG_TEST_DATA_DIR}.filePath("../data")};
   {
      QString message;
      QTextStream messageAsStream{&message};
      QVERIFY2(DotBeer::import("",
                               dataDir.filePath("DefaultContent001-OriginalDefaultData.beer"),
                               messageAsStream),
               qPrintable(message));
      QVERIFY2(DotBeer::import("",
                               dataDir.filePath("DefaultContent005-Fermentables-Recipes.beer"),
                               messageAsStream),
               qPrintable(message));
      // Check that accented characters survived.  (StartsWith because there would be a number after the name if we already
      // had a style with the same name.)
      auto const altbier = ObjectStoreWrapper::findFirstMatching<Style>(
         [](std::shared_ptr<Style> style) { return style->name().startsWith("Düsseldorf Altbier"); }
      );
      QVERIFY2(altbier, "Style with accented character in its name not read in correctly");
   }

   //
   // Get the expected results.  In the file, lines starting with # are comments, and the first other line has the column
   // names.  (Semicolons are used to separate columns because some recipe names have commas in them.)
   //
   QString const expectedResultsFileName{QDir{CONFIG_TEST_DATA_DIR}.filePath("defaultRecipeResults.csv")};
   QStringList columnNames;
   QMap<QString, QStringList> expectedResults;
   QStringList comments;
   {
      QFile file{expectedResultsFileName};
      QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(expectedResultsFileName));
      for (QString const & line : QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts)) {
         if (line.startsWith('#')) {
            comments.append(line.trimmed());
         } else if (columnNames.isEmpty()) {
            columnNames = line.trimmed().split(';');
         } else {
            QStringList const columns = line.trimmed().split(';');
            QVERIFY2(columns.size() == columnNames.size(), qPrintable(line));
            expectedResults.insert(columns.first(), columns);
         }
      }
   }
   QStringList ourColumnNames{"recipe"};
   for (auto const & recipeResult : recipeResults) {
      ourColumnNames.append(recipeResult.name);
   }

   //
   // We want to report all the differences, rather than stop at the first one
   //
   QStringList differences;
   QStringList actualResults;
   for (QString const & recipeName : expectedResults.keys()) {
      auto const recipe = UnitTests::findByName<Recipe>(recipeName);
      if (!recipe) {
         differences.append(QString{"%1: not found in default content"}.arg(recipeName));
         continue;
      }
      QStringList const & expected = expectedResults[recipeName];
      QStringList columns{recipeName};
      for (auto const & recipeResult : recipeResults) {
         double const actualValue = (recipe.get()->*recipeResult.getter)();
         columns.append(QString::number(actualValue, 'f', recipeResult.decimalPlaces));
         int const columnIndex = columnNames.indexOf(recipeResult.name);
         double const expectedValue = columnIndex > 0 ? expected.at(columnIndex).toDouble() : 0.0;
         // NB: This way round so that we also fail if the actual value is not a number
         if (!(std::abs(actualValue - expectedValue) <= recipeResult.tolerance)) {
            differences.append(
               QString{"%1: %2 is %3 (expected %4)"}.arg(recipeName,
                                                         recipeResult.name,
                                                         columns.last(),
                                                         columnIndex > 0 ? expected.at(columnIndex) : QString{"nothing"})
            );
         }
      }
      actualResults.append(columns.join(';'));

      //
      // This is a check on the default content rather than on the calculations.  We used to have some recipes with a
      // mash step missing, or without enough top-up water.  We don't want any of the recipes we supply to show the
      // warning sign for this on the recipe tab.
      //
      if (recipe->batchSizeShortfall_l()) {
         differences.append(QString{"%1: final volume is %2 L but batch size is %3 L"}.arg(recipeName)
                                                                                      .arg(recipe->finalVolume_l())
                                                                                      .arg(recipe->batchSize_l()));
      }
   }

   //
   // If the change is deliberate, we need to be able to update the file
   //
   if (QString const outputFileName = qEnvironmentVariable("DEFAULT_RECIPE_RESULTS_FILE"); !outputFileName.isEmpty()) {
      QFile file{outputFileName};
      QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(outputFileName));
      file.write(((comments + QStringList{ourColumnNames.join(';')} + actualResults).join('\n') + "\n").toUtf8());
   }

   // Make sure we fail, rather than silently test nothing, if there is a problem with the file
   QVERIFY(expectedResults.size() >= 38);
   QVERIFY2(columnNames == ourColumnNames, "Columns in defaultRecipeResults.csv not as expected");
   QVERIFY2(UnitTests::noProblems(differences),
            "Results changed.  If this is deliberate, see comment in testData/defaultRecipeResults.csv for how to update");
   return;
}

void RecipeCalcTests::testBoilAdditionTiming() {
   qDebug() << Q_FUNC_INFO << "Starting";

   auto recipe = std::make_shared<Recipe>("Boil Addition Timing Test");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setEquipment(this->pimpl->m_equipFiveGalNoLoss);

   // Standard three-step boil profile: pre-boil, 60 minute boil proper, 30 minute post-boil
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(24.0);
   boil->setBoilTime_mins(60.0); // This also ensures the standard profile
   auto const boilSteps = boil->boilSteps();
   QCOMPARE(boilSteps.size(), 3);
   boilSteps[2]->setStepTime_mins(30.0);
   QVERIFY(fuzzyComp(boil->boilTime_mins(), 60.0, 0.001));

   auto makeAddition = [&](QString const & name,
                           std::optional<int>    const step,
                           std::optional<double> const addAtTime_mins,
                           std::optional<double> const duration_mins = std::nullopt) {
      auto addition = std::make_shared<RecipeAdditionHop>(name);
      addition->setHop(this->pimpl->m_cascade_4pct.get());
      addition->setStage(RecipeAddition::Stage::Boil);
      addition->setStep(step);
      addition->setAddAtTime_mins(addAtTime_mins);
      addition->setDuration_mins(duration_mins);
      addition->setQuantity(0.020);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      return recipe->addAddition(addition);
   };

   auto const boil60          = makeAddition("Boil 60"         , 2           , 60.0        );
   auto const boil20          = makeAddition("Boil 20"         , 2           , 20.0        );
   auto const boilNoTime      = makeAddition("Boil no time"    , 2           , std::nullopt);
   auto const noStep15        = makeAddition("No step 15"      , std::nullopt, 15.0        );
   // 20 minutes before the end of the 30 minute post-boil step, ie 10 minutes after flameout
   auto const whirlpool20     = makeAddition("Whirlpool 20"    , 3           , 20.0        );
   auto const whirlpoolNoTime = makeAddition("Whirlpool start" , 3           , std::nullopt);
   // This is how a BeerXML aroma hop with TIME of 15 gets read in
   auto const aromaBeerXml    = makeAddition("BeerXML aroma 15", 3           , std::nullopt, 15.0);

   //
   // Check the timing calculations
   //
   auto t = recipe->boilAdditionTiming(*boil60);
   QVERIFY(!t.postBoil);
   QVERIFY(fuzzyComp(t.boilProper_mins, 60.0, 0.001));

   t = recipe->boilAdditionTiming(*boilNoTime);
   QVERIFY(!t.postBoil);
   QVERIFY2(fuzzyComp(t.boilProper_mins, 60.0, 0.001), "Step addition with no time should be at start of step");

   t = recipe->boilAdditionTiming(*noStep15);
   QVERIFY(!t.postBoil);
   QVERIFY(fuzzyComp(t.boilProper_mins, 15.0, 0.001));

   t = recipe->boilAdditionTiming(*whirlpool20);
   QVERIFY(t.postBoil);
   QVERIFY2(fuzzyComp(t.boilProper_mins   ,  0.0, 0.001), "Whirlpool addition should not be in the boil");
   QVERIFY (fuzzyComp(t.afterFlameout_mins, 10.0, 0.001));
   QVERIFY (t.untilEndOfStep_mins    && fuzzyComp(*t.untilEndOfStep_mins   , 20.0, 0.001));
   QVERIFY (t.postBoilRemaining_mins && fuzzyComp(*t.postBoilRemaining_mins, 20.0, 0.001));

   t = recipe->boilAdditionTiming(*whirlpoolNoTime);
   QVERIFY(t.postBoil);
   QVERIFY(fuzzyComp(t.afterFlameout_mins, 0.0, 0.001));
   QVERIFY(t.untilEndOfStep_mins && fuzzyComp(*t.untilEndOfStep_mins, 30.0, 0.001));

   t = recipe->boilAdditionTiming(*aromaBeerXml);
   QVERIFY(t.postBoil);
   QVERIFY(t.postBoilRemaining_mins && fuzzyComp(*t.postBoilRemaining_mins, 15.0, 0.001));

   //
   // Check IBUs.  We are using Tinseth (see TestEnvironment), which gives no IBUs for hops not in the boil.
   //
   double const ibuBoil60      = recipe->ibuFromHopAddition(*boil60     );
   double const ibuBoil20      = recipe->ibuFromHopAddition(*boil20     );
   double const ibuBoilNoTime  = recipe->ibuFromHopAddition(*boilNoTime );
   double const ibuWhirlpool20 = recipe->ibuFromHopAddition(*whirlpool20);
   qDebug() <<
      Q_FUNC_INFO << "IBUs: boil60" << ibuBoil60 << ", boil20" << ibuBoil20 << ", boilNoTime" << ibuBoilNoTime <<
      ", whirlpool20" << ibuWhirlpool20;
   QVERIFY(ibuBoil60 > ibuBoil20);
   QVERIFY(ibuBoil20 > 1.0);
   QVERIFY2(fuzzyComp(ibuBoilNoTime , ibuBoil60, 0.001), "Step addition with no time should be at start of step");
   QVERIFY2(fuzzyComp(ibuWhirlpool20, 0.0      , 0.001), "Whirlpool addition time treated as boil time");

   //
   // Check instructions.  Flameout should come before all the post-boil additions, which should show how long they
   // steep for, not some function of the boil length.
   //
   recipe->generateInstructions();
   auto const instructions = recipe->instructions();
   QStringList summary;
   int flameoutIndex = -1;
   for (int ii = 0; ii < instructions.size(); ++ii) {
      summary.append(
         QString("%1 (%2)").arg(instructions[ii]->name()).arg(instructions[ii]->interval_mins().value_or(-1.0))
      );
      if (instructions[ii]->name() == Recipe::tr("Flameout")) {
         flameoutIndex = ii;
      }
   }
   qDebug() << Q_FUNC_INFO << "Instructions:" << summary.join("; ");
   QVERIFY2(flameoutIndex >= 0, "No flameout instruction");
   QVERIFY(flameoutIndex + 3 < instructions.size());
   // Post-boil additions sorted by time remaining: whirlpool start (30 mins), whirlpool 20, BeerXML aroma 15
   QVERIFY2(fuzzyComp(instructions[flameoutIndex + 1]->interval_mins().value_or(0.0), 30.0, 0.001), "Wrong post-boil step-start addition");
   QVERIFY2(fuzzyComp(instructions[flameoutIndex + 2]->interval_mins().value_or(0.0), 20.0, 0.001), "Wrong whirlpool addition");
   QVERIFY2(fuzzyComp(instructions[flameoutIndex + 3]->interval_mins().value_or(0.0), 15.0, 0.001), "Wrong aroma addition");
   // Before flameout, the 15 minute addition with no step should come after the 20 minute one, and nothing should have
   // the bogus durations we used to calculate (60 - (30 - 20) = 50 for the whirlpool addition).
   int boil20Index = -1;
   int noStep15Index = -1;
   for (int ii = 0; ii < flameoutIndex; ++ii) {
      double const interval = instructions[ii]->interval_mins().value_or(0.0);
      QVERIFY2(!fuzzyComp(interval, 50.0, 0.001), "Whirlpool addition time treated as boil time");
      if (fuzzyComp(interval, 20.0, 0.001)) { boil20Index   = ii; }
      if (fuzzyComp(interval, 15.0, 0.001)) { noStep15Index = ii; }
   }
   QVERIFY2(boil20Index >= 0 && noStep15Index > boil20Index, "Boil addition without step sorted wrongly");

   //
   // First wort and aroma additions are identified by step temperatures, not step numbers
   //
   auto const firstWort   = makeAddition("First wort"       , 1, std::nullopt);
   // Additions migrated from older DBs kept their old Hop time
   auto const firstWort60 = makeAddition("Migrated FWH 60"  , 1, 60.0        );
   QVERIFY2( firstWort  ->isFirstWort(), "Addition in pre-boil step not first wort");
   QVERIFY2( firstWort60->isFirstWort(), "Migrated first wort addition with time not first wort");
   QVERIFY2(!boil60     ->isFirstWort(), "Boil proper addition treated as first wort");
   QVERIFY2(!whirlpool20->isFirstWort(), "Post-boil addition treated as first wort");
   QVERIFY2( whirlpool20->isAroma    (), "Post-boil addition not aroma");
   QVERIFY2(!boil60     ->isAroma    (), "Boil proper addition treated as aroma");
   QVERIFY2(!firstWort  ->isAroma    (), "Pre-boil addition treated as aroma");

   //
   // Sorting for printing should be in the order the additions are made: first wort; then boil proper in decreasing
   // time before the end of the boil (with an addition without a step treated as being in the boil proper, and an
   // addition without a time being at the start of its step); then post-boil.  See
   // https://github.com/Brewtarget/brewtarget/issues/1028.
   //
   //
   // NB: Recipe::addAddition renames additions (eg to "Addition of Cascade 4pct hop"), so we compare the additions
   //     themselves, using the names we gave them above only for logging.
   //
   auto sorted = recipe->hopAdditions();
   std::sort(sorted.begin(), sorted.end(), RecipeAddition::lessThanByTime<RecipeAdditionHop>);
   QList<std::shared_ptr<RecipeAdditionHop>> const expected{firstWort      ,
                                                            firstWort60    ,
                                                            boilNoTime     ,
                                                            boil60         ,
                                                            boil20         ,
                                                            noStep15       ,
                                                            whirlpoolNoTime,
                                                            aromaBeerXml   ,
                                                            whirlpool20    };
   auto describe = [](auto const & additions) {
      QStringList descriptions;
      for (auto const & addition : additions) {
         descriptions.append(
            QString("step %1 @ %2").arg(
               addition->step() ? QString::number(*addition->step()) : QString("-")
            ).arg(
               addition->addAtTime_mins() ? QString::number(*addition->addAtTime_mins()) : QString("-")
            )
         );
      }
      return descriptions;
   };
   qDebug() << Q_FUNC_INFO << "Sorted additions:" << describe(sorted);
   QCOMPARE(describe(sorted), describe(expected));
   QVERIFY2(sorted == expected, "Hop additions sorted wrongly");

   //
   // Step names, as shown in the recipe addition tables
   //
   QCOMPARE(whirlpool20->stepNames().size(), 3);
   QCOMPARE(whirlpool20->stepDisplayName(), RecipeAddition::stepDisplayName(3, boilSteps[2]->name()));
   QVERIFY2(noStep15->stepDisplayName().isEmpty(), "Addition without step should not show a step");

   return;
}

void RecipeCalcTests::testBoilStepsWithoutTemperatures() {
   //
   // Per dotBeer, a boil step whose start or end temperature is not set is at boiling at that point.  See
   // https://github.com/Brewtarget/brewtarget/issues/1165
   //
   auto recipe = std::make_shared<Recipe>("Boil Steps Without Temperatures Test");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setEquipment(this->pimpl->m_equipFiveGalNoLoss);

   auto boil = std::make_shared<Boil>("Single step boil without temperatures");
   ObjectStoreWrapper::insert(boil);
   auto mainStep = std::make_shared<BoilStep>("Boil");
   mainStep->setStepTime_mins(60.0);
   boil->add(mainStep);
   recipe->setBoil(boil);

   QVERIFY2(fuzzyComp(boil->boilTime_mins(), 60.0, 0.001), "Step without temperatures not counted as boil proper");
   QVERIFY2(!boil->coolTime_mins(), "Step without temperatures treated as cooling");
   auto const [firstBoilProperStep, lastBoilProperStep] = boil->boilProperSteps();
   QCOMPARE(firstBoilProperStep, 1);
   QCOMPARE(lastBoilProperStep , 1);

   // A cooling step with no start temperature starts at boiling, so is a cooling step
   auto coolStep = std::make_shared<BoilStep>("Cool");
   coolStep->setEndTemp_c(20.0);
   coolStep->setStepTime_mins(15.0);
   boil->add(coolStep);
   QVERIFY2(boil->coolTime_mins() && fuzzyComp(*boil->coolTime_mins(), 15.0, 0.001), "Cooling step not recognised");
   QVERIFY2(fuzzyComp(boil->boilTime_mins(), 60.0, 0.001), "Cooling step counted as boil proper");

   // ensureStandardProfile should add a pre-boil step, but not an extra "main boil" step
   boil->ensureStandardProfile();
   auto const boilSteps = boil->boilSteps();
   QCOMPARE(boilSteps.size(), 3);
   QVERIFY2(!Boil::startsAtBoil(*boilSteps[0]), "First step should be pre-boil");
   auto const phases = boil->stepPhases();
   QVERIFY2(phases[0] == Boil::StepPhase::PreBoil   , "First step should be pre-boil");
   QVERIFY2(phases[1] == Boil::StepPhase::BoilProper, "Second step should be the original boil step");
   QVERIFY2(phases[2] == Boil::StepPhase::PostBoil  , "Third step should be the cooling step");
   QVERIFY2(fuzzyComp(boil->boilTime_mins(), 60.0, 0.001), "Boil time changed by ensureStandardProfile");

   // A boil addition in the boil proper with no time is at the start of the step
   auto addition = std::make_shared<RecipeAdditionHop>("Start of boil");
   addition->setHop(this->pimpl->m_cascade_4pct.get());
   addition->setStage(RecipeAddition::Stage::Boil);
   addition->setStep(2);
   addition->setQuantity(0.020);
   addition->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(addition);
   auto const timing = recipe->boilAdditionTiming(*addition);
   QVERIFY(!timing.postBoil);
   QVERIFY2(fuzzyComp(timing.boilProper_mins, 60.0, 0.001), "Addition in step without temperatures not in boil");

   return;
}

void RecipeCalcTests::testPostBoilIbus() {
   qDebug() << Q_FUNC_INFO << "Starting";

   //
   // Make sure we put the IBU formula back to what TestEnvironment set, however we exit this function
   //
   struct RestoreIbuFormula {
      Ibu::Formula const saved = IbuMethods::formula;
      ~RestoreIbuFormula() { IbuMethods::formula = saved; }
   } restoreIbuFormula;

   //
   // Part 1: The IBU formulae themselves.
   //
   // The inputs here are those of John-Paul Hosom's worked example at
   // https://alchemyoverlord.wordpress.com/2015/05/12/a-modified-ibu-measurement-especially-for-late-hopping/: 2 oz
   // (56.7 g) of 10% AA hops in 5.25 gallons (19.87 litres) of wort at 1.060.  For an addition 6 minutes before flameout
   // he gives a boil utilization of 0.0493 (14 IBU) and, with 10 minutes of natural cooling before forced cooling, a
   // post-flameout utilization of 0.0431, giving 26 IBU in total.  He doesn't give the kettle dimensions, but a kettle
   // with a 38 cm diameter, fully open, gives a matching result.
   //
   // Other expected values below come from a separate, straightforward, implementation of the equations in that post
   // (with integration steps of 0.0001 minutes).
   //
   double const mgPerLiter = 0.10 * 56.7 * 1000.0 / 19.87;
   auto makeParms = [](double const timeInBoil_minutes) {
      return IbuMethods::IbuCalculationParms{
         .AArating                  = 0.10,
         .hops_grams                = 56.7,
         .postBoilVolume_liters     = 19.87,
         .wortGravity_sg            = 1.060,
         .timeInBoil_minutes        = timeInBoil_minutes,
         .kettleInternalDiameter_cm = 38.0,
         .kettleOpeningDiameter_cm  = 38.0,
      };
   };

   IbuMethods::formula = Ibu::Formula::Tinseth;
   auto parms = makeParms(6.0);
   double const tinseth6 = IbuMethods::getIbus(parms);
   QVERIFY2(fuzzyComp(tinseth6 / mgPerLiter, 0.0493, 0.0005), "Tinseth utilization does not match Hosom's example");
   parms.coolTime_minutes = 10.0;
   QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), tinseth6, 0.0001), "Tinseth should ignore cool time");

   IbuMethods::formula = Ibu::Formula::mIbu;
   // With no cool time, mIBU assumes immediate forced cooling, and so gives the same results as Tinseth
   parms.coolTime_minutes = std::nullopt;
   auto breakdown = IbuMethods::getIbuBreakdown(parms);
   QVERIFY2(fuzzyComp(breakdown.boil_ibus    , tinseth6, 0.0001), "mIBU boil IBUs differ from Tinseth");
   QVERIFY2(fuzzyComp(breakdown.postBoil_ibus, 0.0     , 0.0001), "mIBU with unknown cool time gave post-boil IBUs");
   parms.coolTime_minutes = 0.0;
   QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), tinseth6, 0.0001), "mIBU with zero cool time differs from Tinseth");
   // Hosom's example: 10 minutes of natural cooling
   parms.coolTime_minutes = 10.0;
   breakdown = IbuMethods::getIbuBreakdown(parms);
   qDebug() << Q_FUNC_INFO << "Hosom example: boil" << breakdown.boil_ibus << ", post-boil" << breakdown.postBoil_ibus;
   QVERIFY2(fuzzyComp(breakdown.boil_ibus    , tinseth6, 0.0001), "mIBU boil IBUs differ from Tinseth");
   QVERIFY2(fuzzyComp(breakdown.postBoil_ibus / mgPerLiter, 0.0431, 0.0005), "Post-boil utilization not as Hosom");
   QVERIFY2(fuzzyComp(breakdown.postBoil_ibus, 12.355, 0.02), "Post-boil IBUs not as reference");
   QVERIFY2(fuzzyComp(breakdown.total(), 26.0, 0.6), "Total IBUs not as Hosom");

   //
   // Hops added at flameout (ie a post-boil addition with no delay), with 30 minutes before forced cooling and a
   // partly-covered kettle.  Here, Hosom's 5-minute rule (relative utilization of 1.0 for the first 5 minutes after
   // the addition) applies.
   //
   parms = makeParms(0.0);
   parms.postBoilAddition         = true;
   parms.coolTime_minutes         = 30.0;
   parms.kettleOpeningDiameter_cm = 25.0;
   breakdown = IbuMethods::getIbuBreakdown(parms);
   QVERIFY2(fuzzyComp(breakdown.boil_ibus    ,  0.0  , 0.0001), "Post-boil addition gave boil IBUs");
   QVERIFY2(fuzzyComp(breakdown.postBoil_ibus, 27.742, 0.05  ), "Flameout addition IBUs not as reference");
   // Formulae that don't model post-boil isomerization give nothing for post-boil additions.  (In particular, Rager and
   // Noonan would otherwise give IBUs as for a 0-minute boil addition.)
   for (auto const formula : {Ibu::Formula::Tinseth,
                              Ibu::Formula::Rager  ,
                              Ibu::Formula::Noonan }) {
      IbuMethods::formula = formula;
      QVERIFY(!IbuMethods::modelsPostBoilIsomerization(formula));
      QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), 0.0, 0.0001), "Post-boil addition gave IBUs");
   }
   QVERIFY(IbuMethods::modelsPostBoilIsomerization(Ibu::Formula::mIbu));
   IbuMethods::formula = Ibu::Formula::mIbu;

   // Hop stand 10 minutes after flameout, for 20 minutes, with natural cooling
   parms = makeParms(0.0);
   parms.postBoilAddition      = true;
   parms.postBoilDelay_minutes = 10.0;
   parms.coolTime_minutes      = 20.0;
   QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), 17.644, 0.05), "Natural cooling hop stand IBUs not as reference");

   //
   // Same hop stand, but with the wort held at 80°C.  Here we can work out the answer exactly: the first 5 minutes are
   // at the boiling rate (per Hosom's 5-minute rule) and the rest at the relative rate for 80°C.
   //
   parms.postBoilTemperatureProfile = {{.duration_minutes = 60.0, .startTemp_c = 80.0, .endTemp_c = 80.0, .naturalCooling = false}};
   auto tinsethUtilization = [](double const time_minutes) {
      return 1.65 * std::pow(0.000125, 0.060) * (1.0 - std::exp(-0.04 * time_minutes)) / 4.15;
   };
   double const expectedHold80 = mgPerLiter * (
      (tinsethUtilization(5.0) - tinsethUtilization(0.0)) +
      IbuMethods::relativeUtilization(80.0) * (tinsethUtilization(20.0) - tinsethUtilization(5.0))
   );
   QVERIFY2(fuzzyComp(expectedHold80, 17.591, 0.01), "Test's own calculation is wrong");
   QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), expectedHold80, 0.01), "Hop stand at 80°C gave wrong IBUs");
   // Holding at a lower temperature gives fewer IBUs
   parms.postBoilTemperatureProfile = {{.duration_minutes = 60.0, .startTemp_c = 70.0, .endTemp_c = 70.0, .naturalCooling = false}};
   QVERIFY2(IbuMethods::getIbus(parms) < expectedHold80, "Hop stand at 70°C gave more IBUs than at 80°C");

   //
   // Temperature profile
   //
   double const b = IbuMethods::naturalCoolingRate(19.87, 38.0, 38.0);
   QVERIFY(fuzzyComp(b, 0.0002925 * (std::numbers::pi * 19.0 * 19.0) / 19.87 + 0.00538, 0.000001));
   // Empty profile is Hosom's natural cooling curve
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c(15.0, {}, b),
                     53.70 * std::exp(-b * 15.0) + 319.55 - 273.15,
                     0.001));
   // Linear segment
   std::vector<Boil::PostBoil::TemperatureSegment> const chillProfile{
      {.duration_minutes = 20.0, .startTemp_c = 80.0, .endTemp_c = 20.0, .naturalCooling = false}
   };
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c(10.0, chillProfile, b), 50.0, 0.001));
   // Natural cooling segment: follows Hosom's curve, but doesn't go below the step's end temperature
   std::vector<Boil::PostBoil::TemperatureSegment> const coolTo90{
      {.duration_minutes = 30.0, .startTemp_c = 100.0, .endTemp_c = 90.0, .naturalCooling = true}
   };
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c( 1.0, coolTo90, b),
                     IbuMethods::postBoilWortTemperature_c( 1.0, {}      , b), 0.001));
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c(25.0, coolTo90, b), 90.0, 0.001));
   // After the end of the profile, natural cooling from wherever we got to
   std::vector<Boil::PostBoil::TemperatureSegment> const hold80{
      {.duration_minutes = 10.0, .startTemp_c = 80.0, .endTemp_c = 80.0, .naturalCooling = false}
   };
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c(15.0, hold80, b),
                     46.40 + (80.0 - 46.40) * std::exp(-b * 5.0),
                     0.001));
   // If the wort boils at a lower temperature (eg at altitude), natural cooling follows the same curve, shifted down by
   // the difference, and nothing is hotter than boiling
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c(15.0, {}, b, 95.0),
                     IbuMethods::postBoilWortTemperature_c(15.0, {}, b) - 5.0,
                     0.001));
   std::vector<Boil::PostBoil::TemperatureSegment> const holdAtBoil{
      {.duration_minutes = 10.0, .startTemp_c = 100.0, .endTemp_c = 100.0, .naturalCooling = false}
   };
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c( 5.0, holdAtBoil, b, 95.0), 95.0, 0.001));
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c( 5.0, hold80    , b, 95.0), 80.0, 0.001));

   //
   // Part 2: Recipe-level calculations.
   //
   // Boil profile: pre-boil, 60 minute boil proper, 10 minutes of natural cooling, 20 minute hop stand at 80°C, 15
   // minutes of forced cooling down to 20°C.
   //
   auto recipe = std::make_shared<Recipe>("Post-boil IBU Test");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setEquipment(this->pimpl->m_equipFiveGalNoLoss);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(24.0);
   boil->setBoilTime_mins(60.0); // This also ensures the standard profile
   QCOMPARE(boil->boilSteps().size(), 3);
   boil->boilSteps()[2]->setStepTime_mins(10.0);
   auto hopStand = std::make_shared<BoilStep>("Hop stand");
   hopStand->setStartTemp_c(80.0);
   hopStand->setEndTemp_c(80.0);
   hopStand->setStepTime_mins(20.0);
   boil->add(hopStand);
   auto chill = std::make_shared<BoilStep>("Chill");
   chill->setStartTemp_c(80.0);
   chill->setEndTemp_c(20.0);
   chill->setStepTime_mins(15.0);
   boil->add(chill);
   QCOMPARE(boil->boilSteps().size(), 5);

   auto const profile = boil->postBoilProfile();
   QCOMPARE(profile.segments.size(), static_cast<size_t>(3));
   QVERIFY(profile.duration_mins && fuzzyComp(*profile.duration_mins, 45.0, 0.001));
   QVERIFY2( profile.segments[0].naturalCooling, "Step from boil to below boil not treated as natural cooling");
   QVERIFY2(!profile.segments[1].naturalCooling, "Hop stand treated as natural cooling");
   QVERIFY2(!profile.segments[2].naturalCooling, "Chill step treated as natural cooling");

   auto makeAddition = [&](QString const & name, int const step, std::optional<double> const addAtTime_mins) {
      auto addition = std::make_shared<RecipeAdditionHop>(name);
      addition->setHop(this->pimpl->m_cascade_4pct.get());
      addition->setStage(RecipeAddition::Stage::Boil);
      addition->setStep(step);
      addition->setAddAtTime_mins(addAtTime_mins);
      addition->setQuantity(0.020);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      return recipe->addAddition(addition);
   };
   auto const boil60        = makeAddition("Boil 60"        , 2, 60.0        );
   auto const hopStandStart = makeAddition("Hop stand start", 4, std::nullopt);
   auto const chillStart    = makeAddition("Chill start"    , 5, std::nullopt);

   auto const hopStandTiming = recipe->boilAdditionTiming(*hopStandStart);
   QVERIFY(hopStandTiming.postBoil);
   QVERIFY(fuzzyComp(hopStandTiming.afterFlameout_mins, 10.0, 0.001));
   QVERIFY(hopStandTiming.postBoilRemaining_mins && fuzzyComp(*hopStandTiming.postBoilRemaining_mins, 35.0, 0.001));

   IbuMethods::formula = Ibu::Formula::Tinseth;
   double const tinsethBoil60 = recipe->ibuFromHopAddition(*boil60);
   QVERIFY(tinsethBoil60 > 1.0);
   QVERIFY2(fuzzyComp(recipe->ibuFromHopAddition(*hopStandStart), 0.0, 0.0001), "Tinseth gave IBUs for hop stand");

   IbuMethods::formula = Ibu::Formula::Burch;
   QVERIFY(recipe->ibuFromHopAddition(*boil60) > 0.0);
   QCOMPARE(recipe->ibuBreakdownFromHopAddition(*hopStandStart).total(), 0.0);
   QCOMPARE(recipe->ibuBreakdownFromHopAddition(*chillStart).total(), 0.0);

   IbuMethods::formula = Ibu::Formula::mIbu;
   auto const boil60Breakdown = recipe->ibuBreakdownFromHopAddition(*boil60);
   QVERIFY2(fuzzyComp(boil60Breakdown.boil_ibus, tinsethBoil60, 0.0001), "mIBU boil IBUs differ from Tinseth");
   QVERIFY2(boil60Breakdown.postBoil_ibus > 0.0, "No post-boil IBUs for boil addition");
   QVERIFY(fuzzyComp(recipe->ibuFromHopAddition(*boil60), boil60Breakdown.total(), 0.0001));

   auto const hopStandBreakdown = recipe->ibuBreakdownFromHopAddition(*hopStandStart);
   auto const chillBreakdown    = recipe->ibuBreakdownFromHopAddition(*chillStart   );
   qDebug() <<
      Q_FUNC_INFO << "mIBU: boil60" << boil60Breakdown.boil_ibus << "+" << boil60Breakdown.postBoil_ibus <<
      ", hop stand" << hopStandBreakdown.postBoil_ibus << ", chill" << chillBreakdown.postBoil_ibus;
   QVERIFY2(fuzzyComp(hopStandBreakdown.boil_ibus, 0.0, 0.0001), "Hop stand addition gave boil IBUs");
   QVERIFY2(hopStandBreakdown.postBoil_ibus > 1.0, "Hop stand addition gave (almost) no IBUs");
   QVERIFY2(chillBreakdown.postBoil_ibus < hopStandBreakdown.postBoil_ibus, "Addition at chill gave more IBUs than hop stand");

   //
   // If we don't know how long the post-boil steps are, mIBU falls back to assuming immediate forced cooling, ie it
   // gives the same results as Tinseth.
   //
   boil->boilSteps()[2]->setStepTime_mins(std::nullopt);
   QVERIFY(!boil->postBoilProfile().duration_mins);
   QVERIFY2(fuzzyComp(recipe->ibuFromHopAddition(*boil60), tinsethBoil60, 0.0001),
            "mIBU with unknown cool time differs from Tinseth");

   return;
}

void RecipeCalcTests::testPostBoilRampTime() {
   qDebug() << Q_FUNC_INFO << "Starting";

   //
   // Make sure we put the IBU formula back to what TestEnvironment set, however we exit this function
   //
   struct RestoreIbuFormula {
      Ibu::Formula const saved = IbuMethods::formula;
      ~RestoreIbuFormula() { IbuMethods::formula = saved; }
   } restoreIbuFormula;

   //
   // Part 1: Temperature model.  A ramp segment goes linearly from wherever the wort got to at the end of the previous
   // segment to its end temperature.  Here, after 10 minutes of natural cooling (which does not get down to the step's
   // nominal end temperature of 20°C), we ramp down to 80°C over 5 minutes and then hold there for 20 minutes.  We
   // deliberately give the ramp segment a "wrong" start temperature, to check that it is ignored.
   //
   double const b = IbuMethods::naturalCoolingRate(19.87, 38.0, 38.0);
   double const after10Mins_c = IbuMethods::postBoilWortTemperature_c(10.0, {}, b);
   QVERIFY2(after10Mins_c > 80.0, "Test assumes natural cooling does not get below 80°C in 10 minutes");
   std::vector<Boil::PostBoil::TemperatureSegment> const coolRampHold{
      {.duration_minutes = 10.0, .startTemp_c = 100.0, .endTemp_c = 20.0, .naturalCooling = true },
      {.duration_minutes =  5.0, .startTemp_c =  20.0, .endTemp_c = 80.0, .naturalCooling = false, .startsAtPreviousTemp = true},
      {.duration_minutes = 20.0, .startTemp_c =  80.0, .endTemp_c = 80.0, .naturalCooling = false}
   };
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c(10.0, coolRampHold, b), after10Mins_c, 0.001));
   QVERIFY2(fuzzyComp(IbuMethods::postBoilWortTemperature_c(12.5, coolRampHold, b), (after10Mins_c + 80.0) / 2.0, 0.001),
            "Ramp did not start from where natural cooling got to");
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c(15.0, coolRampHold, b), 80.0, 0.001));
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c(25.0, coolRampHold, b), 80.0, 0.001));
   // A ramp at the start of the profile starts from boiling
   std::vector<Boil::PostBoil::TemperatureSegment> const rampHold{
      {.duration_minutes =  5.0, .startTemp_c = 20.0, .endTemp_c = 80.0, .naturalCooling = false, .startsAtPreviousTemp = true},
      {.duration_minutes = 20.0, .startTemp_c = 80.0, .endTemp_c = 80.0, .naturalCooling = false}
   };
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c(2.5, rampHold, b      ), 90.0, 0.001));
   QVERIFY(fuzzyComp(IbuMethods::postBoilWortTemperature_c(2.5, rampHold, b, 95.0), 87.5, 0.001));

   //
   // Part 2: Recipe-level calculations.
   //
   // Boil profile: pre-boil, 60 minute boil proper, hop stand at 80°C for 20 minutes with a 5 minute ramp (ie chilling
   // from boiling to 80°C over 5 minutes), then 15 minutes of forced cooling down to 20°C.
   //
   auto recipe = std::make_shared<Recipe>("Post-boil Ramp Time Test");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setEquipment(this->pimpl->m_equipFiveGalNoLoss);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(24.0);
   boil->setBoilTime_mins(60.0); // This also ensures the standard profile
   QCOMPARE(boil->boilSteps().size(), 3);
   auto hopStand = boil->boilSteps()[2];
   hopStand->setStartTemp_c(80.0);
   hopStand->setEndTemp_c(80.0);
   hopStand->setRampTime_mins(5.0);
   hopStand->setStepTime_mins(20.0);
   auto chill = std::make_shared<BoilStep>("Chill");
   chill->setStartTemp_c(80.0);
   chill->setEndTemp_c(20.0);
   chill->setStepTime_mins(15.0);
   boil->add(chill);
   QCOMPARE(boil->boilSteps().size(), 4);
   // Ramp time on a post-boil step does not change the length of the boil proper
   QVERIFY(fuzzyComp(boil->boilTime_mins(), 60.0, 0.001));

   auto const profile = boil->postBoilProfile();
   QCOMPARE(profile.segments.size(), static_cast<size_t>(3));
   QVERIFY2(profile.duration_mins && fuzzyComp(*profile.duration_mins, 40.0, 0.001),
            "Post-boil duration does not include ramp time");
   QVERIFY2(profile.segments[0].startsAtPreviousTemp, "No ramp segment");
   QVERIFY(fuzzyComp(profile.segments[0].duration_minutes,  5.0, 0.001));
   QVERIFY(fuzzyComp(profile.segments[0].endTemp_c       , 80.0, 0.001));
   QVERIFY(!profile.segments[0].naturalCooling);
   QVERIFY(!profile.segments[1].startsAtPreviousTemp);
   QVERIFY(fuzzyComp(profile.segments[1].duration_minutes, 20.0, 0.001));
   QVERIFY(!profile.segments[2].startsAtPreviousTemp);

   auto makeAddition = [&](QString const & name, int const step, std::optional<double> const addAtTime_mins) {
      auto addition = std::make_shared<RecipeAdditionHop>(name);
      addition->setHop(this->pimpl->m_cascade_4pct.get());
      addition->setStage(RecipeAddition::Stage::Boil);
      addition->setStep(step);
      addition->setAddAtTime_mins(addAtTime_mins);
      addition->setQuantity(0.020);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      return recipe->addAddition(addition);
   };
   auto const boil60        = makeAddition("Boil 60"        , 2, 60.0        );
   auto const hopStandStart = makeAddition("Hop stand start", 3, std::nullopt);
   auto const duringRamp    = makeAddition("During ramp"    , 3, 22.0        );
   auto const chillStart    = makeAddition("Chill start"    , 4, std::nullopt);

   // An addition to a step with no time is made at the end of the ramp, ie when the step begins
   auto const hopStandTiming = recipe->boilAdditionTiming(*hopStandStart);
   QVERIFY(hopStandTiming.postBoil);
   QVERIFY(fuzzyComp(hopStandTiming.afterFlameout_mins, 5.0, 0.001));
   QVERIFY(hopStandTiming.untilEndOfStep_mins && fuzzyComp(*hopStandTiming.untilEndOfStep_mins, 20.0, 0.001));
   QVERIFY(hopStandTiming.postBoilRemaining_mins && fuzzyComp(*hopStandTiming.postBoilRemaining_mins, 35.0, 0.001));

   // An addition more than the step time before the end of the step is made during the ramp
   auto const duringRampTiming = recipe->boilAdditionTiming(*duringRamp);
   QVERIFY(fuzzyComp(duringRampTiming.afterFlameout_mins, 3.0, 0.001));
   QVERIFY(duringRampTiming.postBoilRemaining_mins && fuzzyComp(*duringRampTiming.postBoilRemaining_mins, 37.0, 0.001));

   // Ramp times of earlier steps count towards time after flameout
   auto const chillTiming = recipe->boilAdditionTiming(*chillStart);
   QVERIFY(fuzzyComp(chillTiming.afterFlameout_mins, 25.0, 0.001));
   QVERIFY(chillTiming.postBoilRemaining_mins && fuzzyComp(*chillTiming.postBoilRemaining_mins, 15.0, 0.001));

   IbuMethods::formula = Ibu::Formula::mIbu;
   auto const boil60WithRamp     = recipe->ibuBreakdownFromHopAddition(*boil60       );
   auto const hopStandWithRamp   = recipe->ibuBreakdownFromHopAddition(*hopStandStart);
   auto const duringRampWithRamp = recipe->ibuBreakdownFromHopAddition(*duringRamp   );

   //
   // Now remove the ramp time, so the wort goes straight from boiling to 80°C at flameout
   //
   hopStand->setRampTime_mins(std::nullopt);
   QVERIFY(fuzzyComp(*boil->postBoilProfile().duration_mins, 35.0, 0.001));
   QVERIFY(fuzzyComp(recipe->boilAdditionTiming(*hopStandStart).afterFlameout_mins, 0.0, 0.001));
   auto const boil60NoRamp   = recipe->ibuBreakdownFromHopAddition(*boil60       );
   auto const hopStandNoRamp = recipe->ibuBreakdownFromHopAddition(*hopStandStart);
   qDebug() <<
      Q_FUNC_INFO << "mIBU: boil60 post-boil" << boil60WithRamp.postBoil_ibus << "(ramp)" <<
      boil60NoRamp.postBoil_ibus << "(no ramp); hop stand" << hopStandWithRamp.postBoil_ibus << "(ramp)" <<
      hopStandNoRamp.postBoil_ibus << "(no ramp); during ramp" << duringRampWithRamp.postBoil_ibus;

   // The ramp doesn't change anything in the boil proper
   QVERIFY(fuzzyComp(boil60WithRamp.boil_ibus, boil60NoRamp.boil_ibus, 0.0001));
   // Boil hops spend longer in hot wort if there is a ramp down to the hop stand temperature
   QVERIFY2(boil60WithRamp.postBoil_ibus > boil60NoRamp.postBoil_ibus,
            "Ramp time did not increase post-boil IBUs of boil addition");
   // Hops added at the start of the hop stand see exactly the same temperatures, ramp or no ramp
   QVERIFY2(fuzzyComp(hopStandWithRamp.postBoil_ibus, hopStandNoRamp.postBoil_ibus, 0.0001),
            "Ramp time changed IBUs of hop stand addition");
   QVERIFY(hopStandWithRamp.postBoil_ibus > 0.1);
   // Hops added during the ramp are in hotter wort for longer than those added after it
   QVERIFY2(duringRampWithRamp.postBoil_ibus > hopStandWithRamp.postBoil_ibus,
            "Addition during ramp gave fewer IBUs than addition after ramp");

   //
   // Part 3: mIBU uses the kettle volume at flameout (rather than the post-boil volume) for the rate of natural
   // cooling.  Inputs are as for Hosom's worked example in testPostBoilIbus.
   //
   auto parms = IbuMethods::IbuCalculationParms{
      .AArating                  = 0.10,
      .hops_grams                = 56.7,
      .postBoilVolume_liters     = 19.87,
      .wortGravity_sg            = 1.060,
      .timeInBoil_minutes        = 6.0,
      .kettleInternalDiameter_cm = 38.0,
      .kettleOpeningDiameter_cm  = 38.0,
   };
   parms.coolTime_minutes = 10.0;
   auto const volumeNotSet = IbuMethods::getIbuBreakdown(parms);
   parms.kettleVolumeAtFlameout_liters = 19.87;
   auto const volumeSame   = IbuMethods::getIbuBreakdown(parms);
   QVERIFY(fuzzyComp(volumeNotSet.total(), volumeSame.total(), 0.0001));
   // More wort in the kettle means slower natural cooling, so more post-boil IBUs (but the same boil IBUs)
   parms.kettleVolumeAtFlameout_liters = 25.0;
   auto const volumeLarger = IbuMethods::getIbuBreakdown(parms);
   QVERIFY(fuzzyComp(volumeLarger.boil_ibus, volumeSame.boil_ibus, 0.0001));
   QVERIFY2(volumeLarger.postBoil_ibus > volumeSame.postBoil_ibus,
            "mIBU post-boil IBUs do not depend on kettle volume at flameout");

   return;
}

void RecipeCalcTests::testIbuFormulas() {
   qDebug() << Q_FUNC_INFO << "Starting";

   //
   // Make sure we put the IBU formula back to what TestEnvironment set, however we exit this function
   //
   struct RestoreIbuFormula {
      Ibu::Formula const saved = IbuMethods::formula;
      ~RestoreIbuFormula() { IbuMethods::formula = saved; }
   } restoreIbuFormula;

   //
   // Part 1: Garetz.  2 oz (56.7 g) of 10% AA whole hops in 19.87 l.  With no concentration (ie pre-boil volume not
   // set), OG 1.050 and a hopping rate factor of 1, IBUs are just Garetz utilization × mg/l of alpha acids.
   //
   double const mgPerLiter = 0.10 * 56.7 * 1000.0 / 19.87;
   auto makeParms = [](double const timeInBoil_minutes) {
      return IbuMethods::IbuCalculationParms{
         .AArating              = 0.10,
         .hops_grams            = 56.7,
         .postBoilVolume_liters = 19.87,
         .wortGravity_sg        = 1.050,
         .timeInBoil_minutes    = timeInBoil_minutes,
         .hopForm               = IbuMethods::HopForm::Whole,
         .undilutedOg_sg        = 1.050,
      };
   };

   IbuMethods::formula = Ibu::Formula::Garetz;
   QVERIFY(!IbuMethods::modelsPostBoilIsomerization(Ibu::Formula::Garetz));
   QVERIFY( IbuMethods::usesHoppingRateFactor      (Ibu::Formula::Garetz));
   for (auto const & [minutes, utilization_pct] : {std::pair{ 5.0,  0.0}, std::pair{10.0,  0.0}, std::pair{12.0,  2.0},
                                                   std::pair{20.0,  5.0}, std::pair{30.0, 11.0}, std::pair{45.0, 18.0},
                                                   std::pair{60.0, 20.0}, std::pair{75.0, 22.0}, std::pair{90.0, 23.0},
                                                   std::pair{120.0, 23.0}}) {
      auto const parms = makeParms(minutes);
      QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * utilization_pct / 100.0, 0.001),
               QString("Garetz at %1 minutes").arg(minutes).toLocal8Bit().constData());
   }
   // Pellet factor of 1.10 applies up to 30 minutes but not beyond
   auto parms = makeParms(20.0);
   parms.hopForm = IbuMethods::HopForm::Pellet;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.05 * 1.10, 0.001));
   parms = makeParms(60.0);
   parms.hopForm = IbuMethods::HopForm::Pellet;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.20, 0.001));
   // The pellet adjustment ends immediately after 30 minutes.
   parms = makeParms(30.0);
   parms.hopForm = IbuMethods::HopForm::Powder;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.11 * 1.10, 0.001));
   parms = makeParms(30.0001);
   parms.hopForm = IbuMethods::HopForm::Pellet;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.14, 0.001));
   parms = makeParms(30.0);
   parms.hopForm = IbuMethods::HopForm::Plug;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.11, 0.001));
   // Concentration factor and gravity factor: 23.66 l pre-boil, 19.87 l post-boil, OG 1.060.  CF = 0.8398, so boil
   // gravity = 1.05039 and gravity factor = 1.00194
   parms = makeParms(60.0);
   parms.undilutedOg_sg       = 1.060;
   parms.preBoilVolume_liters = 23.66;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.20 / 1.0019442, 0.001));
   // Hopping rate factor divides everything
   parms = makeParms(60.0);
   parms.hoppingRateFactor = 1.25;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.20 / 1.25, 0.001));
   // Post-boil additions give nothing
   parms = makeParms(0.0);
   parms.postBoilAddition = true;
   parms.coolTime_minutes = 30.0;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), 0.0, 0.0001));

   //
   // The hopping rate factor solves HF = 1 + CF × (U / HF) / 260
   //
   for (auto const & [totalIbus, concentrationFactor] : {std::pair{57.071, 1.0}, std::pair{120.0, 0.84},
                                                         std::pair{0.0, 1.0}}) {
      double const hoppingRateFactor = IbuMethods::garetzHoppingRateFactor(totalIbus, concentrationFactor);
      QVERIFY(fuzzyComp(hoppingRateFactor,
                        1.0 + concentrationFactor * (totalIbus / hoppingRateFactor) / 260.0,
                        0.000001));
   }
   QVERIFY(fuzzyComp(IbuMethods::garetzHoppingRateFactor(57.071, 1.0), 1.185203, 0.00001));

   //
   // Part 2: Daniels.  Separate tables for whole and pellet hops, plus Rager's gravity correction.
   //
   IbuMethods::formula = Ibu::Formula::Daniels;
   QVERIFY(!IbuMethods::modelsPostBoilIsomerization(Ibu::Formula::Daniels));
   QVERIFY( IbuMethods::usesHoppingRateFactor      (Ibu::Formula::Daniels));
   for (auto const & [minutes, whole_pct, pellet_pct] : {std::tuple{ 0.0,  5.0,  6.0}, std::tuple{ 9.9,  5.0,  6.0},
                                                         std::tuple{10.0, 12.0, 15.0}, std::tuple{25.0, 15.0, 19.0},
                                                         std::tuple{30.0, 19.0, 24.0}, std::tuple{50.0, 22.0, 27.0},
                                                         std::tuple{60.0, 24.0, 30.0}, std::tuple{90.0, 27.0, 34.0}}) {
      parms = makeParms(minutes);
      QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * whole_pct / 100.0, 0.001),
               QString("Daniels whole at %1 minutes").arg(minutes).toLocal8Bit().constData());
      parms.hopForm = IbuMethods::HopForm::Pellet;
      QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * pellet_pct / 100.0, 0.001),
               QString("Daniels pellet at %1 minutes").arg(minutes).toLocal8Bit().constData());
   }
   parms = makeParms(60.0);
   parms.wortGravity_sg = 1.060;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.24 / 1.05, 0.001));
   for (auto const & [minutes, whole_pct, pellet_pct] : {std::tuple{19.9, 12.0, 15.0},
                                                         std::tuple{20.0, 15.0, 19.0},
                                                         std::tuple{44.9, 19.0, 24.0},
                                                         std::tuple{45.0, 22.0, 27.0}}) {
      parms = makeParms(minutes);
      QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * whole_pct / 100.0, 0.001));
      parms.hopForm = IbuMethods::HopForm::Powder;
      QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * pellet_pct / 100.0, 0.001));
   }
   parms = makeParms(20.0);
   parms.hopForm = IbuMethods::HopForm::Plug;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.15, 0.001));

   //
   // Part 2a: Noonan, per Michael Hall's Tables 1 and 2.  Utilization is linear between Hall's values (every 2.5
   // minutes), held at the 90 minute value beyond that, and multiplied by the gravity correction.  In particular,
   // longer boils must never give fewer IBUs (which the polynomial we used to use did).
   //
   IbuMethods::formula = Ibu::Formula::Noonan;
   QVERIFY(!IbuMethods::modelsPostBoilIsomerization(Ibu::Formula::Noonan));
   QVERIFY(!IbuMethods::usesHoppingRateFactor      (Ibu::Formula::Noonan));
   for (auto const & [minutes, utilization_pct] : {std::pair{ 0.0,  5.0}, std::pair{ 5.0,  5.0}, std::pair{11.25, 6.85},
                                                   std::pair{30.0, 15.0}, std::pair{45.0, 21.5}, std::pair{60.0, 28.0},
                                                   std::pair{80.0, 30.0}, std::pair{90.0, 31.0}, std::pair{100.0, 31.0},
                                                   std::pair{150.0, 31.0}}) {
      parms = makeParms(minutes);
      parms.wortGravity_sg = 1.040;
      QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * utilization_pct / 100.0, 0.001),
               QString("Noonan at %1 minutes").arg(minutes).toLocal8Bit().constData());
   }
   double previousIbus = 0.0;
   for (double minutes = 0.0; minutes <= 120.0; minutes += 0.5) {
      parms = makeParms(minutes);
      double const ibus = IbuMethods::getIbus(parms);
      QVERIFY2(ibus >= previousIbus, QString("Noonan IBUs fall at %1 minutes").arg(minutes).toLocal8Bit().constData());
      previousIbus = ibus;
   }
   for (auto const & [minutes, gravity_sg, correction] : {
      // Gravity bands: keys are upper bounds, so 1.050 is still 1.0
      std::tuple{60.0, 1.050, 1.0000}, std::tuple{60.0, 1.051 , 0.9286}, std::tuple{60.0, 1.070, 0.8571},
      std::tuple{60.0, 1.080, 0.8214}, std::tuple{60.0, 1.090 , 0.7500}, std::tuple{60.0, 1.120, 0.7500},
      // 30 minute column, and at or below 30 minutes
      std::tuple{30.0, 1.080, 0.8667}, std::tuple{15.0, 1.090 , 0.8000},
      // Between 30 and 60 minutes, linear between the two columns
      std::tuple{45.0, 1.080, (0.8667 + 0.8214) / 2.0},
      // Beyond 60 minutes, the 60 minute column
      std::tuple{90.0, 1.060, 0.9286},
   }) {
      double const utilization_pct = (minutes == 15.0) ? 8.0 : (minutes == 30.0) ? 15.0 : (minutes == 45.0) ? 21.5 :
                                     (minutes == 60.0) ? 28.0 : 31.0;
      parms = makeParms(minutes);
      parms.wortGravity_sg = gravity_sg;
      QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * utilization_pct / 100.0 * correction, 0.001),
               QString("Noonan at %1 minutes, SG %2").arg(minutes).arg(gravity_sg).toLocal8Bit().constData());
   }
   parms = makeParms(0.0);
   parms.postBoilAddition = true;
   parms.coolTime_minutes = 30.0;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), 0.0, 0.0001));

   //
   // For formulae that don't handle hop form themselves, we apply the generic adjustment
   //
   IbuMethods::formula = Ibu::Formula::Tinseth;
   parms = makeParms(60.0);
   double const tinsethWhole = IbuMethods::getIbus(parms);
   parms.hopForm = IbuMethods::HopForm::Pellet;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), tinsethWhole * 1.10, 0.0001));
   parms.hopForm = IbuMethods::HopForm::Plug;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), tinsethWhole * 1.02, 0.0001));

   //
   // Part 3: Mosher.  Separate whole-hop and pellet grids that already include gravity.  60 minutes at SG 1.050 is 23%
   // whole and 28% pellet.
   //
   IbuMethods::formula = Ibu::Formula::Mosher;
   QCOMPARE(IbuMethods::formulaStringMappingUc[Ibu::Formula::Mosher], QString("Mosher"));
   QVERIFY(!IbuMethods::modelsPostBoilIsomerization(Ibu::Formula::Mosher));
   QVERIFY(!IbuMethods::usesHoppingRateFactor     (Ibu::Formula::Mosher));
   double constexpr mosherTimes[] = {5, 15, 30, 45, 60, 90};
   double constexpr mosherGravities[] = {1.030, 1.040, 1.050, 1.060, 1.070, 1.080, 1.090};
   double constexpr expectedWhole[][7] = {
      {5, 5, 4, 4, 3, 3, 3}, {12, 12, 11, 11, 11, 10, 9},
      {17, 17, 16, 16, 15, 15, 13}, {21, 21, 20, 19, 18, 17, 16},
      {24, 23, 23, 22, 21, 20, 18}, {28, 27, 26, 26, 25, 23, 21}
   };
   double constexpr expectedPellet[][7] = {
      {6, 6, 5, 5, 4, 4, 3}, {15, 15, 14, 14, 13, 13, 11},
      {22, 21, 21, 20, 19, 18, 16}, {26, 26, 25, 24, 23, 22, 21},
      {29, 28, 28, 27, 26, 25, 23}, {35, 34, 33, 32, 31, 29, 27}
   };
   for (int row = 0; row < 6; ++row) {
      for (int column = 0; column < 7; ++column) {
         for (auto const form : {IbuMethods::HopForm::Whole, IbuMethods::HopForm::Pellet}) {
            parms = makeParms(mosherTimes[row]);
            parms.wortGravity_sg = mosherGravities[column];
            parms.hopForm = form;
            double const expected = form == IbuMethods::HopForm::Pellet ?
                                    expectedPellet[row][column] : expectedWhole[row][column];
            QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * expected / 100.0, 0.001),
                     QString("Mosher form %1, row %2, column %3").arg(static_cast<int>(form)).arg(row).arg(column)
                        .toLocal8Bit().constData());
         }
      }
   }
   parms = makeParms(60.0);
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.23, 0.001));
   parms.hopForm = IbuMethods::HopForm::Plug;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.23, 0.001));
   parms.hopForm = IbuMethods::HopForm::Pellet;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.28, 0.001));
   parms.hopForm = IbuMethods::HopForm::Powder;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.28, 0.001));
   parms.hopForm = IbuMethods::HopForm::Extract;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.23, 0.001));
   parms.hopForm = std::nullopt;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.23, 0.001));
   parms = makeParms(60.0);
   parms.wortGravity_sg = 1.060;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.22, 0.001));
   // Gravity below the first column uses that column.  60 minutes at 1.030 is 24%.
   parms.wortGravity_sg = 1.020;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.24, 0.001));
   parms.wortGravity_sg = 1.100;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.18, 0.001));
   parms = makeParms(2.5);
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.02, 0.001));
   parms.hopForm = IbuMethods::HopForm::Powder;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.025, 0.001));
   parms = makeParms(120.0);
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.26, 0.001));
   // 0 minutes and post-boil additions contribute nothing.
   parms = makeParms(0.0);
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), 0.0, 0.0001));
   parms.postBoilAddition = true;
   parms.coolTime_minutes = 30.0;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), 0.0, 0.0001));
   // 75 minutes at SG 1.055 is halfway from 60 to 90 minutes and halfway from 1.050 to 1.060.
   // At 60 minutes that gravity is halfway between 23% and 22% (22.5%).  At 90 minutes both columns are 26%.
   // Halfway in time is 24.25%.
   parms = makeParms(75.0);
   parms.wortGravity_sg = 1.055;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.2425, 0.001));
   parms.hopForm = IbuMethods::HopForm::Pellet;
   // At 60 minutes SG 1.055 is 27.5%; at 90 it is 32.5%.
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.30, 0.001));
   parms.postBoilVolume_liters = 0.0;
   QCOMPARE(IbuMethods::getIbus(parms), 0.0);

   //
   // Part 4: Burch.  Midpoint of each published range.  Under 15 minutes is 5%, from 15 up to 45 minutes is 10%, and
   // 45 minutes or longer is 29%.  Gravity does not change the result.  Pellets get the generic 1.10 factor.
   //
   IbuMethods::formula = Ibu::Formula::Burch;
   QCOMPARE(IbuMethods::formulaStringMappingUc[Ibu::Formula::Burch], QString("Burch"));
   QVERIFY(!IbuMethods::modelsPostBoilIsomerization(Ibu::Formula::Burch));
   QVERIFY(!IbuMethods::usesHoppingRateFactor     (Ibu::Formula::Burch));
   for (auto const formula : {Ibu::Formula::Tinseth, Ibu::Formula::Rager, Ibu::Formula::Noonan,
                              Ibu::Formula::Garetz, Ibu::Formula::Daniels, Ibu::Formula::mIbu,
                              Ibu::Formula::Smph, Ibu::Formula::Mosher}) {
      QVERIFY(!IbuMethods::modelsDryHopBitterness(formula));
   }
   for (auto const & [minutes, utilization_pct] : {std::pair{ 0.0,  5.0}, std::pair{10.0,  5.0}, std::pair{14.9,  5.0},
                                                   std::pair{15.0, 10.0}, std::pair{30.0, 10.0}, std::pair{42.0, 10.0},
                                                   std::pair{44.9, 10.0}, std::pair{45.0, 29.0},
                                                   std::pair{60.0, 29.0}, std::pair{90.0, 29.0}}) {
      parms = makeParms(minutes);
      QVERIFY2(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * utilization_pct / 100.0, 0.001),
               QString("Burch at %1 minutes").arg(minutes).toLocal8Bit().constData());
   }
   parms = makeParms(60.0);
   parms.wortGravity_sg = 1.080;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.29, 0.001));
   parms.hopForm = IbuMethods::HopForm::Pellet;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.29 * 1.10, 0.001));
   parms.hopForm = IbuMethods::HopForm::Plug;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), mgPerLiter * 0.29 * 1.02, 0.001));
   parms = makeParms(0.0);
   parms.postBoilAddition = true;
   parms.coolTime_minutes = 30.0;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), 0.0, 0.0001));
   parms = makeParms(60.0);
   parms.postBoilAddition = true;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(parms), 0.0, 0.0001));
   parms = makeParms(60.0);
   parms.postBoilVolume_liters = 0.0;
   QCOMPARE(IbuMethods::getIbus(parms), 0.0);
   parms = makeParms(60.0);
   parms.dryHop = true;
   auto const dryHopBreakdown = IbuMethods::getIbuBreakdown(parms);
   QCOMPARE(dryHopBreakdown.boil_ibus, 0.0);
   QCOMPARE(dryHopBreakdown.postBoil_ibus, 0.0);
   QVERIFY(fuzzyComp(dryHopBreakdown.nonIaa_ibus, mgPerLiter * 0.05, 0.001));
   QVERIFY(fuzzyComp(dryHopBreakdown.total(), mgPerLiter * 0.05, 0.001));
   parms.timeInBoil_minutes = 0.0;
   parms.wortGravity_sg = 1.090;
   parms.hopForm = IbuMethods::HopForm::Pellet;
   QVERIFY(fuzzyComp(IbuMethods::getIbuBreakdown(parms).nonIaa_ibus, mgPerLiter * 0.05 * 1.10, 0.001));
   parms.hopForm = IbuMethods::HopForm::Plug;
   QVERIFY(fuzzyComp(IbuMethods::getIbuBreakdown(parms).nonIaa_ibus, mgPerLiter * 0.05 * 1.02, 0.001));
   parms.postBoilVolume_liters = 0.0;
   QCOMPARE(IbuMethods::getIbuBreakdown(parms).total(), 0.0);

   //
   // Part 5: SMPH, against John-Paul Hosom's worked examples in section 4.4 of "A Summary of Factors Affecting IBUs"
   // (https://jphosom.github.io/alchemyoverlord/blog/11-a-summary-of-factors-affecting-ibus/alchemyoverlord-blog-content11.html):
   // OG 1.055, post-boil volume 5.25 gallons (19.87 l), 8.8% AA well-preserved hop cones, 10 minutes natural cooling
   // after flameout, and IBUs one week after the start of fermentation.  He gives:
   //
   //    2 oz (56.7 g) added at flameout:  14.65 IBU (of which 8.35 ppm IAA, 7.27 IBU from oAA, 0.35 from hop
   //                                      polyphenols and 1.04 from malt polyphenols)
   //    2 oz added at 60 minutes:         44.6 IBU
   //    6 oz (170.1 g) at 60 minutes:     90.90 IBU
   //    6 oz added at flameout:           27.8 IBU
   //
   // and, with 2 oz of 5.26% AA hops added at flameout and instant cooling, 5.98 IBU.
   //
   // He doesn't give the kettle dimensions or the pre-boil volume.  We assume a kettle 33 cm across (fully open), and
   // 1 US gallon per hour of evaporation, which matter for the flameout and 60 minute additions respectively.
   //
   // The definitive reference for SMPH is Hosom's own calculator (https://jphosom.github.io/alchemyoverlord/ibu_SMPH.html,
   // source at https://github.com/jphosom/alchemyoverlord/blob/master/js/ibu_SMPH.js), so we also check against the
   // results it gives (version 1.0.7, run with the same inputs, and natural cooling at the same rate) -- both for
   // Hosom's worked examples and for some other cases that exercise parts of the model that the worked examples don't.
   // We expect to be within 0.5% or so of the calculator (the main difference being that its natural cooling curve
   // starts at 100.00°C rather than 100.10°C) and within 1% or so of the worked examples (which presumably come from an
   // earlier version of the calculator).
   //
   IbuMethods::formula = Ibu::Formula::Smph;
   QVERIFY(IbuMethods::modelsPostBoilIsomerization(Ibu::Formula::Smph));
   QVERIFY(!IbuMethods::usesHoppingRateFactor     (Ibu::Formula::Smph));
   double const maltIbus = IbuMethods::recipeLevelIbus(1.055);
   QVERIFY2(fuzzyComp(maltIbus, 1.045, 0.001), "Malt polyphenol IBUs");
   // Malt-derived IBUs increase as the pH is lowered
   QVERIFY2(fuzzyComp(IbuMethods::recipeLevelIbus(1.055, 5.25), 2.340, 0.001), "Malt polyphenol IBUs at pH 5.25");
   auto kettleVolume_l = [](double const timeInBoil_minutes) {
      return 19.87 + 3.785412 * timeInBoil_minutes / 60.0;
   };
   auto makeSmphParms = [&](double const aa, double const grams, double const timeInBoil_minutes) {
      IbuMethods::IbuCalculationParms smphParms{
         .AArating                  = aa,
         .hops_grams                = grams,
         .postBoilVolume_liters     = 19.87,
         .wortGravity_sg            = 1.055,
         .timeInBoil_minutes        = timeInBoil_minutes,
         .coolTime_minutes          = 10.0,
         .kettleInternalDiameter_cm = 33.0,
         .kettleOpeningDiameter_cm  = 33.0,
         .hopForm                   = IbuMethods::HopForm::Whole,
         .undilutedOg_sg            = 1.055,
         .kettleVolumeAtAddition_liters = kettleVolume_l(timeInBoil_minutes),
      };
      return smphParms;
   };
   struct HosomExample {
      char const * description;
      double aa;
      double grams;
      double timeInBoil_minutes;
      double coolTime_minutes;
      double hosomTotalIbus;
      double calculatorTotalIbus; // From Hosom's calculator
   };
   for (auto const & example : {HosomExample{"2 oz at flameout"            , 0.088 ,  56.7,  0.0, 10.0, 14.65, 14.635},
                                HosomExample{"2 oz at 60 minutes"          , 0.088 ,  56.7, 60.0, 10.0, 44.6 , 44.798},
                                HosomExample{"6 oz at 60 minutes"          , 0.088 , 170.1, 60.0, 10.0, 90.90, 91.076},
                                HosomExample{"6 oz at flameout"            , 0.088 , 170.1,  0.0, 10.0, 27.8 , 27.702},
                                HosomExample{"5.26% AA, instant cooling"   , 0.0526,  56.7,  0.0,  0.0,  5.98,  5.983}}) {
      auto smphParms = makeSmphParms(example.aa, example.grams, example.timeInBoil_minutes);
      smphParms.coolTime_minutes = example.coolTime_minutes;
      double const total = IbuMethods::getIbus(smphParms) + maltIbus;
      qDebug() <<
         Q_FUNC_INFO << example.description << ": SMPH" << total << ", Hosom" << example.hosomTotalIbus <<
         ", calculator" << example.calculatorTotalIbus;
      QVERIFY2(fuzzyComp(total, example.calculatorTotalIbus, example.calculatorTotalIbus * 0.005), example.description);
      QVERIFY2(fuzzyComp(total, example.hosomTotalIbus, example.hosomTotalIbus * 0.01), example.description);
   }

   //
   // Other cases, against Hosom's calculator.  In all cases, the post-boil volume is 19.87 l, there is 1 US gallon per
   // hour of evaporation, the kettle is 33 cm across (fully open), and the hops are well preserved.  The
   // multiple-addition cases check that the alpha-acid solubility limit is applied incrementally, addition by
   // addition, and that, in a tie, additions are taken in order.
   //
   struct CalculatorAddition {
      double aa;
      double grams;
      double timeInBoil_minutes;
      bool   pellets;
      double calculatorIbus;
   };
   struct CalculatorCase {
      char const * description;
      double originalGravity_sg;
      double postBoilPh;
      double coolTime_minutes;
      Yeast::Flocculation flocculation;
      std::vector<CalculatorAddition> additions;
      double calculatorTotalIbus; // Including malt polyphenols
      double boilingPoint_c = 100.0;
   };
   for (auto const & calculatorCase : {
      CalculatorCase{"Pellets, pH 5.25", 1.055, 5.25, 10.0, Yeast::Flocculation::Medium,
                     {{0.088, 56.7, 60.0, true, 41.181}}, 43.521},
      CalculatorCase{"High flocculation, OG 1.080", 1.080, 5.75, 10.0, Yeast::Flocculation::High,
                     {{0.088, 56.7, 60.0, false, 36.920}}, 38.440},
      // The gravity loss factor applies here only because of the time in hot wort after flameout
      CalculatorCase{"35 minutes + 15 minutes cooling, OG 1.080", 1.080, 5.75, 15.0, Yeast::Flocculation::Medium,
                     {{0.10, 50.0, 35.0, false, 31.257}}, 32.777},
      CalculatorCase{"Flameout + 45 minutes cooling, OG 1.080", 1.080, 5.75, 45.0, Yeast::Flocculation::Medium,
                     {{0.10, 100.0, 0.0, false, 29.703}}, 31.223},
      CalculatorCase{"Heavy hopping, four additions", 1.065, 5.4, 15.0, Yeast::Flocculation::Medium,
                     {{0.12,  80.0, 60.0, false, 62.077},
                      {0.12,  80.0, 30.0, false, 25.647},
                      {0.10,  60.0, 10.0, true ,  9.898},
                      {0.10, 100.0,  0.0, true ,  7.322}}, 107.250},
      CalculatorCase{"Two additions at 60 minutes", 1.050, 5.75, 5.0, Yeast::Flocculation::Medium,
                     {{0.14, 60.0, 60.0, false, 63.874},
                      {0.14, 60.0, 60.0, false, 30.345}}, 95.170},
      // At altitude, where the wort boils at 95°C (about 1,500 m or 5,000 ft), there is less isomerization.  (In the
      // calculator, we set "Boiling Temperature" and lower the exponential temperature-decay parameter C to match.)
      CalculatorCase{"60 minutes, boiling at 95°C", 1.055, 5.75, 10.0, Yeast::Flocculation::Medium,
                     {{0.088, 56.7, 60.0, false, 35.570}}, 36.615, 95.0},
      CalculatorCase{"Flameout, boiling at 95°C", 1.055, 5.75, 10.0, Yeast::Flocculation::Medium,
                     {{0.088, 56.7, 0.0, false, 11.546}}, 12.591, 95.0},
      CalculatorCase{"Heavy hopping, four additions, boiling at 95°C", 1.065, 5.4, 15.0, Yeast::Flocculation::Medium,
                     {{0.12,  80.0, 60.0, false, 49.805},
                      {0.12,  80.0, 30.0, false, 19.088},
                      {0.10,  60.0, 10.0, true ,  6.283},
                      {0.10, 100.0,  0.0, true ,  4.690}}, 82.172, 95.0},
   }) {
      IbuMethods::IbuCalculationParms commonParms = makeSmphParms(0.0, 0.0, 0.0);
      commonParms.wortGravity_sg     = calculatorCase.originalGravity_sg;
      commonParms.undilutedOg_sg = calculatorCase.originalGravity_sg;
      commonParms.postBoilPh         = calculatorCase.postBoilPh;
      commonParms.coolTime_minutes   = calculatorCase.coolTime_minutes;
      commonParms.yeastFlocculation  = calculatorCase.flocculation;
      commonParms.boilingPoint_c     = calculatorCase.boilingPoint_c;
      std::vector<IbuMethods::KettleAlphaAcidAddition> kettleAdditions;
      for (auto const & addition : calculatorCase.additions) {
         kettleAdditions.push_back({.minutesBeforeFlameout = addition.timeInBoil_minutes,
                                    .alphaAcids_mg         = addition.aa * addition.grams * 1000.0,
                                    .kettleVolume_liters   = kettleVolume_l(addition.timeInBoil_minutes)});
      }
      auto const dissolvedBefore_ppm =
         IbuMethods::smphDissolvedAlphaAcidsBeforeAdditions_ppm(kettleAdditions, commonParms);
      QCOMPARE(dissolvedBefore_ppm.size(), calculatorCase.additions.size());
      QVERIFY(fuzzyComp(dissolvedBefore_ppm[0], 0.0, 0.0001));
      double total = IbuMethods::recipeLevelIbus(calculatorCase.originalGravity_sg, calculatorCase.postBoilPh);
      for (std::size_t ii = 0; ii < calculatorCase.additions.size(); ++ii) {
         auto const & addition = calculatorCase.additions[ii];
         auto smphParms = commonParms;
         smphParms.AArating                      = addition.aa;
         smphParms.hops_grams                    = addition.grams;
         smphParms.timeInBoil_minutes            = addition.timeInBoil_minutes;
         smphParms.hopForm                       = addition.pellets ? IbuMethods::HopForm::Pellet :
                                                                      IbuMethods::HopForm::Whole;
         smphParms.kettleVolumeAtAddition_liters = kettleAdditions[ii].kettleVolume_liters;
         smphParms.kettleDissolvedAlphaAcids_ppm = dissolvedBefore_ppm[ii];
         double const ibus = IbuMethods::getIbus(smphParms);
         qDebug() <<
            Q_FUNC_INFO << calculatorCase.description << "addition" << ii << ": SMPH" << ibus << ", calculator" <<
            addition.calculatorIbus;
         QVERIFY2(fuzzyComp(ibus, addition.calculatorIbus, addition.calculatorIbus * 0.005), calculatorCase.description);
         total += ibus;
      }
      qDebug() <<
         Q_FUNC_INFO << calculatorCase.description << ": SMPH" << total << ", calculator" <<
         calculatorCase.calculatorTotalIbus;
      QVERIFY2(fuzzyComp(total, calculatorCase.calculatorTotalIbus, calculatorCase.calculatorTotalIbus * 0.005),
               calculatorCase.description);
   }

   // Breakdown for 2 oz at flameout: 8.35 ppm IAA is 5.99 IBU; non-IAA (excluding malt) is 7.27 + 0.35 IBU
   auto smphParms = makeSmphParms(0.088, 56.7, 0.0);
   auto breakdown = IbuMethods::getIbuBreakdown(smphParms);
   QVERIFY(fuzzyComp(breakdown.boil_ibus    , 0.0         , 0.0001));
   QVERIFY(fuzzyComp(breakdown.postBoil_ibus, 8.35 * 50.0/69.68, 0.05));
   QVERIFY(fuzzyComp(breakdown.nonIaa_ibus  , 7.27 + 0.35 , 0.05));

   // Pellets produce twice as much oAA during the boil, but the same IAA
   smphParms.hopForm = IbuMethods::HopForm::Pellet;
   auto const pelletBreakdown = IbuMethods::getIbuBreakdown(smphParms);
   QVERIFY(fuzzyComp(pelletBreakdown.postBoil_ibus, breakdown.postBoil_ibus, 0.0001));
   QVERIFY(fuzzyComp(pelletBreakdown.nonIaa_ibus - 0.35, (breakdown.nonIaa_ibus - 0.35) * 2.0, 0.02));

   // Lower pH reduces IBUs, mostly from non-IAA; high flocculation reduces IBUs
   smphParms = makeSmphParms(0.088, 56.7, 60.0);
   double const neutralIbus = IbuMethods::getIbus(smphParms);
   smphParms.postBoilPh = 5.25;
   QVERIFY(IbuMethods::getIbus(smphParms) < neutralIbus);
   smphParms.postBoilPh = std::nullopt;
   smphParms.yeastFlocculation = Yeast::Flocculation::High;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(smphParms), neutralIbus * 0.95, 0.05));

   //
   // Wort clarity affects only IAA, whereas krausen affects IAA and, about three times as much, the non-IAA
   // compounds.  Cf getWortClarityValue, getKrausenValue and compute_LF_nonIAA_krausen in Hosom's calculator.  Not
   // setting either is the same as setting the default (average clarity, medium krausen deposits).
   //
   smphParms = makeSmphParms(0.088, 56.7, 60.0);
   auto const neutralBreakdown = IbuMethods::getIbuBreakdown(smphParms);
   QVERIFY(neutralBreakdown.boil_ibus   > 1.0);
   QVERIFY(neutralBreakdown.nonIaa_ibus > 1.0);
   auto checkBreakdown = [&](IbuMethods::IbuCalculationParms const & icParms,
                             double const iaaFactor,
                             double const nonIaaFactor,
                             char const * const description) {
      auto const imBreakdown = IbuMethods::getIbuBreakdown(icParms);
      qDebug() <<
         Q_FUNC_INFO << description << ": IAA" << imBreakdown.boil_ibus << "(neutral" << neutralBreakdown.boil_ibus <<
         "), non-IAA" << imBreakdown.nonIaa_ibus << "(neutral" << neutralBreakdown.nonIaa_ibus << ")";
      QVERIFY2(fuzzyComp(imBreakdown.boil_ibus  , neutralBreakdown.boil_ibus   * iaaFactor   , 0.001), description);
      QVERIFY2(fuzzyComp(imBreakdown.nonIaa_ibus, neutralBreakdown.nonIaa_ibus * nonIaaFactor, 0.001), description);
      return;
   };
   smphParms.wortClarity     = Measurement::Qualitative::WortClarity::Average;
   smphParms.krausenHandling = Fermentation::KrausenHandling::MediumDeposits;
   checkBreakdown(smphParms, 1.0, 1.0, "Defaults");
   smphParms.wortClarity     = Measurement::Qualitative::WortClarity::Cloudy;
   checkBreakdown(smphParms, 0.8, 1.0, "Cloudy");
   smphParms.wortClarity     = Measurement::Qualitative::WortClarity::VeryClear;
   checkBreakdown(smphParms, 1.3, 1.0, "Very clear");
   smphParms.wortClarity     = std::nullopt;
   smphParms.krausenHandling = Fermentation::KrausenHandling::BlownOffVigorousFermentation;
   checkBreakdown(smphParms, 0.729, 1.0 - 3.0 * (1.0 - 0.729), "Blown off, vigorous");
   smphParms.krausenHandling = Fermentation::KrausenHandling::MixedIn;
   checkBreakdown(smphParms, 1.1268, 1.0 + 3.0 * 0.1268, "Mixed in");
   smphParms.wortClarity     = Measurement::Qualitative::WortClarity::SomewhatCloudy;
   smphParms.krausenHandling = Fermentation::KrausenHandling::HeavyDeposits;
   checkBreakdown(smphParms, 0.9 * 0.95, 1.0 - 3.0 * 0.05, "Somewhat cloudy, heavy deposits");

   // With well-preserved hops (which is what we assume), there are no oxidized beta acids, so the beta-acid rating
   // makes no difference
   smphParms = makeSmphParms(0.088, 56.7, 60.0);
   smphParms.betaAcidRating = 0.08;
   QVERIFY(fuzzyComp(IbuMethods::getIbus(smphParms), neutralIbus, 0.0001));

   // A hop stand at 80°C gives IAA after flameout, but less than one at boiling
   smphParms = makeSmphParms(0.088, 56.7, 0.0);
   smphParms.postBoilAddition = true;
   smphParms.coolTime_minutes = 20.0;
   smphParms.postBoilTemperatureProfile = {{.duration_minutes = 20.0, .startTemp_c =  80.0, .endTemp_c =  80.0, .naturalCooling = false}};
   double const at80 = IbuMethods::getIbuBreakdown(smphParms).postBoil_ibus;
   smphParms.postBoilTemperatureProfile = {{.duration_minutes = 20.0, .startTemp_c = 100.0, .endTemp_c = 100.0, .naturalCooling = false}};
   double const at100 = IbuMethods::getIbuBreakdown(smphParms).postBoil_ibus;
   qDebug() << Q_FUNC_INFO << "SMPH 20 minute hop stand: at 80°C" << at80 << ", at 100°C" << at100;
   QVERIFY(at80 > 0.5);
   QVERIFY(at80 < at100 / 2.0);

   //
   // Part 6: Recipe level.  With Garetz, doubling the hops gives less than double the IBUs (because of the hopping rate
   // factor), whereas with Tinseth it gives exactly double.
   //
   auto recipe = std::make_shared<Recipe>("IBU Formulas Test");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setEquipment(this->pimpl->m_equipFiveGalNoLoss);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(24.0);
   boil->setBoilTime_mins(60.0);
   auto addition = std::make_shared<RecipeAdditionHop>("Boil 60");
   addition->setHop(this->pimpl->m_cascade_4pct.get());
   addition->setStage(RecipeAddition::Stage::Boil);
   addition->setStep(2);
   addition->setAddAtTime_mins(60.0);
   addition->setQuantity(0.050);
   addition->setMeasure(Measurement::PhysicalQuantity::Mass);
   addition = recipe->addAddition(addition);

   auto ibusAt = [&](Ibu::Formula const formula, double const quantity_kg) {
      IbuMethods::formula = formula;
      addition->setQuantity(quantity_kg);
      return recipe->ibuFromHopAddition(*addition);
   };
   double const tinseth50 = ibusAt(Ibu::Formula::Tinseth, 0.050);
   double const tinseth100 = ibusAt(Ibu::Formula::Tinseth, 0.100);
   QVERIFY(fuzzyComp(tinseth100, 2.0 * tinseth50, 0.0001));
   double const garetz50  = ibusAt(Ibu::Formula::Garetz, 0.050);
   double const garetz100 = ibusAt(Ibu::Formula::Garetz, 0.100);
   qDebug() << Q_FUNC_INFO << "Garetz: 50 g gives" << garetz50 << ", 100 g gives" << garetz100;
   QVERIFY(garetz50 > 1.0);
   QVERIFY(garetz100 > garetz50);
   QVERIFY(garetz100 < 2.0 * garetz50);
   double const smph50  = ibusAt(Ibu::Formula::Smph, 0.050);
   QVERIFY(smph50 > 1.0);

   //
   // The recipe's expected wort clarity, and the krausen handling of its fermentation, are passed through to SMPH, but
   // make no difference to other formulae
   //
   recipe->setWortClarity(Measurement::Qualitative::WortClarity::Cloudy);
   double const smph50Cloudy = ibusAt(Ibu::Formula::Smph, 0.050);
   qDebug() << Q_FUNC_INFO << "SMPH: 50 g gives" << smph50 << ", or" << smph50Cloudy << "with cloudy wort";
   QVERIFY(smph50Cloudy < smph50);
   QVERIFY(fuzzyComp(ibusAt(Ibu::Formula::Tinseth, 0.050), tinseth50, 0.0001));

   auto fermentation = std::make_shared<Fermentation>("Blow-off tube");
   ObjectStoreWrapper::insert(fermentation);
   fermentation->setKrausenHandling(Fermentation::KrausenHandling::BlownOffNormalFermentation);
   recipe->setFermentation(fermentation);
   double const smph50CloudyBlownOff = ibusAt(Ibu::Formula::Smph, 0.050);
   qDebug() << Q_FUNC_INFO << "SMPH: 50 g gives" << smph50CloudyBlownOff << "with cloudy wort and krausen blown off";
   QVERIFY(smph50CloudyBlownOff < smph50Cloudy);

   recipe->setWortClarity(std::nullopt);
   fermentation->setKrausenHandling(std::nullopt);
   QVERIFY(fuzzyComp(ibusAt(Ibu::Formula::Smph, 0.050), smph50, 0.0001));

   //
   // Burch counts a dry hop at 5% utilization.  Cascade here is a pellet, so the generic 1.10 factor applies.  Other
   // formulae still give a dry hop nothing.  50 g of 4% AA pellets in a 20 l batch: 0.05 × 1.10 × 0.04 × 50 × 1000 / 20.
   //
   auto dryHop = std::make_shared<RecipeAdditionHop>("Dry hop");
   dryHop->setHop(this->pimpl->m_cascade_4pct.get());
   dryHop->setStage(RecipeAddition::Stage::Fermentation);
   dryHop->setQuantity(0.050);
   dryHop->setMeasure(Measurement::PhysicalQuantity::Mass);
   dryHop = recipe->addAddition(dryHop);
   IbuMethods::formula = Ibu::Formula::Tinseth;
   QVERIFY(fuzzyComp(recipe->ibuFromHopAddition(*dryHop), 0.0, 0.0001));
   IbuMethods::formula = Ibu::Formula::Burch;
   QVERIFY(IbuMethods::modelsDryHopBitterness(Ibu::Formula::Burch));
   QVERIFY(!IbuMethods::modelsDryHopBitterness(Ibu::Formula::Tinseth));
   double const burchDryHopIbus = 0.05 * 1.10 * 0.04 * 50.0 * 1000.0 / 20.0;
   auto const fermentationBreakdown = recipe->ibuBreakdownFromHopAddition(*dryHop);
   QCOMPARE(fermentationBreakdown.boil_ibus, 0.0);
   QVERIFY(fuzzyComp(fermentationBreakdown.nonIaa_ibus, burchDryHopIbus, 0.001));
   QVERIFY(fuzzyComp(fermentationBreakdown.total(), burchDryHopIbus, 0.001));

   // Packaging-stage hops are dry hops too (RecipeAdditionHop::use()).
   auto packagingHop = std::make_shared<RecipeAdditionHop>("Packaging hop");
   packagingHop->setHop(this->pimpl->m_cascade_4pct.get());
   packagingHop->setStage(RecipeAddition::Stage::Packaging);
   packagingHop->setQuantity(0.050);
   packagingHop->setMeasure(Measurement::PhysicalQuantity::Mass);
   packagingHop = recipe->addAddition(packagingHop);
   IbuMethods::formula = Ibu::Formula::Tinseth;
   QVERIFY(fuzzyComp(recipe->ibuFromHopAddition(*packagingHop), 0.0, 0.0001));
   IbuMethods::formula = Ibu::Formula::Burch;
   auto const packagingBreakdown = recipe->ibuBreakdownFromHopAddition(*packagingHop);
   QCOMPARE(packagingBreakdown.boil_ibus, 0.0);
   QVERIFY(fuzzyComp(packagingBreakdown.nonIaa_ibus, burchDryHopIbus, 0.001));
   QVERIFY(fuzzyComp(packagingBreakdown.total(), burchDryHopIbus, 0.001));

   // A dry-hop-only recipe has no IBU estimate until it has a positive batch size.
   recipe->removeAddition(addition);
   QVERIFY(fuzzyComp(recipe->IBU(), 2.0 * burchDryHopIbus, 0.001));
   recipe->setBatchSize_l(0.0);
   QCOMPARE(recipe->IBU(), 0.0);
   QCOMPARE(recipe->ibuFromHopAddition(*dryHop), 0.0);
   QCOMPARE(recipe->ibuFromHopAddition(*packagingHop), 0.0);
   recipe->setBatchSize_l(20.0);
   QVERIFY(fuzzyComp(recipe->IBU(), 2.0 * burchDryHopIbus, 0.001));

   return;
}

void RecipeCalcTests::testBoilStepPhases() {
   qDebug() << Q_FUNC_INFO << "Starting";

   using Phase = Boil::StepPhase;
   //
   // Make a list of boil steps from (start temp, end temp, length) triples, where a negative temperature means "not
   // set" (ie, per dotBeer, at boiling)
   //
   auto makeSteps = [](std::vector<std::tuple<double, double, double>> const & temps) {
      QList<std::shared_ptr<BoilStep>> steps;
      int stepNumber = 0;
      for (auto const & [startTemp_c, endTemp_c, stepTime_mins] : temps) {
         auto step = std::make_shared<BoilStep>(QString("Step %1").arg(++stepNumber));
         step->setStartTemp_c(startTemp_c < 0.0 ? std::nullopt : std::optional<double>{startTemp_c});
         step->setEndTemp_c  (endTemp_c   < 0.0 ? std::nullopt : std::optional<double>{endTemp_c  });
         step->setStepTime_mins(stepTime_mins);
         steps.append(step);
      }
      return steps;
   };
   auto checkPhases = [&](std::vector<std::tuple<double, double, double>> const & temps,
                          std::vector<Phase> const & expected,
                          char const * const description) {
      auto const phases = Boil::stepPhases(makeSteps(temps));
      QVERIFY2(phases == expected, description);
      return;
   };

   // Standard three-step boil
   checkPhases({{65.0, 100.0, 15.0}, {100.0, 100.0, 60.0}, {100.0, 20.0, 20.0}},
               {Phase::PreBoil, Phase::BoilProper, Phase::PostBoil},
               "Standard boil");

   // Temperatures not set mean boiling.  A step with only an end temperature below boiling is cooling.
   checkPhases({{-1.0, -1.0, 60.0}, {-1.0, 20.0, 20.0}},
               {Phase::BoilProper, Phase::PostBoil},
               "Temperatures not set");

   // A hot whirlpool (100°C → 92°C) is post-boil, even though it stays above 81°C
   checkPhases({{65.0, 100.0, 15.0}, {100.0, 100.0, 60.0}, {100.0, 92.0, 10.0}, {92.0, 20.0, 15.0}},
               {Phase::PreBoil, Phase::BoilProper, Phase::PostBoil, Phase::PostBoil},
               "Hot whirlpool");

   // A hop stand held above 81°C after a cooling step does not count as boil proper again
   checkPhases({{100.0, 100.0, 60.0}, {100.0, 92.0, 5.0}, {92.0, 92.0, 20.0}},
               {Phase::BoilProper, Phase::PostBoil, Phase::PostBoil},
               "Hop stand after cooling step");

   // At altitude, a whirlpool held at 93°C straight after a boil at 95°C is post-boil, because it starts lower than
   // the boil ended
   checkPhases({{70.0, 95.0, 15.0}, {95.0, 95.0, 60.0}, {93.0, 93.0, 20.0}},
               {Phase::PreBoil, Phase::BoilProper, Phase::PostBoil},
               "Whirlpool at altitude");

   // A step held at boiling after the boil (eg running the whirlpool pump before switching off the heat) is boil proper
   checkPhases({{100.0, 100.0, 60.0}, {100.0, 100.0, 10.0}, {100.0, 20.0, 20.0}},
               {Phase::BoilProper, Phase::BoilProper, Phase::PostBoil},
               "Held at boiling after boil");

   // A boil proper can be split over several steps, eg 81°C counts (ie "at or above")
   checkPhases({{81.0, 81.0, 30.0}, {81.0, 100.0, 10.0}, {100.0, 100.0, 30.0}},
               {Phase::BoilProper, Phase::BoilProper, Phase::BoilProper},
               "Split boil");

   // Nothing identifiable as the boil proper
   checkPhases({{65.0, 78.0, 15.0}, {78.0, 20.0, 15.0}},
               {Phase::PreBoil, Phase::PreBoil},
               "No boil proper");

   // Boil time, and the steps of the boil proper, follow the classification
   auto boil = std::make_shared<Boil>("Hop stand after cooling step");
   ObjectStoreWrapper::insert(boil);
   for (auto const & step : makeSteps({{65.0, 100.0, 15.0}, {100.0, 100.0, 60.0}, {100.0, 92.0, 5.0}, {92.0, 92.0, 20.0}})) {
      boil->add(step);
   }
   QVERIFY2(fuzzyComp(boil->boilTime_mins(), 60.0, 0.001), "Hop stand counted as boil proper");
   auto const [firstBoilProperStep, lastBoilProperStep] = boil->boilProperSteps();
   QCOMPARE(firstBoilProperStep, 2);
   QCOMPARE(lastBoilProperStep , 2);
   // The post-boil profile starts after the boil proper, and includes the hop stand
   auto const profile = boil->postBoilProfile();
   QCOMPARE(profile.segments.size(), static_cast<std::size_t>(2));
   QVERIFY(profile.duration_mins && fuzzyComp(*profile.duration_mins, 25.0, 0.001));
   // ensureStandardProfile should not add anything, as the boil already ends with a post-boil step
   boil->ensureStandardProfile();
   QCOMPARE(boil->boilSteps().size(), 4);

   return;
}

void RecipeCalcTests::testBoilChangesRecalculate() {
   qDebug() << Q_FUNC_INFO << "Starting";

   struct RestoreIbuFormula {
      Ibu::Formula const saved = IbuMethods::formula;
      ~RestoreIbuFormula() { IbuMethods::formula = saved; }
   } restoreIbuFormula;
   // mIBU, so that post-boil step temperatures affect IBUs as well as the boil time
   IbuMethods::formula = Ibu::Formula::mIbu;

   //
   // A recipe whose boil is created by nonOptBoil() (as for a new recipe), with some grain, a 60 minute hop addition
   // and a hop stand addition.
   //
   // The fixtures need to be in the object store for additions to refer to them (by ID), but other tests might already
   // have put them there
   if (this->pimpl->m_twoRow->key() <= 0) {
      ObjectStoreWrapper::insert(this->pimpl->m_twoRow);
   }
   if (this->pimpl->m_cascade_4pct->key() <= 0) {
      ObjectStoreWrapper::insert(this->pimpl->m_cascade_4pct);
   }
   auto recipe = std::make_shared<Recipe>("Boil Changes Recalculate Test");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setBrewhouseEfficiency_pct(70.0);
   recipe->setEquipment(this->pimpl->m_equipFiveGalNoLoss);
   auto grain = std::make_shared<RecipeAdditionFermentable>("Two Row");
   grain->setFermentable(this->pimpl->m_twoRow.get());
   grain->setStage(RecipeAddition::Stage::Mash);
   grain->setQuantity(4.5);
   grain->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(grain);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(25.0);
   boil->setBoilTime_mins(60.0); // This also ensures the standard profile
   QCOMPARE(boil->boilSteps().size(), 3);
   boil->boilSteps()[2]->setStepTime_mins(10.0);
   auto hopStand = std::make_shared<BoilStep>("Hop stand");
   hopStand->setStartTemp_c(80.0);
   hopStand->setEndTemp_c(80.0);
   hopStand->setStepTime_mins(20.0);
   boil->add(hopStand);
   auto addHops = [&](QString const & name, int const step, std::optional<double> const addAtTime_mins) {
      auto addition = std::make_shared<RecipeAdditionHop>(name);
      addition->setHop(this->pimpl->m_cascade_4pct.get());
      addition->setStage(RecipeAddition::Stage::Boil);
      addition->setStep(step);
      addition->setAddAtTime_mins(addAtTime_mins);
      addition->setQuantity(0.030);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      recipe->addAddition(addition);
      return;
   };
   addHops("Boil 60"  , 2, 60.0        );
   addHops("Hop stand", 4, std::nullopt);
   recipe->recalcAll();

   //
   // After each change to the boil, the recipe's cached values should already be what a full recalculation gives,
   // without anyone having to call Recipe::recalcAll.
   //
   struct Calcs {
      double ibu;
      double postBoilVolume_l;
      double og;
      double boilGrav;
   };
   auto cachedCalcs = [&]() {
      return Calcs{recipe->IBU(), recipe->postBoilVolume_l(), recipe->og(), recipe->boilGrav()};
   };
   //
   // Checks that the cached values match a full recalculation, and returns them, so the caller can check that the change
   // made the expected difference (otherwise the check here proves nothing).
   //
   auto checkUpToDate = [&](Calcs const & before, char const * const description) {
      Calcs const cached = cachedCalcs();
      recipe->recalcAll();
      Calcs const fresh = cachedCalcs();
      qDebug() <<
         Q_FUNC_INFO << description << ": IBU" << before.ibu << "->" << cached.ibu << "(fresh" << fresh.ibu <<
         "), post-boil volume" << before.postBoilVolume_l << "->" << cached.postBoilVolume_l << "(fresh" <<
         fresh.postBoilVolume_l << "), OG" << before.og << "->" << cached.og << "(fresh" << fresh.og <<
         "), boil gravity" << before.boilGrav << "->" << cached.boilGrav << "(fresh" << fresh.boilGrav << ")";
      bool const upToDate = fuzzyComp(cached.ibu             , fresh.ibu             , 0.0001) &&
                            fuzzyComp(cached.postBoilVolume_l, fresh.postBoilVolume_l, 0.0001) &&
                            fuzzyComp(cached.og              , fresh.og              , 0.0001) &&
                            fuzzyComp(cached.boilGrav        , fresh.boilGrav        , 0.0001);
      return std::pair{upToDate, fresh};
   };
   auto changed = [](double const lhs, double const rhs) { return !fuzzyComp(lhs, rhs, 0.0001); };

   // Editing the length of the boil proper in place (ie changing a BoilStep) changes the evaporation
   auto before = cachedCalcs();
   boil->boilSteps()[1]->setStepTime_mins(90.0);
   auto [upToDate, after] = checkUpToDate(before, "Boil step time changed");
   QVERIFY2(upToDate, "Boil step time changed");
   QVERIFY(changed(after.postBoilVolume_l, before.postBoilVolume_l));

   // Editing a post-boil step's temperature changes the IBUs from the hop stand (with mIBU)
   before = cachedCalcs();
   boil->boilSteps()[3]->setStartTemp_c(90.0);
   boil->boilSteps()[3]->setEndTemp_c  (90.0);
   std::tie(upToDate, after) = checkUpToDate(before, "Hop stand temperature changed");
   QVERIFY2(upToDate, "Hop stand temperature changed");
   QVERIFY(changed(after.ibu, before.ibu));

   // Editing a property of the Boil itself
   before = cachedCalcs();
   boil->setPreBoilSize_l(27.0);
   std::tie(upToDate, after) = checkUpToDate(before, "Pre-boil size changed");
   QVERIFY2(upToDate, "Pre-boil size changed");
   QVERIFY(changed(after.postBoilVolume_l, before.postBoilVolume_l));
   QVERIFY(changed(after.boilGrav        , before.boilGrav        ));

   // Removing a step (the natural cooling before the hop stand, so the hop stand starts at flameout)
   before = cachedCalcs();
   boil->remove(boil->boilSteps()[2]);
   QCOMPARE(boil->boilSteps().size(), 3);
   std::tie(upToDate, after) = checkUpToDate(before, "Step removed");
   QVERIFY2(upToDate, "Step removed");
   QVERIFY(changed(after.ibu, before.ibu));

   //
   // If we switch the recipe to a different boil, changes to the new one should be picked up, and changes to the old
   // one should no longer affect the recipe.
   //
   auto newBoil = std::make_shared<Boil>("Replacement Boil");
   ObjectStoreWrapper::insert(newBoil);
   recipe->setBoil(newBoil);
   newBoil->setPreBoilSize_l(25.0);
   newBoil->setBoilTime_mins(60.0);
   QCOMPARE(recipe->boil(), newBoil);
   before = cachedCalcs();
   newBoil->boilSteps()[1]->setStepTime_mins(75.0);
   std::tie(upToDate, after) = checkUpToDate(before, "Replacement boil step time changed");
   QVERIFY2(upToDate, "Replacement boil step time changed");
   QVERIFY(changed(after.postBoilVolume_l, before.postBoilVolume_l));

   before = cachedCalcs();
   QSignalSpy recipeChangedSpy(recipe.get(), &NamedEntity::changed);
   boil->boilSteps()[1]->setStepTime_mins(45.0);
   boil->setPreBoilSize_l(30.0);
   QCOMPARE(recipeChangedSpy.count(), 0);
   QVERIFY(fuzzyComp(cachedCalcs().ibu, before.ibu, 0.0001));

   return;
}

void RecipeCalcTests::testInventory() {
   qDebug() << Q_FUNC_INFO << "Starting";
   Measurement::Amount amountOfHop{123.45, Measurement::Units::kilograms};
   auto hopPurchase = std::make_shared<StockPurchaseHop>("Hop Purchase");
   hopPurchase->setHop(this->pimpl->m_cascade_4pct.get());
   hopPurchase->setAmount(amountOfHop);
   ObjectStoreWrapper::insert(hopPurchase);
   QVariant inventoryRaw = this->pimpl->m_cascade_4pct->property(*PropertyNames::Ingredient::totalInventory);
   QVERIFY2(inventoryRaw.canConvert<Measurement::Amount>(), "Error retrieving hop inventory property");
   Measurement::Amount inventory = inventoryRaw.value<Measurement::Amount>();

   QVERIFY2(fuzzyComp(inventory.quantity, 123.45,  0.00000001), "Wrong hop inventory amount");
   QVERIFY2(inventory.unit == &Measurement::Units::kilograms, "Wrong hop inventory units");

   //
   // If the recipe uses the hop by volume, we can't take it from stock that is measured by mass, and we should be told
   // about this so the user can be warned.  See https://github.com/Brewtarget/brewtarget/issues/1028.
   //
   auto recipe = std::make_shared<Recipe>("Inventory Test");
   ObjectStoreWrapper::insert(recipe);
   auto brewLog = std::make_shared<BrewLog>(*recipe);
   // MainWindow always does this too, to fill in the required fields.  (See testKettleGravityAveragingInterval for why it
   // matters that things we leave in the database are valid.)
   brewLog->populateNote(recipe.get());
   ObjectStoreWrapper::insert(brewLog);
   Measurement::Amount const amountByVolume{0.5, Measurement::Units::liters};
   StockReductionResult const mismatched = StockPurchaseHop::reduceTotalInventory(*this->pimpl->m_cascade_4pct,
                                                                                  amountByVolume,
                                                                                  *brewLog);
   QVERIFY2(mismatched.mismatchedStockMeasure, "Mismatched stock measure not reported");
   QVERIFY(*mismatched.mismatchedStockMeasure == Measurement::PhysicalQuantity::Mass);
   QVERIFY(fuzzyComp(mismatched.notTakenFromStock.quantity, 0.5, 0.00000001));
   inventory = this->pimpl->m_cascade_4pct->totalInventory();
   QVERIFY2(fuzzyComp(inventory.quantity, 123.45, 0.00000001), "Inventory changed despite mismatched measure");

   // Whereas, using it by mass is fine
   Measurement::Amount const amountByMass{0.45, Measurement::Units::kilograms};
   StockReductionResult const matched = StockPurchaseHop::reduceTotalInventory(*this->pimpl->m_cascade_4pct,
                                                                               amountByMass,
                                                                               *brewLog);
   QVERIFY2(!matched.mismatchedStockMeasure, "Spurious mismatched stock measure");
   QVERIFY(fuzzyComp(matched.notTakenFromStock.quantity, 0.0, 0.00000001));
   inventory = this->pimpl->m_cascade_4pct->totalInventory();
   QVERIFY2(fuzzyComp(inventory.quantity, 123.0, 0.00000001), "Inventory not reduced");

   return;
}

void RecipeCalcTests::testYeastPacketStock() {
   double const tolerance = 0.0000001;
   QDate const intendedUseDate{2026, 6, 1};

   auto yeast = std::make_shared<Yeast>("Packet Stock US-05");
   ObjectStoreWrapper::insert(yeast);

   //
   // Basic conversions
   //
   Measurement::Amount const twoPackets{2.0, Measurement::Units::numberOf};
   QVERIFY(!yeast->convertAmount(twoPackets, Measurement::PhysicalQuantity::Mass));
   yeast->setPacketSize(Measurement::Amount{11.5, Measurement::Units::grams});
   std::optional<Measurement::Amount> const twoPacketsAsMass =
      yeast->convertAmount(twoPackets, Measurement::PhysicalQuantity::Mass);
   QVERIFY(twoPacketsAsMass);
   QVERIFY(twoPacketsAsMass->unit == &Measurement::Units::kilograms);
   QVERIFY(fuzzyComp(twoPacketsAsMass->quantity, 0.023, tolerance));
   std::optional<Measurement::Amount> const massAsPackets =
      yeast->convertAmount(Measurement::Amount{46.0, Measurement::Units::grams}, Measurement::PhysicalQuantity::Count);
   QVERIFY(massAsPackets);
   QVERIFY(massAsPackets->unit == &Measurement::Units::numberOf);
   QVERIFY(fuzzyComp(massAsPackets->quantity, 4.0, tolerance));
   // Packet size is by mass, so we can't convert to or from volume
   QVERIFY(!yeast->convertAmount(twoPackets, Measurement::PhysicalQuantity::Volume));
   // Converting to the same physical quantity always works
   QVERIFY(yeast->convertAmount(Measurement::Amount{0.5, Measurement::Units::liters},
                                Measurement::PhysicalQuantity::Volume));

   //
   // Stock: 1 packet, plus 23 g (= 2 packets) measured by mass
   //
   auto packetPurchase = std::make_shared<StockPurchaseYeast>();
   packetPurchase->setIngredient(*yeast);
   packetPurchase->setAmount(Measurement::Amount{1.0, Measurement::Units::numberOf});
   packetPurchase->setDateReceived(QDate{2026, 1, 1});
   ObjectStoreWrapper::insert(packetPurchase);
   auto massPurchase = std::make_shared<StockPurchaseYeast>();
   massPurchase->setIngredient(*yeast);
   massPurchase->setAmount(Measurement::Amount{0.023, Measurement::Units::kilograms});
   massPurchase->setDateReceived(QDate{2026, 2, 1});
   ObjectStoreWrapper::insert(massPurchase);

   //
   // Recipe needs 2 packets, which we have, but only if we count the stock measured by mass
   //
   auto recipe = std::make_shared<Recipe>("Packet Stock Test");
   ObjectStoreWrapper::insert(recipe);
   auto addition = std::make_shared<RecipeAdditionYeast>(*recipe, *yeast);
   addition->setQuantity(2.0);
   addition->setMeasure(Measurement::PhysicalQuantity::Count);
   recipe->addAddition(addition);

   QList<IngredientRequirement> requirements = IngredientRequirement::calculate<Yeast>(*recipe, 1.0, intendedUseDate);
   QCOMPARE(requirements.size(), 1);
   QVERIFY(requirements[0].m_needed.unit == &Measurement::Units::numberOf);
   QVERIFY(fuzzyComp(requirements[0].m_stock.total.quantity, 3.0, tolerance));
   QVERIFY(requirements[0].m_stockInOtherMeasures.isEmpty());
   QVERIFY(requirements[0].canCompare());
   QVERIFY(fuzzyComp(requirements[0].minimumToBuy()->quantity, 0.0, tolerance));

   // Without a packet size, we can't use the stock measured by mass, so we need to buy one packet
   yeast->setPacketSize(std::nullopt);
   requirements = IngredientRequirement::calculate<Yeast>(*recipe, 1.0, intendedUseDate);
   QVERIFY(fuzzyComp(requirements[0].m_stock.total.quantity, 1.0, tolerance));
   QCOMPARE(requirements[0].m_stockInOtherMeasures.size(), 1);
   QVERIFY(!requirements[0].canCompare());
   yeast->setPacketSize(Measurement::Amount{11.5, Measurement::Units::grams});

   //
   // Brewing the recipe takes the 1 packet, then the equivalent of 1 packet (11.5 g) from the stock measured by mass
   //
   auto brewLog = std::make_shared<BrewLog>(*recipe);
   brewLog->populateNote(recipe.get());
   ObjectStoreWrapper::insert(brewLog);
   StockReductionResult const result = StockPurchaseYeast::reduceTotalInventory(*yeast, addition->amount(), *brewLog);
   QVERIFY(!result.mismatchedStockMeasure);
   QVERIFY(fuzzyComp(result.notTakenFromStock.quantity, 0.0, tolerance));
   QVERIFY(fuzzyComp(packetPurchase->amountRemaining().quantity, 0.0   , tolerance));
   QVERIFY(fuzzyComp(massPurchase  ->amountRemaining().quantity, 0.0115, tolerance));

   //
   // Brewing again needs 2 packets (23 g), but there's only 11.5 g left, so 1 packet isn't taken from stock
   //
   StockReductionResult const result2 = StockPurchaseYeast::reduceTotalInventory(*yeast, addition->amount(), *brewLog);
   QVERIFY(result2.notTakenFromStock.unit == &Measurement::Units::numberOf);
   QVERIFY(fuzzyComp(result2.notTakenFromStock.quantity, 1.0, tolerance));
   QVERIFY(fuzzyComp(massPurchase->amountRemaining().quantity, 0.0, tolerance));

   //
   // Stock in packets, recipe by mass: 17 g is 1.48 packets, but we can't use part of a packet, so 2 are taken
   //
   auto morePackets = std::make_shared<StockPurchaseYeast>();
   morePackets->setIngredient(*yeast);
   morePackets->setAmount(Measurement::Amount{5.0, Measurement::Units::numberOf});
   morePackets->setDateReceived(QDate{2026, 3, 1});
   ObjectStoreWrapper::insert(morePackets);
   StockReductionResult const result3 = StockPurchaseYeast::reduceTotalInventory(
      *yeast, Measurement::Amount{0.017, Measurement::Units::kilograms}, *brewLog
   );
   QVERIFY(fuzzyComp(result3.notTakenFromStock.quantity, 0.0, tolerance));
   QVERIFY(fuzzyComp(morePackets->amountRemaining().quantity, 3.0, tolerance));
   // Similarly, 1.5 packets in the recipe means 2 packets from stock
   StockReductionResult const result4 = StockPurchaseYeast::reduceTotalInventory(
      *yeast, Measurement::Amount{1.5, Measurement::Units::numberOf}, *brewLog
   );
   QVERIFY(fuzzyComp(result4.notTakenFromStock.quantity, 0.0, tolerance));
   QVERIFY(fuzzyComp(morePackets->amountRemaining().quantity, 1.0, tolerance));

   //
   // Stock check: recipe needs 2.5 packets, and we have 1, so we need to buy 2 (not 1.5)
   //
   addition->setQuantity(2.5);
   requirements = IngredientRequirement::calculate<Yeast>(*recipe, 1.0, intendedUseDate);
   QCOMPARE(requirements.size(), 1);
   QVERIFY(requirements[0].m_buyInWholeUnits);
   QVERIFY(fuzzyComp(requirements[0].m_stock.total.quantity, 1.0, tolerance));
   QVERIFY(fuzzyComp(requirements[0].minimumToBuy()->quantity, 2.0, tolerance));

   //
   // How amounts are shown (eg in the recipe printout).  Packet size is 11.5 g.
   //
   QString const twoPacketsText = yeast->displayAmount(Measurement::Amount{2.0, Measurement::Units::numberOf});
   // NB: Until bt_en.ts has the English plural forms for the new "%n packet(s)" message, we'll get "2 packet(s)"
   //     rather than "2 packets", so we only check the start of the text
   QVERIFY2(twoPacketsText.startsWith("2 packet"), qPrintable(twoPacketsText));
   QVERIFY2(twoPacketsText.contains(" ("), qPrintable(twoPacketsText));
   // 23 g is exactly 2 packets
   QString const exactMass = yeast->displayAmount(Measurement::Amount{0.023, Measurement::Units::kilograms});
   QVERIFY2(exactMass.contains("(2 packet") && !exactMass.contains("="), qPrintable(exactMass));
   // 17 g is 1.48 packets, so we show what 2 packets would weigh
   QString const inexactMass = yeast->displayAmount(Measurement::Amount{0.017, Measurement::Units::kilograms});
   QVERIFY2(inexactMass.contains("(2 packet") && inexactMass.contains(" = "), qPrintable(inexactMass));
   // Without a packet size, packets are still shown as packets, and mass as mass
   yeast->setPacketSize(std::nullopt);
   QVERIFY(yeast->displayAmount(Measurement::Amount{1.0, Measurement::Units::numberOf}).startsWith("1 packet"));
   QVERIFY(!yeast->displayAmount(Measurement::Amount{0.017, Measurement::Units::kilograms}).contains("packet"));

   return;
}

void RecipeCalcTests::testStockCheck() {
   //
   // We use our own ingredients here, rather than the shared ones in pimpl, so that stock purchases made in other tests
   // (eg testInventory) don't affect the results.
   //
   QDate const intendedUseDate{2026, 6, 1};
   QDate const longAgo{2025, 1, 1};
   QDate const expiredDate{2026, 1, 1};
   QDate const futureDate{2027, 1, 1};

   auto marisOtter = std::make_shared<Fermentable>("Stock Check Maris Otter");
   auto fuggles    = std::make_shared<Hop        >("Stock Check Fuggles"    );
   auto gypsum     = std::make_shared<Misc       >("Stock Check Gypsum"     );
   auto lacticAcid = std::make_shared<Misc       >("Stock Check Lactic Acid");
   auto us05       = std::make_shared<Yeast      >("Stock Check US-05"      );
   marisOtter->setFineGrindYield_pct(80.0); // Every fermentable should have a yield -- see Fermentable::hasYield
   ObjectStoreWrapper::insert(marisOtter);
   ObjectStoreWrapper::insert(fuggles   );
   ObjectStoreWrapper::insert(gypsum    );
   ObjectStoreWrapper::insert(lacticAcid);
   ObjectStoreWrapper::insert(us05      );

   //
   // Stock
   //
   //    Maris Otter: 1 kg expired + 3 kg OK = 4 kg
   //    Fuggles:     60 g received, plus 100 g ordered but not yet received
   //    Gypsum:      none
   //    Lactic Acid: 100 g -- ie measured by mass, whereas the recipe will measure it by volume
   //    US-05:       2 packets
   //
   auto makePurchase = []<class StockPurchaseClass, class IngredientClass>(IngredientClass & ingredient,
                                                                           Measurement::Amount const & amount,
                                                                           std::optional<QDate> const dateReceived,
                                                                           std::optional<QDate> const dateBestBefore) {
      auto purchase = std::make_shared<StockPurchaseClass>();
      purchase->setIngredient(ingredient);
      purchase->setAmount(amount);
      purchase->setDateReceived(dateReceived);
      purchase->setDateBestBefore(dateBestBefore);
      ObjectStoreWrapper::insert(purchase);
      return purchase;
   };
   makePurchase.template operator()<StockPurchaseFermentable>(
      *marisOtter, Measurement::Amount{1.0, Measurement::Units::kilograms}, longAgo, expiredDate
   );
   makePurchase.template operator()<StockPurchaseFermentable>(
      *marisOtter, Measurement::Amount{3.0, Measurement::Units::kilograms}, longAgo, futureDate
   );
   makePurchase.template operator()<StockPurchaseHop>(
      *fuggles, Measurement::Amount{0.060, Measurement::Units::kilograms}, longAgo, futureDate
   );
   {
      // On order: nothing received, and no date received
      auto hopOrder = makePurchase.template operator()<StockPurchaseHop>(
         *fuggles, Measurement::Amount{0.0, Measurement::Units::kilograms}, std::nullopt, futureDate
      );
      hopOrder->setDateOrdered(intendedUseDate.addDays(-7));
      hopOrder->setAmountOrdered(Measurement::Amount{0.100, Measurement::Units::kilograms});
      QVERIFY(hopOrder->isOnOrder());
   }
   makePurchase.template operator()<StockPurchaseMisc>(
      *lacticAcid, Measurement::Amount{0.100, Measurement::Units::kilograms}, longAgo, std::nullopt
   );
   makePurchase.template operator()<StockPurchaseYeast>(
      *us05, Measurement::Amount{2.0, Measurement::Units::numberOf}, longAgo, futureDate
   );

   //
   // Recipe
   //
   //    Maris Otter: 3 kg + 1.5 kg = 4.5 kg
   //    Fuggles:     20 g + 20 g + 10 g = 50 g
   //    Gypsum:      5 g
   //    Lactic Acid: 5 mL
   //    US-05:       1 packet
   //
   auto recipe = std::make_shared<Recipe>("Stock Check Test");
   ObjectStoreWrapper::insert(recipe);
   auto addToRecipe = [&]<class RecipeAdditionClass, class IngredientClass>(Recipe & rec,
                                                                            IngredientClass & ingredient,
                                                                            double const quantity,
                                                                            Measurement::PhysicalQuantity const measure) {
      auto addition = std::make_shared<RecipeAdditionClass>(rec, ingredient);
      addition->setQuantity(quantity);
      addition->setMeasure(measure);
      rec.addAddition(addition);
      return;
   };
   addToRecipe.template operator()<RecipeAdditionFermentable>(*recipe, *marisOtter, 3.0  , Measurement::PhysicalQuantity::Mass  );
   addToRecipe.template operator()<RecipeAdditionFermentable>(*recipe, *marisOtter, 1.5  , Measurement::PhysicalQuantity::Mass  );
   addToRecipe.template operator()<RecipeAdditionHop        >(*recipe, *fuggles   , 0.020, Measurement::PhysicalQuantity::Mass  );
   addToRecipe.template operator()<RecipeAdditionHop        >(*recipe, *fuggles   , 0.020, Measurement::PhysicalQuantity::Mass  );
   addToRecipe.template operator()<RecipeAdditionHop        >(*recipe, *fuggles   , 0.010, Measurement::PhysicalQuantity::Mass  );
   addToRecipe.template operator()<RecipeAdditionMisc       >(*recipe, *gypsum    , 0.005, Measurement::PhysicalQuantity::Mass  );
   addToRecipe.template operator()<RecipeAdditionMisc       >(*recipe, *lacticAcid, 0.005, Measurement::PhysicalQuantity::Volume);
   addToRecipe.template operator()<RecipeAdditionYeast      >(*recipe, *us05      , 1.0  , Measurement::PhysicalQuantity::Count );

   double const tolerance = 0.0000001;

   //
   // Fermentables: 4.5 kg needed, 4 kg in stock (of which 1 kg expired) => buy 0.5 kg
   //
   QList<IngredientRequirement> const fermentables = IngredientRequirement::calculate<Fermentable>(*recipe, 1.0, intendedUseDate);
   QCOMPARE(fermentables.size(), 1);
   IngredientRequirement const & malt = fermentables[0];
   QVERIFY(malt.m_ingredient == marisOtter);
   QVERIFY(malt.m_needed.unit == &Measurement::Units::kilograms);
   QVERIFY(fuzzyComp(malt.m_needed.quantity           , 4.5, tolerance));
   QVERIFY(fuzzyComp(malt.m_stock.total.quantity      , 4.0, tolerance));
   QVERIFY(fuzzyComp(malt.m_stock.expired.quantity    , 1.0, tolerance));
   QVERIFY(fuzzyComp(malt.m_stock.onOrder.quantity, 0.0, tolerance));
   QVERIFY(malt.m_stockInOtherMeasures.isEmpty());
   QVERIFY(malt.canCompare());
   QVERIFY(malt.minimumToBuy());
   QVERIFY(fuzzyComp(malt.minimumToBuy()->quantity, 0.5, tolerance));

   // Double batch => buy 5 kg
   QList<IngredientRequirement> const fermentablesX2 = IngredientRequirement::calculate<Fermentable>(*recipe, 2.0, intendedUseDate);
   QCOMPARE(fermentablesX2.size(), 1);
   QVERIFY(fuzzyComp(fermentablesX2[0].m_needed.quantity        , 9.0, tolerance));
   QVERIFY(fuzzyComp(fermentablesX2[0].minimumToBuy()->quantity, 5.0, tolerance));

   // Two recipes: this one plus another using 2 kg of the same malt => buy 2.5 kg
   auto otherRecipe = std::make_shared<Recipe>("Stock Check Test 2");
   ObjectStoreWrapper::insert(otherRecipe);
   addToRecipe.template operator()<RecipeAdditionFermentable>(*otherRecipe, *marisOtter, 2.0, Measurement::PhysicalQuantity::Mass);
   QList<IngredientRequirement> const fermentablesBoth = IngredientRequirement::calculate<Fermentable>(
      QList<RecipeMultiple>{{recipe.get(), 1.0}, {otherRecipe.get(), 1.0}}, intendedUseDate
   );
   QCOMPARE(fermentablesBoth.size(), 1);
   QVERIFY(fuzzyComp(fermentablesBoth[0].m_needed.quantity        , 6.5, tolerance));
   QVERIFY(fuzzyComp(fermentablesBoth[0].minimumToBuy()->quantity, 2.5, tolerance));

   // Stock that's expired now wasn't expired a year earlier
   QList<IngredientRequirement> const fermentablesLastYear =
      IngredientRequirement::calculate<Fermentable>(*recipe, 1.0, intendedUseDate.addYears(-1));
   QVERIFY(fuzzyComp(fermentablesLastYear[0].m_stock.expired.quantity, 0.0, tolerance));

   //
   // Hops: three additions totalling 50 g needed; 60 g in stock (plus 100 g on order, which doesn't count) => buy
   // nothing
   //
   QList<IngredientRequirement> const hops = IngredientRequirement::calculate<Hop>(*recipe, 1.0, intendedUseDate);
   QCOMPARE(hops.size(), 1);
   IngredientRequirement const & hop = hops[0];
   QVERIFY(hop.m_ingredient == fuggles);
   QVERIFY(fuzzyComp(hop.m_needed.quantity           , 0.050, tolerance));
   QVERIFY(fuzzyComp(hop.m_stock.total.quantity  , 0.060, tolerance));
   QVERIFY(fuzzyComp(hop.m_stock.expired.quantity, 0.0  , tolerance));
   QVERIFY(fuzzyComp(hop.m_stock.onOrder.quantity, 0.100, tolerance));
   QVERIFY(fuzzyComp(fuggles->totalInventory().quantity, 0.060, tolerance));
   QVERIFY(hop.canCompare());
   QVERIFY(fuzzyComp(hop.minimumToBuy()->quantity, 0.0, tolerance));

   //
   // Miscs (sorted by name, so Gypsum then Lactic Acid):
   //    - Gypsum: none in stock => buy all 5 g
   //    - Lactic Acid: recipe is by volume but stock is by mass => can't compare
   //
   QList<IngredientRequirement> const miscs = IngredientRequirement::calculate<Misc>(*recipe, 1.0, intendedUseDate);
   QCOMPARE(miscs.size(), 2);
   IngredientRequirement const & gypsumReq = miscs[0];
   IngredientRequirement const & lacticReq = miscs[1];
   QVERIFY(gypsumReq.m_ingredient == gypsum);
   QVERIFY(lacticReq.m_ingredient == lacticAcid);
   QVERIFY(fuzzyComp(gypsumReq.m_stock.total.quantity, 0.0, tolerance));
   QVERIFY(gypsumReq.canCompare());
   QVERIFY(fuzzyComp(gypsumReq.minimumToBuy()->quantity, 0.005, tolerance));
   QVERIFY(lacticReq.m_needed.unit == &Measurement::Units::liters);
   QVERIFY(fuzzyComp(lacticReq.m_stock.total.quantity, 0.0, tolerance));
   QCOMPARE(lacticReq.m_stockInOtherMeasures.size(), 1);
   QVERIFY(lacticReq.m_stockInOtherMeasures[0].unit == &Measurement::Units::kilograms);
   QVERIFY(fuzzyComp(lacticReq.m_stockInOtherMeasures[0].quantity, 0.100, tolerance));
   QVERIFY(!lacticReq.canCompare());
   QVERIFY(!lacticReq.minimumToBuy());

   //
   // Once we have enough lactic acid measured by volume, it no longer matters that we also have some measured by mass.
   // Also, the overall inventory figure should be for the measure of the oldest stock (mass) rather than a meaningless
   // sum of mass and volume.
   //
   makePurchase.template operator()<StockPurchaseMisc>(
      *lacticAcid, Measurement::Amount{0.25, Measurement::Units::liters}, intendedUseDate, std::nullopt
   );
   QList<IngredientRequirement> const miscsAfter = IngredientRequirement::calculate<Misc>(*recipe, 1.0, intendedUseDate);
   QCOMPARE(miscsAfter.size(), 2);
   QVERIFY(miscsAfter[1].canCompare());
   QVERIFY(fuzzyComp(miscsAfter[1].minimumToBuy()->quantity, 0.0, tolerance));
   Measurement::Amount const lacticInventory = lacticAcid->totalInventory();
   QVERIFY(lacticInventory.unit == &Measurement::Units::kilograms);
   QVERIFY(fuzzyComp(lacticInventory.quantity, 0.100, tolerance));
   Measurement::Amount const lacticInventoryByVolume =
      StockPurchaseMisc::getTotalInventory(*lacticAcid, Measurement::PhysicalQuantity::Volume);
   QVERIFY(lacticInventoryByVolume.unit == &Measurement::Units::liters);
   QVERIFY(fuzzyComp(lacticInventoryByVolume.quantity, 0.25, tolerance));

   //
   // Yeast: 1 packet needed, 2 in stock => buy nothing
   //
   QList<IngredientRequirement> const yeasts = IngredientRequirement::calculate<Yeast>(*recipe, 1.0, intendedUseDate);
   QCOMPARE(yeasts.size(), 1);
   QVERIFY(yeasts[0].m_needed.unit == &Measurement::Units::numberOf);
   QVERIFY(fuzzyComp(yeasts[0].m_needed.quantity     , 1.0, tolerance));
   QVERIFY(fuzzyComp(yeasts[0].m_stock.total.quantity, 2.0, tolerance));
   QVERIFY(fuzzyComp(yeasts[0].minimumToBuy()->quantity, 0.0, tolerance));

   //
   // Finally, check the table model for the Stock Check tab: rows grouped by type (fermentables, hops, miscs, yeasts),
   // and optionally hiding rows where we already have enough.  At this point, we need to buy some Maris Otter and some
   // Gypsum, but have enough of everything else.
   //
   StockCheckTableModel model;
   QCOMPARE(model.hasRecipe(), false);
   model.setRecipe(recipe);
   model.refresh();
   QCOMPARE(model.hasRecipe()     , true);
   QCOMPARE(model.rowCount()      , 5);
   QCOMPARE(model.numIngredients(), 5);
   QCOMPARE(model.numToBuy()      , 2);
   QCOMPARE(model.numCantCompare(), 0);
   auto cellText = [&model](int const row, StockCheckTableModel::Column const column) {
      return model.data(model.index(row, static_cast<int>(column))).toString();
   };
   QCOMPARE(cellText(0, StockCheckTableModel::Column::Ingredient), QString{"Stock Check Maris Otter"});
   QCOMPARE(cellText(1, StockCheckTableModel::Column::Ingredient), QString{"Stock Check Fuggles"    });
   QCOMPARE(cellText(2, StockCheckTableModel::Column::Ingredient), QString{"Stock Check Gypsum"     });
   QCOMPARE(cellText(3, StockCheckTableModel::Column::Ingredient), QString{"Stock Check Lactic Acid"});
   QCOMPARE(cellText(4, StockCheckTableModel::Column::Ingredient), QString{"Stock Check US-05"      });
   QCOMPARE(cellText(0, StockCheckTableModel::Column::Type), Fermentable::localisedName());
   QCOMPARE(cellText(4, StockCheckTableModel::Column::Type), Yeast::localisedName());
   // Expired malt and hops on order get a note.  (Exact text depends on the user's units, so we don't check it.)
   QVERIFY(!cellText(0, StockCheckTableModel::Column::Notes).isEmpty());
   QVERIFY(!cellText(1, StockCheckTableModel::Column::Notes).isEmpty());
   QVERIFY( cellText(4, StockCheckTableModel::Column::Notes).isEmpty());

   //
   // The user can choose units and decimal places for the amount columns, as for other tables.  Here we force US
   // Customary with no decimal places for the Needed column and check the other amount columns are unaffected.
   //
   QVERIFY( StockCheckTableModel::hasDisplaySettings(StockCheckTableModel::Column::Needed));
   QVERIFY(!StockCheckTableModel::hasDisplaySettings(StockCheckTableModel::Column::Notes ));
   {
      StockCheckTableModel::ColumnDisplaySettings const neededSettings{StockCheckTableModel::Column::Needed};
      neededSettings.setForcedSystemOfMeasurement(Measurement::SystemOfMeasurement::UsCustomary);
      neededSettings.setForcedDecimalPlaces(Measurement::NumDecimalPlaces{0});
      model.displaySettingsChanged(StockCheckTableModel::Column::Needed);
      Measurement::Amount const maltNeeded{4.5, Measurement::Units::kilograms};
      QCOMPARE(cellText(0, StockCheckTableModel::Column::Needed),
               Measurement::displayAmount(maltNeeded,
                                          std::nullopt,
                                          Measurement::SystemOfMeasurement::UsCustomary,
                                          std::nullopt,
                                          Measurement::NumDecimalPlaces{0}));
      QCOMPARE(cellText(0, StockCheckTableModel::Column::InStock),
               Measurement::displayAmount(Measurement::Amount{4.0, Measurement::Units::kilograms}));
      // Yeast is measured by count, which has only one unit system, so forcing US Customary must not cause a problem
      QVERIFY(!cellText(4, StockCheckTableModel::Column::Needed).isEmpty());
      // Put things back as they were so we don't affect other tests
      neededSettings.setForcedSystemOfMeasurement(std::nullopt);
      neededSettings.setForcedDecimalPlaces(std::nullopt);
      QCOMPARE(cellText(0, StockCheckTableModel::Column::Needed), Measurement::displayAmount(maltNeeded));
   }

   model.setOnlyShowItemsToBuy(true);
   model.refresh();
   QCOMPARE(model.rowCount()      , 2);
   QCOMPARE(model.numIngredients(), 5);
   QCOMPARE(cellText(0, StockCheckTableModel::Column::Ingredient), QString{"Stock Check Maris Otter"});
   QCOMPARE(cellText(1, StockCheckTableModel::Column::Ingredient), QString{"Stock Check Gypsum"     });

   // With half a batch, we have enough malt
   model.setBatchMultiplier(0.5);
   model.refresh();
   QCOMPARE(model.rowCount(), 1);
   QCOMPARE(cellText(0, StockCheckTableModel::Column::Ingredient), QString{"Stock Check Gypsum"});

   model.setRecipe(nullptr);
   model.refresh();
   QCOMPARE(model.rowCount(), 0);

   //
   // The model should not keep a recipe in existence, and should cope with it being deleted
   //
   {
      StockCheckTableModel otherModel;
      auto shortLivedRecipe = std::make_shared<Recipe>(QStringLiteral("Short-lived recipe"));
      otherModel.setRecipe(shortLivedRecipe);
      QCOMPARE(otherModel.hasRecipe(), true);
      shortLivedRecipe.reset();
      QCOMPARE(otherModel.hasRecipe(), false);
      otherModel.refresh();
      QCOMPARE(otherModel.rowCount(), 0);
   }

   //
   // The printout uses the same model, so we just check that it picks up the right rows and the summary
   //
   QString const html = StockFormatter::createStockCheckHtml(*recipe, 1.0, true);
   QVERIFY( html.contains("Stock Check Maris Otter"));
   QVERIFY( html.contains("Stock Check Gypsum"));
   QVERIFY(!html.contains("Stock Check Fuggles"));
   QVERIFY( html.contains("</table>"));
   QVERIFY( html.startsWith("<!DOCTYPE"));
   QString const htmlAll = StockFormatter::createStockCheckHtmlBody(*recipe, 1.0, false);
   QVERIFY( htmlAll.contains("Stock Check Fuggles"));
   QVERIFY(!htmlAll.contains("<html>"));

   //
   // The inventory printout should have one row per ingredient (not per purchase), with what is left
   //
   QString const inventoryHtml = StockFormatter::createStockHtml(StockFormatter::HtmlGenerationFlag::FERMENTABLES |
                                                                 StockFormatter::HtmlGenerationFlag::HOPS         |
                                                                 StockFormatter::HtmlGenerationFlag::MISCELLANEOUS|
                                                                 StockFormatter::HtmlGenerationFlag::YEAST);
   // Check we picked up the stylesheet (which is inlined from the resource file)
   QVERIFY(inventoryHtml.contains("#yeast"));
   QCOMPARE(inventoryHtml.count("Stock Check Maris Otter"), 1);
   QCOMPARE(inventoryHtml.count("Stock Check Fuggles"    ), 1);
   QCOMPARE(inventoryHtml.count("Stock Check Gypsum"     ), 0);
   // Lactic acid has stock by mass and by volume, so it gets two rows
   QCOMPARE(inventoryHtml.count("Stock Check Lactic Acid"), 2);
   QVERIFY(inventoryHtml.contains(Measurement::displayAmount(Measurement::Amount{4.0, Measurement::Units::kilograms})));

   return;
}


void RecipeCalcTests::testBrewReadyBeers() {
   //
   // As in testStockCheck, we use our own ingredients (with names no other test or the default data will have), so
   // that stock from other tests doesn't affect the results.
   //
   QDate const intendedUseDate{2026, 6, 1};
   QDate const longAgo{2025, 1, 1};
   QDate const expiredDate{2026, 1, 1};
   QDate const futureDate{2027, 1, 1};
   double const tolerance = 0.0000001;

   //
   // Ingredients.  Note the differently-numbered and differently-cased copies of some of them, as would typically result
   // from importing recipes from files.
   //
   auto cascade        = std::make_shared<Hop        >("BRB Cascade"    );
   auto cascade1       = std::make_shared<Hop        >("BRB Cascade (1)");
   auto cascade2       = std::make_shared<Hop        >("brb cascade (2)");
   auto saaz           = std::make_shared<Hop        >("BRB Saaz"       );
   auto pilsner        = std::make_shared<Fermentable>("BRB Pilsner"    );
   auto rye            = std::make_shared<Fermentable>("BRB Rye"        );
   auto gypsum         = std::make_shared<Misc       >("BRB Gypsum"     );
   auto gypsum1        = std::make_shared<Misc       >("BRB Gypsum (1)" );
   auto unobtainium    = std::make_shared<Misc       >("BRB Unobtainium");
   gypsum->setAssumeAlwaysOnHand(true);
   for (auto hop : {cascade, cascade1, cascade2, saaz}) {
      ObjectStoreWrapper::insert(hop);
   }
   for (auto fermentable : {pilsner, rye}) {
      ObjectStoreWrapper::insert(fermentable);
   }
   for (auto misc : {gypsum, gypsum1, unobtainium}) {
      ObjectStoreWrapper::insert(misc);
   }

   //
   // Stock
   //
   //    BRB Cascade:     100 g
   //    brb cascade (2):  20 g
   //    BRB Saaz:         20 g on hand + 100 g on order
   //    BRB Pilsner:       5 kg, of which 3 kg is past its best before date
   //    Everything else:   none
   //
   auto makePurchase = []<class StockPurchaseClass, class IngredientClass>(IngredientClass & ingredient,
                                                                           Measurement::Amount const & amount,
                                                                           std::optional<QDate> const dateBestBefore) {
      auto purchase = std::make_shared<StockPurchaseClass>();
      purchase->setIngredient(ingredient);
      purchase->setAmount(amount);
      purchase->setDateReceived(QDate{2025, 1, 1});
      purchase->setDateBestBefore(dateBestBefore);
      ObjectStoreWrapper::insert(purchase);
      return purchase;
   };
   makePurchase.template operator()<StockPurchaseHop        >(*cascade , Measurement::Amount{0.100, Measurement::Units::kilograms}, futureDate );
   makePurchase.template operator()<StockPurchaseHop        >(*cascade2, Measurement::Amount{0.020, Measurement::Units::kilograms}, futureDate );
   makePurchase.template operator()<StockPurchaseHop        >(*saaz    , Measurement::Amount{0.020, Measurement::Units::kilograms}, futureDate );
   makePurchase.template operator()<StockPurchaseFermentable>(*pilsner , Measurement::Amount{3.0  , Measurement::Units::kilograms}, expiredDate);
   makePurchase.template operator()<StockPurchaseFermentable>(*pilsner , Measurement::Amount{2.0  , Measurement::Units::kilograms}, futureDate );
   {
      // On order -- ie ordered but nothing received yet (see StockPurchaseBase::isOnOrder)
      auto saazOrder = std::make_shared<StockPurchaseHop>();
      saazOrder->setIngredient(*saaz);
      saazOrder->setAmount(Measurement::Amount{0.0, Measurement::Units::kilograms});
      saazOrder->setAmountOrdered(Measurement::Amount{0.100, Measurement::Units::kilograms});
      saazOrder->setDateOrdered(longAgo);
      ObjectStoreWrapper::insert(saazOrder);
      QVERIFY(saazOrder->isOnOrder());
   }

   //
   // The overview should give exactly the same results as looking up each ingredient individually
   //
   StockOverview const stockOverview{intendedUseDate};
   {
      auto const individually = StockPurchaseFermentable::getStockByMeasure(*pilsner, intendedUseDate);
      auto const fromOverview = stockOverview.stockTotal<Fermentable>(pilsner).byMeasure();
      QCOMPARE(fromOverview.keys(), individually.keys());
      StockSummary const & lhs = fromOverview.value(Measurement::PhysicalQuantity::Mass);
      StockSummary const & rhs = individually.value(Measurement::PhysicalQuantity::Mass);
      QVERIFY(fuzzyComp(lhs.total  .quantity, rhs.total  .quantity, tolerance));
      QVERIFY(fuzzyComp(lhs.expired.quantity, rhs.expired.quantity, tolerance));
      QVERIFY(fuzzyComp(lhs.total  .quantity, 5.0                 , tolerance));
      QVERIFY(fuzzyComp(lhs.expired.quantity, 3.0                 , tolerance));
      auto const saazFromOverview = stockOverview.stockTotal<Hop>(saaz).byMeasure();
      QVERIFY(fuzzyComp(saazFromOverview.value(Measurement::PhysicalQuantity::Mass).total  .quantity, 0.020, tolerance));
      QVERIFY(fuzzyComp(saazFromOverview.value(Measurement::PhysicalQuantity::Mass).onOrder.quantity, 0.100, tolerance));
   }

   // Name matching ignores case and differentiator numbers, and always puts the ingredient itself first
   {
      auto const exact  = stockOverview.matchingIngredients<Hop>(cascade1, StockMatching::ExactIngredient);
      auto const byName = stockOverview.matchingIngredients<Hop>(cascade1, StockMatching::ByName         );
      QCOMPARE(exact.size(), 1);
      QCOMPARE(byName.size(), 3);
      QVERIFY(byName.first() == cascade1);
      QVERIFY(byName.contains(cascade));
      QVERIFY(byName.contains(cascade2));
      QVERIFY(!byName.contains(saaz));
   }

   auto addToRecipe = []<class RecipeAdditionClass, class IngredientClass>(Recipe & rec,
                                                                           IngredientClass & ingredient,
                                                                           double const quantity) {
      auto addition = std::make_shared<RecipeAdditionClass>(rec, ingredient);
      addition->setQuantity(quantity);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      rec.addAddition(addition);
      return;
   };
   auto makeRecipe = [](QString const & name) {
      auto recipe = std::make_shared<Recipe>(name);
      ObjectStoreWrapper::insert(recipe);
      return recipe;
   };

   //
   // Recipe A uses 50 g of "BRB Cascade (1)", which has no stock of its own, but "BRB Cascade" does.  It also uses
   // "BRB Gypsum (1)", which has no stock, but "BRB Gypsum" is set to "assume always on hand".
   //
   auto recipeA = makeRecipe("BRB Recipe A");
   addToRecipe.template operator()<RecipeAdditionHop >(*recipeA, *cascade1, 0.050);
   addToRecipe.template operator()<RecipeAdditionMisc>(*recipeA, *gypsum1 , 0.005);
   {
      RecipeStockStatus const exact  = RecipeStockStatus::check(recipeA, stockOverview, StockMatching::ExactIngredient);
      RecipeStockStatus const byName = RecipeStockStatus::check(recipeA, stockOverview, StockMatching::ByName         );
      QVERIFY(exact.m_status == RecipeStockStatus::Status::CannotBrew);
      QCOMPARE(exact.m_missing.size(), 2);
      QVERIFY(byName.m_status == RecipeStockStatus::Status::CanBrew);
      QCOMPARE(byName.m_missing.size(), 0);

      QList<IngredientRequirement> const hops =
         IngredientRequirement::calculate<Hop>(QList<RecipeMultiple>{{recipeA.get(), 1.0}}, stockOverview, StockMatching::ByName);
      QCOMPARE(hops.size(), 1);
      // 100 g of "BRB Cascade" plus 20 g of "brb cascade (2)"
      QVERIFY(fuzzyComp(hops[0].m_stock.total.quantity, 0.120, tolerance));
      QCOMPARE(hops[0].m_otherIngredientsWithStock.size(), 2);
      QVERIFY(hops[0].m_otherIngredientsWithStock.contains(cascade));
      QVERIFY(hops[0].m_otherIngredientsWithStock.contains(cascade2));
      QCOMPARE(hops[0].m_matchingIngredients.size(), 3);

      QList<IngredientRequirement> const miscs =
         IngredientRequirement::calculate<Misc>(QList<RecipeMultiple>{{recipeA.get(), 1.0}}, stockOverview, StockMatching::ByName);
      QCOMPARE(miscs.size(), 1);
      QVERIFY(miscs[0].isAssumedAlwaysOnHand());
      QVERIFY(miscs[0].canCompare());
      QVERIFY(fuzzyComp(miscs[0].minimumToBuy()->quantity, 0.0, tolerance));
      QList<IngredientRequirement> const miscsExact =
         IngredientRequirement::calculate<Misc>(QList<RecipeMultiple>{{recipeA.get(), 1.0}}, stockOverview, StockMatching::ExactIngredient);
      QVERIFY(!miscsExact[0].isAssumedAlwaysOnHand());
   }

   //
   // Recipe B uses 80 g of "BRB Cascade" and 50 g of "BRB Cascade (1)".  With name matching, these must be added
   // together (130 g needed against 120 g in stock), not each compared with the same 120 g.  It also uses 4 kg of
   // "BRB Pilsner", which we have, but only by using some that is past its best before date.
   //
   auto recipeB = makeRecipe("BRB Recipe B");
   addToRecipe.template operator()<RecipeAdditionHop        >(*recipeB, *cascade , 0.080);
   addToRecipe.template operator()<RecipeAdditionHop        >(*recipeB, *cascade1, 0.050);
   addToRecipe.template operator()<RecipeAdditionFermentable>(*recipeB, *pilsner , 4.0  );
   {
      QList<IngredientRequirement> const hops =
         IngredientRequirement::calculate<Hop>(QList<RecipeMultiple>{{recipeB.get(), 1.0}}, stockOverview, StockMatching::ByName);
      QCOMPARE(hops.size(), 1);
      QVERIFY(fuzzyComp(hops[0].m_needed.quantity, 0.130, tolerance));
      QVERIFY(fuzzyComp(hops[0].minimumToBuy()->quantity, 0.010, tolerance));
      QList<IngredientRequirement> const hopsExact =
         IngredientRequirement::calculate<Hop>(QList<RecipeMultiple>{{recipeB.get(), 1.0}}, stockOverview, StockMatching::ExactIngredient);
      QCOMPARE(hopsExact.size(), 2);
      // Where the recipe uses both "BRB Cascade" and "BRB Cascade (1)", we show the plain name
      QVERIFY(hops[0].m_ingredient == cascade);
      QCOMPARE(hops[0].otherIngredientsWithStockNames(), QStringList{"brb cascade (2)"});

      RecipeStockStatus const byName = RecipeStockStatus::check(recipeB, stockOverview, StockMatching::ByName);
      QVERIFY(byName.m_status == RecipeStockStatus::Status::CannotBrew);
      QCOMPARE(byName.m_missing.size(), 1);
      QCOMPARE(byName.m_usingExpiredStock.size(), 1);
      QVERIFY(byName.m_usingExpiredStock[0].m_ingredient == pilsner);
   }

   //
   // Recipe C uses 50 g of "BRB Saaz": only 20 g on hand, but another 100 g on order.  And 2 kg of "BRB Pilsner",
   // which doesn't need any of the expired stock.
   //
   auto recipeC = makeRecipe("BRB Recipe C");
   addToRecipe.template operator()<RecipeAdditionHop        >(*recipeC, *saaz   , 0.050);
   addToRecipe.template operator()<RecipeAdditionFermentable>(*recipeC, *pilsner, 2.0  );
   {
      RecipeStockStatus const status = RecipeStockStatus::check(recipeC, stockOverview, StockMatching::ByName);
      QVERIFY(status.m_status == RecipeStockStatus::Status::CanBrewOnceOrdersArrive);
      QCOMPARE(status.m_awaitingOrders.size(), 1);
      QCOMPARE(status.m_usingExpiredStock.size(), 0);
   }

   //
   // Recipe D needs two things we don't have at all: "BRB Rye" and "BRB Unobtainium"
   //
   auto recipeD = makeRecipe("BRB Recipe D");
   addToRecipe.template operator()<RecipeAdditionFermentable>(*recipeD, *rye        , 1.0  );
   addToRecipe.template operator()<RecipeAdditionMisc       >(*recipeD, *unobtainium, 0.001);

   //
   // Recipe E would be brewable, but is deleted.  Recipe F would be brewable, but is a prior version (ancestor) of
   // recipe G.  Recipe G is locked, but that doesn't stop us brewing it.
   //
   auto recipeE = makeRecipe("BRB Recipe E");
   addToRecipe.template operator()<RecipeAdditionHop>(*recipeE, *cascade, 0.010);
   recipeE->setDeleted(true);
   auto recipeF = makeRecipe("BRB Recipe F");
   addToRecipe.template operator()<RecipeAdditionHop>(*recipeF, *cascade, 0.010);
   auto recipeG = makeRecipe("BRB Recipe G");
   addToRecipe.template operator()<RecipeAdditionHop>(*recipeG, *cascade, 0.010);
   recipeG->setAncestorId(recipeF->key());
   recipeG->setLocked(true);

   //
   // Now check all recipes.  The test database will have other recipes too, so we just look at ours.
   //
   // This has no ingredients, so it shouldn't be in the list at all
   auto recipeWithNoIngredients = makeRecipe("BRB Recipe with no ingredients");

   QList<RecipeStockStatus> const all = RecipeStockStatus::checkAllRecipes(StockMatching::ByName, intendedUseDate);
   auto positionOf = [&all](Recipe const * recipe) -> qsizetype {
      for (qsizetype ii = 0; ii < all.size(); ++ii) {
         if (all[ii].m_recipe.get() == recipe) {
            return ii;
         }
      }
      return -1;
   };
   QCOMPARE(positionOf(recipeWithNoIngredients.get()), -1);
   qsizetype const positionA = positionOf(recipeA.get());
   qsizetype const positionB = positionOf(recipeB.get());
   qsizetype const positionC = positionOf(recipeC.get());
   qsizetype const positionD = positionOf(recipeD.get());
   qsizetype const positionG = positionOf(recipeG.get());
   QVERIFY(positionA >= 0);
   QVERIFY(positionB >= 0);
   QVERIFY(positionC >= 0);
   QVERIFY(positionD >= 0);
   QVERIFY(positionG >= 0);
   QCOMPARE(positionOf(recipeE.get()), -1);
   QCOMPARE(positionOf(recipeF.get()), -1);
   // Can brew (A, G), then can brew once orders arrive (C), then can't brew, fewest missing first (B then D)
   QVERIFY(positionA < positionC);
   QVERIFY(positionG < positionC);
   QVERIFY(positionC < positionB);
   QVERIFY(positionB < positionD);
   QVERIFY(all[positionG].m_status == RecipeStockStatus::Status::CanBrew);
   QCOMPARE(all[positionD].m_missing.size(), 2);

   return;
}

void RecipeCalcTests::testMashWaterVolumes() {
   double const grain_kg          =  5.0;
   double const preBoil_l         = 30.0;
   double const absorption_LKg    =  0.8;
   double const thickness_LKg     =  2.7;
   double const foundation_l      =  3.5;
   double const mashTunLoss_l     =  1.0;
   double const lauterTunLoss_l   =  2.0;

   auto twoRow = this->pimpl->m_twoRow;
   if (twoRow->key() <= 0) {
      ObjectStoreWrapper::insert(twoRow);
   }

   auto makeEquipment = [&](QString const & name,
                            double const foundationVolume_l,
                            double const lauterTunVolume_l) {
      auto equipment = std::make_shared<Equipment>(name);
      equipment->setKettleBoilSize_l(preBoil_l);
      equipment->setFvBatchSize_l(23.0);
      equipment->setMashTunVolume_l(40.0);
      equipment->setGrainAbsorption_LKg(absorption_LKg);
      equipment->setFoundationVolume_l(foundationVolume_l);
      equipment->setMashTunLoss_l(mashTunLoss_l);
      equipment->setLauterTunVolume_l(lauterTunVolume_l);
      equipment->setLauterTunDeadspaceLoss_l(lauterTunLoss_l);
      equipment->setKettleTrubChillerLoss_l(0.0);
      equipment->setKettleEvaporationPerHour_l(3.0);
      ObjectStoreWrapper::insert(equipment);
      return equipment;
   };

   auto makeRecipe = [&](QString const & name, std::shared_ptr<Equipment> equipment) {
      auto recipe = std::make_shared<Recipe>(name);
      ObjectStoreWrapper::insert(recipe);
      recipe->setBatchSize_l(23.0);
      recipe->setEquipment(equipment);
      auto boil = recipe->nonOptBoil();
      boil->setPreBoilSize_l(preBoil_l);
      boil->setBoilTime_mins(60.0);
      auto grain = std::make_shared<RecipeAdditionFermentable>(name + " grain");
      grain->setFermentable(twoRow.get());
      grain->setStage(RecipeAddition::Stage::Mash);
      grain->setQuantity(grain_kg);
      grain->setMeasure(Measurement::PhysicalQuantity::Mass);
      recipe->addAddition(grain);
      return recipe;
   };

   //
   // Single-step infusion with a batch sparge, with the strike and sparge water set the same way MashAutoAdjuster does it
   //
   auto addMash = [&](Recipe & recipe) {
      auto mash = std::make_shared<Mash>(recipe.name() + " mash");
      ObjectStoreWrapper::insert(mash);
      auto strike = std::make_shared<MashStep>("Strike");
      strike->setType(MashStep::Type::Infusion);
      strike->setStartTemp_c(66.0);
      strike->setStepTime_mins(60.0);
      strike->setAmount_l(recipe.targetStrikeWater_l(thickness_LKg));
      mash->add(strike);
      auto sparge = std::make_shared<MashStep>("Sparge");
      sparge->setType(MashStep::Type::BatchSparge);
      sparge->setStartTemp_c(76.0);
      sparge->setStepTime_mins(15.0);
      sparge->setAmount_l(recipe.targetTotalMashVol_l() - strike->amount_l());
      mash->add(sparge);
      recipe.setMash(mash);
      return mash;
   };

   //
   // Three set-ups: an all-in-one with no foundation volume, the same with a foundation volume (eg the space below the
   // malt pipe), and a three-vessel set-up with a separate lauter tun.
   //
   auto const allInOneNoFoundation = makeEquipment("All-in-one, no foundation" , 0.0         ,  0.0);
   auto const allInOne             = makeEquipment("All-in-one with foundation", foundation_l,  0.0);
   auto const threeVessel          = makeEquipment("Separate lauter tun"       , 0.0         , 40.0);

   QVERIFY(fuzzyComp(allInOneNoFoundation->strikeWaterAllowance_l(), mashTunLoss_l               , 0.0001));
   QVERIFY(fuzzyComp(allInOne            ->strikeWaterAllowance_l(), mashTunLoss_l + foundation_l, 0.0001));
   QVERIFY2(fuzzyComp(threeVessel        ->strikeWaterAllowance_l(), mashTunLoss_l               , 0.0001),
            "Lauter tun losses are not in the mash tun, so do not belong in the strike water");
   QVERIFY2(fuzzyComp(allInOne->getLauteringDeadspaceLoss_l(), mashTunLoss_l, 0.0001),
            "Foundation volume is recovered, so is not a lautering loss");
   QVERIFY2(fuzzyComp(allInOneNoFoundation->getLauteringDeadspaceLoss_l(), mashTunLoss_l, 0.0001),
            "Lauter tun loss should be ignored when there is no lauter tun");
   QVERIFY(fuzzyComp(threeVessel->getLauteringDeadspaceLoss_l(), mashTunLoss_l + lauterTunLoss_l, 0.0001));

   auto const recipeNoFoundation = makeRecipe("Mash water - no foundation", allInOneNoFoundation);
   auto const recipeFoundation   = makeRecipe("Mash water - foundation"   , allInOne            );
   auto const recipeThreeVessel  = makeRecipe("Mash water - three vessel" , threeVessel         );
   QVERIFY(fuzzyComp(recipeFoundation->grainsInMash_kg(), grain_kg, 0.0001));

   //
   // Total water is what reaches the boil, plus what the grain absorbs, plus what is lost in the vessel(s).  Foundation
   // volume does not change it, because it is recovered.
   //
   double const expectedTotalAllInOne_l = preBoil_l + absorption_LKg * grain_kg + mashTunLoss_l;
   double const expectedTotalThreeVessel_l = expectedTotalAllInOne_l + lauterTunLoss_l;
   qDebug() <<
      Q_FUNC_INFO << "Target total mash water: no foundation" << recipeNoFoundation->targetTotalMashVol_l() <<
      ", foundation" << recipeFoundation->targetTotalMashVol_l() << ", three vessel" <<
      recipeThreeVessel->targetTotalMashVol_l();
   QVERIFY2(fuzzyComp(recipeNoFoundation->targetTotalMashVol_l(), expectedTotalAllInOne_l   , 0.0001),
            "Mash tun loss not allowed for (exactly once) in total water");
   QVERIFY2(fuzzyComp(recipeFoundation  ->targetTotalMashVol_l(), expectedTotalAllInOne_l   , 0.0001),
            "Foundation volume should not change the total water needed");
   QVERIFY2(fuzzyComp(recipeThreeVessel ->targetTotalMashVol_l(), expectedTotalThreeVessel_l, 0.0001),
            "Lauter tun loss not allowed for (exactly once) in total water");
   QVERIFY2(fuzzyComp(recipeFoundation->targetCollectedWortVol_l(), preBoil_l, 0.0001),
            "Wort collected from the mash should be the pre-boil volume (no top-up or post-mash additions here)");

   //
   // Strike water: the grain bed's water plus the foundation volume plus the mash tun loss
   //
   QVERIFY(fuzzyComp(recipeNoFoundation->targetStrikeWater_l(thickness_LKg),
                     thickness_LKg * grain_kg + mashTunLoss_l, 0.0001));
   QVERIFY2(fuzzyComp(recipeFoundation->targetStrikeWater_l(thickness_LKg) -
                      recipeNoFoundation->targetStrikeWater_l(thickness_LKg), foundation_l, 0.0001),
            "Foundation volume should be added to the strike water");
   QVERIFY(fuzzyComp(recipeThreeVessel->targetStrikeWater_l(thickness_LKg),
                     thickness_LKg * grain_kg + mashTunLoss_l, 0.0001));
   // And going back the other way should give us the same thickness (otherwise recalculating the mash would change the
   // strike water each time)
   auto const thickness = recipeFoundation->mashThicknessForStrikeWater_LKg(
      recipeFoundation->targetStrikeWater_l(thickness_LKg)
   );
   QVERIFY(thickness && fuzzyComp(*thickness, thickness_LKg, 0.0001));

   //
   // Now put the water in the mashes, and check that, in all three cases, we hit the pre-boil volume.  This checks that
   // the foundation volume is not counted as lost (it is in the mash water, but not subtracted from the wort) and that
   // the mash/lauter losses are.
   //
   addMash(*recipeNoFoundation);
   addMash(*recipeFoundation  );
   addMash(*recipeThreeVessel );
   for (auto const & recipe : {recipeNoFoundation, recipeFoundation, recipeThreeVessel}) {
      qDebug() <<
         Q_FUNC_INFO << recipe->name() << ": total mash water" << recipe->mash()->totalMashWater_l() <<
         ", wort from mash" << recipe->wortFromMash_l() << ", boil volume" << recipe->calculatedPreBoilVolume_l();
      QVERIFY2(fuzzyComp(recipe->mash()->totalMashWater_l(), recipe->targetTotalMashVol_l(), 0.0001),
               qPrintable(recipe->name()));
      QVERIFY2(fuzzyComp(recipe->wortFromMash_l(),
                         recipe->targetTotalMashVol_l() - absorption_LKg * grain_kg,
                         0.0001),
               qPrintable(recipe->name() + ": wort from mash should be total water less grain absorption"));
      QVERIFY2(fuzzyComp(recipe->calculatedPreBoilVolume_l(), preBoil_l, 0.0001),
               qPrintable(recipe->name() + ": did not hit pre-boil volume"));
   }

   //
   // With a foundation volume, the strike water is more, and the sparge water is correspondingly less
   //
   auto const strikeNoFoundation = recipeNoFoundation->mash()->mashSteps().first()->amount_l();
   auto const strikeFoundation   = recipeFoundation  ->mash()->mashSteps().first()->amount_l();
   auto const spargeNoFoundation = recipeNoFoundation->mash()->mashSteps().last ()->amount_l();
   auto const spargeFoundation   = recipeFoundation  ->mash()->mashSteps().last ()->amount_l();
   QVERIFY(fuzzyComp(strikeFoundation - strikeNoFoundation, foundation_l, 0.0001));
   QVERIFY(fuzzyComp(spargeNoFoundation - spargeFoundation, foundation_l, 0.0001));
   return;
}

void RecipeCalcTests::testBrewLogVolumes() {
   double const grain_kg       =  5.0;
   double const batchSize_l    = 23.0;
   double const kettleLoss_l   =  1.0;
   double const evaporation_l  =  3.0; // Per hour
   double const absorption_LKg =  0.8;
   double const mashTunLoss_l  =  1.0;
   double const preBoil_l      = batchSize_l + kettleLoss_l + evaporation_l; // 60 minute boil
   double const shortBy_l      =  4.0;

   auto twoRow = this->pimpl->m_twoRow;
   if (twoRow->key() <= 0) {
      ObjectStoreWrapper::insert(twoRow);
   }

   auto equipment = std::make_shared<Equipment>("Brew log volumes");
   equipment->setFvBatchSize_l(batchSize_l);
   equipment->setKettleBoilSize_l(preBoil_l);
   equipment->setMashTunVolume_l(40.0);
   equipment->setGrainAbsorption_LKg(absorption_LKg);
   equipment->setFoundationVolume_l(0.0);
   equipment->setMashTunLoss_l(mashTunLoss_l);
   equipment->setLauterTunVolume_l(0.0);
   equipment->setKettleTrubChillerLoss_l(kettleLoss_l);
   equipment->setKettleEvaporationPerHour_l(evaporation_l);
   ObjectStoreWrapper::insert(equipment);

   auto recipe = std::make_shared<Recipe>("Brew log volumes");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(batchSize_l);
   // A newly-constructed Recipe has 0% efficiency, which would mean no sugar from the grain, and so no meaningful
   // gravities to check below
   recipe->setBrewhouseEfficiency_pct(70.0);
   recipe->setEquipment(equipment);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(preBoil_l);
   boil->setBoilTime_mins(60.0);
   auto grain = std::make_shared<RecipeAdditionFermentable>("Brew log volumes grain");
   grain->setFermentable(twoRow.get());
   grain->setStage(RecipeAddition::Stage::Mash);
   grain->setQuantity(grain_kg);
   grain->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(grain);

   // No mash yet, so nothing to say about mash water
   QVERIFY(!recipe->mashWaterShortfall_l());

   //
   // Put less water in the mash than is needed, as would happen, eg, if the recipe had been scaled up without
   // recalculating the mash
   //
   double const neededWater_l = preBoil_l + absorption_LKg * grain_kg + mashTunLoss_l;
   QVERIFY(fuzzyComp(recipe->targetTotalMashVol_l(), neededWater_l, 0.0001));
   auto mash = std::make_shared<Mash>("Brew log volumes mash");
   ObjectStoreWrapper::insert(mash);
   auto strike = std::make_shared<MashStep>("Strike");
   strike->setType(MashStep::Type::Infusion);
   strike->setStartTemp_c(66.0);
   strike->setStepTime_mins(60.0);
   strike->setAmount_l(neededWater_l - shortBy_l);
   mash->add(strike);
   recipe->setMash(mash);

   std::optional<double> const shortfall_l = recipe->mashWaterShortfall_l();
   QVERIFY(shortfall_l);
   QVERIFY2(fuzzyComp(*shortfall_l, shortBy_l, 0.0001), "Mash water shortfall not reported correctly");
   qDebug() << Q_FUNC_INFO << "Calculated boil volume:" << recipe->calculatedPreBoilVolume_l() << ", final volume:" <<
      recipe->finalVolume_l();
   QVERIFY2(recipe->finalVolume_l() < batchSize_l - 1.0, "Test set-up should give less wort than the batch size");

   //
   // The brew log should nonetheless be based on the volumes the recipe is designed around, so that the volumes are
   // consistent with each other and with the gravities
   //
   auto brewLog = std::make_shared<BrewLog>(*recipe);
   brewLog->populateNote(recipe.get());
   qDebug() <<
      Q_FUNC_INFO << "Brew log: pre-boil" << brewLog->expectedPreBoilVolume_l() << ", boil-off" <<
      brewLog->expectedBoilOff_l() << ", post-boil" << brewLog->measuredPostBoilVolume_l() << ", into FV" <<
      brewLog->expectedVolumeIntoFv_l();
   QVERIFY(fuzzyComp(brewLog->expectedPreBoilVolume_l(), preBoil_l                , 0.0001));
   QVERIFY(fuzzyComp(brewLog->measuredPreBoilVolume_l(), preBoil_l                , 0.0001));
   QVERIFY(fuzzyComp(brewLog->expectedBoilOff_l      (), evaporation_l            , 0.0001));
   QVERIFY(fuzzyComp(brewLog->measuredPostBoilVolume_l(), preBoil_l - evaporation_l, 0.0001));
   QVERIFY(fuzzyComp(brewLog->expectedVolumeIntoFv_l (), batchSize_l              , 0.0001));
   QVERIFY(fuzzyComp(brewLog->measuredVolumeIntoFv_l (), batchSize_l              , 0.0001));
   QVERIFY(fuzzyComp(brewLog->measuredFinalVolume_l  (), batchSize_l              , 0.0001));
   // With the measured values the same as the expected ones, we should get the efficiency and the OG that the recipe
   // expects.  (Make sure there is some sugar in the wort, otherwise the efficiency is 0 / 0.)
   QVERIFY2(brewLog->expectedPreBoilGravity_sg() > 1.010, "Test set-up should give a real pre-boil gravity");
   // The recipe's efficiency is for what gets into the fermenter.  There is more sugar than that in the kettle, as some of it
   // is lost with the wort that gets left behind.
   QVERIFY(fuzzyComp(brewLog->calculateBrewhouseEfficiency_pct(), 70.0        , 0.01 ));
   QVERIFY(fuzzyComp(brewLog->calculateGrainToKettleEfficiency_pct(), 70.0 * (batchSize_l + kettleLoss_l) / batchSize_l, 0.01));
   QVERIFY(fuzzyComp(brewLog->calculateOg()              , recipe->og(), 0.0001));

   //
   // With the right amount of water in the mash, there is no shortfall
   //
   strike->setAmount_l(neededWater_l);
   QVERIFY(recipe->mashWaterShortfall_l() && fuzzyComp(*recipe->mashWaterShortfall_l(), 0.0, 0.0001));
   return;
}

void RecipeCalcTests::testBrewLogTopUpWater() {
   // We want to change the recipe without that creating a new version of it
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   double constexpr tolerance_sg = 0.0002;
   double constexpr batchSize_l  = 20.0;
   double constexpr boilOff_l    =  3.0; // Per hour, and we have a one-hour boil
   double constexpr kettleLoss_l =  1.0;
   double constexpr extract_kg   =  2.6; // As sucrose
   double constexpr preBoil_l    = 14.0;
   double constexpr topUpPreFermentation_l = 10.0;

   auto equipment = std::make_shared<Equipment>("Brew log top-up test equipment");
   equipment->setFvBatchSize_l(batchSize_l);
   equipment->setKettleEvaporationPerHour_l(boilOff_l);
   equipment->setKettleTrubChillerLoss_l(kettleLoss_l);
   ObjectStoreWrapper::insert(equipment);

   auto extract = std::make_shared<Fermentable>("Brew log top-up test extract");
   extract->setType(Fermentable::Type::Dry_Extract);
   extract->setFineGrindYield_pct(100.0);
   extract->setMoisture_pct(0.0);
   ObjectStoreWrapper::insert(extract);

   //
   // Partial boil: 14 L -> 11 L, 1 L of which gets left in the kettle, and then 10 L water is added
   //
   auto recipe = std::make_shared<Recipe>("Brew log top-up test recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(batchSize_l);
   recipe->setBrewhouseEfficiency_pct(70.0);
   recipe->setEquipment(equipment);
   auto boil = recipe->nonOptBoil();
   boil->setBoilTime_mins(60.0);
   boil->setPreBoilSize_l(preBoil_l);
   auto addition = std::make_shared<RecipeAdditionFermentable>("Brew log top-up test extract");
   addition->setFermentable(extract.get());
   addition->setStage(RecipeAddition::Stage::Mash);
   addition->setQuantity(extract_kg);
   addition->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(addition);
   recipe->setTopUpPreFermentation_l(topUpPreFermentation_l);
   QVERIFY2(recipe->endOfBoilGravity_sg() > recipe->og() + 0.030, "Test set-up should give much stronger wort in the kettle");

   auto brewLog = std::make_shared<BrewLog>(*recipe);
   brewLog->populateNote(recipe.get());
   ObjectStoreWrapper::insert(brewLog);

   //
   // Expected and measured values start off the same.  There is no mash, so all the water in the kettle is top-up water,
   // even though we didn't set an amount for it on the recipe.
   //
   QVERIFY(!recipe->topUpPreBoil_l());
   QVERIFY(recipe->effectiveTopUpPreBoil_l() > 0.0);
   QVERIFY(fuzzyComp(brewLog->expectedTopUpPreBoil_l().value_or(-1.0), recipe->effectiveTopUpPreBoil_l(), 0.0001));
   QVERIFY(fuzzyComp(brewLog->measuredTopUpPreBoil_l().value_or(-1.0), recipe->effectiveTopUpPreBoil_l(), 0.0001));
   QVERIFY(fuzzyComp(brewLog->expectedTopUpPreFermentation_l().value_or(-1.0), topUpPreFermentation_l , 0.0001));
   QVERIFY(fuzzyComp(brewLog->measuredTopUpPreFermentation_l().value_or(-1.0), topUpPreFermentation_l , 0.0001));

   // If everything goes to plan, we should get the OG the recipe expects
   QVERIFY(fuzzyComp(brewLog->calculateOg(), recipe->og(), tolerance_sg));

   //
   // More or less top-up water than planned changes the forecast.  There are always 10 L of end-of-boil wort in the
   // fermenter before we add the water.
   //
   double const endOfBoil_sg = recipe->endOfBoilGravity_sg();
   auto dilutedSg = [&](double const water_l) {
      return Algorithms::WortComposition::fromSgAndVolume(endOfBoil_sg, 10.0).withWaterAdded(water_l).sg();
   };
   brewLog->setMeasuredTopUpPreFermentation_l(12.0);
   QVERIFY(fuzzyComp(brewLog->forecastOriginalGravity_sg(), dilutedSg(12.0), tolerance_sg));
   QVERIFY(brewLog->forecastOriginalGravity_sg() < recipe->og() - 0.003);
   brewLog->setMeasuredTopUpPreFermentation_l(0.0);
   QVERIFY(fuzzyComp(brewLog->forecastOriginalGravity_sg(), endOfBoil_sg, tolerance_sg));
   // If the amount is not recorded, we assume it is as planned
   brewLog->setMeasuredTopUpPreFermentation_l(std::nullopt);
   QVERIFY(fuzzyComp(brewLog->forecastOriginalGravity_sg(), recipe->og(), tolerance_sg));

   // If we haven't measured the pre-boil gravity, the best forecast is what the recipe expects
   double const measuredPreBoil_sg = brewLog->measuredPreBoilGravity_sg();
   brewLog->setMeasuredPreBoilGravity_sg(0.0);
   QVERIFY(fuzzyComp(brewLog->forecastOriginalGravity_sg(), recipe->og(), 0.000001));
   brewLog->setMeasuredPreBoilGravity_sg(measuredPreBoil_sg);

   //
   // 1/11 of what's in the kettle is not going to make it to the fermenter, so we need a higher efficiency there to get
   // 70% into the fermenter
   //
   QVERIFY(fuzzyComp(brewLog->expectedGrainToKettleEfficiency_pct(), 70.0 * 11.0 / 10.0, 0.001));

   //
   // This is what happens on start-up after upgrading a database from an earlier version.  Only missing values should be
   // calculated.
   //
   auto otherBrewLog = std::make_shared<BrewLog>(*brewLog);
   ObjectStoreWrapper::insert(otherBrewLog);
   brewLog->setForecastOriginalGravity_sg(0.0);
   otherBrewLog->setForecastOriginalGravity_sg(1.234);
   BrewLog::calculateMissingForecastOgs();
   QVERIFY(fuzzyComp(brewLog->forecastOriginalGravity_sg(), recipe->og(), tolerance_sg));
   QCOMPARE(otherBrewLog->forecastOriginalGravity_sg(), 1.234);

   //
   // Without top-up water in the recipe, nothing is expected, but the brewer can still add some (eg because the gravity is
   // too high)
   //
   recipe->setTopUpPreFermentation_l(std::nullopt);
   boil->setPreBoilSize_l(batchSize_l + kettleLoss_l + boilOff_l);
   auto noTopUp = std::make_shared<BrewLog>(*recipe);
   noTopUp->populateNote(recipe.get());
   ObjectStoreWrapper::insert(noTopUp);
   QVERIFY(!noTopUp->expectedTopUpPreFermentation_l());
   QVERIFY(!noTopUp->measuredTopUpPreFermentation_l());
   QVERIFY(fuzzyComp(noTopUp->calculateOg(), recipe->og(), tolerance_sg));
   noTopUp->setMeasuredTopUpPreFermentation_l(2.0);
   QVERIFY(fuzzyComp(noTopUp->forecastOriginalGravity_sg(),
                     Algorithms::WortComposition::fromSgAndVolume(recipe->og(), batchSize_l).withWaterAdded(2.0).sg(),
                     tolerance_sg));
   return;
}

void RecipeCalcTests::testGrainToKettleEfficiency() {
   // We want to change the recipe without that creating a new version of it
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   double constexpr preBoil_l = 25.0;
   double constexpr tolerance = 0.01;

   auto grain = std::make_shared<Fermentable>("Grain to kettle efficiency test grain");
   grain->setType(Fermentable::Type::Grain);
   grain->setFineGrindYield_pct(80.0);
   ObjectStoreWrapper::insert(grain);
   auto extract = std::make_shared<Fermentable>("Grain to kettle efficiency test extract");
   extract->setType(Fermentable::Type::Dry_Extract);
   extract->setFineGrindYield_pct(95.0);
   ObjectStoreWrapper::insert(extract);

   auto recipe = std::make_shared<Recipe>("Grain to kettle efficiency test recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setBrewhouseEfficiency_pct(75.0);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(preBoil_l);
   boil->setBoilTime_mins(60.0);
   auto grainAddition = std::make_shared<RecipeAdditionFermentable>(*recipe, *grain);
   grainAddition->setStage(RecipeAddition::Stage::Mash);
   grainAddition->setQuantity(5.0);
   recipe->addAddition(grainAddition);

   auto brewLog = std::make_shared<BrewLog>(*recipe);
   brewLog->populateNote(recipe.get());
   ObjectStoreWrapper::insert(brewLog);

   //
   // 5 kg of grain at 80% yield is 4 kg of sugar.  If everything goes to plan, we get the efficiency in the recipe.
   //
   QVERIFY(fuzzyComp(recipe->preBoilSugars().maxFromGrain_kg            , 4.0 , 0.0001   ));
   QVERIFY(fuzzyComp(brewLog->computedGrainToKettleEfficiency_pct(), 75.0, tolerance));

   //
   // 1.050 is 12.39°P.  25 L of that weighs 25 × 1.050 × 0.9982 = 26.20 kg, so has 3.246 kg of sugar in it, which is
   // 81.2% of 4 kg.
   //
   brewLog->setMeasuredPreBoilGravity_sg(1.050);
   QVERIFY(fuzzyComp(brewLog->computedGrainToKettleEfficiency_pct(), 81.2, 0.1));
   // Half the volume is half the sugar
   brewLog->setMeasuredPreBoilVolume_l(preBoil_l / 2.0);
   QVERIFY(fuzzyComp(brewLog->computedGrainToKettleEfficiency_pct(), 40.6, 0.1));
   brewLog->setMeasuredPreBoilVolume_l(preBoil_l);

   //
   // Something that gets added after we measured the pre-boil gravity makes no difference
   //
   auto extractAddition = std::make_shared<RecipeAdditionFermentable>(*recipe, *extract);
   extractAddition->setStage(RecipeAddition::Stage::Boil);
   extractAddition->setAddAtTime_mins(10.0);
   extractAddition->setQuantity(1.0);
   extractAddition = recipe->addAddition(extractAddition);
   QVERIFY(fuzzyComp(recipe->preBoilSugars().maxFromGrain_kg            , 4.0 , 0.0001));
   QVERIFY(fuzzyComp(brewLog->calculateGrainToKettleEfficiency_pct(), 81.2, 0.1   ));
   extractAddition->setStage(RecipeAddition::Stage::Fermentation);
   QVERIFY(fuzzyComp(brewLog->calculateGrainToKettleEfficiency_pct(), 81.2, 0.1   ));

   //
   // Extract that is there for the whole boil is in the wort when we measure it, but doesn't tell us anything about how
   // much sugar we got from the grain.  So, of the 3.246 kg, we have to take off 1 kg × 95% to see what came from the
   // grain.
   //
   extractAddition->setStage(RecipeAddition::Stage::Boil);
   extractAddition->setAddAtTime_mins(60.0);
   double constexpr withExtract_pct = 100.0 * (3.246 - 0.95) / 4.0;
   QVERIFY(fuzzyComp(recipe->preBoilSugars().maxFromGrain_kg        , 4.0            , 0.0001));
   QVERIFY(fuzzyComp(recipe->preBoilSugars().existing_kg            , 0.95           , 0.0001));
   QVERIFY(fuzzyComp(brewLog->calculateGrainToKettleEfficiency_pct(), withExtract_pct, 0.1   ));

   // If we haven't measured something, then we don't know the efficiency
   brewLog->setMeasuredPreBoilGravity_sg(0.0);
   QCOMPARE(brewLog->computedGrainToKettleEfficiency_pct(), 0.0);
   brewLog->setMeasuredPreBoilGravity_sg(1.050);

   //
   // This is what happens on start-up after upgrading a database from an earlier version.  Only missing values should
   // be calculated.
   //
   auto otherBrewLog = std::make_shared<BrewLog>(*brewLog);
   ObjectStoreWrapper::insert(otherBrewLog);
   double const brewhouseEfficiency_pct = brewLog->calculateBrewhouseEfficiency_pct();
   QVERIFY(brewhouseEfficiency_pct > 0.0);
   brewLog->setComputedGrainToKettleEfficiency_pct(0.0);
   brewLog->setComputedBrewhouseEfficiency_pct(0.0);
   otherBrewLog->setComputedGrainToKettleEfficiency_pct(12.3);
   otherBrewLog->setComputedBrewhouseEfficiency_pct(11.1);
   BrewLog::calculateMissingEfficiencies();
   QVERIFY(fuzzyComp(brewLog->computedGrainToKettleEfficiency_pct(), withExtract_pct, 0.1));
   QCOMPARE(brewLog->computedBrewhouseEfficiency_pct(), brewhouseEfficiency_pct);
   QCOMPARE(otherBrewLog->computedGrainToKettleEfficiency_pct(), 12.3);
   QCOMPARE(otherBrewLog->computedBrewhouseEfficiency_pct(), 11.1);
   return;
}

namespace {
   /**
    * \brief Different mixes of ingredients for tests relating to brewhouse efficiency.  All the recipes made with these
    *        should have an OG somewhere between 1.030 and 1.080 with 20 liters in the fermenter.
    */
   struct EfficiencyTestCase {
      QString name;
      // Amounts are all in kilograms
      double mashedGrain      = 0.0;
      double steepedGrain     = 0.0;
      double extractWholeBoil = 0.0;
      double extractLate      = 0.0;
      double honeyInFermenter = 0.0;
      double primingSugar     = 0.0;
      double topUpPreFermentation_l = 0.0;
      bool   predominantlyExtract   = false;
   };
   QList<EfficiencyTestCase> const efficiencyTestCases {
      {.name = "All grain"         , .mashedGrain = 5.0},
      {.name = "Grain and sugar"   , .mashedGrain = 4.5, .extractWholeBoil = 0.5, .primingSugar = 0.13},
      {.name = "Late extract"      , .mashedGrain = 4.0, .extractLate = 1.0},
      {.name = "Honey in fermenter", .mashedGrain = 4.0, .honeyInFermenter = 1.0},
      {.name = "Partial mash"      , .mashedGrain = 2.5, .extractWholeBoil = 1.0, .extractLate = 0.7},
      {.name = "Topped up"         , .mashedGrain = 4.0, .extractWholeBoil = 0.8, .honeyInFermenter = 0.5,
                                     .topUpPreFermentation_l = 6.0},
      {.name = "Mostly extract"    , .steepedGrain = 0.5, .extractWholeBoil = 2.0, .extractLate = 1.0, .predominantlyExtract = true},
      {.name = "All extract"       , .extractWholeBoil = 3.2, .predominantlyExtract = true},
   };

   std::shared_ptr<Equipment> makeEfficiencyTestEquipment(QString const & name,
                                                          double const batchSize_l,
                                                          double const kettleLoss_l) {
      auto equipment = std::make_shared<Equipment>(name);
      equipment->setFvBatchSize_l(batchSize_l);
      equipment->setKettleEvaporationPerHour_l(4.0);
      equipment->setKettleTrubChillerLoss_l(kettleLoss_l);
      equipment->setHopAbsorptionPellet_LKg(7.0);
      equipment->setKettleBoilSize_l(batchSize_l + kettleLoss_l + 4.0);
      ObjectStoreWrapper::insert(equipment);
      return equipment;
   }

   std::shared_ptr<Recipe> makeEfficiencyTestRecipe(EfficiencyTestCase const & testCase,
                                                    std::shared_ptr<Equipment> equipment,
                                                    double const brewhouseEfficiency_pct) {
      static std::shared_ptr<Fermentable> grain   = std::make_shared<Fermentable>("Brewhouse efficiency test grain"  );
      static std::shared_ptr<Fermentable> extract = std::make_shared<Fermentable>("Brewhouse efficiency test extract");
      static std::shared_ptr<Fermentable> honey   = std::make_shared<Fermentable>("Brewhouse efficiency test honey"  );
      static std::shared_ptr<Hop>         hop     = std::make_shared<Hop>        ("Brewhouse efficiency test hop"    );
      if (grain->key() <= 0) {
         grain  ->setType(Fermentable::Type::Grain      );
         extract->setType(Fermentable::Type::Dry_Extract);
         honey  ->setType(Fermentable::Type::Honey      );
         grain  ->setFineGrindYield_pct(80.0);
         extract->setFineGrindYield_pct(95.0);
         honey  ->setFineGrindYield_pct(75.0);
         hop->setAlpha_pct(5.0);
         hop->setForm(Hop::Form::Pellet);
         ObjectStoreWrapper::insert(grain  );
         ObjectStoreWrapper::insert(extract);
         ObjectStoreWrapper::insert(honey  );
         ObjectStoreWrapper::insert(hop    );
      }

      auto recipe = std::make_shared<Recipe>("Brewhouse efficiency test: " + testCase.name);
      ObjectStoreWrapper::insert(recipe);
      recipe->setBatchSize_l(equipment->fvBatchSize_l());
      recipe->setBrewhouseEfficiency_pct(brewhouseEfficiency_pct);
      recipe->setEquipment(equipment);
      recipe->nonOptBoil()->setBoilTime_mins(60.0);
      if (testCase.topUpPreFermentation_l > 0.0) {
         recipe->setTopUpPreFermentation_l(testCase.topUpPreFermentation_l);
      }

      auto add = [&](Fermentable & fermentable,
                     RecipeAddition::Stage const stage,
                     double const quantity_kg,
                     std::optional<double> const time_mins = std::nullopt) {
         if (quantity_kg > 0.0) {
            auto addition = std::make_shared<RecipeAdditionFermentable>(*recipe, fermentable);
            addition->setStage(stage);
            addition->setAddAtTime_mins(time_mins);
            addition->setQuantity(quantity_kg);
            recipe->addAddition(addition);
         }
         return;
      };
      add(*grain  , RecipeAddition::Stage::Mash        , testCase.mashedGrain           );
      add(*grain  , RecipeAddition::Stage::Boil        , testCase.steepedGrain    , 60.0);
      add(*extract, RecipeAddition::Stage::Boil        , testCase.extractWholeBoil, 60.0);
      add(*extract, RecipeAddition::Stage::Boil        , testCase.extractLate     , 10.0);
      add(*honey  , RecipeAddition::Stage::Fermentation, testCase.honeyInFermenter      );
      add(*extract, RecipeAddition::Stage::Packaging   , testCase.primingSugar          );

      // 100 g of pellets soaks up another 0.7 L of wort
      auto hopAddition = std::make_shared<RecipeAdditionHop>(*recipe, *hop);
      hopAddition->setStage(RecipeAddition::Stage::Boil);
      hopAddition->setAddAtTime_mins(60.0);
      hopAddition->setQuantity(0.1);
      recipe->addAddition(hopAddition);

      recipe->nonOptBoil()->setPreBoilSize_l(recipe->defaultPreBoilSize_l(*equipment));
      return recipe;
   }
}

void RecipeCalcTests::testBrewhouseEfficiencyToPlan() {
   // We want to change the recipe without that creating a new version of it
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   double constexpr planned_pct = 68.0;
   double constexpr tolerance   = 0.05;
   for (double const kettleLoss_l : {0.0, 2.5}) {
      auto equipment = makeEfficiencyTestEquipment("Brewhouse efficiency to plan", 20.0, kettleLoss_l);
      for (auto const & testCase : efficiencyTestCases) {
         auto recipe = makeEfficiencyTestRecipe(testCase, equipment, planned_pct);
         auto const describe = [&](char const * const what, double const value) {
            return QString{"%1, kettle loss %2: %3 %4"}.arg(testCase.name).arg(kettleLoss_l).arg(what).arg(value).toUtf8();
         };
         QVERIFY2(recipe->og() > 1.030 && recipe->og() < 1.080, describe("OG", recipe->og()));
         QCOMPARE(recipe->isPredominantlyExtract(), testCase.predominantlyExtract);

         auto brewLog = std::make_shared<BrewLog>(*recipe);
         brewLog->populateNote(recipe.get());
         ObjectStoreWrapper::insert(brewLog);

         QCOMPARE(brewLog->isBrewhouseEfficiencyMeaningful(), !testCase.predominantlyExtract);
         QCOMPARE(brewLog->expectedBrewhouseEfficiency_pct(), planned_pct);
         if (testCase.predominantlyExtract) {
            // Efficiency should be "not known", both to start with and once there are measurements
            QCOMPARE(brewLog->computedBrewhouseEfficiency_pct(), 0.0);
            brewLog->setMeasuredPreBoilGravity_sg (brewLog->measuredPreBoilGravity_sg () + 0.001);
            brewLog->setMeasuredOriginalGravity_sg(brewLog->measuredOriginalGravity_sg() + 0.001);
            QCOMPARE(brewLog->computedBrewhouseEfficiency_pct(), 0.0);
            QCOMPARE(brewLog->computedGrainToKettleEfficiency_pct(), 0.0);
            continue;
         }

         //
         // If everything goes to plan, we should get the efficiency on the recipe, whatever the ingredients
         //
         double const computed_pct = brewLog->calculateBrewhouseEfficiency_pct();
         QVERIFY2(fuzzyComp(computed_pct, planned_pct, tolerance), describe("computed", computed_pct));
         QCOMPARE(brewLog->computedBrewhouseEfficiency_pct(), computed_pct);
         double const grainToKettle_pct = brewLog->calculateGrainToKettleEfficiency_pct();
         QVERIFY2(fuzzyComp(grainToKettle_pct, brewLog->expectedGrainToKettleEfficiency_pct(), tolerance),
                  describe("grain to kettle", grainToKettle_pct));
         QVERIFY2(grainToKettle_pct > planned_pct, describe("grain to kettle", grainToKettle_pct));

         //
         // If it didn't go to plan, then putting the efficiency from the brew log in the recipe should make the
         // recipe's OG the same as what we measured
         //
         for (double const difference_sg : {-0.004, 0.003}) {
            recipe->setBrewhouseEfficiency_pct(planned_pct);
            double const measured_sg = recipe->og() + difference_sg;
            brewLog->setMeasuredOriginalGravity_sg(measured_sg);
            double const actual_pct = brewLog->computedBrewhouseEfficiency_pct();
            QVERIFY2((actual_pct < planned_pct) == (difference_sg < 0.0), describe("actual", actual_pct));
            recipe->setBrewhouseEfficiency_pct(actual_pct);
            QVERIFY2(fuzzyComp(recipe->og(), measured_sg, 0.0001), describe("OG", recipe->og()));
         }

         // A measurement that can't be right should not give a negative efficiency
         brewLog->setMeasuredOriginalGravity_sg(1.001);
         QVERIFY(brewLog->computedBrewhouseEfficiency_pct() >= 0.0);
      }
   }

   // With no ingredients, there is nothing to say
   auto recipe = std::make_shared<Recipe>("Brewhouse efficiency test: no ingredients");
   ObjectStoreWrapper::insert(recipe);
   QVERIFY(!recipe->isPredominantlyExtract());
   return;
}

void RecipeCalcTests::testScaleRecipe() {
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   // Kettle losses are the same proportion of the batch in the first of the new sets of equipment, but not in the
   // others
   auto oldEquipment = makeEfficiencyTestEquipment("Scale recipe test: old", 20.0, 2.0);
   QList<std::shared_ptr<Equipment>> const newEquipments{
      makeEfficiencyTestEquipment("Scale recipe test: same proportion", 40.0, 4.0),
      makeEfficiencyTestEquipment("Scale recipe test: bigger"         , 40.0, 2.0),
      makeEfficiencyTestEquipment("Scale recipe test: smaller"        , 10.0, 2.0),
   };
   for (auto const & newEquipment : newEquipments) {
      for (double const newEfficiency_pct : {70.0, 60.0}) {
         for (auto const & testCase : efficiencyTestCases) {
            auto recipe = makeEfficiencyTestRecipe(testCase, oldEquipment, 70.0);
            double const oldOg = recipe->og();
            ScaleRecipeTool::scale(*recipe, newEquipment, newEfficiency_pct);
            QCOMPARE(recipe->batchSize_l(), newEquipment->fvBatchSize_l());
            QCOMPARE(recipe->brewhouseEfficiency_pct(), newEfficiency_pct);
            QVERIFY2(fuzzyComp(recipe->og(), oldOg, 0.0001),
                     qPrintable(QString{"%1, %2, %3%: OG was %4, now %5"}.arg(newEquipment->name(), testCase.name)
                                                                         .arg(newEfficiency_pct)
                                                                         .arg(oldOg, 0, 'f', 4)
                                                                         .arg(recipe->og(), 0, 'f', 4)));
         }
      }
   }
   return;
}

void RecipeCalcTests::testPrintingBrewLog() {
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   auto equipment = makeEfficiencyTestEquipment("Printing brew log", 20.0, 2.0);
   for (auto const & testCase : efficiencyTestCases) {
      auto recipe = makeEfficiencyTestRecipe(testCase, equipment, 70.0);
      auto brewLog = std::make_shared<BrewLog>(*recipe);
      brewLog->populateNote(recipe.get());
      ObjectStoreWrapper::insert(brewLog);

      // These are deliberately not what we would calculate from the measurements
      brewLog->setComputedBrewhouseEfficiency_pct(12.34);
      brewLog->setComputedGrainToKettleEfficiency_pct(23.45);
      brewLog->setComputedAlcoholByVolume_pct        ( 3.21);
      brewLog->setForecastOriginalGravity_sg         (1.099);

      RecipeFormatter recipeFormatter;
      recipeFormatter.setRecipe(recipe.get());
      QString const html = recipeFormatter.getHtmlFormat();

      // Printing should not change anything
      QCOMPARE(brewLog->computedBrewhouseEfficiency_pct(), 12.34);
      QCOMPARE(brewLog->computedGrainToKettleEfficiency_pct(), 23.45);
      QCOMPARE(brewLog->computedAlcoholByVolume_pct        (),  3.21);
      QCOMPARE(brewLog->forecastOriginalGravity_sg         (), 1.099);

      // We should only show efficiency where it's meaningful, and otherwise should say why not
      QCOMPARE(html.contains(Measurement::displayQuantity(12.34, 2)), !testCase.predominantlyExtract);
      QCOMPARE(html.contains(BrewLog::explanationOfNoBrewhouseEfficiency()), testCase.predominantlyExtract);
      QVERIFY(!html.contains(Measurement::displayQuantity(23.45, 2)));
   }
   return;
}

void RecipeCalcTests::testBrewLogAbv() {
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   double constexpr tolerance = 0.01;

   auto grain = std::make_shared<Fermentable>("Brew log ABV test grain");
   grain->setType(Fermentable::Type::Grain);
   grain->setFineGrindYield_pct(80.0);
   ObjectStoreWrapper::insert(grain);

   auto recipe = std::make_shared<Recipe>("Brew log ABV test recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setBrewhouseEfficiency_pct(75.0);
   auto grainAddition = std::make_shared<RecipeAdditionFermentable>(*recipe, *grain);
   grainAddition->setStage(RecipeAddition::Stage::Mash);
   grainAddition->setQuantity(4.5);
   recipe->addAddition(grainAddition);
   auto yeast = std::make_shared<Yeast>("Brew log ABV test yeast");
   ObjectStoreWrapper::insert(yeast);
   auto yeastAddition = std::make_shared<RecipeAdditionYeast>(*recipe, *yeast);
   yeastAddition->setStage(RecipeAddition::Stage::Fermentation);
   yeastAddition->setAttenuation_pct(80.0);
   recipe->addAddition(yeastAddition);
   double const recipeAbv_pct = recipe->ABV_pct();
   QVERIFY2(recipeAbv_pct > 3.0, "Test set-up should give a real ABV");

   auto brewLog = std::make_shared<BrewLog>(*recipe);
   brewLog->populateNote(recipe.get());
   ObjectStoreWrapper::insert(brewLog);
   QVERIFY(fuzzyComp(brewLog->expectedAlcoholByVolume_pct(), recipeAbv_pct, tolerance));
   QVERIFY(fuzzyComp(brewLog->forecastAlcoholByVolume_pct(), recipeAbv_pct, tolerance));

   //
   // Use some round numbers so that we can work out the answers by hand.  OG 1.050 and FG 1.010 is 80% attenuation.  We
   // deliberately use a different figure for the yeast, as we'd have if the recipe's FG calculation were using the mash
   // profile.
   //
   // If the measured OG is 1.060, then 80% attenuation means FG will be 1.012.  That's a difference of 48 points, for
   // which the factor in the HMRC table is 0.131, so ABV = 48 × 0.131 = 6.29%.
   //
   brewLog->setExpectedOriginalGravity_sg(1.050);
   brewLog->setExpectedFinalGravity_sg   (1.010);
   brewLog->setExpectedAttenuation_pct   (75.0 );
   brewLog->setMeasuredOriginalGravity_sg(1.060);
   QVERIFY(fuzzyComp(brewLog->forecastAlcoholByVolume_pct(), 6.29         , tolerance));
   QVERIFY(fuzzyComp(brewLog->expectedAlcoholByVolume_pct(), recipeAbv_pct, tolerance));

   // If we haven't measured OG, then the best forecast is what the recipe says
   brewLog->setMeasuredOriginalGravity_sg(0.0);
   QVERIFY(fuzzyComp(brewLog->forecastAlcoholByVolume_pct(), recipeAbv_pct, tolerance));

   // If we don't have the expected gravities (eg a BeerXML file that doesn't have them), then we do use the yeast's
   // attenuation: 75% of 60 points is 45 points, for which the factor is 0.130, giving 5.85%.
   brewLog->setMeasuredOriginalGravity_sg(1.060);
   brewLog->setExpectedFinalGravity_sg(0.0);
   QVERIFY(fuzzyComp(brewLog->forecastAlcoholByVolume_pct(), 5.85, tolerance));
   brewLog->setExpectedFinalGravity_sg(1.010);

   //
   // This is what happens on start-up after upgrading a database from an earlier version.  Only missing values should
   // be calculated.  40 points × 0.130 = 5.20%.
   //
   auto otherBrewLog = std::make_shared<BrewLog>(*brewLog);
   ObjectStoreWrapper::insert(otherBrewLog);
   brewLog->setExpectedAlcoholByVolume_pct(0.0);
   otherBrewLog->setExpectedAlcoholByVolume_pct(12.3);
   BrewLog::calculateMissingExpectedAbvs();
   QVERIFY(fuzzyComp(brewLog->expectedAlcoholByVolume_pct(), 5.20, tolerance));
   QCOMPARE(otherBrewLog->expectedAlcoholByVolume_pct(), 12.3);
   return;
}

void RecipeCalcTests::testKettleHopAbsorption() {
   double const batchSize_l     = 23.0;
   double const kettleLoss_l    =  1.0;
   double const evaporation_l   =  3.0; // Per hour, and we use a 60 minute boil
   double const pelletRate_LKg  =  7.0;
   double const leafRate_LKg    = Equipment::default_hopAbsorptionLeaf_LKg; // We leave the leaf rate unset
   double const preBoilNoHops_l = batchSize_l + kettleLoss_l + evaporation_l;

   auto pellets = this->pimpl->m_cascade_4pct;
   if (pellets->key() <= 0) {
      ObjectStoreWrapper::insert(pellets);
   }
   QVERIFY(pellets->form() == Hop::Form::Pellet);
   auto makeHop = [&](QString const & name, Hop::Form const form) {
      auto hop = std::make_shared<Hop>(*pellets);
      hop->setName(name);
      hop->setForm(form);
      ObjectStoreWrapper::insert(hop);
      return hop;
   };
   auto const leaf    = makeHop("Kettle hop absorption leaf"   , Hop::Form::Leaf   );
   auto const wetLeaf = makeHop("Kettle hop absorption wet"    , Hop::Form::WetLeaf);

   auto equipment = std::make_shared<Equipment>("Kettle hop absorption");
   equipment->setFvBatchSize_l(batchSize_l);
   equipment->setKettleTrubChillerLoss_l(kettleLoss_l);
   equipment->setKettleEvaporationPerHour_l(evaporation_l);
   equipment->setHopAbsorptionPellet_LKg(pelletRate_LKg);
   // Default pre-boil is calculated (so it can be adjusted for boil time) -- see Equipment::defaultPreBoilSize_l
   equipment->setKettleBoilSize_l(equipment->calculatedPreBoilSize_l());
   ObjectStoreWrapper::insert(equipment);

   // Rates by form
   QVERIFY(fuzzyComp(equipment->hopAbsorption_LKg(Hop::Form::Pellet), pelletRate_LKg, 0.0001));
   QVERIFY(fuzzyComp(equipment->hopAbsorption_LKg(Hop::Form::Powder), pelletRate_LKg, 0.0001));
   QVERIFY(fuzzyComp(equipment->hopAbsorption_LKg(Hop::Form::Leaf  ), leafRate_LKg  , 0.0001));
   QVERIFY(fuzzyComp(equipment->hopAbsorption_LKg(Hop::Form::Plug  ), leafRate_LKg  , 0.0001));
   QVERIFY(fuzzyComp(equipment->hopAbsorption_LKg(Hop::Form::Extract), 0.0          , 0.0001));
   QVERIFY(fuzzyComp(equipment->hopAbsorption_LKg(Hop::Form::WetLeaf), 0.0          , 0.0001));
   QVERIFY(fuzzyComp(equipment->hopAbsorption_LKg(std::nullopt     ), pelletRate_LKg, 0.0001));

   auto recipe = std::make_shared<Recipe>("Kettle hop absorption");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(batchSize_l);
   recipe->setEquipment(equipment);
   auto boil = recipe->nonOptBoil();
   boil->setBoilTime_mins(60.0);
   boil->setPreBoilSize_l(recipe->defaultPreBoilSize_l(*equipment));
   QVERIFY(fuzzyComp(*boil->preBoilSize_l(), preBoilNoHops_l, 0.0001));
   recipe->recalcAll();

   auto addHop = [&](QString const & name,
                     Hop * hop,
                     RecipeAddition::Stage const stage,
                     double const quantity_kg) {
      auto addition = std::make_shared<RecipeAdditionHop>(name);
      addition->setHop(hop);
      addition->setStage(stage);
      addition->setAddAtTime_mins(stage == RecipeAddition::Stage::Boil ? 60.0 : 0.0);
      addition->setQuantity(quantity_kg);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      return recipe->addAddition(addition);
   };

   // Kettle pellets: 100 g at 7 ml/g = 0.7 l, which the (calculated) pre-boil size should follow
   auto pelletAddition = addHop("Bittering pellets", pellets.get(), RecipeAddition::Stage::Boil, 0.100);
   double expectedAbsorption_l = 0.100 * pelletRate_LKg;
   QVERIFY(fuzzyComp(recipe->kettleHopAbsorption_l(), expectedAbsorption_l              , 0.0001));
   QVERIFY(fuzzyComp(*boil->preBoilSize_l()        , preBoilNoHops_l + expectedAbsorption_l, 0.0001));

   // Kettle leaf: 50 g at the default 5 ml/g = 0.25 l
   addHop("Flameout leaf", leaf.get(), RecipeAddition::Stage::Boil, 0.050);
   expectedAbsorption_l += 0.050 * leafRate_LKg;
   QVERIFY(fuzzyComp(recipe->kettleHopAbsorption_l(), expectedAbsorption_l              , 0.0001));
   QVERIFY(fuzzyComp(recipe->kettleLoss_l()        , kettleLoss_l + expectedAbsorption_l , 0.0001));
   QVERIFY(fuzzyComp(*boil->preBoilSize_l()        , preBoilNoHops_l + expectedAbsorption_l, 0.0001));

   // Dry hops and wet hops don't count (for now in the case of the former)
   addHop("Dry hop pellets", pellets.get(), RecipeAddition::Stage::Fermentation, 0.200);
   addHop("Wet hops"       , wetLeaf.get(), RecipeAddition::Stage::Boil        , 0.300);
   QVERIFY(fuzzyComp(recipe->kettleHopAbsorption_l(), expectedAbsorption_l              , 0.0001));
   QVERIFY(fuzzyComp(*boil->preBoilSize_l()        , preBoilNoHops_l + expectedAbsorption_l, 0.0001));

   // A pre-boil size the user has chosen is left alone
   boil->setPreBoilSize_l(30.0);
   pelletAddition->setQuantity(0.200);
   expectedAbsorption_l = 0.200 * pelletRate_LKg + 0.050 * leafRate_LKg;
   QVERIFY(fuzzyComp(recipe->kettleHopAbsorption_l(), expectedAbsorption_l, 0.0001));
   QVERIFY(fuzzyComp(*boil->preBoilSize_l()        , 30.0                , 0.0001));

   // The equipment's default without any allowance for hops also counts as calculated (eg for recipes created before
   // we allowed for hop absorption)
   boil->setPreBoilSize_l(preBoilNoHops_l);
   pelletAddition->setQuantity(0.150);
   expectedAbsorption_l = 0.150 * pelletRate_LKg + 0.050 * leafRate_LKg;
   QVERIFY(fuzzyComp(*boil->preBoilSize_l(), preBoilNoHops_l + expectedAbsorption_l, 0.0001));

   // A locked boil is left alone
   boil->setLocked(true);
   pelletAddition->setQuantity(0.100);
   QVERIFY(fuzzyComp(*boil->preBoilSize_l(), preBoilNoHops_l + expectedAbsorption_l, 0.0001));
   boil->setLocked(false);

   // With the measured volumes equal to the expected ones, the volume into the fermenter is the batch size, ie the
   // hop absorption is allowed for (rather than coming out of the batch)
   pelletAddition->setQuantity(0.150);
   QVERIFY(fuzzyComp(*boil->preBoilSize_l() - evaporation_l - recipe->kettleLoss_l(), batchSize_l, 0.0001));
   return;
}

void RecipeCalcTests::testPreBoilFollowsBatchSize() {
   double const batchSize_l     = 20.0;
   double const kettleLoss_l    =  2.0;
   double const evaporation_l   =  4.0; // Per hour, and we use a 60 minute boil
   double const pelletRate_LKg  =  7.0;
   double const preBoilDefault_l = batchSize_l + kettleLoss_l + evaporation_l;

   auto equipment = std::make_shared<Equipment>("Pre-boil follows batch size");
   equipment->setFvBatchSize_l(batchSize_l);
   equipment->setKettleTrubChillerLoss_l(kettleLoss_l);
   equipment->setKettleEvaporationPerHour_l(evaporation_l);
   equipment->setHopAbsorptionPellet_LKg(pelletRate_LKg);
   // Default pre-boil is calculated (so it can be adjusted for boil time) -- see Equipment::defaultPreBoilSize_l
   equipment->setKettleBoilSize_l(equipment->calculatedPreBoilSize_l());
   ObjectStoreWrapper::insert(equipment);

   auto recipe = std::make_shared<Recipe>("Pre-boil follows batch size");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(batchSize_l);
   recipe->setEquipment(equipment);
   auto boil = recipe->nonOptBoil();
   boil->setBoilTime_mins(60.0);
   boil->setPreBoilSize_l(recipe->defaultPreBoilSize_l(*equipment));
   QVERIFY(fuzzyComp(*boil->preBoilSize_l(), preBoilDefault_l, 0.0001));
   recipe->recalcAll();

   // The default pre-boil size for a different batch size just adds on the difference
   QVERIFY(fuzzyComp(recipe->defaultPreBoilSize_l(*equipment, 25.0), preBoilDefault_l + 5.0, 0.0001));

   // No change of batch size means no change of pre-boil size
   {
      auto const result = recipe->preBoilSizeForNewBatchSize_l(batchSize_l);
      QVERIFY(!result.newPreBoilSize_l && result.blocker == Recipe::PreBoilSizeForNewBatchSize::Blocker::None);
   }

   // Bigger and smaller batches move the pre-boil size litre for litre
   auto newPreBoil_l = recipe->preBoilSizeForNewBatchSize_l(25.0).newPreBoilSize_l;
   QVERIFY(newPreBoil_l && fuzzyComp(*newPreBoil_l, preBoilDefault_l + 5.0, 0.0001));
   newPreBoil_l = recipe->preBoilSizeForNewBatchSize_l(15.0).newPreBoilSize_l;
   QVERIFY(newPreBoil_l && fuzzyComp(*newPreBoil_l, preBoilDefault_l - 5.0, 0.0001));

   // An allowance the user has added on to the pre-boil size is kept
   boil->setPreBoilSize_l(preBoilDefault_l + 1.5);
   newPreBoil_l = recipe->preBoilSizeForNewBatchSize_l(25.0).newPreBoilSize_l;
   QVERIFY(newPreBoil_l && fuzzyComp(*newPreBoil_l, preBoilDefault_l + 6.5, 0.0001));

   // A locked boil is left alone
   boil->setLocked(true);
   {
      auto const result = recipe->preBoilSizeForNewBatchSize_l(25.0);
      QVERIFY(!result.newPreBoilSize_l && result.blocker == Recipe::PreBoilSizeForNewBatchSize::Blocker::Locked);
   }
   boil->setLocked(false);

   //
   // Change the batch size as MainWindow::updateRecipeBatchSize does (pre-boil size first, as that's the order the
   // undo commands get done in).  The calculated pre-boil size should then still follow the kettle hops -- see
   // Recipe::updatePreBoilSizeForKettleHops.
   //
   boil->setPreBoilSize_l(preBoilDefault_l);
   newPreBoil_l = recipe->preBoilSizeForNewBatchSize_l(25.0).newPreBoilSize_l;
   QVERIFY(newPreBoil_l);
   boil->setPreBoilSize_l(*newPreBoil_l);
   recipe->setBatchSize_l(25.0);
   QVERIFY(fuzzyComp(*boil->preBoilSize_l(), preBoilDefault_l + 5.0, 0.0001));

   auto pellets = this->pimpl->m_cascade_4pct;
   if (pellets->key() <= 0) {
      ObjectStoreWrapper::insert(pellets);
   }
   QVERIFY(pellets->form() == Hop::Form::Pellet);
   auto addition = std::make_shared<RecipeAdditionHop>("Pre-boil follows batch size pellets");
   addition->setHop(pellets.get());
   addition->setStage(RecipeAddition::Stage::Boil);
   addition->setAddAtTime_mins(60.0);
   addition->setQuantity(0.100);
   addition->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(addition);
   double const absorption_l = 0.100 * pelletRate_LKg;
   QVERIFY(fuzzyComp(recipe->kettleHopAbsorption_l(), absorption_l, 0.0001));
   QVERIFY(fuzzyComp(*boil->preBoilSize_l(), preBoilDefault_l + 5.0 + absorption_l, 0.0001));
   QVERIFY(fuzzyComp(recipe->defaultPreBoilSize_l(*equipment, 25.0), *boil->preBoilSize_l(), 0.0001));

   // A boil shared with another recipe is left alone
   QVERIFY(recipe->preBoilSizeForNewBatchSize_l(30.0).newPreBoilSize_l);
   auto otherRecipe = std::make_shared<Recipe>("Pre-boil follows batch size (sharing boil)");
   ObjectStoreWrapper::insert(otherRecipe);
   otherRecipe->setBoil(boil);
   {
      auto const result = recipe->preBoilSizeForNewBatchSize_l(30.0);
      QVERIFY(!result.newPreBoilSize_l && result.blocker == Recipe::PreBoilSizeForNewBatchSize::Blocker::Shared);
   }
   return;
}

void RecipeCalcTests::testPackagedVolume() {
   double const batchSize_l      = 20.0;
   double const fvLoss_l         =  1.0;
   double const agingLoss_l      =  0.5;
   double const packagingLoss_l  =  0.3;
   double const pelletRate_LKg   =  7.0;

   auto pellets = this->pimpl->m_cascade_4pct;
   if (pellets->key() <= 0) {
      ObjectStoreWrapper::insert(pellets);
   }

   // A recipe without equipment packages its whole batch
   auto noEquipment = std::make_shared<Recipe>("Packaged volume without equipment");
   ObjectStoreWrapper::insert(noEquipment);
   noEquipment->setBatchSize_l(batchSize_l);
   QVERIFY(fuzzyComp(noEquipment->packagedVolume_l(), batchSize_l, 0.0001));

   auto equipment = std::make_shared<Equipment>("Packaged volume");
   equipment->setFvBatchSize_l(batchSize_l);
   equipment->setFvLoss_l(fvLoss_l);
   // Aging vessel not used (no volume), so its loss should not count
   equipment->setAgingVesselVolume_l(0.0);
   equipment->setAgingVesselLoss_l(agingLoss_l);
   equipment->setPackagingVesselVolume_l(25.0);
   equipment->setPackagingVesselLoss_l(packagingLoss_l);
   equipment->setHopAbsorptionPellet_LKg(pelletRate_LKg);
   ObjectStoreWrapper::insert(equipment);

   auto recipe = std::make_shared<Recipe>("Packaged volume");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(batchSize_l);
   recipe->setEquipment(equipment);
   recipe->nonOptBoil()->setBoilTime_mins(60.0);
   recipe->recalcAll();

   double expected_l = batchSize_l - fvLoss_l - packagingLoss_l;
   QVERIFY(fuzzyComp(recipe->packagedVolume_l(), expected_l, 0.0001));

   auto addHop = [&](QString const & name, RecipeAddition::Stage const stage, double const quantity_kg) {
      auto addition = std::make_shared<RecipeAdditionHop>(name);
      addition->setHop(pellets.get());
      addition->setStage(stage);
      addition->setAddAtTime_mins(stage == RecipeAddition::Stage::Boil ? 60.0 : 0.0);
      addition->setQuantity(quantity_kg);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      return recipe->addAddition(addition);
   };

   // Dry hops (fermentation stage) come out of the packaged volume: 100 g at 7 ml/g = 0.7 l
   auto dryHop = addHop("Dry hop", RecipeAddition::Stage::Fermentation, 0.100);
   QVERIFY(fuzzyComp(recipe->dryHopAbsorption_l(), 0.100 * pelletRate_LKg, 0.0001));
   expected_l -= 0.100 * pelletRate_LKg;
   QVERIFY(fuzzyComp(recipe->packagedVolume_l(), expected_l, 0.0001));

   // Kettle hops and keg hops don't (the former are allowed for in the pre-boil volume instead)
   addHop("Bittering"   , RecipeAddition::Stage::Boil     , 0.050);
   addHop("Keg hop"     , RecipeAddition::Stage::Packaging, 0.030);
   QVERIFY(fuzzyComp(recipe->dryHopAbsorption_l(), 0.100 * pelletRate_LKg, 0.0001));
   QVERIFY(fuzzyComp(recipe->packagedVolume_l()  , expected_l            , 0.0001));

   // Changing the dry hops changes the packaged volume
   dryHop->setQuantity(0.200);
   expected_l -= 0.100 * pelletRate_LKg;
   QVERIFY(fuzzyComp(recipe->packagedVolume_l(), expected_l, 0.0001));

   // Once the aging vessel is used, its loss counts
   equipment->setAgingVesselVolume_l(20.0);
   expected_l -= agingLoss_l;
   QVERIFY(fuzzyComp(recipe->packagedVolume_l(), expected_l, 0.0001));

   // A new brew log's final volume starts from the packaged volume
   auto brewLog = std::make_shared<BrewLog>(*recipe);
   brewLog->populateNote(recipe.get());
   QVERIFY(fuzzyComp(brewLog->measuredFinalVolume_l(), expected_l, 0.0001));
   return;
}

void RecipeCalcTests::testBatchSizeShortfall() {
   double const batchSize_l     = 20.0;
   double const kettleLoss_l    =  1.0;
   double const evaporation_l   =  3.0; // Per hour, and we use a 60 minute boil
   double const absorption_LKg  =  1.0;
   double const grain_kg        =  4.0;
   double const rightPreBoil_l  = batchSize_l + kettleLoss_l + evaporation_l;

   // Without equipment, we can't calculate anything, so there is nothing to warn about
   auto recipe = std::make_shared<Recipe>("Batch size shortfall");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(batchSize_l);
   QVERIFY(!recipe->batchSizeShortfall_l());

   auto equipment = std::make_shared<Equipment>("Batch size shortfall");
   equipment->setFvBatchSize_l(batchSize_l);
   equipment->setKettleBoilSize_l(rightPreBoil_l);
   equipment->setMashTunLoss_l(0.0);
   equipment->setLauterTunVolume_l(0.0);
   equipment->setGrainAbsorption_LKg(absorption_LKg);
   equipment->setKettleTrubChillerLoss_l(kettleLoss_l);
   equipment->setKettleEvaporationPerHour_l(evaporation_l);
   ObjectStoreWrapper::insert(equipment);
   recipe->setEquipment(equipment);
   auto boil = recipe->nonOptBoil();
   boil->setBoilTime_mins(60.0);

   //
   // With no mash, we assume the kettle is topped up to the pre-boil volume, so we can use the latter to control the
   // calculated volume
   //
   auto shortfallWithExtraWater_l = [&](double const extraWater_l) {
      boil->setPreBoilSize_l(rightPreBoil_l + extraWater_l);
      recipe->recalcAll();
      return recipe->batchSizeShortfall_l();
   };
   double const tolerance_l = Recipe::volumeTolerance * batchSize_l;
   QVERIFY(!shortfallWithExtraWater_l( 0.0              ));
   QVERIFY(!shortfallWithExtraWater_l(-0.9 * tolerance_l));
   QVERIFY(!shortfallWithExtraWater_l( 0.9 * tolerance_l));

   std::optional<double> shortfall_l = shortfallWithExtraWater_l(-1.1 * tolerance_l);
   QVERIFY(shortfall_l);
   QVERIFY(fuzzyComp(*shortfall_l, 1.1 * tolerance_l, 0.0001));

   shortfall_l = shortfallWithExtraWater_l(1.1 * tolerance_l);
   QVERIFY(shortfall_l);
   QVERIFY(fuzzyComp(*shortfall_l, -1.1 * tolerance_l, 0.0001));

   //
   // A mash with a missing sparge, as in the recipes we used to ship from the Canadian Homebrewers Association: there
   // is not enough water to cover the losses, so the calculated volume is negative
   //
   auto twoRow = this->pimpl->m_twoRow;
   if (twoRow->key() <= 0) {
      ObjectStoreWrapper::insert(twoRow);
   }
   boil->setPreBoilSize_l(rightPreBoil_l);
   auto grain = std::make_shared<RecipeAdditionFermentable>("Batch size shortfall grain");
   grain->setFermentable(twoRow.get());
   grain->setStage(RecipeAddition::Stage::Mash);
   grain->setQuantity(grain_kg);
   grain->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(grain);
   auto mash = std::make_shared<Mash>("Batch size shortfall mash");
   ObjectStoreWrapper::insert(mash);
   auto strike = std::make_shared<MashStep>("Strike");
   strike->setType(MashStep::Type::Infusion);
   strike->setStartTemp_c(66.0);
   strike->setStepTime_mins(60.0);
   double const strike_l = 7.0;
   strike->setAmount_l(strike_l);
   mash->add(strike);
   recipe->setMash(mash);
   recipe->recalcAll();

   double const expectedFinal_l = strike_l - absorption_LKg * grain_kg - evaporation_l - kettleLoss_l; // = -1.0
   QVERIFY(fuzzyComp(recipe->finalVolume_l(), expectedFinal_l, 0.0001));
   shortfall_l = recipe->batchSizeShortfall_l();
   QVERIFY(shortfall_l);
   QVERIFY(fuzzyComp(*shortfall_l, batchSize_l - expectedFinal_l, 0.0001));

   // Putting the missing water in fixes it
   strike->setAmount_l(rightPreBoil_l + absorption_LKg * grain_kg);
   recipe->recalcAll();
   QVERIFY(!recipe->batchSizeShortfall_l());
   return;
}

void RecipeCalcTests::testHltLossInWaterToHeat() {
   auto equipment = std::make_shared<Equipment>("HLT loss");
   equipment->setHltVolume_l(0.0); // HLT not used to start with
   equipment->setHltLoss_l(1.5);
   ObjectStoreWrapper::insert(equipment);

   auto recipe = std::make_shared<Recipe>("HLT loss");
   ObjectStoreWrapper::insert(recipe);
   recipe->setEquipment(equipment);

   auto mash = std::make_shared<Mash>("HLT loss mash");
   ObjectStoreWrapper::insert(mash);
   recipe->setMash(mash);

   // A temperature step adds no water, so, with no infusions, there's nothing to heat -- and so no HLT loss either
   auto rest = std::make_shared<MashStep>("Rest");
   rest->setType(MashStep::Type::Temperature);
   rest->setStartTemp_c(66.0);
   rest->setStepTime_mins(60.0);
   mash->add(rest);
   equipment->setHltVolume_l(30.0);
   QVERIFY(recipe->getInfusionWaterToHeat().isEmpty());
   equipment->setHltVolume_l(0.0);

   auto strike = std::make_shared<MashStep>("Strike");
   strike->setType(MashStep::Type::Infusion);
   strike->setStartTemp_c(66.0);
   strike->setInfuseTemp_c(72.0);
   strike->setStepTime_mins(60.0);
   strike->setAmount_l(15.0);
   mash->add(strike);

   // HLT not used, so just the infusion
   QList<QString> waterToHeat = recipe->getInfusionWaterToHeat();
   qDebug() << Q_FUNC_INFO << "Without HLT:" << waterToHeat;
   QCOMPARE(waterToHeat.size(), 1);

   // HLT used, so the loss is an extra entry at the end
   equipment->setHltVolume_l(30.0);
   waterToHeat = recipe->getInfusionWaterToHeat();
   qDebug() << Q_FUNC_INFO << "With HLT:" << waterToHeat;
   QCOMPARE(waterToHeat.size(), 2);
   QVERIFY(waterToHeat.last().contains("hot liquor tank"));

   // No loss, no extra entry
   equipment->setHltLoss_l(0.0);
   QCOMPARE(recipe->getInfusionWaterToHeat().size(), 1);
   return;
}

void RecipeCalcTests::testEvaporationRate() {
   auto equipment = std::make_shared<Equipment>("Evaporation Rate Test");
   equipment->setKettleBoilSize_l(30.0);
   equipment->setFvBatchSize_l(23.0);

   // BeerXML EVAP_RATE is a percentage of the boil size (not the batch size) per hour
   equipment->setEvapRate_pctHr(10.0);
   QVERIFY(equipment->kettleEvaporationPerHour_l());
   QVERIFY2(fuzzyComp(*equipment->kettleEvaporationPerHour_l(), 3.0, 0.0001),
            "Evaporation percentage should be relative to boil size");

   equipment->setKettleEvaporationPerHour_l(4.5);
   QVERIFY(equipment->evapRate_pctHr());
   QVERIFY(fuzzyComp(*equipment->evapRate_pctHr(), 15.0, 0.0001));

   // If the boil size changes, the percentage should follow (as the liters per hour is what we actually use)
   equipment->setKettleBoilSize_l(45.0);
   QVERIFY(equipment->evapRate_pctHr());
   QVERIFY(fuzzyComp(*equipment->evapRate_pctHr(), 10.0, 0.0001));

   // No batch size (eg equipment read from a file with no fermentation vessel) should not give us infinity or NaN
   equipment->setFvBatchSize_l(0.0);
   equipment->setKettleEvaporationPerHour_l(4.0);
   QVERIFY(equipment->evapRate_pctHr() && std::isfinite(*equipment->evapRate_pctHr()));

   //
   // If we only have the percentage (as when reading a BeerXML file written by another program, which won't have our
   // REAL_EVAP_RATE extension tag), we should still get the liters per hour.
   //
   NamedParameterBundle npb{NamedParameterBundle::OperationMode::NotStrict};
   npb.insert(PropertyNames::NamedEntity::name              , QString{"Evaporation Rate From Percentage"});
   npb.insert(PropertyNames::Equipment::kettleBoilSize_l    , 25.0);
   npb.insert(PropertyNames::Equipment::fvBatchSize_l       , 20.0);
   npb.insert(PropertyNames::Equipment::evapRate_pctHr      , QVariant::fromValue(std::optional<double>{12.0}));
   Equipment const fromPercentage{npb};
   QVERIFY2(fromPercentage.kettleEvaporationPerHour_l(), "Evaporation rate percentage ignored");
   QVERIFY(fuzzyComp(*fromPercentage.kettleEvaporationPerHour_l(), 3.0, 0.0001));
   return;
}

void RecipeCalcTests::testEquipmentDefaultVolumes() {
   //
   // BeerXML from another program: BOIL_SIZE and BATCH_SIZE but no capacities, so the capacities are taken to be (at
   // least) the default volumes.
   //
   {
      NamedParameterBundle npb{NamedParameterBundle::OperationMode::NotStrict};
      npb.insert(PropertyNames::NamedEntity::name          , QString{"Default Volumes - BeerXML"});
      npb.insert(PropertyNames::Equipment::kettleBoilSize_l, 28.0);
      npb.insert(PropertyNames::Equipment::fvBatchSize_l   , 23.0);
      Equipment const equipment{npb};
      QVERIFY(fuzzyComp(equipment.kettleVolume_l()  , 28.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.fvVolume_l()      , 23.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.kettleBoilSize_l(), 28.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.fvBatchSize_l()   , 23.0, 0.0001));
      // The pre-boil volume was given (not calculated by us), so we don't know what boil time it was for, and don't
      // adjust it
      QVERIFY(fuzzyComp(equipment.defaultPreBoilSize_l(90.0), 28.0, 0.0001));
   }
   //
   // BeerJSON: capacities but no default volumes, so the batch size falls back to the fermenter capacity, and the
   // pre-boil volume is calculated from it.
   //
   {
      NamedParameterBundle npb{NamedParameterBundle::OperationMode::NotStrict};
      npb.insert(PropertyNames::NamedEntity::name                    , QString{"Default Volumes - BeerJSON"});
      npb.insert(PropertyNames::Equipment::kettleVolume_l            , 40.0);
      npb.insert(PropertyNames::Equipment::fvVolume_l                , 25.0);
      npb.insert(PropertyNames::Equipment::kettleTrubChillerLoss_l   , 1.5);
      npb.insert(PropertyNames::Equipment::kettleEvaporationPerHour_l, QVariant::fromValue(std::optional<double>{3.5}));
      Equipment const equipment{npb};
      QVERIFY(fuzzyComp(equipment.kettleVolume_l()  , 40.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.fvVolume_l()      , 25.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.fvBatchSize_l()   , 25.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.kettleBoilSize_l(), 25.0 + 1.5 + 3.5, 0.0001));
   }
   //
   // dotBeer: capacities and default batch size
   //
   {
      NamedParameterBundle npb{NamedParameterBundle::OperationMode::NotStrict};
      npb.insert(PropertyNames::NamedEntity::name                    , QString{"Default Volumes - dotBeer"});
      npb.insert(PropertyNames::Equipment::kettleVolume_l            , 40.0);
      npb.insert(PropertyNames::Equipment::fvVolume_l                , 30.0);
      npb.insert(PropertyNames::Equipment::fvBatchSize_l             , 21.0);
      npb.insert(PropertyNames::Equipment::kettleTrubChillerLoss_l   , 1.0);
      npb.insert(PropertyNames::Equipment::kettleEvaporationPerHour_l, QVariant::fromValue(std::optional<double>{4.0}));
      Equipment const equipment{npb};
      QVERIFY(fuzzyComp(equipment.kettleVolume_l()  , 40.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.fvVolume_l()      , 30.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.fvBatchSize_l()   , 21.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.kettleBoilSize_l(), 21.0 + 1.0 + 4.0, 0.0001));
      // Longer boil, more boil-off
      QVERIFY(fuzzyComp(equipment.calculatedPreBoilSize_l(90.0), 21.0 + 1.0 + 6.0, 0.0001));
      // Top-up water in the fermentor means less needs to come out of the kettle
      QVERIFY(fuzzyComp(equipment.calculatedPreBoilSize_l(90.0, 2.0), 21.0 + 1.0 - 2.0 + 6.0, 0.0001));
      // We calculated the default pre-boil volume, so we know how to adjust it for a recipe's boil time and top-up
      // water
      QVERIFY(fuzzyComp(equipment.defaultPreBoilSize_l(90.0), 21.0 + 1.0 + 6.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.defaultPreBoilSize_l(60.0), 21.0 + 1.0 + 4.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.defaultPreBoilSize_l(90.0, 2.0), 21.0 + 1.0 - 2.0 + 6.0, 0.0001));
   }
   //
   // dotBeer: kettle too small to boil the whole batch, so the default pre-boil volume should be what fits in the
   // kettle
   //
   {
      NamedParameterBundle npb{NamedParameterBundle::OperationMode::NotStrict};
      npb.insert(PropertyNames::NamedEntity::name                    , QString{"Default Volumes - partial boil"});
      npb.insert(PropertyNames::Equipment::kettleVolume_l            , 13.0);
      npb.insert(PropertyNames::Equipment::fvVolume_l                , 25.0);
      npb.insert(PropertyNames::Equipment::fvBatchSize_l             , 21.0);
      npb.insert(PropertyNames::Equipment::kettleEvaporationPerHour_l, QVariant::fromValue(std::optional<double>{3.0}));
      Equipment const equipment{npb};
      QVERIFY(fuzzyComp(equipment.kettleBoilSize_l()        , 13.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.defaultPreBoilSize_l(90.0), 13.0, 0.0001));
   }
   //
   // Loading from the database: all fields are present, so an explicit 0 (eg a capacity the user doesn't know) is
   // respected rather than replaced by a guess.
   //
   {
      NamedParameterBundle npb{NamedParameterBundle::OperationMode::NotStrict};
      npb.insert(PropertyNames::NamedEntity::name                    , QString{"Default Volumes - explicit zeros"});
      npb.insert(PropertyNames::Equipment::kettleBoilSize_l          , 28.0);
      npb.insert(PropertyNames::Equipment::fvBatchSize_l             , 23.0);
      npb.insert(PropertyNames::Equipment::kettleVolume_l            ,  0.0);
      npb.insert(PropertyNames::Equipment::fvVolume_l                ,  0.0);
      Equipment const equipment{npb};
      QVERIFY(fuzzyComp(equipment.kettleVolume_l()  ,  0.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.fvVolume_l()      ,  0.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.kettleBoilSize_l(), 28.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.fvBatchSize_l()   , 23.0, 0.0001));
   }
   {
      NamedParameterBundle npb{NamedParameterBundle::OperationMode::NotStrict};
      npb.insert(PropertyNames::NamedEntity::name                    , QString{"Default Volumes - explicit zero defaults"});
      npb.insert(PropertyNames::Equipment::kettleBoilSize_l          ,  0.0);
      npb.insert(PropertyNames::Equipment::fvBatchSize_l             ,  0.0);
      npb.insert(PropertyNames::Equipment::kettleVolume_l            , 40.0);
      npb.insert(PropertyNames::Equipment::fvVolume_l                , 30.0);
      Equipment const equipment{npb};
      QVERIFY(fuzzyComp(equipment.kettleVolume_l()  , 40.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.fvVolume_l()      , 30.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.kettleBoilSize_l(),  0.0, 0.0001));
      QVERIFY(fuzzyComp(equipment.fvBatchSize_l()   ,  0.0, 0.0001));
   }
   return;
}

void RecipeCalcTests::testMashTunHeatCapacity() {
   auto makeEquipment = [](QString const & name, double const mashTunVolume_l) {
      auto equipment = std::make_shared<Equipment>(name);
      equipment->setKettleVolume_l(35.0);
      equipment->setMashTunVolume_l(mashTunVolume_l);
      ObjectStoreWrapper::insert(equipment);
      return equipment;
   };
   auto makeRecipe = [](QString const & name, std::shared_ptr<Equipment> equipment) {
      auto recipe = std::make_shared<Recipe>(name);
      ObjectStoreWrapper::insert(recipe);
      if (equipment) {
         recipe->setEquipment(equipment);
      }
      auto mash = std::make_shared<Mash>(name + " mash");
      mash->setGrainTemp_c(18.0);
      ObjectStoreWrapper::insert(mash);
      recipe->setMash(mash);
      return recipe;
   };

   // A new Mash has no tun temperature, rather than a tun at 0°C
   {
      Mash const newMash{"New Mash"};
      QVERIFY2(!newMash.initialTunTemp_c(), "New Mash should not have a tun temperature");
   }

   // Mash tun with weight and specific heat on the equipment: these are what we use
   auto const withTunFigures = makeEquipment("Mash Tun With Figures", 40.0);
   withTunFigures->setMashTunWeight_kg(5.0);
   withTunFigures->setMashTunSpecificHeat_calGC(0.12);
   auto const recipeEquipmentFigures = makeRecipe("Tun heat capacity - equipment", withTunFigures);
   QVERIFY(fuzzyComp(recipeEquipmentFigures->mashTunHeatCapacity_kcalC(), 5.0 * 0.12, 0.0001));

   // Mash tun with no figures (or only one of them) on the equipment: tun is ignored
   auto const withoutTunFigures = makeEquipment("Mash Tun Without Figures", 40.0);
   auto const recipeNoFigures = makeRecipe("Tun heat capacity - none", withoutTunFigures);
   QVERIFY(fuzzyComp(recipeNoFigures->mashTunHeatCapacity_kcalC(), 0.0, 0.0001));
   auto const withTunWeightOnly = makeEquipment("Mash Tun With Weight Only", 40.0);
   withTunWeightOnly->setMashTunWeight_kg(5.0);
   auto const recipeWeightOnly = makeRecipe("Tun heat capacity - weight only", withTunWeightOnly);
   QVERIFY(fuzzyComp(recipeWeightOnly->mashTunHeatCapacity_kcalC(), 0.0, 0.0001));

   // No equipment: tun is ignored
   auto const recipeNoEquipment = makeRecipe("Tun heat capacity - no equipment", nullptr);
   QVERIFY(fuzzyComp(recipeNoEquipment->mashTunHeatCapacity_kcalC(), 0.0, 0.0001));

   //
   // No mash tun, so the mash happens in the kettle, where the strike water is heated: no allowance for the vessel.
   //
   auto const allInOne = makeEquipment("All-in-one For Tun Heat Capacity", 0.0);
   allInOne->setKettleWeight_kg(29.0);
   allInOne->setKettleSpecificHeat_calGC(0.12);
   QVERIFY(allInOne->mashesInKettle());
   QVERIFY(fuzzyComp(allInOne->mashVesselVolume_l(), 35.0, 0.0001));
   auto const recipeInKettle = makeRecipe("Tun heat capacity - kettle", allInOne);
   QVERIFY(fuzzyComp(recipeInKettle->mashTunHeatCapacity_kcalC(), 0.0, 0.0001));

   // Tun temperature: grain temperature unless set
   QVERIFY(fuzzyComp(recipeInKettle->mashTunTemp_c(), 18.0, 0.0001));
   recipeInKettle->mash()->setInitialTunTemp_c(25.0);
   QVERIFY(fuzzyComp(recipeInKettle->mashTunTemp_c(), 25.0, 0.0001));
   return;
}
void RecipeCalcTests::testWaterAlkalinity() {
   // 122 ppm HCO₃⁻ is (very nearly) 2 mEq/L
   Water water{"Alkalinity Test Water"};
   water.setBicarbonate_ppm(122.0);
   QVERIFY2(fuzzyComp(water.alkalinity_mEqPerL(), 2.0, 0.01), "Alkalinity not calculated from bicarbonate");

   // 30 ppm CO₃²⁻ adds (very nearly) 1 mEq/L, as carbonate has a valence of 2
   water.setCarbonate_ppm(30.0);
   QVERIFY2(fuzzyComp(water.alkalinity_mEqPerL(), 3.0, 0.01), "Carbonate not included in alkalinity");

   // If alkalinity is set, it takes precedence.  100 ppm as CaCO₃ is (very nearly) 2 mEq/L...
   water.setAlkalinity_ppm(100.0);
   water.setAlkalinityAsHCO3(false);
   QVERIFY2(fuzzyComp(water.alkalinity_mEqPerL(), 2.0, 0.01), "Alkalinity as CaCO3 not used");

   // ...and 61 ppm as HCO₃⁻ is (very nearly) 1 mEq/L
   water.setAlkalinity_ppm(61.0);
   water.setAlkalinityAsHCO3(true);
   QVERIFY2(fuzzyComp(water.alkalinity_mEqPerL(), 1.0, 0.01), "Alkalinity as HCO3 not used");
   return;
}
void RecipeCalcTests::testLateFermentableAdditions() {
   qDebug() << Q_FUNC_INFO << "Starting";

   struct RestoreIbuFormula {
      Ibu::Formula const saved = IbuMethods::formula;
      ~RestoreIbuFormula() { IbuMethods::formula = saved; }
   } restoreIbuFormula;
   // Tinseth, as it uses the boil gravity
   IbuMethods::formula = Ibu::Formula::Tinseth;

   // The fixtures need to be in the object store for additions to refer to them (by ID), but other tests might already
   // have put them there
   if (this->pimpl->m_twoRow->key() <= 0) {
      ObjectStoreWrapper::insert(this->pimpl->m_twoRow);
   }
   if (this->pimpl->m_cascade_4pct->key() <= 0) {
      ObjectStoreWrapper::insert(this->pimpl->m_cascade_4pct);
   }

   //
   // A recipe with some grain in the mash, a standard 60 minute boil (ramp-up, boil proper, cool-down) and a 60 minute
   // hop addition.
   //
   auto recipe = std::make_shared<Recipe>("Late Fermentable Additions Test");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setBrewhouseEfficiency_pct(70.0);
   recipe->setEquipment(this->pimpl->m_equipFiveGalNoLoss);
   auto grain = std::make_shared<RecipeAdditionFermentable>("Two Row");
   grain->setFermentable(this->pimpl->m_twoRow.get());
   grain->setStage(RecipeAddition::Stage::Mash);
   grain->setQuantity(4.5);
   grain->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(grain);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(25.0);
   boil->setBoilTime_mins(60.0); // This also ensures the standard profile
   QCOMPARE(boil->boilSteps().size(), 3);
   auto hops = std::make_shared<RecipeAdditionHop>("Boil 60");
   hops->setHop(this->pimpl->m_cascade_4pct.get());
   hops->setStage(RecipeAddition::Stage::Boil);
   hops->setStep(2);
   hops->setAddAtTime_mins(60.0);
   hops->setQuantity(0.030);
   hops->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(hops);
   recipe->recalcAll();

   double const baseBoilGrav = recipe->boilGrav();
   double const baseIbu      = recipe->IBU();
   qDebug() << Q_FUNC_INFO << "Base boil gravity" << baseBoilGrav << ", IBU" << baseIbu;
   QVERIFY(baseBoilGrav > 1.010);
   QVERIFY(baseIbu > 1.0);

   //
   // Now add a fermentable that is not in the wort during the boil proper.  It should not change the boil gravity, and
   // therefore not change the IBUs.  See https://github.com/Brewtarget/brewtarget/issues/438
   //
   auto lateAddition = std::make_shared<RecipeAdditionFermentable>("Late Two Row");
   lateAddition->setFermentable(this->pimpl->m_twoRow.get());
   lateAddition->setStage(RecipeAddition::Stage::Fermentation);
   lateAddition->setQuantity(1.0);
   lateAddition->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(lateAddition);

   auto checkUnchanged = [&](char const * const description) {
      recipe->recalcAll();
      qDebug() <<
         Q_FUNC_INFO << description << ": boil gravity" << recipe->boilGrav() << ", IBU" << recipe->IBU();
      QVERIFY2(fuzzyComp(recipe->boilGrav(), baseBoilGrav, 0.0001), description);
      QVERIFY2(fuzzyComp(recipe->IBU()     , baseIbu     , 0.0001), description);
      return;
   };
   checkUnchanged("Fermentation addition");

   lateAddition->setStage(RecipeAddition::Stage::Packaging);
   checkUnchanged("Packaging addition");

   // Step 3 is the cool-down after the boil proper (ie a flameout addition)
   lateAddition->setStage(RecipeAddition::Stage::Boil);
   lateAddition->setStep(3);
   checkUnchanged("Post-boil addition");

   //
   // But, if the same fermentable is added during the boil proper, it raises the gravity the hops see, which lowers the
   // IBUs.  If it's added part-way through the boil proper, it's not in the pre-boil gravity (which is what boilGrav
   // gives us).  If it's added at the start of the boil proper, it is, and it lowers the IBUs more (because the hops are
   // in the higher gravity wort for longer).
   //
   lateAddition->setStep(2);
   lateAddition->setAddAtTime_mins(15.0);
   recipe->recalcAll();
   double const partWayIbu = recipe->IBU();
   qDebug() <<
      Q_FUNC_INFO << "Boil addition at 15 mins: boil gravity" << recipe->boilGrav() << ", IBU" << partWayIbu;
   QVERIFY(fuzzyComp(recipe->boilGrav(), baseBoilGrav, 0.0001));
   QVERIFY(partWayIbu < baseIbu);

   lateAddition->setAddAtTime_mins(60.0);
   recipe->recalcAll();
   qDebug() <<
      Q_FUNC_INFO << "Boil addition at 60 mins: boil gravity" << recipe->boilGrav() << ", IBU" << recipe->IBU();
   QVERIFY(recipe->boilGrav() > baseBoilGrav + 0.001);
   QVERIFY(recipe->IBU() < partWayIbu);
   return;
}

void RecipeCalcTests::testTimeWeightedBoilGravity() {
   qDebug() << Q_FUNC_INFO << "Starting";

   struct RestoreIbuFormula {
      Ibu::Formula const saved = IbuMethods::formula;
      ~RestoreIbuFormula() { IbuMethods::formula = saved; }
   } restoreIbuFormula;
   IbuMethods::formula = Ibu::Formula::Tinseth;

   if (this->pimpl->m_twoRow->key() <= 0) {
      ObjectStoreWrapper::insert(this->pimpl->m_twoRow);
   }
   if (this->pimpl->m_cascade_4pct->key() <= 0) {
      ObjectStoreWrapper::insert(this->pimpl->m_cascade_4pct);
   }

   //
   // A recipe with some grain in the mash, a standard 60 minute boil (ramp-up, boil proper, cool-down), and two hop
   // additions, at 60 and 10 minutes before flameout.
   //
   auto recipe = std::make_shared<Recipe>("Time-Weighted Boil Gravity Test");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setBrewhouseEfficiency_pct(70.0);
   recipe->setEquipment(this->pimpl->m_equipFiveGalNoLoss);
   auto grain = std::make_shared<RecipeAdditionFermentable>("Two Row");
   grain->setFermentable(this->pimpl->m_twoRow.get());
   grain->setStage(RecipeAddition::Stage::Mash);
   grain->setQuantity(4.0);
   grain->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(grain);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(25.0);
   boil->setBoilTime_mins(60.0); // This also ensures the standard profile
   QCOMPARE(boil->boilSteps().size(), 3);
   auto makeHopAddition = [&](char const * const name, double const addAtTime_mins) {
      auto addition = std::make_shared<RecipeAdditionHop>(name);
      addition->setHop(this->pimpl->m_cascade_4pct.get());
      addition->setStage(RecipeAddition::Stage::Boil);
      addition->setStep(2);
      addition->setAddAtTime_mins(addAtTime_mins);
      addition->setQuantity(0.025);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      recipe->addAddition(addition);
      return addition;
   };
   auto const boil60 = makeHopAddition("Boil 60", 60.0);
   auto const boil10 = makeHopAddition("Boil 10", 10.0);

   struct Results {
      double boilGrav;
      double ibu60;
      double ibu10;
   };
   auto results = [&](char const * const description) {
      recipe->recalcAll();
      Results const ret{recipe->boilGrav(),
                        recipe->ibuFromHopAddition(*boil60),
                        recipe->ibuFromHopAddition(*boil10)};
      qDebug() <<
         Q_FUNC_INFO << description << ": boil gravity" << ret.boilGrav << ", IBUs from 60 min addition" <<
         ret.ibu60 << ", IBUs from 10 min addition" << ret.ibu10;
      return ret;
   };

   //
   // With no evaporation, the gravity is the same throughout the boil, so the ratio of IBUs from the two additions is
   // just the ratio of Tinseth's boil time factors.  With evaporation, the later addition sees higher gravity wort,
   // and so gets proportionally fewer IBUs.
   //
   double const tinsethTimeFactorRatio = (1.0 - std::exp(-0.04 * 10.0)) / (1.0 - std::exp(-0.04 * 60.0));
   boil->setPreBoilSize_l(std::nullopt);
   auto const noEvaporation = results("No evaporation");
   QVERIFY(fuzzyComp(noEvaporation.ibu10 / noEvaporation.ibu60, tinsethTimeFactorRatio, 0.0001));

   boil->setPreBoilSize_l(25.0);
   auto const base = results("No extra fermentable");
   QVERIFY2(recipe->postBoilVolume_l() < 25.0, "Test assumes some evaporation during the boil");
   QVERIFY(base.ibu10 / base.ibu60 < tinsethTimeFactorRatio * 0.999);

   //
   // Add a fermentable 15 minutes before flameout.  It's not in the pre-boil gravity, and it doesn't affect the 10
   // minute addition any differently than if it had been added at the start of the boil, as the 10 minute addition sees
   // the same wort either way.  But the 60 minute addition gets more IBUs than if the extra fermentable had been there
   // for the whole boil.
   //
   auto extra = std::make_shared<RecipeAdditionFermentable>("Extra Two Row");
   extra->setFermentable(this->pimpl->m_twoRow.get());
   extra->setStage(RecipeAddition::Stage::Boil);
   extra->setStep(2);
   extra->setAddAtTime_mins(15.0);
   extra->setQuantity(1.0);
   extra->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(extra);
   auto const partWay = results("Extra fermentable 15 mins before flameout");

   extra->setAddAtTime_mins(60.0);
   auto const atStart = results("Extra fermentable at start of boil");

   QVERIFY(fuzzyComp(partWay.boilGrav, base.boilGrav, 0.0001));
   QVERIFY(atStart.boilGrav > base.boilGrav + 0.001);

   QVERIFY(fuzzyComp(partWay.ibu10, atStart.ibu10, 0.0001));
   QVERIFY(partWay.ibu10 < base.ibu10);

   QVERIFY(atStart.ibu60 < partWay.ibu60);
   QVERIFY(partWay.ibu60 < base.ibu60);
   return;
}

void RecipeCalcTests::testRecipeSnapshot() {
   qDebug() << Q_FUNC_INFO << "Starting";

   struct RestoreIbuFormula {
      Ibu::Formula const saved = IbuMethods::formula;
      ~RestoreIbuFormula() { IbuMethods::formula = saved; }
   } restoreIbuFormula;
   // Use a formula that gives IBUs for post-boil additions, so that every hop addition contributes
   IbuMethods::formula = Ibu::Formula::mIbu;

   // We'll turn automatic versioning on later in the test, but don't want it on for the first part
   bool const savedVersioning = RecipeUtils::getAutomaticVersioningEnabled();
   RecipeUtils::setAutomaticVersioningEnabled(false);
   auto restoreVersioning = qScopeGuard([savedVersioning]() {
      RecipeUtils::setAutomaticVersioningEnabled(savedVersioning);
   });

   // The fixtures need to be in the object store for additions to refer to them (by ID), but other tests might already
   // have put them there
   if (this->pimpl->m_twoRow->key() <= 0) {
      ObjectStoreWrapper::insert(this->pimpl->m_twoRow);
   }
   if (this->pimpl->m_cascade_4pct->key() <= 0) {
      ObjectStoreWrapper::insert(this->pimpl->m_cascade_4pct);
   }

   //
   // A recipe with some grain, a standard 60 minute boil (pre-boil, boil proper, post-boil) and hop additions in each
   // step of the boil.  It's the first wort addition (ie in the pre-boil step) that used to cause a crash when copying
   // the recipe.
   //
   auto recipe = std::make_shared<Recipe>("Snapshot Test");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setBrewhouseEfficiency_pct(70.0);
   recipe->setEquipment(this->pimpl->m_equipFiveGalNoLoss);
   auto grain = std::make_shared<RecipeAdditionFermentable>("Two Row");
   grain->setFermentable(this->pimpl->m_twoRow.get());
   grain->setStage(RecipeAddition::Stage::Mash);
   grain->setQuantity(4.5);
   grain->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(grain);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(25.0);
   boil->setBoilTime_mins(60.0); // This also ensures the standard profile
   auto const boilSteps = boil->boilSteps();
   QCOMPARE(boilSteps.size(), 3);
   boilSteps[2]->setStepTime_mins(30.0);

   auto makeHopAddition = [&](QString const & name, int const step, std::optional<double> const addAtTime_mins) {
      auto addition = std::make_shared<RecipeAdditionHop>(name);
      addition->setHop(this->pimpl->m_cascade_4pct.get());
      addition->setStage(RecipeAddition::Stage::Boil);
      addition->setStep(step);
      addition->setAddAtTime_mins(addAtTime_mins);
      addition->setQuantity(0.020);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      return recipe->addAddition(addition);
   };
   makeHopAddition("First wort"  , 1, std::nullopt);
   makeHopAddition("Boil 60"     , 2, 60.0        );
   makeHopAddition("Boil 15"     , 2, 15.0        );
   makeHopAddition("Whirlpool 20", 3, 20.0        );
   recipe->recalcAll();

   //
   // NB: Recipe::addAddition renames additions, so we identify them by step and time
   //
   auto findHopAddition = [](Recipe const & rec, int const step, double const addAtTime_mins) {
      std::shared_ptr<RecipeAdditionHop> result;
      for (auto const & addition : rec.hopAdditions()) {
         if (addition->step() == step &&
             addition->addAtTime_mins() &&
             fuzzyComp(*addition->addAtTime_mins(), addAtTime_mins, 0.001)) {
            result = addition;
         }
      }
      return result;
   };

   //
   // Records the calculated values we care about, so we can compare them between recipes
   //
   struct CalculatedValues {
      double og;
      double fg;
      double boilGrav;
      double ibu;
      double color_srm;
      double abv_pct;
   };
   auto calculatedValues = [](Recipe const & rec) {
      return CalculatedValues{
         .og        = rec.og       (),
         .fg        = rec.fg       (),
         .boilGrav  = rec.boilGrav (),
         .ibu       = rec.IBU      (),
         .color_srm = rec.color_srm(),
         .abv_pct   = rec.ABV_pct  (),
      };
   };
   auto sameCalculatedValues = [](CalculatedValues const & lhs, CalculatedValues const & rhs) {
      return fuzzyComp(lhs.og       , rhs.og       , 0.0001) &&
             fuzzyComp(lhs.fg       , rhs.fg       , 0.0001) &&
             fuzzyComp(lhs.boilGrav , rhs.boilGrav , 0.0001) &&
             fuzzyComp(lhs.ibu      , rhs.ibu      , 0.001 ) &&
             fuzzyComp(lhs.color_srm, rhs.color_srm, 0.001 ) &&
             fuzzyComp(lhs.abv_pct  , rhs.abv_pct  , 0.001 );
   };
   auto describe = [](CalculatedValues const & values) {
      return QString("OG %1, FG %2, boil gravity %3, IBU %4, color %5 SRM, ABV %6%").arg(
         values.og).arg(values.fg).arg(values.boilGrav).arg(values.ibu).arg(values.color_srm).arg(values.abv_pct);
   };

   CalculatedValues const originalValues = calculatedValues(*recipe);
   qDebug() << Q_FUNC_INFO << "Original:" << describe(originalValues);
   QVERIFY(originalValues.og  > 1.010);
   QVERIFY(originalValues.ibu > 1.0  );

   QList<int> originalHopAdditionIds;
   int numFirstWort = 0;
   int numAroma     = 0;
   for (auto const & addition : recipe->hopAdditions()) {
      originalHopAdditionIds.append(addition->key());
      if (addition->isFirstWort()) { ++numFirstWort; }
      if (addition->isAroma    ()) { ++numAroma    ; }
   }
   QCOMPARE(originalHopAdditionIds.size(), 4);
   QCOMPARE(numFirstWort, 1);
   QCOMPARE(numAroma    , 1);
   QCOMPARE(recipe->fermentableAdditions().size(), 1);

   //
   // Copy the recipe, the same way as RecipeTreeModel::spawnRecipe does.  The copy constructor does calculations
   // (including IBUs) at a point where the copy does not yet have an ID, and so neither do the copy's additions know
   // which recipe they are in.  This used to crash.
   //
   auto snapshot = std::make_shared<Recipe>(*recipe);
   QVERIFY2(snapshot->key() <= 0, "Copy should not have an ID until it is stored");

   // Additions are deep-copied, and the copies are already in the object store...
   QCOMPARE(snapshot->hopAdditions        ().size(), 4);
   QCOMPARE(snapshot->fermentableAdditions().size(), 1);
   for (auto const & addition : snapshot->hopAdditions()) {
      QVERIFY(addition->key() > 0);
      QVERIFY2(!originalHopAdditionIds.contains(addition->key()), "Copy shares hop addition with original");
   }
   // ...and the copy's calculated values are the same as the original's
   CalculatedValues const unstoredSnapshotValues = calculatedValues(*snapshot);
   qDebug() << Q_FUNC_INFO << "Unstored snapshot:" << describe(unstoredSnapshotValues);
   QVERIFY2(sameCalculatedValues(unstoredSnapshotValues, originalValues),
            "Calculated values of unstored copy differ from original");

   //
   // Store the copy.  Its additions should now know which recipe they belong to.
   //
   ObjectStoreWrapper::insert(snapshot);
   QVERIFY(snapshot->key() > 0);
   QVERIFY(snapshot->key() != recipe->key());
   numFirstWort = 0;
   numAroma     = 0;
   for (auto const & addition : snapshot->hopAdditions()) {
      QCOMPARE(addition->recipeId(), snapshot->key());
      if (addition->isFirstWort()) { ++numFirstWort; }
      if (addition->isAroma    ()) { ++numAroma    ; }
   }
   QCOMPARE(numFirstWort, 1);
   QCOMPARE(numAroma    , 1);
   for (auto const & addition : snapshot->fermentableAdditions()) {
      QCOMPARE(addition->recipeId(), snapshot->key());
   }
   // The original still has its own additions
   QCOMPARE(recipe->hopAdditions        ().size(), 4);
   QCOMPARE(recipe->fermentableAdditions().size(), 1);
   for (auto const & addition : recipe->hopAdditions()) {
      QCOMPARE(addition->recipeId(), recipe->key());
      QVERIFY(originalHopAdditionIds.contains(addition->key()));
   }

   // Boil and equipment are shared, not copied
   QCOMPARE(snapshot->getBoilId     (), recipe->getBoilId     ());
   QCOMPARE(snapshot->getEquipmentId(), recipe->getEquipmentId());

   CalculatedValues const storedSnapshotValues = calculatedValues(*snapshot);
   qDebug() << Q_FUNC_INFO << "Stored snapshot:" << describe(storedSnapshotValues);
   QVERIFY2(sameCalculatedValues(storedSnapshotValues, originalValues),
            "Calculated values of stored copy differ from original");

   //
   // Now make the original the ancestor of the copy, again as RecipeTreeModel::spawnRecipe does
   //
   snapshot->setAncestor(*recipe);
   QVERIFY(recipe->locked());
   QVERIFY(recipe->hasDescendants());
   QVERIFY(!snapshot->locked());
   QVERIFY(snapshot->hasAncestors());
   QCOMPARE(snapshot->ancestors().size(), 1);
   QCOMPARE(snapshot->ancestors().first()->key(), recipe->key());
   QCOMPARE(RecipeUtils::deletionWarning(*recipe  ), "");
   QCOMPARE(RecipeUtils::deletionWarning(*snapshot), "Deleting this recipe also deletes 1 snapshot(s).");

   //
   // Changing the copy (ie the new version) should not affect the original (ie the snapshot of how it was)
   //
   auto const snapshotBoil60 = findHopAddition(*snapshot, 2, 60.0);
   QVERIFY(snapshotBoil60);
   snapshotBoil60->setQuantity(0.040);
   snapshot->recalcAll();
   recipe  ->recalcAll();
   qDebug() <<
      Q_FUNC_INFO << "After change to copy: original IBU" << recipe->IBU() << ", copy IBU" << snapshot->IBU();
   QVERIFY2(snapshot->IBU() > originalValues.ibu + 1.0, "Change to copy did not change its IBUs");
   QVERIFY2(sameCalculatedValues(calculatedValues(*recipe), originalValues), "Change to copy changed original");
   auto const originalBoil60 = findHopAddition(*recipe, 2, 60.0);
   QVERIFY(originalBoil60);
   QVERIFY(fuzzyComp(originalBoil60->quantity(), 0.020, 0.0001));

   //
   // Now do the same via automatic versioning: brew the (new version of the) recipe, then change it.  This should
   // give it a further ancestor, which has the recipe as it was before the change, and which gets the brew log.  (See
   // also DatabaseTests::testAutomaticVersioning.)
   //
   RecipeUtils::setAutomaticVersioningEnabled(true);
   CalculatedValues const beforeVersioningValues = calculatedValues(*snapshot);
   auto brewLog = std::make_shared<BrewLog>(*snapshot);
   brewLog->populateNote(snapshot.get());
   ObjectStoreWrapper::insert(brewLog);
   QCOMPARE(snapshot->brewLogs().size(), 1);

   auto const snapshotFirstWort = [&]() {
      for (auto const & addition : snapshot->hopAdditions()) {
         if (addition->isFirstWort()) {
            return addition;
         }
      }
      return std::shared_ptr<RecipeAdditionHop>{};
   }();
   QVERIFY(snapshotFirstWort);
   // Changing the first wort addition makes the copy constructor (which is where we used to crash) do its
   // calculations with a first wort addition
   snapshotFirstWort->setQuantity(0.030);
   QCOMPARE(snapshot->ancestors().size(), 2);
   std::shared_ptr<Recipe> const autoVersion = snapshot->ancestors().first();
   QVERIFY(autoVersion->key() != recipe->key());
   QVERIFY(autoVersion->key() != snapshot->key());
   QCOMPARE(snapshot->ancestors().last()->key(), recipe->key());
   QVERIFY(autoVersion->locked());
   QVERIFY(snapshot->brewLogs().isEmpty());
   QCOMPARE(autoVersion->brewLogs().size(), 1);
   QCOMPARE(autoVersion->brewLogs().first()->key(), brewLog->key());
   // Whether or not a brew log belongs to a snapshot, the user should know that it will be deleted
   QCOMPARE(RecipeUtils::deletionWarning(*recipe     ), "");
   QCOMPARE(RecipeUtils::deletionWarning(*autoVersion), "Deleting this recipe also deletes 1 snapshot(s) and 1 brew log(s).");
   QCOMPARE(RecipeUtils::deletionWarning(*snapshot   ), "Deleting this recipe also deletes 2 snapshot(s) and 1 brew log(s).");
   auto const otherRecipe = std::make_shared<Recipe>("Without snapshots");
   QCOMPARE(RecipeUtils::folderDeletionWarning({}), "");
   QCOMPARE(RecipeUtils::folderDeletionWarning({otherRecipe}), "Deleting this folder also deletes 1 recipe(s).");
   QCOMPARE(RecipeUtils::folderDeletionWarning({otherRecipe, snapshot}),
            "Deleting this folder also deletes 2 recipe(s), 2 snapshot(s) and 1 brew log(s).");

   //
   // CommonContextMenuHelper::isDeletable is where we decide whether something can be deleted on its own.  Both the
   // Delete controls (which grey out when it says no) and the folder checks below rely on it.
   //
   QVERIFY(recipe->locked());
   QVERIFY(!snapshot->locked());
   QVERIFY(!CommonContextMenuHelper::isDeletable(*recipe     ));
   QVERIFY( CommonContextMenuHelper::isDeletable(*snapshot   ));
   QVERIFY( CommonContextMenuHelper::isDeletable(*otherRecipe));

   //
   // Deleting a folder deletes everything in it, so we should refuse if any of that is locked or used in a recipe
   //
   QCOMPARE(RecipeTreeView::folderDeletionBlockers({}                        ), "");
   QCOMPARE(RecipeTreeView::folderDeletionBlockers({snapshot, otherRecipe}   ), "");
   QCOMPARE(RecipeTreeView::folderDeletionBlockers({snapshot, recipe}        ),
            "Cannot delete this folder, as the following cannot be deleted:\n\nLocked: Snapshot Test");

   // A hop in a folder can't be deleted either, if it's used in a recipe
   QVERIFY(this->pimpl->m_cascade_4pct->numRecipesUsedIn() > 0);
   auto unusedHop = std::make_shared<Hop>("Not used in any recipe");
   ObjectStoreWrapper::insert(unusedHop);
   QVERIFY(!CommonContextMenuHelper::isDeletable(*this->pimpl->m_cascade_4pct));
   QVERIFY( CommonContextMenuHelper::isDeletable(*unusedHop                  ));
   QCOMPARE(HopTreeView::folderDeletionBlockers({unusedHop}), "");
   QCOMPARE(HopTreeView::folderDeletionBlockers({unusedHop, this->pimpl->m_cascade_4pct}),
            "Cannot delete this folder, as the following cannot be deleted:\n\nUsed in recipes: Cascade 4pct");
   ObjectStoreWrapper::softDelete(*unusedHop);
   QCOMPARE(autoVersion->hopAdditions().size(), 4);
   for (auto const & addition : autoVersion->hopAdditions()) {
      QCOMPARE(addition->recipeId(), autoVersion->key());
   }

   // The automatic version has the recipe as it was before the change
   CalculatedValues const autoVersionValues = calculatedValues(*autoVersion);
   qDebug() << Q_FUNC_INFO << "Automatic version:" << describe(autoVersionValues);
   QVERIFY2(sameCalculatedValues(autoVersionValues, beforeVersioningValues),
            "Calculated values of automatic version differ from recipe before change");
   snapshot->recalcAll();
   QVERIFY2(snapshot->IBU() > beforeVersioningValues.ibu, "Change to first wort addition did not change IBUs");

   return;
}

void RecipeCalcTests::testKettleGravityAveragingInterval_data() {
   QTest::addColumn<double>("minutesBeforeFlameout");
   QTest::addColumn<double>("boilTime_mins");
   QTest::addColumn<double>("expected_mins");

   constexpr double week_mins = 7.0 * 24.0 * 60.0;

   QTest::newRow("negative addition")     << -15.0                  <<  60.0 <<  0.0;
   QTest::newRow("negative boil")         <<  15.0                  << -60.0 <<  0.0;
   QTest::newRow("both negative")         <<  -1.0                  <<  -1.0 <<  0.0;
   QTest::newRow("zero addition")         <<   0.0                  <<  60.0 <<  0.0;
   QTest::newRow("zero boil")             <<  15.0                  <<   0.0 <<  0.0;
   QTest::newRow("both zero")             <<   0.0                  <<   0.0 <<  0.0;
   QTest::newRow("shorter than the boil") <<  15.0                  <<  60.0 << 15.0;
   QTest::newRow("equal to the boil")     <<  60.0                  <<  60.0 << 60.0;
   QTest::newRow("longer than the boil")  <<  90.0                  <<  60.0 << 60.0;
   QTest::newRow("fraction of a minute")  <<   0.05                 <<  60.0 <<  0.05;
   QTest::newRow("one week")              << week_mins              <<  60.0 << 60.0;
   QTest::newRow("1.2847 weeks")          << (1.2847 * week_mins)   <<  60.0 << 60.0;
   QTest::newRow("1287 weeks")            << (1287.0 * week_mins)   <<  60.0 << 60.0;
   QTest::newRow("not a number")          << std::numeric_limits<double>::quiet_NaN() << 60.0 << 0.0;
   QTest::newRow("boil not a number")     << 15.0 << std::numeric_limits<double>::quiet_NaN() << 0.0;
   QTest::newRow("positive infinity")     << std::numeric_limits<double>::infinity()  << 60.0 << 60.0;
   QTest::newRow("negative infinity")     << -std::numeric_limits<double>::infinity() << 60.0 << 0.0;
   return;
}

void RecipeCalcTests::testKettleGravityAveragingInterval() {
   QFETCH(double, minutesBeforeFlameout);
   QFETCH(double, boilTime_mins);
   QFETCH(double, expected_mins);

   auto recipe = std::make_shared<Recipe>(QString{"Boil cap %1"}.arg(QTest::currentDataTag()));
   ObjectStoreWrapper::insert(recipe);
   auto boil = std::make_shared<Boil>("Boil for addition cap");
   boil->setBoilTime_mins(boilTime_mins);
   ObjectStoreWrapper::insert(boil);
   recipe->setBoil(boil);
   auto hop = std::make_shared<Hop>("Hop for addition cap");
   ObjectStoreWrapper::insert(hop);

   //
   // Some of the boil times here are deliberately things that should never happen (eg negative, or not a number), and
   // that are not valid in dotBeer or BeerJSON.  So we don't want to leave them lying around for SerializationTests,
   // which, if we are running all the tests in one go, will export everything in the database and check it can be read
   // back in.
   //
   auto cleanup = qScopeGuard([&]() {
      // Recipe needs to go first, as it refers to the other two
      ObjectStoreWrapper::hardDelete(*recipe);
      ObjectStoreWrapper::hardDelete(*boil);
      ObjectStoreWrapper::hardDelete(*hop);
      return;
   });

   auto addition = std::make_shared<RecipeAdditionHop>("Capped hop addition");
   addition->setHop(hop.get());
   addition->setStage(RecipeAddition::Stage::Boil);
   addition->setQuantity(0.020);
   addition->setMeasure(Measurement::PhysicalQuantity::Mass);
   addition->setAddAtTime_mins(minutesBeforeFlameout);
   recipe->addAddition(addition);

   auto const timing = recipe->boilAdditionTiming(*addition);
   QVERIFY(!timing.postBoil);
   QCOMPARE(timing.boilProper_mins, expected_mins);
   return;
}

void RecipeCalcTests::testAdditionStepsFollowStepChanges() {
   //
   // First, the mapping on its own
   //
   {
      auto a = std::make_shared<int>(1);
      auto b = std::make_shared<int>(2);
      auto c = std::make_shared<int>(3);
      auto d = std::make_shared<int>(4);
      using Positions = QVector<std::optional<int>>;
      // Appending moves nothing
      QCOMPARE(OwnedSetHelper::oldToNewPositions<int>({a, b, c}, {a, b, c, d}), Positions{});
      // Swap
      QCOMPARE(OwnedSetHelper::oldToNewPositions<int>({a, b, c}, {b, a, c}), (Positions{2, 1, 3}));
      // Insert at the start
      QCOMPARE(OwnedSetHelper::oldToNewPositions<int>({a, b, c}, {d, a, b, c}), (Positions{2, 3, 4}));
      // Delete from the middle: things on the deleted step move to the next one
      QCOMPARE(OwnedSetHelper::oldToNewPositions<int>({a, b, c, d}, {a, c, d}), (Positions{1, 2, 2, 3}));
      // Delete the last step: things on it move to the new last step
      QCOMPARE(OwnedSetHelper::oldToNewPositions<int>({a, b, c}, {a, b}), (Positions{1, 2, 2}));
      QCOMPARE(OwnedSetHelper::oldToNewPositions<int>({a, b, c, d}, {a, b, c}), (Positions{1, 2, 3, 3}));
      QCOMPARE(OwnedSetHelper::oldToNewPositions<int>({a, b, c, d}, {b, c}), (Positions{1, 1, 2, 2}));
      // Replace a step: things on it stay at the same position
      QCOMPARE(OwnedSetHelper::oldToNewPositions<int>({a, b, c}, {a, d, c}), Positions{});
      // Replace everything: keep the same positions, as far as possible
      QCOMPARE(OwnedSetHelper::oldToNewPositions<int>({a, b, c}, {d}), (Positions{1, 1, 1}));
      // Delete everything
      QCOMPARE(OwnedSetHelper::oldToNewPositions<int>({a, b}, {}), (Positions{std::nullopt, std::nullopt}));
   }

   //
   // Now a real mash
   //
   auto recipe = std::make_shared<Recipe>("Addition Steps Follow Step Changes");
   ObjectStoreWrapper::insert(recipe);
   auto mash = std::make_shared<Mash>("Mash For Step Renumbering");
   ObjectStoreWrapper::insert(mash);
   recipe->setMash(mash);
   auto const makeStep = [&](QString const & name) {
      auto step = std::make_shared<MashStep>(name);
      step->setStartTemp_c(65.0);
      step->setStepTime_mins(20.0);
      return mash->add(step);
   };
   auto const step1 = makeStep("Step 1");
   auto const step2 = makeStep("Step 2");
   auto const step3 = makeStep("Step 3");

   auto const makeAddition = [&](QString const & name, int const step) {
      // Mash hops are a bit unusual, but they are a perfectly valid sort of mash addition
      auto addition = std::make_shared<RecipeAdditionHop>(name);
      addition->setHop(this->pimpl->m_cascade_4pct.get());
      addition->setStage(RecipeAddition::Stage::Mash);
      addition->setStep(step);
      addition->setQuantity(0.010);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      return recipe->addAddition(addition);
   };
   auto const onStep1 = makeAddition("On step 1", 1);
   auto const onStep2 = makeAddition("On step 2", 2);
   auto const onStep3 = makeAddition("On step 3", 3);
   auto const steps = [&]() {
      return std::tuple{onStep1->step(), onStep2->step(), onStep3->step()};
   };

   // Swap steps 1 and 2
   mash->swapOrder(*step1, *step2);
   QCOMPARE(steps(), (std::tuple{std::optional<int>{2}, std::optional<int>{1}, std::optional<int>{3}}));

   // Insert a new first step
   auto const newFirst = std::make_shared<MashStep>("New first step");
   newFirst->setStartTemp_c(50.0);
   newFirst->setStepTime_mins(10.0);
   mash->insert(newFirst, 1);
   QCOMPARE(steps(), (std::tuple{std::optional<int>{3}, std::optional<int>{2}, std::optional<int>{4}}));

   // Delete the original step 2 (now at position 2), so the addition on it moves to the step after it
   mash->remove(step2);
   QCOMPARE(steps(), (std::tuple{std::optional<int>{2}, std::optional<int>{2}, std::optional<int>{3}}));

   // Delete everything
   mash->removeAllSteps();
   QCOMPARE(steps(), (std::tuple{std::optional<int>{}, std::optional<int>{}, std::optional<int>{}}));

   return;
}

void RecipeCalcTests::testMosherBurchInterpolation_data() {
   QTest::addColumn<int   >("formula"       );
   QTest::addColumn<bool  >("pellets"       );
   QTest::addColumn<double>("minutes"       );
   QTest::addColumn<double>("gravity"       );
   QTest::addColumn<double>("expected_pct"  );

   auto addMosher = [](char const * name, double const minutes, double const gravity,
                       double const whole_pct, double const pellet_pct) {
      QTest::newRow(qPrintable(QString{"Mosher whole: %1"}.arg(name)))
         << static_cast<int>(Ibu::Formula::Mosher) << false << minutes << gravity << whole_pct;
      QTest::newRow(qPrintable(QString{"Mosher pellet: %1"}.arg(name)))
         << static_cast<int>(Ibu::Formula::Mosher) << true  << minutes << gravity << pellet_pct;
   };

   // 60-90 minutes, 1.070-1.080: four distinct corners.  Whole: 21, 20 / 25, 23.  Pellet: 26, 25 / 31, 29.
   addMosher("off-center, one quarter time, three quarters gravity", 67.5, 1.0775, 21.0625, 26.3125);
   addMosher("off-center, three quarters time, one quarter gravity", 82.5, 1.0725, 23.5625, 29.3125);

   // Between 0 and 5 minutes and between two gravity columns
   addMosher("early boil, interpolated gravity", 1.25, 1.0875, 0.75, 0.8125);
   addMosher("early boil, low gravity",          1.25, 1.0200, 1.25, 1.50  );
   addMosher("early boil, high gravity",         1.25, 1.1000, 0.75, 0.75  );

   // One or both inputs outside the table
   addMosher("long boil, high gravity",          120.0, 1.1000, 21.0, 27.0);
   addMosher("long boil, low gravity",           120.0, 1.0200, 28.0, 35.0);
   addMosher("long boil, interpolated gravity",  120.0, 1.0775, 23.5, 29.5);
   addMosher("interpolated time, low gravity",    18.75, 1.0200, 13.25, 16.75);
   addMosher("interpolated time, high gravity",   18.75, 1.1000, 10.0,  12.25);
   addMosher("negative time",                    -5.0, 1.0500,  0.0,  0.0);
   addMosher("negative time, low gravity",       -5.0, 1.0200,  0.0,  0.0);
   addMosher("negative time, high gravity",      -5.0, 1.1000,  0.0,  0.0);

   struct BurchCase {
      char const * name;
      double       minutes;
      double       gravity;
      double       expected_pct;
   };
   for (auto const & testCase : {BurchCase{"negative time",             -5.0,    1.050,  5.0},
                                 BurchCase{"just below 15 minutes",     14.9999, 1.020,  5.0},
                                 BurchCase{"15 minutes",                15.0,    1.100, 10.0},
                                 BurchCase{"just below 45 minutes",     44.9999, 1.020, 10.0},
                                 BurchCase{"45 minutes",                45.0,    1.100, 29.0},
                                 BurchCase{"very long boil",           500.0,    1.100, 29.0}}) {
      QTest::newRow(qPrintable(QString{"Burch: %1"}.arg(testCase.name)))
         << static_cast<int>(Ibu::Formula::Burch) << false
         << testCase.minutes << testCase.gravity << testCase.expected_pct;
   }

   //
   // Reproducible random samples in every cell of both grids, including the initial ramp from 0 to 5 minutes.
   // The expected value is the weighted sum of the four corners.
   //
   std::array<double, 7> constexpr times{0.0, 5.0, 15.0, 30.0, 45.0, 60.0, 90.0};
   std::array<double, 7> constexpr gravities{1.030, 1.040, 1.050, 1.060, 1.070, 1.080, 1.090};
   double constexpr whole[7][7] = {
      { 0,  0,  0,  0,  0,  0,  0},
      { 5,  5,  4,  4,  3,  3,  3},
      {12, 12, 11, 11, 11, 10,  9},
      {17, 17, 16, 16, 15, 15, 13},
      {21, 21, 20, 19, 18, 17, 16},
      {24, 23, 23, 22, 21, 20, 18},
      {28, 27, 26, 26, 25, 23, 21},
   };
   double constexpr pellet[7][7] = {
      { 0,  0,  0,  0,  0,  0,  0},
      { 6,  6,  5,  5,  4,  4,  3},
      {15, 15, 14, 14, 13, 13, 11},
      {22, 21, 21, 20, 19, 18, 16},
      {26, 26, 25, 24, 23, 22, 21},
      {29, 28, 28, 27, 26, 25, 23},
      {35, 34, 33, 32, 31, 29, 27},
   };
   QRandomGenerator random{1213};
   for (std::size_t row = 0; row + 1 < times.size(); ++row) {
      for (std::size_t column = 0; column + 1 < gravities.size(); ++column) {
         double const t = random.generateDouble();
         double const g = random.generateDouble();
         double const minutes = times[row] + t * (times[row + 1] - times[row]);
         double const gravity = gravities[column] + g * (gravities[column + 1] - gravities[column]);
         auto weighted = [t, g, row, column](double const (& grid)[7][7]) {
            return (1.0 - t) * (1.0 - g) * grid[row    ][column    ] +
                   (1.0 - t) *         g * grid[row    ][column + 1] +
                           t * (1.0 - g) * grid[row + 1][column    ] +
                           t *         g * grid[row + 1][column + 1];
         };
         QByteArray const name = QString{"random cell %1,%2"}.arg(row).arg(column).toUtf8();
         addMosher(name.constData(), minutes, gravity, weighted(whole), weighted(pellet));
      }
   }
   return;
}

void RecipeCalcTests::testMosherBurchInterpolation() {
   QFETCH(int   , formula     );
   QFETCH(bool  , pellets     );
   QFETCH(double, minutes     );
   QFETCH(double, gravity     );
   QFETCH(double, expected_pct);

   Ibu::Formula const saved = IbuMethods::formula;
   auto restore = qScopeGuard([saved]() { IbuMethods::formula = saved; });
   IbuMethods::formula = static_cast<Ibu::Formula>(formula);

   // With these amounts, the IBU value equals the utilization percentage.
   IbuMethods::IbuCalculationParms parms{
      .AArating              = 0.10,
      .hops_grams            = 10.0,
      .postBoilVolume_liters = 10.0,
      .wortGravity_sg        = gravity,
      .timeInBoil_minutes    = minutes,
      .hopForm               = pellets ? IbuMethods::HopForm::Pellet : IbuMethods::HopForm::Whole,
      .undilutedOg_sg        = 1.050,
   };
   double const actual = IbuMethods::getIbus(parms);
   QString const context = QString{"%1: %2 minutes, SG %3, actual %4%, expected %5%"}
                              .arg(QString::fromUtf8(QTest::currentDataTag()))
                              .arg(minutes, 0, 'g', 12)
                              .arg(gravity, 0, 'g', 12)
                              .arg(actual,  0, 'g', 12)
                              .arg(expected_pct, 0, 'g', 12);
   QVERIFY2(std::isfinite(actual) && fuzzyComp(actual, expected_pct, 1.0e-6), qPrintable(context));

   if (IbuMethods::formula == Ibu::Formula::Mosher) {
      // Values beyond the table must give the same result as its nearest edge.
      auto clamped = parms;
      clamped.timeInBoil_minutes = std::clamp(minutes, 0.0, 90.0);
      clamped.wortGravity_sg     = std::clamp(gravity, 1.030, 1.090);
      QVERIFY2(fuzzyComp(IbuMethods::getIbus(clamped), actual, 1.0e-6), qPrintable(context));

      // Longer boiling does not reduce utilization; higher gravity does not increase it.
      auto longer = parms;
      longer.timeInBoil_minutes = minutes + 1.0;
      QVERIFY2(IbuMethods::getIbus(longer) + 1.0e-6 >= actual, qPrintable(context));
      auto denser = parms;
      denser.wortGravity_sg = gravity + 0.001;
      QVERIFY2(IbuMethods::getIbus(denser) <= actual + 1.0e-6, qPrintable(context));
   }
   return;
}

void RecipeCalcTests::testUtilizationTable() {
   using UT = IbuMethods::UtilizationTable;

   //
   // Step lookup where the keys are lower bounds (as in Daniels): [0, 10) -> 5, [10, 20) -> 12, [20, ...) -> 15
   //
   UT const lowerBound{{UT::Lookup::StepLowerBound, {0.0, 10.0, 20.0}}, {5.0, 12.0, 15.0}};
   QCOMPARE(lowerBound.lookUp(-5.0 ),  5.0); // Clamped
   QCOMPARE(lowerBound.lookUp( 0.0 ),  5.0);
   QCOMPARE(lowerBound.lookUp( 9.99),  5.0);
   QCOMPARE(lowerBound.lookUp(10.0 ), 12.0);
   QCOMPARE(lowerBound.lookUp(19.99), 12.0);
   QCOMPARE(lowerBound.lookUp(20.0 ), 15.0);
   QCOMPARE(lowerBound.lookUp(500.0), 15.0); // Clamped

   //
   // Step lookup where the keys are upper bounds (as in Garetz): (..., 10] -> 0, (10, 15] -> 2, (15, 20] -> 5
   //
   UT const upperBound{{UT::Lookup::StepUpperBound, {10.0, 15.0, 20.0}}, {0.0, 2.0, 5.0}};
   QCOMPARE(upperBound.lookUp( 0.0 ), 0.0);
   QCOMPARE(upperBound.lookUp(10.0 ), 0.0);
   QCOMPARE(upperBound.lookUp(10.01), 2.0);
   QCOMPARE(upperBound.lookUp(15.0 ), 2.0);
   QCOMPARE(upperBound.lookUp(15.01), 5.0);
   QCOMPARE(upperBound.lookUp(90.0 ), 5.0); // Clamped

   //
   // Linear interpolation
   //
   UT const linear{{UT::Lookup::Linear, {0.0, 10.0, 30.0}}, {5.0, 10.0, 30.0}};
   QCOMPARE(linear.lookUp(-1.0), 5.0); // Clamped
   QVERIFY(fuzzyComp(linear.lookUp( 5.0),  7.5, 1.0e-9));
   QVERIFY(fuzzyComp(linear.lookUp(10.0), 10.0, 1.0e-9));
   QVERIFY(fuzzyComp(linear.lookUp(20.0), 20.0, 1.0e-9));
   QCOMPARE(linear.lookUp(60.0), 30.0); // Clamped

   //
   // Time and gravity, bilinear
   //
   UT const bilinear{{UT::Lookup::Linear, {0.0, 60.0}},
                     {UT::Lookup::Linear, {1.030, 1.090}},
                     {{0.0, 0.0},
                      {30.0, 20.0}}};
   QVERIFY(fuzzyComp(bilinear.lookUp(30.0, 1.030), 15.0, 1.0e-9));
   QVERIFY(fuzzyComp(bilinear.lookUp(60.0, 1.060), 25.0, 1.0e-9));
   QVERIFY(fuzzyComp(bilinear.lookUp(30.0, 1.060), 12.5, 1.0e-9));
   QVERIFY(fuzzyComp(bilinear.lookUp(60.0, 1.200), 20.0, 1.0e-9)); // Gravity clamped
   QVERIFY(fuzzyComp(bilinear.lookUp(90.0, 1.000), 30.0, 1.0e-9)); // Both clamped

   //
   // Time linear, gravity step (as Noonan's gravity correction will be)
   //
   UT const mixed{{UT::Lookup::Linear, {30.0, 60.0}},
                  {UT::Lookup::StepUpperBound, {1.050, 1.065}},
                  {{1.0, 0.9333},
                   {1.0, 0.9286}}};
   QVERIFY(fuzzyComp(mixed.lookUp(45.0, 1.050), 1.0, 1.0e-9));
   QVERIFY(fuzzyComp(mixed.lookUp(45.0, 1.051), (0.9333 + 0.9286) / 2.0, 1.0e-9));
   QVERIFY(fuzzyComp(mixed.lookUp(10.0, 1.060), 0.9333, 1.0e-9));

   //
   // Reproducible random tables with unevenly spaced axes and values that rise and fall.  Include tables with a single
   // time or a single gravity.
   //
   QRandomGenerator random{1240};
   for (std::size_t const rows : {1u, 2u, 4u, 6u}) {
      for (std::size_t const columns : {1u, 2u, 4u, 5u}) {
         std::vector<double> times{0.0};
         std::vector<double> gravities{1.020};
         while (times.size() < rows) {
            times.push_back(times.back() + 1.0 + 29.0 * random.generateDouble());
         }
         while (gravities.size() < columns) {
            gravities.push_back(gravities.back() + 0.002 + 0.020 * random.generateDouble());
         }
         std::vector<std::vector<double>> values(rows, std::vector<double>(columns));
         for (auto & row : values) {
            for (double & value : row) {
               value = 40.0 * random.generateDouble();
            }
         }
         IbuMethods::UtilizationTable const table{
            {IbuMethods::UtilizationTable::Lookup::Linear, times},
            {IbuMethods::UtilizationTable::Lookup::Linear, gravities},
            values
         };

         for (std::size_t row = 0; row < rows; ++row) {
            for (std::size_t column = 0; column < columns; ++column) {
               QVERIFY(fuzzyComp(table.lookUp(times[row], gravities[column]), values[row][column], 1.0e-9));
            }
         }

         for (std::size_t row = 0; row < std::max<std::size_t>(1, rows - 1); ++row) {
            for (std::size_t column = 0; column < std::max<std::size_t>(1, columns - 1); ++column) {
               std::size_t const nextRow    = std::min(row + 1, rows - 1);
               std::size_t const nextColumn = std::min(column + 1, columns - 1);
               for (int sample = 0; sample < 4; ++sample) {
                  double const t = 0.05 + 0.90 * random.generateDouble();
                  double const g = 0.05 + 0.90 * random.generateDouble();
                  double const minutes = times[row] + t * (times[nextRow] - times[row]);
                  double const gravity = gravities[column] + g * (gravities[nextColumn] - gravities[column]);
                  std::array<double, 4> const corners{values[row    ][column    ],
                                                      values[row    ][nextColumn],
                                                      values[nextRow][column    ],
                                                      values[nextRow][nextColumn]};
                  double const expected = (1.0 - t) * (1.0 - g) * corners[0] +
                                          (1.0 - t) *         g * corners[1] +
                                                   t * (1.0 - g) * corners[2] +
                                                   t *         g * corners[3];
                  double const actual = table.lookUp(minutes, gravity);
                  QString const context = QString{"Seed 1240, table %1x%2, cell %3,%4: %5 minutes, SG %6, "
                                                  "actual %7, expected %8"}
                                             .arg(rows).arg(columns).arg(row).arg(column)
                                             .arg(minutes, 0, 'g', 12).arg(gravity, 0, 'g', 12)
                                             .arg(actual, 0, 'g', 12).arg(expected, 0, 'g', 12);
                  QVERIFY2(std::isfinite(actual) && fuzzyComp(actual, expected, 1.0e-9), qPrintable(context));
                  auto const [minimum, maximum] = std::minmax_element(corners.begin(), corners.end());
                  QVERIFY2(actual >= *minimum - 1.0e-9 && actual <= *maximum + 1.0e-9, qPrintable(context));
               }
            }
         }

         // Values outside the table clamp to the nearest corner or edge.
         for (double const minutes : {times.front() - 10.0, times.front(), times.back(), times.back() + 10.0}) {
            for (double const gravity : {gravities.front() - 0.010, gravities.front(),
                                         gravities.back(), gravities.back() + 0.010}) {
               std::size_t const row    = minutes <= times.front()     ? 0 : rows - 1;
               std::size_t const column = gravity <= gravities.front() ? 0 : columns - 1;
               QVERIFY(fuzzyComp(table.lookUp(minutes, gravity), values[row][column], 1.0e-9));
            }
         }
         for (std::size_t row = 0; row < rows; ++row) {
            QVERIFY(fuzzyComp(table.lookUp(times[row], gravities.front() - 0.010), values[row].front(), 1.0e-9));
            QVERIFY(fuzzyComp(table.lookUp(times[row], gravities.back()  + 0.010), values[row].back(),  1.0e-9));
         }
         for (std::size_t column = 0; column < columns; ++column) {
            QVERIFY(fuzzyComp(table.lookUp(times.front() - 10.0, gravities[column]), values.front()[column], 1.0e-9));
            QVERIFY(fuzzyComp(table.lookUp(times.back()  + 10.0, gravities[column]), values.back()[column],  1.0e-9));
         }
      }
   }

   //
   // The flags from IbuMethods' table of formulae
   //
   QVERIFY( IbuMethods::modelsPostBoilIsomerization(Ibu::Formula::Smph   ));
   QVERIFY(!IbuMethods::modelsPostBoilIsomerization(Ibu::Formula::Tinseth));
   QVERIFY( IbuMethods::usesHoppingRateFactor      (Ibu::Formula::Daniels));
   QVERIFY(!IbuMethods::usesHoppingRateFactor      (Ibu::Formula::Smph   ));
   QVERIFY( IbuMethods::handlesHopForm             (Ibu::Formula::Garetz ));
   QVERIFY(!IbuMethods::handlesHopForm             (Ibu::Formula::Rager  ));
   QVERIFY(!IbuMethods::modelsDryHopBitterness     (Ibu::Formula::Smph   ));
   QVERIFY( IbuMethods::handlesHopForm             (Ibu::Formula::Mosher ));
   QVERIFY(!IbuMethods::handlesHopForm             (Ibu::Formula::Burch  ));
   QVERIFY(!IbuMethods::modelsDryHopBitterness     (Ibu::Formula::Mosher ));
   QVERIFY( IbuMethods::modelsDryHopBitterness     (Ibu::Formula::Burch  ));
   return;
}

void RecipeCalcTests::testIbuInputRanges() {
   struct RestoreIbuFormula {
      Ibu::Formula const saved = IbuMethods::formula;
      ~RestoreIbuFormula() { IbuMethods::formula = saved; }
   } restoreIbuFormula;

   auto makeParms = [](double const timeInBoil_minutes) {
      return IbuMethods::IbuCalculationParms{
         .AArating              = 0.10,
         .hops_grams            = 30.0,
         .postBoilVolume_liters = 20.0,
         .wortGravity_sg        = 1.050,
         .timeInBoil_minutes    = timeInBoil_minutes,
         .undilutedOg_sg        = 1.050,
      };
   };

   //
   // SMPH: pH and OG within the ranges of Hosom's data are fine; outside them, we get a problem
   //
   IbuMethods::formula = Ibu::Formula::Smph;
   QVERIFY(IbuMethods::modelsPh(Ibu::Formula::Smph));
   auto parms = makeParms(60.0);
   QVERIFY(IbuMethods::checkInputRanges(parms).isEmpty()); // No pH set
   parms.postBoilPh = 5.4;
   QVERIFY(IbuMethods::checkInputRanges(parms).isEmpty());
   parms.postBoilPh = 3.3;
   auto problems = IbuMethods::checkInputRanges(parms);
   QCOMPARE(problems.size(), 1);
   QCOMPARE(problems.first().kind   , IbuMethods::RangeProblem::Kind::OutsideData);
   QCOMPARE(problems.first().formula, Ibu::Formula::Smph);
   QCOMPARE(problems.first().min    , 5.22);
   QCOMPARE(problems.first().max    , 5.70);
   QVERIFY(problems.first().description().contains("Hosom"));

   parms = makeParms(60.0);
   parms.undilutedOg_sg = 1.090;
   problems = IbuMethods::checkInputRanges(parms);
   QCOMPARE(problems.size(), 1);
   QVERIFY(fuzzyComp(problems.first().value, 1.090, 0.00001));
   // SMPH's gravity adjustment only applies to hops in the boil for 30 minutes or more, and not to post-boil additions
   parms.timeInBoil_minutes = 15.0;
   QVERIFY(IbuMethods::checkInputRanges(parms).isEmpty());
   parms.timeInBoil_minutes = 0.0;
   parms.postBoilAddition   = true;
   QVERIFY(IbuMethods::checkInputRanges(parms).isEmpty());

   // Both at once
   parms = makeParms(60.0);
   parms.undilutedOg_sg = 1.090;
   parms.postBoilPh         = 3.3;
   QCOMPARE(IbuMethods::checkInputRanges(parms).size(), 2);

   //
   // Formulae that don't model pH only complain if it's far from ordinary wort (5.0 - 6.0), and don't have any ranges
   // for OG
   //
   for (auto const formula : {Ibu::Formula::Tinseth, Ibu::Formula::Rager, Ibu::Formula::Noonan,
                              Ibu::Formula::Garetz , Ibu::Formula::Daniels, Ibu::Formula::mIbu,
                              Ibu::Formula::Mosher , Ibu::Formula::Burch}) {
      IbuMethods::formula = formula;
      QVERIFY(!IbuMethods::modelsPh(formula));
      parms = makeParms(60.0);
      parms.undilutedOg_sg = 1.090;
      parms.postBoilPh         = 5.1;
      QVERIFY(IbuMethods::checkInputRanges(parms).isEmpty());
      parms.postBoilPh = 3.3;
      problems = IbuMethods::checkInputRanges(parms);
      QCOMPARE(problems.size(), 1);
      QCOMPARE(problems.first().kind, IbuMethods::RangeProblem::Kind::NotModelled);
      QCOMPARE(problems.first().formula, formula);
      QVERIFY(!problems.first().description().isEmpty());
   }
   return;
}

void RecipeCalcTests::testKettleSouring() {
   qDebug() << Q_FUNC_INFO << "Starting";

   //
   // Make sure we put the IBU formula back to what TestEnvironment set, however we exit this function
   //
   struct RestoreIbuFormula {
      Ibu::Formula const saved = IbuMethods::formula;
      ~RestoreIbuFormula() { IbuMethods::formula = saved; }
   } restoreIbuFormula;
   IbuMethods::formula = Ibu::Formula::Smph;

   //
   // The fixtures need to be in the object store for additions to refer to them (by ID), but other tests might already
   // have put them there
   //
   if (this->pimpl->m_twoRow->key() <= 0) {
      ObjectStoreWrapper::insert(this->pimpl->m_twoRow);
   }
   if (this->pimpl->m_cascade_4pct->key() <= 0) {
      ObjectStoreWrapper::insert(this->pimpl->m_cascade_4pct);
   }

   auto recipe = std::make_shared<Recipe>("Kettle Souring Test");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setEquipment(this->pimpl->m_equipFiveGalNoLoss);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(24.0);
   boil->setBoilTime_mins(60.0);

   auto grain = std::make_shared<RecipeAdditionFermentable>("Kettle Souring Test Grain");
   grain->setFermentable(this->pimpl->m_twoRow.get());
   grain->setStage(RecipeAddition::Stage::Mash);
   grain->setQuantity(5.0);
   grain->setMeasure(Measurement::PhysicalQuantity::Mass);
   recipe->addAddition(grain);

   auto hops = std::make_shared<RecipeAdditionHop>("Kettle Souring Test Boil 60");
   hops->setHop(this->pimpl->m_cascade_4pct.get());
   hops->setStage(RecipeAddition::Stage::Boil);
   hops->setStep(2);
   hops->setAddAtTime_mins(60.0);
   hops->setQuantity(0.050);
   hops->setMeasure(Measurement::PhysicalQuantity::Mass);
   hops = recipe->addAddition(hops);

   auto mash = std::make_shared<Mash>("Kettle Souring Test Mash");
   ObjectStoreWrapper::insert(mash);
   auto strike = std::make_shared<MashStep>("Strike");
   strike->setType(MashStep::Type::Infusion);
   strike->setStartTemp_c(66.0);
   strike->setStepTime_mins(60.0);
   strike->setAmount_l(24.0);
   mash->add(strike);
   auto kettleSour = std::make_shared<MashStep>("Kettle sour");
   kettleSour->setType(MashStep::Type::SouringWort);
   kettleSour->setStartTemp_c(40.0);
   kettleSour->setStepTime_mins(48.0 * 60.0);
   mash->add(kettleSour);
   recipe->setMash(mash);

   //
   // The souring culture (very attenuative, very flocculent) is pitched at the kettle souring step, and comes before
   // the ale yeast in the recipe.  Neither its attenuation nor its flocculation should be used.
   //
   auto makeYeast = [](QString const & name, Yeast::Type const type, Yeast::Flocculation const flocculation,
                       double const attenuation_pct) {
      auto yeast = std::make_shared<Yeast>(name);
      yeast->setType(type);
      yeast->setFlocculation(flocculation);
      yeast->setAttenuationMin_pct(attenuation_pct);
      yeast->setAttenuationMax_pct(attenuation_pct);
      ObjectStoreWrapper::insert(yeast);
      return yeast;
   };
   auto lacto = makeYeast("Kettle Souring Test Lacto", Yeast::Type::Lacto, Yeast::Flocculation::VeryHigh, 95.0);
   auto ale   = makeYeast("Kettle Souring Test Ale"  , Yeast::Type::Ale  , Yeast::Flocculation::Low     , 70.0);
   auto lactoAddition = std::make_shared<RecipeAdditionYeast>(*recipe, *lacto);
   lactoAddition->setStage(RecipeAddition::Stage::Mash);
   lactoAddition->setStep(2);
   lactoAddition->setQuantity(1.0);
   lactoAddition->setMeasure(Measurement::PhysicalQuantity::Count);
   lactoAddition = recipe->addAddition(lactoAddition);
   auto aleAddition = std::make_shared<RecipeAdditionYeast>(*recipe, *ale);
   aleAddition->setStage(RecipeAddition::Stage::Fermentation);
   aleAddition->setStep(1);
   aleAddition->setQuantity(1.0);
   aleAddition->setMeasure(Measurement::PhysicalQuantity::Count);
   recipe->addAddition(aleAddition);

   QCOMPARE(recipe->yeastAdditions().size(), 2);
   QCOMPARE(recipe->fermentingYeastAdditions().size(), 1);
   QVERIFY(recipe->fermentingYeastAdditions().first()->yeast() == ale.get());

   double const fgWithLacto  = recipe->fg();
   double const ibuWithLacto = recipe->ibuFromHopAddition(*hops);
   QVERIFY(fgWithLacto > 1.005);
   QVERIFY(ibuWithLacto > 1.0);

   //
   // The brewing instructions name the souring culture
   //
   recipe->generateInstructions();
   bool foundSouring = false;
   for (auto const & instruction : recipe->instructions()) {
      if (instruction->directions().contains(lacto->name())) {
         qDebug() << Q_FUNC_INFO << "Souring instruction:" << instruction->directions();
         QVERIFY(instruction->directions().contains("pitch"));
         foundSouring = true;
      }
   }
   QVERIFY2(foundSouring, "Souring culture not mentioned in instructions");

   //
   // Taking the souring culture out of the recipe makes no difference to FG or IBUs
   //
   recipe->removeAddition(lactoAddition);
   QCOMPARE(recipe->yeastAdditions().size(), 1);
   QVERIFY(fuzzyComp(recipe->fg()                     , fgWithLacto , 0.0001));
   QVERIFY(fuzzyComp(recipe->ibuFromHopAddition(*hops), ibuWithLacto, 0.0001));

   //
   // With an end pH on the kettle souring step, and no pH on the boil steps, SMPH uses the souring pH as the post-boil
   // pH, which lowers the IBUs
   //
   QVERIFY(recipe->ibuRangeWarning().isEmpty());
   kettleSour->setEndAcidity_pH(3.4);
   double const ibuSoured = recipe->ibuFromHopAddition(*hops);
   qDebug() << Q_FUNC_INFO << "SMPH IBUs: unsoured" << ibuWithLacto << ", soured to pH 3.4" << ibuSoured;
   QVERIFY(ibuSoured < ibuWithLacto * 0.95);

   //
   // A pH that low is far outside the data SMPH's pH adjustment is based on, so the recipe warns about it (once)
   //
   auto rangeProblems = recipe->ibuRangeProblems();
   QCOMPARE(rangeProblems.size(), 1);
   QCOMPARE(rangeProblems.first().kind, IbuMethods::RangeProblem::Kind::OutsideData);
   QVERIFY(fuzzyComp(rangeProblems.first().value, 3.3, 0.0001));
   qDebug() << Q_FUNC_INFO << "IBU range warning:" << recipe->ibuRangeWarning();
   QVERIFY(recipe->ibuRangeWarning().contains(QLocale().toString(3.3, 'f', 2)));

   // Other formulae don't use pH, so warn that they don't take account of it
   IbuMethods::formula = Ibu::Formula::Tinseth;
   recipe->recalcAll();
   rangeProblems = recipe->ibuRangeProblems();
   QCOMPARE(rangeProblems.size(), 1);
   QCOMPARE(rangeProblems.first().kind, IbuMethods::RangeProblem::Kind::NotModelled);
   double const tinsethSoured = recipe->ibuFromHopAddition(*hops);
   kettleSour->setEndAcidity_pH(std::nullopt);
   QVERIFY(fuzzyComp(recipe->ibuFromHopAddition(*hops), tinsethSoured, 0.0001));
   // With no pH, no warning
   QVERIFY(recipe->ibuRangeWarning().isEmpty());
   kettleSour->setEndAcidity_pH(3.4);
   IbuMethods::formula = Ibu::Formula::Smph;
   recipe->recalcAll();

   //
   // The souring pH is the pre-boil pH, so, per SMPH, after a 60 minute boil, the post-boil pH is 0.1 lower.  We can
   // check this by putting that pH on the boil step instead.  A pH on a boil step takes precedence.
   //
   QVERIFY(fuzzyComp(IbuMethods::smphPostBoilPh(3.4, 60.0), 3.3, 0.0001));
   auto const boilSteps = boil->boilSteps();
   QVERIFY(boilSteps.size() >= 2);
   boilSteps[1]->setEndAcidity_pH(3.3);
   QVERIFY(fuzzyComp(recipe->ibuFromHopAddition(*hops), ibuSoured, 0.0001));
   boilSteps[1]->setEndAcidity_pH(5.75);
   QVERIFY(fuzzyComp(recipe->ibuFromHopAddition(*hops), ibuWithLacto, 0.0001));

   //
   // Mosher and Burch don't model pH either, so the recipe warns once about soured wort.  Burch also warns when the only
   // hop addition is a dry hop, because it still estimates bitterness from that addition.
   //
   boilSteps[1]->setEndAcidity_pH(3.3);
   for (auto const formula : {Ibu::Formula::Mosher, Ibu::Formula::Burch}) {
      IbuMethods::formula = formula;
      recipe->recalcAll();
      rangeProblems = recipe->ibuRangeProblems();
      QCOMPARE(rangeProblems.size(), 1);
      QCOMPARE(rangeProblems.first().kind, IbuMethods::RangeProblem::Kind::NotModelled);
      QCOMPARE(rangeProblems.first().formula, formula);
      QVERIFY(!recipe->ibuRangeWarning().isEmpty());
   }

   recipe->removeAddition(hops);
   auto dryHop = std::make_shared<RecipeAdditionHop>("Kettle Souring Test Dry Hop");
   dryHop->setHop(this->pimpl->m_cascade_4pct.get());
   dryHop->setStage(RecipeAddition::Stage::Fermentation);
   dryHop->setQuantity(0.050);
   dryHop->setMeasure(Measurement::PhysicalQuantity::Mass);
   dryHop = recipe->addAddition(dryHop);

   for (auto const stage : {RecipeAddition::Stage::Fermentation, RecipeAddition::Stage::Packaging}) {
      dryHop->setStage(stage);
      IbuMethods::formula = Ibu::Formula::Burch;
      recipe->recalcAll();
      QVERIFY(recipe->IBU() > 0.0);
      rangeProblems = recipe->ibuRangeProblems();
      QCOMPARE(rangeProblems.size(), 1);
      QCOMPARE(rangeProblems.first().kind, IbuMethods::RangeProblem::Kind::NotModelled);
      QCOMPARE(rangeProblems.first().formula, Ibu::Formula::Burch);
      QVERIFY(fuzzyComp(rangeProblems.first().value, 3.3, 0.0001));

      // Mosher gives no bitterness for dry hops, so there is nothing to warn about
      IbuMethods::formula = Ibu::Formula::Mosher;
      recipe->recalcAll();
      QCOMPARE(recipe->IBU(), 0.0);
      QVERIFY(recipe->ibuRangeWarning().isEmpty());
   }

   boilSteps[1]->setEndAcidity_pH(5.4);
   IbuMethods::formula = Ibu::Formula::Burch;
   recipe->recalcAll();
   QVERIFY(recipe->ibuRangeWarning().isEmpty());
   return;
}

void RecipeCalcTests::testMashFinalRestTemp() {
   auto mash = std::make_shared<Mash>("Mash For Final Rest Temp");
   ObjectStoreWrapper::insert(mash);
   QVERIFY(!mash->finalRestTemp_c());

   auto const addStep = [&](QString const & name,
                            MashStep::Type const type,
                            double const startTemp_c,
                            std::optional<double> const endTemp_c = std::nullopt) {
      auto step = std::make_shared<MashStep>(name);
      step->setType(type);
      step->setStartTemp_c(startTemp_c);
      step->setEndTemp_c(endTemp_c);
      step->setStepTime_mins(20.0);
      return mash->add(step);
   };

   // A single rest
   addStep("Saccharification", MashStep::Type::Infusion, 66.0, 64.5);
   QVERIFY(fuzzyComp(mash->finalRestTemp_c().value_or(0.0), 64.5, 0.001));

   // A second rest (eg after a protein rest) is not a mash-out
   addStep("Second rest", MashStep::Type::Temperature, 70.0);
   QVERIFY(fuzzyComp(mash->finalRestTemp_c().value_or(0.0), 70.0, 0.001));

   // A mash-out is ignored
   addStep("Mash out", MashStep::Type::Temperature, 76.0);
   QVERIFY(fuzzyComp(mash->finalRestTemp_c().value_or(0.0), 70.0, 0.001));

   // As are sparge steps, which come after the mash proper.  (Previously we used the second-last step, which here
   // would have been the mash-out.)
   addStep("Sparge", MashStep::Type::FlySparge, 77.0);
   QVERIFY(fuzzyComp(mash->finalRestTemp_c().value_or(0.0), 70.0, 0.001));

   return;
}

void RecipeCalcTests::testCannotRemoveOnlyYield() {
   // We don't want the changes below to create new versions of the Recipe
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   auto fermentable = std::make_shared<Fermentable>("Only Yield Test Malt");
   fermentable->setType(Fermentable::Type::Grain);
   QVERIFY2(!fermentable->hasYield(), "New fermentable should not have a yield");
   fermentable->setCoarseFineDiff_pct(1.0);
   QVERIFY2(!fermentable->hasYield(), "Coarse/fine difference does not count as a yield");
   fermentable->setFineGrindYield_pct(0.0);
   QVERIFY2(fermentable->hasYield(), "Yield of 0 is a yield");
   fermentable->setFineGrindYield_pct(80.0);
   ObjectStoreWrapper::insert(fermentable);

   auto recipe = std::make_shared<Recipe>("Only Yield Test Recipe");
   ObjectStoreWrapper::insert(recipe);
   auto addition = std::make_shared<RecipeAdditionFermentable>("Only Yield Test Addition");
   addition->setFermentable(fermentable.get());
   addition->setStage(RecipeAddition::Stage::Mash);
   addition->setAmount(Measurement::Amount{4.0, Measurement::Units::kilograms});
   recipe->addAddition(addition);

   QTableView tableView;
   RecipeAdditionFermentableTableModel model{&tableView};
   model.observeRecipe(recipe.get());
   QCOMPARE(model.rowCount(), 1);
   QModelIndex const yieldIndex =
      model.index(0, static_cast<int>(RecipeAdditionFermentableTableModel::ColumnIndex::Yield));
   auto setYield = [&](std::optional<double> const yield_pct) {
      return model.setData(yieldIndex, QVariant::fromValue(yield_pct), Qt::EditRole);
   };

   QVERIFY2(!setYield(std::nullopt), "Should not be able to remove only yield");
   QVERIFY(fermentable->fineGrindYield_pct() && fuzzyComp(*fermentable->fineGrindYield_pct(), 80.0, 0.001));

   QVERIFY2(!setYield(100.1), "Should not be able to set yield above 100%");
   QVERIFY(fermentable->fineGrindYield_pct() && fuzzyComp(*fermentable->fineGrindYield_pct(), 80.0, 0.001));
   QVERIFY2(setYield(100.0), "Should be able to set yield to 100%");

   QVERIFY2(setYield(0.0), "Should be able to set yield to 0");
   QVERIFY(fermentable->fineGrindYield_pct() && *fermentable->fineGrindYield_pct() == 0.0);

   fermentable->setPotentialYield_sg(1.037);
   QVERIFY2(setYield(std::nullopt), "Should be able to remove fine grind yield if there is a potential yield");
   QVERIFY(!fermentable->fineGrindYield_pct());
   QVERIFY(fermentable->hasYield());

   model.observeRecipe(nullptr);
   return;
}

void RecipeCalcTests::testPotentialYield() {
   QVERIFY( Fermentable::isFeasibleYield_pct(  0.0));
   QVERIFY( Fermentable::isFeasibleYield_pct(100.0));
   QVERIFY(!Fermentable::isFeasibleYield_pct( -0.1));
   QVERIFY(!Fermentable::isFeasibleYield_pct(100.1));

   QVERIFY( Fermentable::isFeasiblePotentialYield_sg(1.000));
   QVERIFY( Fermentable::isFeasiblePotentialYield_sg(1.046)); // Sucrose
   QVERIFY( Fermentable::isFeasiblePotentialYield_sg(1.050));
   QVERIFY(!Fermentable::isFeasiblePotentialYield_sg(0.0  ));
   QVERIFY(!Fermentable::isFeasiblePotentialYield_sg(0.990));
   QVERIFY(!Fermentable::isFeasiblePotentialYield_sg(1.060));
   QVERIFY(!Fermentable::isFeasiblePotentialYield_sg(37.0 )); // Points per pound per gallon

   // Upper limit should still be OK if it is entered, rounded, in Plato.  (The lower limit needs special handling,
   // which is in FermentableEditor, because 0°P is converted to 0 SG.)
   QVERIFY(Fermentable::isFeasiblePotentialYield_sg(Measurement::Units::plato.toCanonical(12.4).quantity));

   Fermentable fermentable{"Potential Yield Test Malt"};
   fermentable.setPotentialYield_sg(1.046);
   QVERIFY(fuzzyComp(fermentable.effectiveFineGrindYield_pct().value_or(-1.0), 100.0, 0.001));
   fermentable.setPotentialYield_sg(1.000);
   QVERIFY(fuzzyComp(fermentable.effectiveFineGrindYield_pct().value_or(-1.0), 0.0, 0.001));
   // Values that shouldn't be there must not reduce the gravity
   fermentable.setPotentialYield_sg(0.990);
   QCOMPARE(fermentable.effectiveFineGrindYield_pct().value_or(-1.0), 0.0);
   fermentable.setPotentialYield_sg(0.0);
   QCOMPARE(fermentable.effectiveFineGrindYield_pct().value_or(-1.0), 0.0);
   return;
}

void RecipeCalcTests::testTopUpWater() {
   double constexpr tolerance = 0.0001;
   double constexpr batchSize_l   = 20.0;
   double constexpr preBoilSize_l = 13.0;
   double constexpr boilOff_l     =  3.0; // Per hour, and we have a one-hour boil
   double constexpr topUpPreFermentation_l = batchSize_l - (preBoilSize_l - boilOff_l);

   //
   // Partial boil of an extract recipe, with equipment that doesn't have any losses
   //
   auto equipment = std::make_shared<Equipment>("Top-up water test equipment");
   equipment->setFvBatchSize_l(batchSize_l);
   equipment->setKettleBoilSize_l(preBoilSize_l);
   equipment->setKettleEvaporationPerHour_l(boilOff_l);
   equipment->setKettleTrubChillerLoss_l(0.0);
   ObjectStoreWrapper::insert(equipment);

   auto extract = std::make_shared<Fermentable>("Top-up water test extract");
   extract->setType(Fermentable::Type::Extract);
   extract->setFineGrindYield_pct(80.0);
   ObjectStoreWrapper::insert(extract);

   auto recipe = std::make_shared<Recipe>("Top-up water test recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(batchSize_l);
   recipe->setEquipment(equipment);
   auto boil = recipe->nonOptBoil();
   boil->setPreBoilSize_l(preBoilSize_l);
   boil->setBoilTime_mins(60.0);

   auto addFermentable = [&](Fermentable & fermentable) {
      auto addition = std::make_shared<RecipeAdditionFermentable>(fermentable.name());
      addition->setFermentable(&fermentable);
      addition->setStage(RecipeAddition::Stage::Mash);
      addition->setQuantity(3.0);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      return recipe->addAddition(addition);
   };
   addFermentable(*extract);
   double const extractVolume_l = recipe->postMashAdditionVolume_l();
   QVERIFY(extractVolume_l > 1.0);

   //
   // With no top-up water set and no mash, we assume enough water gets added to the kettle to give the pre-boil volume.
   // We don't make any assumption about adding water to the fermenter.
   //
   QVERIFY(!recipe->topUpPreBoil_l());
   QVERIFY(!recipe->topUpPreFermentation_l());
   QVERIFY(fuzzyComp(recipe->effectiveTopUpPreBoil_l()  , preBoilSize_l - extractVolume_l, tolerance));
   QVERIFY(fuzzyComp(recipe->calculatedPreBoilVolume_l(), preBoilSize_l                  , tolerance));
   QVERIFY(fuzzyComp(recipe->finalVolume_l()            , preBoilSize_l - boilOff_l      , tolerance));

   //
   // Water added to the fermenter changes the volume there, but not the pre-boil volume
   //
   recipe->setTopUpPreFermentation_l(topUpPreFermentation_l);
   QVERIFY(fuzzyComp(recipe->calculatedPreBoilVolume_l(), preBoilSize_l, tolerance));
   QVERIFY(fuzzyComp(recipe->finalVolume_l()            , batchSize_l  , tolerance));

   //
   // If the pre-boil top-up is set, we use it
   //
   recipe->setTopUpPreBoil_l(9.0);
   QVERIFY(fuzzyComp(recipe->effectiveTopUpPreBoil_l()  , 9.0                                          , tolerance));
   QVERIFY(fuzzyComp(recipe->calculatedPreBoilVolume_l(), 9.0 + extractVolume_l                        , tolerance));
   QVERIFY(fuzzyComp(recipe->finalVolume_l()            , 9.0 + extractVolume_l - boilOff_l + topUpPreFermentation_l, tolerance));

   //
   // Top-up water belongs to the recipe, so it's copied with it, matters when comparing recipes, and doesn't change
   // with the equipment.  But not set is the same as 0.
   //
   Recipe copy{*recipe};
   QVERIFY(copy == *recipe);
   QVERIFY(copy.topUpPreBoil_l() == recipe->topUpPreBoil_l());
   QVERIFY(copy.topUpPreFermentation_l() == recipe->topUpPreFermentation_l());
   copy.setTopUpPreFermentation_l(topUpPreFermentation_l + 1.0);
   QVERIFY(copy != *recipe);
   recipe->setTopUpPreFermentation_l(std::nullopt);
   copy.setTopUpPreFermentation_l(0.0);
   QVERIFY(copy == *recipe);

   //
   // Once there's grain, we expect the water to come from the mash, so we don't make assumptions about topping up the
   // kettle.  But, if it is set, it means we need less water in the mash.
   //
   recipe->setTopUpPreBoil_l(std::nullopt);
   this->pimpl->ensureFixturesStored();
   addFermentable(*this->pimpl->m_twoRow);
   QVERIFY(fuzzyComp(recipe->effectiveTopUpPreBoil_l(), 0.0, tolerance));
   double const mashWaterNeeded_l = recipe->targetTotalMashVol_l();
   recipe->setTopUpPreBoil_l(4.0);
   QVERIFY(fuzzyComp(recipe->effectiveTopUpPreBoil_l(), 4.0                    , tolerance));
   QVERIFY(fuzzyComp(recipe->targetTotalMashVol_l(), mashWaterNeeded_l - 4.0, tolerance));

   //
   // If there's grain, and water in the kettle, but no mash, then the grain is being steeped in the kettle, and will absorb
   // some of the water.  It should not make any difference if we have a mash with nothing in it.
   //
   QVERIFY(!recipe->mash());
   double const grain_kg = recipe->grainsInMash_kg();
   QVERIFY(grain_kg > 1.0);
   recipe->setTopUpPreBoil_l(preBoilSize_l);
   double const expectedPreBoil_l =
      preBoilSize_l + recipe->postMashAdditionVolume_l() - grain_kg * Equipment::default_grainAbsorption_LKg;
   QVERIFY(expectedPreBoil_l < preBoilSize_l);
   QVERIFY(fuzzyComp(recipe->calculatedPreBoilVolume_l(), expectedPreBoil_l, tolerance));
   recipe->nonOptMash();
   QVERIFY(recipe->mash());
   QCOMPARE(recipe->mash()->totalMashWater_l(), 0.0);
   QVERIFY(fuzzyComp(recipe->calculatedPreBoilVolume_l(), expectedPreBoil_l, tolerance));
   return;
}

void RecipeCalcTests::testTopUpWaterGravities() {
   double constexpr tolerance_sg = 0.00001;
   double constexpr batchSize_l  = 20.0;
   double constexpr boilOff_l    =  3.0; // Per hour, and we have a one-hour boil
   double constexpr kettleLoss_l =  1.0;
   double constexpr extract_kg   =  2.6; // As sucrose

   auto wortSg = [](double const sugar_kg, double const volume_l) {
      return Algorithms::WortComposition::fromExtractAndVolume(sugar_kg, volume_l).sg();
   };

   auto equipment = std::make_shared<Equipment>("Top-up gravities test equipment");
   equipment->setFvBatchSize_l(batchSize_l);
   equipment->setKettleBoilSize_l(batchSize_l + kettleLoss_l + boilOff_l);
   equipment->setKettleEvaporationPerHour_l(boilOff_l);
   equipment->setKettleTrubChillerLoss_l(kettleLoss_l);
   equipment->setMashTunLoss_l(0.0);
   equipment->setLauterTunDeadspaceLoss_l(0.0);
   ObjectStoreWrapper::insert(equipment);

   auto extract = std::make_shared<Fermentable>("Top-up gravities test extract");
   extract->setType(Fermentable::Type::Dry_Extract);
   extract->setFineGrindYield_pct(100.0);
   extract->setMoisture_pct(0.0);
   ObjectStoreWrapper::insert(extract);

   auto makeRecipe = [&](QString const & name, double const preBoilSize_l) {
      auto recipe = std::make_shared<Recipe>(name);
      ObjectStoreWrapper::insert(recipe);
      recipe->setBatchSize_l(batchSize_l);
      recipe->setEquipment(equipment);
      recipe->setBrewhouseEfficiency_pct(70.0);
      auto boil = recipe->nonOptBoil();
      boil->setBoilTime_mins(60.0);
      boil->setPreBoilSize_l(preBoilSize_l);
      return recipe;
   };
   auto addFermentable = [](Recipe & recipe,
                            Fermentable & fermentable,
                            double const quantity_kg,
                            RecipeAddition::Stage const stage) {
      auto addition = std::make_shared<RecipeAdditionFermentable>(fermentable.name());
      addition->setFermentable(&fermentable);
      addition->setStage(stage);
      addition->setQuantity(quantity_kg);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      return recipe.addAddition(addition);
   };

   //
   // Extract recipe with a full boil: 24 L -> 21 L, 1 L of which gets left in the kettle.  Leaving wort behind does not
   // change its gravity.
   //
   auto recipe = makeRecipe("Top-up gravities test extract recipe", batchSize_l + kettleLoss_l + boilOff_l);
   addFermentable(*recipe, *extract, extract_kg, RecipeAddition::Stage::Mash);
   QVERIFY(fuzzyComp(recipe->boilGrav()           , wortSg(extract_kg, 24.0), tolerance_sg));
   QVERIFY(fuzzyComp(recipe->endOfBoilGravity_sg(), wortSg(extract_kg, 21.0), tolerance_sg));
   QVERIFY(fuzzyComp(recipe->og()                 , wortSg(extract_kg, 21.0), tolerance_sg));

   //
   // Now make it a partial boil: 14 L -> 11 L, 1 L of which gets left in the kettle, and then 10 L water is added.  So we
   // lose 1/11 of the sugar.
   //
   recipe->nonOptBoil()->setPreBoilSize_l(14.0);
   recipe->setTopUpPreFermentation_l(10.0);
   qDebug() <<
      Q_FUNC_INFO << "Partial boil: pre-boil" << recipe->boilGrav() << ", end of boil" << recipe->endOfBoilGravity_sg() <<
      ", OG" << recipe->og();
   QVERIFY(fuzzyComp(recipe->finalVolume_l()      , batchSize_l, 0.0001));
   QVERIFY(fuzzyComp(recipe->boilGrav()           , wortSg(extract_kg              , 14.0), tolerance_sg));
   QVERIFY(fuzzyComp(recipe->endOfBoilGravity_sg(), wortSg(extract_kg              , 11.0), tolerance_sg));
   QVERIFY(fuzzyComp(recipe->og()                 , wortSg(extract_kg * 10.0 / 11.0, 20.0), tolerance_sg));
   // We should get the same thing if we start from the gravity and volume in the kettle, take out what's boiled off, and
   // then add the top-up water to what goes into the fermenter
   auto const preBoilWort = Algorithms::WortComposition::fromSgAndVolume(recipe->boilGrav(), 14.0);
   double const endOfBoil_sg = preBoilWort.withWaterAdded(-boilOff_l).sg();
   QVERIFY(fuzzyComp(recipe->endOfBoilGravity_sg(), endOfBoil_sg, 0.0002));
   QVERIFY(fuzzyComp(recipe->og(),
                     Algorithms::WortComposition::fromSgAndVolume(endOfBoil_sg, 10.0).withWaterAdded(10.0).sg(),
                     0.0002));

   //
   // The brew day instructions should have the same figures as the recipe
   //
   recipe->generateInstructions();
   {
      QString allDirections;
      for (auto const & instruction : recipe->instructions()) {
         allDirections += instruction->directions() + "\n";
      }
      auto const contains = [&](double const quantity, Measurement::Unit const & unit, int const precision) {
         return allDirections.contains(Measurement::displayAmount(Measurement::Amount{quantity, unit}, precision));
      };
      QVERIFY2(contains(recipe->endOfBoilGravity_sg(), Measurement::Units::specificGravity, 3), qPrintable(allDirections));
      QVERIFY2(contains(recipe->postBoilVolume_l   (), Measurement::Units::liters         , 1), qPrintable(allDirections));
      QVERIFY2(contains(recipe->finalVolume_l      (), Measurement::Units::liters         , 1), qPrintable(allDirections));
   }

   //
   // Sugar added in the fermenter counts towards OG (and none of it is lost), but is not there at the end of the boil
   //
   auto const inFermenter = addFermentable(*recipe, *extract, 0.5, RecipeAddition::Stage::Fermentation);
   QVERIFY(fuzzyComp(recipe->endOfBoilGravity_sg(), wortSg(extract_kg                    , 11.0), tolerance_sg));
   QVERIFY(fuzzyComp(recipe->og()                 , wortSg(extract_kg * 10.0 / 11.0 + 0.5, 20.0), tolerance_sg));
   recipe->removeAddition(inFermenter);

   //
   // Top-up water that makes no sense gets ignored, rather than giving infinite or negative gravities
   //
   recipe->setTopUpPreFermentation_l(batchSize_l);
   QVERIFY(fuzzyComp(recipe->og(), wortSg(extract_kg, 21.0), tolerance_sg));
   QVERIFY(fuzzyComp(recipe->endOfBoilGravity_sg(), recipe->og(), tolerance_sg));

   //
   // Grain, with top-up water in both kettle and fermenter: 14 L -> 11 L, 1 L left behind, 10 L added.  Efficiency is for
   // what gets into the fermenter.
   //
   this->pimpl->ensureFixturesStored();
   double constexpr grain_kg = 3.0;
   auto grainRecipe = makeRecipe("Top-up gravities test grain recipe", 14.0);
   addFermentable(*grainRecipe, *this->pimpl->m_twoRow, grain_kg, RecipeAddition::Stage::Mash);
   QVERIFY(!grainRecipe->gravityBeforePreBoilTopUp_sg());
   grainRecipe->nonOptMash();
   grainRecipe->setTopUpPreFermentation_l(10.0);
   QVERIFY(!grainRecipe->gravityBeforePreBoilTopUp_sg());
   grainRecipe->setTopUpPreBoil_l(4.0);
   double const intoFermenter_kg = grainRecipe->sugarTotals().sugarsFromStarch_all_kg * 0.70;
   double const inKettle_kg      = intoFermenter_kg * 11.0 / 10.0;
   QVERIFY(intoFermenter_kg > 1.0);
   QVERIFY(grainRecipe->gravityBeforePreBoilTopUp_sg());
   QVERIFY(fuzzyComp(*grainRecipe->gravityBeforePreBoilTopUp_sg(), wortSg(inKettle_kg     , 10.0), tolerance_sg));
   QVERIFY(fuzzyComp(grainRecipe->boilGrav()                    , wortSg(inKettle_kg     , 14.0), tolerance_sg));
   QVERIFY(fuzzyComp(grainRecipe->endOfBoilGravity_sg()         , wortSg(inKettle_kg     , 11.0), tolerance_sg));
   QVERIFY(fuzzyComp(grainRecipe->og()                          , wortSg(intoFermenter_kg, 20.0), tolerance_sg));
   return;
}

void RecipeCalcTests::testTopUpWaterIbus() {
   auto const savedFormula = IbuMethods::formula;
   auto const restoreFormula = qScopeGuard([savedFormula]() { IbuMethods::formula = savedFormula; });

   //
   // Compare two recipes with the same wort and the same hops in the kettle: one where it all goes in the fermenter as is,
   // and one where it's diluted with the same amount of water.  The second should have half the IBUs of the first.  There
   // are no losses, and, to keep things simple, no evaporation.
   //
   double constexpr kettle_l = 10.0;
   auto equipment = std::make_shared<Equipment>("Top-up IBU test equipment");
   equipment->setFvBatchSize_l(kettle_l);
   equipment->setKettleBoilSize_l(kettle_l);
   equipment->setKettleEvaporationPerHour_l(0.0);
   equipment->setKettleTrubChillerLoss_l(0.0);
   equipment->setHopUtilization_pct(100.0);
   ObjectStoreWrapper::insert(equipment);

   auto extract = std::make_shared<Fermentable>("Top-up IBU test extract");
   extract->setType(Fermentable::Type::Dry_Extract);
   extract->setFineGrindYield_pct(100.0);
   extract->setMoisture_pct(0.0);
   ObjectStoreWrapper::insert(extract);

   this->pimpl->ensureFixturesStored();
   auto makeRecipe = [&](QString const & name, double const topUpPreFermentation_l) {
      auto recipe = std::make_shared<Recipe>(name);
      ObjectStoreWrapper::insert(recipe);
      recipe->setBatchSize_l(kettle_l + topUpPreFermentation_l);
      recipe->setEquipment(equipment);
      auto boil = recipe->nonOptBoil();
      boil->setBoilTime_mins(60.0);
      boil->setPreBoilSize_l(kettle_l);
      recipe->setTopUpPreFermentation_l(topUpPreFermentation_l);
      auto fermentableAddition = std::make_shared<RecipeAdditionFermentable>(name);
      fermentableAddition->setFermentable(extract.get());
      fermentableAddition->setStage(RecipeAddition::Stage::Mash);
      fermentableAddition->setQuantity(2.4);
      fermentableAddition->setMeasure(Measurement::PhysicalQuantity::Mass);
      recipe->addAddition(fermentableAddition);
      auto hopAddition = std::make_shared<RecipeAdditionHop>(name);
      hopAddition->setHop(this->pimpl->m_cascade_4pct.get());
      hopAddition->setStage(RecipeAddition::Stage::Boil);
      hopAddition->setAddAtTime_mins(60.0);
      hopAddition->setQuantity(0.030);
      hopAddition->setMeasure(Measurement::PhysicalQuantity::Mass);
      recipe->addAddition(hopAddition);
      return recipe;
   };
   auto const undiluted = makeRecipe("Top-up IBU test undiluted",  0.0);
   auto const diluted   = makeRecipe("Top-up IBU test diluted"  , 10.0);
   QVERIFY(fuzzyComp(undiluted->endOfBoilGravity_sg(), diluted->endOfBoilGravity_sg(), 0.00001));
   QVERIFY(undiluted->og() > diluted->og() + 0.030);

   for (auto const formula : {Ibu::Formula::Tinseth, Ibu::Formula::Rager , Ibu::Formula::Noonan, Ibu::Formula::Garetz,
                              Ibu::Formula::Daniels, Ibu::Formula::mIbu  , Ibu::Formula::Smph  , Ibu::Formula::Mosher,
                              Ibu::Formula::Burch  }) {
      IbuMethods::formula = formula;
      undiluted->recalcAll();
      diluted  ->recalcAll();
      // We look at IBUs from the hops here, as SMPH also has a (small) contribution from malt
      double const ibusUndiluted = undiluted->IBUs().at(0);
      double const ibusDiluted   = diluted  ->IBUs().at(0);
      qDebug() <<
         Q_FUNC_INFO << IbuMethods::localisedFormulaName() << ":" << ibusUndiluted << "->" << ibusDiluted;
      QVERIFY(ibusUndiluted > 5.0);
      // Allow for OG points and sugar concentration not being quite proportional to each other
      QVERIFY2(std::abs(ibusDiluted / (0.5 * ibusUndiluted) - 1.0) < 0.01, qPrintable(IbuMethods::localisedFormulaName()));
   }
   return;
}

void RecipeCalcTests::testYeastAdditionStage() {
   auto extract = std::make_shared<Fermentable>("Yeast stage test extract");
   extract->setType(Fermentable::Type::Extract);
   extract->setFineGrindYield_pct(80.0);
   ObjectStoreWrapper::insert(extract);

   auto recipe = std::make_shared<Recipe>("Yeast stage test recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->nonOptBoil();
   recipe->nonOptFermentation();
   auto extractAddition = std::make_shared<RecipeAdditionFermentable>(*recipe, *extract);
   extractAddition->setStage(RecipeAddition::Stage::Boil);
   extractAddition->setQuantity(3.0);
   recipe->addAddition(extractAddition);

   auto addYeast = [&](QString const & name, double const attenuation_pct) {
      auto yeast = std::make_shared<Yeast>(name);
      yeast->setAttenuationMin_pct(attenuation_pct);
      yeast->setAttenuationMax_pct(attenuation_pct);
      ObjectStoreWrapper::insert(yeast);
      // This is how additions are created when you add something to a recipe in the main window, so it's important that
      // we don't set the stage here
      return recipe->addAddition(std::make_shared<RecipeAdditionYeast>(*recipe, *yeast));
   };
   auto expectedFg = [&](double const attenuation_pct) {
      return 1.0 + (recipe->og() - 1.0) * (1.0 - attenuation_pct / 100.0);
   };
   double constexpr tolerance = 0.0005;

   auto ale = addYeast("Yeast stage test ale", 75.0);
   QCOMPARE(ale->stage(), RecipeAddition::Stage::Fermentation);
   QVERIFY(recipe->og() > 1.030);
   QVERIFY2(fuzzyComp(recipe->fg(), expectedFg(75.0), tolerance), "Attenuation of newly-added yeast not used");
   QVERIFY(recipe->ABV_pct() > 3.0);

   recipe->generateInstructions();
   auto const instructions = recipe->instructions();
   QVERIFY2(std::ranges::any_of(instructions,
                                [&](auto const & instruction) {
                                   return instruction->directions().contains(ale->yeast()->name());
                                }),
            "Newly-added yeast not mentioned in instructions");

   //
   // In files from older versions of the software, yeast additions can be at the mash stage without this meaning
   // anything.  So, if there is nothing else to ferment the beer, we should use them.
   //
   ale->setStage(RecipeAddition::Stage::Mash);
   QCOMPARE(recipe->fermentingYeastAdditions().size(), 1);
   QVERIFY2(fuzzyComp(recipe->fg(), expectedFg(75.0), tolerance), "Attenuation of only yeast not used");

   // But, once there is something else to ferment the beer, we assume that the one in the mash is a souring culture
   auto lager = addYeast("Yeast stage test lager", 65.0);
   QCOMPARE(recipe->fermentingYeastAdditions().size(), 1);
   QVERIFY(recipe->fermentingYeastAdditions().first()->yeast() == lager->yeast());
   QVERIFY2(fuzzyComp(recipe->fg(), expectedFg(65.0), tolerance), "Attenuation of souring culture used");
   return;
}

void RecipeCalcTests::testPrimingSugar() {
   double constexpr batchSize_l = 20.0;

   auto grain = std::make_shared<Fermentable>("Priming sugar test grain");
   grain->setType(Fermentable::Type::Grain);
   grain->setFineGrindYield_pct(80.0);
   ObjectStoreWrapper::insert(grain);
   auto sugar = std::make_shared<Fermentable>("Priming sugar test sugar");
   sugar->setType(Fermentable::Type::Sugar);
   sugar->setFineGrindYield_pct(100.0);
   ObjectStoreWrapper::insert(sugar);

   auto recipe = std::make_shared<Recipe>("Priming sugar test recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(batchSize_l);

   auto addFermentable = [&](Fermentable & fermentable, RecipeAddition::Stage const stage, double const mass_kg) {
      auto addition = std::make_shared<RecipeAdditionFermentable>(fermentable.name());
      addition->setFermentable(&fermentable);
      addition->setStage(stage);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      addition->setQuantity(mass_kg);
      return recipe->addAddition(addition);
   };
   addFermentable(*grain, RecipeAddition::Stage::Mash, 4.0);

   auto yeast = std::make_shared<Yeast>("Priming sugar test yeast");
   yeast->setAttenuationMin_pct(75.0);
   yeast->setAttenuationMax_pct(75.0);
   ObjectStoreWrapper::insert(yeast);
   recipe->addAddition(std::make_shared<RecipeAdditionYeast>(*recipe, *yeast));

   auto brewLog = std::make_shared<BrewLog>(*recipe);
   brewLog->populateNote(recipe.get());
   ObjectStoreWrapper::insert(brewLog);
   brewLog->setMeasuredOriginalGravity_sg(1.040);

   double const og             = recipe->og();
   double const fg             = recipe->fg();
   double const abv_pct        = recipe->ABV_pct();
   double const brewhouseEfficiency_pct = brewLog->calculateBrewhouseEfficiency_pct();
   QVERIFY(og > 1.030);
   QVERIFY(abv_pct > 0.0);
   QVERIFY(brewhouseEfficiency_pct > 0.0);

   auto primingSugar = addFermentable(*sugar, RecipeAddition::Stage::Packaging, 0.13);
   QCOMPARE(recipe->og(), og);
   QCOMPARE(recipe->fg(), fg);
   QCOMPARE(recipe->ABV_pct(), abv_pct);
   QCOMPARE(brewLog->calculateBrewhouseEfficiency_pct(), brewhouseEfficiency_pct);

   //
   // As a check that this is testing something, the same sugar does count if we add it earlier.  130 g of sucrose in 20
   // L is about 2.5 points.
   //
   for (auto const stage : {RecipeAddition::Stage::Boil, RecipeAddition::Stage::Fermentation}) {
      primingSugar->setStage(stage);
      QVERIFY(fuzzyComp(recipe->og(), og + 0.0025, 0.0002));
      QVERIFY(recipe->ABV_pct() > abv_pct);
      QVERIFY(brewLog->calculateBrewhouseEfficiency_pct() < brewhouseEfficiency_pct);
   }
   primingSugar->setStage(RecipeAddition::Stage::Packaging);
   QCOMPARE(recipe->og(), og);
   return;
}

void RecipeCalcTests::testGrainInMash() {
   double constexpr thickness_LKg = 2.7;
   double constexpr tolerance     = 0.0001;
   using Type  = Fermentable::Type;
   using Stage = RecipeAddition::Stage;

   auto recipe = std::make_shared<Recipe>("Grain in mash test recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->nonOptBoil()->setPreBoilSize_l(25.0);

   auto addFermentable = [&](QString const & name, Type const type, Stage const stage, double const mass_kg) {
      auto fermentable = std::make_shared<Fermentable>(name);
      fermentable->setType(type);
      fermentable->setFineGrindYield_pct(70.0);
      ObjectStoreWrapper::insert(fermentable);
      auto addition = std::make_shared<RecipeAdditionFermentable>(name);
      addition->setFermentable(fermentable.get());
      addition->setStage(stage);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      addition->setQuantity(mass_kg);
      recipe->addAddition(addition);
      return fermentable;
   };

   addFermentable("Grain in mash test malt", Type::Grain, Stage::Mash, 4.0);
   QVERIFY(fuzzyComp(recipe->grainsInMash_kg(), 4.0, tolerance));
   double const maltStrikeWater_l = recipe->targetStrikeWater_l(thickness_LKg);
   double const maltTotalWater_l  = recipe->targetTotalMashVol_l();

   //
   // 1 kg of flaked oats needs the same water whichever of the two types it has
   //
   auto const flakedOats = addFermentable("Grain in mash test flaked oats", Type::Other_Adjunct, Stage::Mash, 1.0);
   for (auto const type : {Type::Other_Adjunct, Type::Grain}) {
      flakedOats->setType(type);
      QVERIFY(fuzzyComp(recipe->grainsInMash_kg(), 5.0, tolerance));
      QVERIFY(fuzzyComp(recipe->grains_kg      (), 5.0, tolerance));
      QVERIFY(fuzzyComp(recipe->targetStrikeWater_l(thickness_LKg), maltStrikeWater_l + thickness_LKg, tolerance));
      QVERIFY(fuzzyComp(recipe->targetTotalMashVol_l(),
                        maltTotalWater_l + PhysicalConstants::grainAbsorption_Lkg,
                        tolerance));
   }

   //
   // Things that dissolve don't count, even if they are in the mash
   //
   for (auto const type : {Type::Sugar, Type::Extract, Type::Dry_Extract, Type::Fruit, Type::Juice, Type::Honey}) {
      addFermentable(QString{"Grain in mash test type %1"}.arg(static_cast<int>(type)), type, Stage::Mash, 0.5);
      QVERIFY2(fuzzyComp(recipe->grainsInMash_kg(), 5.0, tolerance),
               qPrintable(Fermentable::typeStringMapping[type]));
   }

   //
   // Grain that isn't in the mash only counts towards the total
   //
   addFermentable("Grain in mash test late oats", Type::Other_Adjunct, Stage::Boil, 0.3);
   QVERIFY(fuzzyComp(recipe->grainsInMash_kg(), 5.0, tolerance));
   QVERIFY(fuzzyComp(recipe->grains_kg      (), 5.3, tolerance));
   return;
}

void RecipeCalcTests::testIngredientTotals() {
   double constexpr tolerance = 0.0001;
   using Stage = RecipeAddition::Stage;

   auto recipe = std::make_shared<Recipe>("Ingredient totals test recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);

   QVERIFY(fuzzyComp(recipe->totalFermentables_kg(), 0.0, tolerance));
   QVERIFY(RecipeUtils::describeHopTotals(*recipe).isEmpty());

   //
   // The total for fermentables includes everything, whatever its type and whenever it is added.  Things measured by volume
   // are converted.
   //
   auto addFermentable = [&](Fermentable::Type const type,
                             Stage const stage,
                             double const quantity,
                             Measurement::PhysicalQuantity const measure) {
      auto const name = QString{"Ingredient totals test %1"}.arg(Fermentable::typeStringMapping[type]);
      auto fermentable = std::make_shared<Fermentable>(name);
      fermentable->setType(type);
      fermentable->setFineGrindYield_pct(75.0);
      ObjectStoreWrapper::insert(fermentable);
      auto addition = std::make_shared<RecipeAdditionFermentable>(name);
      addition->setFermentable(fermentable.get());
      addition->setStage(stage);
      addition->setMeasure(measure);
      addition->setQuantity(quantity);
      return recipe->addAddition(addition);
   };
   auto const grain =
      addFermentable(Fermentable::Type::Grain  , Stage::Mash     , 5.0, Measurement::PhysicalQuantity::Mass  );
   addFermentable(   Fermentable::Type::Sugar  , Stage::Packaging, 0.1, Measurement::PhysicalQuantity::Mass  );
   addFermentable(   Fermentable::Type::Extract, Stage::Boil     , 1.0, Measurement::PhysicalQuantity::Volume);
   QVERIFY(fuzzyComp(recipe->totalFermentables_kg(),
                     5.1 + PhysicalConstants::Density::liquidExtract_kgL,
                     tolerance));
   QVERIFY(fuzzyComp(recipe->grainsInMash_kg(), 5.0, tolerance));
   grain->setQuantity(4.0);
   QVERIFY(fuzzyComp(recipe->totalFermentables_kg(),
                     4.1 + PhysicalConstants::Density::liquidExtract_kgL,
                     tolerance));

   //
   // For hops, we keep mass and volume separate, and say how much is dry hop
   //
   auto hop = std::make_shared<Hop>("Ingredient totals test hop");
   hop->setAlpha_pct(10.0);
   ObjectStoreWrapper::insert(hop);
   auto addHop = [&](Stage const stage, double const quantity, Measurement::PhysicalQuantity const measure) {
      auto addition = std::make_shared<RecipeAdditionHop>(hop->name());
      addition->setHop(hop.get());
      addition->setStage(stage);
      addition->setMeasure(measure);
      addition->setQuantity(quantity);
      recipe->addAddition(addition);
      return;
   };
   auto const grams       = [](double const val) {
      return Measurement::displayAmount(Measurement::Amount{val / 1000.0, Measurement::Units::kilograms}, 1);
   };
   auto const milliliters = [](double const val) {
      return Measurement::displayAmount(Measurement::Amount{val / 1000.0, Measurement::Units::liters}, 1);
   };

   addHop(Stage::Boil, 0.070, Measurement::PhysicalQuantity::Mass);
   QCOMPARE(RecipeUtils::describeHopTotals(*recipe), grams(70.0));

   addHop(Stage::Fermentation, 0.040, Measurement::PhysicalQuantity::Mass);
   addHop(Stage::Packaging   , 0.010, Measurement::PhysicalQuantity::Mass);
   auto const totals = RecipeUtils::hopTotals(*recipe);
   QVERIFY(fuzzyComp(totals.mass_kg  , 0.120, tolerance));
   QVERIFY(fuzzyComp(totals.dryHop_kg, 0.050, tolerance));
   QVERIFY(fuzzyComp(totals.volume_l , 0.0  , tolerance));
   QCOMPARE(RecipeUtils::describeHopTotals(*recipe), QString("%1 (%2 dry hop)").arg(grams(120.0), grams(50.0)));

   addHop(Stage::Boil, 0.005, Measurement::PhysicalQuantity::Volume);
   QCOMPARE(RecipeUtils::describeHopTotals(*recipe),
            QString("%1 (%2 dry hop) + %3").arg(grams(120.0), grams(50.0), milliliters(5.0)));
   return;
}

void RecipeCalcTests::testOgCorrectionForRecipe() {
   // We want to change the recipe without that creating a new version of it
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   auto equipment = std::make_shared<Equipment>("OG correction test equipment");
   equipment->setFvBatchSize_l(20.0);
   equipment->setKettleEvaporationPerHour_l(3.0);
   equipment->setKettleTrubChillerLoss_l(1.0);
   ObjectStoreWrapper::insert(equipment);

   auto grain = std::make_shared<Fermentable>("OG correction test grain");
   grain->setType(Fermentable::Type::Grain);
   grain->setFineGrindYield_pct(80.0);
   ObjectStoreWrapper::insert(grain);

   auto extract = std::make_shared<Fermentable>("OG correction test extract");
   extract->setType(Fermentable::Type::Dry_Extract);
   extract->setFineGrindYield_pct(97.0);
   ObjectStoreWrapper::insert(extract);

   auto recipe = std::make_shared<Recipe>("OG correction test recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   recipe->setBrewhouseEfficiency_pct(70.0);
   recipe->setEquipment(equipment);
   recipe->nonOptBoil()->setBoilTime_mins(60.0);
   recipe->nonOptBoil()->setPreBoilSize_l(24.0);

   auto addFermentable = [&](Fermentable & fermentable,
                             double const quantity_kg,
                             RecipeAddition::Stage const stage,
                             std::optional<double> const addAtTime_mins = std::nullopt) {
      auto addition = std::make_shared<RecipeAdditionFermentable>(fermentable.name());
      addition->setFermentable(&fermentable);
      addition->setStage(stage);
      addition->setQuantity(quantity_kg);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      if (addAtTime_mins) {
         addition->setAddAtTime_mins(addAtTime_mins);
      }
      recipe->addAddition(addition);
      return;
   };
   auto matchesRecipe = [&]() {
      auto const prediction = OgCorrection::predict(
         OgCorrection::inputsForRecipe(*recipe,
                                       recipe->boilGrav(),
                                       recipe->nonOptBoil()->preBoilSize_l().value_or(0.0),
                                       recipe->topUpPreFermentation_l().value_or(0.0))
      );
      qDebug() <<
         Q_FUNC_INFO << "Recipe OG:" << recipe->og() << ", predicted:" << (prediction ? prediction->og_sg : 0.0) <<
         ", late sugar in kettle:" << recipe->lateSugars().inKettle_kg << "kg";
      // Similarly, if everything goes to plan, the projected OG in the brew log should be the recipe's OG
      auto brewLog = std::make_shared<BrewLog>(*recipe);
      brewLog->populateNote(recipe.get());
      if (!fuzzyComp(brewLog->calculateOg(), recipe->og(), 0.0001)) {
         qCritical() << Q_FUNC_INFO << "Projected OG in brew log is" << brewLog->calculateOg();
         return false;
      }
      return prediction &&
             fuzzyComp(prediction->og_sg              , recipe->og()                 , 0.0001) &&
             fuzzyComp(prediction->endOfBoilGravity_sg, recipe->endOfBoilGravity_sg(), 0.0001) &&
             fuzzyComp(prediction->batchSize_l        , recipe->batchSize_l()        , 0.0001);
   };

   // All grain
   addFermentable(*grain, 4.0, RecipeAddition::Stage::Mash);
   QCOMPARE(recipe->lateSugars().inFermenter_kg, 0.0);
   QVERIFY(recipe->lateSugars().inKettle_kg < 0.000001);
   QVERIFY(matchesRecipe());

   // Partial boil
   recipe->nonOptBoil()->setPreBoilSize_l(14.0);
   recipe->setTopUpPreFermentation_l(10.0);
   QVERIFY(matchesRecipe());

   // Extract 10 minutes before the end of the boil, which won't be in the pre-boil gravity
   double const ogBefore = recipe->og();
   double const boilGravBefore = recipe->boilGrav();
   addFermentable(*extract, 0.5, RecipeAddition::Stage::Boil, 10.0);
   qDebug() << Q_FUNC_INFO << "OG" << ogBefore << "->" << recipe->og() << ", boil" << boilGravBefore << "->" << recipe->boilGrav();
   QVERIFY(recipe->og() > ogBefore + 0.005);
   QVERIFY(fuzzyComp(recipe->lateSugars().inKettle_kg, 0.485, 0.001));
   QVERIFY(matchesRecipe());

   // Extract in the fermenter
   addFermentable(*extract, 0.5, RecipeAddition::Stage::Fermentation);
   QVERIFY(fuzzyComp(recipe->lateSugars().inFermenter_kg, 0.485, 0.001));
   QVERIFY(matchesRecipe());
   return;
}
