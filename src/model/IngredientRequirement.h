/*======================================================================================================================
 * model/IngredientRequirement.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef MODEL_INGREDIENTREQUIREMENT_H
#define MODEL_INGREDIENTREQUIREMENT_H
#pragma once

#include <memory>
#include <optional>

#include <QDate>
#include <QList>
#include <QStringList>

#include "measurement/Amount.h"
#include "model/Ingredient.h"
#include "model/Recipe.h"
#include "model/StockOverview.h"
#include "model/StockPurchase.h"
#include "model/StockPurchaseBase.h" // For StockSummary

/**
 * \brief One \c Recipe, and how many times we want to brew it (eg 2.0 for a double batch).  Used as input to
 *        \c IngredientRequirement::calculate.
 */
struct RecipeMultiple {
   Recipe const * recipe;
   double multiplier = 1.0;
};

/**
 * \brief How much of one ingredient is needed to brew one or more recipes, compared with how much we have in stock.
 *
 *        This is a calculated, transient, object -- it is not stored in the database.  It is the basis of the "Stock
 *        Check" tab on the Recipe (and, in future, of shopping lists).
 *
 *        Note that a single \c Recipe can have several additions of the same ingredient (eg several \c RecipeAdditionHop
 *        objects for the same \c Hop added at different points in the boil).  These are all added together into one
 *        \c IngredientRequirement.  The exception is where the additions are measured in different physical quantities
 *        (eg some by mass and some by volume), in which case we cannot add them together, and so there will be one
 *        \c IngredientRequirement for each physical quantity.
 *
 *        Similarly, we do not attempt to convert between volume and mass when comparing what is needed with what is in
 *        stock (see comment on \c StockReductionResult).  But we do convert between packets and mass or volume for a
 *        \c Yeast that has a packet size (see \c StockPurchaseBase::convertAmount).
 *
 *        With \c StockMatching::ByName, stock of other ingredients with the same name (eg "Cascade (1)" as well as
 *        "Cascade") also counts.  In that case, additions of different-but-same-named ingredients in the recipe(s) are
 *        also added together, so that we don't count the same stock twice.
 *
 *        If the brewer has said they always have enough of an ingredient on hand (\c Ingredient::assumeAlwaysOnHand),
 *        we assume there is always enough of it.  With \c StockMatching::ByName, this applies if any of the same-named
 *        ingredients has that setting (as it's likely to be the brewer's own record of the ingredient that has the
 *        setting and the recipe's that doesn't).
 *
 *        The member variables are public (as this is essentially a calculation result), but are only expected to be set
 *        by \c calculate.
 */
class IngredientRequirement {
public:
   /**
    * \brief The ingredient.  This will actually be a \c Fermentable, \c Hop, \c Misc or \c Yeast.
    *
    *        We use shared pointers (as \c ObjectStoreTyped does), for this and the ingredient lists below, so that the
    *        ingredients stay valid for as long as the requirement exists -- eg in a table model -- even if an ingredient
    *        is removed from the object store in the meantime.
    */
   std::shared_ptr<Ingredient const> m_ingredient;

   //! \brief Total amount needed, in canonical units of its physical quantity
   Measurement::Amount m_needed;

   //! \brief Stock on hand measured in the same physical quantity as \c m_needed (zero if none)
   StockSummary m_stock;

   //! \brief Total stock on hand (if any) in each other physical quantity that we could not convert to that of
   //!        \c m_needed -- eg by volume if \c m_needed is by mass
   QList<Measurement::Amount> m_stockInOtherMeasures;

   /**
    * \brief If \c true, then you can only buy whole numbers of the ingredient in the physical quantity of \c m_needed,
    *        so \c minimumToBuy rounds up.  At the moment, this is only the case for yeast measured in packets.  (Other
    *        things measured by count, eg Whirlfloc tablets, can come in packs of several, so we don't try to second
    *        guess them.)
    */
   bool m_buyInWholeUnits = false;

   /**
    * \brief All the ingredients whose stock counts towards this requirement under the \c StockMatching rule used --
    *        ie, \c m_ingredient (first) and, for \c StockMatching::ByName, any other non-deleted ingredients of the same
    *        type with the same name.
    */
   QList<std::shared_ptr<Ingredient const>> m_matchingIngredients;

