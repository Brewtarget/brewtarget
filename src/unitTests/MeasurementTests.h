/*======================================================================================================================
 * unitTests/MeasurementTests.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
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
#ifndef UNITTESTS_MEASUREMENTTESTS_H
#define UNITTESTS_MEASUREMENTTESTS_H
#pragma once

#include <memory>

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for measurement units, unit conversions and number parsing
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class MeasurementTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   MeasurementTests();
   virtual ~MeasurementTests();

private:
   // Private implementation details - see https://herbsutter.com/gotw/_100/
   class impl;
   std::unique_ptr<impl> pimpl;

private slots:
   //! \brief Verify conversion between US Customary & Metric units etc
   void testUnitConversions();

   /**
    * \brief Verify that, for every \c Measurement::Unit, \c fromCanonical is the inverse of \c toCanonical.  (These
    *        are coded separately for non-linear units, so it's easy to get one of them wrong.)
    */
   void testUnitInverses();

   /**
    * \brief Verify every unit against legal definitions, manufacturers' data, etc -- ie numbers that we did not work out
    *        ourselves.
    */
   void testUnitsAgainstReferences();

   /**
    * \brief Verify that units that are a combination of two others (eg "gal/lb") are the size that their names say they
    *        are.
    */
   void testUnitNamesMatchFactors();

   //! \brief Verify that, whatever units we use to display something, we can read back what we displayed
   void testDisplayAndReread();

   //! \brief Verify that low diastatic power is never negative, and can be converted between units without losing anything
   void testLowDiastaticPower();

   /**
    * \brief Verify that, for typical amounts of things, the units in which we choose to display them give sensible
    *        numbers (ie neither very large nor very small).
    */
   void testTypicalAmountsAreReadable();

   //! \brief Verify the units in which we choose to display volume per mass (eg mash thickness)
   void testVolumePerMassDisplay();

   /**
    * \brief Verify that, in every \c Measurement::UnitSystem, the units are listed from smallest to largest.  (If not,
    *        we'll choose the wrong units in which to display things.)
    */
   void testUnitsAreSmallestToLargest();

   //! \brief Verify various number extractions and conversions, including with localisation.
   void testNumberDisplayAndParsing();

   /**
    * \brief Verify what happens when the user enters something that isn't a number for a physical quantity: an optional
    *        field should end up blank and a required one should be 0.
    */
   void testInputThatIsNotANumber();

   /**
    * \brief Verify that \c Localization::findNumber does the right thing with different decimal and thousands
    *        separators in different locales, and with fractions and negative numbers.
    */
   void testFindNumber();

   /**
    * \brief Verify that we accept different ways of writing the names of units, and amounts in more than one unit, but
    *        that we don't accept units that we don't recognise or negative amounts that make no sense.
    */
   void testAmountParsing();

   /**
    * \brief Verify that all the names of a unit refer to it, and not to some other unit in the same \c UnitSystem
    */
   void testUnitNamesAreUnique();

   /**
    * \brief Verify that we correct input where it is safe to infer what the user meant, eg 1018 or 18 for a specific
    *        gravity, or 0.75 for an efficiency, that we refuse it when we know it is wrong but can't tell what was
    *        meant, and that we don't change anything that is already valid.
    */
   void testInputCorrection();

   /**
    * \brief Verify that names that are in both US Customary and Imperial units (eg "gal") mean what they should
    */
   void testUsVersusImperial();

   /**
    * \brief Verify that we display unit names in the current language, and accept them in both that language and
    * English
    */
   void testTranslatedUnitNames();

   /**
    * \brief Verify that we put names in lower case in the middle of sentences, except in German
    */
   void testNameForMidSentence();

   /**
    * \brief Verify other conversions that warrant their own algorithms.
    *
    *        This is usually things where we have a formula in one direction but do some root-finding for the inverse
    *        function because there isn't a non-horrible formula in that direction.
    */
   void testAlgorithms();

   /**
    * \brief Verify the refractometer formulae and wort correction factor handling in \c RefractometerMethods
    */
   void testRefractometer();

   /**
    * \brief Verify conversions between specific gravity and Plato/Brix, including below SG 1.000
    */
   void testPlatoAndBrix();

   /**
    * \brief Verify \c PhysicalConstants::Density::waterAt_kgL against published values
    */
   void testWaterDensity();

   /**
    * \brief Verify \c Algorithms::WortComposition (extract mass, boiling down and diluting)
    */
   void testWortComposition();

   /**
    * \brief Verify the priming calculations in \c Priming (residual CO2, sugar, dry malt extract, speise and krausen)
    */
   void testPriming();

   /**
    * \brief Verify that the user can choose the number of decimal places for a percentage field (via its
    *        \c SmartLabel), and that showing a value rounded does not change the value we read back from the field.
    */
   void testPercentageDecimalPlaces();

   /**
    * \brief Verify that, for a \c NonPhysicalQuantity::Dimensionless number, the number of decimal places is a maximum
    *        (ie we don't show trailing zeroes after the decimal point) and that the user can choose it.
    */
   void testDimensionlessDecimalPlaces();

   /**
    * \brief Verify that \c CurrencyAmount uses the right number of decimal places for each currency (eg 2 for euros,
    *        0 for Japanese yen, 3 for Kuwaiti dinars), and that the table of currencies is sorted (as
    *        \c CurrencyInfo::getFromIsoAlphabeticCode relies on this).
    */
   void testCurrencyAmount();
};

#endif
