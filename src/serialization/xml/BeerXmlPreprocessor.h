/*======================================================================================================================
 * serialization/xml/BeerXmlPreprocessor.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef SERIALIZATION_XML_BEERXMLPREPROCESSOR_H
#define SERIALIZATION_XML_BEERXMLPREPROCESSOR_H
#pragma once

#include <optional>

#include <QByteArray>

/**
 * \brief Functions for turning the raw contents of a BeerXML file into something that libxml2 can parse.
 *
 *        BeerXML files are not, strictly speaking, valid XML, as they don't have a single root element.  (See comment
 *        in schemas/beerxml/v1/BeerXml.xsd.)  Also, some programs write files with errors that would prevent any
 *        standards-compliant XML parser from reading them.  Eg the encoding in the XML declaration is wrong, or the
 *        file contains HTML entities, such as "&eacute;", that are not part of XML.
 *
 *        So this is where we fix all the things that have to be fixed before the file is parsed.  (Things that can be
 *        fixed after that are dealt with in \c BeerXmlRepairer.)
 */
namespace BeerXmlPreprocessor {

   /**
    * \brief Do whatever we need to the contents of a BeerXML file so that we can parse it as XML.  Specifically:
    *          - Work out what character encoding the file actually uses, and convert to UTF-8
    *          - Remove the XML declaration (which is allowed to be missing) and any DOCTYPE
    *          - Correct, or remove, characters and entity references that are not allowed in XML
    *          - Add our own XML declaration and put everything inside a BEER_XML element
    *
    *        None of this changes the number of lines or what is on each one (except for a bit of extra text at the
    *        start of the first line), so the line numbers in any subsequent error messages are the ones the user sees
    *        on opening the file in a text editor.
    *
    * \param fileContents
    * \return \c std::nullopt if this is obviously not an XML file
    */
   [[nodiscard]] std::optional<QByteArray> preprocess(QByteArray const & fileContents);

}

#endif
