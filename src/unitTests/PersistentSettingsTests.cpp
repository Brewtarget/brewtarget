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
#include "Localization.h"
#include "measurement/Measurement.h"
#include "measurement/PhysicalQuantity.h"
#include "measurement/Unit.h"
#include "measurement/UnitSystem.h"
#include "unitTests/TestRegistry.h"
#include "widgets/SmartAmounts.h"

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
   Setting const thicknessUnit         {"lineEdit_thickness"          , "MashStepEditor"    , Extension::SCALE};
   Setting const thicknessTableUnit    {"WaterToGrain"                , "MashStepTableModel", Extension::SCALE};
   Setting const grainAbsorptionUnit   {"lineEdit_grainAbsorption"    , "EquipmentEditor"   , Extension::SCALE};
   Setting const hopAbsorptionUnit     {"lineEdit_hopAbsorptionLeaf"  , "EquipmentEditor"   , Extension::SCALE};
   Setting const hopAbsorptionSystem   {"lineEdit_hopAbsorptionLeaf"  , "EquipmentEditor"   , Extension::UNIT };
   Setting const testFieldUnit         {"testField"                   , "TestWindow"        , Extension::SCALE};
   Setting const testFieldSystem       {"testField"                   , "TestWindow"        , Extension::UNIT };

   /**
    * \brief Removes all the settings we use in these tests and then, on destruction, puts them back how they were
    */
   class CleanSettings {
   public:
      CleanSettings() {
         for (auto const setting : {&configVersion, &oldDatabaseType, &databaseType, &dateFormat, &converted, &deleteWhat,
                                    &mashHopAdjustment, &firstWortHopAdjustment, &volumePerMassSystem,
                                    &thicknessUnit, &thicknessTableUnit, &grainAbsorptionUnit,
                                    &hopAbsorptionUnit, &hopAbsorptionSystem, &testFieldUnit, &testFieldSystem}) {
            this->originalValues.append({setting,
                                         PersistentSettings::value(setting->key,
                                                                   QVariant{},
                                                                   setting->section,
                                                                   setting->extension)});
            setting->remove();
         }
         return;
      }

      ~CleanSettings() {
         for (auto const & [setting, value] : this->originalValues) {
            if (value.isValid()) {
               setting->write(value);
            } else {
               setting->remove();
            }
         }
         for (auto const unitSystem : this->originalUnitSystems) {
            Measurement::setDisplayUnitSystem(unitSystem->getPhysicalQuantity(), *unitSystem);
         }
         Localization::setDateFormat(this->originalDateFormat);
         QLocale::setDefault(this->originalLocale);
         return;
      }

   private:
      QList<std::pair<Setting const *, QVariant>> originalValues;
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
      QCOMPARE(thicknessUnit.read(), "scaleSmall");
      // This would change the setting back if we did it again
      PersistentSettingsMigrator::migrate();
      QCOMPARE(thicknessUnit.read(), "scaleSmall");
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

   // Things as they were stored before version 3 of the config file
   struct TestCase {
      UnitSystem const & unitSystem;
      QString            oldValue;
      Unit const *       expected;
   };
   using namespace Measurement; // Makes the table below more readable
   for (auto const & testCase : {
           TestCase{UnitSystems::mass_Metric                  , "scaleSmall"     , &Units::grams                   },
           TestCase{UnitSystems::mass_UsCustomary             , "scaleSmall"     , &Units::pounds                  },
           TestCase{UnitSystems::mass_Imperial                , "scaleSmall"     , &Units::imperial_pounds         },
           TestCase{UnitSystems::volume_Metric                , "scaleSmall"     , &Units::liters                  },
           TestCase{UnitSystems::volume_UsCustomary           , "scaleExtraSmall", &Units::us_teaspoons            },
           TestCase{UnitSystems::volume_UsCustomary           , "scaleLarge"     , &Units::us_quarts               },
           TestCase{UnitSystems::volume_UsCustomary           , "scaleHuge"      , &Units::us_barrels              },
           TestCase{UnitSystems::volume_Imperial              , "scaleExtraLarge", &Units::imperial_gallons        },
           TestCase{UnitSystems::length_Metric                , "scaleSmall"     , &Units::centimeters             },
           TestCase{UnitSystems::length_UsCustomary           , "scaleSmall"     , &Units::feet                    },
           TestCase{UnitSystems::time_CoordinatedUniversalTime, "scaleMedium"    , &Units::hours                   },
           TestCase{UnitSystems::massFractionOrConc_Brewing   , "scaleMedium"    , &Units::milligramsPerLiter      },
           TestCase{UnitSystems::volumePerMass_Metric         , "scaleExtraSmall", &Units::litresPerKilogram       },
           TestCase{UnitSystems::volumePerMass_UsCustomary    , "scaleSmall"     , &Units::us_quartsPerPound       },
           TestCase{UnitSystems::energyPerVolume_Metric       , "scaleExtraLarge", &Units::kilocaloriesPer100ml    },
           TestCase{UnitSystems::energyPerVolume_UsCustomary  , "scaleSmall"     , &Units::kilocaloriesPer12us_floz},
           // Things that don't exist
           TestCase{UnitSystems::volume_Metric                , "scaleHuge"      , nullptr                         },
           TestCase{UnitSystems::volume_Metric                , "banana"         , nullptr                         },
        }) {
      testFieldSystem.write(getUniqueName(testCase.unitSystem.systemOfMeasurement));
      testFieldUnit  .write(testCase.oldValue);
      Unit const * const actual = chosenUnit(testFieldUnit, testCase.unitSystem.getPhysicalQuantity());
      QVERIFY2(actual == testCase.expected,
               qPrintable(QString{"%1 %2 gave %3"}.arg(testCase.unitSystem.uniqueName,
                                                       testCase.oldValue,
                                                       actual ? actual->getDisplayAbbreviation() : "nothing")));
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
