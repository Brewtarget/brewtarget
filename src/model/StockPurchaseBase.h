/*======================================================================================================================
 * model/StockPurchaseBase.h is part of Brewtarget, and is copyright the following authors 2025-2026:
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
#ifndef MODEL_STOCKPURCHASEBASE_H
#define MODEL_STOCKPURCHASEBASE_H
#pragma once

#include <algorithm>
#include <memory>

#include <QCoreApplication>
#include <QDate>
#include <QList>
#include <QMap>
#include <QtNumeric>

#include "utils/CuriouslyRecurringTemplateBase.h"
#include "model/BrewLog.h"
#include "model/IngredientAmount.h" // For IngredientAmountUtils
#include "model/OwnedSet.h"
#include "model/Recipe.h"
#include "model/StockUse.h"     // For StockUse::Reason
#include "model/StockUseBase.h" // For PropertyNames::StockUseBase::quantityRemaining

//======================================================================================================================
//========================================== Start of property name constants ==========================================
// See comment in model/NamedEntity.h
#define AddPropertyName(property) namespace PropertyNames::StockPurchaseBase { inline BtStringConst const property{#property}; }
AddPropertyName(amountOrdered    )
AddPropertyName(amountReceived   )
AddPropertyName(amountRemaining  )
AddPropertyName(changes          )
AddPropertyName(quantityRemaining)
#undef AddPropertyName
//=========================================== End of property name constants ===========================================
//======================================================================================================================

#define StockPurchaseBaseOptions OwnedSetOptions{ .enumerated = true }

/**
 * \brief Returned by \c StockPurchaseBase::reduceTotalInventory to tell the caller about stock it could not use.
 *        Specifically, we do not attempt to convert between volume and mass, because, without knowing the density of
 *        the ingredient, there is no meaningful way to do so.  The exception is converting between packets and mass or
 *        volume for a \c Yeast with a packet size -- see \c StockPurchaseBase::convertAmount.
 */
struct StockReductionResult {
   /**
    * \brief Amount that we were not able to take from stock (in the canonical units for the physical quantity of the
    *        amount used).  Zero if we were able to take everything from stock.
    */
   Measurement::Amount notTakenFromStock;

   /**
    * \brief If set, there was stock on hand that we did not use because it is measured in this physical quantity
    *        rather than that of the amount used (eg stock is measured by volume and amount used by mass).
    *
    *        NB: This is only set if the stock we were able to use was not sufficient -- ie if \c notTakenFromStock is
    *            non-zero.  If we could satisfy what was needed from stock measured in the right way, there is nothing
    *            to warn the user about, even if there is also some stock measured in a different way.
    */
   std::optional<Measurement::PhysicalQuantity> mismatchedStockMeasure = std::nullopt;
};

/**
 * \brief Returned by \c StockPurchaseBase::getStockByMeasure to summarise the stock of one ingredient in one physical
 *        quantity (eg Mass).  All amounts are in the canonical units for that physical quantity.
 *
 *        Note that \c expired is _included_ in \c total, whereas \c onOrder is _not_.  \c expired is there so that we
 *        can tell the brewer about stock that is past its best before date, and let her/him decide what to do about
 *        it.  \c onOrder is stock that has been ordered but not yet received (see \c StockPurchaseBase::isOnOrder), so
 *        it is not yet on hand, but it's useful to know about it (eg so the brewer doesn't order it again).
 */
struct StockSummary {
   explicit StockSummary(Measurement::PhysicalQuantity const physicalQuantity = Measurement::PhysicalQuantity::Mass) :
      total  {physicalQuantity, 0.0},
      expired{physicalQuantity, 0.0},
      onOrder{physicalQuantity, 0.0} {
      return;
   }

   //! \brief Everything on hand
   Measurement::Amount total;
   //! \brief Of which, past its best before date
   Measurement::Amount expired;
   //! \brief Ordered but not yet received (and NOT included in \c total)
   Measurement::Amount onOrder;

   /**
    * \brief Add another summary to this one, converting its amounts to our physical quantity with the supplied function
    *        (eg to convert yeast stock measured by mass to stock measured in packets).
    *
    * \param other
    * \param convert Converts an amount to our physical quantity, or returns \c std::nullopt if it can't
    *
    * \return \c true if we could convert and add \c other, \c false otherwise (in which case this summary is
    *         unchanged)
    */
   template<class Converter>
   bool addConverted(StockSummary const & other, Converter convert) {
      Measurement::PhysicalQuantity const physicalQuantity = this->total.unit->getPhysicalQuantity();
      std::optional<Measurement::Amount> const otherTotal   = convert(other.total  , physicalQuantity);
      std::optional<Measurement::Amount> const otherExpired = convert(other.expired, physicalQuantity);
      std::optional<Measurement::Amount> const otherOnOrder = convert(other.onOrder, physicalQuantity);
      if (!otherTotal || !otherExpired || !otherOnOrder) {
         return false;
      }
      this->total  .quantity += otherTotal  ->quantity;
      this->expired.quantity += otherExpired->quantity;
      this->onOrder.quantity += otherOnOrder->quantity;
      return true;
   }
};

