/*======================================================================================================================
 * BrewLogWidget.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Jeff Bailey <skydvr38@verizon.net>
 *   • Jonatan Pålsson <jonatan.p@gmail.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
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
#include "BrewLogWidget.h"

#include <QDate>
#include <QEvent>
#include <QDebug>

#include "Localization.h"
#include "config/PersistentSettings.h"
#include "measurement/Measurement.h"
#include "measurement/UnitSystem.h"
#include "model/BrewLog.h"
#include "model/Recipe.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_BrewLogWidget.cpp"
#endif

namespace {
   //! We say a result is as expected if it is within this proportion of what was expected
   double constexpr tolerance = 0.05;

   /**
    * \brief Show a result, in a color that depends on how it compares with what was expected
    *
    * \param base What the value would be for "nothing", eg 1.0 for specific gravity.  The tolerance applies to what is
    *             above this.  (Otherwise the acceptable range for an OG of 1.046 would be 0.994 to 1.098.)
    */
   void showResult(SmartDigitWidget & smartDigitWidget,
                   double const value,
                   double const expected,
                   double const base = 0.0) {
      smartDigitWidget.setQuantity(value);
      if (value <= base || expected <= base) {
         // Either we don't have a result yet, or there is nothing to compare it with
         smartDigitWidget.setConstantColor(SmartDigitWidget::ColorType::Black);
         return;
      }
      smartDigitWidget.setConstantColor(SmartDigitWidget::ColorType::None);
      double const margin = tolerance * (expected - base);
      smartDigitWidget.setLimits(expected - margin, expected + margin);
      return;
   }

   void updateSgField(SmartLabel const & smartLabel,
                      SmartDigitWidget & smartDigitWidget,
                      double const sgValue,
                      double const expectedSg) {
      Measurement::UnitSystem const & displayUnitSystem = smartLabel.getDisplayUnitSystem();
      int const precision{
         (displayUnitSystem == Measurement::UnitSystems::density_Plato ||
          displayUnitSystem == Measurement::UnitSystems::density_GravityPoints ) ? 0 : 3
      };
      // Set precision before setting amount as setPrecision does not update the display, whereas setQuantity does
      smartDigitWidget.setPrecision(precision);
      showResult(smartDigitWidget, sgValue, expectedSg, 1.0);
      return;
   }

}

