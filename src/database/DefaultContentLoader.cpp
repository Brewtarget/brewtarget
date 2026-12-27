/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * database/DefaultContentLoader.cpp is part of Brewtarget, and is copyright the following authors 2021-2026:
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
#include "database/DefaultContentLoader.h"

#include <algorithm> // For std::any_of and std::equal
#include <cmath>
#include <optional>

#include <boost/json/array.hpp>
#include <boost/json/value.hpp>

#include <QDebug>
#include <QDir>
#include <QList>
#include <QMessageBox>
#include <QMultiHash>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlError>
#include <QTextStream>
#include <QVariant>

#include "Application.h"
#include "config.h"
#include "database/BtSqlQuery.h"
#include "database/Database.h"
#include "database/DatabaseSchemaHelper.h"
#include "database/DbTransaction.h"
#include "database/ObjectStoreWrapper.h"
#include "model/Folder.h"
#include "model/Recipe.h"
#include "serialization/ImportExport.h"
#include "serialization/json/JsonUtils.h"
#include "utils/BtException.h"

namespace {
   char const * const FOLDER_PATH_FOR_SUPPLIED_RECIPES = CONFIG_APPLICATION_NAME_LC;

   //! See comments in DefaultContentLoader::updateContentIfNecessary()
   char const * const IMPORT_FOLDER_PATH = "New ⭐";

   QString getFilePattern(int const contentNumber) {
      return QString{"DefaultContent%1-*"}.arg(contentNumber, 3, 10, QChar{'0'});
   }

   /**
    * \return Names (without path) of the files in \c dir for the given default content number.  There should be exactly one.
    */
   QStringList findDefaultContentFiles(QDir const & dir, int const contentNumber) {
      return dir.entryList({getFilePattern(contentNumber)}, QDir::Files);
   }

   /**
    * \brief Used by \c fillInMissingDetails to read all the records of one type from a dotBeer default content file
    *
    * \return Empty array if there was a problem (which will have been logged)
    */
   boost::json::array readDefaultContentRecords(int const contentNumber, char const * const recordsName) {
      QDir const dir = Application::getResourceDir();
      QStringList const files = findDefaultContentFiles(dir, contentNumber);
      if (files.size() != 1) {
         qWarning() <<
            Q_FUNC_INFO << "Found" << files.size() << "files for default content" << contentNumber << "in" << dir;
         return {};
      }
      try {
         return JsonUtils::loadJsonDocument(dir.absoluteFilePath(files.at(0))).at("DotBeer").at(recordsName).as_array();
      } catch (BtException const & exception) {
         qWarning() << Q_FUNC_INFO << "Could not read" << files.at(0) << ":" << exception.what();
      } catch (std::exception const & exception) {
         // This will be Boost.JSON telling us something is not there, or is not the type we expect
         qWarning() << Q_FUNC_INFO << "Did not find" << recordsName << "in" << files.at(0) << ":" << exception.what();
      }
      return {};
   }

   //! \return The string at \c path in \c record, or empty string if there isn't one
   QString getString(boost::json::value const & record, char const * const path) {
      boost::system::error_code errorCode;
      boost::json::value const * const value = record.find_pointer(path, errorCode);
      return value && value->is_string() ? QString::fromStdString(std::string{value->get_string()}).trimmed() : QString{};
   }

   //! \return The number at \c path in \c record, or \c std::nullopt if there isn't one
   std::optional<double> getNumber(boost::json::value const & record, char const * const path) {
      boost::system::error_code errorCode;
      boost::json::value const * const value = record.find_pointer(path, errorCode);
      return value && value->is_number() ? std::optional<double>{value->to_number<double>()} : std::nullopt;
   }

   /**
    * \brief When there was already something with the same name, we'll have added a number to the end of the name of what we
    *        read in, eg "Cascade (1)".  This gets back to the original name.
    */
   QString withoutNumber(QString const & name) {
      static QRegularExpression const numberAtEnd{" \\([0-9]+\\)$"};
      return QString{name}.remove(numberAtEnd).trimmed();
   }

