/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * measurement/Unit.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Rob Taylor <robtaylor@floopily.org>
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
#include "measurement/Unit.h"

#include <algorithm>
#include <iostream>
#include <limits>
#include <mutex>    // For std::once_flag etc
#include <optional>
#include <string>
#include <type_traits>

#include <QStringList>
#include <QRegularExpression>
#include <QDebug>

#include "calculations/Algorithms.h"
#include "Localization.h"
#include "Logging.h"
#include "measurement/Measurement.h"
#include "measurement/UnitSystem.h"

namespace {

   /**
    * \brief This is useful to allow us to initialise \c unitNameLookup and \c physicalQuantityToCanonicalUnit after
    *        all \c Unit and \c UnitSystem objects have been created.
    */
   QVector<Measurement::Unit const *> listOfAllUnits;

   /**
    * \brief This allows us to ensure that \c Unit::initialiseLookups is called exactly once
    */
   std::once_flag initFlag_Lookups;

   //
   // Note that, although Unit names (ie abbreviations) are unique within an individual UnitSystem, some are not
   // globally unique, and some are not even unique within a PhysicalQuantity.   For example:
   //    - "L" is the abbreviation/name of both Liters and Lintner
   //    - "gal" is the abbreviation/name of the Imperial gallon and the US Customary one
   //
   // Almost all the time when we are doing look-ups, we know the PhysicalQuantity (and it is not meaningful for the
   // user to specify units relating to a different PhysicalQuantity) so it makes sense to group look-ups by that.
   //
   struct UnitLookupKey {
      Measurement::PhysicalQuantity physicalQuantity;
      QString                       normalisedUnitName; // See normaliseName() below
      //
      // We need an ordering on the struct to use it as a key of QMap / QMultiMap.  AIUI, these two operators suffice
      // for the compiler to deduce all the others.
      //
      friend auto operator== (UnitLookupKey const & lhs, UnitLookupKey const & rhs);
      friend auto operator<=>(UnitLookupKey const & lhs, UnitLookupKey const & rhs);

   };

   auto operator==(UnitLookupKey const & lhs, UnitLookupKey const & rhs) {
      return lhs.physicalQuantity          == rhs.physicalQuantity &&
             lhs.normalisedUnitName == rhs.normalisedUnitName;
   }

   auto operator<=>(UnitLookupKey const & lhs, UnitLookupKey const & rhs) {
      if (lhs.physicalQuantity < rhs.physicalQuantity) { return std::strong_ordering::less; }
      if (lhs.physicalQuantity > rhs.physicalQuantity) { return std::strong_ordering::greater; }
      if (lhs.normalisedUnitName < rhs.normalisedUnitName) { return std::strong_ordering::less; }
      if (lhs.normalisedUnitName > rhs.normalisedUnitName) { return std::strong_ordering::greater; }
      return std::strong_ordering::equal;
   }

   /**
    * \brief There are lots of ways that people type the names of units, eg "fl oz", "fl. oz." and "FLOZ", or "J/kg·K",
    *        "J/kg.K" and "J/(kg K)".  When we are matching a unit name, we want to ignore these differences.  So we use
    *        this function on both the names we know and the one the user typed.
    *
    *        We are relying on there not being any units (for the same \c PhysicalQuantity) whose names differ only in
    *        the things we ignore here, including upper/lower case.
    */
   QString normaliseName(QString const & name) {
      static QRegularExpression const ignoredCharacters {
         // The first three characters after "\\s" are the degree sign, plus a couple of things that look like it
         "[\\s°º˚.,·⋅•*^()\\-]",
         QRegularExpression::UseUnicodePropertiesOption
      };
      return name.toLower().remove(ignoredCharacters).replace("³", "3");
   }

   // Per comment above, this has to be a multi-map rather than a regular map - eg so that it can store both US gallons
   // and Imperial gallons.
   QMultiMap<UnitLookupKey, Measurement::Unit const *> unitAbbreviationLookup;

   QMap<Measurement::PhysicalQuantity, Measurement::Unit const *> physicalQuantityToCanonicalUnit;

   /**
    * \brief Get all units matching a given name (ie abbreviation) and physical quantity
    *
    * \param abbreviation
    * \param physicalQuantity
    * \param caseInsensitiveMatching If \c true, do a case-insensitive search.  Eg, match "ml" for milliliters, even
    *                               though the correct name is "mL".  This should always be safe to do, as AFAICT there
    *                               are no current or foreseeable units that _we_ use whose names only differ by case --
    *                               or, at least, that's the case in English...
    */
   QList<Measurement::Unit const *> getMatchingUnits(QString const & abbreviation,
                                                     Measurement::PhysicalQuantity const & physicalQuantity,
                                                     bool const caseInsensitiveMatching) {
      // Need this before we reference unitNameLookup or physicalQuantityToCanonicalUnit
      std::call_once(initFlag_Lookups, &Measurement::Unit::initialiseLookups);

      auto matches = unitAbbreviationLookup.values(UnitLookupKey{physicalQuantity, normaliseName(abbreviation)});
      // Commented out this log statement as it otherwise takes up a lot of log space
//      qDebug() << Q_FUNC_INFO << name << "has" << matches.length() << "case-insensitive match(es)";

      if (caseInsensitiveMatching) {
         return matches;
      }

      // If we ever want to do case-sensitive matching (which we think should be rare), the simplest thing is just to go
      // through all the case-insensitive matches and exclude those that aren't an exact match
      decltype(matches) filteredMatches;
      for (auto const match : matches) {
         if (match->hasAbbreviation(abbreviation)) {
            filteredMatches.append(match);
         }
      }
      qDebug() << Q_FUNC_INFO << abbreviation << "has" << filteredMatches.length() << "case-sensitive match(es)";
      return filteredMatches;
   }

   /**
    * \brief Get all units matching a given name, but without knowing the physical quantity.  Pretty much the only time
    *        we need this is in \c ConverterTool to do contextless conversions.
    *
    * \param abbreviation
    */
   QList<Measurement::Unit const *> getUnitsMatching(QString const & abbreviation) {
      // Need this before we reference unitNameLookup or physicalQuantityToCanonicalUnit
      std::call_once(initFlag_Lookups, &Measurement::Unit::initialiseLookups);

      QString const normalisedName = normaliseName(abbreviation);
      QList<Measurement::Unit const *> allMatches;
      for (auto const & key : unitAbbreviationLookup.uniqueKeys()) {

         if (normalisedName == key.normalisedUnitName) {
            auto matches = unitAbbreviationLookup.values(key);
            allMatches.append(matches);
            qDebug() <<
               Q_FUNC_INFO << "Added" << matches.length() << "matches for" << key.normalisedUnitName << "/" <<
               key.physicalQuantity << ":";
            for (auto const & match : matches) {
               qDebug() << Q_FUNC_INFO << " - " << match;
            }
         }
      }
      return allMatches;
   }

