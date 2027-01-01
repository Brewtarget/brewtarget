/*======================================================================================================================
 * unitTests/MergeTests.cpp is part of Brewtarget, and is copyright the following authors 2026-2027:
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
 =====================================================================================================================*/
#include "unitTests/MergeTests.h"

#include <algorithm>
#include <cstdlib>
#include <memory>

#include <QAbstractItemModelTester>
#include <QCheckBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QScrollBar>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QTableView>
#include <QtTest/QtTest>

#include "database/BtSqlQuery.h"
#include "database/Database.h"
#include "database/ObjectStoreWrapper.h"
#include "measurement/PhysicalQuantity.h"
#include "model/Boil.h"
#include "model/BoilStep.h"
#include "model/BrewLog.h"
#include "model/Hop.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeUtils.h"
#include "model/StockPurchaseHop.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "qtModels/tableModels/MergeTableModel.h"
#include "tools/MergeDialog.h"
#include "unitTests/TestRegistry.h"
#include "utils/NamedEntityMerge.h"

REGISTER_TEST_CLASS(MergeTests)

MergeTests::MergeTests() = default;

MergeTests::~MergeTests() = default;

namespace {
   template<class NE> std::shared_ptr<NE> makeAndStore(QString const & name) {
      auto item = std::make_shared<NE>(name);
      ObjectStoreWrapper::insert(item);
      return item;
   }

   std::shared_ptr<RecipeAdditionHop> addHop(Recipe & recipe, Hop & hop) {
      auto addition = std::make_shared<RecipeAdditionHop>(recipe, hop);
      addition->setStage(RecipeAddition::Stage::Boil);
      addition->setMeasure(Measurement::PhysicalQuantity::Mass);
      addition->setQuantity(0.050);
      addition->setAddAtTime_mins(60.0);
      recipe.addAddition(addition);
      return addition;
   }

   //! \return -1 if there is an error or the value is NULL
   int intInDb(char const * const columnName, char const * const tableName, NamedEntity const & item) {
      BtSqlQuery query{Database::instance().sqlDatabase()};
      query.prepare(QString{"SELECT %1 FROM %2 WHERE id = ?"}.arg(columnName, tableName));
      query.addBindValue(item.key());
      return (query.exec() && query.next() && !query.value(0).isNull()) ? query.value(0).toInt() : -1;
   }

   QString textInDb(char const * const columnName, char const * const tableName, NamedEntity const & item) {
      BtSqlQuery query{Database::instance().sqlDatabase()};
      query.prepare(QString{"SELECT %1 FROM %2 WHERE id = ?"}.arg(columnName, tableName));
      query.addBindValue(item.key());
      return (query.exec() && query.next()) ? query.value(0).toString() : QString{"NOT FOUND"};
   }

   //! \brief All the names we use in these tests are different, so we usually want to leave that out of the results
   template<class NE> QList<NamedEntityMerge::Field> fieldsExceptName(QList<std::shared_ptr<NE>> const & items) {
      QList<NamedEntityMerge::Field> fields = NamedEntityMerge::fieldsThatDiffer(items);
      fields.removeIf([](auto const & field) { return *field.propertyName == PropertyNames::NamedEntity::name; });
      return fields;
   }

   QStringList propertyNames(QList<NamedEntityMerge::Field> const & fields) {
      QStringList names;
      for (auto const & field : fields) {
         names.append(**field.propertyName);
      }
      return names;
   }
}

void MergeTests::testWater() {
   auto toKeep      = makeAndStore<Water>("Test Merge Water - Keep"  );
   auto toRemove    = makeAndStore<Water>("Test Merge Water - Remove");
   auto other       = makeAndStore<Water>("Test Merge Water - Other" );
   auto baseOnly    = makeAndStore<Recipe>("Test Merge Water - Base Only"   );
   auto targetOnly  = makeAndStore<Recipe>("Test Merge Water - Target Only" );
   auto both        = makeAndStore<Recipe>("Test Merge Water - Both"        );
   auto neither     = makeAndStore<Recipe>("Test Merge Water - Neither"     );
   auto noTarget    = makeAndStore<Recipe>("Test Merge Water - No Target"   );
   baseOnly  ->setWaterBase  (toRemove);
   baseOnly  ->setWaterTarget(other   );
   targetOnly->setWaterBase  (other   );
   targetOnly->setWaterTarget(toRemove);
   both      ->setWaterBase  (toRemove);
   both      ->setWaterTarget(toRemove);
   neither   ->setWaterBase  (other   );
   neither   ->setWaterTarget(other   );
   noTarget  ->setWaterBase  (toRemove);

   QVERIFY(NamedEntityMerge::merge<Water>({toKeep, toRemove}));

   struct Expected {
      Recipe const & recipe;
      int const      baseId;
      int const      targetId;
   };
   for (auto const & expected : {
      Expected{.recipe = *baseOnly  , .baseId = toKeep->key(), .targetId = other ->key()},
      Expected{.recipe = *targetOnly, .baseId = other ->key(), .targetId = toKeep->key()},
      Expected{.recipe = *both      , .baseId = toKeep->key(), .targetId = toKeep->key()},
      Expected{.recipe = *neither   , .baseId = other ->key(), .targetId = other ->key()},
      Expected{.recipe = *noTarget  , .baseId = toKeep->key(), .targetId = -1           },
   }) {
      Recipe const & recipe = expected.recipe;
      QVERIFY2(recipe.getWaterBaseId  () == expected.baseId  , qPrintable(recipe.name()));
      QVERIFY2(recipe.getWaterTargetId() == expected.targetId, qPrintable(recipe.name()));
   }

   QVERIFY(toRemove->deleted());
   QVERIFY(!toKeep->deleted());
   return;
}

