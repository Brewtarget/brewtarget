/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * calculations/ColorMethods.h is part of Brewtarget, and is copyright the following authors 2009-2026:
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
#ifndef CALCULATIONS_COLORMETHODS_H
#define CALCULATIONS_COLORMETHODS_H
#pragma once

#include "utils/BtStringConst.h"
#include "utils/EnumStringMapping.h"

class QColor;
class QString;

//======================================================================================================================
//========================================== Start of property name constants ==========================================
// See comment in measurement/IbuMethods.h
//
#define AddPropertyName(property) namespace PropertyNames::ColorMethods { inline BtStringConst const property{#property}; }
AddPropertyName(formula)
#undef AddPropertyName
//=========================================== End of property name constants ===========================================
//======================================================================================================================

/*!
 * \namespace ColorMethods
 *
 * \brief Convert malt color units to SRM, and SRM to on-screen color.
 */
namespace ColorMethods {
   QString localisedName_formula();

   //! \brief The formula used to estimate beer color from the total of malt color units (MCU).
   enum class ColorFormula {
      Mosher, // Randy Mosher's model
      Daniel, // Ray Daniels' model
      Morey , // Daniel Morey's model
   };

   /*!
    * \brief Mapping between \c ColorMethods::ColorType and string values suitable for serialisation in
    *        \c PersistentSettings, etc.
    *
    *        This can also be used to obtain the number of values of \c Type, albeit at run-time rather than
    *        compile-time.  (One day, C++ will have reflection and we won't need to do things this way.)
    */
   extern EnumStringMapping const formulaStringMapping;

   /*!
    * \brief Localised names of \c ColorMethods::ColorType values suitable for displaying to the end user
    */
   extern EnumDisplayNameMapping const formulaDisplayNames;

   extern ColorFormula formula;

   extern TypeLookup const typeLookup;

   //! \brief return the color formula name
   QString formulaName();

   void loadFormula();
   void saveFormula();

   //! Depending on selected algorithm, convert malt color units (MCU) to SRM.
   double mcuToSrm(double mcu);

   /**
    * \brief Default optical path length, in cm, through which we assume the beer is viewed.  This is the "typical
    *        sample glass width" used for the BJCP color guide
    *        (https://www.bjcp.org/education-training/education-resources/color-guide).
    */
   inline double constexpr defaultPathLength_cm = 5.0;

   /**
    * \brief Return the on-screen (sRGB) color of a beer with the given SRM, viewed through a given width of beer.
    *
    *        We use A. J. deLange's spectral model ("Color", in "Brewing Materials and Processes", Elsevier, 2016,
    *        pp. 199-249), which was derived from spectral analysis of 99 beers and was the basis of the BJCP color
    *        guide:
    *          - The SRM gives absorbance at 430 nm, from which the transmission spectrum of a beer with "average"
    *            spectral characteristics is approximated across the visible range;
    *          - Beer-Lambert gives the transmittance through \c pathLength_cm of beer;
    *          - The result is integrated against the CIE 1931 2° observer color matching functions under illuminant
    *            D65 to give XYZ tristimulus values, which are then transformed to sRGB.
    *
    *        Note that, as a beer is darker in a wider glass, the same SRM gives a different display color for a
    *        different path length.
    *
    * \param srm
    * \param pathLength_cm Optical path length, ie the width of beer through which it is viewed (typically the width of
    *                      the glass).
    */
   QColor srmToDisplayColor(double srm, double pathLength_cm = defaultPathLength_cm);

}

#endif