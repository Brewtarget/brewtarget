/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/xml/XmlMashRecord.cpp is part of Brewtarget, and is copyright the following authors 2021-2026:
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#include "serialization/xml/XmlMashRecord.h"

#include <vector>

#include "serialization/xml/XmlDocument.h"
#include "serialization/xml/XmlLibHelpers.h"

namespace {
   /**
    * \brief Read an optional positive decimal field from the supplied record.  Zero, negative, missing, empty or
    *        unparseable all give \c std::nullopt.
    */
   std::optional<double> readPositiveDouble(XmlDocument & document,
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
}

bool XmlMashRecord::load(XmlDocument & document,
                         xmlNode     & rootNodeOfRecord,
                         QTextStream & userMessage) {
   if (!this->XmlNamedEntityRecord<Mash>::load(document, rootNodeOfRecord, userMessage)) {
      return false;
   }
   this->m_tunWeight_kg          = readPositiveDouble(document, rootNodeOfRecord, "TUN_WEIGHT"       );
   this->m_tunSpecificHeat_calGC = readPositiveDouble(document, rootNodeOfRecord, "TUN_SPECIFIC_HEAT");
   return true;
}

std::optional<double> XmlMashRecord::tunWeight_kg         () const { return this->m_tunWeight_kg         ; }
std::optional<double> XmlMashRecord::tunSpecificHeat_calGC() const { return this->m_tunSpecificHeat_calGC; }

bool XmlMashRecord::hasTunFigures() const {
   return this->m_tunWeight_kg || this->m_tunSpecificHeat_calGC;
}

XmlRecord::ProcessingResult XmlMashRecord::normaliseAndStoreInDb(QString const & targetFolderPath,
                                                                 std::shared_ptr<NamedEntity> const containingEntity,
                                                                 QTextStream & userMessage,
                                                                 ImportRecordCount & stats) {
   //
   // If the MASH is part of a RECIPE, then XmlRecipeRecord::normaliseAndStoreInDb deals with the tun figures (or logs
   // why it can't).
   //
   if (!containingEntity && this->hasTunFigures()) {
      // NB: We read in zero as "not set", so writing out zero here is OK
      qInfo() <<
         Q_FUNC_INFO << "Ignoring TUN_WEIGHT (" << this->m_tunWeight_kg.value_or(0.0) << ") and TUN_SPECIFIC_HEAT (" <<
         this->m_tunSpecificHeat_calGC.value_or(0.0) << ") on MASH" <<
         this->m_namedParameterBundle.val<QString>(PropertyNames::NamedEntity::name, QString{}) << "as it is not part "
         "of a RECIPE, so there is no equipment on which to set them";
   }
   return this->XmlNamedEntityRecord<Mash>::normaliseAndStoreInDb(targetFolderPath,
                                                                 containingEntity,
                                                                 userMessage,
                                                                 stats);
}

void XmlMashRecord::subRecordToXml(QString const & baseFolderPath,
                                   XmlRecordDefinition::FieldDefinition const & fieldDefinition,
                                   XmlRecord const & subRecord,
                                   NamedEntity const & namedEntityToExport,
                                   QTextStream & out,
                                   int indentLevel,
                                   char const * const indentString) const {
   //
   // This cast should be safe because Mash & should be what's passed to XmlRecipeRecord::toXml() (which invokes the
   // base class member function which ultimately calls this one with the same parameter).
   //
   Mash const & mash = static_cast<Mash const &>(namedEntityToExport);

   // We assert that MashStep is the only complex record inside a Mash
   Q_ASSERT(fieldDefinition.propertyPath.asXPath() == PropertyNames::StepOwnerBase::steps);

   auto children = mash.mashSteps();
   if (children.empty()) {
      this->writeNone(subRecord, mash, out, indentLevel, indentString);
   } else {
      for (auto child : children) {
         subRecord.toXml(baseFolderPath, *child, out, true, indentLevel, indentString);
      }
   }
   return;
}
