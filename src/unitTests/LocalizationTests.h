/*======================================================================================================================
 * unitTests/LocalizationTests.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef UNITTESTS_LOCALIZATIONTESTS_H
#define UNITTESTS_LOCALIZATIONTESTS_H
#pragma once

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for language codes, including Brazilian and European Portuguese
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class LocalizationTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   LocalizationTests();
   ~LocalizationTests() override;

private slots:
   //! \brief Verify that Portuguese aliases resolve to the Brazilian or European language codes
   void testCanonicalPortugueseCodes();

   //! \brief Verify that setting the language keeps Brazilian and European Portuguese distinct
   void testPortugueseLanguageSelection();
};

#endif
