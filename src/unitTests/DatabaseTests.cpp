/*======================================================================================================================
 * unitTests/DatabaseTests.cpp is part of Brewtarget, and is copyright the following authors 2026:
 *   • Matt Young <mfsy@yahoo.com>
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
 =====================================================================================================================*/
#include "unitTests/DatabaseTests.h"

#include <algorithm>
#include <cmath>

#include <QDate>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QMap>
#include <QMetaType>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QString>
#include <QStringList>
#include <QTextStream>

#include <QtTest/QtTest>

#include "config.h"
#include "config/PersistentSettings.h"
#include "database/BtSqlQuery.h"
#include "database/Database.h"
#include "database/DatabaseSchemaHelper.h"
#include "database/DbTransaction.h"
#include "database/DefaultContentLoader.h"
#include "database/ObjectStoreWrapper.h"
#include "measurement/Amount.h"
#include "measurement/Unit.h"
#include "model/BrewLog.h"
#include "model/Folder.h"
#include "model/Hop.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeUtils.h"
#include "model/StockPurchaseHop.h"
#include "serialization/json/beerJson/BeerJson.h"
#include "serialization/json/dotBeer/DotBeer.h"
#include "unitTests/TestData.h"
#include "unitTests/TestEnvironment.h"
#include "unitTests/TestRegistry.h"

REGISTER_TEST_CLASS(DatabaseTests)

namespace {
   /**
    * \brief File in testData that we upgrade.  This is the default database that shipped with Brewtarget 2.3.1.
    */
   char const * const brewtarget231DbFileName = "Brewtarget_2.3.1_default_database.sqlite";

   /**
    * \brief The schema version of \c brewtarget231DbFileName.  (Its settings table says "2.1.0", which
    *        \c DatabaseSchemaHelper::schemaVersion maps to 3.)
    */
   int constexpr brewtarget231SchemaVersion = 3;

   /**
    * \brief The last schema version in which \c mash had tun weight and specific heat columns.  We stop the upgrade
    *        here to set up some data for testing the next migration (\c migrate_to_24 in DatabaseSchemaHelper.cpp).
    */
   int constexpr lastSchemaVersionWithMashTunFigures = 23;

   /**
    * \brief Run a query that we don't expect to fail, logging if it does
    */
   bool runQuery(QSqlDatabase const & connection, QString const & sql, QVariantList const & bindValues = {}) {
      // We need BtSqlQuery, rather than QSqlQuery, for things without bind values to work on PostgreSQL
      BtSqlQuery query{connection};
      query.prepare(sql);
      for (QVariant const & bindValue : bindValues) {
         query.addBindValue(bindValue);
      }
      if (!query.exec()) {
         qCritical() << Q_FUNC_INFO << "Error running" << sql << ":" << query.lastError().text();
         qDebug().noquote() << Q_FUNC_INFO << Logging::getStackTrace();
         return false;
      }
      return true;
   }

   /**
    * \return The first \c numIds IDs from \c tableName, or fewer if there aren't that many rows
    */
   QList<int> firstIds(QSqlDatabase const & connection, QString const & tableName, int const numIds) {
      QList<int> ids;
      QSqlQuery query{connection};
      if (!query.exec(QString{"SELECT id FROM %1 ORDER BY id"}.arg(tableName))) {
         qCritical() << Q_FUNC_INFO << "Error reading IDs from" << tableName << ":" << query.lastError().text();
         return ids;
      }
      while (ids.size() < numIds && query.next()) {
         ids.append(query.value(0).toInt());
      }
      return ids;
   }

   /**
    * \brief Mash tun weight and specific heat of an equipment record, as raw values from the DB (so null QVariant for
    *        NULL)
    */
   struct EquipmentTunFigures {
      QVariant weight;
      QVariant specificHeat;
   };
   EquipmentTunFigures equipmentTunFigures(QSqlDatabase const & connection, int const equipmentId) {
      QSqlQuery query{connection};
      query.prepare("SELECT mash_tun_weight_kg, mash_tun_specific_heat_calgc FROM equipment WHERE id = ?");
      query.addBindValue(equipmentId);
      if (!query.exec() || !query.next()) {
         qCritical() << Q_FUNC_INFO << "Error reading equipment #" << equipmentId << ":" << query.lastError().text();
         return {};
      }
      return {query.value(0), query.value(1)};
   }

   bool isUnset(QVariant const & value) { return value.isNull(); }
   bool isValue(QVariant const & value, double const expected) {
      return !value.isNull() && std::abs(value.toDouble() - expected) < 0.000001;
   }

   /**
    * \brief RAII wrapper for a SQLite connection that we open just for the test.  It's important to remove the
    *        connection when we're done, but Qt only allows this once all \c QSqlDatabase and \c QSqlQuery objects
    *        using the connection have gone out of scope.  So we have to be a bit careful about object lifetimes.
    */
   class TestDbConnection {
   public:
      TestDbConnection(QString const & connectionName, QString const & fileName) :
         m_connectionName{connectionName} {
         QSqlDatabase connection = QSqlDatabase::addDatabase("QSQLITE", connectionName);
         connection.setDatabaseName(fileName);
         m_opened = connection.open();
         if (!m_opened) {
            qCritical() <<
               Q_FUNC_INFO << "Unable to open" << fileName << ":" << connection.lastError().text();
         }
         return;
      }

      ~TestDbConnection() {
         {
            QSqlDatabase connection = QSqlDatabase::database(m_connectionName, false);
            connection.close();
         }
         QSqlDatabase::removeDatabase(m_connectionName);
         return;
      }

      bool isOpen() const { return m_opened; }

      QSqlDatabase connection() const { return QSqlDatabase::database(m_connectionName, false); }

   private:
      QString const m_connectionName;
      bool m_opened = false;
   };

   /**
    * \return Map from table name to the names of its columns.  We ignore SQLite's internal tables.
    *
    *         Names are converted to lower case, because SQL identifiers are case-insensitive (unless quoted, which we
    *         don't do), and some older databases have mixed-case column names (eg recipe.carbonationTemp_c in
    *         Brewtarget 2.3.1) where we now use lower case.
    */
   QMap<QString, QSet<QString>> getSchema(QSqlDatabase const & connection) {
      QMap<QString, QSet<QString>> schema;
      for (QString const & tableName : connection.tables(QSql::Tables)) {
         if (tableName.startsWith("sqlite_")) {
            continue;
         }
         QSet<QString> columnNames;
         QSqlRecord const record = connection.record(tableName);
         for (int ii = 0; ii < record.count(); ++ii) {
            columnNames.insert(record.fieldName(ii).toLower());
         }
         schema.insert(tableName.toLower(), columnNames);
      }
      return schema;
   }

   /**
    * \return Number of rows in \c tableName, or -1 if there was an error
    */
   int countRows(QSqlDatabase const & connection, QString const & tableName) {
      QSqlQuery query{connection};
      if (!query.exec(QString{"SELECT COUNT(*) FROM %1"}.arg(tableName)) || !query.next()) {
         qCritical() << Q_FUNC_INFO << "Error counting rows in" << tableName << ":" << query.lastError().text();
         return -1;
      }
      return query.value(0).toInt();
   }

   /**
    * \return The contents of \c tableName, with one string for each row, sorted by ID.  Things are converted to strings
    *         in such a way that the same data gives the same result on SQLite and PostgreSQL.  (Eg SQLite doesn't have
    *         separate types for booleans and dates.)
    */
   QStringList getRows(QSqlDatabase const & connection, QString const & tableName, QSet<QString> const & columnNames) {
      QStringList sortedColumnNames{columnNames.cbegin(), columnNames.cend()};
      sortedColumnNames.sort();
      QStringList rows;
      QSqlQuery query{connection};
      if (!query.exec(QString{"SELECT %1 FROM %2 ORDER BY id"}.arg(sortedColumnNames.join(", "), tableName))) {
         qCritical() << Q_FUNC_INFO << "Error reading" << tableName << ":" << query.lastError().text();
         return rows;
      }
      while (query.next()) {
         QStringList fields;
         for (int ii = 0; ii < sortedColumnNames.size(); ++ii) {
            QVariant const value = query.value(ii);
            QString valueAsString;
            if (value.isNull()) {
               valueAsString = "NULL";
            } else if (value.userType() == QMetaType::Bool) {
               valueAsString = value.toBool() ? "1" : "0";
            } else if (value.userType() == QMetaType::Double) {
               valueAsString = QString::number(value.toDouble(), 'g', 14);
            } else if (value.userType() == QMetaType::QDate) {
               valueAsString = value.toDate().toString(Qt::ISODate);
            } else {
               valueAsString = value.toString();
            }
            fields.append(QString{"%1=%2"}.arg(sortedColumnNames[ii], valueAsString));
         }
         rows.append(fields.join("; "));
      }
      return rows;
   }

   /**
    * \brief RAII class for a new empty database to which we can copy our data.
    *
    *        For PostgreSQL, we connect to the "postgres" database, and, from there, create a new database, which we
    *        delete in our destructor.  We deliberately do not specify any other connection details, so that the
    *        PostgreSQL client library uses its defaults: ie the server on the local machine, and a database user with
    *        the same name as the operating system user, unless otherwise specified by the standard PostgreSQL
    *        environment variables (PGHOST, PGPORT, PGUSER, PGPASSWORD, etc -- see
    *        https://www.postgresql.org/docs/current/libpq-envars.html).
    *
    *        So, if PostgreSQL is installed, all that is usually needed for these tests to be able to use it is to
    *        create a database user for yourself with permission to create databases.  Eg, on Linux:
    *
    *           sudo -u postgres createuser --createdb $USER
    *
    *        It's better \b not to make this user a "superuser", as then the tests would not pick up when we do
    *        something that an ordinary user does not have permission to do.
    */
   class ScratchDatabase {
   public:
      explicit ScratchDatabase(Database::DbType const dbType) :
         m_dbType{dbType},
         m_name{
            QString{"%1_unit_test_%2"}.arg(CONFIG_APPLICATION_NAME_LC).arg(QRandomGenerator::securelySeeded().generate())
         } {
         if (m_dbType == Database::DbType::SQLite) {
            m_created = true;
            return;
         }

         if (!QSqlDatabase::isDriverAvailable("QPSQL")) {
            m_whyNotCreated = "Qt PostgreSQL driver not available";
            return;
         }
         m_created = this->runOnPostgresDatabase(QString{"CREATE DATABASE %1"}.arg(m_name));
         return;
      }

      ~ScratchDatabase() {
         this->disconnect();
         if (m_dbType == Database::DbType::SQLite) {
            QFile::remove(this->filePath());
         } else if (m_created && !this->runOnPostgresDatabase(QString{"DROP DATABASE %1"}.arg(m_name))) {
            qCritical() << Q_FUNC_INFO << "Unable to delete" << m_name << ":" << m_whyNotCreated;
         }
         return;
      }

      bool    isCreated()     const { return m_created;       }
      QString whyNotCreated() const { return m_whyNotCreated; }

      /**
       * \brief Do the same as when the user asks to copy all their data to this database
       */
      bool copyDataHere(QString & userMessage) const {
         userMessage.clear();
         QTextStream userMessageAsStream{&userMessage};
         return Database::instance().convertDatabase(
            m_dbType == Database::DbType::SQLite ? this->filePath() : QString{},
            m_name,
            QString{},
            QString{},
            -1, // This is what QSqlDatabase uses for "default port number"
            m_dbType,
            userMessageAsStream
         );
      }

      /**
       * \brief Our own connection for looking at what's in the database (separate from what is used in \c
       *        copyDataHere).  Callers must not hold on to this (or anything using it) after the \c ScratchDatabase is
       *        destroyed.
       */
      QSqlDatabase connection() const {
         if (!QSqlDatabase::contains(m_name)) {
            bool const isSqlite = m_dbType == Database::DbType::SQLite;
            QSqlDatabase newConnection = QSqlDatabase::addDatabase(isSqlite ? "QSQLITE" : "QPSQL", m_name);
            newConnection.setDatabaseName(isSqlite ? this->filePath() : m_name);
            if (!newConnection.open()) {
               qCritical() << Q_FUNC_INFO << "Error opening" << m_name << ":" << newConnection.lastError().text();
            } else if (isSqlite) {
               runQuery(newConnection, "PRAGMA foreign_keys = on");
            }
         }
         return QSqlDatabase::database(m_name);
      }

   private:
      QString filePath() const {
         return UnitTests::TestEnvironment::tempDir().filePath(QString{"%1.sqlite"}.arg(m_name));
      }

      void disconnect() const {
         if (QSqlDatabase::contains(m_name)) {
            QSqlDatabase::database(m_name, false).close();
            QSqlDatabase::removeDatabase(m_name);
         }
         return;
      }

      bool runOnPostgresDatabase(QString const & sql) {
         QString const connectionName{"ScratchDatabase admin"};
         bool succeeded = false;
         {
            QSqlDatabase adminConnection = QSqlDatabase::addDatabase("QPSQL", connectionName);
            adminConnection.setDatabaseName("postgres");
            adminConnection.setConnectOptions("connect_timeout=5");
            if (!adminConnection.open()) {
               m_whyNotCreated = adminConnection.lastError().text();
            } else {
               QSqlQuery query{adminConnection};
               succeeded = query.exec(sql);
               if (!succeeded) {
                  m_whyNotCreated = query.lastError().text();
               }
            }
         }
         QSqlDatabase::removeDatabase(connectionName);
         return succeeded;
      }

      Database::DbType const m_dbType;
      QString          const m_name;
      bool                   m_created = false;
      QString                m_whyNotCreated;

      // RAII class shouldn't be getting copied or moved
      NO_COPY_DECLARATIONS(ScratchDatabase)
   };

   /**
    * \brief Copy all the tables of a SQLite database, including primary and foreign keys, to an empty PostgreSQL one.
    *
    *        This is so that we can test upgrading an old PostgreSQL database, without needing an actual example of one
    *        for each version of the schema.  The result should be very similar to, but not necessarily exactly the same
    *        as, what the relevant version of the software would have created.  (Eg we ignore triggers, defaults and
    *        "NOT NULL".)
    */
   bool copyToPostgreSql(QSqlDatabase const & sqliteDb, Database const & postgres, QSqlDatabase const & postgresDb) {
      struct Column {
         QString name;
         QString type;
      };
      QStringList foreignKeys;
      QStringList const tableNames = getSchema(sqliteDb).keys();
      for (QString const & tableName : tableNames) {
         QList<Column> columns;
         QSqlQuery tableInfo{sqliteDb};
         if (!tableInfo.exec(QString{"PRAGMA table_info(%1)"}.arg(tableName))) {
            return false;
         }
         while (tableInfo.next()) {
            QString const sqliteType = tableInfo.value("type").toString().toLower();
            columns.append(Column{
               .name = tableInfo.value("name").toString().toLower(),
               .type = tableInfo.value("pk").toInt() > 0                              ? postgres.getDbNativePrimaryKeyDeclaration() :
                       sqliteType.contains("bool")                                    ? postgres.getDbNativeTypeName<bool   >() :
                       sqliteType.contains("int")                                     ? postgres.getDbNativeTypeName<int    >() :
                       sqliteType.contains("date")                                    ? postgres.getDbNativeTypeName<QDate  >() :
                       sqliteType.contains(QRegularExpression{"real|double|numeric"}) ? postgres.getDbNativeTypeName<double >() :
                                                                                        postgres.getDbNativeTypeName<QString>()
            });
         }

         QStringList columnNames;
         QStringList columnDefinitions;
         QStringList placeholders;
         for (Column const & column : columns) {
            columnNames.append(column.name);
            columnDefinitions.append(QString{"%1 %2"}.arg(column.name, column.type));
            placeholders.append("?");
         }
         if (!runQuery(postgresDb, QString{"CREATE TABLE %1 (%2)"}.arg(tableName, columnDefinitions.join(", ")))) {
            return false;
         }

         QSqlQuery rows{sqliteDb};
         if (!rows.exec(QString{"SELECT %1 FROM %2"}.arg(columnNames.join(", "), tableName))) {
            return false;
         }
         while (rows.next()) {
            QVariantList values;
            for (int ii = 0; ii < columns.size(); ++ii) {
               QVariant value = rows.value(ii);
               // SQLite doesn't care whether what's stored in a column is the right type, but PostgreSQL does
               if (columns[ii].type == postgres.getDbNativeTypeName<bool>()) {
                  value.convert(QMetaType::fromType<bool>());
               } else if (columns[ii].type == postgres.getDbNativeTypeName<QDate>()) {
                  value = value.toDate();
               } else if (columns[ii].type != postgres.getDbNativeTypeName<QString>() && value.toString().isEmpty()) {
                  value = QVariant{};
               }
               values.append(value);
            }
            if (!runQuery(postgresDb,
                          QString{"INSERT INTO %1 (%2) VALUES (%3)"}.arg(tableName,
                                                                         columnNames.join(", "),
                                                                         placeholders.join(", ")),
                          values)) {
               return false;
            }
         }

         // Make sure new rows get IDs that aren't already in use
         if (columnNames.contains("id") &&
             !runQuery(postgresDb,
                       QString{"SELECT setval(pg_get_serial_sequence('%1', 'id'), "
                               "(SELECT COALESCE(MAX(id), 0) + 1 FROM %1), false)"}.arg(tableName))) {
            return false;
         }

         QSqlQuery foreignKeyList{sqliteDb};
         if (!foreignKeyList.exec(QString{"PRAGMA foreign_key_list(%1)"}.arg(tableName))) {
            return false;
         }
         while (foreignKeyList.next()) {
            foreignKeys.append(
               QString{"ALTER TABLE %1 ADD FOREIGN KEY (%2) REFERENCES %3 (id)"}.arg(
                  tableName, foreignKeyList.value("from").toString(), foreignKeyList.value("table").toString()
               )
            );
         }
      }

      // We need to do these at the end, once all the tables exist and have their data
      return !foreignKeys.isEmpty() &&
             std::all_of(foreignKeys.cbegin(),
                         foreignKeys.cend(),
                         [&](QString const & foreignKey) { return runQuery(postgresDb, foreignKey); });
   }

