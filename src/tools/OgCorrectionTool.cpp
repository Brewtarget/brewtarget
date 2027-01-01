/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * tools/OgCorrectionTool.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Eric Tamme <etamme@gmail.com>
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
#include "tools/OgCorrectionTool.h"

#include <cmath>
#include <limits>

#include <QEvent>
#include <QGroupBox>
#include <QLabel>
#include <QShowEvent>

#include "calculations/Algorithms.h"
#include "calculations/OgCorrection.h"
#include "MainWindow.h"
#include "measurement/Measurement.h"
#include "measurement/Unit.h"
#include "model/Boil.h"
#include "model/Equipment.h"
#include "model/Recipe.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_OgCorrectionTool.cpp"
#endif

namespace {
   auto constexpr style_redBorder =
      "border: 1px solid red; "
      "padding-top: 2px; "
      "padding-bottom: 2px; "
      "border-radius: 2px";
   auto constexpr style_green  = "color : #2E7D32;";
   auto constexpr style_red    = "color : #C62828;";
   auto constexpr style_blue   = "color : #1976D2;";
   auto constexpr style_orange = "color : #ff8c00;";
}

OgCorrectionTool::OgCorrectionTool(QWidget * parent) :
   QDialog{parent} {
   setupUi(this);

   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_targetOg        , value_targetOg        , double, Measurement::PhysicalQuantity::Gravity    , 3);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_measuredSg      , lineEdit_measuredSg   , double, Measurement::PhysicalQuantity::Gravity    , 3);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_measuredTemp    , lineEdit_measuredTemp , double, Measurement::PhysicalQuantity::Temperature, 1);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_calTemp         , lineEdit_calTemp      , double, Measurement::PhysicalQuantity::Temperature, 1);
   SMART_FIELD_INIT_FIXED(OgCorrectionTool, label_actualSg        , value_actualSg        , double, Measurement::Units::specificGravity       , 3);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_preBoilVolume   , lineEdit_preBoilVolume, double, Measurement::PhysicalQuantity::Volume        );
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_noActionOg      , value_noActionOg      , double, Measurement::PhysicalQuantity::Gravity    , 3);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_changeBoilVolume, value_changeBoilVolume, double, Measurement::PhysicalQuantity::Volume        );
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_endOfBoilGravity, value_endOfBoilGravity, double, Measurement::PhysicalQuantity::Gravity    , 3);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_finalBatchSize  , value_finalBatchSize  , double, Measurement::PhysicalQuantity::Volume        );
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_topUpPreFermentation , lineEdit_topUpPreFermentation, double, Measurement::PhysicalQuantity::Volume);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_changeTopUp          , value_changeTopUp            , double, Measurement::PhysicalQuantity::Volume);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_changeTopUpBatchSize , value_changeTopUpBatchSize   , double, Measurement::PhysicalQuantity::Volume);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_addSugar             , value_addSugar               , double, Measurement::PhysicalQuantity::Mass  , 2);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_addDme               , value_addDme                 , double, Measurement::PhysicalQuantity::Mass  , 2);
   SMART_FIELD_INIT_FS   (OgCorrectionTool, label_addSugarOrDmeBatchSize, value_addSugarOrDmeBatchSize, double, Measurement::PhysicalQuantity::Volume);

   // We recalculate whenever an input changes, so there is no need for a "Calculate" button
   connect(this->lineEdit_measuredSg   , &SmartLineEdit::textModified, this, &OgCorrectionTool::calculate);
   connect(this->lineEdit_measuredTemp , &SmartLineEdit::textModified, this, &OgCorrectionTool::calculate);
   connect(this->lineEdit_calTemp      , &SmartLineEdit::textModified, this, &OgCorrectionTool::calculate);
   connect(this->lineEdit_preBoilVolume, &SmartLineEdit::textModified, this, &OgCorrectionTool::calculate);
   connect(this->lineEdit_topUpPreFermentation, &SmartLineEdit::textModified, this, &OgCorrectionTool::calculate);
   connect(&MainWindow::instance(), &MainWindow::newRecipeSelected, this, &OgCorrectionTool::newlySelectedRecipe);

   this->label_problem->setStyleSheet(style_red);
   this->label_problem->setVisible(false);
   this->hideOutputs();
   return;
}

OgCorrectionTool::~OgCorrectionTool() = default;

