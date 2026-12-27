/*======================================================================================================================
 * config/PersistentSettingsMigrator.cpp is part of Brewtarget, and is copyright the following authors 2019-2026:
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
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
#include "config/PersistentSettingsMigrator.h"

#include <algorithm> // For std::max
#include <array>

#include <QDebug>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariant>

#include "config/PersistentSettings.h"

namespace {
   //
   // NOTE: A migration has to carry on working, unchanged, no matter what we subsequently do to the rest of the code.  So,
   //       in the functions below, we deliberately use hard-coded strings and numbers for setting names and values,
   //       rather than constants and enums from elsewhere in the code.  Eg, the DB type used to be stored as a number, so
   //       using Database::DbType here would go wrong if someone reordered that enum.  (The same reasoning applies in
   //       DatabaseSchemaHelper.)
   //

   /**
    * \brief The numeric value for "no database" was changed from -1 to 0, so all the others had to change too
    */
   void migrate_to_1() {
      // If there is no setting, we'll use the default type of DB, so there is nothing to do
      if (PersistentSettings::contains("dbType")) {
         PersistentSettings::insert("dbType", QVariant{PersistentSettings::value("dbType", QVariant{0}).toInt() + 1});
      }
      return;
   }

   /**
    * \brief The units in \c Measurement::UnitSystems::volumePerMass_UsCustomary used to be in the wrong order.  When we
    *        corrected this, qt/lb and ft^3/lb swapped places.  Since what we stored at the time was the position of the
    *        unit in the list (eg "scaleSmall"), we need to update this for any field where the user chose one of those
    *        two units.  Otherwise, eg, a mash thickness that the user wants to see in qt/lb would be in ft^3/lb.
    */
   void migrate_to_2() {
      // NB: The stored name of this UnitSystem was (and is) not the same as the name of the variable!
      bool const usCustomaryByDefault =
         PersistentSettings::value("unitSystem_volumePerMass", QVariant{""}).toString() == "specificVolume_UsCustomary";

      // These are all the places we showed a volume per mass at the time
      struct Field {
         char const * owningWindowName;
         char const * fieldName;
      };
      for (auto const & field : {Field{"EquipmentEditor"   , "lineEdit_grainAbsorption"    },
                                 Field{"EquipmentEditor"   , "lineEdit_hopAbsorptionLeaf"  },
                                 Field{"EquipmentEditor"   , "lineEdit_hopAbsorptionPellet"},
                                 Field{"MashEditor"        , "lineEdit_thickness"          },
                                 Field{"MashStepEditor"    , "lineEdit_thickness"          },
                                 Field{"MashStepTableModel", "WaterToGrain"                }}) {
         QString const systemOfMeasurement =
            PersistentSettings::value(field.fieldName,
                                      QVariant{""},
                                      field.owningWindowName,
                                      PersistentSettings::Extension::UNIT).toString();
         bool const isUsCustomary =
            systemOfMeasurement.isEmpty() ? usCustomaryByDefault : (systemOfMeasurement == "UsCustomary");
         if (!isUsCustomary) {
            continue;
         }

         QString const oldScale = PersistentSettings::value(field.fieldName,
                                                            QVariant{""},
                                                            field.owningWindowName,
                                                            PersistentSettings::Extension::SCALE).toString();
         QString const newScale = (oldScale == "scaleLarge") ? "scaleSmall" :
                                  (oldScale == "scaleSmall") ? "scaleLarge" : oldScale;
         if (newScale != oldScale) {
            PersistentSettings::insert(field.fieldName,
                                       QVariant{newScale},
                                       field.owningWindowName,
                                       PersistentSettings::Extension::SCALE);
         }
      }
      return;
   }

   /**
    * \brief Database type and date format used to be stored as numbers, and are now stored as strings.
    *
    *        For the database type, we also change the name of the setting (from "dbType" to "databaseType").  This is
    *        because older versions of the software read a string as 0, and end up trying to connect to PostgreSQL.  With
    *        no "dbType" setting, they use SQLite (and give a clear error message if the database is too new for them).
    *
    *        We also remove a couple of settings that never did anything.
    *
    *        (NB: The scales, ie units, that the user chose for individual fields are also stored differently from this
    *        version onwards, but we can't migrate them here.  See
    *        \c PersistentSettingsMigrator::unitNameFromSavedValue.)
    */
   void migrate_to_3() {
      if (PersistentSettings::contains("dbType")) {
         static QMap<int, QString> const databaseTypes {
            {1, "SQLite"    },
            {2, "PostgreSQL"},
         };
         QVariant const oldValue = PersistentSettings::value("dbType");
         if (QString const newValue = databaseTypes.value(oldValue.toInt()); !newValue.isEmpty()) {
            PersistentSettings::insert("databaseType", QVariant{newValue});
         } else {
            qWarning() << Q_FUNC_INFO << "Ignoring invalid database type" << oldValue;
         }
         PersistentSettings::remove("dbType");
      }

      if (PersistentSettings::contains("date_format")) {
         static QMap<int, QString> const dateFormats {
            {0x100, "YearMonthDay"},
            {0x101, "MonthDayYear"},
            {0x102, "DayMonthYear"},
         };
         QVariant const oldValue = PersistentSettings::value("date_format");
         if (QString const newValue = dateFormats.value(oldValue.toInt()); !newValue.isEmpty()) {
            PersistentSettings::insert("date_format", QVariant{newValue});
         } else {
            qWarning() << Q_FUNC_INFO << "Ignoring invalid date format" << oldValue;
            PersistentSettings::remove("date_format");
         }
      }

      PersistentSettings::remove("converted" );
      PersistentSettings::remove("deletewhat");
      return;
   }

   //! \brief The first entry in the list migrates from version 0 to version 1, the second from 1 to 2, and so on
   std::array constexpr migrations {
      &migrate_to_1,
      &migrate_to_2,
      &migrate_to_3,
   };
}