   void addScratchDatabaseTypes() {
      // We have to cast the enum values to int because the generic logging operator<< in database/Database.h makes it
      // ambiguous what to do with "QTest::newRow(...) << Database::DbType::SQLite"
      QTest::addColumn<int>("dbType");
      QTest::newRow("PostgreSQL") << static_cast<int>(Database::DbType::PostgreSQL);
      QTest::newRow("SQLite"    ) << static_cast<int>(Database::DbType::SQLite    );
      return;
   }
}

/**
 * \brief Put this at the start of a test that needs a \c ScratchDatabase.  (It has to be a macro because \c QSKIP
 *        returns from the function it is in.)
 */
#define SKIP_IF_NOT_CREATED(scratchDatabase) \
   if (!scratchDatabase.isCreated()) { \
      QSKIP(qPrintable(QString{"Unable to create a PostgreSQL database: %1"}.arg(scratchDatabase.whyNotCreated()))); \
   }

DatabaseTests::DatabaseTests() = default;

DatabaseTests::~DatabaseTests() = default;

void DatabaseTests::testUpgradeBrewtarget231Database() {
   QDir const & tempDir = UnitTests::TestEnvironment::tempDir();

   //
   // Make a copy of the old database to upgrade, so we don't modify the one in testData.  (QFile::copy copies the
   // file's permissions, so we make sure the copy is writable, in case the original isn't.)
   //
   QString const sourceFileName = QDir{CONFIG_TEST_DATA_DIR}.filePath(brewtarget231DbFileName);
   QString const upgradedFileName = tempDir.filePath("upgradedFromBrewtarget231.sqlite");
   QVERIFY2(QFile::exists(sourceFileName), qPrintable(QString{"Missing test data file %1"}.arg(sourceFileName)));
   QVERIFY(QFile::copy(sourceFileName, upgradedFileName));
   QVERIFY(QFile::setPermissions(upgradedFileName, QFile::ReadOwner | QFile::WriteOwner));

   //
   // Make a new database at the latest schema version, so we have something to compare the upgraded one against
   //
   QString const freshFileName = tempDir.filePath("freshlyCreated.sqlite");
   QVERIFY(Database::instance(Database::DbType::SQLite).createBlank(freshFileName));

   //
   // Note the scoping here.  The schema/row counts we extract are plain data, but anything holding a QSqlDatabase
   // needs to have gone away before the TestDbConnection destructor runs.
   //
   QMap<QString, QSet<QString>> freshSchema;
   {
      TestDbConnection const freshDb{"dbTestFresh", freshFileName};
      QVERIFY(freshDb.isOpen());
      freshSchema = getSchema(freshDb.connection());
   }
   QVERIFY(!freshSchema.isEmpty());

   TestDbConnection const upgradedDb{"dbTestUpgrade", upgradedFileName};
   QVERIFY(upgradedDb.isOpen());
   QSqlDatabase connection = upgradedDb.connection();

   QCOMPARE(DatabaseSchemaHelper::schemaVersion(connection), brewtarget231SchemaVersion);

   //
   // Remember how many of the main ingredients etc there are, so we can check we didn't lose any in the upgrade.  (The
   // table names here are the same before and after the upgrade.)
   //
   QStringList const tablesToCount{"equipment", "fermentable", "hop", "misc", "style", "water", "yeast"};
   QMap<QString, int> rowCountsBefore;
   for (QString const & tableName : tablesToCount) {
      int const numRows = countRows(connection, tableName);
      QVERIFY2(numRows > 0, qPrintable(QString{"No rows in %1 before upgrade"}.arg(tableName)));
      rowCountsBefore.insert(tableName, numRows);
   }
   int const numOldWheatYeasts = countRows(connection, "yeast WHERE ytype = 'Wheat'");
   QVERIFY(numOldWheatYeasts > 0);

   //
   // This is the main thing we are testing!  We do it in two stages so that we can set up some data to test the
   // migration that removes tun weight and specific heat from mash (and, where it can, copies them to equipment).
   //
   QVERIFY(DatabaseSchemaHelper::migrate(Database::instance(Database::DbType::SQLite),
                                         brewtarget231SchemaVersion,
                                         lastSchemaVersionWithMashTunFigures,
                                         connection));
   QCOMPARE(DatabaseSchemaHelper::schemaVersion(connection), lastSchemaVersionWithMashTunFigures);

   //
   // In the old database, a lot of booleans are stored as the text 'true' or 'false'.  Check this didn't confuse us, ie
   // that extracts and sugars in recipes are not added to the mash, and that things measured by weight still are.
   //
   auto const countWhere = [&connection](QString const & condition) {
      QSqlQuery query{connection};
      return (query.exec("SELECT COUNT(*) FROM " + condition) && query.next()) ? query.value(0).toInt() : -1;
   };
   QCOMPARE(countWhere("fermentable_in_recipe WHERE stage = 'add_to_boil'"), 59);
   QCOMPARE(countWhere("misc_stock_purchase WHERE unit = 'kilograms'"), 50);

   //
   // Start with a clean slate: no recipe has equipment, and no mash has tun figures
   //
   QVERIFY(runQuery(connection, "UPDATE recipe SET equipment_id = NULL, deleted = ?", {false}));
   QVERIFY(runQuery(connection, "UPDATE mash SET tun_weight_kg = NULL, tun_specific_heat_calgc = NULL"));
   QList<int> const recipeIds    = firstIds(connection, "recipe"   , 10);
   QList<int> const equipmentIds = firstIds(connection, "equipment", 8);
   QList<int> const mashIds      = firstIds(connection, "mash"     , 8);
   QCOMPARE(recipeIds   .size(), 10);
   QCOMPARE(equipmentIds.size(), 8);
   QCOMPARE(mashIds     .size(), 8);
   auto setUpEquipment = [&](int const index, double const volume_l, QVariant const weight, QVariant const specificHeat) {
      return runQuery(
         connection,
         "UPDATE equipment SET mash_tun_volume_l = ?, mash_tun_weight_kg = ?, mash_tun_specific_heat_calgc = ? "
         "WHERE id = ?",
         {volume_l, weight, specificHeat, equipmentIds.at(index)}
      );
   };
   auto setUpMash = [&](int const index, QVariant const weight, QVariant const specificHeat) {
      return runQuery(connection,
                      "UPDATE mash SET tun_weight_kg = ?, tun_specific_heat_calgc = ? WHERE id = ?",
                      {weight, specificHeat, mashIds.at(index)});
   };
   auto setUpRecipe = [&](int const index, int const equipmentIndex, int const mashIndex) {
      return runQuery(connection,
                      "UPDATE recipe SET equipment_id = ?, mash_id = ? WHERE id = ?",
                      {equipmentIds.at(equipmentIndex), mashIds.at(mashIndex), recipeIds.at(index)});
   };
   QVariant const notSet{QMetaType::fromType<double>()};
   // Equipment used by one recipe, with no tun figures: should get the mash ones
   QVERIFY(setUpEquipment(0, 40.0, notSet, notSet));
   QVERIFY(setUpMash(0, 5.0, 0.12));
   QVERIFY(setUpRecipe(0, 0, 0));
   // Equipment used by two recipes, only one of which has mash tun figures: should be left alone
   QVERIFY(setUpEquipment(1, 40.0, notSet, notSet));
   QVERIFY(setUpMash(1, 6.0, 0.2));
   QVERIFY(setUpRecipe(1, 1, 1));
   QVERIFY(setUpRecipe(2, 1, 2));
   // Equipment used by two recipes (eg versions of the same recipe) that share a mash: should get the mash figures
   QVERIFY(setUpEquipment(2, 40.0, notSet, notSet));
   QVERIFY(setUpMash(3, 7.0, 0.25));
   QVERIFY(setUpRecipe(3, 2, 3));
   QVERIFY(setUpRecipe(4, 2, 3));
   // Equipment that already has both tun figures (even if one is zero): should be left alone
   QVERIFY(setUpEquipment(3, 40.0, 3.0, 0.0));
   QVERIFY(setUpMash(4, 8.0, 0.4));
   QVERIFY(setUpRecipe(5, 3, 4));
   // Equipment where the mash happens in the kettle: should be left alone
   QVERIFY(setUpEquipment(4, 0.0, notSet, notSet));
   QVERIFY(setUpRecipe(6, 4, 4));
   // Equipment with only one figure, which is zero: should get both mash figures
   QVERIFY(setUpEquipment(5, 40.0, 0.0, notSet));
   QVERIFY(setUpMash(5, 4.0, 0.3));
   QVERIFY(setUpRecipe(7, 5, 5));
   // Equipment with only one (non-zero) figure: was not being used, so should get both mash figures (as we previously
   // used mash weight × mash specific heat in this case, rather than mixing equipment and mash figures)
   QVERIFY(setUpEquipment(6, 40.0, 3.0, notSet));
   QVERIFY(setUpMash(6, 5.0, 0.12));
   QVERIFY(setUpRecipe(8, 6, 6));
   // Equipment with only one figure, and mash with only the other: neither was being used, so equipment left alone
   QVERIFY(setUpEquipment(7, 40.0, 3.0, notSet));
   QVERIFY(setUpMash(7, notSet, 0.12));
   QVERIFY(setUpRecipe(9, 7, 7));

   //
   // Fermentables with different combinations of yields.  Only the first one, which has none, should get changed.
   //
   QList<int> const fermentableIds = firstIds(connection, "fermentable", 4);
   QCOMPARE(fermentableIds.size(), 4);
   auto setUpFermentable = [&](int const index,
                               QVariant const fineGrindYield,
                               QVariant const coarseGrindYield,
                               QVariant const potentialYield) {
      return runQuery(
         connection,
         "UPDATE fermentable SET fine_grind_yield_pct = ?, coarse_grind_yield_pct = ?, potential_yield_sg = ? "
         "WHERE id = ?",
         {fineGrindYield, coarseGrindYield, potentialYield, fermentableIds.at(index)}
      );
   };
   QVERIFY(setUpFermentable(0, notSet, notSet, notSet));
   QVERIFY(setUpFermentable(1, 80.0  , notSet, notSet));
   QVERIFY(setUpFermentable(2, notSet, 78.0  , notSet));
   QVERIFY(setUpFermentable(3, notSet, notSet, 1.037 ));

   //
   // Supplier gets merged into producer
   //
   auto setSupplierAndProducer = [&](int const index, QVariant const supplier, QVariant const producer) {
      return runQuery(connection,
                      "UPDATE fermentable SET supplier = ?, producer = ? WHERE id = ?",
                      {supplier, producer, fermentableIds.at(index)});
   };
   QVERIFY(setSupplierAndProducer(0, "Maltster A", notSet      ));
   QVERIFY(setSupplierAndProducer(1, "Maltster B", ""          ));
   QVERIFY(setSupplierAndProducer(2, "Shop"      , "Maltster C"));
   QVERIFY(setSupplierAndProducer(3, notSet      , "Maltster D"));

   //
   // Top-up water gets moved from equipment to recipes.  Note that, per above, recipes 1 and 2 both use equipment 1.
   // Boiling point becomes a setting.  Two of these values are non-default, but one is used by more recipes.
   //
   auto setUpTopUpWater = [&](int const index, QVariant const kettle_l, QVariant const water_l, double const boilingPoint_c) {
      return runQuery(connection,
                      "UPDATE equipment SET top_up_kettle = ?, top_up_water = ?, boiling_point = ? WHERE id = ?",
                      {kettle_l, water_l, boilingPoint_c, equipmentIds.at(index)});
   };
   QVERIFY(runQuery(connection, "UPDATE equipment SET top_up_kettle = 0, top_up_water = 0, boiling_point = 100"));
   QVERIFY(setUpTopUpWater(0, 12.5  , 7.5   , 98.0));
   QVERIFY(setUpTopUpWater(1, 3.0   , 0.0   , 95.5));
   QVERIFY(setUpTopUpWater(2, notSet, notSet,  0.0));
   PersistentSettings::remove_ck(PersistentSettings::Names::boilingPoint_c);
   // Other tests assume the default value for this setting
   auto const resetBoilingPoint = qScopeGuard([]() {
      PersistentSettings::remove_ck(PersistentSettings::Names::boilingPoint_c);
      return;
   });

   //
   // Sparge temperature and pH on mash get removed.  Where they have information that's missing from sparge steps, it
   // gets copied there.
   //
   auto addMashStep = [&](int const mashIndex,
                          QString const & type,
                          double const stepTemp_c,
                          QVariant const startAcidity_pH) {
      return runQuery(connection,
                      "INSERT INTO mash_step (name, mash_id, step_number, mstype, step_temp_c, start_acidity_ph) "
                      "VALUES ('Sparge migration test', ?, 1, ?, ?, ?)",
                      {mashIds.at(mashIndex), type, stepTemp_c, startAcidity_pH});
   };
   QVERIFY(runQuery(connection, "DELETE FROM mash_step"));
   QVERIFY(runQuery(connection, "UPDATE mash SET sparge_temp = 74, ph = 7"));
   QVERIFY(runQuery(connection, "UPDATE mash SET sparge_temp = 77, ph = 5.8 WHERE id = ?", {mashIds.at(0)}));
   QVERIFY(addMashStep(0, "infusion"      ,  0.0, notSet)); // Not a sparge step, so neither value copied
   QVERIFY(addMashStep(0, "sparge"        , 75.0, notSet)); // Has a temperature, so just pH copied
   QVERIFY(addMashStep(0, "drain mash tun",  0.0, 5.6   )); // Has a pH, so just temperature copied
   QVERIFY(addMashStep(1, "sparge"        , 76.0, notSet)); // The mash pH is just the placeholder value, so not copied

   //
   // Yeasts used to be added to recipes in the mash by default.  These get moved to fermentation, unless they're
   // something that could be a souring culture.  Also, a negative attenuation in a brew log becomes "not known".
   //
   QList<int> const yeastAdditionIds = firstIds(connection, "yeast_in_recipe", 3);
   QCOMPARE(yeastAdditionIds.size(), 3);
   auto setUpYeastAddition = [&](int const index, QString const & yeastType, QString const & stage, QVariant const step) {
      // Use a new yeast for each one, so that changing the type of one doesn't affect the others
      return runQuery(connection,
                      "INSERT INTO yeast (name, ytype, deleted) VALUES (?, ?, ?)",
                      {QString{"Stage migration test %1"}.arg(index), yeastType, false}) &&
             runQuery(connection,
                      "UPDATE yeast_in_recipe SET stage = ?, step = ?, "
                      "yeast_id = (SELECT id FROM yeast WHERE name = ?) WHERE id = ?",
                      {stage, step, QString{"Stage migration test %1"}.arg(index), yeastAdditionIds.at(index)});
   };
   QVERIFY(setUpYeastAddition(0, "ale"  , "add_to_mash"        , 2));
   QVERIFY(setUpYeastAddition(1, "lacto", "add_to_mash"        , 2));
   QVERIFY(setUpYeastAddition(2, "ale"  , "add_to_fermentation", 2));
   QVERIFY(runQuery(connection,
                    "INSERT INTO brew_log (recipe_id, computed_attenuation_pct) VALUES (?, -15.5), (?, 75.5)",
                    {recipeIds.at(0), recipeIds.at(0)}));

   //
   // Efficiency into the boil kettle gets reset, but only where we have what we need to calculate it
   //
   QVERIFY(runQuery(connection,
                    "INSERT INTO brew_log (recipe_id, computed_pre_boil_efficiency_pct, "
                                          "measured_pre_boil_gravity_sg, measured_pre_boil_volume_l) "
                    "VALUES (?, 101.5, 1.045, 25.0), (?, 102.5, 0.0, 25.0), (?, 103.5, 1.045, 0.0)",
                    {recipeIds.at(0), recipeIds.at(0), recipeIds.at(0)}));

   //
   // Similarly for ABV expected from the recipe
   //
   QVERIFY(runQuery(connection,
                    "INSERT INTO brew_log (recipe_id, expected_alcohol_by_volume_pct, "
                                          "expected_original_gravity_sg, expected_final_gravity_sg) "
                    "VALUES (?, 5.1, 1.050, 1.010), (?, 5.2, 0.0, 1.010), (?, 5.3, 1.050, 0.0), (?, 5.4, 1.010, 1.050)",
                    {recipeIds.at(0), recipeIds.at(0), recipeIds.at(0), recipeIds.at(0)}));

   //
   // Brew logs should get expected top-up water from the recipe.  Where there is some in the fermenter, the forecast OG gets
   // reset, but only if we have what we need to calculate it.  Per above, recipe 0 has top-up water in kettle and fermenter,
   // and recipe 1 only in kettle.
   //
   QVERIFY(runQuery(connection,
                    "INSERT INTO brew_log (name, recipe_id, forecast_original_gravity_sg, "
                                          "measured_pre_boil_gravity_sg, measured_pre_boil_volume_l) "
                    "VALUES ('Top-up test 0', ?, 1.093, 1.070, 14), ('Top-up test 1', ?, 1.094, 0, 14), "
                           "('Top-up test 2', ?, 1.055, 1.045, 25)",
                    {recipeIds.at(0), recipeIds.at(0), recipeIds.at(1)}));
   // Forecast OG also gets reset if there's a fermentable added after the start of the boil, even with no top-up water
   QVERIFY(runQuery(connection,
                    "INSERT INTO brew_log (name, recipe_id, forecast_original_gravity_sg, "
                                          "measured_pre_boil_gravity_sg, measured_pre_boil_volume_l) "
                    "VALUES ('Late sugar test', ?, 1.055, 1.045, 25)",
                    {recipeIds.at(3)}));
   QVERIFY(runQuery(connection, "UPDATE fermentable_in_recipe SET stage = 'add_to_mash'"));
   QVERIFY(runQuery(connection,
                    "UPDATE fermentable_in_recipe SET recipe_id = ?, stage = 'add_to_boil' "
                    "WHERE id = (SELECT MIN(id) FROM fermentable_in_recipe)",
                    {recipeIds.at(3)}));

   //
   // Brewhouse efficiency on brew logs gets reset if the recipe has any extract, sugar, etc,
   // but only if we have what we need to calculate it.
   //
   struct BrewLogEfficiencyTest {
      QString name;
      QString fermentableType;
      QString stage;
      double  measuredOg;
      double  volumeIntoFv_l;
      bool    shouldBeReset;
   };
   QList<BrewLogEfficiencyTest> const brewLogEfficiencyTests{
      {"Brew log efficiency: grain"      , "grain"      , "add_to_mash"        , 1.050, 20.0, false},
      {"Brew log efficiency: extract"    , "dry extract", "add_to_boil"        , 1.050, 20.0, true },
      {"Brew log efficiency: honey"      , "honey"      , "add_to_fermentation", 1.050, 20.0, true },
      {"Brew log efficiency: priming"    , "sugar"      , "add_to_package"     , 1.050, 20.0, true },
      {"Brew log efficiency: no gravity" , "extract"    , "add_to_boil"        , 0.0  , 20.0, false},
      {"Brew log efficiency: no volume"  , "extract"    , "add_to_boil"        , 1.050,  0.0, false},
   };
   for (auto const & test : brewLogEfficiencyTests) {
      QVERIFY(runQuery(connection, "INSERT INTO recipe (name, deleted) VALUES (?, ?)", {test.name, false}));
      QVERIFY(runQuery(connection,
                       "INSERT INTO fermentable (name, ftype, deleted) VALUES (?, ?, ?)",
                       {test.name, test.fermentableType, false}));
      QVERIFY(runQuery(connection,
                       "INSERT INTO fermentable_in_recipe (recipe_id, fermentable_id, stage, quantity, unit) "
                       "VALUES ((SELECT id FROM recipe WHERE name = ?), (SELECT id FROM fermentable WHERE name = ?), ?, 1.0, "
                               "'kilograms')",
                       {test.name, test.name, test.stage}));
      QVERIFY(runQuery(connection,
                       "INSERT INTO brew_log (name, recipe_id, computed_efficiency_pct, measured_original_gravity_sg, "
                                             "measured_volume_into_fv_l) "
                       "VALUES (?, (SELECT id FROM recipe WHERE name = ?), 79.5, ?, ?)",
                       {test.name, test.name, test.measuredOg, test.volumeIntoFv_l}));
   }

   // Percentage of reverse osmosis water in the top-up water starts off the same as in the mash
   QVERIFY(runQuery(connection, "UPDATE recipe SET ro_water_mash_pct = NULL"));
   QVERIFY(runQuery(connection, "UPDATE recipe SET ro_water_mash_pct = 40 WHERE id = ?", {recipeIds.at(0)}));

   //
   // Styles, a yeast and a fermentable with accented characters damaged in the same way as in some releases' default
   // content (see repairDefaultContentAccents in DatabaseSchemaHelper.cpp)
   //
   // First make sure there aren't already styles with the names we want to use
   QVERIFY(runQuery(connection, "UPDATE style SET name = 'Style ' || id"));
   QList<int> const styleIds = firstIds(connection, "style", 5);
   QCOMPARE(styleIds.size(), 5);
   auto setUpStyle = [&](int const index, QString const & name, QString const & notes) {
      return runQuery(connection,
                      "UPDATE style SET name = ?, notes = ? WHERE id = ?",
                      {name, notes, styleIds.at(index)});
   };
   QVERIFY(setUpStyle(0, "Kï¿½lsch"            , "Kï¿½lsch-style beers; Nï¿½gne ï¿½ porter; Nï¿½el"));
   QVERIFY(setUpStyle(1, "Oktoberfest/Mï¿½rzen", "Vï¿½nern is not one of our words"));
   // Name clash, so the repaired version should get a number after its name
   QVERIFY(setUpStyle(2, "Bière de Garde"         , "Kölsch was always right here"));
   QVERIFY(setUpStyle(3, "Biï¿½re de Garde"      , ""));
   // One we don't know how to repair
   QVERIFY(setUpStyle(4, "Unknown ï¿½"           , ""));
   QList<int> const yeastIds = firstIds(connection, "yeast", 1);
   QCOMPARE(yeastIds.size(), 1);
   QVERIFY(runQuery(connection,
                    "UPDATE yeast SET best_for = ?, notes = ? WHERE id = ?",
                    {"Dï¿½sseldorf Altbier", "fermentaï¿½ï¿½es. ï¿½ excelente atï¿½ 15ï¿½C", yeastIds.at(0)}));
   QVERIFY(runQuery(connection,
                    "UPDATE fermentable SET notes = ? WHERE id = ?",
                    {"Blackprinzï¿½ malt", fermentableIds.at(0)}));

   //
   // Copies of some recipes that we used to ship without a sparge step (see correctSuppliedMashes in
   // DatabaseSchemaHelper.cpp).  We use new records so as not to interfere with the other things we are testing.
   //
   auto addSpargeRecipe = [&](QString const & name,
                              QString const & equipmentName,
                              double const batchSize_l,
                              double const mashIn_l,
                              double const mashIn_c,
                              bool const recipeLocked = false) {
      return runQuery(connection, "INSERT INTO mash (name, deleted) VALUES (?, ?)", {name, false}) &&
             runQuery(connection,
                      "INSERT INTO mash_step (name, deleted, mash_id, step_number, mstype, amount_l, step_temp_c, "
                                             "step_time_mins) "
                      "VALUES ('Mash In', ?, (SELECT id FROM mash WHERE name = ?), 1, 'infusion', ?, ?, 60)",
                      {false, name, mashIn_l, mashIn_c}) &&
             runQuery(connection,
                      "INSERT INTO recipe (name, deleted, locked, batch_size, mash_id, equipment_id) "
                      "VALUES (?, ?, ?, ?, (SELECT id FROM mash WHERE name = ?), "
                              "(SELECT id FROM equipment WHERE name = ?))",
                      {name, false, recipeLocked, batchSize_l, name, equipmentName});
   };
   for (char const * const name : {"Sparge test equipment", "Sparge test shared equipment"}) {
      // The program always writes NULL for "not set".  We need to do the same here because, in databases created by old
      // versions of the software, the evaporation rate column has a default value of 0.
      QVERIFY(runQuery(connection,
                       "INSERT INTO equipment (name, deleted, kettle_boil_size_l, kettle_trub_chiller_loss_l, "
                                              "mash_tun_loss_l, kettle_evaporation_per_hour_l, evap_rate) "
                       "VALUES (?, ?, 24.0, 2.83906, 0.946353, NULL, NULL)",
                       {name, false}));
   }
   // As shipped, so should be corrected.  (The first two are Betty Blonde and Darkness English Porter.)
   QVERIFY(addSpargeRecipe("Sparge test: shipped 1"         , "Sparge test equipment"       , 19.0, 11.4752, 68.0));
   QVERIFY(addSpargeRecipe("Sparge test: shipped 2"         , "Sparge test equipment"       , 19.0, 11.8142, 66.0));
   QVERIFY(addSpargeRecipe("Sparge test: shared equipment"  , "Sparge test shared equipment", 19.0, 11.4752, 68.0));
   // This one (Love Lies Bleeding) needs more water if the equipment has hop absorption, but upgrading sets that to 0
   QVERIFY(addSpargeRecipe("Sparge test: hoppy"             , "Sparge test equipment"       , 19.0, 17.1249, 67.0));
   // Changed by the user, so should be left alone
   QVERIFY(addSpargeRecipe("Sparge test: changed amount"    , "Sparge test shared equipment", 19.0, 20.0   , 68.0));
   QVERIFY(addSpargeRecipe("Sparge test: changed temp"      , ""                            , 19.0, 11.4752, 67.0));
   QVERIFY(addSpargeRecipe("Sparge test: changed batch size", ""                            , 10.0, 11.4752, 68.0));
   QVERIFY(addSpargeRecipe("Sparge test: locked", "", 19.0, 11.4752, 68.0, true));
   QVERIFY(addSpargeRecipe("Sparge test: already fixed"     , ""                            , 19.0, 11.4752, 68.0));
   QVERIFY(runQuery(connection,
                    "INSERT INTO mash_step (name, deleted, mash_id, step_number, mstype, amount_l, step_temp_c, "
                                           "step_time_mins) "
                    "VALUES ('My sparge', ?, (SELECT id FROM mash WHERE name = ?), 2, 'sparge', 19.5, 75, 10)",
                    {false, "Sparge test: already fixed"}));
   // Mash not used by any recipe
   QVERIFY(addSpargeRecipe("Sparge test: unused"            , ""                            , 19.0, 11.4752, 68.0));
   QVERIFY(runQuery(connection, "UPDATE recipe SET mash_id = NULL WHERE name = 'Sparge test: unused'"));

   //
   // Copies of the extract recipe for American IPA that we used to ship with the wrong hop times and top-up water (see
   // correctSuppliedExtractRecipes in DatabaseSchemaHelper.cpp).
   //
   // Hop absorption didn't exist until schema version 24.  Upgrading to that sets it to 0 on existing equipment, but it
   // is not set on equipment that was created in that version.
   //
   int constexpr firstSchemaVersionWithHopAbsorption = 24;
   QString const noHopAbsorption{"Extract test equipment"};
   QString const hopAbsorption  {"Extract test equipment with hop absorption"};
   QString const changedTopUp   {"Extract test equipment with different top-up"};
   for (QString const & name : {noHopAbsorption, hopAbsorption, changedTopUp}) {
      QVERIFY(runQuery(connection,
                       "INSERT INTO equipment (name, deleted, top_up_kettle, top_up_water, boiling_point) "
                       "VALUES (?, ?, ?, 0, 100)",
                       {name, false, name == changedTopUp ? 20.0 : 21.4254306748}));
   }
   struct TestHop {
      double   quantity_kg;
      int      step;
      QVariant addAtTime_mins;
      QVariant duration_mins;
   };
   auto addRecipeWithBoil = [&](QString const & name,
                                QString const & equipmentName,
                                double const preBoil_l,
                                QList<TestHop> const & hops,
                                double const batchSize_l = 20.81976479,
                                bool const locked = false) {
      bool succeeded =
         runQuery(connection,
                  "INSERT INTO boil (name, deleted, pre_boil_size_l) VALUES (?, ?, ?)",
                  {name, false, preBoil_l}) &&
         runQuery(connection,
                  "INSERT INTO recipe (name, deleted, locked, batch_size, boil_id, equipment_id) "
                  "VALUES (?, ?, ?, ?, (SELECT id FROM boil WHERE name = ?), "
                          "(SELECT id FROM equipment WHERE name = ?))",
                  {name, false, locked, batchSize_l, name, equipmentName});
      for (auto const & hop : hops) {
         succeeded = succeeded &&
                     runQuery(connection,
                              "INSERT INTO hop_in_recipe (name, deleted, recipe_id, quantity, unit, stage, step, "
                                                         "add_at_time_mins, duration_mins) "
                              "VALUES ('Extract test hop', ?, (SELECT id FROM recipe WHERE name = ?), ?, 'kilograms', "
                                      "'add_to_boil', ?, ?, ?)",
                              {false, name, hop.quantity_kg, hop.step, hop.addAtTime_mins, hop.duration_mins});
      }
      return succeeded;
   };
   double constexpr extractPreBoil_l = 23.658823628;
   QList<TestHop> const hopsWithDuration{{0.034019428, 2, notSet, 60.0},
                                         {0.028349523, 2, notSet, 10.0},
                                         {0.028349523, 2, notSet,  5.0},
                                         {0.028349523, 2, notSet,  0.0}};
   // Same thing in a different order, and with the other sort of error
   QList<TestHop> const hopsInPostBoil{{0.028349523, 3,  0.0, notSet},
                                       {0.028349523, 3,  5.0, notSet},
                                       {0.028349523, 3, 10.0, notSet},
                                       {0.034019428, 3, 60.0, notSet}};
   QList<TestHop> const correctHops{{0.034019428, 2, 60.0, notSet},
                                    {0.028349523, 2, 10.0, notSet},
                                    {0.028349523, 2,  5.0, notSet},
                                    {0.028349523, 2,  0.0, notSet}};
   QList<TestHop> changedHops{hopsWithDuration};
   changedHops[1].quantity_kg = 0.05;
   QString const extractName{"Bt: American IPA - Extract"};
   QVERIFY(addRecipeWithBoil(extractName + " (duration)"  , noHopAbsorption, extractPreBoil_l, hopsWithDuration));
   QVERIFY(addRecipeWithBoil(extractName + " (post-boil)" , hopAbsorption  , extractPreBoil_l, hopsInPostBoil  ));
   QVERIFY(addRecipeWithBoil(extractName + " (hops OK)"   , noHopAbsorption, extractPreBoil_l, correctHops     ));
   QVERIFY(addRecipeWithBoil(extractName + " (new hops)"  , noHopAbsorption, extractPreBoil_l, changedHops     ));
   QVERIFY(addRecipeWithBoil(extractName + " (new top-up)", changedTopUp   , extractPreBoil_l, hopsWithDuration));
   QVERIFY(addRecipeWithBoil(extractName + " (new boil)"  , hopAbsorption  , 26.0            , hopsWithDuration));
   QVERIFY(addRecipeWithBoil(extractName + " (new size)"  , hopAbsorption  , extractPreBoil_l, hopsWithDuration, 10.0));
   QVERIFY(addRecipeWithBoil(extractName + " (locked)"    , hopAbsorption  , extractPreBoil_l, hopsWithDuration,
                             20.81976479, true));
   QVERIFY(addRecipeWithBoil("My recipe"                  , hopAbsorption  , extractPreBoil_l, hopsWithDuration));

   //
   // The all-grain Barleywine only needs correcting if there is hop absorption
   //
   for (QString const & equipmentName : {noHopAbsorption, hopAbsorption}) {
      QString const name = "Barleywine test: " + equipmentName;
      QVERIFY(addRecipeWithBoil(name, equipmentName, 25.55152952, {}));
      QVERIFY(runQuery(connection, "INSERT INTO mash (name, deleted) VALUES (?, ?)", {name, false}));
      QVERIFY(runQuery(connection,
                       "UPDATE recipe SET mash_id = (SELECT id FROM mash WHERE name = ?) WHERE name = ?",
                       {name, name}));
      QVERIFY(runQuery(connection,
                       "INSERT INTO mash_step (name, deleted, mash_id, step_number, mstype, amount_l, step_temp_c, "
                                              "step_time_mins) "
                       "VALUES ('Mash'  , ?, (SELECT id FROM mash WHERE name = ?), 1, 'infusion', 28.8341913, 65, 90), "
                              "('Sparge', ?, (SELECT id FROM mash WHERE name = ?), 2, 'infusion', 8.42632662, 74, 15)",
                       {false, name, false, name}));
   }

   //
   // Efficiency on recipes gets converted from what was, in effect, efficiency into the kettle to brewhouse efficiency (see
   // convertRecipeEfficiencies in DatabaseSchemaHelper.cpp).  This depends on the losses between kettle and fermenter.
   //
   struct EfficiencyTest {
      QString name;
      QString equipmentName;      // Empty means no equipment
      double  batchSize_l;
      double  efficiency_pct;
      double  kettleLoss_l;       // Including hops
      bool    locked  = false;
      bool    deleted = false;
   };
   QString const lossesNoHopAbsorption {"Efficiency test equipment"};
   QString const lossesHopAbsorption   {"Efficiency test equipment with hop absorption"};
   QString const noLosses              {"Efficiency test equipment with no losses"};
   for (QString const & name : {lossesNoHopAbsorption, lossesHopAbsorption, noLosses}) {
      QVERIFY(runQuery(connection,
                       "INSERT INTO equipment (name, deleted, fv_batch_size_l, kettle_trub_chiller_loss_l, boiling_point) "
                       "VALUES (?, ?, 25, ?, 100)",
                       {name, false, name == noLosses ? 0.0 : 2.0}));
   }
   QList<EfficiencyTest> const efficiencyTests{
      {.name = "Efficiency test: simple"        , .equipmentName = lossesNoHopAbsorption, .batchSize_l = 25.0,
       .efficiency_pct = 70.0, .kettleLoss_l = 2.0},
      {.name = "Efficiency test: small batch"   , .equipmentName = lossesNoHopAbsorption, .batchSize_l = 10.0,
       .efficiency_pct = 82.5, .kettleLoss_l = 2.0},
      {.name = "Efficiency test: locked"        , .equipmentName = lossesNoHopAbsorption, .batchSize_l = 25.0,
       .efficiency_pct = 70.0, .kettleLoss_l = 2.0, .locked = true},
      {.name = "Efficiency test: deleted"       , .equipmentName = lossesNoHopAbsorption, .batchSize_l = 25.0,
       .efficiency_pct = 70.0, .kettleLoss_l = 2.0, .deleted = true},
      // See below for the hops: 100 g pellets (hop form not set) at 7 L/kg and 40 g leaf at 5 L/kg
      {.name = "Efficiency test: hops"          , .equipmentName = lossesHopAbsorption  , .batchSize_l = 25.0,
       .efficiency_pct = 70.0, .kettleLoss_l = 2.0 + 0.7 + 0.2},
      {.name = "Efficiency test: no losses"     , .equipmentName = noLosses             , .batchSize_l = 25.0,
       .efficiency_pct = 70.0, .kettleLoss_l = 0.0},
      {.name = "Efficiency test: no equipment"  , .equipmentName = ""                   , .batchSize_l = 25.0,
       .efficiency_pct = 70.0, .kettleLoss_l = 0.0},
      {.name = "Efficiency test: no batch size" , .equipmentName = lossesNoHopAbsorption, .batchSize_l =  0.0,
       .efficiency_pct = 70.0, .kettleLoss_l = 0.0},
   };
   for (auto const & test : efficiencyTests) {
      QVERIFY(runQuery(connection,
                       "INSERT INTO recipe (name, deleted, locked, batch_size, efficiency, equipment_id) "
                       "VALUES (?, ?, ?, ?, ?, (SELECT id FROM equipment WHERE name = ?))",
                       {test.name, test.deleted, test.locked, test.batchSize_l, test.efficiency_pct, test.equipmentName}));
   }
   QVERIFY(runQuery(connection,
                    "INSERT INTO hop (name, deleted, form) "
                    "VALUES ('Efficiency test pellets', ?, NULL), ('Efficiency test leaf', ?, 'leaf')",
                    {false, false}));
   auto addEfficiencyTestHop = [&](QString const & recipeName,
                                   QString const & hopName,
                                   double const quantity_kg,
                                   QString const & stage,
                                   bool const deleted = false) {
      return runQuery(connection,
                      "INSERT INTO hop_in_recipe (name, deleted, recipe_id, hop_id, quantity, unit, stage) "
                      "VALUES ('Efficiency test hop', ?, (SELECT id FROM recipe WHERE name = ?), "
                              "(SELECT id FROM hop WHERE name = ?), ?, 'kilograms', ?)",
                      {deleted, recipeName, hopName, quantity_kg, stage});
   };
   // For equipment without hop absorption, hops should make no difference
   for (QString const & recipeName : {QString{"Efficiency test: hops"}, QString{"Efficiency test: simple"}}) {
      QVERIFY(addEfficiencyTestHop(recipeName, "Efficiency test pellets", 0.06, "add_to_boil"));
      QVERIFY(addEfficiencyTestHop(recipeName, "Efficiency test pellets", 0.04, "add_to_boil"));
      QVERIFY(addEfficiencyTestHop(recipeName, "Efficiency test leaf"   , 0.04, "add_to_boil"));
      // These should be ignored
      QVERIFY(addEfficiencyTestHop(recipeName, "Efficiency test pellets", 0.20, "add_to_fermentation"));
      QVERIFY(addEfficiencyTestHop(recipeName, "Efficiency test pellets", 0.30, "add_to_boil", true));
   }
   //
   // Similarly for the default efficiency.  This is based on the equipment used by the most recipes, not counting the ones we
   // supplied.  So make sure there are plenty of recipes for the equipment we expect to be used, and even more supplied ones
   // for something else.
   //
   static BtStringConst const oldDefaultEfficiency{"defaultEfficiency_pct"};
   auto const resetDefaultEfficiency = qScopeGuard([]() {
      PersistentSettings::remove_ck(oldDefaultEfficiency);
      PersistentSettings::remove_ck(PersistentSettings::Names::defaultBrewhouseEfficiency_pct);
      return;
   });
   PersistentSettings::remove_ck(PersistentSettings::Names::defaultBrewhouseEfficiency_pct);
   PersistentSettings::remove_ck(PersistentSettings::Names::defaultEquipmentKey);
   PersistentSettings::insert_ck(oldDefaultEfficiency, 75.0);
   for (int ii = 0; ii < 100; ++ii) {
      bool const supplied = ii >= 40;
      QVERIFY(runQuery(connection,
                       "INSERT INTO recipe (name, deleted, equipment_id) "
                       "VALUES (?, ?, (SELECT id FROM equipment WHERE name = ?))",
                       {QString{supplied ? "Betty Blonde (%1)" : "Default efficiency test %1"}.arg(ii),
                        false,
                        supplied ? noLosses : lossesNoHopAbsorption}));
   }

   //
   // A hop and a style that are missing details we should fill in -- see DefaultContentLoader::fillInMissingDetails (which has
   // its own test in testFillInMissingDetails, so here we just need to know that it gets called)
   //
   QVERIFY(runQuery(connection,
                    "INSERT INTO hop (name, deleted, origin, substitutes, alpha_pct, cohumulone_pct, "
                                     "total_oil_ml_per_100g, humulene_pct, myrcene_pct) "
                    "VALUES ('Adeena', ?, 'United States of America (USA)', 'Hallertau Mittelfruh, Styrian Golding', "
                            "4.3, 36, 1, 38, 28.5)",
                    {false}));
   QVERIFY(runQuery(connection,
                    "INSERT INTO style (name, deleted, category, style_guide) "
                    "VALUES ('American Light Lager', ?, 'Standard American Beer', 'BJCP2021')",
                    {false}));

   //
   // At this point, the wheat yeasts in the old database are of type 'other', which should get corrected.  We also need some
   // that should stay as 'other'.
   //
   QCOMPARE(countRows(connection, "yeast WHERE ytype = 'other'"), numOldWheatYeasts);
   QVERIFY(runQuery(connection, "UPDATE yeast SET ytype = 'other' WHERE ytype = 'wine' OR name LIKE '%Berliner%'"));
   int const numNonWheatOtherYeasts = countRows(connection, "yeast WHERE ytype = 'other'") - numOldWheatYeasts;
   QVERIFY(countRows(connection, "yeast WHERE ytype = 'other' AND name LIKE '%Berliner%'") > 0);
   QVERIFY(numNonWheatOtherYeasts > countRows(connection, "yeast WHERE ytype = 'other' AND name LIKE '%Berliner%'"));
   // And we shouldn't change things that aren't 'other', even if they have "wheat" in their name
   int const numAleYeasts = countRows(connection, "yeast WHERE ytype = 'ale'");
   QVERIFY(countRows(connection, "yeast WHERE ytype = 'ale' AND name LIKE '%Wheat%'") > 0);

   QVERIFY(DatabaseSchemaHelper::migrate(Database::instance(Database::DbType::SQLite),
                                         lastSchemaVersionWithMashTunFigures,
                                         firstSchemaVersionWithHopAbsorption,
                                         connection));
   QVERIFY(runQuery(connection,
                    "UPDATE equipment SET hop_absorption_pellet_lkg = NULL, hop_absorption_leaf_lkg = NULL "
                    "WHERE name IN (?, ?)",
                    {hopAbsorption, lossesHopAbsorption}));
   QVERIFY(DatabaseSchemaHelper::migrate(Database::instance(Database::DbType::SQLite),
                                         firstSchemaVersionWithHopAbsorption,
                                         DatabaseSchemaHelper::latestVersion,
                                         connection));
   QCOMPARE(DatabaseSchemaHelper::schemaVersion(connection), DatabaseSchemaHelper::latestVersion);

   //
   // Check missing sparge steps were added where they should be, and not anywhere else
   //
   auto mashStepsFor = [&](QString const & mashName) {
      QSqlQuery query{connection};
      query.prepare("SELECT step_number, mash_step.name, mstype, amount_l, step_temp_c, step_time_mins FROM mash_step "
                    "INNER JOIN mash ON mash.id = mash_step.mash_id WHERE mash.name = ? ORDER BY step_number");
      query.addBindValue(mashName);
      QStringList steps;
      if (!query.exec()) {
         steps.append(query.lastError().text());
      }
      while (query.next()) {
         QStringList fields;
         for (int ii = 0; ii < 6; ++ii) {
            fields.append(query.value(ii).toString());
         }
         steps.append(fields.join(' '));
      }
      return steps.join("; ");
   };
   QCOMPARE(mashStepsFor("Sparge test: shipped 1"),
            QString{"1 Mash In infusion 11.4752 68 60; 2 Batch Sparge sparge 18.9 76 15"});
   QCOMPARE(mashStepsFor("Sparge test: shipped 2"),
            QString{"1 Mash In infusion 11.8142 66 60; 2 Batch Sparge sparge 18.7 76 15"});
   QCOMPARE(mashStepsFor("Sparge test: shared equipment"),
            QString{"1 Mash In infusion 11.4752 68 60; 2 Batch Sparge sparge 18.9 76 15"});
   QCOMPARE(mashStepsFor("Sparge test: hoppy"),
            QString{"1 Mash In infusion 17.1249 67 60; 2 Fly Sparge sparge 15.5 76 15"});
   QCOMPARE(mashStepsFor("Sparge test: changed amount"    ), QString{"1 Mash In infusion 20 68 60"});
   QCOMPARE(mashStepsFor("Sparge test: changed temp"      ), QString{"1 Mash In infusion 11.4752 67 60"});
   QCOMPARE(mashStepsFor("Sparge test: changed batch size"), QString{"1 Mash In infusion 11.4752 68 60"});
   QCOMPARE(mashStepsFor("Sparge test: locked"            ), QString{"1 Mash In infusion 11.4752 68 60"});
   QCOMPARE(mashStepsFor("Sparge test: unused"            ), QString{"1 Mash In infusion 11.4752 68 60"});
   QCOMPARE(mashStepsFor("Sparge test: already fixed"     ),
            QString{"1 Mash In infusion 11.4752 68 60; 2 My sparge sparge 19.5 75 10"});
   auto evaporationFor = [&](QString const & columnName, QString const & equipmentName) {
      QSqlQuery query{connection};
      query.prepare(QString{"SELECT %1 FROM equipment WHERE name = ?"}.arg(columnName));
      query.addBindValue(equipmentName);
      return (query.exec() && query.next()) ? query.value(0) : QVariant{"Error reading evaporation"};
   };
   QVERIFY(isValue(evaporationFor("kettle_evaporation_per_hour_l", "Sparge test equipment"),  3.0));
   QVERIFY(isValue(evaporationFor("evap_rate"                    , "Sparge test equipment"), 12.5));
   QVERIFY2(isUnset(evaporationFor("kettle_evaporation_per_hour_l", "Sparge test shared equipment")),
            "Evaporation rate wrongly set on equipment also used by another recipe");

   //
   // Check the extract recipes.  We show each hop as step, "add at" time and duration.
   //
   auto describe = [&](QString const & recipeName) {
      QSqlQuery query{connection};
      query.prepare("SELECT top_up_pre_boil_l, pre_boil_size_l FROM recipe INNER JOIN boil ON boil.id = recipe.boil_id "
                    "WHERE recipe.name = ?");
      query.addBindValue(recipeName);
      if (!query.exec() || !query.next()) {
         return QString{"Error reading recipe"};
      }
      QString description = QString{"Top-up %1, pre-boil %2, hops"}.arg(query.value(0).toDouble(), 0, 'f', 2)
                                                                   .arg(query.value(1).toDouble(), 0, 'f', 2);
      query.prepare("SELECT step, add_at_time_mins, duration_mins FROM hop_in_recipe "
                    "WHERE recipe_id = (SELECT id FROM recipe WHERE name = ?) ORDER BY id");
      query.addBindValue(recipeName);
      if (!query.exec()) {
         return QString{"Error reading hops"};
      }
      while (query.next()) {
         description += " " + query.value(0).toString();
         for (int const ii : {1, 2}) {
            description += "/" + (query.value(ii).isNull() ? QString{"-"} : query.value(ii).toString());
         }
      }
      return description;
   };
   QString const correctedHops{"hops 2/60/- 2/10/- 2/5/- 2/0/-"};
   QString const originalHops {"hops 2/-/60 2/-/10 2/-/5 2/-/0"};
   QCOMPARE(describe(extractName + " (duration)"  ), "Top-up 22.04, pre-boil 23.66, " + correctedHops);
   QCOMPARE(describe(extractName + " (post-boil)" ),
            QString{"Top-up 22.87, pre-boil 24.49, hops 2/0/- 2/5/- 2/10/- 2/60/-"});
   QCOMPARE(describe(extractName + " (hops OK)"   ), "Top-up 22.04, pre-boil 23.66, " + correctedHops);
   QCOMPARE(describe(extractName + " (new hops)"  ), "Top-up 22.04, pre-boil 23.66, " + originalHops);
   QCOMPARE(describe(extractName + " (new top-up)"), "Top-up 20.00, pre-boil 23.66, " + correctedHops);
   QCOMPARE(describe(extractName + " (new boil)"  ), "Top-up 22.87, pre-boil 26.00, " + correctedHops);
   QCOMPARE(describe(extractName + " (new size)"  ), "Top-up 21.43, pre-boil 23.66, " + originalHops);
   QCOMPARE(describe(extractName + " (locked)"    ), "Top-up 21.43, pre-boil 23.66, " + originalHops);
   QCOMPARE(describe("My recipe"                  ), "Top-up 21.43, pre-boil 23.66, " + originalHops);

   //
   // Check the all-grain Barleywine
   //
   auto isBarleywine = [&](QString const & equipmentName, double const sparge_l, double const preBoil_l) {
      QSqlQuery query{connection};
      query.prepare("SELECT amount_l, pre_boil_size_l FROM recipe "
                    "INNER JOIN boil ON boil.id = recipe.boil_id "
                    "INNER JOIN mash_step ON mash_step.mash_id = recipe.mash_id "
                    "WHERE recipe.name = ? ORDER BY step_number");
      query.addBindValue("Barleywine test: " + equipmentName);
      return query.exec() &&
             query.next() && std::abs(query.value(0).toDouble() - 28.8342  ) < 0.001 &&
             query.next() && std::abs(query.value(0).toDouble() - sparge_l ) < 0.001 &&
                             std::abs(query.value(1).toDouble() - preBoil_l) < 0.001 &&
             !query.next();
   };
   QVERIFY(isBarleywine(noHopAbsorption,  8.4263, 25.5515));
   QVERIFY(isBarleywine(hopAbsorption  , 10.0163, 27.1415));

   {
      EquipmentTunFigures const figures = equipmentTunFigures(connection, equipmentIds.at(0));
      QVERIFY2(isValue(figures.weight, 5.0) && isValue(figures.specificHeat, 0.12),
               "Mash tun figures not copied to unshared equipment");
   }
   {
      EquipmentTunFigures const figures = equipmentTunFigures(connection, equipmentIds.at(1));
      QVERIFY2(isUnset(figures.weight) && isUnset(figures.specificHeat),
               "Mash tun figures wrongly copied to equipment shared by recipes with different figures");
   }
   {
      EquipmentTunFigures const figures = equipmentTunFigures(connection, equipmentIds.at(2));
      QVERIFY2(isValue(figures.weight, 7.0) && isValue(figures.specificHeat, 0.25),
               "Mash tun figures not copied to equipment shared by recipes with same figures");
   }
   {
      EquipmentTunFigures const figures = equipmentTunFigures(connection, equipmentIds.at(3));
      QVERIFY2(isValue(figures.weight, 3.0) && isValue(figures.specificHeat, 0.0),
               "Equipment that already had tun figures was changed");
   }
   {
      EquipmentTunFigures const figures = equipmentTunFigures(connection, equipmentIds.at(4));
      QVERIFY2(isUnset(figures.weight) && isUnset(figures.specificHeat),
               "Mash tun figures wrongly copied to equipment that mashes in the kettle");
   }
   {
      EquipmentTunFigures const figures = equipmentTunFigures(connection, equipmentIds.at(5));
      QVERIFY2(isValue(figures.weight, 4.0) && isValue(figures.specificHeat, 0.3),
               "Mash tun figures not used to fill zero / unset equipment figures");
   }
   {
      EquipmentTunFigures const figures = equipmentTunFigures(connection, equipmentIds.at(6));
      QVERIFY2(isValue(figures.weight, 5.0) && isValue(figures.specificHeat, 0.12),
               "Mash tun figures not used to replace incomplete equipment figures");
   }
   {
      EquipmentTunFigures const figures = equipmentTunFigures(connection, equipmentIds.at(7));
      QVERIFY2(isValue(figures.weight, 3.0) && isUnset(figures.specificHeat),
               "Incomplete mash tun figures wrongly combined with incomplete equipment figures");
   }

   //
   // Check top-up water moved to recipes, and boiling point to settings
   //
   auto recipeTopUp = [&](QString const & columnName, int const index) {
      QSqlQuery query{connection};
      query.prepare(QString{"SELECT %1 FROM recipe WHERE id = ?"}.arg(columnName));
      query.addBindValue(recipeIds.at(index));
      return (query.exec() && query.next()) ? query.value(0) : QVariant{"Error reading top-up"};
   };
   QVERIFY(isValue(recipeTopUp("top_up_pre_boil_l", 0), 12.5));
   QVERIFY(isValue(recipeTopUp("top_up_pre_fermentation_l", 0),  7.5));
   for (int const ii : {1, 2}) {
      QVERIFY(isValue(recipeTopUp("top_up_pre_boil_l", ii), 3.0));
      QVERIFY(isUnset(recipeTopUp("top_up_pre_fermentation_l", ii)));
   }
   QVERIFY(isUnset(recipeTopUp("top_up_pre_boil_l", 3)));
   QVERIFY(isUnset(recipeTopUp("top_up_pre_fermentation_l", 3)));
   QVERIFY(isValue(recipeTopUp("ro_water_top_up_pct", 0), 40.0));
   QVERIFY(isValue(recipeTopUp("ro_water_top_up_pct", 1),  0.0));
   {
      QSqlQuery query{connection};
      QVERIFY(query.exec("SELECT forecast_original_gravity_sg FROM brew_log WHERE name = 'Late sugar test'"));
      QVERIFY(query.next());
      QVERIFY(isValue(query.value(0), 0.0));
   }
   QCOMPARE(PersistentSettings::value_ck(PersistentSettings::Names::boilingPoint_c).toDouble(), 95.5);
   {
      QSqlQuery query{connection};
      QVERIFY(query.exec("SELECT forecast_original_gravity_sg, expected_top_up_pre_boil_l, expected_top_up_pre_fermentation_l, "
                                "measured_top_up_pre_boil_l, measured_top_up_pre_fermentation_l "
                         "FROM brew_log WHERE name LIKE 'Top-up test%' ORDER BY name"));
      for (double const expectedForecast : {0.0, 1.094, 1.055}) {
         bool const isRecipe0 = expectedForecast != 1.055;
         QVERIFY(query.next());
         QVERIFY2(isValue(query.value(0), expectedForecast), "Wrong forecast OG after upgrade");
         QVERIFY(isValue(query.value(1), isRecipe0 ? 12.5 : 3.0));
         QVERIFY(isRecipe0 ? isValue(query.value(2), 7.5) : isUnset(query.value(2)));
         QVERIFY2(isUnset(query.value(3)) && isUnset(query.value(4)), "Measured top-up water should be 'not recorded'");
      }
   }

   //
   // Check efficiencies.  Potential extract × efficiency ÷ volume should be the same as before, where volume used to be
   // batch size plus kettle losses, and is now just batch size.
   //
   for (auto const & test : efficiencyTests) {
      QSqlQuery query{connection};
      query.prepare("SELECT brewhouse_efficiency_pct FROM recipe WHERE name = ?");
      query.addBindValue(test.name);
      QVERIFY(query.exec());
      QVERIFY(query.next());
      double const newEfficiency_pct = query.value(0).toDouble();
      double const expected_pct =
         test.kettleLoss_l > 0.0 ? test.efficiency_pct * test.batchSize_l / (test.batchSize_l + test.kettleLoss_l) :
                                   test.efficiency_pct;
      QVERIFY2(std::abs(newEfficiency_pct - expected_pct) < 0.000001,
               qPrintable(QString{"%1: efficiency is %2 but should be %3"}.arg(test.name)
                                                                          .arg(newEfficiency_pct)
                                                                          .arg(expected_pct)));
   }
   // 75% × 25 L ÷ 27 L, rounded to one decimal place
   QCOMPARE(PersistentSettings::value_ck(PersistentSettings::Names::defaultBrewhouseEfficiency_pct).toDouble(), 69.4);

   //
   // Check sparge temperature and pH
   //
   {
      QSqlQuery query{connection};
      QVERIFY(query.exec("SELECT step_temp_c, start_acidity_ph FROM mash_step WHERE name = 'Sparge migration test' "
                         "ORDER BY id"));
      QVERIFY(query.next());
      QVERIFY(isValue(query.value(0),  0.0));
      QVERIFY(isUnset(query.value(1)));
      QVERIFY(query.next());
      QVERIFY(isValue(query.value(0), 75.0));
      QVERIFY(isValue(query.value(1),  5.8));
      QVERIFY(query.next());
      QVERIFY(isValue(query.value(0), 77.0));
      QVERIFY(isValue(query.value(1),  5.6));
      QVERIFY(query.next());
      QVERIFY(isValue(query.value(0), 76.0));
      QVERIFY(isUnset(query.value(1)));
      QVERIFY(!query.next());
   }

   //
   // Check damaged accents were repaired
   //
   auto getText = [&](QString const & tableName, QString const & columnName, int const id) {
      QSqlQuery query{connection};
      query.prepare(QString{"SELECT %1 FROM %2 WHERE id = ?"}.arg(columnName, tableName));
      query.addBindValue(id);
      return query.exec() && query.next() ? query.value(0).toString() : QString{"[ERROR]"};
   };
   QCOMPARE(getText("style", "name" , styleIds.at(0)), QString{"Kölsch"});
   QCOMPARE(getText("style", "notes", styleIds.at(0)), QString{"Kölsch-style beers; Nøgne ø porter; Nöel"});
   QCOMPARE(getText("style", "name" , styleIds.at(1)), QString{"Oktoberfest/Märzen"});
   QCOMPARE(getText("style", "notes", styleIds.at(1)), QString{"Vï¿½nern is not one of our words"});
   QCOMPARE(getText("style", "name" , styleIds.at(2)), QString{"Bière de Garde"});
   QCOMPARE(getText("style", "notes", styleIds.at(2)), QString{"Kölsch was always right here"});
   QCOMPARE(getText("style", "name" , styleIds.at(3)), QString{"Bière de Garde (1)"});
   QCOMPARE(getText("style", "name" , styleIds.at(4)), QString{"Unknown ï¿½"});
   QCOMPARE(getText("yeast", "best_for", yeastIds.at(0)), QString{"Düsseldorf Altbier"});
   QCOMPARE(getText("yeast", "notes"   , yeastIds.at(0)), QString{"fermentações. É excelente até 15°C"});
   QCOMPARE(getText("fermentable", "notes", fermentableIds.at(0)), QString{"Blackprinz® malt"});

   //
   // Check supplier merged into producer
   //
   QCOMPARE(getText("fermentable", "producer", fermentableIds.at(0)), QString{"Maltster A"});
   QCOMPARE(getText("fermentable", "producer", fermentableIds.at(1)), QString{"Maltster B"});
   QCOMPARE(getText("fermentable", "producer", fermentableIds.at(2)), QString{"Maltster C"});
   QCOMPARE(getText("fermentable", "producer", fermentableIds.at(3)), QString{"Maltster D"});

   auto isYeastAddition = [&](int const index, QString const & stage, std::optional<int> const step) {
      QSqlQuery query{connection};
      query.prepare("SELECT stage, step FROM yeast_in_recipe WHERE id = ?");
      query.addBindValue(yeastAdditionIds.at(index));
      return query.exec() && query.next() && query.value(0).toString() == stage &&
             (step ? query.value(1).toInt() == *step : query.value(1).isNull());
   };
   QVERIFY2(isYeastAddition(0, "add_to_fermentation", std::nullopt), "Yeast in mash not moved to fermentation");
   QVERIFY2(isYeastAddition(1, "add_to_mash"        , 2           ), "Souring culture in mash changed");
   QVERIFY2(isYeastAddition(2, "add_to_fermentation", 2           ), "Yeast in fermentation changed");
   QSqlQuery attenuationQuery{connection};
   QVERIFY(attenuationQuery.exec("SELECT MIN(computed_attenuation_pct), MAX(computed_attenuation_pct) FROM brew_log"));
   QVERIFY(attenuationQuery.next());
   QVERIFY2(isValue(attenuationQuery.value(0),  0.0), "Negative attenuation not removed");
   QVERIFY2(isValue(attenuationQuery.value(1), 75.5), "Attenuation changed");
   QSqlQuery preBoilEfficiencyQuery{connection};
   QVERIFY(preBoilEfficiencyQuery.exec("SELECT computed_grain_to_kettle_efficiency_pct FROM brew_log "
                                       "WHERE computed_grain_to_kettle_efficiency_pct IS NOT NULL ORDER BY id"));
   for (double const expected : {0.0, 102.5, 103.5}) {
      QVERIFY(preBoilEfficiencyQuery.next());
      QVERIFY2(isValue(preBoilEfficiencyQuery.value(0), expected), "Wrong efficiency into boil kettle after upgrade");
   }
   for (auto const & test : brewLogEfficiencyTests) {
      QSqlQuery brewhouseEfficiencyQuery{connection};
      brewhouseEfficiencyQuery.prepare("SELECT computed_brewhouse_efficiency_pct FROM brew_log WHERE name = ?");
      brewhouseEfficiencyQuery.addBindValue(test.name);
      QVERIFY(brewhouseEfficiencyQuery.exec() && brewhouseEfficiencyQuery.next());
      QVERIFY2(isValue(brewhouseEfficiencyQuery.value(0), test.shouldBeReset ? 0.0 : 79.5), qPrintable(test.name));
   }
   QSqlQuery expectedAbvQuery{connection};
   QVERIFY(expectedAbvQuery.exec("SELECT expected_alcohol_by_volume_pct FROM brew_log "
                                 "WHERE expected_alcohol_by_volume_pct IS NOT NULL ORDER BY id"));
   for (double const expected : {0.0, 5.2, 5.3, 5.4}) {
      QVERIFY(expectedAbvQuery.next());
      QVERIFY2(isValue(expectedAbvQuery.value(0), expected), "Wrong expected ABV after upgrade");
   }

   //
   // Every table and column in a freshly-created database should be present in the upgraded one.  (We report all the
   // missing ones before failing, as that's more helpful than stopping at the first.)
   //
   QMap<QString, QSet<QString>> const upgradedSchema = getSchema(connection);
   QStringList missing;
   for (auto const & [tableName, freshColumns] : freshSchema.asKeyValueRange()) {
      if (!upgradedSchema.contains(tableName)) {
         missing.append(QString{"table %1"}.arg(tableName));
         continue;
      }
      QSet<QString> const & upgradedColumns = upgradedSchema.value(tableName);
      for (QString const & columnName : freshColumns) {
         if (!upgradedColumns.contains(columnName)) {
            missing.append(QString{"column %1.%2"}.arg(tableName, columnName));
         }
      }
   }
   QVERIFY2(missing.isEmpty(), qPrintable("Upgraded DB is missing " + missing.join(", ")));

   //
   // Conversely, it's not necessarily an error for the upgraded database to have extra tables or columns, but it
   // probably means a migration forgot to drop something, so we log it.
   //
   for (auto ii = upgradedSchema.cbegin(); ii != upgradedSchema.cend(); ++ii) {
      QString       const & tableName       = ii.key();
      QSet<QString> const & upgradedColumns = ii.value();
      if (!freshSchema.contains(tableName)) {
         qWarning() << Q_FUNC_INFO << "Upgraded DB has extra table" << tableName;
         continue;
      }
      for (QString const & columnName : upgradedColumns - freshSchema.value(tableName)) {
         qWarning() << Q_FUNC_INFO << "Upgraded DB has extra column" << tableName << "." << columnName;
      }
   }

   //
   // Specifically, we should have dropped the old mash tun columns
   //
   for (char const * const columnName : {"tun_weight_kg", "tun_specific_heat_calgc", "equip_adjust", "sparge_temp", "ph"}) {
      QVERIFY2(!upgradedSchema.value("mash").contains(columnName),
               qPrintable(QString{"Upgraded DB still has mash.%1"}.arg(columnName)));
   }
   for (char const * const columnName : {"top_up_kettle", "top_up_water", "boiling_point"}) {
      QVERIFY2(!upgradedSchema.value("equipment").contains(columnName),
               qPrintable(QString{"Upgraded DB still has equipment.%1"}.arg(columnName)));
   }

   //
   // Some migrations add rows (eg where data that used to be held in one table is split out into several), so we just
   // check we didn't lose any.
   //
   for (QString const & tableName : tablesToCount) {
      int const numRowsAfter = countRows(connection, tableName);
      qInfo() <<
         Q_FUNC_INFO << "Table" << tableName << "had" << rowCountsBefore.value(tableName) << "rows before upgrade and" <<
         numRowsAfter << "after";
      QVERIFY2(numRowsAfter >= rowCountsBefore.value(tableName),
               qPrintable(QString{"Rows lost from %1 in upgrade"}.arg(tableName)));
   }

   //
   // Check that the upgrade didn't leave any dangling foreign keys.  (DatabaseSchemaHelper::migrate turns off foreign
   // key enforcement during the upgrade, so this wouldn't otherwise be caught.)
   //
   QSqlQuery foreignKeyCheck{connection};
   QVERIFY(foreignKeyCheck.exec("PRAGMA foreign_key_check"));
   QStringList foreignKeyErrors;
   while (foreignKeyCheck.next()) {
      foreignKeyErrors.append(
         QString{"%1 row %2 -> %3"}.arg(foreignKeyCheck.value(0).toString(),
                                        foreignKeyCheck.value(1).toString(),
                                        foreignKeyCheck.value(2).toString())
      );
   }
   QVERIFY2(foreignKeyErrors.isEmpty(), qPrintable("Foreign key errors: " + foreignKeyErrors.join(", ")));

   //
   // Existing equipment should get hop absorption rates of zero (rather than NULL, which would mean typical values), so
   // that upgrading doesn't change the volumes of existing recipes -- see migrate_to_24.  (We exclude the equipment for
   // which we reset the rates above.)
   //
   QSqlQuery hopAbsorptionCheck{connection};
   hopAbsorptionCheck.prepare(
      "SELECT COUNT(*) FROM equipment "
      "WHERE (hop_absorption_pellet_lkg IS NULL OR hop_absorption_pellet_lkg <> 0 "
             "OR hop_absorption_leaf_lkg IS NULL OR hop_absorption_leaf_lkg <> 0) "
      "AND name NOT IN (?, ?)"
   );
   hopAbsorptionCheck.addBindValue(hopAbsorption);
   hopAbsorptionCheck.addBindValue(lossesHopAbsorption);
   QVERIFY(hopAbsorptionCheck.exec());
   QVERIFY(hopAbsorptionCheck.next());
   QVERIFY2(hopAbsorptionCheck.value(0).toInt() == 0, "Upgraded equipment should have zero hop absorption rates");
   QVERIFY2(countRows(connection, "equipment") > 0, "No equipment to check hop absorption rates on");

   //
   // Existing yeasts should have no packet size, but should have a (canonical) packet size unit, because the latter is
   // not optional -- see migrate_to_25.
   //
   QSqlQuery packetSizeCheck{connection};
   QVERIFY(packetSizeCheck.exec(
      "SELECT COUNT(*) FROM yeast "
      "WHERE packet_size_quantity IS NOT NULL OR packet_size_unit IS NULL OR packet_size_unit <> 'kilograms' "
      "OR cells_per_packet_billions IS NOT NULL"
   ));
   QVERIFY(packetSizeCheck.next());
   QVERIFY2(packetSizeCheck.value(0).toInt() == 0,
            "Upgraded yeasts should have no packet size or cells per packet, and a packet size unit of kilograms");

   //
   // The yeasts that were of type 'Wheat' in the old database should be 'wheat' again, and other yeasts should not have
   // changed type -- see migrate_to_25.
   //
   QCOMPARE(countRows(connection, "yeast WHERE ytype = 'wheat'"), numOldWheatYeasts     );
   QCOMPARE(countRows(connection, "yeast WHERE ytype = 'other'"), numNonWheatOtherYeasts);
   QCOMPARE(countRows(connection, "yeast WHERE ytype = 'ale'"  ), numAleYeasts          );

   QCOMPARE(countRows(connection, "hop WHERE name = 'Adeena' AND notes LIKE 'Adeena is a cross between%'"), 1);
   QCOMPARE(countRows(connection,
                      "style WHERE style_guide = 'BJCP2021' AND category_number = '1' AND style_letter = 'A'"), 1);

   //
   // Fermentables with no yield should have been given a fine grind yield of 0, and others left alone -- see
   // migrate_to_25.
   //
   auto fineGrindYield = [&](int const index) {
      QSqlQuery query{connection};
      query.prepare("SELECT fine_grind_yield_pct FROM fermentable WHERE id = ?");
      query.addBindValue(fermentableIds.at(index));
      return (query.exec() && query.next()) ? query.value(0) : QVariant{"Error reading yield"};
   };
   QVERIFY2(isValue(fineGrindYield(0),  0.0), "Fermentable without yield not given a yield of 0");
   QVERIFY2(isValue(fineGrindYield(1), 80.0), "Existing fine grind yield changed");
   QVERIFY2(isUnset(fineGrindYield(2)), "Fine grind yield set on fermentable with coarse grind yield");
   QVERIFY2(isUnset(fineGrindYield(3)), "Fine grind yield set on fermentable with potential yield");

   //
   // Every stock purchase should have at least one of date ordered and date received -- see migrate_to_25.  (Old
   // inventory entries are given a date received in migrate_to_19.)
   //
   for (char const * const tableName : {"fermentable_stock_purchase",
                                        "hop_stock_purchase",
                                        "misc_stock_purchase",
                                        "yeast_stock_purchase"}) {
      QSqlQuery stockPurchaseDateCheck{connection};
      QVERIFY(stockPurchaseDateCheck.exec(
         QString{"SELECT COUNT(*) FROM %1 WHERE date_ordered IS NULL AND date_received IS NULL"}.arg(tableName)
      ));
      QVERIFY(stockPurchaseDateCheck.next());
      QVERIFY2(stockPurchaseDateCheck.value(0).toInt() == 0,
               qPrintable(QString{"Upgraded %1 has rows with neither date ordered nor date received"}.arg(tableName)));
   }

   return;
}

