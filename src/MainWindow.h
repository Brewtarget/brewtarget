/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * MainWindow.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Aidan Roberts <aidanr67@gmail.com>
 *   • Dan Cavanagh <dan@dancavanagh.com>
 *   • Daniel Pettersson <pettson81@gmail.com>
 *   • Jeff Bailey <skydvr38@verizon.net>
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Maxime Lavigne <duguigne@gmail.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Ryan Hoobler <rhoob@yahoo.com>
 *   • Samuel Östling <MrOstling@gmail.com>
 *   • Ted Wright <tedwright@users.sourceforge.net>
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#ifndef MAINWINDOW_H
#define MAINWINDOW_H
#pragma once

#include <functional>
#include <memory> // For PImpl

#include <QCloseEvent>
#include <QMainWindow>
#include <QString>
#include <QVariant>
#include <QVersionNumber>
#include <QWidget>

#include "ui_mainWindow.h"

#include "NewRecipeDialog.h" // For NewRecipeChoices

#include "undoRedo/SimpleUndoableUpdate.h"
#include "utils/NoCopy.h"

// Forward Declarations
class PropertyPath;
class Recipe;

/*!
 * \class MainWindow
 *
 * \brief The application's main window. This is a view/controller class.
 */
class MainWindow : public QMainWindow, public Ui::mainWindow {
   Q_OBJECT

public:
   explicit MainWindow(QWidget * parent = nullptr);
   ~MainWindow() override;

   //! \brief Accessor to obtain \c MainWindow singleton
   static MainWindow & instance();

   /**
    * \brief Call at program termination to clean-up.  Caller's responsibility not to subsequently call (or use the
    *        return value from) \c MainWindow::instance().
    */
   static void DeleteMainWindow();

   /**
    * \brief This needs to be called immediately after the constructor.  It does the remaining initialisation of the
    *        object.  This function cannot be called from the constructor as, in certain circumstances, it will invoke
    *        code that calls Application::mainWindow() which returns a pointer to the MainWindow and therefore needs the
    *        MainWindow constructor to have returned!
    */
   void initialiseAndMakeVisible();

   //! \brief Get the currently observed recipe.
   Recipe * currentRecipe();

   //! \brief Set whether undo / redo commands are enabled
   void setUndoRedoEnable();

public:

   /**
    * \brief Add given \c Fermentable / \c Hop / \c Misc / \c Yeast to the Recipe
    *
    *        Fortunately this does not need to be a slot function (as slots cannot be templated)
    */
   template<class NE> void addIngredientToRecipe(NE & ne);

   /**
    * \brief Get the \c NamedEntity class's editor instance, eg \c HopEditor for \c Hop, \c StyleEditor for \c Style,
    *        etc.
    *
    *        \c MainWindow owns the editors, except inventory change ones, which are owned by \c InventoryWindow.
    */
   template<class NE> NE::EditorClass & getEditor() const;

   /**
    * \brief Get the \c NamedEntity class's catalog instance, eg \c HopCatalog for \c Hop, \c StyleCatalog for \c Style,
    *        etc.
    *
    *        For better or worse, \c MainWindow owns the catalogs.
    */
   template<class NE> NE::CatalogClass & getCatalog() const;

   /**
    * \brief Get a window whose instances is owned by \c MainWindow
    *
    *        Note that most code should call \c WindowDistributor::get, which knows which class owns each window.
    *
    *        (Most windows inherit from \c QDialog, but I think it's confusing to refer to them all as dialogs.)
    */
   template<class Win> Win & getWindow() const;

   /**
    * \brief Set the \c Style / \c Equipment / \c Mash / \c Boil / \c Fermentation for the current \c Recipe.
    */
   template<class NE> void setForRecipe(std::shared_ptr<NE> val);

   /**
    * \brief Get the \c Style / \c Equipment / \c Mash / \c Boil / \c Fermentation indicated by the relevant combo box.
    */
   template<class NE> std::shared_ptr<NE> getSelected();

   /**
    * \brief Update the \c Style / \c Equipment / \c Mash / \c Boil / \c Fermentation for the current \c Recipe to that
    *        given by the relevant combo box.
    */
   template<class NE> void updateRecipeFromSelected();

public slots:

   //! \brief Accepts Recipe changes, and takes appropriate action to show the changes.
   void recipeChanged(QMetaProperty prop, QVariant value);

   //! \brief View the given recipe.
   void setRecipe(Recipe* recipe);

