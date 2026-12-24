/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * utils/AutoCompare.h is part of Brewtarget, and is copyright the following authors 2024-2025:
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
#ifndef UTILS_AUTOCOMPARE_H
#define UTILS_AUTOCOMPARE_H
#pragma once

#include <algorithm>
#include <compare>
#include <source_location>

#include <QDate>
#include <QString>

#include "measurement/Amount.h"
#include "measurement/ConstrainedAmount.h"
#include "measurement/CurrencyAmount.h"
#include "utils/FuzzyCompare.h"
#include "utils/TypeTraits.h"

//! Convenience function for logging
template<class S>
S & operator<<(S & stream, std::strong_ordering const & ordering) {
   if (ordering == std::strong_ordering::less      ) { stream << "less"      ; }
   if (ordering == std::strong_ordering::equivalent) { stream << "equivalent"; }
   if (ordering == std::strong_ordering::equal     ) { stream << "equal"     ; }
   if (ordering == std::strong_ordering::greater   ) { stream << "greater"   ; }
   return stream;
}

namespace Utils {
   /**
    * \brief This overloaded function decides automatically whether to use regular comparison (==) or \c FuzzyCompare,
    *        as well as preventing comparison of different types.
    *
    *        Note that, for std::optional, regular comparison is well-defined, so we don't have to do anything special.
    */
   inline bool AutoCompare(double         const   lhs, double         const   rhs) { return FuzzyCompare(lhs, rhs); }
   inline bool AutoCompare(int            const   lhs, int            const   rhs) { return lhs == rhs; }
   inline bool AutoCompare(bool           const   lhs, bool           const   rhs) { return lhs == rhs; }
   inline bool AutoCompare(QDate          const & lhs, QDate          const & rhs) { return lhs == rhs; }
   inline bool AutoCompare(CurrencyAmount const & lhs, CurrencyAmount const & rhs) { return lhs == rhs; }
   // Amount already implements operator== using fuzzy comparison
   inline bool AutoCompare(Measurement::Amount const & lhs, Measurement::Amount const & rhs) { return lhs == rhs; }
   template<typename PQT, PQT const pqt>
   inline bool AutoCompare(Measurement::ConstrainedAmount<PQT, pqt> const & lhs,
                           Measurement::ConstrainedAmount<PQT, pqt> const & rhs) { return lhs == rhs; }
   // QStrings should ignore trailing spaces etc when comparing
   inline bool AutoCompare(QString const & lhs, QString const & rhs) { return lhs.trimmed() == rhs.trimmed(); }
   inline bool AutoCompare(std::optional<double> const & lhs, std::optional<double> const & rhs) { return FuzzyCompare(lhs, rhs); }
   inline bool AutoCompare(std::optional<int   > const & lhs, std::optional<int   > const & rhs) { return lhs == rhs; }
   inline bool AutoCompare(std::optional<bool  > const & lhs, std::optional<bool  > const & rhs) { return lhs == rhs; }
   inline bool AutoCompare(std::optional<QDate > const & lhs, std::optional<QDate > const & rhs) { return lhs == rhs; }
   inline bool AutoCompare(std::optional<CurrencyAmount> const & lhs,
                           std::optional<CurrencyAmount> const & rhs) { return lhs == rhs; }
   inline bool AutoCompare(std::optional<Measurement::Amount> const & lhs,
                           std::optional<Measurement::Amount> const & rhs) { return lhs == rhs; }

   /**
    * \brief We want to be careful about implicit argument conversion for AutoCompare, so we use the same trick here as
    *        in EditorBase::setEditItem to prevent it.  But we do want generic handling of strongly-typed enums, and
    *        optional strongly-typed enums.  But we can't partially specialise function templates.  So we have to have
    *        non-intersecting versions of enable_if.
    */
   template<typename D, typename E, std::enable_if_t<!std::is_same<D, E>::value>* = nullptr>
   bool AutoCompare(D, E) = delete;

   // This case has to cover only what's not covered below
   template<typename D, typename E, std::enable_if_t<std::is_same<D, E>::value &&
                                                     !IsRequiredEnum<D> &&
                                                     !IsOptionalEnum<D> &&
                                                     !IsQListOfPointer<D>>* = nullptr>
   bool AutoCompare(D, E) = delete;

   template<typename D, typename E, std::enable_if_t<std::is_same<D, E>::value &&
                                                     (IsRequiredEnum<D> ||
                                                      IsOptionalEnum<D>)>* = nullptr>
   bool AutoCompare(D const lhs, E const rhs) { return lhs == rhs; }

