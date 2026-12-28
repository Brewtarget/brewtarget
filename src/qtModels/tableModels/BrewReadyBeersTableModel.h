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
#include <QIcon>
#include <QList>

#include "model/RecipeStockStatus.h"

/**
 * \brief Read-only model for the "Brew-Ready Beers" window: one row per current recipe, showing whether it can be brewed
 *        with the ingredients in stock and, if not, what's missing.  See \c RecipeStockStatus for the calculations and
 *        the order of the rows.
 *
 *        As with \c StockCheckTableModel, the model does not listen for changes itself; the owner calls \c refresh()
 *        when something has changed (see \c BrewReadyBeersWindow).
 *
 *        The model does its own sorting (see \c sort), rather than having a \c QSortFilterProxyModel in front of it.
 *        This keeps things simple for \c statusForRow, and means we can always fall back to the default order (see
 *        \c RecipeStockStatus::operator<=>) for rows that are equal on the column being sorted.
 */
class BrewReadyBeersTableModel : public QAbstractTableModel {
   Q_OBJECT

public:
   enum class Column : int {
      Recipe            ,
      Style             ,
      BrewReady         ,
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

   /**
    * \brief Very short, translated, text for a status -- eg "Yes", "No", "?".  The "Brew-Ready?" column shows
    *        \c statusIcon rather than text, but we still use this for accessibility (eg screen readers).
    */
   static QString statusText(RecipeStockStatus::Status const status);

   /**
    * \brief Traffic light icon for a status: green = brew-ready, amber = brew-ready once orders arrive, red = missing
    *        ingredients, all lights out = can't tell.
    */
   static QIcon statusIcon(RecipeStockStatus::Status const status);

   /**
    * \brief Translated description of a status, eg "Missing ingredients", for the summary line and tooltips
    */
   static QString statusDescription(RecipeStockStatus::Status const status);

   //! \name Reimplemented from QAbstractTableModel
   //! @{
   int rowCount   (QModelIndex const & parent = QModelIndex()) const override;
   int columnCount(QModelIndex const & parent = QModelIndex()) const override;
   QVariant data      (QModelIndex const & index, int role = Qt::DisplayRole) const override;
   QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
   Qt::ItemFlags flags(QModelIndex const & index) const override;
   void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;
   //! @}

private:
   QString notes(RecipeStockStatus const & status) const;

   //! \brief Sort \c m_rows by \c m_sortColumn and \c m_sortOrder.  Caller is responsible for telling the view.
   void sortRows();

   StockMatching            m_stockMatching = StockMatching::ByName;
   QList<RecipeStockStatus> m_rows;
   //! Sorting by the Brew-Ready? column, ascending, gives the default order -- see \c RecipeStockStatus::operator<=>
   Column                   m_sortColumn = Column::BrewReady;
   Qt::SortOrder            m_sortOrder  = Qt::AscendingOrder;
};

#endif
