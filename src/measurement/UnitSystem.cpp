/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * measurement/UnitSystem.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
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
#include "measurement/UnitSystem.h"

#include <cmath>
#include <optional>
#include <tuple>

#include <QApplication>
#include <QDebug>

#include "Localization.h"
#include "measurement/Unit.h"
#include "utils/EnumStringMapping.h"

namespace {
   /**
    * \brief This is just a small function to create a QMap from an ordered list.  TODO We should probably get rid of
    *        the whole map and just replace it with a vector, but that needs a bit more refactoring.
    */
   QMap<Measurement::UnitSystem::RelativeScale, Measurement::Unit const *> makeScaleToUnit(std::initializer_list<Measurement::Unit const *> unitEntriesSmallestToLargest) {
      QMap<Measurement::UnitSystem::RelativeScale, Measurement::Unit const *> scaleToUnit;
      uint8_t index = 0;
      for (Measurement::Unit const * unitEntry : unitEntriesSmallestToLargest) {
         scaleToUnit.insert(static_cast<Measurement::UnitSystem::RelativeScale>(index++), unitEntry);
      }
      return scaleToUnit;
   }

   int const fieldWidth = 0;
   char const format = 'f';
   int const defaultPrecision = 3;

   QMultiMap<Measurement::PhysicalQuantity, Measurement::UnitSystem const *> physicalQuantityToUnitSystems;

   // Used by UnitSystem::getInstanceByName()
   QMap<QString, Measurement::UnitSystem const *> nameToUnitSystem;

   // .:TBD:. See if we can eliminate all this and get compile-time checking benefits
   //
   // We sometimes want to be able to access RelativeScale enum values via a string name (eg in log messages) so it's
   // useful to be able to map between them.  There is some functionality built in to Qt to do this via
   // QMetaEnum, but this is at the cost of inheriting from QObject, which seems overkill here.  Alternatively, we could
   // use Magic Enum C++ -- see https://github.com/Neargye/magic_enum -- at the cost of having to convert between
   // std::string and QString.  For the moment, this more manual approach seems appropriate to the scale of what we
   // need.
   EnumStringMapping const relativeScaleToName {
      {Measurement::UnitSystem::RelativeScale::ExtraSmall, "scaleExtraSmall"},
      {Measurement::UnitSystem::RelativeScale::Small     , "scaleSmall"     },
      {Measurement::UnitSystem::RelativeScale::Medium    , "scaleMedium"    },
      {Measurement::UnitSystem::RelativeScale::Large     , "scaleLarge"     },
      {Measurement::UnitSystem::RelativeScale::ExtraLarge, "scaleExtraLarge"},
      {Measurement::UnitSystem::RelativeScale::Huge      , "scaleHuge"      },

   };
}

// This private implementation class holds all private non-virtual members of UnitSystem
class Measurement::UnitSystem::impl {
public:
   /**
    * Constructor
    */
   impl(Measurement::UnitSystem & self,
        Measurement::PhysicalQuantity const physicalQuantity,
        Measurement::Unit const * const thickness,
        Measurement::Unit const * const defaultUnit,
        std::initializer_list<Measurement::Unit const *> unitEntriesSmallestToLargest) :
      self            {self},
      physicalQuantity{physicalQuantity},
      thickness       {thickness},
      defaultUnit     {defaultUnit},
      scaleToUnit     {makeScaleToUnit(unitEntriesSmallestToLargest)} {
      return;
   }

   /**
    * Destructor
    */
   ~impl() = default;

   /**
    * \brief Maps from a Measurement::UnitSystem::RelativeScale to a concrete Unit - eg in the US weight UnitSystem,
    *        Measurement::Unit::scaleExtraSmall maps to Measurement::Units::ounces and Measurement::Unit::scaleSmall
    *        maps to Measurement::Units::pounds
    */
   Unit const * getUnitForRelativeScale(Measurement::UnitSystem::RelativeScale const relativeScale) const {
      return this->scaleToUnit.value(relativeScale, nullptr);
   }