void MergeTests::testIngredient() {
   auto toKeep   = makeAndStore<Hop>("Test Merge Hop - Keep"  );
   auto toRemove = makeAndStore<Hop>("Test Merge Hop - Remove");
   toKeep  ->setAlpha_pct(5.0);
   toRemove->setAlpha_pct(5.0);
   auto recipe = makeAndStore<Recipe>("Test Merge Hop - Recipe");
   // The recipe needs enough info to be able to calculate IBU
   recipe->setBatchSize_l(20.0);
   recipe->nonOptBoil()->setPreBoilSize_l(24.0);
   recipe->nonOptBoil()->setBoilTime_mins(60.0); // This also ensures the standard boil profile
   auto addition1 = addHop(*recipe, *toRemove);
   auto addition2 = addHop(*recipe, *toRemove);
   QString const customName{"Test Merge Hop - Custom Addition Name"};
   addition2->setName(customName);
   auto purchase = std::make_shared<StockPurchaseHop>(StockPurchaseHop::instanceNameTemplate().arg(toRemove->name()));
   purchase->setIngredientId(toRemove->key());
   ObjectStoreWrapper::insert(purchase);

   // We merge the less-used hop into the more-used one
   auto const unused = makeAndStore<Hop>("Test Merge Hop - Unused");
   QList<std::shared_ptr<Hop>> hops{toKeep, unused, toRemove};
   NamedEntityMerge::chooseWhichToKeep(hops);
   QCOMPARE(hops, (QList<std::shared_ptr<Hop>>{toRemove, unused, toKeep}));

   // But here we deliberately do the opposite, as it tests more
   QVERIFY(NamedEntityMerge::merge<Hop>({toKeep, toRemove}));
   QCOMPARE(addition1->ingredientId(), toKeep->key());
   QCOMPARE(addition2->ingredientId(), toKeep->key());
   QCOMPARE(purchase ->ingredientId(), toKeep->key());
   QCOMPARE(intInDb("hop_id" , "hop_in_recipe", *addition1), toKeep->key());
   QCOMPARE(intInDb("hop_id" , "hop_in_recipe", *addition2), toKeep->key());
   QCOMPARE(intInDb("hop_id" , "hop_stock_purchase", *purchase ), toKeep->key());
   QCOMPARE(intInDb("deleted", "hop"          , *toRemove ), 1);
   QCOMPARE(toKeep  ->numRecipesUsedIn(), 1);
   QCOMPARE(toRemove->numRecipesUsedIn(), 0);

   // Names should change unless they had been customised
   QCOMPARE(addition1->name(), RecipeAdditionHop::instanceNameTemplate().arg(toKeep->name()));
   QCOMPARE(addition2->name(), customName);
   QCOMPARE(purchase ->name(), StockPurchaseHop::instanceNameTemplate().arg(toKeep->name()));

   //
   // The recipe should hear about changes to its new hop.  It should do so once per change, even though the hop is used
   // twice.
   //
   recipe->IBU(); // Make sure recipe has done its calculations
   int numRecalcs = 0;
   auto const connection = QObject::connect(
      recipe.get(),
      &NamedEntity::changed,
      recipe.get(),
      [&numRecalcs](QMetaProperty const property, [[maybe_unused]] QVariant const value) {
         if (property.name() == PropertyNames::Recipe::IBU) {
            ++numRecalcs;
         }
      }
   );
   double const oldIbu = recipe->IBU();
   QVERIFY(oldIbu > 0.0);
   toKeep->setAlpha_pct(10.0);
   QObject::disconnect(connection);
   QVERIFY2(recipe->IBU() > oldIbu * 1.9,
            qPrintable(QString{"IBU was %1, now %2"}.arg(oldIbu).arg(recipe->IBU())));
   QCOMPARE(numRecalcs, 1);
   return;
}

void MergeTests::testBrewedRecipe() {
   bool const savedVersioning = RecipeUtils::getAutomaticVersioningEnabled();
   RecipeUtils::setAutomaticVersioningEnabled(true);
   auto restoreVersioning = qScopeGuard([savedVersioning]() {
      RecipeUtils::setAutomaticVersioningEnabled(savedVersioning);
   });

   auto toKeep   = makeAndStore<Hop>("Test Merge Brewed - Keep"  );
   auto toRemove = makeAndStore<Hop>("Test Merge Brewed - Remove");
   auto recipe   = makeAndStore<Recipe>("Test Merge Brewed - Recipe");
   auto addition = addHop(*recipe, *toRemove);
   auto brewLog = std::make_shared<BrewLog>(*recipe);
   brewLog->populateNote(recipe.get());
   ObjectStoreWrapper::insert(brewLog);
   QCOMPARE(recipe->brewLogs().size(), 1);
   int const numRecipes = ObjectStoreWrapper::getAll<Recipe>().size();

   QVERIFY(NamedEntityMerge::merge<Hop>({toKeep, toRemove}));
   QCOMPARE(addition->ingredientId(), toKeep->key());
   QCOMPARE(ObjectStoreWrapper::getAll<Recipe>().size(), numRecipes);
   QVERIFY(!recipe->hasAncestors());
   QCOMPARE(recipe->brewLogs().size(), 1);
   QCOMPARE(toRemove->numRecipesUsedIn(), 0);

   // Versioning should be back on afterwards
   QVERIFY(RecipeUtils::getAutomaticVersioningEnabled());
   return;
}

