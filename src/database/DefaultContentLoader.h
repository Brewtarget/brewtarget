/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * database/DefaultContentLoader.h is part of Brewtarget, and is copyright the following authors 2021-2024:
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
}
#endif