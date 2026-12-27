/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * measurement/Unit.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Jeff Bailey <skydvr38@verizon.net>
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Rob Taylor <robtaylor@floopily.org>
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
#ifndef MEASUREMENT_UNIT_H
#define MEASUREMENT_UNIT_H
#pragma once

#include <functional>
#include <memory> // For PImpl
#include <optional>
#include <utility> // For std::pair

#include <QMultiMap>
#include <QObject>
#include <QString>
#include <QVector>

#include "measurement/Amount.h"
#include "measurement/PhysicalQuantity.h"
#include "utils/ObjectAddressStringMapping.h"

namespace Measurement {
   class UnitSystem;

   /*!
    * \class Unit
    *
    * \brief Interface for arbitrary physical units and their formatting.
    */
   class Unit {

   public:
      /**
       * \brief This is used to correct common input errors and shortcuts, when it is safe to infer what the user meant.
       *        Eg, if a user enters "1023" for Specific Gravity, we know they really meant "1.023" (or "1,023" in
       *        locales with ',' as the decimal separator), so we should just make the correction rather than store
       *        1023,000 as the value.
       *
       *        The parameter is what the user entered, in the units of this \c Unit.  The return value is the corrected
       *        amount (which will usually be the same as the parameter) or \c std::nullopt if we know that the value
       *        makes no sense but we can't tell what was meant.
       */
      using Sanitiser = std::function<std::optional<double>(double)>;

      /**
       * \brief Construct a type of unit.  Note that it is \b not intended that users of this class construct their own
       *        \c Unit objects.  Rather they should use pointers or references to the constants defined in the \c Units
       *        namespace.
       *
       * \param unitSystem The \c UnitSystem to which this \c Unit belongs.  Amongst other things, this tells us which
       *                   \c PhysicalQuantity this \c Unit relates to.  (See comment in
       *                   \c measurement/PhysicalQuantity.h for more details on the relationship between classes in the
       *                   \c Measurement namespace.)
       * \param names One or two strings, which will be translated when they are used (as this constructor runs before
       *              we load any translations), so they should be marked with \c QT_TRANSLATE_NOOP in context
       *              "QObject".
       *
       *              The first string is the commonly used abbreviation for this unit that we will use for display, eg,
       *              in English, "kg" for kilograms, "tsp" for teaspoons.
       *
       *              The second string, if present, is a list of alternative names, separated by '|', that we accept
       *              for input (as we do the first one), eg "h|hrs|hour|hours".  Whatever language we are using, we
       *              always accept the English names too.
       *
       *              Since we don't accept an amount if we don't recognise its units, it's good to be generous with the
       *              alternatives.  However, when we are matching, we ignore upper/lower case, spaces, brackets, degree
       *              signs and most punctuation (see \c normaliseName in \c measurement/Unit.cpp).  So, eg, there is no
       *              need to have "fl. oz." or "fl oz" as alternatives to "floz", nor "J/(kg K)" as an alternative to
       *              "J/kg·K".
       *
       *              Note that each name needs to be unique within the \c UnitSystem to which this \c Unit belongs.
       *              However, names do \b not need to be globally unique, eg "qt" refers to both Imperial quarts and US
       *              Customary quarts; "L" refers to liters and Lintner.
       * \param sanitiser See comment on \c Sanitiser
       * \param multiplierToCanonical Factor by which to multiply a quantity of this \c Unit to convert it to a quantity
       *                              of \c canonical \c Unit
       * \param boundaryValue Threshold below which a smaller unit (of the same type) should be used \see \c boundary
       * \param canonical The canonical units we use for \c PhysicalQuantity this \c Unit relates to.  \c nullptr means
       *                  this \c Unit is the canonical one (and therefore \c convertToCanonical and
       *                  \c convertFromCanonical are no-ops).  (Note that the canonical units may or may not be in the
       *                  same \c UnitSystem as this \c Unit.  Eg canonical units for mass are kilograms so there's a
       *                  conversion to do whether you're starting from pounds, grams, ounces or milligrams.)
       */
      Unit(UnitSystem const & unitSystem,
           std::initializer_list<char const *> const names,
           Sanitiser const & sanitiser,
           double const multiplierToCanonical = 1.0,
           Unit const * canonical = nullptr,
           double const boundaryValue = 1.0);