   /**
    * \brief Work out what unit name some text starts with, and what's left after that.  We are looking for the
    *        longest match, so that, eg, "fl oz" works, but we don't mind if there is something else afterwards, eg
    *        "kg of malt" or "lb 4 oz".
    *
    * \param text
    * \param lookup Function that takes a \c QString and returns either a pointer or a list.  Returning \c nullptr or an
    *               empty list means the name was not found.
    *
    * \return What was returned from \c lookup, and the text left after the unit name
    */
   template<typename Lookup>
   auto splitName(QString const & text, Lookup const & lookup) {
      auto const isFound = [](auto const & result) {
         if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(result)>>) {
            return result != nullptr;
         } else {
            return !result.isEmpty();
         }
      };
      using ResultType = decltype(lookup(text));

      QString const trimmedText = text.trimmed();

      // Try all the words, then all except the last, and so on until we are down to one word
      qsizetype end = trimmedText.length();
      while (end > 0) {
         QString const name = trimmedText.left(end);
         if (!Measurement::Unit::isBlankName(name)) {
            if (ResultType const result = lookup(name); isFound(result)) {
               return std::pair<ResultType, QString>{result, trimmedText.mid(end).trimmed()};
            }
         }
         do { --end; } while (end > 0 && !trimmedText.at(end).isSpace());
      }

      // There might not be a space before the next number, eg "lb4oz"
      static QRegularExpression const nonDigits{"^[^0-9]+(?=[0-9])"};
      if (auto const match = nonDigits.match(trimmedText); match.hasMatch()) {
         if (ResultType const result = lookup(match.captured()); isFound(result)) {
            return std::pair<ResultType, QString>{result, trimmedText.mid(match.capturedEnd())};
         }
      }

      return std::pair<ResultType, QString>{ResultType{}, trimmedText};
   }

   /**
    * \brief This is also only used in \c ConverterTool to do contextless conversions - hence the hard-coded number of
    *        decimal places.
    *
    * \param fromUnit
    * \param toUnit
    * \param input What the user typed.  We need this, rather than just a quantity, to handle, eg, "1 lb 4 oz".
    *
    * \return \c std::nullopt if the input is not valid for \c fromUnit (eg negative mass)
    */
   std::optional<QString> displayableConvert(Measurement::Unit const & fromUnit,
                                             Measurement::Unit const &   toUnit,
                                             QString const & input) {
      bool ok = false;
      double const canonicalQuantity = fromUnit.getUnitSystem().qstringToSI(input, fromUnit, &ok).quantity;
      if (!ok) {
         return std::nullopt;
      }
      double const toQuantity = toUnit.fromCanonical(canonicalQuantity);
      return QString("%1 %2").arg(Measurement::displayQuantity(toQuantity, 3)).arg(toUnit.getDisplayAbbreviation());
   }


   /**
    * Where we don't have any sanitising to do, this is the no-op function used.
    *
    * @param val
    * @return
    */
   double defaultSanitiser(double const val) {
      return val;
   }


}

// This private implementation class holds all private non-virtual members of Unit
class Measurement::Unit::impl {
public:
   /**
    * Simple case constructor -- conversion to/from canonical units is just multiplication/division
    */
   impl(Unit const & self,
        UnitSystem const & unitSystem,
        std::initializer_list<QString> const abbreviations,
        std::function<double(double)> const & sanitiser,
        double const multiplierToCanonical,
        double const boundaryValue,
        bool const isCanonical) :
      m_self                 {self},
      m_unitSystem           {unitSystem},
      m_abbreviations        {abbreviations},
      m_sanitiser            {sanitiser},
      m_multiplierToCanonical{multiplierToCanonical},
      m_convertToCanonical   {},
      m_convertFromCanonical {},
      m_boundaryValue        {boundaryValue},
      m_isCanonical          {isCanonical} {
      // If this is a canonical unit then, by definition, its multiplier should be 1.0.  Usually we wouldn't compare
      // doubles, but I'm pretty sure comparing against 1.0 is safe in this context because there will never be a
      // rounding error from the `1.0` literal.
      //
      // Note, however, that it _can_ be valid for a non-canonical unit to have a 1.0 multiplier to and from canonical
      // units (eg Lovibond is a no-op conversion to/from SRM).
      Q_ASSERT((isCanonical && 1.0 == multiplierToCanonical) || !isCanonical);

      // It's a coding error for the multiplier to be zero.  Again, I think this is an OK comparison to do since we're
      // checking for source code error rather than "value is so close to zero it might as well be zero".
      Q_ASSERT(0.0 != multiplierToCanonical);

      Q_ASSERT(!this->m_abbreviations.empty());
      return;
   }

   /**
    * Complex-case constructor -- conversion to/from canonical units requires formulae (via lambda functions).  By
    * definition, this cannot be a canonical unit.
    */
   impl(Unit const & self,
        UnitSystem const & unitSystem,
        std::initializer_list<QString> const abbreviations,
        std::function<double(double)> const & sanitiser,
        std::function<double(double)> const & convertToCanonical,
        std::function<double(double)> const & convertFromCanonical,
        double const boundaryValue) :
      m_self                 {self},
      m_unitSystem           {unitSystem},
      m_abbreviations        {abbreviations},
      m_sanitiser            {sanitiser},
      m_multiplierToCanonical{std::nullopt},
      m_convertToCanonical   {convertToCanonical},
      m_convertFromCanonical {convertFromCanonical},
      m_boundaryValue        {boundaryValue},
      m_isCanonical          {false} {
      Q_ASSERT(!this->m_abbreviations.empty());
      return;
   }

   /**
    * Destructor
    */
   ~impl() = default;

   // Member variables for impl
   Unit const & m_self;
   UnitSystem const & m_unitSystem;

   QVector<QString> const m_abbreviations;
   std::function<double(double)> const m_sanitiser;

   std::optional<double> const m_multiplierToCanonical = std::nullopt;
   // It's OK for these convert functions to be empty because they are only called if m_multiplierToCanonical is unset
   std::function<double(double)> const m_convertToCanonical = {};
   std::function<double(double)> const m_convertFromCanonical = {};
   double const m_boundaryValue;
   bool const m_isCanonical;
   //
   // TBD: We could store a pointer to the canonical Unit here, since we have it in the constructors below
   //
};

Measurement::Unit::Unit(UnitSystem const & unitSystem,
                        std::initializer_list<QString> const abbreviations,
                        std::function<double(double)> const & sanitiser,
                        double const multiplierToCanonical,
                        Measurement::Unit const * canonical,
                        double const boundaryValue) :
   pimpl{std::make_unique<impl>(*this,
                                unitSystem,
                                abbreviations,
                                sanitiser,
                                multiplierToCanonical,
                                boundaryValue,
                                (canonical == nullptr))} {
   //
   // You might think here would be a neat place to add the Unit we are constructing to unitNameLookup and, if
   // appropriate, physicalQuantityToCanonicalUnit.  However, there is not guarantee that unitSystem is constructed at
   // this point, so unitSystem.getPhysicalQuantity() could result in a core dump.
   //
   // What we can do safely is add ourselves to listOfAllUnits
   //
   listOfAllUnits.append(this);
   return;
}

