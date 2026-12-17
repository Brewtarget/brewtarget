/*======================================================================================================================
 * unitTests/MeasurementTests.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Rodrigo F Andreoli <rodrigoandriollo@gmail.com>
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
#include "unitTests/MeasurementTests.h"

#include <cmath>
#include <utility>
#include <vector>

#include <QCoreApplication>
#include <QDebug>
#include <QString>
#include <QTextStream>
#include <QTranslator>
#include <QtTest/QtTest>
#include <QVector>
#include <QWidget>

#include "calculations/Algorithms.h"
#include "calculations/Priming.h"
#include "measurement/PhysicalConstants.h"
#include "calculations/RefractometerMethods.h"
#include "Localization.h"
#include "measurement/CurrencyAmount.h"
#include "measurement/Measurement.h"
#include "measurement/NonPhysicalQuantity.h"
#include "measurement/Unit.h"
#include "measurement/UnitSystem.h"
#include "model/BrewLog.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Recipe.h"
#include "unitTests/TestData.h"
#include "unitTests/TestRegistry.h"
#include "utils/TypeInfo.h"
#include "widgets/SmartAmounts.h"
#include "widgets/SmartLabel.h"
#include "widgets/SmartLineEdit.h"
#include "widgets/UnitAndScalePopUpMenu.h"

REGISTER_TEST_CLASS(MeasurementTests)

namespace {
   using UnitTests::fuzzyComp;

   /**
    * \brief Minimal stand-in for an editor with a percentage field, for \c testPercentageDecimalPlaces.  (We need the
    *        member names for SMART_FIELD_INIT_FS.)
    */
   class PercentageTestWidget : public QWidget {
   public:
      PercentageTestWidget() :
         QWidget{},
         label_percentage   {new SmartLabel   {this}},
         lineEdit_percentage{new SmartLineEdit{this}} {
         SMART_FIELD_INIT_FS(PercentageTestWidget, label_percentage, lineEdit_percentage, double, NonPhysicalQuantity::Percentage);
         return;
      }

      SmartLabel    * label_percentage;
      SmartLineEdit * lineEdit_percentage;
   };

   struct SgBrixEquivalance {
      double sg;
      double brix;
      double errorMarginSgToBrix;
      double errorMarginBrixToSg;
   };

   //
   // We test conversion in both directions Brix -> SG and SG -> Brix.  As commented elsewhere, I don't think many
   // brewers use Brix.  We need Brix -> SG at least to be able to read any BeerJSON file that uses Brix.  I think our
   // method (of interpolating the USDA published data) is likely more accurate than the best-fit cubic equation that
   // most folks use.  However, for now, we're just testing here that our method is not hugely different than those
   // used to generate tables on popular homebrew sites.
   //
   QVector<SgBrixEquivalance> const sgBrixEquivalances {
      //
      // With a few exceptions, the data below come from
      // https://winning-homebrew.com/wp-content/uploads/2021/03/sgtobrix_conv_table.pdf (linked to from
      // https://winning-homebrew.com/specific-gravity-to-brix.html).  It's not clear exactly how those figures were
      // obtained, so it's not necessarily an error if we get slightly different results.  Still, it would be surprising
      // if we were a long way adrift from these numbers.
      //

      //                Error Margins
      // SG    Brix   SG->Brix  Brix->SG
      {1.00156,  0.4, 0.00001, 0.00001},
      {0.990, -2.564,  0.001,   0.00001},  // ===========================================================================
      {0.991, -2.308,  0.001,   0.00001},  //
      {0.992, -2.051,  0.001,   0.00001},  // For SG < 1.0, there is no sugar, but fermented beer has a negative
      {0.993, -1.795,  0.001,   0.00001},  // "apparent extract", so we extrapolate linearly from the start of the
      {0.994, -1.538,  0.001,   0.00001},  // sucrose conversion table, at 0.2564°Bx per gravity point.  (These
      {0.995, -1.282,  0.001,   0.00001},  // expected values come from that, rather than from the source of the
      {0.996, -1.026,  0.001,   0.00001},  // other values.)
      {0.997, -0.769,  0.001,   0.00001},  //
      {0.998, -0.513,  0.001,   0.00001},  //
      {0.999, -0.256,  0.001,   0.00001},  // ===========================================================================
      {1.000,  0.00,  0.005,    0.0002},
      {1.001,  0.26,  0.010,    0.0002},
      {1.002,  0.51,  0.010,    0.0002},
      {1.003,  0.77,  0.010,    0.0002},
      {1.004,  1.03,  0.010,    0.0002},
      {1.005,  1.28,  0.010,    0.0002},
      {1.006,  1.54,  0.010,    0.0002},
      {1.007,  1.80,  0.010,    0.0002},
      {1.008,  2.05,  0.010,    0.0002},
      {1.009,  2.31,  0.010,    0.0002},
      {1.010,  2.56,  0.010,    0.0002},
      {1.011,  2.81,  0.010,    0.0002},
      {1.012,  3.07,  0.010,    0.0002},
      {1.013,  3.32,  0.010,    0.0002},
      {1.014,  3.57,  0.010,    0.0002},
      {1.015,  3.82,  0.010,    0.0002},
      {1.016,  4.08,  0.010,    0.0002},
      {1.017,  4.33,  0.010,    0.0002},
      {1.018,  4.58,  0.010,    0.0002},
      {1.019,  4.83,  0.010,    0.0002},
      {1.020,  5.08,  0.010,    0.0002},
      {1.021,  5.33,  0.010,    0.0002},
      {1.022,  5.57,  0.020,    0.0002},
      {1.023,  5.82,  0.020,    0.0002},
      {1.024,  6.07,  0.020,    0.0002},
      {1.025,  6.32,  0.020,    0.0002},
      {1.026,  6.57,  0.020,    0.0002},
      {1.027,  6.81,  0.020,    0.0002},
      {1.028,  7.06,  0.020,    0.0002},
      {1.029,  7.30,  0.020,    0.0002},
      {1.030,  7.55,  0.020,    0.0002},
      {1.031,  7.80,  0.020,    0.0002},
      {1.032,  8.04,  0.020,    0.0002},
      {1.033,  8.28,  0.020,    0.0002},
      {1.034,  8.53,  0.020,    0.0002},
      {1.035,  8.77,  0.020,    0.0002},
      {1.036,  9.01,  0.020,    0.0002},
      {1.037,  9.26,  0.020,    0.0002},
      {1.038,  9.50,  0.020,    0.0002},
      {1.039,  9.74,  0.020,    0.0002},
      {1.040,  9.98,  0.020,    0.0002},
      {1.041, 10.22,  0.020,    0.0002},
      {1.042, 10.46,  0.020,    0.0002},
      {1.043, 10.70,  0.020,    0.0002},
      {1.044, 10.94,  0.020,    0.0002},
      {1.045, 11.18,  0.020,    0.0002},
      {1.046, 11.42,  0.020,    0.0002},
      {1.047, 11.66,  0.020,    0.0002},
      {1.048, 11.90,  0.020,    0.0002},
      {1.049, 12.14,  0.020,    0.0002},
      {1.050, 12.37,  0.030,    0.0002},
      {1.051, 12.61,  0.030,    0.0002},
      {1.052, 12.85,  0.030,    0.0002},
      {1.053, 13.08,  0.030,    0.0002},
      {1.054, 13.32,  0.030,    0.0002},
      {1.055, 13.55,  0.030,    0.0002},
      {1.056, 13.79,  0.030,    0.0002},
      {1.057, 14.02,  0.030,    0.0002},
      {1.058, 14.26,  0.030,    0.0002},
      {1.059, 14.49,  0.030,    0.0002},
      {1.060, 14.72,  0.030,    0.0002},
      {1.061, 14.96,  0.030,    0.0002},
      {1.062, 15.19,  0.030,    0.0002},
      {1.063, 15.42,  0.030,    0.0002},
      {1.064, 15.65,  0.030,    0.0002},
      {1.065, 15.88,  0.030,    0.0002},
      {1.066, 16.11,  0.030,    0.0002},
      {1.067, 16.34,  0.030,    0.0002},
      {1.068, 16.57,  0.030,    0.0002},
      {1.069, 16.80,  0.030,    0.0002},
      {1.070, 17.03,  0.030,    0.0002},
      {1.071, 17.26,  0.030,    0.0002},
      {1.072, 17.49,  0.030,    0.0002},
      {1.073, 17.72,  0.030,    0.0002},
      {1.074, 17.95,  0.030,    0.0002},
      {1.075, 18.18,  0.030,    0.0002},
      {1.076, 18.40,  0.030,    0.0002},
      {1.077, 18.63,  0.030,    0.0002},
      {1.078, 18.86,  0.030,    0.0002},
      {1.079, 19.08,  0.030,    0.0002},
      {1.080, 19.31,  0.030,    0.0002},
      {1.081, 19.53,  0.030,    0.0002},
      {1.082, 19.76,  0.030,    0.0002},
      {1.083, 19.98,  0.030,    0.0002},
      {1.084, 20.21,  0.030,    0.0002},
      {1.085, 20.43,  0.030,    0.0002},
      {1.086, 20.65,  0.030,    0.0002},
      {1.087, 20.88,  0.030,    0.0002},
      {1.088, 21.10,  0.030,    0.0002},
      {1.089, 21.32,  0.030,    0.0002},
      {1.090, 21.54,  0.032,    0.0002},  // <- Wider difference on SG->Brix
      {1.091, 21.77,  0.030,    0.0002},
      {1.092, 21.99,  0.030,    0.0002},
      {1.093, 22.21,  0.030,    0.0002},
      {1.094, 22.43,  0.030,    0.0002},
      {1.095, 22.65,  0.030,    0.0002},
      {1.096, 22.87,  0.030,    0.0002},
      {1.097, 23.09,  0.030,    0.0002},
      {1.098, 23.31,  0.030,    0.0002},
      {1.099, 23.53,  0.030,    0.0002},
      {1.100, 23.75,  0.030,    0.0002},
      {1.101, 23.96,  0.035,    0.0002},
      {1.102, 24.18,  0.035,    0.0002},
      {1.103, 24.40,  0.035,    0.0002},
      {1.104, 24.62,  0.035,    0.0002},
      {1.105, 24.83,  0.035,    0.0002},
      {1.106, 25.05,  0.035,    0.0002},
      {1.107, 25.27,  0.035,    0.0002},
      {1.108, 25.48,  0.035,    0.0002},
      {1.109, 25.70,  0.035,    0.0002},
      {1.110, 25.91,  0.035,    0.0002},
      {1.111, 26.13,  0.035,    0.0002},
      {1.112, 26.34,  0.035,    0.0002},
      {1.113, 26.56,  0.035,    0.0002},
      {1.114, 26.77,  0.035,    0.0002},
      {1.115, 26.98,  0.035,    0.0002},
      {1.116, 27.20,  0.035,    0.0002},
      {1.117, 27.41,  0.035,    0.0002},
      {1.118, 27.62,  0.035,    0.0002},
      {1.119, 27.83,  0.036,    0.0002},  // <- Wider difference on SG->Brix
      {1.120, 28.05,  0.035,    0.0002},
      {1.121, 28.26,  0.035,    0.0002},
      {1.122, 28.47,  0.035,    0.0002},
      {1.123, 28.68,  0.035,    0.0002},
      {1.124, 28.89,  0.035,    0.0002},
      {1.125, 29.10,  0.035,    0.0002},
      {1.126, 29.31,  0.035,    0.0002},
      {1.127, 29.52,  0.035,    0.0002},
      {1.128, 29.73,  0.035,    0.0002},
      {1.129, 29.94,  0.035,    0.0002},
      {1.130, 30.15,  0.035,    0.0002},
   };
}

