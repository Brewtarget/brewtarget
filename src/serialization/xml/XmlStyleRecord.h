/*======================================================================================================================
 * serialization/xml/XmlStyleRecord.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef SERIALIZATION_XML_XMLSTYLERECORD_H
#define SERIALIZATION_XML_XMLSTYLERECORD_H
#pragma once

#include <memory>

#include "model/Style.h"
#include "serialization/xml/XmlNamedEntityRecord.h"

/**
 * \brief Read and write a \c Style record from or to an XML file
 */
class XmlStyleRecord : public XmlNamedEntityRecord<Style> {
public:
   // We only want to override one member function, so the parent class's constructors are fine for us
   using XmlNamedEntityRecord<Style>::XmlNamedEntityRecord;

protected:
   /**
    * \brief When we read IBU_MIN, IBU_MAX, COLOR_MIN and COLOR_MAX, we treat 0 as "not set" (see comments in
    *        BeerXml.cpp).  But we can only look at one field at a time when we do that.  Here, we correct things for a
    *        range such as 0 to 100 IBU, where the 0 is a real minimum.  Otherwise, we would have a maximum without a
    *        minimum, which is not allowed in dotBeer or BeerJSON, and so would be lost on export.
    */
   void constructNamedEntity() override {
      this->XmlNamedEntityRecord<Style>::constructNamedEntity();
      auto style = std::static_pointer_cast<Style>(this->m_namedEntity);
      if (style->ibuMax      () && !style->ibuMin      ()) { style->setIbuMin      (0.0); }
      if (style->colorMax_srm() && !style->colorMin_srm()) { style->setColorMin_srm(0.0); }
      return;
   }
};

#endif