/**
 * \brief Small CRTP base class to provide templated code for stock purchase classes: \c StockPurchaseHop,
 *        \c StockPurchaseFermentable, \c StockPurchaseMisc, \c StockPurchaseYeast.
 *
 * \param Derived = the derived class, eg \c StockPurchaseHop
 * \param IngredientClass = the ingredient class, eg \c Hop
 */
class StockPurchaseTranslations { Q_DECLARE_TR_FUNCTIONS(StockPurchaseTranslations) };
template<class Derived> class StockPurchasePhantom;
template<class Derived, class IngredientClass, class StockUseClass>
class StockPurchaseBase : public CuriouslyRecurringTemplateBase<StockPurchasePhantom, Derived> {
friend StockUseClass;
protected:
   StockPurchaseBase():
      m_changes{this->derived()} {
      this->connectSlots();
      return;
   }

   explicit StockPurchaseBase([[maybe_unused]] NamedParameterBundle const & namedParameterBundle) :
      // See comment in OwnedSet for why it never needs the NamedParameterBundle
      m_changes{this->derived()} {
      this->connectSlots();
      return;
   }

   StockPurchaseBase(StockPurchaseBase const & other) :
      m_changes{this->derived(), other.m_changes} {
      this->connectSlots();
      return;
   }

   ~StockPurchaseBase() = default;

private:
   /**
    * Called from constructors
    */
   void connectSlots() {
      //
      // Yes, we really are listening to a signal from ourselves.  It's just a way to hook into things when one of the
      // StockUse items changes (or changes position or is added or deleted) so that we can update
      // quantityRemaining on each of them.
      //
      this->derived().connect(&this->derived(), &StockPurchase::ownedItemsChanged, &this->derived(), &Derived::updateChangeItems);
      return;
   }

protected:
   /**
    * \brief Updates \c quantityRemaining on each of our steps
    *
    *        NOTE that, although it's fine to call \c Derived::quantityRemaining() we must not call
    *        \c StockUseClass::quantityRemaining() as we risk getting in an endless loop.  (Fortunately there is
    *        no need for us to call this latter function.)
    */
   void doUpdateChangeItems() {
      QList<std::shared_ptr<StockUseClass>> changes = this->m_changes.items();
      double remaining = this->quantityReceived();
      for (auto const & change : changes) {
         remaining -= change->quantityUsed();
         if (remaining < 0.0) {
            remaining = 0.0;
         }
         //
         // What we want to do here is call change->updateCachedQuantityRemaining(quantityRemaining), but we can't
         // because StockPurchaseBase can't be a friend of StockUseClass (because the former is not yet defined when
         // the latter is defined, and we can't go via another class as friendship is neither inherited nor transitive).
         //
         // So we get the derived class to do the call for us.
         //
         this->derived().updateCachedQuantityRemaining(*change, remaining);
      }
      return;
   }

public:
   static QString localisedName_amountOrdered    () { return StockPurchaseTranslations::tr("Amount Ordered"    ); }
   static QString localisedName_amountReceived   () { return StockPurchaseTranslations::tr("Amount Received"   ); }
   static QString localisedName_amountRemaining  () { return StockPurchaseTranslations::tr("Amount Remaining"  ); }
   static QString localisedName_quantityRemaining() { return StockPurchaseTranslations::tr("Quantity Remaining"); }

   // Note that, because this is static, it cannot be initialised inside the class definition
   static TypeLookup const typeLookup;

   //! \brief Convenience function to give \c quantityOrdered with units
   std::optional<Measurement::Amount> amountOrdered() const {
      auto const quantity{this->derived().quantityOrdered()};
      if (quantity) {
         return Measurement::Amount{this->derived().measure(), *quantity};
      }
      return std::nullopt;
   }

   /**
    * \brief Convenience function to set \c quantityOrdered with units.  (NOTE that it's the caller's responsibility to
    *        ensure that they are the same as for \c amountReceived.)
    */
   void setAmountOrdered(std::optional<Measurement::Amount> const & val) {
      //
      // amountOrdered is optional, but amountReceived is not, so we know the latter will always have a unit
      //
      if (!val) {
         this->derived().setQuantityOrdered(std::nullopt);
         return;
      }

      Measurement::Unit const * amountReceivedUnit = this->derived().unit();
      if (val->unit != amountReceivedUnit) {
         //
         // This might be OK if amountReceived is also about to be updated, but let's log it just in case
         //
         qWarning() <<
            Q_FUNC_INFO << "Setting" << *val->unit << "on amount ordered, but amount received is measured in" <<
            *amountReceivedUnit;
      }
      this->derived().setQuantityOrdered(val->quantity);
      return;
   }