      /**
       * \brief Construct a type of unit when converting to/from canonical units requires more than a simple
       *        multiplication/division (eg as when converting °F to/from °C).  Parameters are as for the other
       *        constructor, except as follows.
       *
       * \param convertToCanonical Converts a quantity of this \c Unit to a quantity of \c canonical \c Unit
       * \param convertFromCanonical  Converts a quantity of \c canonical \c Unit to a quantity of this \c Unit
       */
      Unit(UnitSystem const & unitSystem,
           std::initializer_list<char const *> const names,
           Sanitiser const & sanitiser,
           std::function<double(double)> const & convertToCanonical,
           std::function<double(double)> const & convertFromCanonical,
           Unit const * canonical,
           double const boundaryValue = 1.0);

      ~Unit();

      /**
       * \brief This gets called by \c getUnit, \c getCanonicalUnit and \c convertWithoutContext to ensure their lookup
       *        maps are initialised.
       *
       *        It would be private, except we need to call it from an anonymous namespace function in
       *        \c measurement/Unit.cpp.
       *
       *        It would be an anonymous namespace function itself, except it needs access to private members of
       *        \c Unit.
       */
      static void initialiseLookups();

      /**
       * \brief Given a string of quantity plus optional units, this function breaks it down into the quantity (or 0.0
       *        if none was found) and everything after it (or "" if there is nothing).  See \c Localization::findNumber
       *        for what we accept as a quantity.  Note that this can be negative.
       *
       *        Usually "everything after it" is just the units, but it can be more, eg for "1 lb 4 oz".  Use
       *        \c splitUnitName to parse it.
       */
      static std::pair<double, QString> splitAmountString(QString const & inputString, bool * ok = nullptr);

      /**
       * \brief Given the second part of what \c splitAmountString returned, work out what unit it starts with.
       *
       * \param text Eg "oz", "fl. oz.", "lb 4 oz", "kg of malt"
       * \param unitSystem As for \c getUnit
       *
       * \return The unit, or \c nullptr if we don't recognise it, and whatever text is left after it.
       */
      static std::pair<Unit const *, QString> splitUnitName(QString const & text,
                                                            Measurement::UnitSystem const & unitSystem);

      /**
       * \brief Returns \c true if the supplied text has nothing in it that could be the name of a unit, eg because it
       *        is blank, or is just a full stop.
       */
      static bool isBlankName(QString const & text);

      /**
       * \brief Returns \c true if the supplied text starts with the name of a unit of \b any \c PhysicalQuantity
       */
      static bool startsWithAnyUnitName(QString const & text);

      /**
       * \brief Test whether two \c Unit references are the same.  (This is by no means a full test for equality,
       *        since we assume there is only one, constant, instance of each different \c Unit.
       */
      bool operator==(Measurement::Unit const & other) const;

      /**
       * \brief The unit name will be the singular of the commonly used abbreviation, in the current language.
       */
      QString getDisplayAbbreviation() const;

      //! \return \c true if the Unit has the supplied abbreviation (in the current language or in English)
      bool hasAbbreviation(QString const & abbreviation) const;

      /**
       * \brief Returns \c true if the supplied name is, ignoring things such as case and spaces, one of the names of
       *        this unit in the current language.
       */
      bool hasNameLike(QString const & name) const;

      /**
       * \brief Returns \c true if any of the names we accept for this unit is also accepted for the other one.  We only
       *        use this in the unit tests, to check that names are unique within a \c UnitSystem.
       */
      bool sharesNameWith(Unit const & other) const;

      /**
       * \brief Returns details that can be output by \c operator<< (see below).  We can't implement this in the header
       *        as it would require circular dependencies with \c UnitSystem.
       */
      QString getOutputForStream() const;

      /**
       * \brief Returns the canonical units we use for \c PhysicalQuantity this \c Unit relates to.  These are the units
       *        we use for internal storage and (for the most part) for calculations.
       */
      Measurement::Unit const & getCanonical() const;

      /**
       * \brief In certain circumstances, we expect things to be in canonical units, so this is a useful function for
       *        checking or asserting that.
       */
      bool isCanonical() const;

      /**
       * \brief Convert a quantity of this unit to its canonical system of measurement (usually, but not always, an SI
       *        or other metric measure)
       */
      Measurement::Amount toCanonical(double quantity) const;

