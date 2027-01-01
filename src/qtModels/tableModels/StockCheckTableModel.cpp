/*======================================================================================================================
 * qtModels/tableModels/StockCheckTableModel.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "qtModels/tableModels/StockCheckTableModel.h"

#include <algorithm>

#include <QColor>
#include <QFont>
#include <QStringList>

#include "measurement/Measurement.h"
#include "measurement/UnitSystem.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/Yeast.h"
#include "widgets/SmartAmounts.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_StockCheckTableModel.cpp"
#endif

namespace {
   //
   // We use translucent colours so that they tint whatever the base colour of the table is, which means they work for
   // both light and dark themes.  The hues are chosen to be easy to tell apart, and loosely suggestive of the
   // ingredients: amber for malt, green for hops, blue for miscs (many of which are water agents), purple for yeast.
   //
   // Note that we don't rely on colour alone to distinguish the types, as there is also the Type column.
   //
   constexpr int alpha = 48;
   QColor const backgroundColorFermentable {230, 160,  40, alpha};
   QColor const backgroundColorHop         { 70, 170,  60, alpha};
   QColor const backgroundColorMisc        { 60, 130, 210, alpha};
   QColor const backgroundColorYeast       {160,  90, 200, alpha};

   QColor backgroundColor(StockCheckTableModel::IngredientType const ingredientType) {
      switch (ingredientType) {
         case StockCheckTableModel::IngredientType::Fermentable: return backgroundColorFermentable;
         case StockCheckTableModel::IngredientType::Hop        : return backgroundColorHop        ;
         case StockCheckTableModel::IngredientType::Misc       : return backgroundColorMisc       ;
         case StockCheckTableModel::IngredientType::Yeast      : return backgroundColorYeast      ;
      }
      Q_UNREACHABLE();
   }

   QString typeName(StockCheckTableModel::IngredientType const ingredientType) {
      switch (ingredientType) {
         case StockCheckTableModel::IngredientType::Fermentable: return Fermentable::localisedName();
         case StockCheckTableModel::IngredientType::Hop        : return Hop        ::localisedName();
         case StockCheckTableModel::IngredientType::Misc       : return Misc       ::localisedName();
         case StockCheckTableModel::IngredientType::Yeast      : return Yeast      ::localisedName();
      }
      Q_UNREACHABLE();
   }

   /**
    * \brief Name under which we store display settings (via \c SmartAmounts).  Needs to be the same as the class name,
    *        for the same reasons as \c ColumnInfo::modelName.
    */
   constexpr char const * modelNameForSettings = "StockCheckTableModel";

   /**
    * \brief Name for each amount column under which we store display settings.  These need to stay the same from one
    *        version of the software to the next, so don't change them!
    */
   char const * columnNameForSettings(StockCheckTableModel::Column const column) {
      switch (column) {
         case StockCheckTableModel::Column::Needed : return "Needed";
         case StockCheckTableModel::Column::InStock: return "InStock";
         case StockCheckTableModel::Column::ToBuy  : return "ToBuy";
         default:
            break;
      }
      // It's a coding error to ask for display settings for a non-amount column
      Q_ASSERT(false);
      return "";
   }
}

bool StockCheckTableModel::Row::needsBuying() const {
   std::optional<Measurement::Amount> const minimumToBuy = this->requirement.minimumToBuy();
   return minimumToBuy && minimumToBuy->quantity > 0.0;
}

bool StockCheckTableModel::Row::showWhenOnlyItemsToBuy() const {
   return this->needsBuying() || !this->requirement.canCompare();
}

StockCheckTableModel::StockCheckTableModel(QObject * parent) : QAbstractTableModel{parent} {
   return;
}

StockCheckTableModel::~StockCheckTableModel() = default;

void StockCheckTableModel::setRecipe(std::shared_ptr<Recipe const> const recipe) {
   this->m_recipe = recipe;
   return;
}

void StockCheckTableModel::setBatchMultiplier(double const batchMultiplier) {
   this->m_batchMultiplier = batchMultiplier;
   return;
}

void StockCheckTableModel::setOnlyShowItemsToBuy(bool const onlyShowItemsToBuy) {
   this->m_onlyShowItemsToBuy = onlyShowItemsToBuy;
   return;
}

void StockCheckTableModel::setStockMatching(StockMatching const stockMatching) {
   this->m_stockMatching = stockMatching;
   return;
}

StockMatching StockCheckTableModel::stockMatching() const {
   return this->m_stockMatching;
}

