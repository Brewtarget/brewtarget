/*======================================================================================================================
 * unitTests/ModelPropertyTests.h is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#ifndef UNITTESTS_MODELPROPERTYTESTS_H
#define UNITTESTS_MODELPROPERTYTESTS_H
#pragma once

#include "unitTests/TestClassBase.h"

/**
 * \brief Tests that sweep over _every_ writable Qt property of our model classes, rather than ones we thought to list.
 *
 *        When we add a property to a class such as \c Hop, there are lots of places it has to be mentioned: the copy
 *        constructor, \c compareWith, the \c NamedParameterBundle constructor, the database mapping, the dotBeer mapping
 *        and so on.  It's easy to miss one, and, if we do, there is usually no error, just data that quietly gets lost
 *        or ignored.  The tests here should fail in such cases, without our having to remember to extend them.
 *
 *        Where a property is deliberately left out of something (eg because it doesn't exist in BeerJSON), it needs to be
 *        in the relevant list of exceptions at the top of the .cpp file.  A test also fails if it finds that something in
 *        its list of exceptions does not need to be there.
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class ModelPropertyTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   ModelPropertyTests();
   virtual ~ModelPropertyTests();

private slots:
   /**
    * \brief For each property, check that two objects that differ only in that property are not equal.  (This matters
    *        because it is how we detect duplicates on import.)
    */
   void testComparison();

   /**
    * \brief For each property, check that, when merging two objects that differ only in that property, we notice the
    *        difference and can use either value
    */
   void testMerging();

   //! \brief For each property, check that its value is copied by the copy constructor
   void testCopying();

   /**
    * \brief For each property, change it on an object that is already stored, then read everything back in from the
    *        database, and check that no property (whether or not it is the one we changed) has the wrong value.
    */
   void testDatabase();

   //! \brief For each property, export to file, read back in, and check that no property has changed
   //! @{
   void testDotBeerRoundTrip();
   void testBeerJsonRoundTrip();
   //! @}
};

#endif