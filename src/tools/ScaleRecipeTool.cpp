/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * tools/ScaleRecipeTool.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Théophane Martin <theophane.m@gmail.com>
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
#include "tools/ScaleRecipeTool.h"

#include <QMessageBox>
#include <QButtonGroup>

#include "config.h"
#include "config/PersistentSettings.h"
#include "database/ObjectStoreWrapper.h"
#include "Localization.h"
#include "qtModels/listModels/EquipmentListModel.h"
#include "model/Boil.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/Water.h"
#include "model/Yeast.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_ScaleRecipeTool.cpp"
#endif

ScaleRecipeTool::ScaleRecipeTool(QWidget* parent) :
   QWizard(parent) {

   addPage(new ScaleRecipeIntroPage());
   addPage(new ScaleRecipeEquipmentPage());
   return;
}

void ScaleRecipeTool::accept() {

   int const equipmentId = this->field("m_equipComboBox").toInt();
   if (equipmentId < 0) {
      return;
   }
   Equipment* selectedEquipment = ObjectStoreWrapper::getByIdRaw<Equipment>(equipmentId);

   // As well as not making sense, an efficiency of 0 would have us trying to divide by zero
   bool ok = false;
   double const newBrewhouseEfficiency_pct =
      Localization::toDouble(this->field("m_brewhouseEfficiencyLineEdit").toString(), &ok);
   if (!ok || newBrewhouseEfficiency_pct <= 0.0 || newBrewhouseEfficiency_pct > 100.0) {
      QMessageBox::warning(this,
                           tr("Scale Recipe"),
                           tr("Brewhouse efficiency needs to be more than 0% and no more than 100%."));
      return;
   }
   this->scaleObservedRecipe(selectedEquipment, newBrewhouseEfficiency_pct);

   QWizard::accept();
   return;
}

void ScaleRecipeTool::setRecipe(Recipe* rec) {
   this->m_recObs = rec;
   return;
}

void ScaleRecipeTool::scale(Recipe & recipe,
                            std::shared_ptr<Equipment> equipment,
                            double const newBrewhouseEfficiency_pct) {
   // Calculate volume ratio
   double const currentBatchSize_l = recipe.batchSize_l();
   double const newBatchSize_l = equipment->fvBatchSize_l();
   double const volRatio = newBatchSize_l / currentBatchSize_l;

   // Calculate efficiency ratio
   double const oldBrewhouseEfficiency_pct = recipe.brewhouseEfficiency_pct();
   double const effRatio = oldBrewhouseEfficiency_pct / newBrewhouseEfficiency_pct;

   // We need this below, so have to get it before we change anything
   double const oldKettleToFermenterFraction = recipe.kettleToFermenterFraction();

   recipe.setEquipment(equipment);
   recipe.setBatchSize_l(newBatchSize_l);
   // Any top-up water is part of the volume, so needs scaling too.  (NB: This has to be before we work out the pre-boil
   // size.)
   if (auto const topUpPreBoil_l = recipe.topUpPreBoil_l()) {
      recipe.setTopUpPreBoil_l(*topUpPreBoil_l * volRatio);
   }
   if (auto const topUpPreFermentation_l = recipe.topUpPreFermentation_l()) {
      recipe.setTopUpPreFermentation_l(*topUpPreFermentation_l * volRatio);
   }
   // We assume boil time remains unchanged (see below), so the pre-boil volume needs to be for the recipe's boil time
   auto const boil = recipe.nonOptBoil();
   // This allows for the kettle hops.  (They have not been scaled yet, but, when they are, the pre-boil size will follow
   // them -- see Recipe::updatePreBoilSizeForKettleHops.)
   boil->setPreBoilSize_l(recipe.defaultPreBoilSize_l(*equipment));
   recipe.setBrewhouseEfficiency_pct(newBrewhouseEfficiency_pct);

   // We assume boil time remains unchanged

   for (auto const & hopAddition : recipe.hopAdditions()) {
      // We assume volumes and masses get scaled the same way
      hopAddition->setQuantity(hopAddition->quantity() * volRatio);
   }

   //
   // Brewhouse efficiency covers all the losses for grain, but, for extract, sugar, etc that goes in the kettle, we
   // have to allow for a different proportion of the wort being left behind there.  Eg, if both sets of equipment have
   // 2 liters of kettle losses, then that matters less for a bigger batch.
   //
   // This has to be after we have scaled the hops, because kettle losses include wort absorbed by hops.
   //
   double const transferRatio = oldKettleToFermenterFraction / recipe.kettleToFermenterFraction();
   for (auto const & fermentableAddition : recipe.fermentableAdditions()) {
      // We assume volumes and masses get scaled the same way.
      double ratio = volRatio;
      if (!fermentableAddition->fermentable()->isExistingSugar()) {
         ratio *= effRatio;
      } else if (fermentableAddition->stage() == RecipeAddition::Stage::Mash ||
                 fermentableAddition->stage() == RecipeAddition::Stage::Boil) {
         ratio *= transferRatio;
      }
      fermentableAddition->setQuantity(fermentableAddition->quantity() * ratio);
   }

   for (auto const & miscAddition : recipe.miscAdditions()) {
      // We assume volumes and masses get scaled the same way
      miscAddition->setQuantity(miscAddition->quantity() * volRatio);
   }

   // TBD: For now we don't scale the yeasts, but it might be good to give the option on this if user is doing a big
   //      scale-up or down.

   return;
}