   //! Convenience function so we don't have to remember to use IngredientAmount::amount() for amountReceived
   Measurement::Amount amountReceived() const {
      return this->derived().amount();
   }

   //! Convenience function so we don't have to remember to use IngredientAmount::quantity() for quantityReceived
   double quantityReceived() const {
      return this->derived().quantity();
   }

   /**
    * \brief A stock purchase is "on order" if nothing has been received yet -- ie amount received is zero and there is
    *        no date received -- and some amount was ordered.  (An amount received of zero with a date received means
    *        the order arrived, or was cancelled, with nothing in it.)
    *
    *        This is the same convention as in dotBeer, where `amount_received` is required, and zero means nothing
    *        has been received yet.
    */
   bool isOnOrder() const {
      if (!qFuzzyIsNull(this->quantityReceived()) || this->derived().dateReceived()) {
         return false;
      }
      std::optional<double> const quantityOrdered = this->derived().quantityOrdered();
      return quantityOrdered && *quantityOrdered > 0.0;
   }

   //! Convenience function so we don't have to remember to use IngredientAmount::setAmount() for setAmountReceived
   void setAmountReceived(Measurement::Amount const & val) {
      this->derived().setAmount(val);
      return;
   }

   double quantityRemaining() const {
      QList<std::shared_ptr<StockUseClass>> changes = this->m_changes.items();
      if (changes.isEmpty()) {
         return this->quantityReceived();
      }
      return changes.last()->quantityRemaining();
   }

   //! \brief Convenience function to give \c quantityRemaining with units
   Measurement::Amount amountRemaining() const {
      return Measurement::Amount{this->derived().measure(), this->derived().quantityRemaining()};
   }

   OwnedSet<Derived,
            StockUseClass,
            PropertyNames::StockPurchaseBase::changes,
            nullptr,
            StockPurchaseBaseOptions> & ownedSet() {
      return this->m_changes;
   }

   /**
    * Similar to \c StepOwnerBase::steps, this is a wrapper around the \c OwnedSet interface
    */
   QList<std::shared_ptr<StockUseClass>> changes() const {
      return this->m_changes.items();
   }

   /**
    * \brief Similar to \c StepOwnerBase::setSteps, this is a wrapper around the \c OwnedSet interface.  (It is needed
    *        for reading stock uses in from dotBeer files.)
    */
   void setChanges(QList<std::shared_ptr<StockUseClass>> const & val) {
      this->m_changes.setAll(val);
      return;
   }
   /**
    * \brief This "function alias" is used by \c EnumeratedBase.
    *
    *        True member function aliases do not currently exist in C++, and nor do references to member functions --
    *        see https://stackoverflow.com/questions/21952386/why-doesnt-reference-to-member-exist-in-c.  So this
    *        wrapper is the best we can do.
    */
   QList<std::shared_ptr<StockUseClass>> ownedItems() const { return this->changes(); }

   /**
    * \brief Intended to be called from \c Derived::acceptSetMemberChange
    *
    * \param sender - Result of caller calling \c this->sender() (which is protected, so we can't call it here)
    * \param prop - As received by Derived::acceptSetMemberChange
    * \param val  - As received by Derived::acceptSetMemberChange
    */
   void doAcceptSetMemberChange(QObject * sender, QMetaProperty prop, QVariant val) {
      StockUseClass * invChangeSender = qobject_cast<StockUseClass*>(sender);
      if (!invChangeSender) {
         return;
      }

      //
      // If there was a change in amount of an StockUse, we need to update the cached quantity remaining values.
      //
      if (invChangeSender->ownerId() == this->derived().key() &&
          prop.name() == PropertyNames::StockUseBase::quantityRemaining) {
         this->doUpdateChangeItems();
      }

      //
      // Call here to OwnedSet sends the same signal but this time from the set owner rather than the set member
      //
      this->m_changes.acceptItemChange(*invChangeSender, prop, val);
      return;
   }

   ObjectStore & doGetObjectStoreTypedInstance() const {
      return ObjectStoreTyped<Derived>::getInstance();
   }

   /**
    * \brief Adds a new stock use at the end of the current list
    */
   std::shared_ptr<StockUseClass> add(std::shared_ptr<StockUseClass> change) {
      return this->m_changes.add(change);
   }

   std::shared_ptr<StockUseClass> remove(std::shared_ptr<StockUseClass> change) {
      return this->m_changes.remove(change);
   }

