/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * Localization.cpp is part of Brewtarget, and is copyright the following authors 2011-2026:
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
#include "Localization.h"

#include <algorithm>
#include <memory>

#include <QApplication> // For qApp
#include <QDebug>
#include <QDir>
#include <QLibraryInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QStringList>
#include <QTranslator>

#include "Application.h"
#include "Logging.h"
#include "config/PersistentSettings.h"
#include "model/NamedEntity.h"
#include "utils/BtStringConst.h"

//
// Anonymous namespace for constants, global variables and functions used only in this file
//
namespace {

   Localization::NumericDateFormat dateFormat = Localization::YearMonthDay;

   QString currentLanguageCode{""};
   QLocale currentLanguageLocale{};

   //
   // It's not super-well explained in the Qt documentation (or the wiki article at
   // https://wiki.qt.io/How_to_create_a_multi_language_application), but there are, typically, two sets of translation
   // files:
   //    - The application's own *.qm translation files (in our case bt-*.qm) that are generated from its *.ts files and
   //      (should ideally) contain translations of all the application-specific text.
   //    - Qt's own qt_*.qm translation files that ship with the Qt framework and contain translations for Qt's buttons,
   //      dialog boxes, error messages and so on.
   //
   // So, we need one translator for each of these two sets of files.  When we change languages, we have to reload each
   // one.
   //
   // (I wish I could say huge thought and cleverness went into making these two variable names the same length, but it
   // was more luck than judgement!)
   //
   QTranslator qtFrameworkTranslator;
   QTranslator applicationTranslator;

   /**
    * \brief This is basically a wrapper around (one of the overloads of) \c QTranslator::load.
    *
    *        As explained at https://doc.qt.io/qt-6/qtranslator.html#load-1, the \c QTranslator::load function does a
    *        fair bit of logic to try to find the "best match" translation file.  Eg, in a locale with UI languages
    *        "fr_CA" and "en", then, given prefix "qt_" and suffix ".qm", it will look for:
    *           qt_fr_CA.qm
    *           qt_fr_ca.qm
    *           qt_fr_CA
    *           qt_fr_ca
    *           qt_fr.qm
    *           qt_fr
    *           qt_en.qm
    *           qt_en
    */
   void loadTranslator(QTranslator   & translator,
                       QLocale const & locale,
                       QString const & filenamePrefix,
                       QDir    const & directory) {
      // We have to remove the old translator before we load the new one
      if (!translator.isEmpty()) {
         qApp->removeTranslator(&translator);
      }

      // Qt logging output stream pads everything with spaces by default, so we do our own concatenation here where we
      // don't want the extra spaces.
      QString message{};
      QTextStream messageAsStream{&message};
      messageAsStream <<
         filenamePrefix << "*.qm translations for locale " << locale.name() << " with language list " <<
         locale.uiLanguages().join(", ") << " from " << directory.canonicalPath();

      qInfo() << Q_FUNC_INFO << "Loading" << message;
      if (translator.load(locale, filenamePrefix, "", directory.canonicalPath(), ".qm")) {
         qInfo() << Q_FUNC_INFO << "Loaded" << translator.language() << "translations from" << translator.filePath();
         qApp->installTranslator(&translator);
      } else {
         qWarning() << Q_FUNC_INFO << "Unable to load" << message;
      }

      return;
   }