   /**
    * \brief This does the work for \c qstringToSI.  Parameters are the same.
    *
    * \return Quantity in canonical units, or \c std::nullopt if the input isn't valid
    */
   std::optional<double> parseToSI(QString const & input, Measurement::Unit const & defUnit) const {
      bool ok = false;
      auto [quantity, remainder] = Measurement::Unit::splitAmountString(input, &ok);
      if (!ok) {
         return std::nullopt;
      }

      Measurement::Unit const * unit = &defUnit;
      if (!Measurement::Unit::isBlankName(remainder)) {
         //
         // Look first in this unit system. If you can't find it here, find it globally. I *think* this finally has all
         // the weird magic right. If the field is marked as "Imperial" and you enter "3 qt" you get 3 imperial qts, 3.6
         // US qts, 3.41L. If you enter 3L, you get 2.64 imperial qts, 3.17 US qt. If you mean 3 US qt, you are SOL
         // unless you mark the field as US Customary.
         //
         // This is because Unit::splitUnitName() will, by preference, match to a unit in the current UnitSystem if
         // possible.  If not, it will match to a unit in another UnitSystem for the same PhysicalQuantity.  If there
         // are no matches that way, it will return nullptr;
         //
         auto const [namedUnit, afterUnit] = Measurement::Unit::splitUnitName(remainder, this->self);
         if (namedUnit) {
            unit = namedUnit;
            remainder = afterUnit;
         } else if (this->physicalQuantity == Measurement::PhysicalQuantity::Count &&
                    !Measurement::Unit::startsWithAnyUnitName(remainder)) {
            // When we're counting things, the user can say what the things are, eg "3 packets" or "2 sticks"
            remainder.clear();
         } else {
            //
            // We don't want to assume the default unit here, otherwise, eg, "10 grains" in a field that shows kilograms
            // would become 10 kg.
            //
            qDebug() << Q_FUNC_INFO << this->self.uniqueName << ": Unit not recognised in" << input;
            return std::nullopt;
         }
      } else {
         remainder.clear();
      }

      // Correct any obvious mistakes, eg 1023 for a specific gravity
      if (auto const sanitisedQuantity = unit->sanitise(quantity)) {
         quantity = *sanitisedQuantity;
      } else {
         qDebug() << Q_FUNC_INFO << this->self.uniqueName << ": Amount not valid:" << input;
         return std::nullopt;
      }

      double siQuantity = unit->toCanonical(quantity).quantity;

      //
      // Negative numbers only make sense for temperature and, for well-attenuated beers, degrees Plato, degrees Brix or
      // gravity points.  In the latter cases, the canonical amount (specific gravity) is still positive.
      //
      if (quantity < 0.0 &&
          this->physicalQuantity != Measurement::PhysicalQuantity::Temperature &&
          !(this->physicalQuantity == Measurement::PhysicalQuantity::Gravity && siQuantity > 0.0)) {
         qDebug() << Q_FUNC_INFO << this->self.uniqueName << ": Negative amount not valid:" << input;
         return std::nullopt;
      }

      //
      // The rest of the text might be more of the same amount, eg "1 lb 4 oz".  We insist on each unit being smaller
      // than the previous one, and we only do this for things where it makes sense to add amounts together.
      // (Otherwise, we ignore the rest of the text, eg in "5 kg of malt".)
      //
      while (true) {
         auto const nextNumber = Localization::findNumber(remainder);
         if (!nextNumber || nextNumber->start != 0 || nextNumber->value < 0.0) {
            return siQuantity;
         }

         bool const isAdditive = this->physicalQuantity == Measurement::PhysicalQuantity::Mass   ||
                                 this->physicalQuantity == Measurement::PhysicalQuantity::Volume ||
                                 this->physicalQuantity == Measurement::PhysicalQuantity::Length ||
                                 this->physicalQuantity == Measurement::PhysicalQuantity::Time;
         QString const afterNumber = remainder.mid(nextNumber->end).trimmed();
         Measurement::Unit const * nextUnit = nullptr;
         if (!Measurement::Unit::isBlankName(afterNumber)) {
            std::tie(nextUnit, remainder) = Measurement::Unit::splitUnitName(afterNumber, this->self);
         } else if (unit == &Measurement::Units::hours) {
            // The one case where we don't need a unit is minutes after hours, eg "1h30"
            nextUnit = &Measurement::Units::minutes;
            remainder.clear();
         }
         if (!isAdditive || !nextUnit || nextUnit->toCanonical(1.0).quantity >= unit->toCanonical(1.0).quantity) {
            qDebug() << Q_FUNC_INFO << this->self.uniqueName << ": Unable to make sense of all of" << input;
            return std::nullopt;
         }
         siQuantity += nextUnit->toCanonical(nextNumber->value).quantity;
         unit = nextUnit;
      }
   }

