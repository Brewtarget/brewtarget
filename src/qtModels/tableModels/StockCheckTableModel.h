/*======================================================================================================================
 * qtModels/tableModels/StockCheckTableModel.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef QTMODELS_TABLEMODELS_STOCKCHECKTABLEMODEL_H
#define QTMODELS_TABLEMODELS_STOCKCHECKTABLEMODEL_H
#pragma once

#include <QAbstractTableModel>
#include <QList>
#include <QPointer>
#include <QString>

#include "model/IngredientRequirement.h"

// Forward declarations
class Recipe;

/**
 * \brief Read-only model for the "Stock Check" tab on the Recipe: for each ingredient in the recipe, how much is needed,
 *        how much is in stock, and therefore how much the brewer needs to buy.  See \c IngredientRequirement for the
 *        calculations.
 *
 *        Unlike the other table models (see \c TableModelBase), this one shows rows for several different types of
 *        object (\c Fermentable, \c Hop, \c Misc, \c Yeast) in one table.  The rows are grouped by type, and each type
 *        has its own background colour.
 *
 *        The model does not listen for changes itself; the owner calls \c refresh() when something has changed (see
 *        \c StockCheckWidget).
 */
class StockCheckTableModel : public QAbstractTableModel {
   Q_OBJECT

public:
   enum class Column : int {
      Type      ,
      Ingredient,
      Needed    ,
      InStock   ,
      ToBuy     ,
      Notes     ,
   };
   static constexpr int numColumns = static_cast<int>(Column::Notes) + 1;

   //! \brief The types of ingredient we show, in the order we show them
   enum class IngredientType : int {
      Fermentable,
      Hop        ,
      Misc       ,
      Yeast      ,
   };

   explicit StockCheckTableModel(QObject * parent = nullptr);
   ~StockCheckTableModel() override;

   //! \brief Set the recipe to check.  Does not call \c refresh().
   void setRecipe(Recipe const * recipe);

   //! \brief Set how many batches of the recipe we want to brew.  Does not call \c refresh().
   void setBatchMultiplier(double const batchMultiplier);

   //! \brief Set whether to hide rows where there is already enough in stock.  Does not call \c refresh().
   void setOnlyShowItemsToBuy(bool const onlyShowItemsToBuy);

   //! \brief Recalculate everything
   void refresh();

   //! \brief Whether there is a recipe set
   bool hasRecipe() const;

   //! \brief Number of ingredients in the recipe (regardless of whether they are currently shown)
   int numIngredients() const;

   //! \brief Number of ingredients where we need to buy something
   int numToBuy() const;

   //! \brief Number of ingredients where we can't tell whether we need to buy something
   int numCantCompare() const;

   /**
    * \brief One or two sentences summarising the results (eg how many ingredients need buying).  Used both on the
    *        Stock Check tab and when printing.
    */
   QString summaryText() const;

   //! \brief Current batch multiplier
   double batchMultiplier() const;

   //! \brief Whether we are hiding rows where there is already enough in stock
   bool onlyShowItemsToBuy() const;

   //! \name Reimplemented from QAbstractTableModel
   //! @{
   int rowCount   (QModelIndex const & parent = QModelIndex()) const override;
   int columnCount(QModelIndex const & parent = QModelIndex()) const override;
   QVariant data      (QModelIndex const & index, int role = Qt::DisplayRole) const override;
   QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
   Qt::ItemFlags flags(QModelIndex const & index) const override;
   //! @}

private:
   struct Row {
      IngredientType        ingredientType;
      IngredientRequirement requirement;
      /**
       * We take a copy of the ingredient name when we calculate the row, so that we never need to dereference
       * \c requirement.ingredient after that point.  (The ingredient could get deleted before we get round to
       * refreshing.)
       */
      QString               ingredientName;
   };

   QString notes(Row const & row) const;

   QPointer<Recipe const> m_recipe;
   double                 m_batchMultiplier    = 1.0;
   bool                   m_onlyShowItemsToBuy = false;

   //! All the rows, including any we are hiding
   QList<Row> m_allRows;
   //! The rows we are showing
   QList<Row> m_rows;
};

#endif