void DatabaseTests::testLockingAndSharing() {
   // We don't want the changes below to create new versions of Recipes
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   //
   // Set up a mash, with a couple of steps, used by two recipes
   //
   auto mash = std::make_shared<Mash>("Test Shared Mash");
   ObjectStoreWrapper::insert(mash);
   for (char const * const stepName : {"Test Sacch Rest", "Test Mash Out"}) {
      mash->add(std::make_shared<MashStep>(stepName));
   }
   QCOMPARE(mash->numSteps(), 2u);

   auto recipeA = std::make_shared<Recipe>("Test Locking Recipe A");
   auto recipeB = std::make_shared<Recipe>("Test Locking Recipe B");
   ObjectStoreWrapper::insert(recipeA);
   ObjectStoreWrapper::insert(recipeB);
   recipeA->setMash(mash);
   recipeB->setMash(mash);

   QCOMPARE(RecipeUtils::recipesUsing(*mash).size(), 2);
   QVERIFY(RecipeUtils::lockReason(*mash) == RecipeUtils::LockReason::NotLocked);
   QString description = RecipeUtils::describeSharingAndLocking(*mash, recipeA.get());
   QVERIFY2(description.contains(recipeB->name()) && !description.contains(recipeA->name()), qPrintable(description));

   //
   // Locking the mash should be stored in the database (not just in the object)
   //
   mash->setLocked(true);
   QVERIFY(RecipeUtils::lockReason(*mash) == RecipeUtils::LockReason::ItemLocked);
   {
      QSqlQuery query{Database::instance().sqlDatabase()};
      query.prepare("SELECT locked FROM mash WHERE id = ?");
      query.addBindValue(mash->key());
      QVERIFY2(query.exec() && query.next(), qPrintable(query.lastError().text()));
      QVERIFY(query.value(0).toBool());
   }

   //
   // Making a copy for recipe A should give an unlocked copy, with the same steps, which only recipe A uses
   //
   std::shared_ptr<Mash> const copy = RecipeUtils::useCopyFor<Mash>(*recipeA);
   QVERIFY(copy);
   QVERIFY(copy->key() > 0 && copy->key() != mash->key());
   QVERIFY(!copy->locked());
   QCOMPARE(copy->numSteps(), mash->numSteps());
   QVERIFY2(copy->name().contains(recipeA->name()), qPrintable(copy->name()));
   QCOMPARE(recipeA->mash()->key(), copy->key());
   QCOMPARE(RecipeUtils::recipesUsing(*copy).size(), 1);
   QCOMPARE(RecipeUtils::recipesUsing(*mash).size(), 1);
   QVERIFY(RecipeUtils::lockReason(*copy) == RecipeUtils::LockReason::NotLocked);

   //
   // A mash used by a locked recipe is, in effect, locked, even though its own flag isn't set
   //
   mash->setLocked(false);
   QVERIFY(RecipeUtils::lockReason(*mash) == RecipeUtils::LockReason::NotLocked);
   recipeB->setLocked(true);
   QVERIFY(RecipeUtils::lockReason(*mash) == RecipeUtils::LockReason::UsedByLockedRecipe);
   description = RecipeUtils::describeSharingAndLocking(*mash, nullptr);
   QVERIFY2(description.contains(recipeB->name()), qPrintable(description));
   // But it doesn't affect the copy
   QVERIFY(RecipeUtils::lockReason(*copy) == RecipeUtils::LockReason::NotLocked);

   return;
}

