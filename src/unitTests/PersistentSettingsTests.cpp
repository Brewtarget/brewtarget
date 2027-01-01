/*======================================================================================================================
 * unitTests/PersistentSettingsTests.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "unitTests/PersistentSettingsTests.h"

#include <utility> // For std::pair

#include <QByteArray>
#include <QList>
#include <QLocale>
#include <QSet>
#include <QString>
#include <QVariant>
#include <QtTest/QtTest>

#include "calculations/IbuMethods.h"
#include "config/PersistentSettings.h"
#include "config/PersistentSettingsMigrator.h"
#include "database/Database.h"
#include "editors/EquipmentEditor.h"
#include "editors/MashStepEditor.h"
#include "Localization.h"
#include "measurement/Measurement.h"
#include "measurement/PhysicalQuantity.h"
#include "measurement/Unit.h"
#include "measurement/UnitSystem.h"
#include "unitTests/TestRegistry.h"
#include "widgets/SmartAmounts.h"
#include "widgets/SmartLabel.h"

REGISTER_TEST_CLASS(PersistentSettingsTests)

namespace {
   using Measurement::PhysicalQuantity;
   using Measurement::Unit;
   using Measurement::UnitSystem;
   using Measurement::UnitSystems::volume_Metric;
   using Measurement::UnitSystems::volume_UsCustomary;
   using Measurement::UnitSystems::volumePerMass_UsCustomary;
   using PersistentSettings::Extension;
   using RelativeScale = Measurement::UnitSystem::RelativeScale;

   //
   // NB: We use hard-coded setting names and values in most of these tests, as we are checking what is actually stored.
   //
   struct Setting {
      QString   key;
      QString   section   = QString{};
      Extension extension = Extension::NONE;

      bool isSet() const {
         return PersistentSettings::contains(this->key, this->section, this->extension);
      }
      QString read() const {
         return PersistentSettings::value(this->key, QVariant{"[Not set]"}, this->section, this->extension).toString();
      }
      void write(QVariant const & value) const {
         PersistentSettings::insert(this->key, value, this->section, this->extension);
         return;
      }
      void remove() const {
         PersistentSettings::remove(this->key, this->section, this->extension);
         return;
      }
   };

   Setting const configVersion         {"config_version"};
   Setting const oldDatabaseType       {"dbType"        };
   Setting const databaseType          {"databaseType"  };
   Setting const dateFormat            {"date_format"   };
   Setting const converted             {"converted"     };
   Setting const deleteWhat            {"deletewhat"    };
   Setting const mashHopAdjustment     {"mashHopAdjustment"     };
   Setting const firstWortHopAdjustment{"firstWortHopAdjustment"};
   Setting const volumePerMassSystem   {"unitSystem_volumePerMass"};
   Setting const thicknessUnit         {"label_thickness"             , "MashStepEditor"    , Extension::SCALE};
   Setting const thicknessTableUnit    {"WaterToGrain"                , "MashStepTableModel", Extension::SCALE};
   Setting const grainAbsorptionUnit   {"label_grainAbsorption"       , "EquipmentEditor"   , Extension::SCALE};
   Setting const hopAbsorptionUnit     {"label_hopAbsorptionLeaf"     , "EquipmentEditor"   , Extension::SCALE};
   Setting const hopAbsorptionSystem   {"label_hopAbsorptionLeaf"     , "EquipmentEditor"   , Extension::UNIT };
   Setting const testFieldUnit         {"testField"                   , "TestWindow"        , Extension::SCALE};
   Setting const testFieldSystem       {"testField"                   , "TestWindow"        , Extension::UNIT };

   /**
    * \brief Removes all the settings we use in these tests and then, on destruction, puts them back how they were
    */
   class CleanSettings {
   public:
      CleanSettings() {
         for (Setting const * const setting : {&configVersion, &oldDatabaseType, &databaseType, &dateFormat, &converted, &deleteWhat,
                                    &mashHopAdjustment, &firstWortHopAdjustment, &volumePerMassSystem,
                                    &thicknessUnit, &thicknessTableUnit, &grainAbsorptionUnit,
                                    &hopAbsorptionUnit, &hopAbsorptionSystem, &testFieldUnit, &testFieldSystem}) {
            this->clear(*setting);
         }
         return;
      }

      ~CleanSettings() {
         for (auto const & [setting, value] : this->originalValues) {
            if (value.isValid()) {
               setting.write(value);
            } else {
               setting.remove();
            }
         }
         for (auto const unitSystem : this->originalUnitSystems) {
            Measurement::setDisplayUnitSystem(unitSystem->getPhysicalQuantity(), *unitSystem);
         }
         Localization::setDateFormat(this->originalDateFormat);
         QLocale::setDefault(this->originalLocale);
         return;
      }

      //! \brief Remove a setting that isn't in the list in the constructor, and put it back at the end of the test
      void clear(Setting const & setting) {
         this->originalValues.append({setting,
                                      PersistentSettings::value(setting.key,
                                                                QVariant{},
                                                                setting.section,
                                                                setting.extension)});
         setting.remove();
         return;
      }

   private:
      QList<std::pair<Setting, QVariant>> originalValues;
      QList<UnitSystem const *> const originalUnitSystems {
         &Measurement::getDisplayUnitSystem(PhysicalQuantity::Volume       ),
         &Measurement::getDisplayUnitSystem(PhysicalQuantity::VolumePerMass)
      };
      Localization::NumericDateFormat const originalDateFormat = Localization::getDateFormat();
      QLocale const originalLocale;
   };

   //! \brief Unit, if any, that the user chose for displaying a field, or \c nullptr if there isn't one
   Unit const * chosenUnit(Setting const & setting, PhysicalQuantity const physicalQuantity) {
      QByteArray const owningWindowName = setting.section.toLatin1();
      QByteArray const fieldName        = setting.key    .toLatin1();
      auto const relativeScale = SmartAmounts::getForcedRelativeScale(owningWindowName, fieldName, physicalQuantity);
      return relativeScale ?
         SmartAmounts::getUnitSystem(owningWindowName, fieldName, physicalQuantity).scaleUnit(*relativeScale) : nullptr;
   }

   //! \brief As above, but for a real field.  We do this via the label because that's where the user makes the choice.
   Unit const * chosenUnit(SmartLabel const & label) {
      auto const relativeScale = label.getForcedRelativeScale();
      return relativeScale ? label.getDisplayUnitSystem().scaleUnit(*relativeScale) : nullptr;
   }
}