   /**
    * \brief This does most of the work for displayAmount() and quantityOfDisplayAmount()
    *
    *        Note that decimal places are handled higher up the call chain.
    *
    * \param amount the amount to display
    * \param forcedScale  if specified, the \c RelativeScale from this \c UnitSystem to use for displaying
    *
    * \return A pair consisting of a quantity (eg 1.23) and a displayable abbreviation of the units of that quantity (eg
    *         "gal")
    */
   std::pair<double, QString> displayableAmount(Measurement::Amount const & amount,
                                                std::optional<Measurement::UnitSystem::RelativeScale> const forcedScale) const {
      // Special cases
      if (amount.unit->getPhysicalQuantity() != this->physicalQuantity) {
         return std::pair(amount.quantity, "");
      }

      auto siAmount = amount.unit->toCanonical(amount.quantity);

      // If there is only one unit in this unit system, then the scale to unit mapping will be empty as there's nothing
      // to choose from
      if (this->scaleToUnit.size() == 0) {
         return std::pair(this->defaultUnit->fromCanonical(siAmount.quantity), this->defaultUnit->getDisplayAbbreviation());
      }

      // Conversely, if we have a non-empty mapping then it's a coding error if it only has one entry!
      Q_ASSERT(this->scaleToUnit.size() >  1);

      // Short circuit if a specific scale is requested
      if (forcedScale) {
         // It's a coding error to specify a forced scale that is not in the UnitSystem
         Q_ASSERT(this->scaleToUnit.contains(*forcedScale));
         Measurement::Unit const * bb = this->scaleToUnit.value(*forcedScale);
         return std::pair(bb->fromCanonical(siAmount.quantity), bb->getDisplayAbbreviation());
      }

      //
      // The final special case is specialy handling of zero values.  If a value is zero (or so close to zero as makes
      // no difference) then we prefer to use the default units for the scale rather than the smallest that will fit.
      // Eg, for time, we would prefer to write "0 min" rather than "0 s".  Per the comment in the header file, we'd
      // ultimately like to have a per-field hint so that, eg, we show "0 min" for mash & boil times but "0 days" for
      // fermentation times.
      //
      if (qFuzzyIsNull(siAmount.quantity)) {
         return std::pair(this->defaultUnit->fromCanonical(siAmount.quantity), this->defaultUnit->getDisplayAbbreviation());
      }

      // Search for the smallest measure in this system that's not too big to show the supplied value
      // QMap guarantees that we iterate in the order of its keys, thus here we'll loop from smallest to largest scale
      // (e.g., mg, g, kg).
      Measurement::Unit const * last  = nullptr;
      for (auto it : this->scaleToUnit) {
         if (last) {
            if (qAbs(siAmount.quantity) < it->toCanonical(it->boundary()).quantity) {
               // Stop looping, as we've found a unit that's too big to use (so we'll return the last one, ie the one
               // smaller, below).
               break;
            }

            if (qFuzzyCompare(last->fromCanonical(siAmount.quantity), it->fromCanonical(siAmount.quantity))) {
               // Stop looping, as the current unit is essentially the same as the previous one.  This is rare, but
               // eg happens in massFractionOrConc_Brewing where we have Measurement::Units::partsPerMillionMass and
               // Measurement::Units::milligramsPerLiter which are (for our purposes) the same.  Breaking out here means
               // we use the former of the two when it would otherwise be a tie, and sticks with the general principle
               // of not preferring something "later" in the list if it's not a better match.
               break;
            }
         }
         last = it;
      }

      // It is a programming error if the map was empty (ie we didn't go through the loop at all)
      return std::pair(last->fromCanonical(siAmount.quantity), last->getDisplayAbbreviation());
   }

   //============================================ Member variables for impl ============================================
   Measurement::UnitSystem & self;
   Measurement::PhysicalQuantity const physicalQuantity;
   Measurement::Unit const * const thickness;
   Measurement::Unit const * const defaultUnit;

   QMap<Measurement::UnitSystem::RelativeScale, Measurement::Unit const *> const scaleToUnit;
};

Measurement::UnitSystem::UnitSystem(Measurement::PhysicalQuantity const physicalQuantity,
                                    Measurement::Unit const * const defaultUnit,
                                    char const * const uniqueName,
                                    SystemOfMeasurement const systemOfMeasurement,
                                    std::initializer_list<Measurement::Unit const *> unitEntriesSmallestToLargest,
                                    Measurement::Unit const * const thickness) :
   uniqueName{uniqueName},
   systemOfMeasurement{systemOfMeasurement},
   pimpl{std::make_unique<impl>(*this,
                                physicalQuantity,
                                thickness,
                                defaultUnit,
                                unitEntriesSmallestToLargest)} {
   // We assert that no other UnitSystem has the same name as this one
   Q_ASSERT(!nameToUnitSystem.contains(uniqueName));
   nameToUnitSystem.insert(uniqueName, this);
   // Conversely, it is more often than not the case that there will be more than one UnitSystem per PhysicalQuantity
   physicalQuantityToUnitSystems.insert(physicalQuantity, this);
   return;
}

