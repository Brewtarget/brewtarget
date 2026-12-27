/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * measurement/UnitSystem.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Jeff Bailey <skydvr38@verizon.net>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Rodrigo F Andreoli <rodrigoandriollo@gmail.com>
 *   • Théophane Martin <theophane.m@gmail.com>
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
#ifndef MEASUREMENT_UNITSYSTEM_H
#define MEASUREMENT_UNITSYSTEM_H
#pragma once

#include <memory> // For PImpl
#include <optional>

#include <QMap>
#include <QString>

#include "measurement/Amount.h"
#include "measurement/PhysicalQuantity.h"
#include "measurement/SystemOfMeasurement.h"

namespace Measurement {
   class Unit;

   /*!
    * \class UnitSystem
    *
    * \brief A unit system is a collection of related \c Units for a particular \c PhysicalQuantity.  It is (often) the
    *        subset of a system of measurement that relates to an individual physical quantity.
    *
    *        From Wikipedia: "A system of measurement is a collection of units of measurement and rules relating them to
    *        each other. ... Systems of measurement in use include the International System of Units (SI), the modern
    *        form of the metric system, the British imperial system, and the United States customary system."
    *
    *        We don't use systems of measurement directly for two reasons:
    *         - Some things we need to measure, such as diastatic power, color, or density aren't covered by some or all
    *           of the common systems of measurement
    *         - Users want to be able to mix-and-match (eg using US customary for volume but metric for temperature)
    *
    *        For each physical quantity (mass, volume, temperature) where we support more than one way of measuring it,
    *        we allow the user to choose a \c UnitSystem that corresponds to (and is named after) the system of
    *        measurement or scale they want to see things displayed in.  This will also determine the units we will
    *        assume for user input if none are specified.  (Thus if the user has chosen to show temperatures in
    *        Fahrenheit then we assume any temperature they input is in Fahrenheit unless they specify that it's in
    *        Celsius.)
    *
    *        Internally we store things in metric (usually, but not always, SI) units, and do the appropriate
    *        conversions for input/display on other scales.  Conversion is handled by \c Unit objects.
    *
    *        See also \c Measurement.
    */
   class UnitSystem {
   public:
      /**
       * \enum RelativeScale
       *
       * \brief For some types of quantity, a given system of measurement will have multiple units, so we need to be
       *        able to order these units by relative size, eg, for fluid volume:
       *           fluid teaspoon < tablespoon < cup < pint < quart < gallon   (in both Imperial and US Customary systems)
       *           milliliters < liters                                        (in Metric/SI system)
       *        We only worry about units we actually use/permit, thus we don't, for example, care about where minims,
       *        fluid drams, gills etc fit in on the imperial / US customary volume scales, as we don't support them.
       *
       *        NOTE: The names of these enums don't have any significance beyond a relative ordering.  We automatically
       *              assign things starting with with \c Smallest and then use as many of the subsequent entries as
       *              necessary.
       */
      enum class RelativeScale : uint8_t {
         ExtraSmall = 0,
         Small      = 1,
         Medium     = 2,
         Large      = 3,
         ExtraLarge = 4,
         Huge       = 5,
      };

      /*!
       * \brief Constructor
       *
       * \param type
       * \param defaultUnit is the default unit to use in this unit system.  It's what we assume if the user provides no
       *                    units, and it's what we use to show zero values.
       *                    TBD: It's not ideal to try to set this at the UnitSystem level because the correct "default"
       *                    depends on the field - eg whether we're measuring mash time (in minutes) or fermentation
       *                    time (in days).  It would be neat to have some sort of hint on display fields, though for
       *                    mass and volume fields, we'd have to find something that works for metric, imperial and US
       *                    customary.  Eg we might say pick the unit on the current display scale that's closest to
       *                    canonical unit X.
       * \param uniqueName
       * \param systemOfMeasurement
       * \param unitEntriesSmallestToLargest Will be empty if there is only one unit in this unit system
       * \param thickness Used only for volume and mass unit systems, otherwise will be null
       */
      UnitSystem(Measurement::PhysicalQuantity const physicalQuantity,
                 Measurement::Unit const * const defaultUnit,
                 char const * const uniqueName,
                 SystemOfMeasurement const systemOfMeasurement = Measurement::SystemOfMeasurement::UniversalStandard,
                 std::initializer_list<Measurement::Unit const *> unitEntriesSmallestToLargest = {},
                 Measurement::Unit const * const thickness = nullptr);

      ~UnitSystem();