class PersistentSettingsTests::impl {
public:
   impl() = default;
   ~impl() = default;
};

PersistentSettingsTests::PersistentSettingsTests() :
   UnitTests::TestClassBase(),
   pimpl{std::make_unique<impl>()} {
   return;
}

PersistentSettingsTests::~PersistentSettingsTests() = default;

void PersistentSettingsTests::testMigrateNumbersToStrings() {
   struct TestCase {
      int     oldConfigVersion;
      int     oldDatabaseType;
      QString databaseType;
      int     oldDateFormat;
      QString dateFormat;
   };
   for (auto const & testCase : {
           // Version 0 had different numbers for the database type
           TestCase{0, 0, "SQLite"    , 256, "YearMonthDay"},
           TestCase{0, 1, "PostgreSQL", 257, "MonthDayYear"},
           TestCase{1, 1, "SQLite"    , 258, "DayMonthYear"},
           TestCase{1, 2, "PostgreSQL", 256, "YearMonthDay"},
           TestCase{2, 1, "SQLite"    , 257, "MonthDayYear"},
           TestCase{2, 2, "PostgreSQL", 258, "DayMonthYear"},
           // Invalid values
           TestCase{2, 9, "[Not set]" , 0  , "[Not set]"   },
        }) {
      CleanSettings cleanSettings;
      configVersion  .write(testCase.oldConfigVersion);
      // Everything read in from a config file is a string
      oldDatabaseType.write(QString::number(testCase.oldDatabaseType));
      dateFormat     .write(QString::number(testCase.oldDateFormat));
      converted      .write("Sat Dec 26 2026");
      deleteWhat     .write("1");
      PersistentSettingsMigrator::migrate();
      QCOMPARE(databaseType.read(), testCase.databaseType);
      QCOMPARE(dateFormat  .read(), testCase.dateFormat  );
      QVERIFY(!oldDatabaseType.isSet());
      QVERIFY(!converted      .isSet());
      QVERIFY(!deleteWhat     .isSet());
      QCOMPARE(configVersion.read(), QString::number(PersistentSettingsMigrator::latestVersion));
   }
   return;
}