class MeasurementTests::impl {
public:
   impl() = default;
   ~impl() = default;
};

MeasurementTests::MeasurementTests() : UnitTests::TestClassBase(), pimpl{std::make_unique<impl>()} {
   return;
}

MeasurementTests::~MeasurementTests() = default;

void MeasurementTests::testUnitConversions() {
   //
   // Originally, some of these tests assumed '.' is the decimal separator and ',' is the digit group separator.  This
   // meant they would fail on locales where this is not the case.  Plan A was just to force the locale to be one that
   // makes the tests work (because we are testing conversions rather than number parsing, eg via:
   //    QLocale::setDefault(QLocale::C);
   // However, this didn't seem to have any effect on a French locale Windows.
   // So Plan B is to construct test data based on the current locale settings.
   //
   QString const decimalSeparator   = Localization::getLocale().decimalPoint();
   QString const thousandsSeparator = Localization::getLocale().groupSeparator();
   qDebug() <<
      Q_FUNC_INFO << "Decimal separator is " << decimalSeparator << " | Thousands separator is " << thousandsSeparator;
   QString testInput{};
   QTextStream testInputAsStream{&testInput};
   // "5.500 gal"
   testInput.clear();
   testInputAsStream << "5" << decimalSeparator << "500 gal";
   QVERIFY2(fuzzyComp(Measurement::UnitSystems::volume_UsCustomary.qstringToSI(testInput, // "5.500 gal"
                                                                               Measurement::Units::liters).quantity,
                      20.820,
                      0.001),
            "Unit conversion error (US gallons to Litres v1)");
   // "5.500"
   testInput.clear();
   testInputAsStream << "5" << decimalSeparator << "500";
   QVERIFY2(fuzzyComp(Measurement::UnitSystems::volume_UsCustomary.qstringToSI(testInput, // "5.500"
                                                                               Measurement::Units::us_gallons).quantity,
                      20.820,
                      0.001),
            "Unit conversion error (US gallons to Litres v2)");
   // "5.500 gal"
   // This is an ambiguous case where the units could be US gallons or Imperial gallons.  At the moment, we say either
   // interpretation is valid (in the absence of any other context).
   // 5.5 US gallons       ≈ 20.820 litres
   // 5.5 Imperial gallons ≈ 25.004 litres
   testInput.clear();
   testInputAsStream << "5" << decimalSeparator << "500 gal";
   auto converted = Measurement::qStringToSI(testInput, // "5.500 gal"
                                             Measurement::PhysicalQuantity::Volume);
   qDebug() << Q_FUNC_INFO << testInput << "converted to" << converted;
   QVERIFY2(fuzzyComp(converted.quantity, 20.820, 0.001) ||
            fuzzyComp(converted.quantity, 25.004, 0.001),
            "Unit conversion error (US or Imperial gallons to Litres v3)");
   // "9.994 P"
   testInput.clear();
   testInputAsStream << "9" << decimalSeparator << "994 P";
   QVERIFY2(fuzzyComp(Measurement::UnitSystems::density_Plato.qstringToSI(testInput, // "9.994 P"
                                                                          Measurement::Units::specificGravity).quantity,
                      1.040,
                      0.001),
            "Unit conversion error (Plato to SG)");
   // "1,083 ebc"
   testInput.clear();
   testInputAsStream << "1" << thousandsSeparator << "083 ebc";
   QVERIFY2(
      fuzzyComp(Measurement::UnitSystems::color_StandardReferenceMethod.qstringToSI(testInput, // "1,083 ebc"
                                                                                    Measurement::Units::srm).quantity,
                550,
                1),
      "Unit conversion error (EBC to SRM)"
   );

   // Plurals parse as the same unit.  Display selects the plural after rounding. The seconds symbol stays "s".
   // Automatic display uses hours from two hours up and keeps long durations in days.
   auto const & time = Measurement::UnitSystems::time_CoordinatedUniversalTime;
   constexpr double day_mins = 24.0 * 60.0;
   constexpr double week_mins = 7.0 * day_mins;
   QVERIFY2(fuzzyComp(time.qstringToSI("1 min"  , Measurement::Units::minutes).quantity, 1.0      , 0.001),
            "1 min should be 1 minute");
   QVERIFY2(fuzzyComp(time.qstringToSI("1 mins" , Measurement::Units::minutes).quantity, 1.0      , 0.001),
            "1 mins should be 1 minute");
   QVERIFY2(fuzzyComp(time.qstringToSI("1 hr"   , Measurement::Units::minutes).quantity, 60.0     , 0.001),
            "1 hr should be 60 minutes");
   QVERIFY2(fuzzyComp(time.qstringToSI("2 hrs"  , Measurement::Units::minutes).quantity, 120.0    , 0.001),
            "2 hrs should be 120 minutes");
   QVERIFY2(fuzzyComp(time.qstringToSI("1 day"  , Measurement::Units::minutes).quantity, day_mins , 0.001),
            "1 day should be 1440 minutes");
   QVERIFY2(fuzzyComp(time.qstringToSI("1 days" , Measurement::Units::minutes).quantity, day_mins , 0.001),
            "1 days should be 1440 minutes");
   QVERIFY2(fuzzyComp(time.qstringToSI("1 week" , Measurement::Units::minutes).quantity, week_mins, 0.001),
            "1 week should be 10080 minutes");
   QVERIFY2(fuzzyComp(time.qstringToSI("1 weeks", Measurement::Units::minutes).quantity, week_mins, 0.001),
            "1 weeks should be 10080 minutes");
   QCOMPARE(time.displayAmount({0.0, Measurement::Units::minutes}, 0), QString{"0 min"});
   QCOMPARE(time.displayAmount({60.0, Measurement::Units::minutes}, 0), QString{"60 mins"});
   QCOMPARE(time.quantityOfDisplayAmount({60.0, Measurement::Units::minutes}), 60.0);
   QCOMPARE(Measurement::displayAmount(Measurement::Amount{1.0         , Measurement::Units::minutes}, 0), QString("1 min"));
   QCOMPARE(Measurement::displayAmount(Measurement::Amount{120.0       , Measurement::Units::minutes}, 0), QString("2 hrs"));
   QCOMPARE(Measurement::displayAmount(Measurement::Amount{day_mins    , Measurement::Units::minutes}, 0), QString("1 day"));
   auto const twoDays = time.qstringToSI("2 days", Measurement::Units::minutes);
   QCOMPARE(time.displayAmount(twoDays, 0), QString{"2 days"});
   QCOMPARE(time.displayAmount({1.4, Measurement::Units::days}, 0), QString{"1 day"});
   QCOMPARE(time.displayAmount({1.6, Measurement::Units::days}, 0), QString{"2 days"});
   QCOMPARE(time.displayAmount({1.4, Measurement::Units::days}, 1), QString{"%L1 days"}.arg(1.4));
   QCOMPARE(time.displayAmount({1.4, Measurement::Units::hours}, 0, Measurement::UnitSystem::RelativeScale::Medium),
            QString{"1 hr"});
   QCOMPARE(time.displayAmount({1.6, Measurement::Units::hours}, 0, Measurement::UnitSystem::RelativeScale::Medium),
            QString{"2 hrs"});
   QString streamed;
   QTextStream stream{&streamed};
   stream << Measurement::Amount{2.0, Measurement::Units::days} << " " << Measurement::Amount{2.0, Measurement::Units::weeks};
   stream.flush();
   QCOMPARE(streamed, QString{"2 days 2 weeks"});
   QCOMPARE(Measurement::displayAmount(Measurement::Amount{6.0 * day_mins, Measurement::Units::minutes}, 0), QString("6 days"));
   QCOMPARE(Measurement::displayAmount(Measurement::Amount{week_mins   , Measurement::Units::minutes}, 0), QString("7 days"));
   QCOMPARE(Measurement::displayAmount(Measurement::Amount{2.0 * week_mins, Measurement::Units::minutes}, 0), QString("14 days"));
   QCOMPARE(Measurement::displayAmount(Measurement::Amount{10.0 * day_mins, Measurement::Units::minutes}, 1),
            QString("%L1 days").arg(10.0, 0, 'f', 1));
   QCOMPARE(Measurement::displayAmount(Measurement::Amount{90.0        , Measurement::Units::minutes}, 0), QString("90 mins"));
   QCOMPARE(Measurement::displayAmount(Measurement::Amount{1e-5        , Measurement::Units::minutes}, 0), QString("0 s"));
   for (QString const suffix : {QString{" min"}, QString{" mins"}}) {
      auto const parsed = time.qstringToSI("5" + decimalSeparator + "5" + suffix, Measurement::Units::minutes);
      QCOMPARE(parsed.quantity, 5.5);
      QCOMPARE(Measurement::displayAmount(parsed, 0), QString("6 mins"));
      QCOMPARE(time.quantityOfDisplayAmount(parsed), 5.5);
   }
   auto const fractionalWeeks = time.qstringToSI("1" + decimalSeparator + "5 weeks", Measurement::Units::minutes);
   QCOMPARE(Measurement::displayAmount(fractionalWeeks, 0), QString("11 days")); // 10.5 days, rounded
   auto const fractionalHours = time.qstringToSI("2" + decimalSeparator + "125 hrs", Measurement::Units::minutes);
   QCOMPARE(Measurement::displayAmount(fractionalHours, 0), QString("2 hrs")); // 2.125 hours
   // If the field allows a decimal place, the value already fits in minutes.
   QCOMPARE(time.displayAmount({5.5, Measurement::Units::minutes}, 1), QString("%L1 mins").arg(5.5));

   QCOMPARE(time.qstringToSI("2 hr 30 min", Measurement::Units::minutes).quantity, 120.0);
   QCOMPARE(Measurement::Unit::splitAmountString("2 kg grain").second, QString{"kg"});
   QCOMPARE(Measurement::Unit::convertWithoutContext("48 hr", "day"),
            Measurement::displayQuantity(2.0, 3) + " days");

   // Exercise editingFinished and a subsequent refresh from the model, which stores only minutes.
   struct DurationTestWidget : QWidget {
      SmartLabel * label_duration = new SmartLabel{this};
      SmartLineEdit * lineEdit_duration = new SmartLineEdit{this};
      DurationTestWidget() {
         SMART_FIELD_INIT_FS(DurationTestWidget, label_duration, lineEdit_duration, double, Measurement::PhysicalQuantity::Time, 0);
      }
   } widget;
   auto & duration = *widget.lineEdit_duration;
   widget.label_duration->setForcedRelativeScale(std::nullopt);
   auto const checkEdit = [&](QString const & input, QString const & expected, double const minutes) {
      duration.setText(input);
      duration.setModified(true);
      emit duration.editingFinished();
      QCOMPARE(duration.text(), expected);
      QCOMPARE(duration.getNonOptValue<double>(), minutes);
      duration.setQuantity(minutes);
      QCOMPARE(duration.text(), expected);
      duration.setAmount(Measurement::Amount{minutes, Measurement::Units::minutes});
      QCOMPARE(duration.text(), expected);
   };
   checkEdit("0", "0 min", 0.0);
   checkEdit("1 week", "1 week", week_mins);
   checkEdit("1h", "1 hr", 60.0);
   checkEdit("48 hr", "48 hrs", 2 * day_mins);
   checkEdit("2 days", "2 days", 2 * day_mins);
   checkEdit("7 days", "7 days", week_mins);
   checkEdit("60 min", "60 mins", 60.0);
   checkEdit("17 days", "17 days", 17 * day_mins);
   widget.label_duration->setForcedRelativeScale(Measurement::UnitSystem::RelativeScale::Large);
   checkEdit("48 hr", "2 days", 2 * day_mins);
   widget.label_duration->setForcedRelativeScale(std::nullopt);
   duration.setQuantity(2 * day_mins);
   QCOMPARE(duration.text(), QString{"2 days"});

   // Install a translator after the lookups have already been used. Include a multi-word suffix to exercise
   // translations without depending on the files installed with the application.
   class TimeTranslator : public QTranslator {
   public:
      bool isEmpty() const override { return false; }

      QString translate(char const * context, char const * sourceText, char const *, int n) const override {
         if (qstrcmp(context, "QObject") == 0) {
            if (qstrcmp(sourceText, "%n hr(s)") == 0) {
               return n == 1 ? QString{"%n hora"} : QString{"%n horas"};
            }
            if (qstrcmp(sourceText, "%n min(s)") == 0) {
               return n == 1 ? QString{"%n minuto"} : QString{"%n minutos"};
            }
            if (qstrcmp(sourceText, "%n day(s)") == 0) {
               return n == 1 ? QString{"%n dia inteiro"} : QString{"%n dias"};
            }
            if (qstrcmp(sourceText, "%n week(s)") == 0) {
               // Three distinct forms, as in Polish.
               if (n == 1) {
                  return QString{"%n tydzień"};
               }
               return n >= 2 && n <= 4 ? QString{"%n tygodnie"} : QString{"%n tygodni"};
            }
         }
         return {};
      }
   } translator;
   QVERIFY(QCoreApplication::installTranslator(&translator));
   checkEdit("48 horas", "48 horas", 2 * day_mins);
   QCOMPARE(time.displayAmount({2.0, Measurement::Units::hours}, 0), QString{"2 horas"});
   QCOMPARE(time.qstringToSI("2 horas", Measurement::Units::minutes).quantity, 120.0);
   QCOMPARE(time.displayAmount({2.0, Measurement::Units::minutes}, 0), QString{"2 minutos"});
   QCOMPARE(time.qstringToSI("2 minutos", Measurement::Units::hours).quantity, 2.0);
   QCOMPARE(time.displayAmount({6.0 * day_mins, Measurement::Units::minutes}, 0), QString{"6 dias"});
   QCOMPARE(time.qstringToSI("7 dias", Measurement::Units::minutes).quantity, 7.0 * day_mins);
   QCOMPARE(time.qstringToSI("2 dia inteiro restante", Measurement::Units::minutes).quantity, 2.0 * day_mins);
   QCOMPARE(time.displayAmount({2.0 * week_mins, Measurement::Units::minutes}, 0,
                               Measurement::UnitSystem::RelativeScale::ExtraLarge), QString{"2 tygodnie"});
   QCOMPARE(time.displayAmount({4.6 * week_mins, Measurement::Units::minutes}, 0,
                               Measurement::UnitSystem::RelativeScale::ExtraLarge), QString{"5 tygodni"});
   QCOMPARE(time.qstringToSI("2 TYGODNI", Measurement::Units::minutes).quantity, 2.0 * week_mins);
   QCOMPARE(time.qstringToSI("5 tygodnie", Measurement::Units::minutes).quantity, 5.0 * week_mins);
   QCOMPARE(Measurement::Unit::convertWithoutContext("6 dias", "hr"), Measurement::displayQuantity(144.0, 3) + " horas");
   QCOMPARE(Measurement::Unit::convertWithoutContext("35 dias", "tydzień"),
            Measurement::displayQuantity(5.0, 3) + " tygodni");
   QCOMPARE(Measurement::Unit::convertWithoutContext("5 tygodni", "dias"),
            Measurement::displayQuantity(35.0, 3) + " dias");
   QCOMPARE(time.qstringToSI("1 day", Measurement::Units::minutes).quantity, day_mins);

   return;
}

