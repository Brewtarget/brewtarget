/*======================================================================================================================
 * unitTests/ToolTests.cpp is part of Brewken, and is copyright the following authors 2026:
 *   • Matt Young <mfsy@yahoo.com>
 *
 * Brewken is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
 * version.
 *
 * Brewken is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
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
