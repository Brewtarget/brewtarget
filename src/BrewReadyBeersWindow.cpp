/*======================================================================================================================
 * BrewReadyBeersWindow.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "BrewReadyBeersWindow.h"

#include <QEvent>
#include <QHeaderView>
#include <QIcon>
#include <QStringList>

#include "database/ObjectStoreTyped.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/StockUseIngredient.h"
#include "model/Yeast.h"
#include "qtModels/tableModels/BrewReadyBeersTableModel.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_BrewReadyBeersWindow.cpp"
#endif

BrewReadyBeersWindow::BrewReadyBeersWindow(QWidget * parent) :
   QDialog{parent},
   m_model{new BrewReadyBeersTableModel{this}},
   m_refreshTimer{} {
   this->setupUi(this);
   // See comment in header about why we want to be an ordinary window rather than a dialog
   this->setWindowFlags(Qt::Window);

   // Doing the icon here rather than in the .ui file means we get a properly rendered (rather than scaled) image,
   // including on high DPI screens.
   QIcon const icon{QStringLiteral(":/images/iconBrewReadyBeers.svg")};
   this->label_icon->setPixmap(icon.pixmap(QSize{48, 48}, this->devicePixelRatioF()));
   // We're a separate window (see header), so show the same icon in the title bar / task bar
   this->setWindowIcon(icon);

   this->tableView_recipes->setModel(this->m_model);
   this->tableView_recipes->verticalHeader()->setVisible(false);
   this->tableView_recipes->horizontalHeader()->setStretchLastSection(true);
   // Set the sort indicator before enabling sorting, as enabling sorting sorts by whatever the indicator says
   this->tableView_recipes->horizontalHeader()->setSortIndicator(
      static_cast<int>(BrewReadyBeersTableModel::Column::BrewReady), Qt::AscendingOrder
   );
   this->tableView_recipes->setSortingEnabled(true);

   // See comment in StockCheckWidget constructor
   this->m_refreshTimer.setSingleShot(true);
   this->m_refreshTimer.setInterval(0);
   connect(&this->m_refreshTimer, &QTimer::timeout, this, &BrewReadyBeersWindow::refresh);

   connect(this->checkBox_matchByName, &QCheckBox::toggled     , this, &BrewReadyBeersWindow::matchByNameToggled);
   connect(this->tableView_recipes   , &QTableView::doubleClicked, this, &BrewReadyBeersWindow::rowDoubleClicked  );

   this->connectSignals();
   return;
}

BrewReadyBeersWindow::~BrewReadyBeersWindow() = default;

void BrewReadyBeersWindow::connectSignals() {
   //
   // We want to know about recipes (eg new, deleted, renamed, style changed), recipe additions (eg amount changed),
   // ingredients (eg assumeAlwaysOnHand changed, or renamed, which matters for StockMatching::ByName) and stock.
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
   connectStore.template operator()<Recipe                   >();
   connectStore.template operator()<RecipeAdditionFermentable>();
   connectStore.template operator()<RecipeAdditionHop        >();
   connectStore.template operator()<RecipeAdditionMisc       >();
   connectStore.template operator()<RecipeAdditionYeast      >();
   connectStore.template operator()<Fermentable              >();
   connectStore.template operator()<Hop                      >();
   connectStore.template operator()<Misc                     >();
   connectStore.template operator()<Yeast                    >();
   connectStore.template operator()<StockPurchaseFermentable >();
   connectStore.template operator()<StockPurchaseHop         >();
   connectStore.template operator()<StockPurchaseMisc        >();
   connectStore.template operator()<StockPurchaseYeast       >();
   connectStore.template operator()<StockUseFermentable      >();
   connectStore.template operator()<StockUseHop              >();
   connectStore.template operator()<StockUseMisc             >();
   connectStore.template operator()<StockUseYeast            >();
   return;
}

void BrewReadyBeersWindow::scheduleRefresh() {
   this->m_needsRefresh = true;
   if (this->isVisible()) {
      this->m_refreshTimer.start();
   }
   return;
}

void BrewReadyBeersWindow::refresh() {
   if (!this->m_needsRefresh) {
      return;
   }
   this->m_needsRefresh = false;

   this->m_model->refresh();
   this->tableView_recipes->resizeColumnsToContents();
   this->updateSummary();
   return;
}

void BrewReadyBeersWindow::updateSummary() {
   //
   // We deliberately avoid "%n recipe(s)" style plurals here, as the counts are shown as numbers against labels that
   // read the same whatever the count.
   //
   QStringList parts;
   for (auto const status : {RecipeStockStatus::Status::CanBrew,
                             RecipeStockStatus::Status::CanBrewOnceOrdersArrive,
                             RecipeStockStatus::Status::CantTell,
                             RecipeStockStatus::Status::CannotBrew}) {
      parts.append(tr("%1: %2").arg(BrewReadyBeersTableModel::statusDescription(status))
                               .arg(this->m_model->numWithStatus(status)));
   }
   this->label_summary->setText(parts.join(QStringLiteral(" · ")));
   return;
}

void BrewReadyBeersWindow::matchByNameToggled(bool checked) {
   this->m_model->setStockMatching(checked ? StockMatching::ByName : StockMatching::ExactIngredient);
   this->scheduleRefresh();
   return;
}

void BrewReadyBeersWindow::rowDoubleClicked(QModelIndex const & index) {
   RecipeStockStatus const * status = this->m_model->statusForRow(index.row());
   // The recipe could have been deleted since we last refreshed
   if (!status || !status->m_recipe || status->m_recipe->deleted()) {
      return;
   }
   // The recipe in RecipeStockStatus is const, because we don't change it, but MainWindow needs a non-const pointer
   emit this->recipeChosen(std::const_pointer_cast<Recipe>(status->m_recipe).get());
   return;
}

void BrewReadyBeersWindow::showEvent(QShowEvent * event) {
   this->QDialog::showEvent(event);
   if (this->m_needsRefresh) {
      this->m_refreshTimer.start();
   }
   return;
}

void BrewReadyBeersWindow::changeEvent(QEvent * event) {
   if (event->type() == QEvent::LanguageChange) {
      this->retranslateUi(this);
      // The table headers and contents, and the summary, also have translatable text
      this->scheduleRefresh();
   }
   this->QDialog::changeEvent(event);
   return;
}