   QLocale initSystemLocale() {
      auto systemLocale = QLocale::system();

      QStringList uiLanguages = systemLocale.uiLanguages();
      qInfo() << Q_FUNC_INFO << "System locale" << systemLocale << "with UI languages" << uiLanguages;

      //
      // At the moment, you need to manually edit the config file to set a forced locale (which is a step up from having
      // to hard-code something and recompile).  Potentially in future we'll allow this to be set via the UI.
      //
      // Per the Qt doco, the meaningful part of the specifier for a locale has the format
      // "language[_script][_territory]" or "C", where:
      //
      //    - language is a lowercase, two-letter, ISO 639 language code (also some three-letter codes),
      //    - script is a titlecase, four-letter, ISO 15924 script code (eg Latn, Cyrl, Hebr)
      //    - territory is an uppercase, two-letter, ISO 3166 territory code (also "419" as defined by United Nations),
      //
      // The separator can be either underscore (the standard) or a minus sign (as used in Java).
      //
      // If the string violates the locale format, or language is not a valid ISO 639 code, the "C" locale is used
      // instead.  If territory is not present, or is not a valid ISO 3166 code, the most appropriate territory is
      // chosen for the specified language.
      //
      // So, eg, to force French/France locale, add the following line to the [General] section of the
      // xxxPersistentSettings.conf file:
      //    forcedLocale=fr_FR
      //
      if (PersistentSettings::contains_ck(PersistentSettings::Names::forcedLocale)) {
         QString forcedLocaleName = PersistentSettings::value_ck(PersistentSettings::Names::forcedLocale, "").toString();
         QLocale forcedLocale{forcedLocaleName};
         qInfo() <<
            Q_FUNC_INFO << "Read config setting" << PersistentSettings::Names::forcedLocale << "=" <<
            forcedLocaleName << "so overriding system locale" << systemLocale << "with" << forcedLocale <<
            "with UI languages" << forcedLocale.uiLanguages();
         // This probably isn't needed, but should force this locale into places where QLocale::system() is being called
         // instead of Localization::getLocale().  Note that QLocale::setDefault() is not reentrant, but that's OK as
         // we are guaranteed to be single-threaded here.
         QLocale::setDefault(forcedLocale);
         return forcedLocale;
      }
      return systemLocale;
   }

}

