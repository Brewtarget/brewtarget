/*======================================================================================================================
 * model/StockTotal.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef MODEL_STOCKTOTAL_H
#define MODEL_STOCKTOTAL_H
#pragma once

#include <memory>

#include <QDate>
#include <QMap>

#include "measurement/PhysicalQuantity.h"
#include "model/StockPurchase.h"
#include "model/StockPurchaseBase.h" // For StockSummary

/**
 * \brief The total stock (on hand and on order) of one ingredient, broken down by the physical quantity (eg Mass,
 *        Volume, Count) in which it is measured.  So, by analogy with \c StockPurchaseHop and \c StockUseHop, a
 *        \c StockTotal<Hop> is the total stock of one \c Hop.
 *
 *        This is a calculated, transient, object -- it is not stored in the database.  It's normally obtained from a
 *        \c StockOverview, which works out the totals for all ingredients at once.
 *
 *        How each purchase counts towards the total is decided by \c StockPurchaseBase::addToStockByMeasure, so the
 *        totals here are always the same as from \c StockPurchaseBase::getStockByMeasure.
 *
 * \param IngredientClass \c Fermentable, \c Hop, \c Misc or \c Yeast
 */
template<class IngredientClass>
class StockTotal {
public:
   using StockPurchaseClass = typename IngredientClass::StockPurchaseClass;

   //! \brief Constructs a total with no stock
   explicit StockTotal(std::shared_ptr<IngredientClass const> ingredient) :
      m_ingredient{std::move(ingredient)},
      m_byMeasure{} {
      Q_ASSERT(this->m_ingredient);
      return;
   }

   //! \brief The ingredient whose stock this is
   std::shared_ptr<IngredientClass const> const & ingredient() const {
      return this->m_ingredient;
   }

   /**
    * \brief The stock, by physical quantity.  Only physical quantities in which there is some stock (on hand or on
    *        order) are included.
    */
   QMap<Measurement::PhysicalQuantity, StockSummary> const & byMeasure() const {
      return this->m_byMeasure;
   }

   /**
    * \brief Add a purchase of this ingredient to the total
    *
    * \param purchase
    * \param intendedUseDate The date on which the brewer intends to use the stock, which is what we use to decide
    *                        whether stock is past its best before date
    */
   void add(StockPurchaseClass const & purchase, QDate const & intendedUseDate) {
      Q_ASSERT(purchase.ingredientId() == this->m_ingredient->key());
      purchase.addToStockByMeasure(this->m_byMeasure, intendedUseDate);
      return;
   }

   //! \brief Whether there is any stock at all, on hand or on order
   bool hasStock() const {
      for (StockSummary const & summary : this->m_byMeasure) {
         if (summary.total.quantity > 0.0 || summary.onOrder.quantity > 0.0) {
            return true;
         }
      }
      return false;
   }

private:
   std::shared_ptr<IngredientClass const> m_ingredient;
   QMap<Measurement::PhysicalQuantity, StockSummary> m_byMeasure;
};

#endif
