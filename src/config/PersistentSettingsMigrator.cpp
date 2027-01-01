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

#include <algorithm> // For std::find_if and std::max
#include <array>

#include <QDebug>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariant>

#include "config/PersistentSettings.h"

namespace {
   //
   // NOTE: A migration has to carry on working, unchanged, no matter what we subsequently do to the rest of the code.
   //       So, in the functions below, we deliberately use hard-coded strings and numbers for setting names and values,
   //       rather than constants and enums from elsewhere in the code.  Eg, the DB type used to be stored as a number,
   //       so using Database::DbType here would go wrong if someone reordered that enum.  (The same reasoning applies
   //       in DatabaseSchemaHelper.)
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

      // These are all the places we showed a volume per mass at the time.  Note that, where a field has a SmartLabel,
      // its settings are stored under the name of the label, not that of the field.
      struct Field {
         char const * owningWindowName;
         char const * fieldName;
      };
      for (auto const & field : {Field{"EquipmentEditor"   , "label_grainAbsorption"       },
                                 Field{"EquipmentEditor"   , "label_hopAbsorptionLeaf"     },
                                 Field{"EquipmentEditor"   , "label_hopAbsorptionPellet"   },
                                 Field{"MashEditor"        , "label_thickness"             },
                                 Field{"MashStepEditor"    , "label_thickness"             },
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
    * \brief When the user chooses a unit for a particular field, we used to store its position in the list of units for
    *        the relevant \c UnitSystem (eg "scaleLarge").  Now, we store the name of the unit (eg "us_quarts").  This
    *        function does the conversion.  It is part of \c migrate_to_3.
    *
    *        Old values are ambiguous.  Eg, "scaleSmall", ie the second unit in the list, could be liters, US
    *        tablespoons, grams, pounds, minutes, etc.  To know which one it is, we need to know both what a field
    *        measures (which is not in the config file) and what system of measurement it uses (which is).
    */
   void migrateUnitsForFields() {
      struct OldUnitSystem {
         QString     uniqueName;           // Used in the global setting for each physical quantity
         QString     systemOfMeasurement;  // Used in the settings for individual fields
         QStringList unitNames;
      };
      struct OldPhysicalQuantity {
         QString                    globalSettingName;
         QList<OldUnitSystem>       unitSystems; // The first one is the default
         QMap<QString, QStringList> fields;      // Key is owning window name or table model name
      };

      //
      // This is how things were in version 2 of the config file.  It should NOT be updated if we subsequently change a
      // UnitSystem or add, remove or rename a field.
      //
      // We only need to include physical quantities where at least one UnitSystem has more than one unit.  (We didn't
      // have any fields for energy per volume.)  Note that, where a field has a SmartLabel, its settings are stored
      // under the name of the label.
      //
      QList<OldPhysicalQuantity> const oldPhysicalQuantities {
         {
            .globalSettingName = "unitSystem_weight",
            .unitSystems = {
               {.uniqueName = "mass_Metric", .systemOfMeasurement = "Metric",
                .unitNames = {"milligrams", "grams", "kilograms"}},
               {.uniqueName = "mass_UsCustomary", .systemOfMeasurement = "UsCustomary",
                .unitNames = {"ounces", "pounds"}},
               {.uniqueName = "mass_Imperial", .systemOfMeasurement = "Imperial",
                .unitNames = {"imperial_ounces", "imperial_pounds"}},
            },
            .fields = {
               {"EquipmentEditor", {"label_mashTunWeight", "label_hltWeight", "label_lauterTunWeight",
                                    "label_kettleWeight"}},
               {"OgCorrectionTool", {"label_addSugar", "label_addDme"}},
               {"PitchDialog", {"label_yeast"}},
               {"PrimingDialog", {"label_equivalentSugar"}},
               {"StrikeWaterDialog", {"grainWeightInitLbl", "grainWeightLbl"}},
            },
         },
         {
            .globalSettingName = "unitSystem_volume",
            .unitSystems = {
               {.uniqueName = "volume_Metric", .systemOfMeasurement = "Metric",
                .unitNames = {"milliliters", "liters"}},
               {.uniqueName = "volume_UsCustomary", .systemOfMeasurement = "UsCustomary",
                .unitNames = {"us_teaspoons", "us_tablespoons", "us_cups", "us_quarts", "us_gallons", "us_barrels"}},
               {.uniqueName = "volume_Imperial", .systemOfMeasurement = "Imperial",
                .unitNames = {"imperial_teaspoons", "imperial_tablespoons", "imperial_cups", "imperial_quarts",
                              "imperial_gallons", "imperial_barrels"}},
            },
            .fields = {
               {"BoilEditor", {"label_preBoilSize"}},
               {"BoilTableModel", {"PreBoilSize"}},
               {"BrewLogWidget", {"label_measuredFinalVolume", "label_measuredPostBoilVolume",
                                  "label_measuredPreBoilVolume", "label_measuredVolumeIntoFermentor"}},
               {"EquipmentEditor", {"label_foundationVolume", "label_fvBatchSize", "label_kettleBoilSize",
                                    "label_kettleEvaporationPerHour", "label_lauterTunDeadspaceLoss",
                                    "label_kettleTrubChillerLoss", "label_mashTunVolume", "label_hltVolume",
                                    "label_kettleVolume", "label_fvVolume", "label_lauterTunVolume",
                                    "label_agingVesselVolume", "label_packagingVesselVolume", "label_hltLoss",
                                    "label_mashTunLoss", "label_fvLoss", "label_agingVesselLoss",
                                    "label_packagingVesselLoss", "label_kettleOutflowPerMinute"}},
               {"EquipmentTableModel", {"MashTunVolume", "KettleVolume", "FermentorVolume", "BatchSize",
                                        "BoilOffPerHour"}},
               {"MainWindow", {"label_targetBatchSize", "label_finalVolume", "label_packagedVolume",
                               "label_targetBoilSize", "label_topUpPreFermentation", "label_topUpPreBoil"}},
               {"MashEditor", {"label_totalMashWater"}},
               {"MashStepEditor", {"label_amount"}},
               {"MashStepTableModel", {"Amount", "MashVolume"}},
               {"MashTableModel", {"TotalMashWater"}},
               {"OgCorrectionTool", {"label_preBoilVolume", "label_changeBoilVolume", "label_finalBatchSize",
                                     "label_topUpPreFermentation", "label_changeTopUp", "label_changeTopUpBatchSize",
                                     "label_addSugarOrDmeBatchSize"}},
               {"OptionDialog", {"label_defaultBatchSize_l", "label_defaultPreBoilSize_l"}},
               {"PitchDialog", {"label_vol", "label_starterVol"}},
               {"PrimingDialog", {"label_beerVol"}},
               {"StrikeWaterDialog", {"waterVolumeLbl", "mashVolLbl", "mashResultLbl"}},
            },
         },
         {
            .globalSettingName = "unitSystem_length",
            .unitSystems = {
               {.uniqueName = "length_Metric", .systemOfMeasurement = "Metric",
                .unitNames = {"millimeters", "centimeters", "meters"}},
               {.uniqueName = "length_UsCustomary", .systemOfMeasurement = "UsCustomary",
                .unitNames = {"inches", "feet"}},
            },
            .fields = {
               {"EquipmentEditor", {"label_kettleInternalDiameter", "label_kettleOpeningDiameter"}},
               {"MainWindow", {"beerColorWidget_pathLength"}},
            },
         },
         {
            .globalSettingName = "unitSystem_time",
            .unitSystems = {
               {.uniqueName = "time_CoordinatedUniversalTime", .systemOfMeasurement = "UniversalStandard",
                .unitNames = {"seconds", "minutes", "hours", "days", "weeks"}},
            },
            .fields = {
               {"BoilStepEditor", {"label_stepTime", "label_rampTime"}},
               {"BoilStepTableModel", {"StepTime", "RampTime"}},
               {"FermentationStepEditor", {"label_stepTime"}},
               {"FermentationStepTableModel", {"StepTime"}},
               {"MainWindow", {"label_boilTime"}},
               {"MashEditor", {"label_totalTime"}},
               {"MashStepEditor", {"label_stepTime", "label_rampTime"}},
               {"MashStepTableModel", {"RampTime", "Time"}},
               {"MashTableModel", {"TotalTime"}},
               {"OptionDialog", {"label_defaultBoilTime"}},
               {"RecipeAdditionFermentableTableModel", {"Time"}},
               {"RecipeAdditionHopTableModel", {"Time"}},
               {"RecipeAdditionMiscTableModel", {"Time"}},
            },
         },
         {
            .globalSettingName = "unitSystem_massFractionOrConc",
            .unitSystems = {
               {.uniqueName = "massFractionOrConc_Brewing", .systemOfMeasurement = "BrewingConcentration",
                .unitNames = {"parts_per_billion_mass", "parts_per_million_mass", "milligrams_per_liter"}},
            },
            .fields = {
               {"FermentableEditor", {"label_dmsP", "label_fan", "label_betaGlucan"}},
               {"RecipeWaterWidget", {"label_ca", "label_cl", "label_hco3", "label_mg", "label_na", "label_so4"}},
               {"WaterEditor", {"label_ca", "label_cl", "label_mg", "label_so4", "label_na", "label_alk",
                                "label_carbonate", "label_potassium", "label_iron", "label_nitrate", "label_nitrite",
                                "label_fluoride"}},
               {"WaterTableModel", {"Calcium", "Bicarbonate", "Sulfate", "Chloride", "Sodium", "Magnesium"}},
            },
         },
         {
            .globalSettingName = "unitSystem_volumePerMass",
            .unitSystems = {
               {.uniqueName = "specificVolume_Metric", .systemOfMeasurement = "Metric",
                .unitNames = {"litres_per_kilogram", "cubic_meters_per_kilogram", "litres_per_gram"}},
               {.uniqueName = "specificVolume_UsCustomary", .systemOfMeasurement = "UsCustomary",
                .unitNames = {"us_fluid_ounces_per_ounce", "us_quarts_per_pound", "us_gallons_per_pound",
                              "cubic_feet_per_pound", "us_gallons_per_ounce"}},
            },
            .fields = {
               {"EquipmentEditor", {"label_grainAbsorption", "label_hopAbsorptionPellet", "label_hopAbsorptionLeaf"}},
               {"MashEditor", {"label_thickness"}},
               {"MashStepEditor", {"label_thickness"}},
               {"MashStepTableModel", {"WaterToGrain"}},
            },
         },
      };
      static QStringList const oldScaleNames {
         "scaleExtraSmall", "scaleSmall", "scaleMedium", "scaleLarge", "scaleExtraLarge", "scaleHuge"
      };

      for (auto const & physicalQuantity : oldPhysicalQuantities) {
         auto const & unitSystems = physicalQuantity.unitSystems;
         auto const findUnitSystem = [&unitSystems](QString OldUnitSystem::* const member, QString const & value) {
            auto const match = std::find_if(
               unitSystems.cbegin(),
               unitSystems.cend(),
               [&](OldUnitSystem const & unitSystem) { return unitSystem.*member == value; }
            );
            return match == unitSystems.cend() ? nullptr : &*match;
         };

         OldUnitSystem const * globalUnitSystem = findUnitSystem(
            &OldUnitSystem::uniqueName,
            PersistentSettings::value(physicalQuantity.globalSettingName, QVariant{""}).toString()
         );
         if (!globalUnitSystem) {
            globalUnitSystem = &unitSystems.first();
         }

         for (auto const & [owningWindowName, fieldNames] : physicalQuantity.fields.asKeyValueRange()) {
            for (auto const & fieldName : fieldNames) {
               QString const oldValue = PersistentSettings::value(fieldName,
                                                                  QVariant{""},
                                                                  owningWindowName,
                                                                  PersistentSettings::Extension::SCALE).toString();
               qsizetype const position = oldScaleNames.indexOf(oldValue);
               if (position < 0) {
                  // Usually this is because there is no setting for this field
                  continue;
               }

               OldUnitSystem const * unitSystem = findUnitSystem(
                  &OldUnitSystem::systemOfMeasurement,
                  PersistentSettings::value(fieldName,
                                            QVariant{""},
                                            owningWindowName,
                                            PersistentSettings::Extension::UNIT).toString()
               );
               if (!unitSystem) {
                  unitSystem = globalUnitSystem;
               }

               // Second parameter of QList::value is what to return if there is nothing at the specified position
               QString const newValue = unitSystem->unitNames.value(position, QString{});
               if (newValue.isEmpty()) {
                  qWarning() <<
                     Q_FUNC_INFO << "Ignoring invalid unit" << oldValue << "for" << owningWindowName << fieldName;
                  PersistentSettings::remove(fieldName, owningWindowName, PersistentSettings::Extension::SCALE);
                  continue;
               }
               PersistentSettings::insert(fieldName,
                                          QVariant{newValue},
                                          owningWindowName,
                                          PersistentSettings::Extension::SCALE);
            }
         }
      }
      return;
   }

   /**
    * \brief Settings for individual fields are stored under the name of the field (or its label), so, when we rename
    *        one, we need to carry over the user's choice of how many decimal places to show.  (These are all
    *        percentages, so there aren't any settings for units.)  It is part of \c migrate_to_3.
    */
   void migrateRenamedFields() {
      struct RenamedField {
         QString owningWindowName;
         QString oldName;
         QString newName;
      };
      for (auto const & renamedField : {
         RenamedField{"MainWindow"   , "label_efficiency"        , "label_brewhouseEfficiency"        },
         RenamedField{"OptionDialog" , "label_defaultEfficiency" , "label_defaultBrewhouseEfficiency" },
         RenamedField{"BrewLogWidget", "label_computedEfficiency", "label_computedBrewhouseEfficiency"},
      }) {
         auto constexpr extension = PersistentSettings::Extension::PRECISION;
         if (PersistentSettings::contains(renamedField.oldName, renamedField.owningWindowName, extension)) {
            PersistentSettings::insert(renamedField.newName,
                                       PersistentSettings::value(renamedField.oldName,
                                                                 QVariant{},
                                                                 renamedField.owningWindowName,
                                                                 extension),
                                       renamedField.owningWindowName,
                                       extension);
            PersistentSettings::remove(renamedField.oldName, renamedField.owningWindowName, extension);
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
    *        The units that the user chose for individual fields were stored as positions in lists -- see
    *        \c migrateUnitsForFields.  A few fields have also been renamed -- see \c migrateRenamedFields.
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

      migrateUnitsForFields();
      migrateRenamedFields();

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
