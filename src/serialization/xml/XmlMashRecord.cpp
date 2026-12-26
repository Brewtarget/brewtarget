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

bool XmlMashRecord::load(XmlDocument & document,
                         xmlNode     & rootNodeOfRecord,
                         QTextStream & userMessage) {
   if (!this->XmlNamedEntityRecord<Mash>::load(document, rootNodeOfRecord, userMessage)) {
      return false;
   }
   this->m_tunWeight_kg          = this->readPositiveDouble(document, rootNodeOfRecord, "TUN_WEIGHT"       );
   this->m_tunSpecificHeat_calGC = this->readPositiveDouble(document, rootNodeOfRecord, "TUN_SPECIFIC_HEAT");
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
   auto const spargeTemp_c = this->m_namedParameterBundle.val<std::optional<double>>(
      PropertyNames::Mash::firstSpargeTemp_c, std::nullopt
   );
   auto const spargePh = this->m_namedParameterBundle.val<std::optional<double>>(
      PropertyNames::Mash::firstSpargePh, std::nullopt
   );
   if (spargeTemp_c || spargePh) {
      qInfo() <<
         Q_FUNC_INFO << "Ignoring SPARGE_TEMP (" << spargeTemp_c << ") and PH (" << spargePh << ") on MASH" <<
         this->m_namedParameterBundle.val<QString>(PropertyNames::NamedEntity::name, QString{}) << "as we hold these "
         "only on sparge steps";
   }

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
