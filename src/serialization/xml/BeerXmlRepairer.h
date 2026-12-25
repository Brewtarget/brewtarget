/*======================================================================================================================
 * serialization/xml/BeerXmlRepairer.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef SERIALIZATION_XML_BEERXMLREPAIRER_H
#define SERIALIZATION_XML_BEERXMLREPAIRER_H
#pragma once

class ImportRecordCount;
class XmlDocument;
class XmlSchemaOutline;

/**
 * \brief A lot of programs write files that are not quite valid BeerXML.  Rather than refuse to read such files, we
 *        follow Postel's principle (https://en.wikipedia.org/wiki/Robustness_principle) as far as we sensibly can.
 *        Having parsed the file, but before validating it against our schema, we go through and correct the things that
 *        we know how to correct, and remove the things that we don't.
 *
 *        In outline:
 *           - Structure: Tags that we don't recognise are removed.  (The BeerXML standard says we should ignore them.)
 *             But, first, we check for things such as tags being in the wrong case, or a <RECIPE> that isn't inside
 *             <RECIPES>.
 *           - Units: Where there is good evidence that a value is not in the units required by the BeerXML standard, we
 *             convert it.  This is either because the value isn't possible in the required units (in which case we use
 *             the same logic as when the user types something in the UI -- see \c Measurement::Unit::sanitise) or
 *             because there is an accompanying "display" field that tells us what units were actually used.
 *           - Other values: Things that mean "not set" are removed, so that we use our own default value.  Things such
 *             as "Yes" instead of "TRUE", or "Whirlpool" instead of "Aroma" are corrected.
 *
 *        Fields that we can't make sense of are removed, so that the rest of the file can be read.
 *
 *        Where there is some guesswork, or we ignored something that ought to have had a value, we add a message to
 *        \c ImportRecordCount so that the user can check the results.  All the other changes are just logged.
 */
namespace BeerXmlRepairer {
   /**
    * \param document       The document to modify
    * \param schemaOutline  Tells us what fields each record has, and what's valid for them
    * \param stats          For telling the user about the changes we made
    */
   void repair(XmlDocument & document, XmlSchemaOutline const & schemaOutline, ImportRecordCount & stats);
}

#endif