Measurement::UnitSystem::~UnitSystem() = default;

bool Measurement::UnitSystem::operator==(UnitSystem const & other) const {
   // Since we're not intending to create multiple instances of any given UnitSystem, it should be enough to check
   // the addresses are equal, but, as belt-and-braces, we'll check the names are equal as a fall-back.
   return (this == &other || this->uniqueName == other.uniqueName);
}

Measurement::Amount Measurement::UnitSystem::qstringToSI(QString qstr, Unit const & defUnit, bool * ok) const {
   std::optional<double> const siQuantity = this->pimpl->parseToSI(qstr, defUnit);
   if (ok) {
      *ok = siQuantity.has_value();
   }
   if (!siQuantity) {
      qDebug() << Q_FUNC_INFO << this->uniqueName << ": Unable to parse" << qstr;
      return defUnit.toCanonical(0.0);
   }
   return Measurement::Amount{*siQuantity, defUnit.getCanonical()};
}

[[nodiscard]] QString Measurement::UnitSystem::displayAmount(
   Measurement::Amount const & amount,
   int precision,
   std::optional<Measurement::UnitSystem::RelativeScale> const forcedScale
) const {
   auto const [quantity, abbreviation] = this->pimpl->displayableAmount(amount, forcedScale);
   if (abbreviation.isEmpty()) {
      return QString("%L1").arg(this->quantityOfDisplayAmount(Measurement::Amount{quantity, *amount.unit}, forcedScale),
                                fieldWidth,
                                format,
                                precision);
   }

   return QString("%L1 %2").arg(quantity, fieldWidth, format, precision).arg(abbreviation);
}

double Measurement::UnitSystem::quantityOfDisplayAmount(
   Measurement::Amount const & amount,
   std::optional<Measurement::UnitSystem::RelativeScale> const forcedScale
) const {
   // Essentially we're just returning the numeric part of the displayable amount
   return this->pimpl->displayableAmount(amount, forcedScale).first;
}

Measurement::Unit const & Measurement::UnitSystem::largestUnitWhereWhole(Measurement::Amount const & amount,
                                                                         double const tolerance) const {
   // It's a coding error to call this without a unit, or with an amount of a different physical quantity
   Q_ASSERT(amount.unit);
   Q_ASSERT(amount.unit->getPhysicalQuantity() == this->getPhysicalQuantity());

   // If there is only one unit in this unit system, then the scale to unit mapping will be empty as there's nothing
   // to choose from.
   if (this->pimpl->scaleToUnit.isEmpty()) {
      return *this->pimpl->defaultUnit;
   }

   double const canonicalQuantity = amount.unit->toCanonical(amount.quantity).quantity;

   // Zero is whole in every unit, so use the default one, to give "0 min" rather than "0 weeks"
   if (qFuzzyIsNull(canonicalQuantity)) {
      return *this->pimpl->defaultUnit;
   }

   //
   // scaleToUnit is ordered by RelativeScale, ie smallest unit first, so we go through it backwards to try the largest
   // unit first.  A rounded value of 0 is only acceptable in the smallest unit -- otherwise a tiny non-zero amount
   // would come out as "0 weeks".  If no unit is within tolerance, we fall through to the smallest unit, where the
   // caller rounds (eg to the nearest second for time).
   //
   auto const & scaleToUnit = this->pimpl->scaleToUnit;
   for (auto ii = scaleToUnit.cend(); --ii != scaleToUnit.cbegin(); ) {
      Measurement::Unit const * const unit = ii.value();
      double const rounded = std::round(unit->fromCanonical(canonicalQuantity));
      if (rounded != 0.0 && std::abs(unit->toCanonical(rounded).quantity - canonicalQuantity) < tolerance) {
         return *unit;
      }
   }
   return *scaleToUnit.first();
}

QList<Measurement::UnitSystem::RelativeScale> Measurement::UnitSystem::getRelativeScales() const {
   return this->pimpl->scaleToUnit.keys();;
}

Measurement::Unit const * Measurement::UnitSystem::scaleUnit(Measurement::UnitSystem::RelativeScale scale) const {
   return this->pimpl->getUnitForRelativeScale(scale);
}

