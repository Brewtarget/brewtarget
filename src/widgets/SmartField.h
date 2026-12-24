/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * widgets/SmartField.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mike Evans <mikee@saxicola.co.uk>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Scott Peshak <scott@peshak.net>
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
#ifndef WIDGETS_SMARTFIELD_H
#define WIDGETS_SMARTFIELD_H
#pragma once

#include <memory> // For PImpl
#include <optional>

#include <QString>

#include "measurement/PhysicalQuantity.h"
#include "measurement/Unit.h"
#include "measurement/UnitSystem.h"
#include "utils/BtStringConst.h"
#include "utils/TypeLookup.h"
#include "widgets/SmartAmounts.h"
#include "widgets/SmartBase.h"

class SmartAmountSettings;
class SmartLabel;
struct TypeInfo;

/**
 * \class SmartField
 *
 * \brief Abstract base class that handles all the unit transformation and related logic for displaying a field.  Eg, if
 *        a field holds a volume amount then we need to be able to handle metric / US customary / Imperial systems of
 *        measurement and to deal with different scales (eg milliliters, liters, etc).  Can also deal with a
 *        \c NonPhysicalQuantity, including making sure that we add a '%' to \c NonPhysicalQuantity::Percentage.
 *
 *        The reason we need this base class, is there are two unrelated classes that need to be able to display amounts
 *        & units etc: \c SmartField, which allows amounts to be entered and edited, and \c SmartDigitWidget, which
 *        shows non-editable amounts (typically resulting from a calculation on other fields).
 *
 *                                                   QWidget
 *                                                  /       \
 *                                               ...         QLineEdit
 *                                              /                     \
 *                                             /        SmartBase      \
 *                                        QLabel        /      \        \
 *                                          \   \      /    SmartField   \
 *                                           \  SmartLabel   /      \     \
 *                                            \             /        \     \
 *                                           SmartValueDisplay      SmartLineEdit
 *                                                  |
 *                                                  |
 *                                            SmartDigitWidget
 *
 *
 *        A number of helper functions exist in the \c SmartAmounts namespace.
 *
 *        Note that although \c SmartLabel and \c SmartDigitWidget both inherit from \c QLabel, they serve different
 *        purposes.  \c SmartLabel tells you what a field is, eg "Target Boil Size" and, where appropriate, allows you
 *        to select the \c SystemOfMeasurement and/or \c RelativeScale for the field.  A \c SmartDigitWidget on the
 *        other hand shows the value of a field, eg the total amount of NaCl in a water profile.
 *
 *        A \c SmartLabel and a \c SmartField typically work in conjunction with each other, but there are a number of
 *        edge cases.  You cannot assume that a \c SmartLabel will always have a \c SmartField or vice versa.  See
 *        comment in \c widgets/SmartLabel.h for more details.  This is why \c SmartAmountSettings exists to hold the
 *        information that is usually in \c SmartLabel but can be held in \c SmartField if there is no \c SmartLabel.
 *        The \c SmartBase class mostly just provides a convenient way to access \c SmartAmountSettings member
 *        functions.
 */
class SmartField : public SmartBase<SmartField> {
public:
   SmartField();
   virtual ~SmartField();