Measurement::Unit::Unit(UnitSystem const & unitSystem,
                        std::initializer_list<QString> const abbreviations,
                        std::function<double(double)> const & sanitiser,
                        std::function<double(double)> const & convertToCanonical,
                        std::function<double(double)> const & convertFromCanonical,
                        Measurement::Unit const * canonical,
                        double const boundaryValue) :
   pimpl{std::make_unique<impl>(*this,
                                unitSystem,
                                abbreviations,
                                sanitiser,
                                convertToCanonical,
                                convertFromCanonical,
                                boundaryValue)} {
   // It's a coding error if we used this version of the constructor for a canonical unit
   Q_ASSERT(canonical);

   // See comment in other version of constructor above
   listOfAllUnits.append(this);
   return;
}

Measurement::Unit::~Unit() = default;

void Measurement::Unit::initialiseLookups() {
   for (Unit const * unit : listOfAllUnits) {
      Measurement::PhysicalQuantity const physicalQuantity = unit->pimpl->m_unitSystem.getPhysicalQuantity();
      for (QString const & abbreviation : unit->pimpl->m_abbreviations) {
         // More than one of a unit's names can be the same once normalised, eg "°C" and "C"
         UnitLookupKey const key{physicalQuantity, normaliseName(abbreviation)};
         if (!unitAbbreviationLookup.contains(key, unit)) {
            unitAbbreviationLookup.insert(key, unit);
         }
      }
      if (unit->pimpl->m_isCanonical) {
         physicalQuantityToCanonicalUnit.insert(physicalQuantity, unit);
      }
   }
   return;
}

std::pair<double, QString> Measurement::Unit::splitAmountString(QString const & inputString, bool * ok) {
   // Assume it didn't work until it did.  It's less code this way!
   if (ok) {
      *ok = false;
   }

   auto const number = Localization::findNumber(inputString);
   if (!number) {
      qDebug() << Q_FUNC_INFO << "Unable to parse" << inputString << "so treating as 0.0";
      return std::pair<double, QString>{0.0, ""};
   }

   if (ok) {
      *ok = true;
   }
   return std::pair<double, QString>{number->value, inputString.mid(number->end).trimmed()};
}

std::pair<Measurement::Unit const *, QString> Measurement::Unit::splitUnitName(
   QString const & text,
   Measurement::UnitSystem const & unitSystem
) {
   return splitName(text, [&unitSystem](QString const & name) { return Unit::getUnit(name, unitSystem, true); });
}

bool Measurement::Unit::isBlankName(QString const & text) {
   return normaliseName(text).isEmpty();
}

bool Measurement::Unit::startsWithAnyUnitName(QString const & text) {
   return !splitName(text, getUnitsMatching).first.isEmpty();
}

bool Measurement::Unit::operator==(Unit const & other) const {
   // Since we're not intending to create multiple instances of any given UnitSystem, it should be enough to check
   // the addresses are equal, but, as belt-and-braces, we'll check the names & physical quantities are equal as a
   // fall-back.
   return (this == &other ||
           (this->pimpl->m_abbreviations == other.pimpl->m_abbreviations &&
            this->getPhysicalQuantity() == other.getPhysicalQuantity()));
}

QString Measurement::Unit::getDisplayAbbreviation() const {
   return this->pimpl->m_abbreviations[0];
}

//! \return \c true if the Unit has the supplied abbreviation
bool Measurement::Unit::hasAbbreviation(QString const & abbreviation) const {
   return this->pimpl->m_abbreviations.contains(abbreviation);
}

bool Measurement::Unit::sharesNameWith(Unit const & other) const {
   return std::ranges::any_of(this->pimpl->m_abbreviations, [&other](QString const & mine) {
      return std::ranges::any_of(other.pimpl->m_abbreviations, [&mine](QString const & theirs) {
         return normaliseName(mine) == normaliseName(theirs);
      });
   });
}

QString Measurement::Unit::getOutputForStream() const {
   QString output;
   QTextStream outputAsStream{&output};
   outputAsStream <<
      this->getDisplayAbbreviation() << " (" << this->getPhysicalQuantity() << ", " <<
      this->getUnitSystem().uniqueName << ")";
   return output;
}

Measurement::Unit const & Measurement::Unit::getCanonical() const {
   return Measurement::Unit::getCanonicalUnit(this->getPhysicalQuantity());
}

bool Measurement::Unit::isCanonical() const {
   Q_ASSERT(this->pimpl->m_isCanonical == (&this->getCanonical() == this));
   return this->pimpl->m_isCanonical;
}

Measurement::Amount Measurement::Unit::toCanonical(double quantity) const {
   double const convertedQuantity{
      this->pimpl->m_multiplierToCanonical ? quantity * (*this->pimpl->m_multiplierToCanonical) :
                                             this->pimpl->m_convertToCanonical(quantity)
   };
   return Measurement::Amount{convertedQuantity, this->getCanonical()};
}

double Measurement::Unit::convertTo(Measurement::Unit const & unit, double quantity) const {
   auto const canonical = this->toCanonical(quantity);
   return unit.fromCanonical(canonical.quantity);
}

double Measurement::Unit::fromCanonical(double quantity) const {
   if (this->pimpl->m_multiplierToCanonical) {
      return quantity / (*this->pimpl->m_multiplierToCanonical);
   }
   return this->pimpl->m_convertFromCanonical(quantity);
}

Measurement::PhysicalQuantity Measurement::Unit::getPhysicalQuantity() const {
   // The PhysicalQuantity for this Unit is already stored in its UnitSystem, so we don't store it separately here
   return this->pimpl->m_unitSystem.getPhysicalQuantity();
}

Measurement::UnitSystem const & Measurement::Unit::getUnitSystem() const {
   return this->pimpl->m_unitSystem;
}

double Measurement::Unit::boundary() const {
   return this->pimpl->m_boundaryValue;
}

Measurement::Unit const & Measurement::Unit::getCanonicalUnit(Measurement::PhysicalQuantity const physicalQuantity) {
   // Need this before we reference unitNameLookup or physicalQuantityToCanonicalUnit
   std::call_once(initFlag_Lookups, &Measurement::Unit::initialiseLookups);

   // It's a coding error if there is no canonical unit for a real physical quantity (ie not Mixed).  (And of course
   // there should be no Unit or UnitSystem for Mixed.)
   Q_ASSERT(physicalQuantityToCanonicalUnit.contains(physicalQuantity));
   auto canonical = physicalQuantityToCanonicalUnit.value(physicalQuantity);
   return *canonical;
}

