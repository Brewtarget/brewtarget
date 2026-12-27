/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * measurement/Measurement.cpp is part of Brewtarget, and is copyright the following authors 2010-2026:
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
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
#include "measurement/Measurement.h"

#include <cmath> // For std::isnan and std::isinf

#include <QDebug>
#include <QLocale>
#include <QMap>
#include <QString>

#include "calculations/Algorithms.h"
#include "Localization.h"
#include "config/PersistentSettings.h"
#include "measurement/PhysicalQuantity.h"
#include "measurement/UnitSystem.h"
#include "model/NamedEntity.h"
#include "model/Style.h" // For PropertyNames::Style::colorMin_srm, PropertyNames::Style::colorMax_srm
#include "utils/BtStringConst.h"
#include "utils/OptionalHelpers.h"
#include "utils/TypeLookup.h"

namespace {

   int constexpr fieldWidth = 0;
   char constexpr format = 'f';

   /**
    * \brief Stores the current \c Measurement::UnitSystem being used for \b input and \b display for each
    *        \c Measurement::PhysicalQuantity.  Note that we always convert to a standard ("canonical")
    *        \c Measurement::Unit (usually Metric/SI where that's an option) for storing in the DB.
    */
   QMap<Measurement::PhysicalQuantity, Measurement::UnitSystem const *> physicalQuantityToDisplayUnitSystem;

   /**
    * \brief Stores the optional default number of decimal places to use for each \c Measurement::PhysicalQuantity.
    *        Note that this is slightly different from \c physicalQuantityToDisplayUnitSystem, because, for historical
    *        reasons, we have a more complicated hierarchy of values.  The precedence, from top to bottom, is:
    *
    *           - Per-field user-specified number (if set)
    *           - Per-physical quantity user-specified number (if set)
    *           - Per-field default (if present)
    *           - Per-physical quantity default (which must always exist!)
    *
    *        We want to take care that the second and fourth items in this list do not get confused.  In particular, we
    *        never want to end up writing out the fourth item (ie global default) to the .conf file as though it were
    *        the second one (ie user preference).  This would silently override the per-field defaults (which are mostly
    *        sensible for metric system users).
    */
   QMap<Measurement::PhysicalQuantity,
        std::optional<Measurement::NumDecimalPlaces>> physicalQuantityToUserSpecifiedDecimalPlaces;

   /**
    * \brief See comment in \c measurement/Measurement.h for \c extractRawFromString
    */
   double parseNonNegative(QString const & input, bool * ok) {
      bool parsedOk = false;
      double const quantity = Measurement::Unit::splitAmountString(input, &parsedOk).first;
      if (quantity < 0.0) {
         qDebug() << Q_FUNC_INFO << "Negative number not valid:" << input;
         parsedOk = false;
      }
      if (ok) {
         *ok = parsedOk;
      }
      return parsedOk ? quantity : 0.0;
   }

}

//
// There isn't a generic version of this function, just the specialisations below
//
// Note that Qt conversion functions are generally not very accepting of extra characters.  Eg
// \c QString::toInt() will give 0 when parsing "12.34" as it barfs on the decimal point, whereas
// \c std::stoi() will give 12 on the same string input.  Nonetheless, we want to use Localization for decimal
// separators etc.  So, we always convert everything to double first and then, if needed, convert the double
// to an int / unsigned int, as this will give the behaviour we want.
//
template<typename T> [[nodiscard]] T Measurement::extractRawFromString([[maybe_unused]] QString const & input,
                                                                       [[maybe_unused]] bool * ok) {
   // This compile-time assert relies on the fact that no type has size 0
   static_assert(sizeof(T) == 0, "Only specializations of stringTo() can be used");
   return T{}; // We should never compile this line -- see static assert above -- but it keeps the linter quiet.
}
template<> [[nodiscard]] int          Measurement::extractRawFromString<int>         (QString const & input, bool * ok) { return static_cast<int         >(parseNonNegative(input, ok)); }
template<> [[nodiscard]] unsigned int Measurement::extractRawFromString<unsigned int>(QString const & input, bool * ok) { return static_cast<unsigned int>(parseNonNegative(input, ok)); }
template<> [[nodiscard]] double       Measurement::extractRawFromString<double>      (QString const & input, bool * ok) { return                           parseNonNegative(input, ok) ; }