void MeasurementTests::testUnitInverses() {
   //
   // There isn't a list of all units, so we have to make one.  (If you add a new Unit, please add it here!)
   //
   std::initializer_list<std::pair<char const *, Measurement::Unit const *>> const allUnits {
      {"kilograms"               , &Measurement::Units::kilograms               },
      {"grams"                   , &Measurement::Units::grams                   },
      {"milligrams"              , &Measurement::Units::milligrams              },
      {"pounds"                  , &Measurement::Units::pounds                  },
      {"ounces"                  , &Measurement::Units::ounces                  },
      {"imperial_pounds"         , &Measurement::Units::imperial_pounds         },
      {"imperial_ounces"         , &Measurement::Units::imperial_ounces         },
      {"liters"                  , &Measurement::Units::liters                  },
      {"milliliters"             , &Measurement::Units::milliliters             },
      {"us_barrels"              , &Measurement::Units::us_barrels              },
      {"us_gallons"              , &Measurement::Units::us_gallons              },
      {"us_quarts"               , &Measurement::Units::us_quarts               },
      {"us_pints"                , &Measurement::Units::us_pints                },
      {"us_cups"                 , &Measurement::Units::us_cups                 },
      {"us_fluidOunces"          , &Measurement::Units::us_fluidOunces          },
      {"us_tablespoons"          , &Measurement::Units::us_tablespoons          },
      {"us_teaspoons"            , &Measurement::Units::us_teaspoons            },
      {"imperial_barrels"        , &Measurement::Units::imperial_barrels        },
      {"imperial_gallons"        , &Measurement::Units::imperial_gallons        },
      {"imperial_quarts"         , &Measurement::Units::imperial_quarts         },
      {"imperial_pints"          , &Measurement::Units::imperial_pints          },
      {"imperial_cups"           , &Measurement::Units::imperial_cups           },
      {"imperial_fluidOunces"    , &Measurement::Units::imperial_fluidOunces    },
      {"imperial_tablespoons"    , &Measurement::Units::imperial_tablespoons    },
      {"imperial_teaspoons"      , &Measurement::Units::imperial_teaspoons      },
      {"millimeters"             , &Measurement::Units::millimeters             },
      {"centimeters"             , &Measurement::Units::centimeters             },
      {"meters"                  , &Measurement::Units::meters                  },
      {"inches"                  , &Measurement::Units::inches                  },
      {"feet"                    , &Measurement::Units::feet                    },
      {"numberOf"                , &Measurement::Units::numberOf                },
      {"celsius"                 , &Measurement::Units::celsius                 },
      {"fahrenheit"              , &Measurement::Units::fahrenheit              },
      {"minutes"                 , &Measurement::Units::minutes                 },
      {"weeks"                   , &Measurement::Units::weeks                   },
      {"days"                    , &Measurement::Units::days                    },
      {"hours"                   , &Measurement::Units::hours                   },
      {"seconds"                 , &Measurement::Units::seconds                 },
      {"srm"                     , &Measurement::Units::srm                     },
      {"ebc"                     , &Measurement::Units::ebc                     },
      {"lovibond"                , &Measurement::Units::lovibond                },
      {"specificGravity"         , &Measurement::Units::specificGravity         },
      {"gravityPoints"           , &Measurement::Units::gravityPoints           },
      {"plato"                   , &Measurement::Units::plato                   },
      {"brix"                    , &Measurement::Units::brix                    },
      {"lintner"                 , &Measurement::Units::lintner                 },
      {"wk"                      , &Measurement::Units::wk                      },
      {"pH"                      , &Measurement::Units::pH                      },
      {"ibu"                     , &Measurement::Units::ibu                     },
      {"carbonationVolumes"      , &Measurement::Units::carbonationVolumes      },
      {"carbonationGramsPerLiter", &Measurement::Units::carbonationGramsPerLiter},
      {"partsPerMillionMass"     , &Measurement::Units::partsPerMillionMass     },
      {"partsPerBillionMass"     , &Measurement::Units::partsPerBillionMass     },
      {"milligramsPerLiter"      , &Measurement::Units::milligramsPerLiter      },
      {"centipoise"              , &Measurement::Units::centipoise              },
      {"millipascalSecond"       , &Measurement::Units::millipascalSecond       },
   };
   // Values in the range that makes sense for most units, including ones (eg Plato, Brix) where we interpolate
   for (auto const & [unitName, unit] : allUnits) {
      for (double const value : {1.05, 5.0, 12.3, 25.0}) {
         double const roundTrip = unit->fromCanonical(unit->toCanonical(value).quantity);
         QVERIFY2(fuzzyComp(roundTrip, value, value * 1e-6),
                  qPrintable(QString{"%1: %2 -> %3 (canonical) -> %4"}.arg(unitName)
                                                                      .arg(value)
                                                                      .arg(unit->toCanonical(value).quantity)
                                                                      .arg(roundTrip)));
      }
   }
   return;
}

