/*======================================================================================================================
 * model/RecipeStockStatus.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "model/RecipeStockStatus.h"

#include <algorithm>

#include <QSet>

#include "database/ObjectStoreWrapper.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/Yeast.h"

RecipeStockStatus RecipeStockStatus::check(std::shared_ptr<Recipe const> recipe,
                                           StockOverview const & stockOverview,
                                           StockMatching const matching) {
   RecipeStockStatus result;
   result.m_recipe = recipe;
   if (!recipe) {
      // Shouldn't happen, but nothing to check if it does
      qWarning() << Q_FUNC_INFO << "Null recipe";
      return result;
   }

   QList<RecipeMultiple> const recipes{RecipeMultiple{recipe.get(), 1.0}};
   result.m_requirements.append(IngredientRequirement::calculate<Fermentable>(recipes, stockOverview, matching));
   result.m_requirements.append(IngredientRequirement::calculate<Hop        >(recipes, stockOverview, matching));
   result.m_requirements.append(IngredientRequirement::calculate<Misc       >(recipes, stockOverview, matching));
   result.m_requirements.append(IngredientRequirement::calculate<Yeast      >(recipes, stockOverview, matching));

   for (IngredientRequirement const & requirement : result.m_requirements) {
      std::optional<Measurement::Amount> const minimumToBuy = requirement.minimumToBuy();
      if (!minimumToBuy) {
         result.m_cantCompare.append(requirement);
      } else if (minimumToBuy->quantity > 0.0) {
         if (requirement.enoughOnceOrdersArrive()) {
            result.m_awaitingOrders.append(requirement);
         } else {
            result.m_missing.append(requirement);
         }
      } else if (requirement.usesExpiredStock()) {
         result.m_usingExpiredStock.append(requirement);
      }
   }

   if (!result.m_missing.isEmpty()) {
      result.m_status = Status::CannotBrew;
   } else if (!result.m_cantCompare.isEmpty()) {
      result.m_status = Status::CantTell;
   } else if (!result.m_awaitingOrders.isEmpty()) {
      result.m_status = Status::CanBrewOnceOrdersArrive;
   } else {
      result.m_status = Status::CanBrew;
   }
   return result;
}

std::weak_ordering RecipeStockStatus::operator<=>(RecipeStockStatus const & other) const {
   if (auto const byStatus = this->m_status <=> other.m_status; byStatus != 0) {
      return byStatus;
   }
   if (auto const byNumMissing = this->m_missing.size() <=> other.m_missing.size(); byNumMissing != 0) {
      return byNumMissing;
   }
   // Shouldn't really have null recipes here, but no harm in being careful
   QString const thisName  = this->m_recipe ? this->m_recipe->name() : QString{};
   QString const otherName = other.m_recipe ? other.m_recipe->name() : QString{};
   return QString::localeAwareCompare(thisName, otherName) <=> 0;
}

QList<RecipeStockStatus> RecipeStockStatus::checkAllRecipes(StockMatching const matching,
                                                            QDate const & intendedUseDate) {
   // One overview of the stock for all the recipes
   StockOverview const stockOverview{intendedUseDate};

   QList<std::shared_ptr<Recipe>> const allRecipes = ObjectStoreWrapper::getAll<Recipe>();

   //
   // We want to skip prior versions (aka ancestors) of recipes.  Recipe::subsidiary() tells us if a recipe is an
   // ancestor of some other recipe, but it searches all the recipes each time.  So, to avoid that for every recipe, we
   // collect all the ancestor IDs up front.  This uses the same rule as Recipe::subsidiary() -- ie a recipe is an
   // ancestor if a _different_ recipe has it as its ancestor (because a recipe can be its own ancestor).
   //
   QSet<int> ancestorIds;
   for (auto const & recipe : allRecipes) {
      int const ancestorId = recipe->getAncestorId();
      if (ancestorId > 0 && ancestorId != recipe->key()) {
         ancestorIds.insert(ancestorId);
      }
   }

   QList<RecipeStockStatus> results;
   for (auto const & recipe : allRecipes) {
      if (recipe->deleted() || ancestorIds.contains(recipe->key())) {
         continue;
      }
      RecipeStockStatus const status = check(recipe, stockOverview, matching);
      // If a recipe doesn't have any ingredients yet, then it doesn't make sense to say we have everything it needs
      if (status.m_requirements.isEmpty()) {
         continue;
      }
      results.append(status);
   }

   // std::stable_sort uses operator< by default, which the compiler synthesises from operator<=>
   std::stable_sort(results.begin(), results.end());
   return results;
}
