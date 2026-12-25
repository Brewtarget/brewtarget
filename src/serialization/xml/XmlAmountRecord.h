/*======================================================================================================================
 * serialization/xml/XmlAmountRecord.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef SERIALIZATION_XML_XMLAMOUNTRECORD_H
#define SERIALIZATION_XML_XMLAMOUNTRECORD_H
#pragma once

#include <concepts>
#include <optional>

#include <QString>

#include "measurement/Amount.h"
#include "measurement/Unit.h"
#include "model/IngredientAmount.h"
#include "model/RecipeAdditionYeast.h"
#include "model/Yeast.h"
#include "serialization/xml/XmlNamedEntityRecord.h"

/**
 * \brief Extends \c XmlNamedEntityRecord for recipe additions, to deal with the units of the AMOUNT field.
 *
 *        In BeerXML, the amount of a hop or a fermentable is always in kilograms.  For yeast and miscellaneous
 *        ingredients, it is in kilograms if AMOUNT_IS_WEIGHT is TRUE and otherwise (including if AMOUNT_IS_WEIGHT is
 *        not present) in liters.
 *
 *        In contrast, we allow all of these to be measured by mass or by volume, and we also allow yeast and
 *        miscellaneous ingredients to be counted -- eg two packets of yeast.  We have an extension tag, UNIT, so that
 *        we get back what we started with if we read one of our own files.  But we also need to think about what other
 *        programs will make of the files we write (as they will ignore UNIT) and what to do when we read files written
 *        by other programs (which won't have UNIT).
 */
template<class NE>
class XmlAmountRecord : public XmlNamedEntityRecord<NE> {
public:
   XmlAmountRecord(XmlCoding           const & xmlCoding,
                   XmlRecordDefinition const & recordDefinition) :
      XmlNamedEntityRecord<NE>{xmlCoding, recordDefinition} {
      return;
   }

   virtual ~XmlAmountRecord() = default;

protected:
   /**
    * \brief If the file has AMOUNT_IS_WEIGHT but not UNIT, then set the latter from the former.  Also, if there's no amount
    *        at all, set it to 0, as it's a required field for us.
    */
   virtual void constructNamedEntity() override {
      auto & bundle = this->m_namedParameterBundle;
      bundle.insertIfNotPresent(PropertyNames::IngredientAmount::quantity, 0.0);
      if constexpr (std::same_as<NE, RecipeAdditionMisc> || std::same_as<NE, RecipeAdditionYeast>) {
         if (!bundle.contains(PropertyNames::IngredientAmount::unit)) {
            // NB: The default for AMOUNT_IS_WEIGHT is specified in the BeerXML standard
            bool const isWeight = bundle.template val<bool>(PropertyNames::IngredientAmount::isWeight, false);
            bundle.insert(
               PropertyNames::IngredientAmount::unit,
               QVariant::fromValue<Measurement::Unit const *>(
                  isWeight ? &Measurement::Units::kilograms : &Measurement::Units::liters
               )
            );
         }
      }
      this->XmlNamedEntityRecord<NE>::constructNamedEntity();
      return;
   }

   /**
    * \brief Make sure that, wherever possible, AMOUNT is in the units that other programs will expect
    */
   virtual std::optional<QString> getValueToWrite(XmlRecordDefinition::FieldDefinition const & fieldDefinition,
                                                  NamedEntity const & namedEntityToExport) const override {
      auto const & addition = static_cast<NE const &>(namedEntityToExport);
      Measurement::Amount const originalAmount = addition.amount();
      if (!originalAmount.unit) {
         return std::nullopt;
      }
      bool const isCount =
         originalAmount.unit->getPhysicalQuantity() == Measurement::PhysicalQuantity::Count;

      if (fieldDefinition.xPath == "DISPLAY_AMOUNT") {
         // This is only useful (either to us or other programs) when it's something that can't be put in the other
         // fields
         if (!isCount) {
            return std::nullopt;
         }
         // "pkg" is what BeerSmith and Brewfather write for yeast.  "items" is similar to BeerSmith.
         return XmlRecord::numberToText(originalAmount.quantity) +
                (std::same_as<NE, RecipeAdditionYeast> ? " pkg" : " items");
      }

      if constexpr (std::same_as<NE, RecipeAdditionYeast>) {
         // See comment on XmlYeastInRecipeRecord
         if (fieldDefinition.xPath == "ATTENUATION" && addition.yeast()) {
            return XmlRecord::numberToText(
               addition.attenuation_pct().value_or(addition.yeast()->attenuationTypical_pct())
            );
         }
      }

      if (fieldDefinition.xPath != "AMOUNT" &&
          fieldDefinition.xPath != "AMOUNT_IS_WEIGHT" &&
          fieldDefinition.xPath != "UNIT") {
         return std::nullopt;
      }

      Measurement::Amount amount = originalAmount.unit->toCanonical(originalAmount.quantity);
      if constexpr (std::same_as<NE, RecipeAdditionYeast>) {
         //
         // BeerXML has no concept of packets, so 2 packets of yeast would be interpreted as 2 liters or 2 kilograms.
         // If we know the size of the packet, we can do better than that.
         //
         auto const yeast = addition.yeast();
         if (isCount && yeast) {
            if (auto const packetSize = yeast->packetSize(); packetSize && packetSize->unit) {
               if (auto const converted = yeast->convertAmount(amount, packetSize->unit->getPhysicalQuantity())) {
                  amount = *converted;
               }
            }
         }
      }

      if (fieldDefinition.xPath == "AMOUNT") {
         return XmlRecord::numberToText(amount.quantity);
      }
      if (fieldDefinition.xPath == "AMOUNT_IS_WEIGHT") {
         return amount.unit->getPhysicalQuantity() == Measurement::PhysicalQuantity::Mass ? "TRUE" : "FALSE";
      }
      return Measurement::Units::unitStringMapping.objectAddressToString(amount.unit);
   }
};

/**
 * \brief The \c Yeast part of a YEAST record inside a RECIPE.
 *
 *        We have attenuation both on \c Yeast (as the typical figure for that yeast) and, optionally, on
 *        \c RecipeAdditionYeast (as a more specific figure for this recipe).  BeerXML only has one ATTENUATION field.  When
 *        reading, we use it for both.  But, when writing, we mustn't write it twice, so we leave it to
 *        \c XmlAmountRecord<RecipeAdditionYeast> to write the relevant value.
 */
class XmlYeastInRecipeRecord : public XmlNamedEntityRecord<Yeast> {
public:
   using XmlNamedEntityRecord<Yeast>::XmlNamedEntityRecord;
   virtual ~XmlYeastInRecipeRecord() = default;

protected:
   virtual std::optional<QString> getValueToWrite(
      XmlRecordDefinition::FieldDefinition const & fieldDefinition,
      [[maybe_unused]] NamedEntity const & namedEntityToExport
   ) const override {
      return fieldDefinition.xPath == "ATTENUATION" ? std::optional<QString>{""} : std::nullopt;
   }
};

#endif
