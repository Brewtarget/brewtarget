/*======================================================================================================================
 * tools/MergeDialog.cpp is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#include "tools/MergeDialog.h"

#include <algorithm>
#include <functional>

#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QPainter>
#include <QPen>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include "qtModels/tableModels/MergeTableModel.h"

namespace {
   //! \brief Background for the values that are chosen: pale green, or dark green if the user has a dark theme
   QColor chosenBackground(QPalette const & palette) {
      return palette.color(QPalette::Base).lightness() >= 128 ? QColor{208, 240, 208} : QColor{32, 80, 32};
   }

   /**
    * \brief Shows check boxes as radio buttons, as that's how they behave here, and makes the chosen cells green
    *
    *        Qt has no built-in way to put a radio button in a table cell.  So, we get \c QStyle to tell us where the check
    *        box and text would go, and then draw the cell ourselves.
    *
    *        We show the current cell by drawing a frame around it.  If we did it in the usual way, by changing the
    *        background color, then the user wouldn't see a cell turn green when they click on it.
    */
   class RadioButtonDelegate : public QStyledItemDelegate {
   public:
      using QStyledItemDelegate::QStyledItemDelegate;

      void paint(QPainter * painter, QStyleOptionViewItem const & option, QModelIndex const & index) const override {
         QStyleOptionViewItem optionWithoutSelection{option};
         // QTableView has already drawn the usual background for the current cell, so we need to cover it up
         painter->fillRect(option.rect, option.palette.color(QPalette::Base));
         optionWithoutSelection.state &= ~(QStyle::State_Selected | QStyle::State_HasFocus | QStyle::State_MouseOver);
         this->paintContents(painter, optionWithoutSelection, index);

         if (option.state.testFlag(QStyle::State_Selected)) {
            int constexpr frameWidth = 2;
            painter->save();
            QPen pen{option.palette.color(QPalette::Highlight), frameWidth};
            pen.setJoinStyle(Qt::MiterJoin);
            painter->setPen(pen);
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(option.rect.adjusted(frameWidth / 2, frameWidth / 2, -frameWidth / 2, -frameWidth / 2));
            painter->restore();
         }
         return;
      }

   private:
      void paintContents(QPainter * painter, QStyleOptionViewItem const & option, QModelIndex const & index) const {
         QStyleOptionViewItem itemOption{option};
         this->initStyleOption(&itemOption, index);
         QStyle const * const style = itemOption.widget ? itemOption.widget->style() : QApplication::style();
         if (!itemOption.features.testFlag(QStyleOptionViewItem::HasCheckIndicator)) {
            this->QStyledItemDelegate::paint(painter, option, index);
            return;
         }

         auto const rectFor = [&](QStyle::SubElement const subElement) {
            return style->subElementRect(subElement, &itemOption, itemOption.widget);
         };
         QRect const checkRect = rectFor(QStyle::SE_ItemViewItemCheckIndicator);
         QRect const textRect  = rectFor(QStyle::SE_ItemViewItemText          );

         if (itemOption.checkState == Qt::Checked) {
            painter->fillRect(itemOption.rect, chosenBackground(itemOption.palette));
         }

         // Radio button, lined up with the first line of the text rather than the middle of the cell
         QStyleOptionButton buttonOption;
         int const width  = style->pixelMetric(QStyle::PM_ExclusiveIndicatorWidth , nullptr, itemOption.widget);
         int const height = style->pixelMetric(QStyle::PM_ExclusiveIndicatorHeight, nullptr, itemOption.widget);
         int const lineHeight = itemOption.fontMetrics.height();
         buttonOption.rect = QRect{checkRect.left(),
                                   textRect.top() + std::max(0, (lineHeight - height) / 2),
                                   width,
                                   height};
         buttonOption.palette = itemOption.palette;
         buttonOption.state   = itemOption.state & (QStyle::State_Enabled | QStyle::State_Active);
         buttonOption.state  |= (itemOption.checkState == Qt::Checked) ? QStyle::State_On : QStyle::State_Off;
         if (!index.flags().testFlag(Qt::ItemIsUserCheckable)) {
            buttonOption.state &= ~QStyle::State_Enabled;
         }
         style->drawPrimitive(QStyle::PE_IndicatorRadioButton, &buttonOption, painter, itemOption.widget);

         // Text
         int const margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, itemOption.widget) + 1;
         painter->save();
         painter->setFont(itemOption.font);
         painter->setPen(itemOption.palette.color(QPalette::Text));
         painter->drawText(textRect.adjusted(margin, 0, -margin, 0),
                           static_cast<int>(itemOption.displayAlignment) | Qt::TextWordWrap,
                           itemOption.text);
         painter->restore();
         return;
      }
   };

   /**
    * \brief Horizontal header with a button under the text of some of the columns
    *
    *        Qt doesn't directly support this.  So, we make the header taller, and then put ordinary buttons on top of it,
    *        which we have to move whenever the columns do.
    */
   class HeaderWithButtons : public QHeaderView {
   public:
      /**
       * \param numButtons The first this many columns will have a button.  Can be 0.
       * \param buttonText
       * \param onClick    Called with the column number when the user clicks a button
       * \param parent
       */
      HeaderWithButtons(int const numButtons,
                        QString const & buttonText,
                        std::function<void(int)> const onClick,
                        QWidget * parent) :
         QHeaderView{Qt::Horizontal, parent} {
         for (int column = 0; column < numButtons; ++column) {
            auto * button = new QPushButton{buttonText, this->viewport()};
            // We don't want pressing Enter elsewhere in the dialog to click one of these
            button->setAutoDefault(false);
            button->setCursor(Qt::ArrowCursor);
            this->connect(button, &QPushButton::clicked, this, [onClick, column]() { onClick(column); return; });
            this->m_buttons.append(button);
         }
         // The text needs to be at the top to leave room for the button
         this->setDefaultAlignment(Qt::AlignHCenter | (numButtons > 0 ? Qt::AlignTop : Qt::AlignVCenter));
         this->setHighlightSections(false);
         this->connect(this, &QHeaderView::sectionResized, this, &HeaderWithButtons::positionButtons);
         return;
      }

      void positionButtons() {
         for (int column = 0; column < this->m_buttons.size() && column < this->count(); ++column) {
            QPushButton & button = *this->m_buttons.at(column);
            QSize const size = button.sizeHint().boundedTo(QSize{this->sectionSize(column) - 2 * margin,
                                                                 button.sizeHint().height()});
            button.setGeometry(QRect{QPoint{this->sectionViewportPosition(column) +
                                            (this->sectionSize(column) - size.width()) / 2,
                                            this->viewport()->height() - size.height() - margin},
                                     size});
         }
         return;
      }

   protected:
      QSize sectionSizeFromContents(int const logicalIndex) const override {
         QSize size = this->QHeaderView::sectionSizeFromContents(logicalIndex);
         if (!this->m_buttons.isEmpty()) {
            size.rheight() += this->m_buttons.first()->sizeHint().height() + 2 * margin;
         }
         return size;
      }

      void resizeEvent(QResizeEvent * event) override {
         this->QHeaderView::resizeEvent(event);
         this->positionButtons();
         return;
      }

   private:
      //! Space in pixels around each button
      static int constexpr margin = 4;
      QList<QPushButton *> m_buttons;
   };
}

