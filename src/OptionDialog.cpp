/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * OptionDialog.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Daniel Pettersson <pettson81@gmail.com>
 *   • Greg Meess <Daedalus12@gmail.com>
 *   • Idar Lund <idarlund@gmail.com>
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Maxime Lavigne <duguigne@gmail.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Rob Taylor <robtaylor@floopily.org>
 *   • Rodrigo F Andreoli <rodrigoandriollo@gmail.com>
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#include "OptionDialog.h"

#include <algorithm>
#include <array>
#include <optional>
#include <vector>

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDebug>
#include <QFileDialog>
#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QMap>
#include <QMessageBox>
#include <QSizePolicy>
#include <QString>
#include <QTextStream>
#include <QVector>
#include <QWidget>

#include "Localization.h"
#include "Logging.h"
#include "MainWindow.h"
#include "calculations/ColorMethods.h"
#include "calculations/IbuMethods.h"
#include "config.h"
#include "config/PersistentSettings.h"
#include "database/Database.h"
#include "measurement/Measurement.h"
#include "measurement/PhysicalConstants.h"
#include "measurement/Unit.h"
#include "measurement/SystemOfMeasurement.h"
#include "measurement/UnitSystem.h"
#include "model/RecipeUtils.h"
#include "widgets/BtComboBoxEnum.h"
#include "widgets/ToggleSwitch.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_OptionDialog.cpp"
#endif

// Settings we only use in this file under the PersistentSettings::Sections::optionsDialog section
#define AddSettingName(name) namespace { BtStringConst const name{#name}; }
AddSettingName(unitsTabAdvancedMode)
#undef AddSettingName

//
// Anonymous namespace for constants, global variables and functions used only in this file
//
namespace {

   /**
    * \brief The choices offered for units in the simple mode of the "Units & Precision" tab
    */
   std::array<Measurement::SystemOfMeasurement, 2> constexpr simpleModeSystemsOfMeasurement {
      Measurement::SystemOfMeasurement::Metric,
      Measurement::SystemOfMeasurement::UsCustomary,
   };

   /**
    * \brief Whether the simple mode of the "Units & Precision" tab sets the units for \c physicalQuantity.  This is the
    *        case for physical quantities that can be measured in each of the systems in
    *        \c simpleModeSystemsOfMeasurement (eg Mass, Volume, Temperature), but not for those where the choices are
    *        not really about Metric vs US Customary (eg SRM vs EBC for Color, or SG vs Plato for Gravity).
    */
   bool simpleModeSetsUnitsFor(Measurement::PhysicalQuantity const physicalQuantity) {
      auto const unitSystems = Measurement::UnitSystem::getUnitSystems(physicalQuantity);
      return std::all_of(
         simpleModeSystemsOfMeasurement.cbegin(),
         simpleModeSystemsOfMeasurement.cend(),
         [&unitSystems](Measurement::SystemOfMeasurement const systemOfMeasurement) {
            return std::any_of(unitSystems.cbegin(),
                               unitSystems.cend(),
                               [systemOfMeasurement](Measurement::UnitSystem const * unitSystem) {
                                  return unitSystem->systemOfMeasurement == systemOfMeasurement;
                               });
         }
      );
   }

   enum DbConnectionTestStates {
      NO_CHANGE,
      NEEDS_TEST,
      TEST_FAILED,
      TEST_PASSED
   };

   /**
    * \brief Converts a list of \c SystemOfMeasurement values to the form in which \c BtComboBoxEnum::init needs them
    */
   std::vector<int> asInts(std::vector<Measurement::SystemOfMeasurement> const & systemsOfMeasurement) {
      std::vector<int> result;
      for (auto const systemOfMeasurement : systemsOfMeasurement) {
         result.push_back(static_cast<int>(systemOfMeasurement));
      }
      return result;
   }

   /**
    * \brief Item data for the "Default" option in the decimal places combo boxes.  (Other options have the number of
    *        decimal places as their item data.)
    */
   int constexpr decimalPlacesDefault = -1;

   /**
    * \brief For a given QComboBox, save the number of decimal places (or default) it has selected
    *
    * \return \c true if succeeded, \c false otherwise
    */
   bool saveComboBoxChoiceOfDecimalPlaces(QComboBox const & comboBox,
                                          Measurement::PhysicalQuantity const physicalQuantity) {
      bool okay = false;
      int const selection = comboBox.currentData().toInt(&okay);
      if (!okay || selection < decimalPlacesDefault || selection > Measurement::NumDecimalPlaces::maxValue) {
         qWarning() <<
            Q_FUNC_INFO << "Unable to interpret value" << comboBox.currentData() << "of combo box as number of "
            "decimal places for" << physicalQuantity;
         return false;
      }
      Measurement::setUserSpecifiedDecimalPlaces(
         physicalQuantity,
         selection == decimalPlacesDefault ? std::nullopt : std::optional<Measurement::NumDecimalPlaces>{selection}
      );
      return true;
   }

}

// This private implementation class holds all private non-virtual members of OptionDialog
class OptionDialog::impl {
public:

   /**
    * Constructor
    */
   explicit impl(OptionDialog & self) :
      m_self                     {self},
      qFileDialog                {&self},
      label_pgHostname           {self.groupBox_dbConfig},
      input_pgHostname           {self.groupBox_dbConfig},
      label_pgPortNum            {self.groupBox_dbConfig},
      input_pgPortNum            {self.groupBox_dbConfig},
      label_pgSchema             {self.groupBox_dbConfig},
      input_pgSchema             {self.groupBox_dbConfig},
      label_pgDbName             {self.groupBox_dbConfig},
      input_pgDbName             {self.groupBox_dbConfig},
      label_pgUsername           {self.groupBox_dbConfig},
      input_pgUsername           {self.groupBox_dbConfig},
      label_pgPassword           {self.groupBox_dbConfig},
      input_pgPassword           {self.groupBox_dbConfig},
      checkBox_savePgPassword    {self.groupBox_dbConfig},
      label_userDataDir          {self.groupBox_dbConfig},
      input_userDataDir          {self.groupBox_dbConfig},
      pushButton_browseDataDir   {self.groupBox_dbConfig},
      label_backupDir            {self.groupBox_dbConfig},
      input_backupDir            {self.groupBox_dbConfig},
      pushButton_browseBackupDir {self.groupBox_dbConfig},
      label_numBackups           {self.groupBox_dbConfig},
      spinBox_numBackups         {self.groupBox_dbConfig},
      label_frequency            {self.groupBox_dbConfig},
      spinBox_frequency          {self.groupBox_dbConfig} {
      //
      // Optimise the select file dialog to select directories
      //
      this->qFileDialog.setFileMode(QFileDialog::Directory);  // <- User can only select directories
      this->qFileDialog.setOptions(
         QFileDialog::ShowDirsOnly |        // <- Only show directories in the dialog
         QFileDialog::DontUseNativeDialog | // <- Use the Qt dialog for selecting directories as it's usually better at
                                            //    respecting all the other settings than the native dialog
         QFileDialog::HideNameFilterDetails // <- Don't have the file-types selector active, as it serves no purpose
      );                                    //    for selecting a directory
      this->qFileDialog.setFilter(QDir::AllDirs | QDir::Hidden); // <- We don't hide any directories from the user

      // PostgresSQL settings UI
      this->label_pgHostname.setObjectName(QStringLiteral("label_pgHostname"));
      this->input_pgHostname.setObjectName(QStringLiteral("input_pgHostname"));
      this->label_pgPortNum.setObjectName(QStringLiteral("label_pgPortNum"));
      this->input_pgPortNum.setObjectName(QStringLiteral("input_pgPortNum"));
      this->label_pgSchema.setObjectName(QStringLiteral("label_pgSchema"));
      this->input_pgSchema.setObjectName(QStringLiteral("input_pgSchema"));
      this->label_pgDbName.setObjectName(QStringLiteral("label_pgDbName"));
      this->input_pgDbName.setObjectName(QStringLiteral("input_pgDbName"));
      this->label_pgUsername.setObjectName(QStringLiteral("label_pgUsername"));
      this->input_pgUsername.setObjectName(QStringLiteral("input_pgUsername"));
      this->label_pgPassword.setObjectName(QStringLiteral("label_pgPassword"));
      this->input_pgPassword.setObjectName(QStringLiteral("input_pgPassword"));
      this->input_pgPassword.setEchoMode(QLineEdit::Password);
      this->checkBox_savePgPassword.setObjectName(QStringLiteral("checkBox_savePgPassword"));
      this->postgresVisible(false);

      // SQLite settings UI
      this->label_userDataDir.setObjectName(QStringLiteral("label_userDataDir"));
      this->input_userDataDir.setObjectName(QStringLiteral("input_userDataDir"));
      this->pushButton_browseDataDir.setObjectName(QStringLiteral("button_browseDataDir"));
      this->label_backupDir.setObjectName(QStringLiteral("label_backupDir"));
      this->input_backupDir.setObjectName(QStringLiteral("input_backupDir"));
      this->pushButton_browseBackupDir.setObjectName(QStringLiteral("button_browseBackupDir"));
      this->label_numBackups.setObjectName(QStringLiteral("label_numBackups"));
      this->spinBox_numBackups.setObjectName(QStringLiteral("spinBox_numBackups"));
      this->spinBox_numBackups.setMinimum(-1);
      this->spinBox_numBackups.setMaximum(9999);
      this->label_frequency.setObjectName(QStringLiteral("label_frequency"));
      this->spinBox_frequency.setObjectName(QStringLiteral("spinBox_frequency"));
      this->spinBox_frequency.setMinimum(1); // Couldn't make any semantic difference between 0 and 1. So start at 1
      this->spinBox_frequency.setMaximum(10);
      this->sqliteVisible(false);

      return;
   }