QString Measurement::Unit::convertWithoutContext(QString const & qstr, QString const & toUnitName) {

   qDebug() << Q_FUNC_INFO << "Trying to convert" << qstr << "to" << toUnitName;
   auto const [fromQuantity, fromUnitName] = Measurement::Unit::splitAmountString(qstr);
   auto const fromUnits = splitName(fromUnitName, getUnitsMatching).first;
   auto const toUnits   = getUnitsMatching(toUnitName);
   qDebug() <<
      Q_FUNC_INFO << "Found" << fromUnits.length() << "matches for" << fromUnitName << "and" << toUnits.length() <<
      "matches for" << toUnitName;

   if (fromUnits.length() > 0 && toUnits.length() > 0) {
      //
      // We found at least one match for both "from" and "to" unit names.  We need to search amongst these to find one
      // where both units relate to the same physical quantity.  If we find multiple matches, we see if the global
      // settings can help us disambiguate.  (This is mostly for the case of Imperial vs US Customary units, where many
      // of the units, such as pints and pounds, have the same names in both unit systems.  If the user's global
      // preferences for a unit system are set to Imperial or US Customary then we can use that to disambiguate between,
      // say, Imperial pints and US Customary pints for a field where the user has entered "pt".
      //
      Unit const * fromUnitBestMatch = nullptr;
      Unit const *   toUnitBestMatch = nullptr;
      for (auto const fromUnit : fromUnits) {
         for (auto const toUnit : toUnits) {
            if (fromUnit->getPhysicalQuantity() == toUnit->getPhysicalQuantity()) {
               Measurement::UnitSystem const & displayUnitSystem =
                  Measurement::getDisplayUnitSystem(fromUnit->getPhysicalQuantity());
               //
               // If both the from and to units match the user's preferred unit system (eg from is "gal", to is "pt",
               // and display unit system is "US Customary"), then that's a "perfect match" and has to be the best
               // answer we could give, so stop here.
               //
               if (fromUnit->getUnitSystem() == toUnit->getUnitSystem() &&
                   fromUnit->getUnitSystem() == displayUnitSystem) {
                  if (auto const converted = displayableConvert(*fromUnit, *toUnit, qstr)) {
                     return *converted;
                  }
               }

               //
               // Otherwise, if either the from or the to units match the user's preferred unit system (eg from is
               // "gal", to is "L", and display unit system is "US Customary", then that's a good candidate answer,
               // which should override any previous match (other than a perfect one which we would have already
               // returned).  We don't return yet, because, conceivably, we might find a "perfect match" in the rest of
               // the search.
               //
               if (fromUnit->getUnitSystem() == displayUnitSystem ||
                     toUnit->getUnitSystem() == displayUnitSystem) {
                  fromUnitBestMatch = fromUnit;
                    toUnitBestMatch =   toUnit;
                  continue;
               }

               //
               // If neither of the above conditions are true (eg from is "gal", to is "pt", and display unit system is
               // "Metric"), then this is a potential match that's worth using if we don't already have one.
               //
               if (!fromUnit && !toUnit) {
                  fromUnitBestMatch = fromUnit;
                    toUnitBestMatch =   toUnit;
               }
            }
         }
      }

      if (fromUnitBestMatch && toUnitBestMatch) {
         if (auto const converted = displayableConvert(*fromUnitBestMatch, *toUnitBestMatch, qstr)) {
            return *converted;
         }
      }
   }

   // If we didn't recognise from or to units, or we couldn't find a pair for the same PhysicalQuantity, then we return
   // the original amount with a question mark.
   return QString("%1 ?").arg(Measurement::displayQuantity(fromQuantity, 3));
}

Measurement::Unit const * Measurement::Unit::getUnit(QString const & name,
                                                     Measurement::PhysicalQuantity const & physicalQuantity,
                                                     bool const caseInsensitiveMatching) {
   auto matches = getMatchingUnits(name, physicalQuantity, caseInsensitiveMatching);

   auto const numMatches = matches.length();
   if (0 == numMatches) {
      return nullptr;
   }

   // Under most circumstances, there is a one-to-one relationship between unit string and Unit. C will only map to
   // Measurement::Unit::Celsius, for example. If there's only one match, just return it.
   if (1 == numMatches) {
      auto const unitToReturn = matches.at(0);
      if (unitToReturn->getPhysicalQuantity() != physicalQuantity) {
         qWarning() <<
            Q_FUNC_INFO << "Unit" << name << "matches a unit of type" << unitToReturn->getPhysicalQuantity() <<
            "but caller specified" << physicalQuantity;
         return nullptr;
      }
      return unitToReturn;
   }

   // That solved something like 99% of the use cases. Now we have to handle those pesky volumes.
   // Loop through the found Units, like Measurement::Unit::us_quart and
   // Measurement::Unit::imperial_quart, and try to find one that matches the global default.
   Measurement::Unit const * defUnit = nullptr;
   for (auto const unit : matches) {
      auto const & displayUnitSystem = Measurement::getDisplayUnitSystem(unit->getPhysicalQuantity());
      qDebug() <<
         Q_FUNC_INFO << "Look at" << *unit << "from" << unit->getUnitSystem() << "(Display Unit System for" <<
         unit->getPhysicalQuantity() << "is" << displayUnitSystem << ")";
      if (unit->getPhysicalQuantity() != physicalQuantity) {
         // If the caller knows the amount is, say, a Volume, don't bother trying to match against units for any other
         // physical quantity.
         qDebug() << Q_FUNC_INFO << "Ignoring match in" << unit->getPhysicalQuantity() << "as not" << physicalQuantity;
         continue;
      }

      if (displayUnitSystem == unit->getUnitSystem()) {
         // We found a match that belongs to one of the global default unit systems
         return unit;
      }

      // Save this for later if we need it - ie if we don't find a better match
      defUnit = unit;
   }

   // If we got here, we couldn't find a match. Unless something weird has
   // happened, that means you entered "qt" into a field and the system
   // default is SI. At that point, just use the USCustomary
   return defUnit;
}

Measurement::Unit const * Measurement::Unit::getUnit(QString const & name,
                                                     Measurement::UnitSystem const & unitSystem,
                                                     bool const caseInensitiveMatching) {
   auto matches = getMatchingUnits(name, unitSystem.getPhysicalQuantity(), caseInensitiveMatching);

   //
   // At this point, matches is a list of all units matching the supplied name and the PhysicalQuantity of the supplied
   // UnitSystem.  If we have more than one match, then we prefer the first one we find (if any) in the supplied
   // UnitSystem, otherwise, first in the list will have to do.
   //

   auto const numMatches = matches.length();
   if (0 == numMatches) {
      return nullptr;
   }

   if (1 == numMatches) {
      return matches.at(0);
   }

   for (auto const match : matches) {
      if (match->getUnitSystem() == unitSystem) {
         return match;
      }
   }

   return matches.at(0);
}

double Measurement::Unit::sanitise(double const quantity) const {
   return this->pimpl->m_sanitiser(quantity);
}


//
// This is where we actually define all the different units and how to convert them to/from their canonical equivalents
// Previously this was done with a huge number of subclasses, but lambdas mean that's no longer necessary.
// Note that we always need to define the canonical Unit for a given PhysicalQuantity before any others.
//
namespace Measurement::Units {
   // The first name of each unit is the one we display.  The others are alternatives that we accept when the user
   // types an amount.  See comment in measurement/Unit.h for what we ignore when we are matching names (eg case and
   // spaces).
   //
   // The alternatives are deliberately not marked for translation, as it would have no effect.  All these objects are
   // constructed before main() runs, which is before we load any translations, so QObject::tr() just returns its
   // parameter here.
   //
   // :NOTE FOR TRANSLATORS: The abbreviated name(s) of each unit (eg "kg" for kilograms, "g" for grams, etc) must be
   //                        unique for that type of unit.  Eg you cannot have two units of weight with the same
   //                        abbreviated name.  Ideally, this should also be true on a case-insensitive basis, eg it is
   //                        undesirable for "foo" and "Foo" to be the abbreviated names of two different units of
   //                        the same type.
   //