void StockCheckTableModel::refresh() {
   this->beginResetModel();

   this->m_allRows.clear();
   this->m_rows.clear();

   if (std::shared_ptr<Recipe const> const recipe = this->m_recipe.lock()) {
      QList<RecipeMultiple> const recipes{RecipeMultiple{recipe.get(), this->m_batchMultiplier}};
      // One overview of the stock for all ingredient types
      StockOverview const stockOverview;
      auto addRows = [&]<class IngredientClass>(IngredientType const ingredientType) {
         for (IngredientRequirement const & requirement :
              IngredientRequirement::calculate<IngredientClass>(recipes, stockOverview, this->m_stockMatching)) {
            this->m_allRows.append(Row{.ingredientType = ingredientType, .requirement = requirement});
         }
      };
      addRows.template operator()<Fermentable>(IngredientType::Fermentable);
      addRows.template operator()<Hop        >(IngredientType::Hop        );
      addRows.template operator()<Misc       >(IngredientType::Misc       );
      addRows.template operator()<Yeast      >(IngredientType::Yeast      );
   }

   for (Row const & row : this->m_allRows) {
      if (!this->m_onlyShowItemsToBuy || row.showWhenOnlyItemsToBuy()) {
         this->m_rows.append(row);
      }
   }

   this->endResetModel();
   return;
}

bool StockCheckTableModel::hasRecipe() const {
   return !this->m_recipe.expired();
}

int StockCheckTableModel::numIngredients() const {
   return this->m_allRows.size();
}

int StockCheckTableModel::numToBuy() const {
   return std::ranges::count_if(this->m_allRows, [](Row const & row) { return row.needsBuying(); });
}

int StockCheckTableModel::numCantCompare() const {
   return std::ranges::count_if(this->m_allRows, [](Row const & row) { return !row.requirement.canCompare(); });
}

QString StockCheckTableModel::summaryText() const {
   if (!this->hasRecipe()) {
      return tr("No recipe selected.");
   }
   if (this->numIngredients() == 0) {
      return tr("This recipe does not have any ingredients yet.");
   }

   int const numToBuy       = this->numToBuy();
   int const numCantCompare = this->numCantCompare();
   if (numToBuy == 0 && numCantCompare == 0) {
      return tr("You have enough of everything in stock to brew this.");
   }

   QStringList parts;
   if (numToBuy > 0) {
      parts.append(tr("%n ingredient(s) to buy.", nullptr, numToBuy));
   }
   if (numCantCompare > 0) {
      parts.append(
         tr("For %n ingredient(s), some stock is measured differently from the recipe.", nullptr, numCantCompare)
      );
      parts.append(tr("You need to check these yourself."));
   }
   return parts.join(QStringLiteral("  "));
}

double StockCheckTableModel::batchMultiplier() const {
   return this->m_batchMultiplier;
}

bool StockCheckTableModel::onlyShowItemsToBuy() const {
   return this->m_onlyShowItemsToBuy;
}

int StockCheckTableModel::rowCount(QModelIndex const & parent) const {
   if (parent.isValid()) {
      return 0;
   }
   return this->m_rows.size();
}

int StockCheckTableModel::columnCount(QModelIndex const & parent) const {
   if (parent.isValid()) {
      return 0;
   }
   return numColumns;
}

bool StockCheckTableModel::hasDisplaySettings(Column const column) {
   return column == Column::Needed || column == Column::InStock || column == Column::ToBuy;
}

StockCheckTableModel::ColumnDisplaySettings::ColumnDisplaySettings(Column const column) :
   m_columnName{columnNameForSettings(column)} {
   return;
}

std::optional<Measurement::SystemOfMeasurement>
StockCheckTableModel::ColumnDisplaySettings::getForcedSystemOfMeasurement() const {
   return SmartAmounts::getForcedSystemOfMeasurement(modelNameForSettings, this->m_columnName);
}

std::optional<Measurement::NumDecimalPlaces> StockCheckTableModel::ColumnDisplaySettings::getForcedDecimalPlaces() const {
   return SmartAmounts::getForcedDecimalPlaces(modelNameForSettings, this->m_columnName);
}

void StockCheckTableModel::ColumnDisplaySettings::setForcedSystemOfMeasurement(
   std::optional<Measurement::SystemOfMeasurement> const forcedSystemOfMeasurement
) const {
   SmartAmounts::setForcedSystemOfMeasurement(modelNameForSettings, this->m_columnName, forcedSystemOfMeasurement);
   return;
}

void StockCheckTableModel::ColumnDisplaySettings::setForcedRelativeScale(
   [[maybe_unused]] std::optional<Measurement::UnitSystem::RelativeScale> const forcedScale
) const {
   // Columns mix mass, volume and count, so there's no meaningful scale to force.  (UnitAndScalePopUpMenu doesn't offer
   // the choice, but UnitAndScalePopUpMenu::applySelection still calls this to clear any old scale setting.)
   return;
}

void StockCheckTableModel::ColumnDisplaySettings::setForcedDecimalPlaces(
   std::optional<Measurement::NumDecimalPlaces> const forcedDecimalPlaces
) const {
   SmartAmounts::setForcedDecimalPlaces(modelNameForSettings, this->m_columnName, forcedDecimalPlaces);
   return;
}

void StockCheckTableModel::displaySettingsChanged(Column const column) {
   int const firstColumn = static_cast<int>(column);
   // The Notes column follows the settings for the In Stock column
   int const lastColumn = (column == Column::InStock) ? static_cast<int>(Column::Notes) : firstColumn;
   emit this->headerDataChanged(Qt::Horizontal, firstColumn, lastColumn);
   if (!this->m_rows.isEmpty()) {
      emit this->dataChanged(this->index(0, firstColumn), this->index(this->m_rows.size() - 1, lastColumn));
   }
   return;
}

