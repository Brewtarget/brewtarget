/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * database/Database.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Aidan Roberts <aidanr67@gmail.com>
 *   • A.J. Drobnich <aj.drobnich@gmail.com>
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Dan Cavanagh <dan@dancavanagh.com>
 *   • Jonatan Pålsson <jonatan.p@gmail.com>
 *   • Kregg Kemper <gigatropolis@yahoo.com>
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Maxime Lavigne <duguigne@gmail.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Samuel Östling <MrOstling@gmail.com>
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
#ifndef DATABASE_H
#define DATABASE_H
#pragma once

#include <memory> // For PImpl

#include <QCoreApplication>
#include <QDir>
#include <QSqlDatabase>
#include <QString>

#include "config.h"
#include "utils/EnumStringMapping.h"
#include "utils/NoCopy.h"

class BtStringConst;
class QTextStream;

/*!
 * \class Database
 *
 * \brief Handles connections to the database.
 *
 * This class is a sort-of singleton, in that there is one instance for each type of DB.
 */
class Database {
   // This macro allows us to use QObject::tr() in a class that don't inherit from QObject.
   Q_DECLARE_TR_FUNCTIONS(Database)

public:

   //! \brief Supported databases. I am not 100% sure I'm digging this
   //  solution, but this is more extensible than what I was doing previously
   enum class DbType {
      None      = 0,  // No Database -- a problem!
      SQLite    ,     // SQLite -- https://sqlite.org/
      PostgreSQL,     // PostgreSQL -- https://www.postgresql.org/
   };

   /*!
    * \brief Mapping between \c Database::DbType and string values suitable for serialisation
    */
   static EnumStringMapping const dbTypeStringMapping;

   /**
    * \brief Read, from \c PersistentSettings, which type of database the user wants to use.  Note that this can be
    *        different from what we're currently using, because a change here only takes effect when the program is
    *        restarted.
    *
    * \return Never returns \c DbType::None.  If there is no (valid) setting, then we default to \c DbType::SQLite.
    */
   static DbType getConfiguredDbType();

   //! \brief Write, to \c PersistentSettings, which type of database the user wants to use
   static void setConfiguredDbType(DbType const dbType);

   /*!
    * \brief Localised names of \c Database::DbType values suitable for displaying to the end user
    */
   static EnumDisplayNameMapping const dbTypeDisplayNames;

   //! The file name we use for our SQLite DB
   static QString const sqliteDbFileName;

   /*!
    * \brief This should be the ONLY way you get an instance.
    *
    * \param dbType Which type of database object you want to get.  If not specified (or set to Database::DbType::None)
    *               then the default configured type will be returned
    */
   static Database& instance(Database::DbType dbType = Database::DbType::None);

   /**
    * \brief Check for new default ingredients etc.  NB: This should be called \b after calling
    *        \c InitialiseAllObjectStores, and after the \c MainWindow is constructed.
    */
   void checkForNewDefaultData();

   /*! \brief Get the right database connection for the calling thread.
    *
    *         Note the following from https://doc.qt.io/qt-5/qsqldatabase.html#database:
    *            "An instance of QSqlDatabase represents [a] connection ... to the database. ... It is highly
    *            recommended that you do not keep a copy of [a] QSqlDatabase [object] around as a member of a class,
    *            as this will prevent the instance from being correctly cleaned up on shutdown."
    *
    *         Moreover, there can be multiple instances of a QSqlDatabase object for a single connection.  (Copying
    *         the object does not create a new connection, it just creates a new object that references the same
    *         underlying connection.)
    *
    *         Per https://doc.qt.io/qt-5/qsqldatabase.html#removeDatabase, ALL QSqlDatabase objects (and QSqlQuery
    *         objects) for a given database connection MUST be destroyed BEFORE the underlying database connection is
    *         removed from Qt's list of database connections (via QSqlDatabase::removeDatabase() static function),
    *         otherwise errors of the form "QSqlDatabasePrivate::removeDatabase: connection ... is still in use, all
    *         queries will cease to work" will be logged followed by messy raw data dumps (ie where binary data is
    *         written to the logs without interpretation).
    *
    *         Thus, all this function does really is (a) generate a thread-specific name for this thread's connection,
    *         (b) have create and register a new connection for this thread if none exists, (c) return a new stack-
    *         allocated QSqlDatabase object for this thread's DB connection.
    *
    *         Callers should not copy the returned QSqlDatabase object nor retain it for longer than is necessary.
    *
    * \return A stack-allocated \c QSqlDatabase object through which this thread's database connection can be accessed.
    */
   QSqlDatabase sqlDatabase() const;