      /**
       * \brief Test whether two \c UnitSystem references are the same.  (This is by no means a full test for equality,
       *        since we assume there is only one, constant, instance of each different \c UnitSystem.
       */
      bool operator==(UnitSystem const & other) const;

      /**
       * \brief The name that uniquely identifies this unit system.  This is not for display to the user, but rather so
       *        that we can save preferences via \c PersistentSettings.  It must be the \b same as the global variable
       *        in the \c UnitSystems namespace (because we rely on this in some places).
       */
      QString const uniqueName;

      /**
       * \brief The system of measurement to which this \c UnitSystem relates
       */
      SystemOfMeasurement const systemOfMeasurement;

      /*!
       * \brief Returns a string appropriately displaying 'amount' of type 'units' in this \c UnitSystem.  This string
       *        should also be recognised by \c qstringToSI()
       *
       * \param amount
       * \param precision  It's the caller's job to figure out which precision to use from per-field / per-physical
       *                   quantity defaults and user preferences.
       * \param forcedScale
       *
       * \return
       */
      [[nodiscard]] QString displayAmount(
         Measurement::Amount const & amount,
         int const precision,
         std::optional<Measurement::UnitSystem::RelativeScale> forcedScale = std::nullopt
      ) const;

      /*!
       * \brief Converts the supplied the appropriate unit and scale to an amount in this \c UnitSystem. Similar in
       *        nature to \c displayAmount(), but just returning raw doubles.
       *
       * \param amount The amount to convert
       * \param forcedScale  Optional: the scale of this \c UnitSystem to use for the output
       *
       * \return
       */
      double quantityOfDisplayAmount(Measurement::Amount const & amount,
                                     std::optional<Measurement::UnitSystem::RelativeScale> forcedScale = std::nullopt) const;

      /**
       * \brief Largest unit in this UnitSystem for which rounding amount to an integer changes the canonical quantity
       *        by less than tolerance.
       *
       *        A rounded value of 0 is rejected except in the smallest scale, so a tiny non-zero amount is not reported
       *        as 0 of the largest unit.  Zero itself is whole in every unit and uses the default scale.  If no scale
       *        is within \c tolerance, the smallest scale is returned so the caller can round there.
       *
       *        If this UnitSystem has only one unit, that unit is returned.
       *
       *        This is for callers that must write an integer, such as BeerJSON time.  Display at 0 decimal places
       *        rounds in the scale the boundaries already chose; it does not call this to switch to a finer unit.
       */
      Measurement::Unit const & largestUnitWhereWhole(Measurement::Amount const & amount,
                                                      double const tolerance = 0.0001) const;

      /*!
       * \brief Converts 'qstr' (consisting of a decimal amount, optionally followed by a unit string) to the
       *        appropriate Metric/SI amount under this UnitSystem.  This is typically for parsing user input.  Eg, if
       *        the user is entering an amount into a volume field that is configured for Imperial units and a default
       *        scale of \c UnitSystem::scaleExtraLarge, we want:
       *         • "3" to be interpreted as 3 imperial gallons, and converted to litres
       *         • "3 qt" to be interpreted as 3 imperial quarts, and converted to litres
       *         • "3l" or "3 l" to be interpreted as 3 litres
       *        This gives the user a lot of flexibility on inputting amounts, within the limitations ambiguity between
       *        US Customary and Imperial volumes (eg if the user enters "3 pints", then it's reasonable to assume US
       *        pints if the field is configured for US Customary volumes and Imperial pints if it's configured for
       *        Imperial volumes, but if the user enters "3 pints" in a field that's configured for metric/SI volumes
       *        then we can't know for certain whether Imperial or US pints were meant).
       *
       *        We also accept amounts in more than one unit, eg "1 lb 4 oz", "5 ft 3 in", "1h30".
       *
       *        If the units are not ones we recognise for this \c PhysicalQuantity, we treat the input as invalid,
       *        because we don't want to store the wrong amount.  (The exception is \c PhysicalQuantity::Count, where
       *        the user can say what is being counted, eg "3 packets".)  Negative amounts are only valid for
       *        temperature and gravity.
       *
       *        Where we can safely infer that the user meant something other than what they typed, we correct it, eg
       *        1018 or 18 for a specific gravity.  See \c Measurement::Unit::Sanitiser.
       *
       * \param qstr    The string to convert
       * \param defUnit The units to use to interpret the string if none are specified in the string (ie if it's just a
       *                number)
       * \param ok      If set, used to return \c true if we were able to get a valid amount from \c qstr and \c false
       *                otherwise (eg because it is blank, doesn't contain any digits, or has units we don't recognise)
       *
       * \return Input value parsed and converted to the canonical \c Unit of this \c UnitSystem.  If the input could
       *         not be parsed, it is treated as though it were "0".
       */
      Measurement::Amount qstringToSI(QString qstr, Unit const & defUnit, bool * ok = nullptr) const;

