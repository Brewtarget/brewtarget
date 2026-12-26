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
#include <optional>
#include <utility>
#include <vector>

#include <QApplication>
#include <QDebug>
#include <QEvent>
#include <QMap>
#include <QScopeGuard>
#include <QString>
#include <QTableView>
#include <QTextStream>
#include <QTranslator>
#include <QtTest/QtTest>
#include <QVector>
#include <QWidget>

#include "Application.h"
#include "calculations/Algorithms.h"
#include "calculations/Priming.h"
#include "measurement/PhysicalConstants.h"
#include "calculations/RefractometerMethods.h"
#include "Localization.h"
#include "PersistentSettings.h"
#include "measurement/CurrencyAmount.h"
#include "measurement/Measurement.h"
#include "measurement/NonPhysicalQuantity.h"
#include "measurement/Unit.h"
#include "measurement/UnitSystem.h"
#include "model/BrewLog.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Recipe.h"
#include "model/Water.h"
#include "qtModels/tableModels/WaterTableModel.h"
#include "unitTests/TestData.h"
#include "unitTests/TestRegistry.h"
#include "utils/PropertyHelper.h"
#include "utils/TypeInfo.h"
#include "widgets/SmartAmounts.h"
#include "widgets/SmartLabel.h"
#include "widgets/SmartLineEdit.h"
#include "widgets/UnitAndScalePopUpMenu.h"

REGISTER_TEST_CLASS(MeasurementTests)

namespace {
   using UnitTests::fuzzyComp;