   /**
    * \brief Convert an amount of the supplied ingredient to the supplied physical quantity, if we can.
    *
    *        For most ingredients, we can't convert between physical quantities (eg we don't know the density of a
    *        liquid), so this only succeeds if \c amount is already in \c physicalQuantity.  But, for \c Yeast, we can
    *        convert between packets and mass or volume if the yeast has a packet size -- see \c Yeast::convertAmount.
    *
    * \return Converted amount, in canonical units, or \c std::nullopt if we can't convert
    */
   static std::optional<Measurement::Amount> convertAmount(IngredientClass const & ingredient,
                                                           Measurement::Amount const & amount,
                                                           Measurement::PhysicalQuantity const physicalQuantity) {
      if constexpr (requires { ingredient.convertAmount(amount, physicalQuantity); }) {
         return ingredient.convertAmount(amount, physicalQuantity);
      } else {
         Measurement::Amount const canonicalAmount = amount.toCanonical();
         if (canonicalAmount.unit->getPhysicalQuantity() == physicalQuantity) {
            return canonicalAmount;
         }
         return std::nullopt;
      }
   }

   /**
    * \brief Get purchases for which we still have stock, in date order (ie with oldest purchases first)
    *
    * @return
    */
   static auto getUnexhaustedPurchases(IngredientClass const & ingredient) {
      //
      // Get all the non-deleted StockPurchase objects for the supplied ingredient
      //
      int const ingredientKey = ingredient.key();
      auto unexhaustedPurchases = ObjectStoreWrapper::findAllMatching<Derived>(
         [ingredientKey](Derived const * sp) {
            if (sp->deleted() || ingredientKey != sp->ingredientId()) {
               return false;
            }

            if (qFuzzyIsNull(sp->amountRemaining().quantity)) {
               // Skip ~0.0 amounts
               return false;
            }

            return true;
         }
      );

      //
      // Put everything in date order
      //
      std::sort(
         unexhaustedPurchases.begin(),
         unexhaustedPurchases.end(),
         [](Derived const * lhs, Derived const * rhs) {
            // Best before date is our preferred sort, but it's an optional field
            if (lhs->dateBestBefore() && rhs->dateBestBefore()) {
               return *lhs->dateBestBefore() < *rhs->dateBestBefore();
            }
            // Date received is a second best
            if (lhs->dateReceived() && rhs->dateReceived()) {
               return *lhs->dateReceived() < *rhs->dateReceived();
            }
            // Date ordered is a third best
            if (lhs->dateOrdered() && rhs->dateOrdered()) {
               return *lhs->dateOrdered() < *rhs->dateOrdered();
            }
            // ID is the last resort
            return lhs->key() < rhs->key();
         }
      );

      return unexhaustedPurchases;
   }

   /**
    * \brief For a given ingredient, get the total amount we have on hand -- ie total of all purchases minus total of
    *        all uses.
    */
   static Measurement::Amount getTotalInventory(IngredientClass const & ingredient) {
      //
      // It is possible, though unusual, for stock of one ingredient to be held in more than one physical quantity (eg
      // some purchases of an ingredient measured by volume and some by mass).  We can't meaningfully add these together
      // (see comment on StockReductionResult), so we just give the total for the measure of the oldest purchase, as
      // that is also what getBestMeasure() returns.  Callers who need to know about all measures should use
      // getStockByMeasure().
      //
      std::optional<Measurement::PhysicalQuantity> const bestMeasure = getBestMeasure(ingredient);
      if (!bestMeasure) {
         return Measurement::Amount{Derived::defaultMeasure, 0.0};
      }
      return getTotalInventory(ingredient, *bestMeasure);
   }

   /**
    * \brief For a given ingredient, get the total amount we have on hand, measured in the supplied physical quantity.
    *        Stock held in any other physical quantity is ignored.
    *
    * \return Amount in canonical units for \c physicalQuantity (eg kilograms for mass)
    */
   static Measurement::Amount getTotalInventory(IngredientClass const & ingredient,
                                                Measurement::PhysicalQuantity const physicalQuantity) {
      auto const stockByMeasure = getStockByMeasure(ingredient);
      if (stockByMeasure.contains(physicalQuantity)) {
         return stockByMeasure.value(physicalQuantity).total;
      }
      return Measurement::Amount{physicalQuantity, 0.0};
   }