//
// NOTE that when we add a new language, we need to:
//    - Update the list below
//    - Create a new bt_*.ts file in the ../translations directory
//    - Create a new flag svg in the ../images directory
//    - Add a file alias for the new flag in ../resources.qrc
//    - Add the name of the new bt_*.ts file to both ../CMakeLists.txt and ../meson.build
//
// For a language with more than one UI variant, such as Portuguese, give each variant its own language code
// (eg "pt-BR" and "pt-PT") and its own bt_*.ts file.
//
QVector<Localization::LanguageInfo> const & Localization::languageInfo() {
   //
   // We can't safely construct this object until the Qt resource system has started up, so we use a Meyers Singleton
   // rather than just have clients directly reference statically initialised object.
   //
   static const QVector<Localization::LanguageInfo> languageInfos {
      //
      // The order here is alphabetical by language name in English (eg "German" rather then "Deutsch").  This is the
      // same as the order of the QLocale::Language enum values (see https://doc.qt.io/qt-6/qlocale.html#Language-enum).
      //
      // TODO: one day it would be nice to sort this at run-time by the name in whatever the currently-set language is.
      //
      // Some languages are spoken in more than one country.  Often, eg as with English and French, the regional
      // variations are small enough that do not bother with multiple variants.  Eg, although British English has
      // "colour" where American English would have "color", we do not bother with multiple English translations.
      // Similarly although a Canadian French speaker would say "la fin de semaine" instead of "le week-end" used by
      // European French speakers, each would easily understand the other.
      //
      // However, in some cases the differences are large enough to warrant separate translations -- eg Portuguese
      // differs between Brazil and Portugal not only in vocabulary but also in certain grammatical constructions.  So
      // we offer two variants of Portuguese.
      //
      // For languages, or language variants, that are spoken in more than one country, we usually choose the flag for
      // the country where that language has been spoken the longest (eg France for French).  Thus although we favour
      // US spellings in English (because it's the most widely used variant of the language), we show the British flag
      // here (because that's where the language has been spoken the longest).
      //
      {QLocale::Basque         , QLocale::AnyTerritory, "eu"   , QIcon{":/images/flagBasque.svg"     }, "Basque"                 , QObject::tr("Basque"                 )},
      {QLocale::Catalan        , QLocale::AnyTerritory, "ca"   , QIcon{":/images/flagCatalonia.svg"  }, "Catalan"                , QObject::tr("Catalan"                )},
      {QLocale::Chinese        , QLocale::AnyTerritory, "zh"   , QIcon{":/images/flagChina.svg"      }, "Chinese"                , QObject::tr("Chinese"                )},
      {QLocale::Czech          , QLocale::AnyTerritory, "cs"   , QIcon{":/images/flagCzech.svg"      }, "Czech"                  , QObject::tr("Czech"                  )},
      {QLocale::Danish         , QLocale::AnyTerritory, "da"   , QIcon{":/images/flagDenmark.svg"    }, "Danish"                 , QObject::tr("Danish"                 )},
      {QLocale::Dutch          , QLocale::AnyTerritory, "nl"   , QIcon{":/images/flagNetherlands.svg"}, "Dutch"                  , QObject::tr("Dutch"                  )},
      {QLocale::English        , QLocale::AnyTerritory, "en"   , QIcon{":/images/flagUK.svg"         }, "English"                , QObject::tr("English"                )},
      {QLocale::Estonian       , QLocale::AnyTerritory, "et"   , QIcon{":/images/flagEstonia.svg"    }, "Estonian"               , QObject::tr("Estonian"               )},
      {QLocale::French         , QLocale::AnyTerritory, "fr"   , QIcon{":/images/flagFrance.svg"     }, "French"                 , QObject::tr("French"                 )},
      {QLocale::Galician       , QLocale::AnyTerritory, "gl"   , QIcon{":/images/flagGalicia.svg"    }, "Galician"               , QObject::tr("Galician"               )},
      {QLocale::German         , QLocale::AnyTerritory, "de"   , QIcon{":/images/flagGermany.svg"    }, "German"                 , QObject::tr("German"                 )},
      {QLocale::Greek          , QLocale::AnyTerritory, "el"   , QIcon{":/images/flagGreece.svg"     }, "Greek"                  , QObject::tr("Greek"                  )},
      {QLocale::Hungarian      , QLocale::AnyTerritory, "hu"   , QIcon{":/images/flagHungary.svg"    }, "Hungarian"              , QObject::tr("Hungarian"              )},
      {QLocale::Italian        , QLocale::AnyTerritory, "it"   , QIcon{":/images/flagItaly.svg"      }, "Italian"                , QObject::tr("Italian"                )},
      {QLocale::Latvian        , QLocale::AnyTerritory, "lv"   , QIcon{":/images/flagLatvia.svg"     }, "Latvian"                , QObject::tr("Latvian"                )},
      {QLocale::NorwegianBokmal, QLocale::AnyTerritory, "nb"   , QIcon{":/images/flagNorway.svg"     }, "Norwegian Bokmål"       , QObject::tr("Norwegian Bokmål"       )},
      {QLocale::Polish         , QLocale::AnyTerritory, "pl"   , QIcon{":/images/flagPoland.svg"     }, "Polish"                 , QObject::tr("Polish"                 )},
      {QLocale::Portuguese     , QLocale::Brazil      , "pt-BR", QIcon{":/images/flagBrazil.svg"     }, "Portuguese (Brazil)"    , QObject::tr("Portuguese (Brazil)"    )},
      {QLocale::Portuguese     , QLocale::Portugal    , "pt-PT", QIcon{":/images/flagPortugal.svg"   }, "Portuguese (Portugal)"  , QObject::tr("Portuguese (Portugal)"  )},
      {QLocale::Russian        , QLocale::AnyTerritory, "ru"   , QIcon{":/images/flagRussia.svg"     }, "Russian"                , QObject::tr("Russian"                )},
      {QLocale::Serbian        , QLocale::AnyTerritory, "sr"   , QIcon{":/images/flagSerbia.svg"     }, "Serbian"                , QObject::tr("Serbian"                )},
      {QLocale::Spanish        , QLocale::AnyTerritory, "es"   , QIcon{":/images/flagSpain.svg"      }, "Spanish"                , QObject::tr("Spanish"                )},
      {QLocale::Swedish        , QLocale::AnyTerritory, "sv"   , QIcon{":/images/flagSweden.svg"     }, "Swedish"                , QObject::tr("Swedish"                )},
      {QLocale::Turkish        , QLocale::AnyTerritory, "tr"   , QIcon{":/images/flagTurkey.svg"     }, "Turkish"                , QObject::tr("Turkish"                )},
   };
   return languageInfos;
};

