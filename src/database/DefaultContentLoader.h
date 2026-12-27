/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * database/DefaultContentLoader.h is part of Brewtarget, and is copyright the following authors 2021-2026:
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
#ifndef DATABASE_DEFAULTCONTENTLOADER_H
#define DATABASE_DEFAULTCONTENTLOADER_H
#pragma once

class BtSqlQuery;
class QSqlDatabase;
class QTextStream;

namespace DefaultContentLoader {
   /**
    * \brief Number of default content files available to load in. Increment every time we add a new default contents
    *        file (eg for new styles, ingredients, sample recipes, etc).
    */
   extern int const availableContentVersion;

   enum class UpdateResult {
      Failed     ,
      Succeeded  ,
      NothingToDo,
   };

   /**
    * \brief Populates (or updates) default Recipes, Hops, Styles, etc in the DB
    */
   UpdateResult updateContentIfNecessary(QSqlDatabase & db, QTextStream & userMessage);

   /**
    * \brief This is the last part of \c updateContentIfNecessary, called once all the files have been imported.  It moves
    *        newly-imported default Recipes to the right folder, removes the folder(s) they were in, and records in the DB
    *        that we're up-to-date on default content.  Either all of this gets written to the DB or none of it does.
    *
    *        It's a separate function so that we can unit test it.
    *
    * \param db
    * \param userMessage If there is an error, this is where we write a message to show to the user
    *
    * \return \c true if succeeded, \c false otherwise
    */
   bool tidyUpAfterImport(QSqlDatabase & db, QTextStream & userMessage);

   /**
    * \brief When we supplied them as BeerJSON (up to version 5.4.1), the hops in DefaultContent003 were missing their
    *        notes, and the BJCP 2021 styles in DefaultContent002 were missing their category numbers and letters.  (In
    *        both cases, the info was in the file but, because it was not where the BeerJSON standard says it should be, it
    *        did not get read in.)  If the user has these hops and styles, this function fills in what's missing.
    *
    *        We don't want to touch anything that the user has changed or created.  So:
    *           - We only fill in things that are blank.  We never overwrite anything.
    *           - For a hop, the name, origin, substitutes, and oil and cohumulone figures all have to be what we supplied.
    *             (We don't look at alpha and beta acids, because it's normal for the user to change these to match the hops
    *             they bought, and the notes we supplied still apply.  The exception is when we didn't supply any oil or
    *             cohumulone figures, in which case, we want something else to go on.)
    *           - For a style, the name, style guide and category have to be what we supplied.
    *
    *        This is called when upgrading the DB, rather than from \c updateContentIfNecessary.  Normally, we want DB
    *        upgrades to have hard-coded values, so that what they do does not change over time.  But, here, there is a lot
    *        of text, it's all in the files we supply, and, if we make corrections to it in future, then it's better to use
    *        the corrected version.
    *
    * \param q Used to run all the queries.  Any previous results from it are lost.
    *
    * \return \c false if there was a database error, \c true otherwise.  Not being able to read a default content file is
    *         logged but is not treated as an error, as it's not a reason to stop the user's database being upgraded.
    */
   bool fillInMissingDetails(BtSqlQuery & q);
}
#endif
