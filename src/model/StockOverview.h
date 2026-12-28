/*======================================================================================================================
 * model/StockOverview.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef MODEL_STOCKOVERVIEW_H
#define MODEL_STOCKOVERVIEW_H
#pragma once

#include <memory>

#include <QDate>
#include <QList>
#include <QString>

#include "model/StockTotal.h"

// Forward declarations
class NamedEntity;

/**
 * \brief How we decide which stock counts towards an ingredient needed by a recipe.
 */
enum class StockMatching {
   /**
    * Only stock recorded against exactly the same ingredient record counts.
    */
   ExactIngredient,
   /**
    * Stock recorded against any ingredient of the same type with the same name counts.  Names are compared ignoring
    * case, leading/trailing spaces and any number in brackets at the end that we add to distinguish otherwise identical
    * names (see \c NamedEntity::strippedName).  So, eg, stock of "Cascade (2)" counts towards "Cascade" and vice
    * versa.
    *
    * This is useful because importing a recipe from a file often creates new ingredient records (eg "Cascade (1)")
    * rather than using the ones the brewer has recorded stock against.
    */
   ByName,
};

/**
 * \brief An overview of all the stock on hand (and on order): the \c StockTotal for every ingredient of every type.
 *
 *        For one recipe, it's fine to look up the stock of each ingredient individually (\c
 *        StockPurchaseBase::getStockByMeasure).  But that searches all the stock purchases of the relevant type each
 *        time, which gets slow when we're checking lots of recipes (eg in the "Brew-Ready Beers" window).  So, instead,
 *        this class makes a single pass over all the stock purchases, and also indexes all the ingredients by name
 *        (for \c StockMatching::ByName).
 *
 *        The overview doesn't update itself if stock changes, so it should be used straight away and then thrown away.
 *        In particular, the ingredient pointers it returns are only valid as long as the ingredients aren't deleted
 *        from the object store.
 */
class StockOverview {
public:
   /**
    * \param intendedUseDate The date on which the brewer intends to use the stock, which is what we use to decide
    *                        whether stock is past its best before date
    */
   explicit StockOverview(QDate const & intendedUseDate = QDate::currentDate());
   ~StockOverview();

   //! \brief The date used to decide whether stock is past its best before date -- see constructor
   QDate const & intendedUseDate() const;

   /**
    * \brief Stock of exactly this ingredient.  Same as \c StockPurchaseBase::getStockByMeasure(ingredient,
    *        intendedUseDate()) but without searching all the stock purchases.
    *
    * \param ingredient A \c Fermentable, \c Hop, \c Misc or \c Yeast
    */
   template<class IngredientClass>
   StockTotal<IngredientClass> stockTotal(std::shared_ptr<IngredientClass const> const & ingredient) const;

   /**
    * \brief All the (non-deleted) ingredients whose stock counts towards \c ingredient under the given matching rule.
    *        This always includes \c ingredient itself (first), even if it is deleted.
    *
    * \param ingredient A \c Fermentable, \c Hop, \c Misc or \c Yeast
    * \param matching
    */
   template<class IngredientClass>
   QList<std::shared_ptr<IngredientClass const>> matchingIngredients(
      std::shared_ptr<IngredientClass const> const & ingredient,
      StockMatching const matching
   ) const;

   /**
    * \brief The key we use for comparing names under \c StockMatching::ByName
    */
   static QString nameForMatching(NamedEntity const & namedEntity);

private:
   class impl;
   std::unique_ptr<impl> pimpl;
};

#endif