QLocale const & Localization::getLocale() {
   //
   // Note that we can't use std::call_once to initialise systemLocale because it runs too early, ie before
   // PersistentSettings has been initialised.  Using a static local variable is thread-safe and (at the cost of a very
   // small runtime overhead) means that the variable will not be initialised until the first call of this function
   // (which should be after PersistentSettings::initialise() has been called).
   //
   Q_ASSERT(PersistentSettings::isInitialised());
   static QLocale systemLocale = initSystemLocale();

   return systemLocale;
}

EnumStringMapping const Localization::numericDateFormatStringMapping {
   {Localization::YearMonthDay, "YearMonthDay"},
   {Localization::DayMonthYear, "DayMonthYear"},
   {Localization::MonthDayYear, "MonthDayYear"},
};

// We use the OptionDialog translation context because that is where these are shown (and, historically, where they were
// defined, so we already have translations for them there)
EnumDisplayNameMapping const Localization::numericDateFormatDisplayNames {"OptionDialog", {
   {Localization::YearMonthDay, QT_TRANSLATE_NOOP("OptionDialog", "YYYY-mm-dd")},
   {Localization::DayMonthYear, QT_TRANSLATE_NOOP("OptionDialog", "dd-mm-YYYY")},
   {Localization::MonthDayYear, QT_TRANSLATE_NOOP("OptionDialog", "mm-dd-YYYY")},
}};

void Localization::setDateFormat(NumericDateFormat newDateFormat) {
   dateFormat = newDateFormat;
   return;
}

Localization::NumericDateFormat Localization::getDateFormat() {
   return dateFormat;
}

QString Localization::numericToStringDateFormat(NumericDateFormat numericDateFormat) {
   switch (numericDateFormat) {
      case Localization::MonthDayYear:
         return "MM-dd-yyyy";
         break;
      case Localization::DayMonthYear:
         return "dd-MM-yyyy";
         break;
      default:
      case Localization::YearMonthDay:
         return "yyyy-MM-dd";
   }
}

QString Localization::displayDate(QDate const& date) {
   return date.toString(Localization::getLocale().dateFormat(QLocale::ShortFormat));
}

QString Localization::displayDateUserFormated(QDate const & date) {
   QString format = Localization::numericToStringDateFormat(dateFormat);
   return date.toString(format);
}

QString Localization::displayDateUserFormated(std::optional<QDate> const & date) {
   if (!date) {
      return "-";
   }
   return Localization::displayDateUserFormated(*date);
}


namespace {
   Localization::LanguageInfo const * languageInfoForCode(QString const & languageCode) {
      QVector<Localization::LanguageInfo> const & languageInfos {Localization::languageInfo()};
      auto const match = std::find_if(
         languageInfos.begin(),
         languageInfos.end(),
         [& languageCode](auto const & record) { return languageCode == record.languageCode; }
      );
      if (match == languageInfos.end()) {
         return nullptr;
      }
      return &(*match);
   }

   QLocale localeForLanguageCode(QString const & languageCode) {
      if (auto const * info = languageInfoForCode(languageCode)) {
         if (info->qtTerritory == QLocale::AnyTerritory) {
            return QLocale{static_cast<QLocale::Language>(info->qtLanguageCode)};
         }
         return QLocale{static_cast<QLocale::Language>(info->qtLanguageCode),
                        static_cast<QLocale::Territory>(info->qtTerritory)};
      }
      return QLocale{languageCode};
   }

   QString languageCodeForLocale(QLocale const & locale) {
      if (QString const portugueseCode = Localization::portugueseLanguageCode(locale); !portugueseCode.isEmpty()) {
         return portugueseCode;
      }

      QVector<Localization::LanguageInfo> const & languageInfos {Localization::languageInfo()};
      auto const match = std::find_if(
         languageInfos.begin(),
         languageInfos.end(),
         [& locale](auto const & record) { return locale.language() == record.qtLanguageCode; }
      );
      if (match == languageInfos.end()) {
         return QString{};
      }
      return match->languageCode;
   }

