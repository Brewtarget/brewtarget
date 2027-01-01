/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * editors/EditorBase.h is part of Brewtarget, and is copyright the following authors 2023-2027:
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#ifndef EDITORS_EDITORBASE_H
#define EDITORS_EDITORBASE_H
#pragma once

#include <concepts>
#include <memory>
#include <variant>
#include <vector>

#include <QAbstractButton>
#include <QCoreApplication>
#include <QEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QString>
#include <QPlainTextEdit>

#include "BtHorizontalTabs.h"
#include "database/ObjectStoreTyped.h"
#include "database/ObjectStoreWrapper.h"
#include "editors/EditorBaseField.h"
#include "editors/ItemEditor.h"
#include "Localization.h"
#include "model/Folder.h"
#include "model/LockablePropertyBase.h"
#include "model/NamedEntity.h"
#include "model/Recipe.h" // Need to include this to be able to cast Recipe to QObject
#include "model/RecipeUtils.h"
#include "undoRedo/Undoable.h"
#include "utils/CuriouslyRecurringTemplateBase.h"
#include "utils/TypeTraits.h"
#include "widgets/LockAndShareBar.h"

class Mash;

class StepOwner;

/**
 * \brief Extra base class for \c MashStepEditor, \c BoilStepEditor, \c FermentationStepEditor,
 *        \c StockUseFermentableEditor, \c StockUseHopEditor, etc to inherit from \b before inheriting
 *        from \c EditorBase.  This provides the functionality that, if we are creating a new step (or inventory
 *        change), rather than editing an existing one, then we need to be able to set the owner (ie the \c Mash,
 *        \c Boil, \c Fermentation, \c StockPurchaseFermentable, \c StockPurchaseHop, etc) when we click \b Save,
 *        because the steps (or stock uses) have no independent existence without their owner.
 */
class EditorTranslations { Q_DECLARE_TR_FUNCTIONS(EditorTranslations) };
template<class Derived> class EnumeratedItemEditorPhantom;
template<class Derived, class NE>
class EnumeratedItemEditorBase : public CuriouslyRecurringTemplateBase<EnumeratedItemEditorPhantom, Derived> {
public:
   EnumeratedItemEditorBase() :
      m_owner{nullptr} {
      return;
   }

   void setOwner(std::shared_ptr<typename NE::OwnerClass> owner) {
      this->m_owner = owner;
      return;
   }

   /**
    * \brief If the step being edited is new, then, when save is clicked, this should be called
    */
   void addToOwner(std::shared_ptr<NE> editItem) {
      // It would be a coding error if, when showing MashStepEditor / BoilStepEditor / etc, the relevant
      // MashStep / BoilStep / etc were not set.
      Q_ASSERT(this->m_owner);

      // It's a coding error if the step already has an owner (ie it's not new)
      Q_ASSERT(editItem->ownerId() < 0);

      // Going via Undoable::addEnumeratedItemToOwner makes the action undoable
      Undoable::addEnumeratedItemToOwner(*this->m_owner, editItem);
      return;
   }

   /**
    * \brief I tried putting this in \c EditorBase and having \c NE::OwnerClass evaluated only when it is valid (ie
    *        when HasStepOwner<editorBaseOptions> is true), and some replaced with some dummy type otherwise.  This
    *        seems quite hard to do.  Eg \c std::conditional requires both its class parameters to be valid.  So an
    *        extra CRTP base class was born.
    */
   std::shared_ptr<typename NE::OwnerClass> m_owner;
};

/**
 * \brief This is used as a template parameter to turn on and off various \b small features in \c EditorBase (in
 *        conjunction with the concepts defined below).
 *
 * \sa EditorBase
 */
struct EditorBaseOptions {
   /**
    * \brief Enabling this turns on the temporary live copy of edit item, whose fields are updated straight away as
    *        edits are made.  This is useful for showing calculated values or drawing charts.
    */
   bool liveEditItem = false;
   /**
    * \brief Enabling this turns on the observation of (the current) \c Recipe.  Typically, it makes sense for us to be
    *        able to watch a \c Recipe when it can have at most one of the thing we are editing (\c Boil, \c Equipment,
    *        \c Fermentation, \c Mash, \c Style).
    */
   bool recipe = false;
   /**
    * \brief Enabling this means we show the edit item's ID (obtained from the \c NamedEntity::key() function) in a
    *        label field called \c label_id_value.
    */
   bool idDisplay = false;
   /**
    * \brief Enabling this shows a count of the number of recipes that use the thing we are editing.  The count is shown
    *        as descriptive text (eg "Used in 3 recipes") in a label field called \c label_numRecipesUsing
    *
    *        It would be nice if we could detect directly whether the \c Derived class has a member called
    *        \c label_numRecipesUsing, but I couldn't get the usual approach to work on the derived class from its CRTP
    *        base class.
    */
   bool numRecipesUsing = false;
   /**
    * \brief Enabling this shows, for things that can be shared between recipes but that cannot be locked (ie
    *        \c Equipment and \c Style), a \c LockAndShareBar called \c lockAndShareBar telling the user which recipes use
    *        the item, and offering to make a copy for the current recipe.  (Things that can be locked -- ie those with
    *        \c LockablePropertyBase -- always have the bar, so don't need this option.)
    *
    *        The \c Derived class needs to provide \c Recipe \c * \c currentRecipeForSharing() \c const returning the
    *        recipe currently shown in the main window (or \c nullptr).
    */
   bool sharingBar = false;
};
template <EditorBaseOptions eb> struct has_LiveEditItem    : public std::integral_constant<bool, eb.liveEditItem   >{};
template <EditorBaseOptions eb> struct has_Recipe          : public std::integral_constant<bool, eb.recipe         >{};
template <EditorBaseOptions eb> struct has_IdDisplay       : public std::integral_constant<bool, eb.idDisplay      >{};
template <EditorBaseOptions eb> struct has_NumRecipesUsing : public std::integral_constant<bool, eb.numRecipesUsing>{};
template <EditorBaseOptions eb> struct has_SharingBar      : public std::integral_constant<bool, eb.sharingBar     >{};
template <EditorBaseOptions eb> concept HasLiveEditItem    = has_LiveEditItem   <eb>::value;
template <EditorBaseOptions eb> concept HasRecipe          = has_Recipe         <eb>::value;
template <EditorBaseOptions eb> concept HasIdDisplay       = has_IdDisplay      <eb>::value;
template <EditorBaseOptions eb> concept HasNumRecipesUsing = has_NumRecipesUsing<eb>::value;
template <EditorBaseOptions eb> concept HasSharingBar      = has_SharingBar     <eb>::value;

