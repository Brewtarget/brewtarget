/*======================================================================================================================
 * qtModels/tableModels/MergeTableModel.cpp is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#include "qtModels/tableModels/MergeTableModel.h"

#include <algorithm>

#include <QFont>

#include "model/NamedEntity.h"

namespace {
   /**
    * \brief Notes etc can be very long, so we only show the start of them in the table.  (The full text is shown below
    *        the table when a cell is selected.)
    */
   QString abbreviate(QString const & text) {
      // It's OK for this to be a bit arbitrary.  We do want to be able to show the steps of most mashes in full.
      qsizetype constexpr maxLines  =   8;
      qsizetype constexpr maxLength = 200;
      QStringList const lines = text.trimmed().split("\n");
      QString result = lines.mid(0, maxLines).join("\n");
      bool const tooLong = result.size() > maxLength && lines.size() == 1;
      if (tooLong) {
         result.truncate(maxLength);
      }
      if (tooLong || lines.size() > maxLines) {
         result = result.trimmed() + "…";
      }
      return result;
   }
}

MergeTableModel::MergeTableModel(QStringList const & itemHeadings,
                                 QString const & resultHeading,
                                 QList<NamedEntityMerge::Field> const & fields,
                                 bool const canChoose,
                                 QObject * parent) :
   QAbstractTableModel{parent},
   m_itemHeadings{itemHeadings},
   m_resultHeading{resultHeading},
   m_canChoose{canChoose},
   m_rows{} {
   for (NamedEntityMerge::Field const & field : fields) {
      // It's a coding error if we don't have the same items for each field
      Q_ASSERT(field.values.size() == itemHeadings.size());
      this->m_rows.append(Row{.field = field, .chosen = canChoose ? static_cast<int>(field.suggested) : 0});
   }
   return;
}

MergeTableModel::~MergeTableModel() = default;

int MergeTableModel::resultColumn() const {
   return static_cast<int>(this->m_itemHeadings.size());
}

void MergeTableModel::rowChanged(int const row) {
   emit this->dataChanged(this->index(row, 0), this->index(row, this->resultColumn()));
   return;
}

void MergeTableModel::choose(int const row, int const column) {
   if (!this->m_canChoose || row < 0 || row >= this->m_rows.size() || column < 0 || column >= this->resultColumn()) {
      return;
   }
   int const linkedGroup = this->m_rows.at(row).field.linkedGroup;
   for (int ii = 0; ii < this->m_rows.size(); ++ii) {
      Row & currentRow = this->m_rows[ii];
      if (ii == row || (linkedGroup != 0 && linkedGroup == currentRow.field.linkedGroup)) {
         currentRow.chosen = column;
         currentRow.text   = std::nullopt;
         this->rowChanged(ii);
      }
   }
   return;
}

void MergeTableModel::chooseAll(int const column) {
   for (int row = 0; row < this->m_rows.size(); ++row) {
      this->choose(row, column);
   }
   return;
}

bool MergeTableModel::canSetResultText(int const row) const {
   return this->m_canChoose && row >= 0 && row < this->m_rows.size() && this->m_rows.at(row).field.isText;
}

void MergeTableModel::setResultText(int const row, QString const & text) {
   if (!this->canSetResultText(row)) {
      return;
   }
   if (auto const match = this->m_rows.at(row).field.values.indexOf(text); match >= 0) {
      // If two items have the same text, we don't want to jump from one to the other
      if (this->fullText(this->index(row, this->resultColumn())) != text) {
         this->choose(row, static_cast<int>(match));
      }
      return;
   }
   this->m_rows[row].text = text;
   this->rowChanged(row);
   return;
}

QStringList MergeTableModel::distinctTexts(int const row) const {
   QStringList texts;
   for (QString const & value : this->m_rows.at(row).field.values) {
      if (QString const text = value.trimmed(); !text.isEmpty() && !texts.contains(text)) {
         texts.append(text);
      }
   }
   return texts;
}

bool MergeTableModel::canCombineTexts(int const row) const {
   // There's no point doing this for the name, as the result would never be sensible
   return this->canSetResultText(row) &&
          *this->m_rows.at(row).field.propertyName != PropertyNames::NamedEntity::name &&
          this->distinctTexts(row).size() > 1;
}