   bool runQuery(BtSqlQuery & q, QString const & sql, QList<QVariant> const & bindValues = {}) {
      q.prepare(sql);
      for (auto const & bindValue : bindValues) {
         q.addBindValue(bindValue);
      }
      if (!q.exec()) {
         qCritical() << Q_FUNC_INFO << "Error executing" << sql << ":" << q.lastError().text();
         return false;
      }
      return true;
   }

   //! See comment on \c DefaultContentLoader::fillInMissingDetails
   bool fillInHopNotes(BtSqlQuery & q) {
      struct HopRecord {
         QString                      name;
         QString                      origin;
         QString                      substitutes;
         QList<std::optional<double>> figures; // In the order cohumulone, total oil, humulene, myrcene
         std::optional<double>        alpha_pct;
         QString                      notes = ""; // Only set for hops from file
         int                          id = -1;    // Only set for hops from DB
      };

      QList<HopRecord> hopsWithoutNotes;
      if (!runQuery(q,
                    "SELECT id, name, origin, substitutes, cohumulone_pct, total_oil_ml_per_100g, humulene_pct, "
                           "myrcene_pct, alpha_pct "
                    "FROM hop WHERE notes IS NULL OR TRIM(notes) = ''")) {
         return false;
      }
      auto toOptional = [](QVariant const & value) {
         return value.isNull() ? std::nullopt : std::optional<double>{value.toDouble()};
      };
      while (q.next()) {
         hopsWithoutNotes.append({.name        = withoutNumber(q.value(1).toString()),
                                  .origin      = q.value(2).toString().trimmed(),
                                  .substitutes = q.value(3).toString().trimmed(),
                                  .figures     = {toOptional(q.value(4)),
                                                  toOptional(q.value(5)),
                                                  toOptional(q.value(6)),
                                                  toOptional(q.value(7))},
                                  .alpha_pct   = toOptional(q.value(8)),
                                  .id          = q.value(0).toInt()});
      }
      if (hopsWithoutNotes.isEmpty()) {
         // Usual case for a new database.  No need to read in the file.
         return true;
      }

      QMultiHash<QString, HopRecord> suppliedHops;
      for (auto const & record : readDefaultContentRecords(3, "hops")) {
         HopRecord const hop{.name        = getString(record, "/name"),
                             .origin      = getString(record, "/origin"),
                             .substitutes = getString(record, "/substitutes"),
                             .figures     = {getNumber(record, "/cohumulone/value"),
                                             getNumber(record, "/oil_content/total_oil_ml_per_100g"),
                                             getNumber(record, "/oil_content/humulene/value"),
                                             getNumber(record, "/oil_content/myrcene/value")},
                             .alpha_pct   = getNumber(record, "/alpha_acid/value"),
                             .notes       = getString(record, "/notes")};
         if (!hop.notes.isEmpty()) {
            suppliedHops.insert(hop.name, hop);
         }
      }

      auto isSame = [](std::optional<double> const & lhs, std::optional<double> const & rhs) {
         return lhs.has_value() == rhs.has_value() && (!lhs || std::abs(*lhs - *rhs) < 0.001);
      };
      int numUpdated = 0;
      for (auto const & hop : hopsWithoutNotes) {
         for (auto const & supplied : suppliedHops.values(hop.name)) {
            bool const hasFigures = std::any_of(supplied.figures.cbegin(),
                                                supplied.figures.cend(),
                                                [](auto const & figure) { return figure.has_value(); });
            if (hop.origin == supplied.origin &&
                hop.substitutes == supplied.substitutes &&
                std::equal(hop.figures.cbegin(), hop.figures.cend(),
                           supplied.figures.cbegin(), supplied.figures.cend(),
                           isSame) &&
                (hasFigures || isSame(hop.alpha_pct, supplied.alpha_pct))) {
               if (!runQuery(q, "UPDATE hop SET notes = ? WHERE id = ?", {supplied.notes, hop.id})) {
                  return false;
               }
               ++numUpdated;
               break;
            }
         }
      }
      qInfo() <<
         Q_FUNC_INFO << "Filled in notes for" << numUpdated << "of" << hopsWithoutNotes.size() << "hops without notes";
      return true;
   }

