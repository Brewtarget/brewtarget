/*======================================================================================================================
 * unitTests/RecipeExtrasWidgetTests.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "unitTests/RecipeExtrasWidgetTests.h"

#include <optional>

#include <QSignalSpy>
#include <QString>
#include <QtTest/QtTest>

#include "measurement/Measurement.h"
#include "measurement/NonPhysicalQuantity.h"
#include "model/Recipe.h"
#include "unitTests/TestRegistry.h"
#include "widgets/RecipeExtrasWidget.h"
#include "widgets/SmartLabel.h"
#include "widgets/SmartLineEdit.h"
#include "widgets/UnitAndScalePopUpMenu.h"

REGISTER_TEST_CLASS(RecipeExtrasWidgetTests)

RecipeExtrasWidgetTests::RecipeExtrasWidgetTests() = default;

RecipeExtrasWidgetTests::~RecipeExtrasWidgetTests() = default;

namespace {
   //! \brief Simulate the user choosing a number of decimal places (or "Default") from the pop-up menu on \c label
   void chooseDecimalPlaces(SmartLabel & label, std::optional<Measurement::NumDecimalPlaces> const decimalPlaces) {
      // UnitAndScalePopUpMenu::exec would block waiting for the user, so we do the rest of what
      // SmartLabel::popContextMenu does.
      UnitAndScalePopUpMenu::applySelection(UnitAndScalePopUpMenu::Selection{decimalPlaces}, label);
      emit label.changedPrecision();
      return;
   }
}

void RecipeExtrasWidgetTests::testDecimalTasteRating() {
   QVERIFY(UnitAndScalePopUpMenu::isAvailableFor(Recipe::typeLookup.getType(PropertyNames::Recipe::tasteRating)));

   RecipeExtrasWidget widget;
   SmartLabel    & label = *widget.label_tasteRating;
   SmartLineEdit & field = *widget.lineEdit_tasteRating;

   // Start from a known state, in case a previous test run left something in the persistent settings
   label.setForcedDecimalPlaces(std::nullopt);

   //
   // A rating already stored on the recipe (eg an average of more than one judge's score) must be shown with its
   // fractional part.  By default, we show up to 2 decimal places, without trailing zeroes.  As in MeasurementTests, we
   // don't hard-code the expected text, as it depends on the locale (eg decimal separator).
   //
   Recipe recipe{QStringLiteral("Decimal taste rating")};
   recipe.setTasteRating(41.25);
   widget.setRecipe(&recipe);
   QCOMPARE(field.text(), Measurement::displayQuantity(41.25, 2));
   QCOMPARE(field.getOptValue<double>().value_or(-1.0), 41.25);

   recipe.setTasteRating(41.5);
   QCOMPARE(field.text(), Measurement::displayQuantity(41.5, 1));
   recipe.setTasteRating(41.0);
   QCOMPARE(field.text(), Measurement::displayQuantity(41.0, 0));

   // Taste rating is optional, so "not rated" is shown as a blank field (rather than 0) and reads back as unset
   recipe.setTasteRating(std::nullopt);
   QVERIFY(field.text().isEmpty());
   QVERIFY(!field.getOptValue<double>());
   recipe.setTasteRating(41.0);

   //
   // Showing the recipe must not, by itself, look like a user edit.  (With the old spin box, setting the value from the
   // recipe set a "rating changed" flag, so merely moving focus through the field created an undo entry.)  Losing focus
   // without editing gives editingFinished, which should not result in textModified.
   //
   QSignalSpy textModifiedSpy{&field, &SmartLineEdit::textModified};
   emit field.editingFinished();
   QCOMPARE(textModifiedSpy.count(), 0);

   //
   // The user can choose fewer decimal places, but the field still holds the unrounded value unless they edit it
   //
   recipe.setTasteRating(41.25);
   chooseDecimalPlaces(label, Measurement::NumDecimalPlaces{1});
   QCOMPARE(field.text(), Measurement::displayQuantity(41.25, 1));
   QCOMPARE(field.getOptValue<double>().value_or(-1.0), 41.25);

   // If the user types a new value, that's what we read back
   field.setText(Measurement::displayQuantity(37.5, 1));
   QCOMPARE(field.getOptValue<double>().value_or(-1.0), 37.5);

   // Going back to "Default" removes the setting
   chooseDecimalPlaces(label, std::nullopt);
   QVERIFY(!label.getForcedDecimalPlaces());

   return;
}
