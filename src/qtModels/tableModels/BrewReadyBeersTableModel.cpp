/*======================================================================================================================
 * qtModels/tableModels/BrewReadyBeersTableModel.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "qtModels/tableModels/BrewReadyBeersTableModel.h"

#include <algorithm>

#include <QApplication>
#include <QColor>
#include <QStringList>
#include <QStyle>

#include "measurement/Measurement.h"
#include "model/Recipe.h"
#include "model/Style.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_BrewReadyBeersTableModel.cpp"
#endif

namespace {
   //! \brief Names of the ingredients in a list of requirements, in the order given
   QStringList names(QList<IngredientRequirement> const & requirements) {
      QStringList result;
      for (IngredientRequirement const & requirement : requirements) {
         result.append(requirement.m_ingredient->name());
      }
      return result;
   }

   /**
    * \brief As for \c StockCheckTableModel, we use translucent colours so that they tint whatever the base colour of the
    *        table is, which means they work for both light and dark themes.  We don't rely on colour alone, as there is
    *        also the "Brew-Ready?" column.
    */
   QColor backgroundColor(RecipeStockStatus::Status const status) {
      constexpr int alpha = 48;
      switch (status) {
         case RecipeStockStatus::Status::CanBrew                : return QColor{ 70, 170,  60, alpha};
         case RecipeStockStatus::Status::CanBrewOnceOrdersArrive: return QColor{ 60, 130, 210, alpha};
         case RecipeStockStatus::Status::CantTell               : return QColor{230, 160,  40, alpha};
         case RecipeStockStatus::Status::CannotBrew             : return QColor{};
      }
      // Should be unreachable
      return QColor{};
   }
}

BrewReadyBeersTableModel::BrewReadyBeersTableModel(QObject * parent) : QAbstractTableModel{parent} {
   return;
}

BrewReadyBeersTableModel::~BrewReadyBeersTableModel() = default;

void BrewReadyBeersTableModel::setStockMatching(StockMatching const stockMatching) {
   this->m_stockMatching = stockMatching;
   return;
}

StockMatching BrewReadyBeersTableModel::stockMatching() const {
   return this->m_stockMatching;
}

void BrewReadyBeersTableModel::refresh() {
   this->beginResetModel();
   this->m_rows = RecipeStockStatus::checkAllRecipes(this->m_stockMatching);
   // checkAllRecipes gives us the default order, which might not be what the user has asked for
   this->sortRows();
   this->endResetModel();
   return;
}

void BrewReadyBeersTableModel::sortRows() {
   //
   // Rows that are equal on the sort column stay in the default order (whichever way we're sorting), which is why we
   // only reverse the comparison on the sort column rather than reversing the whole list for descending order.
   //
   auto const nameOrEmpty = [](std::shared_ptr<NamedEntity const> const & namedEntity) {
      return namedEntity ? namedEntity->name() : QString{};
   };
   auto const styleName = [&nameOrEmpty](RecipeStockStatus const & status) {
      return status.m_recipe ? nameOrEmpty(status.m_recipe->style()) : QString{};
   };
   auto const byColumn = [&](RecipeStockStatus const & lhs, RecipeStockStatus const & rhs) -> std::weak_ordering {
      switch (this->m_sortColumn) {
         case Column::Recipe:
            return QString::localeAwareCompare(nameOrEmpty(lhs.m_recipe), nameOrEmpty(rhs.m_recipe)) <=> 0;
         case Column::Style:
            return QString::localeAwareCompare(styleName(lhs), styleName(rhs)) <=> 0;
         case Column::BrewReady:
            return lhs.m_status <=> rhs.m_status;
         case Column::NumMissing:
            return lhs.m_missing.size() <=> rhs.m_missing.size();
         case Column::MissingIngredients:
            return QString::localeAwareCompare(names(lhs.m_missing).join(", "), names(rhs.m_missing).join(", ")) <=> 0;
         case Column::Notes:
            return QString::localeAwareCompare(this->notes(lhs), this->notes(rhs)) <=> 0;
      }
      // Should be unreachable
      return std::weak_ordering::equivalent;
   };
   std::stable_sort(
      this->m_rows.begin(),
      this->m_rows.end(),
      [&](RecipeStockStatus const & lhs, RecipeStockStatus const & rhs) {
         std::weak_ordering const ordering = (this->m_sortOrder == Qt::AscendingOrder) ? byColumn(lhs, rhs) :
                                                                                         byColumn(rhs, lhs);
         if (ordering != 0) {
            return ordering < 0;
         }
         return lhs < rhs;
      }
   );
   return;
}