   void retranslateLanguageComboBox() {
      QVector<Localization::LanguageInfo> const & languageInfos {Localization::languageInfo()};
      for (int ii = 0; ii < languageInfos.size(); ++ii) {
         QString nameInCurrentLang = tr(languageInfos[ii].nameInEnglish);
         this->m_self.comboBox_language->setItemText(ii, nameInCurrentLang);
      }
      return;
   }

   void initLangs() {
      QVector<Localization::LanguageInfo> const & languageInfos {Localization::languageInfo()};
      for (auto langInfo : languageInfos) {
         QString nameInCurrentLang = tr(langInfo.nameInEnglish);
         this->m_self.comboBox_language->addItem(langInfo.countryFlag, nameInCurrentLang, langInfo.languageCode);
      }

      //
      // Default icon size is 16 × 16, which, besides being the wrong shape for flags, is really too small on HDPI
      // screens.  (Most country flags are 3:2 width:height, or thereabouts.  And even those that are 2:1 width:height
      // will usually still be pretty recognisable in 3:2 format.
      //
      // We probably should adapt the icon size to the display resolution by creating a font in a given (display
      // independent) point size and then querying its actual display size in pixels etc etc, as is done in
      // RangedSlider.cpp.  But in the meantime, hopefully 36 wide × 24 high is an OK compromise for the various
      // different screen resolutions commonly in use.
      //
      this->m_self.comboBox_language->setIconSize(QSize(36, 24));

      return;
   }

   /**
    * Destructor
    */
   ~impl() = default;

   void configure_unitCombos() {
      //
      // Populate the "Units & Precision" tab.  Row 0 holds the column headings (from the .ui file).  We then generate
      // one row for each PhysicalQuantity, with a combo box for the UnitSystem and one for the number of decimal
      // places.  Where a PhysicalQuantity has only one UnitSystem, there's nothing to choose, so we disable that combo
      // box, but we still show the row because the user can choose the number of decimal places.  Finally we move the
      // Date row (defined in the .ui file because date format isn't a PhysicalQuantity) below all the generated rows.
      //
      //
      // Above the rows described above, we add a toggle between simple and advanced modes, and the controls for simple
      // mode.  So the layout is:
      //    Row 0:     Advanced mode toggle
      //    Row 1:     Simple mode units (Metric / US Customary)          } Only shown in simple mode
      //    Row 2:     Simple mode decimal places                         }
      //    Row 3:     Column headings                                    }
      //    Row 4...:  One row per PhysicalQuantity                       } Only shown in advanced mode
      //    Last row:  Date
      //
      // In simple mode, the user chooses units and decimal places for all relevant PhysicalQuantity values at once.
      // Nothing about simple mode is stored: choosing something in simple mode just sets the advanced mode combo boxes
      // (which are what get saved), and the simple mode combo boxes just reflect what the advanced mode ones are set
      // to (or are blank, showing "Mixed", if the advanced settings don't all agree).
      //
      QGridLayout & layout = *this->m_self.gridLayout_units;

      this->m_unitsAdvancedModeSwitch = new ToggleSwitch{this->m_self.tab_units};
      layout.addWidget(this->m_unitsAdvancedModeSwitch, 0, 0, 1, 3, Qt::AlignLeft);

      this->m_simpleUnitsLabel     = new QLabel        {this->m_self.tab_units};
      this->m_comboBox_simpleUnits = new BtComboBoxEnum{this->m_self.tab_units};
      std::vector<int> const simpleModeOptions = asInts({simpleModeSystemsOfMeasurement.cbegin(),
                                                         simpleModeSystemsOfMeasurement.cend()});
      this->m_comboBox_simpleUnits->init("OptionDialog",
                                         "m_comboBox_simpleUnits",
                                         "OptionDialog->m_comboBox_simpleUnits",
                                         Measurement::systemOfMeasurementStringMapping,
                                         Measurement::systemOfMeasurementDisplayNames,
                                         &simpleModeOptions);
      this->m_simpleUnitsLabel->setBuddy(this->m_comboBox_simpleUnits);
      layout.addWidget(this->m_simpleUnitsLabel    , 1, 0);
      layout.addWidget(this->m_comboBox_simpleUnits, 1, 1);

      this->m_simpleDecimalPlacesLabel     = new QLabel   {this->m_self.tab_units};
      this->m_comboBox_simpleDecimalPlaces = new QComboBox{this->m_self.tab_units};
      this->m_comboBox_simpleDecimalPlaces->addItem(tr("Default"), QVariant(decimalPlacesDefault));
      for (int numDecimalPlaces = 0; numDecimalPlaces <= Measurement::NumDecimalPlaces::maxValue; ++numDecimalPlaces) {
         this->m_comboBox_simpleDecimalPlaces->addItem(QString::number(numDecimalPlaces), QVariant(numDecimalPlaces));
      }
      this->m_simpleDecimalPlacesLabel->setBuddy(this->m_comboBox_simpleDecimalPlaces);
      layout.addWidget(this->m_simpleDecimalPlacesLabel    , 2, 0);
      layout.addWidget(this->m_comboBox_simpleDecimalPlaces, 2, 1);

      // Move the column headings down from row 0 (where they are in the .ui file)
      layout.removeWidget(this->m_self.label_unitSystemHeading   );
      layout.removeWidget(this->m_self.label_decimalPlacesHeading);
      layout.addWidget(this->m_self.label_unitSystemHeading   , 3, 1);
      layout.addWidget(this->m_self.label_decimalPlacesHeading, 3, 2);

      int row = 4;
      for (auto const & ii : Measurement::physicalQuantityStringMapping) {
         auto const physicalQuantity = static_cast<Measurement::PhysicalQuantity>(ii.key);

         auto * label = new QLabel{Measurement::physicalQuantityDisplayNames[physicalQuantity], this->m_self.tab_units};

         //
         // Each UnitSystem for a given PhysicalQuantity has a different SystemOfMeasurement, so we can use the latter as
         // the options in the combo box.  Note that QMultiMap::values() returns the most recently inserted value first,
         // so we reverse to get things in the order they are defined in measurement/UnitSystem.cpp
         //
         std::vector<Measurement::SystemOfMeasurement> systemsOfMeasurement;
         for (auto const * unitSystem : Measurement::UnitSystem::getUnitSystems(physicalQuantity)) {
            systemsOfMeasurement.push_back(unitSystem->systemOfMeasurement);
         }
         std::reverse(systemsOfMeasurement.begin(), systemsOfMeasurement.end());
         std::vector<int> const unitSystemOptions = asInts(systemsOfMeasurement);

         auto * comboBox_unitSystem = new BtComboBoxEnum{this->m_self.tab_units};
         comboBox_unitSystem->init("OptionDialog",
                                   "comboBox_unitSystem",
                                   "OptionDialog->comboBox_unitSystem",
                                   Measurement::systemOfMeasurementStringMapping,
                                   Measurement::systemOfMeasurementDisplayNames,
                                   &unitSystemOptions);
         comboBox_unitSystem->setEnabled(unitSystemOptions.size() > 1);

         auto * comboBox_decimalPlaces = new QComboBox{this->m_self.tab_units};
         comboBox_decimalPlaces->addItem(tr("Default"), QVariant(decimalPlacesDefault));
         for (int numDecimalPlaces = 0; numDecimalPlaces <= Measurement::NumDecimalPlaces::maxValue; ++numDecimalPlaces) {
            comboBox_decimalPlaces->addItem(QString::number(numDecimalPlaces), QVariant(numDecimalPlaces));
         }

         label->setBuddy(comboBox_unitSystem->isEnabled() ? comboBox_unitSystem : comboBox_decimalPlaces);
         this->m_physicalQuantityLabels.push_back({physicalQuantity, label});
         layout.addWidget(label                 , row, 0);
         layout.addWidget(comboBox_unitSystem   , row, 1);
         layout.addWidget(comboBox_decimalPlaces, row, 2);
         this->m_physicalQuantityRows.push_back({physicalQuantity, label, comboBox_unitSystem, comboBox_decimalPlaces});
         ++row;

         // Keep the simple mode controls in step with the advanced ones, however the latter get changed
         QObject::connect(comboBox_unitSystem   , &QComboBox::currentIndexChanged, &this->m_self, [this]() {
            this->updateSimpleModeControls();
            return;
         });
         QObject::connect(comboBox_decimalPlaces, &QComboBox::currentIndexChanged, &this->m_self, [this]() {
            this->updateSimpleModeControls();
            return;
         });
      }

      //
      // We use QComboBox::activated (rather than currentIndexChanged) for the simple mode controls, as it is only
      // emitted when the user makes a choice, and not when we set the current index in updateSimpleModeControls.
      //
      QObject::connect(this->m_comboBox_simpleUnits        , &QComboBox::activated, &this->m_self, [this]() {
         this->applySimpleModeUnits();
         return;
      });
      QObject::connect(this->m_comboBox_simpleDecimalPlaces, &QComboBox::activated, &this->m_self, [this]() {
         this->applySimpleModeDecimalPlaces();
         return;
      });
      QObject::connect(this->m_unitsAdvancedModeSwitch, &QAbstractButton::toggled, &this->m_self, [this]() {
         this->showOrHideAdvancedUnitsControls();
         return;
      });
      // We only remember the mode if the user chose it (hence QAbstractButton::clicked rather than toggled), so that,
      // until they do, setUnitsTabMode can pick the most suitable mode for their current settings.
      QObject::connect(this->m_unitsAdvancedModeSwitch, &QAbstractButton::clicked, &this->m_self, [this]() {
         PersistentSettings::insert_ck(unitsTabAdvancedMode,
                                       this->m_unitsAdvancedModeSwitch->isChecked(),
                                       PersistentSettings::Sections::optionsDialog);
         return;
      });

      // Removing the widgets before re-adding them avoids a "moved to new layout" warning from Qt
      layout.removeWidget(this->m_self.dateLabel);
      layout.removeWidget(this->m_self.comboBox_dateFormat);
      layout.addWidget(this->m_self.dateLabel          , row, 0);
      layout.addWidget(this->m_self.comboBox_dateFormat, row, 1);
      this->retranslateUnitsTab();
      ++row;

      // Stop the grid spreading its rows out over the full height of the tab
      layout.setRowStretch(row, 1);

      // Which mode we start in depends on the user's current settings, so is set in setUnitsTabMode, called from
      // showChanges.
      return;
   }