   //! See comment on \c DefaultContentLoader::fillInMissingDetails
   bool fillInStyleNumbers(BtSqlQuery & q) {
      struct StyleRecord {
         QString name;
         QString category;
         QString styleGuide;
         QString categoryNumber = ""; // Only set for styles from file
         QString styleLetter = "";    // Only set for styles from file
         int     id = -1;             // Only set for styles from DB
      };

      // NB: We require both to be blank, because, if the user has entered one of them, we don't know that they are using the
      //     same numbering as us.
      QList<StyleRecord> stylesWithoutNumbers;
      if (!runQuery(q,
                    "SELECT id, name, category, style_guide FROM style "
                    "WHERE (category_number IS NULL OR TRIM(category_number) = '') "
                    "AND (style_letter IS NULL OR TRIM(style_letter) = '')")) {
         return false;
      }
      while (q.next()) {
         stylesWithoutNumbers.append({.name       = withoutNumber(q.value(1).toString()),
                                      .category   = q.value(2).toString().trimmed(),
                                      .styleGuide = q.value(3).toString().trimmed(),
                                      .id         = q.value(0).toInt()});
      }
      if (stylesWithoutNumbers.isEmpty()) {
         return true;
      }

      QMultiHash<QString, StyleRecord> suppliedStyles;
      for (auto const & record : readDefaultContentRecords(2, "styles")) {
         StyleRecord const style{.name           = getString(record, "/name"),
                                 .category       = getString(record, "/category"),
                                 .styleGuide     = getString(record, "/style_guide"),
                                 .categoryNumber = getString(record, "/category_number"),
                                 .styleLetter    = getString(record, "/style_letter")};
         if (!style.categoryNumber.isEmpty()) {
            suppliedStyles.insert(style.name, style);
         }
      }

      int numUpdated = 0;
      for (auto const & style : stylesWithoutNumbers) {
         for (auto const & supplied : suppliedStyles.values(style.name)) {
            if (style.category == supplied.category && style.styleGuide == supplied.styleGuide) {
               if (!runQuery(q,
                             "UPDATE style SET category_number = ?, style_letter = ? WHERE id = ?",
                             {supplied.categoryNumber, supplied.styleLetter, style.id})) {
                  return false;
               }
               ++numUpdated;
               break;
            }
         }
      }
      qInfo() <<
         Q_FUNC_INFO << "Filled in numbers for" << numUpdated << "of" << stylesWithoutNumbers.size() <<
         "styles without numbers";
      return true;
   }
}

int constexpr DefaultContentLoader::availableContentVersion = 6;