   /**
    * \brief This needs to be called before the object is used, typically in constructor of whatever editor is using the
    *        widget.  As well as passing in a bunch of info that cannot easily be given to the constructor (per comment
    *        above), it also ensures, if necessary, that the \c changedUnitsOrPrecision signal from the
    *        \c SmartLabel buddy is connected to the \c lineChanged slot of this \c SmartField.
    *
    *        Note, in reality, you actually use the \c SMART_FIELD_INIT macro (see \c widgets/SmartAmounts.h).
    *
    * \param editorName Name of the owning editor (eg "FermentableEditor").  Together with \c fieldName, should
    *                   uniquely identify this field.
    *
    * \param fieldName Name of the member variable of this field in its owning editor (eg "field_color").
    *                  Together with \c editorName, should uniquely identify this field.
    *
    * \param fieldFqName This should uniquely identify this field in the application.  (Usually, it's a combination
    *                    of the owning widget and the member variable, eg "FermentableEditor->field_color".)
    *                    This is mainly used for logging, where it helps a lot with debugging.  (We have hundreds of
    *                    instances of this object and if we detect that one of them is misconfigured, it's very useful
    *                    to be able to log which one!)
    *                       We \b could construct this at run-time from \c editorName and \c fieldName, but, since we're
    *                    being invoked via a macro (\c SMART_FIELD_INIT etc), we might as well have the
    *                    compiler/preprocessor do the necessary concatenation at compile-time and hand the results in
    *                    via this parameter.
    *
    * \param typeInfo Tells us what data type we use to store the contents of the field (when converted to canonical
    *                 units if it is a \c PhysicalQuantity) and, whether this is an optional field (in which case we
    *                 need to handle blank / empty string as a valid value).
    *
    * \param buddyLabel Usually needs to be \c SmartLabel if the user can choose anything about how the field is
    *                   displayed (see \c UnitAndScalePopUpMenu::isAvailableFor) and \c QLabel if not.  In
    *                   particular, a field holding a \c PhysicalQuantity can have units, scale and decimal places
    *                   chosen; one holding a decimal \c NonPhysicalQuantity::Percentage can have decimal places
    *                   chosen; and others (eg dates and strings) have nothing to choose and must have a \c QLabel.
    *                   However, a \c PhysicalQuantity (or \c Measurement::ChoiceOfPhysicalQuantity) field
    *                   can have a \c QLabel (rather than a \c SmartLabel) where the user does \b not have a choice
    *                   about units or scales (even though they otherwise would for this sort of \c PhysicalQuantity).
    *                   This is typically used on conversion dialogs, eg \c RefractoDialog, where we are asking the user
    *                   to give us inputs in specific units in order to convert them to other units measuring the same
    *                   physical quantity.
    *
    * \param precision For a decimal field, this determines the default number of decimal places to show.  If not
    *                  specified, we use the default for the field's quantity -- see \c getUltimateDefaultDecimalPlaces
    *                  in measurement/PhysicalQuantity.h and \c GetUltimateDefaultDecimalPlaces in
    *                  measurement/NonPhysicalQuantity.h.  For a \c PhysicalQuantity field, user preferences (for the
    *                  field or for the \c PhysicalQuantity) override this.  Can be modified via \c setPrecision.
    *
    * \param maximalDisplayString Used for determining the width of the widget (because a fixed pixel width isn't great
    *                             in a world where there are varying display DPIs).
    */
   template<class LabelType>
   void init(char const *                const   editorName,
             char const *                const   fieldName,
             char const *                const   fieldFqName,
             LabelType                         & buddyLabel,
             TypeInfo                    const & typeInfo,
             std::optional<unsigned int> const   precision = std::nullopt,
             QString                     const & maximalDisplayString = "100.000 srm");

   /**
    * \brief Alternate version of \c init for where the display units are fixed, ie not changeable by the user
    *        (typically for a dialog whose purpose is to convert from one unit to another).
    *
    * \param buddyLabel Always a \c QLabel
    */
   void initFixed(char const *                const   editorName,
                  char const *                const   fieldName,
                  char const *                const   fieldFqName,
                  QLabel                            & buddyLabel,
                  TypeInfo                    const & typeInfo,
                  Measurement::Unit           const & fixedDisplayUnit,
                  std::optional<unsigned int> const   precision = std::nullopt,
                  QString                     const & maximalDisplayString = "100.000 srm");

   /**
    * \return \c true if \c init or \c initFixed has been called, \c false otherwise
    */
   [[nodiscard]] bool isInitialised() const;

   /**
    * \brief Both \c QLabel and \c QLineEdit have a \c text() member function but AFAICT not from the same base class.
    *        We want to be able to get the text of the widget, so subclasses of \c SmartField need to implement this
    *        wrapper function that calls \c QLabel::text or \c QLineEdit::text as appropriate.
    */
   virtual QString getRawText() const = 0;

   /**
    * \brief As with \c getRawText, this is a wrapper function that calls \c QLabel::setText or \c QLineEdit::setText as
    *        appropriate
    */
   virtual void setRawText(QString const & text) = 0;

   /**
    * \brief Helper function that tells us whether the result of \c getRawText is empty or blank.  This is useful when
    *        we have a non-optional field (eg totalInventory) but we would like "blank" to mean "don't change".
    *
    *        Note this does not need to be virtual as it is implemented by calling \c getRawText.
    */
   [[nodiscard]] bool isEmptyOrBlank() const;

