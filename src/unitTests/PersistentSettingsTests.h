/*======================================================================================================================
 * unitTests/PersistentSettingsTests.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef UNITTESTS_PERSISTENTSETTINGSTESTS_H
#define UNITTESTS_PERSISTENTSETTINGSTESTS_H
#pragma once

#include <memory>

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for what we store in the config file, including reading settings from older versions of the software
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class PersistentSettingsTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   PersistentSettingsTests();
   virtual ~PersistentSettingsTests();

private:
   // Private implementation details - see https://herbsutter.com/gotw/_100/
   class impl;
   std::unique_ptr<impl> pimpl;

private slots:
   //! \brief Verify that database type and date format are correctly converted from numbers to strings
   void testMigrateNumbersToStrings();

   /**
    * \brief Verify that, if the user chose which volume per mass units to use for a field before we corrected the order
    *        of these units, then we still use the units they chose.
    */
   void testVolumePerMassScalesUpdate();

   //! \brief Verify that we only do each migration once, and that a new config file needs no special handling
   void testMigrateRenamedFields();
   void testMigrateOnlyOnce();

   /**
    * \brief Verify that, when the user has chosen a unit for a particular field, we correctly convert the way that this
    *        used to be stored
    */
   void testMigrateUnitsForFields();

   //! \brief Verify that what we save is what we subsequently read back
   void testDatabaseTypeAndDateFormat();

   /**
    * \brief Verify the units chosen for individual fields: that we save them by name, that we can read them back, and
    *        that they are ignored if the user switches to different units.
    */
   void testUnitsForFields();

   //! \brief Verify that numbers in the config file are read correctly regardless of locale
   void testNumbersInOtherLocales();
};

#endif