void DatabaseTests::testAutomaticVersioning() {
   bool const savedVersioning = RecipeUtils::getAutomaticVersioningEnabled();
   RecipeUtils::setAutomaticVersioningEnabled(true);
   auto restoreVersioning = qScopeGuard([savedVersioning]() {
      RecipeUtils::setAutomaticVersioningEnabled(savedVersioning);
   });

   //
   // A recipe with something in it that we can change.  (Changes to a Recipe's own fields don't trigger versioning --
   // see NamedEntity::owningRecipe -- so we make our changes to the Misc addition.)
   //
   auto recipe = std::make_shared<Recipe>("Test Versioning Recipe");
   ObjectStoreWrapper::insert(recipe);
   auto misc = std::make_shared<Misc>("Test Versioning Misc");
   ObjectStoreWrapper::insert(misc);
   auto addition = std::make_shared<RecipeAdditionMisc>(*recipe, *misc);
   recipe->addAddition(addition);

   //
   // Changing a recipe that has not been brewed does not create a new version
   //
   addition->setName("Test Versioning Addition - Change 1");
   QVERIFY(!recipe->hasAncestors());

   //
   // Brew the recipe, then fill in the brew log.  This does not create a new version, because the brew log is not part
   // of the recipe.
   //
   auto brewLog1 = std::make_shared<BrewLog>(*recipe);
   brewLog1->populateNote(recipe.get());
   ObjectStoreWrapper::insert(brewLog1);
   QCOMPARE(recipe->brewLogs().size(), 1);
   brewLog1->setMeasuredPreBoilGravity_sg(1.042);
   brewLog1->setNotes("Test Versioning Brew Log 1");
   QVERIFY(!recipe->hasAncestors());

   //
   // Now changing the recipe should create a new version, ie the recipe gets an ancestor (aka previous version), which
   // is locked and has the brew log.
   //
   addition->setName("Test Versioning Addition - Change 2");
   QVERIFY(recipe->hasAncestors());
   QCOMPARE(recipe->ancestors().size(), 1);
   std::shared_ptr<Recipe> const firstVersion = recipe->ancestors().first();
   QVERIFY(firstVersion->locked());
   QVERIFY(!recipe->locked());
   QVERIFY(recipe->brewLogs().isEmpty());
   QCOMPARE(firstVersion->brewLogs().size(), 1);
   QCOMPARE(firstVersion->brewLogs().first()->key(), brewLog1->key());
   QCOMPARE(RecipeUtils::brewLogsForRecipeAndAncestors(*recipe).size(), 1);
   // The snapshot has the recipe as it was before the change
   QCOMPARE(firstVersion->miscAdditions().size(), 1);
   QCOMPARE(firstVersion->miscAdditions().first()->name(), QString{"Test Versioning Addition - Change 1"});

   //
   // Further changes, before the recipe is brewed again, do not create more versions
   //
   addition->setName("Test Versioning Addition - Change 3");
   addition->setName("Test Versioning Addition - Change 4");
   QCOMPARE(recipe->ancestors().size(), 1);

   //
   // Brew it again.  As before, creating and filling in the brew log does not create a new version.
   //
   auto brewLog2 = std::make_shared<BrewLog>(*recipe);
   brewLog2->populateNote(recipe.get());
   ObjectStoreWrapper::insert(brewLog2);
   brewLog2->setNotes("Test Versioning Brew Log 2");
   QCOMPARE(recipe->ancestors().size(), 1);
   QCOMPARE(recipe->brewLogs().size(), 1);

   //
   // The next change creates a second version, which gets the second brew log
   //
   addition->setName("Test Versioning Addition - Change 5");
   QCOMPARE(recipe->ancestors().size(), 2);
   std::shared_ptr<Recipe> const secondVersion = recipe->ancestors().first();
   QVERIFY(secondVersion->key() != firstVersion->key());
   QVERIFY(recipe->brewLogs().isEmpty());
   QCOMPARE(secondVersion->brewLogs().size(), 1);
   QCOMPARE(secondVersion->brewLogs().first()->key(), brewLog2->key());
   QCOMPARE(firstVersion->brewLogs().size(), 1);
   QCOMPARE(RecipeUtils::brewLogsForRecipeAndAncestors(*recipe).size(), 2);

   //
   // The links between the versions should also be in the database, otherwise we'd lose some of them on restart.  Note
   // that a recipe with no previous version has its own ID as its ancestor ID.
   //
   auto const ancestorIdInDb = [](Recipe const & version) {
      BtSqlQuery query{Database::instance().sqlDatabase()};
      query.prepare("SELECT ancestor_id FROM recipe WHERE id = ?");
      query.addBindValue(version.key());
      return (query.exec() && query.next()) ? query.value(0).toInt() : -1;
   };
   QCOMPARE(ancestorIdInDb(*recipe       ), secondVersion->key());
   QCOMPARE(ancestorIdInDb(*secondVersion), firstVersion->key());
   QCOMPARE(ancestorIdInDb(*firstVersion ), firstVersion->key());

   //
   // Whichever version we start from, we should be able to find the latest one
   //
   QCOMPARE(RecipeUtils::latestVersion(*recipe       )->key(), recipe->key());
   QCOMPARE(RecipeUtils::latestVersion(*secondVersion)->key(), recipe->key());
   QCOMPARE(RecipeUtils::latestVersion(*firstVersion )->key(), recipe->key());

   return;
}