   QLocale applicationLocale(QLocale const & locale, QDir const & directory) {
      // Qt cannot infer that e.g. pt-AO should use bt_pt_PT.qm. Only substitute a Portuguese
      // variant if it is the first available preference, preserving Qt's normal lookup otherwise.
      for (QString const & tag : locale.uiLanguages()) {
         QLocale const preference{tag};
         QString catalogCode = languageCodeForLocale(preference);
         catalogCode.replace('-', '_');
         if (catalogCode.isEmpty() || !directory.exists(QString{"bt_%1.qm"}.arg(catalogCode))) {
            continue;
         }
         if (preference.language() == QLocale::Portuguese) {
            return QLocale{catalogCode};
         }
         break;
      }
      return locale;
   }
}

[[nodiscard]] QString Localization::portugueseLanguageCode(QLocale const & locale) {
   if (locale.language() != QLocale::Portuguese) {
      return QString{};
   }
   // QLocale gives a bare Portuguese locale the Brazil territory.  Portugal and the other Portuguese-speaking
   // territories use European Portuguese.
   if (locale.territory() == QLocale::Brazil) {
      return QString{"pt-BR"};
   }
   return QString{"pt-PT"};
}

[[nodiscard]] QString Localization::canonicalLanguageCode(QString const & languageCode) {
   if (languageCode.isEmpty()) {
      return QString{};
   }

   // QLocale understands script and encoding suffixes, so "pt_Latn_BR" and "pt_BR.UTF-8" both become pt-BR.
   if (QString const portugueseCode = Localization::portugueseLanguageCode(QLocale{languageCode});
       !portugueseCode.isEmpty()) {
      return portugueseCode;
   }

   QString normalised = languageCode;
   normalised.replace('_', '-');
   QStringList const parts = normalised.split('-');
   QString const language = parts.at(0).toLower();
   QString const region = parts.size() > 1 ? parts.at(1).toUpper() : QString{};

   QString const candidate = region.isEmpty() ? language : language + '-' + region;
   if (languageInfoForCode(candidate)) {
      return candidate;
   }
   if (languageInfoForCode(language)) {
      return language;
   }
   return candidate;
}

[[nodiscard]] bool Localization::isSupportedLanguage(QString const & languageCode) {
   return languageInfoForCode(Localization::canonicalLanguageCode(languageCode)) != nullptr;
}


void Localization::setLanguage(QLocale const & newLanguageLocale) {
   //
   // The wording here is a bit stilted, but it's because a locale can have more than one UI language
   //
   qInfo() <<
      Q_FUNC_INFO << "Changing language from that for locale" << currentLanguageLocale << "to that for locale" <<
      newLanguageLocale;

   //
   // On Linux, because there is a built-in package manager, we don't ship the Qt framework translation files.  Provided
   // qt6-translations-l10n is installed, the Qt translation files will be in a standard location (eg
   // /usr/share/qt6/translations).
   //
   // On Windows and Mac, we have to package the Qt translation files with our application.  However, this is done
   // automatically for us by windeployqt and macdeployqt.  Eg the former puts Qt's translations in the application's
   // \bin\translations subdirectory.
   //
   // In all cases, our own translations live in a different folder.
   //
   static const QDir qtFrameworkTranslationsDir{QLibraryInfo::path(QLibraryInfo::TranslationsPath)};
   static const QDir applicationTranslationsDir{Application::getResourceDir().canonicalPath() + "/translations_qm"};
   // Keep the system locale's ordered UI languages, which can differ from its regional language.  Use the same catalog
   // locale for Qt's translations, so eg pt-AO can load qt_pt_PT.qm where that file is installed.
   QLocale const catalogLocale = applicationLocale(newLanguageLocale, applicationTranslationsDir);
   loadTranslator(qtFrameworkTranslator, catalogLocale, "qt_", qtFrameworkTranslationsDir);
   loadTranslator(applicationTranslator, catalogLocale, "bt_", applicationTranslationsDir);
   currentLanguageLocale = newLanguageLocale;

   currentLanguageCode = Localization::canonicalLanguageCode(applicationTranslator.language());
   if (!Localization::isSupportedLanguage(currentLanguageCode)) {
      // A catalog may be missing or have no target language metadata.
      currentLanguageCode = languageCodeForLocale(catalogLocale);
      if (currentLanguageCode.isEmpty()) {
         qWarning() <<
            Q_FUNC_INFO << "Could not deduce language from locale" << newLanguageLocale << ".  This may be a bug!";
         qDebug().noquote() << Q_FUNC_INFO << Logging::getStackTrace();
      }
   }
   qDebug() << Q_FUNC_INFO << "currentLanguageCode" << currentLanguageCode;
   return;
}

