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

#include <memory>
#include <optional>

#include <QAbstractTableModel>
#include <QList>
#include <QString>
#include <QStringList>

#include "measurement/Measurement.h"
#include "measurement/SystemOfMeasurement.h"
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
 *
 *        As with other tables, the user can right-click on the header of an amount column (Needed, In Stock, To Buy) to
 *        choose the system of measurement (eg Metric vs US Customary) and number of decimal places for that column.
 *        (Because a column can contain a mix of amounts measured by mass, volume and count, there is no choice of scale
 *        -- just as for amount columns in \c RecipeAdditionMiscTableModel etc.)  These settings are stored via
 *        \c SmartAmounts in the same way as for other tables.  Amounts in the Notes column follow the settings for the
 *        In Stock column, since they are all about stock.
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

   /**
    * \brief Set the recipe to check.  Does not call \c refresh().
    *
    *        Note that we only hold a weak pointer to the recipe, so the caller needs to ensure it stays in existence.
    *        (Normally the \c ObjectStore does this.)
    */
   void setRecipe(std::shared_ptr<Recipe const> const recipe);

   //! \brief Set how many batches of the recipe we want to brew.  Does not call \c refresh().
   void setBatchMultiplier(double const batchMultiplier);

   //! \brief Set whether to hide rows where there is already enough in stock.  Does not call \c refresh().
   void setOnlyShowItemsToBuy(bool const onlyShowItemsToBuy);

   //! \brief Set which stock counts towards each ingredient (see \c StockMatching).  Does not call \c refresh().
   void setStockMatching(StockMatching const stockMatching);

   //! \brief Recalculate everything
   void refresh();

   //! \brief Whether there is a recipe set (and it still exists)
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

   //! \brief Which stock counts towards each ingredient
   StockMatching stockMatching() const;

   /**
    * \brief Whether the user can choose units and decimal places for the given column (ie whether it is one of the
    *        amount columns)
    */
   static bool hasDisplaySettings(Column const column);

   /**
    * \brief The user's display settings for an amount column.  This has the setters that
    *        \c UnitAndScalePopUpMenu::applySelection needs, so the caller can pass the result of the pop-up menu
    *        straight in.  There is no scale setting, so \c setForcedRelativeScale does nothing.
    */
   class ColumnDisplaySettings {
   public:
      explicit ColumnDisplaySettings(Column const column);

      std::optional<Measurement::SystemOfMeasurement> getForcedSystemOfMeasurement() const;
      std::optional<Measurement::NumDecimalPlaces   > getForcedDecimalPlaces      () const;

      void setForcedSystemOfMeasurement(std::optional<Measurement::SystemOfMeasurement      > forcedSystemOfMeasurement) const;
      void setForcedRelativeScale      (std::optional<Measurement::UnitSystem::RelativeScale> forcedScale              ) const;
      void setForcedDecimalPlaces      (std::optional<Measurement::NumDecimalPlaces         > forcedDecimalPlaces      ) const;

   private:
      char const * m_columnName;
   };

   /**
    * \brief Call after changing a \c ColumnDisplaySettings, to get the view to redisplay the column (and, for In
    *        Stock, the Notes column too)
    */
   void displaySettingsChanged(Column const column);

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
      /**
       * Note that \c IngredientRequirement holds shared pointers to the ingredients, so it's safe to look at them even if
       * one gets deleted before we get round to refreshing.
       */
      IngredientRequirement requirement;

      //! \brief Does this row need the brewer to buy something?
      bool needsBuying() const;
      //! \brief Should this row be shown when we're only showing items to buy?
      bool showWhenOnlyItemsToBuy() const;
   };

   QString notes(Row const & row) const;

   //! \brief Display \c amount using the user's settings, if any, for \c column
   static QString displayAmount(Measurement::Amount const & amount, Column const column);

   std::weak_ptr<Recipe const> m_recipe;
   double                      m_batchMultiplier    = 1.0;
   bool                        m_onlyShowItemsToBuy = false;
   StockMatching               m_stockMatching      = StockMatching::ByName;

   //! All the rows, including any we are hiding
   QList<Row> m_allRows;
   //! The rows we are showing
   QList<Row> m_rows;
};

#endif