BrewLogWidget::BrewLogWidget(QWidget *parent) : QWidget(parent) {
   setupUi(this);
   setObjectName("BrewLogWidget");

   SMART_FIELD_INIT(BrewLogWidget, label_measuredFinalGravity       , lineEdit_measuredFinalGravity       , BrewLog, PropertyNames::BrewLog::measuredFinalGravity_sg      );
   SMART_FIELD_INIT(BrewLogWidget, label_measuredOriginalGravity    , lineEdit_measuredOriginalGravity    , BrewLog, PropertyNames::BrewLog::measuredOriginalGravity_sg   );
   SMART_FIELD_INIT(BrewLogWidget, label_measuredPreBoilGravity     , lineEdit_measuredPreBoilGravity     , BrewLog, PropertyNames::BrewLog::measuredPreBoilGravity_sg    );
   SMART_FIELD_INIT(BrewLogWidget, label_measuredMashFinalTemp      , lineEdit_measuredMashFinalTemp      , BrewLog, PropertyNames::BrewLog::measuredMashFinalTemp_c      , 1);
   SMART_FIELD_INIT(BrewLogWidget, label_measuredPitchTemp          , lineEdit_measuredPitchTemp          , BrewLog, PropertyNames::BrewLog::measuredPitchTemp_c          , 1);
   SMART_FIELD_INIT(BrewLogWidget, label_measuredStrikeTemp         , lineEdit_measuredStrikeTemp         , BrewLog, PropertyNames::BrewLog::measuredStrikeTemp_c         , 1);
   SMART_FIELD_INIT(BrewLogWidget, label_measuredFinalVolume        , lineEdit_measuredFinalVolume        , BrewLog, PropertyNames::BrewLog::measuredFinalVolume_l        , 2);
   SMART_FIELD_INIT(BrewLogWidget, label_measuredPostBoilVolume     , lineEdit_measuredPostBoilVolume     , BrewLog, PropertyNames::BrewLog::measuredPostBoilVolume_l     , 2);
   SMART_FIELD_INIT(BrewLogWidget, label_measuredPreBoilVolume      , lineEdit_measuredPreBoilVolume      , BrewLog, PropertyNames::BrewLog::measuredPreBoilVolume_l      , 2);
   SMART_FIELD_INIT(BrewLogWidget, label_measuredVolumeIntoFermentor, lineEdit_measuredVolumeIntoFermentor, BrewLog, PropertyNames::BrewLog::measuredVolumeIntoFv_l       , 2);
   SMART_FIELD_INIT(BrewLogWidget, label_measuredTopUpPreFermentation, lineEdit_measuredTopUpPreFermentation, BrewLog, PropertyNames::BrewLog::measuredTopUpPreFermentation_l, 2);
   SMART_FIELD_INIT(BrewLogWidget, label_measuredTopUpPreBoil       , lineEdit_measuredTopUpPreBoil       , BrewLog, PropertyNames::BrewLog::measuredTopUpPreBoil_l       , 2);
//   SMART_FIELD_INIT(BrewLogWidget, label_fermentDate   , lineEdit_fermentDate  , BrewLog, PropertyNames::BrewLog::fermentDate     ); No specialisation for QDateTimeEdit
   SMART_FIELD_INIT(BrewLogWidget, label_expectedOriginalGravity    , lcdnumber_expectedOriginalGravity   , BrewLog, PropertyNames::BrewLog::expectedOriginalGravity_sg   );
   SMART_FIELD_INIT(BrewLogWidget, label_forecastOriginalGravity    , lcdnumber_forecastOriginalGravity   , BrewLog, PropertyNames::BrewLog::forecastOriginalGravity_sg   );
   // TODO: Add forecast here
   SMART_FIELD_INIT(BrewLogWidget, label_computedBrewhouseEfficiency , lcdnumber_computedBrewhouseEfficiency , BrewLog, PropertyNames::BrewLog::computedBrewhouseEfficiency_pct, 2);
   SMART_FIELD_INIT(BrewLogWidget, label_expectedAlcoholByVolume    , lcdnumber_expectedAlcoholByVolume   , BrewLog, PropertyNames::BrewLog::expectedAlcoholByVolume_pct  , 2);
   SMART_FIELD_INIT(BrewLogWidget, label_forecastAlcoholByVolume    , lcdnumber_forecastAlcoholByVolume   , BrewLog, PropertyNames::BrewLog::forecastAlcoholByVolume_pct  , 2);
   SMART_FIELD_INIT(BrewLogWidget, label_computedAlcoholByVolume    , lcdnumber_computedAlcoholByVolume   , BrewLog, PropertyNames::BrewLog::computedAlcoholByVolume_pct  , 2);
   SMART_FIELD_INIT(BrewLogWidget, label_expectedAttenuation        , lcdnumber_expectedAttenuation       , BrewLog, PropertyNames::BrewLog::expectedAttenuation_pct      , 2);
   SMART_FIELD_INIT(BrewLogWidget, label_computedAttenuation        , lcdnumber_computedAttenuation       , BrewLog, PropertyNames::BrewLog::computedAttenuation_pct      , 2);
   SMART_FIELD_INIT(BrewLogWidget, label_batchNumber                , lineEdit_batchNumber                , BrewLog, PropertyNames::NamedEntity::name                     );

   BT_COMBO_BOX_INIT_EXT(MainWindow, comboBox_measuredWortClarity, Measurement::Qualitative::wortClarity, BrewLog, measuredWortClarity);

   connect(this->dateEdit_brewDate                   , &QDateTimeEdit::dateChanged , this, &BrewLogWidget::updateBrewDate                 );
   connect(this->lineEdit_batchNumber                , &SmartLineEdit::textModified, this, &BrewLogWidget::updateName                     );
   connect(this->lineEdit_measuredPreBoilGravity     , &SmartLineEdit::textModified, this, &BrewLogWidget::updateMeasuredPreBoilGravity_sg);
   connect(this->lineEdit_measuredPreBoilVolume      , &SmartLineEdit::textModified, this, &BrewLogWidget::updateMeasuredPreBoilVolume_l  );
   connect(this->lineEdit_measuredStrikeTemp         , &SmartLineEdit::textModified, this, &BrewLogWidget::updateMeasuredStrikeTemp_c     );
   connect(this->lineEdit_measuredMashFinalTemp      , &SmartLineEdit::textModified, this, &BrewLogWidget::updateMeasuredMashFinalTemp_c  );
   connect(this->lineEdit_measuredOriginalGravity    , &SmartLineEdit::textModified, this, &BrewLogWidget::updateOG                       );
   connect(this->lineEdit_measuredPostBoilVolume     , &SmartLineEdit::textModified, this, &BrewLogWidget::updateMeasuredPostBoilVolume_l );
   connect(this->lineEdit_measuredVolumeIntoFermentor, &SmartLineEdit::textModified, this, &BrewLogWidget::updateVolumeIntoFermentor_l    );
   connect(this->lineEdit_measuredTopUpPreFermentation, &SmartLineEdit::textModified, this, &BrewLogWidget::updateMeasuredTopUpPreFermentation_l);
   connect(this->lineEdit_measuredTopUpPreBoil       , &SmartLineEdit::textModified, this, &BrewLogWidget::updateMeasuredTopUpPreBoil_l        );
   connect(this->lineEdit_measuredPitchTemp          , &SmartLineEdit::textModified, this, &BrewLogWidget::updatePitchTemp_c              );
   // NB: activated() is only emitted when the user changes the selection, not when we call setValue() in showChanges()
   connect(this->comboBox_measuredWortClarity, QOverload<int>::of(&QComboBox::activated), this, &BrewLogWidget::updateMeasuredWortClarity);
   connect(this->lineEdit_measuredFinalGravity       , &SmartLineEdit::textModified, this, &BrewLogWidget::updateFG                       );
   connect(this->lineEdit_measuredFinalVolume        , &SmartLineEdit::textModified, this, &BrewLogWidget::updateFinalVolume_l            );
   connect(this->dateEdit_fermentDate                , &QDateTimeEdit::dateChanged , this, &BrewLogWidget::updateFermentDate              );
   connect(this->btTextEdit_brewLogs                 , &BtTextEdit::textModified   , this, &BrewLogWidget::updateNotes                    );

   // A few labels on this page need special handling, so I connect them here
   // instead of how we would normally do this.
   connect(this->label_expectedOriginalGravity, &SmartLabel::changedUnitsOrPrecision, this, &BrewLogWidget::updateExpectedOg);
   connect(this->label_forecastOriginalGravity, &SmartLabel::changedUnitsOrPrecision, this, &BrewLogWidget::updateForecastOg);

   this->setResultMessages();
   this->label_computedBrewhouseEfficiency->setToolTip(Recipe::explanationOfBrewhouseEfficiency());

   // I think this might work
   this->updateDateFormat();
   return;
}

