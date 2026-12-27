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

#include <QString>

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

   /**
    * \brief When the user chooses a unit for a particular field, we store the name of that unit in
    *        \c Measurement::Units::unitStringMapping (eg "us_quarts").  However, in config files before version 3, we
    *        stored its position in the list of units for the \c UnitSystem (eg "scaleLarge").  This function takes
    *        either type of value and returns a unit name (or empty string if we can't make sense of the value).
    *
    *        We can't do this in \c migrate because nothing in the config file tells us which \c PhysicalQuantity a field
    *        holds, and thus which list of units to look in.  Instead, old values stay in the config file until the next
    *        time the user chooses a unit for the field in question, and \c SmartAmounts calls this function when it reads
    *        them.
    *
    * \param savedValue
    * \param unitSystemName  \c Measurement::UnitSystem::uniqueName of the \c UnitSystem used for the field
    */
   QString unitNameFromSavedValue(QString const & savedValue, QString const & unitSystemName);
}

#endif
