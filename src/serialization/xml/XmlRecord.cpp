/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/xml/XmlRecord.cpp is part of Brewtarget, and is copyright the following authors 2020-2026:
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#include "serialization/xml/XmlRecord.h"

#include <algorithm> // For std::any_of
#include <cmath>

#include <QDate>
#include <QDebug>
#include <QXmlStreamWriter>

#include "model/Folder.h"
#include "serialization/xml/XmlCoding.h"
#include "utils/OptionalHelpers.h"
#include "utils/ObjectAddressStringMapping.h"

//
// Variables and constant definitions that we need only in this file
//
namespace {
   /**
    * \brief Helper function for writing multiple indents
    */
   void writeIndents(QTextStream & out,
                     int indentLevel,
                     char const * const indentString) {
      for (int ii = 0; ii < indentLevel; ++ii) {
         out << indentString;
      };
      return;
   }

   /**
    * \brief Helper function for writing text content.  As well as escaping "&" to "&amp;" and so on, we write every
    *        non-ASCII character as an XML numeric character reference, eg "Ž" as "&#381;".
    *
    *        This means the file we write is pure ASCII, so it can be read correctly regardless of whether the program
    *        reading it uses, ignores or doesn't support the encoding in the XML declaration.  It is also what other
    *        programs do: BeerSmith 2 (with ISO-8859-1 in the XML declaration) and Brewfather (with UTF-8) both write
    *        numeric character references.  In particular:
    *           - BeerSmith has been known to crash on BeerXML files with non-ASCII characters encoded in UTF-8 -- eg
    *             see http://www.beersmith.com/forum/index.php?topic=13044.0.
    *           - CraftBeerPi 4 assumes BeerXML files are UTF-8, even if the XML declaration says ISO-8859-1 -- see
    *             FileUpload in
    *             https://github.com/PiBrewing/craftbeerpi4/blob/master/cbpi/controller/upload_controller.py.
    */
   QString toXmlText(QString const & text) {
      QString escaped;
      QXmlStreamWriter qXmlStreamWriter(&escaped);
      qXmlStreamWriter.writeCharacters(text);

      QString result;
      result.reserve(escaped.size());
      // Need to go via UCS-4 because a character outside the Basic Multilingual Plane is two QChars but one reference
      for (auto const codePoint : escaped.toUcs4()) {
         if (codePoint < 0x80) {
            result += QChar{static_cast<char16_t>(codePoint)};
         } else {
            result += QString{"&#%1;"}.arg(codePoint);
         }
      }
      return result;
   }
}

XmlRecord::XmlRecord(XmlCoding           const & xmlCoding,
                     XmlRecordDefinition const & recordDefinition) :
   SerializationRecord{xmlCoding, recordDefinition} {
   return;
}

XmlRecord::~XmlRecord() = default;

SerializationRecordDefinition const & XmlRecord::recordDefinition() const {
   return this->m_recordDefinition;
}