void MeasurementTests::testNumberDisplayAndParsing() {
   // Per comment above, we should be seeing number formats in French locale here
   // Eg: 1,234.56 in US locale = 1.234,56 in French locale
   QVERIFY(fuzzyComp(1.23, Measurement::extractRawFromString<double>("1,23 %"                  ), 0.0000000001));
   QVERIFY(fuzzyComp(3.45, Measurement::extractRawFromString<double>("  03,45 srm  "           ), 0.0000000001));
   QVERIFY(fuzzyComp(6.78, Measurement::extractRawFromString<double>("\t6,78000000    bananas!"), 0.0000000001));
   QVERIFY(1    == Measurement::extractRawFromString<int>   ("1,23 %"));
   QVERIFY(3    == Measurement::extractRawFromString<int>   ("  03,45 srm  "));
   QVERIFY(6    == Measurement::extractRawFromString<int>   ("\t6,78000000    bananas!"));
   return;
}

void MeasurementTests::testAlgorithms() {
   for (auto const & ii : sgBrixEquivalances) {
      qDebug() <<
         Q_FUNC_INFO << "Testing conversions between" << ii.sg << "SG = " << ii.brix << "Brix; SG->Brix=" <<
         Algorithms::SgAt20CToBrix(ii.sg) << "(" << std::abs(ii.brix - Algorithms::SgAt20CToBrix(ii.sg)) <<
         "); Brix->SG=" << Algorithms::BrixToSgAt20C(ii.brix) << "(" <<
         std::abs(Algorithms::BrixToSgAt20C(ii.brix) - ii.sg) << ")";
      QVERIFY2(
         fuzzyComp(Algorithms::BrixToSgAt20C(ii.brix), ii.sg, ii.errorMarginBrixToSg),
         "Error converting Brix to Specific Gravity"
      );
      QVERIFY2(
         fuzzyComp(Algorithms::SgAt20CToBrix(ii.sg), ii.brix, ii.errorMarginSgToBrix),
         "Error converting Specific Gravity to Brix"
      );
   }
   return;
}

