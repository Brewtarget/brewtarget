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
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QPainter>
#include <QPen>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTextDocument>
#include <QVBoxLayout>

#include "qtModels/tableModels/MergeTableModel.h"

namespace {
   //! \return \c true if the user has a dark theme
   bool isDark(QPalette const & palette) {
      return palette.color(QPalette::Base).lightness() < 128;
   }

   //! \brief What to put at the top of the last column
   QString resultHeading(MergeDialog::Info const & info) {
      QStringList lines{MergeDialog::tr("Merged"),
                        MergeDialog::tr("Will be used in %n recipe(s)", "", static_cast<int>(info.numRecipes))};
      if (info.canChoose) {
         lines.append(MergeDialog::tr("\nDouble-click to edit text fields"));
      }
      return lines.join("\n");
   }

   //! \brief Background for the values that are chosen: pale green, or dark green if the user has a dark theme
   QColor chosenBackground(QPalette const & palette) {
      return isDark(palette) ? QColor{32, 80, 32} : QColor{208, 240, 208};
   }

   //! \brief Background for text that the user has edited: pale amber, or dark amber if the user has a dark theme
   QColor editedBackground(QPalette const & palette) {
      return isDark(palette) ? QColor{112, 72, 0} : QColor{255, 220, 150};
   }
}

/**
 * \brief Shows check boxes as radio buttons, as that's how they behave here, makes the chosen cells green and the
 *        edited ones amber, and lets the user edit text that's on more than one line.
 *
 *        Qt has no built-in way to put a radio button in a table cell.  So, we get \c QStyle to tell us where the
 *        checkbox and text would go, and then draw the cell ourselves.
 *
 *        We show the current cell by drawing a frame around it.  If we did it in the usual way, by changing the
 *        background color, then the user wouldn't see a cell turn green when they click on it.
 */
class MergeTableDelegate : public QStyledItemDelegate {
public:
   using QStyledItemDelegate::QStyledItemDelegate;