BrewLogWidget::~BrewLogWidget() = default;

//.:TBD:. See comment in PitchDialog::updateProductionDate() for how we might re-implement per-field date format
// selection
void BrewLogWidget::changeEvent(QEvent * event) {
   if (event->type() == QEvent::LanguageChange) {
      // Note that the date edit display formats are marked notr in the .ui file, so this won't reset them
      this->retranslateUi(this);
      this->setResultMessages();
      this->label_computedBrewhouseEfficiency->setToolTip(Recipe::explanationOfBrewhouseEfficiency());
      this->updateBrewhouseEfficiency();
   }
   this->QWidget::changeEvent(event);
   return;
}

void BrewLogWidget::setResultMessages() {
   // The default messages are about whether something is in range for the style, which isn't what we are showing here
   for (SmartDigitWidget * smartDigitWidget : this->findChildren<SmartDigitWidget *>()) {
      smartDigitWidget->setMessages(tr("Lower than expected."), tr("As expected."), tr("Higher than expected."));
   }
   return;
}

void BrewLogWidget::updateDateFormat() {
   auto const dateFormat = Localization::getDateFormat();
   QString const format = Localization::numericToStringDateFormat(dateFormat);
   this->dateEdit_brewDate   ->setDisplayFormat(format);
   this->dateEdit_fermentDate->setDisplayFormat(format);
   return;
}

void BrewLogWidget::updateExpectedOg() {
   updateSgField(*this->label_expectedOriginalGravity,
                 *this->lcdnumber_expectedOriginalGravity,
                 this->m_brewLog->expectedOriginalGravity_sg(),
                 this->m_brewLog->expectedOriginalGravity_sg());
   return;
}

void BrewLogWidget::updateForecastOg() {
   updateSgField(*this->label_forecastOriginalGravity,
                 *this->lcdnumber_forecastOriginalGravity,
                 this->m_brewLog->forecastOriginalGravity_sg(),
                 this->m_brewLog->expectedOriginalGravity_sg());
   return;
}