   /**
    * \brief We need our subclasses to handle signal/slot connections for us.  (The \c SmartField class cannot inherit
    *        (directly or indirectly) from \c QObject as then the subclass would be inheriting twice from \c QObject,
    *        which is (a) bad in general and (b) not supported by the Qt meta-object compiler (MOC).
    *
    *        When we are dealing with a \c PhysicalQuantity, we want to receive the \c changedUnitsOrPrecision
    *        signal from \c SmartLabel.
    *
    *        This member function is called from the base class to tell the subclass to make that connection.
    */
   virtual void connectSmartLabelSignal(SmartLabel & smartLabel) = 0;

   /**
    * \brief Once the base class is initialised, it calls this to allow the derived class to do any of its own
    *        initialisation.  (This is simpler than having the derived class override \c init and \c initFixed.)
    */
   virtual void doPostInitWork() = 0;

   /**
    * \brief Maybe for consistency this should be \c getSettings() but that jars somewhat!
    */
   [[nodiscard]] SmartAmountSettings const & settings() const;

   QString const & getMaximalDisplayString() const;

   char const * getFqFieldName() const;

   /**
    * \brief Version of \c setQuantity, for an optional quantity.
    *
    *        It looks a bit funky disabling this specialisation for a T that is optional, but the point is that we don't
    *        want the compiler to ever create a \c std::optional<std::optional<T>> type.  (Eg, we don't want to write
    *        `\c setQuantity<std::optional<T>>(\c std::nullopt)` when we mean
    *        `\c setQuantity<T>(\c std::optional<T>{std::nullopt})`.
    *
    *        Note that, if you are explicitly providing std::nullopt as the parameter, you need to provide type
    *        information, eg myField->setQuantity<double>(std::nullopt);
    *
    *        Note too, that only certain values of T are allowed - int, unsigned int, double.  Template definition is in
    *        the .cpp file.
    *
    * \param quantity is the quantity to display
    */
   template<typename T, typename = std::enable_if_t<is_non_optional<T>::value> > void setQuantity(std::optional<T> quantity);

   /**
    * \brief Set the quantity for a non-optional numeric field
    *
    * \param quantity is the quantity to display
    */
   template<typename T, typename = std::enable_if_t<is_non_optional<T>::value> > void setQuantity(T quantity);

   /**
    * \brief Usually a field is set via \c setQuantity because the units can be obtained from \c TypeInfo.  However, in
    *        certain circumstances, we need the caller to be able to supply both quantity and units, ie an Amount.  In
    *        particular, when the field type is \c Measurement::ChoiceOfPhysicalQuantity, it is not sufficient to call
    *        \c setQuantity as we will not be able determine units from field type.
    */
   void setAmount(Measurement::Amount const & amount);

   void setAmount(std::optional<Measurement::Amount> const & amount);

   /**
    * \brief At the moment, this sets the field value to blank text, but we could imagine it being more sophisticated in
    *        future.
    */
   void setDefault();

   /**
    * \brief Wrapper to call \c setAmount or correct version of \c setQuantity, from a \c QVariant parameter that would
    *        typically have been obtained from Qt property system, eg via \c QObject::property().
    */
   void setFromVariant(QVariant const & value);

   /**
    * \brief Opposite of \c setFromVariant.  Returns a correctly typed value from the field inside a \c QVariant that
    *        can be passed into the Qt property system eg via \c QObject::setProperty().
    */
   QVariant getAsVariant() const;

   /**
    * \brief Normally, you set precision once when \c init is called via \c SMART_FIELD_INIT or similar.  However, if
    *        you really want to modify it on the fly, eg to have different precision for different units, this is what
    *        you call.  Note that you should call this before calling \c setQuantity.  Setting \c std::nullopt means
    *        we use the default for the field's quantity (see \c init).
    */
   void setPrecision(std::optional<unsigned int> const precision);
   [[nodiscard]] std::optional<unsigned int> getPrecision() const;

   /**
    * \brief If our field type is \b not \c NonPhysicalQuantity, then this returns the field converted to canonical
    *        units for the relevant \c Measurement::PhysicalQuantity.  (It is a coding error to call this function if
    *        our field type \c is \c NonPhysicalQuantity.)
    *
    * \param ok If set, used to return \c true if parsing of raw text went OK and \c false otherwise (in which case,
    *           function return value will be 0).
    */
   Measurement::Amount getNonOptCanonicalAmt(bool * ok = nullptr) const;