void DatabaseTests::testHardDeleteKeepsCacheWhenRowRemains() {
   QSqlDatabase db{Database::instance().sqlDatabase()};

   auto hopRowCount = [&db](int const id) {
      BtSqlQuery query{db};
      query.prepare("SELECT COUNT(*) FROM hop WHERE id = ?");
      query.addBindValue(id);
      if (!query.exec() || !query.next()) {
         qCritical() << Q_FUNC_INFO << "Error counting hop rows:" << query.lastError().text();
         return -1;
      }
      return query.value(0).toInt();
   };

   auto deletedHop = std::make_shared<Hop>("Hard Delete Success Hop");
   ObjectStoreWrapper::insert(deletedHop);
   int const deletedId = deletedHop->key();
   QVERIFY(deletedId > 0);
   QCOMPARE(hopRowCount(deletedId), 1);
   QVERIFY(ObjectStoreWrapper::contains<Hop>(deletedId));

   ObjectStoreWrapper::hardDelete(*deletedHop);
   QCOMPARE(hopRowCount(deletedId), 0);
   QVERIFY(!ObjectStoreWrapper::contains<Hop>(deletedId));
   QCOMPARE(deletedHop->key(), -1);

   auto hop = std::make_shared<Hop>("Hard Delete Cache Hop");
   ObjectStoreWrapper::insert(hop);
   int const id = hop->key();
   QVERIFY(id > 0);
   QCOMPARE(hopRowCount(id), 1);
   QVERIFY(ObjectStoreWrapper::contains<Hop>(id));

   BtSqlQuery createTrigger{db};
   createTrigger.prepare("CREATE TEMP TRIGGER refuse_hop_delete BEFORE DELETE ON hop "
                         "BEGIN SELECT RAISE(IGNORE); END");
   QVERIFY(createTrigger.exec());
   auto cleanup = qScopeGuard([&db, hop, id]() {
      BtSqlQuery dropTrigger{db};
      dropTrigger.prepare("DROP TRIGGER IF EXISTS refuse_hop_delete");
      dropTrigger.exec();
      if (ObjectStoreWrapper::contains<Hop>(id)) {
         ObjectStoreWrapper::hardDelete(*hop);
      } else {
         BtSqlQuery query{db};
         query.prepare("DELETE FROM hop WHERE id = ?");
         query.addBindValue(id);
         query.exec();
      }
      return;
   });

   ObjectStoreWrapper::hardDelete(*hop);
   QCOMPARE(hopRowCount(id), 1);
   QVERIFY(ObjectStoreWrapper::contains<Hop>(id));
   QCOMPARE(hop->key(), id);
   QCOMPARE(ObjectStoreWrapper::getById<Hop>(id).get(), hop.get());

   return;
}