std::optional<Measurement::UnitSystem::RelativeScale> Measurement::UnitSystem::relativeScaleOf(Measurement::Unit const & unit) const {
   for (auto const & [relativeScale, scaleUnit] : this->pimpl->scaleToUnit.asKeyValueRange()) {
      if (scaleUnit == &unit) {
         return relativeScale;
      }
   }
   return std::nullopt;
}

Measurement::Unit const * Measurement::UnitSystem::thicknessUnit() const {
   return this->pimpl->thickness;
}

Measurement::Unit const * Measurement::UnitSystem::unit() const {
   return this->pimpl->defaultUnit;
}

Measurement::PhysicalQuantity Measurement::UnitSystem::getPhysicalQuantity() const {
   return this->pimpl->physicalQuantity;
}

Measurement::UnitSystem const * Measurement::UnitSystem::getInstanceByUniqueName(QString const & uniqueName) {
   return nameToUnitSystem.value(uniqueName, nullptr);
}

Measurement::UnitSystem const & Measurement::UnitSystem::getInstance(SystemOfMeasurement const systemOfMeasurement,
                                                                     PhysicalQuantity const physicalQuantity) {
   auto systemsForThisPhysicalQuantity = Measurement::UnitSystem::getUnitSystems(physicalQuantity);

   // Per the comment in the header, if there is _only_ one UnitSystem for the given PhysicalQuantity then we return
   // that, without trying to match SystemOfMeasurement.
   if (systemsForThisPhysicalQuantity.size() == 1) {
      return **systemsForThisPhysicalQuantity.begin();
   }

   auto result = std::find_if(
      systemsForThisPhysicalQuantity.begin(),
      systemsForThisPhysicalQuantity.end(),
      [systemOfMeasurement](Measurement::UnitSystem const * unitSystem) {
         return unitSystem->systemOfMeasurement == systemOfMeasurement;
      }
   );

   if (systemsForThisPhysicalQuantity.end() == result) {
      // At this point, it's a coding error if we didn't find a match
      qCritical() <<
         Q_FUNC_INFO << "Unable to find a UnitSystem for SystemOfMeasurement" <<
         Measurement::getDisplayName(systemOfMeasurement) << "and PhysicalQuantity" <<
         Measurement::physicalQuantityStringMapping[physicalQuantity] << "(Searched" <<
         systemsForThisPhysicalQuantity.size() << "option(s).)";
      qCritical().noquote() << Q_FUNC_INFO << "Stacktrace:" << Logging::getStackTrace();
      Q_ASSERT(false); // Stop here on a debug build
   }

   return **result;
}

QList<Measurement::UnitSystem const *> Measurement::UnitSystem::getUnitSystems(Measurement::PhysicalQuantity const physicalQuantity) {
   return physicalQuantityToUnitSystems.values(physicalQuantity);
}

QString Measurement::UnitSystem::getUniqueName(Measurement::UnitSystem::RelativeScale relativeScale) {
   // It's a coding error if we define a name for a RelativeScale (in which case EnumStringMapping::enumToValue will
   // log an error and throw an exception).
   return relativeScaleToName[relativeScale];
}

template<class S>
S & operator<<(S & stream, Measurement::UnitSystem const & unitSystem) {
   stream << unitSystem.uniqueName;
   return stream;
}

template<class S>
S & operator<<(S & stream, Measurement::UnitSystem const * unitSystem) {
   if (unitSystem) {
      stream << *unitSystem;
   } else {
      stream << "NULL";
   }
   return stream;
}

template<class S>
S & operator<<(S & stream, Measurement::UnitSystem::RelativeScale const relativeScale) {
   stream << Measurement::UnitSystem::getUniqueName(relativeScale);
   return stream;
}

//
// Instantiate the above template functions for the types that are going to use them
// (This is all just a trick to allow the template definition to be here in the .cpp file and not in the header.)
//
template QDebug &      operator<<(QDebug &      stream, Measurement::UnitSystem const & unitSystem);
template QTextStream & operator<<(QTextStream & stream, Measurement::UnitSystem const & unitSystem);
template QDebug &      operator<<(QDebug &      stream, Measurement::UnitSystem const * unitSystem);
template QTextStream & operator<<(QTextStream & stream, Measurement::UnitSystem const * unitSystem);
template QDebug &      operator<<(QDebug &      stream, Measurement::UnitSystem::RelativeScale const relativeScale);
template QTextStream & operator<<(QTextStream & stream, Measurement::UnitSystem::RelativeScale const relativeScale);