/**
 * \class EditorBase
 *
 * \brief CRTP class that provides the common functionality for free-standing editors - ie those for which we have a
 *        separate window.  The main entities for which we do NOT have free-standing editors are \c Recipe (see
 *        \c MainWindow), \c Instruction (see \c BrewDayScrollWidget, shown as a tab on \c MainWindow), \c BrewLog (see
 *        \c BrewLogWidget, shown as zero or more tabs on \c MainWindow).
 *
 *        As in other places where we want to use class templating, we have to use multiple inheritance because we can't
 *        template a class that ultimately inherits from \c QObject.  However, with the magic of the Curiously Recurring
 *        Template Pattern, we can get past some of the limitations and avoid too much copy-and-paste code duplication.
 *        Eg:
 *
 *              QObject     Ui::hopEditor
 *                   \           |
 *                   ...         |
 *                     \         |     EditorBase<Hop, HopEditor>
 *                     QDialog   |    /
 *                           \   |   /
 *                            \  |  /
 *                           HopEditor
 *
 *        If the derived class sets any text in code (rather than it all coming from the .ui file), it should also
 *        provide a \c retranslateUi() member function (with no parameters) that sets that text and calls the
 *        generated \c Ui::xxxEditor::retranslateUi(this).  \c EditorBase calls this (or, if it does not exist, the
 *        generated function directly) when the user changes language -- see \c doChangeEvent.
 *
 *        Besides inheriting from \c QDialog, the derived class (eg \c HopEditor in the example above) needs to
 *        implement the following trivial slots:
 *
 *          - \c void \c save() public slot, which should call \c EditorBase::doSave
 *          - \c void \c clearAndClose() public slot, which should call \c EditorBase::doClearAndClose
 *          - \c void \c changed(\c QMetaProperty, \c QVariant) public slot, which should call \c EditorBase::doChanged
 *          - \c void \c clickedNew() public slot, which should call \c EditorBase::newEditItemFromEditor
 *
 *        The code for the definition of these slot functions (which is "the same" for all editors) can be inserted in
 *        the implementation file using the EDITOR_COMMON_CODE macro.  Eg, in HopEditor, we need:
 *
 *          (HopEditor)
 *
 *        Note that we cannot do the equivalent for the header file declarations because the Qt MOC does not expand
 *        non-Qt macros.
 *
 *        Additionally, derived class needs to have the following \c QPushButton members (typically defined in the .ui
 *        file):
 *           \c pushButton_new, \c pushButton_save, \c pushButton_cancel
 *
 *        The LiveEditItem template parameter determines whether we keep a "live" copy of whatever is being edited (ie
 *        a copy object to which edits will be applied in real time).  This is useful to show fields calculated by the
 *        NE object itself or (as in the case of \c WaterEditor) to feed data to a chart.  Subclasses that set
 *        \c editorBaseOptions.liveEditItem to \c true need the following additional private member functions:
 *           - \c void \c postInputFieldModified -- Update any chart following input field modification.
 */
template<class Derived> class EditorPhantom;
template<class Derived, class NE,
                        EditorBaseOptions editorBaseOptions>
class EditorBase : public CuriouslyRecurringTemplateBase<EditorPhantom, Derived>, public ItemEditor {
   friend Derived;
private:
   /**
    * \brief Constructor
    *
    *        Often with CRTP it's good to make the constructor private and Derived a friend, so that only Derived can
    *        call the CRTP base constructor.
    *
    *        Note that we cannot initialise this->m_fields here, as the parameters themselves won't get constructed
    *        until Derived calls setupUi().
    */
   explicit EditorBase(QString const editorName) :
      m_editorName{editorName},
      m_fields{nullptr},
      m_editItem{nullptr},
      m_liveEditItem{nullptr} {
      return;
   }
public:
   ~EditorBase() override = default;

   //! \name Reimplemented from ItemEditor
   //! @{
   bool isEditing(NamedEntity const & item) const override {
      return this->m_editItem.get() == &item && this->derived().isVisible();
   }
   bool hasUnsavedChanges() const override {
      // If m_newItemForRecipe is set, the item will be deleted unless the user clicks Save
      return this->m_hasUnsavedChanges || this->m_newItemForRecipe;
   }
   void refresh() override {
      this->readAllFields();
      return;
   }
   void bringToFront() override {
      this->derived().raise();
      this->derived().activateWindow();
      return;
   }
   //! @}

   /**
    * \brief Editors with tabs (eg \c HopEditor, \c EquipmentEditor) have them down the left-hand side (\c
    *        QTabWidget::West), so we use \c BtHorizontalTabs to make the tab text horizontal.
    */
   void setupTabs() {
      if constexpr (requires (Derived & derived) { derived.tabWidget_editor; }) {
         this->derived().tabWidget_editor->tabBar()->setStyle(new BtHorizontalTabs);
      }
      return;
   }

   /**
    * \brief Derived should call this after calling setupUi
    *
    *        NOTE that where two fields are linked to the same property (typically where we have an amount field and a
    *        combo box that controls whether that amount is mass/volume/etc) they \b must be adjacent in
    *        initializer_list.  (This is because of how we do early break out when only
    */
   void postSetupUiInit(std::initializer_list<EditorBaseFieldVariant> fields) {
      this->m_fields = std::make_unique<std::vector<EditorBaseFieldVariant>>(fields);
      this->setupTabs();
      this->connectSignalsAndSlots();
      return;
   }

   //! \brief No-op version
   void connectLiveEditSignalsAndSlots() requires (!HasLiveEditItem<editorBaseOptions>) {
      return;
   }

   /**
    * \brief When we have a live edit item, we want to know each time an input field has been modified so that we can
    *        update the corresponding property of the live edit item.  We connect the relevant signal to
    *        Derived::inputFieldModified, which then calls doInputFieldModified
    */
   void connectLiveEditSignalsAndSlots() requires HasLiveEditItem<editorBaseOptions> {
      if (this->m_fields) {
         for (auto const & field : *this->m_fields) {
            // Using std::visit and a lambda allows us to do generic things on std::variant
            std::visit(
               [this](auto&& fieldInfo) {
                  fieldInfo.connectFieldChanged(&this->derived(), &Derived::inputFieldModified);
               },
               field
            );
         }
      }
      return;
   }

   //! \brief No-op version
   void doInputFieldModified([[maybe_unused]] QObject const * const signalSender)
   requires (!HasLiveEditItem<editorBaseOptions>) {
      return;
   }

   //! \brief Substantive version
   void doInputFieldModified(QObject const * const signalSender) requires (HasLiveEditItem<editorBaseOptions>) {
      if (this->m_fields && this->m_liveEditItem && signalSender && signalSender->parent() == &this->derived()) {
         bool foundMatch = false;
         for (auto const & field : *this->m_fields) {
            // Using std::visit and a lambda allows us to do generic things on std::variant
            if (std::visit(
               // Lambda returns true if we matched the signal sender to this EditorBaseField, false otherwise
               [this, signalSender](auto&& fieldInfo) {
                  if (signalSender == fieldInfo.editField) {
                     fieldInfo.setPropertyFromEditField(*this->m_liveEditItem);
                     return true;
                  }
                  return false;
               },
               field
            )) {
               foundMatch = true;
               break;
            }
         }

         if (!foundMatch) {
            // If we get here, it's probably a coding error but there's no harm in soldiering on
            qWarning() << Q_FUNC_INFO << "Unrecognised signal sender";
            return;
         }

         this->derived().postInputFieldModified();
      }
      return;
   }

