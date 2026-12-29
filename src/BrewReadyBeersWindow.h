/*======================================================================================================================
 * BrewReadyBeersWindow.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef BREWREADYBEERSWINDOW_H
#define BREWREADYBEERSWINDOW_H
#pragma once

#include <array>

#include <QDialog>
#include <QLabel>
#include <QTimer>

#include "ui_brewReadyBeersWindow.h"

// Forward declarations
class Recipe;
class BrewReadyBeersTableModel;

/*!
 * \class BrewReadyBeersWindow
 *
 * \brief The "Brew-Ready Beers" window: lists all current recipes, showing which ones can be brewed with ingredients in
 *        stock and, for the others, what's missing.  See \c RecipeStockStatus for details.
 *
 *        Double-clicking a recipe opens it in the main window on its Stock Check tab, and brings the main window to
 *        the front.
 *
 *        Although we inherit from \c QDialog, we are an ordinary window (\c Qt::Window), and \c MainWindow creates us
 *        without a parent.  This is because a window with a parent is always kept in front of its parent, but here
 *        the user wants to switch back and forth between the main window and this one.  (Because we have no parent,
 *        \c MainWindow has to close us explicitly when it closes.)
 *
 *        As with \c StockCheckWidget, we recalculate when anything relevant changes (recipes, recipe additions,
 *        ingredients, stock), but only while the window is visible, and several changes in quick succession result in
 *        a single recalculation.
 */
class BrewReadyBeersWindow : public QDialog, public Ui::brewReadyBeersWindow {
   Q_OBJECT

public:
   explicit BrewReadyBeersWindow(QWidget * parent = nullptr);
   ~BrewReadyBeersWindow() override;

signals:
   /**
    * \brief Emitted when the user double-clicks a recipe.  \c MainWindow uses this to show the recipe on its Stock Check
    *        tab.
    */
   void recipeChosen(Recipe * recipe);

public slots:
   //! \brief Something has changed that might affect the results.  See class comment.
   void scheduleRefresh();

private slots:
   void refresh();
   void matchByNameToggled(bool checked);
   void rowDoubleClicked(QModelIndex const & index);

protected:
   void showEvent(QShowEvent * event) override;

   /**
    * \brief Overrides \c QWidget::changeEvent so that, on \c QEvent::LanguageChange, we update our text to the new
    *        language.
    */
   void changeEvent(QEvent * event) override;

private:
   void connectSignals();
   void updateSummary();

   BrewReadyBeersTableModel * m_model;
   QTimer                   m_refreshTimer;
   bool                     m_needsRefresh = true;

   /**
    * \brief For the summary line (under the explanation, next to the icon), for each status (in the order shown --
    *        see \c summaryStatuses), a traffic light icon and a label for the number of recipes with that status.  The
    *        labels are owned by \c widget_summary.
    */
   struct SummaryItem {
      QLabel * icon;
      QLabel * text;
   };
   std::array<SummaryItem, 4> m_summaryItems;
};

#endif