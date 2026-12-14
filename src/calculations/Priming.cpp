/*======================================================================================================================
 * calculations/Priming.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "calculations/Priming.h"

#include <cmath>

#include <QDebug>
#include <qglobal.h> // For Q_ASSERT and Q_UNREACHABLE

#include "calculations/Algorithms.h"
#include "measurement/PhysicalConstants.h"
#include "measurement/Unit.h"

double Priming::residualCo2_vols(double const maxTemperature_c) {
   //
   // A.J. deLange's fit to the ASBC tables is:
   //
   //    V = (P + 14.695) × (0.01821 + 0.090115 × exp(-(T - 32) / 43.11)) - 0.003342
   //
   // where V is volumes of CO₂, P is gauge pressure in psi and T is temperature in °F.  For residual CO₂, the beer has
   // been at atmospheric pressure, so P = 0.
   //
   double const temperature_f = Measurement::Units::fahrenheit.fromCanonical(maxTemperature_c);
   double const residual_vols =
      (14.695 * (0.01821 + 0.090115 * std::exp(-(temperature_f - 32.0) / 43.11))) - 0.003342;
   // The formula isn't meaningful for temperatures much above what beer would ever be at, but, just in case, make sure
   // we never return a negative number.
   return std::max(residual_vols, 0.0);
}

double Priming::sugarCo2Yield_gPerG(Priming::Agent const agent) {
   //
   // C₆H₁₂O₆ → 2 C₂H₅OH + 2 CO₂
   // Glucose monohydrate is C₆H₁₂O₆·H₂O, so the same, but heavier
   // Sucrose is C₁₂H₂₂O₁₁, which hydrolyses to two hexoses, so gives 4 CO₂
   //
   switch (agent) {
      case Priming::Agent::GlucoseMonohydrate: return 2.0 * MolarMass::CarbonDioxide / MolarMass::GlucoseMonohydrate;
      case Priming::Agent::Glucose           : return 2.0 * MolarMass::CarbonDioxide / MolarMass::Glucose;
      case Priming::Agent::Sucrose           : return 4.0 * MolarMass::CarbonDioxide / MolarMass::Sucrose;
      case Priming::Agent::DryMaltExtract:
      case Priming::Agent::Speise        :
      case Priming::Agent::Krausen       :
         // It's a coding error if we get here
         qCritical() << Q_FUNC_INFO << "Not a pure sugar:" << static_cast<int>(agent);
         Q_ASSERT(false);
         break;
   }
   return 0.0;
}

double Priming::extractFermented_gPer100g(double const startSg, double const finalSg) {
   if (finalSg >= startSg) {
      return 0.0;
   }
   //
   // We get alcohol by weight (ABW) from Balling's formulae -- see Algorithms::Balling.  ABW is grams of alcohol per
   // 100 g of fermented beer.  But, per 100 g of original wort, there is less than 100 g of beer, because CO₂ and yeast
   // have been lost.  Working through Balling's mass balance, if F is the extract fermented per 100 g of wort, then
   //
   //    F = 2.0665 × ABW / (1 + 0.010665 × ABW)
   //
   double const originalExtract_plato = Algorithms::SG_20C20C_toPlato(startSg);
   double const apparentExtract_plato = Algorithms::SG_20C20C_toPlato(finalSg);
   double const realExtract_plato =
      Algorithms::Balling::realExtract_plato(originalExtract_plato, apparentExtract_plato);
   double const abw = Algorithms::Balling::alcoholByWeight_pct(originalExtract_plato, realExtract_plato);
   double constexpr massLostPer100gOfWort =
      (Algorithms::Balling::co2PerEthanol + Algorithms::Balling::yeastPerEthanol) / 100.0;
   return Algorithms::Balling::extractPerEthanol * abw / (1.0 + (massLostPer100gOfWort * abw));
}

double Priming::dryMaltExtractCo2Yield_gPerG(double const beerOg, double const beerFg) {
   double const originalExtract_plato = Algorithms::SG_20C20C_toPlato(beerOg);
   if (originalExtract_plato <= 0.0) {
      return 0.0;
   }
   // Fraction of the extract that the beer's yeast fermented
   double const realDegreeOfFermentation =
      Priming::extractFermented_gPer100g(beerOg, beerFg) / originalExtract_plato;
   return Priming::dryMaltExtractSolidsFraction *
          realDegreeOfFermentation *
          Algorithms::Balling::co2PerEthanol / Algorithms::Balling::extractPerEthanol;
}

double Priming::liquidCo2Yield_gPerL(double const startSg, double const finalSg) {
   double const co2_gPer100g =
      Priming::extractFermented_gPer100g(startSg, finalSg) * Algorithms::Balling::co2PerEthanol / Algorithms::Balling::extractPerEthanol;
   double const liquidDensity_gPerL = Algorithms::WortComposition::fromSgAndVolume(startSg, 1.0).mass_kg() * 1000.0;
   return co2_gPer100g / 100.0 * liquidDensity_gPerL;
}

std::optional<double> Priming::primingLiquidVolume_l(Priming::PrimingLiquidInputs const & inputs) {
   if (inputs.desired_vols <= inputs.residual_vols) {
      // Beer already has (at least) the desired carbonation, so nothing to add
      return 0.0;
   }

   double const denominator =
      inputs.liquidYield_gPerL - (Priming::co2PerVolume_gPerL * (inputs.desired_vols - inputs.liquidResidual_vols));
   if (denominator <= 0.0) {
      // Each litre of priming liquid doesn't even produce enough CO₂ to carbonate itself
      return std::nullopt;
   }

   return Priming::co2PerVolume_gPerL * (inputs.desired_vols - inputs.residual_vols) * inputs.beer_l / denominator;
}
