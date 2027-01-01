/*======================================================================================================================
 * unitTests/MergeTests.h is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#ifndef UNITTESTS_MERGETESTS_H
#define UNITTESTS_MERGETESTS_H
#pragma once

#include "unitTests/TestClassBase.h"

/**
 * \brief Tests for merging records -- see \c utils/NamedEntityMerge.h
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class MergeTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   MergeTests();
   ~MergeTests() override;

private slots:
   /**
    * \brief A recipe has two water profiles.  Merging should change only the one(s) that used the deleted profile.
    */
   void testWater();

   /**
    * \brief Merging two hops should change recipes and stock purchases to use the one we keep, both in memory and in
    *        the DB, and recipes should then respond to changes to that hop.
    */
   void testIngredient();

   /**
    * \brief Merging something used in a brewed recipe should not create a new version of the recipe
    */
   void testBrewedRecipe();

   /**
    * \brief We can't delete something that's locked, so that must be the one we keep
    */
   void testLocked();

   /**
    * \brief Check how we decide which item to keep and which values to suggest, and that we count recipes correctly
    */
   void testWhichToKeep();

   /**
    * \brief If a mash that automatically adjusts to its recipe ends up being shared, the automatic adjustment is turned
    *        off
    */
   void testKeptInSyncMash();

   /**
    * \brief If there is a problem writing to the DB part way through a merge, then nothing should change in the DB
    */
   void testFailedWrite();

   /**
    * \brief Check we include everything we should in the differences we show to the user before merging
    */
   void testDifferences();

   /**
    * \brief Fields such as minimum and maximum should be next to each other, and we should suggest using both from the
    *        same item
    */
   void testLinkedFields();

   /**
    * \brief Merge more than two items, taking different fields from each.  (See also \c
    *        ModelPropertyTests::testMerging, which checks every field.)
    */
   void testChoices();

   /**
    * \brief Test choosing values, editing text, etc in the table
    */
   void testTableModel();

   /**
    * \brief Test clicking and typing in the dialog
    */
   void testDialog();
};

#endif