   /**
    * \brief For a given ingredient, get a summary of the stock on hand (and on order), broken down by the physical
    *        quantity (eg Mass, Volume, Count) in which it is measured.  Only physical quantities in which there is
    *        non-zero stock on hand or on order are included in the result.
    *
    * \param ingredient
    * \param intendedUseDate The date on which the brewer intends to use the stock, which is what we use to decide
    *                        whether stock is past its best before date.  (This is a parameter mainly to make testing
    *                        easier.)
    */
   static QMap<Measurement::PhysicalQuantity, StockSummary> getStockByMeasure(
      IngredientClass const & ingredient,
      QDate const & intendedUseDate = QDate::currentDate()
   ) {
      QMap<Measurement::PhysicalQuantity, StockSummary> result;
      int const ingredientKey = ingredient.key();
      auto const purchases = ObjectStoreWrapper::findAllMatching<Derived>(
         [ingredientKey](Derived const * sp) { return ingredientKey == sp->ingredientId(); }
      );
      for (Derived const * purchase : purchases) {
         purchase->addToStockByMeasure(result, intendedUseDate);
      }
      return result;
   }

   /**
    * \brief Add this purchase to a summary of stock (as returned by \c getStockByMeasure).  This is the one place where
    *        we decide how a purchase counts towards stock, so that \c getStockByMeasure and \c StockTotal (and
    *        therefore \c StockOverview, which does all ingredients at once) always agree:
    *           - Deleted purchases don't count at all
    *           - A purchase that is on order (see \c isOnOrder) counts towards \c StockSummary::onOrder
    *           - Otherwise, whatever is remaining from the purchase counts towards \c StockSummary::total (and also
    *             towards \c StockSummary::expired if the purchase is past its best before date)
    *
    * \param stockByMeasure The summary to add to.  A new entry is created for the purchase's physical quantity if
    *                       needed, but only if the purchase actually adds something.
    * \param intendedUseDate The date on which the brewer intends to use the stock, which is what we use to decide
    *                        whether stock is past its best before date
    */
   void addToStockByMeasure(QMap<Measurement::PhysicalQuantity, StockSummary> & stockByMeasure,
                            QDate const & intendedUseDate) const {
      Derived const & purchase = this->derived();
      if (purchase.deleted()) {
         return;
      }

      auto summaryFor = [&stockByMeasure](Measurement::PhysicalQuantity const physicalQuantity) -> StockSummary & {
         if (!stockByMeasure.contains(physicalQuantity)) {
            stockByMeasure.insert(physicalQuantity, StockSummary{physicalQuantity});
         }
         return stockByMeasure[physicalQuantity];
      };

      if (purchase.isOnOrder()) {
         // Stock on order has nothing remaining (because nothing has been received).  isOnOrder() means
         // amountOrdered() is set.
         Measurement::Amount const onOrder = purchase.amountOrdered()->toCanonical();
         summaryFor(onOrder.unit->getPhysicalQuantity()).onOrder.quantity += onOrder.quantity;
         return;
      }

      Measurement::Amount const remaining = purchase.amountRemaining().toCanonical();
      if (qFuzzyIsNull(remaining.quantity)) {
         // Skip ~0.0 amounts -- same as getUnexhaustedPurchases
         return;
      }
      StockSummary & summary = summaryFor(remaining.unit->getPhysicalQuantity());
      summary.total.quantity += remaining.quantity;
      std::optional<QDate> const bestBefore = purchase.dateBestBefore();
      if (bestBefore && *bestBefore < intendedUseDate) {
         summary.expired.quantity += remaining.quantity;
      }
      return;
   }

   /**
    * \brief Similar to \c getTotalInventory, but just tells us whether we have any Inventory (aka Stock)
    *
    * @param ingredient
    */
   static bool isOnHand(IngredientClass const & ingredient) {
      //
      // We don't need all the non-deleted non-zero StockPurchase objects for the supplied ingredient -- just the first
      // one will do!
      //
      int const ingredientKey = ingredient.key();
      auto purchase = ObjectStoreWrapper::findFirstMatching<Derived>(
         [ingredientKey](Derived const * sp) {
            return !sp->deleted() &&
                   (ingredientKey == sp->ingredientId()) &&
                   !qFuzzyIsNull(sp->amountRemaining().quantity);
         }
      );

      return (purchase != nullptr);
   }

   /**
    * \brief Similar to \c getTotalInventory and \c isOnHand, but tells what, if any, type of measure (eg Mass, Volume,
    *        Count) was used for the oldest purchase for which we still have inventory.  (We assume that the brewer
    *        follows best practice for stock rotation!)
    *
    *        This is used eg in \c MainWindow::addIngredientToRecipe so that we have the best guess possible for whether
    *        a new recipe addition is going to be measured by mass, volume, etc.
    *
    * @return
    */
   static std::optional<Measurement::PhysicalQuantity> getBestMeasure(IngredientClass const & ingredient) {
      auto const purchases = getUnexhaustedPurchases(ingredient);
      if (purchases.size() == 0) {
         return std::nullopt;
      }

      return purchases[0]->measure();
   }

