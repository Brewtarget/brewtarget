/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * editors/FermentableEditor.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Daniel Pettersson <pettson81@gmail.com>
 *   • Kregg Kemper <gigatropolis@yahoo.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Samuel Östling <MrOstling@gmail.com>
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#include "editors/FermentableEditor.h"

#include <QIcon>
#include <QMessageBox>

#include "database/ObjectStoreWrapper.h"
#include "measurement/Measurement.h"
#include "measurement/Unit.h"
#include "measurement/UnitSystem.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_FermentableEditor.cpp"
#endif

// TODO: Need a separate editor for inventory

FermentableEditor::FermentableEditor(QWidget* parent, QString const editorName) :
   QDialog(parent),
   EditorBase<FermentableEditor, Fermentable, FermentableEditorOptions>(editorName) {
   setupUi(this);
   this->postSetupUiInit({
      //
      // Write inventory late to make sure we've the row in the inventory table (because total inventory amount isn't
      // really an attribute of the Fermentable).
      //
      // Note that we do not need to store the value of comboBox_amountType.  It merely controls the available unit for
      // lineEdit_inventory
      //
      EDITOR_FIELD_NORM(Fermentable, label_name                  , lineEdit_name                  , NamedEntity::name                     ),
      EDITOR_FIELD_NORM(Fermentable, tab_notes                   , textEdit_notes                 , Fermentable::notes                    ),
      EDITOR_FIELD_NORM(Fermentable, label_color                 , lineEdit_color                 , Fermentable::color_srm             , 0),
      EDITOR_FIELD_NORM(Fermentable, label_diastaticPower        , lineEdit_diastaticPower        , Fermentable::diastaticPower_lintner   ),
      EDITOR_FIELD_NORM(Fermentable, label_coarseFineDiff        , lineEdit_coarseFineDiff        , Fermentable::coarseFineDiff_pct    , 1),
      EDITOR_FIELD_NORM(Fermentable, label_maxInBatch            , lineEdit_maxInBatch            , Fermentable::maxInBatch_pct        , 1),
      EDITOR_FIELD_NORM(Fermentable, label_recommendMash         , boolCombo_recommendMash        , Fermentable::recommendMash            ),
      EDITOR_FIELD_NORM(Fermentable, label_moisture              , lineEdit_moisture              , Fermentable::moisture_pct          , 1),
      EDITOR_FIELD_NORM(Fermentable, label_protein               , lineEdit_protein               , Fermentable::protein_pct           , 1),
      EDITOR_FIELD_NORM(Fermentable, label_totalInventory        , display_totalInventory         , Ingredient::totalInventory         , 1, WhenToWriteField::Never),
      EDITOR_FIELD_NORM(Fermentable, label_origin                , lineEdit_origin                , Fermentable::origin                   ),
      EDITOR_FIELD_NORM(Fermentable, label_supplier              , lineEdit_supplier              , Fermentable::supplier                 ),
      EDITOR_FIELD_ENUM(Fermentable, label_fermentableType       , comboBox_type                  , Fermentable::type                     ),
      // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
      EDITOR_FIELD_ENUM(Fermentable, label_grainGroup            , comboBox_grainGroup            , Fermentable::grainGroup               ),
      EDITOR_FIELD_NORM(Fermentable, label_producer              , lineEdit_producer              , Fermentable::producer                 ),
      EDITOR_FIELD_NORM(Fermentable, label_productId             , lineEdit_productId             , Fermentable::productId                ),
      EDITOR_FIELD_NORM(Fermentable, label_fineGrindYield_pct    , lineEdit_fineGrindYield_pct    , Fermentable::fineGrindYield_pct    , 1),
      EDITOR_FIELD_NORM(Fermentable, label_coarseGrindYield_pct  , lineEdit_coarseGrindYield_pct  , Fermentable::coarseGrindYield_pct  , 1),
      EDITOR_FIELD_NORM(Fermentable, label_potentialYield_sg     , lineEdit_potentialYield_sg     , Fermentable::potentialYield_sg        ),
      EDITOR_FIELD_NORM(Fermentable, label_alphaAmylase_dextUnits, lineEdit_alphaAmylase_dextUnits, Fermentable::alphaAmylase_dextUnits   ),
      EDITOR_FIELD_NORM(Fermentable, label_kolbachIndex_pct      , lineEdit_kolbachIndex_pct      , Fermentable::kolbachIndex_pct      , 1),
      EDITOR_FIELD_NORM(Fermentable, label_hardnessPrpGlassy_pct , lineEdit_hardnessPrpGlassy_pct , Fermentable::hardnessPrpGlassy_pct , 1),
      EDITOR_FIELD_NORM(Fermentable, label_hardnessPrpHalf_pct   , lineEdit_hardnessPrpHalf_pct   , Fermentable::hardnessPrpHalf_pct   , 1),
      EDITOR_FIELD_NORM(Fermentable, label_hardnessPrpMealy_pct  , lineEdit_hardnessPrpMealy_pct  , Fermentable::hardnessPrpMealy_pct  , 1),
      EDITOR_FIELD_NORM(Fermentable, label_kernelSizePrpPlump_pct, lineEdit_kernelSizePrpPlump_pct, Fermentable::kernelSizePrpPlump_pct, 1),
      EDITOR_FIELD_NORM(Fermentable, label_kernelSizePrpThin_pct , lineEdit_kernelSizePrpThin_pct , Fermentable::kernelSizePrpThin_pct , 1),
      EDITOR_FIELD_NORM(Fermentable, label_friability_pct        , lineEdit_friability_pct        , Fermentable::friability_pct        , 1),
      EDITOR_FIELD_NORM(Fermentable, label_di_ph                 , lineEdit_di_ph                 , Fermentable::di_ph                 , 1),
      EDITOR_FIELD_NORM(Fermentable, label_viscosity_cP          , lineEdit_viscosity_cP          , Fermentable::viscosity_cP             ),
      EDITOR_FIELD_NORM(Fermentable, label_dmsP                  , lineEdit_dmsP                  , Fermentable::dmsP_ppm              , 1),
      EDITOR_FIELD_NORM(Fermentable, label_fan                   , lineEdit_fan                   , Fermentable::fan_ppm               , 1),
      EDITOR_FIELD_NORM(Fermentable, label_fermentability_pct    , lineEdit_fermentability_pct    , Fermentable::fermentability_pct    , 1),
      EDITOR_FIELD_NORM(Fermentable, label_betaGlucan            , lineEdit_betaGlucan            , Fermentable::betaGlucan_ppm        , 1),
      //
      EDITOR_FIELD_NORM(Fermentable, label_lacticAcidByWeight_pct, lineEdit_lacticAcidByWeight_pct, Fermentable::lacticAcidByWeight_pct, 1),
      EDITOR_FIELD_NORM(Fermentable, label_fermentableFraction_pct, lineEdit_fermentableFraction_pct, Fermentable::fermentableFraction_pct, 1),
   });
   return;
}