bool XmlRecord::load(XmlDocument & document,
                     xmlNode     & rootNodeOfRecord,
                     QTextStream & userMessage) {
   //
   // Loop through all the fields that we know/care about.  Anything else is intentionally ignored.  (We won't know
   // what to do with it, and, if it weren't allowed to be there, it would have generated an error at XSD parsing.)
   //
   // Note that it's a coding error if there are no fields in the record definition.  (This usually means a template
   // specialisation was omitted in serialization/xml/BeerXml.cpp.)
   //
   qDebug() <<
      Q_FUNC_INFO << "Examining" << this->m_recordDefinition.fieldDefinitions.size() << "field definitions for" <<
      this->m_recordDefinition.m_recordName;
   Q_ASSERT(this->m_recordDefinition.fieldDefinitions.size() > 0);
   for (auto & fieldDefinition : this->m_recordDefinition.fieldDefinitions) {
      //
      // NB: If we don't find a node, there's nothing for us to do.  The XSD parsing should already have flagged up an
      // error if there are missing _required_ fields or if string fields that are present are not allowed to be blank.
      // (See comments in BeerXml.xsd for why it is, in practice, plausible and acceptable for some "required" text
      // fields to be empty/blank.)
      //
      // Equally, although we only look for nodes we know about, some of these we won't use.  If there is no property
      // name/path in our field definition then it's a field we neither read nor write.  We'll parse it, but we won't
      // try to pass it to the object we're creating.  But there are some fields that are "write only", such as IBU on
      // Recipe.  These have a property name in the field definition, so they will be written out in XmlRecord::toXml,
      // but the relevant object constructor ignores them when they appear in a NamedParameterBundle.  (In the case of
      // IBU on Recipe, this is because it is a calculated value.  It is helpful to some users to export it in the XML,
      // but there is no point trying to read it in from XML as the value would get overwritten by our own calculated
      // one.)
      //
      // We're not expecting multiple instances of simple fields (strings, numbers, etc) and XSD parsing should mostly
      // have flagged up errors if there were any present.  But it is often valid to have multiple child records (eg
      // Hops inside a Recipe).
      //

      //
      // If the current field is using the "Base Record" trick (described in serialization/json/JsonRecordDefinition.h)
      // we will have an empty xPath.  Some XML libraries (eg Xalan) will crash if we ask them to follow an empty xPath,
      // so we manually do the no-op navigation (ie pretend that the current XML record is actually a child of itself
      // for the purposes of reading in a new object in our model).
      //
      // NOTE: In general, the result of an XPath expression can be one of four types:
      //    - node-set
      //    - string
      //    - number
      //    - boolean
      // HOWEVER, the structure of BeerXML, and the way in which we parse it, means we only need to deal with XPaths
      // that will yield node-sets.  So we can ignore the other cases and thereby simplify our code.
      //
      // Similarly, although the XML library will, one way or another, give us the node-set result in some read-only
      // native structure (eg Xalan gives `xalanc::NodeRefList`, libxml2 gives `xmlNodeSet` inside `xmlXPathObject`), it
      // simplifies our lives to convert this to a list of nodes in std::vector.  (For one thing, this allows us to do
      // the "base record" trick.)
      //
      std::vector<xmlNode *> nodesForCurrentXPath;
      if (fieldDefinition.xPath.isEmpty()) {
         // We mark ourselves as our child - something we assert we should only be doing in the case of a Record field
         // type.  (Even then, it's only in certain cases.)
         Q_ASSERT(std::holds_alternative<XmlRecordDefinition const *>(fieldDefinition.valueDecoder));
         nodesForCurrentXPath.push_back(&rootNodeOfRecord);
      } else {
         XmlLibHelpers::XPathResult const xPathResult{
            document.xPathResult(rootNodeOfRecord, fieldDefinition.xPath)
         };
         for (std::size_t ii = 0; ii < xPathResult.numNodes(); ++ii) {
            nodesForCurrentXPath.push_back(xPathResult.node(ii));
         }
      }
      auto numChildNodes = nodesForCurrentXPath.size();
      // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//      qDebug() << Q_FUNC_INFO << "Found" << numChildNodes << "node(s) for " << fieldDefinition.xPath;
      if (XmlRecordDefinition::FieldType::Record        == fieldDefinition.type ||
          XmlRecordDefinition::FieldType::ListOfRecords == fieldDefinition.type) {
         //
         // Depending on the context, it may or may not be valid to have multiple children of this type of record (eg
         // a Recipe might have multiple Hops, but it only has one Equipment).  We don't really have to worry about that
         // here though as any rules should have been enforced in the XSD.
         //
         XmlRecordDefinition const & childRecordDefinition{XmlRecord::getChildRecordDefinition(fieldDefinition)};
         if (!this->loadChildRecords(document,
                                     fieldDefinition,
                                     childRecordDefinition,
                                     nodesForCurrentXPath,
                                     userMessage)) {
            return false;
         }
      } else if (numChildNodes > 0) {
         //
         // The field we're looking at is not a record, so the XSD should mostly have enforced no duplicates.  If there
         // are any though, we'll ignore them.
         //
         if (numChildNodes > 1) {
            qWarning() <<
               Q_FUNC_INFO << numChildNodes << " nodes found with path " << fieldDefinition.xPath << ".  Taking value "
               "only of the first one.";
         }
         xmlNode * fieldContainerNode = nodesForCurrentXPath.at(0);

         // Normally the node for the tag will be type XMLELEMENT_NODE and will not have a value in and of itself.
         // To get the "contents", we need to look at the value of the child node, which, for strings and numbers etc,
         // should be type TEXT_NODE (and name "#text").
         QString fieldName{XmlLibHelpers::toQString(fieldContainerNode->name)};
         int const numChildrenOfContainerNode = XmlLibHelpers::childNodes(fieldContainerNode).size();
         // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//         qDebug() <<
//            Q_FUNC_INFO << "Node " << fieldDefinition.xPath << "(" << fieldName << ":" <<
//            XmlLibHelpers::elementTypeToString(fieldContainerNode->type) << ") has " <<
//            numChildrenOfContainerNode << " children";
         if (0 == numChildrenOfContainerNode) {
            // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//            qDebug() << Q_FUNC_INFO << "Empty!";
         } else {
            {
               //
               // The field is not a sub-record, so it must be something simple (a string, number, boolean or enum)
               //
               // Note that it's OK for there to be more than one child node.  Eg, as well as the normal text, there
               // might be a comment, or some CDATA.
               //
               QString value{XmlLibHelpers::textContent(*fieldContainerNode)};
               if (fieldDefinition.type != XmlRecordDefinition::FieldType::String) {
                  // For text, we want what's in the file exactly as is, but spaces around other things are not
                  // meaningful.
                  value = value.trimmed();
               }
               if (fieldDefinition.type == XmlRecordDefinition::FieldType::Enum) {
                  //
                  // When BeerXML doesn't have an equivalent for one of our values, we write the nearest thing, plus a
                  // comment -- eg "Aroma<!--Flavor-->".  (See EnumStringMapping definitions in BeerXml.cpp.)  So, if
                  // there's a comment that we recognise, then we can use it to get back what we started with.
                  //
                  QString const valueWithComments =
                     XmlLibHelpers::textContentWithComments(*fieldContainerNode).trimmed();
                  if (std::get<EnumStringMapping const *>(fieldDefinition.valueDecoder)->stringToEnumAsInt(
                         valueWithComments
                      )) {
                     value = valueWithComments;
                  }
               }
               // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//               qDebug() << Q_FUNC_INFO << "Value " << value;

               bool parsedValueOk = false;
               QVariant parsedValue;

               // A field should have an enumMapping if and only if it's of type Enum
               // Anything else is a coding error at the caller
               Q_ASSERT((XmlRecordDefinition::FieldType::Enum == fieldDefinition.type) ==
                        std::holds_alternative<EnumStringMapping const *>(fieldDefinition.valueDecoder));

               // Same applies for a unit field
               Q_ASSERT((XmlRecordDefinition::FieldType::Unit == fieldDefinition.type) ==
                        std::holds_alternative<Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder));

               // See comment in SerializationRecord::isPropertyOptional
               bool const propertyIsOptional{this->isPropertyOptional(fieldDefinition)};

               // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//               qDebug() << Q_FUNC_INFO << "Value " << value << "; optional=" << (propertyIsOptional ? "true" : "false");

               switch (fieldDefinition.type) {

                  case XmlRecordDefinition::FieldType::Bool:
                     // Unlike other XML documents, boolean fields in BeerXML are caps, so we have to accommodate that
                     if (value.toLower() == "true") {
                        parsedValue = Optional::variantFromRaw(true, propertyIsOptional);
                        parsedValueOk = true;
                     } else if (value.toLower() == "false") {
                        parsedValue = Optional::variantFromRaw(false, propertyIsOptional);
                        parsedValueOk = true;
                     } else {
                        // This is almost certainly a coding error, as we should have already validated that the field
                        // via XSD parsing.
                        qWarning() <<
                           Q_FUNC_INFO << "Ignoring " << this->m_recordDefinition.m_namedEntityClassName << " node " <<
                           fieldDefinition.xPath << "=" << value << " as could not be parsed as BOOLEAN";
                     }
                     break;

                  case XmlRecordDefinition::FieldType::Int:
                     {
                        // QString's toInt method will report success/failure of parsing straight back into our flag
                        auto const rawValue = value.toInt(&parsedValueOk);
                        parsedValue = Optional::variantFromRaw(rawValue, propertyIsOptional);
                        if (!parsedValueOk) {
                           // This is almost certainly a coding error, as we should have already validated the field via
                           // XSD parsing.
                           qWarning() <<
                              Q_FUNC_INFO << "Ignoring " << this->m_recordDefinition.m_namedEntityClassName <<
                              " node " << fieldDefinition.xPath << "=" << value << " as could not be parsed as integer";
                        }
                     }
                     break;

                  case XmlRecordDefinition::FieldType::UInt:
                     {
                        // QString's toUInt method will report success/failure of parsing straight back into our flag
                        auto const rawValue = value.toUInt(&parsedValueOk);
                        parsedValue = Optional::variantFromRaw(rawValue, propertyIsOptional);
                        if (!parsedValueOk) {
                           // This is almost certainly a coding error, as we should have already validated the field via
                           // XSD parsing.
                           qWarning() <<
                              Q_FUNC_INFO << "Ignoring " << this->m_recordDefinition.m_namedEntityClassName <<
                              " node " << fieldDefinition.xPath << "=" << value <<
                              " as could not be parsed as unsigned integer";
                        }
                     }
                     break;

                  case XmlRecordDefinition::FieldType::Double:
                     {
                        // QString's toDouble method will report success/failure of parsing straight back into our flag
                        auto rawValue = value.toDouble(&parsedValueOk);
                        if (!parsedValueOk) {
                           //
                           // Although it is not explicitly stated in the BeerXML 1.0 standard, it is clear from the
                           // sample files downloadable from www.beerxml.com that some "ignorable" percentage and
                           // decimal values can be specified as "-".  I haven't found a straightforward way to filter
                           // or transform these during XSD validation.  Nor, as yet, do I know whether it's possible
                           // from a xalanc::XalanNode to get back to the Post-Schema-Validation Infoset (PSVI)
                           // information in Xerces that might allow us to examine the XSD rules applied to the current
                           // node.
                           //
                           // For the moment, we assume that, if a "-" didn't get filtered out by XSD then it's allowed
                           // and should be interpreted as NULL (or 0.0 if the property is not optional in our model).
                           //
                           qInfo() <<
                              Q_FUNC_INFO << "Treating " << this->m_recordDefinition.m_namedEntityClassName <<
                              " node " << fieldDefinition.xPath << "=" << value << " as" <<
                              (propertyIsOptional ? "NULL" : "0.0");
                           parsedValueOk = true;
                           if (propertyIsOptional) {
                              parsedValue = QVariant::fromValue<std::optional<double>>(std::nullopt);
                           } else {
                              parsedValue = QVariant::fromValue<double>(0.0);
                           }
                        } else {
                           parsedValue = Optional::variantFromRaw(rawValue, propertyIsOptional);
                        }
                     }
                     break;

                  case XmlRecordDefinition::FieldType::Date:
                     {
                        //
                        // Extra braces here as we have a variable (date) that is only used in this case of the switch,
                        // so we need to restrict its scope, otherwise the compiler will complain about the variable
                        // initialisation being "jumped over" in the other case labels.
                        //
                        // Dates are a bit annoying because, in some cases, fields are not restricted to using the One
                        // True Date Format™ (aka ISO 8601).  Eg, in the BeerXML 1.0 standard, for the DATE field of a
                        // Recipe, it merely says 'Date brewed in a easily recognizable format such as “3 Dec 04”', yet
                        // internally we want to store this as a date rather than just a text field.
                        //
                        // So, we make several attempts to parse a date, using various different "standard" encodings.
                        // There is a risk that certain formats are ambiguous - eg 01/04/2021 is 4 January 2021 in
                        // the USA, but 1 April 2021 in most of the rest of the world (except the enlightened countries
                        // that use the One True Date Format) - but there is little we can do about this.
                        //
                        // Start by trying ISO 8601, which is the most logical format :-)
                        //
                        QDate date = QDate::fromString(value, Qt::ISODate);
                        parsedValueOk = date.isValid();
                        if (!parsedValueOk) {
                           // If not ISO 8601, try RFC 2822 Internet Message Format, which is horrible because it
                           // assumes everyone speaks English, but (a) widely used and (b) unambiguous
                           date = QDate::fromString(value, Qt::RFC2822Date);
                           parsedValueOk = date.isValid();
                        }
                        if (!parsedValueOk) {
                           // Next we'll try Qt's "default" date format, which is good for display but not for file
                           // interchange, as it's locale-specific
                           date = QDate::fromString(value, Qt::TextDate);
                           parsedValueOk = date.isValid();
                        }
                        if (!parsedValueOk) {
                           // Now we're rolling our own formats.  See https://doc.qt.io/qt-5/qdate.html for details of
                           // the codes in the format strings.
                           //
                           // Try USA / Philippines numeric format next, though NB this could mis-parse some
                           // non-USA-format dates per example above.  (Historically we assumed USA format dates before
                           // non-USA-format ones, so we're retaining existing behaviour by trying things in this
                           // order.)
                           date = QDate::fromString(value, "M/d/yyyy");
                           parsedValueOk = date.isValid();
                        }
                        if (!parsedValueOk) {
                           // Now try the numeric version that is widely used outside the USA & the Philippines
                           date = QDate::fromString(value, "d/M/yyyy");
                           parsedValueOk = date.isValid();
                        }
                        if (!parsedValueOk) {
                           // Now try the numeric version that is widely used outside the USA & the Philippines
                           date = QDate::fromString(value, "d/M/yyyy");
                           parsedValueOk = date.isValid();
                        }
                        if (!parsedValueOk) {
                           // Now try the example "easily recognizable" format from the BeerXML 1.0 standard.
                           //
                           // Of course, this is a horrible format because it is not Y2K compliant.  So the actual date
                           // we store may be out by 100 years.  Hopefully the user will notice and correct this, and
                           // then if we export we can use a non-ambiguous format.
                           date = QDate::fromString(value, "d MMM yy");
                           parsedValueOk = date.isValid();
                        }
                        // .:TBD:. Maybe we could try some more formats here

                        if (!parsedValueOk) {
                           // This could be coding error, as we should have already validated the field via XSD parsing.
                           // However, per the comments in BeerXml.xsd, it can be duff data in the XML file, in which
                           // case we behave as though no date were specified.
                           qWarning() <<
                              Q_FUNC_INFO << "Ignoring " << this->m_recordDefinition.m_namedEntityClassName <<
                              " node " << fieldDefinition.xPath << "=" << value <<
                              " as could not be parsed as ISO 8601 date";
                           if (propertyIsOptional) {
                              // Better to have no date than the wrong one
                              continue; // NB: _NOT_break here.  We want to jump to the next run through the for loop.
                           }
                           //
                           // Stop things blowing up below.  Since we can't understand the date, substitute today's
                           // date.
                           //
                           date = QDate::currentDate();
                           parsedValueOk = true;
                        }
                        parsedValue = Optional::variantFromRaw(date, propertyIsOptional);
                     }
                     break;

                  case XmlRecordDefinition::FieldType::Enum:
                     parsedValueOk = this->parseEnum(fieldDefinition, value, propertyIsOptional, parsedValue);
                     break;

                  case XmlRecordDefinition::FieldType::Unit:
                     // It's definitely a coding error if there is no mapping for a field declared as Unit
                     Q_ASSERT(std::holds_alternative<Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder));
                     Q_ASSERT(std::get              <Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder));
                     {
                        auto const unitMapping =
                           std::get<Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder);
                        auto match = unitMapping->stringToObjectAddress(value);
                        if (!match) {
                           // This is probably a coding error as the XSD parsing should already have verified that the
                           // contents of the node are one of the expected values.
                           qWarning() <<
                              Q_FUNC_INFO << "Ignoring " << this->m_recordDefinition.m_namedEntityClassName <<
                              " node " << fieldDefinition.xPath << "=" << value << " as value not recognised";
                        } else {
                           // We don't currently support Qt Properties holding optional Unit
                           Q_ASSERT(!propertyIsOptional);
                           // parsedValue = Optional::variantFromRaw(match, propertyIsOptional);
                           parsedValue = QVariant::fromValue<Measurement::Unit const *>(match);
                           parsedValueOk = true;
                        }
                     }
                     break;

                  case XmlRecordDefinition::FieldType::FolderPath:
                     //
                     // As for JSON, we don't put the folder path in the NamedParameterBundle, because it is relative
                     // to the folder we are importing into, and that gets applied when we store the object in the
                     // database.  See comments on SerializationRecord::m_folderSubPath and
                     // NamedEntityRecordBase::doSetFolderPath.
                     //
                     this->m_folderSubPath = static_cast<QString>(value).trimmed();
                     continue; // NB: _NOT_break here.  We want to jump straight to the next run through the for loop.

                  case XmlRecordDefinition::FieldType::RequiredConstant:
                     //
                     // This is a field that is required to be in the XML, but whose value we don't need (and for which
                     // we always write a constant value on output).  At the moment it's only needed for the VERSION tag
                     // in BeerXML.
                     //
                     // Note that, because we abuse the propertyName field to hold the default value (ie what we write
                     // out), we can't carry on to normal processing below.  So jump straight to processing the next
                     // node in the loop (via continue).
                     //
                     // Normally keep this log statement commented out otherwise it generates too many lines in the log
                     // file.
//                     qDebug() <<
//                        Q_FUNC_INFO << "Skipping " << this->m_recordDefinition.m_namedEntityClassName << " node " <<
//                        fieldDefinition.xPath << "=" << value << "(" << fieldDefinition.propertyPath.asXPath() <<
//                        ") as not useful";
                     continue; // NB: _NOT_break here.  We want to jump straight to the next run through the for loop.

                  // By default we assume it's a string
                  case XmlRecordDefinition::FieldType::String:
                  default:
                     {
                        if (fieldDefinition.type != XmlRecordDefinition::FieldType::String) {
                           // This is almost certainly a coding error in this class as we should be able to parse all
                           // the types callers need us to.
                           qWarning() <<
                              Q_FUNC_INFO << "Treating " << this->m_recordDefinition.m_namedEntityClassName <<
                              " node " << fieldDefinition.xPath << "=" << value << " as string because did not "
                              "recognise requested parse type " << static_cast<int>(fieldDefinition.type);
                        }
                        auto const rawValue = static_cast<QString>(value);
                        parsedValue = Optional::variantFromRaw(rawValue, propertyIsOptional);
                        parsedValueOk = true;
                     }
                     break;
               }

               // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//               qDebug() <<
//                  Q_FUNC_INFO << "parsedValue:" << parsedValue << "; parsedValueOk:" << parsedValueOk <<
//                  "; fieldDefinition.propertyPath:" << fieldDefinition.propertyPath;

               if (!this->storeParsedValue(fieldDefinition,
                                           propertyIsOptional,
                                           parsedValueOk,
                                           parsedValue,
                                           value,
                                           userMessage)) {
                  return false;
               }
            }
         }
      }
   }

   //
   // For everything but the root record, we now construct a suitable object (Hop, Recipe, etc) from the
   // NamedParameterBundle.
   //
   // NB: The bundle can be empty if there is nothing we could use directly inside the record.  Eg, a mash might have no
   // name, or anything else set, other than its mash steps.  We still need the object in this case.
   //
   // Note that this will not construct sub-objects for non-trivial property paths in m_namedParameterBundle (eg
   // {PropertyNames::Recipe::boil, PropertyNames::Boil::boilTime_mins}).  This is handled in subclass implementation of
   // SerializationRecord::normaliseAndStoreInDb, eg XmlRecipeRecord::normaliseAndStoreInDb, (and is part of why we
   // retain m_namedParameterBundle).
   //
   if (!QString{*this->m_recordDefinition.m_namedEntityClassName}.isEmpty()) {
      // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//      qDebug().noquote() <<
//         Q_FUNC_INFO << "Constructing " << this->m_recordDefinition.m_namedEntityClassName << " from " <<
//         this->m_namedParameterBundle;

      this->constructNamedEntity();
   }

   return true;
}