   /**
    * \brief Set whether the "Units & Precision" tab is in simple or advanced mode.  If the user has used the toggle
    *        before, we go with what they chose last time.  Otherwise, we start in simple mode, unless their current
    *        settings can't be shown in simple mode (eg because they have chosen Metric for some things and US
    *        Customary for others).
    *
    *        This needs to be called after the advanced mode combo boxes have been set to the user's current settings.
    */
   void setUnitsTabMode() {
      this->updateSimpleModeControls();
      bool const currentSettingsAreSimple = this->m_comboBox_simpleUnits        ->currentIndex() >= 0 &&
                                            this->m_comboBox_simpleDecimalPlaces->currentIndex() >= 0;
      this->m_unitsAdvancedModeSwitch->setChecked(
         PersistentSettings::value_ck(unitsTabAdvancedMode,
                                      !currentSettingsAreSimple,
                                      PersistentSettings::Sections::optionsDialog).toBool()
      );
      // We need to call this explicitly in case setChecked didn't change anything (and so didn't emit a signal)
      this->showOrHideAdvancedUnitsControls();
      return;
   }

   /**
    * \brief Show the simple or advanced controls on the "Units & Precision" tab, depending on the toggle
    */
   void showOrHideAdvancedUnitsControls() {
      bool const advanced = this->m_unitsAdvancedModeSwitch->isChecked();
      this->m_simpleUnitsLabel            ->setVisible(!advanced);
      this->m_comboBox_simpleUnits        ->setVisible(!advanced);
      this->m_simpleDecimalPlacesLabel    ->setVisible(!advanced);
      this->m_comboBox_simpleDecimalPlaces->setVisible(!advanced);
      this->m_self.label_unitSystemHeading   ->setVisible(advanced);
      this->m_self.label_decimalPlacesHeading->setVisible(advanced);
      for (auto const & [physicalQuantity, label, comboBox_unitSystem, comboBox_decimalPlaces] : this->m_physicalQuantityRows) {
         label                 ->setVisible(advanced);
         comboBox_unitSystem   ->setVisible(advanced);
         comboBox_decimalPlaces->setVisible(advanced);
      }
      return;
   }

   /**
    * \brief Set the simple mode combo boxes to reflect the advanced mode ones.  If the advanced ones don't all agree,
    *        the corresponding simple one is set to no selection (which shows "Mixed").
    */
   void updateSimpleModeControls() {
      // We get called while the advanced mode rows are being created, before the simple mode controls exist
      if (!this->m_comboBox_simpleUnits || !this->m_comboBox_simpleDecimalPlaces) {
         return;
      }

      std::optional<Measurement::SystemOfMeasurement> commonSystemOfMeasurement;
      bool unitsAgree = true;
      std::optional<int> commonDecimalPlaces;
      bool decimalPlacesAgree = true;
      for (auto const & [physicalQuantity, label, comboBox_unitSystem, comboBox_decimalPlaces] : this->m_physicalQuantityRows) {
         if (simpleModeSetsUnitsFor(physicalQuantity)) {
            auto const systemOfMeasurement = comboBox_unitSystem->getNonOptValue<Measurement::SystemOfMeasurement>();
            if (!commonSystemOfMeasurement) {
               commonSystemOfMeasurement = systemOfMeasurement;
            } else if (*commonSystemOfMeasurement != systemOfMeasurement) {
               unitsAgree = false;
            }
         }

         int const decimalPlaces = comboBox_decimalPlaces->currentData().toInt();
         if (!commonDecimalPlaces) {
            commonDecimalPlaces = decimalPlaces;
         } else if (*commonDecimalPlaces != decimalPlaces) {
            decimalPlacesAgree = false;
         }
      }

      // If everything is, eg, Imperial, then we can't show that in simple mode
      if (unitsAgree &&
          commonSystemOfMeasurement &&
          std::find(simpleModeSystemsOfMeasurement.cbegin(),
                    simpleModeSystemsOfMeasurement.cend(),
                    *commonSystemOfMeasurement) != simpleModeSystemsOfMeasurement.cend()) {
         this->m_comboBox_simpleUnits->setValue(*commonSystemOfMeasurement);
      } else {
         this->m_comboBox_simpleUnits->setCurrentIndex(-1);
      }
      this->m_comboBox_simpleDecimalPlaces->setCurrentIndex(
         (decimalPlacesAgree && commonDecimalPlaces) ?
            this->m_comboBox_simpleDecimalPlaces->findData(QVariant(*commonDecimalPlaces)) : -1
      );
      return;
   }

   /**
    * \brief The user has chosen units in simple mode, so set the advanced mode combo boxes accordingly
    */
   void applySimpleModeUnits() {
      if (this->m_comboBox_simpleUnits->currentIndex() < 0) {
         return;
      }
      auto const systemOfMeasurement =
         this->m_comboBox_simpleUnits->getNonOptValue<Measurement::SystemOfMeasurement>();
      for (auto const & [physicalQuantity, label, comboBox_unitSystem, comboBox_decimalPlaces] : this->m_physicalQuantityRows) {
         if (simpleModeSetsUnitsFor(physicalQuantity)) {
            comboBox_unitSystem->setValue(systemOfMeasurement);
         }
      }
      return;
   }

