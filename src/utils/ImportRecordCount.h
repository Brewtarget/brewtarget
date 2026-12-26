/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * utils/ImportRecordCount.h is part of Brewtarget, and is copyright the following authors 2020-2026:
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
#ifndef UTILS_IMPORTRECORDCOUNT_H
#define UTILS_IMPORTRECORDCOUNT_H
#pragma once

#include <QCoreApplication> // For Q_DECLARE_TR_FUNCTIONS
#include <QMap>
#include <QString>
#include <QStringList>
#include <QTextStream>

/**
 * \brief This class keeps tallies of records processed in loading a JSON or XML document so that we can tell the
 *        user how many objects (hops, recipes, etc) we (a) skipped over (eg because they were duplicates) and (b)
 *        loaded successfully.  (We don't need to do this for exports as there's no duplicate management to do in that
 *        direction.)
 *
 * Note that we use a QMap and not a QHash here as it's nice to be able to run through the keys in alphabetical
 * order when generating the summary message for the user.  (See eg code in xml/XmlCoding.cpp that does this.)
 */
class ImportRecordCount {
   // Per https://doc.qt.io/qt-5/i18n-source-translation.html#translating-non-qt-classes, this gives us a tr() function
   // without having to inherit from QObject.
   Q_DECLARE_TR_FUNCTIONS(ImportRecordCount)

public:
   //! \brief How to show the things that have the same warning
   enum class ListStyle {
      Inline, //!< All on the same line, separated by commas.  Good for short things, such as names.
      Bullets //!< Each one on its own line
   };

   ImportRecordCount();

   /**
    * \brief Call this to mark that we skipped over a record
    * \param recordName The name of the record (typically the class name of the object being read in).  This will be
    *                   rendered in lower case in \c writeToUserMessage.
    *                   TBD could we enhance to do this in the user's language (eg "hop" "houblon", "hopfen"?
    */
   void skipped(QString recordName);

   /**
    * \brief Call this to mark that we successfully saved a record
    * \param recordName The name of the record (typically the class name of the object being read in).  This will be
    *                   rendered in lower case in \c writeToUserMessage.
    *                   TBD could we enhance to do this in the user's language (eg "hop" "houblon", "hopfen"?
    */
   void processedOk(QString recordName);

   /**
    * \brief Call this to mark that we successfully saved a record, but had to change something in it that the user
    *        should know about.  (This is in addition to calling \c processedOk.)
    * \param warning    Description, already translated, of what we did, worded so that it makes sense when followed by
    *                   a colon and a list of names -- eg "These fermentables have no yield in the file, so it has been
    *                   set to 0".  Records with the same warning are grouped together.
    * \param item       The name, or other description, of the individual thing we changed -- eg "Pale Malt"
    * \param listStyle  Should be the same for all items with the same warning
    */
   void changedOnImport(QString const & warning, QString const & item, ListStyle const listStyle = ListStyle::Inline);

   /**
    * \brief Construct a user-readable string summarising how many records of each type were skipped and/or successfully
    *        processed, plus any warnings from \c changedOnImport.  (If everything was skipped, because it was already in
    *        the database, then the warnings aren't of any interest, so we don't show them.)
    * \param userMessage Where to write the text suitable for showing on-screen to the user
    * \return \b false if no records at all were skipped or processed, \b true otherwise
    */
   bool writeToUserMessage(QTextStream & userMessage);

private:
   QMap<QString, int> skips;
   QMap<QString, int> oks;
   //! What we need to know about each warning
   struct WarningDetails {
      QStringList items     = {}; //!< Names or descriptions of the things to which the warning applies
      ListStyle   listStyle = ListStyle::Inline;
   };
   QMap<QString, WarningDetails> warnings; //!< Key is the text of the warning
};

#endif