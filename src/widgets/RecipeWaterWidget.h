/*======================================================================================================================
 * widgets/RecipeWaterWidget.h is part of Brewtarget, and is copyright the following authors 2009-2027:
 *   • Matt Young <mfsy@yahoo.com>
 *   • Maxime Lavigne <duguigne@gmail.com>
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
#ifndef WIDGETS_RECIPEWATERWIDGET_H
#define WIDGETS_RECIPEWATERWIDGET_H
#pragma once

#include <memory> // For PImpl

#include <QDialog>
#include <QWidget>

#include "ui_recipeWaterWidget.h"

class FermentableCatalog;
class FermentableEditor;
class MiscCatalog;
class MiscEditor;

/*!
 * \class RecipeWaterWidget
 *
 * \brief Helps you work out what water adjustments etc to add to water of one profile to make it closer to the
 *        recipe's target profile.
 */
class RecipeWaterWidget : public QWidget, public Ui::recipeWaterWidget {
   Q_OBJECT

public:
   explicit RecipeWaterWidget(QWidget * parent = nullptr);
   ~RecipeWaterWidget() override;

   /**
    * Certain parts of initialisation need to wait until \c MainWindow has created its other windows, so \c MainWindow
    * calls this function when it is ready.
    *
    * \param miscEditor         For editing a water agent
    * \param miscCatalog        For adding a water agent
    * \param fermentableEditor  For editing an acid malt
    * \param fermentableCatalog For adding an acid malt
    */
   void init(MiscEditor         & miscEditor,
             MiscCatalog        & miscCatalog,
             FermentableEditor  & fermentableEditor,
             FermentableCatalog & fermentableCatalog);

   void setRecipe(Recipe * rec);

protected:
   /**
    * \brief Overrides \c QWidget::changeEvent so that, on \c QEvent::LanguageChange, we update our text to the new
    *        language.
    */
   void changeEvent(QEvent * event) override;

public slots:
   void updateBaseProfile(int selected) const;
   void updateTargetProfile(int selected) const;
   void newTotals();
   void removeSelectedWaterAdjustments();
   void removeSelectedAcidMalts();
   void updateRoWaterMash_pct(int val);
   void updateRoWaterSparge_pct(int val);
   void updateRoWaterTopUp_pct(int val);

   /**
    * \brief Called when the user chooses whether the mash and sparge water are treated together or separately (see
    *        \c Recipe::waterTreatedSeparately).  \c index is the index in \c comboBox_waterTreatment, where 0 is
    *        together and 1 is separately.
    */
   void updateWaterTreatment(int const index);

   /**
    * \brief Work out the amounts of brewing salts needed to get as close as possible to the target water profile (and,
    *        if a target mash pH is set, the amount of acid needed to get it) and update the recipe accordingly.  This is
    *        the water equivalent of \c MashEditor::autoAdjust.  See \c WaterAutoAdjuster::prepare for which water
    *        agents are used and \c WaterAutoAdjuster for how the amounts are calculated.
    *
    *        The changes are a single undoable step (see \c UndoableAutoAdjust).
    */
   void autoAdjust();

   /**
    * \brief Turn on or off "Keep in sync with recipe" (see \c Recipe::waterKeptInSync).  Turning it on also adjusts the
    *        water agents straight away, and the two together are a single undoable step, so undo turns it off and puts
    *        the water agents back how they were.  Turning it off is also undoable.
    */
   void keptInSyncToggled(bool const checked);

   //! Called when the user ticks or unticks "Adjust acid for mash pH of", or changes the target pH
   void targetMashPhChanged();

   //! Called when anything is done, undone or redone, as the auto-adjust controls might need updating
   void refreshAutoAdjustControls();

   //! Called when the recipe changes, eg its grain bill or mash, as the predicted water and pH might need updating
   void recipeChanged(QMetaProperty prop, QVariant val);

signals:

private:
   /**
    * \brief Does the work for \c autoAdjust and \c keptInSyncToggled
    *
    * \param turnOnKeepInSync If \c true, the change to turn on keep in sync is part of the same undoable step
    */
   void doAutoAdjust(bool const turnOnKeepInSync);

   /**
    * \brief Show the result of an auto-adjust: \c heading goes under the Auto-Adjust button, and \c details (eg ions
    *        we couldn't get close to the target) go in the "Auto-Adjust Notes" tab.  Empty \c heading and \c details
    *        clears both.
    */
   void showAutoAdjustMessage(QString const & heading, QStringList const & details = {});

   // Private implementation details - see https://herbsutter.com/gotw/_100/
   class impl;
   std::unique_ptr<impl> pimpl;
};

#endif