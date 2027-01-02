/*======================================================================================================================
 * unitTests/OptionDialogTests.cpp is part of Brewtarget, and is copyright the following authors 2026:
 *   • Matt Young <mfsy@yahoo.com>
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
#include "unitTests/OptionDialogTests.h"

#include <QComboBox>
#include <QLabel>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QtTest/QtTest>

#include "Localization.h"
#include "Logging.h"
#include "OptionDialog.h"
#include "database/Database.h"
#include "measurement/Measurement.h"
#include "measurement/PhysicalQuantity.h"
#include "measurement/SystemOfMeasurement.h"
#include "measurement/UnitSystem.h"
#include "unitTests/TestRegistry.h"
#include "utils/EnumStringMapping.h"
#include "widgets/BtComboBoxEnum.h"

REGISTER_TEST_CLASS(OptionDialogTests)

OptionDialogTests::OptionDialogTests() = default;

OptionDialogTests::~OptionDialogTests() = default;

namespace {
   //! \brief The serialisation strings for the choices in a \c BtComboBoxEnum
   QStringList choicesIn(QComboBox const & comboBox) {
      QStringList choices;
      for (int ii = 0; ii < comboBox.count(); ++ii) {
         choices.append(comboBox.itemData(ii).toString());
      }
      return choices;
   }

   /**
    * \brief The combo box for choosing the units for a \c PhysicalQuantity is created in code, so we have to find it via
    *        its label (for which it is the "buddy" if there is a choice of units).
    */
   BtComboBoxEnum * unitSystemComboBox(OptionDialog const & dialog, Measurement::PhysicalQuantity const physicalQuantity) {
      QString const labelText = Measurement::physicalQuantityDisplayNames[physicalQuantity];
      for (QLabel const * label : dialog.tab_units->findChildren<QLabel *>()) {
         if (label->text() == labelText) {
            return qobject_cast<BtComboBoxEnum *>(label->buddy());
         }
      }
      return nullptr;
   }
}

void OptionDialogTests::testComboBoxesShowSettings() {
   using namespace Measurement;
   OptionDialog dialog;

   auto const savedDateFormat = Localization::getDateFormat();
   for (auto const dateFormat : {Localization::YearMonthDay, Localization::MonthDayYear, Localization::DayMonthYear}) {
      Localization::setDateFormat(dateFormat);
      dialog.display();
      QCOMPARE(dialog.comboBox_dateFormat->getNonOptValue<Localization::NumericDateFormat>(), dateFormat);
   }
   Localization::setDateFormat(savedDateFormat);

   QVERIFY(dialog.comboBox_dbType->getNonOptValue<Database::DbType>() == Database::getConfiguredDbType());
   QCOMPARE(dialog.comboBox_loggingLevel->getNonOptValue<Logging::Level>(), Logging::getLogLevel());

   for (auto const & mapping : physicalQuantityStringMapping) {
      auto const physicalQuantity = static_cast<PhysicalQuantity>(mapping.key);
      auto const unitSystems = UnitSystem::getUnitSystems(physicalQuantity);
      if (unitSystems.size() < 2) {
         continue;
      }
      BtComboBoxEnum * const comboBox = unitSystemComboBox(dialog, physicalQuantity);
      QVERIFY2(comboBox, qPrintable(mapping.value));

      UnitSystem const & savedUnitSystem = getDisplayUnitSystem(physicalQuantity);
      for (UnitSystem const * const unitSystem : unitSystems) {
         setDisplayUnitSystem(physicalQuantity, *unitSystem);
         dialog.display();
         auto const shown = comboBox->getNonOptValue<SystemOfMeasurement>();
         QCOMPARE(getUniqueName(shown), getUniqueName(unitSystem->systemOfMeasurement));
         // This is what we do when saving the user's choice.  It relies on there not being two UnitSystems with the same
         // SystemOfMeasurement for one PhysicalQuantity.
         QCOMPARE(UnitSystem::getInstance(shown, physicalQuantity).uniqueName, unitSystem->uniqueName);
      }
      setDisplayUnitSystem(physicalQuantity, savedUnitSystem);
   }
   return;
}

void OptionDialogTests::testComboBoxChoices() {
   OptionDialog const dialog;

   // Specifically, we should not offer "None"
   QCOMPARE(choicesIn(*dialog.comboBox_dbType), (QStringList{"SQLite", "PostgreSQL"}));

   QCOMPARE(choicesIn(*dialog.comboBox_dateFormat  ), (QStringList{"YearMonthDay", "DayMonthYear", "MonthDayYear"}));
   QCOMPARE(choicesIn(*dialog.comboBox_loggingLevel), (QStringList{"DEBUG", "INFO", "WARNING", "ERROR"}));

   // We should only offer units that are valid for the physical quantity, and in the order that we define them
   auto const comboBox_mass  = unitSystemComboBox(dialog, Measurement::PhysicalQuantity::Mass );
   auto const comboBox_color = unitSystemComboBox(dialog, Measurement::PhysicalQuantity::Color);
   QVERIFY(comboBox_mass );
   QVERIFY(comboBox_color);
   QCOMPARE(choicesIn(*comboBox_mass ), (QStringList{"Metric", "UsCustomary", "Imperial"}));
   QCOMPARE(choicesIn(*comboBox_color),
            (QStringList{"EuropeanBreweryConvention", "StandardReferenceMethod", "Lovibond"}));
   return;
}

void OptionDialogTests::testLanguage() {
   OptionDialog dialog;
   QString const savedLanguage = Localization::getCurrentLanguage();

   for (auto const language : {"de", "en", "eu", "pt-BR", "pt-PT"}) {
      Localization::setLanguage(QString{language});
      dialog.display();
      QCOMPARE(dialog.comboBox_language->currentData().toString(), language);
   }

   // Older configs stored Portuguese as "pt".  That is the Brazilian UI.
   Localization::setLanguage(QString{"pt"});
   dialog.display();
   QCOMPARE(Localization::getCurrentLanguage(), "pt-BR");
   QCOMPARE(dialog.comboBox_language->currentData().toString(), "pt-BR");

   // This is what happens at start-up if the system language is one for which we don't have translations.  We used to show
   // Basque in this case, simply because it is the first in the list.
   Localization::setLanguage(QLocale{QLocale::Korean});
   QCOMPARE(Localization::getCurrentLanguage(), "");
   dialog.display();
   QCOMPARE(dialog.comboBox_language->currentData().toString(), "en");

   if (savedLanguage.isEmpty()) {
      Localization::setLanguage(Localization::getLocale());
   } else {
      Localization::setLanguage(savedLanguage);
   }
   return;
}