   // === Mass ===
   // See comment in measurement/UnitSystem.cpp for why we have separate entities for US Customary pounds/ounces and Imperials ones, even though they are, in fact, the same
   Unit const kilograms      {Measurement::UnitSystems::mass_Metric     , {QObject::tr("kg"), "kgs", "kilo", "kilos", "kilogram", "kilograms", "kilogramme", "kilogrammes"}, defaultSanitiser};
   Unit const grams          {Measurement::UnitSystems::mass_Metric     , {QObject::tr("g" ), "gr", "grs", "gm", "gms", "gram", "grams", "gramme", "grammes"}, defaultSanitiser, 1.0/1000.0   , &kilograms};
   Unit const milligrams     {Measurement::UnitSystems::mass_Metric     , {QObject::tr("mg"), "milligram", "milligrams", "milligramme", "milligrammes"}, defaultSanitiser, 1.0/1000000.0, &kilograms};
   Unit const pounds         {Measurement::UnitSystems::mass_UsCustomary, {QObject::tr("lb"), "lbs", "pound", "pounds"}, defaultSanitiser, 0.45359237   , &kilograms}; // See https://en.wikipedia.org/wiki/Pound_(mass)
   Unit const ounces         {Measurement::UnitSystems::mass_UsCustomary, {QObject::tr("oz"), "ounce", "ounces"}, defaultSanitiser, 0.0283495231 , &kilograms};
   Unit const imperial_pounds{Measurement::UnitSystems::mass_Imperial   , {QObject::tr("lb"), "lbs", "pound", "pounds"}, defaultSanitiser, 0.45359237   , &kilograms}; // See https://en.wikipedia.org/wiki/Pound_(mass)
   Unit const imperial_ounces{Measurement::UnitSystems::mass_Imperial   , {QObject::tr("oz"), "ounce", "ounces"}, defaultSanitiser, 0.0283495231 , &kilograms};

   // === Volume ===
   // Where possible, the multipliers for going to and from litres come from www.conversion-metric.org as it seems to offer the most decimal places on its conversion tables
   // Info on tablespoons and teaspoons comes from https://en.wikipedia.org/wiki/Tablespoon and https://en.wikipedia.org/wiki/Teaspoon
   Unit const liters              {Measurement::UnitSystems::volume_Metric     , {QObject::tr("L"   ), "ltr", "ltrs", "liter", "liters", "litre", "litres"}, defaultSanitiser};
   Unit const milliliters         {Measurement::UnitSystems::volume_Metric     , {QObject::tr("mL"  ), "milliliter", "milliliters", "millilitre", "millilitres"}, defaultSanitiser, 1.0/1000.0          , &liters};
   // Centiliters and hectoliters are only for input.  They are not in the scales of volume_Metric (in
   // measurement/UnitSystem.cpp), so we never use them for display.
   Unit const centiliters         {Measurement::UnitSystems::volume_Metric     , {QObject::tr("cL"), "centiliter", "centiliters", "centilitre", "centilitres"}, defaultSanitiser, 1.0/100.0, &liters};
   Unit const hectoliters         {Measurement::UnitSystems::volume_Metric     , {QObject::tr("hL"), "hectoliter", "hectoliters", "hectolitre", "hectolitres"}, defaultSanitiser, 100.0    , &liters};
   Unit const us_barrels          {Measurement::UnitSystems::volume_UsCustomary, {QObject::tr("bbl" ), "bbls", "barrel", "barrels"}, defaultSanitiser, 117.34777           , &liters};
   Unit const us_gallons          {Measurement::UnitSystems::volume_UsCustomary, {QObject::tr("gal" ), "gals", "gallon", "gallons"}, defaultSanitiser,   3.785411784       , &liters}; // See https://en.wikipedia.org/wiki/Gallon
   Unit const us_quarts           {Measurement::UnitSystems::volume_UsCustomary, {QObject::tr("qt"  ), "qts", "quart", "quarts"}, defaultSanitiser,   0.94635294599999  , &liters};
   Unit const us_pints            {Measurement::UnitSystems::volume_UsCustomary, {QObject::tr("pt"  ), "pts", "pint", "pints"}, defaultSanitiser,   0.473176473       , &liters};
   Unit const us_cups             {Measurement::UnitSystems::volume_UsCustomary, {QObject::tr("cup" ), "cups"}, defaultSanitiser,   0.23658823648491  , &liters, 0.25};
   Unit const us_fluidOunces      {Measurement::UnitSystems::volume_UsCustomary, {QObject::tr("floz"), "fluid ounce", "fluid ounces"}, defaultSanitiser,   0.029573529564112 , &liters}; // 1/16 of US pint
   Unit const us_tablespoons      {Measurement::UnitSystems::volume_UsCustomary, {QObject::tr("tbsp"), "tbsps", "tablespoon", "tablespoons"}, defaultSanitiser,   0.014786764782056 , &liters}; // 1/2 US fluid ounce
   Unit const us_teaspoons        {Measurement::UnitSystems::volume_UsCustomary, {QObject::tr("tsp" ), "tsps", "teaspoon", "teaspoons"}, defaultSanitiser,   0.0049289215940186, &liters}; // 1/3 US tablespoon
   Unit const imperial_barrels    {Measurement::UnitSystems::volume_Imperial   , {QObject::tr("bbl" ), "bbls", "barrel", "barrels"}, defaultSanitiser, 163.659             , &liters};
   Unit const imperial_gallons    {Measurement::UnitSystems::volume_Imperial   , {QObject::tr("gal" ), "gals", "gallon", "gallons"}, defaultSanitiser,   4.54609           , &liters}; // See https://en.wikipedia.org/wiki/Gallon
   Unit const imperial_quarts     {Measurement::UnitSystems::volume_Imperial   , {QObject::tr("qt"  ), "qts", "quart", "quarts"}, defaultSanitiser,   1.1365225         , &liters};
   Unit const imperial_pints      {Measurement::UnitSystems::volume_Imperial   , {QObject::tr("pt"  ), "pts", "pint", "pints"}, defaultSanitiser,   0.56826125        , &liters};
   Unit const imperial_cups       {Measurement::UnitSystems::volume_Imperial   , {QObject::tr("cup" ), "cups"}, defaultSanitiser,   0.284130625       , &liters, 0.25};
   Unit const imperial_fluidOunces{Measurement::UnitSystems::volume_Imperial   , {QObject::tr("floz"), "fluid ounce", "fluid ounces"}, defaultSanitiser,   0.0284130625      , &liters}; // 1/20 of imperial pint
   Unit const imperial_tablespoons{Measurement::UnitSystems::volume_Imperial   , {QObject::tr("tbsp"), "tbsps", "tablespoon", "tablespoons"}, defaultSanitiser,   0.01420653125     , &liters}; // 1/2 imperial fluid ounce
   Unit const imperial_teaspoons  {Measurement::UnitSystems::volume_Imperial   , {QObject::tr("tsp" ), "tsps", "teaspoon", "teaspoons"}, defaultSanitiser,   0.0035516328125   , &liters}; // 1⁄8 imperial fluid ounce