void DatabaseTests::testNestedTransactions() {
   Database & database = Database::instance();
   QSqlDatabase db = database.sqlDatabase();
   QVERIFY(runQuery(db, "CREATE TEMP TABLE test_nesting (id INTEGER)"));
   auto cleanup = qScopeGuard([&db]() { runQuery(db, "DROP TABLE IF EXISTS test_nesting"); return; });

   auto const insertRow = [&db](int const id) {
      return runQuery(db, "INSERT INTO test_nesting (id) VALUES (?)", {id});
   };
   auto const rowCount = [&db]() {
      BtSqlQuery query{db};
      query.prepare("SELECT COUNT(*) FROM test_nesting");
      return query.exec() && query.next() ? query.value(0).toInt() : -1;
   };

   // Everything succeeds
   {
      DbTransaction outer{database, db, "Outer 1"};
      QVERIFY(outer.isOk());
      QVERIFY(insertRow(1));
      {
         DbTransaction inner{database, db, "Inner 1"};
         QVERIFY(inner.isOk());
         QVERIFY(insertRow(2));
         QVERIFY(inner.commit());
      }
      QVERIFY(outer.isOk());
      QVERIFY(insertRow(3));
      QVERIFY(outer.commit());
   }
   QCOMPARE(rowCount(), 3);

   // Outer is not committed, so what was "committed" on inner should also be rolled back
   {
      DbTransaction outer{database, db, "Outer 2"};
      {
         DbTransaction inner{database, db, "Inner 2"};
         QVERIFY(insertRow(4));
         QVERIFY(inner.commit());
      }
   }
   QCOMPARE(rowCount(), 3);

   // One of the inner transactions is not committed, so nothing in the outer one can be, including what comes after
   {
      DbTransaction outer{database, db, "Outer 3"};
      QVERIFY(insertRow(5));
      {
         DbTransaction inner{database, db, "Inner 3a"};
         {
            DbTransaction innermost{database, db, "Innermost 3a"};
            QVERIFY(insertRow(6));
         }
         QVERIFY(!inner.isOk());
         QVERIFY(!inner.commit());
      }
      {
         DbTransaction inner{database, db, "Inner 3b"};
         QVERIFY(!inner.isOk());
         QVERIFY(!inner.commit());
      }
      QVERIFY(!outer.isOk());
      QVERIFY(!outer.commit());
   }
   QCOMPARE(rowCount(), 3);

   // The failure above should not affect subsequent transactions
   {
      DbTransaction outer{database, db, "Outer 4"};
      QVERIFY(outer.isOk());
      QVERIFY(insertRow(7));
      QVERIFY(outer.commit());
   }
   QCOMPARE(rowCount(), 4);

   // Once a transaction is committed, it's finished, even though the DbTransaction object is still in scope.  So, here,
   // the second one is not inside the first one.
   {
      DbTransaction first{database, db, "First"};
      QVERIFY(insertRow(8));
      QVERIFY(first.commit());
      {
         DbTransaction second{database, db, "Second"};
         QVERIFY(second.isOk());
         QVERIFY(insertRow(9));
         QVERIFY(insertRow(10));
      }
      QCOMPARE(rowCount(), 5);
      {
         DbTransaction third{database, db, "Third"};
         QVERIFY(third.isOk());
         QVERIFY(insertRow(11));
         QVERIFY(third.commit());
      }
   }
   QCOMPARE(rowCount(), 6);

   return;
}