   //
   // There isn't a list of all units, so we have to make one.  (If you add a new Unit, please add it here!)
   //
   std::vector<std::pair<char const *, Measurement::Unit const *>> const allUnits {
      {"kilograms"               , &Measurement::Units::kilograms               },
      {"grams"                   , &Measurement::Units::grams                   },
      {"milligrams"              , &Measurement::Units::milligrams              },
      {"pounds"                  , &Measurement::Units::pounds                  },
      {"ounces"                  , &Measurement::Units::ounces                  },
      {"imperial_pounds"         , &Measurement::Units::imperial_pounds         },
      {"imperial_ounces"         , &Measurement::Units::imperial_ounces         },
      {"liters"                  , &Measurement::Units::liters                  },
      {"milliliters"             , &Measurement::Units::milliliters             },
      {"centiliters"             , &Measurement::Units::centiliters             },
      {"hectoliters"             , &Measurement::Units::hectoliters             },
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

   /**
    * \brief Pretends to be a French translation of a few unit names.  (We don't use the real translations because the
    *        test would then depend on where they are installed, and whether they are complete.)
    */
   class UnitNamesTranslator : public QTranslator {
   public:
      virtual bool isEmpty() const override { return false; }
      virtual QString translate([[maybe_unused]] char const * context,
                                char const * sourceText,
                                [[maybe_unused]] char const * disambiguation = nullptr,
                                [[maybe_unused]] int n = -1) const override {
         static QMap<QString, QString> const translations {
            {"days"            , "jours"         },
            {"d|day"           , "j|jour"        },
            {"h|hrs|hour|hours", "h|heure|heures"},
            {"weeks"           , "semaines"      },
         };
         // Per https://doc.qt.io/qt-6/qtranslator.html#translate, null string means no translation
         return translations.value(QString::fromUtf8(sourceText), QString{});
      }
   };

   /**
    * \brief Similar stand-in, with a field that can be mass or volume, for \c testAmountParsing
    */
   class ChoiceOfPhysicalQuantityTestWidget : public QWidget {
   public:
      ChoiceOfPhysicalQuantityTestWidget() :
         QWidget{},
         label_amount   {new SmartLabel   {this}},
         lineEdit_amount{new SmartLineEdit{this}} {
         SMART_FIELD_INIT_FS(ChoiceOfPhysicalQuantityTestWidget, label_amount, lineEdit_amount, double, Measurement::ChoiceOfPhysicalQuantity::Mass_Volume);
         return;
      }

      SmartLabel    * label_amount;
      SmartLineEdit * lineEdit_amount;
   };

   /**
    * \brief Similar stand-in, with fields for \c testInputCorrection and \c testTranslatedUnitNames
    */
   class InputCorrectionTestWidget : public QWidget {
   public:
      InputCorrectionTestWidget() :
         QWidget{},
         label_efficiency   {new SmartLabel   {this}},
         lineEdit_efficiency{new SmartLineEdit{this}},
         label_yield        {new SmartLabel   {this}},
         lineEdit_yield     {new SmartLineEdit{this}},
         label_gravity      {new SmartLabel   {this}},
         lineEdit_gravity   {new SmartLineEdit{this}},
         label_time         {new SmartLabel   {this}},
         lineEdit_time      {new SmartLineEdit{this}} {
         SMART_FIELD_INIT(InputCorrectionTestWidget, label_efficiency, lineEdit_efficiency, Recipe     , PropertyNames::Recipe     ::efficiency_pct    , 1);
         SMART_FIELD_INIT(InputCorrectionTestWidget, label_yield     , lineEdit_yield     , Fermentable, PropertyNames::Fermentable::fineGrindYield_pct, 1);
         SMART_FIELD_INIT_FS(InputCorrectionTestWidget, label_gravity, lineEdit_gravity, double, Measurement::PhysicalQuantity::Gravity);
         SMART_FIELD_INIT_FS(InputCorrectionTestWidget, label_time   , lineEdit_time   , double, Measurement::PhysicalQuantity::Time   );
         return;
      }

      SmartLabel    * label_efficiency;
      SmartLineEdit * lineEdit_efficiency;
      SmartLabel    * label_yield;
      SmartLineEdit * lineEdit_yield;
      SmartLabel    * label_gravity;
      SmartLineEdit * lineEdit_gravity;
      SmartLabel    * label_time;
      SmartLineEdit * lineEdit_time;
   };

   /**
    * \brief Similar stand-in, with an optional and a required field for physical quantities, for
    *        \c testInputThatIsNotANumber.
    */
   class PhysicalQuantityTestWidget : public QWidget {
   public:
      PhysicalQuantityTestWidget() :
         QWidget{},
         label_optional   {new SmartLabel   {this}},
         lineEdit_optional{new SmartLineEdit{this}},
         label_required   {new SmartLabel   {this}},
         lineEdit_required{new SmartLineEdit{this}} {
         SMART_FIELD_INIT_FS(PhysicalQuantityTestWidget, label_optional, lineEdit_optional, std::optional<double>, Measurement::PhysicalQuantity::Gravity);
         SMART_FIELD_INIT_FS(PhysicalQuantityTestWidget, label_required, lineEdit_required, double               , Measurement::PhysicalQuantity::Volume );
         return;
      }

      SmartLabel    * label_optional;
      SmartLineEdit * lineEdit_optional;
      SmartLabel    * label_required;
      SmartLineEdit * lineEdit_required;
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
   // This is an ambiguous case where the units could be US gallons or Imperial gallons.  In the absence of any other
   // context, we choose the former as they are more widely used.  (See also testUsVersusImperial.)
   // 5.5 US gallons       ≈ 20.820 litres
   // 5.5 Imperial gallons ≈ 25.004 litres
   testInput.clear();
   testInputAsStream << "5" << decimalSeparator << "500 gal";
   auto converted = Measurement::qStringToSI(testInput, // "5.500 gal"
                                             Measurement::PhysicalQuantity::Volume);
   qDebug() << Q_FUNC_INFO << testInput << "converted to" << converted;
   QVERIFY2(fuzzyComp(converted.quantity, 20.820, 0.001), "Unit conversion error (US gallons to Litres v3)");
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

   // Automatic display stays in days and rounds in the scale chosen by the boundaries.
   auto const & time = Measurement::UnitSystems::time_CoordinatedUniversalTime;
   QCOMPARE(time.displayAmount({1.0, Measurement::Units::weeks}, 0), QString{"7 days"});
   QCOMPARE(time.displayAmount({2.0, Measurement::Units::weeks}, 0), QString{"14 days"});
   QCOMPARE(time.displayAmount({5.5, Measurement::Units::minutes}, 0), QString{"6 min"});

   return;
}

void MeasurementTests::testUnitInverses() {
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

void MeasurementTests::testVolumePerMass() {
   using namespace Measurement;

   double const pound_kg = Units::pounds.toCanonical(1.0).quantity;
   double const ounce_kg = Units::ounces.toCanonical(1.0).quantity;
   double const gram_kg  = Units::grams .toCanonical(1.0).quantity;
   // There are 1,000 cubic centimeters in a liter
   double const cubicFoot_l  = std::pow(Units::feet  .toCanonical(1.0).quantity, 3) / 1000.0;
   double const cubicMeter_l = std::pow(Units::meters.toCanonical(1.0).quantity, 3) / 1000.0;
   struct TestCase {
      Unit const & unit;
      double volume_l;
      double mass_kg;
   };
   for (auto const & testCase : {
           TestCase{Units::litresPerKilogram     , 1.0                                            , 1.0     },
           TestCase{Units::litresPerGram         , 1.0                                            , gram_kg },
           TestCase{Units::cubicMetersPerKilogram, cubicMeter_l                                   , 1.0     },
           TestCase{Units::us_fluidOuncesPerOunce, Units::us_fluidOunces.toCanonical(1.0).quantity, ounce_kg},
           TestCase{Units::us_quartsPerPound     , Units::us_quarts     .toCanonical(1.0).quantity, pound_kg},
           TestCase{Units::us_gallonsPerPound    , Units::us_gallons    .toCanonical(1.0).quantity, pound_kg},
           TestCase{Units::us_gallonsPerOunce    , Units::us_gallons    .toCanonical(1.0).quantity, ounce_kg},
           TestCase{Units::cubicFeetPerPound     , cubicFoot_l                                    , pound_kg},
        }) {
      double const actual   = testCase.unit.toCanonical(1.0).quantity;
      double const expected = testCase.volume_l / testCase.mass_kg;
      QVERIFY2(fuzzyComp(actual, expected, expected * 1e-8),
               qPrintable(QString{"1 %1 is %2 L/kg but should be %3"}.arg(testCase.unit.getDisplayAbbreviation())
                                                                     .arg(actual  , 0, 'g', 12)
                                                                     .arg(expected, 0, 'g', 12)));
   }

   struct DisplayTestCase {
      double       amount_LKg;
      double       expectedQuantity;
      char const * expectedUnit;
   };
   for (auto const & testCase : {
           DisplayTestCase{ 0.1, 0.096, "floz/oz"},
           DisplayTestCase{ 1.0, 0.479, "qt/lb"  }, // Typical grain absorption
           DisplayTestCase{ 2.6, 1.246, "qt/lb"  }, // Typical mash thickness
           DisplayTestCase{ 7.0, 3.355, "qt/lb"  }, // Typical hop absorption
           DisplayTestCase{10.0, 1.198, "gal/lb" },
        }) {
      QCOMPARE(UnitSystems::volumePerMass_UsCustomary.displayAmount({testCase.amount_LKg, Units::litresPerKilogram}, 3),
               QString{"%1 %2"}.arg(displayQuantity(testCase.expectedQuantity, 3), testCase.expectedUnit));
   }
   return;
}

void MeasurementTests::testUnitsAreSmallestToLargest() {
   using namespace Measurement;

   for (auto const & mapping : physicalQuantityStringMapping) {
      for (UnitSystem const * const unitSystem : UnitSystem::getUnitSystems(static_cast<PhysicalQuantity>(mapping.key))) {
         Unit const * previous = nullptr;
         for (auto const relativeScale : unitSystem->getRelativeScales()) {
            Unit const * const unit = unitSystem->scaleUnit(relativeScale);
            QVERIFY(unit);
            // Two units can be the same size, eg ppm and mg/L, but we need to allow for rounding
            if (previous) {
               QVERIFY2(unit->toCanonical(1.0).quantity >= previous->toCanonical(1.0).quantity * (1.0 - 1e-9),
                        qPrintable(QString{"%1: %2 is after %3"}.arg(unitSystem->uniqueName,
                                                                     unit->getDisplayAbbreviation(),
                                                                     previous->getDisplayAbbreviation())));
            }
            previous = unit;
         }
      }
   }
   return;
}

void MeasurementTests::testVolumePerMassScalesUpdate() {
   using namespace Measurement;
   using RelativeScale = UnitSystem::RelativeScale;

   auto const & unitSystemSettingName = getSettingsNameUnitSystem(PhysicalQuantity::VolumePerMass);
   QVariant const originalUnitSystem    = PersistentSettings::value_ck(unitSystemSettingName);
   QVariant const originalConfigVersion = PersistentSettings::value_ck(PersistentSettings::Names::config_version);
   auto const restoreSettings = qScopeGuard([&]() {
      for (auto const fieldName : {"lineEdit_grainAbsorption", "lineEdit_hopAbsorptionLeaf", "lineEdit_hopAbsorptionPellet"}) {
         SmartAmounts::setForcedRelativeScale      ("EquipmentEditor", fieldName, std::nullopt);
         SmartAmounts::setForcedSystemOfMeasurement("EquipmentEditor", fieldName, std::nullopt);
      }
      SmartAmounts::setForcedRelativeScale("MashStepEditor"    , "lineEdit_thickness", std::nullopt);
      SmartAmounts::setForcedRelativeScale("MashStepTableModel", "WaterToGrain"      , std::nullopt);
      if (originalUnitSystem.isValid()) {
         PersistentSettings::insert_ck(unitSystemSettingName, originalUnitSystem);
      } else {
         PersistentSettings::remove_ck(unitSystemSettingName);
      }
      PersistentSettings::insert_ck(PersistentSettings::Names::config_version, originalConfigVersion);
      Application::readSystemOptions();
      return;
   });

   // Settings as they would have been written before we corrected the order of the units
   PersistentSettings::insert_ck(PersistentSettings::Names::config_version, 1);
   PersistentSettings::insert_ck(unitSystemSettingName, UnitSystems::volumePerMass_UsCustomary.uniqueName);
   SmartAmounts::setForcedRelativeScale("MashStepEditor"    , "lineEdit_thickness"          , RelativeScale::Large ); // qt/lb
   SmartAmounts::setForcedRelativeScale("MashStepTableModel", "WaterToGrain"                , RelativeScale::Small ); // ft^3/lb
   SmartAmounts::setForcedRelativeScale("EquipmentEditor"   , "lineEdit_grainAbsorption"    , RelativeScale::Medium); // gal/lb
   // This field is metric, so its setting should not be changed
   SmartAmounts::setForcedSystemOfMeasurement("EquipmentEditor", "lineEdit_hopAbsorptionLeaf", SystemOfMeasurement::Metric);
   SmartAmounts::setForcedRelativeScale      ("EquipmentEditor", "lineEdit_hopAbsorptionLeaf", RelativeScale::Small ); // m^3/kg

   auto const chosenUnit = [](char const * const owningWindowName, char const * const fieldName) -> Unit const * {
      auto const relativeScale = SmartAmounts::getForcedRelativeScale(owningWindowName, fieldName);
      return relativeScale ? SmartAmounts::getUnitSystem(owningWindowName,
                                                         fieldName,
                                                         PhysicalQuantity::VolumePerMass).scaleUnit(*relativeScale) :
                             nullptr;
   };
   // Second time around should not change anything, as we should only do the update once
   for (int ii = 0; ii < 2; ++ii) {
      Application::readSystemOptions();
      QCOMPARE(chosenUnit("MashStepEditor"    , "lineEdit_thickness"          ), &Units::us_quartsPerPound     );
      QCOMPARE(chosenUnit("MashStepTableModel", "WaterToGrain"                ), &Units::cubicFeetPerPound     );
      QCOMPARE(chosenUnit("EquipmentEditor"   , "lineEdit_grainAbsorption"    ), &Units::us_gallonsPerPound    );
      QCOMPARE(chosenUnit("EquipmentEditor"   , "lineEdit_hopAbsorptionLeaf"  ), &Units::cubicMetersPerKilogram);
      QVERIFY(!chosenUnit("EquipmentEditor"   , "lineEdit_hopAbsorptionPellet"));
      QCOMPARE(PersistentSettings::value_ck(PersistentSettings::Names::config_version).toInt(),
               PersistentSettings::latestConfigVersion);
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

void MeasurementTests::testInputThatIsNotANumber() {
   QStringList const invalidInputs{"junk", "sg", "-", ","};

   //
   // Parsing functions
   //
   bool ok = false;
   auto const & volumeUnits = Measurement::UnitSystems::volume_Metric;
   QVERIFY(fuzzyComp(volumeUnits.qstringToSI("5,5 L", Measurement::Units::liters, &ok).quantity, 5.5, 0.0001));
   QVERIFY(ok);
   QCOMPARE(volumeUnits.qstringToSI("0", Measurement::Units::liters, &ok).quantity, 0.0);
   QVERIFY2(ok, "0 is a valid number");
   for (QString const & input : invalidInputs + QStringList{""}) {
      ok = true;
      QCOMPARE(volumeUnits.qstringToSI(input, Measurement::Units::liters, &ok).quantity, 0.0);
      QVERIFY2(!ok, qPrintable(input));
      ok = true;
      Measurement::qStringToSI(input, Measurement::PhysicalQuantity::Volume, std::nullopt, std::nullopt, &ok);
      QVERIFY2(!ok, qPrintable(input));
   }

   //
   // Fields in an editor.  In normal use, correctEnteredText is called when the user leaves the field.
   //
   PhysicalQuantityTestWidget widget;
   SmartLineEdit & optionalField = *widget.lineEdit_optional;
   SmartLineEdit & requiredField = *widget.lineEdit_required;
   for (QString const & input : invalidInputs) {
      optionalField.setAmount(Measurement::Amount{1.037, Measurement::Units::specificGravity});
      QVERIFY(fuzzyComp(optionalField.getOptCanonicalQty().value_or(0.0), 1.037, 0.0001));
      optionalField.setText(input);
      QVERIFY2(!optionalField.getOptCanonicalQty(), qPrintable(input));
      ok = true;
      QVERIFY2(!optionalField.getOptValue<double>(&ok), qPrintable(input));
      QVERIFY2(!ok, qPrintable(input));
      optionalField.correctEnteredText(optionalField.getScaleInfo());
      QVERIFY2(optionalField.isBlank(), qPrintable(input));

      requiredField.setAmount(Measurement::Amount{20.0, Measurement::Units::liters});
      requiredField.setText(input);
      ok = true;
      QCOMPARE(requiredField.getNonOptCanonicalQty(&ok), 0.0);
      QVERIFY2(!ok, qPrintable(input));
      requiredField.correctEnteredText(requiredField.getScaleInfo());
      QVERIFY2(!requiredField.isBlank(), qPrintable(input));
      QCOMPARE(requiredField.getNonOptCanonicalQty(&ok), 0.0);
      QVERIFY2(ok, "Corrected text should be valid");
   }
   // 0 is a number, so it shouldn't get blanked
   optionalField.setText("0");
   optionalField.correctEnteredText(optionalField.getScaleInfo());
   QVERIFY2(optionalField.getOptCanonicalQty(), "0 should be accepted");

   //
   // Editing in a table
   //
   Fermentable fermentable{"Not A Number Test Malt"};
   auto writeProperty = [&fermentable](BtStringConst const & propertyName, QString const & input) {
      // NB: PropertyPath{propertyName} would give us a different constructor
      return PropertyHelper::writeDataToProperty(fermentable,
                                                 PropertyPath(propertyName),
                                                 Fermentable::typeLookup.getType(propertyName),
                                                 QVariant{input});
   };
   for (QString const & input : invalidInputs) {
      QVERIFY(writeProperty(PropertyNames::Fermentable::potentialYield_sg, "1,037 sg"));
      QVERIFY(fuzzyComp(fermentable.potentialYield_sg().value_or(0.0), 1.037, 0.0001));
      QVERIFY(writeProperty(PropertyNames::Fermentable::potentialYield_sg, input));
      QVERIFY2(!fermentable.potentialYield_sg(), qPrintable(input));

      QVERIFY(writeProperty(PropertyNames::Fermentable::color_srm, "5 srm"));
      QVERIFY(fuzzyComp(fermentable.color_srm(), 5.0, 0.0001));
      QVERIFY(writeProperty(PropertyNames::Fermentable::color_srm, input));
      QCOMPARE(fermentable.color_srm(), 0.0);
   }
   return;
}

void MeasurementTests::testFindNumber() {
   QLocale const usa    {QLocale::English, QLocale::UnitedStates};
   QLocale const france {QLocale::French , QLocale::France      };
   QLocale const germany{QLocale::German , QLocale::Germany     };
   // Check our assumptions about these locales
   QCOMPARE(QString{usa    .groupSeparator()}, QString{","});
   QCOMPARE(QString{germany.groupSeparator()}, QString{"."});
   QVERIFY(QString{france.groupSeparator()}.trimmed().isEmpty());

   struct TestCase {
      QString               input;
      std::optional<double> inUsa;
      std::optional<double> inFrance;
      std::optional<double> inGermany;
   };
   std::vector<TestCase> const testCases {
      // Same everywhere
      {"12"               ,      12.0  ,      12.0  ,      12.0  },
      {"5.2"              ,       5.2  ,       5.2  ,       5.2  },
      {"5,2"              ,       5.2  ,       5.2  ,       5.2  },
      {".5"               ,       0.5  ,       0.5  ,       0.5  },
      {",5"               ,       0.5  ,       0.5  ,       0.5  },
      {"5."               ,       5.0  ,       5.0  ,       5.0  },
      {"0.018"            ,       0.018,       0.018,       0.018},
      {"0,018"            ,       0.018,       0.018,       0.018},
      {"1500,5"           ,    1500.5  ,    1500.5  ,    1500.5  },
      {"1500.500"         ,    1500.5  ,    1500.5  ,    1500.5  },
      {"1.234,56"         ,    1234.56 ,    1234.56 ,    1234.56 },
      {"1,234.56"         ,    1234.56 ,    1234.56 ,    1234.56 },
      {"1,234,567"        , 1234567.0  , 1234567.0  , 1234567.0  },
      {"12,34,567.8"      , 1234567.8  , 1234567.8  , 1234567.8  }, // Indian style
      {"1 000"            ,    1000.0  ,    1000.0  ,    1000.0  },
      {"1 234,567"        ,    1234.567,    1234.567,    1234.567},
      {"1'000.5"          ,    1000.5  ,    1000.5  ,    1000.5  },
      {QString{"1"} + QChar{0x00A0} + "000", 1000.0, 1000.0, 1000.0}, // Non-breaking space
      {QString{"1"} + QChar{0x202F} + "000", 1000.0, 1000.0, 1000.0}, // Narrow non-breaking space
      {"1/2"              ,       0.5  ,       0.5  ,       0.5  },
      {"2 3/4"            ,       2.75 ,       2.75 ,       2.75 },
      {"½"                ,       0.5  ,       0.5  ,       0.5  },
      {"1½"               ,       1.5  ,       1.5  ,       1.5  },
      {"-1.5"             ,      -1.5  ,      -1.5  ,      -1.5  },
      {"−1,5"             ,      -1.5  ,      -1.5  ,      -1.5  }, // Real minus sign
      {"-0"               ,       0.0  ,       0.0  ,       0.0  },
      // Depends on the locale
      {"1,018"            ,    1018.0  ,       1.018,       1.018},
      {"1.018"            ,       1.018,       1.018,    1018.0  },
      {"1,500"            ,    1500.0  ,       1.5  ,       1.5  },
      {"1.500"            ,       1.5  ,       1.5  ,    1500.0  },
      // Not valid
      {""                 , std::nullopt, std::nullopt, std::nullopt},
      {"kg"               , std::nullopt, std::nullopt, std::nullopt},
      {"1.2.3"            , std::nullopt, std::nullopt, std::nullopt},
      {"1.5,3.2"          , std::nullopt, std::nullopt, std::nullopt},
      {"3/2"              , std::nullopt, std::nullopt, std::nullopt},
   };
   for (auto const & testCase : testCases) {
      for (auto const & [locale, expected] : std::initializer_list<std::pair<QLocale const &, std::optional<double>>>{
              {usa    , testCase.inUsa    },
              {france , testCase.inFrance },
              {germany, testCase.inGermany}
           }) {
         auto const actual = Localization::findNumber(testCase.input, locale);
         QString const message = QString{"%1 in %2 gave %3"}.arg(testCase.input,
                                                                 locale.name(),
                                                                 actual ? QString::number(actual->value, 'g', 10) :
                                                                          QString{"nothing"});
         QVERIFY2(actual.has_value() == expected.has_value(), qPrintable(message));
         if (expected) {
            QVERIFY2(fuzzyComp(actual->value, *expected, 1e-9), qPrintable(message));
         }
      }
   }

   // Check we give the right positions
   QString const input{"about -1 234,5 kg"};
   auto const number = Localization::findNumber(input);
   QVERIFY(number);
   QVERIFY(fuzzyComp(number->value, -1234.5, 1e-9));
   QCOMPARE(input.left(number->start), QString{"about "});
   QCOMPARE(input.mid (number->end  ), QString{" kg"});

   //
   // Any number that we (or Qt) might display needs to be read back correctly, whatever the locale (at least for those
   // that use the digits 0-9)
   //
   for (auto const & locale : {usa, france, germany,
                               QLocale{QLocale::Hindi     , QLocale::India      },
                               QLocale{QLocale::English   , QLocale::India      },
                               QLocale{QLocale::German    , QLocale::Switzerland},
                               QLocale{QLocale::Spanish   , QLocale::Spain      },
                               QLocale{QLocale::Portuguese, QLocale::Brazil     },
                               QLocale{QLocale::Swedish   , QLocale::Sweden     }}) {
      for (double const value : {0.0, 0.125, 1.018, 12.5, 999.0, 1000.0, 1500.0, 1234.567, 12345.0, 234567.125, -1.5}) {
         for (int const decimalPlaces : {0, 1, 3}) {
            QString const displayed = locale.toString(value, 'f', decimalPlaces);
            double const expected = QString::number(value, 'f', decimalPlaces).toDouble();
            auto const actual = Localization::findNumber(displayed, locale);
            QVERIFY2(actual && fuzzyComp(actual->value, expected, 1e-9),
                     qPrintable(QString{"%1 in %2"}.arg(displayed, locale.name())));
            QCOMPARE(actual->end, displayed.length());
         }
      }
   }
   return;
}

void MeasurementTests::testAmountParsing() {
   using namespace Measurement;

   // Second parameter is the unit used if there isn't one in the input
   auto const check = [](UnitSystem const & unitSystem,
                         Unit const & defaultUnit,
                         std::initializer_list<std::pair<char const *, std::optional<double>>> const testCases) {
      for (auto const & [input, expected] : testCases) {
         bool ok = false;
         auto const amount = unitSystem.qstringToSI(input, defaultUnit, &ok);
         QString const message = QString{"\"%1\" gave %2 (%3)"}.arg(input)
                                                               .arg(amount.quantity, 0, 'g', 10)
                                                               .arg(ok ? "ok" : "not ok");
         QVERIFY2(ok == expected.has_value(), qPrintable(message));
         QVERIFY2(fuzzyComp(amount.quantity, expected.value_or(0.0), 1e-6), qPrintable(message));
         QVERIFY2(amount.unit->isCanonical(), qPrintable(message));
      }
   };

   double constexpr lb = 0.45359237;
   double constexpr oz = 0.0283495231;
   check(UnitSystems::mass_Metric, Units::kilograms, {
      {"10"            , 10.0         },
      {"10."           , 10.0         },
      {"10 g"          , 0.01         },
      {"10g."          , 0.01         },
      {"10 GRAMS"      , 0.01         },
      {"10 gr"         , 0.01         },
      {"1 000 g"       , 1.0          },
      {"1.5 kg"        , 1.5          },
      {"5 kg of malt"  , 5.0          },
      {"2 lbs"         , 2.0 * lb     },
      {"1/2 lb"        , 0.5 * lb     },
      {"1 lb 4 oz"     , lb + 4.0 * oz},
      {"1lb4oz"        , lb + 4.0 * oz},
      {"1 lb 1/2 oz"   , lb + 0.5 * oz},
      {"10 grains"     , std::nullopt }, // Not a unit we have
      {"10 L"          , std::nullopt }, // Not a unit of mass
      {"-1 kg"         , std::nullopt },
      {"5-6 kg"        , std::nullopt },
      {"4 oz 1 lb"     , std::nullopt }, // Largest unit has to be first
      {"1 lb 4"        , std::nullopt },
   });
   check(UnitSystems::volume_Metric, Units::liters, {
      {"500 ml"        , 0.5                      },
      {"5 litres"      , 5.0                      },
      {"50 cl"         , 0.5                      },
      {"2 hl"          , 200.0                    },
   });
   check(UnitSystems::volume_UsCustomary, Units::us_gallons, {
      {"5"             , 5.0 * 3.785411784        },
      {"5 Gallons"     , 5.0 * 3.785411784        },
      {"8 fl oz"       , 8.0 * 0.029573529564112  },
      {"8 fl. oz."     , 8.0 * 0.029573529564112  },
      {"1 gal 2 qts"   , 3.785411784 + 2.0 * 0.94635294599999},
   });
   check(UnitSystems::volume_Imperial, Units::imperial_gallons, {
      {"5 gallons"     , 5.0 * 4.54609            },
   });
   check(UnitSystems::length_Metric, Units::centimeters, {
      {"6\""           , 15.24                    },
      {"5' 6\""        , 5.5 * 30.48              },
   });
   check(UnitSystems::temperature_MetricIsCelsius, Units::celsius, {
      {"-1"            , -1.0                     },
      {"-1.5 c"        , -1.5                     },
      {"14 °F"         , -10.0                    },
      {"212 ° F"       , 100.0                    },
      {"-40 deg F"     , -40.0                    },
      {"20°"           , 20.0                     },
   });
   check(UnitSystems::time_CoordinatedUniversalTime, Units::minutes, {
      {"90"            , 90.0                     },
      {"2 h"           , 120.0                    },
      {"1h30"          , 90.0                     },
      {"1 h 30 min"    , 90.0                     },
      {"1 day"         , 1440.0                   },
      {"14 d"          , 14.0 * 1440.0            },
      {"90 seconds"    , 1.5                      },
      {"1:30"          , std::nullopt             }, // Could be hours and minutes or minutes and seconds
      {"-5 min"        , std::nullopt             },
   });
   check(UnitSystems::carbonation_Volumes, Units::carbonationVolumes, {
      {"2.5 vols"      , 2.5                      },
      {"2.5 vol CO2"   , 2.5                      },
      {"4.9 g/L"       , 2.5                      },
   });
   check(UnitSystems::specificHeatCapacity_Calories, Units::caloriesPerCelsiusPerGram, {
      {"4184 J/kg·K"   , 1.0                      },
      {"4184 J/(kg K)" , 1.0                      },
      {"4184 J/kg/K"   , 1.0                      },
      {"0.5 cal/g/°C"  , 0.5                      },
      {"4.184 kJ/kg·K" , std::nullopt             },
   });
   check(UnitSystems::color_StandardReferenceMethod, Units::srm, {
      {"10 lovibond"   , 12.786                   },
      {"10 °L"         , 12.786                   },
      {"10L"           , 12.786                   },
   });
   check(UnitSystems::count_NumberOf, Units::numberOf, {
      {"3"             , 3.0                      },
      {"3 (№)"         , 3.0                      },
      {"3 packets"     , 3.0                      },
      {"3 g"           , std::nullopt             },
   });

   // Well-attenuated beers can have slightly negative apparent extract, but specific gravity itself is always positive
   bool ok = false;
   auto const finalGravity = UnitSystems::density_Plato.qstringToSI("-0,5 °P", Units::plato, &ok);
   QVERIFY(ok);
   QVERIFY2(finalGravity.quantity > 0.99 && finalGravity.quantity < 1.0,
            qPrintable(QString::number(finalGravity.quantity)));
   UnitSystems::density_SpecificGravity.qstringToSI("-1.010", Units::specificGravity, &ok);
   QVERIFY(!ok);

   // Numbers without units
   QVERIFY(fuzzyComp(extractRawFromString<double>("75.5%", &ok), 75.5, 1e-9));
   QVERIFY(ok);
   QCOMPARE(extractRawFromString<double>("-3", &ok), 0.0);
   QVERIFY(!ok);

   // Converter tool
   QCOMPARE(Unit::convertWithoutContext("2 lbs", "grams"), QString{"%1 g"}.arg(displayQuantity(2000.0 * lb, 3)));
   QCOMPARE(Unit::convertWithoutContext("-40 C", "F"), QString{"%1 °F"}.arg(displayQuantity(-40.0, 3)));
   QCOMPARE(Unit::convertWithoutContext("5 ft 6 in", "cm"), QString{"%1 cm"}.arg(displayQuantity(167.64, 3)));

   //
   // When the user switches a field between, eg, mass and volume, we should keep the number, even though the text has
   // the old units.
   //
   ChoiceOfPhysicalQuantityTestWidget choiceWidget;
   SmartLineEdit & amountField = *choiceWidget.lineEdit_amount;
   amountField.setAmount(Amount{5.0, Units::kilograms});
   amountField.selectPhysicalQuantity(PhysicalQuantity::Volume);
   QCOMPARE(amountField.getPhysicalQuantity(), PhysicalQuantity::Volume);
   QVERIFY(fuzzyComp(amountField.getNonOptCanonicalQty(&ok), 5.0, 1e-9));
   QVERIFY(ok);
   QVERIFY2(amountField.text().endsWith("L"), qPrintable(amountField.text()));
   amountField.selectPhysicalQuantity(PhysicalQuantity::Mass);
   QVERIFY(fuzzyComp(amountField.getNonOptCanonicalQty(&ok), 5.0, 1e-9));
   QVERIFY2(amountField.text().endsWith("kg"), qPrintable(amountField.text()));

   // The water table used to have its own code for this
   QTableView tableView;
   WaterTableModel waterTableModel{&tableView, true};
   auto water = std::make_shared<Water>("Amount Parsing Test Water");
   waterTableModel.add(water);
   QModelIndex const calciumIndex = waterTableModel.index(0, static_cast<int>(WaterTableModel::ColumnIndex::Calcium));
   for (auto const & [input, expected] : std::initializer_list<std::pair<char const *, double>>{
           {"50"       , 50.0},
           {"5,2"      ,  5.2},
           {"5.2"      ,  5.2},
           {"50 ppm"   , 50.0},
           {"50 mg/L"  , 50.0},
           {"1 000 ppb",  1.0},
           {"junk"     ,  0.0}
        }) {
      water->setCalcium_ppm(99.0);
      QVERIFY2(waterTableModel.setData(calciumIndex, QString{input}, Qt::EditRole), input);
      QVERIFY2(fuzzyComp(water->calcium_ppm(), expected, 1e-9),
               qPrintable(QString{"%1 gave %2"}.arg(input).arg(water->calcium_ppm())));
   }

   // What we display for carbonation should match what we store
   QCOMPARE(UnitSystems::carbonation_MassPerVolume.displayAmount({2.5, Units::carbonationVolumes}, 1),
            QString{"%1 g/L"}.arg(displayQuantity(4.9, 1)));
   return;
}

void MeasurementTests::testUnitNamesAreUnique() {
   for (auto const & [unitName, unit] : allUnits) {
      Measurement::UnitSystem const & unitSystem = unit->getUnitSystem();
      auto const [foundUnit, remainder] = Measurement::Unit::splitUnitName(unit->getDisplayAbbreviation(), unitSystem);
      // NB: Need to compare pointers here, as operator== says US Customary and Imperial pounds (etc) are equal
      QVERIFY2(foundUnit == unit, qPrintable(QString{"%1 (%2)"}.arg(unitName, unit->getDisplayAbbreviation())));
      QVERIFY2(remainder.isEmpty(), unitName);
      for (auto const & [otherUnitName, otherUnit] : allUnits) {
         if (otherUnit != unit && &otherUnit->getUnitSystem() == &unitSystem) {
            QVERIFY2(!unit->sharesNameWith(*otherUnit),
                     qPrintable(QString{"%1 and %2"}.arg(unitName, otherUnitName)));
         }
      }
   }
   return;
}

void MeasurementTests::testInputCorrection() {
   using namespace Measurement;

   auto const check = [](Unit const & unit,
                         std::initializer_list<std::pair<char const *, std::optional<double>>> const testCases) {
      for (auto const & [input, expected] : testCases) {
         bool ok = false;
         auto const amount = unit.getUnitSystem().qstringToSI(input, unit, &ok);
         QString const message = QString{"\"%1\" gave %2 (%3)"}.arg(input)
                                                               .arg(amount.quantity, 0, 'g', 10)
                                                               .arg(ok ? "ok" : "not ok");
         QVERIFY2(ok == expected.has_value(), qPrintable(message));
         if (expected) {
            QVERIFY2(fuzzyComp(amount.quantity, *expected, 1e-9), qPrintable(message));
         }
      }
   };

   check(Units::specificGravity, {
      // Already valid
      {"0"         , 0.0         },
      {"0.996"     , 0.996       },
      {"1.018"     , 1.018       },
      {"1.120"     , 1.12        },
      // Decimal point missing
      {"1018"      , 1.018       },
      {"10185"     , 1.0185      },
      {"105"       , 1.05        },
      {"998"       , 0.998       },
      {"0996"      , 0.996       },
      {"9985"      , 0.9985      },
      // Gravity points
      {"8"         , 1.008       },
      {"18"        , 1.018       },
      {"18.5 sg"   , 1.0185      },
      // Something else
      {"500"       , std::nullopt},
      {"5000"      , std::nullopt},
      // Other units are not affected, even though the number would have been corrected if it were sg
      {"18 points" , 1.018       },
      {"150 points", 1.15        },
   });
   check(Units::gravityPoints, {
      {"48"        , 1.048       },
      {"-2"        , 0.998       },
      {"1048"      , 1.048       },
      {"998"       , 0.998       },
   });
   bool ok = false;
   auto const twelvePlato = UnitSystems::density_Plato.qstringToSI("12", Units::plato, &ok);
   QVERIFY(ok);
   QVERIFY2(fuzzyComp(twelvePlato.quantity, 1.0484, 0.0001), qPrintable(QString::number(twelvePlato.quantity)));
   check(Units::plato, {{"1048", std::nullopt}});
   check(Units::brix , {{"1048", std::nullopt}});
   check(Units::pH, {
      {"5.2"       , 5.2         },
      {"14"        , 14.0        },
      {"52"        , 5.2         },
      {"535"       , 5.35        },
      {"5350"      , std::nullopt},
   });
   check(Units::caloriesPerCelsiusPerGram, {
      {"0.12"      , 0.12        },
      {"1"         , 1.0         },
      {"4184"      , 1.0         },
      {"502.08"    , 0.12        },
   });
   check(Units::btuPerFahrenheitPerPound, {{"4184", 1.0}});
   check(Units::joulesPerKelvinPerKg    , {{"4184", 1.0}});

   //
   // Percentages.  Same input for all of these, but only some should be corrected.
   //
   TypeInfo const & efficiency   = Recipe     ::typeLookup.getType(PropertyNames::Recipe     ::efficiency_pct    );
   TypeInfo const & yield        = Fermentable::typeLookup.getType(PropertyNames::Fermentable::fineGrindYield_pct);
   TypeInfo const & alphaAcid    = Hop        ::typeLookup.getType(PropertyNames::Hop        ::alpha_pct         );
   QCOMPARE(extractRawFromString("0,75", efficiency).value<double>(), 75.0);
   QCOMPARE(extractRawFromString("0,99", efficiency).value<double>(), 99.0);
   // 1 is ambiguous, so we leave it alone.  (In our default content, rhubarb has a yield of 1%.)
   QCOMPARE(extractRawFromString("1"   , efficiency).value<double>(), 1.0);
   QCOMPARE(extractRawFromString("75"  , efficiency).value<double>(), 75.0);
   QCOMPARE(extractRawFromString("0"   , efficiency).value<double>(), 0.0);
   QCOMPARE(extractRawFromString("0,75", yield     ).value<std::optional<double>>(), std::optional<double>{75.0});
   QCOMPARE(extractRawFromString("1"   , yield     ).value<std::optional<double>>(), std::optional<double>{1.0});
   QCOMPARE(extractRawFromString(""    , yield     ).value<std::optional<double>>(), std::optional<double>{});
   QCOMPARE(extractRawFromString("0,75", alphaAcid ).value<double>(), 0.75);

   //
   // The above is what we use in tables.  Now check that we get the same thing when typing in an editor field.
   //
   InputCorrectionTestWidget widget;
   SmartLineEdit & efficiencyField = *widget.lineEdit_efficiency;
   efficiencyField.setText("0,75");
   efficiencyField.onLineChanged();
   QCOMPARE(efficiencyField.getNonOptValue<double>(), 75.0);
   QVERIFY2(efficiencyField.text().startsWith("75"), qPrintable(efficiencyField.text()));
   SmartLineEdit & yieldField = *widget.lineEdit_yield;
   yieldField.setText("0.8");
   yieldField.onLineChanged();
   QCOMPARE(yieldField.getOptValue<double>(), std::optional<double>{80.0});
   yieldField.setText("1");
   yieldField.onLineChanged();
   QCOMPARE(yieldField.getOptValue<double>(), std::optional<double>{1.0});
   SmartLineEdit & gravityField = *widget.lineEdit_gravity;
   for (auto const input : {"1.018", "1018", "18"}) {
      gravityField.setText(input);
      // It shouldn't matter whether we read the value before or after the field has corrected the text
      QVERIFY2(fuzzyComp(gravityField.getNonOptCanonicalQty(), 1.018, 1e-9), input);
      gravityField.onLineChanged();
      QVERIFY2(fuzzyComp(gravityField.getNonOptCanonicalQty(), 1.018, 1e-9), input);
      QVERIFY2(gravityField.text().startsWith("1,018"), qPrintable(gravityField.text()));
   }
   gravityField.setText("500");
   gravityField.onLineChanged();
   QCOMPARE(gravityField.getNonOptCanonicalQty(), 0.0);

   //
   // If we are given an amount that we would have corrected if the user typed it, then we should leave it alone, as
   // something like changing units or decimal places should not change the data.
   //
   efficiencyField.setQuantity(0.75);
   efficiencyField.onLineChanged();
   QCOMPARE(efficiencyField.getNonOptValue<double>(), 0.75);
   return;
}

void MeasurementTests::testUsVersusImperial() {
   using namespace Measurement;

   double constexpr usGallon       = 3.785411784;
   double constexpr imperialGallon = 4.54609;

   // Restore the user's setting even if one of the tests below fails
   UnitSystem const & originalUnitSystem = getDisplayUnitSystem(PhysicalQuantity::Volume);
   auto const restoreUnitSystem = qScopeGuard([&originalUnitSystem]() {
      setDisplayUnitSystem(PhysicalQuantity::Volume, originalUnitSystem);
      return;
   });

   struct TestCase {
      UnitSystem const & userSetting;
      UnitSystem const & fieldUnitSystem;
      Unit const & fieldUnit;
      double expectedLitres;
   };
   std::vector<TestCase> const testCases {
      {UnitSystems::volume_Metric     , UnitSystems::volume_Metric     , Units::liters          , usGallon      },
      {UnitSystems::volume_UsCustomary, UnitSystems::volume_UsCustomary, Units::us_gallons      , usGallon      },
      {UnitSystems::volume_Imperial   , UnitSystems::volume_Imperial   , Units::imperial_gallons, imperialGallon},
      // Field has its own setting.  If it's metric, we should look at the user's general preference.
      {UnitSystems::volume_Imperial   , UnitSystems::volume_Metric     , Units::liters          , imperialGallon},
      {UnitSystems::volume_Imperial   , UnitSystems::volume_UsCustomary, Units::us_gallons      , usGallon      },
      {UnitSystems::volume_Metric     , UnitSystems::volume_Imperial   , Units::imperial_gallons, imperialGallon},
   };
   for (auto const & testCase : testCases) {
      setDisplayUnitSystem(PhysicalQuantity::Volume, testCase.userSetting);
      double const actual = testCase.fieldUnitSystem.qstringToSI("1 gal", testCase.fieldUnit).quantity;
      QVERIFY2(fuzzyComp(actual, testCase.expectedLitres, 1e-9),
               qPrintable(QString{"User: %1; field: %2; got: %3"}.arg(testCase.userSetting.uniqueName,
                                                                      testCase.fieldUnitSystem.uniqueName)
                                                                 .arg(actual)));
   }

   // Converter tool should give consistent answers
   auto const convert = [](char const * const from, char const * const to) {
      return Unit::convertWithoutContext(from, to);
   };
   auto const expected = [](double const quantity, char const * const unitName) {
      return QString{"%1 %2"}.arg(displayQuantity(quantity, 3), unitName);
   };
   setDisplayUnitSystem(PhysicalQuantity::Volume, UnitSystems::volume_Metric);
   QCOMPARE(convert("5 gal"   , "L"   ), expected(5.0 * usGallon      , "L"   ));
   QCOMPARE(convert("5 L"     , "gal" ), expected(5.0 / usGallon      , "gal" ));
   QCOMPARE(convert("5 gal"   , "floz"), expected(640.0               , "floz"));
   QCOMPARE(convert("5 gal"   , "qt"  ), expected(20.0                , "qt"  ));
   setDisplayUnitSystem(PhysicalQuantity::Volume, UnitSystems::volume_Imperial);
   QCOMPARE(convert("5 gal"   , "L"   ), expected(5.0 * imperialGallon, "L"   ));
   QCOMPARE(convert("5 gal"   , "floz"), expected(800.0               , "floz"));
   return;
}

void MeasurementTests::testTranslatedUnitNames() {
   using namespace Measurement;

   auto const & time = UnitSystems::time_CoordinatedUniversalTime;
   Amount const twoWeeks{14.0, Units::days};

   InputCorrectionTestWidget widget;
   SmartLineEdit & timeField = *widget.lineEdit_time;
   timeField.setAmount(twoWeeks);
   QVERIFY2(timeField.text().endsWith("days"), qPrintable(timeField.text()));

   auto const checkAll = [&time](std::initializer_list<std::pair<char const *, double>> const testCases) {
      for (auto const & [input, expectedMinutes] : testCases) {
         bool ok = false;
         double const actual = time.qstringToSI(input, Units::minutes, &ok).quantity;
         QVERIFY2(ok, input);
         QVERIFY2(fuzzyComp(actual, expectedMinutes, 1e-9), input);
      }
   };

   {
      UnitNamesTranslator translator;
      QVERIFY(qApp->installTranslator(&translator));
      auto const removeTranslator = qScopeGuard([&translator]() {
         qApp->removeTranslator(&translator);
         return;
      });

      QCOMPARE(Units::days.getDisplayAbbreviation(), QString{"jours"});
      QVERIFY(time.displayAmount(twoWeeks, 0).endsWith("jours"));
      checkAll({
         {"14 jours"  , 14.0 * 1440.0},
         {"1 jour"    ,        1440.0},
         {"1 J"       ,        1440.0},
         {"2 semaines", 14.0 * 1440.0},
         {"2 heures"  ,         120.0},
         {"1h30"      ,          90.0},
         // English should still work
         {"14 days"   , 14.0 * 1440.0},
         {"14 d"      , 14.0 * 1440.0},
         {"2 hours"   ,         120.0},
         // As should things that aren't translated
         {"90 min"    ,          90.0},
         {"90 seconds",           1.5},
      });
      QCOMPARE(Unit::convertWithoutContext("2 jours", "heures"), QString{"%1 hr"}.arg(displayQuantity(48.0, 3)));

      // Field should update itself, without changing the amount
      QEvent languageChange{QEvent::LanguageChange};
      QApplication::sendEvent(&timeField, &languageChange);
      QVERIFY2(timeField.text().endsWith("jours"), qPrintable(timeField.text()));
      QCOMPARE(timeField.getNonOptCanonicalQty(), 14.0 * 1440.0);
   }

   // Now we're back in English
   QCOMPARE(Units::days.getDisplayAbbreviation(), QString{"days"});
   bool ok = true;
   time.qstringToSI("14 jours", Units::minutes, &ok);
   QVERIFY(!ok);
   QEvent languageChange{QEvent::LanguageChange};
   QApplication::sendEvent(&timeField, &languageChange);
   QVERIFY2(timeField.text().endsWith("days"), qPrintable(timeField.text()));
   return;
}

void MeasurementTests::testNameForMidSentence() {
   QCOMPARE(Localization::nameForMidSentence("Hop"       , "en"), QString{"hop"       });
   QCOMPARE(Localization::nameForMidSentence("Équipement", "fr"), QString{"équipement"});
   QCOMPARE(Localization::nameForMidSentence("Хмель"     , "ru"), QString{"хмель"     });
   QCOMPARE(Localization::nameForMidSentence("Hopfen"    , "de"), QString{"Hopfen"    });
   // Unit tests are run with the language set to English
   QCOMPARE(Localization::nameForMidSentence("Mash Step"), QString{"mash step"});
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
   // We accept either decimal separator (as this test runs with French locale)
   QCOMPARE((CurrencyAmount{QString{"7.90 €"}}).m_totalAsCents, 790);
   QCOMPARE((CurrencyAmount{QString{"€7,90"}}).m_totalAsCents, 790);
   QCOMPARE((CurrencyAmount{QString{"1 234,56 €"}}).m_totalAsCents, 123456);
   // Whatever we display, we should be able to read back
   CurrencyAmount const largeAmount{"EUR", 1234567.89};
   QCOMPARE((CurrencyAmount{largeAmount.asDisplayable()}).m_totalAsCents, largeAmount.m_totalAsCents);

   //
   // Currency codes we corrected
   //
   QCOMPARE(CurrencyInfo::getFromIsoAlphabeticCode("ZWG")->m_isoNumericCode, QString{"924"});
   QCOMPARE(CurrencyInfo::getFromIsoAlphabeticCode("SLE")->m_isoNumericCode, QString{"925"});
   return;
}
