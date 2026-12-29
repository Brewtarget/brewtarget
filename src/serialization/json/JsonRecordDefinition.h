/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/json/JsonRecordDefinition.h is part of Brewtarget, and is copyright the following authors 2020-2026:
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
#ifndef SERIALIZATION_JSON_JSONRECORDDEFINITION_H
#define SERIALIZATION_JSON_JSONRECORDDEFINITION_H
#pragma once

#include <optional>

#include <memory>
#include <utility> // For std::in_place_type_t
#include <variant>

#include <QHash>
#include <QVector>

#include "model/NamedEntity.h"
#include "serialization/NullSentinel.h"
#include "serialization/SerializationRecordDefinition.h"
#include "serialization/json/JsonMeasureableUnitsMapping.h"
#include "serialization/json/JsonSingleUnitSpecifier.h"
#include "serialization/json/JsonXPath.h"
#include "utils/EnumStringMapping.h"
#include "utils/PropertyPath.h"

// Forward declarations
namespace boost::json {
   class object;
   class value;
}
class JsonCoding;
class JsonRecord;
template<class NE>
class JsonNamedEntityRecord;

// See comment below about OneOfMeasurementsWithUnits for more on this.  It's useful to have a type name for a list of
// pointers to JsonMeasureableUnitsMapping objects, but we don't need to create a whole new class just for that.
using ListOfJsonMeasureableUnitsMappings = QVector<JsonMeasureableUnitsMapping const *>;

/**
 * \brief \c JsonRecordDefinition represents a type of data record in a JSON document.  Each instance of this class is a
 *        constant entity that tells us how to map between a particular JSON record type and our internal data
 *        structures.
 *
 *        The related \c JsonRecord class holds data about a specific individual record that we are reading from or
 *        writing to a JSON document.  It also does all the reading and writing, and is subclassed where we need special
 *        processing for different types of \c NamedEntity.
 *
 *        NB: In theory we should separate out BeerJSON specifics from more generic JSON capabilities, in case there is
 *        ever some other format of JSON that we want to use, or in case future versions of BeerJSON change radically.
 *        In practice, these things seem sufficiently unlikely that we can cross that bridge if and when we come to it.
 */