   /**
    * \brief Those of \c m_matchingIngredients, other than \c m_ingredient, that actually have some stock (on hand or on
    *        order) -- so we can tell the brewer where the stock came from.
    */
   QList<std::shared_ptr<Ingredient const>> m_otherIngredientsWithStock;

   /**
    * \brief Returns \c true if the brewer has said they always have enough of this ingredient on hand (see
    *        \c Ingredient::assumeAlwaysOnHand), in which case we assume there is always enough of it in stock.  For
    *        \c StockMatching::ByName, this is \c true if it is set on any of \c m_matchingIngredients.
    *
    *        If this is \c true, \c m_stock and \c m_stockInOtherMeasures are still filled in, but are not used by
    *        \c canCompare and \c minimumToBuy.
    */
   bool isAssumedAlwaysOnHand() const;

   /**
    * \brief Names of \c m_otherIngredientsWithStock, for display
    */
   QStringList otherIngredientsWithStockNames() const;

   /**
    * \brief Returns \c false if we cannot tell whether we have enough stock, because what we have in the same physical
    *        quantity is not enough, but we also have stock measured some other way (eg recipe uses grams of an
    *        ingredient but some of the stock is measured in liters).  We would need the brewer's input to know what
    *        the equivalence is.
    *
    *        If what we have in the same physical quantity is enough, then this returns \c true, regardless of whether
    *        there is also stock measured some other way.
    */
   bool canCompare() const;

   /**
    * \brief The minimum amount the brewer needs to buy (in the same units as \c m_needed), or \c std::nullopt if we
    *        can't tell (because \c canCompare() returned \c false).  Zero if there is already enough in stock.  If
    *        \c m_buyInWholeUnits is set, this is rounded up to a whole number.
    *
    *        Note that, per comments on \c StockSummary, stock that is past its best before date is counted as being in
    *        stock (and it's up to the brewer to decide whether to use it), but stock that is on order (ie not yet
    *        received) is not.
    */
   std::optional<Measurement::Amount> minimumToBuy() const;

   /**
    * \brief Returns \c true if there is enough stock, but only by using some that is past its best before date.  (We
    *        count such stock as available, as it's the brewer's judgement whether to use it, but we should warn about
    *        it.)
    */
   bool usesExpiredStock() const;

   /**
    * \brief Returns \c true if there is not enough stock on hand, but there will be once the stock that is on order
    *        arrives.
    */
   bool enoughOnceOrdersArrive() const;

   /**
    * \brief Work out the requirements for one type of ingredient across one or more recipes.
    *
    * \param IngredientClass \c Fermentable, \c Hop, \c Misc or \c Yeast
    * \param recipes The recipes we want to brew, with how many batches of each
    * \param stockOverview The stock to compare against.  (When checking lots of recipes, it's much quicker to make one
    *                      \c StockOverview and use it for all of them.)
    * \param matching Which stock counts towards each ingredient
    *
    * \return One entry per ingredient (or group of same-named ingredients for \c StockMatching::ByName) per physical
    *         quantity, sorted by ingredient name
    */
   template<class IngredientClass>
   static QList<IngredientRequirement> calculate(QList<RecipeMultiple> const & recipes,
                                                 StockOverview const & stockOverview,
                                                 StockMatching const matching);

   /**
    * \brief Convenience version of the above that makes its own \c StockOverview
    *
    * \param intendedUseDate The date on which the brewer intends to use the stock, which is what we use to decide
    *                        whether stock is past its best before date
    */
   template<class IngredientClass>
   static QList<IngredientRequirement> calculate(QList<RecipeMultiple> const & recipes,
                                                 QDate const & intendedUseDate = QDate::currentDate(),
                                                 StockMatching const matching = StockMatching::ExactIngredient) {
      return calculate<IngredientClass>(recipes, StockOverview{intendedUseDate}, matching);
   }

   //! \brief Convenience version of the above for a single recipe
   template<class IngredientClass>
   static QList<IngredientRequirement> calculate(Recipe const & recipe,
                                                 double const multiplier = 1.0,
                                                 QDate const & intendedUseDate = QDate::currentDate(),
                                                 StockMatching const matching = StockMatching::ExactIngredient) {
      return calculate<IngredientClass>(QList<RecipeMultiple>{RecipeMultiple{&recipe, multiplier}},
                                        intendedUseDate,
                                        matching);
   }
};

#endif
