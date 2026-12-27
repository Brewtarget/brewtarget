/*======================================================================================================================
 * unitTests/LargeFileImportTests.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "unitTests/LargeFileImportTests.h"

#include <memory>

#include <QDir>
#include <QString>
#include <QTextStream>
#include <QtTest/QtTest>

#include "config.h"
#include "model/Equipment.h"
#include "model/Hop.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionYeast.h"
#include "model/Style.h"
#include "model/Yeast.h"
#include "serialization/json/beerJson/BeerJson.h"
#include "serialization/xml/BeerXml.h"
#include "unitTests/TestData.h"
#include "unitTests/TestRegistry.h"

REGISTER_TEST_CLASS(LargeFileImportTests)

LargeFileImportTests::LargeFileImportTests() = default;

LargeFileImportTests::~LargeFileImportTests() = default;

namespace {
   using UnitTests::countEverything;
   using UnitTests::findByName;
   using UnitTests::fuzzyComp;

   QString const nothing{"0 Fermentable, 0 Hop, 0 Misc, 0 Yeast, 0 Style, 0 Equipment, 0 Water, 0 Mash, 0 Boil, "
                         "0 Fermentation, 0 Recipe"};

   /**
    * \brief Import a file from the \c testData directory
    *
    * \return Empty string if the file was read in OK, or an error message otherwise
    */
   QString importFile(QString const & relativePath) {
      QString const filePath = QDir{CONFIG_TEST_DATA_DIR}.filePath(relativePath);
      QString message;
      QTextStream messageAsStream{&message};
      bool const succeeded =
         relativePath.endsWith(".xml") ? BeerXML::getInstance().importFromXML("", filePath, messageAsStream) :
                                         BeerJson::import("", filePath, messageAsStream);
      messageAsStream.flush();
      if (succeeded) {
         return "";
      }
      return QString{"Failed to import %1: %2"}.arg(filePath, message.isEmpty() ? "(no message)" : message);
   }

   int numYeastsOfType(Yeast::Type const type) {
      return ObjectStoreWrapper::findAllMatching<Yeast>(
         [type](Yeast const * yeast) { return yeast->type() == type; }
      ).size();
   }
}

//
// What we do is much the same in every test.  It's a macro because the Qt Test macros need to be in the test function.
//
// As well as the right number of things being read in, importing the same file a second time should not change anything,
// because everything in it should be recognised as something we already have.
//
#define IMPORT_AND_CHECK(relativePath, expectedCounts) \
   if (countEverything() != nothing) { \
      QSKIP("This test needs an empty database, so has to be run on its own"); \
   } \
   { \
      QString const errorMessage = importFile(relativePath); \
      QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage)); \
      QCOMPARE(countEverything(), QString{expectedCounts}); \
   } \
   { \
      QString const errorMessage = importFile(relativePath); \
      QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage)); \
      QCOMPARE(countEverything(), QString{expectedCounts}); \
   }

void LargeFileImportTests::testBeerXml() {
   IMPORT_AND_CHECK("beerXml/OldDefaultContent001-OriginalDefaultData.xml",
                    "248 Fermentable, 62 Hop, 84 Misc, 18 Yeast, 98 Style, 4 Equipment, 14 Water, 29 Mash, "
                    "29 Boil, 29 Fermentation, 29 Recipe");

   // BeerXML has a type for wheat yeasts...
   QCOMPARE(numYeastsOfType(Yeast::Type::Wheat), 1);
   auto const wheatYeast = findByName<Yeast>("WLP300 - Hefeweizen Ale Yeast");
   QVERIFY(wheatYeast);
   QVERIFY(wheatYeast->type() == Yeast::Type::Wheat);
   // ...but not one for "other"
   QCOMPARE(numYeastsOfType(Yeast::Type::Other), 0);

   // Accented characters
   QVERIFY(findByName<Style>("Düsseldorf Altbier"));

   // Check the different parts of a recipe got joined up
   auto const recipe = findByName<Recipe>("Bt: American IPA");
   QVERIFY(recipe);
   QVERIFY(recipe->style());
   QCOMPARE(recipe->style()->name(), QString{"American IPA"});
   QVERIFY(recipe->equipment());
   QCOMPARE(recipe->equipment()->name(), QString{"5.5 gal - All Grain - 10 gal Igloo Cooler"});
   QCOMPARE(recipe->fermentableAdditions().size(), 4);
   QCOMPARE(recipe->hopAdditions        ().size(), 4);
   QCOMPARE(recipe->yeastAdditions      ().size(), 1);
   QVERIFY(fuzzyComp(recipe->batchSize_l(), 20.820, 0.001));
   return;
}

void LargeFileImportTests::testBeerJsonStyles() {
   IMPORT_AND_CHECK("beerJson/OldDefaultContent002-BJCP_2021_Styles.json",
                    "0 Fermentable, 0 Hop, 0 Misc, 0 Yeast, 110 Style, 0 Equipment, 0 Water, 0 Mash, "
                    "0 Boil, 0 Fermentation, 0 Recipe");

   auto const style = findByName<Style>("Kölsch");
   QVERIFY(style);
   QCOMPARE(style->styleGuide(), QString{"BJCP2021"});
   QVERIFY(style->ogMin() && fuzzyComp(*style->ogMin(), 1.044, 0.0001));
   return;
}

void LargeFileImportTests::testBeerJsonHopsAndYeasts() {
   IMPORT_AND_CHECK("beerJson/OldDefaultContent003-Ingredients-Hops-Yeasts.json",
                    "0 Fermentable, 273 Hop, 0 Misc, 296 Yeast, 0 Style, 0 Equipment, 0 Water, 0 Mash, "
                    "0 Boil, 0 Fermentation, 0 Recipe");

   auto const hop = findByName<Hop>("Admiral");
   QVERIFY(hop);
   QVERIFY(fuzzyComp(hop->alpha_pct(), 14.6, 0.001));

   //
   // BeerJSON 1.0 does not have a type for wheat yeasts.  (In this file, they are of type "ale".)
   //
   QCOMPARE(numYeastsOfType(Yeast::Type::Wheat),  0);
   QCOMPARE(numYeastsOfType(Yeast::Type::Other),  4);
   QCOMPARE(numYeastsOfType(Yeast::Type::Lager), 54);

   //
   // Where there are different yeasts (eg from different producers) with the same name, we should have added a number to the
   // name
   //
   auto const yeast  = findByName<Yeast>("London Ale"    );
   auto const yeast1 = findByName<Yeast>("London Ale (1)");
   QVERIFY(yeast );
   QVERIFY(yeast1);
   QVERIFY(yeast->laboratory() != yeast1->laboratory());
   return;
}

void LargeFileImportTests::testBeerJsonYeasts() {
   IMPORT_AND_CHECK("beerJson/OldDefaultContent004-MoreYeasts.json",
                    "0 Fermentable, 0 Hop, 0 Misc, 275 Yeast, 0 Style, 0 Equipment, 0 Water, 0 Mash, "
                    "0 Boil, 0 Fermentation, 0 Recipe");

   QCOMPARE(numYeastsOfType(Yeast::Type::Brett), 32);
   QCOMPARE(numYeastsOfType(Yeast::Type::Kveik), 30);

   // This file has temperatures in Fahrenheit
   auto const yeast = findByName<Yeast>("German Ale");
   QVERIFY(yeast);
   QVERIFY(yeast->minTemperature_c() && fuzzyComp(*yeast->minTemperature_c(), 17.778, 0.001));
   QVERIFY(yeast->maxTemperature_c() && fuzzyComp(*yeast->maxTemperature_c(), 22.222, 0.001));
   return;
}