void MergeTests::testLocked() {
   auto locked   = makeAndStore<Mash>("Test Merge Locked - Locked"  );
   auto unlocked = makeAndStore<Mash>("Test Merge Locked - Unlocked");
   auto recipe   = makeAndStore<Recipe>("Test Merge Locked - Recipe");
   recipe->setMash(unlocked);
   locked->setLocked(true);

   // Refuse to delete the locked mash
   QVERIFY(!NamedEntityMerge::merge<Mash>({unlocked, locked}));
   QVERIFY(!locked->deleted());

   // Being locked trumps being used in more recipes, whichever way round we start
   for (bool const lockedFirst : {true, false}) {
      QList<std::shared_ptr<Mash>> mashes;
      if (lockedFirst) {
         mashes = {locked, unlocked};
      } else {
         mashes = {unlocked, locked};
      }
      NamedEntityMerge::chooseWhichToKeep(mashes);
      QCOMPARE(mashes, (QList<std::shared_ptr<Mash>>{locked, unlocked}));
   }

   // Also refuse to change the locked mash
   unlocked->setNotes("Test notes");
   QVERIFY(!NamedEntityMerge::merge<Mash>({locked, unlocked},
                                          {{.propertyName = &PropertyNames::Mash::notes, .item = 1}}));
   QCOMPARE(locked->notes(), QString{});
   QVERIFY(!unlocked->deleted());

   QVERIFY(NamedEntityMerge::merge<Mash>({locked, unlocked}));
   QVERIFY(locked->locked());
   QVERIFY(unlocked->deleted());
   QCOMPARE(recipe->mash()->key(), locked->key());
   QCOMPARE(intInDb("mash_id", "recipe", *recipe), locked->key());
   return;
}

void MergeTests::testWhichToKeep() {
   auto oldest   = makeAndStore<Hop>("Test Merge Which - Oldest"  );
   auto mostUsed = makeAndStore<Hop>("Test Merge Which - Most Used");
   auto older    = makeAndStore<Hop>("Test Merge Which - Older"   );
   auto newer    = makeAndStore<Hop>("Test Merge Which - Newer"   );
   auto recipeA  = makeAndStore<Recipe>("Test Merge Which - Recipe A");
   auto recipeB  = makeAndStore<Recipe>("Test Merge Which - Recipe B");
   QCOMPARE(NamedEntityMerge::numRecipesUsingAny<Hop>({oldest, mostUsed}), 0);
   addHop(*recipeA, *mostUsed);
   addHop(*recipeB, *mostUsed);
   addHop(*recipeB, *older   );
   addHop(*recipeB, *newer   );

   // Most used first, then, if they are used the same amount, newest first
   QList<std::shared_ptr<Hop>> hops{oldest, older, newer, mostUsed};
   NamedEntityMerge::chooseWhichToKeep(hops);
   QCOMPARE(hops, (QList<std::shared_ptr<Hop>>{mostUsed, newer, older, oldest}));

   // No double-counting of a recipe that uses more than one of the items
   QCOMPARE(NamedEntityMerge::numRecipesUsingAny(hops), 2);
   QCOMPARE(NamedEntityMerge::numRecipesUsingAny<Hop>({older, newer}), 1);

   // If the most used one is blank, we should suggest the value from the next one
   oldest->setNotes("Oldest");
   older ->setNotes("Older" );
   newer ->setNotes("Newer" );
   auto fields = fieldsExceptName(hops);
   QCOMPARE(propertyNames(fields), QStringList{*PropertyNames::Hop::notes});
   QCOMPARE(fields.first().values.at(fields.first().suggested), QString{"Newer"});
   mostUsed->setNotes("Most used");
   fields = fieldsExceptName(hops);
   QCOMPARE(fields.first().values.at(fields.first().suggested), QString{"Most used"});
   return;
}

void MergeTests::testKeptInSyncMash() {
   auto toKeep   = makeAndStore<Mash>("Test Merge In Sync - Keep"  );
   auto unused   = makeAndStore<Mash>("Test Merge In Sync - Unused");
   auto toRemove = makeAndStore<Mash>("Test Merge In Sync - Remove");
   auto recipeA  = makeAndStore<Recipe>("Test Merge In Sync - Recipe A");
   auto recipeB  = makeAndStore<Recipe>("Test Merge In Sync - Recipe B");
   recipeA->setMash(toKeep  );
   recipeB->setMash(toRemove);
   toKeep->setKeptInSync(true);

   // Still only used by one recipe, so no reason to change anything
   QVERIFY(NamedEntityMerge::merge<Mash>({toKeep, unused}));
   QVERIFY(toKeep->keptInSync());

   QVERIFY(NamedEntityMerge::merge<Mash>({toKeep, toRemove}));
   QVERIFY(!toKeep->keptInSync());
   QCOMPARE(recipeA->mash()->key(), toKeep->key());
   QCOMPARE(recipeB->mash()->key(), toKeep->key());
   return;
}