void PersistentSettingsTests::testVolumePerMassScalesUpdate() {
   CleanSettings cleanSettings;

   // Settings as they would have been written before we corrected the order of the units
   configVersion      .write("1");
   volumePerMassSystem.write("specificVolume_UsCustomary");
   thicknessUnit      .write("scaleLarge" ); // qt/lb
   thicknessTableUnit .write("scaleSmall" ); // ft^3/lb
   grainAbsorptionUnit.write("scaleMedium"); // gal/lb
   // This field is metric, so its setting should not be changed
   hopAbsorptionSystem.write("Metric"     );
   hopAbsorptionUnit  .write("scaleSmall" ); // m^3/kg

   PersistentSettingsMigrator::migrate();

   Measurement::setDisplayUnitSystem(PhysicalQuantity::VolumePerMass, volumePerMass_UsCustomary);
   QCOMPARE(chosenUnit(thicknessUnit      , PhysicalQuantity::VolumePerMass), &Measurement::Units::us_quartsPerPound     );
   QCOMPARE(chosenUnit(thicknessTableUnit , PhysicalQuantity::VolumePerMass), &Measurement::Units::cubicFeetPerPound     );
   QCOMPARE(chosenUnit(grainAbsorptionUnit, PhysicalQuantity::VolumePerMass), &Measurement::Units::us_gallonsPerPound    );
   QCOMPARE(chosenUnit(hopAbsorptionUnit  , PhysicalQuantity::VolumePerMass), &Measurement::Units::cubicMetersPerKilogram);

   // Check that we have been using the same setting names as the fields themselves
   EquipmentEditor const equipmentEditor{nullptr};
   MashStepEditor  const mashStepEditor {nullptr};
   QCOMPARE(chosenUnit(*equipmentEditor.label_grainAbsorption  ), &Measurement::Units::us_gallonsPerPound    );
   QCOMPARE(chosenUnit(*equipmentEditor.label_hopAbsorptionLeaf), &Measurement::Units::cubicMetersPerKilogram);
   QCOMPARE(chosenUnit(*mashStepEditor .label_thickness        ), &Measurement::Units::us_quartsPerPound     );
   return;
}