void MeasurementTests::testPlatoAndBrix() {
   //
   // Plato and Brix use the same conversion (see comment in Algorithms::SG_20C20C_toPlato)
   //
   for (double sg = 0.985; sg <= 1.200; sg += 0.0007) {
      QCOMPARE(Algorithms::SG_20C20C_toPlato(sg), Algorithms::SgAt20CToBrix(sg));
   }
   for (double plato = -4.0; plato <= 45.0; plato += 0.037) {
      QCOMPARE(Algorithms::PlatoToSG_20C20C(plato), Algorithms::BrixToSgAt20C(plato));
   }

   //
   // Exact points in the table come back exactly, and conversions are exact inverses of each other, including in the
   // extrapolated region below SG 1.000.  We use steps that don't line up with the table rows so that we're mostly
   // testing interpolated values.
   //
   QCOMPARE(Algorithms::SG_20C20C_toPlato(1.00000),  0.0);
   QCOMPARE(Algorithms::SG_20C20C_toPlato(1.01016),  2.6);
   QCOMPARE(Algorithms::PlatoToSG_20C20C(2.6)     ,  1.01016);
   for (double sg = 0.985; sg <= 1.200; sg += 0.00037) {
      double const roundTrip = Algorithms::PlatoToSG_20C20C(Algorithms::SG_20C20C_toPlato(sg));
      QVERIFY2(fuzzyComp(roundTrip, sg, 1e-12), qPrintable(QString("SG %1 -> %2").arg(sg, 0, 'f', 6).arg(roundTrip, 0, 'f', 9)));
   }
   for (double plato = -4.0; plato <= 45.0; plato += 0.013) {
      double const roundTrip = Algorithms::SG_20C20C_toPlato(Algorithms::PlatoToSG_20C20C(plato));
      QVERIFY2(fuzzyComp(roundTrip, plato, 1e-9), qPrintable(QString("°P %1 -> %2").arg(plato, 0, 'f', 6).arg(roundTrip, 0, 'f', 9)));
   }

   //
   // Strictly increasing everywhere, including across SG 1.000 where we switch from extrapolation to the table
   //
   double previousPlato = -999.0;
   for (double sg = 0.985; sg <= 1.200; sg += 0.0001) {
      double const plato = Algorithms::SG_20C20C_toPlato(sg);
      QVERIFY(plato > previousPlato);
      previousPlato = plato;
   }

   //
   // Below SG 1.000 we extrapolate at 0.2564°P per gravity point, so there's no jump at 1.000 and dry beers get the
   // usual small negative apparent extract.
   //
   QVERIFY(fuzzyComp(Algorithms::SG_20C20C_toPlato(0.996), -1.026, 0.001));
   QVERIFY(fuzzyComp(Algorithms::SG_20C20C_toPlato(0.99999), Algorithms::SG_20C20C_toPlato(1.00001), 0.006));
   QVERIFY(fuzzyComp(Algorithms::PlatoToSG_20C20C(-1.0), 0.9961, 0.0001));

   //
   // Sanity check against well-known values.  12°P is often quoted as 1.048 and 1.050 as 12.4°P.
   //
   QVERIFY(fuzzyComp(Algorithms::PlatoToSG_20C20C(12.0), 1.0484, 0.0001));
   QVERIFY(fuzzyComp(Algorithms::SG_20C20C_toPlato(1.050), 12.39, 0.01));
   return;
}

void MeasurementTests::testWaterDensity() {
   using PhysicalConstants::Density::waterAt_kgL;
   //
   // Compare with the (independent) published table at https://openstax.org/books/chemistry/pages/e-water-properties.
   // In the range 0-40°C, that table and Tanaka et al's formula agree to within a few parts per million.  Above 40°C,
   // the table only gives 4 significant figures and Tanaka et al's formula is outside its stated range, but we still
   // expect good agreement.
   //
   struct TemperatureAndDensity {
      double temp_c;
      double density_kgL;
      double tolerance_kgL;
   };
   std::vector<TemperatureAndDensity> const publishedValues {
      {  0.0, 0.9998395, 0.000005},
      {  4.0, 0.9999720, 0.000005},
      { 10.0, 0.9997026, 0.000005},
      { 15.0, 0.9991026, 0.000005},
      { 20.0, 0.9982071, 0.000005},
      { 22.0, 0.9977735, 0.000005},
      { 25.0, 0.9970479, 0.000005},
      { 30.0, 0.9956502, 0.000005},
      { 40.0, 0.9922   , 0.00005 },
      { 60.0, 0.9832   , 0.0001  },
      { 80.0, 0.9718   , 0.0002  },
      {100.0, 0.9584   , 0.0005  },
   };
   for (auto const & ii : publishedValues) {
      QVERIFY2(fuzzyComp(waterAt_kgL(ii.temp_c), ii.density_kgL, ii.tolerance_kgL),
               qPrintable(QString("%1°C: %2 vs %3").arg(ii.temp_c).arg(waterAt_kgL(ii.temp_c), 0, 'f', 7).arg(ii.density_kgL)));
   }
   // Maximum density is at about 4°C, and is just under 1 kg/L
   QVERIFY(waterAt_kgL(4.0) > waterAt_kgL(3.0));
   QVERIFY(waterAt_kgL(4.0) > waterAt_kgL(5.0));
   QVERIFY(waterAt_kgL(4.0) < 1.0);
   // The constant we use for SG 20°C/20°C is the same formula at 20°C
   QCOMPARE(PhysicalConstants::Density::water_kgL, waterAt_kgL(20.0));
   return;
}

void MeasurementTests::testWortComposition() {
   using Algorithms::WortComposition;
   //
   // 20 L of 1.048 wort.  1.048 is 11.9°P, and 20 L of it weighs 20 × 1.048 × 0.9982067 kg, so it contains about
   // 2.49 kg of extract.
   //
   auto const wort = WortComposition::fromSgAndVolume(1.048, 20.0);
   QVERIFY(fuzzyComp(wort.extract_kg, 2.492258, 0.000001));
   QVERIFY(fuzzyComp(wort.mass_kg(), 20.0 * 1.048 * PhysicalConstants::Density::water_kgL, 1e-12));
   QVERIFY(fuzzyComp(wort.sg()      , 1.048, 1e-12));
   QVERIFY(fuzzyComp(wort.volume_l(), 20.0 , 1e-10));
   QVERIFY(fuzzyComp(wort.plato()   , Algorithms::SG_20C20C_toPlato(1.048), 1e-12));

   // fromExtractAndVolume is the inverse of fromSgAndVolume
   for (double sg = 1.002; sg <= 1.150; sg += 0.0037) {
      for (double const volume_l : {1.0, 23.0, 500.0}) {
         auto const original = WortComposition::fromSgAndVolume(sg, volume_l);
         auto const roundTrip = WortComposition::fromExtractAndVolume(original.extract_kg, volume_l);
         QVERIFY(fuzzyComp(roundTrip.sg()     , sg                 , 1e-9));
         QVERIFY(fuzzyComp(roundTrip.water_kg , original.water_kg  , 1e-6 * volume_l));
      }
   }
   // No sugar is water; nothing is nothing
   QVERIFY(fuzzyComp(WortComposition::fromExtractAndVolume(0.0, 10.0).sg(), 1.0, 1e-12));
   QCOMPARE(WortComposition::fromExtractAndVolume(0.0, 0.0).mass_kg(), 0.0);
   QCOMPARE(Algorithms::platoFromSugarMassAndWortVolume(3.0, 23.0),
            WortComposition::fromExtractAndVolume(3.0, 23.0).plato());

   //
   // Boiling off water concentrates the wort; adding it back gets us back to where we started; and
   // waterToAddForSg_l tells us how much to add or remove to hit a target
   //
   auto const boiled = wort.withWaterAdded(-3.0);
   QVERIFY(boiled.sg() > 1.048);
   QCOMPARE(boiled.extract_kg, wort.extract_kg);
   QVERIFY(fuzzyComp(boiled.withWaterAdded(3.0).sg(), 1.048, 1e-12));
   for (double const targetSg : {1.030, 1.045, 1.048, 1.060, 1.080}) {
      double const water_l = wort.waterToAddForSg_l(targetSg);
      QVERIFY(fuzzyComp(wort.withWaterAdded(water_l).sg(), targetSg, 1e-12));
      QVERIFY((targetSg < 1.048) ? water_l > 0.0 : (targetSg > 1.048 ? water_l < 0.0 : std::abs(water_l) < 1e-9));
   }
   // Can't get to water (or below) by adding water
   QCOMPARE(wort.waterToAddForSg_l(1.000), 0.0);

   //
   // Sanity check against the rule of thumb that "gravity points × volume" is conserved when diluting or boiling down.
   // This isn't exact, but should be close for typical worts: eg 20 L of 1.048 boiled down to 17 L should be about
   // 1.0565.
   //
   double const boiledTo17L_sg = wort.withWaterAdded(-3.0).sg();
   QVERIFY(fuzzyComp(boiledTo17L_sg, 1.0 + (0.048 * 20.0 / 17.0), 0.0005));
   return;
}