void MergeTests::testFailedWrite() {
   auto toKeep   = makeAndStore<Hop>("Test Merge Failure - Keep"  );
   auto toRemove = makeAndStore<Hop>("Test Merge Failure - Remove");
   auto recipe   = makeAndStore<Recipe>("Test Merge Failure - Recipe");
   auto addition = addHop(*recipe, *toRemove);
   auto purchase = std::make_shared<StockPurchaseHop>("Test Merge Failure - Purchase");
   purchase->setIngredientId(toRemove->key());
   ObjectStoreWrapper::insert(purchase);

   //
   // The recipe addition gets changed first, so make the update of the stock purchase fail
   //
   QSqlDatabase db = Database::instance().sqlDatabase();
   auto const runSql = [&db](char const * const sql) {
      BtSqlQuery query{db};
      query.prepare(sql);
      return query.exec();
   };
   QVERIFY(runSql("CREATE TEMP TRIGGER refuse_purchase_update BEFORE UPDATE ON hop_stock_purchase "
                  "BEGIN SELECT RAISE(ABORT, 'Update refused for unit test'); END"));
   auto cleanup = qScopeGuard([&runSql]() {
      runSql("DROP TRIGGER IF EXISTS refuse_purchase_update");
      return;
   });

   toRemove->setOrigin("Test Origin");
   QVERIFY(!NamedEntityMerge::merge<Hop>({toKeep, toRemove}, {{.propertyName = &PropertyNames::Hop::origin, .item = 1}}));
   QCOMPARE(textInDb("origin", "hop", *toKeep), QString{});
   QCOMPARE(intInDb("hop_id" , "hop_in_recipe"     , *addition), toRemove->key());
   QCOMPARE(intInDb("hop_id" , "hop_stock_purchase", *purchase), toRemove->key());
   QCOMPARE(intInDb("deleted", "hop"               , *toRemove), 0);
   // It should not be marked as deleted in memory either
   QVERIFY(!toRemove->deleted());
   return;
}

void MergeTests::testDifferences() {
   auto lhs = makeAndStore<Mash>("Test Merge Differences (1)");
   auto rhs = makeAndStore<Mash>("Test Merge Differences"    );
   QList<std::shared_ptr<Mash>> const mashes{lhs, rhs};
   auto addStep = [](Mash & mash, double const temp_c, double const amount_l) {
      auto step = std::make_shared<MashStep>("Test Sacch Rest");
      step->setStartTemp_c  (temp_c  );
      step->setStepTime_mins(60.0    );
      step->setAmount_l     (amount_l);
      mash.add(step);
      return step;
   };
   auto lhsStep = addStep(*lhs, 65.0, 12.0);
   auto rhsStep = addStep(*rhs, 65.0, 12.0);
   QVERIFY(*lhs == *rhs);

   // We should suggest the name without a number on the end
   QList<NamedEntityMerge::Field> fields = NamedEntityMerge::fieldsThatDiffer(mashes);
   QCOMPARE(propertyNames(fields), QStringList{*PropertyNames::NamedEntity::name});
   QCOMPARE(fields.first().suggested, 1);
   QVERIFY(fields.first().isText);

   // These are worth showing, even though they don't stop two mashes being equal
   lhs->setKeptInSync(true);
   fields = fieldsExceptName(mashes);
   QCOMPARE(propertyNames(fields), QStringList{*PropertyNames::Mash::keptInSync});
   QVERIFY(!fields.first().isText);
   QVERIFY(*lhs == *rhs);
   lhs->setKeptInSync(false);

   // We should suggest the notes that are not blank
   rhs->setNotes("Test notes");
   fields = fieldsExceptName(mashes);
   QCOMPARE(propertyNames(fields), QStringList{*PropertyNames::Mash::notes});
   QCOMPARE(fields.first().values, (QStringList{"", "Test notes"}));
   QCOMPARE(fields.first().suggested, 1);
   QVERIFY(fields.first().isText);
   QVERIFY(*lhs == *rhs);

   // Where neither is blank, we suggest the one from the item we are keeping
   lhs->setNotes("Other test notes");
   QCOMPARE(fieldsExceptName(mashes).first().suggested, 0);
   lhs->setNotes("Test notes");

   //
   // For steps, we should show the temperature and time, plus anything else that differs
   //
   rhsStep->setAmount_l(15.0);
   fields = fieldsExceptName(mashes);
   QCOMPARE(propertyNames(fields), QStringList{*PropertyNames::OwnedSet::items});
   QCOMPARE(fields.first().label, Mash::localisedName_steps());
   QVERIFY(!fields.first().isText);
   QString const amountLabel = MashStep::typeLookup.getType(PropertyNames::MashStep::amount_l).localisedName();
   for (QString const & value : fields.first().values) {
      QVERIFY2(value.startsWith("1. Test Sacch Rest ("), qPrintable(value));
      QVERIFY2(value.contains(amountLabel)             , qPrintable(value));
   }
   rhsStep->setAmount_l(12.0);

   // No need to mention the amount if it's the same
   rhsStep->setStartTemp_c(68.0);
   fields = fieldsExceptName(mashes);
   QCOMPARE(fields.size(), 1);
   for (QString const & value : fields.first().values) {
      QVERIFY2(!value.contains(amountLabel), qPrintable(value));
   }

   // It should be OK for there to be different numbers of steps
   addStep(*rhs, 76.0, 5.0);
   fields = fieldsExceptName(mashes);
   QCOMPARE(fields.first().values.at(0).split("\n").size(), 1);
   QCOMPARE(fields.first().values.at(1).split("\n").size(), 2);

   //
   // Boil steps don't have to have a temperature or time
   //
   auto boil      = makeAndStore<Boil>("Test Merge Differences");
   auto otherBoil = makeAndStore<Boil>("Test Merge Differences (1)");
   boil->add(std::make_shared<BoilStep>("Test Boil Step"));
   fields = fieldsExceptName<Boil>({boil, otherBoil});
   QCOMPARE(fields.size(), 1);
   QVERIFY2(fields.first().values.at(0).startsWith("1. Test Boil Step"), qPrintable(fields.first().values.at(0)));

   //
   // If we assume any of the ingredients is always on hand, then suggest that for the result
   //
   auto hop      = makeAndStore<Hop>("Test Merge Differences");
   auto otherHop = makeAndStore<Hop>("Test Merge Differences (1)");
   QCOMPARE(propertyNames(fieldsExceptName<Hop>({hop, otherHop})), QStringList{});
   otherHop->setAssumeAlwaysOnHand(true);
   fields = fieldsExceptName<Hop>({hop, otherHop});
   QCOMPARE(propertyNames(fields), QStringList{*PropertyNames::Ingredient::assumeAlwaysOnHand});
   QCOMPARE(fields.first().suggested, 1);
   QVERIFY(*hop == *otherHop);
   return;
}

