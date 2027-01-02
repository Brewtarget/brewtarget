/*======================================================================================================================
 * unitTests/OptionDialogTests.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef UNITTESTS_OPTIONDIALOGTESTS_H
#define UNITTESTS_OPTIONDIALOGTESTS_H
#pragma once

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for \c OptionDialog.
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class OptionDialogTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   OptionDialogTests();
   ~OptionDialogTests() override;

private slots:
   //! \brief Verify that, when we show the dialog, the combo boxes show the user's current settings
   void testComboBoxesShowSettings();

   //! \brief Verify that each combo box offers the choices we expect
   void testComboBoxChoices();

   //! \brief Verify that we show the right language, including when we don't have translations for the system language
   void testLanguage();
};

#endif
