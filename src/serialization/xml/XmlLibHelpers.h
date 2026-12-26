/*======================================================================================================================
 * serialization/xml/XmlLibHelpers.h is part of Brewtarget, and is copyright the following authors 2020-2026:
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
#ifndef SERIALIZATION_XML_XMLLIBHELPERS_H
#define SERIALIZATION_XML_XMLLIBHELPERS_H
#pragma once

#include <memory>

#include <libxml2/libxml/parser.h>
#include <libxml2/libxml/xmlerror.h>
#include <libxml2/libxml/xpath.h>

#include <QByteArray>
#include <QString>
#include <QTextStream>

#include "serialization/xml/XmlErrorHandler.h"
#include "utils/CWrappers.h"

namespace XmlLibHelpers {

   QString elementTypeToString(xmlElementType const elementType);

   /**
    * Owning wrapper around xmlXPathObject
    *
    * NOTE that what we own, and free when we go out of scope, is the \b list of nodes.  The nodes themselves belong to
    * the document, so it's fine to carry on using an xmlNode pointer after the \c XPathResult it came from has gone.
    */
   class XPathResult {
   public:
      /**
       * \param xPathObject The result of calling \c xmlXPathEvalExpression.  We take ownership of this.  It's OK for it
       *                    to be \c nullptr (which means there was an error), in which case \c numNodes will return 0.
       */
      explicit XPathResult(xmlXPathObject * xPathObject);
      ~XPathResult();

      std::size_t numNodes() const;

      /**
       * Return the specified node in the set.  index >= 0 counts from start of list; index < 0 counts from end of list
       *
       * Caller's responsibility to establish that numNodes > 0 and |index| < numNodes before calling this
       */
      xmlNode * node(int index) const;

   private:
      CWrappers::unique_ptr<xmlXPathObject, xmlXPathFreeObject> m_xPathObject;
   };

   /**
    *
    * @return
    */
   QString toQString(xmlChar const * xmlCharString);

   /**
    * We don't directly go from QString to xmlChar const * because QString::toUtf8() returns a new QByteArray, so we'd
    * risk that going out of scope, eg if we wrote `xmlChar const * utf8String = someConverter(myQString);`
    *
    * Forcing the caller to explicitly handle the QByteArray hopefully makes it less likely we hit such an error.
    */
   xmlChar const * asXmlCharString(QByteArray const & qByteArray);

   /**
    * Although we can access child nodes directly through libxml2's xmlNode strut, the native storage is a doubly-linked
    * list (via xmlNode::next and xmlNode::prev).  This function gives us a vector of pointers to child nodes.
    *
    * @param node
    * @return
    */
   std::vector<xmlNode *> childNodes(xmlNode const * node);

   /**
    * @return The value of the named attribute, or empty string if there isn't one
    */
   QString attribute(xmlNode const & node, char const * const attributeName);

   /**
    * The text inside an element can be split between several child nodes, eg if part of it is in a CDATA section or if
    * there's a comment in the middle of it.  This puts it all back together (and leaves out any comments).
    *
    * @return All the text inside a node
    */
   QString textContent(xmlNode const & node);

   /**
    * As textContent, but includes comments, eg for "<TYPE>Aroma<!--Flavor--></TYPE>" this returns
    * "Aroma<!--Flavor-->".
    */
   QString textContentWithComments(xmlNode const & node);

}

#endif