class JsonRecordDefinition : public SerializationRecordDefinition {
public:
   /**
    * \brief The types of fields that we know how to process.  Used in \b FieldDefinition records
    *
    *        JSON
    *        ----
    *        Per https://www.json.org/json-en.html, in JSON, a value is one of the following:
    *           object
    *           array
    *           string
    *           number
    *           "true"
    *           "false"
    *           "null"
    *
    *        JSON also offers "integer" as a specialisation of number (integer being a JSON type used in the definition
    *        of number).
    *
    *        Correspondingly (more or less), if you have a boost::json::value (see comment in json/JsonSchema.cpp for
    *        why we are using Boost.JSON) then its kind() member function will return one of the following values:
    *           boost::json::kind::object
    *           boost::json::kind::array
    *           boost::json::kind::string
    *           boost::json::kind::uint64
    *           boost::json::kind::int64
    *           boost::json::kind::double_
    *           boost::json::kind::bool_
    *           boost::json::kind::null
    *
    *       JSON Schemas Generally
    *       ----------------------
    *       JSON itself doesn't have an enum type, but a JSON schema (see https://json-schema.org/) can achieve the same
    *       effect by restricting the values a string can take to those in a fixed list.
    *
    *       Similarly, a JSON schema can enforce restrictions on string values via regular expressions (see
    *       https://json-schema.org/understanding-json-schema/reference/regular_expressions.html).  This is used in
    *       BeerJSON for its DateType -- see below.
    *
    *       BeerJSON and DotBeer Specifically
    *       ---------------------------------
    *       In contrast with BeerXML and our database store, where we specify a canonical unit of measure for each field
    *       (eg temperatures are always stored as degrees celcius), BeerJSON and DotBeer allow lots of different units
    *       of measure.   Thus a lot of the base types in BeerJSON and DotBeer consist of unit & value, where unit is an
    *       enum (ie string with restricted set of values) and value is a decimal or integer number.  This is a more
    *       universal approach in allowing multiple units to be used for temperature, time, color, etc, but it also
    *       means we have a lot more "base" types than for BeerXML or ObjectStore.  (It also means that it's harder for
    *       the schema to do bounds validation on such values.)
    *
    *       In some cases, BeerJSON and dotBeer only allow one unit of measurement, but the same structure of {unit,
    *       value} is maintained for readability and extensibility.
    *
    *       The main BeerJSON base types are:
    *          AcidityType:        unit ∈ {"pH"} (NB: one-element set)
    *                              value : decimal
    *          BitternessType:     unit ∈ {"IBUs"} (NB: one-element set)
    *                              value : decimal
    *          CarbonationType:    unit ∈ {"vols", "g/l"}
    *                              value : decimal
    *          ColorType:          unit ∈ {"EBC", "Lovi", "SRM"}
    *                              value : decimal
    *          ConcentrationType:  unit ∈ {"ppm", "ppb", "mg/l"}
    *                              value : decimal
    *          DiastaticPowerType: unit ∈ {"Lintner", "WK"}
    *                              value : decimal
    *          GravityType:        unit ∈ {"sg", "plato", "brix" }
    *                              value : decimal
    *          MassType:           unit ∈ {"mg", "g", "kg", "lb", "oz"}
    *                              value : decimal
    *          PercentType:        unit ∈ {"%"} (NB: one-element set)
    *                              value : decimal
    *          PressureType:       unit ∈ {"kPa", "psi", "bar" }
    *                              value : decimal
    *          SpecificHeatType:   unit ∈ {"Cal/(g C)", "J/(kg K)", "BTU/(lb F)" }
    *                              value : decimal
    *          SpecificVolumeType: unit ∈ {"qt/lb", "gal/lb", "gal/oz", "l/g", "l/kg", "floz/oz", "m^3/kg", "ft^3/lb"}
    *                              value : decimal
    *          TemperatureType:    unit ∈ {"C", "F"}
    *                              value : decimal
    *          TimeType:           unit ∈ {"sec", "min", "hr", "day", "week"}
    *                              value : integer
    *          UnitType:           unit ∈ {"1", "unit", "each", "dimensionless", "pkg"}
    *                              value : decimal
    *          ViscosityType:      unit ∈ {"cP", "mPa-s"}
    *                              value : decimal
    *          VolumeType:         unit ∈ {"ml", "l", "tsp", "tbsp", "floz", "cup", "pt", "qt", "gal", "bbl", "ifloz",
    *                                      "ipt", "iqt", "igal", "ibbl"}
    *                              value : decimal
    *
    *       Furthermore, for many of these types, an additional "range" type is defined - eg GravityRangeType,
    *       BitternessRangeType, etc are used in beer styles.  The range type is just an object with two required
    *       elements, minimum and maximum, of the underlying type (eg GravityType for the members of GravityRangeType,
    *       BitternessType for the members of BitternessRangeType, etc).  This means we can treat it as two separate
    *       entries that differ by XPath (blah/minimum and blah/maximum).
    *
    *       In dotBeer it's a similar story, but we drop the Smurf naming (Volume instead of VolumeType, RangeOfGravity
    *       instead of GravityRangeType etc.)
    *
    *       BeerJSON also has DateType (and it's Date in dotBeer) which is a regexp restriction on a string.  The regexp
    *       is a bit cumbersome, but it boils down to allowing either of the following formats where 'd' is a digit
    *       (ie 0-9):
    *          dddd-dd-dd
    *          dddd-dd-ddTdd:dd:dd
    *       We take this to mean ISO 8601 is used for date fields.  (Hurrah!)
    */
   enum class FieldType {
      //
      // These values correspond more-or-less with base JSON types
      //
      Bool,     // boost::json::kind::bool_
      Int,      // boost::json::kind::int64
      UInt,     // boost::json::kind::uint64
      Double,   // boost::json::kind::double_
      String,   // boost::json::kind::string
      Enum,     // A string that we need to map to/from our own enum
      //
      // A flag is a bool that is only required to be present when it's true (so not present means false).  It's used
      // for things where it's the exception rather than the rule for them to be set, and where "not set" and "don't
      // know" amount to the same thing.  The first field we've used it for is `assume_always_on_hand` which is,
      // essentially, a brewer's local annotation to an ingredient and, thus, not something it's meaningful to specify
      // in default content files etc.
      //
      Flag,
      //
      // A Record is usually a single directly-contained record - eg the Mash inside a Recipe.  However, when the xPath
      // field is empty (ie set to "") then we have a special case of a "Base Record".
      //
      // In some places, BeerJSON uses inheritance where we use "refers to".  For instance, the HopAdditionType record,
      // used for 'recipes[]/ingredients/hop_additions[]', inherits from HopBase (and adds 'timing' and 'amount'
      // fields).  This is at odds with our RecipeAdditionHop class, which refers to a Hop (by storing its ID).  So,
      // when we're reading/writing a HopAdditionType BeerJSON record, we want to be able to use different fields of the
      // same BeerJSON record to map to the Hop that's "inside" RecipeAdditionHop.
      //
      // This Base Record special case sounds more painful than it is(!)  Actually, because we always drive reading and
      // writing from our side of the model (ie we loop through the fields of each of our objects and either write them
      // to the output file or see if they are present in the input file), the two-records-in-one largely "just works".
      //
      Record,
      ListOfRecords,    // An array containing Zero, one or more contained records in an array structure
      //
      // === Other types start here ===
      //
      // Date
      //
      Date,
      //
      // Timestamp including timezone
      //
      DateTimeOffset,
      //
      // This is the BeerJSON "date" type (DateType in measurable_units.json in the BeerJSON schema), which is actually
      // "either a date or a date and time, but without timezone".
      //
      DateOrDateTimeLocal,
      //
      // MeasurementWithUnits covers most cases where we need to convert between a value plus unit (used a lot in
      // BeerJSON) and our internal canonical (usually SI) units via a Measurement::Unit constant.
      //
      // All the units should correspond to the same Measurement::PhysicalQuantity, otherwise OneOfMeasurementsWithUnits
      // should be used.
      //
      MeasurementWithUnits,
      //
      // WholeValueWithUnits is MeasurementWithUnits for a file format that requires the value to be an integer, such
      // as BeerJSON TimeType.  On write we pick the largest unit, in the canonical unit's UnitSystem, for which the
      // quantity is a whole number.  If none of those units is that close, we use the smallest and round.
      //
      WholeValueWithUnits,
      //
      // In a few circumstances, a field is allowed to be measured in two different ways - eg some quantities can be
      // measured by mass or by volume.  Of course, this only works when there are no shared abbreviations between the
      // two different types of units, but, eg in the case of BeerJSON, the schema creators have taken care to ensure
      // this is the case.
      //
      // NOTE that we ASSUME that each of the JsonMeasureableUnitsMapping objects in the list has the SAME values for
      // unitField and valueField.  (We could have done yet another data structure to enforce this, instead of using
      // a list of JsonMeasureableUnitsMapping objects, but the latter has the benefit of allowing us to use the same
      // definitions for fields that can only be measured in one way.  Eg, we might have some fields that are allowed
      // to be specified by mass or by volume and others that can only be specified by mass or only by volume.)
      //
      OneOfMeasurementsWithUnits,
      //
      // SingleUnitValue is a special case of MeasurementWithUnits for where we don't want to use a Measurement::Unit
      // internally because there is only ever one unit.  Eg BeerJSON stores percentages as value plus unit with unit
      // always set to "%".  (We could just XPath to the value field, but this (a) gives us a mechanism to assert that
      // the unit field holds the value we think it should, and (b) tells us how to write these fields out when we are
      // exporting to JSON.)
      //
      // Note that we have to be capable of handling synonyms here.  Eg in BeerJSON, there is a unit type called
      // UnitUnitType, which can be "1", "unit", "each", "dimensionless" or "pkg" but which in all these cases means
      // "number without units" (eg number of apples or number of packets of yeast).
      //
      SingleUnitValue,
      RequiredConstant,  // A fixed value we have to write out in the record (used for BeerJSON VERSION tag)
      //
      // In dotBeer, we can specify a subfolder path for any free-standing object.  This is useful if you want to export
      // a lot of objects with some structure (eg yeasts grouped by type or by lab)
      //
      FolderPath,
      //
      // A string that, within a dotBeer file, uniquely identifies something (eg hop, fermentable, style, mash) that
      // is used in a recipe in that same file.  No two items in a single files should have the same local ID, even if
      // they are of different types.  (This is to make reading files simpler, as a single look-up map can be used for
      // all different types.)  The string has no meaning in any wider scope: it is a cross-reference rather than a true
      // attribute.
      //
      // In dotBeer, rather than put a full definition of an ingredient, style, mash, etc in a recipe, we include all
      // such things earlier in the file and then cross-refer to them.  This means that, eg, if you have two Fuggles
      // additions, you only need one Fuggles definition; if you have two recipes with the same style or mash profile,
      // you don't repeat the definitions etc.
      //
      // To make this work, each ingredient, style, mash, etc that is going to be referenced in a recipe needs to have
      // a "local" ID.  In this context, "local" means "local to the file".  As mentioned above, such local IDs should
      // be unique within the file.  Eg not only should each hop in a file should have local ID that is different not
      // only from every other hop in the file but also from fermentable, misc, yeast, style, boil, mash etc in the
      // file.  (In practice, we do this by making all local IDs somewhat descriptive -- eg "Hop_1", "Fermentable_1".)
      // Thus, when we're reading in a file, we can maintain a single map from Local ID to real ID for all objects of
      // all types.
      //
      // NOTE: Within a `FieldDefinition` (see below), a LocalId record is "the local ID of this object" if it has no
      //       propertyPath.  If a LocalId record does have a propertyPath, then this field is a reference to another
      //       object, and the propertyPath is where we store the (real) ID of that object (eg
      //       PropertyNames::Recipe::styleId).  In the latter case, the valueDecoder field tells us what class is
      //       referred to (eg &Style::staticMetaObject).
      //
      LocalId,
      //
      // An amount of money, eg a stock purchase price.  In dotBeer (see CurrencyAmount in Measurement.beer.schema),
      // this is an object with "iso_alphabetic_code" (eg "EUR") and "amount" (in the currency's major units, eg 1.23
      // for €1.23) fields.  The corresponding property should be a \c CurrencyAmount (optionally wrapped in
      // \c std::optional).
      //
      CurrencyAmount,
   };

