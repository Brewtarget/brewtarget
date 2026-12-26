/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/NamedParameterBundle.h is part of Brewtarget, and is copyright the following authors 2021-2026:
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
#ifndef MODEL_NAMEDPARAMETERBUNDLE_H
#define MODEL_NAMEDPARAMETERBUNDLE_H
#pragma once

#include <cstddef> // for std::size_t
#include <optional>
#include <map>
#include <type_traits>

#include <QDate>
#include <QString>
#include <QVariant>

#include "measurement/Amount.h"
#include "measurement/ConstrainedAmount.h"
#include "utils/BtStringConst.h"
#include "utils/MetaTypes.h"
#include "utils/PropertyPath.h"
#include "utils/TypeLookup.h"

class NamedParameterBundle;

/**
 * \brief Convenience function to allow output of \c NamedParameterBundle to \c QDebug or \c QTextStream stream etc
 */
template<class S>
S & operator<<(S & stream, NamedParameterBundle const & namedParameterBundle);

/**
 * \brief Convenience function to allow output of \c NamedParameterBundle to \c QDebug or \c QTextStream stream etc
 */
template<class S>
S & operator<<(S & stream, NamedParameterBundle const * namedParameterBundle);


/**
 * \brief This allows constructors to be called without a long list of positional parameters and, more importantly, for
 *        those parameters to be data-driven, eg from a mapping of database column names to property names.
 *
 *        In certain circumstances, it is useful for one \c NamedParameterBundle to be able to contain another.  This is
 *        when we are mapping between a serialisation format that has a different structure from our model.  Eg, BeerXML
 *        does not have a separate record for a \c Boil; some parameters we store in a \c Boil owned by a \c Recipe are,
 *        in BeerXML, direct properties of the \c Recipe.
 */
class NamedParameterBundle {
public:
   enum class OperationMode {
      Strict,
      NotStrict
   };

   template<class S> S & writeToStream(S & stream, QString const indent) const;

   NamedParameterBundle(OperationMode mode = OperationMode::Strict);
   ~NamedParameterBundle();

   void insert(BtStringConst const & propertyName, QVariant const & value);

   void insert(PropertyPath  const & propertyPath, QVariant const & value);

   bool contains(BtStringConst const & propertyName) const;

   bool contains(PropertyPath  const & propertyPath) const;

   //! \brief Convenience function combining \c contains and \c insert
   template<typename P>
   void insertIfNotPresent(P const & propertyNameOrPath, QVariant const & value);


   std::size_t size() const noexcept;

   bool isEmpty() const;

   /**
    * \brief Get the value of a parameter that is required to be present in the DB.  In "strict" mode, throw an
    *        exception if it is not present.  Otherwise, return whatever default value QVariant gives us.
    *        This is a convenience function to make the call to extract parameters concise.  (We don't want to use the
    *        operator[] of QHash because we want "parameter not found" to be an error.)
    *
    * \throw std::invalid_argument if the parameter is not present or does not have a valid \c QVariant value
    */
   QVariant get(BtStringConst const & propertyName) const;

   /**
    * \brief Templated version of above
    *
    * \throw std::invalid_argument if the parameter is not present or does not have a valid \c QVariant value
    */
   template <class T> T val(BtStringConst const & propertyName) const {
      return this->get(propertyName).value<T>();
   }

   /**
    * \brief Special case for optional enums which are always stored as std::optional<int> inside the QVariant.
    *        Obviously by definition there's always a default value and it's always std::nullopt
    *
    * \throw std::invalid_argument if the parameter is not present or does not have a valid \c QVariant value
    */
   template <class T> std::optional<T> optEnumVal(BtStringConst const & propertyName) const {
      // Of course it's a coding error to request a parameter without a name!
      Q_ASSERT(!propertyName.isNull());
      if (!this->m_parameters.contains(*propertyName)) {
         return std::nullopt;
      }
      auto value = this->m_parameters.at(*propertyName).value< std::optional<int> >();
      if (value.has_value()) {
         return std::optional<T>(static_cast<T>(value.value()));
      }
      return std::nullopt;
   }