   /**
    * \brief For a given ingredient, reduce the total amount we have on hand (as a consequence of it being used in a
    *        Recipe).
    *
    *        We assume that older purchases are used before newer ones.
    *
    *        Where a purchase is measured differently from \c amountUsed (eg by mass rather than in packets), we use it
    *        only if we can convert between the two -- see \c convertAmount.
    *
    * \param ingredient
    * \param amountUsed
    * \param brewLog
    *
    * \return Details of anything we could not take from stock -- see \c StockReductionResult
    */
   static StockReductionResult reduceTotalInventory(IngredientClass const & ingredient,
                                                    Measurement::Amount const & amountUsed,
                                                    BrewLog const & brewLog) {
      auto purchases = getUnexhaustedPurchases(ingredient);

      //
      // See below for why we need to know this
      //
      constexpr bool comesInPackets = requires {
         ingredient.convertAmount(amountUsed, Measurement::PhysicalQuantity::Count);
      };

      //
      // What we still need to take from stock, in canonical units of the physical quantity of amountUsed
      //
      Measurement::Amount stillNeeded = amountUsed.toCanonical();
      std::optional<Measurement::PhysicalQuantity> skippedStockMeasure = std::nullopt;

      for (Derived * purchase : purchases) {
         Measurement::Amount const remaining = purchase->amountRemaining().toCanonical();
         Measurement::PhysicalQuantity const stockPhysicalQuantity = remaining.unit->getPhysicalQuantity();

         //
         // If the purchase is measured differently from what we need (eg Volume when we need Mass), we can only use it
         // if we can convert (eg between packets and mass for yeast with a packet size).
         //
         std::optional<Measurement::Amount> const neededFromStock = convertAmount(ingredient,
                                                                                  stillNeeded,
                                                                                  stockPhysicalQuantity);
         if (!neededFromStock || qFuzzyIsNull(neededFromStock->quantity)) {
            qInfo() <<
               Q_FUNC_INFO << "Skipping" << purchase << "as" << stockPhysicalQuantity << "can't be converted to" <<
               stillNeeded.unit->getPhysicalQuantity();
            skippedStockMeasure = stockPhysicalQuantity;
            continue;
         }

         auto stockUse = std::make_shared<typename Derived::StockUseClass>();
         stockUse->setDate(QDate::currentDate());
         stockUse->setBrewLogId(brewLog.key());
         stockUse->setReason(StockUse::Reason::Used);
         stockUse->setName(
            StockPurchaseTranslations::tr(
               "Use of %1 in %2"
            ).arg(purchase->ingredientRaw()->localisedName()).arg(brewLog.recipe()->name())
         );

         //
         // NB: Stock quantities are in canonical units, so the quantity used is in the same units as the quantity
         //     received.
         //
         if (remaining.quantity >= neededFromStock->quantity) {
            //
            // This is the easy case: we can satisfy what's still needed from this purchase.
            //
            // For an ingredient that comes in packets (ie yeast), if the stock is measured in packets, then you can't
            // sensibly use a fraction of a packet, so we take a whole number of packets (rounded up), if there are
            // enough.  (Eg if the recipe needs 17 g of a yeast whose packets are 11.5 g, that's 1.48 packets, so we
            // take 2 from stock.  If the recipe needs 1.5 packets, we also take 2.)
            //
            double quantityToTake = neededFromStock->quantity;
            if (stockPhysicalQuantity == Measurement::PhysicalQuantity::Count && comesInPackets) {
               quantityToTake = std::min(
                  static_cast<double>(IngredientAmountUtils::countForQuantity(quantityToTake)), remaining.quantity
               );
               quantityToTake = std::max(quantityToTake, neededFromStock->quantity);
            }
            stockUse->setQuantityUsed(quantityToTake);
            purchase->add(stockUse);
            // No further processing required
            return StockReductionResult{Measurement::Amount{0.0, *amountUsed.unit}};
         }

         //
         // We don't have enough from this StockPurchase for what's still needed, so use what we have and hope that
         // subsequent StockPurchase items can supply the remainder.  Conversions are proportional (eg between packets
         // and grams), so we can reduce what's still needed by the same proportion as we took from this purchase.
         //
         stockUse->setQuantityUsed(remaining.quantity);
         stillNeeded.quantity -= stillNeeded.quantity * (remaining.quantity / neededFromStock->quantity);
         purchase->add(stockUse);
      }

      if (!qFuzzyIsNull(stillNeeded.quantity)) {
         //
         // We didn't have enough inventory to fully satisfy the requirement.
         //
         // TBD: For the moment, we just log an error, but ideally we should ask the user whether to create another
         //      StockPurchase item.
         //
         qWarning() << Q_FUNC_INFO << "Unable to satisfy" << stillNeeded << "of" << ingredient;
         return StockReductionResult{stillNeeded, skippedStockMeasure};
      }

      return StockReductionResult{Measurement::Amount{0.0, *amountUsed.unit}};
   }
   //================================================ Member variables =================================================