void MergeTests::testLinkedFields() {
   auto first  = makeAndStore<Yeast>("Test Merge Linked - First" );
   auto second = makeAndStore<Yeast>("Test Merge Linked - Second");
   auto third  = makeAndStore<Yeast>("Test Merge Linked - Third" );
   first ->setMinTemperature_c(15.0);
   second->setMinTemperature_c(16.0);
   third ->setMinTemperature_c(17.0);
   third ->setMaxTemperature_c(22.0);
   // This would be between the minimum and maximum temperatures if we didn't put them together
   second->setNotes("Test notes");

   auto const fields = fieldsExceptName<Yeast>({first, second, third});
   QStringList const names = propertyNames(fields);
   auto const minIndex = names.indexOf(*PropertyNames::Yeast::minTemperature_c);
   auto const maxIndex = names.indexOf(*PropertyNames::Yeast::maxTemperature_c);
   QVERIFY(minIndex >= 0);
   QVERIFY(maxIndex >= 0);
   QCOMPARE(std::abs(minIndex - maxIndex), 1);
   QVERIFY(fields.at(minIndex).linkedGroup != 0);
   QCOMPARE(fields.at(maxIndex).linkedGroup, fields.at(minIndex).linkedGroup);
   // Even though the first item has a minimum, only the third has both
   QCOMPARE(fields.at(minIndex).suggested, 2);
   QCOMPARE(fields.at(maxIndex).suggested, 2);

   auto const notesIndex = names.indexOf(*PropertyNames::Yeast::notes);
   QCOMPARE(fields.at(notesIndex).linkedGroup, 0);
   QCOMPARE(fields.at(notesIndex).suggested, 1);
   return;
}

void MergeTests::testChoices() {
   auto first  = makeAndStore<Hop>("Test Merge Choices (1)");
   auto second = makeAndStore<Hop>("Test Merge Choices (2)");
   auto third  = makeAndStore<Hop>("Test Merge Choices (3)");
   auto recipe = makeAndStore<Recipe>("Test Merge Choices - Recipe");
   auto addition2 = addHop(*recipe, *second);
   auto addition3 = addHop(*recipe, *third );
   first ->setAlpha_pct(5.0);
   second->setAlpha_pct(6.0);
   third ->setAlpha_pct(7.0);
   first ->setOrigin("Origin 1");
   second->setOrigin("Origin 2");
   second->setHumulene_pct(20.0);
   third ->setNotes("Notes 3");
   third ->setContainedInFolderPath("/Test Merge Folder/Subfolder");

   QVERIFY(NamedEntityMerge::merge<Hop>(
      {first, second, third},
      {{.propertyName = &PropertyNames::NamedEntity::name, .text = "Test Merge Choices"},
       {.propertyName = &PropertyNames::Hop::alpha_pct   , .item = 2},
       {.propertyName = &PropertyNames::Hop::humulene_pct, .item = 1},
       {.propertyName = &PropertyNames::Hop::notes       , .text = "Edited notes"},
       {.propertyName = &PropertyNames::FolderPropertyBase::containedInFolderPath, .item = 2}}
   ));
   QCOMPARE(first->name()                 , QString{"Test Merge Choices"});
   QCOMPARE(first->alpha_pct()            , 7.0);
   QCOMPARE(first->humulene_pct().value_or(0.0), 20.0);
   QCOMPARE(first->notes()                , QString{"Edited notes"});
   QCOMPARE(first->origin()               , QString{"Origin 1"});
   QCOMPARE(first->containedInFolderPath(), third->containedInFolderPath());
   QVERIFY (first->containedInFolderId() > 0);
   QCOMPARE(textInDb("name" , "hop", *first), QString{"Test Merge Choices"});
   QCOMPARE(textInDb("notes", "hop", *first), QString{"Edited notes"});
   QVERIFY(!first ->deleted());
   QVERIFY( second->deleted());
   QVERIFY( third ->deleted());
   QCOMPARE(addition2->ingredientId(), first->key());
   QCOMPARE(addition3->ingredientId(), first->key());
   // Additions should get the new name
   QCOMPARE(addition2->name(), RecipeAdditionHop::instanceNameTemplate().arg("Test Merge Choices"));

   //
   // Steps are different because each one can only have one owner
   //
   auto mash1 = makeAndStore<Mash>("Test Merge Choices - Mash 1");
   auto mash2 = makeAndStore<Mash>("Test Merge Choices - Mash 2");
   mash1->add(std::make_shared<MashStep>("Test Step 1"));
   for (QString const name : {"Test Step A", "Test Step B"}) {
      mash2->add(std::make_shared<MashStep>(name));
   }
   QVERIFY(NamedEntityMerge::merge<Mash>({mash1, mash2},
                                         {{.propertyName = &PropertyNames::OwnedSet::items, .item = 1}}));
   QCOMPARE(mash1->steps().size(), 2);
   QCOMPARE(mash1->stepAt(1)->name(), QString{"Test Step A"});
   QCOMPARE(mash1->stepAt(2)->name(), QString{"Test Step B"});
   QCOMPARE(mash1->stepAt(1)->ownerId(), mash1->key());
   QCOMPARE(mash2->steps().size(), 2);
   return;
}