[[nodiscard]] bool XmlRecord::loadChildRecords(XmlDocument & document,
                                               XmlRecordDefinition::FieldDefinition const & parentFieldDefinition,
                                               XmlRecordDefinition const & childRecordDefinition,
                                               std::vector<xmlNode *> & nodesForCurrentXPath,
                                               QTextStream & userMessage) {
   //
   // This is where we have one or more substantive records of a particular type inside the one we are
   // reading - eg some Hops inside a Recipe.  So we need to loop though these "child" records and read
   // each one in with an XmlRecord object of the relevant type.
   //
   // Note an advantage of using XPaths means we can just "see through" any grouping or containing nodes.
   // For instance, in BeerXML, inside a <RECIPE>...</RECIPE> record there will be a <HOPS>...</HOPS>
   // "record set" node containing the <HOP>...</HOP> record(s) for this recipe, but we can just say in our
   // this->fieldDefinitions that we want the "HOPS/HOP" nodes inside a "RECIPE" and thus skip straight to
   // having a list of all the <HOP>...</HOP> nodes without having to explicitly parse the <HOPS>...</HOPS>
   // node.
   //
   XmlRecord::ChildRecordSet & childRecordSet = this->addChildRecordSet(parentFieldDefinition);
   qDebug() <<
      Q_FUNC_INFO << "childRecordDefinition" << childRecordDefinition << ". m_childRecordSets for" <<
      this->m_recordDefinition << "has" << this->m_childRecordSets.size() << "entries";
   for (auto childRecordNode : nodesForCurrentXPath) {
      //
      // It's a coding error if we don't recognise the type of node that we've been configured (via
      // this->fieldDefinitions) to read in.  Again, an advantage of using XPaths is that we just
      // automatically ignore nodes we're not looking for.  Eg, imagine, in a BeerXML file, there's the
      // following:
      //    <RECIPE>
      //    ...
      //       <HOPS>
      //          <FOO>...</FOO>
      //          <BAR>...</BAR>
      //          <HOP>...</HOP>
      //       </HOPS>...
      //    ...
      //    </RECIPE>
      // Requesting the HOPS/HOP subpath of RECIPE will not return FOO or BAR
      //
      QString childRecordName{XmlLibHelpers::toQString(childRecordNode->name)};
      // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//      qDebug() << Q_FUNC_INFO << childRecordName;

      std::unique_ptr<XmlRecord> childRecord{childRecordDefinition.makeRecord(this->m_coding)};

      qDebug() <<
         Q_FUNC_INFO << "Loading child record" << childRecordName << "for" <<
         childRecordDefinition.m_namedEntityClassName;
      if (!childRecord->load(document,
                             *childRecordNode,
                             userMessage)) {
         return false;
      }
      childRecordSet.records.push_back(std::move(childRecord));
      qDebug() <<
         Q_FUNC_INFO << this->m_recordDefinition << ": childRecordSet" << *childRecordSet.parentFieldDefinition <<
         "now holds" << childRecordSet.records.size() << "record(s)";
   }

   return true;
}

