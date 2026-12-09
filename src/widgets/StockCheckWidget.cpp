/*======================================================================================================================
 * widgets/StockCheckWidget.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "widgets/StockCheckWidget.h"

#include <QEvent>
#include <QHeaderView>
#include <QSignalBlocker>

#include "database/ObjectStoreTyped.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/StockUseIngredient.h"
#include "model/Yeast.h"
#include "qtModels/tableModels/StockCheckTableModel.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_StockCheckWidget.cpp"
#endif

StockCheckWidget::StockCheckWidget(QWidget * parent) :
   QWidget{parent},
   m_recipeObs{nullptr},
   m_model{new StockCheckTableModel{this}},
   m_refreshTimer{} {
   this->setupUi(this);

   this->tableView_stockCheck->setModel(this->m_model);
   this->tableView_stockCheck->verticalHeader()->setVisible(false);
   this->tableView_stockCheck->horizontalHeader()->setStretchLastSection(true);

   //
   // A zero-interval single-shot timer means we recalculate once control returns to the event loop, however many
   // changes have been signalled in the meantime.
   //
   this->m_refreshTimer.setSingleShot(true);
   this->m_refreshTimer.setInterval(0);
   connect(&this->m_refreshTimer, &QTimer::timeout, this, &StockCheckWidget::refresh);

   connect(this->doubleSpinBox_batchMultiplier, &QDoubleSpinBox::valueChanged, this, &StockCheckWidget::batchMultiplierChanged);
   connect(this->checkBox_onlyToBuy           , &QCheckBox::toggled          , this, &StockCheckWidget::onlyToBuyToggled      );

   this->connectStockSignals();
   this->updateSummary();
   return;
}

StockCheckWidget::~StockCheckWidget() = default;

void StockCheckWidget::connectStockSignals() {
   //
   // We want to know about any stock being bought or used, or any change to a stock purchase or use (eg an amount being
   // corrected), as well as changes to ingredients (eg name) and ingredients being deleted.
   //
   // The ObjectStore signals all have parameters, which we don't need, so we use lambdas to discard them.
   //
   auto connectStore = [this]<class ObjectClass>() {
      ObjectStoreTyped<ObjectClass> & objectStore = ObjectStoreTyped<ObjectClass>::getInstance();
      connect(&objectStore, &ObjectStore::signalObjectInserted , this, [this]([[maybe_unused]] int id) {
         this->scheduleRefresh();
      });
      connect(&objectStore, &ObjectStore::signalObjectDeleted  , this, [this]([[maybe_unused]] int id,
                                                                              [[maybe_unused]] std::shared_ptr<QObject> object) {
         this->scheduleRefresh();
      });
      connect(&objectStore, &ObjectStore::signalPropertyChanged, this, [this]([[maybe_unused]] int id,
                                                                              [[maybe_unused]] BtStringConst const & propertyName) {
         this->scheduleRefresh();
      });
      return;
   };
   connectStore.template operator()<Fermentable             >();
   connectStore.template operator()<Hop                     >();
   connectStore.template operator()<Misc                    >();
   connectStore.template operator()<Yeast                   >();
   connectStore.template operator()<StockPurchaseFermentable>();
   connectStore.template operator()<StockPurchaseHop        >();
   connectStore.template operator()<StockPurchaseMisc       >();
   connectStore.template operator()<StockPurchaseYeast      >();
   connectStore.template operator()<StockUseFermentable     >();
   connectStore.template operator()<StockUseHop             >();
   connectStore.template operator()<StockUseMisc            >();
   connectStore.template operator()<StockUseYeast           >();
   return;
}

void StockCheckWidget::setRecipe(Recipe * recipe) {
   if (this->m_recipeObs) {
      disconnect(this->m_recipeObs, nullptr, this, nullptr);
   }

   this->m_recipeObs = recipe;
   if (this->m_recipeObs) {
      //
      // Adding, removing or changing a recipe addition results in the Recipe emitting a changed signal (see
      // OwnedSet::acceptItemChange), so this is enough to catch all the changes to the recipe we care about.
      //
      connect(this->m_recipeObs, &NamedEntity::changed, this, &StockCheckWidget::scheduleRefresh);
   }

   //
   // A batch multiplier for one recipe probably isn't what's wanted for the next, so we go back to 1.  We block signals
   // whilst we do this, as we're about to refresh anyway.
   //
   {
      QSignalBlocker blocker{this->doubleSpinBox_batchMultiplier};
      this->doubleSpinBox_batchMultiplier->setValue(1.0);
   }
   this->m_model->setBatchMultiplier(1.0);
   this->m_model->setRecipe(recipe);
   this->scheduleRefresh();
   return;
}

void StockCheckWidget::scheduleRefresh() {
   this->m_needsRefresh = true;
   if (this->isVisible()) {
      this->m_refreshTimer.start();
   }
   return;
}

void StockCheckWidget::batchMultiplierChanged(double value) {
   this->m_model->setBatchMultiplier(value);
   this->scheduleRefresh();
   return;
}

void StockCheckWidget::onlyToBuyToggled(bool checked) {
   this->m_model->setOnlyShowItemsToBuy(checked);
   this->scheduleRefresh();
   return;
}

void StockCheckWidget::refresh() {
   if (!this->m_needsRefresh) {
      return;
   }
   this->m_needsRefresh = false;

   this->m_model->refresh();
   this->tableView_stockCheck->resizeColumnsToContents();
   this->updateSummary();
   return;
}

void StockCheckWidget::updateSummary() {
   QString summary;
   if (!this->m_model->hasRecipe()) {
      summary = tr("No recipe selected.");
   } else if (this->m_model->numIngredients() == 0) {
      summary = tr("This recipe does not have any ingredients yet.");
   } else {
      int const numToBuy       = this->m_model->numToBuy();
      int const numCantCompare = this->m_model->numCantCompare();
      if (numToBuy == 0 && numCantCompare == 0) {
         summary = tr("You have enough of everything in stock to brew this.");
      } else {
         QStringList parts;
         if (numToBuy > 0) {
            parts.append(tr("%n ingredient(s) to buy.", nullptr, numToBuy));
         }
         if (numCantCompare > 0) {
            parts.append(
               tr("For %n ingredient(s), some stock is measured differently from the recipe.",
                  nullptr,
                  numCantCompare)
            );
            parts.append(
               tr("You need to check these yourself.")
            );
         }
         summary = parts.join(QStringLiteral("  "));
      }
   }
   this->label_summary->setText(summary);
   return;
}

void StockCheckWidget::showEvent(QShowEvent * event) {
   this->QWidget::showEvent(event);
   if (this->m_needsRefresh) {
      this->m_refreshTimer.start();
   }
   return;
}

void StockCheckWidget::changeEvent(QEvent * event) {
   if (event->type() == QEvent::LanguageChange) {
      this->retranslateUi(this);
      // The table headers and contents, and the summary, also have translatable text
      this->m_needsRefresh = true;
      this->refresh();
   }
   this->QWidget::changeEvent(event);
   return;
}