      /**
       * \brief Convert a quantity of this unit to the specified other unit
       */
      double convertTo(Unit const & unit, double quantity) const;

      /**
       * \brief Convert a quantity of this unit from its canonical system of measurement (usually, but not always, an SI
       *        or other metric measure)
       */
      double fromCanonical(double quantity) const;

      /**
       * \brief Returns the \c Measurement::PhysicalQuantity that this \c Measurement::Unit measures.  This is a
       *        convenience function to save you having to first get the \c Measurement::UnitSystem.
       */
      Measurement::PhysicalQuantity getPhysicalQuantity() const;

      /**
       * \brief Returns the \c Measurement::UnitSystem to which this \c Measurement::Unit belongs.
       */
      Measurement::UnitSystem const & getUnitSystem() const;

      /**
       * \brief Get a list of all the units.  This is mostly useful for testing, as it means we can check something is true
       *        for every unit, including any we add in future.
       */
      static QVector<Measurement::Unit const *> const & getAllUnits();

      /**
       * \brief Used by \c UnitSystem
       *
       *        Returns the threshold below which a smaller unit (of the same type) should be used.  Normally it's 1, eg a
       *        length of time less than a minute should be shown in seconds.  But it can be larger, eg we show minutes for
       *        any length of time below 2 hours.  And it can be smaller, eg a US/imperial volume measure can be as small
       *        as a quarter of cup before we drop down to showing tablespoons.
       */
      double boundary() const;

      /**
       * \brief This mostly gets called when the unit entered in the field does not match what the field has been set
       *        to.  For example, if you displaying in Liters, but enter "20 qt". Since the SIVolumeUnitSystem doesn't
       *        know what "qt" is, we go searching for it.
       *
       * \param name
       * \param physicalQuantity Caller supplies this to help with disambiguation (eg between Liters and Lintner, both
       *                         of which have name/abbreviation "L").
       * \param caseInsensitiveMatching If \c true (the default), this means we'll do a case-insensitive search.  Eg,
       *                               we'll match "ml" for milliliters, even though the correct name is "mL".  This
       *                               should always be safe to do, as AFAICT there are no current or foreseeable units
       *                               that _we_ use whose names only differ by case.
       *
       * \return \c nullptr if no sane match could be found
       */
      static Unit const * getUnit(QString const & name,
                                  Measurement::PhysicalQuantity const & physicalQuantity,
                                  bool const caseInsensitiveMatching = true);

      /**
       * \brief Try to find a Unit by name in the supplied UnitSystem.  If no unit is found, search against the
       *        PhysicalQuantity to which the supplied UnitSystem relates (which is doable because, per the comment in
       *        measurement/UnitSystem.h, we each UnitSystem relates to a single PhysicalQuantity).
       *
       * \param name
       * \param unitSystem
       * \param caseInensitiveMatching If \c true (the default), this means we'll do a case-insensitive search.  Eg,
       *                               we'll match "ml" for milliliters, even though the correct name is "mL".  This
       *                               should always be safe to do, as AFAICT there are no current or foreseeable units
       *                               that _we_ use whose names only differ by case.
       *
       * \return \c nullptr if no sane match could be found
       */
      static Unit const * getUnit(QString const & name,
                                  Measurement::UnitSystem const & unitSystem,
                                  bool const caseInensitiveMatching = true);

      /**
       * \brief Get the canonical \c Unit for a given \c PhysicalQuantity.  This will be the unit we use for storing
       *        amounts of this type in the database - eg we always store volumes in liters and mass in kilograms.
       *
       *        TBD: It would be neat to be able to call this at compile-time, ie make it constexpr, but I think that
       *             would require some non-trivial refactoring.
       */
      static Unit const & getCanonicalUnit(Measurement::PhysicalQuantity const physicalQuantity);

      /**
       * \brief Used by \c ConverterTool to do contextless conversions - ie where we don't know what \c PhysicalQuantity
       *        we are dealing with because it's a generic tool to allow the user to convert "3 qt" to liters or "5lb"
       *        to kilograms etc.
       */
      static QString convertWithoutContext(QString const & qstr, QString const & toUnitName);

      /**
       * \brief Correct common input errors and shortcuts -- see comment on \c Sanitiser.
       */
      std::optional<double> sanitise(double const quantity) const;

   private:
      // Private implementation details - see https://herbsutter.com/gotw/_100/
      class impl;
      std::unique_ptr<impl> pimpl;

