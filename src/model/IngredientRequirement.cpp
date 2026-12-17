/*======================================================================================================================
 * model/IngredientRequirement.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "model/IngredientRequirement.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QDebug>
#include <QMap>
#include <QtNumeric>

#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Misc.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/Yeast.h"

namespace {
   /**
    * \brief Amount still to buy, or zero if we have enough.  We treat tiny differences (eg from rounding during unit
    *        conversions) as zero.
    */
   double shortfall(IngredientRequirement const & requirement) {
      double const diff = requirement.needed.quantity - requirement.stock.total.quantity;
      if (diff <= 0.0 || qFuzzyIsNull(diff)) {
         return 0.0;
      }
      return diff;
   }
}

bool IngredientRequirement::canCompare() const {
   if (shortfall(*this) == 0.0) {
      return true;
   }
   return this->stockInOtherMeasures.isEmpty();
}

std::optional<Measurement::Amount> IngredientRequirement::minimumToBuy() const {
   if (!this->canCompare()) {
      return std::nullopt;
   }
   double toBuy = shortfall(*this);
   if (this->buyInWholeUnits) {
      // Small tolerance to stop rounding errors turning, eg, 2.0000000001 packets into 3
      toBuy = std::ceil(toBuy - 0.000001);
      toBuy = std::max(toBuy, 0.0);
   }
   return Measurement::Amount{this->needed.unit->getPhysicalQuantity(), toBuy};
}

template<class IngredientClass>
QList<IngredientRequirement> IngredientRequirement::calculate(QList<RecipeMultiple> const & recipes,
                                                              QDate const & asOf) {
   using RecipeAdditionClass = typename IngredientClass::RecipeAdditionClass;
   using StockPurchaseClass  = typename IngredientClass::StockPurchaseClass;

   //
   // First, add up what's needed.  Additions of the same ingredient measured the same way (eg by mass) get added
   // together.  So the key here is ingredient ID plus physical quantity.
   //
   // We also need to keep the typed ingredient pointer so we can look up the stock.
   //
   QMap<std::pair<int, Measurement::PhysicalQuantity>, IngredientRequirement> requirements;
   QMap<std::pair<int, Measurement::PhysicalQuantity>, IngredientClass const *> ingredients;
   for (RecipeMultiple const & recipeMultiple : recipes) {
      if (!recipeMultiple.recipe) {
         qWarning() << Q_FUNC_INFO << "Null recipe";
         continue;
      }
      for (auto const & addition : recipeMultiple.recipe->allOwned<RecipeAdditionClass>()) {
         IngredientClass const * ingredient = addition->ingredientRaw();
         if (!ingredient) {
            qWarning() << Q_FUNC_INFO << "No ingredient for" << *addition;
            continue;
         }
         Measurement::Amount const amount = addition->amount().toCanonical();
         Measurement::PhysicalQuantity const physicalQuantity = amount.unit->getPhysicalQuantity();
         auto const mapKey = std::make_pair(ingredient->key(), physicalQuantity);
         if (!requirements.contains(mapKey)) {
            IngredientRequirement newRequirement;
            newRequirement.ingredient = ingredient;
            newRequirement.needed     = Measurement::Amount{physicalQuantity, 0.0};
            newRequirement.stock      = StockSummary{physicalQuantity};
            // See comment in header.  StockPurchaseClass::convertAmount knows which ingredients come in packets.
            newRequirement.buyInWholeUnits =
               physicalQuantity == Measurement::PhysicalQuantity::Count &&
               requires { ingredient->convertAmount(amount, Measurement::PhysicalQuantity::Count); };
            requirements.insert(mapKey, newRequirement);
            ingredients.insert(mapKey, ingredient);
         }
         requirements[mapKey].needed.quantity += amount.quantity * recipeMultiple.multiplier;
      }
   }

   //
   // Now look at what's in stock
   //
   QList<IngredientRequirement> result;
   for (auto ii = requirements.begin(); ii != requirements.end(); ++ii) {
      IngredientRequirement & requirement = ii.value();
      Measurement::PhysicalQuantity const neededPhysicalQuantity = ii.key().second;
      IngredientClass const & ingredient = *ingredients.value(ii.key());
      auto const stockByMeasure = StockPurchaseClass::getStockByMeasure(ingredient, asOf);
      for (auto jj = stockByMeasure.cbegin(); jj != stockByMeasure.cend(); ++jj) {
         if (jj.key() == neededPhysicalQuantity) {
            requirement.stock.addConverted(jj.value(), [](Measurement::Amount const & amount,
                                                          [[maybe_unused]] Measurement::PhysicalQuantity const pq) {
               return std::optional<Measurement::Amount>{amount};
            });
            continue;
         }
         //
         // Stock in a different physical quantity can still count if we can convert it -- eg for a yeast with a packet
         // size, stock measured by mass when the recipe measures in packets.
         //
         bool const converted = requirement.stock.addConverted(
            jj.value(),
            [&ingredient](Measurement::Amount const & amount, Measurement::PhysicalQuantity const physicalQuantity) {
               return StockPurchaseClass::convertAmount(ingredient, amount, physicalQuantity);
            }
         );
         if (!converted && jj.value().total.quantity > 0.0) {
            requirement.stockInOtherMeasures.append(jj.value().total);
         }
      }
      result.append(requirement);
   }

   //
   // Sort by ingredient name, then physical quantity, so the order is stable and makes sense to the user
   //
   std::sort(
      result.begin(),
      result.end(),
      [](IngredientRequirement const & lhs, IngredientRequirement const & rhs) {
         int const nameComparison = QString::localeAwareCompare(lhs.ingredient->name(), rhs.ingredient->name());
         if (nameComparison != 0) {
            return nameComparison < 0;
         }
         return lhs.needed.unit->getPhysicalQuantity() < rhs.needed.unit->getPhysicalQuantity();
      }
   );

   return result;
}

//
// Instantiate the above template function for the types that are going to use it
// (This is all just a trick to allow the template definition to be here in the .cpp file and not in the header.)
//
template QList<IngredientRequirement> IngredientRequirement::calculate<Fermentable>(QList<RecipeMultiple> const & recipes, QDate const & asOf);
template QList<IngredientRequirement> IngredientRequirement::calculate<Hop        >(QList<RecipeMultiple> const & recipes, QDate const & asOf);
template QList<IngredientRequirement> IngredientRequirement::calculate<Misc       >(QList<RecipeMultiple> const & recipes, QDate const & asOf);
template QList<IngredientRequirement> IngredientRequirement::calculate<Yeast      >(QList<RecipeMultiple> const & recipes, QDate const & asOf);
