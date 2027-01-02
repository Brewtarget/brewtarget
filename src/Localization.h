/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * Localization.h is part of Brewtarget, and is copyright the following authors 2011-2026:
 *   • Greg Meess <Daedalus12@gmail.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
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
#ifndef LOCALIZATION_H
#define LOCALIZATION_H
#pragma once

#include <optional>

#include <QDate>
#include <QIcon>
#include <QLocale>
#include <QString>
#include <QVector>

#include "utils/EnumStringMapping.h"

class BtStringConst;
class NamedEntity;

namespace Localization {
   struct LanguageInfo {
      int          qtLanguageCode;     // From enum QLocale::Language
      int          qtTerritory;        // From enum QLocale::Territory; QLocale::AnyTerritory when the language has one UI
      QString      languageCode;       // Code used by Localization::setLanguage(), eg "fr" or "pt-BR"
      QIcon        countryFlag;
      char const * nameInEnglish;
      QString      nameInDefaultLang;  // Don't strictly need to store this, but having the hard-coded tr() calls
                                       // in the initialisation flag up what language names need translating
   };

   /**
    * \brief Returns a reference to the list holding info about the languages we support
    */
   QVector<LanguageInfo> const & languageInfo();

   /**
    * \brief Returns the locale to use for formatting numbers etc.  Usually this is the same as \c QLocale::system(),
    *        but can be overridden for testing purposes.
    */
   QLocale const & getLocale();

   /**
    * \brief Coding for the three main numeric date formats
    *        See https://en.wikipedia.org/wiki/Date_format_by_country for which countries use which date formats
    */
   enum NumericDateFormat {
      YearMonthDay,  // AKA ISO 8601, AKA the one true date format
      DayMonthYear,  // What's mostly used outside the USA
      MonthDayYear   // What's used in the USA
   };

   //! \brief Mapping between \c NumericDateFormat and string values suitable for storing in \c PersistentSettings
   extern EnumStringMapping const numericDateFormatStringMapping;

   //! \brief Localised names of \c NumericDateFormat values suitable for displaying to the end user
   extern EnumDisplayNameMapping const numericDateFormatDisplayNames;

   /**
    * \brief Set the current date format
    */
   void setDateFormat(NumericDateFormat newDateFormat);

   /**
    * \brief Get the current date format
    */
   NumericDateFormat getDateFormat();

   /**
    * \brief Convert an enum date format to the string equivalent suitable for Qt functions
    */
   QString numericToStringDateFormat(NumericDateFormat numericDateFormat);

   /**
    * \brief Display date formatted for the locale.
    */
   QString displayDate(QDate const & date);

   /**
    * \brief Display date formatted based on the user defined options.
    */
   QString displayDateUserFormated(QDate const & date);

   /**
    * \brief Overload for optional dates.
    */
   QString displayDateUserFormated(std::optional<QDate> const & date);

   /**
    * \return \c true if the supplied language code is one we support, \c false otherwise
    *
    *         Accepts the stored codes such as \c "fr" and \c "pt-BR", and also older aliases such as \c "pt" and
    *         \c "pt_BR".
    */
   [[nodiscard]] bool isSupportedLanguage(QString const & languageCode);

   /**
    * \brief Convert a language or locale code to the form we store and display.
    *
    *        Eg \c "pt", \c "pt_BR" and \c "pt-BR" all become \c "pt-BR".  Codes we do not support are returned in a
    *        normalised spelling, or empty if \c languageCode is empty.
    */
   [[nodiscard]] QString canonicalLanguageCode(QString const & languageCode);

   /**
    * \brief Choose Brazilian or European Portuguese for a locale.
    *
    *        Returns \c "pt-BR" for Brazil, and for a bare Portuguese locale.  Other Portuguese territories become
    *        \c "pt-PT".  Returns an empty string when \c locale is not Portuguese.  This does not call
    *        \c languageInfo(), so it can be used before translations are loaded.
    */
   [[nodiscard]] QString portugueseLanguageCode(QLocale const & locale);

   void setLanguage(QLocale const & newLanguageLocale);

   /**
    * \brief Loads the translator for a language code.
    *
    *        For example, for Spanish, it would be \c "es", and for Brazilian Portuguese \c "pt-BR".  Unsupported
    *        language codes are ignored.
    *
    * \param languageCode language code such as \c "es" or \c "pt-BR"
    */
   void setLanguage(QString const & languageCode);

   /**
    * \brief Gets the language code we are currently using.
    * \returns current language code, eg \c "fr" or \c "pt-BR"
    */
   QString getCurrentLanguage();