   // === Length ===
   // For feet and inches we accept, but don't display, the other official abbreviations -- both the real ones (see
   // en.wikipedia.org/wiki/Prime_(symbol)) that no-one can type (′ and ″) and what people actually type (' and ").
   Unit const centimeters{Measurement::UnitSystems::length_Metric     , {QObject::tr("cm"), "centimeter", "centimeters", "centimetre", "centimetres"}, defaultSanitiser};
   Unit const millimeters{Measurement::UnitSystems::length_Metric     , {QObject::tr("mm"), "millimeter", "millimeters", "millimetre", "millimetres"}, defaultSanitiser,   0.1, &centimeters};
   Unit const meters     {Measurement::UnitSystems::length_Metric     , {QObject::tr("m" ), "meter", "meters", "metre", "metres"}, defaultSanitiser, 100.0, &centimeters};
   Unit const inches     {Measurement::UnitSystems::length_UsCustomary, {QObject::tr("in"), "inch", "inches", "\"", "″"}, defaultSanitiser,  2.54, &centimeters};
   Unit const feet       {Measurement::UnitSystems::length_UsCustomary, {QObject::tr("ft"), "foot", "feet", "'", "′"}, defaultSanitiser, 30.48, &centimeters};

   // === Count ===
   // The choice of abbreviation here is a bit of a compromise, in English at least, because it's a bit unnatural to say
   // things such as "Cinnamon sticks: 2.5 count" or "Cinnamon sticks: 2.5 number of" instead of "2.5 cinnamon sticks"
   // or "2.5 × cinnamon sticks".  "Cinnamon sticks: 2.5" would be more natural, but I'm reluctant to have no
   // abbreviation, as there are, arguably, circumstances where it could lead to ambiguity or confusion.  At very least
   // if we are showing an abbreviation for "number of" then we are showing that the units haven't been forgotten.
   Unit const numberOf{Measurement::UnitSystems::count_NumberOf, {QObject::tr("(№)")}, defaultSanitiser};

   // === Temperature ===
   Unit const celsius   {Measurement::UnitSystems::temperature_MetricIsCelsius        , {QObject::tr("°C"),
                                                                                         QObject::tr("C"), "celsius", "deg C"}, defaultSanitiser};
   Unit const fahrenheit{Measurement::UnitSystems::temperature_UsCustomaryIsFahrenheit, {QObject::tr("°F"),
                                                                                         QObject::tr("F"), "fahrenheit", "deg F"}, defaultSanitiser,
                         [](double const x){return (x - 32.0) * 5.0/9.0;},
                         [](double const y){return (y * 9.0/5.0) + 32.0;},
                         &celsius};

   // === Time ===
   // Weeks are available for BeerJSON, but automatic display stays in days.
   // TBD I've put days and weeks in plural here, because in practice it looks jarring to have them in singular, but
   //     maybe we should decide on abbreviations for them.
   Unit const minutes{Measurement::UnitSystems::time_CoordinatedUniversalTime, {QObject::tr("min"  ), "m", "mins", "minute", "minutes"}, defaultSanitiser};
   Unit const weeks  {Measurement::UnitSystems::time_CoordinatedUniversalTime, {QObject::tr("weeks"), "w", "wk", "wks", "week"}, defaultSanitiser, (7.0*24.0*60.0), &minutes, std::numeric_limits<double>::infinity()};
   Unit const days   {Measurement::UnitSystems::time_CoordinatedUniversalTime, {QObject::tr("days" ), "d", "day"}, defaultSanitiser, (24.0*60.0)    , &minutes};
   Unit const hours  {Measurement::UnitSystems::time_CoordinatedUniversalTime, {QObject::tr("hr"   ), "h", "hrs", "hour", "hours"}, defaultSanitiser, 60.0           , &minutes,  2.0};
   Unit const seconds{Measurement::UnitSystems::time_CoordinatedUniversalTime, {QObject::tr("s"    ), "sec", "secs", "second", "seconds"}, defaultSanitiser, (1.0/60.0)     , &minutes, 90.0};

   // === Color ===
   // Not sure how many people use Lovibond scale these days, but BeerJSON supports it, so we need to be able to read
   // it.  https://en.wikipedia.org/wiki/Beer_measurement#Colour says "The Standard Reference Method (SRM) ... [gives]
   // results approximately equal to the °L."  However, https://en.wikipedia.org/wiki/Standard_Reference_Method
   // explains:
   //
   //    Beer colors measured in SRM and degrees Lovibond were ... approximately equal at the time of adoption of the
   //    SRM.  However, modern analytical methods show that SRM and Lovibond diverge for darker colors.  Comparison of
   //    EBC and Lovibond data published by modern maltsters shows that the relationship between SRM and Lovibond (°L)
   //    is:
   //       SRM = 1.3546 × °L - 0.76
   //
   Unit const srm     {Measurement::UnitSystems::color_StandardReferenceMethod  , {QObject::tr("srm"     )}, defaultSanitiser};
   Unit const ebc     {Measurement::UnitSystems::color_EuropeanBreweryConvention, {QObject::tr("ebc"     )}, defaultSanitiser, 12.7/25.0, &srm};
   Unit const lovibond{Measurement::UnitSystems::color_Lovibond                 , {QObject::tr("lovibond"), "L"}, defaultSanitiser,
                       [](double const val_lovibond){return (1.3546 * val_lovibond) - 0.76;},
                       [](double const val_srm     ){return (val_srm + 0.76) / 1.3546;}, // NB: Must be inverse of the line above
                       &srm};

   // == Density ===
   // Brix isn't much used in beer brewing, but BeerJSON supports it, so we have it here.
   // Per https://en.wikipedia.org/wiki/Beer_measurement, Plato and Brix are "essentially ... the same ([both based on
   // mass fraction of sucrose) [and only] differ in their conversion from weight percentage to specific gravity in the
   // fifth and sixth decimal places".
   //
   // NOTE: Because specific gravity is actually measuring something different (density) than plato and brix (sugar
   //       content), the conversions here have a built-in assumption that, when we are converting to or from specific
   //       gravity, it is "measured at 20°C and relative to the density of water at 20°C".
   //
   Unit const specificGravity{Measurement::UnitSystems::density_SpecificGravity,
                              {QObject::tr("sg")},
                              // Most common "correction" is to change eg "1023" to "1.023".  But we'll also allow the
                              // user, to, eg, enter "10235" and have it corrected to "1.0235".  Simplest way to do this
                              // is just to keep moving the decimal place until the value is less than 10 -- though TBH
                              // even a value greater than 2 is pretty implausible.
                              [](double val){ while (val >= 10.0) { val /= 10.0; } return val; }};
   Unit const gravityPoints  {Measurement::UnitSystems::density_GravityPoints,
                              {QObject::tr("points"), "point", "pt", "pts", "GU"},
                              defaultSanitiser,
                              [](double const val_points){return 1.0 + (val_points / 1000.0);},
                              [](double const val_sg    ){return (val_sg - 1.0) * 1000.0;},
                              &specificGravity};
   Unit const plato          {Measurement::UnitSystems::density_Plato,
                              {QObject::tr("P"), "Plato"},
                              defaultSanitiser,
                              [](double const val_plato){return val_plato == 0.0 ? 0.0 : Algorithms::PlatoToSG_20C20C(val_plato);},
                              [](double const val_sg   ){return val_sg    == 0.0 ? 0.0 : Algorithms::SG_20C20C_toPlato(val_sg);},
                              &specificGravity};
   Unit const brix           {Measurement::UnitSystems::density_Brix,
                              {QObject::tr("brix"), "Bx"},
                              defaultSanitiser,
                              [](double const val_brix){return val_brix == 0.0 ? 0.0 : Algorithms::BrixToSgAt20C(val_brix);},
                              [](double const val_sg  ){return val_sg   == 0.0 ? 0.0 : Algorithms::SgAt20CToBrix(val_sg);},
                              &specificGravity};