int const PersistentSettingsMigrator::latestVersion = static_cast<int>(migrations.size());

void PersistentSettingsMigrator::migrate() {
   int const savedVersion =
      PersistentSettings::value_ck(PersistentSettings::Names::config_version, QVariant{0}).toInt();
   if (savedVersion > latestVersion) {
      // There's not a lot we can do about this, but it might help explain any odd behaviour
      qWarning() <<
         Q_FUNC_INFO << "Config file is version" << savedVersion << "but this version of the software only knows about "
         "versions up to" << latestVersion;
      return;
   }

   for (int version = std::max(savedVersion, 0); version < latestVersion; ++version) {
      qInfo() << Q_FUNC_INFO << "Migrating config file from version" << version << "to" << version + 1;
      migrations[version]();
      // Do this after each migration, so we never do the same one twice
      PersistentSettings::insert_ck(PersistentSettings::Names::config_version, QVariant{version + 1});
   }
   return;
}

QString PersistentSettingsMigrator::unitNameFromSavedValue(QString const & savedValue, QString const & unitSystemName) {
   static QStringList const oldScaleNames {
      "scaleExtraSmall", "scaleSmall", "scaleMedium", "scaleLarge", "scaleExtraLarge", "scaleHuge"
   };
   qsizetype const position = oldScaleNames.indexOf(savedValue);
   if (position < 0) {
      return savedValue;
   }

   //
   // These are the units in each UnitSystem as they were in version 2 of the config file.  This should NOT be updated
   // if we subsequently change a UnitSystem.  (The first thing on each line is UnitSystem::uniqueName, which isn't
   // always the same as the name of the variable.)
   //
   static QMap<QString, QStringList> const oldUnits {
      {"mass_Metric"                  , {"milligrams", "grams", "kilograms"}},
      {"mass_UsCustomary"             , {"ounces", "pounds"}},
      {"mass_Imperial"                , {"imperial_ounces", "imperial_pounds"}},
      {"volume_Metric"                , {"milliliters", "liters"}},
      {"volume_UsCustomary"           , {"us_teaspoons", "us_tablespoons", "us_cups", "us_quarts", "us_gallons",
                                         "us_barrels"}},
      {"volume_Imperial"              , {"imperial_teaspoons", "imperial_tablespoons", "imperial_cups",
                                         "imperial_quarts", "imperial_gallons", "imperial_barrels"}},
      {"length_Metric"                , {"millimeters", "centimeters", "meters"}},
      {"length_UsCustomary"           , {"inches", "feet"}},
      {"time_CoordinatedUniversalTime", {"seconds", "minutes", "hours", "days", "weeks"}},
      {"massFractionOrConc_Brewing"   , {"parts_per_billion_mass", "parts_per_million_mass", "milligrams_per_liter"}},
      {"specificVolume_Metric"        , {"litres_per_kilogram", "cubic_meters_per_kilogram", "litres_per_gram"}},
      {"specificVolume_UsCustomary"   , {"us_fluid_ounces_per_ounce", "us_quarts_per_pound", "us_gallons_per_pound",
                                         "cubic_feet_per_pound", "us_gallons_per_ounce"}},
      {"energyPerVolume_Metric"       , {"kilocalories_per_liter", "kilocalories_per_50_cl", "kilocalories_per_33_cl",
                                         "kilocalories_per_25_cl", "kilocalories_per_100_ml"}},
      {"energyPerVolume_UsCustomary"  , {"kilocalories_per_16_us_floz", "kilocalories_per_12_us_floz"}},
   };
   // Second parameter of QList::value is what to return if there is nothing at the specified position
   return oldUnits.value(unitSystemName).value(position, QString{});
}