   /**
    * \brief The user has chosen decimal places in simple mode, so set the advanced mode combo boxes accordingly
    */
   void applySimpleModeDecimalPlaces() {
      QVariant const selected = this->m_comboBox_simpleDecimalPlaces->currentData();
      if (!selected.isValid()) {
         return;
      }
      for (auto const & [physicalQuantity, label, comboBox_unitSystem, comboBox_decimalPlaces] : this->m_physicalQuantityRows) {
         comboBox_decimalPlaces->setCurrentIndex(comboBox_decimalPlaces->findData(selected));
      }
      return;
   }

   void configure_logging() {
      // Populate options on the "Logging" tab
      this->m_self.comboBox_loggingLevel->setValue(Logging::getLogLevel());
      this->m_self.checkBox_LogFileLocationUseDefault->setChecked(Logging::getLogInConfigDir());
      this->m_self.lineEdit_LogFileLocation->setText(Logging::getDirectory().absolutePath());
      this->m_self.setFileLocationState(Logging::getLogInConfigDir());
      return;
   }

   void postgresVisible(bool const canSee) {
      this->label_pgHostname.setVisible(canSee);
      this->input_pgHostname.setVisible(canSee);
      this->label_pgPortNum.setVisible(canSee);
      this->input_pgPortNum.setVisible(canSee);
      this->label_pgSchema.setVisible(canSee);
      this->input_pgSchema.setVisible(canSee);
      this->label_pgDbName.setVisible(canSee);
      this->input_pgDbName.setVisible(canSee);
      this->label_pgUsername.setVisible(canSee);
      this->input_pgUsername.setVisible(canSee);
      this->label_pgPassword.setVisible(canSee);
      this->input_pgPassword.setVisible(canSee);
      this->checkBox_savePgPassword.setVisible(canSee);
      this->label_pgPassword.setVisible(canSee);
      return;
   }

   void sqliteVisible(bool const canSee) {
      this->label_userDataDir.setVisible(canSee);
      this->input_userDataDir.setVisible(canSee);
      this->pushButton_browseDataDir.setVisible(canSee);
      this->label_backupDir.setVisible(canSee);
      this->input_backupDir.setVisible(canSee);
      this->pushButton_browseBackupDir.setVisible(canSee);
      this->label_numBackups.setVisible(canSee);
      this->spinBox_numBackups.setVisible(canSee);
      this->label_frequency.setVisible(canSee);
      this->spinBox_frequency.setVisible(canSee);
      return;
   }

   /**
    *
    */
   void clearLayout() {
      QLayoutItem * child;
      while ((child = this->m_self.gridLayout->takeAt(0)) != nullptr) {
         this->m_self.gridLayout->removeItem(child);
      }
      return;
   }

   /**
    * Determine which set of DB config params to show, based on whether PostgresSQL or SQLite is selected
    */
   void setDbDialog(Database::DbType db) {
      qDebug() <<
         Q_FUNC_INFO << "Set " << (db == Database::DbType::PostgreSQL ? "PostgresSQL" : "SQLite") << " config params visible";
      this->m_self.groupBox_dbConfig->setVisible(false);

      this->clearLayout();
      if (db == Database::DbType::PostgreSQL) {
         this->postgresVisible(true);
         this->sqliteVisible(false);

         this->m_self.gridLayout->addWidget(&this->label_pgHostname, 0, 0);
         this->m_self.gridLayout->addWidget(&this->input_pgHostname, 0, 1, 1, 2);

         this->m_self.gridLayout->addWidget(&this->label_pgPortNum, 0, 3);
         this->m_self.gridLayout->addWidget(&this->input_pgPortNum, 0, 4);

         this->m_self.gridLayout->addWidget(&this->label_pgSchema, 1, 0);
         this->m_self.gridLayout->addWidget(&this->input_pgSchema, 1, 1);

         this->m_self.gridLayout->addWidget(&this->label_pgDbName, 2, 0);
         this->m_self.gridLayout->addWidget(&this->input_pgDbName, 2, 1);

         this->m_self.gridLayout->addWidget(&this->label_pgUsername, 3, 0);
         this->m_self.gridLayout->addWidget(&this->input_pgUsername, 3, 1);

         this->m_self.gridLayout->addWidget(&this->label_pgPassword, 4, 0);
         this->m_self.gridLayout->addWidget(&this->input_pgPassword, 4, 1);

         this->m_self.gridLayout->addWidget(&this->checkBox_savePgPassword, 4, 4);

      } else {
         this->postgresVisible(false);
         this->sqliteVisible(true);

         this->m_self.gridLayout->addWidget(&this->label_userDataDir, 0, 0);
         this->m_self.gridLayout->addWidget(&this->input_userDataDir, 0, 1, 1, 2);
         this->m_self.gridLayout->addWidget(&this->pushButton_browseDataDir, 0, 3);

         this->m_self.gridLayout->addWidget(&this->label_backupDir, 1, 0);
         this->m_self.gridLayout->addWidget(&this->input_backupDir, 1, 1, 1, 2);
         this->m_self.gridLayout->addWidget(&this->pushButton_browseBackupDir, 1, 3);

         this->m_self.gridLayout->addWidget(&this->label_numBackups, 3, 0);
         this->m_self.gridLayout->addWidget(&this->spinBox_numBackups, 3, 1);

         this->m_self.gridLayout->addWidget(&this->label_frequency, 4, 0);
         this->m_self.gridLayout->addWidget(&this->spinBox_frequency, 4, 1);
      }
      this->m_self.groupBox_dbConfig->setVisible(true);
      return;
   }

   void retranslateDbDialog() {
      //PostgreSQL stuff
      this->label_pgHostname.setText(QApplication::translate("optionsDialog", "Hostname", nullptr));
      this->label_pgPortNum.setText(QApplication::translate("optionsDialog", "Port", nullptr));
      this->label_pgSchema.setText(QApplication::translate("optionsDialog", "Schema", nullptr));
      this->label_pgDbName.setText(QApplication::translate("optionsDialog", "Database", nullptr));
      this->label_pgUsername.setText(QApplication::translate("optionsDialog", "Username", nullptr));
      this->label_pgPassword.setText(QApplication::translate("optionsDialog", "Password", nullptr));
      this->checkBox_savePgPassword.setText(QApplication::translate("optionsDialog", "Save password", nullptr));

      // SQLite things
      this->label_userDataDir.setText(QApplication::translate("optionsDialog", "Data Directory", nullptr));
      this->pushButton_browseDataDir.setText(QApplication::translate("optionsDialog", "Browse", nullptr));
      this->label_backupDir.setText(QApplication::translate("optionsDialog", "Backup Directory", nullptr));
      this->pushButton_browseBackupDir.setText(QApplication::translate("optionsDialog", "Browse", nullptr));
      this->label_numBackups.setText(QApplication::translate("optionsDialog", "Number of Backups", nullptr));
      this->label_frequency.setText(QApplication::translate("optionsDialog", "Frequency of Backups", nullptr));

      // set up the tooltips if we are using them
#ifndef QT_NO_TOOLTIP
      this->input_pgHostname.setToolTip(QApplication::translate("optionsDialog", "PostgresSQL's host name or IP address",
                                                                nullptr));
      this->input_pgPortNum.setToolTip(QApplication::translate("optionsDialog", "Port the PostgreSQL is listening on",
                                                               nullptr));
      this->input_pgSchema.setToolTip(QApplication::translate("optionsDialog", "The schema containing the database",
                                                              nullptr));
      this->input_pgUsername.setToolTip(QApplication::translate("optionsDialog", "User with create/delete table access",
                                                                nullptr));
      this->input_pgPassword.setToolTip(QApplication::translate("optionsDialog", "Password for the user", nullptr));
      this->input_pgDbName.setToolTip(QApplication::translate("optionsDialog", "The name of the database", nullptr));
      this->label_userDataDir.setToolTip(QApplication::translate("optionsDialog", "Where your database file is", nullptr));
      this->label_backupDir.setToolTip(QApplication::translate("optionsDialog", "Where to save your backups", nullptr));
      this->label_numBackups.setToolTip(QApplication::translate("optionsDialog",
                                                                "Number of backups to keep: -1 means never remove, 0 means never backup", nullptr));
      // Actually the backups happen after every X times the program is closed, but the tooltip is already long enough!
      this->label_frequency.setToolTip(QApplication::translate("optionsDialog",
                                                               "How many times %1 needs to be run to trigger another backup: 1 means always backup", nullptr).arg(CONFIG_APPLICATION_NAME_UC));
#endif
      return;
   }