   /**
    * \brief A "database ID", which is just a primary key (ie \c NamedEntity::key()) and the name of class to which it
    *        relates.
    *
    *        This is used when we're reading in a JSON file that contains JsonRecordDefinition::FieldType::LocalId
    *        records.  We don't strictly need to store the class name, but it's a good sanity check that, eg, a recipe's
    *        style ID is the ID of a style rather than, say, a hop.
    */
   struct DbId {
      char const * namedEntityClassName;
      int id;
   };

   using LocalIdToDbId = QHash<QString, DbId>;

   /**
    * This is used in \c ValueDecoder.  When we are writing a property that is a QString, there are certain
    * circumstances where we want either to sanitise the value or to suppress writing the field altogether.  For
    * instance, in BeerJSON, the \c style::style_letter field is allowed to be omitted, but is not allowed to be blank
    * (or anything other than a single character that is either an upper case letter or a space).  In dotBeer, the rule
    * for the \c style::style_letter field is even slightly more strict, in that we don't allow it to be a space.
    *
    * A \c StringOutputValidator function takes the field value and returns:
    *   - std::nullopt if the field should not be written at all
    *   - a suitably sanitised version of the field to write otherwise
    *
    * NOTE that the caller is responsible for QString::trimmed() before passing the parameter.
    */
   using StringOutputValidator = std::optional<QString>(*)(QString const &);

