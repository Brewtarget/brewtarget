/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * database/DatabaseSchemaHelper.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Jonatan Pålsson <jonatan.p@gmail.com>
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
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
#include "database/DatabaseSchemaHelper.h"

#include <algorithm> // For std::sort, std::stable_sort, std::set_difference, std::max, std::none_of, std::find_if etc
#include <cmath>     // For std::abs
#include <initializer_list>
#include <optional>
#include <utility>   // For std::pair

#include <QDebug>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSqlDriver>
#include <QSqlError>
#include <QSqlField>
#include <QSqlRecord>
#include <QString>
#include <QTextStream>
#include <QVariant>

#include "Application.h"
#include "config/PersistentSettings.h"
#include "database/BtSqlQuery.h"
#include "database/Database.h"
#include "database/DbTransaction.h"
#include "database/DefaultContentLoader.h"
#include "database/ObjectStoreTyped.h"
#include "model/NamedEntity.h"
#include "utils/AutoCompare.h"

int constexpr DatabaseSchemaHelper::latestVersion = 25;

// Default namespace hides functions from everything outside this file.
namespace {

   struct QueryAndParameters {
      QString sql;
      QVector<QVariant> bindValues = {};
      bool onlyRunIfPriorQueryHadResults = false;
   };

   /**
    * \brief Execute a single supplied query
    *
    * @param q
    * @param sql
    * @param bindValues
    * @return \c true if query ran OK; \c false otherwise
    */
   bool executeQuery(BtSqlQuery & q, QString const & sql, QVector<QVariant> const & bindValues) {
      q.prepare(sql);
      for (auto & bv : bindValues) {
         q.addBindValue(bv);
      }
      if (!q.exec()) {
         qCritical() <<
            Q_FUNC_INFO << "Error executing database upgrade/set-up query " << sql << ": " <<
            q.lastError().text();
         return false;
      }
      qDebug() << Q_FUNC_INFO << q.numRowsAffected() << "rows affected";
      return true;
   }

   /**
    * \brief Execute the supplied queries on the supplied query object.
    *
    * @param q
    * @param queries
    * @return \b true if all queries ran OK; \b false otherwise
    */
   bool executeSqlQueries(BtSqlQuery & q, QVector<QueryAndParameters> const & queries) {
      //
      // Sometimes, whether or not we want to run a query depends on what data is in the database.  Eg, if we're trying
      // to insert into a table based on the results of a sub-query, we need to handle the case where the sub-query
      // returns no results.  This can be painful to do in SQL, so it's simpler to do a dummy-run of the sub-query (or
      // some adapted version of it) first, and then make running the real query dependent on whether the dummy-run
      // returned any results.
      //
      bool priorQueryHadResults = false;
      QString priorQuerySql = "N/A";

      for (const auto & [sql, bindValues, onlyRunIfPriorQueryHadResults] : queries) {
         if (onlyRunIfPriorQueryHadResults && !priorQueryHadResults) {
            qInfo() <<
               Q_FUNC_INFO << "Skipping upgrade query \"" << sql << "\" as was dependent on prior upgrade "
               "query (\"" << priorQuerySql << "\") returning results, and it didn't";
            // We deliberately don't update priorQueryHadResults or priorQuerySql in this case, as it allows more than
            // one query in a row to be dependent on a single "dummy-run" query
            continue;
         }
         qDebug() << Q_FUNC_INFO << sql;

         if (!executeQuery(q, sql, bindValues)) {
            // If we get an error, we want to stop processing as otherwise you get "false" errors if subsequent queries
            // fail as a result of assuming that all prior queries have run OK.
            return false;
         }

         priorQueryHadResults = q.next();
         priorQuerySql = sql;
      }
      return true;
   }

   /**
    * \brief Convert non-positive values to std::nullopt
    */
   std::optional<double> positiveOnly(std::optional<double> const value) {
      if (value && *value > 0.0) {
         return value;
      }
      return std::nullopt;
   }

   //
   // These migrate_to_Xyz functions are deliberately hard-coded.  Because we're migrating from version N to version
   // N+1, we don't need (or want) to refer to the generated table definitions from some later version of the schema,
   // which may be quite different.
   //
   // That said, we have rewritten history in a few places where it simplifies things.  In particular, we have omitted
   // default values that were used in earlier versions of the schema because (a) in current versions of the code they
   // are not used and (b) setting them in a way that works for SQLite and PostgreSQL is a bit painful thanks to the
   // differing ways they handle booleans ("DEFAULT true" in PostgreSQL has to be "DEFAULT 1" in SQLite etc, which is a
   // bit tedious).
   //

   // This is when we first defined the settings table, and defined the version as a string.
   // In the new world, this will create the settings table and define the version as an int.
   // Since we don't set the version until the very last step of the update, I think this will be fine.
   bool migrate_to_202(Database & db, BtSqlQuery & q) {
      bool ret = true;

      // Add "projected_ferm_points" to brewnote table
      QString queryString{"ALTER TABLE brewnote ADD COLUMN projected_ferm_points "};
      QTextStream queryStringAsStream{&queryString};
      queryStringAsStream << db.getDbNativeTypeName<double>() << ";"; // Previously DEFAULT 0.0
      qDebug() << Q_FUNC_INFO << queryString;
      ret &= q.exec(queryString);
      queryString = "ALTER TABLE brewnote SET projected_ferm_points = -1.0;";
      qDebug() << Q_FUNC_INFO << queryString;
      ret &= q.exec(queryString);

      // Add the settings table
      queryString = "CREATE TABLE settings ";
      queryStringAsStream << "(\n"
         "id " << db.getDbNativePrimaryKeyDeclaration() << ",\n"
         "repopulatechildrenonnextstart " << db.getDbNativeTypeName<int>() << ",\n" // Previously DEFAULT 0
         "version " << db.getDbNativeTypeName<int>() << ");"; // Previously DEFAULT 0
      qDebug() << Q_FUNC_INFO << queryString;
      ret &= q.exec(queryString);

      return ret;
   }

   bool migrate_to_210(Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> migrationQueries{
         // NB: Table `salt` does not get created until schema version 9 -- see migrate_to_9() below
         {QString("ALTER TABLE equipment   ADD COLUMN folder %1").arg(db.getDbNativeTypeName<QString>())}, // Previously DEFAULT ''
         {QString("ALTER TABLE fermentable ADD COLUMN folder %1").arg(db.getDbNativeTypeName<QString>())}, // Previously DEFAULT ''
         {QString("ALTER TABLE hop         ADD COLUMN folder %1").arg(db.getDbNativeTypeName<QString>())}, // Previously DEFAULT ''
         {QString("ALTER TABLE misc        ADD COLUMN folder %1").arg(db.getDbNativeTypeName<QString>())}, // Previously DEFAULT ''
         {QString("ALTER TABLE style       ADD COLUMN folder %1").arg(db.getDbNativeTypeName<QString>())}, // Previously DEFAULT ''
         {QString("ALTER TABLE yeast       ADD COLUMN folder %1").arg(db.getDbNativeTypeName<QString>())}, // Previously DEFAULT ''
         {QString("ALTER TABLE water       ADD COLUMN folder %1").arg(db.getDbNativeTypeName<QString>())}, // Previously DEFAULT ''
         {QString("ALTER TABLE mash        ADD COLUMN folder %1").arg(db.getDbNativeTypeName<QString>())}, // Previously DEFAULT ''
         {QString("ALTER TABLE recipe      ADD COLUMN folder %1").arg(db.getDbNativeTypeName<QString>())}, // Previously DEFAULT ''
         {QString("ALTER TABLE brewnote    ADD COLUMN folder %1").arg(db.getDbNativeTypeName<QString>())}, // Previously DEFAULT ''
         // Put the "Bt:.*" recipes into /brewtarget folder
         {QString("UPDATE recipe   SET folder='/brewtarget' WHERE name LIKE 'Bt:%'")},
         // Update version to 2.1.0
         {QString("UPDATE settings SET version='2.1.0' WHERE id=1")},
         // Used to trigger the code to populate the ingredient inheritance tables.  Gets removed in schema version 11.
         {QString("ALTER TABLE settings ADD COLUMN repopulatechildrenonnextstart %1").arg(db.getDbNativeTypeName<int>())},
         {QString("UPDATE settings SET repopulatechildrenonnextstart = 1")},
      };
      // Drop and re-create children tables with new UNIQUE requirement
      for (char const * baseTableName : {"equipment", "fermentable", "hop", "misc", "recipe", "style", "water", "yeast"}) {
         migrationQueries.append({QString("DROP TABLE %1_children").arg(baseTableName)});
         migrationQueries.append({QString(
                                    "CREATE TABLE %1_children (id %2, "
                                                              "child_id %3, "
                                                              "parent_id %3, "
                                                              "FOREIGN KEY(child_id) REFERENCES %1(id), "
                                                              "FOREIGN KEY(parent_id) REFERENCES %1(id));"
                                 ).arg(baseTableName,
                                       db.getDbNativePrimaryKeyDeclaration(),
                                       db.getDbNativeTypeName<int>())});
      }
      for (char const * baseName : {"fermentable", "hop", "misc"}) {
         migrationQueries.append({QString("DROP TABLE %1_in_inventory;").arg(baseName)});
         migrationQueries.append(
            {
               QString(
                  "CREATE TABLE %1_in_inventory (id %2, "
                                                "%1_id %3, "
                                                "amount %4)" // Previously DEFAULT 0
               ).arg(baseName,
                     db.getDbNativePrimaryKeyDeclaration(),
                     db.getDbNativeTypeName<int>(),
                     db.getDbNativeTypeName<double>())
            }
         );
      }
      migrationQueries.append({QString("DROP TABLE   yeast_in_inventory")});
      migrationQueries.append(
         {
            QString(
               "CREATE TABLE yeast_in_inventory (id %1, yeast_id %2, quanta %3)" // Previously DEFAULT 0
            ).arg(db.getDbNativePrimaryKeyDeclaration(),
                  db.getDbNativeTypeName<int>(),
                  db.getDbNativeTypeName<double>())
         }
      );
      return executeSqlQueries(q, migrationQueries);
   }

   bool migrate_to_4(Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> const migrationQueries{
         // Save old settings
         {QString("ALTER TABLE settings RENAME TO oldsettings")},
         // Create new table with integer version.
         {
            QString(
               "CREATE TABLE settings (id %2, "
                                      "repopulatechildrenonnextstart %1, " // Previously DEFAULT 0
                                      "version %1);" // Previously DEFAULT 0
            ).arg(db.getDbNativeTypeName<int>()).arg(db.getDbNativePrimaryKeyDeclaration())
         },
         // Update version to 4, saving other settings
         {QString("INSERT INTO settings (id, version, repopulatechildrenonnextstart) SELECT 1, 4, repopulatechildrenonnextstart FROM oldsettings")},
         // Cleanup
         {QString("DROP TABLE oldsettings")}
      };
      return executeSqlQueries(q, migrationQueries);
   }

   bool migrate_to_5([[maybe_unused]] Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> const migrationQueries{
         // Drop the previous bugged TRIGGER
         {QString("DROP TRIGGER dec_ins_num")},
         // Create the good trigger
            {QString("CREATE TRIGGER dec_ins_num AFTER DELETE ON instruction_in_recipe "
                 "BEGIN "
                    "UPDATE instruction_in_recipe "
                    "SET instruction_number = instruction_number - 1 "
                    "WHERE recipe_id = OLD.recipe_id "
                    "AND instruction_number > OLD.instruction_number; "
                 "END")}
      };
      return executeSqlQueries(q, migrationQueries);
   }

   //
   bool migrate_to_6([[maybe_unused]] Database & db, [[maybe_unused]] BtSqlQuery & q) {
      // I drop this table in version 8. There is no sense doing anything here, and it breaks other things.
      return true;
   }

   bool migrate_to_7([[maybe_unused]] Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> const migrationQueries{
         // Add "attenuation" to brewnote table
         {QString("ALTER TABLE brewnote ADD COLUMN attenuation %1").arg(db.getDbNativeTypeName<double>())} // Previously DEFAULT 0.0
      };
      return executeSqlQueries(q, migrationQueries);
   }

   bool migrate_to_8(Database & db, BtSqlQuery & q) {
      QString createTmpBrewnoteSql;
      QTextStream createTmpBrewnoteSqlStream(&createTmpBrewnoteSql);
      createTmpBrewnoteSqlStream <<
         "CREATE TABLE tmpbrewnote ("
            "id                      " << db.getDbNativePrimaryKeyDeclaration() << ", "
            "abv                     " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 0
            "attenuation             " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "boil_off                " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "brewdate                " << db.getDbNativeTypeName<QDate>()   << ", " // Previously DEFAULT CURRENT_TIMESTAMP
            "brewhouse_eff           " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 70
            "deleted                 " << db.getDbNativeTypeName<bool>()    << ", " // Previously DEFAULT 0 / false
            "display                 " << db.getDbNativeTypeName<bool>()    << ", " // Previously DEFAULT 1 / true
            "eff_into_bk             " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 70
            "fermentdate             " << db.getDbNativeTypeName<QDate>()   << ", " // Previously DEFAULT CURRENT_TIMESTAMP
            "fg                      " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "final_volume            " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "folder                  " << db.getDbNativeTypeName<QString>() << ", " // Previously DEFAULT ''
            "mash_final_temp         " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 67
            "notes                   " << db.getDbNativeTypeName<QString>() << ", " // Previously DEFAULT ''
            "og                      " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "pitch_temp              " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 20
            "post_boil_volume        " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 0
            "projected_abv           " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "projected_atten         " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 75
            "projected_boil_grav     " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "projected_eff           " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "projected_ferm_points   " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "projected_fg            " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "projected_mash_fin_temp " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 67
            "projected_og            " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "projected_points        " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "projected_strike_temp   " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 70
            "projected_vol_into_bk   " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "projected_vol_into_ferm " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 0
            "sg                      " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 1
            "strike_temp             " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 70
            "volume_into_bk          " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 0
            "volume_into_fermenter   " << db.getDbNativeTypeName<double>()  << ", " // Previously DEFAULT 0
            "recipe_id               " << db.getDbNativeTypeName<int>()     << ", "
            "FOREIGN KEY(recipe_id) REFERENCES recipe(id)"
         ");";
      QVector<QueryAndParameters> migrationQueries{
         //
         // Drop columns predicted_og and predicted_abv. They are used nowhere I can find and they are breaking things.
         //
         {createTmpBrewnoteSql},
         {QString("SELECT id FROM brewnote")}, // Dummy-run query
         {QString("INSERT INTO tmpbrewnote ("
                    "id, "
                    "abv, "
                    "attenuation, "
                    "boil_off, "
                    "brewdate, "
                    "brewhouse_eff, "
                    "deleted, "
                    "display, "
                    "eff_into_bk, "
                    "fermentdate, "
                    "fg, "
                    "final_volume, "
                    "folder, "
                    "mash_final_temp, "
                    "notes, "
                    "og, "
                    "pitch_temp, "
                    "post_boil_volume, "
                    "projected_abv, "
                    "projected_atten, "
                    "projected_boil_grav, "
                    "projected_eff, "
                    "projected_ferm_points, "
                    "projected_fg, "
                    "projected_mash_fin_temp, "
                    "projected_og, "
                    "projected_points, "
                    "projected_strike_temp, "
                    "projected_vol_into_bk, "
                    "projected_vol_into_ferm, "
                    "sg, "
                    "strike_temp, "
                    "volume_into_bk, "
                    "volume_into_fermenter, "
                    "recipe_id"
                 ") SELECT id, "
                    "abv, "
                    "attenuation, "
                    "boil_off, "
                    "brewdate, "
                    "brewhouse_eff, "
                    "deleted, "
                    "display, "
                    "eff_into_bk, "
                    "fermentdate, "
                    "fg, "
                    "final_volume, "
                    "folder, "
                    "mash_final_temp, "
                    "notes, "
                    "og, "
                    "pitch_temp, "
                    "post_boil_volume, "
                    "projected_abv, "
                    "projected_atten, "
                    "projected_boil_grav, "
                    "projected_eff, "
                    "projected_ferm_points, "
                    "projected_fg, "
                    "projected_mash_fin_temp, "
                    "projected_og, "
                    "projected_points, "
                    "projected_strike_temp, "
                    "projected_vol_into_bk, "
                    "projected_vol_into_ferm, "
                    "sg, "
                    "strike_temp, "
                    "volume_into_bk, "
                    "volume_into_fermenter, "
                    "recipe_id "
                 "FROM brewnote"),
            {},
            true // Don't run this query if the previous one had no results (ie there's nothing to insert)
         },
         {QString("drop table brewnote")},
         {QString("ALTER TABLE tmpbrewnote RENAME TO brewnote")}
      };
      //
      // Rearrange inventory
      //
      for (char const * baseTableName : {"fermentable", "hop", "misc", "yeast"}) {
         // On the yeast tables, we use "quanta" instead of "amount", which turns out to be mildly annoying in all sorts
         // of ways.  One day we'll fix it to be consistent with the other tables.  For now we have to do horrible
         // things like this.
         QString const amountColumnName{QString{baseTableName} == "yeast" ? "quanta" : "amount"};

         // This gives us the the DB-specific version of
         //    ALTER TABLE %1 ADD COLUMN inventory_id REFERENCES %1_in_inventory (id)
         // where %1 is baseTableName!
         QString inInventoryTable = QString("%1_in_inventory").arg(baseTableName);
         migrationQueries.append({QString(db.getSqlToAddColumnAsForeignKey()).arg(baseTableName,
                                                                                  "inventory_id",
                                                                                  inInventoryTable,
                                                                                  "id")});
         // It would seem we have kids with their own rows in the db. This is a freaking mess, but I need to delete
         // those rows before I can do anything else.
         migrationQueries.append({QString("DELETE FROM %1_in_inventory "
                                          "WHERE %1_in_inventory.id in ( "
                                             "SELECT %1_in_inventory.id "
                                             "FROM %1_in_inventory, %1_children, %1 "
                                             "WHERE %1.id = %1_children.child_id "
                                             "AND %1_in_inventory.%1_id = %1.id )").arg(baseTableName)});
         // This next is a dummy-run query for the subsequent insert.  We don't want to try to do the insert if this
         // query has no results as it will barf trying to insert no rows.  (AFAIK there isn't an elegant way around
         // this in SQL.)
         migrationQueries.append({QString("SELECT id FROM %1 WHERE NOT EXISTS ( "
                                             "SELECT %1_children.id "
                                             "FROM %1_children "
                                             "WHERE %1_children.child_id = %1.id "
                                          ") AND NOT EXISTS ( "
                                             "SELECT %1_in_inventory.id "
                                             "FROM %1_in_inventory "
                                             "WHERE %1_in_inventory.%1_id = %1.id"
                                          ")").arg(baseTableName)});
         migrationQueries.append({
            QString("INSERT INTO %1_in_inventory (%1_id) "
                    // Everything has an inventory row now. This will find all the parent items that don't have an
                    // inventory row.
                    "SELECT id FROM %1 WHERE NOT EXISTS ( "
                       "SELECT %1_children.id "
                       "FROM %1_children "
                       "WHERE %1_children.child_id = %1.id "
                    ") AND NOT EXISTS ( "
                       "SELECT %1_in_inventory.id "
                       "FROM %1_in_inventory "
                       "WHERE %1_in_inventory.%1_id = %1.id"
                    ")"
            ).arg(baseTableName),
            {},
            true // Don't run this query if the previous one had no results
         });
         // Once we know all parents have inventory rows, we populate inventory_id for them
         migrationQueries.append({QString("UPDATE %1 SET inventory_id = ("
                                             "SELECT %1_in_inventory.id "
                                             "FROM %1_in_inventory "
                                             "WHERE %1.id = %1_in_inventory.%1_id"
                                          ")").arg(baseTableName)});
         // Finally, we update all the kids to have the same inventory_id as their dear old paw
         migrationQueries.append({QString("UPDATE %1 SET inventory_id = ( "
                                             "SELECT tmp.inventory_id "
                                             "FROM %1 tmp, %1_children "
                                             "WHERE %1.id = %1_children.child_id "
                                             "AND tmp.id = %1_children.parent_id"
                                          ") "
                                          "WHERE inventory_id IS NULL").arg(baseTableName)});
      }
      //
      // We need to drop the appropriate columns from the inventory tables
      // Scary, innit? The changes above basically reverse the relation.
      // Instead of inventory knowing about ingredients, we now have ingredients
      // knowing about inventory. I am concerned that leaving these in place
      // will cause circular references
      //
      for (char const * baseTableName : {"fermentable", "hop", "misc", "yeast"}) {
         // See comment above for annoying use of "quanta" in yeast tables
         QString const amountColumnName{QString{baseTableName} == "yeast" ? "quanta" : "amount"};
         migrationQueries.append({QString(
                                     "CREATE TABLE tmp%1_in_inventory (id %2, %3 %4);" // Previously DEFAULT 0
                                  ).arg(baseTableName,
                                        db.getDbNativePrimaryKeyDeclaration(),
                                        amountColumnName,
                                        db.getDbNativeTypeName<double>())});
         migrationQueries.append({QString("INSERT INTO tmp%1_in_inventory (id, %2) "
                                          "SELECT id, %2 "
                                          "FROM %1_in_inventory").arg(baseTableName, amountColumnName)});
         migrationQueries.append({QString("DROP TABLE %1_in_inventory").arg(baseTableName)});
         migrationQueries.append({QString("ALTER TABLE tmp%1_in_inventory "
                                          "RENAME TO %1_in_inventory").arg(baseTableName)});
      }
      //
      // Finally, the btalltables table isn't needed, so drop it
      //
      migrationQueries.append({QString("DROP TABLE IF EXISTS bt_alltables")});

      return executeSqlQueries(q, migrationQueries);
   }

   // To support the water chemistry, I need to add two columns to water and to
   // create the salt and salt_in_recipe tables
   bool migrate_to_9(Database & db, BtSqlQuery & q) {
      QString createSaltSql;
      QTextStream createSaltSqlStream(&createSaltSql);
      createSaltSqlStream <<
         "CREATE TABLE salt ( "
            "id               " << db.getDbNativePrimaryKeyDeclaration() << ", "
            "addTo            " << db.getDbNativeTypeName<int>()     << "         , " // Previously DEFAULT 0
            "amount           " << db.getDbNativeTypeName<double>()  << "         , " // Previously DEFAULT 0
            "amount_is_weight " << db.getDbNativeTypeName<bool>()    << "         , " // Previously DEFAULT 1 / true
            "deleted          " << db.getDbNativeTypeName<bool>()    << "         , " // Previously DEFAULT 0 / false
            "display          " << db.getDbNativeTypeName<bool>()    << "         , " // Previously DEFAULT 1 / true
            "folder           " << db.getDbNativeTypeName<QString>() << "         , " // Previously DEFAULT ''
            "is_acid          " << db.getDbNativeTypeName<bool>()    << "         , " // Previously DEFAULT 0 / false
            "name             " << db.getDbNativeTypeName<QString>() << " not null, " // Previously DEFAULT ''
            "percent_acid     " << db.getDbNativeTypeName<double>()  << "         , " // Previously DEFAULT 0
            "stype            " << db.getDbNativeTypeName<int>()     << "         , " // Previously DEFAULT 0
            "misc_id          " << db.getDbNativeTypeName<int>()     << ", "
            "FOREIGN KEY(misc_id) REFERENCES misc(id)"
         ");";
      QVector<QueryAndParameters> const migrationQueries{
         {QString(
            "ALTER TABLE water ADD COLUMN wtype      %1" // Previously DEFAULT 0
          ).arg(db.getDbNativeTypeName<int>())},
         {QString(
            "ALTER TABLE water ADD COLUMN alkalinity %1" // Previously DEFAULT 0
          ).arg(db.getDbNativeTypeName<double>())},
         {QString(
            "ALTER TABLE water ADD COLUMN as_hco3    %1" // Previously DEFAULT 1 / true
          ).arg(db.getDbNativeTypeName<bool>())},
         {QString(
            "ALTER TABLE water ADD COLUMN sparge_ro  %1" // Previously DEFAULT 0
          ).arg(db.getDbNativeTypeName<double>())},
         {QString(
            "ALTER TABLE water ADD COLUMN mash_ro    %1" // Previously DEFAULT 0
          ).arg(db.getDbNativeTypeName<double>())},
         {createSaltSql},
         {QString("CREATE TABLE salt_in_recipe ( "
                    "id        %2, "
                    "recipe_id %1, "
                    "salt_id   %1, "
                    "FOREIGN KEY(recipe_id) REFERENCES recipe(id), "
                    "FOREIGN KEY(salt_id)   REFERENCES salt(id)"
                 ");").arg(db.getDbNativeTypeName<int>(), db.getDbNativePrimaryKeyDeclaration())}
      };
      return executeSqlQueries(q, migrationQueries);
   }

