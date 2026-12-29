/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * calculations/Algorithms.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Eric Tamme <etamme@gmail.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Maxime Lavigne <duguigne@gmail.com>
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
#ifndef CALCULATIONS_ALGORITHMS_H
#define CALCULATIONS_ALGORITHMS_H
#pragma once

#include <cmath>
#include <limits> // For std::numeric_limits
#include <string.h>
#include <vector>

#include <QColor>
#include <QList>

/*!
 * \brief Class to encapsulate real polynomials in a single variable
 *
 * .:TBD:. At somme point consider replacing this with
 * https://www.boost.org/doc/libs/1_76_0/libs/math/doc/html/math_toolkit/polynomials.html
 */
class Polynomial {
public:
   //! \brief Default constructor
   Polynomial();

   //! \brief Copy constructor
   Polynomial( Polynomial const& other );

   //! \brief Constructs the 0 polynomial with given \c order
   Polynomial( size_t order );

   //! \brief Constructor from an array of coefficients
   Polynomial(double const* coeffs, size_t order);

   //! \brief Add a coefficient for x^(\c order() + 1)
   Polynomial& operator<<(double coeff);

   //! \brief Get the polynomial's order (highest exponent)
   size_t order() const;

   //! \brief Get coefficient of x^n where \c n <= \c order()
   double operator[](size_t n) const;

   //! \brief Get coefficient of x^n where \c n <= \c order() (non-const)
   double & operator[](size_t n);


   //! \brief Evaluate the polynomial at point \c x
   double eval(double x) const;

   /*!
    * \brief Root-finding by the secant method.
    *
    * \param x0 - one of two initial \b distinct guesses at the root
    * \param x1 - one of two initial \b distinct guesses at the root
    * \returns \c HUGE_VAL on failure, otherwise a root of the polynomial
    */
   double rootFind( double x0, double x1 ) const;

private:
   std::vector<double> m_coeffs;
};

/*!
 * \namespace Algorithms
 *
 * \brief Beer-related math functions, arithmetic, and CS algorithms.
 */
namespace Algorithms {

   //===========================Generic stuff==================================
   //! Round a number to a given number of decimal places (precision)
   double round(double value, int precision);

   //===================Beer-related stuff=====================

   /**
    * \brief Convert specific gravity (20°C/20°C) to degrees Plato.
    *
    *        This is the same conversion as \c SgAt20CToBrix (see comments in the implementation for why).  For SG below
    *        1.000, it returns a negative value (the "apparent extract" of well-fermented beer).
    */
   double SG_20C20C_toPlato(double sg);

   //! \brief Convert degrees Plato to specific gravity (20°C/20°C).  Exact inverse of \c SG_20C20C_toPlato.
   double PlatoToSG_20C20C(double plato);

   /**
    * \brief Convert diastatic power from degrees Lintner to Windisch-Kolbach units.
    *
    *        This is the standard formula, except for very low values, where we make sure that we don't return a negative
    *        number (see comments in the implementation).
    */
   double LintnerToWindischKolbach(double lintner);

   //! \brief Convert diastatic power from Windisch-Kolbach units to degrees Lintner.  Exact inverse of
   //!        \c LintnerToWindischKolbach.
   double WindischKolbachToLintner(double windischKolbach);

   /**
    * \brief Convert specific gravity (20°C/20°C) to degrees Brix, by interpolating the USDA sucrose conversion table
    *        (see \c Measurement::sucroseConversions).  For SG below 1.000, we extrapolate, giving negative values.
    */
   double SgAt20CToBrix(double sg);

   //! \brief Convert degrees Brix to specific gravity (20°C/20°C).  Exact inverse of \c SgAt20CToBrix.
   double BrixToSgAt20C(double brix);

   /*!
    * \brief Given dissolved sugar and wort volume, get concentration in Plato.  Equivalent to
    *        \c WortComposition::fromExtractAndVolume(sugar_kg, wort_l).plato().
    *
    * \param sugar_kg kilograms of dissolved sucrose or equivalent
    * \param wort_l liters of wort (at 20°C)
    */
   double platoFromSugarMassAndWortVolume( double sugar_kg, double wort_l );
   //! \brief Returns the refractive index from plato.  (For converting refractometer readings to SG, see
   //!        \c RefractometerMethods.)
   double refractiveIndex( double plato );
   //! \brief Calculate ABV from OG and FG
   double abvFromOgAndFg(double og, double fg);

