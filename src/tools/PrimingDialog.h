/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * tools/PrimingDialog.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Matt Young <mfsy@yahoo.com>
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
 =====================================================================================================================*/
#ifndef TOOLS_PRIMINGDIALOG_H
#define TOOLS_PRIMINGDIALOG_H
#pragma once

#include <optional>

#include <QDialog>
#include "ui_primingDialog.h"

#include "calculations/Priming.h"

class QButtonGroup;
class QWidget;
class Recipe;

/*!
 * \class PrimingDialog
 *
 * \brief Dialog to calculate how much sugar, dry malt extract, speise (unfermented wort) or krausen (fermenting beer)
 *        to add at packaging to carbonate beer.  See \c Priming for the calculations.
 */
class PrimingDialog : public QDialog, public Ui::primingDialog {
   Q_OBJECT
public:
   explicit PrimingDialog(QWidget * parent = nullptr);
   ~PrimingDialog() override;

   /**
    * \brief Fill in what inputs we can from the supplied recipe (packaged volume, carbonation, OG and FG) and
    *        recalculate.  The user can still change any of them.
    */
   void setFromRecipe(Recipe const & recipe);

public slots:
   void calculate();

private:
   //! \brief Which priming agent the user has selected, if any
   std::optional<Priming::Agent> selectedAgent() const;

   //! \brief Show only the inputs and outputs relevant to the selected priming agent
   void updateVisibility();

   //! \brief Clear outputs (except residual CO₂)
   void clearOutputs();

   //! \brief Show a message about the result (or why there isn't one).  Empty string hides the message.
   void showMessage(QString const & message);

   QButtonGroup * sugarGroup;
protected:
   /**
    * \brief Overrides \c QWidget::changeEvent so that, on \c QEvent::LanguageChange, we update our text to the new
    *        language.
    */
   void changeEvent(QEvent * event) override;
};

#endif