void XmlRecord::toXml(QString const & baseFolderPath,
                      NamedEntity const & namedEntityToExport,
                      QTextStream & out,
                      bool const includeRecordNameTags,
                      int indentLevel,
                      char const * const indentString,
                      std::function<void(int const)> const & writeExtraFields) const {
   // Callers are not allowed to supply null indent string
   Q_ASSERT(nullptr != indentString);
   qDebug() <<
      Q_FUNC_INFO << "Exporting XML for" << namedEntityToExport.metaObject()->className() << "#" <<
      namedEntityToExport.key();
   if (includeRecordNameTags) {
      writeIndents(out, indentLevel, indentString);
      out << "<" << this->m_recordDefinition.m_recordName << ">\n";
   }

   // For the moment, we are constructing XML output without using Xerces (or similar), on the grounds that, in this
   // direction (ie to XML rather than from XML), it's a pretty simple algorithm and we don't need to validate anything
   // (because we assume that our own data is valid).

   // BeerXML doesn't care about field order, so we don't either (though it would be relatively small additional work
   // to control field order precisely).
   for (auto & fieldDefinition : this->m_recordDefinition.fieldDefinitions) {
      if (XmlRecordDefinition::FieldType::Record        != fieldDefinition.type &&
          XmlRecordDefinition::FieldType::ListOfRecords != fieldDefinition.type) {
         if (auto const valueToWrite = this->getValueToWrite(fieldDefinition, namedEntityToExport)) {
            if (!valueToWrite->isEmpty()) {
               writeIndents(out, indentLevel + 1, indentString);
               out << "<" << fieldDefinition.xPath << ">" << *valueToWrite << "</" << fieldDefinition.xPath << ">\n";
            }
            continue;
         }
      }

      // If there isn't a property name that means this is not a field we support so there's nothing to write out.
      if (fieldDefinition.propertyPath.isNull()) {
         // At the moment at least, we support all XmlRecord::Record and XmlRecord::ListOfRecords fields, so it's
         // a coding error if one of them does not have a property name.
         Q_ASSERT(XmlRecordDefinition::FieldType::Record  != fieldDefinition.type);
         Q_ASSERT(XmlRecordDefinition::FieldType::ListOfRecords != fieldDefinition.type);
         continue;
      }

      // Nested record fields (XmlRecord::Record and XmlRecord::ListOfRecords) are handled generically, as in
      // JsonRecord::toJson.
      if (XmlRecordDefinition::FieldType::Record  == fieldDefinition.type ||
          XmlRecordDefinition::FieldType::ListOfRecords == fieldDefinition.type) {
         XmlRecordDefinition const & childRecordDefinition{XmlRecord::getChildRecordDefinition(fieldDefinition)};

         //
         // For a list, we need the child objects now, so we can check whether there are any.  An empty list is left
         // out unless a null sentinel says the schema requires the wrapper (eg HOPS, FERMENTABLES, YEASTS,
         // MASH_STEPS).
         //
         QList<std::shared_ptr<NamedEntity>> childNamedEntities;
         if (XmlRecordDefinition::FieldType::ListOfRecords == fieldDefinition.type) {
            childNamedEntities = XmlRecord::getChildNamedEntities(
               childRecordDefinition,
               fieldDefinition.propertyPath.getValue(namedEntityToExport)
            );
            if (childNamedEntities.isEmpty() && !fieldDefinition.nullSentinel) {
               qDebug() << Q_FUNC_INFO << "Not writing empty list" << fieldDefinition.xPath;
               continue;
            }
         }
         //
         // Some of the work is generic, so we do it here.  In particular, we can work out what tags are needed to
         // contain the record (from the XPath, if any, prior to the last slash), but also what type of XmlRecord(s) we
         // will need by looking at the end of the XPath for this field.
         //
         // (In BeerXML, these contained XPaths are only 1-2 elements, so numContainingTags is always 0 or 1.  If and
         // when we support a different XML coding, we might need to look at this code more closely.)
         //
         // In certain circumstances, the XPath will be "" for essentially the same reasons as described in the "base
         // records" comment in serialization/json/JsonRecordDefinition.h on JsonRecordDefinition::FieldType::Record.
         // In this case, numContainingTags will be -1.
         //
         QStringList xPathElements{
            // Note that we have to explicitly handle the empty XPath case as calling split() on an empty string gives
            // us a one-element QStringList whose first element is an empty string.
            fieldDefinition.xPath.isEmpty() ? QStringList{} : fieldDefinition.xPath.split("/")
         };
         int numContainingTags = xPathElements.size() - 1;
         for (int ii = 0; ii < numContainingTags; ++ii) {
            writeIndents(out, indentLevel + 1 + ii, indentString);
            out << "<" << xPathElements.at(ii) << ">\n";
         }
         qDebug() <<
            Q_FUNC_INFO << "Creating XmlRecord for" << fieldDefinition.propertyPath << ".  XPath:" << xPathElements <<
            ";" << (xPathElements.isEmpty() ? QString{"[None]"} : xPathElements.last());
         std::unique_ptr<XmlRecord> subRecord{childRecordDefinition.makeRecord(this->m_coding)};

         if (XmlRecordDefinition::FieldType::Record == fieldDefinition.type) {
            std::shared_ptr<NamedEntity> const childNamedEntity{
               this->getChildNamedEntity(fieldDefinition, childRecordDefinition, namedEntityToExport)
            };
            if (childNamedEntity) {
               // For a "base record", having numContainingTags == -1 means the fourth parameter here is still correct!
               //
               // Some of our own fields might need to be written inside the child record -- see comment on
               // XmlRecordDefinition::FieldDefinition::xPath
               //
               QString const childXPathPrefix = fieldDefinition.xPath + "/";
               auto const writeOurFieldsInChild = [&](int const childFieldIndentLevel) {
                  for (auto const & ourField : this->m_recordDefinition.fieldDefinitions) {
                     if (!ourField.xPath.startsWith(childXPathPrefix) || ourField.propertyPath.isNull()) {
                        continue;
                     }
                     this->writeSimpleField(ourField,
                                            ourField.xPath.mid(childXPathPrefix.size()),
                                            baseFolderPath,
                                            namedEntityToExport,
                                            out,
                                            childFieldIndentLevel,
                                            indentString);
                  }
                  return;
               };
               subRecord->toXml(baseFolderPath,
                                *childNamedEntity,
                                out,
                                numContainingTags >= 0,
                                indentLevel + numContainingTags + 1,
                                indentString,
                                writeOurFieldsInChild);
            } else {
               this->writeNone(*subRecord, namedEntityToExport, out, indentLevel + numContainingTags + 1, indentString);
            }
         } else if (childNamedEntities.isEmpty()) {
            // We only get here if there is a null sentinel, so we've written the containing tag(s) and now just note
            // there's nothing inside.
            this->writeNone(*subRecord, namedEntityToExport, out, indentLevel + numContainingTags + 1, indentString);
         } else {
            for (auto const & child : childNamedEntities) {
               subRecord->toXml(baseFolderPath, *child, out, true, indentLevel + numContainingTags + 1, indentString);
            }
         }

         // Obviously closing tags need to be written out in reverse order
         for (int ii = numContainingTags - 1; ii >= 0 ; --ii) {
            writeIndents(out, indentLevel + 1 + ii, indentString);
            out << "</" << xPathElements.at(ii) << ">\n";
         }
         continue;
      }

      //
      // If the field goes inside one of our child records, we'll have written it when we wrote that record (see above
      // and comment on XmlRecordDefinition::FieldDefinition::xPath).  If the child record isn't there, then there's
      // nowhere to write the field.  (It's a coding error if there is no such child record in our definition.)
      //
      if (fieldDefinition.xPath.contains("/")) {
         QString const childXPath = fieldDefinition.xPath.section('/', 0, -2);
         bool const isInChildRecord = std::any_of(
            this->m_recordDefinition.fieldDefinitions.begin(),
            this->m_recordDefinition.fieldDefinitions.end(),
            [&childXPath](auto const & other) {
               return XmlRecordDefinition::FieldType::Record == other.type && other.xPath == childXPath;
            }
         );
         if (!isInChildRecord) {
            qCritical() << Q_FUNC_INFO <<
               "Invalid use of non-trivial XPath (" << fieldDefinition.xPath << ") for output of property" <<
               fieldDefinition.propertyPath.asXPath() << "of" << namedEntityToExport.metaObject()->className();
            Q_ASSERT(false); // Stop here on a debug build
         }
         continue;
      }

      this->writeSimpleField(fieldDefinition,
                             fieldDefinition.xPath,
                             baseFolderPath,
                             namedEntityToExport,
                             out,
                             indentLevel + 1,
                             indentString);
   }

   if (writeExtraFields) {
      writeExtraFields(indentLevel + 1);
   }

   if (includeRecordNameTags) {
      writeIndents(out, indentLevel, indentString);
      out << "</" << this->m_recordDefinition.m_recordName << ">\n";
   }
   return;
}