DefaultContentLoader::UpdateResult DefaultContentLoader::updateContentIfNecessary(QSqlDatabase & db,
                                                                                  QTextStream  & userMessage) {
   //
   // Note that it's a coding error to call this function before the DB schema has been updated to whatever the most
   // current version is.  This is because all the various bits of code that we use to import data will be assuming
   // the DB schema is up-to-date.
   //
   // It's quick to check here, so it doesn't hurt.
   //
   int const dbSchemaVersion = DatabaseSchemaHelper::schemaVersion(db);
   Q_ASSERT(dbSchemaVersion == DatabaseSchemaHelper::latestVersion);

   //
   // In older versions of the software, default data was copied from a SQLite database file (default_db.sqlite) into
   // the user's database (which could be SQLite or PostgreSQL), and special tables (bt_hop, bt_fermentable, etc) kept
   // track of which records in the user's database had been copies from the default database.  This served two
   // purposes.  One was to know which default records were present in the user's database, so we could copy across any
   // new ones when the default data set is augmented.  The other was to allow us to attempt to modify the user's
   // records when corresponding records in the default data set were changed (typically to make corrections).  However,
   // it's risky to modify the user's existing data because you might overwrite changes they've made themselves since
   // the record was imported.  So we stopped trying to do that, and used the special tables just to track which default
   // records had and hadn't yet been imported.
   //
   // The next step was to move the default data a single BeerXML file which, besides simplifying the data import, had a
   // couple of advantages:
   //    - Being a text rather than a binary format, it's much easier in the source code repository to make (and
   //      see) changes to default data.
   //    - Our XML import code already does duplicate detection, so don't need the special tracking tables any more.
   //      We just try to import all the default data, and any records that the user already has will be skipped
   //      over.
   //
   // But, as we added data over time, a single default data file started to become cumbersome to maintain.  So, now we load
   // a sequence of "default content" files.  Each filename begins "DefaultContentNNN-" where NNN is a unique three-digit
   // number from a sequence starting 001.  So, eg, we can have:
   //    DefaultContent001-OriginalDefaultData.beer
   //    DefaultContent002-BJCP_2021_Styles.beer
   //    DefaultContent003-Ingredients-Hops-Yeasts.beer
   //    DefaultContent004-MoreYeasts.beer
   //    DefaultContent005-Fermentables-Recipes.beer
   //    DefaultContent006-MashAndWaterProfiles.beer
   //    etc
   //
   // Each of these files could be BeerXML, BeerJSON or dotBeer, as we use the same function to import them as for files that
   // the user chooses.  For a while, we had a mixture of all three, on the grounds that it was better to keep source data in
   // its original format than convert it.  However, both BeerXML and BeerJSON have things they can't express (eg BeerXML
   // doesn't have a type for Kveik yeasts, and BeerJSON 1.0 doesn't have one for wheat yeasts), so, in version 5.5.0, we
   // converted everything to dotBeer, and all new default content should be in this format.  NB: Because the files kept the
   // same numbers, someone who already loaded the BeerXML or BeerJSON version of a file won't be asked to load the dotBeer
   // one.
   //
   // (The BeerXML and BeerJSON versions of the files live on in the testData directory, as they are good test data -- see
   // unitTests/LargeFileImportTests.h.)
   //
   // *******************************************************************************************************
   // * NOTE that when a new DefaultContentNNN- is added, there are changes to make to the following files: *
   // *    meson.build                                                                                      *
   // *    CMakeLists.txt                                                                                   *
   // *******************************************************************************************************
   //
   // We store in the DB settings table what file number we've already reached.
   //
   int const defaultContentAlreadyLoaded = DatabaseSchemaHelper::getDefaultContentVersionFromDb(db);
   if (defaultContentAlreadyLoaded < 0) {
      qWarning() << Q_FUNC_INFO << "Could not read default_content column from settings table";
      userMessage << "Error reading settings from DB";
      return DefaultContentLoader::UpdateResult::Failed;
   }

   qInfo() <<
      Q_FUNC_INFO << "availableContentVersion:" << DefaultContentLoader::availableContentVersion <<
      ", defaultContentAlreadyLoaded:" << defaultContentAlreadyLoaded;

   //
   // When generating screenshots for the manual, we always want the default content, and there is no-one to ask
   //
   if ((!Application::isInteractive() && !Application::isScreenshotMode()) ||
       defaultContentAlreadyLoaded >= DefaultContentLoader::availableContentVersion) {
      return DefaultContentLoader::UpdateResult::NothingToDo;
   }

   if (Application::isScreenshotMode() ||
       QMessageBox::question(nullptr,
                             QObject::tr("Merge Database"),
                             QObject::tr("New ingredients etc are available. Would you like to add them to your database?"),
                             QMessageBox::Yes | QMessageBox::No,
                             QMessageBox::Yes) == QMessageBox::Yes) {
      bool succeeded = true;

      QStringList inputFiles;
      QDir const dir = Application::getResourceDir();
      for (auto ii = defaultContentAlreadyLoaded + 1; ii <= DefaultContentLoader::availableContentVersion; ++ii) {
         QStringList const matchingFiles = findDefaultContentFiles(dir, ii);
         if (matchingFiles.size() != 1) {
            //
            // This is typically a coding error or a packaging error, unless our data directory has been messed with.
            //
            qCritical() <<
               Q_FUNC_INFO << "Search for default content" << ii << "in directory" << dir << "yielded" <<
               matchingFiles.size() << "results (expecting 1):" << matchingFiles.join(", ");
            userMessage << QObject::tr("Error matching %1 file pattern in %2 directory").arg(getFilePattern(ii),
                                                                                             dir.absolutePath());
            return DefaultContentLoader::UpdateResult::Failed;
         }
         qDebug() << Q_FUNC_INFO << "Will read in" << matchingFiles.at(0);
         inputFiles << dir.absoluteFilePath(matchingFiles.at(0));
      }

      if (inputFiles.size() > 0) {
         //
         // For recipes that are considered "default" ones, we want to put them in a top-level folder that corresponds
         // to the application's name (either "brewken" or "brewtarget").
         //
         // For other things (ingredients, styles, equipments, etc), we'll put them in a folder called "New ⭐".  (At one
         // point, I thought about this having a different name depending on
         // DefaultContentLoader::availableContentVersion, but, on balance, I think that's more confusing than helpful.)
         //
         // Now that we have folder paths in dotBeer and (by extension tags) in BeerXML, we can get what we want by:
         //    - Importing everything into the top-level folder "New ⭐"
         //    - Looking for any recipes in the subfolder "default" (ie in folder "/New ⭐/default") and moving them to
         //      the top-level folder "brewken" or "brewtarget".
         // The second of these is done by DefaultContentLoader::tidyUpAfterImport().
         //
         succeeded = ImportExport::importFromFiles(IMPORT_FOLDER_PATH, inputFiles);
         if (succeeded) {
            succeeded = DefaultContentLoader::tidyUpAfterImport(db, userMessage);
         }

      }

      //
      // ImportExport::importFromFiles will already have shown success/failure pop-ups, and our caller will show the user
      // whatever is in userMessage, so we don't need to interact further with the user here.
      //
      return succeeded ? DefaultContentLoader::UpdateResult::Succeeded : DefaultContentLoader::UpdateResult::Failed;
   }

   //
   // The user didn't want to load the new content.  Some users will never want this content, so we should allow
   // them not to have to get asked about it every time they run the application.
   //
   // This is akin to what we do in Application::checkAgainstLatestRelease
   //
   if (QMessageBox::question(nullptr,
                             QObject::tr("New Data"),
                             QObject::tr("Stop bothering you about new data?"),
                             QMessageBox::Yes | QMessageBox::No,
                             QMessageBox::Yes) == QMessageBox::Yes) {
      //
      // The easiest way to stop further reminders about loading the new data is simply to pretend we already loaded it.
      //
      // As with Application::checkAgainstLatestRelease, this will suppress the reminders until newer data is available.
      // However, unlike with an upgrade, we won't "catch up" on the skipped data if the user later loads a newer set of
      // default data.  (This shouldn't matter as (a) the default data sets are independent and (b) the data sets can be
      // loaded manually.)
      //
      // For example, suppose defaultContentAlreadyLoaded is 2 and DefaultContentLoader::availableContentVersion is 3,
      // and the user doesn't want to take default data set #3.  We set defaultContentAlreadyLoaded to 3 and there are
      // no more reminders, until a later date when DefaultContentLoader::availableContentVersion becomes 4.  At that
      // point, starting the application will again give a prompt about loading in new default data.  The user can
      // refuse (and optionally suppress the reminders in the same way as before) or accept, in which case default data
      // set #4 will be loaded.  But data set #3 will not have been loaded (and never will be by this function).
      //
      //
      bool const succeeded = DatabaseSchemaHelper::setDefaultContentVersionFromDb(
         db,
         DefaultContentLoader::availableContentVersion
      );
      if (!succeeded) {
         // Not a lot we can do here, but at least log a message so the user can know why their request to suppress
         // "Do you want new data" messages was not honoured.
         qCritical() << Q_FUNC_INFO << "Could not update default content version";
      }
   }

   return DefaultContentLoader::UpdateResult::NothingToDo;
}