void MergeTests::testTableModel() {
   using namespace NamedEntityMerge;
   QList<Field> const fields{
      {.propertyName = &PropertyNames::NamedEntity::name, .label = "Name" , .values = {"A (1)", "A" , "B" }, .suggested = 1, .isText = true},
      {.propertyName = &PropertyNames::Hop::alphaMin_pct, .label = "Min"  , .values = {"3"    , "4" , "5" }, .suggested = 0, .linkedGroup = 1},
      {.propertyName = &PropertyNames::Hop::alphaMax_pct, .label = "Max"  , .values = {"6"    , "7" , "7" }, .suggested = 0, .linkedGroup = 1},
      {.propertyName = &PropertyNames::Hop::notes       , .label = "Notes", .values = {"N1\n.", ""  , "N3"}, .suggested = 0, .isText = true},
   };
   QStringList const headings{"First", "Second", "Third"};
   auto const results = [](MergeTableModel const & model) {
      QStringList texts;
      for (int row = 0; row < model.rowCount(); ++row) {
         texts.append(model.fullText(model.index(row, model.resultColumn())));
      }
      return texts;
   };

   MergeTableModel model{headings, "Result heading", fields, true};
   QAbstractItemModelTester const modelTester{&model, QAbstractItemModelTester::FailureReportingMode::QtTest};
   QCOMPARE(model.rowCount(), 4);
   QCOMPARE(model.columnCount(), 4);
   QCOMPARE(results(model), (QStringList{"A", "3", "6", "N1\n."}));
   QCOMPARE(model.choices().size(), 1);
   QCOMPARE(model.headerData(2, Qt::Horizontal).toString(), QString{"Third"});
   QCOMPARE(model.headerData(3, Qt::Horizontal).toString(), QString{"Result heading"});

   // Choosing one of a linked pair chooses the other
   QVERIFY(model.setData(model.index(2, 2), Qt::Checked, Qt::CheckStateRole));
   QCOMPARE(results(model), (QStringList{"A", "5", "7", "N1\n."}));
   QCOMPARE(model.data(model.index(1, 2), Qt::CheckStateRole).toInt(), static_cast<int>(Qt::Checked  ));
   QCOMPARE(model.data(model.index(1, 0), Qt::CheckStateRole).toInt(), static_cast<int>(Qt::Unchecked));

   // Clicking on the one that's already chosen should not un-choose it
   QVERIFY(model.setData(model.index(2, 2), Qt::Unchecked, Qt::CheckStateRole));
   QCOMPARE(results(model), (QStringList{"A", "5", "7", "N1\n."}));

   model.chooseAll(1);
   QCOMPARE(results(model), (QStringList{"A", "4", "7", ""}));

   // Only text fields can be edited
   QVERIFY(!model.canSetResultText(1));
   model.setResultText(1, "9");
   QCOMPARE(results(model).at(1), QString{"4"});
   model.setResultText(3, "Edited");
   QCOMPARE(results(model).at(3), QString{"Edited"});
   for (int column = 0; column < model.resultColumn(); ++column) {
      QCOMPARE(model.data(model.index(3, column), Qt::CheckStateRole).toInt(), static_cast<int>(Qt::Unchecked));
   }
   QCOMPARE(model.choices().last().text.value_or("NOT SET"), QString{"Edited"});
   auto const isEdited = [&model](int const row) {
      return model.index(row, model.resultColumn()).data(MergeTableModel::IsEditedRole).toBool();
   };
   QVERIFY( isEdited(3));
   QVERIFY(!isEdited(1));
   // Editing it back to the same as one of the items is the same as choosing that item
   QVERIFY(model.setData(model.index(3, model.resultColumn()), "N3", Qt::EditRole));
   QVERIFY(!isEdited(3));
   QCOMPARE(model.data(model.index(3, 2), Qt::CheckStateRole).toInt(), static_cast<int>(Qt::Checked));
   // Can't edit the items themselves, or a result that isn't text
   QVERIFY(!model.setData(model.index(3, 0), "Edited", Qt::EditRole));
   QVERIFY(!model.setData(model.index(1, model.resultColumn()), "9", Qt::EditRole));
   QCOMPARE(results(model), (QStringList{"A", "4", "7", "N3"}));
   // If the user clears a field, that's different from not having edited it
   model.chooseAll(0);
   QCOMPARE(model.choices().size(), 0);
   model.setResultText(3, "");
   QCOMPARE(results(model).at(3), QString{});
   QCOMPARE(model.choices().size(), 1);

   QVERIFY(!model.canCombineTexts(0));
   QVERIFY(!model.canCombineTexts(1));
   QVERIFY( model.canCombineTexts(3));
   model.combineTexts(3);
   QCOMPARE(results(model).at(3), QString{"N1\n.\n\nN3"});

   // We can't have a blank name, and it has to be on one line
   model.setResultText(0, " \n ");
   QCOMPARE(model.choices().size(), 1);
   model.setResultText(0, "New\nname ");
   QCOMPARE(model.choices().first().text.value_or("NOT SET"), QString{"New name"});

   // If the first item is locked, then everything has to come from that
   MergeTableModel lockedModel{headings, "Result heading", fields, false};
   QCOMPARE(results(lockedModel), (QStringList{"A (1)", "3", "6", "N1\n."}));
   lockedModel.chooseAll(1);
   lockedModel.setResultText(3, "Edited");
   QVERIFY(!lockedModel.canCombineTexts(3));
   QVERIFY(!lockedModel.flags(lockedModel.index(3, lockedModel.resultColumn())).testFlag(Qt::ItemIsEditable));
   QCOMPARE(results(lockedModel), (QStringList{"A (1)", "3", "6", "N1\n."}));
   QCOMPARE(lockedModel.choices().size(), 0);
   return;
}

