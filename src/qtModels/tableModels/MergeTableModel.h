/*======================================================================================================================
 * qtModels/tableModels/MergeTableModel.h is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#ifndef QTMODELS_TABLEMODELS_MERGETABLEMODEL_H
#define QTMODELS_TABLEMODELS_MERGETABLEMODEL_H
#pragma once

#include <optional>

#include <QAbstractTableModel>
#include <QList>
#include <QString>
#include <QStringList>

#include "utils/NamedEntityMerge.h"

/**
 * \brief Model for the table in \c MergeDialog.  There is one row per field that differs, one column per item being
 *        merged, and then a final column showing the result.
 *
 *        This is the other way round from our other table models, where each item is a row.  Also, all we know about
 *        the items is the text to show for each field.  So we don't share any code with \c TableModelBase.
 *
 *        In each row, exactly one of the items is chosen, unless the user has typed in some other text for the result,
 *        in which case none is.  We use \c Qt::CheckStateRole for this.  (See \c MergeDialog for how we show it as
 *        radio buttons.)
 */
class MergeTableModel : public QAbstractTableModel {
   Q_OBJECT

public:
   //! \brief Extra roles for \c data
   enum Role {
      //! \c bool: whether the cell is a result where the user has typed in some text or combined the text of the items
      IsEditedRole  = Qt::UserRole,
      //! \c bool: whether the text has to be all on one line
      IsOneLineRole,
   };

   /**
    * \param itemHeadings  What to put at the top of the column for each item
    * \param resultHeading What to put at the top of the Result column
    * \param fields        See \c NamedEntityMerge::fieldsThatDiffer
    * \param canChoose     If \c false then the values from the first item are always used
    */
   MergeTableModel(QStringList const & itemHeadings,
                   QString const & resultHeading,
                   QList<NamedEntityMerge::Field> const & fields,
                   bool const canChoose,
                   QObject * parent = nullptr);
   ~MergeTableModel() override;

   //! \brief The column that shows the result.  Columns before this are the items.
   int resultColumn() const;

   //! \brief Use the value of the item in \c column for the field in \c row (and any fields it's linked to)
   void choose(int const row, int const column);

   //! \brief Use the values of the item in \c column for all fields
   void chooseAll(int const column);

   //! \brief Whether \c setResultText is allowed for this row
   bool canSetResultText(int const row) const;

   /**
    * \brief Use some other text for a field.  (If it's the same as the value for one of the items, we'll choose that item.)
    */
   void setResultText(int const row, QString const & text);

   /**
    * \brief Whether there is anything to be gained by calling \c combineTexts for this row
    */
   bool canCombineTexts(int const row) const;

   //! \brief Set the result to be the text from all the items (except blanks and repetitions) one after the other
   void combineTexts(int const row);

   //! \brief The exact text for a cell.  (We trim it for display.)
   QString fullText(QModelIndex const & index) const;

   //! \brief What to pass to \c NamedEntityMerge::merge
   QList<NamedEntityMerge::Choice> choices() const;

   //! \name Reimplemented from QAbstractTableModel
   //! @{
   int rowCount   (QModelIndex const & parent = QModelIndex()) const override;
   int columnCount(QModelIndex const & parent = QModelIndex()) const override;
   QVariant data      (QModelIndex const & index, int role = Qt::DisplayRole) const override;
   bool setData(QModelIndex const & index, QVariant const & value, int role = Qt::EditRole) override;
   QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
   Qt::ItemFlags flags(QModelIndex const & index) const override;
   //! @}

private:
   struct Row {
      NamedEntityMerge::Field field;
      int                     chosen;
      //! If this is set, it overrides \c chosen
      std::optional<QString>  text = std::nullopt;
   };

   void rowChanged(int const row);
   bool isName(int const row) const;
   //! \brief All the different non-blank values in a row
   QStringList distinctTexts(int const row) const;

   QStringList const m_itemHeadings;
   QString     const m_resultHeading;
   bool        const m_canChoose;
   QList<Row>        m_rows;
};

#endif