   /**
    * \brief How to parse (or encode) every field that we want to be able to read out of (or write to) the JSON file.
    *        See class description for more details.
    *
    *        In general, \c xPath ‡ is simply the key of a key:value pair to read/write from/to a JSON object and
    *        \c propertyName tells us which property of the \c NamedEntity we are reading/writing holds this field.  (In
    *        such cases, if it is \c BtString::NULL_STR then that means we don't support this property and neither read
    *        nor write it.)
    *
    *        ‡ JSON's equivalent of XML's XPath is a JSON Pointer -- see RFC 6901 "JavaScript Object Notation (JSON)
    *        Pointer" -- which, since Boost version 1.79.0, is supported by Boost.JSON (via its \c at_pointer() and
    *        \c find_pointer() functions).  However, we've used "xPath" rather than "pointer" or "jsonPointer" as the
    *        name here because "pointer" already has other meanings in C++ so (IHMO) XPath gets the meaning across
    *        better.  It's also easier to grep for in the code base!
    *
    *        If \c type is \c JsonRecordDefinition::FieldType::ListOfRecords, then \c valueDecoder holds a pointer to
    *        the \c JsonRecordDefinition needed for the array elements.
    *
    *        If \c type is \c RequiredConstant, then \c propertyName is actually a constant value that we need to write
    *        but not read (eg BeerJSON version number).
    *
    *        If \c type is \c JsonRecordDefinition::FieldType::Enum, then \c valueDecoder.enumMapping tells us how to
    *        map between string values and our own enums.
    *
    *        If \c type is \c JsonRecordDefinition::FieldType::MeasurementWithUnits, then \c valueDecoder.unitsMapping
    *        tells us how to map between the string values for units (eg "oz") and our own \c Measurement::Unit
    *        constants.
    *
    *        If \c type is \c JsonRecordDefinition::FieldType::OneOfMeasurementsWithUnits, then
    *        \c valueDecoder.listOfUnitsMappings gives us the list of valid mappings (each of which individually would
    *        be valid in the case of \c JsonRecordDefinition::FieldType::MeasurementWithUnits).  Most commonly this is
    *        used where there is the choice of measuring something by mass or by volume.
    *
    *        If \c type is \c JsonRecordDefinition::FieldType::SingleUnitValue, then this is a field that either only
    *        has one unit or has no units, and \c valueDecoder.singleUnitSpecifier tells us what name(s) of unit is/are
    *        valid.
    *
    *        If \c type is \c JsonRecordDefinition::FieldType::LocalId \b and \c propertyPath is NOT
    *        \c BtString::NULL_STR, then \c valueDecoder.metaObject allows us to get the class name.  (Although we could
    *        have just stored `char const *` classname, a pointer to QMetaObject is about the same overhead and is a bit
    *        more strongly typed, in that it's harder to accidentally give the wrong value.)
    */
   struct FieldDefinition {
      FieldType    type;
      JsonXPath    xPath;
      PropertyPath propertyPath;
      using ValueDecoder =
         std::variant<std::monostate,
                      EnumStringMapping                  const *,  // FieldType::Enum
                      JsonMeasureableUnitsMapping        const *,  // FieldType::MeasurementWithUnits
                      ListOfJsonMeasureableUnitsMappings const *,  // FieldType::OneOfMeasurementsWithUnits
                      JsonSingleUnitSpecifier            const *,  // FieldType::SingleUnitValue
                      JsonRecordDefinition               const *,  // FieldType::ListOfRecords
                      QMetaObject                        const *,  // FieldType::LocalId with non-null propertyPath
                      StringOutputValidator                     >; // FieldType::String
      ValueDecoder valueDecoder;
      /**
       * \brief For fields that are required in the JSON but have no value stored, this is what to write (and,
       *        depending on \c Serialization::NullSentinel::mode, what to treat as "not set" when reading).  See
       *        \c Serialization::NullSentinel.  Supported for Double, Int, UInt, MeasurementWithUnits, SingleUnitValue,
       *        String and ListOfRecords fields.  The sentinel's \c QVariant type must match the field.
       */
      std::optional<Serialization::NullSentinel> nullSentinel;
      /**
       * \brief Trivial constructor allows us to default \c valueDecoder and saves us having to put & before every
       *        property name!
       */
      FieldDefinition(FieldType type,
                      JsonXPath xPath,
                      PropertyPath propertyPath,
                      ValueDecoder valueDecoder = ValueDecoder{},
                      std::optional<Serialization::NullSentinel> nullSentinel = std::nullopt);
   };