   /**
    * \brief Balling's formulae for what happens to extract during fermentation.
    *
    *        Balling found that 2.0665 g of extract ferments to 1 g of ethanol, 0.9565 g of CO₂ and 0.11 g of yeast.
    *        From this, plus his measurements, come formulae for real extract and alcohol by weight.  (These are widely
    *        reproduced, eg at http://hbd.org/ensmingr/.)
    *
    *        Throughout, OE is original extract, AE is apparent extract (ie what a hydrometer reading of the fermented
    *        beer corresponds to, ignoring the effect of the alcohol), and RE is real extract (what is actually left
    *        unfermented), all in Plato.
    */
   namespace Balling {
      //! \brief Grams of CO₂ produced per gram of ethanol produced
      inline constexpr double co2PerEthanol   = 0.9565;
      //! \brief Grams of yeast produced per gram of ethanol produced
      inline constexpr double yeastPerEthanol = 0.11;
      //! \brief Grams of extract fermented per gram of ethanol produced: 1 + 0.9565 + 0.11 = 2.0665
      inline constexpr double extractPerEthanol = 1.0 + co2PerEthanol + yeastPerEthanol;

      /**
       * \brief Real extract (in Plato) from original and apparent extract (in Plato):
       *
       *           RE = 0.1808 × OE + 0.8192 × AE
       */
      double realExtract_plato(double originalExtract_plato, double apparentExtract_plato);

      /**
       * \brief Alcohol by weight (as a percentage, ie grams of ethanol per 100 g of beer) from original and real extract
       *        (in Plato):
       *
       *           ABW = (OE - RE) / (2.0665 - 0.010665 × OE)
       *
       *        (The 0.010665 is (0.9565 + 0.11) / 100, ie it accounts for the mass of CO₂ and yeast lost from each
       *        100 g of wort.)
       */
      double alcoholByWeight_pct(double originalExtract_plato, double realExtract_plato);
   }

   /**
    * \brief The make-up of a quantity of (unfermented) wort, as masses of extract (ie dissolved sugars etc, measured as
    *        sucrose-equivalent, which is what Plato measures) and water.
    *
    *        This is the one place where we convert between "this volume of wort at this gravity" and "this much sugar",
    *        and where we work out what happens to the gravity when water is boiled off or added.  Working in masses
    *        (which are conserved) rather than "gravity points × volume" (which is only approximately conserved) is the
    *        more accurate approach, and means all the places that do these calculations agree with each other.
    *
    *        Assumptions:
    *          - Volumes are as measured at 20°C, which is the reference temperature for our specific gravities.  (Hot
    *            wort occupies about 4% more volume than at 20°C.)
    *          - Boiling off wort removes only water, and adding water to wort increases the wort volume by the volume
    *            of water added.  (Strictly, the volume of a sugar solution is not quite the sum of the volumes of its
    *            parts, but the difference is negligible at wort concentrations.)
    */
   struct WortComposition {
      double extract_kg = 0.0;
      double water_kg   = 0.0;

      //! \brief Make-up of \c volume_l litres of wort with specific gravity \c sg (20°C/20°C)
      static WortComposition fromSgAndVolume(double sg, double volume_l);

      /**
       * \brief Make-up of \c volume_l litres of wort containing \c extract_kg of extract.  This is the inverse of
       *        \c fromSgAndVolume (ie it finds the specific gravity for which \c fromSgAndVolume gives the right amount
       *        of extract).
       */
      static WortComposition fromExtractAndVolume(double extract_kg, double volume_l);

      //! \brief Total mass of the wort
      double mass_kg() const;

      //! \brief Concentration of the wort in Plato (ie percent extract by mass)
      double plato() const;

      //! \brief Specific gravity (20°C/20°C) of the wort
      double sg() const;

      //! \brief Volume of the wort (at 20°C)
      double volume_l() const;

      /**
       * \brief The make-up of the wort after adding pure water to it (or, if \c water_l is negative, after boiling
       *        some off)
       */
      WortComposition withWaterAdded(double water_l) const;

      /**
       * \brief How much water we would need to add (or, if the result is negative, boil off) to get this wort to
       *        \c targetSg
       *
       * \return Litres of water, or 0.0 if \c targetSg is not above 1.000 (since no amount of water would give that)
       */
      double waterToAddForSg_l(double targetSg) const;
   };
   //! \brief Correct specific gravity reading for the temperature at which it was taken
   double correctSgForTemperature(double measuredGravity_sg, double readingTemp_c, double calibrationTemp_c);

}

#endif