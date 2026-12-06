/*======================================================================================================================
 * unitTests/RecipeExtrasWidgetTests.cpp is part of Brewtarget, and is copyright the following authors 2026:
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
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

#include <QAbstractSpinBox>
#include <QMetaObject>
#include <QString>
#include <QtTest/QtTest>

#include "model/Recipe.h"
#include "unitTests/TestRegistry.h"
#include "ui_recipeExtrasWidget.h"
#include "widgets/RecipeExtrasWidget.h"

REGISTER_TEST_CLASS(RecipeExtrasWidgetTests)

RecipeExtrasWidgetTests::RecipeExtrasWidgetTests() = default;

RecipeExtrasWidgetTests::~RecipeExtrasWidgetTests() = default;

void RecipeExtrasWidgetTests::testDecimalTasteRating() {
   // A rating already stored on the recipe (for example an average of more than one judge) must come back with its
   // fractional part.  QSpinBox::setValue truncates this to 41.
   {
      Recipe recipe{QStringLiteral("Decimal taste rating display")};
      recipe.setTasteRating(41.25);

      RecipeExtrasWidget widget;
      widget.setRecipe(&recipe);
      QCOMPARE(static_cast<double>(widget.spinBox_tasteRating->value()), 41.25);
   }

   // Editing the field to a decimal must store that decimal, not the truncated whole number.
   {
      Recipe recipe{QStringLiteral("Decimal taste rating edit")};
      RecipeExtrasWidget widget;
      widget.setRecipe(&recipe);

      widget.spinBox_tasteRating->setValue(37.5);
      QVERIFY(QMetaObject::invokeMethod(widget.spinBox_tasteRating, &QAbstractSpinBox::editingFinished));
      QCOMPARE(recipe.tasteRating(), 37.5);
   }
}