void Localization::setLanguage(QString const & languageCode) {
   QString const canonicalCode = Localization::canonicalLanguageCode(languageCode);
   if (!Localization::isSupportedLanguage(canonicalCode)) {
      //
      // This could be a coding error or could be bad data in a config file.  Either way, we can safely continue.
      // If it's a coding error then it's useful to have the stack trace.
      //
      qWarning() <<
         Q_FUNC_INFO << "Ignoring request to set language to" << languageCode << "as not in translations list";
      qDebug().noquote() << Q_FUNC_INFO << Logging::getStackTrace();
      return;
   }

   qInfo() << Q_FUNC_INFO << "Changing language from" << currentLanguageCode << "to" << canonicalCode;
   Localization::setLanguage(localeForLanguageCode(canonicalCode));
   // Normally the QLocale overload of Localization::setLanguage should be able to work out what language was set, but,
   // if not, we can say at least what we are trying to set!
   if (currentLanguageCode.isEmpty()) {
      currentLanguageCode = canonicalCode;
   }

   if (currentLanguageCode != canonicalCode) {
      qWarning() <<
         Q_FUNC_INFO << "Attempt to set language to" << canonicalCode << "actually resulted in setting it to" <<
         currentLanguageCode;
   }

   return;
}

QString Localization::getCurrentLanguage() {
   return currentLanguageCode;
}

QString Localization::getSystemLanguage() {
   QLocale const & locale {Localization::getLocale()};
   qDebug() << Q_FUNC_INFO << "Locale:" << locale;
   if (QString const languageCode = languageCodeForLocale(locale); !languageCode.isEmpty()) {
      return languageCode;
   }
   // QLocale::name() is of the form language_territory,
   // where 'language' is a lowercase 2-letter ISO 639-1 language code,
   // and 'territory' is an uppercase 2-letter ISO 3166 territory code.
   return locale.name().split("_")[0];
}

QString Localization::nameForMidSentence(QString const & name, QString const & languageCode) {
   QString const canonicalCode = Localization::canonicalLanguageCode(languageCode);
   if (canonicalCode == "de") {
      return name;
   }
   // We use QLocale::toLower rather than QString::toLower because the rules are different in some languages.  In
   // particular, in Turkish, the lower case version of "I" is "ı", and "i" is the lower case version of "İ".
   return localeForLanguageCode(canonicalCode.isEmpty() ? languageCode : canonicalCode).toLower(name);
}

bool Localization::hasUnits(QString qstr) {
   QString decimal = QRegularExpression::escape(Localization::getLocale().decimalPoint());
   QString grouping = QRegularExpression::escape(Localization::getLocale().groupSeparator());

   QRegularExpression amtUnit("((?:\\d+" + grouping + ")?\\d+(?:" + decimal + "\\d+)?|" + decimal + "\\d+)\\s*(\\w+)?");
   QRegularExpressionMatch match = amtUnit.match(qstr);

   // We could use hasCaptured here, but for debugging it's helpful to be able to show what we matched.
   QString const units = match.captured(2);
   bool const result = units.size() > 0;
   qDebug() << Q_FUNC_INFO << qstr << (result ? "has" : "does not have") << "units:" << units;

   return result;
}

