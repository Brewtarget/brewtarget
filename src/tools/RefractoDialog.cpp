/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * tools/RefractoDialog.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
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
#include "tools/RefractoDialog.h"

#include <cmath>

#include <QEvent>
#include <QDebug>
#include <QString>

#include "calculations/Algorithms.h"
#include "calculations/RefractometerMethods.h"
#include "measurement/Measurement.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_RefractoDialog.cpp"
#endif

RefractoDialog::RefractoDialog(QWidget* parent) : QDialog(parent) {
   setupUi(this);

   // Note that the labels here are QLabel, not SmartLabel, because we want the units fixed, not user-selectable
   SMART_FIELD_INIT_FS   (RefractoDialog, label_wcf    , lineEdit_wcf    , double, NonPhysicalQuantity::Dimensionless , 3); // Wort correction factor
   SMART_FIELD_INIT_FIXED(RefractoDialog, label_op     , lineEdit_op     , double, Measurement::Units::brix           , 1); // Original refractometer reading
   SMART_FIELD_INIT_FIXED(RefractoDialog, label_inputOG, lineEdit_inputOG, double, Measurement::Units::specificGravity, 3); // Original gravity in (hydrometer)
   SMART_FIELD_INIT_FIXED(RefractoDialog, label_cp     , lineEdit_cp     , double, Measurement::Units::brix           , 1); // Current refractometer reading
   SMART_FIELD_INIT_FIXED(RefractoDialog, label_og     , lineEdit_og     , double, Measurement::Units::specificGravity, 3); // Original gravity out
   SMART_FIELD_INIT_FIXED(RefractoDialog, label_sg     , lineEdit_sg     , double, Measurement::Units::specificGravity, 3); // Specific gravity out
   SMART_FIELD_INIT_FIXED(RefractoDialog, label_re     , lineEdit_re     , double, Measurement::Units::plato          , 1); // Real extract Plato
   SMART_FIELD_INIT_FS   (RefractoDialog, label_ri     , lineEdit_ri     , double, NonPhysicalQuantity::Dimensionless    ); // Refractive index
   SMART_FIELD_INIT_FS   (RefractoDialog, label_abv    , lineEdit_abv    , double, NonPhysicalQuantity::Percentage       ); // Alcohol by volume
   SMART_FIELD_INIT_FS   (RefractoDialog, label_abw    , lineEdit_abw    , double, NonPhysicalQuantity::Percentage       ); // Alcohol by weight

   BT_COMBO_BOX_INIT(RefractoDialog, comboBox_formula, RefractometerMethods, formula);

   // The wort correction factor and formula are remembered between sessions -- see RefractometerMethods::loadSettings()
   this->lineEdit_wcf->setQuantity(RefractometerMethods::wortCorrectionFactor);
   this->comboBox_formula->setValue(RefractometerMethods::formula);

   // We recalculate whenever an input changes, so there is no need for a "Calculate" button
   connect(this->lineEdit_wcf    , &SmartLineEdit::textModified, this, &RefractoDialog::calculate);
   connect(this->lineEdit_op     , &SmartLineEdit::textModified, this, &RefractoDialog::calculate);
   connect(this->lineEdit_inputOG, &SmartLineEdit::textModified, this, &RefractoDialog::calculate);
   connect(this->lineEdit_cp     , &SmartLineEdit::textModified, this, &RefractoDialog::calculate);
   connect(this->comboBox_formula, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &RefractoDialog::formulaChanged);
   connect(this->pushButton_useImpliedWcf, &QAbstractButton::clicked, this, &RefractoDialog::useImpliedWcf);

   this->label_warning->setVisible(false);
   this->pushButton_useImpliedWcf->setVisible(false);
   return;
}

RefractoDialog::~RefractoDialog() = default;

void RefractoDialog::formulaChanged() {
   RefractometerMethods::formula = this->comboBox_formula->getNonOptValue<RefractometerMethods::RefractometerFormula>();
   RefractometerMethods::saveSettings();
   this->calculate();
   return;
}

void RefractoDialog::useImpliedWcf() {
   if (this->m_impliedWcf) {
      this->lineEdit_wcf->setQuantity(*this->m_impliedWcf);
      this->calculate();
   }
   return;
}

