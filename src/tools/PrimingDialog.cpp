/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * tools/PrimingDialog.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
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
#include "tools/PrimingDialog.h"

#include <cmath>

#include <QEvent>
#include <QButtonGroup>
#include <QDebug>
#include <QWidget>

#include "measurement/Unit.h"
#include "model/Recipe.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_PrimingDialog.cpp"
#endif

PrimingDialog::PrimingDialog(QWidget* parent) : QDialog(parent) {
   this->setupUi(this);

   this->sugarGroup = new QButtonGroup(this);
   this->sugarGroup->setExclusive(true); // Can select only one.

   this->sugarGroup->addButton(radioButton_glucMono);
   this->sugarGroup->addButton(radioButton_gluc);
   this->sugarGroup->addButton(radioButton_sucrose);
   this->sugarGroup->addButton(radioButton_dme);
   this->sugarGroup->addButton(radioButton_speise);
   this->sugarGroup->addButton(radioButton_krausen);

   SMART_FIELD_INIT_FS(PrimingDialog, label_beerVol        , lineEdit_beerVol        , double             , Measurement::PhysicalQuantity::Volume     );
   SMART_FIELD_INIT_FS(PrimingDialog, label_temp           , lineEdit_temp           , double             , Measurement::PhysicalQuantity::Temperature, 1);
   SMART_FIELD_INIT_FS(PrimingDialog, label_vols           , lineEdit_vols           , double             , Measurement::PhysicalQuantity::Carbonation, 1);
   SMART_FIELD_INIT_FS(PrimingDialog, label_beerOg         , lineEdit_beerOg         , double             , Measurement::PhysicalQuantity::Gravity    , 3);
   SMART_FIELD_INIT_FS(PrimingDialog, label_beerFg         , lineEdit_beerFg         , double             , Measurement::PhysicalQuantity::Gravity    , 3);
   SMART_FIELD_INIT_FS(PrimingDialog, label_liquidGravity  , lineEdit_liquidGravity  , double             , Measurement::PhysicalQuantity::Gravity    , 3);
   SMART_FIELD_INIT_FS(PrimingDialog, label_liquidFg       , lineEdit_liquidFg       , double             , Measurement::PhysicalQuantity::Gravity    , 3);
   SMART_FIELD_INIT_FS(PrimingDialog, label_residual       , lineEdit_residual       , double             , Measurement::PhysicalQuantity::Carbonation, 2);
   // The amount to prime with is a mass for sugar and malt extract, but a volume for speise and krausen
   SMART_FIELD_INIT_FS(PrimingDialog, label_output         , lineEdit_output         , Measurement::Amount, Measurement::ChoiceOfPhysicalQuantity::Mass_Volume);
   SMART_FIELD_INIT_FS(PrimingDialog, label_equivalentSugar, lineEdit_equivalentSugar, double             , Measurement::PhysicalQuantity::Mass);

   // We recalculate whenever an input changes, so there is no need for a "Calculate" button
   for (SmartLineEdit * input : {this->lineEdit_beerVol,
                                 this->lineEdit_temp,
                                 this->lineEdit_vols,
                                 this->lineEdit_beerOg,
                                 this->lineEdit_beerFg,
                                 this->lineEdit_liquidGravity,
                                 this->lineEdit_liquidFg}) {
      connect(input, &SmartLineEdit::textModified, this, &PrimingDialog::calculate);
   }
   connect(this->sugarGroup, &QButtonGroup::buttonClicked, this, &PrimingDialog::calculate);

   this->updateVisibility();
   return;
}

PrimingDialog::~PrimingDialog() = default;

void PrimingDialog::setFromRecipe(Recipe const & recipe) {
   if (recipe.packagedVolume_l() > 0.0) {
      this->lineEdit_beerVol->setQuantity(recipe.packagedVolume_l());
   }
   if (recipe.carbonation_vols()) {
      this->lineEdit_vols->setQuantity(*recipe.carbonation_vols());
   }
   double const og = recipe.og();
   double const fg = recipe.fg();
   if (og > 1.0 && fg > 0.0 && og > fg) {
      this->lineEdit_beerOg->setQuantity(og);
      this->lineEdit_beerFg->setQuantity(fg);
      // Speise from this batch will ferment down to (about) the beer's FG, as, often, will krausen
      this->lineEdit_liquidFg->setQuantity(fg);
      // Speise from this batch has the recipe's OG; krausen, being already partly fermented, won't, so we leave the
      // user's value alone in that case.
      if (!this->radioButton_krausen->isChecked()) {
         this->lineEdit_liquidGravity->setQuantity(og);
      }
   }
   this->calculate();
   return;
}