   template<typename D, typename E, std::enable_if_t<std::is_same<D, E>::value && IsQListOfPointer<D>>* = nullptr>
   bool AutoCompare(D const & lhs, E const & rhs) {
      // If the lists are different lengths they can't possibly be the same!
      if (lhs.size() != rhs.size()) {
         return false;
      }

      //
      // If we just use == on two QList items, they will be "considered equal if they contain the same values in the
      // same order".  This would work for a list of Hop, but not for a list of RecipeAdditionHop items.  So we need to
      // do the comparisons on the objects pointed to.
      //
      // We also can't rely on the order of the lists, as it can be different each time the program is run.  Previously, we
      // sorted both lists and then compared them item by item.  But that only works if there is always exactly one right
      // order.  This is not the case if, eg, a recipe has two Misc additions at the same time, one measured by mass (eg
      // calcium chloride) and one by volume (eg lactic acid), as neither amount is less than the other.  So it was random
      // whether we said such lists were the same.
      //
      // So, for each item in the first list, we look for an equal one in the second list that we have not already used.
      // This is not efficient for long lists, but the lists we compare are short (eg all the hop additions in a recipe).
      //
      auto unmatched{rhs};
      for (auto const & lhsItem : lhs) {
         auto const match = std::find_if(unmatched.begin(),
                                         unmatched.end(),
                                         [&lhsItem](auto const & rhsItem) { return *lhsItem == *rhsItem; });
         if (match == unmatched.end()) {
            // Normally leave the next line commented out as it generates a lot of logging
//            qDebug() << Q_FUNC_INFO << "No match for" << *lhsItem;
            return false;
         }
         unmatched.erase(match);
      }
      return true;
   }

   /**
    * \brief Similar to \c AutoCompare, but does 3-way comparison for "strong ordering" (see
    *        https://en.cppreference.com/w/cpp/utility/compare/strong_ordering).
    */
   template<typename T>
   std::strong_ordering Auto3WayCompare(T const & lhs, T const & rhs) {
      //
      // We want a multi-level comparison for the spaceship operator.  Often the recommendation for this sort of thing
      // is to use a tuple (via std::tie), since operator<=> is already well-defined for tuples.  However, there are
      // limitations, eg you can't put an rvalue in a tuple, that make it a bit fiddly here, so we do old-school
      // if/else statements.
      //
      if (AutoCompare(lhs, rhs)) {
         return std::strong_ordering::equal;
      }
      if (lhs < rhs) {
         return std::strong_ordering::less;
      }
      return std::strong_ordering::greater;
   }

   /**
    * \brief It's typically the case that you want to consult a number of fields for a 3-way comparison.  If the first
    *        pair of fields is not equal, then you know the result, otherwise you look at the next pair etc.
    *
    *        This template allows you to just pass all the parameter pairs in one call, and then it does the recursive
    *        logic to compare as many of them as necessary.
    */
   template<typename First, typename Second, typename... Others>
   std::strong_ordering Auto3WayCompare(First  const & lhsFirst , First  const & rhsFirst ,
                                        Second const & lhsSecond, Second const & rhsSecond,
                                        Others... others) {
      std::strong_ordering const result {Utils::Auto3WayCompare(lhsFirst, rhsFirst)};
      if (result != std::strong_ordering::equal) {
         return result;
      }
      return Auto3WayCompare(lhsSecond, rhsSecond, others...);
   }

   /**
    * \brief Wrapper around \c AutoCompare.  If \c propertiesThatDiffer is \c nullptr, then behaviour is the same.  But,
    *        if \c propertiesThatDiffer is, set, then will always return \c true but will append \c propertyName to the
    *        supplied list if \c lhs does not equal \c rhs.
    *
    *        The rationale for this irregular behaviour is that, if we are just testing for equality, we want to use
    *        short-circuit evaluation (ie stop testing field pairs for equality as soon as we discover a pair that does
    *        not match), whereas if we are compiling a list of all fields that do not match, we want to disable
    *        short-circuit evaluation.  Strictly these are two different functions, but the advantage of combining them
    *        becomes clear at the call sites, where we have a single list of fields used to determine whether one object
    *        is equal to another.
    *
    * \param equal result of a suitable equality test -- eg calling \c AutoCompare
    * \param propertyName
    * \param propertiesThatDiffer If this is set and \c lhs does not equal \c rhs then \c propertyName will be appended
    *                             to this list
    *
    * \return \c true in all cases if \c propertiesThatDiffer is supplied; otherwise \c true if and only if \c lhs
    *         equals \c rhs according to \c AutoCompare.
    */
   inline bool AutoPropertyCompare(bool const equal,
                                   BtStringConst const & propertyName,
                                   QList<BtStringConst const *> * propertiesThatDiffer) {

      if (propertiesThatDiffer) {
         if (!equal) {
            propertiesThatDiffer->append(&propertyName);
         }
         //
         // Disable short-circuit evaluation.  Caller supplied propertiesThatDiffer, so must rely on the contents of
         // that for determining equality.
         //
         return true;
      }
      //
      // Normal behaviour.  Caller supplied nullptr for propertiesThatDiffer and so wants return value that can be used
      // in short-circuit evaluation when testing multiple fields for equality.
      //
      return equal;
   }

