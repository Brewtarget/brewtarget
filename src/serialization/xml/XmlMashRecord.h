/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/xml/XmlMashRecord.h is part of Brewtarget, and is copyright the following authors 2021-2026:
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
#ifndef SERIALIZATION_XML_XMLMASHRECORD_H
#define SERIALIZATION_XML_XMLMASHRECORD_H
#pragma once

#include <optional>

#include "serialization/xml/XmlNamedEntityRecord.h"
#include "model/Mash.h"

/**
 * \brief Read and write a \c Mash record (including any records it contains) from or to an XML file
 */
class XmlMashRecord : public XmlNamedEntityRecord<Mash> {
public:
   // We only want to override a few member functions, so the parent class's constructors are fine for us
   using XmlNamedEntityRecord<Mash>::XmlNamedEntityRecord;

   /**
    * \brief We extend \c XmlRecord::load to read the TUN_WEIGHT and TUN_SPECIFIC_HEAT fields of the MASH record.  We
    *        don't hold these on \c Mash (because the tun is part of the equipment), so we can't map them to \c Mash
    *        properties.  Instead we hold on to them here so that, if the MASH is part of a RECIPE,
    *        \c XmlRecipeRecord can, where possible, use them to fill in gaps in the recipe's \c Equipment.
    */
   bool load(XmlDocument & document,
             xmlNode     & rootNodeOfRecord,
             QTextStream & userMessage) override;

   /**
    * \brief The TUN_WEIGHT and TUN_SPECIFIC_HEAT figures we read in, if any.  We treat zero as not set, since a zero
    *        weight or specific heat means the tun gets ignored.
    */
   //! @{
   std::optional<double> tunWeight_kg         () const;
   std::optional<double> tunSpecificHeat_calGC() const;
   bool hasTunFigures() const;
   //! @}

   /**
    * \brief We override \c SerializationRecord::normaliseAndStoreInDb only to log when we are ignoring the
    *        TUN_WEIGHT and TUN_SPECIFIC_HEAT fields of a free-standing (ie not part of a recipe) MASH record.  (Note
    *        that the connection between a \c MashStep and its \c Mash is handled in
    *        \c Serialization::NamedEntityRecordBase::doSetContainingEntity.)
    */
   [[nodiscard]] XmlRecord::ProcessingResult normaliseAndStoreInDb(QString const & targetFolderPath,
                                                                   std::shared_ptr<NamedEntity> const containingEntity,
                                                                   QTextStream & userMessage,
                                                                   ImportRecordCount & stats) override;

protected:
   /**
    * \brief We need to override \c XmlRecord::propertiesToXml for similar reasons that \c XmlRecipeRecord does.
    */
   virtual void subRecordToXml(QString const & baseFolderPath,
                               XmlRecordDefinition::FieldDefinition const & fieldDefinition,
                               XmlRecord const & subRecord,
                               NamedEntity const & namedEntityToExport,
                               QTextStream & out,
                               int indentLevel,
                               char const * const indentString) const;

private:
   std::optional<double> m_tunWeight_kg          = std::nullopt;
   std::optional<double> m_tunSpecificHeat_calGC = std::nullopt;
};

#endif