   /**
    * \brief Part of the data we want to store in a \c JsonRecordDefinition is something that tells it what subclass (if
    *        any) of \c JsonRecord needs to be created to handle this type of record.  We can't pass a pointer to a
    *        constructor as that's not permitted in C++.  But we can pass a pointer to a static templated wrapper
    *        function that just invokes the constructor to create the object on the heap, which is good enough for our
    *        purposes, eg:
    *           JsonRecordDefinition::create< JsonRecord >
    *           JsonRecordDefinition::create< JsonRecipeRecord >
    *           JsonRecordDefinition::create< JsonNamedEntityRecord< Hop > >
    *           JsonRecordDefinition::create< JsonNamedEntityRecord< Yeast > >
    *
    *        (We maybe could have called this function jsonRecordConstructorWrapper but it makes things rather long-
    *        winded in the definitions.)
    */
   template<typename JRT>
   static std::unique_ptr<JsonRecord> create(LocalIdToDbId              * localIdToDbId,
                                             JsonCoding           const & jsonCoding,
                                             boost::json::value         & recordData,
                                             JsonRecordDefinition const & recordDefinition) {
      return std::make_unique<JRT>(localIdToDbId, jsonCoding, recordData, recordDefinition);
   }

   /**
    * \brief This is just a convenience typedef representing a pointer to a template instantiation of
    *        \b JsonRecordDefinition::create().
    */
   typedef std::unique_ptr<JsonRecord> (*JsonRecordConstructorWrapper)(LocalIdToDbId              * localIdToDbId,
                                                                       JsonCoding           const & jsonCoding,
                                                                       boost::json::value         & recordData,
                                                                       JsonRecordDefinition const & recordDefinition);

