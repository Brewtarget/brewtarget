/*======================================================================================================================
 * widgets/StockCheckWidget.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef WIDGETS_STOCKCHECKWIDGET_H
#define WIDGETS_STOCKCHECKWIDGET_H
#pragma once

#include <QPointer>
#include <QTimer>
#include <QWidget>

#include "model/StockOverview.h"
#include "ui_stockCheckWidget.h"

// Forward declarations
class Recipe;
class StockCheckTableModel;

/*!
 * \class StockCheckWidget
 *
 * \brief The "Stock Check" tab on the recipe: shows all the ingredients needed for the recipe, how much of each is in
 *        stock, and therefore what the brewer would need to buy to brew it.  The brewer can also say how many batches
 *        she/he wants to brew.
 *
 *        We recalculate when the recipe changes or when any stock changes, but only while the tab is visible.  (If
 *        something changes while the tab is hidden, we just remember that we need to recalculate next time it is
 *        shown.)  Several changes in quick succession (eg as the recipe recalculates itself) result in a single
 *        recalculation.
 */
class StockCheckWidget : public QWidget, public Ui::stockCheckWidget {
   Q_OBJECT

public:
   explicit StockCheckWidget(QWidget * parent = nullptr);
   ~StockCheckWidget() override;

   //! \brief Set the recipe to check.  This also resets the number of batches to 1.
   void setRecipe(Recipe * recipe);

   //! \brief How many batches the user has asked for (so that printing can use the same setting)
   double batchMultiplier() const;

   //! \brief Whether the user has asked to hide rows where there is enough in stock (so printing can do the same)
   bool onlyShowItemsToBuy() const;

   //! \brief Which stock counts towards each ingredient (so printing can do the same)
   StockMatching stockMatching() const;

   //! \brief Set which stock counts towards each ingredient (eg to be the same as in the "Brew-Ready Beers" window)
   void setStockMatching(StockMatching const stockMatching);

public slots:
   /**
    * \brief Something has changed that might affect the stock check.  Recalculate (soon) if we're visible, otherwise
    *        remember to recalculate when we're next shown.
    */
   void scheduleRefresh();

private slots:
   /**
    * \brief Pops up the menu for choosing units and decimal places when the user right-clicks the header of an amount
    *        column -- as for other tables (see \c BtTableModel::contextMenu)
    */
   void headerContextMenu(QPoint const & point);

   void batchMultiplierChanged(double value);
   void onlyToBuyToggled(bool checked);
   void matchByNameToggled(bool checked);
   void refresh();

protected:
   void showEvent(QShowEvent * event) override;

   /**
    * \brief Overrides \c QWidget::changeEvent so that, on \c QEvent::LanguageChange, we update our text to the new
    *        language.
    */
   void changeEvent(QEvent * event) override;

private:
   void connectStockSignals();
   void updateSummary();

   QPointer<Recipe>       m_recipeObs;
   StockCheckTableModel * m_model;
   QTimer                 m_refreshTimer;
   bool                   m_needsRefresh = true;
};

#endif