bool DefaultContentLoader::tidyUpAfterImport(QSqlDatabase & db, QTextStream & userMessage) {
   Folder<Recipe> * const importedDefaultRecipesFolder =
      Folder<Recipe>::get(FolderCommon::joinPaths(IMPORT_FOLDER_PATH, "default"));

   QList<Recipe *> allNewDefaultRecipes;
   if (importedDefaultRecipesFolder) {
      int const importedDefaultRecipesFolderKey = importedDefaultRecipesFolder->key();
      allNewDefaultRecipes = ObjectStoreWrapper::findAllMatching<Recipe>(
         [importedDefaultRecipesFolderKey](Recipe const * recipe) {
            return recipe->containedInFolderId() == importedDefaultRecipesFolderKey;
         }
      );
   }

   //
   // If we need to create the folder that the recipes are going to, we do so before starting the transaction below.
   // Otherwise, if that transaction got rolled back, the recipes would, in memory, be in a folder that no longer exists
   // (and whose ID the DB could then give to another folder).  If things go wrong, it doesn't matter if we leave an empty
   // folder.
   //
   Folder<Recipe> const * suppliedRecipesFolder = nullptr;
   if (!allNewDefaultRecipes.isEmpty()) {
      suppliedRecipesFolder = Folder<Recipe>::ensure(FOLDER_PATH_FOR_SUPPLIED_RECIPES);
      if (suppliedRecipesFolder->key() <= 0) {
         qCritical() << Q_FUNC_INFO << "Unable to create folder" << FOLDER_PATH_FOR_SUPPLIED_RECIPES;
         userMessage << Database::writeFailureMessage();
         return false;
      }
   }

   //
   // We want moving the recipes, deleting the folder(s) they were in, and recording that we're up-to-date on default
   // content to succeed or fail as a whole.  Otherwise, if there were a problem moving the recipes, we wouldn't try again
   // the next time the program is run.  (It's fine to import the same files again, as things we already have will be
   // skipped over as duplicates.)
   //
   // Note that, if the transaction fails, the changes we made to existing objects in memory are not undone.  This is one
   // of the reasons we ask the user to restart the program.
   //
   DbTransaction dbTransaction{Database::instance(), db, "Tidy up after importing default content"};

   if (importedDefaultRecipesFolder) {
      qDebug() <<
         Q_FUNC_INFO << "Moving" << allNewDefaultRecipes.size() << "Recipes from" << importedDefaultRecipesFolder <<
         "to" << FOLDER_PATH_FOR_SUPPLIED_RECIPES;
      // TODO: It would be neat, at some point, to to have a mechanism for setting a property on multiple objects of the
      //       same type, so that we could do it in a single DB update.
      for (auto const recipe : allNewDefaultRecipes) {
         recipe->setContainedInFolderId(suppliedRecipesFolder->key());
      }

      //
      // Now that we moved the newly-imported default Recipes, we remove the "default" Recipe subfolder and then its
      // parent (the "New ⭐" folder).  Any "New ⭐" Hop folder, or Yeast folder etc can be assumed either non-empty or
      // user-created.
      //
      // (If there was an error moving any of the Recipes, then the transaction has already failed, and hardDelete won't
      // do anything.)
      //
      for (Folder<Recipe> * folder : {importedDefaultRecipesFolder, Folder<Recipe>::get(IMPORT_FOLDER_PATH)}) {
         if (folder && folder->empty()) {
            qDebug() << Q_FUNC_INFO << "Deleting empty folder:" << folder;
            ObjectStoreWrapper::hardDelete(*folder);
         }
      }
   }

   //
   // Record that we're up-to-date on default content, so we don't try to read the files in again next time.
   //
   if (!dbTransaction.isOk() ||
       !DatabaseSchemaHelper::setDefaultContentVersionFromDb(db, DefaultContentLoader::availableContentVersion) ||
       !dbTransaction.commit()) {
      qCritical() << Q_FUNC_INFO << "Database error after importing default content";
      userMessage << Database::writeFailureMessage();
      return false;
   }

   return true;
}

bool DefaultContentLoader::fillInMissingDetails(BtSqlQuery & q) {
   return fillInHopNotes(q) && fillInStyleNumbers(q);
}