MergeDialog::MergeDialog(Info const & info, QWidget * parent) :
   QDialog{parent},
   m_model               {new MergeTableModel{info.itemHeadings,
                                              tr("Result") + "\n" +
                                              tr("Will be used in %n recipe(s)", "", static_cast<int>(info.numRecipes)),
                                              info.fields,
                                              info.canChoose,
                                              this}},
   m_tableView           {new QTableView    {this}},
   m_label_currentCell   {new QLabel        {this}},
   m_textEdit_currentCell{new QPlainTextEdit{this}},
   m_button_combine      {new QPushButton   {tr("Combine"), this}},
   m_checkBox_confirm    {new QCheckBox     {tr("I am sure I want to do this"), this}} {

   this->setWindowTitle(info.title);

   QString const howManyDiffer = tr("%1 of %2 fields differ.").arg(info.fields.size()).arg(info.numFieldsCompared);
   QString const whatToDo =
      info.canChoose ?
         tr("In each row, choose which value to use.  You can edit the result for text fields, such as notes, below the "
            "table.") :
         tr("As the first record is locked, its values will be used.");
   auto * label_instructions = new QLabel{QString{"<b>%1</b>  %2"}.arg(howManyDiffer, whatToDo), this};
   label_instructions->setWordWrap(true);

   auto * label_warning = new QLabel{
      tr("The records will be replaced by a single one, with the values in the Result column, and all recipes that use "
         "any of them will use that one instead.  <b>This cannot be undone</b>, and nor can any changes you made before it.  "
         "Please make sure you have a backup of your database first."),
      this
   };
   label_warning->setWordWrap(true);

   auto * header = new HeaderWithButtons{info.canChoose ? this->m_model->resultColumn() : 0,
                                         tr("Choose All"),
                                         [this](int const column) { this->m_model->chooseAll(column); return; },
                                         this->m_tableView};
   this->m_tableView->setHorizontalHeader(header);
   this->m_tableView->setModel(this->m_model);
   this->m_tableView->setItemDelegate(new RadioButtonDelegate{this->m_tableView});
   this->m_tableView->setSelectionMode(QAbstractItemView::SingleSelection);
   this->m_tableView->setWordWrap(true);
   // The default is to scroll a whole row or column at a time, which doesn't work well when some of them are big
   this->m_tableView->setVerticalScrollMode  (QAbstractItemView::ScrollPerPixel);
   this->m_tableView->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
   this->m_tableView->verticalHeader()->setHighlightSections(false);
   this->m_tableView->verticalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);

   //
   // Share out the space between the columns.  If there are a lot of items then we make each column a reasonable width
   // and let the user scroll.
   //
   int const numColumns = this->m_model->columnCount();
   int const charWidth  = this->fontMetrics().averageCharWidth();
   this->m_tableView->horizontalHeader()->setMinimumSectionSize(charWidth * 24);
   this->m_tableView->horizontalHeader()->setSectionResizeMode(numColumns > 5 ? QHeaderView::Interactive :
                                                                                QHeaderView::Stretch);
   this->m_tableView->horizontalHeader()->setDefaultSectionSize(charWidth * 32);
   this->m_tableView->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);

   this->m_textEdit_currentCell->setTabChangesFocus(true);
   this->m_textEdit_currentCell->setMaximumHeight(this->fontMetrics().lineSpacing() * 8);
   this->m_button_combine->setToolTip(tr("Join together the text from all the records"));

   auto * buttonBox = new QDialogButtonBox{QDialogButtonBox::Cancel, this};
   QPushButton * button_merge = buttonBox->addButton(tr("Merge"), QDialogButtonBox::AcceptRole);
   // If we don't set a default button then Qt will make it the Merge one.  See also comment in keyPressEvent.
   button_merge->setAutoDefault(false);
   button_merge->setEnabled(false);
   buttonBox->button(QDialogButtonBox::Cancel)->setDefault(true);

   auto * currentCellLayout = new QHBoxLayout{};
   currentCellLayout->addWidget(this->m_label_currentCell, 1);
   currentCellLayout->addWidget(this->m_button_combine);

   auto * bottomLayout = new QHBoxLayout{};
   bottomLayout->addWidget(this->m_checkBox_confirm);
   bottomLayout->addStretch();
   bottomLayout->addWidget(buttonBox);

   auto * mainLayout = new QVBoxLayout{this};
   mainLayout->addWidget(label_instructions);
   mainLayout->addWidget(this->m_tableView, 1);
   mainLayout->addLayout(currentCellLayout);
   mainLayout->addWidget(this->m_textEdit_currentCell);
   mainLayout->addWidget(label_warning);
   mainLayout->addLayout(bottomLayout);

   connect(buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
   connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
   connect(this->m_tableView, &QTableView::clicked, this, &MergeDialog::cellClicked);
   connect(this->m_tableView->horizontalScrollBar(), &QScrollBar::valueChanged,
           header, &HeaderWithButtons::positionButtons);
   connect(this->m_checkBox_confirm, &QCheckBox::toggled, button_merge, &QPushButton::setEnabled);
   connect(this->m_tableView->selectionModel(), &QItemSelectionModel::currentChanged,
           this, &MergeDialog::showCurrentCell);
   connect(this->m_model, &MergeTableModel::dataChanged, this, &MergeDialog::showCurrentCell);
   connect(this->m_textEdit_currentCell, &QPlainTextEdit::textChanged, this, &MergeDialog::textEdited);
   connect(this->m_button_combine, &QPushButton::clicked, this, [this]() {
      int const row = this->m_tableView->currentIndex().row();
      this->m_model->combineTexts(row);
      // Usually the user will want to check, and maybe edit, the combined text
      this->m_tableView->setCurrentIndex(this->m_model->index(row, this->m_model->resultColumn()));
      return;
   });

   // Leave a bit of space around the edges of the screen for the window frame etc
   QSize const available = this->screen()->availableSize() * 9 / 10;
   this->resize(QSize{charWidth * (24 + 36 * numColumns), charWidth * 110}.boundedTo(available));

   this->m_tableView->setCurrentIndex(this->m_model->index(0, this->m_model->resultColumn()));
   this->m_tableView->setFocus();
   return;
}