   /**
    * \brief As \c getNonOptCanonicalAmt but for optional fields.  Returns \c std::nullopt if the field is blank or
    *        if we can't get a number from what's in it.
    */
   std::optional<Measurement::Amount> getOptCanonicalAmt() const;

   /**
    * \brief Same as calling \c quantity() on the result of \c getNonOptCanonicalAmt().
   *
    * \param ok If set, used to return \c true if parsing of raw text went OK and \c false otherwise (in which case,
    *           function return value will be 0).
    */
   double getNonOptCanonicalQty(bool * ok = nullptr) const;

   /**
    * \brief As \c getNonOptCanonicalQty but (with the obvious changes) for optional fields
    */
   std::optional<double> getOptCanonicalQty() const;


   /**
    * \brief Use this when you want to get the text as a number (and ignore any units or other trailing letters or
    *        symbols).
    *
    *        NOTE: If the field holds a \c PhysicalQuantity or \c PhysicalQuantities then this will return the same
    *              value as \c this->toCanonical().quantity().
    *
    *        This version is for non-optional (aka required) values.
    *
    *        Valid instantiations are \c int, \c unsigned \c int, \c double
    *
    * \param ok If set, used to return \c true if parsing of raw text went OK and \c false otherwise (in which case,
    *           function return value will be 0).
    */
   template<typename T> T getNonOptValue(bool * ok = nullptr) const;

   /**
    * \brief As \c getNonOptValue but for std::optional values
    *
    *        NOTE: If the field holds a \c PhysicalQuantity or \c PhysicalQuantities then this will return the same
    *              value as \c this->toCanonical().quantity() for a field containing a valid amount and \c std::nullopt
    *              for a field that is blank or that we can't parse.
    *
    *        Valid instantiations are \c int, \c unsigned \c int, \c double
    *
    * \param ok If set, used to return \c true if parsing of raw text went OK and \c false otherwise (in which case,
    *           function return value will be \c std::nullopt).
    */
   template<typename T> std::optional<T> getOptValue(bool * const ok = nullptr) const;

   /**
    * \brief When the user has finished entering some text, this function does the corrections, eg if the field is set
    *        to show US Customary volumes and user enters an amount in liters (aka litres) then we need to convert it to
    *        display in pints or quarts etc.
    *
    *        If the text does not contain a number, then an optional field will be blanked and a required one set to 0.
    *
    *        It is a coding error to call this version of the function when field type is \c NonPhysicalQuantity
    *
    * \param previousScaleInfo
    */
   void correctEnteredText(SmartAmounts::ScaleInfo previousScaleInfo);

   /**
    * \brief Version of \c correctEnteredText to call when field type is \c NonPhysicalQuantity
    */
   void correctEnteredText();

   /**
    * \brief For a field holding a \c NonPhysicalQuantity, redisplay the current value after the user has changed the
    *        number of decimal places to show (via the \c SmartLabel buddy).  Subclasses call this from their slot that
    *        receives \c SmartLabel::changedPrecision.  (For a field holding a \c PhysicalQuantity, this is handled by
    *        \c correctEnteredText(SmartAmounts::ScaleInfo), via \c SmartLabel::changedUnitsOrPrecision.)
    */
   void redisplayWithNewPrecision();

   /**
    * \brief For a field holding a \c PhysicalQuantity, redisplay the current value after the user has changed language,
    *        as the names of some units (eg "days") are different in different languages.  Subclasses call this from
    *        their override of \c QWidget::changeEvent.
    */
   void redisplayInNewLanguage();

private:
   // Private implementation details - see https://herbsutter.com/gotw/_100/
   class impl;
   std::unique_ptr<impl> pimpl;

   //! No copy constructor, as never want anyone, not even our friends, to make copies of a field object
   SmartField(SmartField const&) = delete;
   //! No assignment operator , as never want anyone, not even our friends, to make copies of a field object
   SmartField& operator=(SmartField const&) = delete;
   //! No move constructor
   SmartField(SmartField &&) = delete;
   //! No move assignment
   SmartField & operator=(SmartField &&) = delete;
};

#endif
