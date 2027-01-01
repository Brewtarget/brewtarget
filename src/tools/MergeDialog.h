/*======================================================================================================================
 * tools/MergeDialog.h is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#ifndef TOOLS_MERGEDIALOG_H
#define TOOLS_MERGEDIALOG_H
#pragma once

#include <optional>

#include <QDialog>
#include <QLabel>
#include <QList>
#include <QModelIndex>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QString>
#include <QStringList>
#include <QTableView>

#include "utils/NamedEntityMerge.h"

class MergeTableModel;
class QCheckBox;
class QKeyEvent;

/**
 * \brief Shown when the user wants to merge two or more items (eg several \c Hop records) that are not all the same.  For
 *        each field that differs, the user can choose which value to use and, if it's a text field, can edit the result.
 *
 *        This class does not know what type of thing is being merged.  See \c CommonContextMenus::mergeItems for the code
 *        that calls us and then does the merge.
 *
 *        This dialog is created afresh each time it is needed, and is only ever shown modally, so we don't need to worry
 *        about retranslating it if the user changes language.
 */
class MergeDialog : public QDialog {
   Q_OBJECT

public:
   //! \brief What we need to know about the items being merged
   struct Info {
      QString title;

      //! What to put at the top of the column for each item.  Can be more than one line.  The first should be the name.
      QStringList itemHeadings;

      //! See \c NamedEntityMerge::fieldsThatDiffer
      QList<NamedEntityMerge::Field> fields;

      //! See \c NamedEntityMerge::numFieldsCompared
      qsizetype numFieldsCompared;

      //! See \c NamedEntityMerge::numRecipesUsingAny
      qsizetype numRecipes;

      //! This will be \c false if one of the items is locked, as that means its values can't be changed.  (It will be the
      //! first item.  See \c NamedEntityMerge::chooseWhichToKeep.)
      bool canChoose = true;
   };

   explicit MergeDialog(Info const & info, QWidget * parent = nullptr);
   ~MergeDialog() override;

   /**
    * \brief Show the dialog and return what the user chose (ie what to pass to \c NamedEntityMerge::merge), or
    *        \c std::nullopt if they cancelled
    */
   static std::optional<QList<NamedEntityMerge::Choice>> ask(Info const & info, QWidget * parent);

   //! \brief What the user chose.  Only meaningful if the user clicked Merge.
   QList<NamedEntityMerge::Choice> choices() const;

protected:
   //! Override \c QDialog::keyPressEvent so that pressing Enter in the table does not close the dialog
   void keyPressEvent(QKeyEvent * event) override;

private:
   //! Show the full text of the current cell below the table
   void showCurrentCell();
   //! User has edited the text below the table
   void textEdited();
   void cellClicked(QModelIndex const & index);

   MergeTableModel * m_model;
   QTableView      * m_tableView;
   QLabel          * m_label_currentCell;
   QPlainTextEdit  * m_textEdit_currentCell;
   QPushButton     * m_button_combine;
   QCheckBox       * m_checkBox_confirm;
   //! Set while we are updating \c m_textEdit_currentCell, so that we don't treat that as an edit by the user
   bool m_updatingText = false;
};

#endif