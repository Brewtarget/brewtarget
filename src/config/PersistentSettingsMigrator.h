/*======================================================================================================================
 * config/PersistentSettingsMigrator.h is part of Brewtarget, and is copyright the following authors 2019-2026:
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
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
#ifndef CONFIG_PERSISTENTSETTINGSMIGRATOR_H
#define CONFIG_PERSISTENTSETTINGSMIGRATOR_H
#pragma once

/**
 * \brief Brings settings saved by older versions of the software (see \c PersistentSettings) up to date.  This is to the
 *        config file what \c DatabaseSchemaHelper is to the database.
 *
 *        This is separate from \c PersistentSettings because the latter should not need to know what individual settings
 *        mean.
 */
namespace PersistentSettingsMigrator {

   //! \brief Current version of the config file.  To increase this, add a new function to the list in the .cpp file.
   extern int const latestVersion;

   /**
    * \brief Do whatever migrations are needed to get from the version of the config file we have to \c latestVersion.  If
    *        there is nothing to do, this does nothing.
    *
    *        This needs to be called \b after \c PersistentSettings::initialise and \b before we read settings that
    *        might need to be migrated.
    */
   void migrate();
}

#endif