void BrewLogWidget::updateBrewhouseEfficiency() {
   if (!this->m_brewLog) {
      return;
   }
   if (this->m_brewLog->isBrewhouseEfficiencyMeaningful()) {
      showResult(*this->lcdnumber_computedBrewhouseEfficiency,
                 this->m_brewLog->computedBrewhouseEfficiency_pct(),
                 this->m_brewLog->expectedBrewhouseEfficiency_pct());
   } else {
      this->lcdnumber_computedBrewhouseEfficiency->setRawText(tr("N/A"));
      this->lcdnumber_computedBrewhouseEfficiency->setConstantColor(SmartDigitWidget::ColorType::Black);
      // This has to be last, as the functions above can clear the tooltip
      this->lcdnumber_computedBrewhouseEfficiency->setToolTip(BrewLog::explanationOfNoBrewhouseEfficiency());
   }
   return;
}

void BrewLogWidget::setBrewLog(BrewLog* bNote) {
   qDebug() << Q_FUNC_INFO << "BrewLog:" << bNote;

   if (this->m_brewLog) {
      disconnect(this->m_brewLog, nullptr, this, nullptr);
   }

   this->m_brewLog = bNote;
   if (bNote) {
      connect(this->m_brewLog, &NamedEntity::changed, this, &BrewLogWidget::changed);

      this->showChanges();
   }
   return;
}

BrewLog * BrewLogWidget::brewLog() const {
   return this->m_brewLog;
}

void BrewLogWidget::updateBrewDate(QDate const & datetime)    { if (this->m_brewLog) { this->m_brewLog->setBrewDate                  (datetime);                                                                 } return; }
void BrewLogWidget::updateName()                              { if (this->m_brewLog) { this->m_brewLog->setName                      (this->lineEdit_batchNumber->text()                 );                      } return; }
void BrewLogWidget::updateMeasuredPreBoilGravity_sg()         { if (this->m_brewLog) { this->m_brewLog->setMeasuredPreBoilGravity_sg (this->lineEdit_measuredPreBoilGravity     ->getNonOptCanonicalQty());                } return; }
void BrewLogWidget::updateMeasuredPreBoilVolume_l()           { if (this->m_brewLog) { this->m_brewLog->setMeasuredPreBoilVolume_l   (this->lineEdit_measuredPreBoilVolume      ->getNonOptCanonicalQty());                      } return; }
void BrewLogWidget::updateMeasuredStrikeTemp_c()              { if (this->m_brewLog) { this->m_brewLog->setMeasuredStrikeTemp_c      (this->lineEdit_measuredStrikeTemp         ->getNonOptCanonicalQty());                      } return; }
void BrewLogWidget::updateMeasuredMashFinalTemp_c()           { if (this->m_brewLog) { this->m_brewLog->setMeasuredMashFinalTemp_c   (this->lineEdit_measuredMashFinalTemp      ->getNonOptCanonicalQty());                      } return; }
void BrewLogWidget::updateOG()                                { if (this->m_brewLog) { this->m_brewLog->setMeasuredOriginalGravity_sg(this->lineEdit_measuredOriginalGravity    ->getNonOptCanonicalQty());                      } return; }
void BrewLogWidget::updateMeasuredPostBoilVolume_l()          { if (this->m_brewLog) { this->m_brewLog->setMeasuredPostBoilVolume_l  (this->lineEdit_measuredPostBoilVolume     ->getNonOptCanonicalQty()); this->showChanges(); } return; }
void BrewLogWidget::updateVolumeIntoFermentor_l()             { if (this->m_brewLog) { this->m_brewLog->setMeasuredVolumeIntoFv_l    (this->lineEdit_measuredVolumeIntoFermentor->getNonOptCanonicalQty()); this->showChanges(); } return; }
void BrewLogWidget::updateMeasuredTopUpPreFermentation_l()    { if (this->m_brewLog) { this->m_brewLog->setMeasuredTopUpPreFermentation_l(this->lineEdit_measuredTopUpPreFermentation->getOptCanonicalQty()); } return; }
void BrewLogWidget::updateMeasuredTopUpPreBoil_l()            { if (this->m_brewLog) { this->m_brewLog->setMeasuredTopUpPreBoil_l        (this->lineEdit_measuredTopUpPreBoil        ->getOptCanonicalQty()); } return; }
void BrewLogWidget::updateMeasuredWortClarity()               { if (this->m_brewLog) { this->m_brewLog->setMeasuredWortClarity       (this->comboBox_measuredWortClarity->getOptValue<Measurement::Qualitative::WortClarity>());                    } return; }
void BrewLogWidget::updatePitchTemp_c()                       { if (this->m_brewLog) { this->m_brewLog->setMeasuredPitchTemp_c       (this->lineEdit_measuredPitchTemp          ->getNonOptCanonicalQty()); this->showChanges(); } return; }
void BrewLogWidget::updateFG()                                { if (this->m_brewLog) { this->m_brewLog->setMeasuredFinalGravity_sg   (this->lineEdit_measuredFinalGravity       ->getNonOptCanonicalQty()); this->showChanges(); } return; }
void BrewLogWidget::updateFinalVolume_l()                     { if (this->m_brewLog) { this->m_brewLog->setMeasuredFinalVolume_l     (this->lineEdit_measuredFinalVolume        ->getNonOptCanonicalQty());                      } return; }
void BrewLogWidget::updateFermentDate(QDate const & datetime) { if (this->m_brewLog) { this->m_brewLog->setFermentDate               (datetime);                                                                 } return; }
void BrewLogWidget::updateNotes()                             { if (this->m_brewLog) { this->m_brewLog->setNotes                     (this->btTextEdit_brewLogs->toPlainText() );                                } return; }