void BrewReadyBeersTableModel::sort(int column, Qt::SortOrder order) {
   if (column < 0 || column >= numColumns) {
      return;
   }
   this->m_sortColumn = static_cast<Column>(column);
   this->m_sortOrder  = order;

   //
   // Keep any selection (or other persistent indexes) on the same recipes.  We match on the recipe, as each recipe
   // appears only once.
   //
   emit this->layoutAboutToBeChanged({}, QAbstractItemModel::VerticalSortHint);
   QModelIndexList const oldIndexes = this->persistentIndexList();
   QList<Recipe const *> oldRecipes;
   for (QModelIndex const & oldIndex : oldIndexes) {
      RecipeStockStatus const * status = this->statusForRow(oldIndex.row());
      oldRecipes.append(status ? status->m_recipe.get() : nullptr);
   }

   this->sortRows();

   QModelIndexList newIndexes;
   for (qsizetype ii = 0; ii < oldIndexes.size(); ++ii) {
      auto const newRow = std::find_if(this->m_rows.cbegin(),
                                       this->m_rows.cend(),
                                       [&](RecipeStockStatus const & row) {
                                          return oldRecipes.at(ii) && row.m_recipe.get() == oldRecipes.at(ii);
                                       });
      newIndexes.append(newRow == this->m_rows.cend() ?
                           QModelIndex{} :
                           this->index(static_cast<int>(newRow - this->m_rows.cbegin()), oldIndexes.at(ii).column()));
   }
   this->changePersistentIndexList(oldIndexes, newIndexes);
   emit this->layoutChanged({}, QAbstractItemModel::VerticalSortHint);
   return;
}

RecipeStockStatus const * BrewReadyBeersTableModel::statusForRow(int const row) const {
   if (row < 0 || row >= this->m_rows.size()) {
      return nullptr;
   }
   return &this->m_rows.at(row);
}

int BrewReadyBeersTableModel::numWithStatus(RecipeStockStatus::Status const status) const {
   return std::count_if(this->m_rows.cbegin(),
                        this->m_rows.cend(),
                        [status](RecipeStockStatus const & row) { return row.m_status == status; });
}

QString BrewReadyBeersTableModel::statusText(RecipeStockStatus::Status const status) {
   switch (status) {
      //: Answer to "Brew-Ready?" when there is enough of everything in stock
      case RecipeStockStatus::Status::CanBrew                : return tr("Yes");
      //: Answer to "Brew-Ready?" when there will be enough of everything in stock once orders arrive
      case RecipeStockStatus::Status::CanBrewOnceOrdersArrive: return tr("When orders arrive");
      //: Answer to "Brew-Ready?" when we can't tell if there's enough because stock is measured differently
      case RecipeStockStatus::Status::CantTell               : return tr("?");
      //: Answer to "Brew-Ready?" when some ingredients are missing
      case RecipeStockStatus::Status::CannotBrew             : return tr("No");
   }
   // Should be unreachable
   return QString{};
}

QIcon BrewReadyBeersTableModel::statusIcon(RecipeStockStatus::Status const status) {
   // QIcon is implicitly shared, so it's cheap to return copies of these
   static QIcon const green{QStringLiteral(":/images/iconTrafficLightGreen.svg")};
   static QIcon const amber{QStringLiteral(":/images/iconTrafficLightAmber.svg")};
   static QIcon const red  {QStringLiteral(":/images/iconTrafficLightRed.svg"  )};
   static QIcon const off  {QStringLiteral(":/images/iconTrafficLightOff.svg"  )};
   switch (status) {
      case RecipeStockStatus::Status::CanBrew                : return green;
      case RecipeStockStatus::Status::CanBrewOnceOrdersArrive: return amber;
      case RecipeStockStatus::Status::CantTell               : return off;
      case RecipeStockStatus::Status::CannotBrew             : return red;
   }
   // Should be unreachable
   return QIcon{};
}

QString BrewReadyBeersTableModel::statusDescription(RecipeStockStatus::Status const status) {
   switch (status) {
      case RecipeStockStatus::Status::CanBrew                : return tr("Brew-ready");
      case RecipeStockStatus::Status::CanBrewOnceOrdersArrive: return tr("Brew-ready once orders arrive");
      case RecipeStockStatus::Status::CantTell               : return tr("Can't tell");
      case RecipeStockStatus::Status::CannotBrew             : return tr("Missing ingredients");
   }
   // Should be unreachable
   return QString{};
}

int BrewReadyBeersTableModel::rowCount(QModelIndex const & parent) const {
   if (parent.isValid()) {
      return 0;
   }
   return this->m_rows.size();
}

int BrewReadyBeersTableModel::columnCount(QModelIndex const & parent) const {
   if (parent.isValid()) {
      return 0;
   }
   return numColumns;
}

QString BrewReadyBeersTableModel::notes(RecipeStockStatus const & status) const {
   QStringList notes;
   if (!status.m_usingExpiredStock.isEmpty()) {
      notes.append(tr("Uses stock past best before date: %1").arg(names(status.m_usingExpiredStock).join(", ")));
   }
   if (!status.m_awaitingOrders.isEmpty()) {
      notes.append(tr("Waiting for orders: %1").arg(names(status.m_awaitingOrders).join(", ")));
   }
   if (!status.m_cantCompare.isEmpty()) {
      notes.append(tr("Stock measured differently from recipe: %1").arg(names(status.m_cantCompare).join(", ")));
   }
   return notes.join(QStringLiteral("; "));
}