MergeDialog::~MergeDialog() = default;

std::optional<QList<NamedEntityMerge::Choice>> MergeDialog::ask(Info const & info, QWidget * parent) {
   MergeDialog dialog{info, parent};
   if (dialog.exec() != QDialog::Accepted) {
      return std::nullopt;
   }
   return dialog.choices();
}

QList<NamedEntityMerge::Choice> MergeDialog::choices() const {
   return this->m_model->choices();
}

void MergeDialog::keyPressEvent(QKeyEvent * event) {
   //
   // Normally, pressing Enter (eg when in the table) would be the same as clicking on the default button.  We don't
   // want that, as the user would either do a merge that can't be undone or lose all the choices they've made.  (Enter
   // still works on a button that has the focus.)
   //
   if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
      event->accept();
      return;
   }
   this->QDialog::keyPressEvent(event);
   return;
}

void MergeDialog::showCurrentCell() {
   QModelIndex const index = this->m_tableView->currentIndex();
   bool const isResult = index.isValid() && index.column() == this->m_model->resultColumn();
   bool const canEdit  = isResult && this->m_model->canSetResultText(index.row());

   if (index.isValid()) {
      // The heading for an item is more than one line, but we only want the first one, which is its name
      QString const itemName =
         this->m_model->headerData(index.column(), Qt::Horizontal).toString().section("\n", 0, 0);
      QString const fieldName = this->m_model->headerData(index.row(), Qt::Vertical).toString();
      this->m_label_currentCell->setText(
         (canEdit ? tr("%1 – %2 (can be edited):") : tr("%1 – %2:")).arg(itemName, fieldName)
      );
   }

   this->m_textEdit_currentCell->setReadOnly(!canEdit);
   this->m_button_combine->setEnabled(this->m_model->canCombineTexts(index.row()));

   // Don't touch the text if it's already right, as doing so would move the cursor while the user is typing
   QString const text = this->m_model->fullText(index);
   if (text != this->m_textEdit_currentCell->toPlainText()) {
      QScopedValueRollback<bool> const updatingText{this->m_updatingText, true};
      this->m_textEdit_currentCell->setPlainText(text);
   }
   return;
}

void MergeDialog::textEdited() {
   QModelIndex const index = this->m_tableView->currentIndex();
   if (!this->m_updatingText && index.isValid() && index.column() == this->m_model->resultColumn()) {
      this->m_model->setResultText(index.row(), this->m_textEdit_currentCell->toPlainText());
   }
   return;
}

void MergeDialog::cellClicked(QModelIndex const & index) {
   // Clicking anywhere in the cell chooses it, not just clicking on the radio button.  (NB: No-op for result column.)
   this->m_model->choose(index.row(), index.column());
   return;
}