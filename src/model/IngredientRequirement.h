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

#include <optional>

#include <QDate>
#include <QList>

#include "measurement/Amount.h"
#include "model/Ingredient.h"
#include "model/Recipe.h"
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
 */
class IngredientRequirement {
public:
   //! \brief The ingredient.  This will actually be a \c Fermentable, \c Hop, \c Misc or \c Yeast.
   Ingredient const * ingredient = nullptr;

   //! \brief Total amount needed, in canonical units of its physical quantity
   Measurement::Amount needed;

   //! \brief Stock on hand measured in the same physical quantity as \c needed (zero if none)
   StockSummary stock;

   //! \brief Total stock on hand (if any) in each other physical quantity that we could not convert to that of
   //!        \c needed -- eg by volume if \c needed is by mass
   QList<Measurement::Amount> stockInOtherMeasures;

   /**
    * \brief If \c true, then you can only buy whole numbers of the ingredient in the physical quantity of \c needed, so
    *        \c minimumToBuy rounds up.  At the moment, this is only the case for yeast measured in packets.  (Other
    *        things measured by count, eg Whirlfloc tablets, can come in packs of several, so we don't try to second
    *        guess them.)
    */
   bool buyInWholeUnits = false;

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
    * \brief The minimum amount the brewer needs to buy (in the same units as \c needed), or \c std::nullopt if we can't
    *        tell (because \c canCompare() returned \c false).  Zero if there is already enough in stock.  If \c buyInWholeUnits is set, this is
    *        rounded up to a whole number.
    *
    *        Note that, per comments on \c StockSummary, stock that is past its best before date is counted as being in
    *        stock (and it's up to the brewer to decide whether to use it), but stock that is on order (ie not yet
    *        received) is not.
    */
   std::optional<Measurement::Amount> minimumToBuy() const;

   /**
    * \brief Work out the requirements for one type of ingredient across one or more recipes.
    *
    * \param IngredientClass \c Fermentable, \c Hop, \c Misc or \c Yeast
    * \param recipes The recipes we want to brew, with how many batches of each
    * \param asOf The date at which we decide whether stock is past its best before date
    *
    * \return One entry per ingredient per physical quantity, sorted by ingredient name
    */
   template<class IngredientClass>
   static QList<IngredientRequirement> calculate(QList<RecipeMultiple> const & recipes,
                                                 QDate const & asOf = QDate::currentDate());

   //! \brief Convenience version of the above for a single recipe
   template<class IngredientClass>
   static QList<IngredientRequirement> calculate(Recipe const & recipe,
                                                 double const multiplier = 1.0,
                                                 QDate const & asOf = QDate::currentDate()) {
      return calculate<IngredientClass>(QList<RecipeMultiple>{RecipeMultiple{&recipe, multiplier}}, asOf);
   }
};

#endif