   //! \brief Should be called when we are about to close down.
   void unload();

   //! \brief Create a blank database in the given file
   bool createBlank(QString const& fileName);

   /*!
    *  \brief Copies the SQLite database file to another directory.
    *
    *         Called only from \c OptionDialog
    *
    *  \returns false iff the copy is unsuccessful.
    */
   static bool copyDataFiles(QDir const & newPath);

   static char const * getDefaultBackupFileName();

   //! backs up database to chosen file
   bool backupToFile(QString const & newDbFileName);

   //! backs up database to 'dir' in chosen directory
   bool backupToDir(QString dir, QString filename="");

   //! \brief Reverts database to that of chosen file.
   bool restoreFromFile(QString newDbFileStr);

   /**
    * \brief Check we can connect to a database.  If not, tell the user why.
    *
    * \param testDb
    * \param hostname  For SQLite, this is the full path of the database file
    * \param portnum
    * \param schema
    * \param database
    * \param username
    * \param password
    * \param checkCanCreateTables  If \c true then, if the database does not yet contain our tables, also check we would
    *                              be able to create them.  This is for when the user is choosing a new database.
    */
   static bool verifyDbConnection(Database::DbType testDb,
                                  QString const& hostname,
                                  int portnum = 5432,
                                  QString const & schema   = "public",
                                  QString const & database = QString{CONFIG_APPLICATION_NAME_LC},
                                  QString const & username = QString{CONFIG_APPLICATION_NAME_LC},
                                  QString const & password = QString{CONFIG_APPLICATION_NAME_LC},
                                  bool const checkCanCreateTables = false);

   /**
    * \brief Check whether the database user has permission to create tables.  (On SQLite there are no database users,
    *        so this is always \c true.)
    *
    *        Being able to connect to a PostgreSQL database does not mean you can create tables in it.  In particular,
    *        since PostgreSQL 15, the default is that only the owner of the database can.
    */
   [[nodiscard]] static bool canCreateTables(QSqlDatabase const & connection);

   /**
    * \brief This returns \c true if the \c Database object connected to the DB and was able to check the schema version
    *        (and do any necessary upgrades to it).  It does \b not mean that we yet read any substantive data out of
    *        the database, because that's done by the layer above us (\c ObjectStore, \c ObjectStoreTyped).
    */
   bool loadSuccessful();

   /**
    * \brief Copy all our data to a different database, which must not already contain any of our tables.
    *
    *        Either everything is copied, or, if there is an error, the new database is left as it was.
    *
    * \param hostname     For SQLite, this is the full path of the database file (as in \c verifyDbConnection)
    * \param dbName       Ignored for SQLite, as are \c username, \c password and \c portNumber
    * \param username
    * \param password
    * \param portNumber
    * \param newType
    * \param userMessage  If there is an error, then an explanation, suitable for showing to the user, will be appended
    *                     to this
    *
    * \return \c true if succeeded, \c false if an error was encountered
    */
   [[nodiscard]] bool convertDatabase(QString const & hostname,
                                      QString const & dbName,
                                      QString const & username,
                                      QString const & password,
                                      int portNumber,
                                      Database::DbType newType,
                                      QTextStream & userMessage);

   /*!
    * \brief If we are supporting multiple databases, we need some way to
    * figure out which database we are using. I still don't know that this
    * will be the final implementation -- I can't help but think I should be
    * subclassing something
    */
   Database::DbType dbType() const;

   /**
    * \brief Turn foreign key constraints on or off.  This is only for SQLite, where turning them off is required during
    *        schema upgrades -- see comment in \c DatabaseSchemaHelper::migrate.  (For copying the contents of one DB to
    *        another, see \c deferForeignKeyChecks.)
    *
    * \return \c true if succeeded, \c false if an error was encountered
    */
   [[nodiscard]] bool setForeignKeysEnabled(bool enabled,
                                            QSqlDatabase connection,
                                            Database::DbType whichDb = Database::DbType::None);

   /**
    * \brief Tell the database not to check foreign keys until the current transaction is committed.  This must be
    *        called inside a transaction.  It has no effect on subsequent transactions.
    *
    *        Normally this is called via \c DbTransaction::SpecialBehaviour::DEFER_FOREIGN_KEYS
    *
    *        NOTE that, on PostgreSQL, this only applies to foreign keys that were created as DEFERRABLE.  This is what
    *        we do now (see \c getSqlToAddColumnAsForeignKey), but it is not true for databases created before version
    *        5.5.0.  So, it can be relied on for a new database, but not for an existing one.
    *
    * \return \c true if succeeded, \c false if an error was encountered
    */
   [[nodiscard]] bool deferForeignKeyChecks(QSqlDatabase connection) const;

