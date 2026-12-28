/*======================================================================================================================
 * model/StockOverview.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "model/StockOverview.h"

#include <tuple>

#include <QHash>

#include "database/ObjectStoreWrapper.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Misc.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/Yeast.h"

namespace {
   /**
    * \brief Everything we hold for one type of ingredient
    */
   template<class IngredientClass>
   struct StockTotalsForType {
      //! Stock of every ingredient of this type, by ingredient key
      QHash<int, StockTotal<IngredientClass>> stockTotalsByIngredientKey;
      //! Non-deleted ingredients, by \c StockOverview::nameForMatching
      QHash<QString, QList<std::shared_ptr<IngredientClass const>>> ingredientsByName;

      explicit StockTotalsForType(QDate const & intendedUseDate) {
         //
         // We include deleted ingredients in the stock totals, because a recipe can still use one, but leave them out
         // of the name index, so that StockMatching::ByName doesn't pick up stock of deleted ingredients.
         //
         for (std::shared_ptr<IngredientClass const> ingredient : ObjectStoreWrapper::getAll<IngredientClass>()) {
            this->stockTotalsByIngredientKey.insert(ingredient->key(), StockTotal<IngredientClass>{ingredient});
            if (!ingredient->deleted()) {
               this->ingredientsByName[StockOverview::nameForMatching(*ingredient)].append(ingredient);
            }
         }

         using StockPurchaseClass = typename IngredientClass::StockPurchaseClass;
         for (StockPurchaseClass const * purchase : ObjectStoreWrapper::getAllRaw<StockPurchaseClass>()) {
            auto stockTotal = this->stockTotalsByIngredientKey.find(purchase->ingredientId());
            if (stockTotal == this->stockTotalsByIngredientKey.end()) {
               // Shouldn't happen, as a purchase should always be for an ingredient that exists
               qWarning() << Q_FUNC_INFO << "No ingredient #" << purchase->ingredientId() << "for" << *purchase;
               continue;
            }
            // StockTotal::add (via StockPurchaseBase::addToStockByMeasure) takes care of skipping deleted purchases etc
            stockTotal->add(*purchase, intendedUseDate);
         }
         return;
      }
   };
}

class StockOverview::impl {
public:
   impl(QDate const & intendedUseDate) :
      m_intendedUseDate{intendedUseDate},
      m_stockTotals{StockTotalsForType<Fermentable>{intendedUseDate},
                    StockTotalsForType<Hop        >{intendedUseDate},
                    StockTotalsForType<Misc       >{intendedUseDate},
                    StockTotalsForType<Yeast      >{intendedUseDate}} {
      return;
   }

   ~impl() = default;

   template<class IngredientClass>
   StockTotalsForType<IngredientClass> const & get() const {
      return std::get<StockTotalsForType<IngredientClass>>(this->m_stockTotals);
   }

   QDate m_intendedUseDate;
   std::tuple<StockTotalsForType<Fermentable>,
              StockTotalsForType<Hop        >,
              StockTotalsForType<Misc       >,
              StockTotalsForType<Yeast      >> m_stockTotals;
};

StockOverview::StockOverview(QDate const & intendedUseDate) : pimpl{std::make_unique<impl>(intendedUseDate)} {
   return;
}

StockOverview::~StockOverview() = default;

QDate const & StockOverview::intendedUseDate() const {
   return this->pimpl->m_intendedUseDate;
}

QString StockOverview::nameForMatching(NamedEntity const & namedEntity) {
   return namedEntity.strippedName().trimmed().toCaseFolded();
}

template<class IngredientClass>
StockTotal<IngredientClass> StockOverview::stockTotal(std::shared_ptr<IngredientClass const> const & ingredient) const {
   auto const & stockTotals = this->pimpl->get<IngredientClass>().stockTotalsByIngredientKey;
   auto const stockTotal = stockTotals.constFind(ingredient->key());
   if (stockTotal == stockTotals.cend()) {
      // Eg an ingredient that wasn't in the object store when we made the overview
      return StockTotal<IngredientClass>{ingredient};
   }
   return *stockTotal;
}

template<class IngredientClass>
QList<std::shared_ptr<IngredientClass const>> StockOverview::matchingIngredients(
   std::shared_ptr<IngredientClass const> const & ingredient,
   StockMatching const matching
) const {
   QList<std::shared_ptr<IngredientClass const>> result{ingredient};
   if (matching == StockMatching::ByName) {
      for (std::shared_ptr<IngredientClass const> const & other :
           this->pimpl->get<IngredientClass>().ingredientsByName.value(nameForMatching(*ingredient))) {
         if (other != ingredient) {
            result.append(other);
         }
      }
   }
   return result;
}

//
// Instantiate the above template functions for the types that are going to use them
// (This is all just a trick to allow the template definitions to be here in the .cpp file and not in the header.)
//
template StockTotal<Fermentable> StockOverview::stockTotal<Fermentable>(std::shared_ptr<Fermentable const> const & ingredient) const;
template StockTotal<Hop> StockOverview::stockTotal<Hop>(std::shared_ptr<Hop const> const & ingredient) const;
template StockTotal<Misc> StockOverview::stockTotal<Misc>(std::shared_ptr<Misc const> const & ingredient) const;
template StockTotal<Yeast> StockOverview::stockTotal<Yeast>(std::shared_ptr<Yeast const> const & ingredient) const;
template QList<std::shared_ptr<Fermentable const>> StockOverview::matchingIngredients<Fermentable>(
   std::shared_ptr<Fermentable const> const & ingredient, StockMatching const matching
) const;
template QList<std::shared_ptr<Hop const>> StockOverview::matchingIngredients<Hop>(
   std::shared_ptr<Hop const> const & ingredient, StockMatching const matching
) const;
template QList<std::shared_ptr<Misc const>> StockOverview::matchingIngredients<Misc>(
   std::shared_ptr<Misc const> const & ingredient, StockMatching const matching
) const;
template QList<std::shared_ptr<Yeast const>> StockOverview::matchingIngredients<Yeast>(
   std::shared_ptr<Yeast const> const & ingredient, StockMatching const matching
) const;
