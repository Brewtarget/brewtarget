/*======================================================================================================================
 * unitTests/MainWindowTests.h is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#ifndef UNITTESTS_MAINWINDOWTESTS_H
#define UNITTESTS_MAINWINDOWTESTS_H
#pragma once

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for \c MainWindow.
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class MainWindowTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   MainWindowTests();
   ~MainWindowTests() override;

private slots:
   /**
    * \brief Verify that no two commands have the same keyboard shortcut, and that, where a field's label has a letter
    *        (eg "&Name"), it is possible to jump to the field
    */
   void testShortcuts();

   /**
    * \brief Verify, for each language, that no two items on the same menu share a letter -- ie the one after the
    *        ampersand in, eg, "&File" -- that the menu bar and the field labels in the main window don't share any
    *        either, that none of these letters is one that can't be typed with the Alt key, that nothing that has a
    *        letter in English is missing one, and that the keyboard shortcuts are the same as in English
    */
   void testMenuLetters_data();
   void testMenuLetters();

   /**
    * \brief Check that results in the brew log are shown in the right color for how they compare with what was expected
    */
   void testBrewLogColors();

   /**
    * \brief Check that the pitch rate calculator works out the right number of packets for the recipe's yeast, and, in
    *        particular, that it doesn't mix up \c Yeast::cellsPerPacket_billions (viable cells in one new packet) with
    *        \c RecipeAdditionYeast::cellCountBillions (total viable cells pitched)
    */
   void testPitchRateCalculator();

   /**
    * \brief Check that, when we merge items, any editors showing them do something sensible, and it's no longer possible to
    *        undo earlier changes.  (See \c MergeTests for tests of the merge itself.)
    */
   void testMergeWithEditors();

   /**
    * \brief Check that the water tab is updated if its recipe starts using a different water (eg because of a merge)
    */
   void testMergeOnWaterTab();
};

#endif