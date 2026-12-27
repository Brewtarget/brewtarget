/*======================================================================================================================
 * unitTests/DatabaseTests.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef UNITTESTS_DATABASETESTS_H
#define UNITTESTS_DATABASETESTS_H
#pragma once

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for the database layer, in particular schema upgrades
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class DatabaseTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   DatabaseTests();
   virtual ~DatabaseTests();

private slots:
   /**
    * \brief Take a copy of the default database from Brewtarget 2.3.1 (which has schema version "2.1.0", ie 3), and
    *        check that we can upgrade it to the latest schema version.  As well as checking that the migration
    *        succeeds, we check that the upgraded database has all the tables and columns of a database created from
    *        scratch at the latest schema version, and that its data is self-consistent.
    */
   void testUpgradeBrewtarget231Database();

   /**
    * \brief Check the logic for things (eg Mash) that can be shared between Recipes and locked -- see
    *        \c model/LockablePropertyBase.h and the related functions in \c model/RecipeUtils.h.
    */
   void testLockingAndSharing();

   /**
    * \brief Check automatic Recipe versioning (see \c RecipeUtils::prepareForPropertyChange): changing a brewed Recipe
    *        creates one new version (to which the BrewLogs move), and nothing else does.
    */
   void testAutomaticVersioning();

   /**
    * \brief A hard delete that does not remove exactly one database row must leave the object in the cache, with its
    *        key unchanged, so the cache and the database cannot disagree.
    */
   void testHardDeleteKeepsCacheWhenRowRemains();

   /**
    * \brief Check that \c DbTransaction objects can be nested, and that a set of nested transactions succeeds or fails as
    *        a whole.
    */
   void testNestedTransactions();

   /**
    * \brief Check that functions registered with \c DbTransaction::onRollback are called when, and only when, they should
    *        be, and that new objects are removed from memory if the transaction in which they were stored is rolled back.
    */
   void testOnRollback();

   /**
    * \brief Check that, when an insert or update does not get written to the database, we don't behave as though it did.
    */
   void testFailedWrites();

   /**
    * \brief Check that, if moving newly-imported default Recipes to the right folder fails, the database is left as it
    *        was before we started, so that the move can be done the next time the program is run.  See
    *        https://github.com/Brewtarget/brewtarget/issues/1244.
    */
   void testFailedDefaultContentTidyUp();

   /**
    * \brief Check that, for hops and styles that we supplied without notes or category numbers respectively, we fill in what
    *        is missing without changing anything that the user has entered
    */
   void testFillInMissingDetails();

   /**
    * \brief Check that we can copy all our data to a new database, as happens when the user switches from SQLite to
    *        PostgreSQL (or vice versa).
    *
    *        This, and \c testFailedCopyToNewDatabase, are run once with a new PostgreSQL database and once with a new
    *        SQLite one.  The former is skipped if we can't create a PostgreSQL database.  See comment on
    *        \c ScratchDatabase in DatabaseTests.cpp for what is needed.
    */
   void testCopyToNewDatabase_data();
   void testCopyToNewDatabase();

   /**
    * \brief Check that, if there is an error copying our data to a new database, we get told why, and the new database
    *        is left as it was, so it's possible to fix the problem and try again.  See
    *        https://github.com/Brewtarget/brewtarget/issues/1127.
    */
   void testFailedCopyToNewDatabase_data();
   void testFailedCopyToNewDatabase();

   /**
    * \brief Check that we can upgrade PostgreSQL databases with older versions of the schema, that this doesn't need
    *        any special permissions, and that the result is the same as for SQLite.  (Skipped if we can't create a
    *        PostgreSQL database.)
    */
   void testUpgradePostgreSql_data();
   void testUpgradePostgreSql();

   /**
    * \brief Check that we can tell whether a PostgreSQL user is allowed to create tables.  (Skipped if we can't create
    *        a PostgreSQL database.)
    */
   void testCanCreateTables();
};

#endif