void MeasurementTests::testRefractometer() {
   using RefractometerMethods::RefractometerFormula;

   // The tests below change the (global) formula and wort correction factor, so remember the current values in order
   // to put them back at the end.
   auto   const savedFormula = RefractometerMethods::formula;
   double const savedWcf     = RefractometerMethods::wortCorrectionFactor;

   std::vector<RefractometerFormula> const allFormulae{
      RefractometerFormula::NovotnyQuadratic,
      RefractometerFormula::NovotnyLinear   ,
      RefractometerFormula::TerrillCubic    ,
      RefractometerFormula::TerrillLinear   ,
   };

   //
   // Every formula should have a serialisation string and a display name, and the string should map back to the
   // formula.
   //
   for (auto const formula : allFormulae) {
      QString const serialised = RefractometerMethods::formulaStringMapping[formula];
      QVERIFY(!serialised.isEmpty());
      QVERIFY(!RefractometerMethods::formulaDisplayNames[formula].isEmpty());
      QVERIFY(RefractometerMethods::formulaStringMapping.stringToEnum<RefractometerFormula>(serialised) == formula);
   }

   //
   // Check each formula against values calculated by hand from the published coefficients.  This is mostly to catch
   // typos in the coefficients (or getting the formulae mixed up).
   //
   // With the WCF set to 1.0, the current reading is used as is.
   //
   struct RefractometerTestCase {
      RefractometerFormula formula;
      double originalExtract_plato;
      double currentReading_brix;
      double expectedSg;
   };
   std::vector<RefractometerTestCase> const testCases{
      {RefractometerFormula::NovotnyQuadratic, 12.0, 6.0, 1.008902},
      {RefractometerFormula::NovotnyLinear   , 12.0, 6.0, 1.009468},
      {RefractometerFormula::TerrillCubic    , 12.0, 6.0, 1.011679},
      {RefractometerFormula::TerrillLinear   , 12.0, 6.0, 1.010683},
      {RefractometerFormula::NovotnyQuadratic, 20.0, 9.0, 1.009423},
      {RefractometerFormula::NovotnyLinear   , 20.0, 9.0, 1.009504},
      {RefractometerFormula::TerrillCubic    , 20.0, 9.0, 1.011197},
      {RefractometerFormula::TerrillLinear   , 20.0, 9.0, 1.014310},
   };
   RefractometerMethods::wortCorrectionFactor = 1.0;
   for (auto const & testCase : testCases) {
      RefractometerMethods::formula = testCase.formula;
      double const sg = RefractometerMethods::apparentSg(testCase.originalExtract_plato, testCase.currentReading_brix);
      qDebug() <<
         Q_FUNC_INFO << RefractometerMethods::formulaStringMapping[testCase.formula] << "OE" <<
         testCase.originalExtract_plato << "°P, current" << testCase.currentReading_brix << "Brix -> SG" << sg <<
         "(expected" << testCase.expectedSg << ")";
      QVERIFY(fuzzyComp(sg, testCase.expectedSg, 0.000001));
   }

   //
   // The wort correction factor should be applied to the current reading (but not the original extract, which the
   // caller is expected to have corrected already).  So, with a WCF of 1.04, a current reading of 6.24 Brix should give
   // the same result as a reading of 6.0 with a WCF of 1.0.
   //
   for (auto const formula : allFormulae) {
      RefractometerMethods::formula = formula;
      RefractometerMethods::wortCorrectionFactor = 1.0;
      double const uncorrected = RefractometerMethods::apparentSg(12.0, 6.0);
      RefractometerMethods::wortCorrectionFactor = 1.04;
      double const corrected = RefractometerMethods::apparentSg(12.0, 6.24);
      QVERIFY(fuzzyComp(corrected, uncorrected, 0.0000001));
   }

   //
   // For a given original extract, a lower current reading means more sugar has been fermented, so should always give
   // a lower gravity.  We check this over a typical range of beers, from about half to about 90% apparent
   // attenuation.  (We don't check the formulae agree with each other, as they don't particularly!)
   //
   RefractometerMethods::wortCorrectionFactor = 1.0;
   for (auto const formula : allFormulae) {
      RefractometerMethods::formula = formula;
      for (double originalExtract_plato = 8.0; originalExtract_plato <= 22.0; originalExtract_plato += 2.0) {
         double previousSg = 0.0;
         for (double fraction = 0.35; fraction <= 0.75; fraction += 0.05) {
            double const sg = RefractometerMethods::apparentSg(originalExtract_plato,
                                                               originalExtract_plato * fraction);
            QVERIFY2(sg > previousSg, qPrintable(
               QString("%1: SG not increasing with current reading at OE %2°P, current %3 Brix").arg(
                  RefractometerMethods::formulaStringMapping[formula]
               ).arg(originalExtract_plato).arg(originalExtract_plato * fraction)
            ));
            // Should also be a plausible final or current gravity for beer
            QVERIFY(0.990 < sg && sg < Algorithms::PlatoToSG_20C20C(originalExtract_plato));
            previousSg = sg;
         }
      }
   }

   //
   // An implausible WCF should never be used -- we fall back to the default.
   //
   RefractometerMethods::formula = RefractometerFormula::NovotnyLinear;
   RefractometerMethods::wortCorrectionFactor = RefractometerMethods::default_wortCorrectionFactor;
   double const sgWithDefaultWcf = RefractometerMethods::apparentSg(12.0, 6.0);
   RefractometerMethods::wortCorrectionFactor = 0.0;
   QVERIFY(fuzzyComp(RefractometerMethods::apparentSg(12.0, 6.0), sgWithDefaultWcf, 0.0000001));

   QVERIFY( RefractometerMethods::isPlausibleWortCorrectionFactor(1.0 ));
   QVERIFY( RefractometerMethods::isPlausibleWortCorrectionFactor(1.04));
   QVERIFY(!RefractometerMethods::isPlausibleWortCorrectionFactor(0.0 ));
   QVERIFY(!RefractometerMethods::isPlausibleWortCorrectionFactor(0.5 ));
   QVERIFY(!RefractometerMethods::isPlausibleWortCorrectionFactor(1.5 ));
   QVERIFY(!RefractometerMethods::isPlausibleWortCorrectionFactor(104.0)); // Eg user entered a percentage

   //
   // Working out the WCF from a refractometer reading and a hydrometer reading of the same wort.  A wort of 12°P that
   // reads 12.48 Brix on the refractometer implies a WCF of 1.04.
   //
   auto const impliedWcf = RefractometerMethods::impliedWortCorrectionFactor(12.48, Algorithms::PlatoToSG_20C20C(12.0));
   QVERIFY(impliedWcf.has_value());
   qDebug() << Q_FUNC_INFO << "Implied WCF" << *impliedWcf;
   QVERIFY(fuzzyComp(*impliedWcf, 1.04, 0.001));
   // Nonsense inputs should give no answer rather than, eg, dividing by zero
   QVERIFY(!RefractometerMethods::impliedWortCorrectionFactor(12.0, 1.000).has_value());
   QVERIFY(!RefractometerMethods::impliedWortCorrectionFactor(12.0, 0.995).has_value());
   QVERIFY(!RefractometerMethods::impliedWortCorrectionFactor( 0.0, 1.048).has_value());

   RefractometerMethods::formula              = savedFormula;
   RefractometerMethods::wortCorrectionFactor = savedWcf;
   return;
}