void MergeTests::testDialog() {
   auto first  = makeAndStore<Hop>("Test Merge Dialog"    );
   auto second = makeAndStore<Hop>("Test Merge Dialog (1)");
   first ->setAlpha_pct(5.0);
   second->setAlpha_pct(6.0);
   // Check that editing doesn't change the line endings if the user didn't change anything
   first ->setNotes("Notes\r\n1");
   second->setNotes("Notes 2");
   QList<std::shared_ptr<Hop>> const hops{first, second};
   auto const fields = NamedEntityMerge::fieldsThatDiffer(hops);
   int const alphaRow = static_cast<int>(propertyNames(fields).indexOf(*PropertyNames::Hop::alpha_pct));
   int const nameRow  = static_cast<int>(propertyNames(fields).indexOf(*PropertyNames::NamedEntity::name));
   int const notesRow = static_cast<int>(propertyNames(fields).indexOf(*PropertyNames::Hop::notes    ));

   MergeDialog::Info info{.title             = "Test",
                          .typeName          = "Test Type",
                          .itemHeadings      = {"First\n#1", "Second\n#2"},
                          .fields            = fields,
                          .numFieldsCompared = 99,
                          .numRecipes        = 7};
   MergeDialog dialog{info};
   dialog.show();
   auto const labels = dialog.findChildren<QLabel *>();
   QVERIFY(std::ranges::any_of(labels, [&](QLabel const * label) {
      return label->text().contains(
         MergeDialog::tr("%1 of %2 fields differ between the two %3 records below.").arg(fields.size()).arg(99).arg(
            "Test Type"
         )
      );
   }));
   auto * tableView = dialog.findChild<QTableView *>();
   QVERIFY(tableView);
   auto const model = tableView->model();
   int const resultColumn = model->columnCount() - 1;

   // Click in a cell, but not on its radio button
   QModelIndex const alphaIndex = model->index(alphaRow, 1);
   tableView->scrollTo(alphaIndex);
   QTest::mouseClick(tableView->viewport(), Qt::LeftButton, {}, tableView->visualRect(alphaIndex).center());
   QCOMPARE(dialog.choices().size(), 1);
   QCOMPARE(dialog.choices().first().item, 1);

   // Use the keyboard
   tableView->setCurrentIndex(model->index(alphaRow, 0));
   QTest::keyClick(tableView, Qt::Key_Space);
   QCOMPARE(dialog.choices().size(), 0);

   // This should not close the dialog
   QTest::keyClick(tableView, Qt::Key_Return);
   QVERIFY(dialog.isVisible());

   //
   // Edit the notes in the table.  We do this the same way the user would, except that, each time, we have to find the
   // editor that the table created.
   //
   QModelIndex const notesIndex = model->index(notesRow, resultColumn);
   auto const doubleClick = [tableView](QModelIndex const & index) {
      tableView->scrollTo(index);
      QPoint const position = tableView->visualRect(index).center();
      // A real double click starts with an ordinary one
      QTest::mouseClick (tableView->viewport(), Qt::LeftButton, {}, position);
      QTest::mouseDClick(tableView->viewport(), Qt::LeftButton, {}, position);
   };
   auto const findEditor = [tableView]<class EditorType>(EditorType const *) -> EditorType * {
      // There might also be a previous editor that Qt hasn't got around to deleting yet
      for (auto * editor : tableView->viewport()->findChildren<EditorType *>()) {
         if (editor->isVisible()) {
            return editor;
         }
      }
      return nullptr;
   };
   QPlainTextEdit const * const multiLine = nullptr;
   QLineEdit      const * const oneLine   = nullptr;
   auto const isEdited = [&notesIndex]() { return notesIndex.data(MergeTableModel::IsEditedRole).toBool(); };

   // Only the result can be edited, and only if it's text
   doubleClick(model->index(notesRow, 0));
   QVERIFY(!findEditor(multiLine));
   doubleClick(model->index(alphaRow, resultColumn));
   QVERIFY(!findEditor(multiLine));
   QVERIFY(!findEditor(oneLine));
   doubleClick(model->index(nameRow, resultColumn));
   QVERIFY(findEditor(oneLine));
   QTest::keyClick(findEditor(oneLine), Qt::Key_Escape);
   QVERIFY(!findEditor(oneLine));
   QVERIFY(dialog.isVisible());

   // Opening and closing the editor without changing anything should have no effect
   doubleClick(notesIndex);
   QVERIFY(findEditor(multiLine));
   QTest::keyClick(findEditor(multiLine), Qt::Key_Tab);
   QVERIFY(!findEditor(multiLine));
   QVERIFY(!isEdited());
   QCOMPARE(notesIndex.data(Qt::EditRole).toString(), QString{"Notes\r\n1"});
   QCOMPARE(dialog.choices().size(), 0);

   // Pressing Enter should give a new line rather than close the editor
   doubleClick(notesIndex);
   auto * textEdit = findEditor(multiLine);
   QVERIFY(textEdit);
   textEdit->selectAll();
   QTest::keyClicks(textEdit, "Notes 1");
   QTest::keyClick (textEdit, Qt::Key_Return);
   QTest::keyClicks(textEdit, "and more");
   QVERIFY(textEdit->isVisible());
   QTest::keyClick(textEdit, Qt::Key_Tab);
   QCOMPARE(notesIndex.data().toString(), QString{"Notes 1\nand more"});
   QVERIFY(isEdited());
   QCOMPARE(model->index(notesRow, 0).data(Qt::CheckStateRole).toInt(), static_cast<int>(Qt::Unchecked));
   QCOMPARE(model->index(notesRow, 1).data(Qt::CheckStateRole).toInt(), static_cast<int>(Qt::Unchecked));

   // Cancelling an edit should not cancel the dialog
   doubleClick(notesIndex);
   textEdit = findEditor(multiLine);
   QVERIFY(textEdit);
   QTest::keyClicks(textEdit, "Oops");
   QTest::keyClick(textEdit, Qt::Key_Escape);
   QVERIFY(dialog.isVisible());
   QCOMPARE(notesIndex.data().toString(), QString{"Notes 1\nand more"});

   //
   // "Use Both" should be there for the notes but not for the name or for numbers, and should be in the right row
   //
   auto const rowButtons = tableView->verticalHeader()->viewport()->findChildren<QPushButton *>();
   QCOMPARE(rowButtons.size(), 1);
   QCOMPARE(rowButtons.first()->text(), MergeDialog::tr("Use Both"));
   QCOMPARE(tableView->verticalHeader()->logicalIndexAt(rowButtons.first()->geometry().center()), notesRow);
   QTest::mouseClick(rowButtons.first(), Qt::LeftButton);
   QCOMPARE(notesIndex.data().toString(), QString{"Notes\r\n1\n\nNotes 2"});
   QVERIFY(isEdited());

   //
   // "Choose All" should be there for the items but not the result, and should be in the right column
   //
   auto const chooseAllButtonsFor = [](QTableView const & view) {
      return view.horizontalHeader()->viewport()->findChildren<QPushButton *>(Qt::FindDirectChildrenOnly);
   };
   auto const checkButtonPositions = [&chooseAllButtonsFor](QTableView const & view) {
      auto const buttons = chooseAllButtonsFor(view);
      for (int column = 0; column < buttons.size(); ++column) {
         QCOMPARE(view.horizontalHeader()->logicalIndexAt(buttons.at(column)->geometry().center()), column);
      }
   };
   auto const chooseAllButtons = chooseAllButtonsFor(*tableView);
   QCOMPARE(chooseAllButtons.size(), 2);
   checkButtonPositions(*tableView);
   auto const choicesBefore = dialog.choices().size();
   QTest::mouseClick(chooseAllButtons.at(1), Qt::LeftButton);
   QCOMPARE(dialog.choices().size(), fields.size());
   QTest::mouseClick(chooseAllButtons.at(0), Qt::LeftButton);
   QCOMPARE(dialog.choices().size(), 0);
   dynamic_cast<MergeTableModel &>(*model).setResultText(notesRow, "Notes 1\nand more");
   QCOMPARE(dialog.choices().size(), choicesBefore);

   // The user has to tick the box before they can click Merge
   auto * confirm = dialog.findChild<QCheckBox *>();
   QVERIFY(confirm);
   QVERIFY(!confirm->isChecked());
   auto const buttons = dialog.findChildren<QPushButton *>();
   auto const mergeButton = std::ranges::find_if(buttons, [](QPushButton const * button) {
      return button->text() == MergeDialog::tr("Merge");
   });
   QVERIFY(mergeButton != buttons.end());
   QVERIFY(!(*mergeButton)->isEnabled());
   confirm->click();
   QVERIFY((*mergeButton)->isEnabled());
   confirm->click();
   QVERIFY(!(*mergeButton)->isEnabled());
   confirm->click();
   // If the user is part way through editing something when they click Merge, we should use what they've typed so far.
   // (QAbstractButton::click() doesn't change the focus, which makes this the same as what happens on a Mac.)
   doubleClick(notesIndex);
   textEdit = findEditor(multiLine);
   QVERIFY(textEdit);
   textEdit->moveCursor(QTextCursor::End);
   QTest::keyClicks(textEdit, " still");
   (*mergeButton)->click();
   QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));

   //
   // If there are lots of items, the buttons should move when the user scrolls sideways
   //
   MergeDialog::Info wideInfo = info;
   for (auto & field : wideInfo.fields) {
      while (field.values.size() < 12) {
         field.values.append("Other");
      }
   }
   while (wideInfo.itemHeadings.size() < 12) {
      wideInfo.itemHeadings.append("Other");
   }
   MergeDialog wideDialog{wideInfo};
   wideDialog.show();
   auto * wideView = wideDialog.findChild<QTableView *>();
   QVERIFY(wideView->horizontalScrollBar()->maximum() > 0);
   checkButtonPositions(*wideView);
   wideView->horizontalScrollBar()->setValue(wideView->horizontalScrollBar()->maximum());
   checkButtonPositions(*wideView);
   wideView->horizontalHeader()->resizeSection(1, 400);
   checkButtonPositions(*wideView);

   // "Both" and "two" would be wrong here
   QCOMPARE(wideView->verticalHeader()->viewport()->findChildren<QPushButton *>().first()->text(),
            MergeDialog::tr("Use All"));

   // If one of the items is locked, there is nothing to choose
   info.canChoose = false;
   MergeDialog lockedDialog{info};
   QCOMPARE(chooseAllButtonsFor(*lockedDialog.findChild<QTableView *>()).size(), 0);
   QCOMPARE(lockedDialog.findChild<QTableView *>()->verticalHeader()->findChildren<QPushButton *>().size(), 0);

   auto const choices = dialog.choices();
   QCOMPARE(choices.size(), 1);
   QVERIFY(NamedEntityMerge::merge(hops, choices));
   QCOMPARE(first->notes(), QString{"Notes 1\nand more still"});
   QCOMPARE(first->alpha_pct(), 5.0);
   return;
}