void PersistentSettingsTests::testMigrateUnitsForFields() {
   struct TestCase {
      QString window;
      QString field;
      QString globalSetting;
      QString globalUnitSystem;
      QString fieldSystem;
      QString oldValue;
      QString newValue;
   };
   for (auto const & testCase : {
           // Same old value, but different meanings
           TestCase{"EquipmentEditor"  , "label_kettleWeight" , "unitSystem_weight"  , "mass_Metric"       , ""     , "scaleSmall", "grams"          },
           TestCase{"EquipmentEditor"  , "label_kettleWeight" , "unitSystem_weight"  , "mass_UsCustomary"  , ""     , "scaleSmall", "pounds"         },
           TestCase{"EquipmentEditor"  , "label_kettleWeight" , "unitSystem_weight"  , "mass_Imperial"     , ""     , "scaleSmall", "imperial_pounds"},
           TestCase{"EquipmentEditor"  , "label_fvBatchSize"  , "unitSystem_volume"  , "volume_Metric"     , ""     , "scaleSmall", "liters"         },
           TestCase{"EquipmentEditor"  , "label_fvBatchSize"  , "unitSystem_volume"  , "volume_UsCustomary", ""     , "scaleSmall", "us_tablespoons" },
           TestCase{"MashStepTableModel", "Amount"            , "unitSystem_volume"  , "volume_UsCustomary", ""     , "scaleLarge", "us_quarts"      },
           TestCase{"MainWindow", "beerColorWidget_pathLength", "unitSystem_length"  , "length_UsCustomary", ""     , "scaleSmall", "feet"           },
           TestCase{"BoilStepEditor"   , "label_stepTime"     , "unitSystem_time"    , "time_CoordinatedUniversalTime", "", "scaleMedium", "hours"    },
           TestCase{"WaterEditor"      , "label_ca"           , "unitSystem_massFractionOrConc", "massFractionOrConc_Brewing", "", "scaleMedium", "milligrams_per_liter"},
           TestCase{"MashEditor"       , "label_thickness"    , "unitSystem_volumePerMass", "specificVolume_UsCustomary", "", "scaleSmall", "us_quarts_per_pound"},
           // If the field has its own system of measurement, that's the one that matters
           TestCase{"EquipmentEditor"  , "label_fvBatchSize"  , "unitSystem_volume"  , "volume_UsCustomary", "Metric"     , "scaleSmall"     , "liters"          },
           TestCase{"EquipmentEditor"  , "label_fvBatchSize"  , "unitSystem_volume"  , "volume_Metric"     , "UsCustomary", "scaleExtraLarge", "us_gallons"      },
           TestCase{"EquipmentEditor"  , "label_fvBatchSize"  , "unitSystem_volume"  , "volume_Metric"     , "Imperial"   , "scaleExtraLarge", "imperial_gallons"},
           // If there's no global setting, the default is metric
           TestCase{"EquipmentEditor"  , "label_fvBatchSize"  , "unitSystem_volume"  , ""                  , ""           , "scaleSmall"     , "liters"          },
           // There isn't a sixth metric unit of volume
           TestCase{"EquipmentEditor"  , "label_fvBatchSize"  , "unitSystem_volume"  , "volume_Metric"     , ""           , "scaleHuge"      , "[Not set]"       },
        }) {
      Setting const globalSetting{testCase.globalSetting};
      Setting const fieldSystem  {testCase.field, testCase.window, Extension::UNIT };
      Setting const fieldUnit    {testCase.field, testCase.window, Extension::SCALE};
      CleanSettings cleanSettings;
      for (Setting const * const setting : {&globalSetting, &fieldSystem, &fieldUnit}) {
         cleanSettings.clear(*setting);
      }

      configVersion.write("2");
      if (!testCase.globalUnitSystem.isEmpty()) {
         globalSetting.write(testCase.globalUnitSystem);
      }
      if (!testCase.fieldSystem.isEmpty()) {
         fieldSystem.write(testCase.fieldSystem);
      }
      fieldUnit.write(testCase.oldValue);

      PersistentSettingsMigrator::migrate();

      QVERIFY2(fieldUnit.read() == testCase.newValue,
               qPrintable(QString{"%1 %2 %3 %4 gave %5 instead of %6"}.arg(testCase.window,
                                                                           testCase.field,
                                                                           testCase.globalUnitSystem,
                                                                           testCase.oldValue,
                                                                           fieldUnit.read(),
                                                                           testCase.newValue)));
      // What we stored should be the name of a real unit
      if (testCase.newValue != "[Not set]") {
         QVERIFY2(Measurement::Units::unitStringMapping.stringToObjectAddress(testCase.newValue),
                  qPrintable(testCase.newValue));
      }
   }
   return;
}