   /**
    * \brief Call this at the end of derived class's constructor (in particular, after the call to \c setupUi).
    *
    *        NOTE: This relies on derived classes having \c public, not the usual \c private, inheritance from the Ui
    *              base class (eg \c Ui::hopEditor in the example above), as otherwise \c pushButton_new etc would be
    *              inaccessible from this function.
    */
   void connectSignalsAndSlots() {
      // Standard editor slot connections
      this->derived().connect(this->derived().pushButton_new   , &QAbstractButton::clicked, &this->derived(), &Derived::clickedNew   );
      this->derived().connect(this->derived().pushButton_save  , &QAbstractButton::clicked, &this->derived(), &Derived::saveAndClose );
      this->derived().connect(this->derived().pushButton_cancel,
                              &QAbstractButton::clicked,
                              &this->derived(),
                              [this]() {
                                 if (this->confirmDiscardUnsavedChanges()) {
                                    this->derived().clearAndClose();
                                 }
                                 return;
                              });
      //
      // For editors with a recipe, pressing Escape or closing the window (both of which end up in QDialog::reject())
      // needs to do the same as clicking Cancel.  Otherwise, a new item that doEditForRecipe created for the recipe
      // (which is already in the database, so that the user can add steps to it) would be left behind, not used by any
      // recipe, if the user did not save it.
      //
      if constexpr (HasRecipe<editorBaseOptions>) {
         this->derived().connect(&this->derived(), &QDialog::rejected, &this->derived(), &Derived::clearAndClose);
      }
      //
      // Keep the window title in step with the name field -- see updateWindowTitle
      //
      if (QLineEdit * const nameEdit = this->nameField()) {
         this->derived().connect(nameEdit, &QLineEdit::textChanged, &this->derived(), [this]() {
            this->updateWindowTitle();
            return;
         });
      }
      //
      // Editors for things that can be shared between recipes and locked have a LockAndShareBar
      //
      if constexpr (HasLockablePropertyBase<NE>) {
         LockAndShareBar * bar = this->derived().lockAndShareBar;
         this->derived().connect(bar, &LockAndShareBar::makeCopyClicked, &this->derived(), [this]() { this->makeCopyForRecipe(); return; });
         this->derived().connect(bar, &LockAndShareBar::lockClicked    , &this->derived(), [this]() { this->lockEditItem     (); return; });
         this->derived().connect(bar, &LockAndShareBar::unlockClicked  , &this->derived(), [this]() { this->unlockEditItem   (); return; });
      } else if constexpr (HasSharingBar<editorBaseOptions>) {
         // Things that can be shared but not locked (Equipment, Style) use the same bar, but without the Lock button
         LockAndShareBar * bar = this->derived().lockAndShareBar;
         bar->setLockable(false);
         this->derived().connect(bar, &LockAndShareBar::makeCopyClicked, &this->derived(), [this]() { this->makeCopyForRecipe(); return; });
      }
      //
      // If the item we are showing gets deleted (eg because the user merged it into another one), close the window.
      // Otherwise, clicking Save would appear to work, but the changes would be made to something the user can't see.
      //
      this->derived().connect(
         &ObjectStoreTyped<NE>::getInstance(),
         &ObjectStoreTyped<NE>::signalObjectDeleted,
         &this->derived(),
         [this]([[maybe_unused]] int const id, std::shared_ptr<QObject> const object) {
            if (this->m_editItem && object.get() == this->m_editItem.get() && this->derived().isVisible()) {
               qInfo() << Q_FUNC_INFO << "Closing editor as" << *this->m_editItem << "was deleted";
               this->derived().clearAndClose();
            }
            return;
         }
      );
      //
      this->connectLiveEditSignalsAndSlots();
      //
      // Note when the user changes something, so we can check with them before throwing their changes away
      //
      if (this->m_fields) {
         for (auto const & field : *this->m_fields) {
            std::visit(
               [this](auto&& fieldInfo) {
                  fieldInfo.connectFieldChanged(&this->derived(), [this]() { this->noteInputFieldModified(); return; });
               },
               field
            );
         }
      }
      return;
   }

   /**
    * \brief Called when any input field is modified.  If it was the user (rather than us) who modified it, then the
    *        editor now has unsaved changes.
    */
   void noteInputFieldModified() {
      if (!this->m_updatingFields && this->m_editItem) {
         this->m_hasUnsavedChanges = true;
      }
      return;
   }

   /**
    * \brief If the user has made changes in the editor that they have not saved, ask them whether it's OK to throw them
    *        away.
    *
    * \return \c true if there are no unsaved changes or the user is happy to discard them; \c false if the user wants
    *         to carry on editing
    */
   bool confirmDiscardUnsavedChanges() {
      if (!this->m_hasUnsavedChanges || !this->derived().isVisible()) {
         return true;
      }
      QMessageBox::StandardButton const answer = QMessageBox::question(
         &this->derived(),
         // Using QCoreApplication::translate with a fixed context means these strings only need translating once,
         // rather than once per editor class.
         QCoreApplication::translate("EditorBase", "Unsaved Changes"),
         QCoreApplication::translate(
            "EditorBase", "You have made changes to %1 \"%2\" that have not been saved.  Discard them?"
         ).arg(
            NE::localisedName(),
            this->m_editItem ? this->m_editItem->name() : QString{}
         ),
         QMessageBox::Discard | QMessageBox::Cancel,
         QMessageBox::Cancel
      );
      if (answer != QMessageBox::Discard) {
         return false;
      }
      this->m_hasUnsavedChanges = false;
      return true;
   }

   /**
    * \brief Derived class calls this from its override of \c QDialog::reject, which is what happens when the user
    *        presses Escape or closes the editor window.  Like the Cancel button, we check before throwing away any
    *        unsaved changes.
    */
   void doReject() {
      if (this->confirmDiscardUnsavedChanges()) {
         this->derived().QDialog::reject();
      }
      return;
   }

   //! \brief No-op version
   void setLiveEditItem() requires (!HasLiveEditItem<editorBaseOptions>) {
      return;
   }

   void setLiveEditItem() requires HasLiveEditItem<editorBaseOptions> {
      if (this->m_editItem) {
         this->m_liveEditItem = std::make_unique<NE>(*this->m_editItem);
      } else {
         this->m_liveEditItem.reset();
      }
      return;
   }

   /**
    * \brief Edit the given Hop, Fermentable, etc.
    *
    *        Calling with no parameter clears the current item.
    */
   void setEditItem(std::shared_ptr<NE> editItem = nullptr) {
      if (this->m_editItem) {
         // See comment below about editors of Ingredient classes
         if constexpr (std::is_base_of<Ingredient, NE>::value) {
            this->derived().disconnect(this->derived().pushButton_addPurchase, nullptr, this->m_editItem.get(), nullptr);
         }

         this->derived().disconnect(this->m_editItem.get(), nullptr, &this->derived(), nullptr);
      }
      this->discardNewItemForRecipeIfNeeded(editItem);
      this->m_editItem = editItem;
      if (this->m_editItem) {
         //
         // Editors of Ingredient classes need to have a QPushButton called pushButton_addPurchase
         //
         if constexpr (std::is_base_of<Ingredient, NE>::value) {
            this->derived().connect(this->derived().pushButton_addPurchase,
                                    &QAbstractButton::clicked,
                                    this->m_editItem.get(),
                                    &NE::newStockPurchase);
         }
         this->derived().connect(this->m_editItem.get(), &NamedEntity::changed, &this->derived(), &Derived::changed);
         this->readFieldsFromEditItem(std::nullopt);
      }

      //
      // Classes such as Mash, Boil, StockPurchaseFermentable, StockPurchaseHop, etc have owned sequences (of MashStep,
      // BoilStep, StockUseFermentable, StockUseHop, etc.  In order to show these owned sequences (eg
      // show MashStep items in the Mash editor etc), the corresponding editor (MashEditor, BoilEditor,
      // StockPurchaseFermentableEditor, StockPurchaseHopEditor, etc) needs to have (via its .ui file) a suitable
      // subclass of EnumeratedItemsWidget (eg MashStepsWidget, BoilStepsWidget, StockUseFermentablesWidget,
      // StockUseHopsWidget, etc) called enumeratedItemsWidget.
      //
      // (It would be neat to detect the existence of the `enumeratedItemsWidget` member variable directly, eg via
      // `constexpr (HAS_MEMBER(Derived, enumeratedItemsWidget))` but I haven't managed to get that to work.)
      //
      if constexpr (std::is_base_of<StepOwner, NE>::value ||
                    std::is_base_of<StockPurchase, NE>::value) {
         this->derived().enumeratedItemsWidget->setOwner(editItem);
      }

      this->setLiveEditItem();

      this->refreshLockAndShare();

      // Comment below about calling this->derived().validateBeforeSave() also applies here
      this->derived().postSetEditItem();
      return;
   }