void MergeTableModel::combineTexts(int const row) {
   if (this->canCombineTexts(row)) {
      QStringList const texts = this->distinctTexts(row);
      //
      // If everything is short, eg names of substitutes for a hop, put them on one line, as the field is probably shown
      // in a one-line text box in the editor.
      //
      bool const allShort = std::ranges::all_of(texts, [](QString const & text) {
         return text.size() <= 60 && !text.contains("\n");
      });
      this->setResultText(row, texts.join(allShort ? ", " : "\n\n"));
   }
   return;
}

QString MergeTableModel::fullText(QModelIndex const & index) const {
   if (!index.isValid()) {
      return QString{};
   }
   Row const & row = this->m_rows.at(index.row());
   if (index.column() < this->resultColumn()) {
      return row.field.values.at(index.column());
   }
   return row.text ? *row.text : row.field.values.at(row.chosen);
}

QList<NamedEntityMerge::Choice> MergeTableModel::choices() const {
   QList<NamedEntityMerge::Choice> results;
   for (Row row : this->m_rows) {
      if (row.text && *row.field.propertyName == PropertyNames::NamedEntity::name) {
         // A name has to be on one line, and can't be blank
         row.text = row.text->simplified();
         if (row.text->isEmpty()) {
            row.text = std::nullopt;
         }
      }
      // The first item is the one we're keeping, so there's nothing to do if we want its value
      if (row.text || row.chosen != 0) {
         results.append(
            NamedEntityMerge::Choice{.propertyName = row.field.propertyName, .item = row.chosen, .text = row.text}
         );
      }
   }
   return results;
}

int MergeTableModel::rowCount(QModelIndex const & parent) const {
   return parent.isValid() ? 0 : static_cast<int>(this->m_rows.size());
}

int MergeTableModel::columnCount(QModelIndex const & parent) const {
   return parent.isValid() ? 0 : this->resultColumn() + 1;
}

QVariant MergeTableModel::data(QModelIndex const & index, int role) const {
   if (!index.isValid()) {
      return QVariant{};
   }
   bool const isResult = index.column() == this->resultColumn();
   Row const & row = this->m_rows.at(index.row());
   switch (role) {
      case Qt::DisplayRole:
         return abbreviate(this->fullText(index));

      case Qt::CheckStateRole:
         if (!isResult) {
            return (!row.text && row.chosen == index.column()) ? Qt::Checked : Qt::Unchecked;
         }
         break;

      case Qt::FontRole:
         if (isResult) {
            QFont font;
            font.setBold(true);
            return font;
         }
         break;

      case Qt::TextAlignmentRole:
         return QVariant{Qt::AlignLeft | Qt::AlignTop};

      default:
         break;
   }
   return QVariant{};
}

bool MergeTableModel::setData(QModelIndex const & index, [[maybe_unused]] QVariant const & value, int role) {
   //
   // Whatever the new check state is supposed to be, we choose the item.  This is because, as with any radio buttons,
   // the way to un-choose one is to choose another.
   //
   if (role != Qt::CheckStateRole || !index.isValid() || index.column() >= this->resultColumn() || !this->m_canChoose) {
      return false;
   }
   this->choose(index.row(), index.column());
   return true;
}

QVariant MergeTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
   if (orientation == Qt::Vertical) {
      if (role == Qt::DisplayRole && section >= 0 && section < this->m_rows.size()) {
         return this->m_rows.at(section).field.label;
      }
      return QVariant{};
   }
   if (role == Qt::DisplayRole) {
      return section < this->resultColumn() ? this->m_itemHeadings.value(section) : this->m_resultHeading;
   }
   return QVariant{};
}

Qt::ItemFlags MergeTableModel::flags(QModelIndex const & index) const {
   if (!index.isValid()) {
      return Qt::NoItemFlags;
   }
   Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
   if (this->m_canChoose && index.column() < this->resultColumn()) {
      // This is what makes the space bar work
      flags |= Qt::ItemIsUserCheckable;
   }
   return flags;
}