void DatabaseTests::testOnRollback() {
   Database & database = Database::instance();
   QSqlDatabase db = database.sqlDatabase();

   QStringList calls;
   auto const registerCall = [&db, &calls](QString const & name) {
      DbTransaction::onRollback(db, [&calls, name]() { calls.append(name); return; });
      return;
   };

   // Not in a transaction
   registerCall("A");
   QCOMPARE(calls, QStringList{});

   // Transaction that is committed
   {
      DbTransaction outer{database, db, "Outer 1"};
      registerCall("B");
      QVERIFY(outer.commit());
      // At this point, the transaction is finished
      registerCall("C");
   }
   QCOMPARE(calls, QStringList{});

   // Transaction that is rolled back, including things from an inner transaction that was "committed"
   {
      DbTransaction outer{database, db, "Outer 2"};
      registerCall("D");
      {
         DbTransaction inner{database, db, "Inner 2"};
         registerCall("E");
         QVERIFY(inner.commit());
      }
      registerCall("F");
      // Nothing should happen until the outermost transaction finishes
      QCOMPARE(calls, QStringList{});
   }
   QCOMPARE(calls, (QStringList{"F", "E", "D"}));

   //
   // Now some real objects.  We delete one of them before the rollback, and SQLite will then normally give the same ID to
   // the next one.
   //
   ObjectStoreTyped<Hop> & hopStore = ObjectStoreTyped<Hop>::getInstance();
   auto const numHops = hopStore.size();
   auto hopA = std::make_shared<Hop>("Rollback Hop A");
   auto hopB = std::make_shared<Hop>("Rollback Hop B");
   auto hopC = std::make_shared<Hop>("Rollback Hop C");
   QSignalSpy deletedSpy{&hopStore, &ObjectStoreTyped<Hop>::signalObjectDeleted};
   QVERIFY(deletedSpy.isValid());
   {
      DbTransaction outer{database, db, "Outer 3"};
      QVERIFY(ObjectStoreWrapper::insert(hopA) > 0);
      QVERIFY(ObjectStoreWrapper::insert(hopB) > 0);
      ObjectStoreWrapper::hardDelete(*hopB);
      QCOMPARE(deletedSpy.count(), 1);
      QVERIFY(ObjectStoreWrapper::insert(hopC) > 0);
      QCOMPARE(hopStore.size(), numHops + 2);
   }
   QCOMPARE(hopStore.size(), numHops);
   // One signal for each hop, ie nothing extra for the one that we had already deleted
   QCOMPARE(deletedSpy.count(), 3);
   for (auto const & hop : {hopA, hopB, hopC}) {
      QCOMPARE(hop->key(), -1);
   }

   // The objects should still be usable
   int const id = ObjectStoreWrapper::insert(hopA);
   QVERIFY(id > 0);
   QCOMPARE(hopStore.getById(id), hopA);
   ObjectStoreWrapper::hardDelete(*hopA);
   return;
}

void DatabaseTests::testFailedWrites() {
   QSqlDatabase db = Database::instance().sqlDatabase();
   auto cleanup = qScopeGuard([&db]() {
      runQuery(db, "DROP TRIGGER IF EXISTS refuse_hop_insert");
      runQuery(db, "DROP TRIGGER IF EXISTS ignore_hop_update");
      return;
   });

   ObjectStoreTyped<Hop> & hopStore = ObjectStoreTyped<Hop>::getInstance();
   QSignalSpy insertedSpy{&hopStore, &ObjectStoreTyped<Hop>::signalObjectInserted};
   QSignalSpy changedSpy {&hopStore, &ObjectStoreTyped<Hop>::signalPropertyChanged};
   QVERIFY(insertedSpy.isValid());
   QVERIFY(changedSpy.isValid());

   //
   // Insert that gives an error
   //
   QVERIFY(runQuery(db, "CREATE TEMP TRIGGER refuse_hop_insert BEFORE INSERT ON hop "
                        "BEGIN SELECT RAISE(ABORT, 'Insert refused for unit test'); END"));
   auto const numHops = hopStore.size();
   auto hop = std::make_shared<Hop>("Failed Writes Hop");
   QCOMPARE(ObjectStoreWrapper::insert(hop), -1);
   QCOMPARE(hop->key(), -1);
   QCOMPARE(hopStore.size(), numHops);
   QVERIFY(!hopStore.contains(-1));
   QCOMPARE(insertedSpy.count(), 0);

   // Once the problem is fixed, the same object can be inserted
   QVERIFY(runQuery(db, "DROP TRIGGER refuse_hop_insert"));
   int const id = ObjectStoreWrapper::insert(hop);
   QVERIFY(id > 0);
   QCOMPARE(hop->key(), id);
   QCOMPARE(hopStore.size(), numHops + 1);
   QCOMPARE(insertedSpy.count(), 1);

   //
   // Update that does not give an error but does not change anything in the database
   //
   auto const nameInDb = [&db, id]() {
      BtSqlQuery query{db};
      query.prepare("SELECT name FROM hop WHERE id = ?");
      query.addBindValue(id);
      return query.exec() && query.next() ? query.value(0).toString() : QString{};
   };
   QVERIFY(runQuery(db, "CREATE TEMP TRIGGER ignore_hop_update BEFORE UPDATE ON hop "
                        "BEGIN SELECT RAISE(IGNORE); END"));
   changedSpy.clear();
   hop->setName("Failed Writes Hop - Change 1");
   QCOMPARE(changedSpy.count(), 0);
   QCOMPARE(nameInDb(), QString{"Failed Writes Hop"});

   QVERIFY(runQuery(db, "DROP TRIGGER ignore_hop_update"));
   hop->setName("Failed Writes Hop - Change 2");
   QCOMPARE(changedSpy.count(), 1);
   QCOMPARE(nameInDb(), QString{"Failed Writes Hop - Change 2"});

   ObjectStoreWrapper::hardDelete(*hop);
   return;
}

void DatabaseTests::testFailedDefaultContentTidyUp() {
   QSqlDatabase db = Database::instance().sqlDatabase();
   int const savedContentVersion = DatabaseSchemaHelper::getDefaultContentVersionFromDb(db);
   auto cleanup = qScopeGuard([&db, savedContentVersion]() {
      runQuery(db, "DROP TRIGGER IF EXISTS ignore_recipe_move");
      DatabaseSchemaHelper::setDefaultContentVersionFromDb(db, savedContentVersion);
      return;
   });

   auto const folderIdInDb = [&db](Recipe const & recipe) {
      BtSqlQuery query{db};
      query.prepare("SELECT contained_in_folder_id FROM recipe WHERE id = ?");
      query.addBindValue(recipe.key());
      return query.exec() && query.next() ? query.value(0).toInt() : -1;
   };

   //
   // These are the same folders as used by DefaultContentLoader
   //
   QString const importedPath{"New ⭐/default"};
   int const suppliedFolderId = Folder<Recipe>::ensure(CONFIG_APPLICATION_NAME_LC)->key();
   int const importedFolderId = Folder<Recipe>::ensure(importedPath)->key();
   QVERIFY(suppliedFolderId > 0);
   QVERIFY(importedFolderId > 0);

   std::vector<std::shared_ptr<Recipe>> recipes;
   for (QString const & name : {QString{"Tidy Up Recipe 1"}, QString{"Tidy Up Recipe 2"}, QString{"Tidy Up Recipe 3"}}) {
      auto recipe = std::make_shared<Recipe>(name);
      recipe->setContainedInFolderId(importedFolderId);
      QVERIFY(ObjectStoreWrapper::insert(recipe) > 0);
      recipes.push_back(recipe);
   }

   int const oldContentVersion = DefaultContentLoader::availableContentVersion - 1;
   QVERIFY(DatabaseSchemaHelper::setDefaultContentVersionFromDb(db, oldContentVersion));

   //
   // Make moving just one of the recipes fail.  The database should end up as it was before, for all of them.
   //
   QVERIFY(runQuery(db, QString{"CREATE TEMP TRIGGER ignore_recipe_move BEFORE UPDATE ON recipe WHEN OLD.id = %1 "
                                "BEGIN SELECT RAISE(IGNORE); END"}.arg(recipes[1]->key())));
   {
      QString userMessage;
      QTextStream userMessageAsStream{&userMessage};
      QVERIFY(!DefaultContentLoader::tidyUpAfterImport(db, userMessageAsStream));
      userMessageAsStream.flush();
      QVERIFY(userMessage.contains(Database::writeFailureMessage()));
   }
   for (auto const & recipe : recipes) {
      QCOMPARE(folderIdInDb(*recipe), importedFolderId);
   }
   QVERIFY(ObjectStoreWrapper::contains<Folder<Recipe>>(importedFolderId));
   QCOMPARE(DatabaseSchemaHelper::getDefaultContentVersionFromDb(db), oldContentVersion);

   //
   // We can't restart the program here, but we can mimic the effect by putting the recipes' in-memory data back to what
   // is in the database.  After that, once the problem is fixed, everything should work.
   //
   QVERIFY(runQuery(db, "DROP TRIGGER ignore_recipe_move"));
   for (auto const & recipe : recipes) {
      recipe->setContainedInFolderId(importedFolderId);
   }
   {
      QString userMessage;
      QTextStream userMessageAsStream{&userMessage};
      QVERIFY(DefaultContentLoader::tidyUpAfterImport(db, userMessageAsStream));
      userMessageAsStream.flush();
      QCOMPARE(userMessage, QString{});
   }
   for (auto const & recipe : recipes) {
      QCOMPARE(folderIdInDb(*recipe), suppliedFolderId);
      QCOMPARE(recipe->containedInFolderId(), suppliedFolderId);
   }
   QVERIFY(!Folder<Recipe>::get(importedPath));
   QCOMPARE(DatabaseSchemaHelper::getDefaultContentVersionFromDb(db), DefaultContentLoader::availableContentVersion);

   for (auto const & recipe : recipes) {
      ObjectStoreWrapper::hardDelete(*recipe);
   }
   return;
}