   bool migrate_to_10(Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> const migrationQueries{
         // DB-specific version of ALTER TABLE recipe ADD COLUMN ancestor_id INTEGER REFERENCES recipe(id)
         {QString(db.getSqlToAddColumnAsForeignKey()).arg("recipe",
                                                          "ancestor_id",
                                                          "recipe",
                                                          "id")},
         {QString("ALTER TABLE recipe ADD COLUMN locked %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("UPDATE recipe SET locked = ?"), {QVariant{false}}},
         // By default a Recipe is its own ancestor.  So, we need to set ancestor_id = id where display = true and ancestor_id is null
         {QString("UPDATE recipe SET ancestor_id = id WHERE display = ? and ancestor_id IS NULL"), {QVariant{true}}}
      };
      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Older versions of the software sometimes stored booleans as the text 'true' or 'false'.  (There are a lot
    *        of examples of this in the default database that was supplied with Brewtarget 2.3.1.)  PostgreSQL doesn't
    *        allow this, but SQLite does.  It causes problems in SQL queries because SQLite doesn't have a boolean type,
    *        so uses 1 and 0 instead.  Specifically, neither 'true' nor 'false' is equal to either 1 or 0, and both
    *        count as false in a CASE expression.
    *
    *        So, before we do any other queries using these columns, we need to correct the values.
    */
   bool convertTextToBooleans(Database & db, BtSqlQuery & q) {
      if (db.dbType() != Database::DbType::SQLite) {
         return true;
      }

      struct TableAndColumn {
         char const * table;
         char const * column;
      };
      for (auto const & [table, column] : std::initializer_list<TableAndColumn>{
              {.table = "equipment"  , .column = "calc_boil_volume"},
              {.table = "fermentable", .column = "add_after_boil"  },
              {.table = "fermentable", .column = "is_mashed"       },
              {.table = "fermentable", .column = "recommend_mash"  },
              {.table = "mash"       , .column = "equip_adjust"    },
              {.table = "misc"       , .column = "amount_is_weight"},
              {.table = "yeast"      , .column = "add_to_secondary"},
              {.table = "yeast"      , .column = "amount_is_weight"}}) {
         if (!executeQuery(q,
                           QString{"UPDATE %1 SET %2 = (lower(%2) = 'true') "
                                   "WHERE lower(%2) IN ('true', 'false')"}.arg(table, column),
                           {})) {
            return false;
         }
      }
      return true;
   }

   /**
    * \brief This is a lot of schema and data changes to support BeerJSON - or rather the new data structures that
    *        BeerJSON introduces over BeerXML and what else we already had.  We also try to standardise some
    *        serialisations across BeerJSON, DB and UI.
    *
    *        Where we are adding new columns (or otherwise renaming existing ones) we are starting to try to use the
    *        same convention we have for properties where the "units" of the column are appended to its name - hence
    *        names ending in "_pct" (for percent), "_l" (for liters), etc.  One day perhaps we'll rename all the
    *        relevant existing columns, but I think we've got enough other change in this update!
    */
   bool migrate_to_11(Database & db, BtSqlQuery & q) {
      if (!convertTextToBooleans(db, q)) {
         return false;
      }

      //
      // Some of the bits of SQL would be too cumbersome to build up in-place inside the migrationQueries vector, so
      // we use string streams to do the string construction here.
      //
      // Note that the `temp_recipe_id` columns are used just for the initial population of the table and are then
      // dropped.  (For each row in recipe, we need to create a new row in boil and then update the row in recipe to
      // refer to it.  Temporarily putting the recipe_id on boil, without a foreign key constraint, makes this a lot
      // simpler.  Same applied to fermentation.)
      //
      QString createBoilSql;
      QTextStream createBoilSqlStream(&createBoilSql);
      createBoilSqlStream <<
         "CREATE TABLE boil ("
            "id"              " " << db.getDbNativePrimaryKeyDeclaration() << ", "
            "name"            " " << db.getDbNativeTypeName<QString>()     << ", "
            "deleted"         " " << db.getDbNativeTypeName<bool>()        << ", "
            "display"         " " << db.getDbNativeTypeName<bool>()        << ", "
            "folder"          " " << db.getDbNativeTypeName<QString>()     << ", "
            "description"     " " << db.getDbNativeTypeName<QString>()     << ", "
            "notes"           " " << db.getDbNativeTypeName<QString>()     << ", "
            "pre_boil_size_l" " " << db.getDbNativeTypeName<double>()      << ", "
            "boil_time_mins"  " " << db.getDbNativeTypeName<double>()      << ", "
            "temp_recipe_id"  " " << db.getDbNativeTypeName<int>()         <<
         ");";

      QString createBoilStepSql;
      QTextStream createBoilStepSqlStream(&createBoilStepSql);
      createBoilStepSqlStream <<
         "CREATE TABLE boil_step ("
            "id"               " " << db.getDbNativePrimaryKeyDeclaration() << ", "
            "name"             " " << db.getDbNativeTypeName<QString>()     << ", "
            "deleted"          " " << db.getDbNativeTypeName<bool>()        << ", "
            "display"          " " << db.getDbNativeTypeName<bool>()        << ", "
            "step_time_mins"   " " << db.getDbNativeTypeName<double>()      << ", "
            "end_temp_c"       " " << db.getDbNativeTypeName<double>()      << ", "
            "ramp_time_mins"   " " << db.getDbNativeTypeName<double>()      << ", "
            "step_number"      " " << db.getDbNativeTypeName<int>()         << ", "
            "boil_id"          " " << db.getDbNativeTypeName<int>()         << ", "
            "description"      " " << db.getDbNativeTypeName<QString>()     << ", "
            "start_acidity_ph" " " << db.getDbNativeTypeName<double>()      << ", "
            "end_acidity_ph"   " " << db.getDbNativeTypeName<double>()      << ", "
            "start_temp_c"     " " << db.getDbNativeTypeName<double>()      << ", "
            "start_gravity_sg" " " << db.getDbNativeTypeName<double>()      << ", "
            "end_gravity_sg"   " " << db.getDbNativeTypeName<double>()      << ", "
            "chilling_type"    " " << db.getDbNativeTypeName<QString>()     << ", "
            "FOREIGN KEY(boil_id) REFERENCES boil(id)" <<
         ");";

      QString createFermentationSql;
      QTextStream createFermentationSqlStream(&createFermentationSql);
      createFermentationSqlStream <<
         "CREATE TABLE fermentation ("
            "id"              " " << db.getDbNativePrimaryKeyDeclaration() << ", "
            "name"            " " << db.getDbNativeTypeName<QString>()     << ", "
            "deleted"         " " << db.getDbNativeTypeName<bool>()        << ", "
            "display"         " " << db.getDbNativeTypeName<bool>()        << ", "
            "folder"          " " << db.getDbNativeTypeName<QString>()     << ", "
            "description"     " " << db.getDbNativeTypeName<QString>()     << ", "
            "notes"           " " << db.getDbNativeTypeName<QString>()     << ", "
            "temp_recipe_id"  " " << db.getDbNativeTypeName<int>()         <<
         ");";

      // NB: Although FermentationStep inherits (via StepExtended) from Step, the rampTime_mins field is not used and
      //     should not be stored in the DB or serialised.  See comment in model/Step.h.
      QString createFermentationStepSql;
      QTextStream createFermentationStepSqlStream(&createFermentationStepSql);
      createFermentationStepSqlStream <<
         "CREATE TABLE fermentation_step ("
            "id"               " " << db.getDbNativePrimaryKeyDeclaration() << ", "
            "name"             " " << db.getDbNativeTypeName<QString>()     << ", "
            "deleted"          " " << db.getDbNativeTypeName<bool>()        << ", "
            "display"          " " << db.getDbNativeTypeName<bool>()        << ", "
            "step_time_mins"   " " << db.getDbNativeTypeName<double>()      << ", "
            "end_temp_c"       " " << db.getDbNativeTypeName<double>()      << ", "
            "step_number"      " " << db.getDbNativeTypeName<int>()         << ", "
            "fermentation_id"  " " << db.getDbNativeTypeName<int>()         << ", "
            "description"      " " << db.getDbNativeTypeName<QString>()     << ", "
            "start_acidity_ph" " " << db.getDbNativeTypeName<double>()      << ", "
            "end_acidity_ph"   " " << db.getDbNativeTypeName<double>()      << ", "
            "start_temp_c"     " " << db.getDbNativeTypeName<double>()      << ", "
            "start_gravity_sg" " " << db.getDbNativeTypeName<double>()      << ", "
            "end_gravity_sg"   " " << db.getDbNativeTypeName<double>()      << ", "
            "free_rise"        " " << db.getDbNativeTypeName<bool>()        << ", "
            "vessel"           " " << db.getDbNativeTypeName<QString>()     << ", "
            "FOREIGN KEY(fermentation_id) REFERENCES fermentation(id)" <<
         ");";

      QVector<QueryAndParameters> const migrationQueries{
         //
         // There was a bug in an old version of the code that meant inventory_id got stored as a decimal instead of
         // an integer.
         //
         {QString("UPDATE hop         SET inventory_id = CAST(inventory_id AS int) WHERE inventory_id IS NOT null")},
         {QString("UPDATE fermentable SET inventory_id = CAST(inventory_id AS int) WHERE inventory_id IS NOT null")},
         {QString("UPDATE misc        SET inventory_id = CAST(inventory_id AS int) WHERE inventory_id IS NOT null")},
         {QString("UPDATE yeast       SET inventory_id = CAST(inventory_id AS int) WHERE inventory_id IS NOT null")},
         //
         // For historical reasons, some people have a lot of indexes in their database, others do not.  Where they
         // relate to columns we are getting rid of we need to drop them if present.  Fortunately, the syntax for doing
         // this is the same for SQLite and PostgreSQL.
         //
         // We actually go a bit further and drop some indexes on columns we aren't getting rid of.  This is because the
         // indexes serve little purpose.  We load all the data from the DB into memory at start-up and then access rows
         // by primary key to make amendments etc.
         //
         // NOTE: we cannot drop indexes beginning "sqlite_autoindex_" as we would get an error "index associated with
         //       UNIQUE or PRIMARY KEY constraint cannot be dropped".
         //
         {QString("DROP INDEX IF EXISTS bt_hop_hop_id                       ")},
         {QString("DROP INDEX IF EXISTS hop_children_parent_id              ")},
         {QString("DROP INDEX IF EXISTS hop_in_recipe_recipe_id             ")},
         {QString("DROP INDEX IF EXISTS hop_in_recipe_hop_id                ")},
         {QString("DROP INDEX IF EXISTS instruction_in_recipe_recipe_id     ")},
         {QString("DROP INDEX IF EXISTS instruction_in_recipe_instruction_id")},
         {QString("DROP INDEX IF EXISTS equipment_children_parent_id        ")},
         {QString("DROP INDEX IF EXISTS misc_inventory_id                   ")},
         {QString("DROP INDEX IF EXISTS misc_children_parent_id             ")},
         {QString("DROP INDEX IF EXISTS misc_in_recipe_recipe_id            ")},
         {QString("DROP INDEX IF EXISTS misc_in_recipe_misc_id              ")},
         {QString("DROP INDEX IF EXISTS brewnote_recipe_id                  ")},
         {QString("DROP INDEX IF EXISTS bt_equipment_equipment_id           ")},
         {QString("DROP INDEX IF EXISTS bt_fermentable_fermentable_id       ")},
         {QString("DROP INDEX IF EXISTS bt_misc_misc_id                     ")},
         {QString("DROP INDEX IF EXISTS bt_style_style_id                   ")},
         {QString("DROP INDEX IF EXISTS bt_water_water_id                   ")},
         {QString("DROP INDEX IF EXISTS bt_yeast_yeast_id                   ")},
         {QString("DROP INDEX IF EXISTS fermentable_inventory_id            ")},
         {QString("DROP INDEX IF EXISTS fermentable_children_parent_id      ")},
         {QString("DROP INDEX IF EXISTS fermentable_in_recipe_recipe_id     ")},
         {QString("DROP INDEX IF EXISTS fermentable_in_recipe_fermentable_id")},
         {QString("DROP INDEX IF EXISTS hop_inventory_id                    ")},
         {QString("DROP INDEX IF EXISTS mashstep_mash_id                    ")},
         {QString("DROP INDEX IF EXISTS recipe_equipment_id                 ")},
         {QString("DROP INDEX IF EXISTS recipe_mash_id                      ")},
         {QString("DROP INDEX IF EXISTS recipe_style_id                     ")},
         {QString("DROP INDEX IF EXISTS recipe_ancestor_id                  ")},
         {QString("DROP INDEX IF EXISTS recipe_children_parent_id           ")},
         {QString("DROP INDEX IF EXISTS salt_misc_id                        ")},
         {QString("DROP INDEX IF EXISTS salt_in_recipe_salt_id              ")},
         {QString("DROP INDEX IF EXISTS salt_in_recipe_recipe_id            ")},
         {QString("DROP INDEX IF EXISTS style_children_parent_id            ")},
         {QString("DROP INDEX IF EXISTS water_children_parent_id            ")},
         {QString("DROP INDEX IF EXISTS water_in_recipe_recipe_id           ")},
         {QString("DROP INDEX IF EXISTS water_in_recipe_water_id            ")},
         {QString("DROP INDEX IF EXISTS yeast_inventory_id                  ")},
         {QString("DROP INDEX IF EXISTS yeast_children_parent_id            ")},
         {QString("DROP INDEX IF EXISTS yeast_in_recipe_recipe_id           ")},
         {QString("DROP INDEX IF EXISTS yeast_in_recipe_yeast_id            ")},
         //
         // Salt::Type is currently stored as a raw number.  We convert it to a string to bring it into line with other
         // enums.  Current values are:
         //     0 == NONE
         //     1 == CACL2
         //     2 == CACO3
         //     3 == CASO4
         //     4 == MGSO4
         //     5 == NACL
         //     6 == NAHCO3
         //     7 == LACTIC
         //     8 == H3PO4
         //     9 == ACIDMLT
         //    10 == numTypes
         //
         {QString("ALTER TABLE salt RENAME COLUMN stype TO numeric_type")},
         {QString("ALTER TABLE salt    ADD COLUMN stype %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("UPDATE salt "
                  "SET stype = "
                  "CASE "
                     "WHEN numeric_type = 1 THEN 'CaCl2'          "
                     "WHEN numeric_type = 2 THEN 'CaCO3'          "
                     "WHEN numeric_type = 3 THEN 'CaSO4'          "
                     "WHEN numeric_type = 4 THEN 'MgSO4'          "
                     "WHEN numeric_type = 5 THEN 'NaCl'           "
                     "WHEN numeric_type = 6 THEN 'NaHCO3'         "
                     "WHEN numeric_type = 7 THEN 'LacticAcid'     "
                     "WHEN numeric_type = 8 THEN 'H3PO4'          "
                     "WHEN numeric_type = 9 THEN 'AcidulatedMalt' "
                  "END")},
         {QString("ALTER TABLE salt DROP COLUMN numeric_type")},
         //
         // Hop: Extended and additional fields for BeerJSON
         //
         // We only need to update the old Hop type and form mappings.  The new ones should "just work".
         {QString(     "UPDATE hop SET htype = 'aroma'           WHERE htype = 'Aroma'"    )},
         {QString(     "UPDATE hop SET htype = 'bittering'       WHERE htype = 'Bittering'")},
         {QString(     "UPDATE hop SET htype = 'aroma/bittering' WHERE htype = 'Both'"     )},
         {QString(     "UPDATE hop SET form = 'pellet' WHERE form = 'Pellet'")},
         {QString(     "UPDATE hop SET form = 'plug'   WHERE form = 'Plug'"  )},
         {QString(     "UPDATE hop SET form = 'leaf'   WHERE form = 'Leaf'"  )},
         {QString("ALTER TABLE hop ADD COLUMN producer              %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE hop ADD COLUMN product_id            %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE hop ADD COLUMN year                  %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE hop ADD COLUMN total_oil_ml_per_100g %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop ADD COLUMN farnesene_pct         %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop ADD COLUMN geraniol_pct          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop ADD COLUMN b_pinene_pct          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop ADD COLUMN linalool_pct          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop ADD COLUMN limonene_pct          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop ADD COLUMN nerol_pct             %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop ADD COLUMN pinene_pct            %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop ADD COLUMN polyphenols_pct       %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop ADD COLUMN xanthohumol_pct       %1").arg(db.getDbNativeTypeName<double >())},
         //
         // Fermentable: Extended and additional fields for BeerJSON
         //
         // We only need to update the old Fermentable type mappings.  The new ones should "just work".
         {QString("     UPDATE fermentable SET ftype = 'grain'       WHERE ftype = 'Grain'"      )},
         {QString("     UPDATE fermentable SET ftype = 'sugar'       WHERE ftype = 'Sugar'"      )},
         {QString("     UPDATE fermentable SET ftype = 'extract'     WHERE ftype = 'Extract'"    )},
         {QString("     UPDATE fermentable SET ftype = 'dry extract' WHERE ftype = 'Dry Extract'")},
         {QString("     UPDATE fermentable SET ftype = 'other'       WHERE ftype = 'Adjunct'"    )},
         {QString("ALTER TABLE fermentable ADD COLUMN grain_group                    %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentable ADD COLUMN producer                       %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentable ADD COLUMN product_id                     %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentable RENAME COLUMN yield TO fine_grind_yield_pct")},
         {QString("ALTER TABLE fermentable ADD COLUMN coarse_grind_yield_pct         %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN potential_yield_sg             %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN alpha_amylase_dext_units       %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN kolbach_index_pct              %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN hardness_prp_glassy_pct        %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN hardness_prp_half_pct          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN hardness_prp_mealy_pct         %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN kernel_size_prp_plump_pct      %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN kernel_size_prp_thin_pct       %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN friability_pct                 %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN di_ph                          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN viscosity_cp                   %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN dmsp_ppm                       %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN fan_ppm                        %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN fermentability_pct             %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable ADD COLUMN beta_glucan_ppm                %1").arg(db.getDbNativeTypeName<double >())},
         // Also on Fermentable, diastaticPower_lintner is now optional (as it should have been all along) and we convert
         // 0 values to NULL
         {QString("     UPDATE fermentable SET diastatic_power = NULL where diastatic_power = 0.0")},
         //
         // Misc: Extended and additional fields for BeerJSON
         //
         // We only need to update the old Misc type mappings.  The new ones should "just work".
         {QString("     UPDATE misc SET mtype = 'spice'       WHERE mtype = 'Spice'      ")},
         {QString("     UPDATE misc SET mtype = 'fining'      WHERE mtype = 'Fining'     ")},
         {QString("     UPDATE misc SET mtype = 'water agent' WHERE mtype = 'Water Agent'")},
         {QString("     UPDATE misc SET mtype = 'herb'        WHERE mtype = 'Herb'       ")},
         {QString("     UPDATE misc SET mtype = 'flavor'      WHERE mtype = 'Flavor'     ")},
         {QString("     UPDATE misc SET mtype = 'other'       WHERE mtype = 'Other'      ")},
         {QString("ALTER TABLE misc ADD COLUMN producer   %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE misc ADD COLUMN product_id %1").arg(db.getDbNativeTypeName<QString>())},
         //
         // Yeast: Extended and additional fields for BeerJSON
         //
         // We only need to update the old Yeast type, form and flocculation mappings.  The new ones ("very low",
         // "medium low", "medium high") should "just work".
         //
         // For "parent" yeast records, attenuation is replaced by attenuation_min_pct and attenuation_max_pct.  (For
         // "child" ones it moves to attenuation_pct on yeast_in_recipe, which is done below.)  Although it's unlikely
         // to be strictly correct, we set attenuation_min_pct and attenuation_max_pct both to hold the same value as
         // the old attenuation column, on the grounds that this is better than nothing, except in a case where the old
         // attenuation column holds 0.
         //
         {QString("     UPDATE yeast SET ytype = 'ale'       WHERE ytype = 'Ale'      ")},
         {QString("     UPDATE yeast SET ytype = 'lager'     WHERE ytype = 'Lager'    ")},
         {QString("     UPDATE yeast SET ytype = 'other'     WHERE ytype = 'Wheat'    ")}, // NB: Wheat becomes Other
         {QString("     UPDATE yeast SET ytype = 'wine'      WHERE ytype = 'Wine'     ")},
         {QString("     UPDATE yeast SET ytype = 'champagne' WHERE ytype = 'Champagne'")},
         {QString("     UPDATE yeast SET form = 'liquid'  WHERE form = 'Liquid' ")},
         {QString("     UPDATE yeast SET form = 'dry'     WHERE form = 'Dry'    ")},
         {QString("     UPDATE yeast SET form = 'slant'   WHERE form = 'Slant'  ")},
         {QString("     UPDATE yeast SET form = 'culture' WHERE form = 'Culture'")},
         {QString("     UPDATE yeast SET flocculation = 'low'       WHERE flocculation = 'Low'      ")},
         {QString("     UPDATE yeast SET flocculation = 'medium'    WHERE flocculation = 'Medium'   ")},
         {QString("     UPDATE yeast SET flocculation = 'high'      WHERE flocculation = 'High'     ")},
         {QString("     UPDATE yeast SET flocculation = 'very high' WHERE flocculation = 'Very High'")},
         {QString("ALTER TABLE yeast ADD COLUMN alcohol_tolerance_pct        %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE yeast ADD COLUMN attenuation_min_pct          %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE yeast ADD COLUMN attenuation_max_pct          %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE yeast ADD COLUMN phenolic_off_flavor_positive %1").arg(db.getDbNativeTypeName<bool  >())},
         {QString("ALTER TABLE yeast ADD COLUMN glucoamylase_positive        %1").arg(db.getDbNativeTypeName<bool  >())},
         {QString("ALTER TABLE yeast ADD COLUMN killer_producing_k1_toxin    %1").arg(db.getDbNativeTypeName<bool  >())},
         {QString("ALTER TABLE yeast ADD COLUMN killer_producing_k2_toxin    %1").arg(db.getDbNativeTypeName<bool  >())},
         {QString("ALTER TABLE yeast ADD COLUMN killer_producing_k28_toxin   %1").arg(db.getDbNativeTypeName<bool  >())},
         {QString("ALTER TABLE yeast ADD COLUMN killer_producing_klus_toxin  %1").arg(db.getDbNativeTypeName<bool  >())},
         {QString("ALTER TABLE yeast ADD COLUMN killer_neutral               %1").arg(db.getDbNativeTypeName<bool  >())},
         {QString("     UPDATE yeast SET attenuation_min_pct = attenuation WHERE attenuation != 0")},
         {QString("     UPDATE yeast SET attenuation_max_pct = attenuation WHERE attenuation != 0")},
         //
         // Style: Extended and additional fields for BeerJSON.  Plus fix inconsistent column name
         //
         {QString("ALTER TABLE style RENAME COLUMN s_type TO stype")},
         // We only need to update the old Style type mapping.  The new ones should "just work".
         // See comment in model/Style.h for more on the mapping here
         {QString("     UPDATE style SET stype = 'beer'  WHERE stype = 'Lager'")},
         {QString("     UPDATE style SET stype = 'beer'  WHERE stype = 'Ale'  ")},
         {QString("     UPDATE style SET stype = 'beer'  WHERE stype = 'Wheat'")},
         {QString("     UPDATE style SET stype = 'cider' WHERE stype = 'Cider'")},
         {QString("     UPDATE style SET stype = 'mead'  WHERE stype = 'Mead' ")},
         {QString("     UPDATE style SET stype = 'other' WHERE stype = 'Mixed'")},
         // Profile is split into Flavor and Aroma, so we rename Profile to Flavor before adding the other columns
         {QString("ALTER TABLE style RENAME COLUMN profile TO flavor")},
         {QString("ALTER TABLE style ADD COLUMN aroma              %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE style ADD COLUMN appearance         %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE style ADD COLUMN mouthfeel          %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE style ADD COLUMN overall_impression %1").arg(db.getDbNativeTypeName<QString>())},
         //
         // Water: additional fields for BeerJSON
         //
         {QString("ALTER TABLE water ADD COLUMN carbonate_ppm %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE water ADD COLUMN potassium_ppm %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE water ADD COLUMN iron_ppm      %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE water ADD COLUMN nitrate_ppm   %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE water ADD COLUMN nitrite_ppm   %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE water ADD COLUMN flouride_ppm  %1").arg(db.getDbNativeTypeName<double>())}, // Should have been fluoride_ppm!
         //
         // Equipment: Extended and additional fields for BeerJSON.  This includes changing a lot of column names as
         // BeerJSON essentially has a record per vessel ("HLT", "Mash Tun", etc)
         //
         {QString("ALTER TABLE equipment RENAME COLUMN notes             TO kettle_notes                 ")},
         {QString("ALTER TABLE equipment RENAME COLUMN real_evap_rate    TO kettle_evaporation_per_hour_l")},
         {QString("ALTER TABLE equipment RENAME COLUMN boil_size         TO kettle_boil_size_l           ")},
         {QString("ALTER TABLE equipment RENAME COLUMN tun_specific_heat TO mash_tun_specific_heat_calgc ")},
         {QString("ALTER TABLE equipment RENAME COLUMN tun_volume        TO mash_tun_volume_l            ")},
         {QString("ALTER TABLE equipment RENAME COLUMN tun_weight        TO mash_tun_weight_kg           ")},
         {QString("ALTER TABLE equipment RENAME COLUMN absorption        TO mash_tun_grain_absorption_lkg")},
         {QString("ALTER TABLE equipment RENAME COLUMN batch_size        TO fermenter_batch_size_l       ")},
         {QString("ALTER TABLE equipment RENAME COLUMN trub_chiller_loss TO kettle_trub_chiller_loss_l   ")},
         {QString("ALTER TABLE equipment RENAME COLUMN lauter_deadspace  TO lauter_tun_deadspace_loss_l  ")},
         {QString("ALTER TABLE equipment ADD COLUMN hlt_type                       %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN mash_tun_type                  %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN lauter_tun_type                %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN kettle_type                    %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN fermenter_type                 %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN agingvessel_type               %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN packaging_vessel_type          %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN hlt_volume_l                   %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN lauter_tun_volume_l            %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN aging_vessel_volume_l          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN packaging_vessel_volume_l      %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN hlt_loss_l                     %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN mash_tun_loss_l                %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN fermenter_loss_l               %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN aging_vessel_loss_l            %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN packaging_vessel_loss_l        %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN kettle_outflow_per_minute_l    %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN hlt_weight_kg                  %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN lauter_tun_weight_kg           %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN kettle_weight_kg               %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN hlt_specific_heat_calgc        %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN lauter_tun_specific_heat_calgc %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN kettle_specific_heat_calgc     %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE equipment ADD COLUMN hlt_notes                      %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN mash_tun_notes                 %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN lauter_tun_notes               %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN fermenter_notes                %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN aging_vessel_notes             %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE equipment ADD COLUMN packaging_vessel_notes         %1").arg(db.getDbNativeTypeName<QString>())},
         //
         // MashStep
         //
         // Fix the table name for MashStep so it's consistent with most of the rest of our naming
         {QString("ALTER TABLE mashstep RENAME TO mash_step")},
         // We only need to update the old MashStep type mapping.  The new ones should "just work".
         {QString("     UPDATE mash_step SET mstype = 'infusion'       WHERE mstype = 'Infusion'   ")},
         {QString("     UPDATE mash_step SET mstype = 'temperature'    WHERE mstype = 'Temperature'")},
         {QString("     UPDATE mash_step SET mstype = 'decoction'      WHERE mstype = 'Decoction'  ")},
         {QString("     UPDATE mash_step SET mstype = 'sparge'         WHERE mstype = 'FlySparge'  ")},
         {QString("     UPDATE mash_step SET mstype = 'drain mash tun' WHERE mstype = 'BatchSparge'")},
         // The two different amount fields are unified.
         // Note that, per https://sqlite.org/changes.html, SQLite finally supports "DROP COLUMN" as of its
         // 2021-03-12 (3.35.0) release (and the teething troubles were ironed out by the 2021-04-19 (3.35.5) release!)
         {QString("ALTER TABLE mash_step RENAME COLUMN infuse_amount TO amount_l")},
         {QString("     UPDATE mash_step SET amount_l = decoction_amount WHERE mstype = 'Decoction'")},
         {QString("ALTER TABLE mash_step DROP COLUMN decoction_amount")},
         {QString("ALTER TABLE mash_step RENAME COLUMN ramp_time TO ramp_time_mins")},
         {QString("ALTER TABLE mash_step ADD COLUMN description               %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE mash_step ADD COLUMN liquor_to_grist_ratio_lkg %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE mash_step ADD COLUMN start_acidity_ph          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE mash_step ADD COLUMN end_acidity_ph            %1").arg(db.getDbNativeTypeName<double >())},
         // Now that we properly support optional fields, we can fix "zero means not set" on certain fields
         {QString("     UPDATE mash_step SET end_temp = NULL WHERE end_temp = 0")},
         // Give some other columns more consistent names
         {QString("ALTER TABLE mash_step RENAME COLUMN    end_temp TO    end_temp_c"   )},
         {QString("ALTER TABLE mash_step RENAME COLUMN infuse_temp TO infuse_temp_c"   )},
         {QString("ALTER TABLE mash_step RENAME COLUMN   step_temp TO   step_temp_c"   )},
         {QString("ALTER TABLE mash_step RENAME COLUMN   step_time TO   step_time_mins")},
         //
         // Recipe
         //
         // We only need to update the old Recipe type mapping.  The new ones should "just work".
         {QString("     UPDATE recipe SET type = 'extract'      WHERE type = 'Extract'     ")},
         {QString("     UPDATE recipe SET type = 'partial mash' WHERE type = 'Partial Mash'")},
         {QString("     UPDATE recipe SET type = 'all grain'    WHERE type = 'All Grain'   ")},
         {QString("ALTER TABLE recipe ADD COLUMN beer_acidity_ph          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE recipe ADD COLUMN apparent_attenuation_pct %1").arg(db.getDbNativeTypeName<double >())},
         //
         // We have to create and populate the boil and boil_step tables before we do hop_in_recipe as we need pre-boil
         // steps to attach first wort hops to.
         //
         // We also need to create and populate fermentation and fermentation_step tables.
         //
         // As noted above, we use a temporary column on the new tables to simplify populating them with data linked to
         // recipe.
         //
         {createBoilSql            },
         {createBoilStepSql        },
         {createFermentationSql    },
         {createFermentationStepSql},
         // NB: On PostgreSQL, we can't add a foreign key until the table it refers to exists.  (SQLite doesn't mind.)
         {QString("ALTER TABLE recipe ADD COLUMN boil_id         %1 REFERENCES boil         (id)").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE recipe ADD COLUMN fermentation_id %1 REFERENCES fermentation (id)").arg(db.getDbNativeTypeName<int>())},
         {QString("INSERT INTO boil ("
                      "name           , "
                      "deleted        , "
                      "display        , "
                      "folder         , "
                      "description    , "
                      "notes          , "
                      "pre_boil_size_l, "
                      "boil_time_mins , "
                      "temp_recipe_id   "
                  ") SELECT "
                     "'Boil for ' || name, "
                     "?, "
                     "?, "
                     "'', "
                     "'', "
                     "'', "
                     "boil_size, "
                     "boil_time, "
                     "id AS recipe_id "
                  "FROM recipe"
         ), {QVariant{false}, QVariant{true}}},

         {QString("INSERT INTO fermentation ("
                      "name           , "
                      "deleted        , "
                      "display        , "
                      "folder         , "
                      "description    , "
                      "notes          , "
                      "temp_recipe_id   "
                  ") SELECT "
                     "'Fermentation for ' || name, "
                     "?, "
                     "?, "
                     "'', "
                     "'', "
                     "'', "
                     "id AS recipe_id "
                  "FROM recipe"
         ), {QVariant{false}, QVariant{true}}},
         {QString("UPDATE recipe "
                  "SET boil_id = b.id "
                  "FROM ("
                     "SELECT id, "
                            "temp_recipe_id "
                     "FROM boil"
                  ") AS b "
                  "WHERE recipe.id = b.temp_recipe_id")},
         {QString("UPDATE recipe "
                  "SET fermentation_id = f.id "
                  "FROM ("
                     "SELECT id, "
                            "temp_recipe_id "
                     "FROM fermentation"
                  ") AS f "
                  "WHERE recipe.id = f.temp_recipe_id")},
         // Get rid of the temporary columns now that they have served their purpose.
         {QString("ALTER TABLE boil         DROP COLUMN temp_recipe_id")},
         {QString("ALTER TABLE fermentation DROP COLUMN temp_recipe_id")},
         //
         // Now we copied two recipe columns onto the boil table, we can drop them from the recipe table
         //
         {QString("ALTER TABLE recipe DROP COLUMN boil_size")},
         {QString("ALTER TABLE recipe DROP COLUMN boil_time")},
         //
         // Populate boil_steps.  We want to have a pre-boil step, a boil step, and a post-boil step as it makes the hop
         // addition stuff easier.
         //
         // The default names here are hard-coded in English, which isn't ideal (mea culpa) but this is only a one-off
         // data migration.  When the main code needs to add a new BoilStep, it does the right thing and uses tr().
         //
         // For the pre-boil step, ie ramping up from mash temperature to boil temperature, we take the end temperature
         // of the last mash step as the starting point.  This will be mash_step.end_temp_c IF SET, and
         // mash_step.step_temp_c otherwise.
         //
         // Note that, because mash_id is stored in both the mash_step and recipe tables, we don't actually have to look
         // at the mash table here.
         //
         // The PARTITION BY stuff below is a SQL window function that helps us get the max mash step number for each
         // mash ID.  As often with SQL, there are several ways to achieve this result.  The small size of our data sets
         // means we're not too anxious about performance so we prefer clarity (to the extent that's possible with
         // SQL!).
         //
         {QString("INSERT INTO boil_step ("
                     "name            , "
                     "deleted         , "
                     "display         , "
                     "step_time_mins  , "
                     "end_temp_c      , "
                     "ramp_time_mins  , "
                     "step_number     , "
                     "boil_id         , "
                     "description     , "
                     "start_acidity_ph, "
                     "end_acidity_ph  , "
                     "start_temp_c    , "
                     "start_gravity_sg, "
                     "end_gravity_sg  , "
                     "chilling_type     "
                  ") SELECT "
                     "'Pre-boil for ' || recipe.name, "                              // name
                     "?, "                                                           // deleted
                     "?, "                                                           // display
                     "NULL, "                                                        // step_time_mins
                     "100.0, "                                                       // end_temp_c
                     "NULL, "                                                        // ramp_time_mins
                     "1, "                                                           // step_number
                     "recipe.boil_id, "                                              // boil_id
                     "'Automatically-generated pre-boil step for ' || recipe.name, " // description
                     "NULL, "                                                        // start_acidity_ph
                     "NULL, "                                                        // end_acidity_ph
                     "last_mash_step.temperature, "                                  // start_temp_c
                     "NULL, "                                                        // start_gravity_sg
                     "NULL, "                                                        // end_gravity_sg
                     "NULL "                                                         // chilling_type
                  "FROM recipe, "
                       "("
                          "SELECT mash_id, "
                                 "step_temp_c, "
                                 "end_temp_c, "
                                 "step_number, "
                                 "CASE WHEN step_temp_c < end_temp_c THEN step_temp_c ELSE end_temp_c END AS temperature, "
                                 "ROW_NUMBER() OVER ("
                                    "PARTITION BY mash_id "
                                    "ORDER BY step_number DESC"
                                 ") reversed_step_number "
                          "FROM mash_step "
                       ") AS last_mash_step "
                  "WHERE reversed_step_number = 1 "
                  "AND recipe.mash_id = last_mash_step.mash_id"
         ), {QVariant{false}, QVariant{true}}},
         //
         // But wait, we're not done on pre-boil step.  We also need to handle the case where a recipe has a mash that
         // does not have any mash steps.  Eg the supplied "Extract" recipes are like this.
         //
         // It may be there is a way to combine this with the SQL query above, but I think it's simpler not to and just
         // live with some horrible copy-and-paste here in a query that just creates a (hopefully sane) pre-boil step
         // for any recipes that don't have one.  We make a heroic assumption that the start temperature is 15°C (ie
         // about 60 °F) which is about what you might expect tap water temperature to be a lot of the time in a lot of
         // places.
         //
         {QString("INSERT INTO boil_step ("
                     "name            , "
                     "deleted         , "
                     "display         , "
                     "step_time_mins  , "
                     "end_temp_c      , "
                     "ramp_time_mins  , "
                     "step_number     , "
                     "boil_id         , "
                     "description     , "
                     "start_acidity_ph, "
                     "end_acidity_ph  , "
                     "start_temp_c    , "
                     "start_gravity_sg, "
                     "end_gravity_sg  , "
                     "chilling_type     "
                  ") SELECT "
                     "'Pre-boil for ' || recipe.name, "                              // name
                     "?, "                                                           // deleted
                     "?, "                                                           // display
                     "NULL, "                                                        // step_time_mins
                     "100.0, "                                                       // end_temp_c
                     "NULL, "                                                        // ramp_time_mins
                     "1, "                                                           // step_number
                     "recipe.boil_id, "                                              // boil_id
                     "'Automatically-generated pre-boil step for ' || recipe.name, " // description
                     "NULL, "                                                        // start_acidity_ph
                     "NULL, "                                                        // end_acidity_ph
                     "15, "                                                          // start_temp_c
                     "NULL, "                                                        // start_gravity_sg
                     "NULL, "                                                        // end_gravity_sg
                     "NULL "                                                         // chilling_type
                  "FROM recipe "
                  "WHERE recipe.boil_id in ( "
                     "SELECT boil_id "
                     "FROM boil "
                     "WHERE boil_id NOT IN ( "
                        "SELECT boil_id "
                        "FROM boil_step "
                        "WHERE step_number = 1 "
                     ")"
                  ")"
         ), {QVariant{false}, QVariant{true}}},
         // Adding the second step for the actual boil itself is easier
         {QString("INSERT INTO boil_step ("
                     "name            , "
                     "deleted         , "
                     "display         , "
                     "step_time_mins  , "
                     "end_temp_c      , "
                     "ramp_time_mins  , "
                     "step_number     , "
                     "boil_id         , "
                     "description     , "
                     "start_acidity_ph, "
                     "end_acidity_ph  , "
                     "start_temp_c    , "
                     "start_gravity_sg, "
                     "end_gravity_sg  , "
                     "chilling_type     "
                  ") SELECT "
                     "'Boil proper for ' || recipe.name, "                              // name
                     "?, "                                                              // deleted
                     "?, "                                                              // display
                     "NULL, "                                                           // step_time_mins
                     "100.0, "                                                          // end_temp_c
                     "NULL, "                                                           // ramp_time_mins
                     "2, "                                                              // step_number
                     "recipe.boil_id, "                                                 // boil_id
                     "'Automatically-generated boil proper step for ' || recipe.name, " // description
                     "NULL, "                                                           // start_acidity_ph
                     "NULL, "                                                           // end_acidity_ph
                     "100.0, "                                                          // start_temp_c
                     "NULL, "                                                           // start_gravity_sg
                     "NULL, "                                                           // end_gravity_sg
                     "NULL "                                                            // chilling_type
                  "FROM recipe"
         ), {QVariant{false}, QVariant{true}}},
         // For the post-boil step, we'll assume we are cooling to primary fermentation temperature, if known (ie it's
         // non-zero), or to 30°C otherwise.
         {QString("INSERT INTO boil_step ("
                     "name            , "
                     "deleted         , "
                     "display         , "
                     "step_time_mins  , "
                     "end_temp_c      , "
                     "ramp_time_mins  , "
                     "step_number     , "
                     "boil_id         , "
                     "description     , "
                     "start_acidity_ph, "
                     "end_acidity_ph  , "
                     "start_temp_c    , "
                     "start_gravity_sg, "
                     "end_gravity_sg  , "
                     "chilling_type     "
                  ") SELECT "
                     "'Wort cooling for ' || recipe.name, "                            // name
                     "?, "                                                            // deleted
                     "?, "                                                            // display
                     "NULL, "                                                         // step_time_mins
                     "CASE WHEN recipe.primary_temp > 0.0 THEN recipe.primary_temp ELSE 30.0 END, "    // end_temp_c
                     "NULL, "                                                         // ramp_time_mins
                     "3, "                                                            // step_number
                     "recipe.boil_id, "                                               // boil_id
                     "'Automatically-generated post-boil step for ' || recipe.name, " // description
                     "NULL, "                                                         // start_acidity_ph
                     "NULL, "                                                         // end_acidity_ph
                     "100.0, "                                                        // start_temp_c
                     "NULL, "                                                         // start_gravity_sg
                     "NULL, "                                                         // end_gravity_sg
                     "NULL "                                                          // chilling_type
                  "FROM recipe"
         ), {QVariant{false}, QVariant{true}}},
         //
         // Populate fermentation_steps.  NB that fermentation steps do not have a ramp time.  (See comment in
         // model/Step.h.)
         //
         // Note that primary_age, secondary_age, tertiary_age (which we can safely assume are not NULL as we are only
         // introducing optional fields with the BeerJSON work) are in days, but our canonical unit of time is minutes.
         //
         // We assume everything has a primary fermentation.
         //
         {QString("INSERT INTO fermentation_step ("
                     "name            , "
                     "deleted         , "
                     "display         , "
                     "step_time_mins  , "
                     "end_temp_c      , "
                     "step_number     , "
                     "fermentation_id , "
                     "description     , "
                     "start_acidity_ph, "
                     "end_acidity_ph  , "
                     "start_temp_c    , "
                     "start_gravity_sg, "
                     "end_gravity_sg  , "
                     "free_rise       , "
                     "vessel            "
                  ") SELECT "
                     "'Primary fermentation for ' || recipe.name, "                              // name
                     "?,    "                                                                    // deleted
                     "?,    "                                                                    // display
                     "recipe.primary_age * 60 * 24, "                                            // step_time_mins
                     "recipe.primary_temp   , "                                                  // end_temp_c
                     "1,    "                                                                    // step_number
                     "recipe.fermentation_id, "                                                  // fermentation_id
                     "'Automatically-generated primary fermentation step for ' || recipe.name, " // description
                     "NULL, "                                                                    // start_acidity_ph
                     "NULL, "                                                                    // end_acidity_ph
                     "recipe.primary_temp   , "                                                  // start_temp_c
                     "NULL, "                                                                    // start_gravity_sg
                     "NULL, "                                                                    // end_gravity_sg
                     "NULL, "                                                                    // free_rise
                     "''    "                                                                    // vessel
                  "FROM recipe "
         ), {QVariant{false}, QVariant{true}}},
         // Secondary fermentation is only valid if its age is more than 0 days.
         {QString("INSERT INTO fermentation_step ("
                     "name            , "
                     "deleted         , "
                     "display         , "
                     "step_time_mins  , "
                     "end_temp_c      , "
                     "step_number     , "
                     "fermentation_id , "
                     "description     , "
                     "start_acidity_ph, "
                     "end_acidity_ph  , "
                     "start_temp_c    , "
                     "start_gravity_sg, "
                     "end_gravity_sg  , "
                     "free_rise       , "
                     "vessel            "
                  ") SELECT "
                     "'Secondary fermentation for ' || recipe.name, "                              // name
                     "?,    "                                                                      // deleted
                     "?,    "                                                                      // display
                     "recipe.secondary_age * 60 * 24,"                                             // step_time_mins
                     "recipe.secondary_temp , "                                                    // end_temp_c
                     "2,    "                                                                      // step_number
                     "recipe.fermentation_id, "                                                    // fermentation_id
                     "'Automatically-generated secondary fermentation step for ' || recipe.name, " // description
                     "NULL, "                                                                      // start_acidity_ph
                     "NULL, "                                                                      // end_acidity_ph
                     "recipe.secondary_temp , "                                                    // start_temp_c
                     "NULL, "                                                                      // start_gravity_sg
                     "NULL, "                                                                      // end_gravity_sg
                     "NULL, "                                                                      // free_rise
                     "''    "                                                                      // vessel
                  "FROM recipe "
                  "WHERE recipe.secondary_age > 0 "
         ), {QVariant{false}, QVariant{true}}},
         // Tertiary fermentation is only valid if its age is more than 0 days AND if there was a secondary
         // fermentation.
         {QString("INSERT INTO fermentation_step ("
                     "name            , "
                     "deleted         , "
                     "display         , "
                     "step_time_mins  , "
                     "end_temp_c      , "
                     "step_number     , "
                     "fermentation_id , "
                     "description     , "
                     "start_acidity_ph, "
                     "end_acidity_ph  , "
                     "start_temp_c    , "
                     "start_gravity_sg, "
                     "end_gravity_sg  , "
                     "free_rise       , "
                     "vessel            "
                  ") SELECT "
                     "'Tertiary fermentation for ' || recipe.name, "                               // name
                     "?,    "                                                                     // deleted
                     "?,    "                                                                     // display
                     "recipe.tertiary_age * 60 * 24,"                                             // step_time_mins
                     "recipe.tertiary_temp , "                                                    // end_temp_c
                     "3,    "                                                                     // step_number
                     "recipe.fermentation_id, "                                                   // fermentation_id
                     "'Automatically-generated tertiary fermentation step for ' || recipe.name, " // description
                     "NULL, "                                                                     // start_acidity_ph
                     "NULL, "                                                                     // end_acidity_ph
                     "recipe.tertiary_temp , "                                                    // start_temp_c
                     "NULL, "                                                                     // start_gravity_sg
                     "NULL, "                                                                     // end_gravity_sg
                     "NULL, "                                                                     // free_rise
                     "''    "                                                                     // vessel
                  "FROM recipe "
                  "WHERE recipe.tertiary_age  > 0 "
                  "AND   recipe.secondary_age > 0 "
         ), {QVariant{false}, QVariant{true}}},
         //
         // Now we copied the data across, we don't need the primary/secondary/tertiary columns on recipe
         //
         {QString("ALTER TABLE recipe DROP COLUMN primary_age   ")},
         {QString("ALTER TABLE recipe DROP COLUMN primary_temp  ")},
         {QString("ALTER TABLE recipe DROP COLUMN secondary_age ")},
         {QString("ALTER TABLE recipe DROP COLUMN secondary_temp")},
         {QString("ALTER TABLE recipe DROP COLUMN tertiary_age  ")},
         {QString("ALTER TABLE recipe DROP COLUMN tertiary_temp ")},
         //
         // This field/column exists in our schema because it is part of BeerXML, but we don't expose it in the UI or
         // make any use of it internally.  So, for any recipes created in our software, its value will be meaningless.
         //
         // Going forward, Fermentation object knows the number of FermentationSteps it has, so a separate field is not
         // needed.
         //
         {QString("ALTER TABLE recipe DROP COLUMN fermentation_stages")},
         //
         // Now comes the tricky stuff where we change the hop_in_recipe, fermentable_in_recipe, misc_in_recipe,
         // yeast_in_recipe, salt_in_recipe and water_in_recipe junction tables to full-blown object tables, and remove
         // hop_children, fermentable_children, misc_children, yeast_children and water_children.  (NB: There is no
         // salt_children table!)  We do salt and water last (out of alphabetical order) because they are a bit
         // different from the other ingredients.  In particular, water additions don't have any timing info (because
         // that's in the mash / mash step data) and there is no inventory for water.
         //
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN name              %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN display           %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN deleted           %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN quantity          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN unit              %1").arg(db.getDbNativeTypeName<QString>())}, // Enums are stored as strings
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN stage             %1").arg(db.getDbNativeTypeName<QString>())}, // Enums are stored as strings
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN step              %1").arg(db.getDbNativeTypeName<int    >())},
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN add_at_time_mins  %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN add_at_gravity_sg %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN add_at_acidity_ph %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE hop_in_recipe ADD COLUMN duration_mins     %1").arg(db.getDbNativeTypeName<double >())},
         {QString("     UPDATE hop_in_recipe SET display = ?"), {QVariant{true}}},
         {QString("     UPDATE hop_in_recipe SET deleted = ?"), {QVariant{false}}},
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN name              %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN display           %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN deleted           %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN quantity          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN unit              %1").arg(db.getDbNativeTypeName<QString>())}, // Enums are stored as strings
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN stage             %1").arg(db.getDbNativeTypeName<QString>())}, // Enums are stored as strings
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN step              %1").arg(db.getDbNativeTypeName<int    >())},
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN add_at_time_mins  %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN add_at_gravity_sg %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN add_at_acidity_ph %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE fermentable_in_recipe ADD COLUMN duration_mins     %1").arg(db.getDbNativeTypeName<double >())},
         {QString("     UPDATE fermentable_in_recipe SET display = ?"), {QVariant{true}}},
         {QString("     UPDATE fermentable_in_recipe SET deleted = ?"), {QVariant{false}}},
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN name              %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN display           %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN deleted           %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN quantity          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN unit              %1").arg(db.getDbNativeTypeName<QString>())}, // Enums are stored as strings
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN stage             %1").arg(db.getDbNativeTypeName<QString>())}, // Enums are stored as strings
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN step              %1").arg(db.getDbNativeTypeName<int    >())},
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN add_at_time_mins  %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN add_at_gravity_sg %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN add_at_acidity_ph %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE misc_in_recipe ADD COLUMN duration_mins     %1").arg(db.getDbNativeTypeName<double >())},
         {QString("     UPDATE misc_in_recipe SET display = ?"), {QVariant{true}}},
         {QString("     UPDATE misc_in_recipe SET deleted = ?"), {QVariant{false}}},
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN name                %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN display             %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN deleted             %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN quantity            %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN unit                %1").arg(db.getDbNativeTypeName<QString>())}, // Enums are stored as strings
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN stage               %1").arg(db.getDbNativeTypeName<QString>())}, // Enums are stored as strings
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN step                %1").arg(db.getDbNativeTypeName<int    >())},
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN add_at_time_mins    %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN add_at_gravity_sg   %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN add_at_acidity_ph   %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN duration_mins       %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN attenuation_pct     %1").arg(db.getDbNativeTypeName<double >())}, // NB: Extra column for yeast_in_recipe
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN times_cultured      %1").arg(db.getDbNativeTypeName<int    >())}, // NB: Extra column for yeast_in_recipe
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN cell_count_billions %1").arg(db.getDbNativeTypeName<int    >())}, // NB: Extra column for yeast_in_recipe
         {QString("     UPDATE yeast_in_recipe SET display = ?"), {QVariant{true}}},
         {QString("     UPDATE yeast_in_recipe SET deleted = ?"), {QVariant{false}}},
         {QString("ALTER TABLE salt_in_recipe ADD COLUMN name              %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE salt_in_recipe ADD COLUMN display           %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE salt_in_recipe ADD COLUMN deleted           %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE salt_in_recipe ADD COLUMN quantity          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE salt_in_recipe ADD COLUMN unit              %1").arg(db.getDbNativeTypeName<QString>())}, // Enums are stored as strings
         {QString("ALTER TABLE salt_in_recipe ADD COLUMN when_to_add       %1").arg(db.getDbNativeTypeName<QString>())}, // Enums are stored as strings
         {QString("     UPDATE salt_in_recipe SET display = ?"), {QVariant{true}}},
         {QString("     UPDATE salt_in_recipe SET deleted = ?"), {QVariant{false}}},
         {QString("ALTER TABLE water_in_recipe ADD COLUMN name              %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE water_in_recipe ADD COLUMN display           %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE water_in_recipe ADD COLUMN deleted           %1").arg(db.getDbNativeTypeName<bool   >())},
         {QString("ALTER TABLE water_in_recipe ADD COLUMN volume_l          %1").arg(db.getDbNativeTypeName<double >())},
         {QString("     UPDATE water_in_recipe SET display = ?"), {QVariant{true}}},
         {QString("     UPDATE water_in_recipe SET deleted = ?"), {QVariant{false}}},

         //
         // Bring the amounts across from the hop and fermentable tables.  At the outset, all amounts are going to be
         // weights, because the previous schemas did not support volumes for hop or fermentable additions.
         //
         // Although we mostly try to avoid it, we are using non-standard UPDATE FROM syntax here (see
         // https://www.sqlite.org/lang_update.html#update_from).  Fortunately, SQLite follows PostgreSQL for this, so
         // the same query should work on both databases.
         //
         // (See Measurement::Units::unitStringMapping for mapping of "kilograms" to Measurement::Units::kilograms etc.)
         //
         // It's not strictly needed, but we'll give obvious ("Addition of...") names to the hop/fermentable/etc
         // additions at the same time because it makes the DB easier to browse.  I guess in a perfect world we should
         // translate these but, for now at least, the name of the addition object (ie the RecipeAdditionHop etc object)
         // is not shown in the UI, so it's not a big deal that there's an English name in the DB.
         //
         {QString("UPDATE hop_in_recipe "
                  "SET quantity = h.amount, "
                      "unit = 'kilograms', "
                      "name = 'Addition of ' || h.name "
                  "FROM ("
                     "SELECT id, "
                            "name, "
                            "amount "
                     "FROM hop"
                  ") AS h "
                  "WHERE hop_in_recipe.hop_id = h.id")},
         {QString("UPDATE fermentable_in_recipe "
                  "SET quantity = f.amount, "
                      "unit = 'kilograms', "
                      "name = 'Addition of ' || f.name "
                  "FROM ("
                     "SELECT id, "
                            "name, "
                            "amount "
                     "FROM fermentable"
                  ") AS f "
                  "WHERE fermentable_in_recipe.fermentable_id = f.id")},
         //
         // Now do the same for misc and yeast tables.  Here, the existing schema _does_ support weight and volume, so
         // we have to account for that.
         //
         // We also bring across yeast.times_cultured to yeast_in_recipe.times_cultured, as that's where it now lives.
         //
         // TBD: How do "quanta" (ie number of packets) of yeast get stored in DB?
         //
         {QString("UPDATE misc_in_recipe "
                  "SET quantity = m.amount, "
                      "unit = m.unit, "
                      "name = 'Addition of ' || m.name "
                  "FROM ("
                     "SELECT id, "
                            "name, "
                            "amount, "
                            "CASE WHEN amount_is_weight THEN 'kilograms' ELSE 'liters' END AS unit "
                     "FROM misc"
                  ") AS m "
                  "WHERE misc_in_recipe.misc_id = m.id")},
         {QString("UPDATE yeast_in_recipe "
                  "SET quantity = y.amount, "
                      "unit = y.unit, "
                      "name = 'Addition of ' || y.name, "
                      "times_cultured = y.times_cultured "
                  "FROM ("
                     "SELECT id, "
                            "name, "
                            "amount, "
                            "CASE WHEN amount_is_weight THEN 'kilograms' ELSE 'liters' END AS unit, "
                            "times_cultured "
                     "FROM yeast"
                  ") AS y "
                  "WHERE yeast_in_recipe.yeast_id = y.id")},
         //
         // Salt is similar to misc and yeast, except we have the possibility of "WhenToAdd == Never" (addTo == 0) which
         // means don't add the salt at all(!)
         //
         // It's convenient to bring the WhenToAdd property across at the same time as the quantity.  It's stored
         // numerically in the salt.addTo column:
         //    0 == Never  == Do not add at all
         //    1 == Mash   == Add at start of mash
         //    2 == Sparge == Add to sparge water (at end of mash)
         //    3 == Ratio  == Add at mash and sparge, pro rata to the amounts of water (I think!)
         //    4 == Equal  == Add at mash and sparge, equal amounts (I think!)
         //
         // We skip the "Never" value (see below) and store in when_to_add as a string.
         //
         {QString("UPDATE salt_in_recipe "
                  "SET quantity    = s.amount, "
                      "unit        = s.unit, "
                      "name = 'Addition of ' || s.name, "
                      "when_to_add = s.when_to_add "
                  "FROM ("
                     "SELECT id, "
                            "name, "
                            "amount, "
                            "addTo, "
                            "CASE "
                               "WHEN amount_is_weight THEN 'kilograms' "
                               "ELSE 'liters' "
                            "END AS unit, "
                            "CASE "
                               "WHEN addTo = 1 THEN 'Mash'   "
                               "WHEN addTo = 2 THEN 'Sparge' "
                               "WHEN addTo = 3 THEN 'Ratio'  "
                               "WHEN addTo = 4 THEN 'Equal'  "
                            "END AS when_to_add "
                     "FROM salt"
                  ") AS s "
                  "WHERE salt_in_recipe.salt_id = s.id "
                  "AND s.addTo != 0")},
         //
         // Now we have to do something with the salts marked as "do not add".  Since salt is not mentioned in either
         // BeerXML or BeerJSON, we don't have a lot of guidance here.  AFAICT the "Never" value was just a convenience
         // in the UI for when you created a salt addition but hadn't yet set all its properties.  I _think_ we could
         // safely just delete Salts with addTo == 0.  However, rather than risk losing data, we will instead mark them
         // as deleted.  We have to set some valid value for when_to_add, so we arbitrarily choose "Equal", but make
         // clear in the Name that original value was "Never".
         //
         {QString("UPDATE salt_in_recipe "
                  "SET quantity    = s.amount, "
                      "unit        = s.unit, "
                      "name = 'Deleted addition of \"Never add\" ' || s.name, "
                      "display = ?, "
                      "deleted = ?, "
                      "when_to_add = 'Equal' "
                  "FROM ("
                     "SELECT id, "
                            "name, "
                            "amount, "
                            "addTo, "
                            "CASE "
                               "WHEN amount_is_weight THEN 'kilograms' "
                               "ELSE 'liters' "
                            "END AS unit "
                     "FROM salt"
                  ") AS s "
                  "WHERE salt_in_recipe.salt_id = s.id "
                  "AND s.addTo = 0"), {QVariant{false}, QVariant{true}}},
         //
         // For water both the source and target are volume in liters
         //
         {QString("UPDATE water_in_recipe "
                  "SET volume_l = w.amount, "
                      "name = 'Use of ' || w.name "
                  "FROM ("
                     "SELECT id, "
                            "name, "
                            "amount "
                     "FROM water"
                  ") AS w "
                  "WHERE water_in_recipe.water_id = w.id")},
         //
         // Now we brought the amounts across, we can drop them on the hop, fermentable, misc, yeast, salt and water
         // tables.
         //
         // NB: Do NOT drop the amount_is_weight columns yet!  We need them below to update inventory.
         //
         // Technically we are losing some data here, because we lose the amount field for "parent" hops/fermentables
         // (ie those rows that do not correspond to "use of hop/fermentable in a recipe".  However, this is meaningless
         // data, which is why it isn't in the new schema, and the user has a backup of the old DB, so it should be OK.
         // (Note that inventory amounts are stored in different tables - hop_in_inventory, fermentable_in_inventory.)
         //
         {QString("ALTER TABLE hop         DROP COLUMN amount")},
         {QString("ALTER TABLE fermentable DROP COLUMN amount")},
         {QString("ALTER TABLE misc        DROP COLUMN amount")},
         {QString("ALTER TABLE salt        DROP COLUMN amount")},
         {QString("ALTER TABLE yeast       DROP COLUMN amount")},
         {QString("ALTER TABLE water       DROP COLUMN amount")},
         // Also drop the other column on yeast that we brought across
         {QString("ALTER TABLE yeast       DROP COLUMN times_cultured")},
         //
         // Bring the addition times across from the hop and misc tables.  Do this before setting stage etc, as it's
         // similar to the queries we've just done.
         //
         {QString("UPDATE hop_in_recipe "
                  "SET add_at_time_mins = h.time "
                  "FROM ("
                     "SELECT id, "
                            "time "
                     "FROM hop"
                  ") AS h "
                  "WHERE hop_in_recipe.hop_id = h.id")},
         {QString("UPDATE misc_in_recipe "
                  "SET add_at_time_mins = m.time "
                  "FROM ("
                     "SELECT id, "
                            "time "
                     "FROM misc"
                  ") AS m "
                  "WHERE misc_in_recipe.misc_id = m.id")},
         //
         // Existing data doesn't have an addition time for fermentable or yeast to 0 for both of them.  (Note that
         // salt_in_recipe and water_in_recipe do not have the add_at_time_mins column.)
         //
         {QString("UPDATE fermentable_in_recipe "
                  "SET add_at_time_mins = 0.0 ")},
         {QString("UPDATE yeast_in_recipe "
                  "SET add_at_time_mins = 0.0 ")},
         //
         // And, as above, drop the time column on the hop and misc tables now we pulled the data across.
         //
         {QString("ALTER TABLE hop  DROP COLUMN time")},
         {QString("ALTER TABLE misc DROP COLUMN time")},
         //
         // NB: No addition times or stages etc for water uses (as this is handled in mash steps etc).
         //
         // We need to map from old Hop::Use {Mash, First_Wort, Boil, Aroma, Dry_Hop} to new RecipeAddition::Stage
         // {Mash, Boil, Fermentation, Packaging}.  NB: The equivalent logic is also in RecipeAdditionHop::use() and
         // RecipeAdditionHop::setUse().
         //
         // Hop::Use::Mash -> RecipeAddition::Stage::Mash
         //
         {QString("UPDATE hop_in_recipe "
                  "SET stage = 'add_to_mash' "
                  "WHERE hop_id IN ("
                     "SELECT id "
                     "FROM hop "
                     "WHERE lower(hop.use) = 'mash'"
                  ")")},
         //
         // Hop::Use::First_Wort -> RecipeAddition::Stage::Boil + RecipeAddition::step = 1 (because we made sure above
         // that every boil has a pre-boil step
         //
         {QString("UPDATE hop_in_recipe "
                  "SET stage = 'add_to_boil', "
                      "step  = 1 "
                  "WHERE hop_id IN ("
                     "SELECT id "
                     "FROM hop "
                     "WHERE lower(hop.use) = 'first wort'"
                  ")")},
         //
         // Hop::Use::Boil -> RecipeAddition::Stage::Boil + RecipeAddition::step = 2 (because we made sure above that
         // every boil has a "boil proper" step
         //
         {QString("UPDATE hop_in_recipe "
                  "SET stage = 'add_to_boil', "
                      "step  = 2 "
                  "WHERE hop_id IN ("
                     "SELECT id "
                     "FROM hop "
                     "WHERE lower(hop.use) = 'boil'"
                  ")")},
         //
         // Hop::Use::Aroma -> RecipeAddition::Stage::Boil + RecipeAddition::step = 3 (because we made sure above that
         // every boil has a post-boil step
         //
         {QString("UPDATE hop_in_recipe "
                  "SET stage = 'add_to_boil', "
                      "step  = 3 "
                  "WHERE hop_id IN ("
                     "SELECT id "
                     "FROM hop "
                     "WHERE lower(hop.use) = 'aroma'"
                  ")")},
         //
         // Hop::Use::Dry_Hop -> RecipeAddition::Stage::Fermentation
         //
         {QString("UPDATE hop_in_recipe "
                  "SET stage = 'add_to_fermentation' "
                  "WHERE hop_id IN ("
                     "SELECT id "
                     "FROM hop "
                     "WHERE lower(hop.use) = 'dry hop'"
                  ")")},
         //
         // Misc is similar to Hop, except that the old Misc::Use values are {Mash, Boil, Primary, Secondary, Bottling}.
         // Again, parallel logic is in RecipeAdditionMisc::use() and RecipeAdditionMisc::setUse().
         //
         //
         // Misc::Use::Mash -> RecipeAddition::Stage::Mash
         //
         {QString("UPDATE misc_in_recipe "
                  "SET stage = 'add_to_mash' "
                  "WHERE misc_id IN ("
                     "SELECT id "
                     "FROM misc "
                     "WHERE lower(misc.use) = 'mash'"
                  ")")},
         //
         // Misc::Use::Boil -> RecipeAddition::Stage::Boil + RecipeAddition::step = 2 (because we made sure above that
         // every boil has a "boil proper" step
         //
         {QString("UPDATE misc_in_recipe "
                  "SET stage = 'add_to_boil', "
                      "step  = 2 "
                  "WHERE misc_id IN ("
                     "SELECT id "
                     "FROM misc "
                     "WHERE lower(misc.use) = 'boil'"
                  ")")},
         //
         // Misc::Use::Primary, Misc::Use::Secondary -> RecipeAddition::Stage::Fermentation
         //
         // TBD: Should we create two fermentation steps?
         //
         {QString("UPDATE misc_in_recipe "
                  "SET stage = 'add_to_fermentation' "
                  "WHERE misc_id IN ("
                     "SELECT id "
                     "FROM misc "
                     "WHERE lower(misc.use) = 'primary' "
                        "OR lower(misc.use) = 'secondary' "
                  ")")},
         //
         // Misc::Use::Bottling -> RecipeAddition::Stage::Packaging
         //
         {QString("UPDATE misc_in_recipe "
                  "SET stage = 'add_to_package' "
                  "WHERE misc_id IN ("
                     "SELECT id "
                     "FROM misc "
                     "WHERE lower(misc.use) = 'bottling'"
                  ")")},
         //
         // Now we pulled the info from the hop.use column into the hop_in_recipe table, we can drop the column.  Same
         // goes for misc.use into misc_in_recipe.
         //
         {QString("ALTER TABLE hop  DROP COLUMN use")},
         {QString("ALTER TABLE misc DROP COLUMN use")},
         //
         // Fermentable additions are a bit simpler.  They are either "is_mashed" or "add_after_boil" or neither.
         // (Obviously doesn't make sense to be both!)  In the case of neither (ie not mashed and not added after boil,
         // we assume added at the start of the boil).
         //
         // NOTE: For historical reasons, there are a lot of places in the database where a Boolean value could be
         //       stored as "true" / "false" rather than 1 / 0 (depending on the exact version of the software that a
         //       particular field was written with).  According to https://sqlite.org/datatype3.html:
         //
         //          SQLite does not have a separate Boolean storage class. Instead, Boolean values are stored as
         //          integers 0 (false) and 1 (true).
         //
         //          SQLite recognizes the keywords "TRUE" and "FALSE", as of version 3.23.0 (2018-04-02) but those
         //          keywords are really just alternative spellings for the integer literals 1 and 0 respectively.
         //
         //       So it should be OK to ignore this difference and trust SQLite to "do the right thing" when we have a
         //       Boolean value in a WHERE clause.
         //
         //       Note that we start by setting _everything_ to be added to the mash, then overwrite the boil cases
         //       afterwards.  This guarantees that every entry in fermentable_in_recipe has stage set -- even if there
         //       are odd null values in the is_mashed and/or add_after_boil columns of the fermentable table.
         //
         {QString("UPDATE fermentable_in_recipe "
                  "SET stage = 'add_to_mash' ")},
         {QString("UPDATE fermentable_in_recipe "
                  "SET stage = 'add_to_boil', "
                      "step  = 1 "
                  "WHERE fermentable_id IN ("
                     "SELECT id "
                     "FROM fermentable "
                     "WHERE is_mashed = ? "
                     "AND add_after_boil = ?"
                  ")"), {QVariant{false}, QVariant{false}}},
         {QString("UPDATE fermentable_in_recipe "
                  "SET stage = 'add_to_boil', "
                      "step  = 3 "
                  "WHERE fermentable_id IN ("
                     "SELECT id "
                     "FROM fermentable "
                     "WHERE add_after_boil = ?"
                  ")"), {QVariant{true}}},
         //
         // We can drop the is_mashed and add_after_boil columns on fermentable as we just pulled the information from
         // them into the fermentable_in_recipe table.
         //
         {QString("ALTER TABLE fermentable DROP COLUMN is_mashed")},
         {QString("ALTER TABLE fermentable DROP COLUMN add_after_boil")},
         //
         // Yeast additions are either add_to_secondary or not (ie add to primary).  The BeerXML specifications explain
         // that add_to_secondary is a "flag denoting that this yeast was added for a secondary (or later) fermentation
         // as opposed to the primary fermentation.  Useful if one uses two or more yeast strains for a single brew (eg:
         // Lambic).  Default value is FALSE".
         //
         // In BeerJSON, the TimingType of an addition includes the "step" field, which is "used to indicate what step
         // this ingredient timing addition is referencing. EG A value of 2 for add_to_fermentation would mean to add
         // during the second fermentation step".
         //
         // Again, we start by setting _everything_ to be add-to-primary and then overwrite the add-to-secondary cases
         // afterwards, as this covers any null data in the add_to_secondary column of the yeast table.
         //
         {QString("UPDATE yeast_in_recipe "
                  "SET stage = 'add_to_fermentation', "
                      "step = 1 ")},
         {QString("UPDATE yeast_in_recipe "
                  "SET stage = 'add_to_fermentation', "
                      "step = 2 "
                  "WHERE yeast_id IN ("
                     "SELECT id "
                     "FROM yeast "
                     "WHERE add_to_secondary = ?"
                  ")"), {QVariant{true}}},
         //
         // We can drop the add_to_secondary column on yeast now that we have transferred the information from it across
         // to yeast_in_recipe.
         //
         {QString("ALTER TABLE yeast DROP COLUMN add_to_secondary")},
         //
         // For "child" yeast records, attenuation percent moves from being a Yeast property to a RecipeAdditionYeast
         // one.
         //
         {QString("UPDATE yeast_in_recipe "
                  "SET attenuation_pct = y.attenuation "
                  "FROM ("
                     "SELECT id, "
                            "attenuation "
                     "FROM yeast"
                  ") AS y "
                  "WHERE yeast_in_recipe.yeast_id = y.id")},
         // Now we moved the attenuation column across, we can drop it
         {QString("ALTER TABLE yeast DROP COLUMN attenuation")},

         //
         // Entries in hop_in_recipe will still be pointing to the "child" hop.  We need to point to the parent one.
         // Same for fermentable_in_recipe, misc_in_recipe, yeast_in_recipe and water_in_recipe.
         //
         {QString("UPDATE hop_in_recipe "
                  "SET hop_id = hc.parent_id "
                  "FROM ("
                     "SELECT parent_id, "
                            "child_id "
                     "FROM hop_children"
                  ") AS hc "
                  "WHERE hop_in_recipe.hop_id = hc.child_id")},
         {QString("UPDATE fermentable_in_recipe "
                  "SET fermentable_id = fc.parent_id "
                  "FROM ("
                     "SELECT parent_id, "
                            "child_id "
                     "FROM fermentable_children"
                  ") AS fc "
                  "WHERE fermentable_in_recipe.fermentable_id = fc.child_id")},
         {QString("UPDATE misc_in_recipe "
                  "SET misc_id = mc.parent_id "
                  "FROM ("
                     "SELECT parent_id, "
                            "child_id "
                     "FROM misc_children"
                  ") AS mc "
                  "WHERE misc_in_recipe.misc_id = mc.child_id")},
         {QString("UPDATE yeast_in_recipe "
                  "SET yeast_id = yc.parent_id "
                  "FROM ("
                     "SELECT parent_id, "
                            "child_id "
                     "FROM yeast_children"
                  ") AS yc "
                  "WHERE yeast_in_recipe.yeast_id = yc.child_id")},
         {QString("UPDATE water_in_recipe "
                  "SET water_id = wc.parent_id "
                  "FROM ("
                     "SELECT parent_id, "
                            "child_id "
                     "FROM water_children"
                  ") AS wc "
                  "WHERE water_in_recipe.water_id = wc.child_id")},
         //
         // Now we can mark the child hops, fermentables, miscs, yeasts, waters as deleted
         //
         {QString("UPDATE hop "
                  "SET deleted = ?, "
                      "display = ? "
                  "WHERE hop.id IN (SELECT child_id FROM hop_children)"), {QVariant{true}, QVariant{false}}},
         {QString("UPDATE fermentable "
                  "SET deleted = ?, "
                      "display = ? "
                  "WHERE fermentable.id IN (SELECT child_id FROM fermentable_children)"), {QVariant{true}, QVariant{false}}},
         {QString("UPDATE misc "
                  "SET deleted = ?, "
                      "display = ? "
                  "WHERE misc.id IN (SELECT child_id FROM misc_children)"), {QVariant{true}, QVariant{false}}},
         {QString("UPDATE yeast "
                  "SET deleted = ?, "
                      "display = ? "
                  "WHERE yeast.id IN (SELECT child_id FROM yeast_children)"), {QVariant{true}, QVariant{false}}},
         {QString("UPDATE water "
                  "SET deleted = ?, "
                      "display = ? "
                  "WHERE water.id IN (SELECT child_id FROM water_children)"), {QVariant{true}, QVariant{false}}},
         //
         // So we don't need the hop_children, fermentable_children, misc_children, yeast_children, water_children
         // tables any more.
         //
         {QString("DROP TABLE         hop_children")},
         {QString("DROP TABLE fermentable_children")},
         {QString("DROP TABLE        misc_children")},
         {QString("DROP TABLE       yeast_children")},
         {QString("DROP TABLE       water_children")},

         //
         // Whilst we're here, there are some unused columns on hop, and various other tables, that we should get rid
         // of.  These were added a long time ago for a feature that was dropped (see
         // https://github.com/Brewtarget/brewtarget/issues/557) so safe to delete.
         //
         // Don't forget we renamed mashstep to mash_step above!
         //
         {QString("ALTER TABLE hop         DROP COLUMN display_unit")},
         {QString("ALTER TABLE hop         DROP COLUMN display_scale")},
         {QString("ALTER TABLE fermentable DROP COLUMN display_unit")},
         {QString("ALTER TABLE fermentable DROP COLUMN display_scale")},
         {QString("ALTER TABLE mash_step   DROP COLUMN display_unit")},
         {QString("ALTER TABLE mash_step   DROP COLUMN display_scale")},
         {QString("ALTER TABLE mash_step   DROP COLUMN display_temp_unit")},
         {QString("ALTER TABLE misc        DROP COLUMN display_unit")},
         {QString("ALTER TABLE misc        DROP COLUMN display_scale")},
         {QString("ALTER TABLE yeast       DROP COLUMN display_unit")},
         {QString("ALTER TABLE yeast       DROP COLUMN display_scale")},
         //
         // The salt table has a column misc_id that is a foreign key to the misc table.  AFAIK this is currently
         // unused.  It's a bit of a palava to drop a foreign key column, as you have to make a new table and copy all
         // the data over etc, then drop and rename tables.  For the moment, we'll leave it alone as it seems to do no
         // harm.
         //
         //
         // Now we sort out inventory.  We move the hop ID and by-volume/by-mass info from the hop table to the
         // inventory table.  Same thing for fermentables, misc and, to some extent, yeast.
         //
         // NB: Inventory table for salt is brand new -- ie there never used to be one -- and gets created below just
         //     after we fix up the foreign keys on the other inventory tables.
         //
         // NB: No inventory for water!
         //
         {QString("ALTER TABLE         hop_in_inventory RENAME COLUMN amount TO quantity")},
         {QString("ALTER TABLE fermentable_in_inventory RENAME COLUMN amount TO quantity")},
         {QString("ALTER TABLE        misc_in_inventory RENAME COLUMN amount TO quantity")},
         {QString("ALTER TABLE       yeast_in_inventory RENAME COLUMN quanta TO quantity")},
         {QString("ALTER TABLE         hop_in_inventory ADD COLUMN         hop_id %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE fermentable_in_inventory ADD COLUMN fermentable_id %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE        misc_in_inventory ADD COLUMN        misc_id %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE       yeast_in_inventory ADD COLUMN       yeast_id %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE         hop_in_inventory ADD COLUMN unit   %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentable_in_inventory ADD COLUMN unit   %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        misc_in_inventory ADD COLUMN unit   %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE       yeast_in_inventory ADD COLUMN unit   %1").arg(db.getDbNativeTypeName<QString>())},
         //
         // For historical reasons, some users have some duff entries in the xxx_in_inventory tables.  It's worth
         // cleaning them up here.  Note that empirical testing shows the "WHERE inventory_id IS NOT NULL" bit is needed
         // here.
         //
         {QString("DELETE FROM         hop_in_inventory WHERE id NOT IN (SELECT inventory_id FROM         hop WHERE inventory_id IS NOT NULL)")},
         {QString("DELETE FROM fermentable_in_inventory WHERE id NOT IN (SELECT inventory_id FROM fermentable WHERE inventory_id IS NOT NULL)")},
         {QString("DELETE FROM        misc_in_inventory WHERE id NOT IN (SELECT inventory_id FROM        misc WHERE inventory_id IS NOT NULL)")},
         {QString("DELETE FROM       yeast_in_inventory WHERE id NOT IN (SELECT inventory_id FROM       yeast WHERE inventory_id IS NOT NULL)")},
         //
         // At this point, all hop and fermentable amounts will be weights, because prior versions of the DB did not
         // support measuring them by volume.
         //
         // There is a bit of a gotcha waiting for us here.  In the old schema, where each hop refers to a
         // hop_in_inventory row, there can and will be multiple hops sharing the same inventory row.  In the new
         // schema, where each hop_in_inventory row refers to a hop, different hops cannot share an inventory.  (This is
         // all by design, as we ultimately want to be able to manage multiple inventory entries per hop.  That way you
         // can separately track the Fuggles that you bought last year (and need to use up) from the ones you bought
         // last week (so you won't run out when you use up last year's).
         //
         // Although we have, by this point, deleted the "child" entries in hop that signified "use of hop in recipe"
         // (replacing them with entries in hop_in_recipe).  There can still be multiple entries for "the same" hop in
         // the hop table, all sharing the same hop_in_inventory row.  Specifically this is because of hops marked
         // deleted or not displayable.  The simple answer would be to ignore deleted and non-displayable hops.  But
         // this creates another problem because there can be inventory entries for hops that are only deleted.  And,
         // whilst we might have a natural instinct to just delete the hop_in_inventory rows that have no corresponding
         // displayable not-deleted hop, that feels wrong as we would be throwing data away that might one day be
         // needed (eg if someone wants to undelete a hop that they deleted in error).
         //
         // So, we do something "clever".  For the "update hop_in_inventory rows to point at hop rows" query, we feed it
         // the list of hops in a sort of reverse order, specifically such that the deleted and non-displayable ones
         // occur before the others.  Thus, where there are multiple hop rows pointing to the same hop_in_inventory row,
         // the latter will get updated multiple times and, if there is a corresponding displayable non-deleted hop,
         // that will be the last one that the hop_in_inventory row is updated to point to, so it will "win" over the
         // others.  Despite sounding a bit complicated, it's makes the SQL simpler than a lot of other approaches!
         //
         // It _should_ be the case that there is at most one displayable non-deleted hop per row of hop_in_inventory.
         // However, just in case this is ever not true, we go a bit further and say that, after ordering hops so that
         // all the deleted and non-displayable ones are parsed first, the remaining ones are put in reverse ID order,
         // which means the oldest entries (with the smallest IDs) get processed last and are most likely to "win" in
         // conflicts.  At the moment at least, it seems the most reasonable tie-breaker.
         //
         // Of course, all the above applies, mutatis mutandis, to fermentables, miscs, and yeasts as well.
         //
         {QString("UPDATE hop_in_inventory "
                  "SET hop_id = h.id, "
                      "unit = 'kilograms' "
                  "FROM ("
                     "SELECT id, "
                            "inventory_id "
                     "FROM hop "
                     "ORDER BY NOT deleted, display, id DESC "
                  ") AS h "
                  "WHERE hop_in_inventory.id = h.inventory_id")},
         {QString("UPDATE fermentable_in_inventory "
                  "SET fermentable_id = f.id, "
                      "unit = 'kilograms' "
                  "FROM ("
                     "SELECT id, "
                            "inventory_id "
                     "FROM fermentable "
                     "ORDER BY NOT deleted, display, id DESC "
                  ") AS f "
                  "WHERE fermentable_in_inventory.id = f.inventory_id ")},
         // For misc, we need to support both weights and volumes.
         {QString("UPDATE misc_in_inventory "
                  "SET misc_id = m.id, "
                      "unit = m.unit "
                  "FROM ("
                     "SELECT id, "
                            "inventory_id, "
                            "CASE WHEN amount_is_weight THEN 'kilograms' ELSE 'liters' END AS unit "
                     "FROM misc "
                     "ORDER BY NOT deleted, display, id DESC "
                  ") AS m "
                  "WHERE misc_in_inventory.id = m.inventory_id")},
         // HOWEVER, for inventory purposes, yeast is actually stored as "number of packets" (aka quanta in various old
         // bits of the code).
         {QString("UPDATE yeast_in_inventory "
                  "SET yeast_id = y.id, "
                      "unit = 'number_of' "
                  "FROM ("
                     "SELECT id, "
                            "inventory_id "
                     "FROM yeast "
                     "ORDER BY NOT deleted, display, id DESC "
                  ") AS y "
                  "WHERE yeast_in_inventory.id = y.inventory_id")},
         // Now we transferred info across, we don't need the inventory_id column on hop or fermentable
         {QString("ALTER TABLE hop         DROP COLUMN inventory_id")},
         {QString("ALTER TABLE fermentable DROP COLUMN inventory_id")},
         {QString("ALTER TABLE misc        DROP COLUMN inventory_id")},
         {QString("ALTER TABLE yeast       DROP COLUMN inventory_id")},
         // And we're finally done with the amount_is_weight columns
         {QString("ALTER TABLE misc        DROP COLUMN amount_is_weight")},
         {QString("ALTER TABLE yeast       DROP COLUMN amount_is_weight")},
         //
         // We would like hop_in_inventory.hop_id to be a foreign key to hop.id.  SQLite only lets you create foreign
         // key constraints at the time that you create the table (or add a new column), so this is a bit of a palaver.
         //
         {QString("CREATE TABLE tmp_hop_in_inventory ( "
                    "id        %1, "
                    "hop_id    %2, "
                    "quantity  %3, "
                    "unit      %4, "
                    "FOREIGN KEY(hop_id)   REFERENCES hop(id)"
                 ");").arg(db.getDbNativePrimaryKeyDeclaration(),
                           db.getDbNativeTypeName<int    >(),
                           db.getDbNativeTypeName<double >(),
                           db.getDbNativeTypeName<QString>())},
         {QString("INSERT INTO tmp_hop_in_inventory (id, hop_id, quantity, unit) "
                  "SELECT id, hop_id, quantity, unit "
                  "FROM hop_in_inventory")},
         {QString("DROP TABLE hop_in_inventory")},
         {QString("ALTER TABLE tmp_hop_in_inventory "
                  "RENAME TO hop_in_inventory")},
         // Same palava for fermentable_in_inventory.fermentable_id to be a foreign key to fermentable.id
         {QString("CREATE TABLE tmp_fermentable_in_inventory ( "
                    "id             %1, "
                    "fermentable_id %2, "
                    "quantity       %3, "
                    "unit           %4, "
                    "FOREIGN KEY(fermentable_id)   REFERENCES fermentable(id)"
                 ");").arg(db.getDbNativePrimaryKeyDeclaration(),
                           db.getDbNativeTypeName<int    >(),
                           db.getDbNativeTypeName<double >(),
                           db.getDbNativeTypeName<QString>())},
         {QString("INSERT INTO tmp_fermentable_in_inventory (id, fermentable_id, quantity, unit) "
                  "SELECT id, fermentable_id, quantity, unit "
                  "FROM fermentable_in_inventory")},
         {QString("DROP TABLE fermentable_in_inventory")},
         {QString("ALTER TABLE tmp_fermentable_in_inventory "
                  "RENAME TO fermentable_in_inventory")},
         // Same palava for misc_in_inventory.misc_id to be a foreign key to misc.id
         {QString("CREATE TABLE tmp_misc_in_inventory ( "
                    "id             %1, "
                    "misc_id %2, "
                    "quantity       %3, "
                    "unit           %4, "
                    "FOREIGN KEY(misc_id)   REFERENCES misc(id)"
                 ");").arg(db.getDbNativePrimaryKeyDeclaration(),
                           db.getDbNativeTypeName<int    >(),
                           db.getDbNativeTypeName<double >(),
                           db.getDbNativeTypeName<QString>())},
         {QString("INSERT INTO tmp_misc_in_inventory (id, misc_id, quantity, unit) "
                  "SELECT id, misc_id, quantity, unit "
                  "FROM misc_in_inventory")},
         {QString("DROP TABLE misc_in_inventory")},
         {QString("ALTER TABLE tmp_misc_in_inventory "
                  "RENAME TO misc_in_inventory")},
         // Same palava for yeast_in_inventory.yeast_id to be a foreign key to yeast.id
         {QString("CREATE TABLE tmp_yeast_in_inventory ( "
                    "id             %1, "
                    "yeast_id %2, "
                    "quantity       %3, "
                    "unit           %4, "
                    "FOREIGN KEY(yeast_id)   REFERENCES yeast(id)"
                 ");").arg(db.getDbNativePrimaryKeyDeclaration(),
                           db.getDbNativeTypeName<int    >(),
                           db.getDbNativeTypeName<double >(),
                           db.getDbNativeTypeName<QString>())},
         {QString("INSERT INTO tmp_yeast_in_inventory (id, yeast_id, quantity, unit) "
                  "SELECT id, yeast_id, quantity, unit "
                  "FROM yeast_in_inventory")},
         {QString("DROP TABLE yeast_in_inventory")},
         {QString("ALTER TABLE tmp_yeast_in_inventory "
                  "RENAME TO yeast_in_inventory")},
         // Note that there isn't yet a salt_in_inventory table so we don't have to change it -- just create it!
         {QString("CREATE TABLE salt_in_inventory ( "
                    "id        %1, "
                    "salt_id   %2, "
                    "quantity  %3, "
                    "unit      %4, "
                    "FOREIGN KEY(salt_id)   REFERENCES salt(id)"
                 ");").arg(db.getDbNativePrimaryKeyDeclaration(),
                           db.getDbNativeTypeName<int    >(),
                           db.getDbNativeTypeName<double >(),
                           db.getDbNativeTypeName<QString>())},
         //
         // As part of removing code duplication in the model classes, we introduced FolderBase (subsequently renamed to
         // FolderPropertyBase) for classes that live in folders, and removed the folder attribute from BrewNote.  (A
         // BrewNote belongs to a Recipe.  The Recipe has a folder, but it does not make sense for the BrewNote to have
         // its own folder.)
         //
         {QString("ALTER TABLE brewnote DROP COLUMN folder")},
         //
         // Finally, since we're doing a big update and a bit of a clean up, it is time to drop tables that have not
         // been used for a long time and are not mentioned anywhere else in the current code base.
         //
         {QString("DROP TABLE bt_equipment")},
         {QString("DROP TABLE bt_fermentable")},
         {QString("DROP TABLE bt_hop")},
         {QString("DROP TABLE bt_misc")},
         {QString("DROP TABLE bt_style")},
         {QString("DROP TABLE bt_water")},
         {QString("DROP TABLE bt_yeast")},
         {QString("DROP TABLE recipe_children")},
         //
         // Finally finally, we update the "settings" table to drop columns we no longer use and support multiple files
         // for new "default content".
         //
         // It would be nice to rename the "version" column to "schema_version" but doing so would create a Catch-22
         // situation where, in order to know what the schema version column name is in the DB we're reading, we need to
         // know the contents of that same column.  It's solvable but the ugliness of doing so isn't worth the benefit
         // of having the better column name IMHO.
         //
         {QString("ALTER TABLE settings DROP COLUMN repopulatechildrenonnextstart")},
         {QString("ALTER TABLE settings  ADD COLUMN default_content_version %1").arg(db.getDbNativeTypeName<unsigned int>())},
         {QString("UPDATE settings SET default_content_version = 0")},
      };

      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief This is not actually a schema change, but rather data fixes that were missed from migrate_to_11 - mostly
    *        things where we should have been less case-sensitive.
    */
   bool migrate_to_12([[maybe_unused]] Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> const migrationQueries{
         {QString("UPDATE hop SET htype = 'aroma/bittering' WHERE lower(htype) = 'both'"     )},
         {QString("UPDATE fermentable SET ftype = 'dry extract' WHERE lower(ftype) = 'dry extract'")},
         {QString("UPDATE fermentable SET ftype = 'dry extract' WHERE lower(ftype) = 'dryextract'" )},
         {QString("UPDATE fermentable SET ftype = 'other'       WHERE lower(ftype) = 'adjunct'"    )},
         {QString("UPDATE misc SET mtype = 'water agent' WHERE lower(mtype) = 'water agent'")},
         {QString("UPDATE misc SET mtype = 'water agent' WHERE lower(mtype) = 'wateragent'" )},
         {QString("UPDATE yeast SET ytype = 'other'     WHERE lower(ytype) = 'wheat'    ")},
         {QString("UPDATE yeast SET flocculation = 'very high' WHERE lower(flocculation) = 'very high'")},
         {QString("UPDATE yeast SET flocculation = 'very high' WHERE lower(flocculation) = 'veryhigh'" )},
         {QString("UPDATE style SET stype = 'beer'  WHERE lower(stype) = 'lager'")},
         {QString("UPDATE style SET stype = 'beer'  WHERE lower(stype) = 'ale'  ")},
         {QString("UPDATE style SET stype = 'beer'  WHERE lower(stype) = 'wheat'")},
         {QString("UPDATE style SET stype = 'other' WHERE lower(stype) = 'mixed'")},
         {QString("UPDATE mash_step SET mstype = 'sparge'         WHERE lower(mstype) = 'flysparge'  ")},
         {QString("UPDATE mash_step SET mstype = 'sparge'         WHERE lower(mstype) = 'fly sparge'  ")},
         {QString("UPDATE mash_step SET mstype = 'drain mash tun' WHERE lower(mstype) = 'batchsparge'")},
         {QString("UPDATE mash_step SET mstype = 'drain mash tun' WHERE lower(mstype) = 'batch sparge'")},
         {QString("UPDATE recipe SET type = 'partial mash' WHERE lower(type) = 'partial mash'")},
         {QString("UPDATE recipe SET type = 'partial mash' WHERE lower(type) = 'partialmash'")},
         {QString("UPDATE recipe SET type = 'all grain'    WHERE lower(type) = 'all grain'   ")},
         {QString("UPDATE recipe SET type = 'all grain'    WHERE lower(type) = 'allgrain'   ")},
      };
      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Small schema change to support measuring diameter of boil kettle for new IBU calculations.  Plus, some
    *        tidy-ups to Salt and Boil / BoilStep which we didn't get to before.
    */
   bool migrate_to_13([[maybe_unused]] Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> const migrationQueries{
         {QString("ALTER TABLE equipment  ADD COLUMN kettleInternalDiameter_cm %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE equipment  ADD COLUMN kettleOpeningDiameter_cm  %1").arg(db.getDbNativeTypeName<double>())},
         // The is_acid column is unnecessary as we know whether it's an acide from the stype column
         {QString("ALTER TABLE salt DROP COLUMN is_acid")},
         // The addTo column is not needed as it is now replaced by salt_in_recipe.when_to_add and the contents brought
         // over in migrate_to_11 above.  Same goes for amount_is_weight, which is replaced by salt_in_recipe.unit and
         // salt_in_inventory.unit.
         {QString("ALTER TABLE salt DROP COLUMN addTo")},
         {QString("ALTER TABLE salt DROP COLUMN amount_is_weight")},
         //
         // The boil.boil_time_mins column is, in reality the length of the boil proper, so it should have gone straight
         // to the relevant boil_step.  We correct that here and do away with the column on boil.
         //
         // Per the comment in model/Boil.h on minimumBoilTemperature_c, 81.0°C is the temperature above which we assume
         // a step is a boil.
         //
         {QString("UPDATE boil_step "
                  "SET step_time_mins = b.boil_time_mins "
                  "FROM ("
                     "SELECT id, "
                            "boil_time_mins "
                     "FROM boil"
                  ") AS b "
                  "WHERE boil_step.step_time_mins IS NULL "
                    "AND boil_step.start_temp_c >= 81.0 "
                    "AND boil_step.end_temp_c >= 81.0 "
                    "AND boil_step.boil_id = b.id ")},
         {QString("ALTER TABLE boil DROP COLUMN boil_time_mins")},
      };
      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Correct flouride to fluoride on water table
    *        Fix Instructions to be stored the same way as BrewNotes, RecipeAdditions etc
    */
   bool migrate_to_14([[maybe_unused]] Database & db, BtSqlQuery & q) {
      //
      // See below for why we create a new version of the instruction table here.  While we're at it, we make the
      // column names snake_case, and add units, to be more consistent with the rest of the DB schema.
      //
      // NOTE I am not convinced that has_timer, timer_value and completed columns are actually used
      //
      QString createNewInstructionsSql;
      QTextStream createNewInstructionsSqlStream(&createNewInstructionsSql);
      createNewInstructionsSqlStream <<
         "CREATE TABLE new_instruction ("
            "id"              " " << db.getDbNativePrimaryKeyDeclaration() << ", "
            "name"            " " << db.getDbNativeTypeName<QString>()     << ", "
            "display"         " " << db.getDbNativeTypeName<bool>()        << ", "
            "deleted"         " " << db.getDbNativeTypeName<bool>()        << ", "
            "recipe_id"       " " << db.getDbNativeTypeName<int>()         << ", "
            "step_number"     " " << db.getDbNativeTypeName<int>()         << ", "
            "directions"      " " << db.getDbNativeTypeName<QString>()     << ", "
            "has_timer"       " " << db.getDbNativeTypeName<bool>()        << ", "
            "timer_value"     " " << db.getDbNativeTypeName<QString>()     << ", "
            "completed"       " " << db.getDbNativeTypeName<bool>()        << ", "
            "interval_mins"   " " << db.getDbNativeTypeName<double>()      << ", "
            "FOREIGN KEY(recipe_id) REFERENCES recipe(id) "
         ");";

      QVector<QueryAndParameters> const migrationQueries{
         //
         // This is a naming error in BeerJSON that we copied-and-pasted into the code.  BeerJSON will get a fix at some
         // point -- see https://github.com/beerjson/beerjson/issues/214.  But we can fix our DB column name in the
         // meantime.
         //
         {QString("ALTER TABLE water RENAME COLUMN flouride_ppm TO fluoride_ppm")},
         //
         // The existence of the instruction_in_recipe table implies that Instruction objects can be shared between
         // multiple Recipe objects.  However, since they are only managed inside each Recipe, and are often
         // automatically generated, it doesn't make a whole lot of sense for an Instruction to have a separate
         // existence outside of Recipe.  So we try to make them more like BrewNotes here.
         //
         // At the risk of being overly cautious, we assume it is at least conceivable there could be some user
         // databases where instructions are shared between recipes (even though this should not happen).   To avoid any
         // potential data loss, we therefore allow for the possibility that we might need to create copies of existing
         // "shared" instructions (since, after the schema update it will be impossible for one instruction row to
         // related to more than one recipe row).  This being the case, it seems simpler to create a new table rather
         // than fill in the blanks on the existing one.
         //
         {createNewInstructionsSql},
         {QString("INSERT INTO new_instruction ( "
            "name       , "
            "display    , "
            "deleted    , "
            "recipe_id  , "
            "step_number, "
            "directions , "
            "has_timer  , "
            "timer_value, "
            "completed  , "
            "interval_mins "
          ") "
          "SELECT ii.name              , "
                 "ii.display           , "
                 "ii.deleted           , "
                 "jj.recipe_id         , "
                 "jj.instruction_number, "
                 "ii.directions        , "
                 "ii.hasTimer          , " // NB: hasTimer -> has_timer
                 "ii.timerValue        , " // NB: timerValue -> timer_value
                 "ii.completed         , "
                 "ii.interval "            // NB: interval -> interval_mins
          "FROM instruction AS ii, "
               "instruction_in_recipe AS jj "
          "WHERE jj.instruction_id = ii.id")},
         // Now we've copied all the data to the new table, we can safely throw the old tables away
         {QString("DROP TABLE instruction_in_recipe")},
         {QString("DROP TABLE instruction")},
         // And finally we can rename the new table replace the old one
         {QString("ALTER TABLE new_instruction RENAME TO instruction")},

      };
      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Populate Salts table
    */
   bool migrate_to_15([[maybe_unused]] Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> const migrationQueries{
         //
         // Add some default content to the Salts table
         //
         {
            QString(
               "INSERT INTO salt ( "
                  "name        ,"
                  "deleted     ,"
                  "display     ,"
                  "folder      ,"
                  "percent_acid,"
                  "stype       "
               ") "
               "VALUES "
                  "(?, ?, ?, '', NULL, ?),"
                  "(?, ?, ?, '', NULL, ?),"
                  "(?, ?, ?, '', NULL, ?),"
                  "(?, ?, ?, '', NULL, ?),"
                  "(?, ?, ?, '', NULL, ?),"
                  "(?, ?, ?, '', NULL, ?),"
                  "(?, ?, ?, '', 80.0, ?),"
                  "(?, ?, ?, '', 75.0, ?),"
                  "(?, ?, ?, '', 10.0, ?)"
            ),
            {
               QVariant{"CaCl2 (Calcium chloride)"   }, QVariant{false}, QVariant{true}, QVariant{"CaCl2"     },
               QVariant{"CaCO3 (Calcium carbonate)"  }, QVariant{false}, QVariant{true}, QVariant{"CaCO3"     },
               QVariant{"CaSO4 (Calcium sulfate)"    }, QVariant{false}, QVariant{true}, QVariant{"CaSO4"     },
               QVariant{"MgSO4 (Magnesium sulfate)"  }, QVariant{false}, QVariant{true}, QVariant{"MgSO4"     },
               QVariant{"NaCl (Sodium chloride)"     }, QVariant{false}, QVariant{true}, QVariant{"NaCl"      },
               QVariant{"NaHCO3 (Sodium bicarbonate)"}, QVariant{false}, QVariant{true}, QVariant{"NaHCO3"    },
               QVariant{"Lactic Acid (C3H6O3) 80%"   }, QVariant{false}, QVariant{true}, QVariant{"LacticAcid"},
               QVariant{"H3PO4 (Phosphoric acid) 75%"}, QVariant{false}, QVariant{true}, QVariant{"H3PO4"     },
               QVariant{"H3PO4 (Phosphoric acid) 10%"}, QVariant{false}, QVariant{true}, QVariant{"H3PO4"     },
            }
         }
      };

      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Eliminate equipment_children and style_children tables
    */
   bool migrate_to_16([[maybe_unused]] Database & db, BtSqlQuery & q) {
      //
      // As part of implementing BeerJSON, we got rid of fermentable_children, hop_children, etc.  We now eliminate the
      // remaining _children tables: equipment_children and style_children.  This means we can finally remove all the
      // parent and child logic in the code to do with "using something in a recipe makes a copy of it".
      //
      // What we want to do here is merge all the duplicate "child" records in the equipment and style tables - ie find
      // all "child" records that are still identical to their "parent" record, replace references to the child with
      // references to the parent, then remove the child.  We do this in two rather laborious queries for each table.
      // (Although it would be more concise to load everything into memory and use Equipment::compareWith,
      // Style::compareWith, etc, I think it's cleaner that we do these schema updates in the DB in pure SQL before we
      // load data into memory.  These are one-off queries, so it's not a huge bother that they are somewhat inelegant.
      // What we can do however, is reduce the amount of copy-and-paste with a couple of string constants.)
      //
      QString const equipmentSubQuery{
         "("
            "SELECT equipment_children.parent_id,        "
            "       equipment_children.child_id          "
            "FROM equipment_children,                    "
            "     equipment AS eqp,                      "
            "     equipment AS eqc                       "
            "WHERE equipment_children.parent_id = eqp.id "
            "AND   equipment_children.child_id  = eqc.id "
            "AND   eqp.name                           = eqc.name                           "
            "AND   eqp.fermenter_batch_size_l         = eqc.fermenter_batch_size_l         "
            "AND   eqp.boiling_point                  = eqc.boiling_point                  "
            "AND   eqp.kettle_boil_size_l             = eqc.kettle_boil_size_l             "
            "AND   eqp.boil_time                      = eqc.boil_time                      "
            "AND   eqp.calc_boil_volume               = eqc.calc_boil_volume               "
            "AND   eqp.kettle_evaporation_per_hour_l  = eqc.kettle_evaporation_per_hour_l  "
            "AND   eqp.evap_rate                      = eqc.evap_rate                      "
            "AND   eqp.mash_tun_grain_absorption_lkg  = eqc.mash_tun_grain_absorption_lkg  "
            "AND   eqp.hop_utilization                = eqc.hop_utilization                "
            "AND   eqp.lauter_tun_deadspace_loss_l    = eqc.lauter_tun_deadspace_loss_l    "
            "AND   eqp.kettle_notes                   = eqc.kettle_notes                   "
            "AND   eqp.top_up_kettle                  = eqc.top_up_kettle                  "
            "AND   eqp.top_up_water                   = eqc.top_up_water                   "
            "AND   eqp.kettle_trub_chiller_loss_l     = eqc.kettle_trub_chiller_loss_l     "
            "AND   eqp.mash_tun_specific_heat_calgc   = eqc.mash_tun_specific_heat_calgc   "
            "AND   eqp.mash_tun_volume_l              = eqc.mash_tun_volume_l              "
            "AND   eqp.mash_tun_weight_kg             = eqc.mash_tun_weight_kg             "
            "AND   eqp.kettleInternalDiameter_cm      = eqc.kettleInternalDiameter_cm      "
            "AND   eqp.kettleOpeningDiameter_cm       = eqc.kettleOpeningDiameter_cm       "
            "AND   eqp.hlt_type                       = eqc.hlt_type                       "
            "AND   eqp.mash_tun_type                  = eqc.mash_tun_type                  "
            "AND   eqp.lauter_tun_type                = eqc.lauter_tun_type                "
            "AND   eqp.kettle_type                    = eqc.kettle_type                    "
            "AND   eqp.fermenter_type                 = eqc.fermenter_type                 "
            "AND   eqp.agingvessel_type               = eqc.agingvessel_type               "
            "AND   eqp.packaging_vessel_type          = eqc.packaging_vessel_type          "
            "AND   eqp.hlt_volume_l                   = eqc.hlt_volume_l                   "
            "AND   eqp.lauter_tun_volume_l            = eqc.lauter_tun_volume_l            "
            "AND   eqp.aging_vessel_volume_l          = eqc.aging_vessel_volume_l          "
            "AND   eqp.packaging_vessel_volume_l      = eqc.packaging_vessel_volume_l      "
            "AND   eqp.hlt_loss_l                     = eqc.hlt_loss_l                     "
            "AND   eqp.mash_tun_loss_l                = eqc.mash_tun_loss_l                "
            "AND   eqp.fermenter_loss_l               = eqc.fermenter_loss_l               "
            "AND   eqp.aging_vessel_loss_l            = eqc.aging_vessel_loss_l            "
            "AND   eqp.packaging_vessel_loss_l        = eqc.packaging_vessel_loss_l        "
            "AND   eqp.kettle_outflow_per_minute_l    = eqc.kettle_outflow_per_minute_l    "
            "AND   eqp.hlt_weight_kg                  = eqc.hlt_weight_kg                  "
            "AND   eqp.lauter_tun_weight_kg           = eqc.lauter_tun_weight_kg           "
            "AND   eqp.kettle_weight_kg               = eqc.kettle_weight_kg               "
            "AND   eqp.hlt_specific_heat_calgc        = eqc.hlt_specific_heat_calgc        "
            "AND   eqp.lauter_tun_specific_heat_calgc = eqc.lauter_tun_specific_heat_calgc "
            "AND   eqp.kettle_specific_heat_calgc     = eqc.kettle_specific_heat_calgc     "
            "AND   eqp.hlt_notes                      = eqc.hlt_notes                      "
            "AND   eqp.mash_tun_notes                 = eqc.mash_tun_notes                 "
            "AND   eqp.lauter_tun_notes               = eqc.lauter_tun_notes               "
            "AND   eqp.fermenter_notes                = eqc.fermenter_notes                "
            "AND   eqp.aging_vessel_notes             = eqc.aging_vessel_notes             "
            "AND   eqp.packaging_vessel_notes         = eqc.packaging_vessel_notes         "
         ")"
      };
      QString const styleSubQuery{
         "("
            "SELECT style_children.parent_id,"
            "       style_children.child_id  "
            "FROM style_children,            "
            "     style AS stp,              "
            "     style AS stc               "
            "WHERE style_children.parent_id = stp.id "
            "AND   style_children.child_id  = stc.id "
            "AND   stp.name               = stc.name               "
            "AND   stp.abv_max            = stc.abv_max            "
            "AND   stp.abv_min            = stc.abv_min            "
            "AND   stp.carb_max           = stc.carb_max           "
            "AND   stp.carb_min           = stc.carb_min           "
            "AND   stp.category           = stc.category           "
            "AND   stp.category_number    = stc.category_number    "
            "AND   stp.color_max          = stc.color_max          "
            "AND   stp.color_min          = stc.color_min          "
            "AND   stp.examples           = stc.examples           "
            "AND   stp.fg_max             = stc.fg_max             "
            "AND   stp.fg_min             = stc.fg_min             "
            "AND   stp.ibu_max            = stc.ibu_max            "
            "AND   stp.ibu_min            = stc.ibu_min            "
            "AND   stp.ingredients        = stc.ingredients        "
            "AND   stp.notes              = stc.notes              "
            "AND   stp.og_max             = stc.og_max             "
            "AND   stp.og_min             = stc.og_min             "
            "AND   stp.style_guide        = stc.style_guide        "
            "AND   stp.style_letter       = stc.style_letter       "
            "AND   stp.stype              = stc.stype              "
            "AND   stp.aroma              = stc.aroma              "
            "AND   stp.appearance         = stc.appearance         "
            "AND   stp.flavor             = stc.flavor             "
            "AND   stp.mouthfeel          = stc.mouthfeel          "
            "AND   stp.overall_impression = stc.overall_impression "
         ")"
      };
      QVector<QueryAndParameters> const migrationQueries{
         {QString("UPDATE recipe "
                  "SET equipment_id = ecj.parent_id "
                  "FROM %1 AS ecj "
                  "WHERE recipe.equipment_id = ecj.child_id").arg(equipmentSubQuery)},
         {QString("DELETE FROM equipment "
                  "WHERE id IN "
                  "(SELECT ecj.child_id "
                  " FROM %1 AS ecj)").arg(equipmentSubQuery)},

         {QString("UPDATE recipe "
                  "SET style_id = stj.parent_id "
                  "FROM %1 AS stj "
                  "WHERE recipe.style_id = stj.child_id").arg(styleSubQuery)},
         {QString("DELETE FROM style "
                  "WHERE id IN "
                  "(SELECT stj.child_id "
                  " FROM %1 AS stj)").arg(styleSubQuery)},
         //
         // Now that we removed duplicate children, we can drop all the parent-child relations
         //
         {QString("DROP TABLE equipment_children")},
         {QString("DROP TABLE     style_children")},
         //
         // We also no longer need the "display" flag on named entities
         //
         {QString("ALTER TABLE boil                  DROP COLUMN display")},
         {QString("ALTER TABLE boil_step             DROP COLUMN display")},
         {QString("ALTER TABLE brewnote              DROP COLUMN display")},
         {QString("ALTER TABLE equipment             DROP COLUMN display")},
         {QString("ALTER TABLE fermentable           DROP COLUMN display")},
         {QString("ALTER TABLE fermentable_in_recipe DROP COLUMN display")},
         {QString("ALTER TABLE fermentation          DROP COLUMN display")},
         {QString("ALTER TABLE fermentation_step     DROP COLUMN display")},
         {QString("ALTER TABLE hop                   DROP COLUMN display")},
         {QString("ALTER TABLE hop_in_recipe         DROP COLUMN display")},
         {QString("ALTER TABLE instruction           DROP COLUMN display")},
         {QString("ALTER TABLE mash                  DROP COLUMN display")},
         {QString("ALTER TABLE mash_step             DROP COLUMN display")},
         {QString("ALTER TABLE misc                  DROP COLUMN display")},
         {QString("ALTER TABLE misc_in_recipe        DROP COLUMN display")},
         {QString("ALTER TABLE recipe                DROP COLUMN display")},
         {QString("ALTER TABLE salt                  DROP COLUMN display")},
         {QString("ALTER TABLE salt_in_recipe        DROP COLUMN display")},
         {QString("ALTER TABLE style                 DROP COLUMN display")},
         {QString("ALTER TABLE water                 DROP COLUMN display")},
         {QString("ALTER TABLE water_in_recipe       DROP COLUMN display")},
         {QString("ALTER TABLE yeast                 DROP COLUMN display")},
         {QString("ALTER TABLE yeast_in_recipe       DROP COLUMN display")},
      };

      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Give names to unnamed mashes
    */
   bool migrate_to_17([[maybe_unused]] Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> const migrationQueries{
         //
         // For historical reasons a lot of users will have a lot of mashes with no name at all.  This looks a bit
         // weird in the UI, so let's give some sane name to all the mashes currently called "" (or NULL).
         //

         // Where a mash is used in exactly one recipe, we can call it "Mash for [recipe name]".  It's untranslated,
         // which is not ideal, but it's better than leaving it at empty string.  Note the GROUP BY and HAVING do the
         // work to give us "where ... used in exactly one".
         {QString("UPDATE mash "
                  "SET name = mj.name "
                  "FROM ( "
                     "SELECT 'Mash for ' || recipe.name AS name, "
                            "mash.id AS id "
                     "FROM mash, recipe "
                     "WHERE mash.name = '' "
                     "AND recipe.mash_id = mash.id "
                     "GROUP BY mash.id, recipe.name " // PostgreSQL will complain if we don't include recipe.name in
                                                      // the GROUP BY clause.
                     "HAVING COUNT(*) = 1"
                  ") as mj "
                  "WHERE mash.id = mj.id")},
         // For other unnamed mashes, either used in multiple recipes or used in no recipes, we just give the name
         // "Mash number [mash id]".   Again, this is not fantastic, but still (I think) better than empty string.
         {QString("UPDATE mash "
                  "SET name = 'Mash number ' || CAST(id AS text) "
                  "WHERE mash.name = '' "
                  "OR mash.name IS NULL")},
      };

      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Correct column name on fermentables table
    */
   bool migrate_to_18([[maybe_unused]] Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> const migrationQueries{
         //
         // Fermentable color in the DB has always been in degrees Lovibond (because that's how the field is stored in
         // BeerXML, other than for liquid extracts).  However, various bits of the program have, in the past,
         // incorrectly assumed that Lovibond and SRM are the same.  Now that we have corrected that, we update the
         // column name to include the units.
         //
         {QString("ALTER TABLE fermentable RENAME COLUMN color TO color_lovibond")},
      };

      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief New Inventory tables and columns, plus some tidy up.
    */
   bool migrate_to_19([[maybe_unused]] Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> migrationQueries{
         //
         // Add name column to brewnotes table for consistency with other NamedEntity subclasses
         //
         {QString("ALTER TABLE brewnote ADD COLUMN name %1").arg(db.getDbNativeTypeName<QString>())},
         //
         // For consistency with RecipeAdditionHop, etc, we now use IngredientAmount in RecipeUseOfWater, which means
         // we need consistent property names and column names in the DB layer.
         //
         {QString("ALTER TABLE water_in_recipe RENAME COLUMN volume_l TO quantity")},
         {QString("ALTER TABLE water_in_recipe ADD COLUMN unit %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("UPDATE      water_in_recipe SET unit = 'liters'")},
         //
         // Inventory tables become Stock Purchase tables
         //
         {QString("ALTER TABLE fermentable_in_inventory RENAME TO fermentable_stock_purchase")},
         {QString("ALTER TABLE         hop_in_inventory RENAME TO         hop_stock_purchase")},
         {QString("ALTER TABLE        misc_in_inventory RENAME TO        misc_stock_purchase")},
         {QString("ALTER TABLE        salt_in_inventory RENAME TO        salt_stock_purchase")},
         {QString("ALTER TABLE       yeast_in_inventory RENAME TO       yeast_stock_purchase")},
         //
         // Add new columns to inventory tables -- first the ones that are the same for all
         //
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN name %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN name %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN name %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN name %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN name %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN deleted %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN deleted %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN deleted %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN deleted %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN deleted %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN quantity_ordered %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN quantity_ordered %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN quantity_ordered %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN quantity_ordered %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN quantity_ordered %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN date_received %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN date_received %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN date_received %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN date_received %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN date_received %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN date_ordered %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN date_ordered %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN date_ordered %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN date_ordered %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN date_ordered %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN date_best_before %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN date_best_before %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN date_best_before %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN date_best_before %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN date_best_before %1").arg(db.getDbNativeTypeName<QDate>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN supplier %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN supplier %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN supplier %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN supplier %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN supplier %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN note %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN note %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN note %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN note %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN note %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN purchase_price_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN purchase_price_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN purchase_price_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN purchase_price_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN purchase_price_currency %1").arg(db.getDbNativeTypeName<QString>())},
         // See comments in CurrencyAmount for why we use int here (it's m_totalAsCents).  So $1.23 will be stored as 123.
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN purchase_price %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN purchase_price %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN purchase_price %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN purchase_price %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN purchase_price %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN purchase_tax_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN purchase_tax_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN purchase_tax_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN purchase_tax_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN purchase_tax_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN purchase_tax %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN purchase_tax %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN purchase_tax %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN purchase_tax %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN purchase_tax %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN shipping_cost_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN shipping_cost_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN shipping_cost_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN shipping_cost_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN shipping_cost_currency %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN shipping_cost %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN shipping_cost %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE        misc_stock_purchase ADD COLUMN shipping_cost %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE        salt_stock_purchase ADD COLUMN shipping_cost %1").arg(db.getDbNativeTypeName<int>())},
         {QString("ALTER TABLE       yeast_stock_purchase ADD COLUMN shipping_cost %1").arg(db.getDbNativeTypeName<int>())},
         //
         // Now add the ingredient-specific columns.  (See comments in InventoryHop and Hop for why year is a string.)
         //
         {QString("ALTER TABLE fermentable_stock_purchase ADD COLUMN color_lovibond %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN alpha_pct      %1").arg(db.getDbNativeTypeName<double >())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN form           %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE         hop_stock_purchase ADD COLUMN year           %1").arg(db.getDbNativeTypeName<QString>())},

         //
         // Old inventory entries are retained as legacy stock purchases, but they won't have values in the new columns.
         // It's helpful to identify such old rows.  It's not ideal putting the text in hard-coded English here, but at
         // least the user can edit it.
         //
         {QString("UPDATE fermentable_stock_purchase SET supplier = 'Migrated inventory entry', date_received = ?"), {QVariant{QDate::currentDate()}}},
         {QString("UPDATE         hop_stock_purchase SET supplier = 'Migrated inventory entry', date_received = ?"), {QVariant{QDate::currentDate()}}},
         {QString("UPDATE        misc_stock_purchase SET supplier = 'Migrated inventory entry', date_received = ?"), {QVariant{QDate::currentDate()}}},
         {QString("UPDATE        salt_stock_purchase SET supplier = 'Migrated inventory entry', date_received = ?"), {QVariant{QDate::currentDate()}}},
         {QString("UPDATE       yeast_stock_purchase SET supplier = 'Migrated inventory entry', date_received = ?"), {QVariant{QDate::currentDate()}}},

         //
         // Now we added the deleted column we want to start existing data out as undeleted.  However, a lot of
         // existing data will be zero, so there's no point showing that.
         //
         // (We added the "name" column too, but, for now at least, we'll ignore it.  It's only there for consistency
         // since Inventory inherits from NamedEntity.)
         //
         {QString("UPDATE fermentable_stock_purchase SET deleted = (quantity <= 0)")},
         {QString("UPDATE         hop_stock_purchase SET deleted = (quantity <= 0)")},
         {QString("UPDATE        misc_stock_purchase SET deleted = (quantity <= 0)")},
         {QString("UPDATE        salt_stock_purchase SET deleted = (quantity <= 0)")},
         {QString("UPDATE       yeast_stock_purchase SET deleted = (quantity <= 0)")},

      };
      //
      // Add new tables for stock uses
      //
      for (char const * baseName : {"fermentable", "hop", "misc", "salt", "yeast"}) {
         QString createNewTableSql;
         QTextStream createNewTableSqlStream(&createNewTableSql);
         createNewTableSqlStream <<
            "CREATE TABLE " << baseName << "_stock_use ("
               "id"                       " " << db.getDbNativePrimaryKeyDeclaration() << ", " <<
               "name"                     " " << db.getDbNativeTypeName<QString>()     << ", " <<
               "deleted"                  " " << db.getDbNativeTypeName<bool>()        << ", " <<
               baseName << "_purchase_id" " " << db.getDbNativeTypeName<int>()         << ", " <<
               "sequence_number"          " " << db.getDbNativeTypeName<int>()         << ", " <<
               "date"                     " " << db.getDbNativeTypeName<QDate>()       << ", " <<
               "reason"                   " " << db.getDbNativeTypeName<QString>()     << ", " <<
               "comment"                  " " << db.getDbNativeTypeName<QString>()     << ", " <<
               "quantity_used"            " " << db.getDbNativeTypeName<double>()      << ", " <<
               "brewnote_id"              " " << db.getDbNativeTypeName<int>()         << ", " <<
               "FOREIGN KEY(" << baseName << "_purchase_id) REFERENCES " << baseName << "_stock_purchase(id), "
               "FOREIGN KEY(brewnote_id) REFERENCES brewnote(id) "
            ");";
         migrationQueries.append({createNewTableSql});
      }

      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Main change is new Folder tables.  But we also add batch number to BrewNote.
    */
   bool migrate_to_20([[maybe_unused]] Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> migrationQueries{};
      //
      // We are migrating from folders only existing as strings to being true objects
      //
      // This is all a bit repetitive, but holds true to the design principle that each folder only holds one type of
      // thing -- eg you can't put Hops in a Fermentable folder.
      //
      std::vector<char const *> const baseTables{"recipe",
                                                 "style",
                                                 "equipment",
                                                 "mash",
                                                 "boil",
                                                 "fermentation",
                                                 "fermentable",
                                                 "hop",
                                                 "misc",
                                                 "salt",
                                                 "water",
                                                 "yeast"};
      for (char const * baseTable : baseTables) {
         //
         // The easy bit is creating the new tables...
         //
         QString createNewTableSql;
         QTextStream createNewTableSqlStream(&createNewTableSql);
         QString const folderTable = QString("folder_for_%1").arg(baseTable);
         createNewTableSqlStream <<
            "CREATE TABLE " << folderTable << " ("
               "id"                     " " << db.getDbNativePrimaryKeyDeclaration() << ", " <<
               "name"                   " " << db.getDbNativeTypeName<QString>()     << ", " <<
               "deleted"                " " << db.getDbNativeTypeName<bool>()        << ", " <<
               "contained_in_folder_id" " " << db.getDbNativeTypeName<int>()         << ", " <<
               "FOREIGN KEY(contained_in_folder_id) REFERENCES " << folderTable << "(id) "
            ");";
         migrationQueries.append({createNewTableSql});

         //
         // ...and adding a foreign key to reference them
         //
         migrationQueries.append({QString(db.getSqlToAddColumnAsForeignKey()).arg(baseTable,
                                                                                  "contained_in_folder_id",
                                                                                  folderTable,
                                                                                  "id")});

         //
         // The harder bit is take all the existing path strings and create true folders from them.
         //
         // First, as belt-and-braces, we need to normalise names.  Usually in the DB a root-level folder is just
         // referred to by its name (eg "myFolder") rather than its path ("/myFolder"), but it will make life easier
         // below if we enforce this.
         //
         migrationQueries.append(
            {QString("UPDATE %1 SET folder = SUBSTR(folder, 2) WHERE folder LIKE '/%'").arg(baseTable)}
         );

         //
         // Now we'll create unique folders for each unique folder path.  This means creating folders with paths as
         // names -- eg "myFolder/mySubfolder".  Later on, we'll then need to rename "myFolder/mySubfolder" to
         // "mySubfolder" and set its parent to be "myFolder".
         //
         // NB: folder_id is the ID of the folder (if any) that contains this one.  (We could call it parent_id, but
         //     it's more consistent to use the same column name as everywhere else -- eg recipe.folder_id is the folder
         //     (if any) that contains this recipe etc.
         //
         migrationQueries.append({QString(
            //
            // Note that, when we are selecting a constant as a "dummy column", it's good practice to give it a name.
            // And when we are selecting NULL as the value for such a column, it's good practice to give it a type, eg
            // via CAST().  You can get away without this on SQLite, but PostgreSQL is often more fussy, giving an
            // error along the lines of:
            //
            //    column "contained_in_folder_id" is of type integer but expression is of type text
            //
            "INSERT INTO %1 (name, deleted, contained_in_folder_id) "
            "SELECT DISTINCT folder, false AS deleted, CAST(NULL AS integer) AS contained_in_folder_id FROM %2 "
            "WHERE folder IS NOT NULL AND folder != '' "
            "ORDER BY folder"
         ).arg(folderTable, baseTable)});

         //
         // Having created the folders, we need to reference them
         //
         migrationQueries.append({QString(
         "UPDATE %1 "
            "SET contained_in_folder_id = ("
               "SELECT id "
               "FROM %2 "
               "WHERE %1.folder = %2.name"
            ") "
            "WHERE folder IS NOT NULL AND folder != '' "
         ).arg(baseTable, folderTable)});

         //
         // Now we have foreign keys into the folder table, we don't need the path string
         //
         migrationQueries.append({QString("ALTER TABLE %1 DROP COLUMN folder").arg(baseTable)});

         //
         // The remaining work is IMHO too hard to do purely in SQL so we do it procedurally below
         //
      }

      //
      // Get all the above updates done first
      //
      if (!executeSqlQueries(q, migrationQueries)) {
         return false;
      }

      //
      // As above, it's the same logic for each type of folder, so we loop through every type
      //
      for (char const * baseTable : baseTables) {
         QString const folderTable = QString("folder_for_%1").arg(baseTable);

         //
         // I _think_ it's simplest to do several loop "tasks" in succession.
         //
         // The first task is to read all the "non-empty" folders in from the DB.  (We call folders that only contain
         // other folders "empty folders", and the other ones -- ie that contain Recipes, Hops, etc -- "non-empty
         // folders".  This is a bit of a misnomer, but a useful shorthand.  Prior to this update it is not possible to
         // represent a truly empty folder in the DB, so there should be no confusion!)
         //
         // For each folder, we map from its full path (eg "foo/bar/hum") to the info in the struct below.
         //
         QString const nonEmptyFoldersSql = QString("SELECT id, name AS fullPath "
                                                    "FROM %1 ").arg(folderTable);
         if (!executeQuery(q, nonEmptyFoldersSql, {})) {
            // executeQuery will already have logged an error in this instance
            return false;
         }

         struct FolderInfo {
            int id = -1;
            QString name = "";
            QString path = ""; // AKA parentFullPath
         };
         QHash<QString, FolderInfo> existingFolders{};
         while (q.next()) {
            FolderInfo folderInfo{
               .id = q.value("id").toInt(),
            };
            QString const fullPath = q.value("fullPath").toString();
            if (qsizetype const lastSlash = fullPath.lastIndexOf('/', -1); lastSlash >= 0) {
               // It's a coding error if any folder name currently starts with '/' as we fixed that above
               Q_ASSERT(0 != lastSlash);

               //
               // Suppose fullPath is initially "foo/bar/hum".
               //                                01234567890
               // lastSlash = 7
               // fullPath.sliced(8) = "hum"
               // fullPath.first(7) = "foo/bar"
               //
               folderInfo.name = fullPath.sliced(lastSlash + 1);
               folderInfo.path = fullPath.first(lastSlash);
            }
            qDebug() <<
               Q_FUNC_INFO << "For" << baseTable << ", folder" << folderInfo.name << "has path" << folderInfo.path <<
               "and ID" << folderInfo.id;
            existingFolders.insert(fullPath, folderInfo);
         }

         //
         // The next task is to create entries for empty folders.
         //
         // Suppose we have found folder with path "foo/bar/hum/bug" but have not previously found a folder with path
         // "foo" or "foo/bar/hum".  It means that folder "foo" and "foo/bar/hum" are empty (ie not directly
         // referenced by an entry in baseTable) and need creating.
         //
         // Note that we need a separate place to store the newly created entries for empty folders as we don't want
         // to invalidate iterators on the existingFolders hash map.  (Once we're done with this loop, we merge
         // everything below.)
         //
         QHash<QString, FolderInfo> emptyFolders{};
         for (auto const & [key, value] : existingFolders.asKeyValueRange()) {
            // We make a copy of the folder's full path because we're going to chop up the string to get the parent
            // folders.
            QString folderFullPath = key;
            for (qsizetype lastSlash = folderFullPath.lastIndexOf('/', -1);
                 lastSlash >= 0;
                 lastSlash = folderFullPath.lastIndexOf('/', -1)) {
               QString const parentPath = folderFullPath.first(lastSlash);
               if (!existingFolders.contains(parentPath) && !emptyFolders.contains(parentPath)) {
                  //
                  // We found an empty folder that we didn't previously know about.  Make a note of it and create a
                  // DB entry for it.
                  //
                  FolderInfo emptyFolderInfo;
                  if (qsizetype const parentLastSlash = parentPath.lastIndexOf('/', -1); parentLastSlash >= 0) {
                     emptyFolderInfo.name = parentPath.sliced(parentLastSlash + 1);
                     emptyFolderInfo.path = parentPath.first(parentLastSlash);
                  } else {
                     emptyFolderInfo.name = parentPath;
                     emptyFolderInfo.path = "";
                  };

                  //
                  // We'll insert with the full path here to keep names unique until we have all the IDs.
                  //
                  QString const insertFolderSql = QString("INSERT INTO %1 (name, deleted, contained_in_folder_id) "
                                                          "VALUES (?, false, CAST(NULL AS integer))").arg(folderTable);
                  if (!executeQuery(q, insertFolderSql, {parentPath})) {
                     // executeQuery will already have logged an error in this instance
                     return false;
                  }
                  // See comment in insertObjectInDb in ObjectStore.cpp for why we do this assert
                  Q_ASSERT(q.driver()->hasFeature(QSqlDriver::LastInsertId));
                  QVariant rawPrimaryKey = q.lastInsertId();
                  Q_ASSERT(rawPrimaryKey.canConvert<int>());
                  emptyFolderInfo.id = rawPrimaryKey.toInt();

                  emptyFolders.insert(parentPath, emptyFolderInfo);
               }
               // Recurse up the path
               folderFullPath = parentPath;
            }
         }

         //
         // Now that all folders exist and are on an equal footing we can merge the lists and then update the DB:
         //    - Give non-root folders their parent IDs
         //    - Replace full path (eg "foo/bar/hum") with folder name (eg "hum") because the path can now be
         //      constructed by chaining back the parent IDs.
         //
         existingFolders.insert(emptyFolders);
         for (auto const & [folderFullPath, folderInfo] : existingFolders.asKeyValueRange()) {
            //
            // We only need to update folders that have parents.  For the others, name = path and parentId remains
            // NULL.
            //
            if (!folderInfo.path.isEmpty()) {
               auto const parentFolderInfo = existingFolders.find(folderInfo.path);
               if (parentFolderInfo == existingFolders.end()) {
                  qCritical() <<
                     Q_FUNC_INFO << "Could not find parent folder (" << folderInfo.path << ") for folder " <<
                     folderInfo.name;
                  return false;
               }
               qDebug() <<
                  Q_FUNC_INFO << "Updating folder #" << folderInfo.id << "(parent &" << parentFolderInfo->id <<
                  ") to have name" << folderInfo.name;
               QString const updateFolderSql = QString("UPDATE %1 "
                                                       "SET name = ?, "
                                                           "contained_in_folder_id = ? "
                                                       "WHERE id = ?").arg(folderTable);
               QVector<QVariant> const parameters{QVariant{folderInfo.name},
                                                  QVariant{parentFolderInfo->id},
                                                  QVariant{folderInfo.id}};
               if (!executeQuery(q, updateFolderSql, parameters)) {
                  // executeQuery will already have logged an error in this instance
                  return false;
               }
            }
         }
      }

      //
      // Now a much simpler change: renaming BrewNote to BrewLog, since "brew log" is a more widely-used term that
      // "brew note" for the record of a brew day.
      //
      migrationQueries = {
         {QString("ALTER TABLE brewnote RENAME TO brew_log")},
      };
      for (char const * baseName : {"fermentable", "hop", "misc", "salt", "yeast"}) {
         QString modifyTableSql;
         QTextStream modifyTableSqlStream(&modifyTableSql);
         modifyTableSqlStream << "ALTER TABLE " << baseName << "_stock_use  RENAME COLUMN brewnote_id to brew_log_id";
         migrationQueries.append({modifyTableSql});
      }

      return executeSqlQueries(q, migrationQueries);

   }

   /**
    * \brief Main change is removing the salt table and migrating Salt to be part of Misc (as Misc::Type::WaterAgent).
    *
    *        We add base and target water profiles to Recipe, along with mashRo_pct and spargeRo_pct (which we drop from
    *        Water).
    *
    *        We tidy up brew_log, and drop the no-longer used equipment.boil_time and equipment.calc_boil_volume
    *        columns.
    *
    *        And we add typical ranges for alpha and beta acid to hop.
    *
    *        And, for equipment (see comments in model/Equipment.h):
    *           - we add foundation_volume_l;
    *           - we rename mash_tun_grain_absorption_lkg to grain_absorption_lkg (because, as in dotBeer, it applies to
    *             whichever vessel the mash happens in, which is the kettle if there is no mash tun);
    *           - we add kettle_volume_l and fv_volume_l for the capacities of the kettle and fermentation vessel,
    *             which were previously conflated with the default pre-boil volume and batch size.
    */
   bool migrate_to_21([[maybe_unused]] Database & db, BtSqlQuery & q) {
      QVector<QueryAndParameters> migrationQueries{
         //
         // Since we're moving them to another table, and introducing DotBeer support, this is a good time to clean up
         // the type names for water agents (previously salts).
         //
         // Strictly speaking, we should move anything of type "AcidulatedMalt" into the Fermentables table rather than
         // the Misc one.  However, this might create as many problems as it solves.  An acidulated malt in the Salt
         // table would not have counted towards the grain bill and so would already have needed a duplicate entry in
         // the Fermentable table.  So, in this instance, we'll leave it to the user to make corrective modifications
         // after this migration.
         //
         // Similarly, we are taking this opportunity to properly distinguish between anhydrous and hydrate forms of
         // minerals.  For some things, this means we have to convert previously "unspecified" to either the anhydrous
         // form or a hydrate one:
         //
         //    `calcium chloride` => `calcium chloride anhydrous` - This is the conservative choice, and also what
         //                                                         Bru’n Water and BeerSmith 4 both default to.)
         //
         //    `calcium sulfate` => `calcium sulfate dihydrate` - This is gypsum, which is widely used in brewing,
         //                                                       whereas the anhydrous form is not.
         //
         //    `magnesium sulfate` => `magnesium sulfate heptahydrate` - This is Epsom salt, which is widely used in
         //                                                              brewing, whereas the anhydrous form is not.
         //
         {QString("UPDATE salt SET stype = 'calcium chloride anhydrous' "      "WHERE stype = 'CaCl2'"         )},
         {QString("UPDATE salt SET stype = 'calcium carbonate' "               "WHERE stype = 'CaCO3'"         )},
         {QString("UPDATE salt SET stype = 'calcium sulfate dihydrate' "       "WHERE stype = 'CaSO4'"         )},
         {QString("UPDATE salt SET stype = 'magnesium sulfate heptahydrate' "  "WHERE stype = 'MgSO4'"         )},
         {QString("UPDATE salt SET stype = 'sodium chloride' "                 "WHERE stype = 'NaCl'"          )},
         {QString("UPDATE salt SET stype = 'sodium bicarbonate' "              "WHERE stype = 'NaHCO3'"        )},
         {QString("UPDATE salt SET stype = 'lactic acid' "                     "WHERE stype = 'LacticAcid'"    )},
         {QString("UPDATE salt SET stype = 'phosphoric acid' "                 "WHERE stype = 'H3PO4'"         )},
         {QString("UPDATE salt SET stype = 'other' "                           "WHERE stype = 'AcidulatedMalt'")},
         // Add the extra water agent columns to misc before we migrate rows from salt
         // Also, add a temporary column to misc to make it easier to migrate salt_in_recipe, salt_stock_purchase, etc
         {QString("ALTER TABLE misc ADD COLUMN water_agent_type %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE misc ADD COLUMN water_agent_percent_acid %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE misc ADD COLUMN old_salt_id %1").arg(db.getDbNativeTypeName<int>())},
         //
         // Move the rows across to misc from salt.  We mark the rows so it's obvious to the user that they were
         // previously "salts".  Ideally we'd do this in the user's local language, but I think it would be overkill.
         // By the time all the translations got done, most or all users would already have done the upgrade, so they
         // would never see the translated text.
         //
         {QString("INSERT INTO misc (old_salt_id, "
                                    "name, "
                                    "deleted, "
                                    "mtype, "
                                    "water_agent_type, "
                                    "water_agent_percent_acid) "
                  //
                  // NB: We use || rather than CONCAT(), as the latter only arrived in SQLite 3.44 (2023), which is
                  //     newer than the SQLite on, eg, Debian 12.  Unlike CONCAT(), || gives NULL if
                  //     either argument is NULL, hence the COALESCE().
                  //
                  "SELECT id, "
                         "COALESCE(name, '') || ' (migrated from salts)' AS name, "
                         "deleted, "
                         "'water agent', "
                         "stype, "
                         "percent_acid "
                  "FROM salt")},
         // Move the rows across to misc_in_recipe from salt_in_recipe
         {QString("INSERT INTO misc_in_recipe (name, "
                                              "deleted, "
                                              "quantity, "
                                              "unit, "
                                              "stage, "
                                              "recipe_id, "
                                              "misc_id) "
                  //
                  // All "Salt" additions are assumed to be during the mash, but there isn't an easy mapping from
                  // salt_in_recipe.when_to_add (mash/sparge/ratio/equal) to equivalent columns in misc_in_recipe,
                  // because we'd have to work out the step number from the recipe's mash profile.
                  //
                  // Since we don't think a huge amount of use is currently made of salt_in_recipe (because more work is
                  // needed on the water profile tool), we'll just mark all existing additions as at an undefined point
                  // in the mash, and retain the value of when_to_add as a text addition to the name.  In the new
                  // structure, it will be possible to be more precise about when additions happen, so it's a net gain
                  // in the long term.
                  //
                  // For similar reasons, we do not attempt to set the contained_in_folder_id column.  Strictly, we
                  // ought to migrate folder_for_salt to folder_for_misc, but it would be a fair bit of work to merge
                  // the two folder trees.  Since we don't think anyone has vast numbers of rows in their salt tables,
                  // I don't think it's worth it.  So we just put all the new misc rows migrated from salt in the root
                  // folder (ie with no folder ID).
                  //
                  "SELECT sir.name || ' (' || sir.when_to_add || ')' AS name, "
                         "sir.deleted, "
                         "sir.quantity, "
                         "sir.unit, "
                         "'add_to_mash' AS stage,"
                         "sir.recipe_id, "
                         "misc.id AS misc_id "
                  "FROM salt_in_recipe AS sir, misc "
                  "WHERE sir.salt_id = misc.old_salt_id")},
         //
         // Move the rows across to misc_stock_purchase from salt_stock_purchase.  As with the misc table, we create a
         // temporary column, this time to help us with stock use migration below.
         //
         {QString("ALTER TABLE misc_stock_purchase ADD COLUMN old_salt_purchase_id %1").arg(db.getDbNativeTypeName<int>())},
         {QString("INSERT INTO misc_stock_purchase (old_salt_purchase_id, "
                                                   "name, "
                                                   "deleted, "
                                                   "misc_id, "
                                                   "quantity, "
                                                   "unit, "
                                                   "quantity_ordered, "
                                                   "date_received, "
                                                   "date_ordered, "
                                                   "date_best_before, "
                                                   "supplier, "
                                                   "note, "
                                                   "purchase_price_currency, "
                                                   "purchase_price, "
                                                   "purchase_tax_currency, "
                                                   "purchase_tax, "
                                                   "shipping_cost_currency, "
                                                   "shipping_cost) "
                  "SELECT spr.id, "
                         "spr.name, "
                         "spr.deleted, "
                         "misc.id, "
                         "spr.quantity, "
                         "spr.unit, "
                         "spr.quantity_ordered, "
                         "spr.date_received, "
                         "spr.date_ordered, "
                         "spr.date_best_before,"
                         "spr.supplier, "
                         "spr.note, "
                         "spr.purchase_price_currency, "
                         "spr.purchase_price, "
                         "spr.purchase_tax_currency, "
                         "spr.purchase_tax, "
                         "spr.shipping_cost_currency, "
                         "spr.shipping_cost "
                  "FROM salt_stock_purchase AS spr, misc "
                  "WHERE spr.salt_id = misc.old_salt_id")},
         //
         // Now do stock use
         //
         {QString("INSERT INTO misc_stock_use (name, "
                                              "deleted, "
                                              "misc_purchase_id, "
                                              "sequence_number, "
                                              "date, "
                                              "reason, "
                                              "comment, "
                                              "quantity_used, "
                                              "brew_log_id) "
                  "SELECT ssu.name, "
                         "ssu.deleted, "
                         "msp.id AS misc_purchase_id, "
                         "ssu.sequence_number, "
                         "ssu.date, "
                         "ssu.reason, "
                         "ssu.comment, "
                         "ssu.quantity_used, "
                         "ssu.brew_log_id "
                  "FROM salt_stock_use AS ssu, misc_stock_purchase AS msp "
                  "WHERE ssu.salt_purchase_id = msp.old_salt_purchase_id")},
         // Drop the temporary columns we added to help with migration
         {QString("ALTER TABLE misc DROP COLUMN old_salt_id")},
         {QString("ALTER TABLE misc_stock_purchase DROP COLUMN old_salt_purchase_id")},
         //
         // Drop the salt tables.  In theory, since we have foreign keys disabled, this should be straightforward.
         // In practice, PostgreSQL doesn't like dropping a table that has a foreign key to itself, unless we give it
         // the CASCADE option (which SQLite does not support).
         //
         {QString("DROP TABLE salt_stock_use")},
         {QString("DROP TABLE salt_stock_purchase")},
         {QString("DROP TABLE salt_in_recipe")},
         {QString("DROP TABLE folder_for_salt %1").arg(db.getCascade())},
         {QString("DROP TABLE salt")},

         //
         // Although we didn't migrate acid(uated) malts to the Fermentable table, we do add a new column to that table
         // to make it easier to usefully store such malts there.
         //
         {QString("ALTER TABLE fermentable ADD COLUMN lactic_acid_by_weight_pct %1").arg(db.getDbNativeTypeName<double>())},

         //
         // (We also drop equipment.boil_time and equipment.calc_boil_volume, which we stopped using in an earlier
         // release, but see below for why that's not done here.)
         //

         //
         // Now we sort out water profiles on Recipe.
         //
         // There are a few things that made sense back when "use of" something involved "make a copy of" it, but now
         // need to be modeled differently.
         //
         // water.mash_ro and water.sparge_ro are not properly exposed in the UI, which is a good thing because these
         // columns make more sense on either Recipe or Mash.  We choose to move them to Recipe.  Similarly, water.type
         // is not really exposed in the UI and is no longer needed.  The names of the new water profile fields on
         // Recipe now fulfil this purpose.
         //
         // DB-specific version of ALTER TABLE recipe ADD COLUMN water_base INTEGER REFERENCES water(id)
         {QString(db.getSqlToAddColumnAsForeignKey()).arg("recipe", "water_base", "water", "id")},
         // DB-specific version of ALTER TABLE recipe ADD COLUMN water_target INTEGER REFERENCES water(id)
         {QString(db.getSqlToAddColumnAsForeignKey()).arg("recipe", "water_target", "water", "id")},
         {QString("ALTER TABLE recipe ADD COLUMN ro_water_mash_pct   %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE recipe ADD COLUMN ro_water_sparge_pct %1").arg(db.getDbNativeTypeName<double>())},
         //
         // Before we drop water_in_recipe and water.wtype, carry across the base and target water profiles that older
         // versions of the water tool saved on recipes.  The tool looked through the recipe's water_in_recipe rows and
         // took the (last) one whose water had wtype 0 (base) or 1 (target) -- see WaterProfileAdjustmentTool::setRecipe
         // in Brewtarget 5.1.x -- so we do the same.  (Note that wtype used to default to 0, so a recipe's only water
         // will often be treated as its base water, which is also what Brewtarget 5.1.x did.)
         //
         {QString("UPDATE recipe SET water_base = ("
                     "SELECT wir.water_id FROM water_in_recipe AS wir, water AS w "
                     "WHERE wir.recipe_id = recipe.id AND wir.water_id = w.id AND w.wtype = 0 AND wir.deleted = ? "
                     "ORDER BY wir.id DESC LIMIT 1"
                  ")"), {QVariant{false}}},
         {QString("UPDATE recipe SET water_target = ("
                     "SELECT wir.water_id FROM water_in_recipe AS wir, water AS w "
                     "WHERE wir.recipe_id = recipe.id AND wir.water_id = w.id AND w.wtype = 1 AND wir.deleted = ? "
                     "ORDER BY wir.id DESC LIMIT 1"
                  ")"), {QVariant{false}}},
         //
         // Similarly, the water tool stored the proportions of RO water in the mash and sparge on the base water.
         // Despite the property names (mashRo_pct, spargeRo_pct), these were stored as fractions (0 to 1) rather than
         // percentages.
         //
         {QString("UPDATE recipe SET ro_water_mash_pct = ("
                     "SELECT 100.0 * w.mash_ro FROM water AS w WHERE w.id = recipe.water_base"
                  ") WHERE water_base IS NOT NULL")},
         {QString("UPDATE recipe SET ro_water_sparge_pct = ("
                     "SELECT 100.0 * w.sparge_ro FROM water AS w WHERE w.id = recipe.water_base"
                  ") WHERE water_base IS NOT NULL")},
         {QString("ALTER TABLE water DROP COLUMN mash_ro")},
         {QString("ALTER TABLE water DROP COLUMN sparge_ro")},
         {QString("ALTER TABLE water DROP COLUMN wtype")},

         //
         // I never did get to the bottom of how to make use of BeerJSON's RecipeType.ingredients.water_additions.  As
         // far as I can understand, it's a bit of an incomplete feature.  As of 2026, it seems unlikely BeerJSON is
         // going to evolve much in the foreseeable future.  So, I think we'll just drop support for this bit of
         // BeerJSON, and thereby simplify our data model (by eliminating RecipeUseOfWater).
         //
         {QString("DROP TABLE water_in_recipe")},

         //
         // Tidy up some of the column names for BrewLog
         //
         {QString("ALTER TABLE brew_log RENAME COLUMN brewdate                TO brew_date"    )},
         {QString("ALTER TABLE brew_log RENAME COLUMN fermentdate             TO ferment_date" )},
         {QString("ALTER TABLE brew_log RENAME COLUMN projected_boil_grav     TO expected_pre_boil_gravity_sg"    )},
         {QString("ALTER TABLE brew_log RENAME COLUMN sg                      TO measured_pre_boil_gravity_sg"    )},
         {QString("ALTER TABLE brew_log RENAME COLUMN projected_vol_into_bk   TO expected_pre_boil_volume_l"      )},
         {QString("ALTER TABLE brew_log RENAME COLUMN volume_into_bk          TO measured_pre_boil_volume_l"      )},
         {QString("ALTER TABLE brew_log RENAME COLUMN projected_strike_temp   TO expected_strike_temp_c"          )},
         {QString("ALTER TABLE brew_log RENAME COLUMN strike_temp             TO measured_strike_temp_c"          )},
         {QString("ALTER TABLE brew_log RENAME COLUMN projected_mash_fin_temp TO expected_mash_final_temp_c"      )},
         {QString("ALTER TABLE brew_log RENAME COLUMN mash_final_temp         TO measured_mash_final_temp_c"      )},
         {QString("ALTER TABLE brew_log RENAME COLUMN projected_og            TO expected_original_gravity_sg"    )},
         {QString("ALTER TABLE brew_log RENAME COLUMN og                      TO measured_original_gravity_sg"    )},
         {QString("ALTER TABLE brew_log RENAME COLUMN post_boil_volume        TO measured_post_boil_volume_l"     )},
         {QString("ALTER TABLE brew_log RENAME COLUMN projected_vol_into_ferm TO expected_volume_into_fermentor_l")},
         {QString("ALTER TABLE brew_log RENAME COLUMN volume_into_fermenter   TO measured_volume_into_fermentor_l")},
         {QString("ALTER TABLE brew_log RENAME COLUMN pitch_temp              TO measured_pitch_temp_c"           )},
         {QString("ALTER TABLE brew_log RENAME COLUMN projected_fg            TO expected_final_gravity_sg"       )},
         {QString("ALTER TABLE brew_log RENAME COLUMN fg                      TO measured_final_gravity_sg"       )},
         {QString("ALTER TABLE brew_log RENAME COLUMN final_volume            TO measured_final_volume"           )},
         {QString("ALTER TABLE brew_log RENAME COLUMN projected_abv           TO expected_alcohol_by_volume_pct"  )},
         {QString("ALTER TABLE brew_log RENAME COLUMN abv                     TO computed_alcohol_by_volume_pct"  )},
         {QString("ALTER TABLE brew_log RENAME COLUMN projected_atten         TO expected_attenuation_pct"        )},
         {QString("ALTER TABLE brew_log RENAME COLUMN attenuation             TO computed_attenuation_pct"        )},
         {QString("ALTER TABLE brew_log RENAME COLUMN projected_eff           TO expected_efficiency_pct"         )},
         {QString("ALTER TABLE brew_log RENAME COLUMN brewhouse_eff           TO computed_efficiency_pct"         )},
         {QString("ALTER TABLE brew_log RENAME COLUMN eff_into_bk             TO computed_pre_boil_efficiency_pct")},
         {QString("ALTER TABLE brew_log RENAME COLUMN boil_off                TO expected_boil_off_l")},

         //
         // We have two unnecessary columns:
         //    projected_points      = expected_pre_boil_gravity_sg converted to gravity points
         //    projected_ferm_points = expected_original_gravity_sg converted to gravity points
         //
         {QString("ALTER TABLE brew_log DROP COLUMN projected_points")},
         {QString("ALTER TABLE brew_log DROP COLUMN projected_ferm_points")},
         //
         // But we also add a column to split "projected OG" out into its two meanings (value from the recipe, and value
         // computed from pre-boil measurements.
         //
         {QString("ALTER TABLE brew_log ADD COLUMN forecast_original_gravity_sg %1").arg(db.getDbNativeTypeName<double>())},

         //
         // Add new min/max ranges for alpha and beta acid to hop.  And, while we're here, bring the existing column
         // names into line with convention.
         //
         {QString("ALTER TABLE hop ADD COLUMN alpha_min_pct %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE hop ADD COLUMN alpha_max_pct %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE hop ADD COLUMN  beta_min_pct %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE hop ADD COLUMN  beta_max_pct %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE hop RENAME COLUMN          alpha TO          alpha_pct")},
         {QString("ALTER TABLE hop RENAME COLUMN           beta TO           beta_pct")},
         {QString("ALTER TABLE hop RENAME COLUMN  caryophyllene TO  caryophyllene_pct")},
         {QString("ALTER TABLE hop RENAME COLUMN     cohumulone TO     cohumulone_pct")},
         {QString("ALTER TABLE hop RENAME COLUMN       humulene TO       humulene_pct")},
         {QString("ALTER TABLE hop RENAME COLUMN        myrcene TO        myrcene_pct")},

         // HSI stands for "hop stability index", but it's not a very widely used term AFAIK, so we switch to a more
         // descriptive name.
         {QString("ALTER TABLE hop RENAME COLUMN hsi TO sixMonthAlphaLoss_pct")},

         //
         // Per comments in Equipment.beer.schema, some authors argue that the vessel where fermentation happens should
         // be referred to as a "fermentor", with the word "fermenter" reserved for the organism (such as yeast) that
         // performs the fermentation.  In reality, the use of "fermenter" for the fermentation vessel is widespread,
         // and it's rare to refer to yeast etc as a "fermenter".  So, although "fermentor" is more "correct" it's also
         // potentially a source of errors and confusion.  So we sidestep the issue by using fermentaiton vessel and FV.
         //
         {QString("ALTER TABLE equipment RENAME COLUMN fermenter_batch_size_l TO fv_batch_size_l")},
         {QString("ALTER TABLE equipment RENAME COLUMN fermenter_type         TO fv_type"        )},
         {QString("ALTER TABLE equipment RENAME COLUMN fermenter_loss_l       TO fv_loss_l"      )},
         {QString("ALTER TABLE equipment RENAME COLUMN fermenter_notes        TO fv_notes"       )},

         //
         // New field for the percentage of a fermentable's extract that brewing yeast can ferment (see comments in
         // model/Fermentable.h).  NULL means 100%.
         //
         {QString("ALTER TABLE fermentable ADD COLUMN fermentable_fraction_pct %1").arg(db.getDbNativeTypeName<double>())},
         //
         // Previously, the only unfermentable fermentable we knew about was one called exactly "Milk Sugar (Lactose)"
         // (see the old isFermentableSugar() in model/Recipe.cpp).  We now use the new field instead, so set it for
         // lactose, matching on name a bit more generously than before so that we also catch eg "Lactose" and
         // "Lactose (Milk Sugar)".  We deliberately don't touch anything else (eg maltodextrin) here, as that would
         // change the calculated FG of users' existing recipes; they can set the field themselves in the editor.
         //
         {QString("UPDATE fermentable SET fermentable_fraction_pct = 0 WHERE LOWER(name) LIKE '%lactose%'")},

         //
         // New field for the volume of liquid in the mash tun that is outside the grain bed (eg below a false bottom or
         // malt pipe) and which, unlike mash_tun_loss_l, is recovered with the wort.  See comments in model/Equipment.h.
         // We don't have a reliable way to tell, for an existing equipment record, how much (if any) of its mash tun
         // loss is actually recoverable, so we start everything at 0, which means calculations are unchanged until the
         // user sets a value.
         //
         {QString("ALTER TABLE equipment ADD COLUMN foundation_volume_l %1").arg(db.getDbNativeTypeName<double>())},
         {QString("UPDATE equipment SET foundation_volume_l = 0")},
         //
         // Grain absorption applies to whichever vessel the mash happens in (which, if there is no mash tun, is the
         // kettle), so it is no longer named as an attribute of the mash tun.
         //
         {QString("ALTER TABLE equipment RENAME COLUMN mash_tun_grain_absorption_lkg TO grain_absorption_lkg")},
         //
         // Previously, kettle_boil_size_l and fv_batch_size_l were used both for the default pre-boil volume and batch
         // size (as in BeerXML's BOIL_SIZE and BATCH_SIZE) and for the capacities of the kettle and fermentation
         // vessel (as in BeerJSON's maximum_volume).  We now have separate fields for the capacities.  For existing
         // records, we don't know the capacities, but the vessels must be at least as big as the default volumes, so
         // that's our best starting point.  (Users can correct them in the equipment editor.)
         //
         {QString("ALTER TABLE equipment ADD COLUMN kettle_volume_l %1").arg(db.getDbNativeTypeName<double>())},
         {QString("UPDATE equipment SET kettle_volume_l = kettle_boil_size_l")},
         {QString("ALTER TABLE equipment ADD COLUMN fv_volume_l %1").arg(db.getDbNativeTypeName<double>())},
         {QString("UPDATE equipment SET fv_volume_l = fv_batch_size_l")},
         //
         // The Mash default constructor used to set the tun temperature to 0°C rather than "not set".  Since nobody
         // mashes in a tun at freezing point, we can safely treat 0 as "not set", which means calculations will
         // assume the tun starts at the same temperature as the grain.  (Otherwise, where there is a mash tun weight and
         // specific heat, the strike water temperature would be calculated as though the tun had to be heated up from
         // 0°C.)
         //
         {QString("UPDATE mash SET tun_temp = NULL WHERE tun_temp = 0")},
         //
         // Whilst we're at it, we rename a couple of columns to make the meaning clearer
         //
         {QString("ALTER TABLE mash RENAME COLUMN tun_temp          TO initial_tun_temp_c"     )},
         {QString("ALTER TABLE mash RENAME COLUMN tun_weight        TO tun_weight_kg"          )},
         {QString("ALTER TABLE mash RENAME COLUMN tun_specific_heat TO tun_specific_heat_calgc")},
         //
         // Cell count (in billions) need not be a whole number (eg 2.5 billion cells), and is not required to be one in
         // dotBeer, so we change the column from integer to double.  There isn't a common syntax for changing a
         // column's type in SQLite and PostgreSQL, so we make a new column, copy the data across, and then replace
         // the old column with the new one.
         //
         {QString("ALTER TABLE yeast_in_recipe ADD COLUMN cell_count_billions_tmp %1").arg(db.getDbNativeTypeName<double>())},
         {QString("UPDATE yeast_in_recipe SET cell_count_billions_tmp = cell_count_billions")},
         {QString("ALTER TABLE yeast_in_recipe DROP COLUMN cell_count_billions")},
         {QString("ALTER TABLE yeast_in_recipe RENAME COLUMN cell_count_billions_tmp TO cell_count_billions")},
      };

      //
      // Now we drop the equipment columns that we stopped using in an earlier release.  These columns only exist in
      // databases that were upgraded from an older schema.  A database that was created from scratch (by
      // DatabaseSchemaHelper::create, which makes tables from the ObjectStore definitions rather than by running the
      // migrations) never had them, and trying to drop a non-existent column is an error that would make the whole
      // migration fail.  SQLite does not support DROP COLUMN IF EXISTS, so we have to check ourselves.
      //
      QSqlRecord const equipmentColumns = q.driver()->record("equipment");
      for (char const * const columnName : {"boil_time", "calc_boil_volume"}) {
         if (equipmentColumns.contains(columnName)) {
            migrationQueries.append({QString("ALTER TABLE equipment DROP COLUMN %1").arg(columnName)});
         }
      }

      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Fix bugs in migrate_to_21
    */
   bool migrate_to_22([[maybe_unused]] Database & db, BtSqlQuery & q) {
      //
      // The brew_log columns we rename here only have the old names in databases that were upgraded from an older
      // schema.  A database that was created from scratch at version 21 (by DatabaseSchemaHelper::create, which makes
      // tables from the ObjectStore definitions rather than by running the migrations) already has the new names, and
      // trying to rename a non-existent column is an error that would make the whole migration fail.  So, as in
      // migrate_to_21, we have to check ourselves which columns exist.
      //
      QVector<QueryAndParameters> migrationQueries;
      QSqlRecord const brewLogColumns = q.driver()->record("brew_log");
      for (auto const & [oldName, newName] : {
         std::pair{"expected_volume_into_fermentor_l", "expected_volume_into_fv_l"},
         std::pair{"measured_volume_into_fermentor_l", "measured_volume_into_fv_l"}
      }) {
         if (brewLogColumns.contains(oldName)) {
            migrationQueries.append({QString("ALTER TABLE brew_log RENAME COLUMN %1 TO %2").arg(oldName, newName)});
         }
      }
      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Add:
    *          - "locked" flag to mash, boil and fermentation (see model/LockablePropertyBase.h)
    *          - "auto adjust" flag to mash
    *          - "amount fixed" and "infuse temp fixed" flags to mash_step
    *
    *        All of these default to false for existing records.
    *
    *        Add to recipe:
    *          - "target mash pH" (see Recipe::targetMashAcidity_pH), which is NULL (ie not set) for existing records,
    *            meaning water auto-adjust leaves acids alone
    *          - "water kept in sync" flag (see Recipe::waterKeptInSync), which is false for existing records
    *          - "FG calculation uses mash" flag (see Recipe::fgCalcUsesMash), which is false for existing records, so
    *            that upgrading does not change the FG (and ABV etc) of anyone's existing recipes
    *          - "wort clarity" (see Recipe::wortClarity), which is NULL (ie not set) for existing records
    *
    *        Add "measured wort clarity" to brew_log (see BrewLog::measuredWortClarity), and "krausen handling" to
    *        fermentation (see Fermentation::krausenHandling), both of which are NULL (ie not set) for existing records.
    *        (For both these and Recipe::wortClarity, not set means the SMPH IBU calculation assumes the same "average"
    *        values as before.)
    */
   bool migrate_to_23(Database & db, BtSqlQuery & q) {
      QString const boolType = db.getDbNativeTypeName<bool>();
      QVector<QueryAndParameters> const migrationQueries{
         {QString("ALTER TABLE mash         ADD COLUMN locked            %1").arg(boolType)},
         {QString("ALTER TABLE mash         ADD COLUMN auto_adjust       %1").arg(boolType)},
         {QString("ALTER TABLE boil         ADD COLUMN locked            %1").arg(boolType)},
         {QString("ALTER TABLE fermentation ADD COLUMN locked            %1").arg(boolType)},
         {QString("ALTER TABLE mash_step    ADD COLUMN amount_fixed      %1").arg(boolType)},
         {QString("ALTER TABLE mash_step    ADD COLUMN infuse_temp_fixed %1").arg(boolType)},
         {QString("UPDATE mash         SET locked = ?, auto_adjust = ?"            ), {QVariant{false}, QVariant{false}}},
         {QString("UPDATE boil         SET locked = ?"                             ), {QVariant{false}}},
         {QString("UPDATE fermentation SET locked = ?"                             ), {QVariant{false}}},
         {QString("UPDATE mash_step    SET amount_fixed = ?, infuse_temp_fixed = ?"), {QVariant{false}, QVariant{false}}},
         {QString("ALTER TABLE recipe ADD COLUMN target_mash_ph     %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE recipe ADD COLUMN water_kept_in_sync %1").arg(db.getDbNativeTypeName<bool>  ())},
         {QString("UPDATE recipe SET water_kept_in_sync = ?"), {QVariant{false}}},
         {QString("ALTER TABLE recipe ADD COLUMN fg_calc_uses_mash  %1").arg(db.getDbNativeTypeName<bool>  ())},
         {QString("UPDATE recipe SET fg_calc_uses_mash = ?"), {QVariant{false}}},
         {QString("ALTER TABLE recipe       ADD COLUMN wort_clarity          %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE brew_log     ADD COLUMN measured_wort_clarity %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("ALTER TABLE fermentation ADD COLUMN krausen_handling      %1").arg(db.getDbNativeTypeName<QString>())},
      };
      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief Add hop absorption rates for pellet and leaf hops to equipment (see Equipment::hopAbsorptionPellet_LKg and
    *        Equipment::hopAbsorptionLeaf_LKg).  For new equipment, not set means we use typical values.  However, for
    *        existing records, we set both rates to zero, so that upgrading does not change the volumes (and pre-boil
    *        sizes) of anyone's existing recipes.
    *
    *        Drop the mash tun weight and specific heat, and the unused "adjust for equipment" flag, from mash.  Where
    *        possible (ie where equipment only used with one mash), we copy figures across to equipment records.
    *        (Previously these mash figures were overrides for the equipment ones.)
    *
    *        Add "water treated separately" flag to recipe (see Recipe::waterTreatedSeparately), which is false for
    *        existing records.
    */
   bool migrate_to_24(Database & db, BtSqlQuery & q) {
      //
      // Migrate the "equipment override" fields on mash first.  This is the complicated bit.  Once it's done, we can
      // drop the columns and do the other simpler updates.
      //
      // Previously, if a recipe's equipment had a (separate) mash tun but not both its weight and specific heat, we
      // used the tun heat capacity from the recipe's mash instead -- ie mash weight × mash specific heat, with either
      // being missing counting as zero.  (We did NOT combine one figure from the equipment with one from the mash.)
      // Now, with the figures only on the equipment, an equipment record without both figures gives a heat capacity
      // of zero.
      //
      // So, to avoid changing the strike temperatures of existing recipes, where the equipment doesn't have both
      // figures and the mash does, we copy both mash figures to the equipment (replacing any single figure already
      // there, as it wasn't being used).  Where the mash doesn't have both figures, the heat capacity was zero before
      // and will be zero after, so we leave the equipment alone.  We can only change the equipment where it won't
      // change things for other recipes, ie where every (non-deleted) recipe using the equipment has the same
      // (effective) mash tun figures.  Typically, this means the equipment is used by only one recipe, but it also
      // covers, eg, several versions of a recipe that share a mash.
      //
      // Where the equipment already has both figures, they are what we have been using, so we leave the equipment
      // alone.  Similarly, where the mash happens in the kettle (ie the equipment has no separate mash tun), as we
      // ignored the mash figures in that case.
      //
      // In all cases where we can't copy mash figures to the equipment, we log a warning, as we are discarding a small
      // amount of user data.  (We don't however do this for deleted mashes or ones that are not used in any recipe,
      // because, in those cases, none of the data on the to-be-dropped columns is being used for anything.)
      //
      // For the mash figures, we treat zero the same as not set, as a zero weight or specific heat just means the tun
      // gets ignored.  For the equipment, we need to distinguish zero from not set, because what matters is whether
      // both figures were set (and therefore used).
      //

      struct TunFigures {
         std::optional<double> weight_kg;
         std::optional<double> specificHeat_calGC;
         bool isEmpty() const { return !weight_kg && !specificHeat_calGC; }
      };
      auto sameFigures = [](TunFigures const & lhs, TunFigures const & rhs) {
         return Utils::AutoCompare(lhs.weight_kg         , rhs.weight_kg         ) &&
                Utils::AutoCompare(lhs.specificHeat_calGC, rhs.specificHeat_calGC);
      };
      auto figuresAsString = [](TunFigures const & figures) {
         return QString("weight %1, specific heat %2").arg(
            figures.weight_kg          ? QString("%1 kg"         ).arg(*figures.weight_kg         ) : QString("not set"),
            figures.specificHeat_calGC ? QString("%1 cal/(g·°C)").arg(*figures.specificHeat_calGC) : QString("not set")
         );
      };

      //
      // Normally we would try to update everything directly with SQL.  But, here, the logic is a bit more involved, so
      // it's easier to read in all the relevant mashes, recipes and equipment records.  (Obviously we only need to
      // read in the fields we care about.)
      //
      // We want the non-deleted mashes that are used in at least one non-deleted recipe.  For each such mash, in each
      // recipe it's used in we want the (non-deleted) equipment (if any) used by that recipe.
      //
      // Note that we do NOT restrict ourselves here to mashes with a valid tun weight and/or specific heat set.  If we
      // did, we would not see recipes whose mash has no tun figures, and so we would not know that an equipment
      // record is shared between such a recipe and one whose mash does have tun figures.  (In that case, copying the
      // figures to the equipment would change things for the former recipe.)
      //
      // Similarly, we take the equipment ID from the equipment table rather than the recipe table, so that a recipe
      // whose equipment has been deleted is treated as not having any equipment.
      //
      // (Note below that we use `some_table.deleted IS NOT TRUE` rather than `NOT some_table.deleted` because, when the
      // column is NULL, the former evaluates to TRUE, whereas the latter gives FALSE.)
      //
      if (
         !executeQuery(
            q,
            "SELECT recipe.id AS recipe_id, "
                   "recipe.mash_id, "
                   "equipment.id AS equipment_id, "
                   "mash.name AS mash_name, "
                   "recipe.name AS recipe_name, "
                   "equipment.name AS equipment_name, "
                   // Non-positive weights are invalid
                   "CASE WHEN mash.tun_weight_kg > 0 "
                        "THEN mash.tun_weight_kg "
                        "ELSE NULL "
                   "END AS tun_weight_kg, "
                   // Non-positive specific heat capacities are also invalid
                   "CASE WHEN mash.tun_specific_heat_calgc > 0 "
                        "THEN mash.tun_specific_heat_calgc "
                        "ELSE NULL "
                   "END AS tun_specific_heat_calgc, "
                   "equipment.mash_tun_volume_l, "
                   "equipment.mash_tun_weight_kg, "
                   "equipment.mash_tun_specific_heat_calgc "
            "FROM mash "
                  // Inner join gives us a result row for each recipe corresponding with a matching mash record
                  "INNER JOIN recipe "
                          "ON recipe.mash_id = mash.id "
                  // Left join gives us a result row even when there is no matching equipment record
                  "LEFT JOIN equipment "
                         "ON recipe.equipment_id = equipment.id "
                        "AND equipment.deleted IS NOT TRUE "
            "WHERE mash.deleted IS NOT TRUE " // Don't care about deleted mashes
            "AND   recipe.deleted IS NOT TRUE ", // Don't care about mashes used in deleted recipes
            {}
         )
      ) {
         return false;
      }
      struct MashInfo {
         QString name;
         TunFigures figures;
      };
      QMap<int, MashInfo> mashes;
      struct EquipmentInfo {
         QString name;
         bool mashesInKettle;
         // Here we need to distinguish between zero and not set, so these are unaltered from the DB
         std::optional<double> weight_kg;
         std::optional<double> specificHeat_calGC;
         // IDs of the non-deleted recipes using this equipment
         QList<int> recipeIds = {};
      };
      QMap<int, EquipmentInfo> equipments;
      struct RecipeInfo {
         QString name;
         // Although we could make this std::optional<int>, look-ups into equipments are simpler if we leave it as int
         // with -1 sentinel value for null.
         int equipmentId;
         int mashId;
      };
      QMap<int, RecipeInfo> recipes;
      while (q.next()) {
         int const mashId = q.value("mash_id").toInt();
         if (!mashes.contains(mashId)) {
            mashes.insert(
               mashId,
               MashInfo{
                  .name    = q.value("mash_name").toString(),
                  .figures = {
                     .weight_kg          = Optional::optFromRaw<double>(q.value("tun_weight_kg")),
                     .specificHeat_calGC = Optional::optFromRaw<double>(q.value("tun_specific_heat_calgc"))
                  }
               }
            );
         }
         int const recipeId = q.value("recipe_id").toInt();
         std::optional<int> const equipmentId = Optional::optFromRaw<int>(q.value("equipment_id"));
         if (equipmentId) {
            if (!equipments.contains(*equipmentId)) {
               equipments.insert(
                  *equipmentId,
                  EquipmentInfo{
                     .name               = q.value("equipment_name").toString(),
                     // Same logic as Equipment::mashesInKettle
                     .mashesInKettle     = q.value("mash_tun_volume_l").toDouble() <= 0.0,
                     .weight_kg          = Optional::optFromRaw<double>(q.value("mash_tun_weight_kg")),
                     .specificHeat_calGC = Optional::optFromRaw<double>(q.value("mash_tun_specific_heat_calgc"))
                  }
               );
            }
            // NB: QMap::value() returns a copy, so we must use operator[] here to modify the stored record
            equipments[*equipmentId].recipeIds.append(recipeId);
         }
         if (!recipes.contains(recipeId)) {
            recipes.insert(
               recipeId,
               RecipeInfo{.name        = q.value("recipe_name").toString(),
                          .equipmentId = equipmentId.value_or(-1),
                          .mashId      = mashId}
            );
         }
      }

      auto describeRecipe = [&mashes, &figuresAsString](int        const   recipeId,
                                                        RecipeInfo const & recipe) {
         return QString("recipe #%1 (%2), mash #%3 (%4): %5").arg(
            QString::number(recipeId),
            recipe.name,
            QString::number(recipe.mashId),
            mashes.value(recipe.mashId).name,
            figuresAsString(mashes.value(recipe.mashId).figures)
         );
      };

      //
      // We have to work out what to keep and what we have to discard.  In the latter case, we log warnings, since
      // we're discarding user data that could have an effect on a recipe.  (We hope and believe this is somewhere
      // between no cases and very few.)  Note that, since we read in all recipes above, not just the ones whose mash
      // has tun figures, we have to be careful only to log about mashes that actually have figures to discard.
      //
      // Start by noting mashes used on recipes with no equipment set.  There's nowhere to copy the mash record's
      // tun_weight_kg and tun_specific_heat_calgc columns, so we'll discard them.  (We don't have anywhere near
      // enough information to create a new equipment record here, so that's not an option either.)
      //
      auto logDiscarding = [](QString const & what, QString const & reason) {
         qWarning().noquote() << Q_FUNC_INFO << "Discarding mash tun figures for" << what << "as" << reason;
         return;
      };
      for (auto const & [recipeId, recipe] : recipes.asKeyValueRange()) {
         if (recipe.equipmentId <= 0 && !mashes.value(recipe.mashId).figures.isEmpty()) {
            logDiscarding(describeRecipe(recipeId, recipe), "the recipe has no equipment to which to copy them");
         }
      }

      //
      // Now go through all the equipments to find which ones we can safely copy the mash "override" figures into...
      //
      QVector<QueryAndParameters> updateQueries;
      for (auto const & [equipmentId, equipment] : equipments.asKeyValueRange()) {
         //
         // Get the distinct sets of effective mash tun figures for the recipes using this equipment.  As explained
         // above, a mash with only one figure gave the same (zero) heat capacity as a mash with none, so both count as
         // "no figures" here.  And "no figures" counts as a distinct set, because a recipe whose mash has no tun
         // figures will have been using whatever is (or isn't) on the equipment.
         //
         // We also make a note of the recipes whose mashes have figures, for logging.
         //
         auto effectiveFigures = [](TunFigures const & figures) {
            return (figures.weight_kg && figures.specificHeat_calGC) ? figures : TunFigures{};
         };
         QList<TunFigures> distinctFigures;
         QStringList recipeDescriptions;
         for (int const recipeId : equipment.recipeIds) {
            RecipeInfo const & recipe = recipes[recipeId];
            TunFigures const figures = mashes.value(recipe.mashId).figures;
            if (!figures.isEmpty()) {
               recipeDescriptions.append(describeRecipe(recipeId, recipe));
            }
            TunFigures const effective = effectiveFigures(figures);
            if (std::none_of(distinctFigures.cbegin(),
                             distinctFigures.cend(),
                             [&](TunFigures const & ff) { return sameFigures(ff, effective); })) {
               distinctFigures.append(effective);
            }
         }

         if (recipeDescriptions.isEmpty()) {
            // None of the recipes using this equipment has a mash with tun figures, so there is nothing to do
            continue;
         }

         QString const equipmentDescription = QString("equipment #%1 (%2), which has %3").arg(
            QString::number(equipmentId),
            equipment.name,
            figuresAsString(TunFigures{equipment.weight_kg, equipment.specificHeat_calGC})
         );

         if (equipment.mashesInKettle) {
            logDiscarding(recipeDescriptions.join("; "),
                          equipmentDescription + ", has no separate mash tun (so the figures were not being used)");
            continue;
         }

         if (equipment.weight_kg && equipment.specificHeat_calGC) {
            //
            // The equipment figures are the ones we have been using, so we leave the equipment alone.  We only need
            // to warn if we are discarding mash figures that are different from what's on the equipment.
            //
            TunFigures const equipmentFigures{positiveOnly(equipment.weight_kg),
                                              positiveOnly(equipment.specificHeat_calGC)};
            for (int const recipeId : equipment.recipeIds) {
               RecipeInfo const & recipe = recipes[recipeId];
               TunFigures const figures = mashes.value(recipe.mashId).figures;
               if (!figures.isEmpty() && !sameFigures(figures, equipmentFigures)) {
                  logDiscarding(describeRecipe(recipeId, recipe),
                                equipmentDescription + ", which are the ones that were being used");
               }
            }
            continue;
         }

         //
         // We can only copy the mash figures to the equipment if doing so does not change things for any of the
         // recipes using the equipment.
         //
         if (distinctFigures.size() > 1) {
            logDiscarding(recipeDescriptions.join("; "),
                          equipmentDescription + ", is shared by recipes with different mash tun figures");
            continue;
         }

         TunFigures const & figures = distinctFigures.first();
         if (figures.isEmpty()) {
            // Mash(es) only have one of the two figures, so they weren't being used (and nor were the equipment ones)
            logDiscarding(recipeDescriptions.join("; "),
                          equipmentDescription + ", and the mash does not have both figures (so they were not being "
                          "used)");
            continue;
         }

         qInfo().noquote() << QString{"%1 Setting tun figures on %2 to %3, from mash tun figures for %4"}.arg(
            Q_FUNC_INFO, equipmentDescription, figuresAsString(figures), recipeDescriptions.join("; ")
         );
         updateQueries.append(
            {QString("UPDATE equipment SET mash_tun_weight_kg = ?, mash_tun_specific_heat_calgc = ? WHERE id = ?"),
             {QVariant{*figures.weight_kg}, QVariant{*figures.specificHeat_calGC}, QVariant{equipmentId}}}
         );
      }

      if (!updateQueries.isEmpty() && !executeSqlQueries(q, updateQueries)) {
         return false;
      }

      //
      // Now we can do the more straightforward database updates
      //
      QVector<QueryAndParameters> const migrationQueries{
         {QString("ALTER TABLE equipment ADD COLUMN hop_absorption_pellet_lkg %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE equipment ADD COLUMN hop_absorption_leaf_lkg   %1").arg(db.getDbNativeTypeName<double>())},
         {QString("UPDATE equipment SET hop_absorption_pellet_lkg = ?, hop_absorption_leaf_lkg = ?"),
          {QVariant{0.0}, QVariant{0.0}}},
         //
         // The notes on the example mash profiles in DefaultContent006-MashAndWaterProfiles.beer (first loaded in v5.3.0)
         // told users to click "Adjust Mash…" on the recipe's Mash tab, but there is no such button.  Correct the notes on
         // the profiles already in the database (and any copies of them).  REPLACE() works the same in SQLite and
         // PostgreSQL, and does nothing to notes that don't contain the old text.
         //
         {QString("UPDATE mash SET notes = REPLACE(notes, ?, ?)"),
          {QVariant{QString::fromUtf8("select it on a recipe's Mash tab and click \"Adjust Mash\u2026\".")},
           QVariant{QString::fromUtf8("select it on a recipe's Mash tab, click the edit button next to it, then click "
                                      "\"Auto-Adjust\" in the mash editor.")}}},
         {QString("ALTER TABLE mash DROP COLUMN tun_weight_kg")},
         {QString("ALTER TABLE mash DROP COLUMN tun_specific_heat_calgc")},
         {QString("ALTER TABLE mash DROP COLUMN equip_adjust")},
         //
         // "Water treated separately" flag on recipe (see Recipe::waterTreatedSeparately).  Existing recipes have it off,
         // ie all the water is treated together, which is what we always assumed before.
         //
         {QString("ALTER TABLE recipe ADD COLUMN water_treated_separately %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("UPDATE recipe SET water_treated_separately = ?"), {QVariant{false}}},
      };
      return executeSqlQueries(q, migrationQueries);
   }

   /**
    * \brief In various releases (eg Brewtarget 4.0.0 to 4.0.15 and 5.2.0 to 5.4.1), every accented character in
    *        DefaultContent001-OriginalDefaultData.xml had been replaced by the three bytes EF BF BD (which is how UTF-8
    *        encodes U+FFFD REPLACEMENT CHARACTER).  As the file was marked as ISO-8859-1, these got read in as "ï¿½",
    *        so we ended up with, eg, a style called "Kï¿½lsch".  Here, we repair the records that were read in from
    *        those files.
    *
    *        We can't tell from "ï¿½" what the original character was.  But there are not that many affected words, and
    *        each damaged word corresponds to only one correct one, so we just need a list of the correct words.  It
    *        covers all the versions of the file that were released.  Anything else containing "ï¿½" is left alone.
    */
   bool repairDefaultContentAccents(BtSqlQuery & q) {
      static QString const damagedCharacter{"ï¿½"};

      //
      // We try the longest words first because some short ones could match part of a longer one.  "Nøgne ø" etc are here
      // because, on its own, a one-letter word would be ambiguous.
      //
      static QStringList const correctWords{
         "Característica", "contribuição", "fermentações", "Blackprinz®", "Reichelbräu", "fermentação", "É excelente",
         "Austríacos", "Bürgerbräu", "Düsseldorf", "Köstritzer", "Tolerância", "alcoólicas", "aromáticos",
         "défécation", "floculação", "sulfúricos", "Autêntica", "Barriquée", "Füchschen", "Löwenbräu", "Malzmühle",
         "Mönchshof", "Naturtrüb", "Schlösser", "Schlüssel", "aplicação", "atenuação", "fenólicos", "kräusened",
         "maturação", "Clássica", "Hefetrüb", "Münchner", "cítricas", "incrível", "primária", "produção", "sensação",
         "versátil", "Benoîte", "Curaçao", "Fantôme", "Grains®", "Hofbräu", "Mélilot", "Méthode", "Münster",
         "Nøgne ø", "balanço", "É capaz", "ésteres", "Erezée", "Kölsch", "Märzen", "Rübæus", "Tröegs", "alemãs",
         "ambrée", "espaço", "lúpulo", "mantém", "Bière", "Cuvée", "Julöl", "König", "Média", "Rosée", "média",
         "porém", "Âmbar", "Ótimo", "Bräu", "Früh", "Köln", "Noël", "Nöel", "René", "após", "12°", "até", "são", "°C",
      };

      static QList<std::pair<QString, QString>> const damagedToCorrect = [] {
         static QRegularExpression const nonAscii{"[^\\x00-\\x7F]"};
         QList<std::pair<QString, QString>> replacements;
         for (QString const & correct : correctWords) {
            replacements.append({QString{correct}.replace(nonAscii, damagedCharacter), correct});
         }
         std::stable_sort(replacements.begin(),
                          replacements.end(),
                          [](auto const & lhs, auto const & rhs) { return lhs.first.size() > rhs.first.size(); });
         return replacements;
      }();

      //
      // These are the only columns that are affected.  (PROFILE in BeerXML is stored in the flavor column.)
      //
      struct TableAndColumn {
         QString tableName;
         QString columnName;
      };
      for (auto const & [tableName, columnName] : {TableAndColumn{"style"      , "name"       },
                                                   TableAndColumn{"style"      , "examples"   },
                                                   TableAndColumn{"style"      , "flavor"     },
                                                   TableAndColumn{"style"      , "ingredients"},
                                                   TableAndColumn{"style"      , "notes"      },
                                                   TableAndColumn{"fermentable", "notes"      },
                                                   TableAndColumn{"yeast"      , "best_for"   },
                                                   TableAndColumn{"yeast"      , "notes"      }}) {
         bool const isName = (columnName == "name");
         if (!executeQuery(q, QString{"SELECT id, %1 FROM %2 ORDER BY id"}.arg(columnName, tableName), {})) {
            return false;
         }
         QMap<int, QString> damagedValues;
         QSet<QString> undamagedValues;
         while (q.next()) {
            QString const value = q.value(1).toString();
            if (value.contains(damagedCharacter)) {
               damagedValues.insert(q.value(0).toInt(), value);
            } else if (isName) {
               undamagedValues.insert(value);
            }
         }

         QVector<QueryAndParameters> updateQueries;
         for (auto const & [id, damagedValue] : damagedValues.asKeyValueRange()) {
            QString value = damagedValue;
            for (auto const & [damaged, correct] : damagedToCorrect) {
               value.replace(damaged, correct);
            }
            if (value == damagedValue) {
               continue;
            }
            if (isName) {
               //
               // The user might well already have, eg, "Kölsch" from another version of the default content.  In that case we
               // do the same as we would when importing, ie call the repaired one "Kölsch (1)".
               //
               while (undamagedValues.contains(value)) {
                  NamedEntity::modifyClashingName(value);
               }
               undamagedValues.insert(value);
               qInfo() << Q_FUNC_INFO << "Renaming" << tableName << "#" << id << "from" << damagedValue << "to" << value;
            }
            updateQueries.append({QString{"UPDATE %1 SET %2 = ? WHERE id = ?"}.arg(tableName, columnName),
                                  {QVariant{value}, QVariant{id}}});
         }
         if (!executeSqlQueries(q, updateQueries)) {
            return false;
         }
      }
      return true;
   }

   /**
    * \brief Used by \c correctSuppliedMashes and \c correctSuppliedExtractRecipes to get a query to increase the
    *        pre-boil size of a recipe, provided it is what we shipped, and the boil is neither locked nor shared with
    *        another recipe.
    */
   QueryAndParameters increasePreBoilSize(int const recipeId, double const shipped_l, double const increase_l) {
      return {
         QString("UPDATE boil SET pre_boil_size_l = ? "
                 "WHERE id = (SELECT boil_id FROM recipe WHERE id = ?) "
                 "AND ABS(pre_boil_size_l - ?) < 0.001 "
                 "AND (locked IS NULL OR locked = ?) "
                 "AND NOT EXISTS (SELECT 1 FROM recipe WHERE recipe.boil_id = boil.id AND recipe.id <> ?)"),
         {QVariant{shipped_l + increase_l},
          QVariant{recipeId},
          QVariant{shipped_l},
          QVariant{false},
          QVariant{recipeId}}
      };
   }

   /**
    * \brief The Canadian Homebrewers Association recipes in the default content (from Brewken/Brewtarget 5.2.0 to
    *        5.4.1, all of which had the same version of DefaultContent005-Fermentables-Recipes.beer) had no sparge
    *        steps, so did not have enough water, and the one equipment profile they used had no evaporation rate.
    *        Here, we make the same corrections to the user's copies as we made in that file.
    *
    *        We also correct the sparge amount of Bt: American Barleywine, which didn't allow for wort lost with the
    *        hops.
    *
    *        We are changing things the user might have edited, so we only touch a mash if:
    *          - its steps are exactly what we shipped;
    *          - it is not locked; and
    *          - every recipe using it is unlocked and has the batch size we shipped.  (There has to be at least one
    *            such recipe.)
    *
    *        Similarly, we only set the evaporation rate if it's not set, the losses on the equipment are what we
    *        shipped, and the equipment is only used by recipes whose mashes we corrected.  (Otherwise we'd be changing
    *        the calculations for the user's own recipes.)
    *
    *        NB: The values here are deliberately hard-coded, rather than read from the default content file, so that
    *            this migration does not change if that file changes in future.
    */
   bool correctSuppliedMashes(BtSqlQuery & q) {
      struct Step {
         QString type;
         double  amount_l;
         double  temp_c;
         double  time_mins;
         int     id = 0; // Only set for steps we read from the DB
      };
      struct Correction {
         QString     recipeName; // Just for logging.  It doesn't matter if the user renamed the recipe.
         double      batchSize_l;
         QList<Step> shippedSteps;
         QString     spargeName;
         double      spargeAmount_l;
         double      extraForHops_l = 0.0; // See below
         double      shippedPreBoil_l = 0.0; // Only needed if extraForHops_l is set
         QString     spargeDescription = "Add %1 L of water at 76 C";
         bool        hasSparge = false; // If set, the last of shippedSteps is the sparge, and we just change its amount
      };
      //
      // For Love Lies Bleeding (Blue), we now supply it with 16.7 L of sparge water, to allow for wort lost with the
      // hops.  But, for any equipment that existed before we introduced hop absorption, migrate_to_24 set it to 0.  In
      // that case, 15.5 L is the right amount.  (The other recipes have few enough hops that it doesn't matter.)
      // Similarly for Bt: American Barleywine, where the amount we shipped is right if hop absorption is 0.
      //
      static QList<Correction> const corrections{
         {.recipeName = "Betty Blonde", .batchSize_l = 19.0,
          .shippedSteps = {{.type = "infusion", .amount_l = 11.4752, .temp_c = 68.0, .time_mins = 60.0}},
          .spargeName = "Batch Sparge", .spargeAmount_l = 18.9},
         {.recipeName = "Darkness English Porter", .batchSize_l = 19.0,
          .shippedSteps = {{.type = "infusion", .amount_l = 11.8142, .temp_c = 66.0, .time_mins = 60.0}},
          .spargeName = "Batch Sparge", .spargeAmount_l = 18.7},
         {.recipeName = "Catalina Wine Mixer", .batchSize_l = 19.0,
          .shippedSteps = {{.type = "infusion", .amount_l = 10.8754, .temp_c = 64.0, .time_mins = 90.0}},
          .spargeName = "Fly Sparge", .spargeAmount_l = 18.3},
         {.recipeName = "Love Lies Bleeding (Blue)", .batchSize_l = 19.0,
          .shippedSteps = {{.type = "infusion", .amount_l = 17.1249, .temp_c = 67.0, .time_mins = 60.0}},
          .spargeName = "Fly Sparge", .spargeAmount_l = 15.5, .extraForHops_l = 1.2,
          .shippedPreBoil_l = 24.7931},
         {.recipeName = "Oneborg Pilsner", .batchSize_l = 20.0,
          .shippedSteps = {{.type = "infusion"   , .amount_l = 17.2644  , .temp_c = 66.0, .time_mins = 60.0},
                           {.type = "temperature", .amount_l =  4.79e-05, .temp_c = 76.0, .time_mins =  1.0}},
          .spargeName = "Fly Sparge", .spargeAmount_l = 9.7,
          .spargeDescription = "Add %1 L of water at 76 C, or add it to the mash after doughing in (see the "
                               "notes for this mash)"},
         {.recipeName = "Temperanceville Tropical Stout", .batchSize_l = 19.0,
          .shippedSteps = {{.type = "infusion", .amount_l = 12.8571, .temp_c = 68.8889, .time_mins = 45.0}},
          .spargeName = "Fly Sparge", .spargeAmount_l = 17.7},
         {.recipeName = "Lemondrop Saison", .batchSize_l = 13.2489, // 3.5 US gallons
          .shippedSteps = {{.type = "infusion", .amount_l = 8.05302, .temp_c = 66.0, .time_mins = 60.0}},
          .spargeName = "Fly Sparge", .spargeAmount_l = 15.7},
         {.recipeName = "Ginger Beer-Beer", .batchSize_l = 19.0,
          .shippedSteps = {{.type = "infusion", .amount_l = 11.694, .temp_c = 65.0, .time_mins = 75.0}},
          .spargeName = "Fly Sparge", .spargeAmount_l = 17.8},
         {.recipeName = "Diamond Park Mild", .batchSize_l = 19.0,
          .shippedSteps = {{.type = "infusion", .amount_l = 8.0463, .temp_c = 69.0, .time_mins = 45.0}},
          .spargeName = "Fly Sparge", .spargeAmount_l = 20.0},
         {.recipeName = "Bt: American Barleywine", .batchSize_l = 20.8198,
          .shippedSteps = {{.type = "infusion", .amount_l = 28.8342, .temp_c = 65.0, .time_mins = 90.0},
                           {.type = "infusion", .amount_l =  8.4263, .temp_c = 74.0, .time_mins = 15.0}},
          .spargeName = "Final Batch Sparge", .spargeAmount_l = 8.4263, .extraForHops_l = 1.59,
          .shippedPreBoil_l = 25.5515, .hasSparge = true},
      };
      auto isSame = [](double const lhs, double const rhs) { return std::abs(lhs - rhs) < 0.001; };

      //
      // Get all the steps of every mash.  NB: Doing the comparisons here rather than in SQL is simpler, and means we
      // don't have to worry about differences between databases (eg in how they store booleans).
      //
      QMap<int, QList<Step>> mashSteps;
      if (!executeQuery(q,
                        "SELECT mash_id, mstype, amount_l, step_temp_c, step_time_mins, deleted, id FROM mash_step "
                        "WHERE mash_id IS NOT NULL ORDER BY mash_id, step_number",
                        {})) {
         return false;
      }
      while (q.next()) {
         if (!q.value(5).toBool()) {
            mashSteps[q.value(0).toInt()].append({.type      = q.value(1).toString(),
                                                  .amount_l  = q.value(2).toDouble(),
                                                  .temp_c    = q.value(3).toDouble(),
                                                  .time_mins = q.value(4).toDouble(),
                                                  .id        = q.value(6).toInt()});
         }
      }

      struct RecipeDetails {
         int    id;
         double batchSize_l;
         int    mashId;
         int    equipmentId;   // 0 if none
         bool   losesHopWort;  // Has equipment on which hop absorption is not 0.  ("Not set" means we use the default.)
         bool   locked;        // Either the recipe or its mash is locked
      };
      QList<RecipeDetails> recipes;
      if (!executeQuery(q,
                        "SELECT recipe.batch_size, recipe.mash_id, recipe.equipment_id, recipe.locked, mash.locked, "
                               "recipe.deleted, equipment.hop_absorption_pellet_lkg, recipe.id "
                        "FROM recipe "
                        "LEFT JOIN mash ON mash.id = recipe.mash_id "
                        "LEFT JOIN equipment ON equipment.id = recipe.equipment_id "
                        "ORDER BY recipe.id",
                        {})) {
         return false;
      }
      while (q.next()) {
         if (!q.value(5).toBool()) {
            int const equipmentId = q.value(2).toInt();
            recipes.append({.id           = q.value(7).toInt(),
                            .batchSize_l  = q.value(0).toDouble(),
                            .mashId       = q.value(1).toInt(),
                            .equipmentId  = equipmentId,
                            .losesHopWort = equipmentId > 0 && (q.value(6).isNull() || q.value(6).toDouble() > 0.0),
                            .locked       = q.value(3).toBool() || q.value(4).toBool()});
         }
      }

      QVector<QueryAndParameters> updateQueries;
      QSet<int> correctedMashIds;
      for (auto ii = mashSteps.cbegin(); ii != mashSteps.cend(); ++ii) {
         int         const   mashId = ii.key();
         QList<Step> const & steps  = ii.value();
         auto const correction = std::find_if(
            corrections.cbegin(),
            corrections.cend(),
            [&](Correction const & candidate) {
               return std::equal(steps.cbegin(), steps.cend(),
                                 candidate.shippedSteps.cbegin(), candidate.shippedSteps.cend(),
                                 [&](Step const & lhs, Step const & rhs) {
                                    return lhs.type == rhs.type &&
                                           isSame(lhs.amount_l , rhs.amount_l) &&
                                           isSame(lhs.temp_c   , rhs.temp_c) &&
                                           isSame(lhs.time_mins, rhs.time_mins);
                                 });
            }
         );
         if (correction == corrections.cend()) {
            continue;
         }

         bool usedByRecipe = false;
         bool usedByChangedRecipe = false;
         double spargeAmount_l = correction->spargeAmount_l;
         QVector<QueryAndParameters> preBoilQueries;
         for (auto const & recipe : recipes) {
            if (recipe.mashId == mashId) {
               usedByRecipe = true;
               if (recipe.locked || !isSame(recipe.batchSize_l, correction->batchSize_l)) {
                  usedByChangedRecipe = true;
               }
               if (recipe.losesHopWort && correction->extraForHops_l > 0.0) {
                  spargeAmount_l = correction->spargeAmount_l + correction->extraForHops_l;
                  preBoilQueries.append(
                     increasePreBoilSize(recipe.id, correction->shippedPreBoil_l, correction->extraForHops_l)
                  );
               }
            }
         }
         if (!usedByRecipe || usedByChangedRecipe) {
            qInfo() <<
               Q_FUNC_INFO << "Not correcting mash #" << mashId << "(from" <<
               correction->recipeName << ") as it is" <<
               (usedByRecipe ? "used in a changed or locked recipe" : "not used");
            continue;
         }

         updateQueries.append(preBoilQueries);
         if (correction->hasSparge) {
            if (spargeAmount_l > correction->spargeAmount_l) {
               qInfo() <<
                  Q_FUNC_INFO << "Correcting sparge amount for mash #" << mashId << "from" << correction->recipeName;
               updateQueries.append({QString("UPDATE mash_step SET amount_l = ? WHERE id = ?"),
                                     {QVariant{spargeAmount_l}, QVariant{steps.last().id}}});
            }
            continue;
         }

         qInfo() << Q_FUNC_INFO << "Adding missing sparge step to mash #" << mashId << "from" << correction->recipeName;
         correctedMashIds.insert(mashId);
         updateQueries.append({
            QString("INSERT INTO mash_step ("
                       "name, deleted, mash_id, step_number, mstype, amount_l, step_temp_c, step_time_mins, "
                       "description, amount_fixed, infuse_temp_fixed"
                    ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"),
            {QVariant{correction->spargeName},
             QVariant{false},
             QVariant{mashId},
             QVariant{static_cast<int>(steps.size()) + 1},
             QVariant{QString{"sparge"}},
             QVariant{spargeAmount_l},
             QVariant{76.0},
             QVariant{15.0},
             QVariant{correction->spargeDescription.arg(spargeAmount_l)},
             QVariant{false},
             QVariant{false}}
         });
      }

      //
      // Of the equipment used with the mashes we corrected, find what isn't used for anything else
      //
      QSet<int> equipmentIds;
      for (auto const & recipe : recipes) {
         if (recipe.equipmentId > 0 && correctedMashIds.contains(recipe.mashId)) {
            equipmentIds.insert(recipe.equipmentId);
         }
      }
      for (auto const & recipe : recipes) {
         if (!correctedMashIds.contains(recipe.mashId)) {
            equipmentIds.remove(recipe.equipmentId);
         }
      }
      for (int const equipmentId : equipmentIds) {
         // Per comments in Equipment::setKettleEvaporationPerHour_l, evap_rate is the same thing as a percentage of the
         // boil size.
         updateQueries.append({
            QString("UPDATE equipment SET "
                    "kettle_evaporation_per_hour_l = 3.0, "
                    "evap_rate = 300.0 / NULLIF(kettle_boil_size_l, 0) "
                    "WHERE id = ? "
                    "AND kettle_evaporation_per_hour_l IS NULL "
                    "AND ABS(kettle_trub_chiller_loss_l - 2.83906) < 0.001 "
                    "AND ABS(mash_tun_loss_l - 0.946353) < 0.001"),
            {QVariant{equipmentId}}
         });
      }
      return executeSqlQueries(q, updateQueries);
   }

   /**
    * \brief The "Bt: ... - Extract" recipes in the default content (up to and including version 5.4.1) had two errors:
    *
    *          - From version 4.0.12, all their hops had a BeerXML "USE" of "Aroma" instead of "Boil".  Depending on
    *            which version of the software read them in, they ended up as one of the following:
    *             + Added at the start of the boil, because they have a duration but no "add at" time.  So late hops
    *               give far too many IBUs.
    *             + Added after the boil, with the right "add at" time but in the post-boil step (eg because the hops
    *               were read in by version 4.0.x, and we interpreted "Aroma" in migrate_to_11).  So bittering hops
    *               give hardly any IBUs.
    *
    *          - There was not enough top-up water in the kettle, because it did not allow for wort absorbed by the
    *            steeping grains.  Nor did it allow for wort lost with the hops -- which, per comment in \c
    *            correctSuppliedMashes, we only want to do if there is a non-zero hop absorption on the equipment.
    *
    *        As in \c correctSuppliedMashes, we only want to change things that the user hasn't.  So we ignore locked
    *        recipes, and ones where the batch size is not what we shipped.  Then we deal separately with the two
    *        errors:
    *          - We only correct the hops if they are all there, with the amounts and (incorrectly recorded) times that
    *            we shipped, and there are no others.
    *          - We only correct the top-up water if it is what we shipped.
    *
    *        Some of these recipes have only one hop, which might not be enough to tell them apart from something the
    *        user created.  So, unlike in \c correctSuppliedMashes, we need the name of the recipe to match.
    *
    *        This needs to be called after we have moved top-up water from equipment to recipe.
    */
   bool correctSuppliedExtractRecipes(BtSqlQuery & q) {
      struct HopAddition {
         double quantity_kg;
         double time_mins; // Before the end of the boil
         int    id = 0;    // Only set for hop additions we read from the DB
      };
      struct Correction {
         QString            name;
         double             shippedTopUp_l;
         double             correctTopUp_l; // If there's no hop absorption ...
         double             lostWithHops_l; // ... otherwise, we need to add this as well
         QList<HopAddition> hops;
      };
      static constexpr double shippedBatchSize_l = 20.8198; // 5.5 US gallons
      static constexpr double shippedPreBoil_l   = 23.6588; // 6.25 US gallons
      static QList<Correction> const corrections{
         {.name = "Bt: American Barleywine - Extract",
          .shippedTopUp_l = 18.6772, .correctTopUp_l = 19.78, .lostWithHops_l = 1.59,
          .hops = {{0.0283,  0.0}, {0.0425,  0.0}, {0.0425,  0.0}, {0.1134, 60.0}}},
         {.name = "Bt: American IPA - Extract",
          .shippedTopUp_l = 21.4254, .correctTopUp_l = 22.04, .lostWithHops_l = 0.83,
          .hops = {{0.0340, 60.0}, {0.0283, 10.0}, {0.0283,  5.0}, {0.0283,  0.0}}},
         {.name = "Bt: American Pale Ale - Extract",
          .shippedTopUp_l = 22.0008, .correctTopUp_l = 22.37, .lostWithHops_l = 0.52,
          .hops = {{0.0142,  0.0}, {0.0142,  0.0}, {0.0170, 60.0}, {0.0142, 10.0}, {0.0142, 10.0}}},
         {.name = "Bt: Belgian Blonde Ale - Extract",
          .shippedTopUp_l = 21.3005, .correctTopUp_l = 21.55, .lostWithHops_l = 0.40,
          .hops = {{0.0567, 60.0}}},
         {.name = "Bt: Berliner Weisse - Extract",
          .shippedTopUp_l = 22.5156, .correctTopUp_l = 22.52, .lostWithHops_l = 0.15,
          .hops = {{0.0213, 15.0}}},
         {.name = "Bt: Blonde Ale - Extract",
          .shippedTopUp_l = 22.0576, .correctTopUp_l = 22.30, .lostWithHops_l = 0.24,
          .hops = {{0.0340, 60.0}}},
         {.name = "Bt: California Common - Extract",
          .shippedTopUp_l = 21.9781, .correctTopUp_l = 22.78, .lostWithHops_l = 0.71,
          .hops = {{0.0425, 15.0}, {0.0170, 60.0}, {0.0425,  1.0}}},
         {.name = "Bt: Extra Special Bitter - Extract",
          .shippedTopUp_l = 21.8721, .correctTopUp_l = 22.24, .lostWithHops_l = 0.67,
          .hops = {{0.0283,  0.0}, {0.0680, 60.0}}},
         {.name = "Bt: Nut Brown - Extract",
          .shippedTopUp_l = 22.2279, .correctTopUp_l = 23.21, .lostWithHops_l = 0.34,
          .hops = {{0.0340, 60.0}, {0.0142,  5.0}}},
         {.name = "Bt: Oatmeal Stout - Extract",
          .shippedTopUp_l = 22.0160, .correctTopUp_l = 23.74, .lostWithHops_l = 0.40,
          .hops = {{0.0567, 60.0}}},
         {.name = "Bt: Robust Porter - Extract",
          .shippedTopUp_l = 21.6942, .correctTopUp_l = 22.80, .lostWithHops_l = 0.69,
          .hops = {{0.0567, 60.0}, {0.0213,  0.0}, {0.0213, 15.0}}},
         {.name = "Bt: Saison - Extract",
          .shippedTopUp_l = 21.4974, .correctTopUp_l = 21.56, .lostWithHops_l = 0.55,
          .hops = {{0.0213,  0.0}, {0.0567, 60.0}}},
         {.name = "Bt: Scottish 70 Shilling - Extract",
          .shippedTopUp_l = 22.4551, .correctTopUp_l = 23.41, .lostWithHops_l = 0.15,
          .hops = {{0.0213, 60.0}}},
         {.name = "Bt: Weizen - Extract",
          .shippedTopUp_l = 21.9440, .correctTopUp_l = 21.94, .lostWithHops_l = 0.20,
          .hops = {{0.0283, 60.0}}},
      };
      auto isSame = [](double const lhs, double const rhs) { return std::abs(lhs - rhs) < 0.001; };

      //
      // Get all the hop additions for each recipe.  Where one is not wrong in one of the ways described above, we
      // record it as having a negative time, so that it won't match what we're looking for.
      //
      QMap<int, QList<HopAddition>> recipeHops;
      if (!executeQuery(q,
                        "SELECT recipe_id, id, quantity, unit, stage, step, add_at_time_mins, duration_mins, deleted "
                        "FROM hop_in_recipe WHERE recipe_id IS NOT NULL ORDER BY id",
                        {})) {
         return false;
      }
      while (q.next()) {
         if (q.value(8).toBool()) {
            continue;
         }
         bool const inBoil    = q.value(3).toString() == "kilograms" && q.value(4).toString() == "add_to_boil";
         int  const step      = q.value(5).toInt(); // 0 if not set
         bool const hasTime   = !q.value(6).isNull();
         bool const hasLength = !q.value(7).isNull();
         double time_mins = -1.0;
         if (inBoil && !hasTime && hasLength && step != 1) {
            time_mins = q.value(7).toDouble();
         } else if (inBoil && hasTime && step == 3) {
            time_mins = q.value(6).toDouble();
         }
         recipeHops[q.value(0).toInt()].append({.quantity_kg = q.value(2).toDouble(),
                                                .time_mins   = time_mins,
                                                .id          = q.value(1).toInt()});
      }

      QVector<QueryAndParameters> updateQueries;
      if (!executeQuery(q,
                        "SELECT recipe.id, recipe.name, recipe.batch_size, recipe.locked, recipe.deleted, "
                               "recipe.top_up_pre_boil_l, recipe.equipment_id, equipment.hop_absorption_pellet_lkg "
                        "FROM recipe "
                        "LEFT JOIN equipment ON equipment.id = recipe.equipment_id "
                        "ORDER BY recipe.id",
                        {})) {
         return false;
      }
      while (q.next()) {
         int     const recipeId   = q.value(0).toInt();
         QString const recipeName = q.value(1).toString();
         // We use startsWith because there would be a number after the name if there was already a recipe with the same
         // name
         auto const correction = std::find_if(
            corrections.cbegin(),
            corrections.cend(),
            [&](Correction const & candidate) { return recipeName.startsWith(candidate.name); }
         );
         if (correction == corrections.cend() ||
             q.value(3).toBool() ||
             q.value(4).toBool() ||
             !isSame(q.value(2).toDouble(), shippedBatchSize_l)) {
            continue;
         }

         // The order of the hops varied between versions
         QList<HopAddition> const hops = recipeHops.value(recipeId);
         if (std::is_permutation(hops.cbegin(), hops.cend(),
                                 correction->hops.cbegin(), correction->hops.cend(),
                                 [&](HopAddition const & lhs, HopAddition const & rhs) {
                                    return std::abs(lhs.quantity_kg - rhs.quantity_kg) < 0.0002 &&
                                           isSame(lhs.time_mins, rhs.time_mins);
                                 })) {
            qInfo() << Q_FUNC_INFO << "Correcting hop times for recipe #" << recipeId << ":" << recipeName;
            for (HopAddition const & hop : hops) {
               updateQueries.append({
                  QString("UPDATE hop_in_recipe SET step = 2, add_at_time_mins = ?, duration_mins = NULL WHERE id = ?"),
                  {QVariant{hop.time_mins}, QVariant{hop.id}}
               });
            }
         }

         if (!q.value(5).isNull() && isSame(q.value(5).toDouble(), correction->shippedTopUp_l)) {
            qInfo() << Q_FUNC_INFO << "Correcting top-up water for recipe #" << recipeId << ":" << recipeName;
            // As elsewhere, hop absorption "not set" means we use the default
            bool const losesHopWort = q.value(6).toInt() > 0 && (q.value(7).isNull() || q.value(7).toDouble() > 0.0);
            double const topUp_l = correction->correctTopUp_l + (losesHopWort ? correction->lostWithHops_l : 0.0);
            updateQueries.append({QString("UPDATE recipe SET top_up_pre_boil_l = ? WHERE id = ?"),
                                  {QVariant{topUp_l}, QVariant{recipeId}}});
            if (losesHopWort) {
               updateQueries.append(increasePreBoilSize(recipeId, shippedPreBoil_l, correction->lostWithHops_l));
            }
         }
      }
      return executeSqlQueries(q, updateQueries);
   }

   /**
    * \brief The boiling point of water used to be a field on equipment.  It's now a setting.  So, before we drop the
    *        column, if the user had changed the value from the default of 100°C, we use it for the setting.  (We ignore
    *        values, such as 0, that are outside the range allowed in \c OptionDialog.)
    */
   bool copyBoilingPointToSettings(BtSqlQuery & q) {
      //
      // In practice, we don't expect the user to have more than one non-default value, unless they brew in more than
      // one place.  But, if they do, the best guess is the one that's used by the most recipes.  (After that, we use
      // the equipment ID just so that the result is predictable.)
      //
      if (!executeQuery(q,
                        "SELECT boiling_point FROM equipment "
                        "WHERE boiling_point BETWEEN 70.0 AND 102.0 AND ABS(boiling_point - 100.0) > 0.01 "
                        "ORDER BY (SELECT COUNT(*) FROM recipe WHERE recipe.equipment_id = equipment.id) DESC, id",
                        {})) {
         return false;
      }
      QList<double> values;
      while (q.next()) {
         double const boilingPoint_c = q.value(0).toDouble();
         if (!values.contains(boilingPoint_c)) {
            values.append(boilingPoint_c);
         }
      }
      if (values.isEmpty()) {
         return true;
      }
      if (PersistentSettings::contains_ck(PersistentSettings::Names::boilingPoint_c)) {
         // Eg the user is upgrading an old database but has already used this version with another one
         qInfo() <<
            Q_FUNC_INFO << "Ignoring boiling point(s)" << values << "on equipment as the setting is already" <<
            PersistentSettings::value_ck(PersistentSettings::Names::boilingPoint_c).toDouble();
         return true;
      }
      qInfo() << Q_FUNC_INFO << "Setting boiling point of water to" << values.first() << "from values on equipment:" << values;
      PersistentSettings::insert_ck(PersistentSettings::Names::boilingPoint_c, values.first());
      return true;
   }

   /**
    * \brief On fermentable, we're about to merge supplier into producer.  If a fermentable has different values for the
    *        two, we'll lose the supplier, so we log it.
    */
   bool logSuppliersToDrop(BtSqlQuery & q) {
      if (!executeQuery(q,
                        "SELECT id, name, supplier, producer FROM fermentable "
                        "WHERE COALESCE(supplier, '') <> '' AND COALESCE(producer, '') <> '' AND supplier <> producer "
                        "ORDER BY id",
                        {})) {
         return false;
      }
      while (q.next()) {
         qWarning() <<
            Q_FUNC_INFO << "Dropping supplier" << q.value(2).toString() << "from fermentable #" << q.value(0).toInt() <<
            "(" << q.value(1).toString() << ") as producer is" << q.value(3).toString();
      }
      return true;
   }

   /**
    * \brief The efficiency on a recipe is now consistently the brewhouse efficiency (ie how much of the potential extract
    *        ends up in the fermenter).  Prior to v5.5.0, although that's what we said it was, we calculated OG as though it
    *        were the efficiency into the kettle at the end of the boil -- ie, for sugar from the mash:
    *           concentration = potential extract × efficiency ÷ (batch size + kettle losses)
    *        whereas now it's:
    *           concentration = potential extract × efficiency ÷ batch size
    *
    *        We don't want the OG of every existing recipe to change on upgrade, not least because the user might well have
    *        adjusted the efficiency to make the OG match what she gets on brew day.  So we correct the efficiency instead,
    *        by multiplying it by:
    *           batch size ÷ (batch size + kettle losses)
    *
    *        This includes locked and deleted recipes and snapshots, as what we are trying to do is keep them the same.  We
    *        don't round the result, as that would change the OG slightly.
    *
    *        NB: This does not help with extracts and sugars, as they are not affected by efficiency.  There, OG does go up
    *            if there are kettle losses, as we used to deduct the losses twice.
    *
    *        We leave brew logs alone, as a record of what was expected at the time.
    *
    *        This needs to be called after the hop absorption columns were added to equipment in \c migrate_to_24.
    */
   bool convertRecipeEfficiencies(BtSqlQuery & q) {
      //
      // Kettle losses include wort absorbed by hops in the boil.  We deliberately hard-code things here, rather than use the
      // constants and functions on Equipment and Recipe, so that this migration does not change if they do.  Per
      // Equipment::hopAbsorption_LKg, as at v5.5.0: "not set" on equipment means the default rate, "not set" on a hop means
      // pellet, and we assume nothing is absorbed for other forms (extract and wet leaf).
      //
      // For equipment that existed before v5.4.0, the hop absorption rates are 0 unless the user changed them.
      //
      static constexpr double defaultPelletAbsorption_lkg = 7.0;
      static constexpr double defaultLeafAbsorption_lkg   = 5.0;
      struct KettleHops {
         double pellet_kg = 0.0;
         double leaf_kg   = 0.0;
      };
      QMap<int, KettleHops> recipeHops;
      if (!executeQuery(q,
                        "SELECT hop_in_recipe.recipe_id, hop_in_recipe.quantity, hop_in_recipe.deleted, hop.form "
                        "FROM hop_in_recipe "
                        "INNER JOIN hop ON hop.id = hop_in_recipe.hop_id "
                        "WHERE hop_in_recipe.recipe_id IS NOT NULL "
                        "AND hop_in_recipe.stage = 'add_to_boil' "
                        "AND hop_in_recipe.unit = 'kilograms'",
                        {})) {
         return false;
      }
      while (q.next()) {
         if (q.value(2).toBool()) {
            continue;
         }
         KettleHops & kettleHops = recipeHops[q.value(0).toInt()];
         double  const quantity_kg = q.value(1).toDouble();
         QString const form        = q.value(3).toString();
         if (form.isEmpty() || form == "pellet" || form == "powder") {
            kettleHops.pellet_kg += quantity_kg;
         } else if (form == "leaf" || form == "plug") {
            kettleHops.leaf_kg += quantity_kg;
         }
      }

      if (!executeQuery(q,
                        "SELECT recipe.id, recipe.brewhouse_efficiency_pct, recipe.batch_size, equipment.kettle_trub_chiller_loss_l, "
                               "equipment.hop_absorption_pellet_lkg, equipment.hop_absorption_leaf_lkg "
                        "FROM recipe "
                        "INNER JOIN equipment ON equipment.id = recipe.equipment_id "
                        "WHERE recipe.brewhouse_efficiency_pct > 0 AND recipe.batch_size > 0 "
                        "ORDER BY recipe.id",
                        {})) {
         return false;
      }
      QVector<QueryAndParameters> updateQueries;
      while (q.next()) {
         int    const recipeId       = q.value(0).toInt();
         double const efficiency_pct = q.value(1).toDouble();
         double const batchSize_l    = q.value(2).toDouble();
         KettleHops const kettleHops = recipeHops.value(recipeId);
         double const kettleLoss_l =
            q.value(3).toDouble() +
            kettleHops.pellet_kg * (q.value(4).isNull() ? defaultPelletAbsorption_lkg : q.value(4).toDouble()) +
            kettleHops.leaf_kg   * (q.value(5).isNull() ? defaultLeafAbsorption_lkg   : q.value(5).toDouble());
         if (kettleLoss_l > 0.0) {
            updateQueries.append({QString("UPDATE recipe SET brewhouse_efficiency_pct = ? WHERE id = ?"),
                                  {QVariant{efficiency_pct * batchSize_l / (batchSize_l + kettleLoss_l)},
                                   QVariant{recipeId}}});
         }
      }
      qInfo() << Q_FUNC_INFO << "Converting efficiency on" << updateQueries.size() << "recipes";
      return updateQueries.isEmpty() || executeSqlQueries(q, updateQueries);
   }

   /**
    * \brief The default efficiency (for new recipes) is a setting, and its meaning has changed in the same way as that of
    *        the efficiency on a recipe -- see \c convertRecipeEfficiencies.  So we need to do the equivalent conversion.
    *        Otherwise a new recipe would come out stronger than the same one created before the upgrade.
    *
    *        We store the new value in a new setting, \c PersistentSettings::Names::defaultBrewhouseEfficiency_pct, so that
    *        we can tell whether we already did this (eg because the user upgraded another database), and so that nothing
    *        changes for an older version of the software using the same settings.
    */
   bool convertDefaultEfficiency(BtSqlQuery & q) {
      if (PersistentSettings::contains_ck(PersistentSettings::Names::defaultBrewhouseEfficiency_pct)) {
         qInfo() <<
            Q_FUNC_INFO << "Default brewhouse efficiency is already" <<
            PersistentSettings::value_ck(PersistentSettings::Names::defaultBrewhouseEfficiency_pct).toDouble();
         return true;
      }
      // This is the only place we still need the name of the old setting, so it's not in PersistentSettings::Names
      static BtStringConst const oldSettingName{"defaultEfficiency_pct"};
      bool const setByUser = PersistentSettings::contains_ck(oldSettingName);
      // In older versions, the default was 70% if there was no setting
      double const oldDefault_pct = PersistentSettings::value_ck(oldSettingName, 70.0).toDouble();

      //
      // The kettle losses depend on the equipment.  If the user chose a default equipment, that's what will be used for new
      // recipes.  Otherwise, the best guess is the one used by most of her recipes.  (After that, we use the equipment ID
      // just so that the result is predictable.)
      //
      // Recipes we supplied don't tell us anything about the user's equipment, so we ignore them.  (As elsewhere, we use
      // startsWith because there would be a number after the name if there was already a recipe with the same name.)
      //
      int const defaultEquipmentId =
         PersistentSettings::value_ck(PersistentSettings::Names::defaultEquipmentKey, -1).toInt();
      if (!executeQuery(q,
                        "SELECT equipment.id, equipment.fv_batch_size_l, equipment.kettle_trub_chiller_loss_l, "
                               "recipe.name, recipe.deleted "
                        "FROM equipment "
                        "LEFT JOIN recipe ON recipe.equipment_id = equipment.id "
                        "ORDER BY equipment.id",
                        {})) {
         return false;
      }
      static QStringList const suppliedRecipeNames{
         "Bt: ",
         "Betty Blonde",
         "Catalina Wine Mixer",
         "Darkness English Porter",
         "Diamond Park Mild",
         "Ginger Beer-Beer",
         "Lemondrop Saison",
         "Love Lies Bleeding (Blue)",
         "Oneborg Pilsner",
         "Temperanceville Tropical Stout"
      };
      struct Candidate {
         double batchSize_l  = 0.0;
         double kettleLoss_l = 0.0;
         int    numRecipes   = 0;
      };
      QMap<int, Candidate> candidates; // Key is equipment ID
      while (q.next()) {
         Candidate & candidate = candidates[q.value(0).toInt()];
         candidate.batchSize_l  = q.value(1).toDouble();
         candidate.kettleLoss_l = q.value(2).toDouble();
         QString const recipeName = q.value(3).toString();
         bool const isSupplied = std::any_of(suppliedRecipeNames.cbegin(),
                                             suppliedRecipeNames.cend(),
                                             [&](QString const & name) { return recipeName.startsWith(name); });
         if (!q.value(3).isNull() && !q.value(4).toBool() && !isSupplied) {
            ++candidate.numRecipes;
         }
      }
      std::optional<Candidate> chosen = std::nullopt;
      if (candidates.contains(defaultEquipmentId)) {
         chosen = candidates.value(defaultEquipmentId);
      } else {
         for (Candidate const & candidate : std::as_const(candidates)) {
            if (candidate.numRecipes > (chosen ? chosen->numRecipes : 0)) {
               chosen = candidate;
            }
         }
      }

      double newDefault_pct = oldDefault_pct;
      if (chosen && chosen->batchSize_l > 0.0 && chosen->kettleLoss_l > 0.0) {
         // Unlike for recipes, there's no OG to preserve, so we can round to the one decimal place that's shown in the UI
         newDefault_pct =
            std::round(10.0 * oldDefault_pct * chosen->batchSize_l / (chosen->batchSize_l + chosen->kettleLoss_l)) / 10.0;
      } else if (!setByUser) {
         // Nothing to convert, so we don't need a setting
         return true;
      }
      qInfo() << Q_FUNC_INFO << "Converting default efficiency from" << oldDefault_pct << "to" << newDefault_pct;
      PersistentSettings::insert_ck(PersistentSettings::Names::defaultBrewhouseEfficiency_pct, newDefault_pct);
      return true;
   }

   /**
    * \brief Some numeric fields that used to default to 0 are now optional (ie can be "not set"):
    *          - Recipe::tasteRating, Recipe::carbonationTemp_c, Recipe::primingSugarEquiv, Recipe::kegPrimingFactor
    *          - Style::ogMin, Style::ogMax, Style::fgMin, Style::fgMax, Style::ibuMin, Style::ibuMax,
    *            Style::colorMin_srm, Style::colorMax_srm
    *
    *        Drop the unused has_timer, timer_value and completed columns from instruction, and the
    *        ibu_gal_per_lb column (bitterness of pre-hopped extracts, which we no longer support) from fermentable.
    *
    *        Add Yeast::packetSize (stored as packet_size_quantity and packet_size_unit) and
    *        Yeast::cellsPerPacket_billions.
    *
    *        Add Ingredient::assumeAlwaysOnHand (stored as assume_always_on_hand on fermentable, hop, misc and yeast).
    *
    *        Every stock purchase now needs at least one of date ordered and date received (as enforced by the stock
    *        purchase editors and required by dotBeer).
    *
    *        Similarly, every fermentable now needs a yield (as enforced by the fermentable editor and required by
    *        dotBeer).
    *
    *        Move top-up water from equipment to recipe -- see comments in model/Recipe.h.  Move the boiling point of
    *        water from equipment to a setting -- see PhysicalConstants::boilingPointOfWater_c.
    *
    *        Remove sparge temperature and pH from mash, as they are already on the sparge steps -- see comments in
    *        model/Mash.h.
    *
    *        Merge supplier into producer on fermentable.  Supplier is a BeerXML field that, in our default content at
    *        least, we used for the maltster.  BeerJSON made the same change (in
    *        https://github.com/beerjson/beerjson/pull/135).  Who you bought something from is on the stock purchase.
    *
    *        Yeast::Type::Wheat is reinstated -- see comments in model/Yeast.h.
    *
    *        Add expected and measured top-up water to brew logs.
    *
    *        The efficiency on a recipe is now really the brewhouse efficiency -- see comments on
    *        convertRecipeEfficiencies.  Rename all the efficiency columns, on recipe and brew_log, to match.
    *
    *        Also fix some errors in how we store money amounts for certain currencies, and in the default content
    *        (including repairing damaged accented characters in records read in from some versions of it, and
    *        correcting the water and hop additions in some recipes, and filling in missing hop notes and BJCP style
    *        numbers).
    */
   bool migrate_to_25([[maybe_unused]] Database & db, BtSqlQuery & q) {
      if (!copyBoilingPointToSettings(q) || !logSuppliersToDrop(q)) {
         return false;
      }

      QVector<QueryAndParameters> const migrationQueries{
         //
         // These are the fields that now become optional
         //
         // The columns are already nullable, so, in most cases, we just need to convert the existing zeroes (which, in
         // practice, mean "not set") to NULL.
         //
         {QString("UPDATE recipe SET taste_rating        = NULL WHERE taste_rating        = 0")},
         {QString("UPDATE recipe SET carbonationtemp_c   = NULL WHERE carbonationtemp_c   = 0")},
         {QString("UPDATE recipe SET priming_sugar_equiv = NULL WHERE priming_sugar_equiv = 0")},
         {QString("UPDATE recipe SET keg_priming_factor  = NULL WHERE keg_priming_factor  = 0")},
         // For specific gravity, priming sugar equivalent and keg priming factor, 0 is not a meaningful value, so we
         // can treat it as "not set" without further checks.  Similarly, a taste rating of 0 is, in practice, never a
         // real score.  A carbonation temperature of 0°C is conceivable, but the field is not shown in the UI, so the
         // only way it gets a value other than the default 0 is from importing a BeerXML file.
         {QString("UPDATE style SET og_min = NULL WHERE og_min <= 0")},
         {QString("UPDATE style SET og_max = NULL WHERE og_max <= 0")},
         {QString("UPDATE style SET fg_min = NULL WHERE fg_min <= 0")},
         {QString("UPDATE style SET fg_max = NULL WHERE fg_max <= 0")},
         // For IBU and color, a minimum of 0 is (at least for IBU) a legitimate value (eg BJCP gives 0-10 IBUs for
         // Lambic), so we only treat the range as "not set" when both ends are 0.
         {QString("UPDATE style SET ibu_min   = NULL, ibu_max   = NULL WHERE ibu_min   = 0 AND ibu_max   = 0")},
         {QString("UPDATE style SET color_min = NULL, color_max = NULL WHERE color_min = 0 AND color_max = 0")},
         // Similarly, Instruction::interval_mins is now optional, with 0 (which is not displayed) becoming NULL.
         {QString("UPDATE instruction SET interval_mins = NULL WHERE interval_mins = 0")},

         //
         // The temperature and pH of the sparge are now only on the sparge steps, and not on the mash as well.
         //
         // Every step already has a temperature so, usually, we have nothing to do for that.  The exception is that
         // older versions of the software could give a sparge step a temperature of 0°C, which really means "not set".
         //
         // We only copy the pH if the sparge step doesn't already have one.  We ignore 0 and 7, as both are
         // placeholders: we used to set the pH to 0 on a new mash, and it is 7 on every mash that was in our original
         // default content.
         //
         {QString("UPDATE mash_step "
                  "SET step_temp_c = (SELECT sparge_temp FROM mash WHERE mash.id = mash_step.mash_id) "
                  "WHERE mstype IN ('sparge', 'drain mash tun') AND step_temp_c = 0 "
                  "AND mash_id IN (SELECT id FROM mash WHERE sparge_temp > 0)")},
         {QString("UPDATE mash_step "
                  "SET start_acidity_ph = (SELECT ph FROM mash WHERE mash.id = mash_step.mash_id) "
                  "WHERE mstype IN ('sparge', 'drain mash tun') AND start_acidity_ph IS NULL "
                  "AND mash_id IN (SELECT id FROM mash WHERE ph > 0 AND ph <> 7)")},
         {QString("ALTER TABLE mash DROP COLUMN sparge_temp")},
         {QString("ALTER TABLE mash DROP COLUMN ph")},

         //
         // Move top-up water from equipment to recipe.  As above, a value of 0 becomes NULL.
         //
         {QString("ALTER TABLE recipe ADD COLUMN top_up_pre_boil_l         %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE recipe ADD COLUMN top_up_pre_fermentation_l %1").arg(db.getDbNativeTypeName<double>())},
         {QString("UPDATE recipe SET "
                  "top_up_pre_boil_l         = (SELECT NULLIF(top_up_kettle, 0) FROM equipment WHERE equipment.id = recipe.equipment_id), "
                  "top_up_pre_fermentation_l = (SELECT NULLIF(top_up_water , 0) FROM equipment WHERE equipment.id = recipe.equipment_id)")},
         //
         // We now count top-up water in the water profile.  Until now, there was no way to say how much of it was reverse
         // osmosis, but someone diluting the water for the mash is likely to be doing the same for the rest.
         //
         {QString("ALTER TABLE recipe ADD COLUMN ro_water_top_up_pct %1").arg(db.getDbNativeTypeName<double>())},
         {QString("UPDATE recipe SET ro_water_top_up_pct = COALESCE(ro_water_mash_pct, 0)")},
         {QString("ALTER TABLE equipment DROP COLUMN top_up_kettle")},
         {QString("ALTER TABLE equipment DROP COLUMN top_up_water")},
         // We've already dealt with this one -- see copyBoilingPointToSettings
         {QString("ALTER TABLE equipment DROP COLUMN boiling_point")},

         //
         // Drop columns we don't use (from instruction) or no longer support (from fermentable)
         //
         {QString("ALTER TABLE instruction DROP COLUMN has_timer")},
         {QString("ALTER TABLE instruction DROP COLUMN timer_value")},
         {QString("ALTER TABLE instruction DROP COLUMN completed")},
         {QString("ALTER TABLE fermentable DROP COLUMN ibu_gal_per_lb")},

         //
         // Merge supplier into producer on fermentable
         //
         {QString("UPDATE fermentable SET producer = supplier "
                  "WHERE COALESCE(producer, '') = '' AND COALESCE(supplier, '') <> ''")},
         {QString("ALTER TABLE fermentable DROP COLUMN supplier")},

         //
         // Add packet size to yeast.  Existing yeasts don't have a packet size, so packet_size_quantity is NULL.  The
         // unit column is not optional (see comment in model/Yeast.h), so we set it to kilograms, our canonical unit of
         // mass.
         //
         {QString("ALTER TABLE yeast ADD COLUMN packet_size_quantity %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE yeast ADD COLUMN packet_size_unit     %1").arg(db.getDbNativeTypeName<QString>())},
         {QString("UPDATE yeast SET packet_size_unit = ?"), {QVariant{QString{"kilograms"}}}},
         //
         // Similarly, add the number of cells in a packet, which isn't known (so is NULL) for existing yeasts
         //
         {QString("ALTER TABLE yeast ADD COLUMN cells_per_packet_billions %1").arg(db.getDbNativeTypeName<double>())},

         //
         // Add "ignore for inventory" flag to ingredients (see Ingredient::assumeAlwaysOnHand).  It defaults to false,
         // ie we track stock of every existing ingredient, as before.
         //
         {QString("ALTER TABLE fermentable ADD COLUMN assume_always_on_hand %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("ALTER TABLE hop         ADD COLUMN assume_always_on_hand %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("ALTER TABLE misc        ADD COLUMN assume_always_on_hand %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("ALTER TABLE yeast       ADD COLUMN assume_always_on_hand %1").arg(db.getDbNativeTypeName<bool>())},
         {QString("UPDATE fermentable SET assume_always_on_hand = ?"), {QVariant{false}}},
         {QString("UPDATE hop         SET assume_always_on_hand = ?"), {QVariant{false}}},
         {QString("UPDATE misc        SET assume_always_on_hand = ?"), {QVariant{false}}},
         {QString("UPDATE yeast       SET assume_always_on_hand = ?"), {QVariant{false}}},

         //
         // Previously, when you added a yeast to a recipe, it was, by default, added in the mash.  This didn't matter,
         // as we didn't use the stage of yeast additions in any calculations.  But now we take a yeast added in the
         // mash to be a souring culture, so it doesn't affect the final gravity (see Recipe::fermentingYeastAdditions).
         // So we move such yeasts to fermentation, except where it's plausible that the user really did mean to add
         // them in the mash.  (The step, if there is one, is a mash step, so wouldn't make sense for fermentation.)
         //
         {QString("UPDATE yeast_in_recipe SET stage = 'add_to_fermentation', step = NULL "
                  "WHERE stage = 'add_to_mash' "
                  "AND yeast_id NOT IN (SELECT id FROM yeast WHERE ytype IN ('bacteria', 'lacto', 'pedio', "
                                                                           "'mixed-culture', 'spontaneous'))")},
         //
         // Similarly, a negative attenuation in a brew log (from measured FG being more than measured OG) is now "not
         // known" -- see BrewLog::calculateAttenuation_pct
         //
         {QString("UPDATE brew_log SET computed_attenuation_pct = 0 WHERE computed_attenuation_pct < 0")},
         //
         // There are lots of different sorts of efficiency, so make clear which ones we are storing.  For definitions, see
         // Recipe::brewhouseEfficiency_pct and BrewLog::computedGrainToKettleEfficiency_pct.  NB: Everything below, including
         // convertRecipeEfficiencies, needs to use the new names.
         //
         {QString("ALTER TABLE recipe   RENAME COLUMN efficiency                       TO brewhouse_efficiency_pct"               )},
         {QString("ALTER TABLE brew_log RENAME COLUMN expected_efficiency_pct          TO expected_brewhouse_efficiency_pct"      )},
         {QString("ALTER TABLE brew_log RENAME COLUMN computed_efficiency_pct          TO computed_brewhouse_efficiency_pct"      )},
         {QString("ALTER TABLE brew_log RENAME COLUMN computed_pre_boil_efficiency_pct TO computed_grain_to_kettle_efficiency_pct")},
         //
         // Between versions 5.2.0 and 5.4.0, efficiency into the boil kettle was wrongly calculated as a percentage of
         // what the recipe expected, instead of the total amount of sugar available.  It's not practical to do the
         // right calculation here, so we reset it to "not known" wherever we'll be able to calculate it once everything
         // has been loaded -- see BrewLog::calculateMissingEfficiencies.
         //
         {QString("UPDATE brew_log SET computed_grain_to_kettle_efficiency_pct = 0 "
                  "WHERE measured_pre_boil_gravity_sg > 1 AND measured_pre_boil_volume_l > 0")},
         //
         // Similarly, brewhouse efficiency used to be calculated as a percentage of all the sugar available, but should
         // be only about the sugar from grain (see Recipe::brewhouseEfficiency_pct).  This only makes a difference to
         // recipes that have extract, sugar, etc (including priming sugar, which we also used to count).  Again, we only
         // reset it where we'll be able to calculate it.
         //
         {QString("UPDATE brew_log SET computed_brewhouse_efficiency_pct = 0 "
                  "WHERE measured_original_gravity_sg > 1 "
                  "AND (measured_volume_into_fv_l > 0 OR expected_volume_into_fv_l > 0) "
                  "AND EXISTS ("
                     "SELECT * FROM fermentable_in_recipe "
                     "INNER JOIN fermentable ON fermentable.id = fermentable_in_recipe.fermentable_id "
                     "WHERE fermentable_in_recipe.recipe_id = brew_log.recipe_id "
                     "AND fermentable.ftype IN ('sugar', 'extract', 'dry extract', 'fruit', 'juice', 'honey')"
                  ")")},
         //
         // Similarly, the ABV expected from the recipe used to get overwritten whenever the measured OG was set (or the
         // recipe was printed).  So, wherever we can work it out from the expected OG and FG, we reset it to "not known"
         // -- see BrewLog::calculateMissingExpectedAbvs.
         //
         {QString("UPDATE brew_log SET expected_alcohol_by_volume_pct = 0 "
                  "WHERE expected_original_gravity_sg > 1 AND expected_final_gravity_sg > 0 "
                  "AND expected_original_gravity_sg >= expected_final_gravity_sg")},
         //
         // Add top-up water to brew logs.  For existing ones, the best guess at what was expected is what's on the recipe.
         // (We don't know whether the brewer did as planned, so we leave the measured amounts as "not recorded".)
         //
         {QString("ALTER TABLE brew_log ADD COLUMN expected_top_up_pre_boil_l         %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE brew_log ADD COLUMN measured_top_up_pre_boil_l         %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE brew_log ADD COLUMN expected_top_up_pre_fermentation_l %1").arg(db.getDbNativeTypeName<double>())},
         {QString("ALTER TABLE brew_log ADD COLUMN measured_top_up_pre_fermentation_l %1").arg(db.getDbNativeTypeName<double>())},
         {QString("UPDATE brew_log SET "
                  "expected_top_up_pre_boil_l = "
                     "(SELECT top_up_pre_boil_l         FROM recipe WHERE recipe.id = brew_log.recipe_id), "
                  "expected_top_up_pre_fermentation_l = "
                     "(SELECT top_up_pre_fermentation_l FROM recipe WHERE recipe.id = brew_log.recipe_id)")},
         //
         // We didn't use to allow for top-up water in the fermenter when forecasting the OG, so the forecast was much too
         // high.  Nor did we allow for fermentables added after the start of the boil, so, where there were any, the forecast
         // was too low.  As above, we reset it to "not known" wherever we can work it out again -- see
         // BrewLog::calculateMissingForecastOgs.
         //
         {QString("UPDATE brew_log SET forecast_original_gravity_sg = 0 "
                  "WHERE (expected_top_up_pre_fermentation_l > 0 OR EXISTS ("
                     "SELECT * FROM fermentable_in_recipe "
                     "WHERE fermentable_in_recipe.recipe_id = brew_log.recipe_id "
                     "AND fermentable_in_recipe.stage <> 'add_to_mash'"
                  ")) "
                  "AND measured_pre_boil_gravity_sg > 1 AND measured_pre_boil_volume_l > 0")},

         //
         // Every fermentable now needs at least one of fine grind yield, coarse grind yield and potential yield (see
         // Fermentable::hasYield).  Where a fermentable has none of these (eg rice hulls, because, for a while, we read
         // in YIELD of 0 in BeerXML, including in our own default content, as "not set"), we set the fine grind yield
         // to 0.  This doesn't change any recipes, as we already treated "no yield" as 0 in calculations.
         //
         {QString("UPDATE fermentable SET fine_grind_yield_pct = 0 "
                  "WHERE fine_grind_yield_pct IS NULL "
                  "AND coarse_grind_yield_pct IS NULL "
                  "AND potential_yield_sg IS NULL")},

         //
         // Correct some errors in our default content.  The first two of these are not valid values, so, if you
         // exported the hop or the style to a dotBeer file, you could not read the file back in.
         //
         //    - The Marynka hop had 103% farnesene.  This is presumably a typo for "1-3", which is what John I. Haas
         //      has -- see https://www.johnihaas.com/wp-content/uploads/2015/01/Marynka.pdf.
         //    - The gravities for the IPA Argenta style had no decimal point (eg 1055 instead of 1.055).
         //    - The Spooky Saison yeast had a maximum temperature of 0°F.  It should be 86°F (30°C) -- see
         //      https://escarpmentlabs.com/products/spooky-saison.
         //
         {QString("UPDATE hop SET farnesene_pct = 2 WHERE farnesene_pct = 103")},
         {QString("UPDATE style SET og_min = og_min / 1000.0 WHERE og_min > 900")},
         {QString("UPDATE style SET og_max = og_max / 1000.0 WHERE og_max > 900")},
         {QString("UPDATE style SET fg_min = fg_min / 1000.0 WHERE fg_min > 900")},
         {QString("UPDATE style SET fg_max = fg_max / 1000.0 WHERE fg_max > 900")},
         {QString("UPDATE yeast SET max_temperature = 30 WHERE name = 'Spooky Saison' AND max_temperature < 0")},

         //
         // Now that we have a wheat yeast type again, we want to change back yeasts that we changed from 'Wheat' to 'other' in
         // migrate_to_11 and migrate_to_12, plus ones subsequently read in from BeerXML (where "Wheat" also became 'other').
         //
         // We don't have a record of which yeasts these were, but we can recognise them by name.  (Most other yeasts of type
         // 'other' are for cider, mead or sake.)  We deliberately don't look at any other types, because, eg, if a wheat
         // yeast is of type 'ale' then that's how it was when it was read in, or it's what the user chose.
         //
         // See comment in model/Yeast.h for why we don't include ones for Berliner Weisse.
         //
         {QString("UPDATE yeast SET ytype = 'wheat' "
                  "WHERE ytype = 'other' "
                  "AND (lower(name) LIKE '%wheat%' "
                    "OR lower(name) LIKE '%weizen%' "
                    "OR lower(name) LIKE '%hefe%' "
                    "OR lower(name) LIKE '%weiss%' "
                    "OR lower(name) LIKE '%witbier%' "
                    "OR lower(name) LIKE '%belgian wit%') "
                  "AND lower(name) NOT LIKE '%berliner%'")},
      };
      //
      // In earlier versions of the code, it was possible to create a purchase with neither date ordered nor date
      // received.  (Though Inventory entries migrated from the old xxx_in_inventory tables were already given a date
      // received in migrate_to_19.)  For any purchase with neither date, we set today's date: as the date received if
      // something was received (amount received non-zero), otherwise as the date ordered (since an amount received of
      // zero means "ordered but not yet received").  The date might not be accurate, but the user can edit it.
      //
      QVector<QueryAndParameters> stockPurchaseQueries;
      for (char const * const tableName : {"fermentable_stock_purchase",
                                           "hop_stock_purchase",
                                           "misc_stock_purchase",
                                           "yeast_stock_purchase"}) {
         // Order matters here: once we've set date_received on a row, the second query won't touch it
         stockPurchaseQueries.append(
            {QString("UPDATE %1 SET date_received = ? "
                     "WHERE date_ordered IS NULL AND date_received IS NULL AND quantity > 0").arg(tableName),
             {QVariant{QDate::currentDate()}}}
         );
         stockPurchaseQueries.append(
            {QString("UPDATE %1 SET date_ordered = ? "
                     "WHERE date_ordered IS NULL AND date_received IS NULL").arg(tableName),
             {QVariant{QDate::currentDate()}}}
         );
      }
      //
      // Money amounts (on stock purchases) used to be stored in hundredths of the currency unit regardless of currency.
      // We now use the number of decimal places that ISO 4217 specifies for the currency (see comment on
      // CurrencyAmount::m_totalAsCents).  Existing amounts in currencies with 0 decimal places (eg Japanese yen) need
      // dividing by 100, and existing amounts in currencies with 3 decimal places (eg Kuwaiti dinar) need multiplying
      // by 10.  The lists of currencies are deliberately hard-coded here, rather than taken from
      // CurrencyInfo::getAll(), so that this migration does not change if that list changes in future.
      //
      // Also, we used to use incorrect currency codes for the Sierra Leonean leone and Zimbabwe Gold, which we fix.
      //
      QString const zeroDecimalPlaceCurrencies{
         "'BIF', 'CLP', 'DJF', 'GNF', 'ISK', 'JPY', 'KMF', 'KRW', 'PYG', 'RWF', 'UGX', 'VND', 'VUV', 'XAF', 'XOF', 'XPF'"
      };
      QString const threeDecimalPlaceCurrencies{
         "'BHD', 'IQD', 'JOD', 'KWD', 'LYD', 'OMR', 'TND'"
      };
      for (char const * const tableName : {"fermentable_stock_purchase",
                                           "hop_stock_purchase",
                                           "misc_stock_purchase",
                                           "yeast_stock_purchase"}) {
         for (char const * const columnName : {"purchase_price", "purchase_tax", "shipping_cost"}) {
            stockPurchaseQueries.append(
               {QString("UPDATE %1 SET %2 = CAST(ROUND(%2 / 100.0) AS INTEGER) "
                        "WHERE %2 IS NOT NULL AND %2_currency IN (%3)").arg(QString{tableName},
                                                                          QString{columnName},
                                                                          zeroDecimalPlaceCurrencies)}
            );
            stockPurchaseQueries.append(
               {QString("UPDATE %1 SET %2 = %2 * 10 "
                        "WHERE %2 IS NOT NULL AND %2_currency IN (%3)").arg(QString{tableName},
                                                                          QString{columnName},
                                                                          threeDecimalPlaceCurrencies)}
            );
            stockPurchaseQueries.append(
               {QString("UPDATE %1 SET %2_currency = 'SLE' WHERE %2_currency = 'SLL'").arg(QString{tableName}, QString{columnName})}
            );
            stockPurchaseQueries.append(
               {QString("UPDATE %1 SET %2_currency = 'ZWG' WHERE %2_currency = 'ZWL'").arg(QString{tableName}, QString{columnName})}
            );
         }
      }
      return executeSqlQueries(q, migrationQueries) &&
             executeSqlQueries(q, stockPurchaseQueries) &&
             repairDefaultContentAccents(q) &&
             correctSuppliedMashes(q) &&
             correctSuppliedExtractRecipes(q) &&
             convertRecipeEfficiencies(q) &&
             convertDefaultEfficiency(q) &&
             DefaultContentLoader::fillInMissingDetails(q); // Needs to be after repairDefaultContentAccents
   }

   //
   // At some future point:
   //   - maybe fix remaining issues listed in ObjectStore legacyBadTypes
   //

   /*!
    * \brief Migrate from version \c oldVersion to \c oldVersion+1
    */
   bool migrateNext(Database & database, int const oldVersion, QSqlDatabase db) {
      qDebug() << Q_FUNC_INFO << "Migrating DB schema from v" << oldVersion << "to v" << oldVersion + 1;
      BtSqlQuery sqlQuery(db);
      bool ret = true;

      // NOTE: Add a new case when adding a new schema change.  It's a bit clunky, but, since there aren't (yet!)
      //       hundreds of database versions, I don't think it's worth trying to do something more elegant here.
      switch(oldVersion) {
         case  1: ret &= migrate_to_202(database, sqlQuery); break; // == '2.0.0'
         case  2: ret &= migrate_to_210(database, sqlQuery); break; // == '2.0.2'
         case  3: ret &= migrate_to_4  (database, sqlQuery); break; // == '2.1.0'
         case  4: ret &= migrate_to_5  (database, sqlQuery); break;
         case  5: ret &= migrate_to_6  (database, sqlQuery); break;
         case  6: ret &= migrate_to_7  (database, sqlQuery); break;
         case  7: ret &= migrate_to_8  (database, sqlQuery); break;
         case  8: ret &= migrate_to_9  (database, sqlQuery); break;
         case  9: ret &= migrate_to_10 (database, sqlQuery); break;
         case 10: ret &= migrate_to_11 (database, sqlQuery); break;
         case 11: ret &= migrate_to_12 (database, sqlQuery); break;
         case 12: ret &= migrate_to_13 (database, sqlQuery); break;
         case 13: ret &= migrate_to_14 (database, sqlQuery); break;
         case 14: ret &= migrate_to_15 (database, sqlQuery); break;
         case 15: ret &= migrate_to_16 (database, sqlQuery); break;
         case 16: ret &= migrate_to_17 (database, sqlQuery); break;
         case 17: ret &= migrate_to_18 (database, sqlQuery); break;
         case 18: ret &= migrate_to_19 (database, sqlQuery); break;
         case 19: ret &= migrate_to_20 (database, sqlQuery); break;
         case 20: ret &= migrate_to_21 (database, sqlQuery); break;
         case 21: ret &= migrate_to_22 (database, sqlQuery); break;
         case 22: ret &= migrate_to_23 (database, sqlQuery); break;
         case 23: ret &= migrate_to_24 (database, sqlQuery); break;
         case 24: ret &= migrate_to_25 (database, sqlQuery); break;
         default:
            qCritical() << QString("Unknown version %1").arg(oldVersion);
            return false;
      }

      //
      // Set the db version
      //
      if (oldVersion > 3) {
         QString const queryString{"UPDATE settings SET version=:version WHERE id=1"};
         sqlQuery.prepare(queryString);
         QVariant const bindValue{QString::number(oldVersion + 1)};
         sqlQuery.bindValue(":version", bindValue);
         ret &= sqlQuery.exec();
      }

      return ret;
   }

}


int DatabaseSchemaHelper::getDefaultContentVersionFromDb(QSqlDatabase const & db) {
   BtSqlQuery sqlQuery("SELECT default_content_version FROM settings WHERE id=1", db);
   if (sqlQuery.next() ) {
      QVariant const dc = sqlQuery.value("default_content_version");
      return dc.toInt();
   }
   return -1;
}

bool DatabaseSchemaHelper::setDefaultContentVersionFromDb(QSqlDatabase const & db, int const val) {
   BtSqlQuery sqlQuery{db};
   QString const queryString{"UPDATE settings SET default_content_version=:version WHERE id=1"};
   sqlQuery.prepare(queryString);
   QVariant const bindValue{QString::number(val)};
   sqlQuery.bindValue(":version", bindValue);
   bool const ret = sqlQuery.exec();
   return ret;
}


bool DatabaseSchemaHelper::create(Database & database, QSqlDatabase connection) {
   //--------------------------------------------------------------------------
   // NOTE: if you edit this function, increment DatabaseSchemaHelper::latestVersion and edit
   // migrateNext() appropriately.
   //--------------------------------------------------------------------------

   // NOTE: none of the BeerXML property names should EVER change. This is to
   //       ensure backwards compatibility when rolling out ingredient updates to
   //       old versions.

   // NOTE: deleted=1 means the ingredient is "deleted" and should not be shown in
   //                 any list.
   //       deleted=0 means it isn't deleted and may or may not be shown.
   //       display=1 means the ingredient should be shown in a list, available to
   //                 be put into a recipe.
   //       display=0 means the ingredient is in a recipe already and should not
   //                 be shown in a list, available to be put into a recipe.

   // Start transaction
   // By the magic of RAII, this will abort if we exit this function (including by throwing an exception) without
   // having called dbTransaction.commit().
   DbTransaction dbTransaction{database, connection, "DatabaseSchemaHelper::create"};

   qDebug() << Q_FUNC_INFO;
   if (!CreateAllDatabaseTables(database, connection)) {
      return false;
   }

   //
   // Create the settings table manually, since it's only used in a couple of places (this file and
   // DefaultContentLoader.cpp).
   //
   // Note that we changed the settings table in version 11 of the schema (DatabaseSchemaHelper::latestVersion == 11).
   // What we create here is the new version of that table.
   //
   QVector<QueryAndParameters> const setUpQueries{
      {QString("CREATE TABLE settings (id %1, "
                                      "version %2, "
                                      "default_content_version %2)").arg(database.getDbNativePrimaryKeyDeclaration(),
                                                                         database.getDbNativeTypeName<int>        ())},
      {QString("INSERT INTO settings (version, "
                                     "default_content_version) "
               "VALUES (?, ?)"), {QVariant(DatabaseSchemaHelper::latestVersion), QVariant(0)}}
   };
   BtSqlQuery sqlQuery{connection};

   if (!executeSqlQueries(sqlQuery, setUpQueries)) {
      return false;
   }

   // If we got here, everything went well, so we can commit the DB transaction now, otherwise it will have aborted when
   // we returned from an error branch above.
   return dbTransaction.commit();
}

bool DatabaseSchemaHelper::migrate(Database & database, int oldVersion, int const newVersion, QSqlDatabase connection) {
   if (oldVersion >= newVersion || newVersion > DatabaseSchemaHelper::latestVersion ) {
      qCritical() << Q_FUNC_INFO <<
         "Requested backwards migration from" << oldVersion << "to" << newVersion << ".  Assuming this is a coding "
         "error and therefore doing nothing!";
      return false;
   }

   bool ret = true;
   qDebug() << Q_FUNC_INFO << "Migrating database schema from v" << oldVersion << "to v" << newVersion;

   // Start transaction
   // By the magic of RAII, this will abort if we exit this function (including by throwing an exception) without
   // having called dbTransaction.commit().  (It will also turn foreign keys back on either way -- whether the
   // transaction is committed or rolled back.)
   //
   // On SQLite, foreign keys need to be off, because some changes can only be made by creating a new version of a
   // table, copying everything across, and dropping the old one.  If foreign keys were on, then dropping the old table
   // would count as deleting all its rows, which isn't allowed if anything refers to them.  See
   // https://www.sqlite.org/lang_altertable.html#otheralter.
   //
   // On PostgreSQL, an ordinary database user isn't allowed to turn foreign keys off, so we have to leave them on.
   // This means that no query in a migration can break a foreign key, even temporarily.  (Deferring the checks until
   // the end of the transaction would not help, as PostgreSQL does not let you alter a table that has checks pending.)
   // We test this in DatabaseTests::testUpgradePostgreSql.
   //
   DbTransaction::SpecialBehaviours const specialBehaviours =
      (database.dbType() == Database::DbType::SQLite) ? DbTransaction::SpecialBehaviour::DISABLE_FOREIGN_KEYS :
                                                        DbTransaction::SpecialBehaviours{};
   DbTransaction dbTransaction{database, connection, "Migrate", specialBehaviours};

   for ( ; oldVersion < newVersion && ret; ++oldVersion) {
      ret &= migrateNext(database, oldVersion, connection);
   }

   // If all statements executed OK, we can commit, otherwise the transaction will roll back when we exit this function
   if (ret) {
      ret &= dbTransaction.commit();
   }

   return ret;
}

int DatabaseSchemaHelper::schemaVersion(QSqlDatabase & db) {
   // Version was a string field in early versions of the code and then became an integer field
   // We'll read it into a QVariant and then work out whether it's a string or an integer
   BtSqlQuery q("SELECT version FROM settings WHERE id=1", db);
   QVariant ver;
   if (q.next() ) {
      ver = q.value("version");
   } else {
      // No settings table in version 2.0.0
      ver = QString("2.0.0");
   }

   // Get the string before we kill it by convert()-ing
   QString const stringVer( ver.toString() );
   qDebug() << Q_FUNC_INFO << "Database schema version" << stringVer;

   // Initially, versioning was done with strings, so we need to convert
   // the old version strings to integer versions
   if (stringVer == "2.0.0") {
      return 1;
   }

   if (stringVer == "2.0.2") {
      return 2;
   }

   if (stringVer == "2.1.0") {
      return 3;
   }

   // Note that we have to do this _after_ we checked for the string versions above.  QVariant::canConvert<int>() will
   // return true on any string content, and QVariant::toInt() will yield 0 if, eg, the variant's string content is
   // "2.0.2".
   if (ver.canConvert<int>()) {
      return ver.toInt();
   }

   qCritical() << "Could not find database version";
   return -1;
}

bool DatabaseSchemaHelper::copyToNewDatabase(QSqlDatabase const & connectionOld,
                                             Database & newDatabase,
                                             QSqlDatabase & connectionNew,
                                             QTextStream & userMessage) {

   // This is to prevent us from over-writing or doing heavens knows what to an existing db
   if (connectionNew.tables().contains(QLatin1String("settings"))) {
      qWarning() << Q_FUNC_INFO << "It appears the database is already configured.";
      if (newDatabase.dbType() == Database::DbType::SQLite) {
         userMessage << QObject::tr(
            "There is already a database in %1.\n\n"
            "If you want to use the data that is already there, try again and say No to transferring your data.  "
            "Otherwise, please move or rename that file first."
         ).arg(connectionNew.databaseName());
      } else {
         userMessage << QObject::tr(
            "Database \"%1\" already contains %2 tables (perhaps from an earlier attempt to transfer your data).\n\n"
            "If you want to use the data that is already there, try again and say No to transferring your data.  "
            "Otherwise, please use an empty database."
         ).arg(connectionNew.databaseName(), CONFIG_APPLICATION_NAME_UC);
      }
      return false;
   }

   BtSqlQuery::clearMostRecentError();

   //
   // We want creating the tables and writing the data to succeed or fail as a whole.  Otherwise, if there were a
   // problem writing the data, we would leave behind a set of empty tables, and it would not be possible to try again.
   // (Both SQLite and PostgreSQL allow tables to be created inside a transaction.)
   //
   // We write things out in an arbitrary order, so foreign keys will not all be valid until we have finished.
   //
   // By the magic of RAII, this will abort if we exit this function (including by throwing an exception) without
   // having called dbTransaction.commit().
   //
   DbTransaction dbTransaction{newDatabase,
                               connectionNew,
                               "DatabaseSchemaHelper::copyToNewDatabase",
                               DbTransaction::SpecialBehaviour::DEFER_FOREIGN_KEYS};

   auto const copyEverything = [&]() {
      if (!dbTransaction.isOk()) {
         qCritical() << Q_FUNC_INFO << "Error starting transaction on new DB";
         return false;
      }

      if (!DatabaseSchemaHelper::create(newDatabase, connectionNew)) {
         qCritical() << Q_FUNC_INFO << "Error creating tables in new DB";
         return false;
      }

      if (!WriteAllObjectStoresToNewDb(newDatabase, connectionNew)) {
         qCritical() << Q_FUNC_INFO << "Error writing data to new DB";
         return false;
      }

      //
      // The settings table is not in an object store, and create() will have set the default content version to 0.  If
      // we left it like that then, the next time the program is run, the user would be asked about adding all the
      // default content again.
      //
      int const defaultContentVersion = DatabaseSchemaHelper::getDefaultContentVersionFromDb(connectionOld);
      if (defaultContentVersion > 0 &&
          !DatabaseSchemaHelper::setDefaultContentVersionFromDb(connectionNew, defaultContentVersion)) {
         qCritical() << Q_FUNC_INFO << "Error setting default content version in new DB";
         return false;
      }

      // If there are any invalid foreign keys, this is where we'll find out
      if (!dbTransaction.commit()) {
         qCritical() << Q_FUNC_INFO << "Error committing data to new DB";
         return false;
      }

      return true;
   };

   if (!copyEverything()) {
      // Errors starting or committing a transaction are on the connection.  All others are on a query.
      QString const queryError = BtSqlQuery::mostRecentError();
      userMessage << (queryError.isEmpty() ? connectionNew.lastError().text() : queryError);
      return false;
   }

   return true;
}