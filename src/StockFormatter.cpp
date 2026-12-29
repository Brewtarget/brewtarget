/*======================================================================================================================
 * StockFormatter.cpp is part of Brewtarget, and is copyright the following authors 2016-2026:
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Mattias Måhl <mattias@kejsarsten.com>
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
#include "StockFormatter.h"

#include <algorithm>
#include <type_traits>

#include <QColor>
#include <QFont>
#include <QList>
#include <QMap>
#include <QStringList>

#include "config/PersistentSettings.h"
#include "database/ObjectStoreWrapper.h"
#include "Html.h"
#include "Localization.h"
#include "MainWindow.h"
#include "measurement/Measurement.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/Yeast.h"
#include "qtModels/tableModels/StockCheckTableModel.h"

namespace {
   /**
    * @brief Create Stock HTML Header
    *
    * @return QString
    */
   QString createStockHeader() {
      return Html::createHeader(QObject::tr("Stock"), ":css/inventory.css") +
            QString("<h1>%1 &mdash; %2</h1>")
                  .arg(QObject::tr("Stock"))
                  .arg(Localization::displayDateUserFormated(QDate::currentDate()));
   }

   /**
    * \brief Create Stock HTML Table for one type of ingredient.  There is one row per ingredient that we have in stock
    *        (or, in the unusual case of an ingredient where some stock is measured one way (eg by mass) and some another
    *        (eg by volume), one row for each way it is measured).  The amount shown is what is left (ie amount
    *        purchased less amount used), with notes about any of it that is past its best before date or not yet marked
    *        as received.
    *
    * \param heading
    * \param tableId Used for CSS
    */
   template<class StockPurchaseClass>
   QString createStockTable(QString const & heading, char const * const tableId) {
      using IngredientClass = typename StockPurchaseClass::IngredientClass;

      //
      // Find all the ingredients for which there is some stock left
      //
      QList<IngredientClass const *> ingredients;
      for (StockPurchaseClass const * purchase : ObjectStoreWrapper::getAllRaw<StockPurchaseClass>()) {
         if (purchase->deleted() || qFuzzyIsNull(purchase->amountRemaining().quantity)) {
            continue;
         }
         IngredientClass const * ingredient = purchase->ingredientRaw();
         if (ingredient && !ingredients.contains(ingredient)) {
            ingredients.append(ingredient);
         }
      }
      if (ingredients.isEmpty()) {
         return QString{};
      }
      std::sort(ingredients.begin(),
                ingredients.end(),
                [](IngredientClass const * lhs, IngredientClass const * rhs) {
                   return QString::localeAwareCompare(lhs->name(), rhs->name()) < 0;
                });

      constexpr bool isHop = std::is_same_v<IngredientClass, Hop>;

      QString result = QString("<h2>%1</h2>").arg(heading);
      result += QString("<table id=\"%1\">").arg(tableId);
      result += "<tr>";
      result += QString("<th align=\"left\" width=\"%1\">%2</th>").arg(isHop ? "30%" : "40%").arg(QObject::tr("Name"));
      if constexpr (isHop) {
         result += QString("<th align=\"left\" width=\"10%\">%1</th>").arg(QObject::tr("Alpha %"));
      }
      result += QString("<th align=\"left\" width=\"20%\">%1</th>").arg(QObject::tr("Amount"));
      result += QString("<th align=\"left\" width=\"40%\">%1</th>").arg(StockCheckTableModel::tr("Notes"));
      result += "</tr>";

      for (IngredientClass const * ingredient : ingredients) {
         auto const stockByMeasure = StockPurchaseClass::getStockByMeasure(*ingredient);
         for (StockSummary const & stock : stockByMeasure) {
            QStringList notes;
            if (stock.expired.quantity > 0.0) {
               notes.append(
                  StockCheckTableModel::tr("%1 past best before date").arg(Measurement::displayAmount(stock.expired))
               );
            }
            if (stock.onOrder.quantity > 0.0) {
               notes.append(
                  StockCheckTableModel::tr("%1 on order").arg(Measurement::displayAmount(stock.onOrder))
               );
            }
            result += "<tr>";
            result += QString("<td>%1</td>").arg(ingredient->name().toHtmlEscaped());
            if constexpr (isHop) {
               result += QString("<td>%1</td>").arg(Localization::getLocale().toString(ingredient->alpha_pct(), 'f', 1));
            }
            result += QString("<td>%1</td>").arg(Measurement::displayAmount(stock.total));
            result += QString("<td>%1</td>").arg(notes.join(QStringLiteral("; ")).toHtmlEscaped());
            result += "</tr>";
         }
      }
      result += "</table>";
      return result;
   }

   QString createStockTableFermentable() {
      return createStockTable<StockPurchaseFermentable>(QObject::tr("Fermentables"), "fermentables");
   }

   QString createStockTableHop() {
      return createStockTable<StockPurchaseHop>(QObject::tr("Hops"), "hops");
   }

   QString createStockTableMiscellaneous() {
      return createStockTable<StockPurchaseMisc>(QObject::tr("Miscellaneous"), "misc");
   }

   QString createStockTableYeast() {
      return createStockTable<StockPurchaseYeast>(QObject::tr("Yeast"), "yeast");
   }

   /**
    * Create Stock HTML Body
    */
   QString createStockBody(StockFormatter::HtmlGenerationFlags flags) {
      // Only generate users selection of Ingredient stock.
      QString result =
         ((flags & StockFormatter::HtmlGenerationFlag::FERMENTABLES ) ? createStockTableFermentable() : "") +
         ((flags & StockFormatter::HtmlGenerationFlag::HOPS         ) ? createStockTableHop() : "") +
         ((flags & StockFormatter::HtmlGenerationFlag::MISCELLANEOUS) ? createStockTableMiscellaneous() : "") +
         ((flags & StockFormatter::HtmlGenerationFlag::YEAST        ) ? createStockTableYeast() : "");

      // If user selects no printout or if there are no stock for the selected ingredients
      if (result.size() == 0) {
         result = QObject::tr("No stock available.");
      }

      return result;
   }

   /**
    * \brief The Stock Check tab uses translucent row colours so they work with light and dark themes.  On paper (or in
    *        an HTML file) the background is white, so we work out the equivalent opaque colour, which is more reliable
    *        than hoping that everything we output to understands colours with an alpha channel.
    */
   QString opaqueOnWhite(QColor const & color) {
      if (!color.isValid()) {
         return QString{};
      }
      double const alpha = color.alphaF();
      auto blend = [alpha](int const component) {
         return static_cast<int>(255.0 + (component - 255.0) * alpha + 0.5);
      };
      return QColor{blend(color.red()), blend(color.green()), blend(color.blue())}.name();
   }

   /**
    * Create Stock HTML Footer
    */
   QString createStockFooter() {
      return Html::createFooter();
   }

}