std::optional<Localization::NumberInText> Localization::findNumber(QString const & text, QLocale const & locale) {
   //
   // All functions in QRegularExpression are reentrant, so it should be safe to use as a shared const in multi-threaded
   // code.
   //
   // UseUnicodePropertiesOption means that "\\s" includes the various non-breaking spaces that QLocale uses as
   // thousands separators in some locales.  (It also means "\\d" would include digits that QString::toDouble cannot
   // parse, which is why we use "[0-9]" instead.)
   //
   static QRegularExpression const numberRegExp {
      // Hyphen, non-breaking hyphen, en dash, or real minus sign
      "(?<sign>[\\-\\x{2011}\\x{2013}\\x{2212}]\\s*)?"
      "(?:"
         // Fraction, eg "1/2" or "1 1/2".  We only allow the denominators that people use for measuring things, as
         // something such as "10/20" is more likely to be a range.
         "(?:(?<wholePart>[0-9]+)\\s+)?(?<numerator>[0-9]{1,2})\\s*[/\\x{2044}]\\s*"
            "(?<denominator>16|8|4|3|2)(?![0-9.,])|"
         // Fraction as a single character, eg "½" or "1½"
         "(?<wholePart2>[0-9]+)?\\s*(?<fraction>[¼½¾⅓⅔⅛⅜⅝⅞])|"
         // Spaces or apostrophes as thousands separators, eg "1 000,5"
         "(?<spaced>[0-9]{1,3}(?:[\\s'’][0-9]{3})+(?![0-9])(?:[.,][0-9]+)?)|"
         // Everything else: we'll work out below what any dots and commas mean
         "(?<plain>[0-9]+(?:[.,][0-9]+)*|(?<![\\p{L}/])[.,][0-9]+)"
      ")",
      QRegularExpression::UseUnicodePropertiesOption
   };

   QRegularExpressionMatch const match = numberRegExp.match(text);
   if (!match.hasMatch()) {
      return std::nullopt;
   }

   double value = 0.0;
   if (match.hasCaptured(u"numerator")) {
      double const numerator   = match.captured(u"numerator"  ).toDouble();
      double const denominator = match.captured(u"denominator").toDouble();
      if (numerator >= denominator) {
         return std::nullopt;
      }
      value = match.captured(u"wholePart").toDouble() + numerator / denominator;

   } else if (match.hasCaptured(u"fraction")) {
      static QMap<QString, double> const fractions {
         {"¼", 1.0/4.0}, {"½", 1.0/2.0}, {"¾", 3.0/4.0},
         {"⅓", 1.0/3.0}, {"⅔", 2.0/3.0},
         {"⅛", 1.0/8.0}, {"⅜", 3.0/8.0}, {"⅝", 5.0/8.0}, {"⅞", 7.0/8.0},
      };
      value = match.captured(u"wholePart2").toDouble() + fractions.value(match.captured(u"fraction"));

   } else {
      bool const isSpaced = match.hasCaptured(u"spaced");
      QString digits = match.captured(isSpaced ? u"spaced" : u"plain");
      if (isSpaced) {
         static QRegularExpression const spacesAndApostrophes{"[\\s'’]",
                                                              QRegularExpression::UseUnicodePropertiesOption};
         digits.remove(spacesAndApostrophes);
      }

      //
      // The last dot or comma is the decimal separator, unless it's a thousands separator
      //
      qsizetype const lastDot   = digits.lastIndexOf('.');
      qsizetype const lastComma = digits.lastIndexOf(',');
      qsizetype const lastSeparator = std::max(lastDot, lastComma);

      // Usually groups are 3 digits, but, eg, in India, all except the last one are 2 digits
      static QRegularExpression const thousandsRegExp{"^[1-9][0-9]{0,2}(?:([.,])[0-9]{2,3}(?:\\1[0-9]{2,3})*)?$"};
      static QRegularExpression const lastGroupRegExp{"[.,][0-9]{3}$"};
      auto const isValidWithThousands = [](QString const & number) {
         return thousandsRegExp.match(number).hasMatch() && lastGroupRegExp.match(number).hasMatch();
      };

      QString wholePart = digits;
      QString decimalPart;
      if (lastSeparator >= 0) {
         QChar const separator = digits.at(lastSeparator);
         bool const isDecimal =
            // We have both dots and commas, or we already saw some thousands separators
            (lastDot >= 0 && lastComma >= 0) || isSpaced ||
            // We have exactly one dot or comma, and it can't be a thousands separator
            (digits.count(separator) == 1 &&
             (separator != locale.groupSeparator() || !isValidWithThousands(digits)));
         if (isDecimal) {
            wholePart   = digits.left(lastSeparator);
            decimalPart = digits.mid(lastSeparator + 1);
         }
      }

      if (wholePart.contains('.') || wholePart.contains(',')) {
         if (!isValidWithThousands(wholePart)) {
            qDebug() << Q_FUNC_INFO << "Unable to make sense of" << digits;
            return std::nullopt;
         }
         wholePart.remove('.').remove(',');
      }

      bool parsedOk = false;
      value = QString{"%1.%2"}.arg(wholePart.isEmpty() ? "0" : wholePart,
                                   decimalPart.isEmpty() ? "0" : decimalPart).toDouble(&parsedOk);
      if (!parsedOk) {
         return std::nullopt;
      }
   }

   // The check for 0 is because we don't want to end up displaying "-0"
   if (match.hasCaptured(u"sign") && value != 0.0) {
      value = -value;
   }

   return NumberInText{value, match.capturedStart(), match.capturedEnd()};
}