void XmlRecord::writeSimpleField(XmlRecordDefinition::FieldDefinition const & fieldDefinition,
                                 QString const & tagName,
                                 QString const & baseFolderPath,
                                 NamedEntity const & namedEntityToExport,
                                 QTextStream & out,
                                 int const indentLevel,
                                 char const * const indentString) const {
   QString valueAsText;
   if (fieldDefinition.type == XmlRecordDefinition::FieldType::RequiredConstant) {
      //
      // This is a field that is required to be in the XML, but whose value we don't need, and for which we always
      // write a constant value on output.  At the moment it's only needed for the VERSION tag in BeerXML.
      //
      // Because it's such an edge case, we abuse the propertyName field to hold the default value (ie what we
      // write out).  This saves having an extra almost-never-used field on XmlRecordDefinition::FieldDefinition.
      //
      valueAsText = fieldDefinition.propertyPath.asXPath();
   } else {
      // Uncomment this if the assert below is firing
//      qDebug() <<
//         Q_FUNC_INFO << "To write" << fieldDefinition.xPath << ", reading property" <<
//         fieldDefinition.propertyPath << "from" << namedEntityToExport;
      QVariant value = fieldDefinition.propertyPath.getValue(namedEntityToExport);
      //
      // In older versions of the code, when we were accessing properties directly, it would be a valid to assert at
      // this stage, that we always get something back (even if it is nullptr or std::nullopt) when we ask for a
      // property.
      //
      // However, with property paths, we can no longer always say this.  Eg, if the property path is
      // Recipe::fermentation > Fermentation::secondary > Step::stepTime_days, then we expect to get nothing back if
      // Fermentation::secondary is nullptr (ie the fermentation is a single stage one).
      //
      // What we can say, is that, for a trivial (ie single element) property path (which is the vast majority of
      // them), it is still true that it would be a coding error not to receive some sort of valid value back.
      //
      if (fieldDefinition.propertyPath.properties().length() > 1 && !value.isValid()) {
         // Non-trivial property path returned invalid value, so assume this means nothing to write out, unless it's a
         // field that is required.
         if (fieldDefinition.nullSentinel) {
            writeIndents(out, indentLevel, indentString);
            out <<
               "<" << tagName << ">" << XmlRecord::numberToText(fieldDefinition.nullSentinel->m_value.toDouble()) <<
               "</" << tagName << ">\n";
         }
         return;
      }

      // At this point, we know the return value is valid if the property path was non-trivial.  We now assert that
      // it must also be valid for the other cases (ie trivial property path).
      Q_ASSERT(value.isValid());

      //
      // If the Qt property is an optional value, we need to unwrap it from std::optional and then, if it's null,
      // skip writing it out.  Strong typing of std::optional makes this a bit more work here (but it helps us in
      // other ways elsewhere).  See also comment in SerializationRecord::isPropertyOptional.
      //
      bool const propertyIsOptional{this->isPropertyOptional(fieldDefinition)};

      //
      // There are some fields (eg FERMENTABLE/YIELD) that are required in BeerXML but optional in our internal
      // data model.  In such a case, if our internal field is not set, we have to have a default value to write
      // out for the output BeerXML to be valid.  The simplest way to do this is to substitute it here, so the code
      // below writes it out in the normal way.  (See comment in serialization/NullSentinel.h.)
      //
      if (fieldDefinition.nullSentinel && propertyIsOptional &&
          fieldDefinition.nullSentinel->replaceNullWithSentinel(value)) {
         qInfo() << Q_FUNC_INFO << "Writing" << value << "for unset" << fieldDefinition.xPath;
      }

      switch (fieldDefinition.type) {

         case XmlRecordDefinition::FieldType::Bool:
            if (Optional::removeOptionalWrapperIfPresent<bool>(value, propertyIsOptional)) {
               // Unlike other XML documents, boolean fields in BeerXML are caps, so we have to accommodate that
               valueAsText = value.toBool() ? "TRUE" : "FALSE";
            }
            break;

         case XmlRecordDefinition::FieldType::Int:
            if (Optional::removeOptionalWrapperIfPresent<int>(value, propertyIsOptional)) {
               // QVariant knows how to convert a number to a string
               valueAsText = value.toString();
            }
            break;

         case XmlRecordDefinition::FieldType::UInt:
            if (Optional::removeOptionalWrapperIfPresent<unsigned int>(value, propertyIsOptional)) {
               // QVariant knows how to convert a number to a string
               valueAsText = value.toString();
            }
            break;

         case XmlRecordDefinition::FieldType::Double:
            if (Optional::removeOptionalWrapperIfPresent<double>(value, propertyIsOptional)) {
               if (!std::isfinite(value.toDouble())) {
                  // It would be a bug elsewhere if we get here, but it's better to write a file without this field than
                  // one that can't be read.
                  qWarning() << Q_FUNC_INFO << "Not writing" << tagName << "as value is" << value.toDouble();
                  return;
               }
               // QVariant knows how to convert a number to a string.  However, for a double, we want to have a bit more
               // control over the conversion.
               valueAsText = XmlRecord::numberToText(value.toDouble());
            }
            break;

         case XmlRecordDefinition::FieldType::Date:
            if (Optional::removeOptionalWrapperIfPresent<QDate>(value, propertyIsOptional)) {
               // There is only one true date format :-)
               valueAsText = value.toDate().toString(Qt::ISODate);
            }
            break;

         case XmlRecordDefinition::FieldType::Enum:
            if (auto const enumAsString = this->enumToString(fieldDefinition, value, propertyIsOptional);
                enumAsString) {
               valueAsText = *enumAsString;
            }
            break;

         case XmlRecordDefinition::FieldType::FolderPath:
            //
            // As in JsonRecord::insertValue, we write the folder path relative to baseFolderPath.  If the user right-
            // clicked on, say, folder /foo/bar and clicked "Export", then an element with folder path "/foo/bar"
            // should be written with no folder path and an element with folder path "/foo/bar/hum/bug" should be
            // written with path "hum/bug".  Since this is an extension tag, we don't write it at all if there is
            // no (sub)folder to write.
            //
            if (Optional::removeOptionalWrapperIfPresent<QString>(value, propertyIsOptional)) {
               QString const subFolderPath = FolderCommon::subPath(baseFolderPath, value.toString().trimmed());
               if (subFolderPath.isEmpty() || subFolderPath == "/") {
                  return;
               }
               valueAsText = toXmlText(subFolderPath);
            } else {
               return;
            }
            break;

         case XmlRecordDefinition::FieldType::Unit:
            // It's definitely a coding error if there is no mapping for a field declared as Unit!
            Q_ASSERT(std::holds_alternative<Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder));
            Q_ASSERT(std::get              <Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder));
            // We don't currently support Qt Properties holding optional Unit
            Q_ASSERT(!propertyIsOptional);
            {
               auto const unitMapping =
                  std::get<Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder);
               auto const match = unitMapping->objectAddressToString(value.value<Measurement::Unit const *>());
               // It's a coding error if we couldn't find a string representation for the unit
               Q_ASSERT(!match.isEmpty());
               valueAsText = match;
            }
            break;

         // By default we assume it's a string.  A blank string (after trimming) is left out unless a null sentinel
         // says the schema requires the tag, in which case the sentinel is written.  The return value of
         // removeOptionalWrapperIfPresent is ignored: an unset optional becomes a null QVariant, and toString()
         // on that is "", so one blank check covers unset and blank.
         case XmlRecordDefinition::FieldType::String:
         default:
            // As noted elsewhere, strings are never optional (because empty string suffices for "unset").  So, no call
            // to removeOptionalWrapperIfPresent.
            Q_ASSERT(!propertyIsOptional);
            if (QString const asText = value.toString(); asText.trimmed().isEmpty()) {
               if (!fieldDefinition.nullSentinel) {
                  return;
               }
               QString const sentinelText = fieldDefinition.nullSentinel->m_value.toString();
               valueAsText = toXmlText(sentinelText);
            } else {
               // We only need this for string content.  (Other data types should not have anything in their string
               // representation that needs escaping in XML.)
               valueAsText = toXmlText(asText);
            }
            break;
      }

      //
      // If the property is unset, we don't write the field -- unless it's one that's required in BeerXML, in which
      // case we will have written its null sentinel above.  (Before we checked for this here, the default value for
      // eg FERMENTABLE/YIELD was never actually written, so the output was not valid BeerXML.)
      //
      if (propertyIsOptional && value.isNull() && !fieldDefinition.nullSentinel) {
         qDebug() <<
            Q_FUNC_INFO << "Not writing XPath" << fieldDefinition.xPath << "as property" <<
            fieldDefinition.propertyPath.asXPath() << "is unset, ie set to std::nullopt";
         return;
      }
   }

   writeIndents(out, indentLevel, indentString);
   out << "<" << tagName << ">" << valueAsText << "</" << tagName << ">\n";
   return;
}

