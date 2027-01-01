/*======================================================================================================================
 * unitTests/SerializationTests.h is part of Brewtarget, and is copyright the following authors 2009-2026:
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
#ifndef UNITTESTS_SERIALIZATIONTESTS_H
#define UNITTESTS_SERIALIZATIONTESTS_H
#pragma once

#include <memory>

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for reading and writing files -- dotBeer, BeerJSON, BeerXML
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class SerializationTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   SerializationTests();
   virtual ~SerializationTests();

protected:
   /**
    * \brief Run once before all test functions in this class.  Imports the dotBeer example files from
    *        testData/dotBeer/examples (which checks that all the valid ones can be read), so that all the test
    *        functions in this class have them to work with.
    */
   void initTestClass() override;

private:
   // Private implementation details - see https://herbsutter.com/gotw/_100/
   class impl;
   std::unique_ptr<impl> pimpl;

private slots:
   //! \brief Check calculated values on recipes imported from the dotBeer examples
   void testDotBeerImportedRecipeCalcs();

   //! \brief Check we correct (rather than reject) recipe additions for steps that don't exist
   void testDotBeerAdditionStepCorrection();

   /**
    * \brief Check brew log calculations don't give nonsense (or NaN) when gravities have not all been measured.  (This
    *        is here rather than in \c RecipeCalcTests because it uses a recipe from the dotBeer examples.)
    */
   void testBrewLogCalcs();

   //! \brief Check we give a helpful message for files written with a newer version of dotBeer than we support
   void testDotBeerVersionHandling();

   /**
    * \brief Add some things that possible with our internal data structures, but which used to give an invalid dotBeer
    *        file on export, then export the database to dotBeer, check the result, and check it can be read back in
    *        (which includes validating it against the schema).  Set environment variable DOTBEER_EXPORT_FILE to keep
    *        the exported file (eg to check it with DotBeer's validate.py).
    */
   void testDotBeerExport();

   //! \brief Check that we read the "locked" field (added in dotBeer 1.1.0) for mashes and boils
   void testDotBeerLocked();

   //! \brief Check that we read and write the recipe "target_mash_pH" field (added in dotBeer 1.1.0)
   void testDotBeerTargetMashPh();

   //! \brief Check \c Equipment::clearUnusedOptionalVessels (which the equipment editor calls on save)
   void testClearUnusedOptionalVessels();

   /**
    * \brief YIELD is required in BeerXML but \c Fermentable::fineGrindYield_pct is optional for us.  Check we write
    *        YIELD of 0 if it's not set and, when reading, treat YIELD of 0 as not set if (and only if) there is another
    *        yield.  Also check potential yield survives a BeerXML round trip.
    */
   void testBeerXmlNullYield();

   /**
    * \brief Check that a null sentinel substituted on write survives the "remove optional wrapper" step that
    *        \c JsonRecord does straight afterwards.
    */
   void testNullSentinel();

   /**
    * \brief Export the database to BeerJSON and check the result can be read back in (which includes validating it
    *        against the BeerJSON schema).  Set environment variable BEERJSON_EXPORT_FILE to keep the exported file.
    */
   void testBeerJsonRoundTrip();

   /**
    * \brief Empty optional strings and lists are left out of BeerJSON, dotBeer and BeerXML.  A field the schema
    *        requires is still written when we have no value.  JSON always writes taste.notes (possibly "") and
    *        taste.rating (including 0).  BeerXML writes TASTE_RATING even at 0 and omits a blank TASTE_NOTES.
    */
   void testOmitEmptyOptionalFields();

   /**
    * \brief Check the equipment profiles in the dotBeer AllInOneBrewingSystems.beer example are read correctly,
    *        including mash tun foundation volume and folder paths.
    */
   void testAllInOneEquipmentImport();

   /**
    * \brief Check that absorption rates in the dotBeer AmericanPaleAle.beer example are read correctly, including one in
    *        fluid ounces per ounce (for which we used to have the wrong conversion factor).
    */
   void testAbsorptionRatesImport();

   /**
    * \brief Check that we correctly read amounts in each of the units used in dotBeer and BeerJSON files for volume, mass,
    *        volume per mass, specific heat capacity, color and diastatic power
    */
   void testUnitsImport();

   /**
    * \brief Check mash tun foundation volume survives a BeerXML round trip (via our extension tag)
    */
   void testBeerXmlFoundationVolume();

   /**
    * \brief Check that, on BeerXML import, TUN_WEIGHT and TUN_SPECIFIC_HEAT on a MASH are used to fill in missing
    *        figures on the recipe's equipment, but only where that equipment is not shared with other recipes and has
    *        a separate mash tun
    */
   void testBeerXmlMashTunFigures();

   /**
    * \brief In BeerXML, TOP_UP_KETTLE and TOP_UP_WATER are on EQUIPMENT, but we hold them on \c Recipe.  Check that we
    *        can read and write them inside a RECIPE, and that we ignore them on a free-standing EQUIPMENT.
    */
   void testBeerXmlTopUpWater();

   /**
    * \brief In BeerXML, SPARGE_TEMP and PH are on MASH, but we hold them only on sparge steps.  Check that we write
    *        them from the first sparge step, and ignore them on reading.
    */
   void testBeerXmlSpargeFields();

   /**
    * \brief Check folder paths: dotBeer import into a folder other than the root; BeerXML export (relative to the
    *        folder being exported) and import (relative to the folder being imported into); and path prefixes.
    */
   void testFolderPaths();

   /**
    * \brief Check that two equipment records that differ only in a field added for BeerJSON (eg mash tun loss) are not
    *        treated as duplicates (eg on import).
    */
   void testEquipmentComparison();

   /**
    * \brief Check that a boil or fermentation in a file is not mistaken for an existing one with the same name if its steps
    *        have, eg, different times or temperatures.  Otherwise, a recipe in the file ends up using the wrong one.
    */
   void testStepDuplicates();

   //! \brief Check that numbers are written to dotBeer and BeerJSON files with enough significant figures
   void testJsonNumberPrecision();

   /**
    * \brief Check that, if we export a mash, boil or fermentation without any steps, whether on its own or as part of a
    *        recipe, the file can be read back in.  (Both dotBeer and BeerJSON need some or all of these to have steps.)
    */
   void testExportWithoutSteps();

   /**
    * \brief Check that, if we export everything and then import the resulting file, everything in it is recognised as
    *        already being in the database, ie we don't end up with duplicates.
    */
   void testReimport();

   /**
    * \brief Check vessel capacities are kept separate from default batch size and pre-boil volume in dotBeer and
    *        BeerXML, and that equipment with no mash tun (ie where the mash happens in the kettle) is read and written
    *        correctly in dotBeer.
    */
   void testEquipmentVolumes();

   /**
    * \brief Check \c Equipment::clearUnusedOptionalVessels treats the mash tun as an optional vessel
    */
   void testClearUnusedMashTun();

   /**
    * \brief BeerJSON time values are integers, written in the largest unit (seconds through weeks) for which the
    *        duration is a whole number.  60 minutes is therefore 1 hour; 90 minutes stays 90 minutes; 7.5 minutes is
    *        450 seconds.  dotBeer still writes a fractional number of minutes.
    */
   void testBeerJsonIntegerTimes_data();
   void testBeerJsonIntegerTimes();
   /**
    * \brief Check that, when reading a whole number from dotBeer or BeerJSON, we accept anything that fits in an
    *        \c int, however it is written (eg 5, 5.0 or 5e0), and that a number that does not fit gives an error, rather
    *        than being silently changed to some other number (or crashing).
    */
   void testJsonIntegerRange_data();
   void testJsonIntegerRange();
   //! Verify BeerJSON hop additions export the addition time and duration independently.
   void testBeerJsonHopAdditionTiming();

   /**
    * \brief Check \c Yeast::packetSize (Brewtarget issue 731) and \c Yeast::cellsPerPacket_billions: canonical storage, comparison, counting the recipes that
    *        measure the yeast in packets, round trip via dotBeer (\c packet_size, added in dotBeer 1.3.0), and that it
    *        is not written to BeerXML.
    */
   void testYeastPacketSize();

   /**
    * \brief Check dotBeer export and import of stock purchases and their stock uses, including: brew log references
    *        (kept when the recipe is exported, dropped when it isn't, and tolerated when the recipe is a duplicate on
    *        import); stock ordered but not received; purchases with no dates (not exported); currency amounts; and the
    *        per-batch hop and fermentable fields added in dotBeer 1.3.0.
    */
   void testDotBeerStockPurchases();

   /**
    * \brief Check that a fermentable without a (non-zero) yield in a BeerXML or BeerJSON file ends up with a yield of
    *        0, that the user is told about it when appropriate, and that it is recognised as a duplicate if we read it
    *        in again (including from dotBeer).
    */
   void testFermentableYieldRequiredOnImport();

   /**
    * \brief Check that, if there is a problem part-way through importing a file, whether with the file or with the
    *        database, nothing from the file is kept, either in the database or in memory; and that we can import it once
    *        the problem is fixed.
    */
   void testFailedImport();

   /**
    * \brief Check that all the default content files are valid UTF-8 and that none of their accented characters have been
    *        replaced by U+FFFD REPLACEMENT CHARACTER.  (This happened to DefaultContent001-OriginalDefaultData.xml in
    *        several Brewtarget releases, when a tool that assumed UTF-8 was used on the file, which was then
    *        ISO-8859-1.)
    */
   void testDefaultContentEncoding();

   /**
    * \brief Every type of yeast should survive being written to, and read back from, dotBeer and BeerXML.  The same is true of
    *        BeerJSON, except that BeerJSON 1.0 does not have a type for wheat yeasts, so they become ale ones.
    */
   void testYeastTypes();

   /**
    * \brief Check that accented characters are read in correctly from BeerXML files in ISO-8859-1 (which is what the
    *        example XML header line in the BeerXML 1.0 standard has) and in UTF-8.
    */
   void testBeerXmlEncodings();

   /**
    * \brief Check that non-ASCII characters are written to BeerXML files as numeric character references, and that they are
    *        read back in correctly.
    */
   void testBeerXmlExportNonAscii();
};

#endif