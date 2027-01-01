/*======================================================================================================================
 * calculations/OgCorrection.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "calculations/OgCorrection.h"

#include <cmath>

#include "calculations/Algorithms.h"
#include "measurement/PhysicalConstants.h"
#include "model/Boil.h"
#include "model/Equipment.h"
#include "model/Recipe.h"

namespace {
   //! \brief Volume that a kilogram of sugar adds when dissolved in wort
   double constexpr litersPerKgSugar = 1.0 / PhysicalConstants::Density::dryExtract_kgL;

   //! \brief How much extract is in the kettle at the end of the boil
   double extractAtEndOfBoil_kg(OgCorrection::Inputs const & inputs) {
      return
         Algorithms::WortComposition::fromSgAndVolume(inputs.preBoilGravity_sg, inputs.preBoilVolume_l).extract_kg +
         inputs.sugarToAddInKettle_kg;
   }

   double endOfBoilVolume_l(OgCorrection::Inputs const & inputs) {
      return inputs.preBoilVolume_l - inputs.boilOff_l;
   }

   //! \brief Extract per liter for a given gravity
   double extract_kgL(double const sg) {
      return Algorithms::WortComposition::fromSgAndVolume(sg, 1.0).extract_kg;
   }

   /**
    * \brief Work out what we'll get from what is in the kettle at the end of the boil
    */
   std::optional<OgCorrection::Prediction> predictFromEndOfBoil(OgCorrection::Inputs const & inputs,
                                                                double const extract_kg,
                                                                double const volume_l,
                                                                double const topUpPreFermentation_l) {
      double const transferred_l = volume_l - inputs.kettleLoss_l;
      if (transferred_l <= 0.0) {
         return std::nullopt;
      }
      double const batchSize_l = transferred_l + topUpPreFermentation_l;
      double const extractInFermenter_kg =
         extract_kg * transferred_l / volume_l + inputs.sugarToAddInFermenter_kg;
      return OgCorrection::Prediction{
         .og_sg               = Algorithms::WortComposition::fromExtractAndVolume(extractInFermenter_kg, batchSize_l).sg(),
         .endOfBoilGravity_sg = Algorithms::WortComposition::fromExtractAndVolume(extract_kg, volume_l).sg(),
         .batchSize_l         = batchSize_l
      };
   }
}

OgCorrection::Inputs OgCorrection::inputsForRecipe(Recipe const & recipe,
                                                   double const preBoilGravity_sg,
                                                   double const preBoilVolume_l,
                                                   double const topUpPreFermentation_l) {
   auto const equipment = recipe.equipment();
   auto const boil      = recipe.boil();
   double const boilOff_lHr =
      equipment ? equipment->kettleEvaporationPerHour_l().value_or(Equipment::default_kettleEvaporationPerHour_l) :
                  Equipment::default_kettleEvaporationPerHour_l;
   double const boilTime_mins = boil ? boil->boilTime_mins() : Boil::default_boilTime_mins;
   Recipe::LateSugars const lateSugars = recipe.lateSugars();
   return Inputs{
      .preBoilGravity_sg        = preBoilGravity_sg,
      .preBoilVolume_l          = preBoilVolume_l,
      .boilOff_l                = boilOff_lHr * boilTime_mins / 60.0,
      .kettleLoss_l             = recipe.kettleLoss_l(),
      .topUpPreFermentation_l   = topUpPreFermentation_l,
      .sugarToAddInKettle_kg    = lateSugars.inKettle_kg,
      .sugarToAddInFermenter_kg = lateSugars.inFermenter_kg,
      .targetOg_sg              = recipe.og()
   };
}

std::optional<OgCorrection::Prediction> OgCorrection::predict(Inputs const & inputs) {
   return predictFromEndOfBoil(inputs,
                               extractAtEndOfBoil_kg(inputs),
                               endOfBoilVolume_l(inputs),
                               inputs.topUpPreFermentation_l);
}