[[nodiscard]] QVariant Measurement::extractRawFromString(QString const & input, TypeInfo const & typeInfo, bool * ok) {
   // Optional values are allowed to be blank
   if (typeInfo.isOptional() && Optional::isEmptyOrBlank(input)) {
      return Optional::makeNullOpt(typeInfo);
   }

   bool myOk = false;
   double const valueAsDouble = typeInfo.sanitiseInput(parseNonNegative(input, &myOk));
   if (ok) {
      *ok = myOk;
   }

   if (typeInfo.isOptional()) {
      // If we couldn't parse an optional value, we'll unset it.  I think this is better than setting it to 0 (which is
      // about the only, ah, option for non-optional values).
      if (!myOk) {
         return Optional::makeNullOpt(typeInfo);
      }

      // We do have something to return, so just make sure it's the right type
      if (typeInfo.typeIndex == TypeInfo::Index::Double     ) { return QVariant::fromValue<std::optional<double      >>(                          valueAsDouble ); }
      if (typeInfo.typeIndex == TypeInfo::Index::Int        ) { return QVariant::fromValue<std::optional<int         >>(static_cast<int         >(valueAsDouble)); }
      if (typeInfo.typeIndex == TypeInfo::Index::UnsignedInt) { return QVariant::fromValue<std::optional<unsigned int>>(static_cast<unsigned int>(valueAsDouble)); }
   } else {
      if (typeInfo.typeIndex == TypeInfo::Index::Double     ) { return QVariant::fromValue(                          valueAsDouble ); }
      if (typeInfo.typeIndex == TypeInfo::Index::Int        ) { return QVariant::fromValue(static_cast<int         >(valueAsDouble)); }
      if (typeInfo.typeIndex == TypeInfo::Index::UnsignedInt) { return QVariant::fromValue(static_cast<unsigned int>(valueAsDouble)); }
   }

   // It's a coding error if we reached here
   qCritical().noquote() <<
      Q_FUNC_INFO << "Unexpected type" << typeInfo << ".  Call stack:" << Logging::getStackTrace();
   Q_ASSERT(false);
   return QVariant{};
}


void Measurement::loadMeasurementDisplayPreferences() {
   for (auto const & ii : Measurement::physicalQuantityStringMapping) {
      auto const physicalQuantity = static_cast<Measurement::PhysicalQuantity>(ii.key);

      //
      // Load the previous stored setting for which UnitSystem we use for a particular physical quantity
      //
      BtStringConst const & unitSystemSettingName = Measurement::getSettingsNameUnitSystem(physicalQuantity);
      Measurement::UnitSystem const & defaultUnitSystem = Measurement::Unit::getCanonicalUnit(physicalQuantity).getUnitSystem();
      QString const unitSystemName = PersistentSettings::value_ck(unitSystemSettingName, defaultUnitSystem.uniqueName).toString();
      Measurement::UnitSystem const * unitSystem = Measurement::UnitSystem::getInstanceByUniqueName(unitSystemName);
      if (nullptr == unitSystem) {
         qWarning() <<
            Q_FUNC_INFO << "Unrecognised unit system," << unitSystemName << "for" << physicalQuantity <<
            ", defaulting to" << defaultUnitSystem.uniqueName << "(" <<
            Measurement::getDisplayName(defaultUnitSystem.systemOfMeasurement) << ")";
         unitSystem = &defaultUnitSystem;
      }
      Measurement::setDisplayUnitSystem(physicalQuantity, *unitSystem);

      //
      // Load the previous stored setting for how many decimal places to show for a particular physical quantity
      //
      std::optional<Measurement::NumDecimalPlaces> const numDecimalPlaces{
         NumDecimalPlaces::fromOptInt(
            PersistentSettings::value_ck<int>(Measurement::getSettingsNameDecimalPlaces(physicalQuantity),
                                              std::nullopt)
         )
      };
      Measurement::setUserSpecifiedDecimalPlaces(physicalQuantity, numDecimalPlaces);
   }
   return;
}