   /**
    * \brief What to tell the user when we were unable to write something to the database.
    *
    *        If a write to the database fails (eg because the disk is full, or the connection to a PostgreSQL server was
    *        lost), then our in-memory objects no longer match what is in the database.  This should be very rare, so,
    *        rather than have code everywhere to undo in-memory changes, we ask the user to fix the problem and restart
    *        the program (which will read everything back in from the database).
    */
   [[nodiscard]] static QString writeFailureMessage();

   /**
    * \brief Show \c writeFailureMessage() to the user (if we are running interactively).
    *
    *        This is safe to call from anywhere, as the message is not shown until control returns to the event loop.  We
    *        only show it once per run of the program because, when there is a problem with the database, a single user
    *        action can result in a lot of failed writes.
    *
    *        Normally this is called via \c DbTransaction::SpecialBehaviour::TELL_USER_ON_FAILURE
    */
   static void tellUserAboutWriteFailure();

   /**
    * \brief For a given base type, return the typename to use for the corresponding columns when creating tables.
    *
    *        Note that there is no general implementation of this template, just specialisations (defined in
    *        Database.cpp).  Supported types are:
    *           bool
    *           int
    *           unsigned int
    *           double
    *           QString
    *           QDate
    */
   template<typename T> char const * getDbNativeTypeName() const;

   /**
    * \brief Returns the text we need to use to specify an integer column as primary key when creating a table, eg:
    *           "INTEGER PRIMARY KEY" for SQLite
    *           "SERIAL PRIMARY KEY" for PostgreSQL
    *           "AUTO_INCREMENT PRIMARY KEY" for MySQL / MariaDB
    */
   char const * getDbNativePrimaryKeyDeclaration() const;

   /**
    * \brief Returns a text template for an ALTER TABLE query to add a foreign key column to a table.  Callers should
    *        create a QString from the result and append .arg() calls to set:
    *           • table name (for table to modify) as argument 1
    *           • column name (to add) as argument 2
    *           • foreign key table name as argument 3
    *           • foreign key column name as argument 4
    */
   char const * getSqlToAddColumnAsForeignKey() const;

   /**
    * \brief Returns either "" or "CASCADE" depending on whether the current database supports it.  (PostgreSQL does
    *        and SQLite does not.)
    *
    *        This is needed in DatabaseSchemaHelper where we delete a table that has a foreign key to itself.
    */
   char const * getCascade() const;

   /**
    * \brief Returns a displayable set of name-value pairs for the connection details for the current database,
    *        \b excluding password
    */
   QList<QPair<QString, QString>> displayableConnectionParms() const;

   /**
    * \brief This member function should be called after you have manually inserted into a primary key column that is
    *        normally automatically populated by the database.  When you do such manual inserts, some databases (eg
    *        PostgreSQL) need to be told to update the value they would use for the next automatically generated ID.
    *
    * \param connection The connection you used to do the manual inserts
    * \param tableName  The table you inserted into
    * \param columnName  The primary key column on that table
    *
    * \return \c false if there was an error, \c true otherwise
    */
   bool updatePrimaryKeySequenceIfNecessary(QSqlDatabase & connection,
                                            BtStringConst const & tableName,
                                            BtStringConst const & columnName) const;

private:
   // Unit tests need to be able to do the same as convertDatabase(), ie create an object for a type of database that
   // isn't the one we're using, without it trying to connect to whatever is in PersistentSettings
   friend class DatabaseTests;

   // Private implementation details - see https://herbsutter.com/gotw/_100/
   class impl;
   std::unique_ptr<impl> pimpl;

   //! Hidden constructor.
   explicit Database(DbType dbType);
   //! Destructor hidden.
   ~Database();

   // Insert all the usual boilerplate to prevent copy/assignment/move
   NO_COPY_DECLARATIONS(Database)

   //! Load database from file.
   bool load();
};

/**
 * \brief Convenience function for logging
 */
template<class S>
S & operator<<(S & stream, Database::DbType const dbType);

namespace DatabaseHelper {

   /**
    * \return displayable name for a given DB type
    */
   char const * getNameFromDbTypeName(Database::DbType whichDb);

}

#endif