   /**
    * \brief This enum is used for initialising \c isOutlineRecord
    */
   enum class RecordType {
      Normal,
      Outline
   };

   /**
    * \brief Constructor
    * \param recordName The name of the JSON object for this type of record, eg "fermentables" for a list of
    *                   fermentables in BeerJSON.  This is mostly used for logging (see
    *                   \c SerializationRecordDefinition), but we do need the name to be correct for the root node.
    * \param typeLookup The \c TypeLookup object that, amongst other things allows us to tell whether Qt properties on
    *                   this object type are "optional" (ie wrapped in \c std::optional)
    * \param namedEntityClassName The class name of the \c NamedEntity to which this record relates, eg "Fermentable",
    *                             or empty string if there is none
    * \param upAndDownCasters gives us all the up- and down-cast functions for the class to which this record relates
    * \param jsonRecordConstructorWrapper
    * \param fieldDefinitions A list of fields we expect to find in this record (other fields will be ignored) and how
    *                         to parse them.
    */
   JsonRecordDefinition(char                   const * const   recordName,
                        TypeLookup             const * const   typeLookup,
                        char                   const * const   namedEntityClassName,
                        QString                        const & localisedEntityName,
                        NamedEntityCasters             const   upAndDownCasters,
                        JsonRecordConstructorWrapper           jsonRecordConstructorWrapper,
                        std::initializer_list<FieldDefinition> fieldDefinitions,
                        RecordType                     const   recordType);

