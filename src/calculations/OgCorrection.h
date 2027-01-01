/*======================================================================================================================
 * calculations/OgCorrection.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef CALCULATIONS_OGCORRECTION_H
#define CALCULATIONS_OGCORRECTION_H
#pragma once

#include <optional>

class Recipe;

/**
 * \brief The calculations behind \c OgCorrectionTool, ie, given what we measured before the boil, what OG should we get,
 *        and what can we do about it if that's not what we wanted?
 *
 *        What happens between the pre-boil measurements and OG is:
 *           1. The boil evaporates water, but leaves the extract behind.
 *           2. The recipe might have more extract, sugar, etc to add, after the measurements were made.
 *           3. Some wort gets left behind in the kettle.  This doesn't change the gravity, but it does mean there is less
 *              wort to be diluted by any water added afterwards.
 *           4. The rest goes into the fermenter, where water (pre-fermentation top-up) and/or more sugar might be added.
 *
 *        We assume the same things about volumes as \c Algorithms::WortComposition and \c Recipe.  In particular, volumes
 *        are for 20°C, and the volumes the user planned already allow for any later additions in the recipe.
 */
namespace OgCorrection {

   /**
    * \brief How much of dry malt extract is extract.  The rest is almost all water.
    *
    *        Briess, for example, give 97% solids as typical for their dry extracts.  This agrees with the table of how much
    *        to use per gallon in the same document: 1.11 lb in 1 US gallon for 1.050 (12.3°P) is 133 g/L, which would be
    *        129 g/L of sucrose.  See
    *        https://cdn.shopify.com/s/files/1/0809/7500/3938/files/Briess-PISB-CBW-Pale-Ale-DME_Product_Information_Sheet.pdf
    */
   inline constexpr double dmeExtractFraction = 0.97;

   struct Inputs {
      //! \brief What we measured, after adding any pre-boil top-up water
      double preBoilGravity_sg = 1.0;
      double preBoilVolume_l   = 0.0;
      //! \brief What the boil will evaporate
      double boilOff_l = 0.0;
      //! \brief Wort that won't make it from the kettle to the fermenter
      double kettleLoss_l = 0.0;
      double topUpPreFermentation_l = 0.0;
      //! \brief Extract etc (as sucrose) that is still to be added to the kettle, according to the recipe
      double sugarToAddInKettle_kg = 0.0;
      //! \brief Extract etc (as sucrose) that is to be added in the fermenter, according to the recipe
      double sugarToAddInFermenter_kg = 0.0;
      double targetOg_sg = 1.0;
   };

   /**
    * \brief Get the inputs for a recipe
    *
    * \param topUpPreFermentation_l This is a parameter because the user can change it on the day
    */
   Inputs inputsForRecipe(Recipe const & recipe,
                          double const preBoilGravity_sg,
                          double const preBoilVolume_l,
                          double const topUpPreFermentation_l);

   struct Prediction {
      double og_sg               = 1.0;
      double endOfBoilGravity_sg = 1.0;
      double batchSize_l         = 0.0;
   };

   /**
    * \brief What we'll get if we carry on as planned
    *
    * \return \c std::nullopt if there would be nothing to go in the fermenter
    */
   std::optional<Prediction> predict(Inputs const & inputs);

   struct Remedy {
      //! \brief How much to add (or, for \c changeBoilVolume only, if negative, to boil off).  In liters or kilograms.
      double amount = 0.0;
      //! \brief What we'll get as a result
      Prediction prediction = {};
   };

   /**
    * \brief Add water to the kettle, or, if \c amount is negative, boil off more than planned.
    *
    * \return \c std::nullopt if this can't work.  (If there is a lot of top-up water, then boiling a small volume of wort
    *         down further stops helping, because more and more of what's left of it is what gets left in the kettle.)
    */
   std::optional<Remedy> changeBoilVolume(Inputs const & inputs);

   /**
    * \brief Change how much water is added before fermentation.  Here, \c amount is the \b total to add, rather than the
    *        difference from what was planned.
    *
    * \return \c std::nullopt if the gravity is too low even with no top-up water
    */
   std::optional<Remedy> changeTopUpPreFermentation(Inputs const & inputs);

   /**
    * \brief Add sugar to the kettle.  \c amount is kilograms of sucrose, so needs to be divided by
    *        \c dmeExtractFraction to get kilograms of dry malt extract.
    *
    * \return \c std::nullopt if the gravity is not too low
    */
   std::optional<Remedy> addSugar(Inputs const & inputs);
}

#endif