      //! No copy constructor, as never want anyone, not even our friends, to make copies of a singleton
      Unit(Unit const&) = delete;
      //! No assignment operator , as never want anyone, not even our friends, to make copies of a singleton.
      Unit& operator=(Unit const&) = delete;
      //! No move constructor
      Unit(Unit &&) = delete;
      //! No move assignment
      Unit & operator=(Unit &&) = delete;
   };


   //! This alias makes things a bit more concise eg in \c ObjectStore
   using UnitStringMapping = ObjectAddressStringMapping<Unit>;

   //
   // We mostly use American spellings of words such as "liter" and "meter", on the grounds that more people speak this
   // variant of English than ones where "litre" and "metre" are correct.  If anyone ever cares enough, we could one day
   // provide an option for which spellings we use in the UI.
   //
   namespace Units {
      // === Mass ===
      extern Unit const kilograms;
      extern Unit const grams;
      extern Unit const milligrams;
      extern Unit const pounds;
      extern Unit const ounces;
      extern Unit const imperial_pounds; // Same as pounds
      extern Unit const imperial_ounces; // Same as ounces

      // === Volume ===
      extern Unit const liters;
      extern Unit const milliliters;
      extern Unit const centiliters; // Only used for input
      extern Unit const hectoliters; // Only used for input
      extern Unit const us_barrels;     // =  31 × us_gallons (for beer; different for other things!)
      extern Unit const us_gallons;     // =   4 × us_quarts
      extern Unit const us_quarts;      // =   2 × us_pints
      extern Unit const us_pints;       // =  16 × us_fluidOunces
      extern Unit const us_cups;        // =   8 × us_fluidOunces
      extern Unit const us_fluidOunces;
      extern Unit const us_tablespoons; // = 1/2 × us_fluidOunces
      extern Unit const us_teaspoons;   // = 1/6 × us_fluidOunces
      extern Unit const imperial_barrels;     // = 36 × imperial_gallons
      extern Unit const imperial_gallons;     // =  4 × imperial_quarts
      extern Unit const imperial_quarts;      // =  2 × imperial_pints
      extern Unit const imperial_pints;       // = 20 × imperial_fluidOunces
      extern Unit const imperial_cups;        // = 10 × imperial_fluidOunces
      extern Unit const imperial_fluidOunces;
      extern Unit const imperial_tablespoons;
      extern Unit const imperial_teaspoons;

      // === Length ===
      extern Unit const millimeters;
      extern Unit const centimeters;
      extern Unit const meters;
      extern Unit const inches;
      extern Unit const feet;

      // === Count ===
      extern Unit const numberOf;

      // === Temperature ===
      extern Unit const celsius;
      extern Unit const fahrenheit;

      // === Time ===
      extern Unit const minutes;
      extern Unit const weeks;
      extern Unit const days;
      extern Unit const hours;
      extern Unit const seconds;