   /**
    * \brief Gets the language code for the system locale.
    * \returns language code for the system locale, eg \c "fr" or \c "pt-BR"
    */
   QString getSystemLanguage();

   /**
    * \brief Given the (translated) name of a type of thing, eg "Hop", returns the version of it to use in the middle of a
    *        sentence, eg "hop" in "Please give this hop a name before saving."
    *
    *        For most languages, this just means converting to lower case, but, in German, nouns always start with a
    *        capital letter, so we need to leave the name as it is.
    *
    * \param name
    * \param languageCode language code such as \c "en" or \c "pt-BR".  This is a parameter mainly so that we can unit
    *                     test different languages.
    */
   QString nameForMidSentence(QString const & name,
                              QString const & languageCode = Localization::getCurrentLanguage());

   /**
    * \brief Convert a \c QString to a \c double, if possible using the default locale and if not using the C locale.
    *
    *        Qt5 changed how QString::toDouble() works in that it will always convert in the C locale.  We are
    *        instructed to use QLocale::toDouble instead, except that will never fall back to the C locale.  This
    *        doesn't really work for us, so this function emulates the old behavior.
    * \param text
    * \param ok
    */
   double toDouble(QString text, bool * ok = nullptr);

   /**
    * \brief Convenience wrapper around \c toDouble()
    *
    * \param element
    * \param propertyName
    * \param caller Callers should use the \c Q_FUNC_INFO macro to supply this parameter
    */
   double toDouble(NamedEntity const & element, BtStringConst const & propertyName, char const * const caller);

   /**
    * \brief Convenience wrapper around \c toDouble()
    *
    * \param text
    * \param caller Callers should use the \c Q_FUNC_INFO macro to supply this parameter
    */
   double toDouble(QString text, char const * const caller, bool * ok = nullptr);

   /**
    * \brief For a given string, determines whether it is just a number or a number plus units.
    *
    *        This is used as part of the mechanism to allow users to enter any relevant units in an input field.  Eg, if
    *        a field defaults to accepting grams, then entering a number will be interpreted as an amount in grams, but
    *        entering a number plus units, eg "0.5 kg" or "37mg" or "4 oz" "0.5 lb", etc, will convert the amount
    *        entered to the corresponding amount in grams.
    *
    *        Non-integer numbers can be entered using whatever decimal separator (ie '.' or ',') and digit grouping
    *        delimiter (usually ',', '.' or ' ') are configured on the user's system.  See
    *        https://en.wikipedia.org/wiki/Decimal_separator#Usage_worldwide and related links for which countries use
    *        which.
    *
    *        Thus this function accepts X,XXX.YZ (or X.XXX,YZ in locales where decimal comma is used instead of decimal
    *        point) as well as .YZ (or ,YZ) followed by some unit string
    *
    * \returns \c true if the supplied string has units, \c false otherwise
    */
   bool hasUnits(QString qstr);

   /**
    * \brief Return type for \c findNumber
    */
   struct NumberInText {
      //! The number, including its sign, if any
      double value;
      //! Where in the text the number (including its sign, if any) starts
      qsizetype start;
      //! Index of the first character after the number
      qsizetype end;
   };

   /**
    * \brief Find the first number in some text typed in by the user.  This is a lot more forgiving than \c toDouble.
    *        Specifically:
    *
    *           • Either '.' or ',' is accepted as the decimal separator, whatever the locale, \b unless what the user
    *             typed is a valid way of writing a whole number with thousands separators in the current locale.  Eg
    *             "5,2" is always 5.2, but "1,500" is 1500 in the USA and 1.5 in France.  Note that "0,750" is always
    *             0.75, because no-one writes a thousands separator after a leading 0.
    *           • Spaces and apostrophes are always accepted as thousands separators, eg "1 000" and "1'000".
    *           • Common fractions are accepted, eg "1/2", "1 1/2", "½" and "1½".
    *           • The number can be negative.  (It is for the caller to decide whether this is valid.)
    *
    * \param text
    * \param locale This is a parameter mainly so that we can unit test different locales
    *
    * \return \c std::nullopt if there is no number, or if the first thing that looks like a number does not make sense
    *         (eg "1.2.3")
    */
   std::optional<NumberInText> findNumber(QString const & text, QLocale const & locale = Localization::getLocale());

   /**
    * \brief Load default translation file if necessary (usually only the first time ever the software is run).
    */
   void loadTranslations();

   /**
    * \brief Load localization settings from persistent storage, including the language setting from the previous run.
    */
   void loadSettings();

   /**
    * \brief Save localization settings to persistent storage, including current language setting.
    */
   void saveSettings();
}

#endif