void RefractoDialog::calculate() {
   bool haveWcf = true;
   bool haveCP  = true;
   bool haveOP  = true;
   bool haveOG  = true;

   // Refractometer readings are just the numbers off the instrument, so we can grab the raw numbers.
   double const wcf                  = Measurement::extractRawFromString<double>(lineEdit_wcf    ->text(), &haveWcf);
   double const originalReading_brix = Measurement::extractRawFromString<double>(lineEdit_op     ->text(), &haveOP );
   double const inputOG              = Measurement::extractRawFromString<double>(lineEdit_inputOG->text(), &haveOG );
   double const currentReading_brix  = Measurement::extractRawFromString<double>(lineEdit_cp     ->text(), &haveCP );

   this->clearOutputFields();

   if (!haveWcf || !RefractometerMethods::isPlausibleWortCorrectionFactor(wcf)) {
      this->label_warning->setStyleSheet("color : #C62828;");
      this->label_warning->setText(
         tr("Please enter a wort correction factor between %1 and %2.  (If you have not measured it for your "
            "refractometer, %3 is a typical value.)").arg(
            RefractometerMethods::minPlausibleWortCorrectionFactor, 0, 'f', 2
         ).arg(
            RefractometerMethods::maxPlausibleWortCorrectionFactor, 0, 'f', 2
         ).arg(
            RefractometerMethods::default_wortCorrectionFactor, 0, 'f', 2
         )
      );
      this->label_warning->setVisible(true);
      return;
   }
   if (wcf != RefractometerMethods::wortCorrectionFactor) {
      RefractometerMethods::wortCorrectionFactor = wcf;
      RefractometerMethods::saveSettings();
   }

   //
   // If the user gave us both an original refractometer reading and a hydrometer OG (of the same unfermented wort),
   // then, between them, they tell us the wort correction factor for the user's refractometer.  We show this and offer
   // to use it.  For the rest of the calculations, we use the hydrometer OG, since it needs no correction.
   //
   this->m_impliedWcf = std::nullopt;
   if (haveOP && haveOG) {
      this->m_impliedWcf = RefractometerMethods::impliedWortCorrectionFactor(originalReading_brix, inputOG);
      if (this->m_impliedWcf) {
         this->label_warning->setStyleSheet("");
         this->label_warning->setText(
            tr("Your original reading and hydrometer OG imply a wort correction factor of %1.  (The calculations "
               "use the hydrometer OG.)").arg(*this->m_impliedWcf, 0, 'f', 3)
         );
         this->label_warning->setVisible(true);
         // No point offering to use the implied value if (to the number of decimal places shown) we already are
         this->pushButton_useImpliedWcf->setVisible(
            RefractometerMethods::isPlausibleWortCorrectionFactor(*this->m_impliedWcf) &&
            std::abs(*this->m_impliedWcf - wcf) >= 0.0005
         );
      }
   }

   // Can't do anything without the current reading.  (Since we recalculate whenever an input changes, the user may
   // just not have entered it yet.)
   if (!haveCP) {
      return;
   }

   // Refractive index is what the refractometer is actually measuring, so this comes from the uncorrected reading
   double const ri = Algorithms::refractiveIndex(currentReading_brix);
   this->lineEdit_ri->setText(Measurement::displayQuantity(ri, 3));

   if (!haveOP && !haveOG) {
      qDebug() << Q_FUNC_INFO << "no original reading or OG";
      return; // Can't do much if we don't have either
   }

   //
   // We need the original extract as a true Plato value.  A hydrometer OG gives us this directly; a refractometer
   // reading needs dividing by the wort correction factor.
   //
   double const originalExtract_plato = haveOG ? Algorithms::SG_20C20C_toPlato(inputOG) :
                                                 originalReading_brix / wcf;
   double const og = Algorithms::PlatoToSG_20C20C(originalExtract_plato);

   //
   // If the current reading is no lower than the original one, then no fermentation has happened (or, at least, it
   // hasn't happened enough to show up), so there is no alcohol to correct for.
   //
   double const sg = (currentReading_brix / wcf >= originalExtract_plato) ?
      og : RefractometerMethods::apparentSg(originalExtract_plato, currentReading_brix);

   //
   // Real extract and alcohol by weight from Balling's formulae (as also used in Recipe), and ABV via
   // Algorithms::abvFromOgAndFg, so that results here are consistent with those shown elsewhere in the program.
   //
   double const apparentExtract_plato = Algorithms::SG_20C20C_toPlato(sg);
   double const realExtract_plato = (0.1808 * originalExtract_plato) + (0.8192 * apparentExtract_plato);
   double const abw = (originalExtract_plato - realExtract_plato) / (2.0665 - (0.010665 * originalExtract_plato));
   double const abv = (og > sg) ? Algorithms::abvFromOgAndFg(og, sg) : 0.0;

   this->lineEdit_og->setQuantity(og);
   this->lineEdit_sg->setQuantity(sg);
   // Even if the real extract if display in Plato, it must be given in system unit.
   // Conversion is made by SmartLineEdit
   this->lineEdit_re ->setQuantity(Algorithms::PlatoToSG_20C20C(realExtract_plato));
   this->lineEdit_abv->setQuantity(abv);
   this->lineEdit_abw->setQuantity(abw);
   return;
}

void RefractoDialog::clearOutputFields() {
   this->label_warning->clear();
   this->label_warning->setVisible(false);
   this->pushButton_useImpliedWcf->setVisible(false);
   this->lineEdit_ri ->clear();
   this->lineEdit_og ->clear();
   this->lineEdit_sg ->clear();
   this->lineEdit_re ->clear();
   this->lineEdit_abv->clear();
   this->lineEdit_abw->clear();
   return;
}

void RefractoDialog::changeEvent(QEvent * event) {
   if (event->type() == QEvent::LanguageChange) {
      this->retranslateUi(this);
   }
   this->QDialog::changeEvent(event);
   return;
}