      // === Color ===
      extern Unit const srm;
      extern Unit const ebc;
      extern Unit const lovibond;
      // == Density ===
      // Strictly speaking, Plato and Brix are not measures of density but of percentage sugar content, and we're
      // usually interested in density in order to get % sugar content to do calculations about how much sugar turned to
      // alcohol.  However, since our primary measurement (specific gravity) is of density, that's the physical quantity
      // under which we'll group all three units.
      //
      // Gravity Points, aka Brewer's Points, are essentially just a shorthand way of showing specific gravity (eg 23
      // instead of 1.023).  In the past we didn't support them in the UI.  However, they are used in some calculations,
      // and are recognised by many brewers, so there seems no harm to make them a first-class unit.
      //
      extern Unit const specificGravity;
      extern Unit const gravityPoints;
      extern Unit const plato;
      extern Unit const brix;
      // == Diastatic power ==
      extern Unit const lintner;
      extern Unit const wk;
      // == Acidity ==
      // Because it's such a universal unit, in most of the code we use a pH number directly without going via this Unit
      // object, but it's here for completeness and possible future use.
      extern Unit const pH;
      // == Bitterness ==
      extern Unit const ibu;
      // == Carbonation ==
      extern Unit const carbonationVolumes;
      extern Unit const carbonationGramsPerLiter;
      // == Mass Fraction & Mass Concentration ==
      // See comment in measurement/PhysicalQuantity.h for why we combine "mass concentration" and "mass fraction" into
      // one grouping, why we treat 1 mg/L as equal to 1 ppm, and why we use the vernacular "ppm" and "ppb" instead of
      // the SI units "mg/kg" and "μg/kg".
      extern Unit const partsPerMillionMass;
      extern Unit const partsPerBillionMass;
      extern Unit const milligramsPerLiter;
      // == Viscosity ==
      // Per https://en.wikipedia.org/wiki/Viscosity#Measurement, the SI unit of dynamic viscosity is the newton-second
      // per square meter (N·s/m²), which is (by definition) equivalent to a pascal-second (Pa·s).
      //
      // An alternate metric unit is the poise (P), which is defined as:
      //   1 P = 0.1 m⁻¹·kg·s⁻¹ = 1 cm⁻¹·g ·s⁻¹
      //
      // So 1P = 0.1 Pa·s.
      //
      // In a number of applications, including brewing, it's more common to use centipoise (cP), where 1 cP = 0.01 P,
      // or millipascal-second (mPa·s), where 1 mPa·s = 0.001 Pa·s.  (Thus 1 cP = 1 mPa·s.)   This is because
      // because the viscosity of water at 20 °C is about 1 cP = 1 mPa·s.
      //
      // We always try to use metric units as our "canonical" ones.  We often prefer SI units, but not at the expense of
      // a more commonly-used metric alternative (eg we prefer Celsius over Kelvin).  For viscosity, we use centipoise
      // as canonical because (a) AFAICT it's slightly more commonly used in brewing and (b) it's shorter.
      //
      // See eg https://www.brewingwithbriess.com/blog/understanding-a-malt-analysis/ and
      // https://www.morebeer.com/articles/Understanding_Malt_Analysis_Sheets for reference to common use of
      // centipoise as viscosity measurement in the brewing industry.
      //
      // (US Customary and Imperial offer us pound-seconds per square foot (lb·s/ft2), but thankfully this does not seem
      // to be much used in brewing, so we do not implement it.)
      extern Unit const centipoise;
      extern Unit const millipascalSecond;
      // == Specific Heat Capacity ==
      // Per https://en.wikipedia.org/wiki/Specific_heat_capacity SI units are "joules per kelvin per kilogram" (which
      // is the same as "joules per degree Celsius per kilogram").  However, historically a measurement involving
      // calories instead of joules was used in chemistry, nutrition and, it seems, brewing.  There are two types of
      // calorie:
      //   - the "small calorie" (or "gram-calorie", "cal") = 4.184 J
      //   - The "grand calorie" (aka "kilocalorie", "kcal" or "Cal") = 1000 small calories = 4184 J
      //
      // However, the specific heat measurement using "cal" is the same as that for "Cal":
      //   1 cal / (°C × g) = 1 Cal / (°C × kg) = 4184 J / (°K × kg) = the specific heat capacity of liquid water
      //
      // So, we only implement "calories per degree Celsius per gram" as it's identical to "kilocalories per degree
      // Celsius per kilogram".
      //
      // NOTE: This is one instance where our "canonical" unit is NOT the metric one.  Historically, the code has always
      //       used "calories per Celsius per gram" rather than "joules per Celsius per kilogram", including for storing
      //       amounts in the DB.   Also, the "calories" version is what is used by BeerXML.
      //
      // BeerJSON also offers us BTU / (lb × °F).  Note however, that, because a British Thermal Unit (BTU) is defined
      // as "the amount of heat required to raise the temperature of one pound of water by one degree Fahrenheit", we
      // have 1 BTU/lb·F = 1 c/g·C.
      //
      // NOTE that you often see a couple of other terms used in brewing-related circles:
      //
      //   - "Heat Capacity" (see https://en.wikipedia.org/wiki/Heat_capacity) is different from Specific Heat Capacity.
      //     For a given object (eg a brewing vessel), its Heat Capacity is obtained by multiplying its Mass by its
      //     Specific Heat Capacity.  Obviously we have to be careful about units when we do this.
      //     (Note that some parts of the code refer to "heat capacity" as "thermal mass", but it's the same thing.)
      //
      //   - "Specific Heat" is just an abbreviation for "Specific Heat Capacity".  We use it for variable names etc in
      //     the interests of brevity, but we try always to use full "Specific Heat Capacity" for display strings to
      //     avoid any ambiguity or confusion.
      //
      extern Unit const caloriesPerCelsiusPerGram;
      extern Unit const joulesPerKelvinPerKg     ;
      extern Unit const btuPerFahrenheitPerPound ;
      // == Heat Capacity ==
      //
      // Per the comment above, although "calories per degree Celsius per gram" is the same as "kilocalories per degree
      // Celsius per kilogram", once we multiply by kilograms (our canonical unit of mass), we're in "kilocalories per
      // degree Celsius".
      //
      // You'll sometimes see the last of these written as BTU per ° Rankine.  (Rankine is to Fahrenheit as Kelvin is to
      // Celsius.)  We stick to BTU per ° Fahrenheit to align with our specific heat capacity units.
      //
      //
      extern Unit const kilocaloriesPerCelsius;
      extern Unit const joulesPerKelvin       ;
      extern Unit const btuPerFahrenheit      ;

