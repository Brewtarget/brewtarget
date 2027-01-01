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
#include "database/ObjectStoreWrapper.h"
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
#include "widgets/UnitAndScalePopUpMenu.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_StockCheckWidget.cpp"
#endif

StockCheckWidget::StockCheckWidget(QWidget * parent) :
   QWidget{parent},
   m_recipe{},
   m_model{new StockCheckTableModel{this}},
   m_refreshTimer{} {
   this->setupUi(this);

   this->tableView_stockCheck->setModel(this->m_model);
   this->tableView_stockCheck->verticalHeader()->setVisible(false);
   this->tableView_stockCheck->horizontalHeader()->setStretchLastSection(true);
   this->tableView_stockCheck->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
   connect(this->tableView_stockCheck->horizontalHeader(), &QHeaderView::customContextMenuRequested,
           this, &StockCheckWidget::headerContextMenu);

   //
   // A zero-interval single-shot timer means we recalculate once control returns to the event loop, however many
   // changes have been signalled in the meantime.
   //
   this->m_refreshTimer.setSingleShot(true);
   this->m_refreshTimer.setInterval(0);
   connect(&this->m_refreshTimer, &QTimer::timeout, this, &StockCheckWidget::refresh);

   connect(this->doubleSpinBox_batchMultiplier, &QDoubleSpinBox::valueChanged, this, &StockCheckWidget::batchMultiplierChanged);
   connect(this->checkBox_onlyToBuy           , &QCheckBox::toggled          , this, &StockCheckWidget::onlyToBuyToggled      );
   connect(this->checkBox_matchByName         , &QCheckBox::toggled          , this, &StockCheckWidget::matchByNameToggled    );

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
   if (std::shared_ptr<Recipe> const oldRecipe = this->m_recipe.lock()) {
      disconnect(oldRecipe.get(), nullptr, this, nullptr);
   }

   std::shared_ptr<Recipe> const newRecipe = recipe ? ObjectStoreWrapper::getShared(*recipe) : nullptr;
   this->m_recipe = newRecipe;
   if (newRecipe) {
      //
      // Adding, removing or changing a recipe addition results in the Recipe emitting a changed signal (see
      // OwnedSet::acceptItemChange), so this is enough to catch all the changes to the recipe we care about.
      //
      connect(newRecipe.get(), &NamedEntity::changed, this, &StockCheckWidget::scheduleRefresh);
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
   this->m_model->setRecipe(newRecipe);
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

void StockCheckWidget::headerContextMenu(QPoint const & point) {
   QHeaderView * header = this->tableView_stockCheck->horizontalHeader();
   int const section = header->logicalIndexAt(point);
   if (section < 0) {
      return;
   }
   auto const column = static_cast<StockCheckTableModel::Column>(section);
   if (!StockCheckTableModel::hasDisplaySettings(column)) {
      return;
   }

   StockCheckTableModel::ColumnDisplaySettings settings{column};
   //
   // Amounts in the table can be by mass, volume or count, so we pass Mass_Volume_Count, which means the menu offers
   // a choice of system of measurement (eg Metric vs US Customary) and decimal places, but not scale.
   //
   std::unique_ptr<QMenu> menu = UnitAndScalePopUpMenu::create(this->tableView_stockCheck,
                                                               Measurement::ChoiceOfPhysicalQuantity::Mass_Volume_Count,
                                                               settings.getForcedSystemOfMeasurement(),
                                                               std::nullopt,
                                                               settings.getForcedDecimalPlaces());
   std::optional<UnitAndScalePopUpMenu::Selection> const selection =
      UnitAndScalePopUpMenu::exec(*menu, header->mapToGlobal(point));
   if (!selection) {
      return;
   }
   UnitAndScalePopUpMenu::applySelection(*selection, settings);
   this->m_model->displaySettingsChanged(column);
   this->tableView_stockCheck->resizeColumnsToContents();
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
   this->label_summary->setText(this->m_model->summaryText());
   return;
}

double StockCheckWidget::batchMultiplier() const {
   return this->m_model->batchMultiplier();
}

bool StockCheckWidget::onlyShowItemsToBuy() const {
   return this->m_model->onlyShowItemsToBuy();
}

StockMatching StockCheckWidget::stockMatching() const {
   return this->m_model->stockMatching();
}

void StockCheckWidget::setStockMatching(StockMatching const stockMatching) {
   // This will result in matchByNameToggled being called if the setting has changed
   this->checkBox_matchByName->setChecked(stockMatching == StockMatching::ByName);
   return;
}

void StockCheckWidget::matchByNameToggled(bool checked) {
   this->m_model->setStockMatching(checked ? StockMatching::ByName : StockMatching::ExactIngredient);
   this->scheduleRefresh();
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