void MeasurementTests::testPriming() {
   //
   // Residual CO₂.  Reference values are from deLange's formula, worked out by hand.  As a sanity check, the value at
   // 0°C should be a bit less than the solubility of CO₂ in pure water at 0°C and 1 atm (about 1.7 volumes), and the
   // value at 20°C should be a bit less than the 0.88 volumes for pure water.
   //
   QVERIFY(fuzzyComp(Priming::residualCo2_vols( 0.0), 1.588494, 0.000001));
   QVERIFY(fuzzyComp(Priming::residualCo2_vols(20.0), 0.838766, 0.000001));
   QVERIFY(fuzzyComp(Priming::residualCo2_vols(25.0), 0.730518, 0.000001));
   // Warmer beer always holds less CO₂, and never a negative amount
   double previousResidual = 999.0;
   for (double temp_c = 0.0; temp_c <= 40.0; temp_c += 1.0) {
      double const residual = Priming::residualCo2_vols(temp_c);
      QVERIFY(residual < previousResidual);
      QVERIFY(residual > 0.0);
      previousResidual = residual;
   }
   QVERIFY(Priming::residualCo2_vols(100.0) >= 0.0);

   //
   // Pure sugars, from the chemistry
   //
   QVERIFY(fuzzyComp(Priming::sugarCo2Yield_gPerG(Priming::Agent::GlucoseMonohydrate), 0.444151, 0.000001));
   QVERIFY(fuzzyComp(Priming::sugarCo2Yield_gPerG(Priming::Agent::Glucose           ), 0.488564, 0.000001));
   QVERIFY(fuzzyComp(Priming::sugarCo2Yield_gPerG(Priming::Agent::Sucrose           ), 0.514277, 0.000001));

   //
   // Priming 20 litres of beer to 2.4 volumes, when it has been at 20°C, takes about 120g of table sugar.  (The rule of
   // thumb used by many online calculators -- 15.195 g of sucrose per US gallon per volume of CO₂ -- gives 124g, but
   // with a slightly different residual CO₂ formula and the ideal gas value for the density of CO₂.)
   //
   double const residual20C = Priming::residualCo2_vols(20.0);
   double const co2Needed_g = Priming::co2PerVolume_gPerL * (2.4 - residual20C) * 20.0;
   QVERIFY(fuzzyComp(co2Needed_g / Priming::sugarCo2Yield_gPerG(Priming::Agent::Sucrose), 120.034849, 0.0001));

   //
   // Extract fermented via Balling.  Nothing is fermented if the final gravity isn't lower than the start gravity.
   //
   QVERIFY(fuzzyComp(Priming::extractFermented_gPer100g(1.048, 1.010), 7.833744, 0.00001));
   QCOMPARE(Priming::extractFermented_gPer100g(1.010, 1.010), 0.0);
   QCOMPARE(Priming::extractFermented_gPer100g(1.010, 1.048), 0.0);

   //
   // Dry malt extract in a 1.050 -> 1.010 beer.  As a sanity check, this should be about 60% as effective as glucose,
   // which is the old rule of thumb.
   //
   double const dmeYield = Priming::dryMaltExtractCo2Yield_gPerG(1.050, 1.010);
   QVERIFY(fuzzyComp(dmeYield, 0.298504, 0.000001));
   double const dmeVsGlucose = dmeYield / Priming::sugarCo2Yield_gPerG(Priming::Agent::Glucose);
   QVERIFY(0.55 < dmeVsGlucose && dmeVsGlucose < 0.65);
   // A more attenuated beer means more of the malt extract gets fermented
   QVERIFY(Priming::dryMaltExtractCo2Yield_gPerG(1.050, 1.005) > dmeYield);
   // Nonsense inputs give no CO₂ rather than a crash or a negative number
   QCOMPARE(Priming::dryMaltExtractCo2Yield_gPerG(1.010, 1.050), 0.0);

   //
   // Speise: 1.048 wort fermenting down to 1.010
   //
   double const speiseYield_gPerL = Priming::liquidCo2Yield_gPerL(1.048, 1.010);
   QVERIFY(fuzzyComp(speiseYield_gPerL, 37.931561, 0.00001));

   std::optional<double> const speise_l = Priming::primingLiquidVolume_l({
      .beer_l              = 20.0,
      .desired_vols        = 2.4,
      .residual_vols       = residual20C,
      .liquidYield_gPerL   = speiseYield_gPerL,
      .liquidResidual_vols = 0.0,
   });
   QVERIFY(speise_l.has_value());
   QVERIFY(fuzzyComp(*speise_l, 1.860115, 0.00001));

   //
   // Whatever the inputs, the answer should balance: the CO₂ from the priming liquid plus the CO₂ already dissolved in
   // the beer and the liquid should equal the CO₂ needed to carbonate the combined volume.
   //
   auto checkCo2Balance = [](Priming::PrimingLiquidInputs const & inputs) {
      std::optional<double> const liquid_l = Priming::primingLiquidVolume_l(inputs);
      QVERIFY(liquid_l.has_value());
      double const co2Produced_g = inputs.liquidYield_gPerL * (*liquid_l);
      double const co2AlreadyThere_g =
         Priming::co2PerVolume_gPerL * ((inputs.residual_vols * inputs.beer_l) +
                                        (inputs.liquidResidual_vols * (*liquid_l)));
      double const co2Wanted_g = Priming::co2PerVolume_gPerL * inputs.desired_vols * (inputs.beer_l + (*liquid_l));
      QVERIFY(fuzzyComp(co2Produced_g + co2AlreadyThere_g, co2Wanted_g, 0.000001));
   };
   // Speise
   checkCo2Balance({.beer_l = 20.0, .desired_vols = 2.4, .residual_vols = residual20C,
                    .liquidYield_gPerL = speiseYield_gPerL, .liquidResidual_vols = 0.0        });
   // Krausen
   checkCo2Balance({.beer_l = 20.0, .desired_vols = 2.4, .residual_vols = residual20C,
                    .liquidYield_gPerL = speiseYield_gPerL, .liquidResidual_vols = residual20C});
   // Highly carbonated, strong speise
   checkCo2Balance({.beer_l = 50.0, .desired_vols = 4.0, .residual_vols = 0.7,
                    .liquidYield_gPerL = 60.0             , .liquidResidual_vols = 0.0        });
   // Lightly carbonated, weak krausen
   checkCo2Balance({.beer_l =  5.0, .desired_vols = 1.8, .residual_vols = 1.1,
                    .liquidYield_gPerL = 15.0             , .liquidResidual_vols = 1.1        });

   // Krausen already has some CO₂ in it, so we need a bit less of it than speise of the same strength
   std::optional<double> const krausen_l = Priming::primingLiquidVolume_l({
      .beer_l              = 20.0,
      .desired_vols        = 2.4,
      .residual_vols       = residual20C,
      .liquidYield_gPerL   = speiseYield_gPerL,
      .liquidResidual_vols = residual20C,
   });
   QVERIFY(krausen_l.has_value());
   QVERIFY(*krausen_l < *speise_l);

   // If the beer already has enough CO₂, we need nothing
   QCOMPARE(*Priming::primingLiquidVolume_l({.beer_l = 20.0, .desired_vols = 0.8, .residual_vols = residual20C,
                                             .liquidYield_gPerL = speiseYield_gPerL}), 0.0);

   //
   // If each litre of priming liquid can't even produce enough CO₂ to carbonate itself, there is no answer.  2.4
   // volumes is 4.74 g/L of CO₂, so speise producing 4 g/L can never get there.
   //
   QVERIFY(!Priming::primingLiquidVolume_l({.beer_l = 20.0, .desired_vols = 2.4, .residual_vols = residual20C,
                                            .liquidYield_gPerL = 4.0}).has_value());
   QVERIFY(!Priming::primingLiquidVolume_l({.beer_l = 20.0, .desired_vols = 2.4, .residual_vols = residual20C,
                                            .liquidYield_gPerL = 0.0}).has_value());

   return;
}

