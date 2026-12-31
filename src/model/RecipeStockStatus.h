/*======================================================================================================================
 * model/RecipeStockStatus.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef MODEL_RECIPESTOCKSTATUS_H
#define MODEL_RECIPESTOCKSTATUS_H
#pragma once

#include <compare>
#include <memory>

#include <QDate>
#include <QList>

#include "model/IngredientRequirement.h"
#include "model/StockOverview.h"

// Forward declarations
class Recipe;

/**
 * \brief Whether, and how nearly, a recipe can be brewed with the ingredients in stock.  This is the basis of the
 *        "Brew-Ready Beers" window.  Like \c IngredientRequirement, it's a calculated, transient, object -- not stored
 *        in the database.
 *
 *        As with \c IngredientRequirement, the member variables are public, but are only expected to be set by
 *        \c check.
 */
class RecipeStockStatus {
public:
   /**
    * \brief Overall status.  The order here is the order in which we show recipes (best first) -- see \c operator<=>.
    */
   enum class Status {
      //! Everything needed is in stock (possibly including some stock that is past its best before date)
      CanBrew,
      //! Some things aren't in stock, but they are on order, and there will be enough once the orders arrive
      CanBrewOnceOrdersArrive,
      //! Nothing is definitely missing, but, for some ingredients, stock is measured differently from the recipe (eg by
      //! volume rather than by mass), so we can't tell if there's enough
      CantTell,
      //! Some things need to be bought (and aren't, or aren't enough, on order)
      CannotBrew,
   };

   /**
    * \brief The recipe.  We hold a shared pointer, as \c ObjectStoreTyped<Recipe> does, so the recipe stays valid for
    *        as long as we need it, even if it gets deleted in the meantime.
    */
   std::shared_ptr<Recipe const> m_recipe;

   Status m_status = Status::CanBrew;

   //! \brief All the ingredients the recipe needs, of all types
   QList<IngredientRequirement> m_requirements;

   //! \brief Ingredients that need to be bought (and aren't covered by stock on order)
   QList<IngredientRequirement> m_missing;

   //! \brief Ingredients that aren't in stock, but will be once orders arrive
   QList<IngredientRequirement> m_awaitingOrders;

   //! \brief Ingredients where we can't tell if there's enough because stock is measured differently from the recipe
   QList<IngredientRequirement> m_cantCompare;

   //! \brief Ingredients where there is enough in stock, but only by using some that is past its best before date
   QList<IngredientRequirement> m_usingExpiredStock;

   /**
    * \brief The order in which we show results: by \c m_status (best first), then by how many ingredients are missing
    *        (fewest first), then by recipe name.  This is a weak ordering, as two different recipes can have the same
    *        status, number of missing ingredients and name.
    *
    *        (We don't need, and so don't define, \c operator==, as we only use this for sorting.)
    */
   std::weak_ordering operator<=>(RecipeStockStatus const & other) const;

   /**
    * \brief Check one recipe
    *
    * \param recipe
    * \param stockOverview The stock to compare against
    * \param matching Which stock counts towards each ingredient
    */
   static RecipeStockStatus check(std::shared_ptr<Recipe const> recipe,
                                  StockOverview const & stockOverview,
                                  StockMatching const matching);

   /**
    * \brief Check all current recipes -- ie those that are not deleted and are not prior versions (aka snapshots aka
    *        ancestors) of other recipes, and that have at least one ingredient.  Locked recipes are included -- locking
    *        a recipe means you don't want to change it, not that you don't want to brew it!
    *
    * \param matching Which stock counts towards each ingredient
    * \param intendedUseDate The date on which the brewer intends to use the stock, which is what we use to decide
    *                        whether stock is past its best before date
    *
    * \return Results sorted in the order we want to show them -- see \c operator<=>
    */
   static QList<RecipeStockStatus> checkAllRecipes(StockMatching const matching,
                                                   QDate const & intendedUseDate = QDate::currentDate());
};

#endif