/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * tools/PitchDialog.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • A.J. Drobnich <aj.drobnich@gmail.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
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
#ifndef TOOLS_PITCHDIALOG_H
#define TOOLS_PITCHDIALOG_H
#pragma once

#include <optional>

#include <QDialog>
#include <QString>
#include <QWidget>
#include "ui_pitchDialog.h"

#include "measurement/Amount.h"
#include "measurement/UnitSystem.h"

class RecipeAdditionYeast;

/*!
 * \class PitchDialog
 *
 * \brief Dialog to calculate how much yeast to pitch.
 */
class PitchDialog : public QDialog, public Ui::pitchDialog {
   Q_OBJECT

public:
   explicit PitchDialog(QWidget* parent = nullptr);
   ~PitchDialog() override;

   //! \brief Set the wort volume in liters.
   void setWortVolume_l(double volume);

   //! \brief Set the wort gravity in 20C/20C SG.
   void setWortDensity(double sg);

   /**
    * \brief Tell the dialog about the yeast in the current recipe, so it can show how many of the yeast's packets are
    *        needed (if it has a packet size), use the addition's cell count (if set) for liquid yeast, and compare what
    *        the recipe pitches with what is needed.
    *
    * \param firstYeastAddition The recipe's first yeast addition, or \c nullptr if there is no recipe or it has no yeast
    * \param numYeastAdditions  How many yeast additions the recipe has in total (as we only use the first)
    */
   void setRecipeYeast(RecipeAdditionYeast const * firstYeastAddition, int const numYeastAdditions);

public slots:
   void calculate();
   void updateShownPitchRate(int percent);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
   void toggleViabilityFromDate(Qt::CheckState state);
#else
   void toggleViabilityFromDate(int state);
#endif
   void updateViabilityFromDate(QDate date);

   void updateProductionDate();

private:
   /**
    * \brief What we need to know about the recipe's yeast.  We take a copy rather than hold a pointer, as the recipe
    *        could change while the dialog is open.
    */
   struct RecipeYeastInfo {
      QString yeastName;
      bool isDry;
      bool isLiquid;
      std::optional<Measurement::Amount> packetSize;
      std::optional<double> cellCountBillions;
      //! The amount the recipe pitches, in canonical units
      Measurement::Amount amount;
      //! The amount the recipe pitches, as text (including packets etc -- see \c Yeast::displayAmount)
      QString amountText;
      int numYeastAdditions;
   };
   std::optional<RecipeYeastInfo> m_recipeYeast = std::nullopt;

   //! \brief Called from \c calculate to update \c label_recipeYeast
   void showRecipeYeast(double const cellsNeeded, double const viableCellsPerPack, double const dryGramsNeeded);

protected:
   /**
    * \brief Overrides \c QWidget::changeEvent so that, on \c QEvent::LanguageChange, we update our text to the new
    *        language.
    */
   void changeEvent(QEvent * event) override;
};

#endif