//---------------------------------------------------------------------------------------------------------------------
//
// This is where we actually define all the different unit systems
//
//---------------------------------------------------------------------------------------------------------------------
namespace Measurement::UnitSystems {
   //
   // NB: For the mass_Xxxx and volume_Xxxx unit systems, to make PhysicalQuantity::ChoiceOfPhysicalQuantity work, we
   //     rely on them sharing systemOfMeasurement (Imperial, UsCustomary or Metric).  However, this trick can't work
   //     with PhysicalQuantity::Count, so there is special handling for that.
   //
   UnitSystem const mass_Metric{PhysicalQuantity::Mass,
                                &Measurement::Units::kilograms,
                                "mass_Metric",
                                Measurement::SystemOfMeasurement::Metric,
                                {&Measurement::Units::milligrams,
                                 &Measurement::Units::grams     ,
                                 &Measurement::Units::kilograms },
                                &Measurement::Units::kilograms};

   UnitSystem const mass_UsCustomary{PhysicalQuantity::Mass,
                                     &Measurement::Units::pounds,
                                     "mass_UsCustomary",
                                     Measurement::SystemOfMeasurement::UsCustomary,
                                     {&Measurement::Units::ounces,
                                      &Measurement::Units::pounds},
                                     &Measurement::Units::pounds};

   UnitSystem const mass_Imperial{PhysicalQuantity::Mass,
                                  &Measurement::Units::imperial_pounds,
                                  "mass_Imperial",
                                  Measurement::SystemOfMeasurement::Imperial,
                                  {&Measurement::Units::imperial_ounces,
                                   &Measurement::Units::imperial_pounds},
                                  &Measurement::Units::imperial_pounds};

   UnitSystem const volume_Metric{PhysicalQuantity::Volume,
                                  &Measurement::Units::liters,
                                  "volume_Metric",
                                  Measurement::SystemOfMeasurement::Metric,
                                  {&Measurement::Units::milliliters,
                                   &Measurement::Units::liters     },
                                  &Measurement::Units::liters};

   UnitSystem const volume_UsCustomary{PhysicalQuantity::Volume,
                                       &Measurement::Units::us_gallons,
                                       "volume_UsCustomary",
                                       Measurement::SystemOfMeasurement::UsCustomary,
                                       {&Measurement::Units::us_teaspoons  ,
                                        &Measurement::Units::us_tablespoons,
                                        &Measurement::Units::us_cups       ,
                                        &Measurement::Units::us_quarts     ,
                                        &Measurement::Units::us_gallons    ,
                                        &Measurement::Units::us_barrels    },
                                       &Measurement::Units::us_quarts};

   UnitSystem const volume_Imperial{PhysicalQuantity::Volume,
                                    &Measurement::Units::imperial_gallons,
                                    "volume_Imperial",
                                    Measurement::SystemOfMeasurement::Imperial,
                                    {&Measurement::Units::imperial_teaspoons  ,
                                     &Measurement::Units::imperial_tablespoons,
                                     &Measurement::Units::imperial_cups       ,
                                     &Measurement::Units::imperial_quarts     ,
                                     &Measurement::Units::imperial_gallons    ,
                                     &Measurement::Units::imperial_barrels    },
                                    &Measurement::Units::imperial_quarts};

   UnitSystem const length_Metric{PhysicalQuantity::Length,
                                  &Measurement::Units::centimeters,
                                  "length_Metric"     ,
                                  Measurement::SystemOfMeasurement::Metric,
                                  {&Measurement::Units::millimeters,
                                   &Measurement::Units::centimeters,
                                   &Measurement::Units::meters     }};

   UnitSystem const length_UsCustomary{PhysicalQuantity::Length,
                                       &Measurement::Units::inches     ,
                                       "length_UsCustomary",
                                       Measurement::SystemOfMeasurement::UsCustomary,
                                       {&Measurement::Units::inches,
                                        &Measurement::Units::feet}};

   UnitSystem const count_NumberOf{PhysicalQuantity::Count,
                                   &Measurement::Units::numberOf,
                                   "count_NumberOf",
                                   Measurement::SystemOfMeasurement::UniversalStandard};

   UnitSystem const temperature_MetricIsCelsius{PhysicalQuantity::Temperature,
                                                &Measurement::Units::celsius,
                                                "temperature_MetricIsCelsius",
                                                Measurement::SystemOfMeasurement::Metric};

   UnitSystem const temperature_UsCustomaryIsFahrenheit{PhysicalQuantity::Temperature,
                                                        &Measurement::Units::fahrenheit,
                                                        "temperature_UsCustomaryIsFahrenheit",
                                                        Measurement::SystemOfMeasurement::UsCustomary};