      /**
       * \brief returns all the \c UnitSystem::RelativeScale for this \c UnitSystem
       */
      QList<UnitSystem::RelativeScale> getRelativeScales() const;

      /*!
       * \brief Returns the \c Unit corresponding to \c scale in this \c UnitSystem
       */
      Unit const * scaleUnit(UnitSystem::RelativeScale scale) const;

      /**
       * \brief The inverse of \c scaleUnit
       *
       * \return \c std::nullopt if \c unit is not one of the units in which this \c UnitSystem displays things
       */
      std::optional<UnitSystem::RelativeScale> relativeScaleOf(Unit const & unit) const;

      /*!
       * \brief Returns the unit associated with thickness. If this unit system is US weight, it would return lb. If it
       *        were US volume, it would return quarts.
       *
       * \return \c nullptr if thickness does not apply to this unit system (eg a temperature system)
       */
      Unit const * thicknessUnit() const;

      /*!
       * \brief Returns the default unit to use in this system - eg minutes for time, pounds for US weight
       */
      Unit const * unit() const;

      /**
       * \brief Return the \c PhysicalQuantity which this \c UnitSystem measures
       */
      Measurement::PhysicalQuantity getPhysicalQuantity() const;

      /**
       * \brief Returns a pointer to the named \c UnitSystem.  This make it easy to store in \c PersistentSettings the
       *        user's choices about which \c UnitSystem to use for each \c PhysicalQuantity
       * \param name
       * \return \c null if no \c UnitSystem with the supplied name exists
       */
      static UnitSystem const * getInstanceByUniqueName(QString const & name);

      /**
       * \brief For the given \c SystemOfMeasurement (eg Metric) and \c PhysicalQuantity (eg Volume), returns the
       *        appropriate \c UnitSystem (eg volume_Metric).  HOWEVER, if there is no match and the supplied
       *        \c PhysicalQuantity only has one \c UnitSystem, then return that.  (This allows
       *        \c ChoiceOfPhysicalQuantity::Mass_Volume_Count to work for the \c Count case.  For Mass and Volume, we
       *        allow Imperial / UsCustomary / Metric systems of measurement, but it would be madness to have Metric,
       *        Imperial, etc versions of Count.  So it's better to do some special case handling here.
       */
      static UnitSystem const & getInstance(SystemOfMeasurement const systemOfMeasurement,
                                            PhysicalQuantity const physicalQuantity);

      /**
       * \brief Returns a list of all the \c UnitSystem instances that relate to a particular \c PhysicalQuantity
       */
      static QList<UnitSystem const *> getUnitSystems(Measurement::PhysicalQuantity const physicalQuantity);

      /**
       * \brief Returns the name of a \c RelativeScale for logging.  This should \b not be used for serialisation, because
       *        which unit a \c RelativeScale refers to will change if we add a unit to (the middle of) a \c UnitSystem.
       *        Use \c Units::unitStringMapping instead.
       */
      static QString getUniqueName(Measurement::UnitSystem::RelativeScale relativeScale);

   private:
      // Private implementation details - see https://herbsutter.com/gotw/_100/
      class impl;
      std::unique_ptr<impl> pimpl;

      //! No copy constructor, as never want anyone, not even our friends, to make copies of a singleton
      UnitSystem(UnitSystem const&) = delete;
      //! No assignment operator , as never want anyone, not even our friends, to make copies of a singleton.
      UnitSystem& operator=(UnitSystem const&) = delete;
      //! No move constructor
      UnitSystem(UnitSystem &&) = delete;
      //! No move assignment
      UnitSystem & operator=(UnitSystem &&) = delete;
   };

   namespace UnitSystems {
      // Note, per https://en.wikipedia.org/wiki/United_States_customary_units#Mass_and_weight, that "For the pound and
      // smaller units, the US customary system and the British imperial system are identical.  However, they differ
      // when dealing with units larger than the pound."
      extern UnitSystem const mass_Imperial;
      extern UnitSystem const mass_UsCustomary;
      extern UnitSystem const mass_Metric;

      extern UnitSystem const volume_Imperial;
      extern UnitSystem const volume_UsCustomary;
      extern UnitSystem const volume_Metric;

