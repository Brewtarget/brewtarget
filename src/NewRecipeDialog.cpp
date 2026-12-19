/*======================================================================================================================
 * NewRecipeDialog.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "NewRecipeDialog.h"

#include <algorithm>

#include <QCollator>
#include <QFormLayout>
#include <QPushButton>
#include <QVBoxLayout>

#include "database/ObjectStoreWrapper.h"
#include "model/Boil.h"
#include "model/Fermentation.h"
#include "model/Mash.h"

namespace {
   //
   // Values we store as item data in the combo boxes for the entries that aren't existing items.  (Existing items are
   // stored by their key, which is always positive for something that is in the database.)
   //
   int constexpr createNewId = -1;
   int constexpr noneId      = -2;

   /**
    * \brief Add all the existing (non-deleted) items of type \c NE to \c comboBox, sorted by name, after a separator.
    */
   template<class NE>
   void addExistingItems(QComboBox & comboBox) {
      QList<NE *> items = ObjectStoreWrapper::getAllRaw<NE>();
      items.removeIf([](NE const * ne) { return ne->deleted(); });
      if (items.isEmpty()) {
         return;
      }

      QCollator collator;
      collator.setNumericMode(true);
      collator.setCaseSensitivity(Qt::CaseInsensitive);
      std::sort(items.begin(), items.end(), [&collator](NE const * lhs, NE const * rhs) {
         return collator.compare(lhs->name(), rhs->name()) < 0;
      });

      comboBox.insertSeparator(comboBox.count());
      for (NE const * ne : items) {
         comboBox.addItem(ne->name(), ne->key());
      }
      return;
   }

   /**
    * \return The existing item chosen in \c comboBox, or \c nullptr if one of the other entries ("New boil" etc) is
    *         chosen.
    */
   template<class NE>
   std::shared_ptr<NE> chosenItem(QComboBox const & comboBox) {
      int const id = comboBox.currentData().toInt();
      if (id <= 0) {
         return nullptr;
      }
      return ObjectStoreWrapper::getById<NE>(id);
   }
}

NewRecipeDialog::NewRecipeDialog(QWidget * parent) :
   QDialog{parent},
   m_lineEdit_name        {new QLineEdit       {this}},
   m_comboBox_mash        {new QComboBox       {this}},
   m_comboBox_boil        {new QComboBox       {this}},
   m_comboBox_fermentation{new QComboBox       {this}},
   m_buttonBox            {new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this}} {

   this->setWindowTitle(tr("New Recipe"));

   this->m_lineEdit_name->setPlaceholderText(tr("Name (required)"));

   //
   // For the mash, the default is no mash, which is what we always used to do (and is right for, eg, extract brews).
   // For the boil and fermentation, which every recipe has, the default is to create new ones, which is also what we
   // always used to do.
   //
   this->m_comboBox_mash->addItem(tr("No mash"), noneId);
   this->m_comboBox_mash->addItem(tr("New mash"), createNewId);
   this->m_comboBox_mash->setToolTip(
      tr("A new mash will be opened in the mash editor, so you can add steps to it, after the recipe is created.")
   );
   addExistingItems<Mash>(*this->m_comboBox_mash);

   this->m_comboBox_boil->addItem(tr("New boil"), createNewId);
   addExistingItems<Boil>(*this->m_comboBox_boil);

   this->m_comboBox_fermentation->addItem(tr("New fermentation"), createNewId);
   addExistingItems<Fermentation>(*this->m_comboBox_fermentation);

   for (QComboBox * comboBox : {this->m_comboBox_mash, this->m_comboBox_boil, this->m_comboBox_fermentation}) {
      comboBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
   }

   auto * formLayout = new QFormLayout{};
   formLayout->addRow(tr("Name:"        ), this->m_lineEdit_name        );
   formLayout->addRow(tr("Mash:"        ), this->m_comboBox_mash        );
   formLayout->addRow(tr("Boil:"        ), this->m_comboBox_boil        );
   formLayout->addRow(tr("Fermentation:"), this->m_comboBox_fermentation);

   auto * mainLayout = new QVBoxLayout{this};
   mainLayout->addLayout(formLayout);
   mainLayout->addWidget(this->m_buttonBox);

   connect(this->m_buttonBox    , &QDialogButtonBox::accepted, this, &QDialog::accept           );
   connect(this->m_buttonBox    , &QDialogButtonBox::rejected, this, &QDialog::reject           );
   connect(this->m_lineEdit_name, &QLineEdit::textChanged    , this, &NewRecipeDialog::nameChanged);

   // Start with OK disabled, as there is no name yet
   this->nameChanged(QString{});
   this->m_lineEdit_name->setFocus();
   return;
}

NewRecipeDialog::~NewRecipeDialog() = default;

void NewRecipeDialog::nameChanged(QString const & text) {
   this->m_buttonBox->button(QDialogButtonBox::Ok)->setEnabled(!text.trimmed().isEmpty());
   return;
}

NewRecipeChoices NewRecipeDialog::choices() const {
   int const mashId = this->m_comboBox_mash->currentData().toInt();
   return NewRecipeChoices{
      .name         = this->m_lineEdit_name->text().trimmed(),
      .createMash   = (mashId == createNewId),
      .mash         = chosenItem<Mash>(*this->m_comboBox_mash),
      .boil         = chosenItem<Boil>(*this->m_comboBox_boil),
      .fermentation = chosenItem<Fermentation>(*this->m_comboBox_fermentation)
   };
}

std::optional<NewRecipeChoices> NewRecipeDialog::ask(QWidget * parent) {
   NewRecipeDialog dialog{parent};
   if (dialog.exec() != QDialog::Accepted) {
      return std::nullopt;
   }
   return dialog.choices();
}