   UnitSystem const time_CoordinatedUniversalTime{PhysicalQuantity::Time,
                                                  &Measurement::Units::minutes,
                                                  "time_CoordinatedUniversalTime",
                                                  Measurement::SystemOfMeasurement::UniversalStandard,
                                                  {&Measurement::Units::seconds,
                                                   &Measurement::Units::minutes,
                                                   &Measurement::Units::hours  ,
                                                   &Measurement::Units::days   ,
                                                   &Measurement::Units::weeks  }};

   UnitSystem const color_EuropeanBreweryConvention{PhysicalQuantity::Color,
                                                    &Measurement::Units::ebc,
                                                    "color_EuropeanBreweryConvention",
                                                    Measurement::SystemOfMeasurement::EuropeanBreweryConvention};

   UnitSystem const color_StandardReferenceMethod{PhysicalQuantity::Color,
                                                  &Measurement::Units::srm,
                                                  "color_StandardReferenceMethod",
                                                  Measurement::SystemOfMeasurement::StandardReferenceMethod};
   UnitSystem const color_Lovibond{PhysicalQuantity::Color,
                                   &Measurement::Units::lovibond,
                                   "color_Lovibond",
                                   Measurement::SystemOfMeasurement::Lovibond};

   UnitSystem const density_SpecificGravity{PhysicalQuantity::Gravity,
                                            &Measurement::Units::specificGravity,
                                            "density_SpecificGravity",
                                            Measurement::SystemOfMeasurement::SpecificGravity};

   UnitSystem const density_GravityPoints{PhysicalQuantity::Gravity,
                                          &Measurement::Units::gravityPoints,
                                          "density_GravityPoints",
                                          Measurement::SystemOfMeasurement::GravityPoints};

   UnitSystem const density_Plato{PhysicalQuantity::Gravity,
                                  &Measurement::Units::plato,
                                  "density_Plato",
                                  Measurement::SystemOfMeasurement::Plato};

   UnitSystem const density_Brix{PhysicalQuantity::Gravity,
                                  &Measurement::Units::brix,
                                  "density_Brix",
                                  Measurement::SystemOfMeasurement::Brix};

   UnitSystem const diastaticPower_Lintner{PhysicalQuantity::DiastaticPower,
                                           &Measurement::Units::lintner,
                                           "diastaticPower_Lintner",
                                           Measurement::SystemOfMeasurement::Lintner};

   UnitSystem const diastaticPower_WindischKolbach{PhysicalQuantity::DiastaticPower,
                                                   &Measurement::Units::wk,
                                                   "diastaticPower_WindischKolbach",
                                                   Measurement::SystemOfMeasurement::WindischKolbach};

   UnitSystem const acidity_pH{PhysicalQuantity::Acidity,
                               &Measurement::Units::pH,
                               "acidity_pH"};

   UnitSystem const bitterness_InternationalBitternessUnits{PhysicalQuantity::Bitterness,
                                                            &Measurement::Units::ibu,
                                                            "bitterness_InternationalBitternessUnits"};


   UnitSystem const carbonation_Volumes{PhysicalQuantity::Carbonation,
                                        &Measurement::Units::carbonationVolumes,
                                        "carbonation_Volumes",
                                        Measurement::SystemOfMeasurement::CarbonationVolumes};

   UnitSystem const carbonation_MassPerVolume{PhysicalQuantity::Carbonation,
                                              &Measurement::Units::carbonationGramsPerLiter,
                                              "carbonation_MassPerVolume",
                                              Measurement::SystemOfMeasurement::CarbonationMassPerVolume};

   UnitSystem const massFractionOrConc_Brewing{PhysicalQuantity::MassFractionOrConcentration,
                                               &Measurement::Units::partsPerMillionMass,
                                               "massFractionOrConc_Brewing",
                                               Measurement::SystemOfMeasurement::BrewingConcentration,
                                               {&Measurement::Units::partsPerBillionMass,
                                                &Measurement::Units::partsPerMillionMass,
                                                &Measurement::Units::milligramsPerLiter }};

   UnitSystem const viscosity_Metric{PhysicalQuantity::Viscosity,
                                     &Measurement::Units::centipoise,
                                     "viscosity_Metric",
                                     Measurement::SystemOfMeasurement::Metric};

   UnitSystem const viscosity_MetricAlternate{PhysicalQuantity::Viscosity,
                                              &Measurement::Units::millipascalSecond,
                                              "viscosity_MetricAlternate",
                                              Measurement::SystemOfMeasurement::MetricAlternate};