QVariant BrewReadyBeersTableModel::data(QModelIndex const & index, int role) const {
   RecipeStockStatus const * status = this->statusForRow(index.row());
   if (!index.isValid() || !status) {
      return QVariant{};
   }
   Column const column = static_cast<Column>(index.column());

   switch (role) {
      case Qt::DisplayRole:
         switch (column) {
            case Column::Recipe:
               return status->m_recipe ? status->m_recipe->name() : QString{};
            case Column::Style:
               if (status->m_recipe) {
                  std::shared_ptr<Style> const style = status->m_recipe->style();
                  if (style) {
                     return style->name();
                  }
               }
               return QString{};
            case Column::BrewReady:
               // We show an icon instead of text -- see Qt::DecorationRole below
               return QVariant{};
            case Column::NumMissing:
               if (status->m_missing.isEmpty()) {
                  return QString{};
               }
               return status->m_missing.size();
            case Column::MissingIngredients:
               return names(status->m_missing).join(QStringLiteral(", "));
            case Column::Notes:
               return this->notes(*status);
         }
         break;

      case Qt::ToolTipRole:
         if (column == Column::MissingIngredients && !status->m_missing.isEmpty()) {
            //
            // Show how much of each missing ingredient needs to be bought.  (The Stock Check tab on the recipe has full
            // details.)
            //
            QStringList lines;
            for (IngredientRequirement const & requirement : status->m_missing) {
               std::optional<Measurement::Amount> const minimumToBuy = requirement.minimumToBuy();
               lines.append(tr("%1: buy %2").arg(requirement.m_ingredient->name(),
                                                 minimumToBuy ? Measurement::displayAmount(*minimumToBuy) : QString{}));
            }
            return lines.join(QStringLiteral("\n"));
         }
         if (column == Column::Notes) {
            QString notes = this->notes(*status);
            if (!status->m_usingExpiredStock.isEmpty()) {
               notes += QStringLiteral("\n") +
                        tr("Some of the stock needed is past its best before date.  If you don't want to use it, you "
                           "can mark it as disposed of in the inventory.");
            }
            if (!notes.isEmpty()) {
               return notes;
            }
         }
         if (column == Column::BrewReady) {
            QString toolTip;
            switch (status->m_status) {
               case RecipeStockStatus::Status::CanBrew:
                  toolTip = tr("There is enough of every ingredient in stock.");
                  break;
               case RecipeStockStatus::Status::CanBrewOnceOrdersArrive:
                  toolTip = tr("There will be enough of every ingredient in stock once the orders you have placed "
                               "arrive.");
                  break;
               case RecipeStockStatus::Status::CantTell:
                  toolTip = tr("Can't tell, because stock of some ingredients is measured differently from the recipe "
                               "(eg by volume rather than by weight).  See Notes.");
                  break;
               case RecipeStockStatus::Status::CannotBrew:
                  toolTip = tr("Some ingredients need to be bought.");
                  break;
            }
            return statusDescription(status->m_status) + QStringLiteral(": ") + toolTip;
         }
         break;

      case Qt::AccessibleTextRole:
         if (column == Column::BrewReady) {
            return statusText(status->m_status);
         }
         break;

      case Qt::DecorationRole:
         if (column == Column::BrewReady) {
            return statusIcon(status->m_status);
         }
         // Warn about stock past its best before date with an icon as well as a note
         if (column == Column::Notes && !status->m_usingExpiredStock.isEmpty()) {
            return QApplication::style()->standardIcon(QStyle::SP_MessageBoxWarning);
         }
         break;

      case Qt::BackgroundRole:
         {
            QColor const color = backgroundColor(status->m_status);
            if (color.isValid()) {
               return color;
            }
         }
         break;

      case Qt::TextAlignmentRole:
         if (column == Column::NumMissing) {
            return QVariant{Qt::AlignRight | Qt::AlignVCenter};
         }
         break;

      default:
         break;
   }

   return QVariant{};
}

QVariant BrewReadyBeersTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
   if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
      return QVariant{};
   }
   switch (static_cast<Column>(section)) {
      case Column::Recipe            : return tr("Recipe");
      case Column::Style             : return tr("Style");
      case Column::BrewReady         : return tr("Brew-Ready?");
      //: Column heading for the number of ingredients missing.  "#" is short for "Number"
      case Column::NumMissing        : return tr("# Missing");
      case Column::MissingIngredients: return tr("Missing Ingredients");
      case Column::Notes             : return tr("Notes");
   }
   return QVariant{};
}

Qt::ItemFlags BrewReadyBeersTableModel::flags(QModelIndex const & index) const {
   if (!index.isValid()) {
      return Qt::NoItemFlags;
   }
   // Read-only
   return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}