std::optional<QString> XmlRecord::getValueToWrite(
   [[maybe_unused]] XmlRecordDefinition::FieldDefinition const & fieldDefinition,
   [[maybe_unused]] NamedEntity const & namedEntityToExport
) const {
   return std::nullopt;
}

QString XmlRecord::numberToText(double const value) {
   return QString::number(value, 'f', QLocale::FloatingPointShortest);
}

std::optional<double> XmlRecord::readPositiveDouble(XmlDocument & document,
                                                    xmlNode     & rootNodeOfRecord,
                                                    char const * const fieldName) {
   XmlLibHelpers::XPathResult const xPathResult{document.xPathResult(rootNodeOfRecord, fieldName)};
   if (xPathResult.numNodes() == 0) {
      return std::nullopt;
   }
   // As in XmlRecord::load, the value is in the (text) child node of the field's node
   std::vector<xmlNode *> const fieldContents = XmlLibHelpers::childNodes(xPathResult.node(0));
   if (fieldContents.empty()) {
      return std::nullopt;
   }
   bool parsedOk = false;
   double const value = XmlLibHelpers::toQString(fieldContents.at(0)->content).trimmed().toDouble(&parsedOk);
   if (!parsedOk || value <= 0.0) {
      return std::nullopt;
   }
   return value;
}

void XmlRecord::writeNone(XmlRecord const & subRecord,
                          NamedEntity const & namedEntityToExport,
                          QTextStream & out,
                          int indentLevel,
                          char const * const indentString) const {
   //
   // The fact that we don't have anything to write for a particular subrecord may or may not be a problem in a given
   // XML coding.  Eg, we allow a recipe to exist without a style, equipment or mash, but, in BeerXML, only the latter
   // two of these three are optional.  For the moment we just log what's going on.
   //
   qInfo() <<
      Q_FUNC_INFO << "Skipping" << subRecord.m_recordDefinition.m_recordName << "tag while exporting" <<
      this->m_recordDefinition.m_recordName << "XML record for" << namedEntityToExport.metaObject()->className() <<
      "as no data to write";
   writeIndents(out, indentLevel, indentString);
   out <<
      "<!-- No " << subRecord.m_recordDefinition.m_recordName << " in this " <<
      this->m_recordDefinition.m_recordName << " -->\n";
   return;
}