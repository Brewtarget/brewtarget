/*======================================================================================================================
 * serialization/xml/XmlSchemaOutline.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef SERIALIZATION_XML_XMLSCHEMAOUTLINE_H
#define SERIALIZATION_XML_XMLSCHEMAOUTLINE_H
#pragma once

#include <map>
#include <memory>
#include <optional>

#include <QMap>
#include <QString>
#include <QStringList>

#include <libxml2/libxml/tree.h>

/**
 * \brief Simplified view of an XSD, giving, for each type of record, what fields it has, and, for each field, what
 *        values are valid.
 *
 *        We need this for \c BeerXmlRepairer, because the XSD validation functions in libxml2 can only tell us that
 *        something is wrong, not what would be right.  Getting this information from the XSD itself means that we don't
 *        have to have a second copy of it in the C++ code.
 *
 *        NOTE that this only understands the parts of XSD that are used in schemas/beerxml/v1/BeerXml.xsd.  In
 *        particular, every simple type needs to be either built-in (eg xs:decimal) or a restriction of another one.
 */
class XmlSchemaOutline {
public:
   enum class ValueType {
      Text,
      Decimal,
      Integer,
      Enumeration, //!< One of a fixed list of strings
   };

   //! \brief What is allowed inside a field that isn't a record
   struct SimpleType {
      //! \brief Eg "SpecificGravity".  Empty for an anonymous type (which is what most enumerations are)
      QString               name          = {};
      ValueType             valueType     = ValueType::Text;
      std::optional<double> minimum       = {};
      std::optional<double> maximum       = {};
      QStringList           allowedValues = {}; //!< Only for \c ValueType::Enumeration
   };

   struct Record;

   //! \brief Exactly one of \c record and \c simpleType will be set
   struct Field {
      std::shared_ptr<SimpleType const> simpleType = nullptr;
      Record const *                    record     = nullptr;
      bool                              isRequired = false;
      bool                              canRepeat  = false;
   };

   struct Record {
      QMap<QString, Field> fields = {}; //!< Key is XML tag, eg "NAME"

      //! \return \c nullptr if there is no such field
      Field const * field(QString const & tag) const;

      /**
       * \brief Eg for the record inside <HOPS>...</HOPS>, where all that is allowed is a list of <HOP>...</HOP>, this
       *        returns "HOP".  Empty string if this is some other type of record.
       */
      QString listOf() const;
   };

   /**
    * \param schemaResource Same as the parameter to the constructor of \c XmlSchema
    * \throws std::runtime_error if there's a problem.  (This would be a coding error, as the schema is one of our own
    *         files.)
    */
   explicit XmlSchemaOutline(QString const & schemaResource);
   ~XmlSchemaOutline();

   //! \return Name of the outermost element
   QString const & rootTag() const;

   Record const & root() const;

private:
   Record const * getRecord(QString const & typeName);
   std::shared_ptr<SimpleType const> getSimpleType(QString const & typeName);
   std::shared_ptr<SimpleType const> readSimpleType(xmlNode const & simpleTypeNode);
   void readFields(xmlNode const & node, Record & record);

   QString m_rootTag = {};
   Record  m_root    = {};
   //! \brief Named types.  NB: std::map because we rely on the fact that adding elements doesn't move existing ones.
   std::map<QString, Record> m_records = {};
   std::map<QString, std::shared_ptr<SimpleType const>> m_simpleTypes = {};
   //! \brief Definitions of named types.  Only used in the constructor.
   std::map<QString, xmlNode const *> m_typeNodes = {};

   // We don't need this to be copyable, and copying it would invalidate all the pointers to Record
   XmlSchemaOutline(XmlSchemaOutline const &) = delete;
   XmlSchemaOutline & operator=(XmlSchemaOutline const &) = delete;
};

#endif