   UnitSystem const specificHeatCapacity_Calories{PhysicalQuantity::SpecificHeatCapacity,
                                                  &Measurement::Units::caloriesPerCelsiusPerGram,
                                                  "specificHeatCapacity_Calories",
                                                  Measurement::SystemOfMeasurement::SpecificHeatCapacityCalories};

   UnitSystem const specificHeatCapacity_Joules{PhysicalQuantity::SpecificHeatCapacity,
                                                &Measurement::Units::joulesPerKelvinPerKg,
                                                "specificHeatCapacity_Joules",
                                                Measurement::SystemOfMeasurement::SpecificHeatCapacityJoules};

   UnitSystem const specificHeatCapacity_Btus{PhysicalQuantity::SpecificHeatCapacity,
                                              &Measurement::Units::btuPerFahrenheitPerPound,
                                              "specificHeatCapacity_Btus",
                                              Measurement::SystemOfMeasurement::SpecificHeatCapacityBtus};

   UnitSystem const heatCapacity_Kilocalories{PhysicalQuantity::HeatCapacity,
                                              &Measurement::Units::kilocaloriesPerCelsius,
                                              "heatCapacity_Kilocalories",
                                              Measurement::SystemOfMeasurement::HeatCapacityKilocalories};

   UnitSystem const heatCapacity_Joules{PhysicalQuantity::HeatCapacity,
                                        &Measurement::Units::joulesPerKelvin,
                                        "heatCapacity_Joules",
                                        Measurement::SystemOfMeasurement::HeatCapacityJoules};

   UnitSystem const heatCapacity_Btus{PhysicalQuantity::HeatCapacity,
                                      &Measurement::Units::btuPerFahrenheit,
                                      "heatCapacity_Btus",
                                      Measurement::SystemOfMeasurement::HeatCapacityBtus};

   UnitSystem const volumePerMass_Metric{PhysicalQuantity::VolumePerMass,
                                          &Measurement::Units::litresPerKilogram,
                                          "specificVolume_Metric",
                                          Measurement::SystemOfMeasurement::Metric,
                                          {&Measurement::Units::litresPerKilogram     ,
                                           &Measurement::Units::cubicMetersPerKilogram,
                                           &Measurement::Units::litresPerGram         }};

   UnitSystem const volumePerMass_UsCustomary{PhysicalQuantity::VolumePerMass,
                                               &Measurement::Units::us_quartsPerPound,
                                               "specificVolume_UsCustomary",
                                               Measurement::SystemOfMeasurement::UsCustomary,
                                               {&Measurement::Units::us_fluidOuncesPerOunce,
                                                &Measurement::Units::us_quartsPerPound     ,
                                                &Measurement::Units::us_gallonsPerPound    ,
                                                &Measurement::Units::cubicFeetPerPound     ,
                                                &Measurement::Units::us_gallonsPerOunce    }};

UnitSystem const energyPerVolume_Metric{PhysicalQuantity::EnergyPerVolume,
                                        &Measurement::Units::kilocaloriesPerLiter,
                                        "energyPerVolume_Metric",
                                        Measurement::SystemOfMeasurement::Metric,
                                        {&Measurement::Units::kilocaloriesPerLiter,
                                         &Measurement::Units::kilocaloriesPer50cl ,
                                         &Measurement::Units::kilocaloriesPer33cl ,
                                         &Measurement::Units::kilocaloriesPer25cl ,
                                         &Measurement::Units::kilocaloriesPer100ml}};

UnitSystem const energyPerVolume_UsCustomary{PhysicalQuantity::EnergyPerVolume,
                                             &Measurement::Units::kilocaloriesPer16us_floz,
                                             "energyPerVolume_UsCustomary",
                                             Measurement::SystemOfMeasurement::UsCustomary,
                                             {&Measurement::Units::kilocaloriesPer16us_floz,
                                              &Measurement::Units::kilocaloriesPer12us_floz}};

UnitSystem const energyPerVolume_Imperial{PhysicalQuantity::EnergyPerVolume,
                                          &Measurement::Units::kilocaloriesPer20imp_floz,
                                          "energyPerVolume_Imperial",
                                          Measurement::SystemOfMeasurement::Imperial};

UnitSystem const energyPerVolume_MetricAlternate{PhysicalQuantity::EnergyPerVolume,
                                                 &Measurement::Units::kilojoulesPer100ml,
                                                 "energyPerVolume_MetricAlternate",
                                                 Measurement::SystemOfMeasurement::MetricAlternate};
}