   void paint(QPainter * painter, QStyleOptionViewItem const & option, QModelIndex const & index) const override {
      // QTableView has already drawn the usual background for the current cell, so we need to cover it up
      bool const isChosen = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
      bool const isEdited = index.data(MergeTableModel::IsEditedRole).toBool();
      painter->fillRect(option.rect,
                        isChosen ? chosenBackground(option.palette) :
                        isEdited ? editedBackground(option.palette) : option.palette.color(QPalette::Base));

      QStyleOptionViewItem optionWithoutSelection{option};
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

   QWidget * createEditor(QWidget * parent,
                          [[maybe_unused]] QStyleOptionViewItem const & option,
                          QModelIndex const & index) const override {
      if (index.data(MergeTableModel::IsOneLineRole).toBool()) {
         auto * lineEdit = new QLineEdit{parent};
         lineEdit->setFrame(false);
         this->m_editor = lineEdit;
      } else {
         auto * textEdit = new QPlainTextEdit{parent};
         // We want the editor to fit inside the cell, and to look as much like it as possible
         textEdit->document()->setDocumentMargin(2);
         // Pressing Tab should finish editing, as it does for other cells, rather than add a tab character to the text
         textEdit->setTabChangesFocus(true);
         // Long lines get wrapped, so there's no need to scroll sideways
         textEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
         this->m_editor = textEdit;
      }
      return this->m_editor;
   }

   void setModelData(QWidget * editor, QAbstractItemModel * model, QModelIndex const & index) const override {
      //
      // If the user didn't change anything then we don't either.  This isn't just to save effort: for some texts, eg
      // with Windows line endings, what we get back from the editor is not quite the same as what we put in.
      //
      auto const * textEdit = qobject_cast<QPlainTextEdit const *>(editor);
      auto const * lineEdit = qobject_cast<QLineEdit      const *>(editor);
      if ((textEdit && textEdit->document()->isModified()) || (lineEdit && lineEdit->isModified())) {
         this->QStyledItemDelegate::setModelData(editor, model, index);
      }
      return;
   }

   void updateEditorGeometry(QWidget * editor,
                             QStyleOptionViewItem const & option,
                             [[maybe_unused]] QModelIndex const & index) const override {
      QRect rect = option.rect;
      if (qobject_cast<QPlainTextEdit *>(editor)) {
         // Even if there isn't much text yet, leave enough space for the user to add some.  This means we might cover
         // up part of the next row while the user is editing.
         rect.setHeight(std::max(rect.height(), option.fontMetrics.lineSpacing() * 5));
         // Don't let the editor go off the bottom of the table.  (If it doesn't all fit, it has its own scroll bar.)
         QRect const visibleArea = editor->parentWidget()->rect();
         rect.setHeight(std::min(rect.height(), visibleArea.height()));
         if (rect.bottom() > visibleArea.bottom()) {
            rect.moveBottom(visibleArea.bottom());
         }
         if (rect.top() < visibleArea.top()) {
            rect.moveTop(visibleArea.top());
         }
      }
      editor->setGeometry(rect);
      return;
   }

   /**
    * \brief If the user is editing something, save what they've done so far and close the editor.
    *
    *        Usually this happens by itself when the user clicks on something else, as that takes the focus away from
    *        the editor.  However, on a Mac, clicking on a button or a check box doesn't change the focus.
    */
   void finishEditing() {
      if (this->m_editor) {
         // Closing the editor deletes it, but not until later, so we make sure we don't do this twice
         QWidget * const editor = this->m_editor;
         this->m_editor.clear();
         emit this->commitData(editor);
         emit this->closeEditor(editor);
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

   //! The most recent editor we created, if it still exists.  Mutable because \c createEditor has to be const.
   mutable QPointer<QWidget> m_editor;
};

namespace {
   /**
    * \brief Header (either horizontal or vertical) with a button under the text of some of the sections
    *
    *        Qt doesn't directly support this.  So, we make the relevant parts of the header bigger, and then put
    *        ordinary buttons on top of it, which we have to move whenever the columns or rows do.
    */
   class HeaderWithButtons : public QHeaderView {
   public:
      /**
       * \param orientation
       * \param sections   Which columns or rows should have a button.  Can be empty.
       * \param buttonText
       * \param toolTip
       * \param onClick    Called with the column or row number when the user clicks a button
       * \param parent
       */
      HeaderWithButtons(Qt::Orientation const orientation,
                        QList<int> const & sections,
                        QString const & buttonText,
                        QString const & toolTip,
                        std::function<void(int)> const & onClick,
                        QWidget * parent) :
         QHeaderView{orientation, parent} {
         for (int const section : sections) {
            auto * button = new QPushButton{buttonText, this->viewport()};
            button->setToolTip(toolTip);
            // We don't want pressing Enter elsewhere in the dialog to click one of these
            button->setAutoDefault(false);
            button->setCursor(Qt::ArrowCursor);
            this->connect(button, &QPushButton::clicked, this, [onClick, section]() { onClick(section); return; });
            this->m_buttons.insert(section, button);
         }
         this->setHighlightSections(false);
         this->connect(this, &QHeaderView::sectionResized, this, &HeaderWithButtons::positionButtons);
         return;
      }

      void positionButtons() {
         for (auto const & [section, button] : this->m_buttons.asKeyValueRange()) {
            if (section >= this->count()) {
               continue;
            }
            int const start = this->sectionViewportPosition(section);
            if (this->orientation() == Qt::Horizontal) {
               // Centered, and at the bottom so that all the buttons line up
               QSize const size{std::min(button->sizeHint().width(), this->sectionSize(section) - 2 * margin),
                                button->sizeHint().height()};
               button->setGeometry(QRect{QPoint{start + (this->sectionSize(section) - size.width()) / 2,
                                                this->viewport()->height() - size.height() - margin},
                                         size});
            } else {
               // Immediately under the text, as a row can be a lot taller than its heading
               int const textHeight = this->QHeaderView::sectionSizeFromContents(section).height();
               button->setGeometry(QRect{QPoint{margin, start + textHeight}, button->sizeHint()});
            }
         }
         return;
      }

   protected:
      QSize sectionSizeFromContents(int const logicalIndex) const override {
         QSize size = this->QHeaderView::sectionSizeFromContents(logicalIndex);
         if (QPushButton const * const button = this->m_buttons.value(logicalIndex)) {
            size.rheight() += button->sizeHint().height() + 2 * margin;
            size.setWidth(std::max(size.width(), button->sizeHint().width() + 2 * margin));
         }
         return size;
      }

      void updateGeometries() override {
         this->QHeaderView::updateGeometries();
         this->positionButtons();
         return;
      }

      void resizeEvent(QResizeEvent * event) override {
         this->QHeaderView::resizeEvent(event);
         this->positionButtons();
         return;
      }

   private:
      //! Space in pixels around each button
      static int constexpr margin = 4;
      //! Key is column or row number
      QMap<int, QPushButton *> m_buttons;
   };
}

MergeDialog::MergeDialog(Info const & info, QWidget * parent) :
   QDialog{parent},
   m_model            {new MergeTableModel   {info.itemHeadings,
                                              resultHeading(info),
                                              info.fields,
                                              info.canChoose,
                                              this}},
   m_tableView        {new QTableView        {this}},
   m_delegate         {new MergeTableDelegate{this->m_tableView}},
   m_checkBox_confirm {new QCheckBox         {tr("I am sure I want to do this"), this}} {

   this->setWindowTitle(info.title);

   qsizetype const numItems = info.itemHeadings.size();
   QString const numDiffer   = QString::number(info.fields.size());
   QString const numCompared = QString::number(info.numFieldsCompared);
   QString const howManyDiffer =
      numItems == 2 ?
         tr("%1 of %2 fields differ between the two %3 records below.").arg(numDiffer, numCompared, info.typeName) :
         tr("%1 of %2 fields differ between the %3 %4 records below.").arg(
            numDiffer, numCompared, QString::number(numItems), info.typeName
         );
   QString const whatToDo =
      info.canChoose ?
         tr("In each row, choose which value to use.") :
         tr("As the first record is locked, its values will be used.");
   auto * label_instructions = new QLabel{QString{"<b>%1</b>  %2"}.arg(howManyDiffer, whatToDo), this};
   label_instructions->setWordWrap(true);

   auto * label_warning = new QLabel{
      tr("NB: <b>Once done, this merge cannot be undone</b>, and nor can any prior changes.  "
         "Please make sure you have a backup of your database first."),
      this
   };
   label_warning->setWordWrap(true);

   QList<int> columnsWithButton;
   for (int column = 0; info.canChoose && column < this->m_model->resultColumn(); ++column) {
      columnsWithButton.append(column);
   }
   auto * horizontalHeader = new HeaderWithButtons{
      Qt::Horizontal,
      columnsWithButton,
      tr("Choose All"),
      QString{},
      [this](int const column) {
         this->m_delegate->finishEditing();
         this->m_model->chooseAll(column);
         return;
      },
      this->m_tableView
   };
   // The text needs to be at the top to leave room for the button
   horizontalHeader->setDefaultAlignment(Qt::AlignHCenter | (info.canChoose ? Qt::AlignTop : Qt::AlignVCenter));

   QList<int> rowsWithButton;
   for (int row = 0; row < this->m_model->rowCount(); ++row) {
      if (this->m_model->canCombineTexts(row)) {
         rowsWithButton.append(row);
      }
   }
   auto * verticalHeader = new HeaderWithButtons{
      Qt::Vertical,
      rowsWithButton,
      numItems == 2 ? tr("Use Both") : tr("Use All"),
      tr("Join together the text from all the records"),
      [this](int const row) {
         this->m_delegate->finishEditing();
         this->m_model->combineTexts(row);
         // Usually the user will want to check, and maybe edit, the combined text
         this->m_tableView->setCurrentIndex(this->m_model->index(row, this->m_model->resultColumn()));
         return;
      },
      this->m_tableView
   };
   verticalHeader->setDefaultAlignment(Qt::AlignLeft | Qt::AlignTop);

   this->m_tableView->setHorizontalHeader(horizontalHeader);
   this->m_tableView->setVerticalHeader(verticalHeader);
   this->m_tableView->setModel(this->m_model);
   this->m_tableView->setItemDelegate(this->m_delegate);
   // The second of these is F2 on most platforms.  Note that we can't start editing when the user presses any key, as
   // the space bar chooses a value.
   this->m_tableView->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
   this->m_tableView->setSelectionMode(QAbstractItemView::SingleSelection);
   this->m_tableView->setWordWrap(true);
   // The default is to scroll a whole row or column at a time, which doesn't work well when some of them are big
   this->m_tableView->setVerticalScrollMode  (QAbstractItemView::ScrollPerPixel);
   this->m_tableView->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);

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

   auto * buttonBox = new QDialogButtonBox{QDialogButtonBox::Cancel, this};
   QPushButton * button_merge = buttonBox->addButton(tr("Merge"), QDialogButtonBox::AcceptRole);
   // If we don't set a default button then Qt will make it the Merge one.  See also comment in keyPressEvent.
   button_merge->setAutoDefault(false);
   button_merge->setEnabled(false);
   buttonBox->button(QDialogButtonBox::Cancel)->setDefault(true);

   auto * bottomLayout = new QHBoxLayout{};
   bottomLayout->addWidget(this->m_checkBox_confirm);
   bottomLayout->addStretch();
   bottomLayout->addWidget(buttonBox);

   auto * mainLayout = new QVBoxLayout{this};

   // Same approach as in BrewReadyBeersWindow
   QIcon const icon{QStringLiteral(":/images/iconMerge.svg")};
   auto * label_icon = new QLabel{this};
   label_icon->setPixmap(icon.pixmap(QSize{48, 48}, this->devicePixelRatioF()));
   this->setWindowIcon(icon);

   auto * topLayout = new QHBoxLayout{};
   topLayout->addWidget(label_icon);
   topLayout->addWidget(label_instructions, 1);
   mainLayout->addLayout(topLayout);

   mainLayout->addWidget(this->m_tableView, 1);
   mainLayout->addWidget(label_warning);
   mainLayout->addLayout(bottomLayout);

   connect(buttonBox, &QDialogButtonBox::accepted, this, &MergeDialog::accept);
   connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
   connect(this->m_tableView, &QTableView::clicked, this, &MergeDialog::cellClicked);
   connect(this->m_tableView->horizontalScrollBar(), &QScrollBar::valueChanged,
           horizontalHeader, &HeaderWithButtons::positionButtons);
   connect(this->m_tableView->verticalScrollBar(), &QScrollBar::valueChanged,
           verticalHeader, &HeaderWithButtons::positionButtons);
   connect(this->m_checkBox_confirm, &QCheckBox::toggled, button_merge, &QPushButton::setEnabled);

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

void MergeDialog::accept() {
   this->m_delegate->finishEditing();
   this->QDialog::accept();
   return;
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

void MergeDialog::cellClicked(QModelIndex const & index) {
   // Clicking anywhere in the cell chooses it, not just clicking on the radio button.  (NB: No-op for result column.)
   this->m_model->choose(index.row(), index.column());
   return;
}