   //! \brief Update Recipe name to that given by the relevant widget.
   void updateRecipeName();
   //! \brief Redisplay the OG, FG, etc ranges for the style of the current recipe.  Needs to be called whenever the recipe style is changed.
   void displayRangesEtcForCurrentRecipeStyle();
   //! \brief Update Recipe Style to that given by the relevant widget.
   void updateRecipeStyle();
   //! \brief Update Recipe Equipment to that given by the relevant widget.
   void updateRecipeEquipment();
   //! \brief Update Recipe batch size to that given by the relevant widget.
   void updateRecipeBatchSize();
   //! \brief Update Recipe efficiency to that given by the relevant widget.
   void updateRecipeBrewhouseEfficiency();
   //! \brief Update Recipe's top-up water (into the fermentation vessel and kettle respectively)
   //! @{
   void updateRecipeTopUpPreFermentation();
   void updateRecipeTopUpPreBoil();
   //! @}
   //! \brief Turn on or off "Use mash profile in FG calculation" (see \c Recipe::fgCalcUsesMash)
   void updateRecipeFgCalcUsesMash(bool const checked);
   //! \brief Update Recipe's mash
   void updateRecipeMash();
   //! \brief Update Recipe's boil
   void updateRecipeBoil();
   //! \brief Update Recipe's fermentation
   void updateRecipeFermentation();

   //! \brief Update the main window's statusbar.
   void updateStatus(QString const status);

   //! \brief Close a brewLog tab if we must (because of the BrewLog being deleted)
   void brewLogDeleted(int brewLogId, std::shared_ptr<QObject> object);

   /**
    * \brief Mostly the display of BrewLogs is handled by \c BrewLogWidget.  However, \c MainWindow is responsible for
    *        the tabs containing BrewLogWidgets.  The tab text is the BrewLog's brew date, so we have to know if that
    *        changes.
    */
   void brewLogChanged(QMetaProperty prop, QVariant value) const;

   void setBrewLogByIndex(QModelIndex const & index);

   //! \brief Remove selected Fermentable(s) from the Recipe.
   void removeSelectedFermentableAddition();
   //! \brief Edit the Fermentable in the selected Fermentable addition.
   void editFermentableOfSelectedFermentableAddition();

   //! \brief Show the pitch dialog.
   void showPitchDialog();

   /**
    * \brief Open the user manual.  We use the PDF installed with the program if there is one (because it matches the
    *        version being run), otherwise the online version.
    */
   void openManual();
   void openOnlineManual();

   /**
    * \brief Remove selected Hop addition(s) from the Recipe.
    *
    *        The name is a bit cumbersome, but is more accurate than, say, `removeSelectedHop`.  You might have the same
    *        hop added at two different points, and this is only removing one of those additions.
    */
   void removeSelectedHopAddition();
   /**
    * \brief Edit the Hop in the selected Hop addition.
    */
   void editHopOfSelectedHopAddition();

   //! \brief Remove selected Misc addition(s) from the Recipe.
   void removeSelectedMiscAddition();
   //! \brief Edit the Misc in the selected Misc addition.
   void editMiscOfSelectedMiscAddition();

   //! \brief Remove selected Yeast addition(s) from the Recipe.
   void removeSelectedYeastAddition();
   //! \brief Edit the Yeast in the selected Yeast addition.
   void editYeastOfSelectedYeastAddition();

   void editRecipeEquipment();
   void editRecipeStyle();
   void editRecipeMash();
   void editRecipeBoil();
   void editRecipeFermentation();

   /**
    * \brief Ask the user for a name, and which mash, boil and fermentation to use (see \c NewRecipeDialog), then create
    *        a new recipe in the database (see \c createRecipe).
    *
    *        Note that this cannot have a parameter (even a defaultable one), otherwise we won't be able to connect
    *        \c actionNewRecipe to it.
    */
   std::shared_ptr<Recipe> newRecipe();

   /**
    * \brief Create a new recipe in the database, with the name, mash, boil and fermentation specified in \c choices,
    *        the default sizes, and the default equipment (if any), and make it the current recipe.
    *
    *        If \c choices asks for a new mash, it is opened in the mash editor (see \c editRecipeMash), and only added
    *        to the recipe when the user clicks Save there.
    */
   std::shared_ptr<Recipe> createRecipe(NewRecipeChoices const & choices);

   /**
    * \brief Create a new recipe called \c name in the database, with a new boil, a new fermentation, and no mash.  See
    *        other overload for details.
    */
   std::shared_ptr<Recipe> createRecipe(QString const & name);
   std::shared_ptr<Recipe> newRecipeInFolder(Folder<Recipe> const * folder);
   //! \brief Implements "> File > Export Current Recipe to File": export the recipe shown in the main window (and
   //!        everything it uses) to dotBeer, BeerJSON or BeerXML.
   void exportCurrentRecipe();

   //! \brief Implements "> File > Export Everything to File": export everything (except deleted items) to dotBeer,
   //!        BeerJSON or BeerXML.  (Stock purchases can only be exported to dotBeer.)
   void exportEverything();
   //! \brief Display file selection dialog and import BeerXML/BeerJSON files.
   void importFiles();

   //! \brief Implements "> Edit > Undo"
   void editUndo();
   //! \brief Implements "> Edit > Redo"
   void editRedo();