   /**
    * \brief Update UI strings according to current language.
    */
   void retranslate() {
      // Let the Ui take care of its business
      this->m_self.retranslateUi(&this->m_self);
      this->retranslateDbDialog();

      this->retranslateLanguageComboBox();
      this->retranslateUnitsTab();
      this->setBrewhouseEfficiencyToolTip();

      return;
   }

   void setBrewhouseEfficiencyToolTip() {
      this->m_self.label_defaultBrewhouseEfficiency->setToolTip(Recipe::explanationOfBrewhouseEfficiency());
      return;
   }

   /**
    * \brief Set the text for the widgets we generate on the "Units & Precision" tab (see \c configure_unitCombos).
    *        Setting item text on a combo box does not change its current index, so this does not lose any selections
    *        the user has made.
    */
   void retranslateUnitsTab() {
      for (auto const & [physicalQuantity, label] : this->m_physicalQuantityLabels) {
         label->setText(Measurement::physicalQuantityDisplayNames[physicalQuantity]);
      }
      for (auto const & [physicalQuantity, label, comboBox_unitSystem, comboBox_decimalPlaces] : this->m_physicalQuantityRows) {
         comboBox_decimalPlaces->setItemText(0, tr("Default"));
      }
      this->m_unitsAdvancedModeSwitch->setText(tr("Advanced Mode"));
      this->m_unitsAdvancedModeSwitch->setToolTip(
         tr("In advanced mode, you can choose units and decimal places separately for each type of measurement")
      );
      this->m_simpleUnitsLabel        ->setText(tr("Units"));
      this->m_simpleDecimalPlacesLabel->setText(tr("Decimal places"));
      this->m_comboBox_simpleUnits->setPlaceholderText(tr("Mixed"));
      this->m_comboBox_simpleUnits->setToolTip(
         tr("Sets the units for weight, volume, length, temperature and other measurements that can be Metric or US "
            "Customary.  Units for color, gravity, etc can be set in advanced mode.")
      );
      this->m_comboBox_simpleDecimalPlaces->setItemText(0, tr("Default"));
      this->m_comboBox_simpleDecimalPlaces->setPlaceholderText(tr("Mixed"));
      this->m_comboBox_simpleDecimalPlaces->setToolTip(tr("Sets the number of decimal places for all measurements"));
      return;
   }

   void changeColors() {
      // Yellow when the test is needed
      // Red when the test failed
      // Green when the test passed
      // Black otherwise.

      switch (dbConnectionTestState) {
         case NEEDS_TEST:
            this->m_self.buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);
            this->m_self.pushButton_testConnection->setEnabled(true);
            this->m_self.pushButton_testConnection->setStyleSheet("color:rgb(240,225,25)");
            break;
         case TEST_FAILED:
            this->m_self.buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);
            this->m_self.pushButton_testConnection->setStyleSheet("color:red");
            break;
         case TEST_PASSED:
            this->m_self.pushButton_testConnection->setStyleSheet("color:green");
            this->m_self.buttonBox->button(QDialogButtonBox::Ok)->setEnabled(true);
            this->m_self.pushButton_testConnection->setEnabled(false);
            break;
         case NO_CHANGE:
            this->m_self.pushButton_testConnection->setStyleSheet("color:grey");
            this->m_self.buttonBox->button(QDialogButtonBox::Ok)->setEnabled(true);
            this->m_self.pushButton_testConnection->setEnabled(false);
            break;
      }
      return;
   }

   /**
    * \brief Update dialog with current options.
    */
   void showChanges() {
      //
      // Set the right language
      //
      // If we don't have translations for the system language, and the user has not chosen a different one, then there is
      // no current language, and everything is in English.  So, that's what we need to show here -- otherwise the combo
      // box would show the first language in the list, and the software would switch to it when the user clicks OK.
      //
      int const languageIndex = this->m_self.comboBox_language->findData(Localization::getCurrentLanguage());
      this->m_self.comboBox_language->setCurrentIndex(
         languageIndex >= 0 ? languageIndex : this->m_self.comboBox_language->findData("en")
      );

      for (auto const & [physicalQuantity, label, comboBox_unitSystem, comboBox_decimalPlaces] : this->m_physicalQuantityRows) {
         comboBox_unitSystem->setValue(Measurement::getDisplayUnitSystem(physicalQuantity).systemOfMeasurement);
         std::optional<Measurement::NumDecimalPlaces> const numDecimalPlaces =
            Measurement::getUserSpecifiedDecimalPlaces(physicalQuantity);
         comboBox_decimalPlaces->setCurrentIndex(
            comboBox_decimalPlaces->findData(numDecimalPlaces ? numDecimalPlaces->value() : decimalPlacesDefault)
         );
      }
      this->m_self.comboBox_dateFormat->setValue(Localization::getDateFormat());
      this->setUnitsTabMode();

      this->m_self.comboBox_colorFormula->setValue(ColorMethods::formula);
      this->m_self.comboBox_ibuFormula  ->setValue(IbuMethods  ::formula);

      // User data directory
      this->input_userDataDir.setText(PersistentSettings::getUserDataDir().absolutePath());

      // Backup stuff
      // By default backups go in the same directory as the DB
      this->input_backupDir.setText(PersistentSettings::value_ck(PersistentSettings::Names::directory,
                                                                 PersistentSettings::getUserDataDir().absolutePath(),
                                                                 PersistentSettings::Sections::backups).toString());
      this->spinBox_numBackups.setValue(PersistentSettings::value_ck(PersistentSettings::Names::maximum,
                                                                     10,
                                                                     PersistentSettings::Sections::backups).toInt());
      this->spinBox_frequency.setValue(PersistentSettings::value_ck(PersistentSettings::Names::frequency,
                                                                    4,
                                                                    PersistentSettings::Sections::backups).toInt());

      // The IBU modifications. These will all be calculated from a 60 min boil. This is gonna get confusing.
      this->m_self.ibuAdjustmentMashHopDoubleSpinBox  ->setValue(IbuMethods::getMashHopAdjustment     () * 100);
      this->m_self.ibuAdjustmentFirstWortDoubleSpinBox->setValue(IbuMethods::getFirstWortHopAdjustment() * 100);

      this->m_self.lineEdit_boilingPoint->setQuantity(
         PersistentSettings::value_ck(PersistentSettings::Names::boilingPoint_c,
                                      PhysicalConstants::boilingPointOfWater_c).toDouble()
      );

      // Database stuff
      this->m_self.comboBox_dbType->setValue(Database::getConfiguredDbType());

      this->input_pgHostname.setText(PersistentSettings::value_ck(PersistentSettings::Names::dbHostname, "localhost").toString());
      this->input_pgPortNum .setText(PersistentSettings::value_ck(PersistentSettings::Names::dbPortnum , "5432").toString());
      this->input_pgSchema  .setText(PersistentSettings::value_ck(PersistentSettings::Names::dbSchema  , "public").toString());
      this->input_pgDbName  .setText(PersistentSettings::value_ck(PersistentSettings::Names::dbName    , CONFIG_APPLICATION_NAME_LC).toString());
      this->input_pgUsername.setText(PersistentSettings::value_ck(PersistentSettings::Names::dbUsername, CONFIG_APPLICATION_NAME_LC).toString());
      this->input_pgPassword.setText(PersistentSettings::value_ck(PersistentSettings::Names::dbPassword, "").toString());
      this->checkBox_savePgPassword.setChecked(PersistentSettings::contains_ck(PersistentSettings::Names::dbPassword));

      this->dbConnectionTestState = NO_CHANGE;
      this->changeColors();

      this->m_self.checkBox_versioning->setChecked(RecipeUtils::getAutomaticVersioningEnabled());

      if (PersistentSettings::value_ck(PersistentSettings::Names::showsnapshots, false).toBool()) {
         this->m_self.checkBox_alwaysShowSnaps->setCheckState(Qt::Checked);
      } else {
         this->m_self.checkBox_alwaysShowSnaps->setCheckState(Qt::Unchecked);
      }

      //
      // These default values used to be hard-coded in MainWindow::newRecipe, but we now let users override them
      //
      this->m_self.lineEdit_defaultBatchSize_l->setQuantity(
         PersistentSettings::value_ck(PersistentSettings::Names::defaultBatchSize_l,
                                      QVariant::fromValue(Recipe::default_batchSize_l)).toDouble()
      );
      this->m_self.lineEdit_defaultPreBoilSize_l->setQuantity(
         PersistentSettings::value_ck(PersistentSettings::Names::defaultPreBoilSize_l,
                                      QVariant::fromValue(Boil::default_preBoilSize_l)).toDouble()
      );
      this->m_self.lineEdit_defaultBoilTime->setQuantity(
         PersistentSettings::value_ck(PersistentSettings::Names::defaultBoilTime_mins,
                                      QVariant::fromValue(Boil::default_boilTime_mins)).toDouble()
      );
      this->m_self.lineEdit_defaultBrewhouseEfficiency->setQuantity(
         PersistentSettings::value_ck(PersistentSettings::Names::defaultBrewhouseEfficiency_pct,
                                      QVariant::fromValue(Recipe::default_brewhouseEfficiency_pct)).toDouble()
      );
      this->m_self.checkBox_defaultFgCalcUsesMash->setChecked(Recipe::defaultFgCalcUsesMash());

      return;
   }

   //! \brief The full path of the SQLite database file, based on the user data directory currently shown in the dialog
   QString sqliteFilePath() const {
      return QDir{this->input_userDataDir.text()}.filePath(Database::sqliteDbFileName);
   }

   void saveDefaults() {
      PersistentSettings::insert_ck(PersistentSettings::Names::defaultBatchSize_l,
                                    this->m_self.lineEdit_defaultBatchSize_l->getNonOptCanonicalAmt().quantity);
      PersistentSettings::insert_ck(PersistentSettings::Names::defaultPreBoilSize_l,
                                    this->m_self.lineEdit_defaultPreBoilSize_l->getNonOptCanonicalAmt().quantity);
      PersistentSettings::insert_ck(PersistentSettings::Names::defaultBoilTime_mins,
                                    this->m_self.lineEdit_defaultBoilTime->getNonOptCanonicalAmt().quantity);
      PersistentSettings::insert_ck(PersistentSettings::Names::defaultBrewhouseEfficiency_pct,
                                    this->m_self.lineEdit_defaultBrewhouseEfficiency->getNonOptValue<double>());
      PersistentSettings::insert_ck(PersistentSettings::Names::defaultFgCalcUsesMash,
                                    this->m_self.checkBox_defaultFgCalcUsesMash->isChecked());
      return;
   }

   // =========================================== Member variables for impl ============================================
   OptionDialog & m_self;

   // Used for selecting directories
   QFileDialog qFileDialog;

   // UI stuff to make this work as I want
   // Postgres things
   QLabel    label_pgHostname;
   QLineEdit input_pgHostname;
   QLabel    label_pgPortNum;
   QLineEdit input_pgPortNum;
   QLabel    label_pgSchema;
   QLineEdit input_pgSchema;
   QLabel    label_pgDbName;
   QLineEdit input_pgDbName;
   QLabel    label_pgUsername;
   QLineEdit input_pgUsername;
   QLabel    label_pgPassword;
   QLineEdit input_pgPassword;
   QCheckBox checkBox_savePgPassword;
   // SQLite things
   QLabel      label_userDataDir;
   QLineEdit   input_userDataDir;
   QPushButton pushButton_browseDataDir;
   QLabel      label_backupDir;
   QLineEdit   input_backupDir;
   QPushButton pushButton_browseBackupDir;
   QLabel      label_numBackups;
   QSpinBox    spinBox_numBackups;
   QLabel      label_frequency;
   QSpinBox    spinBox_frequency;

   DbConnectionTestStates dbConnectionTestState;

   /**
    * \brief The widgets we generated for one \c PhysicalQuantity on the "Units & Precision" tab.  (The widgets
    *        themselves are owned by their Qt parent.)
    */
   struct PhysicalQuantityRow {
      Measurement::PhysicalQuantity physicalQuantity;
      QLabel *                      label;
      BtComboBoxEnum *              comboBox_unitSystem;
      QComboBox *                   comboBox_decimalPlaces;
   };
   std::vector<PhysicalQuantityRow> m_physicalQuantityRows;

   //! The labels for the rows in \c m_physicalQuantityRows -- see \c retranslateUnitsTab
   std::vector<std::pair<Measurement::PhysicalQuantity, QLabel *>> m_physicalQuantityLabels;

   //! \name Simple/advanced mode controls on the "Units & Precision" tab.  (All owned by their Qt parent.)
   //! @{
   ToggleSwitch *   m_unitsAdvancedModeSwitch      = nullptr;
   QLabel *         m_simpleUnitsLabel             = nullptr;
   BtComboBoxEnum * m_comboBox_simpleUnits         = nullptr;
   QLabel *         m_simpleDecimalPlacesLabel     = nullptr;
   QComboBox *      m_comboBox_simpleDecimalPlaces = nullptr;
   //! @}

};