void OgCorrectionTool::setRecipe(Recipe * rec) {
   if (rec && rec != this->m_recObs) {
      this->m_recObs = rec;
      this->value_targetOg->setQuantity(this->m_recObs->og());
      // If the user changed the top-up water, that was for the previous recipe
      this->m_plannedTopUp_l = std::nullopt;
      this->lineEdit_topUpPreFermentation->setRawText("");
      this->updatePlannedTopUp();
      this->calculate();
   }
   return;
}

void OgCorrectionTool::showEvent(QShowEvent * event) {
   // The recipe may have changed since we last calculated (see comment in calculate())
   this->updatePlannedTopUp();
   this->calculate();
   QDialog::showEvent(event);
   return;
}

void OgCorrectionTool::newlySelectedRecipe() {
   this->setRecipe(MainWindow::instance().currentRecipe());
   return;
}

void OgCorrectionTool::updatePlannedTopUp() {
   std::optional<double> const planned_l = this->m_recObs ? this->m_recObs->topUpPreFermentation_l() : std::nullopt;
   if (planned_l != this->m_plannedTopUp_l) {
      this->m_plannedTopUp_l = planned_l;
      if (planned_l) {
         this->lineEdit_topUpPreFermentation->setQuantity(*planned_l);
      } else {
         this->lineEdit_topUpPreFermentation->setRawText("");
      }
   }
   return;
}

