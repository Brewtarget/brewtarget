/*======================================================================================================================
 * serialization/xml/XmlEquipmentRecord.h is part of Brewtarget, and is copyright the following authors 2026:
 *   • Matt Young <mfsy@yahoo.com>
 *
 * Brewtarget is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.
 *
 * Brewtarget is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not, see
 * <http://www.gnu.org/licenses/>.
 =====================================================================================================================*/
#ifndef SERIALIZATION_XML_XMLEQUIPMENTRECORD_H
#define SERIALIZATION_XML_XMLEQUIPMENTRECORD_H
#pragma once

#include <memory>

#include <QDebug>

#include "model/Equipment.h"
#include "serialization/xml/XmlNamedEntityRecord.h"

/**
 * \brief Read and write an \c Equipment record from or to an XML file
 */
class XmlEquipmentRecord : public XmlNamedEntityRecord<Equipment> {
public:
   // We only want to override a couple of member functions, so the parent class's constructors are fine for us
   using XmlNamedEntityRecord<Equipment>::XmlNamedEntityRecord;

   /**
    * \brief We extend \c XmlRecord::load to look at fields that we don't hold on \c Equipment, so that we can log when
    *        we are ignoring them.
    *
    *        We hold TOP_UP_KETTLE and TOP_UP_WATER on \c Recipe.  (See comments in model/Recipe.h for why.)  If the
    *        EQUIPMENT is part of a RECIPE, they get read (and written) as part of that -- see field mappings in
    *        BeerXml.cpp.  Otherwise we have nowhere to put them.
    */
   bool load(XmlDocument & document,
             xmlNode     & rootNodeOfRecord,
             QTextStream & userMessage) override {
      if (!this->XmlNamedEntityRecord<Equipment>::load(document, rootNodeOfRecord, userMessage)) {
         return false;
      }
      this->m_topUpPreBoil_l         = this->readPositiveDouble(document, rootNodeOfRecord, "TOP_UP_KETTLE");
      this->m_topUpPreFermentation_l = this->readPositiveDouble(document, rootNodeOfRecord, "TOP_UP_WATER" );
      return true;
   }

   [[nodiscard]] XmlRecord::ProcessingResult normaliseAndStoreInDb(QString const & targetFolderPath,
                                                                   std::shared_ptr<NamedEntity> const containingEntity,
                                                                   QTextStream & userMessage,
                                                                   ImportRecordCount & stats) override {
      if (!containingEntity && (this->m_topUpPreBoil_l || this->m_topUpPreFermentation_l)) {
         // NB: We read in zero as "not set", so writing out zero here is OK
         qInfo() <<
            Q_FUNC_INFO << "Ignoring TOP_UP_KETTLE (" << this->m_topUpPreBoil_l.value_or(0.0) << ") and TOP_UP_WATER (" <<
            this->m_topUpPreFermentation_l.value_or(0.0) << ") on EQUIPMENT" <<
            this->m_namedParameterBundle.val<QString>(PropertyNames::NamedEntity::name, QString{}) << "as it is not part "
            "of a RECIPE, which is where we store them";
      }
      return this->XmlNamedEntityRecord<Equipment>::normaliseAndStoreInDb(targetFolderPath,
                                                                         containingEntity,
                                                                         userMessage,
                                                                         stats);
   }

private:
   std::optional<double> m_topUpPreBoil_l         = std::nullopt;
   std::optional<double> m_topUpPreFermentation_l = std::nullopt;
};

#endif