QString StockCheckTableModel::displayAmount(Measurement::Amount const & amount, Column const column) {
   ColumnDisplaySettings const settings{column};
   // Note that UnitSystem::getInstance copes with a forced SystemOfMeasurement for a PhysicalQuantity (eg Count) that
   // has only one UnitSystem, so we don't need to worry about that here.
   return Measurement::displayAmount(amount,
                                     std::nullopt,
                                     settings.getForcedSystemOfMeasurement(),
                                     std::nullopt,
                                     settings.getForcedDecimalPlaces());
}

QString StockCheckTableModel::notes(Row const & row) const {
   QStringList notes;
   StockSummary const & stock = row.requirement.m_stock;
   if (stock.expired.quantity > 0.0) {
      notes.append(tr("%1 past best before date").arg(displayAmount(stock.expired, Column::InStock)));
   }
   if (stock.onOrder.quantity > 0.0) {
      notes.append(tr("%1 on order").arg(displayAmount(stock.onOrder, Column::InStock)));
   }
   for (Measurement::Amount const & otherStock : row.requirement.m_stockInOtherMeasures) {
      notes.append(tr("Also %1 in stock, measured differently").arg(displayAmount(otherStock, Column::InStock)));
   }
   QStringList const otherIngredientsWithStockNames = row.requirement.otherIngredientsWithStockNames();
   if (!otherIngredientsWithStockNames.isEmpty()) {
      notes.append(tr("Includes stock of %1").arg(otherIngredientsWithStockNames.join(QStringLiteral(", "))));
   }
   return notes.join(QStringLiteral("; "));
}

QVariant StockCheckTableModel::data(QModelIndex const & index, int role) const {
   if (!index.isValid() || index.row() < 0 || index.row() >= this->m_rows.size()) {
      return QVariant{};
   }

   Row const & row = this->m_rows.at(index.row());
   IngredientRequirement const & requirement = row.requirement;
   Column const column = static_cast<Column>(index.column());
   std::optional<Measurement::Amount> const minimumToBuy = requirement.minimumToBuy();

   switch (role) {
      case Qt::DisplayRole:
         switch (column) {
            case Column::Type      : return typeName(row.ingredientType);
            case Column::Ingredient: return requirement.m_ingredient->name();
            case Column::Needed    : return displayAmount(requirement.m_needed, Column::Needed);
            case Column::InStock   :
               if (requirement.isAssumedAlwaysOnHand()) {
                  return tr("Always on hand");
               }
               if (requirement.m_stock.total.quantity <= 0.0) {
                  return tr("None");
               }
               return displayAmount(requirement.m_stock.total, Column::InStock);
            case Column::ToBuy     :
               if (!minimumToBuy) {
                  return tr("Can't compare");
               }
               if (minimumToBuy->quantity <= 0.0) {
                  return QStringLiteral("—");
               }
               return displayAmount(*minimumToBuy, Column::ToBuy);
            case Column::Notes     : return this->notes(row);
         }
         break;

      case Qt::ToolTipRole:
         if (column == Column::InStock && requirement.isAssumedAlwaysOnHand()) {
            return tr("This ingredient is set to \"Assume always on hand\", so we don't track stock of it and assume you "
                      "always have enough.  You can change this in the ingredient editor.");
         }
         if (column == Column::ToBuy && !minimumToBuy) {
            return tr("Some of the stock of this ingredient is measured differently from the way it is measured in the "
                      "recipe (eg by volume rather than by weight), so we can't tell how much more you need.");
         }
         if (column == Column::Notes) {
            QString const notes = this->notes(row);
            if (!notes.isEmpty()) {
               return notes;
            }
         }
         break;

      case Qt::BackgroundRole:
         return backgroundColor(row.ingredientType);

      case Qt::FontRole:
         if (column == Column::ToBuy && (row.needsBuying() || !minimumToBuy)) {
            QFont font;
            font.setBold(true);
            return font;
         }
         break;

      case Qt::TextAlignmentRole:
         switch (column) {
            case Column::Needed :
            case Column::InStock:
            case Column::ToBuy  :
               return QVariant{Qt::AlignRight | Qt::AlignVCenter};
            default:
               break;
         }
         break;

      default:
         break;
   }

   return QVariant{};
}

QVariant StockCheckTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
   if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
      return QVariant{};
   }
   switch (static_cast<Column>(section)) {
      case Column::Type      : return tr("Type");
      case Column::Ingredient: return tr("Ingredient");
      case Column::Needed    : return tr("Needed");
      case Column::InStock   : return tr("In Stock");
      case Column::ToBuy     : return tr("To Buy");
      case Column::Notes     : return tr("Notes");
   }
   return QVariant{};
}

Qt::ItemFlags StockCheckTableModel::flags(QModelIndex const & index) const {
   if (!index.isValid()) {
      return Qt::NoItemFlags;
   }
   // Read-only
   return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}