// See calculations/OgCorrection.h for the calculations themselves, and the assumptions behind them
void OgCorrectionTool::calculate() {

   //
   // Start with all the output boxes hidden.  We'll show different ones depending on whether the wort is
   // above-/below-/on-target.
   //
   this->hideOutputs();
   this->value_actualSg->setRawText("");
   this->label_problem->setVisible(false);

   //
   // Because we recalculate as soon as any input changes, we tell the user about missing recipe info in the dialog
   // itself rather than with a pop-up.
   //
   auto showProblem = [this](QString const & text) {
      this->label_problem->setText(text);
      this->label_problem->setVisible(true);
      return;
   };

   if (!this->m_recObs) {
      showProblem(tr("You need to have a recipe open in the main window before you can use this tool."));
      return;
   }

   auto const equipment = this->m_recObs->equipment();
   if (!equipment) {
      showProblem(tr("Recipe \"%1\" has no equipment.").arg(this->m_recObs->name()));
      return;
   }

   auto const boil = this->m_recObs->boil();
   if (!boil) {
      showProblem(tr("Recipe \"%1\" has no boil.").arg(this->m_recObs->name()));
      return;
   }

   //
   // We read the target OG from the recipe each time, rather than once when the recipe is selected, as the recipe may
   // have changed since then.  (Eg, if the user creates a new recipe, its OG starts out at 1.000 and only goes up once
   // they add some fermentables.)
   //
   double const recipeOg = this->m_recObs->og();
   this->value_targetOg->setQuantity(recipeOg);
   if (recipeOg <= 1.0) {
      showProblem(
         tr("Recipe \"%1\" has no fermentables, so there is no OG to correct to.").arg(this->m_recObs->name())
      );
      return;
   }

   //
   // If the user entered Plato or Brix, we use that as-is.  If they entered Specific Gravity, then, provided they gave
   // the relevant additional info, we correct that for temperature.
   //
   // In all cases, we want to end up with a starting point in specific gravity
   //
   bool parsedOk = false;
   double startGravityAt20C_sg = std::numeric_limits<double>::quiet_NaN();
   if (auto const & inputUnitSystem = this->lineEdit_measuredSg->getDisplayUnitSystem();
       inputUnitSystem == Measurement::UnitSystems::density_Plato ||
       inputUnitSystem == Measurement::UnitSystems::density_Brix) {
      double const rawInput = lineEdit_measuredSg->getNonOptValue<double>(&parsedOk);
      if (parsedOk) {
         if (inputUnitSystem == Measurement::UnitSystems::density_Plato) {
            startGravityAt20C_sg = Measurement::Units::plato.toCanonical(rawInput).quantity;
         } else {
            startGravityAt20C_sg = Measurement::Units::brix.toCanonical(rawInput).quantity;
         }
      }
   } else {
      Q_ASSERT(inputUnitSystem == Measurement::UnitSystems::density_SpecificGravity);
      double const measuredSg = lineEdit_measuredSg->getNonOptCanonicalQty(&parsedOk);
      if (!lineEdit_measuredSg->isBlank() && parsedOk) {
         double const measuredTemp_c = lineEdit_measuredTemp->getNonOptCanonicalQty(&parsedOk);
         if (!lineEdit_measuredTemp->isBlank() && parsedOk) {
            double const hydrometerCalibrationTemp_c = lineEdit_calTemp->getNonOptCanonicalQty(&parsedOk);
            if (!lineEdit_calTemp->isBlank() && parsedOk) {
               startGravityAt20C_sg = Algorithms::correctSgForTemperature(measuredSg,
                                                                          measuredTemp_c,
                                                                          hydrometerCalibrationTemp_c);
            }
         }

         if (std::isnan(startGravityAt20C_sg)) {
            //
            // The user has given us a starting gravity, but not enough additional info to correct it, so we use it
            // as-is.
            //
            startGravityAt20C_sg = measuredSg;
         }
      }
   }

   //
   // If an input is blank, the user probably just hasn't got to it yet, so we quietly wait.  If it's not blank but we
   // can't read it, we highlight it.
   //
   if (std::isnan(startGravityAt20C_sg)) {
      this->lineEdit_measuredSg->setStyleSheet(this->lineEdit_measuredSg->isBlank() ? "" : style_redBorder);
      return;
   }
   this->lineEdit_measuredSg->setStyleSheet("");

   this->value_actualSg->setQuantity(startGravityAt20C_sg);

   double const wort_l      = lineEdit_preBoilVolume->getNonOptCanonicalQty(&parsedOk);

   if (lineEdit_preBoilVolume->isBlank() || !parsedOk) {
      this->lineEdit_preBoilVolume->setStyleSheet(this->lineEdit_preBoilVolume->isBlank() ? "" : style_redBorder);
      return;
   }
   this->lineEdit_preBoilVolume->setStyleSheet("");

   // For the top-up water, blank just means there isn't any
   double topUpPreFermentation_l = 0.0;
   if (!this->lineEdit_topUpPreFermentation->isBlank()) {
      topUpPreFermentation_l = this->lineEdit_topUpPreFermentation->getNonOptCanonicalQty(&parsedOk);
      if (!parsedOk || topUpPreFermentation_l < 0.0) {
         this->lineEdit_topUpPreFermentation->setStyleSheet(style_redBorder);
         return;
      }
   }
   this->lineEdit_topUpPreFermentation->setStyleSheet("");

   auto const inputs =
      OgCorrection::inputsForRecipe(*this->m_recObs, startGravityAt20C_sg, wort_l, topUpPreFermentation_l);
   auto const asPlanned = OgCorrection::predict(inputs);
   if (!asPlanned) {
      showProblem(tr("With this volume, there would not be any wort left to go into the fermenter after the boil."));
      return;
   }

   double const finalUncorrectedSg_20C = asPlanned->og_sg;
   this->value_noActionOg       ->setQuantity(finalUncorrectedSg_20C);

   double const targetOg = inputs.targetOg_sg;

   //
   // Although qFuzzyCompare helps a bit with comparisons, we also need to do our own rounding.  Eg if target = 1.0561
   // and predicted = 1.0562, we're going to display both as 1.056, so we don't want to treat them as different for the
   // indicators etc.
   //
   double const roundedTargetOg = Algorithms::round(targetOg, 3);
   double const roundedPredictedOg = Algorithms::round(finalUncorrectedSg_20C, 3);

   if (qFuzzyCompare(roundedPredictedOg, roundedTargetOg)) {
      this->m_outcome = Outcome::OnTarget;
      this->showOutcomeTexts();
      this->label_noActionOgComment->setStyleSheet(style_green);
      this->value_noActionOg       ->setStyleSheet(style_green);
      return;
   }

   if (roundedPredictedOg > roundedTargetOg) {
      this->m_outcome = Outcome::AboveTarget;
      this->label_noActionOgComment->setStyleSheet(style_red); // #C62828 = red
      this->value_noActionOg       ->setStyleSheet(style_red);
   } else {
      this->m_outcome = Outcome::BelowTarget;
      this->label_noActionOgComment->setStyleSheet(style_blue); // #1976D2 = blue
      this->value_noActionOg       ->setStyleSheet(style_blue);
   }
   // This also sets the text in groupBox_changeBoilVolume below
   this->showOutcomeTexts();

   auto setRemedyStyles = [](QGroupBox * groupBox, QWidget * separator) {
      groupBox->setStyleSheet(style_orange);
      groupBox->setVisible(true);
      if (separator) {
         separator->setVisible(true);
      }
      return;
   };
   auto showValue = [](QLabel * label, SmartValueDisplay * value, double const quantity, char const * const style) {
      label->setStyleSheet(style);
      value->setStyleSheet(style);
      value->setQuantity(quantity);
      return;
   };
   bool haveRemedy = false;

   //
   // A multipurpose solution is to change the boil size -- either add water if gravity is too high or boil the wort
   // down if gravity is too low.  We use the same widgets to display either case, but with a few tweaks.
   //
   if (auto const remedy = OgCorrection::changeBoilVolume(inputs); remedy) {
      setRemedyStyles(this->groupBox_changeBoilVolume, nullptr);
      showValue(this->label_changeBoilVolume, this->value_changeBoilVolume, std::abs(remedy->amount)     , style_green);
      showValue(this->label_finalBatchSize  , this->value_finalBatchSize  , remedy->prediction.batchSize_l, style_blue );
      // If no water gets added afterwards, this is just the target OG, so there's no need to show it
      bool const showEndOfBoil = topUpPreFermentation_l > 0.0;
      this->label_endOfBoilGravity->setVisible(showEndOfBoil);
      this->value_endOfBoilGravity->setVisible(showEndOfBoil);
      if (showEndOfBoil) {
         showValue(this->label_endOfBoilGravity,
                   this->value_endOfBoilGravity,
                   remedy->prediction.endOfBoilGravity_sg,
                   style_blue);
      }
      haveRemedy = true;
   }

   //
   // The easiest thing to change, if it's enough by itself, is the water that goes in after the boil
   //
   if (auto const remedy = OgCorrection::changeTopUpPreFermentation(inputs); remedy) {
      setRemedyStyles(this->groupBox_changeTopUp, haveRemedy ? this->label_remediesSeparator1 : nullptr);
      showValue(this->label_changeTopUp         , this->value_changeTopUp         , remedy->amount                , style_green);
      showValue(this->label_changeTopUpBatchSize, this->value_changeTopUpBatchSize, remedy->prediction.batchSize_l, style_blue );
      haveRemedy = true;
   }

   //
   // If the predicted OG is too low, another remedy is to add DME or sugar
   //
   if (auto const remedy = OgCorrection::addSugar(inputs); remedy) {
      setRemedyStyles(this->groupBox_addSugarOrDme, haveRemedy ? this->label_remediesSeparator2 : nullptr);
      showValue(this->label_addSugar, this->value_addSugar, remedy->amount                                   , style_green);
      showValue(this->label_addDme  , this->value_addDme  , remedy->amount / OgCorrection::dmeExtractFraction, style_green);
      showValue(this->label_addSugarOrDmeBatchSize,
                this->value_addSugarOrDmeBatchSize,
                remedy->prediction.batchSize_l,
                style_blue);
   }

   return;
}