OptionDialog::OptionDialog(QWidget * parent) :
   QDialog{},
   Ui::optionsDialog{},
   pimpl{std::make_unique<impl>(*this)} {

   // I need a lot of control over what is displayed on the DbConfig dialog.
   // Maybe designer can do it? No idea. So I did this hybrid model, and I
   // think it will end up biting my ...
   // anyway. It isn't pretty
   this->setupUi(this);
   this->pimpl->initLangs();

   if (parent) {
      this->setWindowIcon(parent->windowIcon());
   }

   // populate the combo boxes on the units tab
   BT_COMBO_BOX_INIT_FS(OptionDialog, comboBox_dateFormat, Localization::numericDateFormat);
   this->pimpl->configure_unitCombos();

   // Populate the combo boxes on the formulas tab
   BT_COMBO_BOX_INIT(OptionDialog, comboBox_colorFormula, ColorMethods, formula);
   BT_COMBO_BOX_INIT(OptionDialog, comboBox_ibuFormula  , IbuMethods  , formula);
   // Set up other smart fields
   SMART_FIELD_INIT_FS(OptionDialog, label_defaultBatchSize_l  , lineEdit_defaultBatchSize_l  , double, Measurement::PhysicalQuantity::Volume, 2);
   SMART_FIELD_INIT_FS(OptionDialog, label_defaultPreBoilSize_l, lineEdit_defaultPreBoilSize_l, double, Measurement::PhysicalQuantity::Volume, 2);
   SMART_FIELD_INIT_FS(OptionDialog, label_defaultBoilTime     , lineEdit_defaultBoilTime     , double, Measurement::PhysicalQuantity::Time  , 0);
   SMART_FIELD_INIT_FS(OptionDialog, label_boilingPoint        , lineEdit_boilingPoint        , double, Measurement::PhysicalQuantity::Temperature, 1);
   SMART_FIELD_INIT   (OptionDialog, label_defaultBrewhouseEfficiency , lineEdit_defaultBrewhouseEfficiency , Recipe, PropertyNames::Recipe::brewhouseEfficiency_pct, 1);
   this->pimpl->setBrewhouseEfficiencyToolTip();

   // populate the combo boxes on the logging tab
   BT_COMBO_BOX_INIT_FS(OptionDialog, comboBox_loggingLevel, Logging::level);
   this->pimpl->configure_logging();

   // database panel stuff
   // We don't offer Database::DbType::None as an option
   std::vector<int> const dbTypeOptions {static_cast<int>(Database::DbType::SQLite    ),
                                         static_cast<int>(Database::DbType::PostgreSQL)};
   BT_COMBO_BOX_INIT_FS(OptionDialog, comboBox_dbType, Database::dbType, &dbTypeOptions);

   // figure out which database we have
   this->pimpl->setDbDialog(Database::getConfiguredDbType());

   // connect all the signals
   connect_signals();

   pushButton_testConnection->setEnabled(false);
   return;
}

// See https://herbsutter.com/gotw/_100/ for why we need to explicitly define the destructor here (and not in the
// header file)
OptionDialog::~OptionDialog() = default;