void Measurement::saveMeasurementDisplayPreferences() {
   for (auto const & ii : Measurement::physicalQuantityStringMapping) {
      auto const physicalQuantity = static_cast<Measurement::PhysicalQuantity>(ii.key);
      PersistentSettings::insert_ck(Measurement::getSettingsNameUnitSystem(physicalQuantity),
                                    Measurement::getDisplayUnitSystem(physicalQuantity).uniqueName);
      PersistentSettings::insert_ck(
         Measurement::getSettingsNameDecimalPlaces(physicalQuantity),
         Measurement::NumDecimalPlaces::toOptInt(Measurement::getUserSpecifiedDecimalPlaces(physicalQuantity))
      );
   }
   return;
}

void Measurement::setDisplayUnitSystem(Measurement::PhysicalQuantity const physicalQuantity,
                                       Measurement::UnitSystem const & unitSystem) {
   // It's a coding error if we try to store a UnitSystem against a PhysicalQuantity to which it does not relate!
   Q_ASSERT(physicalQuantity == unitSystem.getPhysicalQuantity());
   qDebug() << Q_FUNC_INFO << "Setting UnitSystem for" << physicalQuantity << "to" << unitSystem.uniqueName;
   physicalQuantityToDisplayUnitSystem.insert(physicalQuantity, &unitSystem);
   return;
}

void Measurement::setUserSpecifiedDecimalPlaces(Measurement::PhysicalQuantity const physicalQuantity,
                                                std::optional<Measurement::NumDecimalPlaces> const & numDecimalPlaces) {
   qDebug() << Q_FUNC_INFO << "Setting" << physicalQuantity << "decimal places to" << numDecimalPlaces;
   physicalQuantityToUserSpecifiedDecimalPlaces.insert(physicalQuantity, numDecimalPlaces);
   return;
}

Measurement::UnitSystem const & Measurement::getDisplayUnitSystem(Measurement::PhysicalQuantity physicalQuantity) {
   // It is a coding error if physicalQuantityToDisplayUnitSystem has not had data loaded into it by the time this
   // function is called.
   Q_ASSERT(!physicalQuantityToDisplayUnitSystem.isEmpty());

   Measurement::UnitSystem const * unitSystem = physicalQuantityToDisplayUnitSystem.value(physicalQuantity, nullptr);
   if (nullptr == unitSystem) {
      // This is a coding error
      qCritical() << Q_FUNC_INFO << "Unable to find display unit system for physical quantity" << physicalQuantity;
      Q_ASSERT(false);
   }
   return *unitSystem;
}

std::optional<Measurement::NumDecimalPlaces> Measurement::getUserSpecifiedDecimalPlaces(Measurement::PhysicalQuantity const physicalQuantity) {
   // Logic here is similar to getDisplayUnitSystem() above
   Q_ASSERT(!physicalQuantityToUserSpecifiedDecimalPlaces.isEmpty());
   if (!physicalQuantityToUserSpecifiedDecimalPlaces.contains(physicalQuantity)) {
      qCritical() << Q_FUNC_INFO << "Unable to find decimal places setting for physical quantity" << physicalQuantity;
      Q_ASSERT(false);
   }

   return physicalQuantityToUserSpecifiedDecimalPlaces.value(physicalQuantity);
}

[[nodiscard]] Measurement::NumDecimalPlaces Measurement::getNumDecimalPlaces(
   PhysicalQuantity const physicalQuantity,
   std::optional<NumDecimalPlaces> const userSpecifiedForField,
   std::optional<NumDecimalPlaces> const defaultForField
) {
   if (userSpecifiedForField) {
      return *userSpecifiedForField;
   }
   std::optional<NumDecimalPlaces> const userSpecifiedPerPhysicalQuantity{
      Measurement::getUserSpecifiedDecimalPlaces(physicalQuantity)
   };
   if (userSpecifiedPerPhysicalQuantity) {
      return *userSpecifiedPerPhysicalQuantity;
   }
   if (defaultForField) {
      return *defaultForField;
   }
   return Measurement::NumDecimalPlaces{Measurement::getUltimateDefaultDecimalPlaces(physicalQuantity)};
}