void BrewLogWidget::changed([[maybe_unused]] QMetaProperty prop,
                            [[maybe_unused]] QVariant val) {
   if (this->sender() != this->m_brewLog) {
      return;
   }

   this->showChanges();
   return;
}

void BrewLogWidget::showChanges([[maybe_unused]] QString field) {
   if (!this->m_brewLog) {
      return;
   }

   this->dateEdit_brewDate                   ->setDate     (m_brewLog->brewDate                  ());
   this->lineEdit_batchNumber                ->setText     (m_brewLog->name                      ());
   this->lineEdit_measuredPreBoilGravity     ->setQuantity (m_brewLog->measuredPreBoilGravity_sg ());
   this->lineEdit_measuredPreBoilVolume      ->setQuantity (m_brewLog->measuredPreBoilVolume_l   ());
   this->lineEdit_measuredStrikeTemp         ->setQuantity (m_brewLog->measuredStrikeTemp_c      ());
   this->lineEdit_measuredMashFinalTemp      ->setQuantity (m_brewLog->measuredMashFinalTemp_c   ());
   this->lineEdit_measuredOriginalGravity    ->setQuantity (m_brewLog->measuredOriginalGravity_sg());
   this->lineEdit_measuredPostBoilVolume     ->setQuantity (m_brewLog->measuredPostBoilVolume_l  ());
   this->lineEdit_measuredVolumeIntoFermentor->setQuantity (m_brewLog->measuredVolumeIntoFv_l    ());
   this->lineEdit_measuredTopUpPreFermentation->setQuantity (m_brewLog->measuredTopUpPreFermentation_l());
   this->lineEdit_measuredTopUpPreBoil        ->setQuantity (m_brewLog->measuredTopUpPreBoil_l        ());
   this->lineEdit_measuredPitchTemp          ->setQuantity (m_brewLog->measuredPitchTemp_c       ());
   this->comboBox_measuredWortClarity        ->setValue    (m_brewLog->measuredWortClarity       ());
   this->lineEdit_measuredFinalGravity       ->setQuantity (m_brewLog->measuredFinalGravity_sg   ());
   this->lineEdit_measuredFinalVolume        ->setQuantity (m_brewLog->measuredFinalVolume_l     ());
   this->dateEdit_fermentDate                ->setDate     (m_brewLog->fermentDate               ());
   this->btTextEdit_brewLogs                 ->setPlainText(m_brewLog->notes                     ());

   //
   // Now with the calculated stuff.  Where we are showing what was expected, it's always green, to show what the other
   // values are being compared with.
   //
   this->updateExpectedOg();
   this->updateForecastOg();
   this->updateBrewhouseEfficiency();

   double const expectedAbv_pct         = this->m_brewLog->expectedAlcoholByVolume_pct();
   double const expectedAttenuation_pct = this->m_brewLog->expectedAttenuation_pct();
   showResult(*this->lcdnumber_expectedAlcoholByVolume, expectedAbv_pct                               , expectedAbv_pct        );
   showResult(*this->lcdnumber_forecastAlcoholByVolume, this->m_brewLog->forecastAlcoholByVolume_pct(), expectedAbv_pct        );
   showResult(*this->lcdnumber_computedAlcoholByVolume, this->m_brewLog->computedAlcoholByVolume_pct(), expectedAbv_pct        );
   showResult(*this->lcdnumber_expectedAttenuation    , expectedAttenuation_pct                       , expectedAttenuation_pct);
   showResult(*this->lcdnumber_computedAttenuation    , this->m_brewLog->computedAttenuation_pct()    , expectedAttenuation_pct);
   return;
}

void BrewLogWidget::focusOutEvent([[maybe_unused]] QFocusEvent * e) {
   return;
}