double Localization::toDouble(QString text, bool * ok) {
   // Try system locale first
   bool success = false;
   double ret = 0.0;

   try {
      QLocale sysDefault = QLocale();
      ret = sysDefault.toDouble(text, &success);

      // If we failed, try C locale (ie what QString now does by default)
      if (!success) {
         ret = text.toDouble(&success);
      }
   } catch (std::invalid_argument const & ex) {
      qWarning() << Q_FUNC_INFO << "Could not parse" << text << "as number:" << ex.what();
   } catch(std::out_of_range const & ex) {
      qWarning() << Q_FUNC_INFO << "Out of range parsing" << text << "as number:" << ex.what();
   }

   // If we were asked to return the success, return it here.
   if (ok != nullptr) {
      *ok = success;
   }

   // Whatever we got, we return it
   return ret;
}

double Localization::toDouble(NamedEntity const & element,
                              BtStringConst const & propertyName,
                              char const * const caller) {
   if (element.property(*propertyName).canConvert<QString>()) {
      // Get the amount
      QString value = element.property(*propertyName).toString();
      bool ok = false;
      double amount = Localization::toDouble(value, &ok);
      if (!ok) {
         qWarning() << Q_FUNC_INFO << "(Called from" << caller << "): could not convert" << value << "to double";
      }
      return amount;
   }

   // If the supplied property couldn't be converted to a string then we assume it also could not be converted to a
   // number and return 0.
   return 0.0;
}

double Localization::toDouble(QString text, char const * const caller, bool * ok) {
   bool success = false;
   double ret = Localization::toDouble(text, &success);

   if (!success) {
      qWarning() << Q_FUNC_INFO << "(Called from" << caller << "): could not convert" << text << "to double";
   }

   if (ok) {
      *ok = success;
   }

   return ret;
}


void Localization::loadTranslations() {
   // TBD: Not sure if we really need this check here, but it's not hurting anything.
   if (!qApp) {
      return;
   }

   // If Localization::loadSettings() has already set the language, then we don't need to do anything here.  Otherwise,
   // by default, we'll try to use the language of the system locale.
   if (currentLanguageCode.isEmpty()) {
      QLocale systemLocale = Localization::getLocale();
      qInfo() << Q_FUNC_INFO << "Setting language based on system locale:" << systemLocale;
      Localization::setLanguage(systemLocale);
      // If that didn't work then we'll try getting the system language directly.
      if (currentLanguageCode.isEmpty()) {
         Localization::setLanguage(Localization::getSystemLanguage());
      }
   }

   return;
}

void Localization::loadSettings() {

   if (PersistentSettings::contains_ck(PersistentSettings::Names::language)) {
      // It can be that the config file contains an empty setting for language ("language="), in which case we should
      // ignore it
      QString savedLanguage = PersistentSettings::value_ck(PersistentSettings::Names::language, "").toString();
      if (!savedLanguage.isEmpty()) {
         qInfo() << Q_FUNC_INFO << "Config file requests language as" << savedLanguage;
         Localization::setLanguage(savedLanguage);
      }
   }

   PersistentSettings::readEnum(PersistentSettings::Names::date_format,
                                Localization::numericDateFormatStringMapping,
                                dateFormat,
                                Localization::YearMonthDay);
   return;
}

void Localization::saveSettings() {
   PersistentSettings::insert_ck(PersistentSettings::Names::language   , currentLanguageCode);
   PersistentSettings::insert_ck(PersistentSettings::Names::date_format, Localization::numericDateFormatStringMapping[dateFormat]);
   return;
}