std::optional<Priming::Agent> PrimingDialog::selectedAgent() const {
   QAbstractButton const * button = this->sugarGroup->checkedButton();
   if (button == this->radioButton_glucMono) { return Priming::Agent::GlucoseMonohydrate; }
   if (button == this->radioButton_gluc    ) { return Priming::Agent::Glucose           ; }
   if (button == this->radioButton_sucrose ) { return Priming::Agent::Sucrose           ; }
   if (button == this->radioButton_dme     ) { return Priming::Agent::DryMaltExtract    ; }
   if (button == this->radioButton_speise  ) { return Priming::Agent::Speise            ; }
   if (button == this->radioButton_krausen ) { return Priming::Agent::Krausen           ; }
   return std::nullopt;
}

void PrimingDialog::updateVisibility() {
   auto const agent = this->selectedAgent();
   bool const isDme    = agent == Priming::Agent::DryMaltExtract;
   bool const isLiquid = agent == Priming::Agent::Speise || agent == Priming::Agent::Krausen;

   // Dry malt extract ferments about as far as the beer did, so we need the beer's OG and FG
   this->label_beerOg   ->setVisible(isDme);
   this->lineEdit_beerOg->setVisible(isDme);
   this->label_beerFg   ->setVisible(isDme);
   this->lineEdit_beerFg->setVisible(isDme);

   this->label_liquidGravity     ->setVisible(isLiquid);
   this->lineEdit_liquidGravity  ->setVisible(isLiquid);
   this->label_liquidFg          ->setVisible(isLiquid);
   this->lineEdit_liquidFg       ->setVisible(isLiquid);
   this->label_equivalentSugar   ->setVisible(isLiquid);
   this->lineEdit_equivalentSugar->setVisible(isLiquid);

   this->label_liquidGravity->setText(
      agent == Priming::Agent::Krausen ? tr("Krausen Gravity") : tr("Speise Gravity")
   );
   return;
}

void PrimingDialog::clearOutputs() {
   this->lineEdit_output->clear();
   this->lineEdit_equivalentSugar->clear();
   this->showMessage("");
   return;
}

void PrimingDialog::showMessage(QString const & message) {
   this->label_message->setText(message);
   this->label_message->setVisible(!message.isEmpty());
   return;
}