   TreeView * getActiveTreeView() const;

   void deleteSelected();
   /**
    * \brief Enable or disable the Delete control (toolbar button, Edit menu item and Delete key) according to whether
    *        what is currently selected can actually be deleted.  Connected to the trees' selection-changed signals.
    */
   void updateDeleteSelectedEnabled();
   void copySelected() const;
   //! \brief Implements "> File > Export Selected to File": export what is selected in the active tree (if any)
   void exportSelected() const;

   //! \brief Backup the database.
   void backup();
   //! \brief Restore the database.
   void restoreFromBackup();

   //! \brief Brew the current recipe (ie the one shown in the main window)
   void brewItHelper();
   void brewAgainHelper();
   void changeBrewDate();

   void redisplayLabel();

   //! \brief Set all the things based on a drop event
   void droppedRecipeEquipment(Equipment * kit  );
   void droppedRecipeStyle    (Style     * style);
   void droppedRecipeFermentable(QList<Fermentable *> ferms );
   void droppedRecipeHop        (QList<Hop         *> hops  );
   void droppedRecipeMisc       (QList<Misc        *> miscs );
   void droppedRecipeYeast      (QList<Yeast       *> yeasts);

   void versionedRecipe(Recipe* descendant);

    //! \brief to lock or not was never the question before now.
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
   void lockRecipe(Qt::CheckState state);
#else
   void lockRecipe(int state);
#endif
   //! \brief prepopulate the ancestorDialog when the menu is selected
   void setAncestor();

   /**
    * \brief This is called to tell us the version number of the latest release of the program in its main GitHub
    *        repository.  It's just a wrapper around \c Application::checkAgainstLatestRelease.  See comments in
    *        \c Application.cpp for why.
    */
   void checkAgainstLatestRelease(QVersionNumber const latestRelease);

public:
   //
   // TBD: This is all a bit clunky, as ideally the UI should update itself when things change on the Recipe.
   //      We should fix BtComboBoxNamedEntityBase to allow it to observe a Recipe (and its Mash, Style etc), rather
   //      than relying on us to tell it when things change.
   //
   void updateStyleInUi();
   void updateEquipmentInUi();
   void updateMashInUi();
   void updateBoilInUi();
   void updateFermentationInUi();

   /*!
    * \brief Make the widgets in the window update changes.
    *
    *        Updates all the widgets with info about the currently selected Recipe, except for the tables.
    *
    *        Called by \c Recipe and \c OptionDialog::saveLoggingSettings
    *
    * \param prop Not yet used. Will indicate which Recipe property has changed.
    */
   void showChanges(QMetaProperty* prop = nullptr);

   //
   // We only use specialisations of this template, which are all defined in the .cpp file
   //
   // TODO: At the moment, these need to be in MainWindow itself rather than in the pimpl because of the way function
   // pointers get passed to UndoableAddOrRemove.  We should fix that at some point.
   template<typename NE> void remove(std::shared_ptr<NE> itemToRemove);

protected:
   //! \brief Overrides \c QWidget::closeEvent
   virtual void closeEvent(QCloseEvent* event) override;

   /**
    * \brief Overrides \c QWidget::changeEvent so that, on \c QEvent::LanguageChange, we update all our text to the new
    *        language.
    */
   virtual void changeEvent(QEvent * event) override;

signals:
   /**
    * \brief Emitted when \c MainWindow object is initialised (at end of \c MainWindow::initialiseAndMakeVisible).
    *
    *        For the moment, we use this to trigger the background thread that checks to see whether a new version of
    *        the software is available.
    */
   void initialisedAndVisible();

   //! \brief Emitted when \c MainWindow::setRecipe is called (with a different recipe than is currently selected)
   void newRecipeSelected();

private:
   // Private implementation details - see https://herbsutter.com/gotw/_100/
   class impl;
   std::unique_ptr<impl> pimpl;

   // Insert all the usual boilerplate to prevent copy/assignment/move
   NO_COPY_DECLARATIONS(MainWindow)

   //! \brief Scroll to the given \c item in the currently visible item tree.
   void setTreeSelection(QModelIndex item);

   //! \brief Set the keyboard shortcuts.
   void setupShortCuts();
   //! \brief Create the CSS strings
   void setupCSS();
   //! \brief Configure the range sliders
   void setupRanges();
   //! \brief Restore any saved states
   void restoreSavedState();
   //! \brief Connect the signal/slots for actions
   void setupTriggers();
   //! \brief Connect signal/slots for buttons
   void setupClicks();
   //! \brief Connect signal/slots for combo boxes
   void setupActivate();
   //! \brief Connect signal/slots for combo boxes
   void setupLabels();
   //! \brief Connect signal/slots for text edits
   void setupTextEdit();
   //! \brief Connect signal/slots drag/drop
   void setupDrops();
   //! \brief Connect signal/slots for check boxes
   void setUpStateChanges();

};

#endif