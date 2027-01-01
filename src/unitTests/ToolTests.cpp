/*======================================================================================================================
 * unitTests/ToolTests.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "unitTests/ToolTests.h"

#include <QAbstractButton>
#include <QLabel>
#include <QString>
#include <QtTest/QtTest>

#include "calculations/Algorithms.h"
#include "calculations/OgCorrection.h"
#include "Localization.h"
#include "tools/AlcoholTool.h"
#include "tools/StrikeWaterDialog.h"
#include "unitTests/TestData.h"
#include "unitTests/TestRegistry.h"
#include "widgets/SmartLineEdit.h"

REGISTER_TEST_CLASS(ToolTests)

ToolTests::ToolTests() = default;

ToolTests::~ToolTests() = default;

namespace {
   //! \brief Put a number and unit in a field, as if the user had typed them (so using the locale's decimal separator)
   void enter(SmartLineEdit & field, double const value, QString const & unit) {
      field.setText(QString{"%1 %2"}.arg(Localization::getLocale().toString(value, 'f', 3), unit));
      return;
   }
}

void ToolTests::testMashInfusion() {
   StrikeWaterDialog dialog;
   enter(*dialog.mashVolVal      , 15.0, "L" );
   enter(*dialog.grainWeightVal  ,  5.0, "kg");
   enter(*dialog.actualMashVal   , 50.0, "C" );
   enter(*dialog.targetMashInfVal, 54.0, "C" );
   enter(*dialog.infusionWaterVal, 90.0, "C" );
   dialog.calculate();
   // (54 - 50) × (0.41 × 5 + 15) ÷ (90 - 54)
   QVERIFY(UnitTests::fuzzyComp(dialog.mashResultTxt->getNonOptCanonicalQty(), 1.894, 0.001));

   //
   // 54°C is exactly 129.2°F, but, because of rounding errors, the conversion does not give exactly 54.0.  We used to
   // divide by the (tiny) difference, giving an answer of around 10¹⁶ liters.
   //
   enter(*dialog.infusionWaterVal, 129.2, "F");
   QVERIFY(dialog.infusionWaterVal->getNonOptCanonicalQty() != dialog.targetMashInfVal->getNonOptCanonicalQty());
   dialog.calculate();
   QVERIFY(!dialog.mashResultTxt->isBlank());
   QCOMPARE(dialog.mashResultTxt->getNonOptCanonicalQty(), 0.0);
   return;
}

void ToolTests::testAlcoholToolZeroCelsius() {
   AlcoholTool tool;
   auto * const input_og                      = tool.findChild<SmartLineEdit   *>("input_og"                     );
   auto * const input_og_temperature          = tool.findChild<SmartLineEdit   *>("input_og_temperature"         );
   auto * const input_calibration_temperature = tool.findChild<SmartLineEdit   *>("input_calibration_temperature");
   auto * const corrected_og                  = tool.findChild<QLabel          *>("corrected_og"                 );
   auto * const enableAdvancedInputs          = tool.findChild<QAbstractButton *>("enableAdvancedInputs"         );
   QVERIFY(input_og && input_og_temperature && input_calibration_temperature && corrected_og && enableAdvancedInputs);

   enableAdvancedInputs->setChecked(true);
   enter(*input_og                     ,  1.050, "sg");
   enter(*input_calibration_temperature, 20.0  , "C" );

   // Blank means we can't do the correction.  (Losing focus should not change this.)
   input_og_temperature->setText("");
   emit input_og_temperature->editingFinished();
   QVERIFY(input_og_temperature->isBlank());
   tool.calculate();
   QVERIFY(corrected_og->text().startsWith("?"));

   // Same for something we can't read as a number
   input_og_temperature->setText("abc");
   tool.calculate();
   QVERIFY(corrected_og->text().startsWith("?"));

   // But 0°C is a valid temperature.  Wort is denser when cold, so the corrected reading is lower than the original one.
   enter(*input_og_temperature, 0.0, "C");
   tool.calculate();
   QVERIFY(!corrected_og->text().startsWith("?"));
   bool ok = false;
   double const corrected_sg = Localization::toDouble(corrected_og->text().remove(" sg"), &ok);
   QVERIFY(ok);
   QVERIFY(corrected_sg > 1.045);
   QVERIFY(corrected_sg < 1.050);
   return;
}

void ToolTests::testOgCorrection() {
   using Algorithms::WortComposition;
   double constexpr tolerance_sg = 0.00005;
   auto fuzzyComp = UnitTests::fuzzyComp;

   //
   // Full boil, with nothing lost.  Here we can check the amount of sugar against the usual rule of thumb: 1 lb of sugar in
   // 1 US gallon gives 46 gravity points, which is 384 points for 1 kg in 1 L.  (We used to treat the 46 as if it were for
   // 1 kg in 10 L, and also use the pre-boil volume instead of the final one.)
   //
   OgCorrection::Inputs inputs{
      .preBoilGravity_sg = WortComposition::fromSgAndVolume(1.040, 20.0).withWaterAdded(4.0).sg(),
      .preBoilVolume_l   = 24.0,
      .boilOff_l         =  4.0,
      .targetOg_sg       = 1.050
   };
   auto prediction = OgCorrection::predict(inputs);
   QVERIFY(prediction.has_value());
   QVERIFY(fuzzyComp(prediction->og_sg              ,  1.040, 0.0001));
   QVERIFY(fuzzyComp(prediction->endOfBoilGravity_sg,  1.040, 0.0001));
   QVERIFY(fuzzyComp(prediction->batchSize_l        , 20.0  , 0.0001));

   auto sugar = OgCorrection::addSugar(inputs);
   QVERIFY(sugar.has_value());
   QVERIFY(fuzzyComp(sugar->prediction.og_sg, 1.050, tolerance_sg));
   // The sugar also adds about 0.3 L, which is why there needs to be slightly more of it
   QVERIFY(fuzzyComp(sugar->amount, 10.0 * sugar->prediction.batchSize_l / 384.0, 0.05));
   QVERIFY(sugar->prediction.batchSize_l > 20.2);
   QVERIFY(sugar->prediction.batchSize_l < 20.6);

   auto boil = OgCorrection::changeBoilVolume(inputs);
   QVERIFY(boil.has_value());
   QVERIFY(fuzzyComp(boil->amount, WortComposition::fromSgAndVolume(1.040, 20.0).waterToAddForSg_l(1.050), 0.02));
   QVERIFY(fuzzyComp(boil->prediction.og_sg, 1.050, tolerance_sg));

   // There's no top-up water to take away
   QVERIFY(!OgCorrection::changeTopUpPreFermentation(inputs));

   //
   // Partial boil: 14 L -> 11 L, 1 L of which gets left in the kettle, and then 10 L water added.  Gravity is too low.
   //
   inputs = OgCorrection::Inputs{
      .preBoilGravity_sg      = 1.070,
      .preBoilVolume_l        = 14.0,
      .boilOff_l              =  3.0,
      .kettleLoss_l           =  1.0,
      .topUpPreFermentation_l = 10.0,
      .targetOg_sg            =  1.048
   };
   prediction = OgCorrection::predict(inputs);
   QVERIFY(prediction.has_value());
   double const endOfBoil_sg = WortComposition::fromSgAndVolume(1.070, 14.0).withWaterAdded(-3.0).sg();
   QVERIFY(fuzzyComp(prediction->endOfBoilGravity_sg, endOfBoil_sg, 0.0003));
   QVERIFY(fuzzyComp(prediction->og_sg,
                     WortComposition::fromSgAndVolume(endOfBoil_sg, 10.0).withWaterAdded(10.0).sg(),
                     0.0003));
   QVERIFY(fuzzyComp(prediction->batchSize_l, 20.0, 0.0001));
   QVERIFY(prediction->og_sg < 1.047);

   // Every remedy should work if we feed it back in
   boil = OgCorrection::changeBoilVolume(inputs);
   QVERIFY(boil.has_value());
   QVERIFY(boil->amount < 0.0);
   {
      OgCorrection::Inputs corrected = inputs;
      corrected.boilOff_l -= boil->amount;
      QVERIFY(fuzzyComp(OgCorrection::predict(corrected)->og_sg, 1.048, tolerance_sg));
      QVERIFY(fuzzyComp(OgCorrection::predict(corrected)->batchSize_l, boil->prediction.batchSize_l, 0.0001));
      QVERIFY(boil->prediction.endOfBoilGravity_sg > prediction->endOfBoilGravity_sg);
   }
   auto topUp = OgCorrection::changeTopUpPreFermentation(inputs);
   QVERIFY(topUp.has_value());
   QVERIFY(topUp->amount > 0.0);
   QVERIFY(topUp->amount < 10.0);
   {
      OgCorrection::Inputs corrected = inputs;
      corrected.topUpPreFermentation_l = topUp->amount;
      QVERIFY(fuzzyComp(OgCorrection::predict(corrected)->og_sg, 1.048, tolerance_sg));
   }
   sugar = OgCorrection::addSugar(inputs);
   QVERIFY(sugar.has_value());
   QVERIFY(fuzzyComp(sugar->prediction.og_sg, 1.048, tolerance_sg));

   // Same if gravity is too high, in which case there's no point adding sugar
   inputs.targetOg_sg = 1.040;
   boil  = OgCorrection::changeBoilVolume(inputs);
   topUp = OgCorrection::changeTopUpPreFermentation(inputs);
   QVERIFY(boil.has_value());
   QVERIFY(topUp.has_value());
   QVERIFY(boil->amount > 0.0);
   QVERIFY(topUp->amount > 10.0);
   QVERIFY(fuzzyComp(boil->prediction.og_sg, 1.040, tolerance_sg));
   QVERIFY(fuzzyComp(topUp->prediction.og_sg, 1.040, tolerance_sg));
   QVERIFY(!OgCorrection::addSugar(inputs));

   // If the wort is weak enough, neither using no top-up water nor boiling harder will be enough
   inputs.targetOg_sg = 1.200;
   QVERIFY(!OgCorrection::changeTopUpPreFermentation(inputs));
   QVERIFY(!OgCorrection::changeBoilVolume(inputs));

   // Nothing left after the boil
   inputs.preBoilVolume_l = 3.5;
   QVERIFY(!OgCorrection::predict(inputs));
   QVERIFY(!OgCorrection::changeBoilVolume(inputs));
   QVERIFY(!OgCorrection::addSugar(inputs));
   return;
}