QString StockFormatter::createStockCheckHtmlBody(Recipe const & recipe,
                                                 double const batchMultiplier,
                                                 bool const onlyShowItemsToBuy,
                                                 StockMatching const stockMatching) {
   //
   // We use the same model as the Stock Check tab, so that the printout says exactly the same as the screen
   //
   StockCheckTableModel model;
   model.setRecipe(ObjectStoreWrapper::getShared(recipe));
   model.setBatchMultiplier(batchMultiplier);
   model.setOnlyShowItemsToBuy(onlyShowItemsToBuy);
   model.setStockMatching(stockMatching);
   model.refresh();

   QString result = QString("<h2>%1</h2>").arg(StockCheckTableModel::tr("Stock Check"));

   QStringList settings;
   settings.append(StockCheckTableModel::tr("Number of batches: %1").arg(Localization::getLocale().toString(batchMultiplier)));
   if (onlyShowItemsToBuy) {
      settings.append(StockCheckTableModel::tr("Only showing what needs to be bought"));
   }
   if (stockMatching == StockMatching::ByName) {
      settings.append(StockCheckTableModel::tr("Matching ingredients by name"));
   }
   settings.append(Localization::displayDateUserFormated(QDate::currentDate()));
   result += QString("<p>%1</p>").arg(settings.join(QStringLiteral(" &middot; ")));

   int const numRows    = model.rowCount();
   int const numColumns = model.columnCount();
   if (numRows > 0) {
      result += "<table id=\"stockCheck\" width=\"100%\" border=\"1\" cellspacing=\"0\" cellpadding=\"3\">";
      result += "<tr>";
      for (int column = 0; column < numColumns; ++column) {
         result += QString("<th align=\"left\">%1</th>").arg(
            model.headerData(column, Qt::Horizontal, Qt::DisplayRole).toString().toHtmlEscaped()
         );
      }
      result += "</tr>";
      for (int row = 0; row < numRows; ++row) {
         result += "<tr>";
         for (int column = 0; column < numColumns; ++column) {
            QModelIndex const index = model.index(row, column);
            QString text = model.data(index, Qt::DisplayRole).toString().toHtmlEscaped();
            QVariant const font = model.data(index, Qt::FontRole);
            if (font.isValid() && font.value<QFont>().bold()) {
               text = QString("<b>%1</b>").arg(text);
            }
            QVariant const alignment = model.data(index, Qt::TextAlignmentRole);
            bool const alignRight =
               alignment.isValid() && (alignment.value<Qt::Alignment>() & Qt::AlignRight);
            QString const bgColor = opaqueOnWhite(model.data(index, Qt::BackgroundRole).value<QColor>());
            //
            // Portrait pages don't have a lot of room for six columns, so we let the ingredient name and notes wrap, but
            // keep everything else on one line.
            //
            auto const typedColumn = static_cast<StockCheckTableModel::Column>(column);
            bool const noWrap = typedColumn != StockCheckTableModel::Column::Ingredient &&
                                typedColumn != StockCheckTableModel::Column::Notes;
            result += QString("<td%1%2%3>%4</td>")
               .arg(bgColor.isEmpty() ? QString{} : QString(" bgcolor=\"%1\"").arg(bgColor))
               .arg(alignRight ? QString(" align=\"right\"") : QString{})
               .arg(noWrap ? QString(" nowrap") : QString{})
               .arg(text);
         }
         result += "</tr>";
      }
      result += "</table>";
   }

   result += QString("<p>%1</p>").arg(model.summaryText().toHtmlEscaped());
   return result;
}

QString StockFormatter::createStockCheckHtml(Recipe const & recipe,
                                             double const batchMultiplier,
                                             bool const onlyShowItemsToBuy,
                                             StockMatching const stockMatching) {
   return Html::createHeader(StockCheckTableModel::tr("Stock Check"), ":css/recipe.css") +
          QString("<h1>%1</h1>").arg(recipe.name().toHtmlEscaped()) +
          createStockCheckHtmlBody(recipe, batchMultiplier, onlyShowItemsToBuy, stockMatching) +
          Html::createFooter();
}

QString StockFormatter::createStockHtml(HtmlGenerationFlags flags) {
   return createStockHeader() +
          createStockBody(flags) +
          createStockFooter();
}