      // For length, at the scales we care about (feet and inches), the US customary and the British imperial system are
      // identical.  Rather than have two sorts of inches (eg inches and imperial_inches), we'll just pick one.  Non-
      // metric units are more entrenched in the US than anywhere else, so we'll go with US customary.  If we change our
      // minds, we can always add imperial_inches later.
      extern UnitSystem const length_UsCustomary;
      extern UnitSystem const length_Metric;

      extern UnitSystem const count_NumberOf;

      extern UnitSystem const temperature_MetricIsCelsius;
      extern UnitSystem const temperature_UsCustomaryIsFahrenheit;

      extern UnitSystem const time_CoordinatedUniversalTime;

      extern UnitSystem const color_StandardReferenceMethod;
      extern UnitSystem const color_EuropeanBreweryConvention;
      extern UnitSystem const color_Lovibond;

      extern UnitSystem const density_SpecificGravity;
      extern UnitSystem const density_GravityPoints;
      extern UnitSystem const density_Plato;
      extern UnitSystem const density_Brix;

      extern UnitSystem const diastaticPower_Lintner;
      extern UnitSystem const diastaticPower_WindischKolbach;

      // Note that we break the capitalisation rules here as "pH" is more readable than "PH", "Ph" or
      // "PotentialOfHydrogen"!
      extern UnitSystem const acidity_pH;

      // In theory, there are two sets of units for bitterness: International Bitterness Units (IBUs) and European
      // Bitterness Units (EBUs).  In practice they are both the same measure of iso-alpha acids in the beer (rather
      // than perceived bitterness), and the only difference is the exact process of doing the measurements.  So, like
      // a lot of other brewing software, we just use IBUs.
      extern UnitSystem const bitterness_InternationalBitternessUnits;

      extern UnitSystem const carbonation_Volumes;
      extern UnitSystem const carbonation_MassPerVolume;

      // See comment in measurement/PhysicalQuantity.h for why we combine "mass concentration" and "mass fraction" into
      // one grouping.
      extern UnitSystem const massFractionOrConc_Brewing;

      // This is one of the few places we need to pay attention that there is more than one metric system -- see
      // comments in measurement/SystemOfMeasurement.h
      extern UnitSystem const viscosity_Metric;
      extern UnitSystem const viscosity_MetricAlternate;

      // As explained in measurement/Unit.h, our canonical unit system for specific heat capacity is calories per ...
      // rather than joules per ...
      extern UnitSystem const specificHeatCapacity_Calories;
      extern UnitSystem const specificHeatCapacity_Joules  ;
      extern UnitSystem const specificHeatCapacity_Btus    ;

      extern UnitSystem const heatCapacity_Kilocalories;
      extern UnitSystem const heatCapacity_Joules      ;
      extern UnitSystem const heatCapacity_Btus        ;

      extern UnitSystem const volumePerMass_Metric     ;
      extern UnitSystem const volumePerMass_UsCustomary;

      //
      // The choice the user makes here is really one of serving size, which tracks the volume system they use.  The
      // energy side is (almost) always kilocalories, aka "food Calories".
      //
      // Strictly speaking, what we call energyPerVolume_Metric is only metric on the volume side, and it is
      // energyPerVolume_MetricAlternate that is truly metric on both sides.  OTOH, the former is more of a day-to-day
      // set of measures.
      //
      extern UnitSystem const energyPerVolume_Metric         ; // kcal/25cl, kcal/33cl, kcal/50cl, kcal/l
      extern UnitSystem const energyPerVolume_UsCustomary    ; // kcal/12floz, kcal/pt (US pint)
      extern UnitSystem const energyPerVolume_Imperial       ; // kcal/ipt (UK pint, 568 ml)
      extern UnitSystem const energyPerVolume_MetricAlternate; // kJ/100ml
   }
}

/**
 * \brief Convenience function to allow output of \c Measurement::UnitSystem to \c QDebug or \c QTextStream stream etc
 */
template<class S>
S & operator<<(S & stream, Measurement::UnitSystem const & unitSystem);

/**
 * \brief Convenience function to allow output of \c Measurement::UnitSystem to \c QDebug or \c QTextStream stream etc
 */
template<class S>
S & operator<<(S & stream, Measurement::UnitSystem const * unitSystem);

/**
 * \brief Convenience function to allow output of \c Measurement::UnitSystem::RelativeScale to \c QDebug or
 *        \c QTextStream stream etc
 */
template<class S>
S & operator<<(S & stream, Measurement::UnitSystem::RelativeScale const relativeScale);

#endif