   // == Diastatic power ==
   Unit const lintner{Measurement::UnitSystems::diastaticPower_Lintner        , {QObject::tr("L" ), "Lintner"}, defaultSanitiser};
   Unit const wk     {Measurement::UnitSystems::diastaticPower_WindischKolbach, {QObject::tr("WK")}, defaultSanitiser,
                      [](double const val_wk     ){return (val_wk + 16.0) / 3.5;},
                      [](double const val_lintner){return (3.5 * val_lintner) - 16.0;},
                      &lintner};

   // == Acidity ==
   Unit const pH{Measurement::UnitSystems::acidity_pH, {QObject::tr("pH")}, defaultSanitiser};

   // == Bitterness ==
   Unit const ibu{Measurement::UnitSystems::bitterness_InternationalBitternessUnits, {QObject::tr("IBU"), "IBUs"}, defaultSanitiser};

   // == Carbonation ==
   // Per http://www.uigi.com/co2_conv.html, 1 cubic metre (aka 1000 litres) of CO2 at 1 atmosphere pressure and 0°C
   // temperature weighs 1.9772 kg, so 1 litre weighs 1.9772 g at this pressure and temperature.  Not clear however
   // whether we should use 0°C or 20°C or some other temperature for the conversion from volumes to grams per litre.
   // A brewing-specific source, https://byo.com/article/master-the-action-carbonation/, gives the conversion factor as
   // 1.96, so we use that.
   Unit const carbonationVolumes      {Measurement::UnitSystems::carbonation_Volumes      , {QObject::tr("vol" ), "vols", "volume", "volumes"}, defaultSanitiser};
   Unit const carbonationGramsPerLiter{Measurement::UnitSystems::carbonation_MassPerVolume, {QObject::tr("g/L"), "g/liter", "g/litre"}, defaultSanitiser, 1.0/1.96, &carbonationVolumes};

   // == Mass Fraction & Mass Concentration ==
   //
   // One part per million (parts) = 1,000 parts per billion
   //
   Unit const partsPerMillionMass {Measurement::UnitSystems::massFractionOrConc_Brewing, {QObject::tr("ppm" )}, defaultSanitiser};
   Unit const partsPerBillionMass {Measurement::UnitSystems::massFractionOrConc_Brewing, {QObject::tr("ppb" )}, defaultSanitiser, 1.0/1000.0, &partsPerMillionMass};
   Unit const milligramsPerLiter  {Measurement::UnitSystems::massFractionOrConc_Brewing, {QObject::tr("mg/L"), "mg/liter", "mg/litre"}, defaultSanitiser, 1.0       , &partsPerMillionMass};

   // == Viscosity ==
   // Yes, 1 centipoise = 1 millipascal-second.  See comment in measurement/Unit.h for more info
   Unit const centipoise       {Measurement::UnitSystems::viscosity_Metric         , {QObject::tr("cP"   ), "centipoise"}, defaultSanitiser};
   Unit const millipascalSecond{Measurement::UnitSystems::viscosity_MetricAlternate, {QObject::tr("mPa-s")}, defaultSanitiser, 1.0,  &centipoise};

   // == Specific heat capacity ==
   // See comment in measurement/Unit.h for why the non-metric units are the canonical ones
   Unit const caloriesPerCelsiusPerGram{Measurement::UnitSystems::specificHeatCapacity_Calories, {QObject::tr("c/g·C"   ), "c/g/C", "cal/g·C", "cal/g/C", "cal/g·K", "cal/g/K"}, defaultSanitiser};
   Unit const joulesPerKelvinPerKg     {Measurement::UnitSystems::specificHeatCapacity_Joules  , {QObject::tr("J/kg·K"  ), "J/kg/K", "J/kg·C", "J/kg/C"}, defaultSanitiser, 1.0/4184.0, &caloriesPerCelsiusPerGram};
   Unit const btuPerFahrenheitPerPound {Measurement::UnitSystems::specificHeatCapacity_Btus    , {QObject::tr("BTU/lb·F"), "BTU/lb/F"}, defaultSanitiser, 1.0       , &caloriesPerCelsiusPerGram};

   // == Heat Capacity ==
   Unit const kilocaloriesPerCelsius{Measurement::UnitSystems::heatCapacity_Kilocalories, {QObject::tr("kc/C" ), "kcal/C", "kcal/K"}, defaultSanitiser};
   Unit const joulesPerKelvin       {Measurement::UnitSystems::heatCapacity_Joules      , {QObject::tr("J/K"  ), "J/C"}, defaultSanitiser, 1.0/4184.0, &kilocaloriesPerCelsius};
   Unit const btuPerFahrenheit      {Measurement::UnitSystems::heatCapacity_Btus        , {QObject::tr("BTU/F")}, defaultSanitiser, 0.45359237, &kilocaloriesPerCelsius};

   // == Volume Per Mass ==
   Unit const litresPerKilogram     {Measurement::UnitSystems::volumePerMass_Metric     , {QObject::tr("L/kg"   ), "liters/kg", "litres/kg"}, defaultSanitiser};
   Unit const litresPerGram         {Measurement::UnitSystems::volumePerMass_Metric     , {QObject::tr("L/g"    )}, defaultSanitiser, 1000.0             , &litresPerKilogram};
   Unit const cubicMetersPerKilogram{Measurement::UnitSystems::volumePerMass_Metric     , {QObject::tr("m^3/kg" )}, defaultSanitiser, 1000.0             , &litresPerKilogram};
   Unit const us_fluidOuncesPerOunce{Measurement::UnitSystems::volumePerMass_UsCustomary, {QObject::tr("floz/oz")}, defaultSanitiser,   66.7632356142    , &litresPerKilogram};
   Unit const us_gallonsPerPound    {Measurement::UnitSystems::volumePerMass_UsCustomary, {QObject::tr("gal/lb" ), "gals/lb", "gallons/lb"}, defaultSanitiser,    8.34540445177617, &litresPerKilogram};
   Unit const us_quartsPerPound     {Measurement::UnitSystems::volumePerMass_UsCustomary, {QObject::tr("qt/lb"  ), "qts/lb", "quarts/lb"}, defaultSanitiser,    2.08635111294   , &litresPerKilogram};
   Unit const us_gallonsPerOunce    {Measurement::UnitSystems::volumePerMass_UsCustomary, {QObject::tr("gal/oz" )}, defaultSanitiser,    0.521587778236  , &litresPerKilogram};
   Unit const cubicFeetPerPound     {Measurement::UnitSystems::volumePerMass_UsCustomary, {QObject::tr("ft^3/lb")}, defaultSanitiser,   62.4279605755126 , &litresPerKilogram};