void OptionDialog::connect_signals() {
   // NB: We don't want accepted() to also be connected to QDialog::accept() (eg in optionsDialog.ui), as that would
   //     always close the dialog, even when saveAndClose() wants to leave it open.
   connect(buttonBox, &QDialogButtonBox::accepted, this, &OptionDialog::saveAndClose);
   connect(buttonBox, &QDialogButtonBox::rejected, this, &OptionDialog::cancel);

   // QOverload is needed on next line because the signal currentIndexChanged is overloaded in QComboBox - see
   // https://doc.qt.io/qt-5/qcombobox.html#currentIndexChanged
   connect(comboBox_dbType, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &OptionDialog::setEngine);
   connect(pushButton_testConnection, &QAbstractButton::clicked, this, &OptionDialog::testConnection);

   // figure out which database we have
   this->pimpl->setDbDialog(Database::getConfiguredDbType());

   // Set the signals
   connect(&this->pimpl->checkBox_savePgPassword, &QAbstractButton::clicked, this, &OptionDialog::savePassword);
   connect(this->checkBox_LogFileLocationUseDefault, &QAbstractButton::clicked, this, &OptionDialog::setFileLocationState);

   connect(&this->pimpl->input_pgHostname, &QLineEdit::editingFinished, this, &OptionDialog::testRequired);
   connect(&this->pimpl->input_pgPortNum , &QLineEdit::editingFinished, this, &OptionDialog::testRequired);
   connect(&this->pimpl->input_pgSchema  , &QLineEdit::editingFinished, this, &OptionDialog::testRequired);
   connect(&this->pimpl->input_pgDbName  , &QLineEdit::editingFinished, this, &OptionDialog::testRequired);
   connect(&this->pimpl->input_pgUsername, &QLineEdit::editingFinished, this, &OptionDialog::testRequired);
   connect(&this->pimpl->input_pgPassword, &QLineEdit::editingFinished, this, &OptionDialog::testRequired);

   connect(&this->pimpl->pushButton_browseDataDir  , &QAbstractButton::clicked, this, &OptionDialog::setDataDir);
   connect(&this->pimpl->pushButton_browseBackupDir, &QAbstractButton::clicked, this, &OptionDialog::setBackupDir);
   connect(pushButton_resetToDefault       , &QAbstractButton::clicked, this, &OptionDialog::resetToDefault);
   connect(pushButton_LogFileLocationBrowse, &QAbstractButton::clicked, this, &OptionDialog::setLogDir);
   pushButton_testConnection->setEnabled(false);

   connect(checkBox_alwaysShowSnaps, &QAbstractButton::clicked, this, &OptionDialog::signalAncestors);

   // Call this here to set up translatable strings.
   this->pimpl->retranslate();
   return;
}

void OptionDialog::signalAncestors() {
   emit ancestorsAlwaysShown(checkBox_alwaysShowSnaps->checkState() == Qt::Checked);
   return;
}

void OptionDialog::display() {
   this->pimpl->showChanges();
   this->setVisible(true);
   return;
}

void OptionDialog::setDataDir() {
   this->pimpl->qFileDialog.setDirectory(this->pimpl->input_userDataDir.text());
   this->pimpl->qFileDialog.setWindowTitle(tr("Choose User Data Directory"));
   if (this->pimpl->qFileDialog.exec() == QDialog::Accepted && this->pimpl->qFileDialog.selectedFiles().size() > 0) {
      this->pimpl->input_userDataDir.setText(this->pimpl->qFileDialog.selectedFiles().value(0));
   }
   return;
}

void OptionDialog::setBackupDir() {
   this->pimpl->qFileDialog.setDirectory(this->pimpl->input_backupDir.text());
   this->pimpl->qFileDialog.setWindowTitle(tr("Choose Backups Directory"));
   if (this->pimpl->qFileDialog.exec() == QDialog::Accepted && this->pimpl->qFileDialog.selectedFiles().size() > 0) {
      this->pimpl->input_backupDir.setText(this->pimpl->qFileDialog.selectedFiles().value(0));
   }
   return;
}

void OptionDialog::setLogDir() {
   this->pimpl->qFileDialog.setDirectory(lineEdit_LogFileLocation->text());
   this->pimpl->qFileDialog.setWindowTitle(tr("Choose Logging Directory"));
   if (this->pimpl->qFileDialog.exec() == QDialog::Accepted && this->pimpl->qFileDialog.selectedFiles().size() > 0) {
      lineEdit_LogFileLocation->setText(this->pimpl->qFileDialog.selectedFiles().value(0));
   }
   return;
}

void OptionDialog::resetToDefault() {
   if (auto const engine = comboBox_dbType->getNonOptValue<Database::DbType>();
       engine == Database::DbType::PostgreSQL) {
      this->pimpl->input_pgHostname.setText(QString("localhost"));
      this->pimpl->input_pgPortNum.setText(QString("5432"));
      this->pimpl->input_pgSchema.setText(QString("public"));
      this->pimpl->input_pgDbName.setText(QString(CONFIG_APPLICATION_NAME_LC));
      this->pimpl->input_pgUsername.setText(QString(CONFIG_APPLICATION_NAME_LC));
      this->pimpl->input_pgPassword.setText(QString(""));
      this->pimpl->checkBox_savePgPassword.setChecked(false);
   } else {
      this->pimpl->input_userDataDir.setText(PersistentSettings::getConfigDir().absolutePath());
      this->pimpl->input_backupDir.setText(PersistentSettings::getConfigDir().absolutePath());
      this->pimpl->spinBox_frequency.setValue(4);
      this->pimpl->spinBox_numBackups.setValue(10);
   }
}


void OptionDialog::cancel() {
   this->setVisible(false);
   return;
}


void OptionDialog::changeEvent(QEvent * e) {
   switch (e->type()) {
      case QEvent::LanguageChange:
         this->pimpl->retranslate();
         e->accept();
         break;
      default:
         QDialog::changeEvent(e);
         break;
   }
   return;
}

void OptionDialog::setEngine([[maybe_unused]] int selected) {
   this->pimpl->setDbDialog(comboBox_dbType->getNonOptValue<Database::DbType>());
   this->testRequired();
   return;
}

void OptionDialog::testConnection() {
   auto const newType = comboBox_dbType->getNonOptValue<Database::DbType>();
   // Do nothing if nothing is required.
   if (this->pimpl->dbConnectionTestState == NO_CHANGE || this->pimpl->dbConnectionTestState == TEST_PASSED) {
      return;
   }

   bool success;
   switch (newType) {
      case Database::DbType::PostgreSQL:
         {
            QString const hostname = this->pimpl->input_pgHostname.text();
            QString const schema   = this->pimpl->input_pgSchema.text();
            QString const database = this->pimpl->input_pgDbName.text();
            QString const username = this->pimpl->input_pgUsername.text();
            QString const password = this->pimpl->input_pgPassword.text();
            int     const port     = this->pimpl->input_pgPortNum.text().toInt();

            success = Database::verifyDbConnection(newType, hostname, port, schema, database, username, password, true);
         }
         break;
      default:
         {
            success = Database::verifyDbConnection(newType, this->pimpl->sqliteFilePath());
         }
   }

   if (success) {
      QMessageBox::information(nullptr,
                               QObject::tr("Connection Test"),
                               QString(QObject::tr("Connection to database was successful")));
      this->pimpl->dbConnectionTestState = TEST_PASSED;
   } else {
      // Database::testConnection already popped the dialog
      this->pimpl->dbConnectionTestState = TEST_FAILED;
   }
   this->pimpl->changeColors();
   return;
}

void OptionDialog::testRequired() {
   this->pimpl->dbConnectionTestState = NEEDS_TEST;
   this->pimpl->changeColors();
   return;
}


void OptionDialog::savePassword(bool state) {
   if (state) {
      QMessageBox::warning(
         nullptr,
         QObject::tr("Plaintext"),
         QObject::tr("Passwords are saved in plaintext. We make no effort to hide, obscure or otherwise protect the "
                     "password. By enabling this option, you take full responsibility for any potential problems.")
      );
   }
   return;
}

void OptionDialog::setFileLocationState(bool state) {
   this->lineEdit_LogFileLocation->setEnabled(! state);
   this->pushButton_LogFileLocationBrowse->setEnabled(! state);
   return;
}

void OptionDialog::saveAndClose() {
   // If there was a problem with the database settings then we neither save anything nor close the dialog.  This gives
   // the user a chance to fix the problem and try again (or cancel).
   if (!saveDatabaseConfig()) {
      return;
   }
   saveDefaultUnits();
   saveFormulae();
   saveLoggingSettings();
   saveVersioningSettings();
   this->pimpl->saveDefaults();

   // Set the right language.
   Localization::setLanguage(this->comboBox_language->currentData().toString());

   setVisible(false);
   return;
}