[[nodiscard]] Measurement::NumDecimalPlaces Measurement::getNumDecimalPlaces(
   NonPhysicalQuantity const nonPhysicalQuantity,
   std::optional<NumDecimalPlaces> const userSpecifiedForField,
   std::optional<NumDecimalPlaces> const defaultForField
) {
   if (userSpecifiedForField) {
      return *userSpecifiedForField;
   }
   if (defaultForField) {
      return *defaultForField;
   }
   // If there is no default for this type of quantity, fall back to 3, which used to be the default for everything
   return Measurement::NumDecimalPlaces{GetUltimateDefaultDecimalPlaces(nonPhysicalQuantity).value_or(3)};
}

QString Measurement::displayQuantity(double quantity, int precision) {
   return QString("%L1").arg(quantity, fieldWidth, format, precision);
}

QString Measurement::displayQuantity(double quantity, int precision, NonPhysicalQuantity const nonPhysicalQuantity) {
   QString text = Measurement::displayQuantity(quantity, precision);

   // For percentages, we'd like to show the % symbol after the number
   if (NonPhysicalQuantity::Percentage == nonPhysicalQuantity) {
      return text + " %";
   }

   //
   // For a plain number (eg a taste rating), the number of decimal places is a maximum rather than a fixed number:
   // with 2 decimal places, we want to show 41, 41.5 and 41.25 rather than 41.00, 41.50 and 41.25.  So we strip any
   // trailing zeroes after the decimal point, and the decimal point itself if nothing is left after it.  NB: We have
   // to use the same locale as QString::arg does for %L1 above, as some locales use a comma as the decimal point.
   //
   if (NonPhysicalQuantity::Dimensionless == nonPhysicalQuantity && precision > 0) {
      QLocale const locale;
      QString const decimalPoint = locale.decimalPoint();
      if (text.contains(decimalPoint)) {
         QString const zeroDigit = locale.zeroDigit();
         while (text.endsWith(zeroDigit)) {
            text.chop(zeroDigit.size());
         }
         if (text.endsWith(decimalPoint)) {
            text.chop(decimalPoint.size());
         }
      }
   }

   return text;
}

QString Measurement::displayAmount(Measurement::Amount const & amount,
                                   std::optional<int> const defaultFieldPrecision,
                                   std::optional<Measurement::SystemOfMeasurement      > const forcedSystemOfMeasurement,
                                   std::optional<Measurement::UnitSystem::RelativeScale> const forcedScale,
                                   std::optional<NumDecimalPlaces                      > const forcedFieldPrecision) {
   // Check for insane values.
   if (std::isnan(amount.quantity) || std::isinf(amount.quantity)) {
      return "-";
   }

   // If the caller told us (via forced system of measurement) what UnitSystem to use, use that, otherwise get whatever
   // one we're using generally for related physical property.
   PhysicalQuantity const physicalQuantity = amount.unit->getPhysicalQuantity();
   Measurement::UnitSystem const & displayUnitSystem =
      forcedSystemOfMeasurement ? UnitSystem::getInstance(*forcedSystemOfMeasurement, physicalQuantity) :
                                  Measurement::getDisplayUnitSystem(physicalQuantity);
   // Decimal places are a bit more complicated as, for historical reasons, there are per-field defaults.
   NumDecimalPlaces const precision = Measurement::getNumDecimalPlaces(physicalQuantity,
                                                                       forcedFieldPrecision,
                                                                       NumDecimalPlaces::fromOptInt(defaultFieldPrecision));

   return displayUnitSystem.displayAmount(amount, precision.value(), forcedScale);
}