   /**
    * \brief If we created a new item for the current Recipe (see \c doEditForRecipe) and the user has not saved it, then
    *        delete it (unless it is what we are about to edit).  This is how "Cancel" (and switching to a different
    *        item) undoes the creation of the new item.
    */
   void discardNewItemForRecipeIfNeeded(std::shared_ptr<NE> const & nextEditItem) {
      if (this->m_newItemForRecipe && this->m_newItemForRecipe != nextEditItem) {
         std::shared_ptr<NE> const unsavedItem = this->m_newItemForRecipe;
         this->m_newItemForRecipe.reset();
         qDebug() << Q_FUNC_INFO << "Discarding unsaved new" << NE::staticMetaObject.className() << "#" << unsavedItem->key();
         // We're about to stop showing this item (see setEditItem), so we don't want to react to it being deleted
         if (this->m_editItem == unsavedItem) {
            this->m_editItem.reset();
         }
         // Note that this also deletes any steps the user added while editing
         ObjectStoreWrapper::hardDelete(unsavedItem);
      }
      return;
   }

   //! \brief No-op version
   void refreshLockAndShare() requires (!HasLockablePropertyBase<NE> && !HasSharingBar<editorBaseOptions>) { return; }

   /**
    * \brief For things that can be shared between recipes but not locked (\c Equipment and \c Style), tell the user
    *        which recipes use the item and, if it is shared and we were opened from a recipe, offer to make a copy for
    *        that recipe.  Unlike for lockable things, we never stop the user changing the item: it's common to have,
    *        eg, one equipment profile used by every recipe, including ones that have been brewed (and therefore
    *        locked), and the user needs to be able to update it.  But we do make sure they know what they're changing.
    */
   void refreshLockAndShare() requires (!HasLockablePropertyBase<NE> && HasSharingBar<editorBaseOptions>) {
      LockAndShareBar & bar = *this->derived().lockAndShareBar;
      // A new item that hasn't been saved yet can't be used by any recipe, so there's nothing to say
      if (!this->m_editItem || this->m_editItem->key() <= 0) {
         bar.setVisible(false);
         return;
      }
      bar.setVisible(true);

      Recipe * const currentRecipe = this->recipeForSharing();
      bool const isShared = RecipeUtils::recipesUsing(*this->m_editItem).size() > 1;
      bool const offerCopy = currentRecipe && !currentRecipe->locked() && isShared;
      bar.setState(RecipeUtils::describeSharingAndLocking(*this->m_editItem, currentRecipe), isShared, offerCopy, false);
      return;
   }

   /**
    * \brief For things that can be shared between recipes and locked, update the \c LockAndShareBar and make the fields
    *        read-only if the user cannot change the item.  Called whenever we (re)read the edit item.
    */
   void refreshLockAndShare() requires HasLockablePropertyBase<NE> {
      LockAndShareBar & bar = *this->derived().lockAndShareBar;
      if (!this->m_editItem) {
         bar.setVisible(false);
         this->setFieldsEditable(true);
         return;
      }
      bar.setVisible(true);

      if (this->m_newItemForRecipe == this->m_editItem) {
         // Special case where we created a new item that will be added to the current recipe when the user clicks Save
         bar.setState(
            EditorTranslations::tr("This new %1 will be used by this recipe when you click Save.").arg(Localization::nameForMidSentence(NE::localisedName())),
            false,
            false,
            false
         );
         this->setFieldsEditable(true);
         return;
      }

      Recipe * const currentRecipe = this->currentRecipeIfItUsesEditItem();
      RecipeUtils::LockReason const lockReason = RecipeUtils::lockReason(*this->m_editItem);
      qsizetype const numRecipesUsing = RecipeUtils::recipesUsing(*this->m_editItem).size();
      bool const canChange = (lockReason == RecipeUtils::LockReason::NotLocked);
      bool const isShared = numRecipesUsing > 1;
      //
      // We offer to make a copy for the current recipe if the user can't change the item, or if changing it would
      // affect other recipes.  But there is no point if the current recipe is itself locked, as we cannot change which
      // item it uses.
      //
      bool const offerCopy = currentRecipe && !currentRecipe->locked() && (!canChange || isShared);
      bar.setState(RecipeUtils::describeSharingAndLocking(*this->m_editItem, currentRecipe),
                   !canChange || isShared,
                   offerCopy,
                   this->m_editItem->locked());
      this->setFieldsEditable(canChange);

      //
      // An kept-in-sync mash only makes sense when it is used by a recipe.  If it's no longer used by any recipe (eg
      // because the recipe was deleted or now uses a different mash), turn the flag off.  (Nothing breaks if we leave it
      // on, but it would be confusing if the mash was later used by a different recipe.)
      //
      if constexpr (std::is_same_v<NE, Mash>) {
         if (numRecipesUsing == 0 && canChange && this->m_editItem->keptInSync()) {
            qInfo() <<
               Q_FUNC_INFO << "Turning off keep-in-sync on Mash #" << this->m_editItem->key() << "as it is not used "
               "by any recipe";
            this->m_editItem->setKeptInSync(false);
         }
      }
      return;
   }

   /**
    * \brief Enable or disable all the input fields (and the Save button) according to whether the user can change the
    *        edit item.
    */
   void setFieldsEditable(bool const editable) {
      if (this->m_fields) {
         for (auto const & field : *this->m_fields) {
            std::visit([editable](auto&& fieldInfo) { fieldInfo.editField->setEnabled(editable); return; }, field);
         }
      }
      if constexpr (std::is_base_of<StepOwner, NE>::value) {
         this->derived().enumeratedItemsWidget->setEnabled(editable);
      }
      this->derived().pushButton_save->setEnabled(editable);
      return;
   }

   //! \brief No-op version
   Recipe * currentRecipeIfItUsesEditItem() const requires (!HasRecipe<editorBaseOptions>) { return nullptr; }

   //! \return The current Recipe, if there is one and it uses the edit item; \c nullptr otherwise
   Recipe * currentRecipeIfItUsesEditItem() const requires HasRecipe<editorBaseOptions> {
      if (!this->m_recipeObs || !this->m_editItem) {
         return nullptr;
      }
      // See comment on Recipe::get for why we need template keyword here
      std::shared_ptr<NE> const recipeItem = this->m_recipeObs->template get<NE>();
      if (!recipeItem || recipeItem->key() != this->m_editItem->key()) {
         return nullptr;
      }
      return this->m_recipeObs;
   }

   /**
    * \return The Recipe for which we would offer to make a copy of the edit item (see \c makeCopyForRecipe), ie the
    *         current Recipe if there is one and it uses the edit item; \c nullptr otherwise.  For editors that watch the
    *         current recipe, this is just \c currentRecipeIfItUsesEditItem.  Editors with \c sharingBar get the current
    *         recipe from \c Derived::currentRecipeForSharing (which typically asks \c MainWindow).
    */
   Recipe * recipeForSharing() const {
      if constexpr (HasRecipe<editorBaseOptions>) {
         return this->currentRecipeIfItUsesEditItem();
      } else {
         if (!this->m_editItem) {
            return nullptr;
         }
         Recipe * const recipe = this->derived().currentRecipeForSharing();
         return (recipe && recipe->uses(*this->m_editItem)) ? recipe : nullptr;
      }
   }

