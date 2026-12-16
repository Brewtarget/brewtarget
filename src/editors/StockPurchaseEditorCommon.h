/*======================================================================================================================
 * editors/StockPurchaseEditorCommon.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef EDITORS_STOCKPURCHASEEDITORCOMMON_H
#define EDITORS_STOCKPURCHASEEDITORCOMMON_H
#pragma once

#include "ui_stockPurchaseIngredientEditor.h"

#include <optional>

#include <QCoreApplication>
#include <QDate>
#include <QMessageBox>
#include <QWidget>

/**
 * \brief Code shared by \c StockPurchaseFermentableEditor, \c StockPurchaseHopEditor, \c StockPurchaseMiscEditor and
 *        \c StockPurchaseYeastEditor, which all use the same \c Ui::stockPurchaseIngredientEditor.
 */
namespace StockPurchaseEditorCommon {
   /**
    * \brief Implementation of \c EditorBase::validateBeforeSave for the stock purchase editors.
    *
    *        A stock purchase needs at least one of date ordered and date received.  Otherwise, we can't tell how old
    *        the stock is (eg for using older stock first), and the dotBeer schema would not allow the purchase to be
    *        exported.  (See StockPurchaseCommon in StockPurchase.beer.schema.)
    *
    * \param parent For the message box
    * \param ui     The editor
    *
    * \return \c true if OK to save, \c false otherwise
    */
   inline bool validateBeforeSave(QWidget * parent, Ui::stockPurchaseIngredientEditor const & ui) {
      if (ui.dateEdit_dateOrdered->optionalDate() || ui.dateEdit_dateReceived->optionalDate()) {
         return true;
      }
      QMessageBox::warning(
         parent,
         QCoreApplication::translate("StockPurchaseEditor", "Date Required"),
         QCoreApplication::translate("StockPurchaseEditor",
                                     "Please set the date ordered or the date received (or both) before saving.")
      );
      return false;
   }

   /**
    * \brief Called when the user changes the date received.  If the date has been set, but the amount received is zero
    *        (which means "nothing received yet" -- see \c StockPurchaseBase::isOnOrder), then we assume the order has
    *        arrived in full, and set the amount received to the amount ordered.  The user can of course change it if
    *        that's not what arrived.
    *
    * \param updatingFields \c true if the editor is populating its fields from the item being edited (rather than the
    *                       user making a change), in which case we do nothing
    * \param ui            The editor
    * \param dateReceived  The new date received
    */
   inline void dateReceivedChanged(bool const updatingFields,
                                   Ui::stockPurchaseIngredientEditor & ui,
                                   std::optional<QDate> const dateReceived) {
      if (updatingFields || !dateReceived) {
         return;
      }
      // Amount received is not optional, but the field might be blank, in which case ok will be false
      bool ok = false;
      double const quantityReceived = ui.lineEdit_amountReceived->getNonOptCanonicalQty(&ok);
      if (ok && !qFuzzyIsNull(quantityReceived)) {
         return;
      }
      std::optional<Measurement::Amount> const amountOrdered = ui.lineEdit_amountOrdered->getOptCanonicalAmt();
      if (!amountOrdered || amountOrdered->quantity <= 0.0) {
         return;
      }
      ui.lineEdit_amountReceived->setAmount(*amountOrdered);
      return;
   }
}

#endif
