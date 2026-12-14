/*======================================================================================================================
 * calculations/Priming.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef CALCULATIONS_PRIMING_H
#define CALCULATIONS_PRIMING_H
#pragma once

#include <optional>

#include "measurement/PhysicalConstants.h"

/*!
 * \namespace Priming
 *
 * \brief Calculations for carbonating beer by adding something fermentable at packaging (bottling or kegging).
 *
 *        Carbonation is measured in "volumes" of CO₂: the volume the dissolved CO₂ would occupy as a gas at 0°C and
 *        1 atm, divided by the volume of beer.
 *
 *        There are two ways of priming:
 *
 *          - With a dry ingredient (sugar or dry malt extract), where the question is how much (by mass) to add.  The
 *            added ingredient makes negligible difference to the volume of beer.
 *
 *          - With a liquid that is still fermentable: unfermented wort ("speise" or "gyle") or actively fermenting
 *            beer ("krausen").  Here the question is how much (by volume) to add, and we need to allow for the fact
 *            that the added liquid also needs carbonating.
 *
 *        For pure sugars, we use the chemistry: a molecule of glucose ferments to two molecules of ethanol and two of
 *        CO₂ (sucrose being, in effect, two molecules of glucose).  For wort and malt extract, which are a mixture of
 *        fermentable and unfermentable sugars, we use Balling's formulae, which are what we use elsewhere (eg for real
 *        extract and alcohol by weight).  Balling's formulae include an allowance for the extract that goes into new
 *        yeast, so, per gram of extract fermented, give about 5% less CO₂ than the pure-sugar chemistry would.
 */
namespace Priming {

   //! \brief The things we can prime with
   enum class Agent {
      GlucoseMonohydrate, //!< Aka dextrose, corn sugar
      Glucose           , //!< Anhydrous glucose
      Sucrose           , //!< Aka table sugar
      DryMaltExtract    ,
      Speise            , //!< Aka gyle -- unfermented wort
      Krausen           , //!< Actively fermenting beer
   };

   /**
    * \brief The mass of CO₂ per litre of beer that corresponds to 1 volume of carbonation, ie the mass of 1 litre of
    *        CO₂ at 0°C and 1 atm, in grams.
    */
   inline constexpr double co2PerVolume_gPerL = PhysicalConstants::Density::carbonDioxideAtStp_kgL * 1000.0;

   /**
    * \brief Fraction of dry malt extract that is extract (ie dissolved solids) rather than moisture.  Manufacturers'
    *        specifications for moisture are typically 2-5%.
    */
   inline constexpr double dryMaltExtractSolidsFraction = 0.97;

   /**
    * \brief How much CO₂ is still dissolved in beer after fermentation.
    *
    *        After fermentation, beer is saturated with CO₂ at atmospheric pressure, at the highest temperature it has
    *        reached (since warming drives CO₂ out but cooling does not, in practice, put it back).
    *
    *        We use the formula from A.J. deLange's fit to the ASBC tables of CO₂ dissolved in beer (rms error 0.01
    *        volumes), at a gauge pressure of zero.
    *
    * \param maxTemperature_c The highest temperature the beer has reached since fermentation finished.
    *
    * \return Volumes of CO₂
    */
   double residualCo2_vols(double maxTemperature_c);

   /**
    * \brief For a pure sugar, how many grams of CO₂ fermenting one gram of it produces.
    *
    * \param agent Must be \c GlucoseMonohydrate, \c Glucose or \c Sucrose.  It is a coding error to call this function
    *              for anything else.
    */
   double sugarCo2Yield_gPerG(Agent agent);

   /**
    * \brief Using Balling's formulae, how many grams of extract are fermented per 100 grams of wort that ferments from
    *        \c startSg to \c finalSg.
    *
    *        If start and final gravities are the beer's original and final gravities, then dividing the result by the
    *        original extract in Plato gives the real degree of fermentation.
    *
    * \return Grams of extract fermented per 100 grams of wort, or 0.0 if \c finalSg is not lower than \c startSg
    */
   double extractFermented_gPer100g(double startSg, double finalSg);

   /**
    * \brief How many grams of CO₂ one gram of dry malt extract produces, assuming that it ferments to the same degree
    *        as the beer it is added to.
    *
    * \param beerOg Original gravity of the beer being primed
    * \param beerFg Final gravity of the beer being primed
    */
   double dryMaltExtractCo2Yield_gPerG(double beerOg, double beerFg);

   /**
    * \brief How many grams of CO₂ one litre of speise or krausen produces, fermenting from \c startSg to \c finalSg
    *
    * \param startSg Current gravity of the speise or krausen
    * \param finalSg Gravity it will ferment down to
    */
   double liquidCo2Yield_gPerL(double startSg, double finalSg);

   /**
    * \brief Inputs to \c primingLiquidVolume_l.  (This is a struct so that callers can use designated initialisers to
    *        name each input, rather than having to get five \c double parameters in the right order.)
    */
   struct PrimingLiquidInputs {
      //! B, the volume of beer to be primed
      double beer_l              = 0.0;
      //! D, the desired carbonation
      double desired_vols        = 0.0;
      //! R, the CO₂ already dissolved in the beer -- see \c residualCo2_vols
      double residual_vols       = 0.0;
      //! c, the CO₂ produced by one litre of the priming liquid -- see \c liquidCo2Yield_gPerL
      double liquidYield_gPerL   = 0.0;
      //! R_l, the CO₂ already dissolved in the priming liquid (zero for speise, about the same as R for krausen)
      double liquidResidual_vols = 0.0;
   };

   /**
    * \brief How much speise or krausen to add to reach a given carbonation.
    *
    *        If we add V litres of liquid to B litres of beer, then all B + V litres need carbonating to the desired
    *        level, D volumes.  The beer already has R volumes dissolved in it, and the liquid has R_l volumes (zero for
    *        speise, which has not started fermenting, but, for krausen, about the same as the beer).  If one litre of
    *        the liquid gives c grams of CO₂ and one volume is ρ grams per litre, then we need:
    *
    *           c·V = ρ·D·(B + V) - ρ·R·B - ρ·R_l·V
    *
    *        which gives:
    *
    *           V = ρ·(D - R)·B / (c - ρ·(D - R_l))
    *
    * \param inputs B, D, R, c and R_l -- see \c PrimingLiquidInputs
    *
    * \return Volume of liquid to add, in litres.  This is 0.0 if the beer already has the desired carbonation, and
    *         \c std::nullopt if it is not possible to reach the desired carbonation with this liquid (because each
    *         litre of it does not produce enough CO₂ even to carbonate itself).
    */
   std::optional<double> primingLiquidVolume_l(PrimingLiquidInputs const & inputs);
}

#endif