   /**
    * \brief Make a copy of the edit item for the current recipe (see \c RecipeUtils::useCopyFor) and switch to editing
    *        the copy.  Any changes the user has made in the editor but not yet saved are kept, so that they will be saved
    *        to the copy when the user clicks Save.
    */
   void makeCopyForRecipe() requires (HasLockablePropertyBase<NE> || HasSharingBar<editorBaseOptions>) {
      Recipe * const recipe = this->recipeForSharing();
      if (!recipe || recipe->locked()) {
         // The button should not have been shown in this case
         qWarning() << Q_FUNC_INFO << "No recipe, or recipe locked";
         return;
      }
      std::shared_ptr<NE> const copy = RecipeUtils::useCopyFor<NE>(*recipe);

      //
      // We don't want to call setEditItem here, as that would re-read all the fields from the copy, throwing away any
      // unsaved changes the user has made in the editor.  So we just do the bits of it that we need.
      //
      this->derived().disconnect(this->m_editItem.get(), nullptr, &this->derived(), nullptr);
      this->m_editItem = copy;
      this->derived().connect(this->m_editItem.get(), &NamedEntity::changed, &this->derived(), &Derived::changed);
      if constexpr (std::is_base_of<StepOwner, NE>::value) {
         this->derived().enumeratedItemsWidget->setOwner(copy);
      }
      this->setLiveEditItem();
      // The copy has a new name, which we do want to show.  (This will also refresh the LockAndShareBar etc.)
      this->readFieldsFromEditItem(*PropertyNames::NamedEntity::name);
      this->showId();
      return;
   }

   void lockEditItem() requires HasLockablePropertyBase<NE> {
      if (!this->m_editItem) {
         return;
      }
      this->m_editItem->setLocked(true);
      // Re-read all the fields so that what's shown matches what's stored, now that the user can no longer save changes
      this->readAllFields();
      return;
   }

   /**
    * \brief Unlocking is deliberately a bit of a hassle, so that it's hard to do by accident.
    */
   void unlockEditItem() requires HasLockablePropertyBase<NE> {
      if (!this->m_editItem) {
         return;
      }
      QString const itemType = Localization::nameForMidSentence(NE::localisedName());
      QMessageBox messageBox{&this->derived()};
      messageBox.setIcon(QMessageBox::Warning);
      messageBox.setWindowTitle(EditorTranslations::tr("Unlock %1?").arg(itemType));
      messageBox.setText(
         EditorTranslations::tr("Are you sure you want to unlock \"%1\"?").arg(this->m_editItem->name())
      );
      messageBox.setInformativeText(
         EditorTranslations::tr("Locking is there to stop this %1 being changed by accident.  If you want to make changes for one "
                "recipe, it is usually better to make a copy for that recipe instead.\n\n%2").arg(
            itemType, RecipeUtils::describeSharingAndLocking(*this->m_editItem, this->currentRecipeIfItUsesEditItem())
         )
      );
      QPushButton * unlockButton = messageBox.addButton(EditorTranslations::tr("Unlock"), QMessageBox::DestructiveRole);
      messageBox.addButton(QMessageBox::Cancel);
      messageBox.setDefaultButton(QMessageBox::Cancel);
      messageBox.exec();
      if (messageBox.clickedButton() != unlockButton) {
         return;
      }
      this->m_editItem->setLocked(false);
      this->readAllFields();
      return;
   }

   /**
    * \brief \c Derived can override this if there is additional processing to do at the end of \c setEditItem
    *
    *        This is used, eg, in \c WaterEditor to set up the \c RadarChart
    */
   void postSetEditItem() {
      return;
   }

   /**
    * \brief Called from \c Derived::changeEvent (see \c EDITOR_COMMON_CODE).  When the user changes language, we
    *        need to update all the text that we set ourselves.  (Qt sends \c QEvent::LanguageChange to every widget, so
    *        child widgets such as \c BtComboBoxEnum and \c LockAndShareBar take care of themselves, but nothing
    *        updates the text that came from the .ui file unless we call \c retranslateUi.)
    *
    *        Note that the generated \c retranslateUi only touches text from the .ui file: labels, buttons, tool tips
    *        etc.  It does not touch the input fields (unless the .ui file mistakenly gives them a default text), so
    *        there is no need to re-read the fields from the edit item, and any unsaved edits the user has made are
    *        kept.
    */
   void doChangeEvent(QEvent const * const event) {
      if (event->type() != QEvent::LanguageChange) {
         return;
      }
      if constexpr (requires (Derived & derived) { derived.retranslateUi(); }) {
         // Derived has its own retranslateUi that will call the generated one
         this->derived().retranslateUi();
      } else {
         this->derived().retranslateUi(&this->derived());
      }
      // The text in the LockAndShareBar comes from us, so we need to regenerate it
      this->refreshLockAndShare();
      return;
   }

   /**
    * \brief We don't want the compiler automatically constructing a shared_ptr for us if we accidentally call
    *        \c setEditItem with, say, a raw pointer, so this template trick ensures it can't.
    */
   template <typename D> void setEditItem(D) = delete;

   static void setFolder(std::shared_ptr<NE> ne, Folder<NE> const * folder) requires HasFolder<NE> {
      ne->setContainedInFolder(folder);
      return;
   }

   static void setFolder([[maybe_unused]] std::shared_ptr<NE> ne, [[maybe_unused]] Folder<NE> const * folder) requires HasNoFolder<NE> {
      return;
   }

   /**
    * \brief Returns the editor's name field, or \c nullptr if it does not have one (eg the stock purchase editors).
    *
    *        NB: Like the \c requires check in \c doChangeEvent, this has to be inside a member function (rather than,
    *            say, a static constexpr member variable), because \c Derived is not yet a complete type when this class
    *            template is instantiated.
    */
   QLineEdit * nameField() {
      if constexpr (requires (Derived & derived) { derived.lineEdit_name; }) {
         return this->derived().lineEdit_name;
      } else {
         return nullptr;
      }
   }

   /**
    * \brief Whether the user has to give the item a name before they can save it.  This is the case for everything that
    *        has a name field, except steps (\c MashStep, \c BoilStep, \c FermentationStep).  For steps, a name (eg
    *        "Protein rest") is a useful label, but it is optional, and does not need to be unique.
    *
    *        For things without a name field (eg \c StockPurchaseHop), the name is not shown in the UI, so we do not ask
    *        the user for one, and \c doSaveAndClose sets a default.
    *
    *        See also comment in \c nameField about why this is a function.
    */
   static constexpr bool nameIsRequired() {
      if constexpr (std::is_base_of_v<EnumeratedItemEditorBase<Derived, NE>, Derived>) {
         return false;
      } else {
         return requires (Derived & derived) { derived.lineEdit_name; };
      }
   }

   /**
    * \brief Called from \c doSaveAndClose.  If the item needs a name (see \c nameIsRequired) but the user has not
    *        given it one (or has blanked it out), tell them and put them in the name field.
    *
    * \return \c true if OK to save, \c false otherwise
    */
   bool validateNameBeforeSave() {
      if constexpr (nameIsRequired()) {
         QLineEdit * const nameEdit = this->nameField();
         if (nameEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(
               &this->derived(),
               EditorTranslations::tr("Name Required"),
               EditorTranslations::tr("Please give this %1 a name before saving.").arg(Localization::nameForMidSentence(NE::localisedName()))
            );
            nameEdit->setFocus();
            return false;
         }
      }
      return true;
   }

   void setEditItemAndShow(std::shared_ptr<NE> ne) {
      this->setEditItem(ne);
      this->derived().show();
      //
      // For a new item (or, conceivably, an existing one without a name), the first thing the user will want to do is
      // give it a name, so we put them in the name field.
      //
      if (QLineEdit * const nameEdit = this->nameField(); nameEdit && ne && ne->name().isEmpty()) {
         nameEdit->setFocus();
      }
      return;
   }

