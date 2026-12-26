/*======================================================================================================================
 * unitTests/BeerXmlTests.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef UNITTESTS_BEERXMLTESTS_H
#define UNITTESTS_BEERXMLTESTS_H
#pragma once

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for reading and writing BeerXML.  We should be strict about what we write, and tolerant about what we
 *        read.  (Some older BeerXML tests are in \c SerializationTests.)
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class BeerXmlTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   BeerXmlTests();
   virtual ~BeerXmlTests();

private slots:
   //! \brief Everything in our default content is valid BeerXML when we write it out, and so are various awkward cases
   void testExportIsStrictlyValid();

   //! \brief Any tag that we can write is one that we can read
   void testSchemasConsistent();

   /**
    * \brief The corrections we make to individual fields when reading a file.  There is one row of test data for each
    *        thing that another program might get wrong.
    */
   void testRepairs_data();
   void testRepairs();

   //! \brief We don't change anything in a file we wrote ourselves
   void testNoRepairsToOwnFiles();

   //! \brief Amounts of yeast and misc: units, packets, AMOUNT_IS_WEIGHT
   void testAmounts();

   //! \brief Things that aren't part of BeerXML, but that we want back when we read our own files
   void testRoundTripDetails();

   //! \brief SUPPLIER on a fermentable is read as the producer if there isn't a PRODUCER, and we write producer as both
   void testSupplier();

   //! \brief Files with the wrong encoding, or that aren't valid XML, but that we can nonetheless read
   void testPreprocessor_data();
   void testPreprocessor();

   //! \brief For files we can't read, the user gets a useful message
   void testUnreadableFiles();

   //! \brief Missing or empty fields don't stop us reading a file
   void testMissingFields();

   //! \brief Complete recipes, similar to those written by various other programs
   void testImportFromOtherPrograms();
};

#endif