void ScaleRecipeTool::scaleObservedRecipe(Equipment* equip, double const newBrewhouseEfficiency_pct) {
   if (!this->m_recObs || !equip) {
      return;
   }

   ScaleRecipeTool::scale(*this->m_recObs,
                          ObjectStoreWrapper::getSharedFromRaw(equip),
                          newBrewhouseEfficiency_pct);

   //
   // We used to set all the mash step amounts to zero here, so that the user would know to re-run the mash wizard.
   // But, with no water in the mash, the recipe falls back to assuming it will hit the target pre-boil volume (see
   // Recipe::recalcVolumeEstimates), so nothing on the recipe tab showed that there was a problem.  Leaving the old
   // amounts in place means the calculated boil volume shows up as too low (or too high), and, if the user brews the
   // recipe without fixing it, they get a warning (see MainWindow).
   //
   // If the mash is kept in sync with the recipe, the change of equipment (and of pre-boil volume) will already have
   // scheduled an Auto-Adjust (see Recipe::scheduleMashAutoAdjust).  It runs once we return to the event loop, so it
   // sees the scaled grain bill.
   //
   QString message = tr("The recipe has been scaled.");
   if (auto const mash = this->m_recObs->mash()) {
      message += " ";
      if (mash->keptInSync()) {
         message += tr("The mash is kept in sync with the recipe, so its water amounts and temperatures will be "
                       "recalculated automatically.  Check the mash editor for any problems.");
      } else {
         message += tr("The amounts of water in the mash have not been changed, so you will probably need to use "
                       "Auto-Adjust in the mash editor to work out new ones.");
      }
   }
   QMessageBox::information(this, tr("Recipe Scaled"), message);
   return;
}

// ScaleRecipeIntroPage =======================================================

ScaleRecipeIntroPage::ScaleRecipeIntroPage(QWidget* parent) :
   QWizardPage(parent),
   layout(new QVBoxLayout),
   label(new QLabel) {

   doLayout();
   retranslateUi();
   return;
}

void ScaleRecipeIntroPage::doLayout() {
   static QString const logoFile = QString{":images/%1.svg"}.arg(CONFIG_APPLICATION_NAME_LC);
   setPixmap(QWizard::WatermarkPixmap, QPixmap(logoFile));

   layout->addWidget(label);
      label->setWordWrap(true);
   setLayout(layout);
   return;
}

void ScaleRecipeIntroPage::retranslateUi() {
   setTitle(tr("Scale Recipe"));
   label->setText(tr("This wizard will help you scale a recipe to another batch size and/or brewhouse efficiency.  "
                     "Select the equipment that has the new batch size, enter the new brewhouse efficiency, and "
                     "the wizard will scale the recipe ingredients automatically."));
   return;
}

void ScaleRecipeIntroPage::changeEvent(QEvent* event) {
   if(event->type() == QEvent::LanguageChange) {
      retranslateUi();
   }
   QWidget::changeEvent(event);
   return;
}

// ScaleRecipeEquipmentPage ===================================================

ScaleRecipeEquipmentPage::ScaleRecipeEquipmentPage(QWidget* parent) :
   QWizardPage(parent),
   layout(new QFormLayout),
   m_equipLabel(new QLabel),
   m_equipComboBox(new BtComboBoxEquipment),
   m_brewhouseEfficiencyLabel(new QLabel),
   m_brewhouseEfficiencyLineEdit(new QLineEdit) {

   doLayout();
   retranslateUi();
   this->m_equipComboBox->init();

   registerField("m_equipComboBox", m_equipComboBox, *PropertyNames::BtComboBoxObject::currentId, "currentIndexChanged");
   registerField("m_brewhouseEfficiencyLineEdit", m_brewhouseEfficiencyLineEdit);
   return;
}

void ScaleRecipeEquipmentPage::doLayout() {

   layout->addRow(m_equipLabel, m_equipComboBox);
   layout->addRow(m_brewhouseEfficiencyLabel, m_brewhouseEfficiencyLineEdit);
   m_brewhouseEfficiencyLineEdit->setText(PersistentSettings::value_ck(PersistentSettings::Names::defaultBrewhouseEfficiency_pct, Recipe::default_brewhouseEfficiency_pct).toString());
   setLayout(layout);
   return;
}

void ScaleRecipeEquipmentPage::retranslateUi() {
   setTitle(tr("Select Equipment"));
   setSubTitle(tr("The recipe will be scaled to match the batch size of the selected equipment and the new brewhouse "
                  "efficiency"));

   m_equipLabel->setText(tr("New Equipment"));
   m_brewhouseEfficiencyLabel->setText(tr("New Brewhouse Efficiency (%)"));
   m_brewhouseEfficiencyLabel->setToolTip(Recipe::explanationOfBrewhouseEfficiency());
   return;
}

void ScaleRecipeEquipmentPage::changeEvent(QEvent* event) {
   if(event->type() == QEvent::LanguageChange) {
      retranslateUi();
   }
   QWidget::changeEvent(event);
   return;
}