   //! \brief No-op version
   bool replaceNewItemForRecipeIfNeeded([[maybe_unused]] std::shared_ptr<NE> ne)
   requires (!HasRecipe<editorBaseOptions>) {
      return false;
   }

   /**
    * \brief If the user clicks "New" while editing the new item that \c doEditForRecipe created for the current Recipe
    *        (eg because they clicked "Edit this mash" on a recipe without a mash), then they want a new item for that
    *        recipe, just with the name they are about to give it.  So we replace the item we created with the new one,
    *        which will then similarly be added to the recipe when the user clicks Save (or discarded if they click
    *        Cancel).
    *
    *        Otherwise, "New" makes an item that is not used by any recipe (as it always has done), because, if the
    *        recipe already has a mash (say), the user might well want a new mash for something else.  (If they want a
    *        different mash for this recipe, they can choose it on the recipe tab or, if it's shared, use "Make a copy"
    *        on the editor.)
    *
    * \return \c true if we replaced the new item for the recipe (in which case the caller has nothing further to do)
    */
   bool replaceNewItemForRecipeIfNeeded(std::shared_ptr<NE> ne) requires HasRecipe<editorBaseOptions> {
      if (!this->m_newItemForRecipe || this->m_newItemForRecipe != this->m_editItem) {
         return false;
      }
      // As in doEditForRecipe, we need to store the new item straight away, so that the user can add steps to it
      ObjectStoreWrapper::insert(ne);
      qDebug() <<
         Q_FUNC_INFO << "Replacing unsaved new" << NE::staticMetaObject.className() << "#" <<
         this->m_newItemForRecipe->key() << "with #" << ne->key();
      // As in doEditForRecipe, we must call setEditItem (which discards the item we are replacing) _before_ setting
      // m_newItemForRecipe
      this->setEditItemAndShow(ne);
      this->m_newItemForRecipe = ne;
      this->refreshLockAndShare();
      return true;
   }

   /**
    * \brief Create a new Hop, Fermentable, etc.
    *
    *        This is also called from \c TreeView::newNamedEntity.
    *
    *        We used to pop up a separate dialog asking the user for the name of the new item before showing the editor.
    *        This was clunky, and, for things whose name isn't shown in the UI (eg stock purchases), confusing (see
    *        https://github.com/Brewtarget/brewtarget/issues/1207).  Instead, the new item starts with a blank name, and,
    *        where a name is needed, we insist on it when the user clicks Save -- see \c validateNameBeforeSave.
    */
   void newEditItem(Folder<NE> const * folder = nullptr, bool const fromEditor = false) requires (HasFolder<NE>) {
      // NB: We don't ask for a name here -- see function comment above
      auto ne = std::make_shared<NE>();
      this->setFolder(ne, folder);
      if (fromEditor && this->replaceNewItemForRecipeIfNeeded(ne)) {
         return;
      }
      this->setEditItemAndShow(ne);
      return;
   }

   void newEditItem(bool const fromEditor = false) requires (HasNoFolder<NE>) {
      // NB: We don't ask for a name here -- see comment on other overload
      auto ne = std::make_shared<NE>();
      if (fromEditor && this->replaceNewItemForRecipeIfNeeded(ne)) {
         return;
      }
      this->setEditItemAndShow(ne);
      return;
   }

   /**
    * \brief Called when the user clicks the "New" button on the editor itself (as opposed to, eg, "New" on a tree).
    *        Only in this case do we consider replacing the new item for the current recipe -- see
    *        \c replaceNewItemForRecipeIfNeeded.
    */
   void newEditItemFromEditor() {
      if (!this->confirmDiscardUnsavedChanges()) {
         return;
      }
      if constexpr (HasFolder<NE>) {
         this->newEditItem(nullptr, true);
      } else {
         this->newEditItem(true);
      }
      return;
   }

   /**
    * \brief Subclass should override this if it needs to validate the form before saving happens.
    *
    * \return \c true if validation succeeded, \c false if it did not (and save should therefore be aborted)
    */
   bool validateBeforeSave() {
      return true;
   }

   void updateStepOwnerIfNeeded() {
      if constexpr (std::is_base_of<EnumeratedItemEditorBase<Derived, NE>, Derived>::value) {
         if (this->m_editItem->ownerId() > 0) {
            // If the step already has an owner, then there is nothing to do here (and trying to re-add it to its
            // existing owner would be harmful.
            return;
         }

         // The member function we're calling is in EnumeratedItemEditorBase, so we have to access it via Derived (which
         // inherits from that, whereas EditorBase does not).
         this->derived().addToOwner(this->m_editItem);
      }
      return;
   }

   /**
    * \brief Subclass should call this from its \c save slot
    */
   void doSaveAndClose() {
      if (!this->m_editItem) {
         this->derived().setVisible(false);
         return;
      }
      // Note that we have to call this->derived().validateBeforeSave(), not just this->validateBeforeSave(), in order
      // to allow the derived class to override validateBeforeSave().  But, because of the magic of the CRTP, there is
      // no need to make validateBeforeSave() virtual.
      if (!this->validateNameBeforeSave() || !this->derived().validateBeforeSave()) {
         return;
      }

      this->m_hasUnsavedChanges = false;
      this->writeNormalFieldsToEditItem();
      if (this->m_editItem->key() < 0) {
         ObjectStoreWrapper::insert(this->m_editItem);
      }
      this->writeLateFieldsToEditItem();
      this->updateStepOwnerIfNeeded();
      this->attachNewItemToRecipeIfNeeded();

      //
      // On the whole, it's best for NamedEntity subclass objects to have a name.  Where the name matters, we will
      // already have insisted on one in validateNameBeforeSave above.  Otherwise (eg for steps, or for stock purchases,
      // where the name is not shown), if no name has been specified, or it has been deleted, let's set a default one.  If
      // the user doesn't like it s/he can open the editor again and change it (where there is a name field).
      //
      if (this->m_editItem->name().trimmed().isEmpty()) {
         if constexpr (std::is_base_of_v<EnumeratedItemEditorBase<Derived, NE>, Derived>) {
            //
            // For a step, the most useful default is its position in the mash/boil/fermentation -- eg "Step 2" -- which
            // matches what we show elsewhere for steps without names (eg see namesOfSteps in RecipeAddition.cpp).
            // Step names do not need to be unique.  (By this point, updateStepOwnerIfNeeded will have added a new step
            // to its owner, so it will have a sequence number.)
            //
            this->m_editItem->setName(EditorTranslations::tr("Step %1").arg(this->m_editItem->sequenceNumber()));
         } else {
            this->m_editItem->setName(EditorTranslations::tr("%1 #%2").arg(NE::localisedName()).arg(this->m_editItem->key()));
         }
      }

      this->derived().setVisible(false);
      return;
   }

   /**
    * \brief Subclass should call this from its \c clearAndClose slot
    */
   void doClearAndClose() {
      this->m_hasUnsavedChanges = false;
      this->setEditItem();
      this->derived().setVisible(false); // Hide the window.
      return;
   }

