/*======================================================================================================================
 * StockFormatter.h is part of Brewtarget, and is copyright the following authors 2016-2026:
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Mark de Wever <koraq@xs4all.nl>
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
#ifndef STOCK_FORMATTER_H
#define STOCK_FORMATTER_H
#pragma once

#include <cstdint>

#include <QFlags> // For Q_DECLARE_FLAGS

#include "model/StockOverview.h" // For StockMatching

class QString;
class Recipe;

namespace StockFormatter {

   enum class HtmlGenerationFlag {
      NO_OPERATION          = 0,
      FERMENTABLES          = (1 << 0),
      HOPS                  = (1 << 1),
      YEAST                 = (1 << 2),
      MISCELLANEOUS         = (1 << 3)
   };
   Q_DECLARE_FLAGS(HtmlGenerationFlags, HtmlGenerationFlag)

   /**
    * @brief Create a Stock HTML for export
    *
    * @return QString containing the HTML code for the inventory tables.
    */
   QString createStockHtml(HtmlGenerationFlags flags);

   /**
    * \brief Create the HTML for the stock check of a recipe (ie what's needed, what's in stock, what to buy -- the same
    *        as the Stock Check tab on the recipe -- see \c StockCheckTableModel), without the HTML header and footer,
    *        so that it can be included in a recipe printout.
    *
    * \param recipe
    * \param batchMultiplier How many batches of the recipe the brewer wants to brew
    * \param onlyShowItemsToBuy If \c true, omit ingredients of which there is already enough in stock
    */
   QString createStockCheckHtmlBody(Recipe const & recipe,
                                    double batchMultiplier,
                                    bool onlyShowItemsToBuy,
                                    StockMatching stockMatching = StockMatching::ExactIngredient);

   /**
    * \brief As \c createStockCheckHtmlBody, but as a complete HTML document
    */
   QString createStockCheckHtml(Recipe const & recipe,
                                double batchMultiplier,
                                bool onlyShowItemsToBuy,
                                StockMatching stockMatching = StockMatching::ExactIngredient);

}

Q_DECLARE_OPERATORS_FOR_FLAGS(StockFormatter::HtmlGenerationFlags)

#endif