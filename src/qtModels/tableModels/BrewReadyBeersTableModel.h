/*======================================================================================================================
 * qtModels/tableModels/BrewReadyBeersTableModel.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef QTMODELS_TABLEMODELS_BREWREADYBEERSTABLEMODEL_H
#define QTMODELS_TABLEMODELS_BREWREADYBEERSTABLEMODEL_H
#pragma once

#include <QAbstractTableModel>
#include <QList>

#include "model/RecipeStockStatus.h"

/**
 * \brief Read-only model for the "Brew-Ready Beers" window: one row per current recipe, showing whether it can be brewed
 *        with the ingredients in stock and, if not, what's missing.  See \c RecipeStockStatus for the calculations and
 *        the order of the rows.
 *
 *        As with \c StockCheckTableModel, the model does not listen for changes itself; the owner calls \c refresh()
 *        when something has changed (see \c BrewReadyBeersWindow).
 */
class BrewReadyBeersTableModel : public QAbstractTableModel {
   Q_OBJECT

public:
   enum class Column : int {
      Recipe            ,
      Style             ,
      Status            ,
      NumMissing        ,
      MissingIngredients,
      Notes             ,
   };
   static constexpr int numColumns = static_cast<int>(Column::Notes) + 1;

   explicit BrewReadyBeersTableModel(QObject * parent = nullptr);
   ~BrewReadyBeersTableModel() override;

   //! \brief Set which stock counts towards each ingredient (see \c StockMatching).  Does not call \c refresh().
   void setStockMatching(StockMatching const stockMatching);

   //! \brief Which stock counts towards each ingredient
   StockMatching stockMatching() const;

   //! \brief Recalculate everything
   void refresh();

   //! \brief The status of the recipe shown in \c row, or \c nullptr if \c row is out of range
   RecipeStockStatus const * statusForRow(int const row) const;

   //! \brief Number of recipes with the given status
   int numWithStatus(RecipeStockStatus::Status const status) const;

   //! \brief Short, translated, description of a status, eg "Can brew"
   static QString statusText(RecipeStockStatus::Status const status);

   //! \name Reimplemented from QAbstractTableModel
   //! @{
   int rowCount   (QModelIndex const & parent = QModelIndex()) const override;
   int columnCount(QModelIndex const & parent = QModelIndex()) const override;
   QVariant data      (QModelIndex const & index, int role = Qt::DisplayRole) const override;
   QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
   Qt::ItemFlags flags(QModelIndex const & index) const override;
   //! @}

private:
   QString notes(RecipeStockStatus const & status) const;

   StockMatching            m_stockMatching = StockMatching::ByName;
   QList<RecipeStockStatus> m_rows;
};

#endif
