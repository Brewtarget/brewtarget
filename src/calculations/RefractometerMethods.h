/*======================================================================================================================
 * calculations/RefractometerMethods.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef CALCULATIONS_REFRACTOMETERMETHODS_H
#define CALCULATIONS_REFRACTOMETERMETHODS_H
#pragma once

#include <optional>

#include "utils/BtStringConst.h"
#include "utils/EnumStringMapping.h"

class QString;

//======================================================================================================================
//========================================== Start of property name constants ==========================================
// See comment in measurement/IbuMethods.h
//
#define AddPropertyName(property) namespace PropertyNames::RefractometerMethods { inline BtStringConst const property{#property}; }
AddPropertyName(formula)
#undef AddPropertyName
//=========================================== End of property name constants ===========================================
//======================================================================================================================

/*!
 * \namespace RefractometerMethods
 *
 * \brief Converting refractometer readings to specific gravity.
 *
 *        A refractometer measures refractive index, and displays it on a Brix scale (ie as the percentage by mass of
 *        sucrose in a pure sucrose solution that would have the same refractive index).  To use the readings for wort
 *        and beer, we need to make two corrections:
 *
 *          - Wort is not a pure sucrose solution, so, even for unfermented wort, a refractometer's Brix reading is not
 *            the same as the Plato reading you would get from a hydrometer.  The ratio between the two (Brix reading /
 *            true Plato) is the "wort correction factor" (WCF).  It depends on the instrument as well as on the wort,
 *            so brewers are encouraged to measure it for themselves, but a typical value is about 1.04.  Note that
 *            this correction applies only to refractometer readings -- an original gravity measured with a hydrometer
 *            is already a true value and should NOT be divided by the WCF.
 *
 *          - Once fermentation has started, alcohol (which has a higher refractive index than water) skews the
 *            reading.  Working out the specific gravity of partly or fully fermented beer therefore needs both the
 *            original (unfermented) reading and the current reading, fed into an empirical formula.
 *
 *        There are several such formulae, and brewers do not agree on which is best -- it seems to vary with the beer,
 *        the yeast and the instrument -- so we let the user choose.
 *
 *        We used to use Louis K. Bonham's formula ("The Use of Handheld Refractometers by Homebrewers", Zymurgy,
 *        January/February 2001, via http://primetab.com/formulas.html).  This is not offered any more as Sean Terrill
 *        showed it consistently underestimates final gravity, and both the formulae below are generally regarded as
 *        better.
 */
namespace RefractometerMethods {
   QString localisedName_formula();

   //! \brief The formula used to estimate the specific gravity of (partly) fermented wort from refractometer readings
   enum class RefractometerFormula {
      /**
       * Petr Novotný's quadratic formula, from "Revisiting The Refractometer", Zymurgy, July/August 2017 (see also
       * https://www.diversity.beer/2017/01/pocitame-nova-korekce-refraktometru.html).  Derived from data on many
       * production samples from Budějovický Budvar taken at all stages of fermentation, so, unlike Terrill's
       * formulae, it is intended to be accurate during fermentation as well as at the end.  The author says it is a
       * little more precise than his linear formula.
       */
      NovotnyQuadratic,
      //! Petr Novotný's linear formula -- see \c NovotnyQuadratic
      NovotnyLinear,
      /**
       * Sean Terrill's "new cubic" formula -- see http://seanterrill.com/2011/04/07/refractometer-fg-results/.  This
       * was fitted to well-fermented beers (73-91% apparent attenuation), so is not expected to be accurate early in
       * fermentation.
       */
      TerrillCubic,
      //! Sean Terrill's "new linear" formula -- see \c TerrillCubic
      TerrillLinear,
   };

   /*!
    * \brief Mapping between \c RefractometerMethods::RefractometerFormula and string values suitable for serialisation
    *        in \c PersistentSettings, etc.
    */
   extern EnumStringMapping const formulaStringMapping;

   /*!
    * \brief Localised names of \c RefractometerMethods::RefractometerFormula values suitable for displaying to the end
    *        user
    */
   extern EnumDisplayNameMapping const formulaDisplayNames;

   //! \brief The currently-selected formula
   extern RefractometerFormula formula;

   /**
    * \brief Default wort correction factor (WCF).  Per the comment above, users are encouraged to measure the value
    *        for their own refractometer, but 1.04 is the typical value, and the default in most other calculators.
    */
   inline double constexpr default_wortCorrectionFactor = 1.04;

   //! \brief The currently-selected wort correction factor
   extern double wortCorrectionFactor;

   /**
    * \brief Published wort correction factors are mostly in the range 1.00 to 1.06.  We allow a wider range than that,
    *        but anything well outside it is almost certainly a typo or a corrupted setting.
    */
   inline double constexpr minPlausibleWortCorrectionFactor = 0.8;
   inline double constexpr maxPlausibleWortCorrectionFactor = 1.2;
   [[nodiscard]] bool isPlausibleWortCorrectionFactor(double wcf);

   extern TypeLookup const typeLookup;

   void loadSettings();
   void saveSettings();

   /**
    * \brief Estimate the specific gravity of fermenting or fermented wort from refractometer readings, using the
    *        current \c formula.
    *
    * \param originalExtract_plato The original extract, as true Plato.  If this comes from a refractometer reading,
    *                              the caller should already have divided it by the wort correction factor.  (It is
    *                              done this way round so that the caller can instead supply a value derived from a
    *                              hydrometer reading of the original gravity, which needs no correction.)
    * \param currentReading_brix   The current refractometer reading, uncorrected (ie as read off the instrument).
    *                              We apply the wort correction factor ourselves.
    *
    * \return Specific gravity (20°C/20°C)
    */
   double apparentSg(double originalExtract_plato, double currentReading_brix);

   /**
    * \brief Work out the wort correction factor implied by a refractometer reading and a hydrometer reading of the same
    *        unfermented wort.
    *
    * \param reading_brix Refractometer reading
    * \param sg           Hydrometer reading (20°C/20°C)
    *
    * \return \c std::nullopt if the inputs don't make sense (eg SG of water or less)
    */
   std::optional<double> impliedWortCorrectionFactor(double reading_brix, double sg);
}

#endif
