/*======================================================================================================================
 * unitTests/RecipeExtrasWidgetTests.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef UNITTESTS_RECIPEEXTRASWIDGETTESTS_H
#define UNITTESTS_RECIPEEXTRASWIDGETTESTS_H
#pragma once

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for \c RecipeExtrasWidget.
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class RecipeExtrasWidgetTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   RecipeExtrasWidgetTests();
   ~RecipeExtrasWidgetTests() override;

private slots:
   /**
    * \brief Taste rating is a decimal on the BJCP 0-50 scale (an overall score can be an average of whole-number
    *        judge scores).  The extras UI must show that fractional part (without unnecessary trailing zeroes), let the
    *        user choose the number of decimal places, and not treat merely showing a recipe as an edit.
    */
   void testDecimalTasteRating();
};

#endif
