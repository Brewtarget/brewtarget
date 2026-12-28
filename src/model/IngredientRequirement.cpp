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
#include <utility>

#include <QDebug>
#include <QMap>
#include <QtNumeric>

#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/IngredientAmount.h" // For IngredientAmountUtils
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
      double const diff = requirement.m_needed.quantity - requirement.m_stock.total.quantity;
      if (diff <= 0.0 || qFuzzyIsNull(diff)) {
         return 0.0;
      }
      return diff;
   }
}

bool IngredientRequirement::isAssumedAlwaysOnHand() const {
   // m_matchingIngredients should always contain m_ingredient, but no harm in being careful
   if (this->m_ingredient && this->m_ingredient->assumeAlwaysOnHand()) {
      return true;
   }
   return std::any_of(this->m_matchingIngredients.cbegin(),
                      this->m_matchingIngredients.cend(),
                      [](std::shared_ptr<Ingredient const> const & ingredient) { return ingredient->assumeAlwaysOnHand(); });
}

QStringList IngredientRequirement::otherIngredientsWithStockNames() const {
   QStringList result;
   for (std::shared_ptr<Ingredient const> const & ingredient : this->m_otherIngredientsWithStock) {
      result.append(ingredient->name());
   }
   return result;
}

bool IngredientRequirement::canCompare() const {
   if (this->isAssumedAlwaysOnHand() || shortfall(*this) == 0.0) {
      return true;
   }
   return this->m_stockInOtherMeasures.isEmpty();
}

std::optional<Measurement::Amount> IngredientRequirement::minimumToBuy() const {
   if (this->isAssumedAlwaysOnHand()) {
      return Measurement::Amount{this->m_needed.unit->getPhysicalQuantity(), 0.0};
   }
   if (!this->canCompare()) {
      return std::nullopt;
   }
   double toBuy = shortfall(*this);
   if (this->m_buyInWholeUnits) {
      toBuy = IngredientAmountUtils::countForQuantity(toBuy);
   }
   return Measurement::Amount{this->m_needed.unit->getPhysicalQuantity(), toBuy};
}

bool IngredientRequirement::usesExpiredStock() const {
   if (this->isAssumedAlwaysOnHand() || this->m_stock.expired.quantity <= 0.0 || shortfall(*this) > 0.0) {
      return false;
   }
   // We have enough in total, but would we have enough without the expired stock?
   double const unexpired = this->m_stock.total.quantity - this->m_stock.expired.quantity;
   double const diff = this->m_needed.quantity - unexpired;
   return diff > 0.0 && !qFuzzyIsNull(diff);
}

bool IngredientRequirement::enoughOnceOrdersArrive() const {
   if (this->isAssumedAlwaysOnHand() || shortfall(*this) == 0.0 || !this->canCompare() ||
       this->m_stock.onOrder.quantity <= 0.0) {
      return false;
   }
   double const diff = this->m_needed.quantity - (this->m_stock.total.quantity + this->m_stock.onOrder.quantity);
   return diff <= 0.0 || qFuzzyIsNull(diff);
}

