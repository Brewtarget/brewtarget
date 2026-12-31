/*======================================================================================================================
 * unitTests/MergeTests.cpp is part of Brewtarget, and is copyright the following authors 2026:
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

#include <memory>

#include <QScopeGuard>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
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

   template<class NE> QStringList namesOfDifferences(NE const & lhs, NE const & rhs) {
      QStringList names;
      for (BtStringConst const * propertyName : NamedEntityMerge::differencesBetween(lhs, rhs)) {
         names.append(**propertyName);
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

   QVERIFY(NamedEntityMerge::merge(toKeep, toRemove));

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
   std::shared_ptr<Hop> first  = toKeep;
   std::shared_ptr<Hop> second = toRemove;
   NamedEntityMerge::chooseWhichToKeep(first, second);
   QCOMPARE(first ->key(), toRemove->key());
   QCOMPARE(second->key(), toKeep  ->key());

   // But here we deliberately do the opposite, as it tests more
   QVERIFY(NamedEntityMerge::merge(toKeep, toRemove));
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

   QVERIFY(NamedEntityMerge::merge(toKeep, toRemove));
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
   QVERIFY(!NamedEntityMerge::merge(unlocked, locked));
   QVERIFY(!locked->deleted());

   // Being locked trumps being used in more recipes, whichever way round we start
   for (bool const lockedFirst : {true, false}) {
      std::shared_ptr<Mash> toKeep   = lockedFirst ? locked   : unlocked;
      std::shared_ptr<Mash> toRemove = lockedFirst ? unlocked : locked;
      NamedEntityMerge::chooseWhichToKeep(toKeep, toRemove);
      QCOMPARE(toKeep  ->key(), locked  ->key());
      QCOMPARE(toRemove->key(), unlocked->key());
   }

   QVERIFY(NamedEntityMerge::merge(locked, unlocked));
   QVERIFY(locked->locked());
   QVERIFY(unlocked->deleted());
   QCOMPARE(recipe->mash()->key(), locked->key());
   QCOMPARE(intInDb("mash_id", "recipe", *recipe), locked->key());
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
   QVERIFY(NamedEntityMerge::merge(toKeep, unused));
   QVERIFY(toKeep->keptInSync());

   QVERIFY(NamedEntityMerge::merge(toKeep, toRemove));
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

   QVERIFY(!NamedEntityMerge::merge(toKeep, toRemove));
   QCOMPARE(intInDb("hop_id" , "hop_in_recipe"     , *addition), toRemove->key());
   QCOMPARE(intInDb("hop_id" , "hop_stock_purchase", *purchase), toRemove->key());
   QCOMPARE(intInDb("deleted", "hop"               , *toRemove), 0);
   // It should not be marked as deleted in memory either
   QVERIFY(!toRemove->deleted());
   return;
}

void MergeTests::testDifferences() {
   auto lhs = makeAndStore<Mash>("Test Merge Differences"    );
   auto rhs = makeAndStore<Mash>("Test Merge Differences (1)");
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
   QCOMPARE(namesOfDifferences(*lhs, *rhs), QStringList{});
   QVERIFY(*lhs == *rhs);

   // These are worth showing, even though they don't stop two mashes being equal
   lhs->setKeptInSync(true);
   QCOMPARE(namesOfDifferences(*lhs, *rhs), QStringList{*PropertyNames::Mash::keptInSync});
   QVERIFY(*lhs == *rhs);
   lhs->setKeptInSync(false);

   lhs->setNotes("Test notes");
   QCOMPARE(namesOfDifferences(*lhs, *rhs), QStringList{*PropertyNames::Mash::notes});
   QVERIFY(*lhs == *rhs);
   QCOMPARE(NamedEntityMerge::valueFor(*lhs, *rhs, PropertyNames::Mash::notes), QString{"Test notes"});
   QCOMPARE(NamedEntityMerge::valueFor(*rhs, *lhs, PropertyNames::Mash::notes), QString{});
   rhs->setNotes("Test notes");

   //
   // For steps, we should show the temperature and time, plus anything else that differs
   //
   rhsStep->setAmount_l(15.0);
   BtStringConst const & steps = PropertyNames::OwnedSet::items;
   QCOMPARE(namesOfDifferences(*lhs, *rhs), QStringList{*steps});
   QCOMPARE(NamedEntityMerge::labelFor<Mash>(steps), Mash::localisedName_steps());
   QString const amountLabel = MashStep::typeLookup.getType(PropertyNames::MashStep::amount_l).localisedName();
   QString lhsDescription = NamedEntityMerge::valueFor(*lhs, *rhs, steps);
   QString rhsDescription = NamedEntityMerge::valueFor(*rhs, *lhs, steps);
   QVERIFY2(lhsDescription.startsWith("1. Test Sacch Rest ("), qPrintable(lhsDescription));
   QVERIFY2(lhsDescription.contains(amountLabel)             , qPrintable(lhsDescription));
   QVERIFY2(rhsDescription.contains(amountLabel)             , qPrintable(rhsDescription));
   QVERIFY2(lhsDescription != rhsDescription                 , qPrintable(lhsDescription));
   rhsStep->setAmount_l(12.0);

   // No need to mention the amount if it's the same
   rhsStep->setStartTemp_c(68.0);
   lhsDescription = NamedEntityMerge::valueFor(*lhs, *rhs, steps);
   rhsDescription = NamedEntityMerge::valueFor(*rhs, *lhs, steps);
   QVERIFY2(!lhsDescription.contains(amountLabel), qPrintable(lhsDescription));
   QVERIFY2(lhsDescription != rhsDescription     , qPrintable(lhsDescription));

   // It should be OK for there to be different numbers of steps
   addStep(*rhs, 76.0, 5.0);
   QCOMPARE(NamedEntityMerge::valueFor(*lhs, *rhs, steps).split("\n").size(), 1);
   QCOMPARE(NamedEntityMerge::valueFor(*rhs, *lhs, steps).split("\n").size(), 2);

   //
   // Boil steps don't have to have a temperature or time
   //
   auto boil      = makeAndStore<Boil>("Test Merge Differences");
   auto otherBoil = makeAndStore<Boil>("Test Merge Differences (1)");
   boil->add(std::make_shared<BoilStep>("Test Boil Step"));
   QString const boilDescription = NamedEntityMerge::valueFor(*boil, *otherBoil, steps);
   QVERIFY2(boilDescription.startsWith("1. Test Boil Step"), qPrintable(boilDescription));

   //
   // Similarly for whether we assume an ingredient is always on hand
   //
   auto hop      = makeAndStore<Hop>("Test Merge Differences");
   auto otherHop = makeAndStore<Hop>("Test Merge Differences (1)");
   QCOMPARE(namesOfDifferences(*hop, *otherHop), QStringList{});
   otherHop->setAssumeAlwaysOnHand(true);
   QCOMPARE(namesOfDifferences(*hop, *otherHop), QStringList{*PropertyNames::Ingredient::assumeAlwaysOnHand});
   QVERIFY(*hop == *otherHop);
   return;
}