   // == Energy Per Volume ==
   Unit const kilocaloriesPerLiter     {Measurement::UnitSystems::energyPerVolume_Metric         , {QObject::tr("kcal/L"     )}, defaultSanitiser};
   Unit const kilocaloriesPer50cl      {Measurement::UnitSystems::energyPerVolume_Metric         , {QObject::tr("kcal/50cl"  )}, defaultSanitiser, 100.0/50.0, &kilocaloriesPerLiter};
   Unit const kilocaloriesPer33cl      {Measurement::UnitSystems::energyPerVolume_Metric         , {QObject::tr("kcal/33cl"  )}, defaultSanitiser, 100.0/33.0, &kilocaloriesPerLiter};
   Unit const kilocaloriesPer25cl      {Measurement::UnitSystems::energyPerVolume_Metric         , {QObject::tr("kcal/25cl"  )}, defaultSanitiser, 100.0/25.0, &kilocaloriesPerLiter};
   Unit const kilocaloriesPer100ml     {Measurement::UnitSystems::energyPerVolume_Metric         , {QObject::tr("kcal/100ml" )}, defaultSanitiser, 100.0/10.0, &kilocaloriesPerLiter};
   Unit const kilocaloriesPer16us_floz {Measurement::UnitSystems::energyPerVolume_UsCustomary    , {QObject::tr("kcal/pt"    )}, defaultSanitiser,      2.113, &kilocaloriesPerLiter};
   Unit const kilocaloriesPer12us_floz {Measurement::UnitSystems::energyPerVolume_UsCustomary    , {QObject::tr("kcal/12floz")}, defaultSanitiser,      2.818, &kilocaloriesPerLiter};
   Unit const kilocaloriesPer20imp_floz{Measurement::UnitSystems::energyPerVolume_Imperial       , {QObject::tr("kcal/pt"    )}, defaultSanitiser,      1.760, &kilocaloriesPerLiter};
   Unit const kilojoulesPer100ml       {Measurement::UnitSystems::energyPerVolume_MetricAlternate, {QObject::tr("kJ/100ml"   )}, defaultSanitiser, 10.0/4.184, &kilocaloriesPerLiter};

   ObjectAddressStringMapping<Unit> const unitStringMapping {
      {
         // === Mass ===
         {kilograms                     , "kilograms"                    },
         {grams                         , "grams"                        },
         {milligrams                    , "milligrams"                   },
         {pounds                        , "pounds"                       },
         {ounces                        , "ounces"                       },
         {imperial_pounds               , "imperial_pounds"              },
         {imperial_ounces               , "imperial_ounces"              },
         // === Volume ===
         {liters                        , "liters"                       },
         {milliliters                   , "milliliters"                  },
         {centiliters                   , "centiliters"                  },
         {hectoliters                   , "hectoliters"                  },
         {us_barrels                    , "us_barrels"                   },
         {us_gallons                    , "us_gallons"                   },
         {us_quarts                     , "us_quarts"                    },
         {us_pints                      , "us_pints"                     },
         {us_cups                       , "us_cups"                      },
         {us_fluidOunces                , "us_fluid_ounces"              },
         {us_tablespoons                , "us_tablespoons"               },
         {us_teaspoons                  , "us_teaspoons"                 },
         {imperial_barrels              , "imperial_barrels"             },
         {imperial_gallons              , "imperial_gallons"             },
         {imperial_quarts               , "imperial_quarts"              },
         {imperial_pints                , "imperial_pints"               },
         {imperial_cups                 , "imperial_cups"                },
         {imperial_fluidOunces          , "imperial_fluid_ounces"        },
         {imperial_tablespoons          , "imperial_tablespoons"         },
         {imperial_teaspoons            , "imperial_teaspoons"           },
         // === Length ===
         {centimeters                   , "centimeters"                  },
         {millimeters                   , "millimeters"                  },
         {meters                        , "meters"                       },
         {inches                        , "inches"                       },
         {feet                          , "feet"                         },
         // === Count ===
         {numberOf                      , "number_of"                    },
         // === Temperature ===
         {celsius                       , "celsius"                      },
         {fahrenheit                    , "fahrenheit"                   },
         // === Time ===
         {minutes                       , "minutes"                      },
         {weeks                         , "weeks"                        },
         {days                          , "days"                         },
         {hours                         , "hours"                        },
         {seconds                       , "seconds"                      },
         // === Color ===
         {srm                           , "srm"                          },
         {ebc                           , "ebc"                          },
         {lovibond                      , "lovibond"                     },
         // == Density ===
         {specificGravity               , "specific_gravity"             },
         {plato                         , "plato"                        },
         {brix                          , "brix"                         },
         // == Diastatic power ==
         {lintner                       , "lintner"                      },
         {wk                            , "wk"                           },
         // == Acidity ==
         {pH                            , "ph"                           },
         // == Bitterness ==
         {ibu                           , "ibu"                          },
         // == Carbonation ==
         {carbonationVolumes            , "carbonation_volumes"          },
         {carbonationGramsPerLiter      , "carbonation_grams_per_liter"  },
         // == Mass Fraction & Mass Concentration ==
         {partsPerMillionMass           , "parts_per_million_mass"       },
         {partsPerBillionMass           , "parts_per_billion_mass"       },
         {milligramsPerLiter            , "milligrams_per_liter"         },
         // == Viscosity ==
         {centipoise                    , "centipoise"                   },
         {millipascalSecond             , "millipascal_second"           },
         // == Specific Heat Capacity ==
         {caloriesPerCelsiusPerGram     , "calories_per_celsius_per_gram"},
         {joulesPerKelvinPerKg          , "joules_per_kelvin_per_kg"     },
         {btuPerFahrenheitPerPound      , "btu_per_fahrenheit_per_pound" },
         // == Specific Volume ==
         {litresPerKilogram             , "litres_per_kilogram"          },
         {litresPerGram                 , "litres_per_gram"              },
         {cubicMetersPerKilogram        , "cubic_meters_per_kilogram"    },
         {us_quartsPerPound             , "us_quarts_per_pound"          },
         {us_gallonsPerPound            , "us_gallons_per_pound"         },
         {us_gallonsPerOunce            , "us_gallons_per_ounce"         },
         {us_fluidOuncesPerOunce        , "us_fluid_ounces_per_ounce"    },
         {cubicFeetPerPound             , "cubic_feet_per_pound"         },
      }
   };

}