   /**
    * \brief These are the uses of inventory
    */
   OwnedSet<Derived,
            StockUseClass,
            PropertyNames::StockPurchaseBase::changes,
            nullptr, // Null pointer here means default to Derived::acceptSetMemberChange
            StockPurchaseBaseOptions> m_changes;

};

template<class Derived, class IngredientClass, class StockUseClass>
TypeLookup const StockPurchaseBase<Derived, IngredientClass, StockUseClass>::typeLookup {
   "StockPurchaseBase",
   {
      //
      // We can't use the PROPERTY_TYPE_LOOKUP_ENTRY or PROPERTY_TYPE_LOOKUP_ENTRY_NO_MV macros here, because macros
      // don't know how to handle templated references such as `StockPurchaseBase<Derived, IngredientClass>::m_quantity`
      // and try to treat them as two macro parameters).  So we have to put the raw code instead.
      //
      // (We can't get around this by writing `using IngredientAmountType = StockPurchaseBase<Derived, IngredientClass>`
      // because Derived and IngredientClass aren't defined until the template is instantiated.)
      //
      // This does show the advantage of being able to use the macros elsewhere! :)
      //
      {&PropertyNames::StockPurchaseBase::amountOrdered,
       TypeInfo::construct<MemberFunctionReturnType_t<&StockPurchaseBase::amountOrdered>>(
          PropertyNames::StockPurchaseBase::amountOrdered,
          StockPurchaseBase::localisedName_amountOrdered,
          TypeLookupOf<MemberFunctionReturnType_t<&StockPurchaseBase::amountOrdered>>::value,
          IngredientClass::validMeasures,
          DisplayInfo::Precision{1}
       )},
      {&PropertyNames::StockPurchaseBase::amountReceived,
       TypeInfo::construct<MemberFunctionReturnType_t<&StockPurchaseBase::amountReceived>>(
          PropertyNames::StockPurchaseBase::amountReceived,
          StockPurchaseBase::localisedName_amountReceived,
          TypeLookupOf<MemberFunctionReturnType_t<&StockPurchaseBase::amountReceived>>::value,
          IngredientClass::validMeasures,
          DisplayInfo::Precision{1}
       )},
      {&PropertyNames::StockPurchaseBase::amountRemaining,
       TypeInfo::construct<MemberFunctionReturnType_t<&StockPurchaseBase::amountRemaining>>(
          PropertyNames::StockPurchaseBase::amountRemaining,
          StockPurchaseBase::localisedName_amountRemaining,
          TypeLookupOf<MemberFunctionReturnType_t<&StockPurchaseBase::amountRemaining>>::value,
          TypeInfo::Access::ReadOnly,
          IngredientClass::validMeasures,
          DisplayInfo::Precision{1}
       )},
      {&PropertyNames::StockPurchaseBase::quantityRemaining,
       TypeInfo::construct<MemberFunctionReturnType_t<&StockPurchaseBase::quantityRemaining>>(
          PropertyNames::StockPurchaseBase::quantityRemaining,
          StockPurchaseBase::localisedName_quantityRemaining,
          TypeLookupOf<MemberFunctionReturnType_t<&StockPurchaseBase::quantityRemaining>>::value,
          TypeInfo::Access::ReadOnly,
          IngredientClass::validMeasures,
          DisplayInfo::Precision{1}
       )},
   },
   // Parent class lookup: none as we are at the top of this branch of the inheritance tree
   {}
};

/**
 * \brief Subclasses of \c StockPurchase should include this in their header file, right after Q_OBJECT
 *
 *        Note we have to be careful about comment formats in macro definitions
 */
#define STOCK_PURCHASE_DECL(IngredientName, LcIngredientName) \
friend class StockPurchaseBase<StockPurchase##IngredientName, \
                               IngredientName,                \
                               StockUse##IngredientName>;     \
                                                              \