   /**
    * \brief Get the value of a parameter that is not required to be present
    *
    * \param propertyName
    * \param defaultValue  What to return if the parameter is not present in the bundle
    */
   template <class T> T val(BtStringConst const & propertyName, T const & defaultValue) const {
      // Of course, it's a coding error to request a parameter without a name!
      Q_ASSERT(!propertyName.isNull());
      if (!this->m_parameters.contains(*propertyName)) {
         return defaultValue;
      }
      return this->m_parameters.at(*propertyName).value<T>();
   }

   /**
    * \brief Several classes have an amount property (eg \c IngredientAmount::amount, \c Yeast::packetSize) that the
    *        database layer stores as two columns, via separate quantity and unit properties, but that serialisation
    *        (eg dotBeer) reads and writes as the single amount property.  This gets the amount from whichever of these
    *        two representations is in the bundle.
    *
    * \tparam A Either \c Measurement::Amount or \c std::optional<Measurement::Amount>.  In the latter case, the quantity
    *           property must also be optional, and we return \c std::nullopt if the quantity is not set.  In the
    *           former case, it is a coding error if neither the amount nor the quantity is in the bundle.
    *
    * \param amountName   eg \c PropertyNames::IngredientAmount::amount
    * \param quantityName eg \c PropertyNames::IngredientAmount::quantity
    * \param unitName     eg \c PropertyNames::IngredientAmount::unit
    * \param defaultUnit  What to use if the bundle contains the quantity but not the unit
    */
   template <class A> A amountVal(BtStringConst      const & amountName,
                                  BtStringConst      const & quantityName,
                                  BtStringConst      const & unitName,
                                  Measurement::Unit  const & defaultUnit) const {
      static_assert(std::is_same_v<A, Measurement::Amount> || std::is_same_v<A, std::optional<Measurement::Amount>>);
      if (this->contains(quantityName)) {
         Measurement::Unit const * const unit = this->val<Measurement::Unit const *>(unitName, &defaultUnit);
         if constexpr (std::is_same_v<A, Measurement::Amount>) {
            return Measurement::Amount{this->val<double>(quantityName), *unit};
         } else {
            std::optional<double> const quantity = this->val<std::optional<double>>(quantityName);
            if (!quantity) {
               return std::nullopt;
            }
            return Measurement::Amount{*quantity, *unit};
         }
      }
      if constexpr (std::is_same_v<A, Measurement::Amount>) {
         return this->val<Measurement::Amount>(amountName);
      } else {
         return this->val<std::optional<Measurement::Amount>>(amountName, std::nullopt);
      }
   }

   bool containsBundle(BtStringConst const & propertyName) const;

   NamedParameterBundle const & getBundle(BtStringConst const & propertyName) const;

private:
   //
   // The default choice here for look-ups would be QMap or QHash.  However, these have the undesirable attribute that
   // they always return a copy of the contained value, which we especially don't want to do for m_containedBundles.
   // The C++ standard library counterparts, std::map and std::unordered_map, are preferable for our use here as they
   // return objects by reference (and the references stay valid provided the entries to which they refer are not
   // removed from the map).
   //
   // I haven't done the profiling, but, for the relatively small number of entries we're storing (a few dozen at most),
   // I'd imagine there's not a huge overall performance difference between std::map and std::unordered_map.  We can
   // always change it later if I'm wrong.
   //
   std::map<QString, QVariant> m_parameters;
   OperationMode m_mode;
   std::map<QString, NamedParameterBundle> m_containedBundles;
};


//======================================================================================================================
// In the past, in a constructor's member initializer list, we would put things along the lines of:
//
//     m_foobar{namedParameterBundle.val<double>(PropertyNames::Hop::foobar)}
//
// But this creates a subtle bug if, eg, m_foobar of type std::optional<double> instead of double.  So, it's safer to
// write:
//
//     m_foobar{namedParameterBundle.val<decltype(m_foobar)>(PropertyNames::Hop::foobar)}
//
// But this is a bit clunky, and we have to refer to the member variable twice.
//
// So, now we use the macros below.
//======================================================================================================================