void OgCorrectionTool::showOutcomeTexts() {
   switch (this->m_outcome) {
      case Outcome::NotCalculated:
         // Nothing to show
         break;
      case Outcome::OnTarget:
         this->label_noActionOgComment->setText(tr("- On Target -"));
         break;
      case Outcome::AboveTarget:
         this->label_noActionOgComment->setText(tr("↑ Above Target ↑"));
         //
         // If the predicted OG is higher than target, then we propose the user add water to the boil
         //
         this->groupBox_changeBoilVolume->setTitle(tr("Remedy: Add Water To Boil"));
         this->label_changeBoilVolume->setText(tr("Amount to Add"));
         this->value_changeBoilVolume->setToolTip(tr("Amount of water you need to add to hit planned OG"));
         break;
      case Outcome::BelowTarget:
         this->label_noActionOgComment->setText(tr("↓ Below Target ↓"));
         this->groupBox_changeBoilVolume->setTitle(tr("Remedy: Boil Down To Reduce Wort Volume"));
         this->label_changeBoilVolume->setText(tr("Amount to Boil Off"));
         this->value_changeBoilVolume->setToolTip(tr("Extra wort you need to boil off to hit planned OG"));
         break;
   }
   return;
}

void OgCorrectionTool::hideOutputs() const {
   this->m_outcome = Outcome::NotCalculated;
   this->groupBox_changeBoilVolume->setVisible(false);
   this->label_remediesSeparator1 ->setVisible(false);
   this->groupBox_changeTopUp     ->setVisible(false);
   this->label_remediesSeparator2 ->setVisible(false);
   this->groupBox_addSugarOrDme   ->setVisible(false);

   this->value_noActionOg->setRawText("");
   this->label_noActionOgComment->setText("");

   return;
}

void OgCorrectionTool::changeEvent(QEvent * event) {
   if (event->type() == QEvent::LanguageChange) {
      this->retranslateUi(this);
      // Redo the text for the result of the last calculation, including what the generated retranslateUi resets
      this->showOutcomeTexts();
   }
   this->QDialog::changeEvent(event);
   return;
}