void PersistentSettingsTests::testMigrateRenamedFields() {
   Setting const oldName{"label_efficiency"         , "MainWindow", Extension::PRECISION};
   Setting const newName{"label_brewhouseEfficiency", "MainWindow", Extension::PRECISION};
   for (QString const decimalPlaces : {"", "3"}) {
      CleanSettings cleanSettings;
      cleanSettings.clear(oldName);
      cleanSettings.clear(newName);

      configVersion.write("2");
      if (!decimalPlaces.isEmpty()) {
         oldName.write(decimalPlaces);
      }
      PersistentSettingsMigrator::migrate();
      QCOMPARE(oldName.read(), "[Not set]");
      QCOMPARE(newName.read(), decimalPlaces.isEmpty() ? "[Not set]" : decimalPlaces);
   }
   return;
}

void PersistentSettingsTests::testMigrateOnlyOnce() {
   QString const latestVersion = QString::number(PersistentSettingsMigrator::latestVersion);
   {
      CleanSettings cleanSettings;
      configVersion      .write("1");
      volumePerMassSystem.write("specificVolume_UsCustomary");
      thicknessUnit      .write("scaleLarge");
      PersistentSettingsMigrator::migrate();
      QCOMPARE(thicknessUnit.read(), "us_quarts_per_pound");
      // If we put the old value back, nothing should happen to it as we don't do the same migration again
      thicknessUnit.write("scaleLarge");
      PersistentSettingsMigrator::migrate();
      QCOMPARE(thicknessUnit.read(), "scaleLarge");
      QCOMPARE(configVersion.read(), latestVersion);
   }
   {
      // New config file, so nothing to migrate, and we should use the defaults
      CleanSettings cleanSettings;
      PersistentSettingsMigrator::migrate();
      QCOMPARE(configVersion.read(), latestVersion);
      QVERIFY(!oldDatabaseType.isSet());
      QVERIFY(!databaseType   .isSet());
      QVERIFY(!dateFormat     .isSet());
      QCOMPARE(Database::getConfiguredDbType(), Database::DbType::SQLite);
   }
   {
      // Config file from a newer version of the software, which we should leave alone
      CleanSettings cleanSettings;
      configVersion.write("9999");
      PersistentSettingsMigrator::migrate();
      QCOMPARE(configVersion.read(), "9999");
   }
   return;
}

void PersistentSettingsTests::testDatabaseTypeAndDateFormat() {
   CleanSettings cleanSettings;

   Database::setConfiguredDbType(Database::DbType::PostgreSQL);
   QCOMPARE(databaseType.read(), "PostgreSQL");
   QCOMPARE(Database::getConfiguredDbType(), Database::DbType::PostgreSQL);
   Database::setConfiguredDbType(Database::DbType::SQLite);
   QCOMPARE(databaseType.read(), "SQLite");
   QCOMPARE(Database::getConfiguredDbType(), Database::DbType::SQLite);

   // Anything we don't understand should give us SQLite
   for (auto const badValue : {"None", "", "0", "Oracle"}) {
      databaseType.write(badValue);
      QCOMPARE(Database::getConfiguredDbType(), Database::DbType::SQLite);
   }

   for (auto const format : {Localization::YearMonthDay, Localization::DayMonthYear, Localization::MonthDayYear}) {
      Localization::setDateFormat(format);
      Localization::saveSettings();
      QCOMPARE(dateFormat.read(), Localization::numericDateFormatStringMapping[format]);
      Localization::setDateFormat(format == Localization::YearMonthDay ? Localization::DayMonthYear :
                                                                         Localization::YearMonthDay);
      Localization::loadSettings();
      QCOMPARE(Localization::getDateFormat(), format);
   }
   return;
}