void DatabaseTests::testFillInMissingDetails() {
   QSqlDatabase db = Database::instance().sqlDatabase();

   //
   // The BeerJSON files we used to supply are how these hops and styles got into users' databases, so we use them here
   //
   QDir const testDataDir{CONFIG_TEST_DATA_DIR};
   for (char const * const fileName : {"beerJson/OldDefaultContent002-BJCP_2021_Styles.json",
                                       "beerJson/OldDefaultContent003-Ingredients-Hops-Yeasts.json"}) {
      QString message;
      QTextStream messageAsStream{&message};
      QVERIFY2(BeerJson::import("", testDataDir.filePath(fileName), messageAsStream), qPrintable(message));
   }
   QString const noNotes  {"hop WHERE (notes IS NULL OR notes = '')"};
   QString const noNumbers{"style WHERE style_guide = 'BJCP2021' "
                           "AND (category_number IS NULL OR category_number = '') "
                           "AND (style_letter    IS NULL OR style_letter    = '')"};
   int const numHops   = countRows(db, noNotes  );
   int const numStyles = countRows(db, noNumbers);
   QVERIFY(numHops   > 200);
   QVERIFY(numStyles > 100);

   //
   // These changes should not stop us filling in what's missing: updating alpha and beta for this year's harvest, and having
   // had a number put on the end of the name because there was already something else with the same name
   //
   QVERIFY(runQuery(db, "UPDATE hop SET alpha_pct = 5.1, beta_pct = 3.9 WHERE name = 'Adeena'"));
   QVERIFY(runQuery(db, "UPDATE hop   SET name = 'Admiral (1)'      WHERE name = 'Admiral'"));
   QVERIFY(runQuery(db, "UPDATE style SET name = 'American IPA (1)' WHERE name = 'American IPA'"));

   //
   // Things we should leave alone: 5 hops and 4 styles
   //
   QVERIFY(runQuery(db, "UPDATE hop SET notes = 'My notes'         WHERE name = 'Cascade'"));
   QVERIFY(runQuery(db, "UPDATE hop SET name  = 'My Centennial'    WHERE name = 'Centennial'"));
   QVERIFY(runQuery(db, "UPDATE hop SET cohumulone_pct = 1.23      WHERE name = 'Citra'"));
   QVERIFY(runQuery(db, "UPDATE hop SET substitutes = 'My choice'  WHERE name = 'Chinook'"));
   QVERIFY(runQuery(db, "INSERT INTO hop (name, deleted, alpha_pct) VALUES ('Amarillo (7)', ?, 8.0)", {false}));
   QVERIFY(runQuery(db, "UPDATE style SET category_number = '99'   WHERE name = 'American Lager'"));
   QVERIFY(runQuery(db, "UPDATE style SET style_letter    = 'Z'    WHERE name = 'Cream Ale'"));
   QVERIFY(runQuery(db, "UPDATE style SET category = 'My category' WHERE name = 'Festbier'"));
   QVERIFY(runQuery(db, "UPDATE style SET style_guide = 'My guide' WHERE name = 'Weissbier'"));
   for (char const * const changed : {"hop   WHERE notes = 'My notes'",
                                      "hop   WHERE name = 'My Centennial'",
                                      "hop   WHERE name = 'Citra' AND cohumulone_pct = 1.23",
                                      "hop   WHERE name = 'Chinook' AND substitutes = 'My choice'",
                                      "hop   WHERE name = 'Adeena' AND alpha_pct = 5.1",
                                      "hop   WHERE name = 'Admiral (1)'",
                                      "style WHERE name = 'American IPA (1)'",
                                      "style WHERE category_number = '99'",
                                      "style WHERE style_letter = 'Z'",
                                      "style WHERE name = 'Festbier' AND category = 'My category'",
                                      "style WHERE name = 'Weissbier' AND style_guide = 'My guide'"}) {
      // Make sure what we just did actually had an effect
      QVERIFY2(countRows(db, changed) == 1, changed);
   }

   // It should not matter if we do this more than once
   for (int ii = 0; ii < 2; ++ii) {
      BtSqlQuery query{db};
      QVERIFY(DefaultContentLoader::fillInMissingDetails(query));

      QCOMPARE(countRows(db, noNotes), 4);
      QCOMPARE(countRows(db, noNotes + " AND name IN ('My Centennial', 'Citra', 'Chinook', 'Amarillo (7)')"), 4);
      QCOMPARE(countRows(db, "hop WHERE name = 'Cascade' AND notes = 'My notes'"), 1);
      QCOMPARE(countRows(db, "hop WHERE name = 'Adeena' AND notes LIKE 'Adeena is a cross between%'"
                             " AND alpha_pct = 5.1 AND beta_pct = 3.9"), 1);
      QCOMPARE(countRows(db, "hop WHERE name = 'Admiral (1)' AND notes LIKE '%Admiral%'"), 1);

      QCOMPARE(countRows(db, noNumbers), 1);
      QCOMPARE(countRows(db, noNumbers + " AND name = 'Festbier'"), 1);
      QCOMPARE(countRows(db, "style WHERE category_number = '99' AND (style_letter IS NULL OR style_letter = '')"), 1);
      QCOMPARE(countRows(db, "style WHERE style_letter = 'Z' AND (category_number IS NULL OR category_number = '')"), 1);
      QCOMPARE(countRows(db, "style WHERE style_guide = 'My guide' AND "
                             "(category_number IS NULL OR category_number = '')"), 1);
      QCOMPARE(countRows(db, "style WHERE name = 'American IPA (1)' AND category_number = '21' AND style_letter = 'A'"), 1);
      QCOMPARE(countRows(db, "style WHERE name = 'Hazy IPA' AND category_number = '21' AND style_letter = 'C'"), 1);
   }
   return;
}

void DatabaseTests::testCopyToNewDatabase_data() {
   addScratchDatabaseTypes();
   return;
}

void DatabaseTests::testCopyToNewDatabase() {
   QFETCH(int, dbType);
   ScratchDatabase scratchDatabase{static_cast<Database::DbType>(dbType)};
   SKIP_IF_NOT_CREATED(scratchDatabase);

   QSqlDatabase oldDb = Database::instance().sqlDatabase();

   //
   // Get a decent amount of data to copy.  It doesn't matter that this gets run more than once, as we just end up with
   // extra copies of a few things.
   //
   {
      QString message;
      QTextStream messageAsStream{&message};
      QString const filePath{QDir{CONFIG_TEST_DATA_DIR}.filePath("../data/DefaultContent005-Fermentables-Recipes.beer")};
      QVERIFY2(DotBeer::import("Copied/Example", filePath, messageAsStream), qPrintable(message));
   }
   auto hop = std::make_shared<Hop>("Copied Hop - Žatecký poloraný červeňák");
   QVERIFY(ObjectStoreWrapper::insert(hop) > 0);
   auto hopPurchase = std::make_shared<StockPurchaseHop>("Copied Hop Purchase");
   hopPurchase->setHop(hop.get());
   hopPurchase->setAmount(Measurement::Amount{0.25, Measurement::Units::kilograms});
   hopPurchase->setDateReceived(QDate{2026, 12, 25});
   QVERIFY(ObjectStoreWrapper::insert(hopPurchase) > 0);

   // Pick a value that isn't the default for a new database (which is 0)
   int const defaultContentVersion = 3;
   QVERIFY(DatabaseSchemaHelper::setDefaultContentVersionFromDb(oldDb, defaultContentVersion));

   QString userMessage;
   QVERIFY2(scratchDatabase.copyDataHere(userMessage), qPrintable(userMessage));
   QCOMPARE(userMessage, QString{});

   //
   // Everything in every table should be the same in both databases
   //
   QSqlDatabase newDb = scratchDatabase.connection();
   auto schema = getSchema(oldDb);
   QCOMPARE(getSchema(newDb), schema);
   // The exception is that OG and FG are calculated whenever they are needed (which includes when they are written to a new
   // database) and, if they have changed, this does not update what is stored in the current database
   schema["recipe"].subtract({"og", "fg"});
   for (auto table = schema.cbegin(); table != schema.cend(); ++table) {
      QStringList const oldRows = getRows(oldDb, table.key(), table.value());
      QStringList const newRows = getRows(newDb, table.key(), table.value());
      QCOMPARE(newRows.size(), oldRows.size());
      // Rather than compare the whole lists, we do one row at a time, as Qt otherwise truncates what it shows
      for (int ii = 0; ii < oldRows.size(); ++ii) {
         QVERIFY2(newRows[ii] == oldRows[ii],
                  qPrintable(QString{"%1\nNew: %2\nOld: %3"}.arg(table.key(), newRows[ii], oldRows[ii])));
      }
   }
   for (char const * const tableName : {"recipe", "fermentable_in_recipe", "folder_for_recipe", "hop_stock_purchase"}) {
      QVERIFY2(countRows(newDb, tableName) > 0, tableName);
   }
   QCOMPARE(DatabaseSchemaHelper::schemaVersion(newDb), DatabaseSchemaHelper::latestVersion);
   QCOMPARE(DatabaseSchemaHelper::getDefaultContentVersionFromDb(newDb), defaultContentVersion);

   //
   // It should be possible to use the new database normally.  Specifically, new things need to get IDs that aren't
   // already in use, and, although we don't check foreign keys until the end when copying, they should otherwise get
   // checked immediately.
   //
   int const numHops = countRows(newDb, "hop");
   QVERIFY(runQuery(newDb, "INSERT INTO hop (name) VALUES ('New Hop')"));
   QCOMPARE(countRows(newDb, "hop"), numHops + 1);
   {
      DbTransaction dbTransaction{Database::instance(), newDb, "Invalid foreign key"};
      QVERIFY(!runQuery(newDb, "UPDATE recipe SET contained_in_folder_id = 999999"));
   }

   //
   // We should refuse to copy to a database that already has our tables in it, and leave its contents alone
   //
   QVERIFY(!scratchDatabase.copyDataHere(userMessage));
   QVERIFY2(userMessage.contains("already"), qPrintable(userMessage));
   QCOMPARE(countRows(newDb, "hop"), numHops + 1);
   return;
}

void DatabaseTests::testFailedCopyToNewDatabase_data() {
   addScratchDatabaseTypes();
   return;
}

void DatabaseTests::testFailedCopyToNewDatabase() {
   QFETCH(int, dbType);
   ScratchDatabase scratchDatabase{static_cast<Database::DbType>(dbType)};
   SKIP_IF_NOT_CREATED(scratchDatabase);

   QSqlDatabase newDb = scratchDatabase.connection();
   QString userMessage;

   //
   // Error creating tables, because there is already an unrelated table with the same name as one of ours
   //
   QVERIFY(runQuery(newDb, "CREATE TABLE hop (skip INTEGER, jump INTEGER)"));
   QVERIFY(!scratchDatabase.copyDataHere(userMessage));
   QVERIFY2(userMessage.contains("hop") && userMessage.contains("already exists"), qPrintable(userMessage));
   QCOMPARE(newDb.tables(QSql::Tables), QStringList{"hop"});
   QVERIFY(runQuery(newDb, "DROP TABLE hop"));

   //
   // Error in the data, which we don't find out about until everything has been written.  Note that the database won't
   // let us store an invalid folder ID, but it still gets set in memory, which is where we copy from.
   //
   auto recipe = std::make_shared<Recipe>("Failed Copy Recipe");
   QVERIFY(ObjectStoreWrapper::insert(recipe) > 0);
   recipe->setContainedInFolderId(999999);
   QCOMPARE(recipe->containedInFolderId(), 999999);
   QVERIFY(!scratchDatabase.copyDataHere(userMessage));
   QVERIFY2(userMessage.contains("foreign key", Qt::CaseInsensitive), qPrintable(userMessage));
   QCOMPARE(newDb.tables(QSql::Tables), QStringList{});

   //
   // Once the problem is fixed, we should be able to copy to the same database
   //
   ObjectStoreWrapper::hardDelete(*recipe);
   QVERIFY2(scratchDatabase.copyDataHere(userMessage), qPrintable(userMessage));
   QCOMPARE(userMessage, QString{});
   QVERIFY(newDb.tables(QSql::Tables).contains("settings"));
   return;
}

void DatabaseTests::testUpgradePostgreSql_data() {
   QTest::addColumn<int>("oldVersion");
   // We don't go back further than this because some of the earlier migrations only work on SQLite
   int constexpr oldestVersion = 8;
   for (int version = oldestVersion; version < DatabaseSchemaHelper::latestVersion; ++version) {
      QTest::addRow("From version %d", version) << version;
   }
   return;
}

void DatabaseTests::testUpgradePostgreSql() {
   QFETCH(int, oldVersion);
   ScratchDatabase scratchDatabase{Database::DbType::PostgreSQL};
   SKIP_IF_NOT_CREATED(scratchDatabase);
   QSqlDatabase postgresDb = scratchDatabase.connection();

   //
   // Get a SQLite database at the old version, copy it to PostgreSQL, and then upgrade both to the latest version
   //
   QString const sqliteFileName =
      UnitTests::TestEnvironment::tempDir().filePath(QString{"upgradeFrom%1.sqlite"}.arg(oldVersion));
   QVERIFY(QFile::copy(QDir{CONFIG_TEST_DATA_DIR}.filePath(brewtarget231DbFileName), sqliteFileName));
   QVERIFY(QFile::setPermissions(sqliteFileName, QFile::ReadOwner | QFile::WriteOwner));
   TestDbConnection const sqliteConnection{"dbTestUpgradePostgreSql", sqliteFileName};
   QVERIFY(sqliteConnection.isOpen());
   QSqlDatabase sqliteDb = sqliteConnection.connection();
   Database & sqlite = Database::instance(Database::DbType::SQLite);
   QVERIFY(DatabaseSchemaHelper::migrate(sqlite, brewtarget231SchemaVersion, oldVersion, sqliteDb));

   // We don't use Database::instance() here because it would try to connect to whatever is in PersistentSettings
   Database postgres{Database::DbType::PostgreSQL};
   QVERIFY(copyToPostgreSql(sqliteDb, postgres, postgresDb));
   QCOMPARE(DatabaseSchemaHelper::schemaVersion(postgresDb), oldVersion);

   QVERIFY(DatabaseSchemaHelper::migrate(sqlite, oldVersion, DatabaseSchemaHelper::latestVersion, sqliteDb));
   QVERIFY(DatabaseSchemaHelper::migrate(postgres, oldVersion, DatabaseSchemaHelper::latestVersion, postgresDb));
   QCOMPARE(DatabaseSchemaHelper::schemaVersion(postgresDb), DatabaseSchemaHelper::latestVersion);

   //
   // We should have ended up with the same thing in both databases
   //
   auto const schema = getSchema(sqliteDb);
   QCOMPARE(getSchema(postgresDb), schema);
   QStringList differences;
   for (auto table = schema.cbegin(); table != schema.cend(); ++table) {
      QStringList const sqliteRows   = getRows(sqliteDb  , table.key(), table.value());
      QStringList const postgresRows = getRows(postgresDb, table.key(), table.value());
      QCOMPARE(postgresRows.size(), sqliteRows.size());
      for (int ii = 0; ii < sqliteRows.size(); ++ii) {
         if (postgresRows[ii] != sqliteRows[ii]) {
            // Some tables have a lot of columns, so just show what's different
            QStringList const postgresFields = postgresRows[ii].split("; ");
            QStringList const sqliteFields   = sqliteRows  [ii].split("; ");
            for (int jj = 0; jj < std::min(postgresFields.size(), sqliteFields.size()); ++jj) {
               // It doesn't matter to us whether an empty text field is stored as NULL or an empty string
               if (QString{postgresFields[jj]}.replace("=NULL", "=") != QString{sqliteFields[jj]}.replace("=NULL", "=")) {
                  differences.append(
                     QString{"%1 row %2: %3 on PostgreSQL but %4 on SQLite"}.arg(table.key()).arg(ii).arg(
                        postgresFields[jj], sqliteFields[jj]
                     )
                  );
               }
            }
         }
      }
   }
   QVERIFY(UnitTests::noProblems(differences));
   return;
}

void DatabaseTests::testCanCreateTables() {
   ScratchDatabase scratchDatabase{Database::DbType::PostgreSQL};
   SKIP_IF_NOT_CREATED(scratchDatabase);

   // We own the database, so we should be able to create tables in it
   QSqlDatabase newDb = scratchDatabase.connection();
   QVERIFY(Database::canCreateTables(newDb));

   // New tables are created in the first schema that exists in the search path
   QVERIFY(runQuery(newDb, "SET search_path TO no_such_schema"));
   QVERIFY(!Database::canCreateTables(newDb));

   QVERIFY(runQuery(newDb, "CREATE SCHEMA read_only"));
   QVERIFY(runQuery(newDb, "REVOKE CREATE ON SCHEMA read_only FROM CURRENT_USER"));
   QVERIFY(runQuery(newDb, "SET search_path TO read_only"));
   QVERIFY(!Database::canCreateTables(newDb));
   QVERIFY(!runQuery(newDb, "CREATE TABLE not_allowed (id INTEGER)"));
   return;
}
