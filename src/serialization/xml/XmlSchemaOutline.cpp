/*======================================================================================================================
 * serialization/xml/XmlSchemaOutline.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "serialization/xml/XmlSchemaOutline.h"

#include <stdexcept>

#include <QDebug>
#include <QFile>

#include "serialization/xml/XmlDocument.h"
#include "serialization/xml/XmlLibHelpers.h"

namespace {
   QString attribute(xmlNode const & node, char const * const attributeName) {
      return XmlLibHelpers::attribute(node, attributeName);
   }

   bool hasTag(xmlNode const & node, char const * const tag) {
      return node.type == XML_ELEMENT_NODE && XmlLibHelpers::toQString(node.name) == QLatin1StringView{tag};
   }
}

XmlSchemaOutline::Field const * XmlSchemaOutline::Record::field(QString const & tag) const {
   auto const match = this->fields.constFind(tag);
   return match == this->fields.constEnd() ? nullptr : &*match;
}

QString XmlSchemaOutline::Record::listOf() const {
   if (this->fields.size() == 1 && this->fields.first().record && this->fields.first().canRepeat) {
      return this->fields.firstKey();
   }
   return "";
}

XmlSchemaOutline::XmlSchemaOutline(QString const & schemaResource) {
   QFile schemaFile{schemaResource};
   if (!schemaFile.open(QIODevice::ReadOnly)) {
      qCritical() << Q_FUNC_INFO << "Could not open schema file resource" << schemaResource;
      throw std::runtime_error("Could not open schema file resource");
   }
   // An XSD is itself an XML document
   XmlDocument const schemaDocument{schemaFile.readAll(), schemaResource};
   xmlNode const * const schemaNode = xmlDocGetRootElement(schemaDocument.get());

   xmlNode const * rootElementNode = nullptr;
   for (xmlNode const * const node : XmlLibHelpers::childNodes(schemaNode)) {
      if (hasTag(*node, "simpleType") || hasTag(*node, "complexType")) {
         this->m_typeNodes[attribute(*node, "name")] = node;
      } else if (hasTag(*node, "element")) {
         rootElementNode = node;
      }
   }
   if (!rootElementNode) {
      qCritical() << Q_FUNC_INFO << "No root element in" << schemaResource;
      throw std::runtime_error("Schema has no root element");
   }

   this->m_rootTag = attribute(*rootElementNode, "name");
   this->readFields(*rootElementNode, this->m_root);
   // The nodes will no longer exist after we return
   this->m_typeNodes.clear();
   qDebug() << Q_FUNC_INFO << "Read" << this->m_records.size() << "record types from" << schemaResource;
   return;
}

XmlSchemaOutline::~XmlSchemaOutline() = default;

QString const & XmlSchemaOutline::rootTag() const {
   return this->m_rootTag;
}

XmlSchemaOutline::Record const & XmlSchemaOutline::root() const {
   return this->m_root;
}

XmlSchemaOutline::Record const * XmlSchemaOutline::getRecord(QString const & typeName) {
   if (auto const match = this->m_records.find(typeName); match != this->m_records.end()) {
      return &match->second;
   }
   // Create the entry before we read what's inside it, in case a type refers to itself
   Record & record = this->m_records[typeName];
   this->readFields(*this->m_typeNodes.at(typeName), record);
   return &record;
}

void XmlSchemaOutline::readFields(xmlNode const & node, Record & record) {
   for (xmlNode const * const child : XmlLibHelpers::childNodes(&node)) {
      if (!hasTag(*child, "element")) {
         // Could be a comment, or something that groups elements (all, sequence, choice, complexType)
         if (child->type == XML_ELEMENT_NODE) {
            this->readFields(*child, record);
         }
         continue;
      }

      Field field;
      // Both attributes default to 1 in XSD
      field.isRequired = attribute(*child, "minOccurs") != "0";
      field.canRepeat  = attribute(*child, "maxOccurs") == "unbounded" ||
                         attribute(node  , "maxOccurs") == "unbounded";
      if (QString const typeName = attribute(*child, "type"); typeName.isEmpty()) {
         for (xmlNode const * const grandchild : XmlLibHelpers::childNodes(child)) {
            if (hasTag(*grandchild, "simpleType")) {
               field.simpleType = this->readSimpleType(*grandchild);
            }
         }
         if (!field.simpleType) {
            throw std::runtime_error("Anonymous record types not supported in schema");
         }
      } else if (auto const match = this->m_typeNodes.find(typeName);
                 match != this->m_typeNodes.end() && hasTag(*match->second, "complexType")) {
         field.record = this->getRecord(typeName);
      } else {
         field.simpleType = this->getSimpleType(typeName);
      }
      record.fields.insert(attribute(*child, "name"), field);
   }
   return;
}

std::shared_ptr<XmlSchemaOutline::SimpleType const> XmlSchemaOutline::getSimpleType(QString const & typeName) {
   if (auto const match = this->m_simpleTypes.find(typeName); match != this->m_simpleTypes.end()) {
      return match->second;
   }

   std::shared_ptr<SimpleType const> result;
   if (auto const match = this->m_typeNodes.find(typeName); match != this->m_typeNodes.end()) {
      result = this->readSimpleType(*match->second);
   } else {
      // Built-in type
      SimpleType simpleType{.name = typeName};
      if (typeName == "xs:decimal" || typeName == "xs:double") {
         simpleType.valueType = ValueType::Decimal;
      } else if (typeName == "xs:integer" || typeName == "xs:int") {
         simpleType.valueType = ValueType::Integer;
      } else if (typeName == "xs:nonNegativeInteger" || typeName == "xs:unsignedInt") {
         simpleType.valueType = ValueType::Integer;
         simpleType.minimum   = 0.0;
      } else if (typeName == "xs:positiveInteger") {
         simpleType.valueType = ValueType::Integer;
         simpleType.minimum   = 1.0;
      } else if (typeName != "xs:string" && typeName != "xs:date") {
         qCritical() << Q_FUNC_INFO << "Unsupported type in schema:" << typeName;
         throw std::runtime_error("Unsupported type in schema");
      }
      result = std::make_shared<SimpleType const>(simpleType);
   }
   this->m_simpleTypes[typeName] = result;
   return result;
}

std::shared_ptr<XmlSchemaOutline::SimpleType const> XmlSchemaOutline::readSimpleType(xmlNode const & simpleTypeNode) {
   for (xmlNode const * const node : XmlLibHelpers::childNodes(&simpleTypeNode)) {
      if (!hasTag(*node, "restriction")) {
         continue;
      }
      // Start with whatever it is we are restricting
      SimpleType simpleType{*this->getSimpleType(attribute(*node, "base"))};
      simpleType.name = attribute(simpleTypeNode, "name");
      for (xmlNode const * const facet : XmlLibHelpers::childNodes(node)) {
         QString const value = attribute(*facet, "value");
         if (hasTag(*facet, "minInclusive")) {
            simpleType.minimum = value.toDouble();
         } else if (hasTag(*facet, "maxInclusive")) {
            simpleType.maximum = value.toDouble();
         } else if (hasTag(*facet, "enumeration")) {
            simpleType.valueType = ValueType::Enumeration;
            simpleType.allowedValues.append(value);
         }
      }
      return std::make_shared<SimpleType const>(simpleType);
   }
   throw std::runtime_error("Simple type in schema is not a restriction");
}
