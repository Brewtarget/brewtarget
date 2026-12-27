/*======================================================================================================================
 * unitTests/LargeFileImportTests.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef UNITTESTS_LARGEFILEIMPORTTESTS_H
#define UNITTESTS_LARGEFILEIMPORTTESTS_H
#pragma once

#include "unitTests/TestClassBase.h"

/**
 * \brief Tests that we can import large files into an empty database.
 *
 *        The BeerXML and BeerJSON files here are what used to be our default content.  In version 5.5.0, we converted all of
 *        that to dotBeer (see comments in \c DefaultContentLoader::updateContentIfNecessary) but the old files are still good
 *        test data.  Because they are only used for testing, there is no need to keep them in step with the current default
 *        content.  (Importing the latter is tested in \c SerializationTests::testReimport amongst other places.)
 *
 *        When run from Meson or CTest, each test is run on its own, and thus gets a new database.  When run any other way,
 *        only the first of these tests has an empty database, and the others get skipped.
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class LargeFileImportTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   LargeFileImportTests();
   ~LargeFileImportTests() override;

private slots:
   //! \brief A bit of everything (including recipes) in BeerXML
   void testBeerXml();

   //! \brief The BJCP 2021 styles in BeerJSON
   void testBeerJsonStyles();

   //! \brief Hops and yeasts in BeerJSON
   void testBeerJsonHopsAndYeasts();

   //! \brief Yeasts in BeerJSON
   void testBeerJsonYeasts();
};

#endif