   /**
    * \brief When comparing two objects with a lot of fields, it can be useful to log the first field that differs.
    *        This wrapper helps do that.  Eg usage is
    *           return (
    *              Utils::LogIfFalse(*this, rhs, "m_foo", Utils::AutoCompare(this->m_foo, rhs.m_foo)) &&
    *              Utils::LogIfFalse(*this, rhs, "m_bar", Utils::AutoCompare(this->m_bar, rhs.m_bar)) &&
    *              ...
    *           )
    *
    * \param lhs
    * \param rhs
    * \param fieldName
    * \param comparisonResult
    * \param sourceLocation Always leave at default value.  This allows us to log where in the source code the function
    *                       was called from.
    *
    * \return \c comparisonResult
    */
   template<class NE>
   bool LogIfFalse(NE const & lhsObj,
                   NE const & rhsObj,
                   char const * const fieldName,
                   bool const comparisonResult,
                   std::source_location const sourceLocation = std::source_location::current()) {
      if (!comparisonResult) {
         //
         // Logging when things differ doesn't usually add a lot of content to the log files.  Most things that are
         // different have different names.  We only compare other fields when the names are identical.
         //
         // std::source_location saves us from having to use macros
         //
         // It would be neat to log the actual field values when they differ, but it's non-trivial as not all of the
         // types can be written to an output stream -- eg various enum class types.
         //
         qDebug() <<
            Q_FUNC_INFO << "file: " << sourceLocation.file_name() << '(' << sourceLocation.line() << ':' <<
            sourceLocation.column() << ") `" << sourceLocation.function_name() << "`: " << fieldName << "of" <<
            lhsObj << "differs from that of" << rhsObj;
      } else {
         // Normally leave this commented out as we typically only want to know the first field that differed, not every
         // single field that matched.
//         qDebug() << Q_FUNC_INFO << "file: " << sourceLocation.file_name() << '(' << sourceLocation.line() << ':' <<
//            sourceLocation.column() << ") `" << sourceLocation.function_name() << "`: " << fieldName << "of" <<
//            lhsObj << "matches that of" << rhsObj;
      }
      return comparisonResult;
   }

}

/**
 * \brief This macro combines \c Utils::LogIfFalse and \c Utils::AutoPropertyCompare
 *
 *        Example usage:
 *           return (
 *              AUTO_PROP_LOG_COMPARE(this, rhs, m_bar, PropertyNames::Foo::bar, propertiesThatDiffer) &&
 *              AUTO_PROP_LOG_COMPARE(this, rhs, m_hum, PropertyNames::Foo::hum, propertiesThatDiffer) &&
 *              AUTO_PROP_LOG_COMPARE(this, rhs, m_bug, PropertyNames::Foo::bug, propertiesThatDiffer) &&
 *              ...
 *           )
 *
 *        Note this means that we'll only log a difference if the caller did not supply a propertiesThatDiffer list
 */
#define AUTO_PROPERTY_COMPARE(lhs, rhs, field, propertyName, propertiesThatDiffer) \
   Utils::LogIfFalse(*lhs,   \
                     rhs,    \
                     #field, \
                     Utils::AutoPropertyCompare(Utils::AutoCompare(lhs->field, rhs.field), \
                                                propertyName,                              \
                                                propertiesThatDiffer))

/**
 * \brief As \c AUTO_PROPERTY_COMPARE but when we need to compare the return values of getter functions rather than compare
 *        member fields directly.
 */
#define AUTO_PROPERTY_COMPARE_FN(lhs, rhs, getter, propertyName, propertiesThatDiffer) \
   Utils::LogIfFalse(*lhs,    \
                     rhs,     \
                     #getter, \
                     Utils::AutoPropertyCompare(Utils::AutoCompare(lhs->getter(), rhs.getter()), \
                                                propertyName,                                    \
                                                propertiesThatDiffer))

/**
 * \brief As \c AUTO_PROPERTY_COMPARE but for fields where we hold the ID of something (eg styleId, equipmentId) and we need
 *        to compare the objects to which the IDs relate.
 */
#define AUTO_PROPERTY_COMPARE_ID(lhs, rhs, idFieldClass, idField, propertyName, propertiesThatDiffer) \
   Utils::LogIfFalse(*lhs, \
                     rhs, \
                     #idField, \
                     Utils::AutoPropertyCompare(ObjectStoreWrapper::compareById<idFieldClass>(lhs->idField, \
                                                                                              rhs.idField), \
                                                propertyName,                                               \
                                                propertiesThatDiffer))


#endif