void PrimingDialog::calculate() {
   this->updateVisibility();
   this->clearOutputs();

   // Wait until the user has filled in all the inputs
   if (this->lineEdit_beerVol->isBlank() || this->lineEdit_temp->isBlank() || this->lineEdit_vols->isBlank()) {
      this->lineEdit_residual->clear();
      return;
   }

   double const beer_l      = this->lineEdit_beerVol->getNonOptCanonicalQty();
   double const temp_c      = this->lineEdit_temp   ->getNonOptCanonicalQty();
   double const desiredVols = this->lineEdit_vols   ->getNonOptCanonicalQty();

   // CO₂ still dissolved in the beer from fermentation
   double const residualVols = Priming::residualCo2_vols(temp_c);
   this->lineEdit_residual->setQuantity(residualVols);
   qDebug() <<
      Q_FUNC_INFO << "Beer volume (liters):" << beer_l << ", Max temp (°C):" << temp_c << ", Desired Volumes:" <<
      desiredVols << ", Residual volumes:" << residualVols;

   auto const agent = this->selectedAgent();
   if (!agent) {
      // Can't do the calculation until the user tells us what they're priming with
      qDebug() << Q_FUNC_INFO << "No priming agent selected";
      return;
   }

   if (desiredVols <= residualVols) {
      this->showMessage(
         tr("At this temperature, the beer already has at least this much CO₂ dissolved in it, so needs no priming.")
      );
      return;
   }

   // Mass of CO₂ that priming needs to produce, if it doesn't add to the volume of beer
   double const co2Needed_g = Priming::co2PerVolume_gPerL * (desiredVols - residualVols) * beer_l;

   switch (*agent) {
      case Priming::Agent::GlucoseMonohydrate:
      case Priming::Agent::Glucose           :
      case Priming::Agent::Sucrose           :
         {
            double const sugar_g = co2Needed_g / Priming::sugarCo2Yield_gPerG(*agent);
            this->lineEdit_output->setAmount(Measurement::Amount{sugar_g / 1000.0, Measurement::Units::kilograms});
         }
         break;

      case Priming::Agent::DryMaltExtract:
         {
            double const yield_gPerG = (this->lineEdit_beerOg->isBlank() || this->lineEdit_beerFg->isBlank()) ?
               0.0 :
               Priming::dryMaltExtractCo2Yield_gPerG(this->lineEdit_beerOg->getNonOptCanonicalQty(),
                                                     this->lineEdit_beerFg->getNonOptCanonicalQty());
            if (yield_gPerG <= 0.0) {
               this->showMessage(
                  tr("Please enter the beer's OG and FG (with the OG higher than the FG).  Dry malt extract ferments "
                     "about as far as the beer did, so we need these to work out how much to use.")
               );
               return;
            }
            double const dme_g = co2Needed_g / yield_gPerG;
            this->lineEdit_output->setAmount(Measurement::Amount{dme_g / 1000.0, Measurement::Units::kilograms});
         }
         break;

      case Priming::Agent::Speise :
      case Priming::Agent::Krausen:
         {
            bool const isKrausen = (*agent == Priming::Agent::Krausen);
            QString const liquidName = isKrausen ? tr("krausen") : tr("speise");
            double const liquidYield_gPerL =
               (this->lineEdit_liquidGravity->isBlank() || this->lineEdit_liquidFg->isBlank()) ?
               0.0 :
               Priming::liquidCo2Yield_gPerL(this->lineEdit_liquidGravity->getNonOptCanonicalQty(),
                                             this->lineEdit_liquidFg     ->getNonOptCanonicalQty());
            if (liquidYield_gPerL <= 0.0) {
               this->showMessage(
                  tr("Please enter the gravity of the %1 and the gravity it will ferment down to (which must be "
                     "lower).").arg(liquidName)
               );
               return;
            }
            //
            // Speise has not started fermenting, so has no CO₂ dissolved in it.  Krausen is actively fermenting, so
            // we assume it is saturated with CO₂, like the beer.  (It may be at a different temperature from the beer,
            // but this is a second-order effect.)
            //
            double const liquidResidualVols = isKrausen ? residualVols : 0.0;
            std::optional<double> const liquid_l = Priming::primingLiquidVolume_l({
               .beer_l              = beer_l,
               .desired_vols        = desiredVols,
               .residual_vols       = residualVols,
               .liquidYield_gPerL   = liquidYield_gPerL,
               .liquidResidual_vols = liquidResidualVols,
            });
            if (!liquid_l) {
               this->showMessage(
                  tr("This %1 is too weak to reach the desired carbonation: even pure %1 would not end up carbonated "
                     "enough.  Use %1 with a higher gravity, or choose a different way of priming.").arg(liquidName)
               );
               return;
            }
            this->lineEdit_output->setAmount(Measurement::Amount{*liquid_l, Measurement::Units::liters});

            // For comparison, the amount of table sugar that would produce the same amount of CO₂
            double const sucroseEquivalent_g =
               liquidYield_gPerL * (*liquid_l) / Priming::sugarCo2Yield_gPerG(Priming::Agent::Sucrose);
            this->lineEdit_equivalentSugar->setQuantity(sucroseEquivalent_g / 1000.0);

            //
            // Krausen is typically 10-15% of the volume of beer.  If we're asking for a lot more than that, it's
            // probably because the gravity of the speise or krausen is not much above what it will ferment down to, in
            // which case small errors in measuring the gravities make a big difference to the answer.
            //
            double constexpr largeFractionOfBeer = 0.25;
            if (*liquid_l > largeFractionOfBeer * beer_l) {
               this->showMessage(
                  tr("This is a lot of %1 (%2% of the volume of beer), so small errors in measuring its gravity will "
                     "make a big difference to the carbonation.  Please double-check the gravities.").arg(
                     liquidName
                  ).arg(
                     100.0 * (*liquid_l) / beer_l, 0, 'f', 0
                  )
               );
            }
         }
         break;
   }

   return;
}

void PrimingDialog::changeEvent(QEvent * event) {
   if (event->type() == QEvent::LanguageChange) {
      this->retranslateUi(this);
      // Some label text depends on what is selected, so needs resetting after retranslateUi
      this->calculate();
   }
   this->QDialog::changeEvent(event);
   return;
}