template<class IngredientClass>
QList<IngredientRequirement> IngredientRequirement::calculate(QList<RecipeMultiple> const & recipes,
                                                              StockOverview const & stockOverview,
                                                              StockMatching const matching) {
   using RecipeAdditionClass = typename IngredientClass::RecipeAdditionClass;
   using StockPurchaseClass  = typename IngredientClass::StockPurchaseClass;

   //
   // First, add up what's needed.  Additions of the same ingredient measured the same way (eg by mass) get added
   // together.  So the key here is ingredient ID (or, for StockMatching::ByName, the name we match on) plus physical
   // quantity.
   //
   // We also need to keep the typed ingredient pointer so we can look up the stock.  For StockMatching::ByName, this is
   // the first of the same-named ingredients that we come across, unless there's one without a number on the end of its
   // name (see below).
   //
   auto groupKey = [matching](IngredientClass const & ingredient) {
      if (matching == StockMatching::ByName) {
         return StockOverview::nameForMatching(ingredient);
      }
      // (The two sorts of key never get mixed, as matching is the same for the whole calculation.)
      return QString{"#%1"}.arg(ingredient.key());
   };
   QMap<std::pair<QString, Measurement::PhysicalQuantity>, IngredientRequirement> requirements;
   QMap<std::pair<QString, Measurement::PhysicalQuantity>, std::shared_ptr<IngredientClass const>> ingredients;
   for (RecipeMultiple const & recipeMultiple : recipes) {
      if (!recipeMultiple.recipe) {
         qWarning() << Q_FUNC_INFO << "Null recipe";
         continue;
      }
      for (auto const & addition : recipeMultiple.recipe->allOwned<RecipeAdditionClass>()) {
         std::shared_ptr<IngredientClass const> ingredient = addition->ingredient();
         if (!ingredient) {
            qWarning() << Q_FUNC_INFO << "No ingredient for" << *addition;
            continue;
         }
         Measurement::Amount const amount = addition->amount().toCanonical();
         Measurement::PhysicalQuantity const physicalQuantity = amount.unit->getPhysicalQuantity();
         auto const mapKey = std::make_pair(groupKey(*ingredient), physicalQuantity);
         if (!requirements.contains(mapKey)) {
            IngredientRequirement newRequirement;
            newRequirement.m_ingredient = ingredient;
            newRequirement.m_needed     = Measurement::Amount{physicalQuantity, 0.0};
            newRequirement.m_stock      = StockSummary{physicalQuantity};
            // See comment in header.  StockPurchaseClass::convertAmount knows which ingredients come in packets.
            newRequirement.m_buyInWholeUnits =
               physicalQuantity == Measurement::PhysicalQuantity::Count &&
               requires { ingredient->convertAmount(amount, Measurement::PhysicalQuantity::Count); };
            requirements.insert(mapKey, newRequirement);
            ingredients.insert(mapKey, ingredient);
         } else if (matching == StockMatching::ByName &&
                    ingredients.value(mapKey)->name() != ingredients.value(mapKey)->strippedName() &&
                    ingredient->name() == ingredient->strippedName()) {
            //
            // Where the recipe(s) use, eg, both "Cascade (1)" and "Cascade", we'd rather show the group under the plain
            // name, as that's most likely to be the brewer's own record of the ingredient.
            //
            requirements[mapKey].m_ingredient = ingredient;
            ingredients.insert(mapKey, ingredient);
         }
         requirements[mapKey].m_needed.quantity += amount.quantity * recipeMultiple.multiplier;
      }
   }

   //
   // Now look at what's in stock
   //
   QList<IngredientRequirement> result;
   for (auto ii = requirements.begin(); ii != requirements.end(); ++ii) {
      IngredientRequirement & requirement = ii.value();
      Measurement::PhysicalQuantity const neededPhysicalQuantity = ii.key().second;
      std::shared_ptr<IngredientClass const> const ingredient = ingredients.value(ii.key());
      for (std::shared_ptr<IngredientClass const> const & matchedIngredient :
           stockOverview.matchingIngredients(ingredient, matching)) {
         requirement.m_matchingIngredients.append(matchedIngredient);
         StockTotal<IngredientClass> const stockTotal = stockOverview.stockTotal(matchedIngredient);
         auto const & stockByMeasure = stockTotal.byMeasure();
         for (auto jj = stockByMeasure.cbegin(); jj != stockByMeasure.cend(); ++jj) {
            if (jj.key() == neededPhysicalQuantity) {
               requirement.m_stock.addConverted(jj.value(), [](Measurement::Amount const & amount,
                                                               [[maybe_unused]] Measurement::PhysicalQuantity const pq) {
                  return std::optional<Measurement::Amount>{amount};
               });
               continue;
            }
            //
            // Stock in a different physical quantity can still count if we can convert it -- eg for a yeast with a
            // packet size, stock measured by mass when the recipe measures in packets.  Note that we use the packet
            // size etc of the ingredient the stock was recorded against, which, for StockMatching::ByName, is not
            // necessarily the one in the recipe.
            //
            bool const converted = requirement.m_stock.addConverted(
               jj.value(),
               [matchedIngredient](Measurement::Amount const & amount,
                                   Measurement::PhysicalQuantity const physicalQuantity) {
                  return StockPurchaseClass::convertAmount(*matchedIngredient, amount, physicalQuantity);
               }
            );
            if (!converted && jj.value().total.quantity > 0.0) {
               requirement.m_stockInOtherMeasures.append(jj.value().total);
            }
         }
         if (matchedIngredient != ingredient && stockTotal.hasStock()) {
            requirement.m_otherIngredientsWithStock.append(matchedIngredient);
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
         int const nameComparison = QString::localeAwareCompare(lhs.m_ingredient->name(), rhs.m_ingredient->name());
         if (nameComparison != 0) {
            return nameComparison < 0;
         }
         return lhs.m_needed.unit->getPhysicalQuantity() < rhs.m_needed.unit->getPhysicalQuantity();
      }
   );

   return result;
}

//
// Instantiate the above template function for the types that are going to use it
// (This is all just a trick to allow the template definition to be here in the .cpp file and not in the header.)
//
template QList<IngredientRequirement> IngredientRequirement::calculate<Fermentable>(QList<RecipeMultiple> const & recipes, StockOverview const & stockOverview, StockMatching const matching);
template QList<IngredientRequirement> IngredientRequirement::calculate<Hop        >(QList<RecipeMultiple> const & recipes, StockOverview const & stockOverview, StockMatching const matching);
template QList<IngredientRequirement> IngredientRequirement::calculate<Misc       >(QList<RecipeMultiple> const & recipes, StockOverview const & stockOverview, StockMatching const matching);
template QList<IngredientRequirement> IngredientRequirement::calculate<Yeast      >(QList<RecipeMultiple> const & recipes, StockOverview const & stockOverview, StockMatching const matching);