   /**
    * \brief Put the name of the item being edited in the window title -- eg "Edit Fermentable 'Pale Malt'".  (We used to
    *        put the name in the first tab of some editors, but this did not work well for long names.)
    *
    *        For editors with a name field, we use what is in the field, so that the title updates as the user types.
    *        (See connection in \c connectSignalsAndSlots.)  Editors without a name field (eg the stock purchase editors)
    *        set their own window titles.
    */
   void updateWindowTitle() {
      QLineEdit const * const nameEdit = this->nameField();
      if (!nameEdit) {
         return;
      }
      QString const name = nameEdit->text().trimmed();
      bool const isNew = !this->m_editItem || this->m_editItem->key() < 0;
      QString title;
      if (name.isEmpty()) {
         title = isNew ? EditorTranslations::tr("New %1" ).arg(NE::localisedName()) :
                         EditorTranslations::tr("Edit %1").arg(NE::localisedName());
      } else {
         title = isNew ? EditorTranslations::tr("New %1 '%2'" ).arg(NE::localisedName(), name) :
                         EditorTranslations::tr("Edit %1 '%2'").arg(NE::localisedName(), name);
      }
      this->derived().setWindowTitle(title);
      return;
   }

   //! \brief No-op version
   void showId() requires (!HasIdDisplay<editorBaseOptions>) { return; }
   //! \brief Substantive version
   void showId() requires (HasIdDisplay<editorBaseOptions>) {
      // This label does not have an input field; it just shows the ID of the item
      this->derived().label_id_value->setText(QString::number(this->m_editItem->key()));
      return;
   }

   void showNumRecipesUsing() {
      if constexpr (HasNumRecipesUsing<editorBaseOptions>) {
         this->derived().label_numRecipesUsing->setText(Recipe::usedInRecipes(*this->m_editItem));
      }
      return;
   }

   //! Derived classes can override this for any extra behaviour
   void postReadFieldsFromEditItem([[maybe_unused]] std::optional<QString> propName) { return; }

   /**
    * \brief (Re)read either one field (if \c propName specified) or all (if it is \c std::nullopt) into the UI from the
    *        model item.
    */
   void readFieldsFromEditItem(std::optional<QString> propName) {
      // Changes we make to the input fields here are not changes by the user
      QScopedValueRollback<bool> const updatingFields{this->m_updatingFields, true};
      if (!propName) {
         // We are (re)reading everything, so the fields now match the edit item
         this->m_hasUnsavedChanges = false;
      }
      if (this->m_editItem && this->m_fields) {
         bool matched = false;
         for (auto const & field : *this->m_fields) {
            if (std::visit(
               //
               // This lambda returns true if we should stop subsequent loop processing, or false if we should carry on
               // looking at subsequent fields.  Because the code inside the lambda cannot directly break out of the
               // for loop, we have to return this boolean to tell the calling code whether to break out.
               //
               [this, &propName, &matched](auto&& fieldInfo) {
                  //
                  // The update rule is simple -- we either update all fields (because no property name is supplied) or
                  // only the field(s) for the supplied property name.  NOTE that this will not work with fields that
                  // have non-trivial property paths -- for the moment we are assuming those are read-only.
                  //
                  // In most cases, there will only be one field per property name.  However, we also have to handle the
                  // case where we have a combo-box that is controlling the physical quantity for another field (eg
                  // whether an input field is mass or volume).  By convention, where there is more than one field for a
                  // property name, the records must be adjacent in the m_fields vector.  This makes our "break"
                  // criteria relatively simple:
                  //    - We have a property name
                  //    - We already matched it at least once
                  //    - The current field does not match
                  //
                  if (!propName || *propName == fieldInfo.propertyPath.asXPath()) {
                     // Normally leave this log statement commented out as it generates too many lines in the log file
//                     qDebug() <<
//                        Q_FUNC_INFO << "Reading" << fieldInfo.property << "as" <<
//                        this->m_editItem->property(*fieldInfo.property);
                     fieldInfo.setEditFieldFromProperty(*this->m_editItem);
                     if (propName) {
                        matched = true;
                     }
                  } else if (!propName && matched) {
                     return true;
                  }
                  return false;
               },
               field
            )) {
               break;
            }
         }
      }
      // The ID is not going to change unless we're reading in all fields
      if (!propName) {
         this->showId();
      }
      this->showNumRecipesUsing();
      // If the name has changed, the window title will have been updated via the name field (see
      // connectSignalsAndSlots), but, if we're re-reading everything, the item might have gone from new to saved.
      if (!propName) {
         this->updateWindowTitle();
      }
      this->refreshLockAndShare();
      // Note the need for derived() here to allow Derived to override
      this->derived().postReadFieldsFromEditItem(propName);
      return;
   }

   //! No-op version
   bool handleChangeFromRecipe([[maybe_unused]] QObject * sender) requires (!HasRecipe<editorBaseOptions>) {
      return false;
   }
   //! Substantive version
   bool handleChangeFromRecipe(QObject * sender) requires (HasRecipe<editorBaseOptions>) {
      if (this->m_recipeObs && sender == static_cast<QObject *>(this->m_recipeObs)) {
         this->readAllFields();
         return true;
      }
      return false;
   }
   /**
    * \brief Subclass should call this from its \c changed slot
    *
    *        Note that \c QObject::sender has \c protected access specifier, so we can't call it from here, not even
    *        via the derived class pointer.  Therefore, we have derived class call it and pass us the result.
    */
   void doChanged(QObject * sender, QMetaProperty prop, [[maybe_unused]] QVariant val) {
      if (this->handleChangeFromRecipe(sender)) {
         return;
      }
      if (this->m_editItem && sender == this->m_editItem.get()) {
         this->readFieldsFromEditItem(prop.name());
      }
      return;
   }

   void doClearFields() {
      QScopedValueRollback<bool> const updatingFields{this->m_updatingFields, true};
      this->m_hasUnsavedChanges = false;
      if (this->m_fields) {
         for (auto const & field : *this->m_fields) {
            std::visit(
               [](auto&& fieldInfo) {
                  fieldInfo.clearEditField();
               },
               field
            );
         }
      }
      return;
   }

   void readAllFields() {
      if (this->m_editItem) {
         this->readFieldsFromEditItem(std::nullopt);
      } else {
         this->doClearFields();
      }
      return;
   }

   void writeFields(WhenToWriteField const normalOrLate) {
      if (this->m_editItem && this->m_fields) {
         for (auto const & field : *this->m_fields) {
            std::visit(
               [this, normalOrLate](auto&& fieldInfo) {
                  // Normally leave this debug statement commented out as it generates too much logging
//                  qDebug() <<
//                     Q_FUNC_INFO << "Field:" << fieldInfo.labelName << ", property:" << *fieldInfo.property <<
//                     ", hasControlledField:" << fieldInfo.hasControlledField << ", whenToWrite:" <<
//                     fieldInfo.whenToWrite << ", value:" << fieldInfo.getFieldValue();
                  if (normalOrLate == fieldInfo.whenToWrite) {
                     fieldInfo.setPropertyFromEditField(*this->m_editItem);
                  }
               },
               field
            );
         }
      }
      return;

   }

   //! Derived classes can override this for any extra behaviour
   void postWriteNormalFieldsToEditItem() { return; }

   //! Write most fields from the editor GUI fields into the object being edited
   void writeNormalFieldsToEditItem() {
      this->writeFields(WhenToWriteField::Normal);
      // Note the need for derived() here to allow Derived to override
      this->derived().postWriteNormalFieldsToEditItem();
      return;
   }

   //! Derived classes can override this for any extra behaviour
   void postWriteLateFieldsToEditItem() { return; }

   //! Write any fields that must wait until the object definitely exists in the DB
   void writeLateFieldsToEditItem() {
      this->writeFields(WhenToWriteField::Late);
      // Note the need for derived() here to allow Derived to override
      this->derived().postWriteLateFieldsToEditItem();
      return;
   }

   //! \brief No-op version
   void attachNewItemToRecipeIfNeeded() requires (!HasRecipe<editorBaseOptions>) { return; }