   /**
    * \brief Of course we want to be able to deduce some of the parameters to the constructor rather than laboriously
    *        specify "the same but for this model class" each time.  The trick is that we must have one constructor
    *        parameter that depends on the type.  This is what std::in_place_type_t does for us.
    */
   template<typename T>
   JsonRecordDefinition(std::in_place_type_t<T>,
                        char                     const * const recordName,
                        std::initializer_list<FieldDefinition> fieldDefinitions,
                        RecordType                       const recordType = RecordType::Normal) :
      JsonRecordDefinition(recordName,
                           &T::typeLookup,
                           T::staticMetaObject.className(),
                           T::localisedName(),
                           NamedEntityCasters::construct<T>(),
                           JsonRecordDefinition::create<JsonNamedEntityRecord<T>>,
                           fieldDefinitions,
                           recordType) {
      return;
   }

   /**
    * \brief Alternate Constructor allowing a list of lists of fields
    * \param fieldDefinitions A list of lists of fields we expect to find in this record (other fields will be ignored)
    *                         and how to parse them.  Effectively the constructor just concatenates all the lists.
    *                         See comments fin BeerJson.cpp for why we want to do this.
    */
   JsonRecordDefinition(char                   const * const   recordName,
                        TypeLookup             const * const   typeLookup,
                        char                   const * const   namedEntityClassName,
                        QString                        const & localisedEntityName,
                        NamedEntityCasters             const   upAndDownCasters,
                        JsonRecordConstructorWrapper           jsonRecordConstructorWrapper,
                        std::initializer_list< std::initializer_list<FieldDefinition> > fieldDefinitionLists,
                        RecordType                     const   recordType);
   template<typename T>
   JsonRecordDefinition(std::in_place_type_t<T>,
                        char                     const * const recordName,
                        std::initializer_list< std::initializer_list<FieldDefinition> > fieldDefinitionLists,
                        RecordType                       const recordType = RecordType::Normal) :
      JsonRecordDefinition(recordName,
                           &T::typeLookup,
                           T::staticMetaObject.className(),
                           T::localisedName(),
                           NamedEntityCasters::construct<T>(),
                           JsonRecordDefinition::create<JsonNamedEntityRecord<T>>,
                           fieldDefinitionLists,
                           recordType) {
      return;
   }

   /**
    * \brief This is the simplest way to get the right type of \c JsonRecord for this \c JsonRecordDefinition.  It
    *        ensures you get the right subclass (if any) of \c JsonRecord.
    */
   [[nodiscard]] std::unique_ptr<JsonRecord> makeRecord(LocalIdToDbId * localIdToDbId,
                                                        JsonCoding const & jsonCoding,
                                                        boost::json::value & recordData) const;

public:

   JsonRecordConstructorWrapper jsonRecordConstructorWrapper;

   std::vector<FieldDefinition> const fieldDefinitions;

   //! See comments in model/OutlineableNamedEntity.h
   bool isOutlineRecord;
};


/**
 * \brief Convenience function for logging
 */
template<class S>
S & operator<<(S & stream, JsonRecordDefinition::FieldType const fieldType);

/**
 * \brief Convenience function for logging
 */
template<class S>
S & operator<<(S & stream, JsonRecordDefinition::FieldDefinition const & fieldDefinition);


#endif