/**
 * \brief In a constructor's member initializer list, instead of writing:
 *
 *           m_alpha_pct{namedParameterBundle.val<decltype(m_alpha_pct)>(PropertyNames::Hop::alpha_pct)}
 *
 *        this lets us write:
 *
 *           SET_REGULAR_FROM_NPB(m_alpha_pct, namedParameterBundle, PropertyNames::Hop::alpha_pct)
 *
 *        Similarly, instead of:
 *
 *           m_kettleBoilSize_l{namedParameterBundle.val<decltype(m_kettleBoilSize_l)>(PropertyNames::Equipment::kettleBoilSize_l, 0.0)}
 *
 *        we can write:
 *
 *           SET_REGULAR_FROM_NPB(m_kettleBoilSize_l, namedParameterBundle, PropertyNames::Equipment::kettleBoilSize_l, 0.0)
 *
 *        NOTE: If we get an error "No value supplied for required parameter" during start-up, it typically means there
 *              is a mapping missing in database/ObjectStoreTyped.cpp.  (Even if a value is of type
 *              std::optional<double>, the database layer should be supplying some value for it -- either a double or
 *              std::nullopt.  The lack of any value in the bundle means no DB column was mapped to this property name.)
 *
 */
#define SET_REGULAR_FROM_NPB(memberVariable, namedParameterBundle, propertyName, ...) \
   memberVariable{namedParameterBundle.val<decltype(memberVariable)>(propertyName __VA_OPT__(, __VA_ARGS__))}

/**
 * \brief Same as SET_REGULAR_FROM_NPB but for use in the body of a constructor (rather than the initialisation list)
 */
#define ASSIGN_REGULAR_FROM_NPB(memberVariable, namedParameterBundle, propertyName, ...) \
   this->memberVariable = namedParameterBundle.val<decltype(memberVariable)>(propertyName __VA_OPT__(, __VA_ARGS__))

/**
 * \brief Sometimes we want to call a setter (in the body of the constructor) rather than write directly to a member
 *        variable in the initialiser list.  Eg in Step where we want to be able to store \c stepTime_days in
 *        \c m_stepTime_mins by calling \c setStepTime_days.
 *
 *        This should work even for "setters" with multiple parameters, provided the first one is the one coming out of
 *        the \c NamedParameterBundle
 */
#define SET_REGULAR_FROM_NPB_NO_MV(setterMemberFunction, namedParameterBundle, propertyName, ...) \
   this->setterMemberFunction(namedParameterBundle.val<MemberFunctionFirstParamType_t<&setterMemberFunction>>(propertyName __VA_OPT__(, __VA_ARGS__)))

/**
 * \brief Similar to SET_REGULAR_FROM_NPB_NO_MV, but only calls the setter if the property is in the bundle
 *
 *        Evaluates to \c true if property was in the bundle, \c false otherwise
 *
 *        The logic below is (a && (function-returning-void, true)).  If a is false, result is false with no further
 *        evaluation because of short-circuit evaluation.  If a is true, then the function-returning-void is called and,
 *        because of the comma operator, its (non-)result is ignored and replaced by 'true' leading to an overall true
 *        result (true && true).
 */
#define SET_IF_PRESENT_FROM_NPB_NO_MV(setterMemberFunction, namedParameterBundle, propertyName, ...) \
   (namedParameterBundle.contains(propertyName) && \
      ((SET_REGULAR_FROM_NPB_NO_MV(setterMemberFunction, namedParameterBundle, propertyName __VA_OPT__(, __VA_ARGS__))), \
       true))

/**
 * \brief In a constructor's member initializer list, instead of writing:
 *
 *           m_form{namedParameterBundle.optEnumVal<Hop::Form>(PropertyNames::Hop::form)}
 *
 *        this lets us write:
 *
 *           SET_OPT_ENUM_FROM_NPB(m_form, Hop::Form, namedParameterBundle, PropertyNames::Hop::form)
 *
 *        It doesn't save us anything, but it's neater next to SET_REGULAR_FROM_NPB
 */
#define SET_OPT_ENUM_FROM_NPB(MemberVariable, VariableType, NamedParameterBundle, PropertyName) \
   MemberVariable{NamedParameterBundle.optEnumVal<VariableType>(PropertyName)}

#endif