      // == Volume Per Mass ==
      // I'm not sure that there is a "standard" unit for volume per mass.  For the (ahem) specific case of specific
      // volume, it's cubic meters per kilogram (m³/kg), but we're typically not dealing with specific volume in
      // brewing.  We have historically used litres per kilogram as our canonical units, and I see no pressing reason to
      // change that.  We have a lot of units here because BeerJSON supports them all.  (I'm assuming the non-metric
      // BeerJSON units are US Customary rather than Imperial because I think the imperial versions are getting a bit
      // obscure.)
      extern Unit const litresPerKilogram     ;
      extern Unit const litresPerGram         ;
      extern Unit const cubicMetersPerKilogram;
      extern Unit const us_quartsPerPound     ;
      extern Unit const us_gallonsPerPound    ;
      extern Unit const us_gallonsPerOunce    ;
      extern Unit const us_fluidOuncesPerOunce;
      extern Unit const cubicFeetPerPound     ;

      // == Energy Per Volume ==
      // Historically we had "calories (kcal) per 33cl", "calories (kcal) per 12oz" and "calories (kcal) per US pint
      // (16oz)".  We''ve extended this a bit, including adding kJ/100ml and kcal/100ml because those are the two
      // required per-volume units on EU nutrition labels (see
      // https://europa.eu/youreurope/business/product-rules-compliance/food/nutrition-declaration/index_en.htm).
      extern Unit const kilocaloriesPerLiter     ;
      extern Unit const kilocaloriesPer50cl      ;
      extern Unit const kilocaloriesPer33cl      ;
      extern Unit const kilocaloriesPer25cl      ;
      extern Unit const kilocaloriesPer100ml     ;
      extern Unit const kilocaloriesPer16us_floz ;
      extern Unit const kilocaloriesPer12us_floz ;
      extern Unit const kilocaloriesPer20imp_floz;
      extern Unit const kilojoulesPer100ml       ;

      //================================================================================================================

      /**
       * \brief Serialisation of \c Unit IDs suitable for database storage -- eg maps between "kilograms" (untranslated)
       *        and \c Measurement::Units::kilograms.
       *
       *        We use this a little, but not a lot.  Normally, when something has only one way of being measured, we
       *        store in canonical units (eg °C for a temperature) and the unit names are a suffix of the DB column name
       *        (eg \c carbonationtemp_c).  However, when something can be measured more than one way (eg by mass or by
       *        volume) then we need to store more info.  We still always use canonical units (eg kilograms for mass and
       *        liters for volume) but we store a human-readable string of what the units are (eg in \c unit column of
       *        the \c fermentable_in_recipe table) so that units are obvious to someone looking at the DB without
       *        having to delve into the C++ code.  Amongst other things, this can help with bug reports -- eg a user
       *        might be able to tell us that data in the DB is wrong even though s/he is not familiar with the C++
       *        code.)
       */
      extern UnitStringMapping const unitStringMapping;
   }
}

/**
 * \brief Convenience function to allow output of \c Measurement::Unit to \c QDebug or \c QTextStream stream etc
 */
template<class S>
S & operator<<(S & stream, Measurement::Unit const & unit) {
   stream << unit.getOutputForStream();
   return stream;
}
template<class S>
S & operator<<(S & stream, Measurement::Unit const * unit) {
   if (unit) {
      stream << *unit;
   } else {
      stream << "NULL";
   }
   return stream;
}

#endif