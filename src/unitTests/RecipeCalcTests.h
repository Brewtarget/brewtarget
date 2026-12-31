/*======================================================================================================================
 * unitTests/RecipeCalcTests.h is part of Brewtarget, and is copyright the following authors 2009-2026:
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
#ifndef UNITTESTS_RECIPECALCTESTS_H
#define UNITTESTS_RECIPECALCTESTS_H
#pragma once

#include <memory>

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for recipe calculations, inventory, etc
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class RecipeCalcTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   RecipeCalcTests();
   virtual ~RecipeCalcTests();

protected:
   //! \brief Run once before all test functions in this class.  Creates fixtures used by the test functions.
   void initTestClass() override;

private:
   // Private implementation details - see https://herbsutter.com/gotw/_100/
   class impl;
   std::unique_ptr<impl> pimpl;

private slots:
   //! \brief Verify a simple all-grain recipe against independently-calculated OG, FG, ABV, energy, color and IBU
   void recipeCalcTest_allGrain();

   //! \brief Verify post-boil losses do not affect OG
   void postBoilLossOgTest();

   /**
    * \brief Verify that the calculated results (OG, FG, IBU, etc) for all the recipes in the default content are the same
    *        as those in \c testData/defaultRecipeResults.csv.  This is to catch unintended changes.  If a change is
    *        intended, then running this test with environment variable DEFAULT_RECIPE_RESULTS_FILE set will write a new
    *        version of the file.  The diff will then show the effect of the change on a wide range of recipes.
    */
   void testDefaultRecipes();

   /**
    * \brief Verify that the timing of boil additions (including post-boil/whirlpool additions and additions with a
    *        step but no time) is handled correctly in IBU calculations and in generated instructions.  See
    *        https://github.com/Brewtarget/brewtarget/issues/1167 and
    *        https://github.com/Brewtarget/brewtarget/issues/1168
    */
   void testBoilAdditionTiming();

   /**
    * \brief Verify that a boil step with no start/end temperature is treated as being at boiling.  See
    *        https://github.com/Brewtarget/brewtarget/issues/1165
    */
   void testBoilStepsWithoutTemperatures();

   /**
    * \brief Verify that boil steps are classified as pre-boil, boil proper and post-boil by their temperatures and
    *        order, per the dotBeer rules (see \c Boil::stepPhases).
    */
   void testBoilStepPhases();

   /**
    * \brief Verify that changes to a recipe's boil, and to its boil steps, are reflected in the recipe's calculated
    *        values (IBUs, volumes, gravities) without an explicit recalculation.
    */
   void testBoilChangesRecalculate();

   /**
    * \brief Verify IBU calculations for hops in hot wort after flameout -- eg flameout, whirlpool and hop stand
    *        additions, and boil additions while the wort cools.  See https://github.com/Brewtarget/brewtarget/issues/774
    */
   void testPostBoilIbus();

   /**
    * \brief Verify that the ramp time of a post-boil step is handled correctly in the post-boil temperature profile,
    *        the timing of post-boil additions and the resulting IBUs.  Also verify that mIBU uses the kettle volume at
    *        flameout for the rate of natural cooling.
    */
   void testPostBoilRampTime();

   /**
    * \brief Verify the Garetz, Daniels, Mosher, Burch and SMPH IBU formulae, including against John-Paul Hosom's
    *        published SMPH worked examples.
    */
   void testIbuFormulas();

   /**
    * \brief \c IbuMethods::UtilizationTable lookups (both step conventions, linear interpolation, clamping, and tables
    *        that depend on gravity as well as time), plus the flags from IbuMethods' table of formulae
    */
   void testUtilizationTable();

   /**
    * \brief Provides the test cases for \c testMosherBurchInterpolation()
    *
    *        Qt Test calls this function automatically before running \c testMosherBurchInterpolation(), because its
    *        name is the test name followed by \c _data.  The test then runs once for each row defined here.
    *
    *        The cases cover Mosher interpolation for whole hops and pellets, including off-center points, the first
    *        five minutes of the boil and values outside the tables, as well as the boundaries between Burch's time
    *        bands.  They also include one random sample from every cell of each Mosher grid, generated with a fixed
    *        seed so that the results are reproducible.
    *
    *        Each row contains the IBU formula, whether the hops are pellets, the boil time in minutes, the wort
    *        specific gravity and the expected utilization percentage.
    */
   void testMosherBurchInterpolation_data();

   /**
    * \brief Verify Mosher interpolation and clamping, and Burch band boundaries
    *
    *        Runs once for each row provided by \c testMosherBurchInterpolation_data() and compares the calculated
    *        utilization with the expected value.  For Mosher, also checks that values outside the table are clamped
    *        to its edges, and that utilization does not decrease with a longer boil or increase with a higher gravity.
    */
   void testMosherBurchInterpolation();

   //! \brief \c IbuMethods::checkInputRanges, ie which IBU inputs are outside the range the formula was designed for
   void testIbuInputRanges();

   //! \brief Unit test: verify we can set and read inventory via Qt Properties
   void testInventory();

   /**
    * \brief Check the "Stock Check" calculations (see \c IngredientRequirement): adding up multiple additions of the
    *        same ingredient, batch multipliers and multiple recipes, expired stock, stock on order, and stock measured
    *        differently from the recipe (eg by mass rather than volume).
    */
   void testStockCheck();

   /**
    * \brief Check the "Brew-Ready Beers" calculations (see \c RecipeStockStatus and \c StockOverview): matching stock to
    *        ingredients by name, ingredients that are assumed always to be on hand, stock past its best before date,
    *        stock on order, which recipes are included, and the order of the results.
    */
   void testBrewReadyBeers();

   /**
    * \brief Check that, for a yeast with a packet size, we convert between packets and mass when checking and using
    *        stock (and that we don't when there's no packet size).
    */
   void testYeastPacketStock();

   /**
    * \brief Check the water volume calculations for the mash, in particular that:
    *          - mash tun foundation volume (eg space below the malt pipe in an all-in-one system) is added to the strike
    *            water, but is recovered (ie does not reduce the wort that reaches the boil, nor change the total water)
    *          - mash tun and lauter tun losses are allowed for exactly once in the total water, and are lost
    *          - the above works the same whether or not the brewer has a separate lauter tun
    */
   void testMashWaterVolumes();

   /**
    * \brief Check that a new brew log's expected (and initial measured) volumes are the ones the recipe is designed
    *        around (target pre-boil volume, that less boil-off, and the batch size) even if the water in the mash
    *        would not give them, and that the shortfall in mash water is reported.  See
    *        https://github.com/Brewtarget/brewtarget/issues/534
    */
   void testBrewLogVolumes();

   /**
    * \brief Check brew logs handle top-up water, especially in the forecast of OG from pre-boil gravity
    */
   void testBrewLogTopUpWater();

   /**
    * \brief Check that a brew log's efficiency into the boil kettle is a percentage of all the sugar available from
    *        what's in the wort at the start of the boil (and not, eg, of what the recipe expects)
    */
   void testGrainToKettleEfficiency();
   void testBrewhouseEfficiencyToPlan();
   void testScaleRecipe();
   void testPrintingBrewLog();

   /**
    * \brief Check that the ABV a brew log takes from the recipe isn't changed by measuring the OG (which should instead
    *        change the forecast ABV)
    */
   void testBrewLogAbv();

   /**
    * \brief Check that wort lost with kettle hops (Equipment hop absorption rates) is counted as a kettle loss, that
    *        only boil-stage hops of the relevant forms count, and that a calculated pre-boil size follows the kettle
    *        hops, but a pre-boil size the user has chosen, or a locked boil, does not.  See
    *        https://github.com/Brewtarget/brewtarget/issues/616
    */
   void testKettleHopAbsorption();

   /**
    * \brief Check that changing the recipe's (target) batch size moves the pre-boil size with it, keeping any allowance
    *        the user has added, but not for a locked or shared boil; and that, after the batch size has changed, the
    *        pre-boil size still follows the kettle hops.  See https://github.com/Brewtarget/brewtarget/issues/938
    */
   void testPreBoilFollowsBatchSize();

   /**
    * \brief Check the packaged volume: batch size less fermentor loss, dry hop absorption (but not kettle or keg hops)
    *        and the losses of aging and packaging vessels that are used.  Also that a new brew log's final volume
    *        starts from it.  See https://github.com/Brewtarget/brewtarget/issues/616
    */
   void testPackagedVolume();

   /**
    * \brief Check when we warn that the calculated volume into the fermenter is not close to the target batch size,
    *        including when there is so little water in the mash that the calculated volume is negative
    */
   void testBatchSizeShortfall();

   /**
    * \brief Check that the water to heat for the "Heat water" brew day instruction allows for the hot liquor tank loss,
    *        but only when the HLT is used (ie has a volume) and there are infusions to heat water for.
    */
   void testHltLossInWaterToHeat();

   /**
    * \brief Check that the BeerXML-style evaporation rate (percent per hour) is relative to the boil size, and is kept
    *        consistent with the evaporation rate we actually use (liters per hour).
    */
   void testEvaporationRate();

   /**
    * \brief Check that vessel capacities are kept separate from default batch size and pre-boil volume, including the
    *        fallbacks we use when a file only gives us some of them.
    */
   void testEquipmentDefaultVolumes();

   /**
    * \brief Check where we get the mash tun's heat capacity and temperature from for strike water calculations: the
    *        equipment in preference to the (deprecated) fields on the Mash, and nothing at all if the mash happens in
    *        the kettle.
    */
   void testMashTunHeatCapacity();

   /**
    * \brief Verify that water alkalinity (used for residual alkalinity in the water adjuster) comes from bicarbonate and
    *        carbonate when alkalinity itself is not set (as is the case for all imported water profiles)
    */
   void testWaterAlkalinity();

   /**
    * \brief Verify that fermentables added after the boil proper (in a post-boil step, during fermentation or at
    *        packaging) do not contribute to the boil gravity (and hence do not affect IBUs), whereas ones added during
    *        the boil proper do.  See https://github.com/Brewtarget/brewtarget/issues/438
    */
   void testLateFermentableAdditions();

   /**
    * \brief Verify that the gravity used in IBU calculations is the average over the time each hop addition spends in
    *        the boil, taking into account evaporation and fermentables added part-way through the boil (eg late
    *        extract additions), whereas the pre-boil gravity only counts what is in the wort at the start of the boil.
    */
   void testTimeWeightedBoilGravity();

   /**
    * \brief Verify that, when mash (or boil or fermentation) steps are reordered, inserted, deleted or replaced, the
    *        step numbers of the recipe additions that refer to them are updated to match.  Also tests
    *        \c OwnedSetHelper::oldToNewPositions directly.
    */
   void testAdditionStepsFollowStepChanges();

   /**
    * \brief Verify that \c Mash::finalRestTemp_c (used for the brew log's final mash temperature) ignores sparge steps
    *        and any mash-out.
    */
   void testMashFinalRestTemp();

   /**
    * \brief Kettle souring (see \c MashStep::isWortSouring): a souring culture pitched in the mash or kettle doesn't
    *        affect FG or the yeast flocculation used by SMPH; the souring step's end pH is used for the post-boil pH
    *        for SMPH if no boil step has a pH; and the brewing instructions name the souring culture.
    */
   void testKettleSouring();

   /**
    * \brief Verify that taking a snapshot of a recipe (ie copying it and making the copy the original's ancestor, as
    *        the "Snapshot Recipe" context menu action and automatic versioning both do) works for a recipe with first
    *        wort, boil and post-boil hop additions.  In particular:
    *          - The copy constructor can do its calculations, even though the copy's additions do not yet know which
    *            recipe they belong to (because the copy does not yet have an ID).  See
    *            https://github.com/Brewken/brewken/pull/169
    *          - The copy is a deep copy of the additions, but shares the boil, equipment etc, and its calculated values
    *            match the original's both before and after it is stored
    *          - The ancestry is set up correctly, and changes to the copy do not affect the original
    *          - The same is true when the snapshot is made by automatic versioning
    */
   void testRecipeSnapshot();

   /**
    * \brief Time in the boil is limited to the boil.  A longer addition time, including one entered in weeks or as
    *        +infinity, is the whole boil.  Zero, negative, and NaN do not start the kettle-gravity integration.
    */
   void testKettleGravityAveragingInterval_data();
   void testKettleGravityAveragingInterval();

   /**
    * \brief Check that, in a recipe's table of fermentables, we can't blank out the yield of a fermentable that has no
    *        other yield -- see \c Fermentable::hasYield -- or set it to more than 100%.
    */
   void testCannotRemoveOnlyYield();

   /**
    * \brief Check the limits on the yields of a fermentable, and that a potential yield below 1.000 does not give a
    *        negative yield.
    */
   void testPotentialYield();

   /**
    * \brief Check the effect of \c Recipe::topUpPreBoil_l and \c Recipe::topUpPreFermentation_l on volumes, including
    *        what we assume when they are not set
    */
   void testTopUpWater();

   /**
    * \brief Check gravities at each stage (before pre-boil top-up, start of boil, end of boil and OG) when water is added to the
    *        kettle and/or the fermenter, and some wort is lost in between
    */
   void testTopUpWaterGravities();

   /**
    * \brief Check that, if the pre-boil measurements are what the recipe expects, then \c OgCorrectionTool and the
    *        brew log both predict the recipe's OG, including when there are losses, top-up water, and extract added late
    *        in the boil or in the fermenter
    */
   void testOgCorrectionForRecipe();

   /**
    * \brief Check that every IBU formula allows for wort being diluted in the fermenter
    */
   void testTopUpWaterIbus();

   /**
    * \brief Check that a newly-added yeast is used in the FG calculation and the instructions, and that we only treat
    *        yeast added in the mash as a souring culture if there is something else to ferment the beer
    */
   void testYeastAdditionStage();

   /**
    * \brief Check that priming sugar, ie a fermentable added at packaging, does not affect the calculated OG, FG and
    *        ABV, nor the efficiency calculated from the OG measured on brew day
    */
   void testPrimingSugar();

   /**
    * \brief Check that flaked cereals, rice hulls, etc count towards the amount of grain in the mash, and therefore the
    *        mash water, even if their type is "Other Adjunct" rather than "Grain", but that sugars and extracts don't
    */
   void testGrainInMash();

   /**
    * \brief Check the total amounts of fermentables and hops we show for a recipe
    */
   void testIngredientTotals();
};

#endif