double Measurement::quantityOfDisplayAmount(Measurement::Amount const & amount,
                                            std::optional<Measurement::SystemOfMeasurement      > const forcedSystemOfMeasurement,
                                            std::optional<Measurement::UnitSystem::RelativeScale> const forcedScale) {

   // Check for insane values.
   if (std::isnan(amount.quantity) || std::isinf(amount.quantity)) {
      return -1.0;
   }

   // If the caller told us (via forced system of measurement) what UnitSystem to use, use that, otherwise get whatever
   // one we're using generally for related physical property.
   PhysicalQuantity const physicalQuantity = amount.unit->getPhysicalQuantity();
   Measurement::UnitSystem const & displayUnitSystem =
      forcedSystemOfMeasurement ? UnitSystem::getInstance(*forcedSystemOfMeasurement, physicalQuantity) :
                                  Measurement::getDisplayUnitSystem(physicalQuantity);

   return displayUnitSystem.quantityOfDisplayAmount(amount, forcedScale);
}

void Measurement::getThicknessUnits(Unit const ** volumeUnit, Unit const ** weightUnit) {
   *volumeUnit = Measurement::getDisplayUnitSystem(Measurement::PhysicalQuantity::Volume).thicknessUnit();
   *weightUnit = Measurement::getDisplayUnitSystem(Measurement::PhysicalQuantity::Mass).thicknessUnit();
   return;
}

QString Measurement::displayThickness(double const thick_lkg, bool const showUnits) {
   int constexpr precision = 2;

   Measurement::Unit const * volUnit;
   Measurement::Unit const * weightUnit;
   Measurement::getThicknessUnits(&volUnit, &weightUnit);

   double const num = volUnit->fromCanonical(thick_lkg);
   double const den = weightUnit->fromCanonical(1.0);

   if (showUnits) {
      return QString("%L1 %2/%3").arg(num/den, fieldWidth, format, precision).arg(volUnit->getDisplayAbbreviation()).arg(weightUnit->getDisplayAbbreviation());
   }

   return QString("%L1").arg(num/den, fieldWidth, format, precision).arg(volUnit->getDisplayAbbreviation()).arg(weightUnit->getDisplayAbbreviation());
}

Measurement::Amount Measurement::qStringToSI(QString const & qstr,
                                             Measurement::PhysicalQuantity const physicalQuantity,
                                             std::optional<Measurement::SystemOfMeasurement> forcedSystemOfMeasurement,
                                             std::optional<Measurement::UnitSystem::RelativeScale> forcedScale,
                                             bool * ok) {
   // Commented out this log statement as it otherwise takes up a lot of log space
//   qDebug() <<
//      Q_FUNC_INFO << "Input" << qstr << "of" << physicalQuantity << "; forcedSystemOfMeasurement=" <<
//      forcedSystemOfMeasurement << "; forcedScale=" << forcedScale;

   //
   // If the caller told us that the SystemOfMeasurement and/or RelativeScale on the input (qstr) are "forced" then that
   // information can be used to interpret a case where no (valid) unit is supplied in the input (ie it's just a number
   // rather than number plus units) or where the supplied unit is ambiguous (eg US pints are different from Imperial
   // pints).  Otherwise, just otherwise get whatever UnitSystem we're using generally for related physical property.
   //
   Measurement::UnitSystem const & displayUnitSystem {
      forcedSystemOfMeasurement ? UnitSystem::getInstance(*forcedSystemOfMeasurement, physicalQuantity) :
                                  Measurement::getDisplayUnitSystem(physicalQuantity)
   };
   Measurement::Unit const * defaultUnit {
      forcedScale ? displayUnitSystem.scaleUnit(*forcedScale) : displayUnitSystem.unit()
   };
   // It's a coding error if defaultUnit is null, because it means previousScaleInfo.oldForcedScale was not valid for
   // oldUnitSystem.  However, we can recover.
   if (!defaultUnit) {
      qWarning() << Q_FUNC_INFO << "forcedScale invalid?" << forcedScale;
      defaultUnit = &Measurement::Unit::getCanonicalUnit(physicalQuantity);
   }

   return displayUnitSystem.qstringToSI(qstr, *defaultUnit, ok);
}