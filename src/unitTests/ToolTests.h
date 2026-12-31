/*======================================================================================================================
 * unitTests/ToolTests.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef UNITTESTS_TOOLTESTS_H
#define UNITTESTS_TOOLTESTS_H
#pragma once

#include "unitTests/TestClassBase.h"

/**
 * \brief Unit tests for the calculators etc in \c src/tools.
 *
 *        See comment in \c unitTests/TestRegistry.h for how to add new tests.
 */
class ToolTests : public UnitTests::TestClassBase {
   Q_OBJECT

public:
   ToolTests();
   ~ToolTests() override;

private slots:
   /**
    * \brief Mash infusion calculation in \c StrikeWaterDialog, including that we don't get a silly answer if the target
    *        temperature and the infusion water temperature are the same but entered in different units.
    */
   void testMashInfusion();

   //! \brief 0°C is a valid temperature in \c AlcoholTool, and not the same as leaving the field blank
   void testAlcoholToolZeroCelsius();

   /**
    * \brief Calculations behind \c OgCorrectionTool: what OG we predict from pre-boil measurements, and that each of the
    *        remedies we suggest actually gives the target OG
    */
   void testOgCorrection();
};

#endif
