/*======================================================================================================================
 * editors/StockPurchaseFermentableEditor.cpp is part of Brewtarget, and is copyright the following authors 2025-2026:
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
#include "editors/StockPurchaseFermentableEditor.h"

#include "editors/StockPurchaseEditorCommon.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_StockPurchaseFermentableEditor.cpp"
#endif

StockPurchaseFermentableEditor::StockPurchaseFermentableEditor(QWidget* parent, QString const editorName) :
   QDialog(parent),
   EditorBase<StockPurchaseFermentableEditor, StockPurchaseFermentable, StockPurchaseFermentableEditorOptions>(editorName) {
   setupUi(this);

   //
   // Do the ingredient-specific bits of the UI
   //
   this->comboBox_ingredient = new BtComboBoxFermentable(this->tab_main);
   this->comboBox_ingredient->setObjectName("comboBox_ingredient");
   this->gridLayout_main->addWidget(this->comboBox_ingredient, 0, 2, 1, 4);

   this->enumeratedItemsWidget = new StockUseFermentablesWidget(this->groupBox_Uses);
   this->enumeratedItemsWidget->setObjectName("enumeratedItemsWidget");
   this->layout_Uses->addWidget(this->enumeratedItemsWidget);

   this->   label_color = new SmartLabel   {this->tab_extras};
   this->lineEdit_color = new SmartLineEdit{this->tab_extras};
   this->label_color->setBuddy(this->lineEdit_color);
   this->gridLayout_extras->addWidget(this->   label_color, 2, 4, 1, 1);
   this->gridLayout_extras->addWidget(this->lineEdit_color, 2, 5, 1, 1);

   this->retranslateUi();

   this->postSetupUiInit({
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_ingredient    , comboBox_ingredient    , StockPurchaseFermentable::fermentable),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_supplier      , lineEdit_supplier      , StockPurchase::supplier   ),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_note          , lineEdit_note          , StockPurchase::note       ),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_dateOrdered   , dateEdit_dateOrdered   , StockPurchase::dateOrdered),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_dateReceived  , dateEdit_dateReceived  , StockPurchase::dateReceived),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_amountOrdered , lineEdit_amountOrdered , StockPurchaseBase::amountOrdered , 1, WhenToWriteField::Late),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_amountReceived, lineEdit_amountReceived, StockPurchaseBase::amountReceived, 1, WhenToWriteField::Late),
      EDITOR_FIELD_COPQ(StockPurchaseFermentable, label_amountType    , comboBox_amountType    , StockPurchaseBase::amountReceived, {lineEdit_amountReceived,
                                                                                                                                     lineEdit_amountOrdered},
                                                                                                                                    WhenToWriteField::Never),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_amountRemaining, display_amountRemaining, StockPurchaseBase::amountRemaining, 1),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_purchasePrice  , lineEdit_purchasePrice , StockPurchase::purchasePrice ),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_purchaseTax    , lineEdit_purchaseTax   , StockPurchase::purchaseTax   ),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_shippingCost   , lineEdit_shippingCost  , StockPurchase::shippingCost  ),
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_dateBestBefore , dateEdit_dateBestBefore, StockPurchase::dateBestBefore),
      //
      // Extra fields specific to \c StockPurchaseFermentable
      //
      EDITOR_FIELD_NORM(StockPurchaseFermentable, label_color          , lineEdit_color         , StockPurchaseFermentable::color_srm, 1),
   });

   // See comment in StockPurchaseEditorCommon
   connect(this->dateEdit_dateReceived,
           &BtOptionalDateEdit::optionalDateChanged,
           this,
           [this](std::optional<QDate> const dateReceived) {
              StockPurchaseEditorCommon::dateReceivedChanged(this->m_updatingFields, *this, dateReceived);
           });
   return;
}

StockPurchaseFermentableEditor::~StockPurchaseFermentableEditor() = default;

bool StockPurchaseFermentableEditor::validateBeforeSave() {
   return StockPurchaseEditorCommon::validateBeforeSave(this, *this);
}

void StockPurchaseFermentableEditor::retranslateUi() {
   this->setWindowTitle(QCoreApplication::translate("StockPurchaseFermentableEditor", "Fermentable Stock Purchase Editor", nullptr));
   this->label_ingredient->setText(Fermentable::localisedName());

   this->label_color->setText(StockPurchaseFermentable::localisedName_color_srm());

   this->Ui::stockPurchaseIngredientEditor::retranslateUi(this);
   return;
}

// Insert the boiler-plate stuff that we cannot do in EditorBase
EDITOR_COMMON_CODE(StockPurchaseFermentable)