FermentableEditor::~FermentableEditor() = default;

bool FermentableEditor::validateBeforeSave() {
   // All the yield fields are on the first tab
   auto refuseToSave = [this](SmartLineEdit & problemField, QString const & title, QString const & text) {
      QMessageBox::warning(this, title, text);
      this->tabWidget_editor->setCurrentWidget(this->tab_main);
      problemField.setFocus();
      problemField.selectAll();
      return false;
   };

   Fermentable::Yields const yields{
      .fineGrindYield_pct   = this->lineEdit_fineGrindYield_pct  ->getOptValue<double>(),
      .coarseGrindYield_pct = this->lineEdit_coarseGrindYield_pct->getOptValue<double>(),
      .potentialYield_sg    = this->lineEdit_potentialYield_sg   ->getOptCanonicalQty()
   };
   if (!yields.valid()) {
      return refuseToSave(
         *this->lineEdit_fineGrindYield_pct,
         tr("Yield Required"),
         tr("Please set at least one of fine grind yield, coarse grind yield and potential yield before saving.  "
            "Otherwise we cannot calculate how much this fermentable contributes to gravity.\n\n"
            "If it does not contribute anything (eg rice hulls), set the fine grind yield to 0.")
      );
   }

   if (yields.fineGrindYield_pct && !Fermentable::isFeasibleYield_pct(*yields.fineGrindYield_pct)) {
      return refuseToSave(*this->lineEdit_fineGrindYield_pct,
                          tr("Invalid Yield"),
                          tr("Fine grind yield needs to be between 0% and 100%."));
   }

   if (yields.coarseGrindYield_pct && !Fermentable::isFeasibleYield_pct(*yields.coarseGrindYield_pct)) {
      return refuseToSave(*this->lineEdit_coarseGrindYield_pct,
                          tr("Invalid Yield"),
                          tr("Coarse grind yield needs to be between 0% and 100%."));
   }

   //
   // By convention, 0 Plato (or Brix) is converted to 0 SG, rather than 1.000 SG (see measurement/Unit.cpp).  Here
   // though, if the user enters 0 Plato, it's clear that it means no extract.
   //
   if (yields.potentialYield_sg && *yields.potentialYield_sg == 0.0) {
      auto const & displayUnitSystem = this->lineEdit_potentialYield_sg->getDisplayUnitSystem();
      if (displayUnitSystem == Measurement::UnitSystems::density_Plato ||
          displayUnitSystem == Measurement::UnitSystems::density_Brix) {
         this->lineEdit_potentialYield_sg->setAmount(
            Measurement::Amount{Fermentable::minPotentialYield_sg, Measurement::Units::specificGravity}
         );
         return true;
      }
   }

   if (yields.potentialYield_sg && !Fermentable::isFeasiblePotentialYield_sg(*yields.potentialYield_sg)) {
      // The limits are shown in whatever units the field is using.  But PPG only makes sense with specific gravity.
      auto displayLimit = [this](double const limit_sg) {
         return this->lineEdit_potentialYield_sg->displayAmount(
            Measurement::Amount{limit_sg, Measurement::Units::specificGravity},
            3
         );
      };
      return refuseToSave(
         *this->lineEdit_potentialYield_sg,
         tr("Invalid Yield"),
         tr("Potential yield needs to be between %1 and %2.\n\n"
            "If you have a figure in points per pound per gallon (PPG), divide it by 1000 and add 1 to get the "
            "specific gravity.  For example, 37 PPG is %3 sg.").arg(
               displayLimit(Fermentable::minPotentialYield_sg),
               displayLimit(Fermentable::maxPotentialYield_sg),
               Measurement::displayQuantity(1.037, 3)
            )
      );
   }

   return true;
}

// Insert the boiler-plate stuff that we cannot do in EditorBase
EDITOR_COMMON_CODE(Fermentable)