void MeasurementTests::testPercentageDecimalPlaces() {
   //
   // First check which fields have a menu.  We use fields from model classes as a convenient source of TypeInfo.
   //
   QVERIFY( UnitAndScalePopUpMenu::isAvailableFor(Fermentable::typeLookup.getType(PropertyNames::Fermentable::moisture_pct)));
   QVERIFY( UnitAndScalePopUpMenu::isAvailableFor(Fermentable::typeLookup.getType(PropertyNames::Fermentable::color_srm   )));
   QVERIFY(!UnitAndScalePopUpMenu::isAvailableFor(Fermentable::typeLookup.getType(PropertyNames::NamedEntity::name       )));
   QVERIFY(!UnitAndScalePopUpMenu::isAvailableFor(    BrewLog::typeLookup.getType(PropertyNames::BrewLog::brewDate        )));

   PercentageTestWidget widget;
   SmartLabel    & label = *widget.label_percentage;
   SmartLineEdit & field = *widget.lineEdit_percentage;

   // Start from a known state, in case a previous test run left something in the persistent settings
   label.setForcedDecimalPlaces(std::nullopt);

   //
   // By default a percentage is shown to 1 decimal place.  Note that we don't hard-code the expected text, as it
   // depends on the locale (eg decimal separator).
   //
   double const value = 4.25;
   field.setQuantity(value);
   QCOMPARE(field.text(), Measurement::displayQuantity(value, 1, NonPhysicalQuantity::Percentage));

   // Although the field shows a rounded value, reading it back should give the unrounded one, since the user didn't
   // change the text
   QCOMPARE(field.getNonOptValue<double>(), value);

   //
   // Now simulate the user choosing 3 decimal places from the pop-up menu on the label.  (UnitAndScalePopUpMenu::exec
   // would block waiting for the user, so we do the rest of what SmartLabel::popContextMenu does.)  We should see the
   // full value, not the rounded one padded with zeroes.
   //
   UnitAndScalePopUpMenu::applySelection(
      UnitAndScalePopUpMenu::Selection{std::optional<Measurement::NumDecimalPlaces>{Measurement::NumDecimalPlaces{3}}},
      label
   );
   emit label.changedPrecision();
   QVERIFY(label.getForcedDecimalPlaces() == std::optional<Measurement::NumDecimalPlaces>{Measurement::NumDecimalPlaces{3}});
   QCOMPARE(field.text(), Measurement::displayQuantity(value, 3, NonPhysicalQuantity::Percentage));
   QCOMPARE(field.getNonOptValue<double>(), value);

   // Setting a new value should also use the chosen number of decimal places
   double const newValue = 12.3456;
   field.setQuantity(newValue);
   QCOMPARE(field.text(), Measurement::displayQuantity(newValue, 3, NonPhysicalQuantity::Percentage));

   // If the user changes the text, then we should read back what they typed
   field.setText(Measurement::displayQuantity(5.5, 1, NonPhysicalQuantity::Percentage));
   QCOMPARE(field.getNonOptValue<double>(), 5.5);

   //
   // Going back to "Default" should remove the setting and redisplay with 1 decimal place
   //
   UnitAndScalePopUpMenu::applySelection(
      UnitAndScalePopUpMenu::Selection{std::optional<Measurement::NumDecimalPlaces>{std::nullopt}},
      label
   );
   emit label.changedPrecision();
   QVERIFY(!label.getForcedDecimalPlaces());
   QCOMPARE(field.text(), Measurement::displayQuantity(5.5, 1, NonPhysicalQuantity::Percentage));

   return;
}

void MeasurementTests::testDimensionlessDecimalPlaces() {
   //
   // Plain (Dimensionless) double fields have a decimal places menu
   //
   QVERIFY( UnitAndScalePopUpMenu::isAvailableFor(Recipe::typeLookup.getType(PropertyNames::Recipe::tasteRating)));
   QVERIFY( UnitAndScalePopUpMenu::isAvailableFor(   Hop::typeLookup.getType(PropertyNames::Hop::totalOil_mlPer100g)));
   QVERIFY(GetUltimateDefaultDecimalPlaces(NonPhysicalQuantity::Dimensionless).has_value());

   //
   // Trailing zeroes after the decimal point are dropped, along with the decimal point itself if nothing is left after
   // it.  We compare against the "fixed" display with the right number of decimal places, so as not to hard-code
   // anything locale-specific.
   //
   auto const dimensionless = NonPhysicalQuantity::Dimensionless;
   QCOMPARE(Measurement::displayQuantity(  41.25 , 2, dimensionless), Measurement::displayQuantity(  41.25 , 2));
   QCOMPARE(Measurement::displayQuantity(  41.5  , 2, dimensionless), Measurement::displayQuantity(  41.5  , 1));
   QCOMPARE(Measurement::displayQuantity(  41.0  , 2, dimensionless), Measurement::displayQuantity(  41.0  , 0));
   QCOMPARE(Measurement::displayQuantity(   0.0  , 3, dimensionless), Measurement::displayQuantity(   0.0  , 0));
   QCOMPARE(Measurement::displayQuantity(   1.0004, 3, dimensionless), Measurement::displayQuantity(  1.0   , 0));
   QCOMPARE(Measurement::displayQuantity(   1.0204, 3, dimensionless), Measurement::displayQuantity(  1.02  , 2));
   // Zeroes before the decimal point (or with no decimal point at all) must be left alone
   QCOMPARE(Measurement::displayQuantity(1500.0  , 2, dimensionless), Measurement::displayQuantity(1500.0  , 0));
   QCOMPARE(Measurement::displayQuantity( 410.0  , 0, dimensionless), Measurement::displayQuantity( 410.0  , 0));
   // Other non-physical quantities are not affected
   QCOMPARE(Measurement::displayQuantity(  41.5  , 2, NonPhysicalQuantity::Percentage),
            Measurement::displayQuantity(  41.5  , 2) + " %");

   return;
}

void MeasurementTests::testCurrencyAmount() {
   //
   // The table of currencies needs to be sorted by code for CurrencyInfo::getFromIsoAlphabeticCode to work
   //
   std::vector<CurrencyInfo> const & currencyInfos = CurrencyInfo::getAll();
   for (std::size_t ii = 1; ii < currencyInfos.size(); ++ii) {
      QVERIFY2(currencyInfos[ii - 1].m_isoAlphabeticCode < currencyInfos[ii].m_isoAlphabeticCode,
               qPrintable(QString{"Currency table not sorted at %1"}.arg(currencyInfos[ii].m_isoAlphabeticCode)));
   }

   //
   // Euros: 2 decimal places.  Also checks we round rather than truncate (7.90 * 100.0 is 789.99999999999989).
   //
   CurrencyAmount const euros{"EUR", 7.90};
   QCOMPARE(euros.m_currencyInfo->m_isoAlphabeticCode, QString{"EUR"});
   QCOMPARE(euros.m_totalAsCents, 790);
   QCOMPARE(euros.unitsPart(), 7);
   QCOMPARE(euros.centsPart(), 90);
   QVERIFY(qFuzzyCompare(euros.asUnits(), 7.90));
   QVERIFY(euros == (CurrencyAmount{"EUR", 790}));

   //
   // Japanese yen: no minor units, so we store whole yen
   //
   CurrencyAmount const yen{"JPY", 1500.0};
   QCOMPARE(yen.m_totalAsCents, 1500);
   QCOMPARE(yen.unitsPart(), 1500);
   QCOMPARE(yen.centsPart(), 0);
   QVERIFY(qFuzzyCompare(yen.asUnits(), 1500.0));
   // Fractions of a yen get rounded
   QCOMPARE((CurrencyAmount{"JPY", 99.6}).m_totalAsCents, 100);
   // No decimal places shown
   QString const decimalPoint = Localization::getLocale().decimalPoint();
   QVERIFY2(!yen.asDisplayable().contains(decimalPoint), qPrintable(yen.asDisplayable()));

   //
   // Kuwaiti dinars: 3 decimal places, so we store fils
   //
   CurrencyAmount const dinars{"KWD", 1.234};
   QCOMPARE(dinars.m_totalAsCents, 1234);
   QCOMPARE(dinars.unitsPart(), 1);
   QCOMPARE(dinars.centsPart(), 234);
   QVERIFY(qFuzzyCompare(dinars.asUnits(), 1.234));
   QVERIFY2(dinars.asDisplayable().contains(decimalPoint + "234"), qPrintable(dinars.asDisplayable()));

   //
   // Parsing from a string (as typed into a field) uses the same rules -- and must work out the currency before
   // converting the amount
   //
   QCOMPARE((CurrencyAmount{QString{"JPY 1500"}}).m_totalAsCents, 1500);
   QCOMPARE((CurrencyAmount{QString{"KWD 1"} + decimalPoint + "234"}).m_totalAsCents, 1234);
   QCOMPARE((CurrencyAmount{QString{"EUR 7"} + decimalPoint + "90"}).m_totalAsCents, 790);

   //
   // Currency codes we corrected
   //
   QCOMPARE(CurrencyInfo::getFromIsoAlphabeticCode("ZWG")->m_isoNumericCode, QString{"924"});
   QCOMPARE(CurrencyInfo::getFromIsoAlphabeticCode("SLE")->m_isoNumericCode, QString{"925"});
   return;
}