std::optional<OgCorrection::Remedy> OgCorrection::changeBoilVolume(Inputs const & inputs) {
   double const target_kgL = extract_kgL(inputs.targetOg_sg);
   if (target_kgL <= 0.0 || !OgCorrection::predict(inputs)) {
      return std::nullopt;
   }
   //
   // If:
   //
   //    V = volume at end of boil
   //    E = extract at end of boil
   //    L = left in the kettle
   //    T = top-up water
   //    F = extract added in fermenter
   //    c = target concentration of extract
   //
   // Then we want to find the V for which:
   //
   //    E × (V - L)/V + F = c × (V - L + T)
   //
   // Which rearranges to:
   //
   //    c × V² + (c × (T - L) - E - F) × V + E × L = 0
   //
   // If there are two solutions, the larger one is the one that's nearer to where we are.  (The other one is where nearly
   // everything has been boiled away.)
   //
   double const extract_kg = extractAtEndOfBoil_kg(inputs);
   double const bb = target_kgL * (inputs.topUpPreFermentation_l - inputs.kettleLoss_l) -
                     extract_kg - inputs.sugarToAddInFermenter_kg;
   double const discriminant = bb * bb - 4.0 * target_kgL * extract_kg * inputs.kettleLoss_l;
   if (discriminant < 0.0) {
      return std::nullopt;
   }
   double const newVolume_l = (std::sqrt(discriminant) - bb) / (2.0 * target_kgL);
   auto const prediction = predictFromEndOfBoil(inputs, extract_kg, newVolume_l, inputs.topUpPreFermentation_l);
   if (!prediction) {
      return std::nullopt;
   }
   return Remedy{.amount = newVolume_l - endOfBoilVolume_l(inputs), .prediction = *prediction};
}

std::optional<OgCorrection::Remedy> OgCorrection::changeTopUpPreFermentation(Inputs const & inputs) {
   // It's simplest to start from what we'd get with no top-up water
   Inputs withoutTopUp = inputs;
   withoutTopUp.topUpPreFermentation_l = 0.0;
   auto const undiluted = OgCorrection::predict(withoutTopUp);
   double const target_kgL = extract_kgL(inputs.targetOg_sg);
   if (!undiluted || target_kgL <= 0.0) {
      return std::nullopt;
   }
   double const extractInFermenter_kg = extract_kgL(undiluted->og_sg) * undiluted->batchSize_l;
   double const newTopUp_l = extractInFermenter_kg / target_kgL - undiluted->batchSize_l;
   if (newTopUp_l < 0.0) {
      return std::nullopt;
   }
   auto const prediction = predictFromEndOfBoil(inputs,
                                                extractAtEndOfBoil_kg(inputs),
                                                endOfBoilVolume_l(inputs),
                                                newTopUp_l);
   return Remedy{.amount = newTopUp_l, .prediction = *prediction};
}

std::optional<OgCorrection::Remedy> OgCorrection::addSugar(Inputs const & inputs) {
   auto const asPlanned = OgCorrection::predict(inputs);
   if (!asPlanned || asPlanned->og_sg >= inputs.targetOg_sg) {
      return std::nullopt;
   }
   //
   // The sugar takes up some room, so it increases the amount of wort, as well as how strong it is.  As we also have to
   // allow for some of it being left in the kettle, it's simplest to find the answer by bisection.
   //
   double const extract_kg = extractAtEndOfBoil_kg(inputs);
   double const volume_l   = endOfBoilVolume_l(inputs);
   auto withSugar = [&](double const sugar_kg) {
      return predictFromEndOfBoil(inputs,
                                  extract_kg + sugar_kg,
                                  volume_l + sugar_kg * litersPerKgSugar,
                                  inputs.topUpPreFermentation_l);
   };
   double low_kg  = 0.0;
   // More sugar than there is room for in the wort, so must be too much for any sensible target
   double high_kg = asPlanned->batchSize_l * PhysicalConstants::Density::dryExtract_kgL;
   if (withSugar(high_kg)->og_sg < inputs.targetOg_sg) {
      return std::nullopt;
   }
   for (int ii = 0; ii < 50; ++ii) {
      double const mid_kg = (low_kg + high_kg) / 2.0;
      if (withSugar(mid_kg)->og_sg < inputs.targetOg_sg) {
         low_kg = mid_kg;
      } else {
         high_kg = mid_kg;
      }
   }
   return Remedy{.amount = high_kg, .prediction = *withSugar(high_kg)};
}
