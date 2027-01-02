/*======================================================================================================================
 * unitTests/LocalizationTests.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "unitTests/LocalizationTests.h"

#include <QLocale>
#include <QString>
#include <QtTest/QtTest>

#include "Localization.h"
#include "unitTests/TestRegistry.h"

REGISTER_TEST_CLASS(LocalizationTests)

LocalizationTests::LocalizationTests() = default;

LocalizationTests::~LocalizationTests() = default;

void LocalizationTests::testCanonicalPortugueseCodes() {
   QCOMPARE(Localization::canonicalLanguageCode("pt"), QString{"pt-BR"});
   QCOMPARE(Localization::canonicalLanguageCode("pt-BR"), QString{"pt-BR"});
   QCOMPARE(Localization::canonicalLanguageCode("pt_BR"), QString{"pt-BR"});
   QCOMPARE(Localization::canonicalLanguageCode("pt-PT"), QString{"pt-PT"});
   QCOMPARE(Localization::canonicalLanguageCode("pt_PT"), QString{"pt-PT"});
   QCOMPARE(Localization::canonicalLanguageCode("pt_Latn_BR"), QString{"pt-BR"});
   QCOMPARE(Localization::canonicalLanguageCode("pt_BR.UTF-8"), QString{"pt-BR"});
   QCOMPARE(Localization::canonicalLanguageCode("fr"), QString{"fr"});
   QCOMPARE(Localization::canonicalLanguageCode("fr_FR"), QString{"fr"});

   QVERIFY(Localization::isSupportedLanguage("pt"));
   QVERIFY(Localization::isSupportedLanguage("pt-BR"));
   QVERIFY(Localization::isSupportedLanguage("pt-PT"));
   QVERIFY(Localization::isSupportedLanguage("fr"));
   return;
}

void LocalizationTests::testPortugueseLanguageSelection() {
   QString const savedLanguage = Localization::getCurrentLanguage();

   Localization::setLanguage(QString{"pt"});
   QCOMPARE(Localization::getCurrentLanguage(), QString{"pt-BR"});

   Localization::setLanguage(QString{"pt-BR"});
   QCOMPARE(Localization::getCurrentLanguage(), QString{"pt-BR"});

   Localization::setLanguage(QString{"pt-PT"});
   QCOMPARE(Localization::getCurrentLanguage(), QString{"pt-PT"});

   Localization::setLanguage(QLocale{QLocale::Portuguese, QLocale::Brazil});
   QCOMPARE(Localization::getCurrentLanguage(), QString{"pt-BR"});

   Localization::setLanguage(QLocale{QLocale::Portuguese, QLocale::Portugal});
   QCOMPARE(Localization::getCurrentLanguage(), QString{"pt-PT"});

   Localization::setLanguage(QLocale{QLocale::Portuguese, QLocale::Angola});
   QCOMPARE(Localization::getCurrentLanguage(), QString{"pt-PT"});

   if (savedLanguage.isEmpty()) {
      Localization::setLanguage(Localization::getLocale());
   } else {
      Localization::setLanguage(savedLanguage);
   }
   return;
}