void PersistentSettingsTests::testUnitsForFields() {
   CleanSettings cleanSettings;
   auto const displayField = [](double const quantity_l) {
      return Measurement::displayAmount(
         Measurement::Amount{quantity_l, Measurement::Units::liters},
         3,
         SmartAmounts::getForcedSystemOfMeasurement("TestWindow", "testField"),
         SmartAmounts::getForcedRelativeScale("TestWindow", "testField", PhysicalQuantity::Volume)
      );
   };

   // Every unit needs a unique name, otherwise we can't store it
   QSet<QString> unitNames;
   for (Unit const * const unit : Unit::getAllUnits()) {
      QString const unitName = Measurement::Units::unitStringMapping.objectAddressToString(unit);
      QVERIFY2(!unitName.isEmpty() && !unitNames.contains(unitName),
               qPrintable(QString{"%1: \"%2\""}.arg(unit->getDisplayAbbreviation(), unitName)));
      unitNames.insert(unitName);
      QCOMPARE(Measurement::Units::unitStringMapping.stringToObjectAddress(unitName), unit);
   }

   // Everything the user can choose should be saved in a way that we can read back
   for (auto const & mapping : Measurement::physicalQuantityStringMapping) {
      auto const physicalQuantity = static_cast<PhysicalQuantity>(mapping.key);
      for (UnitSystem const * const unitSystem : UnitSystem::getUnitSystems(physicalQuantity)) {
         SmartAmounts::setForcedSystemOfMeasurement("TestWindow", "testField", unitSystem->systemOfMeasurement);
         for (auto const relativeScale : unitSystem->getRelativeScales()) {
            SmartAmounts::setForcedRelativeScale("TestWindow", "testField", physicalQuantity, relativeScale);
            QCOMPARE(chosenUnit(testFieldUnit, physicalQuantity), unitSystem->scaleUnit(relativeScale));
         }
      }
   }
   testFieldSystem.remove();

   Measurement::setDisplayUnitSystem(PhysicalQuantity::Volume, volume_UsCustomary);
   SmartAmounts::setForcedRelativeScale("TestWindow", "testField", PhysicalQuantity::Volume, RelativeScale::Large);
   QCOMPARE(testFieldUnit.read(), "us_quarts");
   QVERIFY(displayField(20.0).endsWith("qt"));

   // If the user switches everything to metric, the choice of quarts should be ignored.  (This used to be a crash.)
   Measurement::setDisplayUnitSystem(PhysicalQuantity::Volume, volume_Metric);
   QVERIFY(!chosenUnit(testFieldUnit, PhysicalQuantity::Volume));
   QVERIFY(displayField(20.0).endsWith("L"));
   // But we should go back to it if they switch back
   Measurement::setDisplayUnitSystem(PhysicalQuantity::Volume, volume_UsCustomary);
   QCOMPARE(chosenUnit(testFieldUnit, PhysicalQuantity::Volume), &Measurement::Units::us_quarts);

   // If there is something in the config file that we don't recognise, we should ignore it
   for (auto const badValue : {"scaleLarge", "banana"}) {
      testFieldUnit.write(badValue);
      QVERIFY(!chosenUnit(testFieldUnit, PhysicalQuantity::Volume));
   }

   SmartAmounts::setForcedRelativeScale("TestWindow", "testField", PhysicalQuantity::Volume, std::nullopt);
   QVERIFY(!testFieldUnit.isSet());
   return;
}

void PersistentSettingsTests::testNumbersInOtherLocales() {
   // In some of these locales, "." is the thousands separator, so, eg, "0.125" would be 125
   for (auto const localeName : {"en_US", "fr_FR", "de_DE", "it_IT", "nl_NL", "pt_BR", "da_DK", "C"}) {
      CleanSettings cleanSettings;
      QLocale::setDefault(QLocale{localeName});
      QCOMPARE(IbuMethods::getMashHopAdjustment()     , 0.0);
      QCOMPARE(IbuMethods::getFirstWortHopAdjustment(), 1.1);
      mashHopAdjustment     .write("0.125");
      firstWortHopAdjustment.write("1.105");
      QCOMPARE(IbuMethods::getMashHopAdjustment()     , 0.125);
      QCOMPARE(IbuMethods::getFirstWortHopAdjustment(), 1.105);
      // Not something we'd ever write, but it's possible to edit the config file by hand
      mashHopAdjustment     .write("banana");
      QCOMPARE(IbuMethods::getMashHopAdjustment()     , 0.0);
   }
   return;
}