   //! \brief If we are saving a new item that we created for the current Recipe (see \c doEditForRecipe), add it to the
   //!        Recipe
   void attachNewItemToRecipeIfNeeded() requires HasRecipe<editorBaseOptions> {
      if (this->m_newItemForRecipe && this->m_newItemForRecipe == this->m_editItem) {
         this->m_newItemForRecipe.reset();
         if (this->m_recipeObs) {
            this->m_recipeObs->template set<NE>(this->m_editItem);
         }
      }
      return;
   }

   /**
    * \brief Show the editor for the current Recipe's \c NE (eg its \c Mash).  If the Recipe does not have one, we
    *        create a new one for the user to edit, which will be added to the Recipe when the user clicks Save (or
    *        discarded if they click Cancel).  This is what the user expects when they click, eg, "Edit this mash" on a
    *        recipe that does not yet have one.
    *
    *        (We have to store the new item in the database straight away, rather than when the user clicks Save, so
    *        that the user can add steps to it in the editor.)
    */
   void doEditForRecipe(Recipe * recipe) requires HasRecipe<editorBaseOptions> {
      this->setRecipe(recipe);
      // See comment on Recipe::get for why we need template keyword here
      std::shared_ptr<NE> item = recipe ? recipe->template get<NE>() : nullptr;
      if (!item && recipe) {
         if (recipe->locked()) {
            QMessageBox::information(
               &this->derived(),
               EditorTranslations::tr("Recipe is locked"),
               EditorTranslations::tr("This recipe is locked, so you cannot add a %1 to it.").arg(Localization::nameForMidSentence(NE::localisedName()))
            );
            return;
         }
         item = std::make_shared<NE>(EditorTranslations::tr("%1 for %2").arg(NE::localisedName(), recipe->name()));
         ObjectStoreWrapper::insert(item);
         qDebug() << Q_FUNC_INFO << "Created new" << NE::staticMetaObject.className() << "#" << item->key() << "for Recipe #" << recipe->key();
         // Note that we must call setEditItem _before_ setting m_newItemForRecipe, otherwise setEditItem would think a
         // previous unsaved item was being discarded!
         this->setEditItem(item);
         this->m_newItemForRecipe = item;
         this->refreshLockAndShare();
      } else {
         this->setEditItem(item);
      }
      this->doShowEditor();
      return;
   }

   void setRecipe(Recipe * recipe) requires HasRecipe<editorBaseOptions> {
      this->m_recipeObs = recipe;
      // TBD: We could automatically set the edit item as follows:
//   if (this->m_recipeObs) {
//      this->m_editItem = this->m_recipeObs->get<NE>()
//   }
      return;
   }

   //! \brief Show the editor and re-read the edit item.  Used for editors with Recipe.
   void doShowEditor() {
      this->readAllFields();
      this->derived().setVisible(true);
      return;
   }

   //! \brief Close (hide) the editor without saving anything.  Used for editors with Recipe.
   void doCloseEditor() {
      this->derived().setVisible(false);
      return;
   }

protected:
   //! Set when the user changes an input field; cleared when we (re)read all the fields from the edit item or save
   bool m_hasUnsavedChanges = false;
   //! Set while we are writing to the input fields ourselves, so we don't mistake that for the user changing them
   bool m_updatingFields = false;

   /**
    * \brief Optionally an editor can have a "name" to add some context.  Eg for the Water editor, the water chemistry
    *        dialog allows you to have two of them open at once -- one "Base" and one "Target".
    */
   QString const m_editorName;

   /**
    * \brief Info about fields in this editor
    */
   std::unique_ptr<std::vector<EditorBaseFieldVariant>> m_fields;

   /**
    * \brief This is the \c NamedEntity subclass object we are creating or editing.  We are also "observing" it in the
    *        sense that, if any other part of the code changes its data, we'll get a signal so we can update our
    *        display.  Historically therefore this member variable was called \c obsHop, \c obsFermentable, etc in each
    *        of the editor classes.
    */
   std::shared_ptr<NE> m_editItem;

   /**
    * \brief See \c doEditForRecipe.  If this is set, it is the same as \c m_editItem, and is an item we created for
    *        \c m_recipeObs, which will be added to it when the user clicks Save, or deleted if not.
    */
   std::shared_ptr<NE> m_newItemForRecipe = nullptr;

   /**
    * \brief Optionally, an editor can create a temporary copy of \c m_editItem to which to apply edits immediately.
    *        This is useful if we want to be able to show calculated values or if (as in the case of \c WaterEditor) we
    *        want to use a copy object to as input to a chart or graph showing live edits.  This object is discarded
    *        when the user clicks Save or Cancel.  (In the former case, the form values are applied to \c m_editItem; in
    *        the latter they are not.
    *
    *        There are various tricks where we could make the existence or type of this member variable depend on the
    *        LEI template parameter (see https://brevzin.github.io/c++/2021/11/21/conditional-members/) but it's
    *        currently a bit complicated, and should become easier with future reflection features.  So, for now, we
    *        we don't worry about the overhead of unnecessarily having this member when LEI is LiveEditItem::Disabled.
    */
   std::unique_ptr<NE> m_liveEditItem;

   /**
    * \brief The \c Recipe, if any, that we are "observing".
    */
   Recipe * m_recipeObs = nullptr;
};

/**
 * \brief Derived classes should include this in their header file, right after Q_OBJECT
 *
 *        Note we have to be careful about comment formats in macro definitions
 */
#define EDITOR_COMMON_DECL(NeName, Options)                                          \
   /* This allows EditorBase to call protected and private members of Derived */     \
   friend class EditorBase<NeName##Editor, NeName, Options>;                         \
                                                                                     \
   public:                                                                           \
      NeName##Editor(QWidget * parent = nullptr, QString const editorName = "");     \
      virtual ~NeName##Editor();                                                     \
                                                                                     \
      void readFieldsFromEditItem(std::optional<QString> propName);                  \
                                                                                     \
   protected:                                                                        \
      virtual void changeEvent(QEvent * event) override;                             \
                                                                                     \
   public slots:                                                                     \
      /* Escape or closing the window -- checks for unsaved changes */               \
      void reject() override;                                                        \
                                                                                     \
   public slots:                                                                     \
      /* Standard editor slots */                                                    \
      void saveAndClose();                                                           \
      void clearAndClose();                                                          \
      void changed(QMetaProperty, QVariant);                                         \
      void clickedNew();                                                             \
      void inputFieldModified();                                                     \
      /* Additional standard slots for editors with recipe */                        \
      void showEditor();                                                             \
      void closeEditor();                                                            \

/**
 * \brief Derived classes should include this in their implementation file
 */
#define EDITOR_COMMON_CODE(NeName) \
   void NeName##Editor::saveAndClose() { this->doSaveAndClose(); return; }                                                \
   void NeName##Editor::clearAndClose() { this->doClearAndClose(); return; }                                              \
   void NeName##Editor::changed(QMetaProperty prop, QVariant val) { this->doChanged(this->sender(), prop, val); return; } \
   void NeName##Editor::clickedNew() { this->newEditItemFromEditor(); return; }                                           \
   void NeName##Editor::inputFieldModified() { this->doInputFieldModified(this->sender()); return; };                     \
   void NeName##Editor::showEditor() { this->doShowEditor(); }                                                            \
   void NeName##Editor::closeEditor() { this->doCloseEditor(); }                                                          \
   void NeName##Editor::changeEvent(QEvent * event) { this->doChangeEvent(event); this->QDialog::changeEvent(event); }   \
   void NeName##Editor::reject() { this->doReject(); return; }                                                            \

#endif