bool OptionDialog::saveDefaultUnits() {
   bool okay = true;

   for (auto const & [physicalQuantity, label, comboBox_unitSystem, comboBox_decimalPlaces] : this->pimpl->m_physicalQuantityRows) {
      Measurement::setDisplayUnitSystem(
         physicalQuantity,
         Measurement::UnitSystem::getInstance(comboBox_unitSystem->getNonOptValue<Measurement::SystemOfMeasurement>(),
                                              physicalQuantity)
      );
      okay &= saveComboBoxChoiceOfDecimalPlaces(*comboBox_decimalPlaces, physicalQuantity);
   }
   Localization::setDateFormat(comboBox_dateFormat->getNonOptValue<Localization::NumericDateFormat>());

   return okay;
}

void OptionDialog::saveFormulae() {

   IbuMethods  ::formula = comboBox_ibuFormula  ->getNonOptValue<Ibu::Formula>();
   ColorMethods::formula = comboBox_colorFormula->getNonOptValue<ColorMethods::ColorFormula>();

   PersistentSettings::insert_ck(PersistentSettings::Names::mashHopAdjustment     , ibuAdjustmentMashHopDoubleSpinBox->value() / 100);
   PersistentSettings::insert_ck(PersistentSettings::Names::firstWortHopAdjustment, ibuAdjustmentFirstWortDoubleSpinBox->value() / 100);

   double const boilingPoint_c = this->lineEdit_boilingPoint->getNonOptCanonicalQty();
   //
   // Water boils at about 71°C at the top of Mount Everest, and just over 101°C by the Dead Sea.  I'm pretty sure
   // no-ones ever going to be brewing at the former location, but it's a reference for our bounds here.
   //
   double constexpr minBoilingPoint_c =  70.0;
   double constexpr maxBoilingPoint_c = 102.0;
   if (minBoilingPoint_c <= boilingPoint_c && boilingPoint_c <= maxBoilingPoint_c) {
      PersistentSettings::insert_ck(PersistentSettings::Names::boilingPoint_c, boilingPoint_c);
   } else {
      auto const display = [](double const temp_c) {
         return Measurement::displayAmount(Measurement::Amount{temp_c, Measurement::Units::celsius}, 0);
      };
      QMessageBox::warning(this,
                           tr("Boiling Point of Water"),
                           tr("The boiling point of water should be between %1 and %2, so has not been changed.").arg(
                              display(minBoilingPoint_c), display(maxBoilingPoint_c)
                           ));
   }
   return;
}

void OptionDialog::saveLoggingSettings() {
   // Saving Logging Options to the Log object
   Logging::setLogLevel(comboBox_loggingLevel->getNonOptValue<Logging::Level>());
   Logging::setDirectory(
      checkBox_LogFileLocationUseDefault->isChecked() ?
      std::optional<QDir>(std::nullopt) : std::optional<QDir>(lineEdit_LogFileLocation->text())
   );
   // Make sure the main window updates.
   MainWindow::instance().showChanges();
   return;
}

void OptionDialog::saveVersioningSettings() {
   // Save versioning options
   RecipeUtils::setAutomaticVersioningEnabled(checkBox_versioning->isChecked());

   PersistentSettings::insert_ck(PersistentSettings::Names::showsnapshots, checkBox_alwaysShowSnaps->checkState() == Qt::Checked);

}

bool OptionDialog::saveDatabaseConfig() {

   // We disable the OK button in these states, so we shouldn't normally get here
   if (this->pimpl->dbConnectionTestState == NEEDS_TEST || this->pimpl->dbConnectionTestState == TEST_FAILED) {
      QMessageBox::critical(
         this,
         tr("Test connection or cancel"),
         tr("Please test the database connection before saving, or click Cancel to discard your changes.")
      );
      return false;
   }

   // ask the user if they want to transfer data
   if (this->pimpl->dbConnectionTestState == TEST_PASSED && !this->transferDatabase()) {
      return false;
   }

   if (this->pimpl->checkBox_savePgPassword.checkState() == Qt::Checked) {
      PersistentSettings::insert_ck(PersistentSettings::Names::dbPassword, this->pimpl->input_pgPassword.text());
   } else {
      PersistentSettings::remove_ck(PersistentSettings::Names::dbPassword);
   }

   if (auto const dbEngine = comboBox_dbType->getNonOptValue<Database::DbType>();
       dbEngine == Database::DbType::SQLite) {
      saveSqliteConfig();
   }

   return true;
}

bool OptionDialog::transferDatabase() {
   // This got unpleasant. There are multiple possible transfer paths.
   // SQLite->Pgsql, Pgsql->Pgsql and Pgsql->SQLite. This will ensure we
   // preserve the information required.
   auto const newDbType = this->comboBox_dbType->getNonOptValue<Database::DbType>();
   QString const theQuestion =
      tr("Would you like %1 to transfer your data to the new database? "
         "NOTE: If you've already loaded the data, say No").arg(CONFIG_APPLICATION_NAME_UC);
   if (QMessageBox::Yes == QMessageBox::question(this, tr("Transfer database"), theQuestion)) {
      QString errorMessage;
      QTextStream errorMessageAsStream{&errorMessage};
      bool const conversionSucceeded =
         Database::instance().convertDatabase(
            newDbType == Database::DbType::SQLite ? this->pimpl->sqliteFilePath() : this->pimpl->input_pgHostname.text(),
            this->pimpl->input_pgDbName.text(),
            this->pimpl->input_pgUsername.text(),
            this->pimpl->input_pgPassword.text(),
            this->pimpl->input_pgPortNum.text().toInt(),
            newDbType,
            errorMessageAsStream
         );
      if (!conversionSucceeded) {
         errorMessageAsStream.flush();
         QMessageBox::critical(
            this,
            tr("Conversion Error"),
            tr("Data transfer failed.\n\n"
               "%1\n\n"
               "%2 will carry on using your current database, and your settings have not been changed.  You can either fix "
               "the problem and try again, or click Cancel.\n\n"
               "There may be more details in the log file, in %3").arg(errorMessage,
                                                                       CONFIG_APPLICATION_NAME_UC,
                                                                       Logging::getDirectory().absolutePath())
         );
         return false;
      }
   }

   // Database engine stuff
   Database::setConfiguredDbType(newDbType);
   // only write these changes when switching TO pgsql
   if (newDbType == Database::DbType::PostgreSQL) {
      PersistentSettings::insert_ck(PersistentSettings::Names::dbHostname, this->pimpl->input_pgHostname.text());
      PersistentSettings::insert_ck(PersistentSettings::Names::dbPortnum , this->pimpl->input_pgPortNum.text());
      PersistentSettings::insert_ck(PersistentSettings::Names::dbSchema  , this->pimpl->input_pgSchema.text());
      PersistentSettings::insert_ck(PersistentSettings::Names::dbName    , this->pimpl->input_pgDbName.text());
      PersistentSettings::insert_ck(PersistentSettings::Names::dbUsername, this->pimpl->input_pgUsername.text());
   }
   QMessageBox::information(
      this,
      tr("Restart"),
      tr("Please restart %1 to connect to the new database").arg(CONFIG_APPLICATION_NAME_UC)
   );
   return true;
}

void OptionDialog::saveSqliteConfig() {
   // Check the new userDataDir.
   QString newUserDataDir = this->pimpl->input_userDataDir.text();
   QDir userDirectory(newUserDataDir);

   // I think this is redundant and could be handled as just a simple db
   // transfer using the TEST_PASSED loop above.
   if (userDirectory != PersistentSettings::getUserDataDir()) {
      // If there are no data files present...
      if (! QFileInfo(userDirectory, "database.sqlite").exists()) {
         // ...tell user we will copy old data files to new location.
         QMessageBox::information(this,
                                  tr("Copy Data"),
                                  tr("There do not seem to be any data files in this directory, so we will copy your old data here.")
                                 );
         Database::copyDataFiles(newUserDataDir);
      }

      PersistentSettings::setUserDataDir(newUserDataDir);
      QMessageBox::information(
         this,
         tr("Restart"),
         tr("Please restart %1.").arg(CONFIG_APPLICATION_NAME_UC)
      );
   }

   PersistentSettings::insert_ck(PersistentSettings::Names::maximum,   this->pimpl->spinBox_numBackups.value(), PersistentSettings::Sections::backups);
   PersistentSettings::insert_ck(PersistentSettings::Names::frequency, this->pimpl->spinBox_frequency.value(),  PersistentSettings::Sections::backups);
   PersistentSettings::insert_ck(PersistentSettings::Names::directory, this->pimpl->input_backupDir.text(),     PersistentSettings::Sections::backups);

   return;
}