public:                                                       \
   /** \brief See comment in model/NamedEntity.h */                                  \
   static QString localisedName();                                                   \
   static QString localisedName_##LcIngredientName();                                \
                                                                                     \
   static QString instanceNameTemplate();                                            \
                                                                                     \
   /** \brief See \c NamedEntity::typeLookup. */                                     \
   static TypeLookup const typeLookup;                                               \
   TYPE_LOOKUP_GETTER                                                                \
                                                                                     \
   /* Valid measures must be the same as for the underlying ingredient */            \
   static constexpr auto  validMeasures = IngredientName:: validMeasures;            \
   static constexpr auto defaultMeasure = IngredientName::defaultMeasure;            \
                                                                                     \
   using IngredientClass = IngredientName;                                           \
   using EditorClass     = StockPurchase##IngredientName##Editor;                    \
   using StockUseClass   = StockUse##IngredientName;                                 \
                                                                                     \
   StockPurchase##IngredientName(QString const & name = "");                         \
   StockPurchase##IngredientName(NamedParameterBundle const & namedParameterBundle); \
   StockPurchase##IngredientName(StockPurchase##IngredientName const & other);       \
                                                                                     \
   virtual ~StockPurchase##IngredientName();                                         \
                                                                                     \
   IngredientName * LcIngredientName() const ;                                       \
   void set##IngredientName(IngredientName * val);                                   \
   /* Called from \c WindowDistributor::editorForNewStockPurchase */                 \
   void setIngredient(IngredientName const & val);                                   \
                                                                                     \
   /** \brief We need this for \c ObjectStoreTyped to call */                        \
   virtual void hardDeleteOwnedEntities() override;                                  \
                                                                                     \
public slots:                                                                        \
   void acceptSetMemberChange(QMetaProperty prop, QVariant val);                     \
   void updateChangeItems();                                                         \
                                                                                     \
protected:                                                                           \
   virtual bool compareWith(NamedEntity const & other,                               \
                            QList<BtStringConst const *> * propertiesThatDiffer) const override; \
   virtual ObjectStore & getObjectStoreTypedInstance() const override;             \
                                                                                   \
private:                                                                           \
   void updateCachedQuantityRemaining(StockUse##IngredientName & change,           \
                                      double const quantityRemaining) const;       \

/**
 * \brief Subclasses of \c StockPurchaseBase should include this in their implementation file.
 *
 *        Note that we must not build translatable strings with the preprocessor (eg tr(#IngredientName " Stock
 *        Purchase")), because lupdate only sees the literal part of the string, so the result would never be translated.
 *
 *        Note we have to be careful about comment formats in macro definitions
 */
#define STOCK_PURCHASE_COMMON_CODE(IngredientName, LcIngredientName)               \
QString StockPurchase##IngredientName::localisedName() {                           \
   /* NB: lupdate can't see text added by the preprocessor, so we use %1 */        \
   return StockPurchaseTranslations::tr("%1 Stock Purchase").arg(                  \
      IngredientName::localisedName()                                              \
   );                                                                              \
}                                                                                  \
QString StockPurchase##IngredientName::localisedName_##LcIngredientName() {        \
   return IngredientName::localisedName();                                         \
}                                                                                  \
                                                                                   \
QString StockPurchase##IngredientName::instanceNameTemplate() {                    \
   /* An acquisition is not necessarily a purchase, but purchase seems */          \
   /* a more natural word to use in this context.                      */          \
   /* NB: We fill in %2 now, but leave %1 for the caller to fill in */            \
   return StockPurchaseTranslations::tr("Purchase of %1 (%2)").arg(                \
      "%1", IngredientName::localisedName()                                        \
   );                                                                              \
}                                                                                  \
                                                                                   \
IngredientName * StockPurchase##IngredientName::LcIngredientName() const {         \
   return this->ingredientRaw(); /* See IngredientAmount */                        \
}                                                                                  \
                                                                                   \
void StockPurchase##IngredientName::set##IngredientName(IngredientName * val) {    \
   this->setIngredientRaw(val); /* See IngredientAmount */                         \
   return;                                                                         \
}                                                                                  \
                                                                                   \
void StockPurchase##IngredientName::hardDeleteOwnedEntities() {                    \
   this->m_changes.doHardDeleteOwnedEntities();                                    \
   return;                                                                         \
}                                                                                  \
                                                                                   \
void StockPurchase##IngredientName::acceptSetMemberChange(QMetaProperty prop,      \
                                                          QVariant val) {          \
   this->doAcceptSetMemberChange(this->sender(), prop, val);                       \
}                                                                                  \
                                                                                   \
void StockPurchase##IngredientName::updateChangeItems() {                          \
   this->doUpdateChangeItems();                                                    \
   return;                                                                         \
}                                                                                  \
                                                                                   \
ObjectStore & StockPurchase##IngredientName::getObjectStoreTypedInstance() const { \
   return this->doGetObjectStoreTypedInstance();                                   \
}                                                                                  \
                                                                                   \
void StockPurchase##IngredientName::updateCachedQuantityRemaining(                 \
   StockUse##IngredientName & change,                                              \
   double const quantity                                                           \
) const {                                                                          \
   change.updateCachedQuantityRemaining(quantity);                                 \
   return;                                                                         \
}                                                                                  \


#endif