/*======================================================================================================================
 * trees/TreeViewBase.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Samuel Östling <MrOstling@gmail.com>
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
#ifndef TREES_TREEVIEWBASE_H
#define TREES_TREEVIEWBASE_H
#pragma once

#include <QCoreApplication>
#include <QDebug>
#include <QEvent>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QModelIndex>
#include <QItemSelection>
#include <QString>
#include <QStringList>
#include <QWidget>

#include "model/Folder.h"
#include "model/LockablePropertyBase.h" // For IsLockable
#include "model/RecipeUtils.h"
#include "model/StockPurchase.h"
#include "utils/CuriouslyRecurringTemplateBase.h"
#include "utils/WindowDistributor.h"
#include "StockWindow.h"
#include "trees/NamedEntityTreeSortFilterProxyModel.h"
#include "widgets/CommonContextMenus.h"

/**
 * \brief CRTP base for \c TreeView subclasses.  See comment on \c TreeView class for more info.
 *
 * \param Derived - The derived class
 * \param NeTreeModel - The corresponding sub-class of \c TreeModel and \c TreeModelBase (eg \c RecipeTreeModel)
 * \param NeTreeSortFilterProxyModel - The corresponding sub-class of \c QSortFilterProxyModel and
 *                                 \c TreeSortFilterProxyModelBase (eg \c RecipeTreeSortFilterProxyModel)
 * \param NeEditor - The corresponding subclass of \c EditorBase for creating/editing \c NE item, \b unless \c NE is
 *                   \c Recipe (for which no separate editor exists), in which case this type should be \c MainWindow.
 * \param NE - The primary \c NamedEntity subclass (besides \c Folder) shown in this tree (eg \c Recipe for
 *             \c RecipeTreeView)
 * \param SNE - The optional secondary \c NamedEntity subclass shown in this tree (eg \c BrewLog for
 *               \c RecipeTreeView, or \c MashStep for \c MashTreeView).  This class must have:
 *                 • an \c owner() member function that does the obvious thing (eg \c BrewLog::owner() returns a
 *                   \c Recipe; \c MashStep::owner returns a \c Mash);
 *                 • a static \c ownedBy() member function that returns all the \c BrewLog objects owned by a given
 *                   \c Recipe or all the \c MashStep objects owned by a given \c Mash, etc.
 */
// See "IMPORTANT NOTE ABOUT TRANSLATABLE STRINGS" in utils/CuriouslyRecurringTemplateBase.h
class TreeViewTranslations { Q_DECLARE_TR_FUNCTIONS(TreeViewTranslations) };
template<class Derived> class TreeViewPhantom;
template<class Derived,
         class NeTreeModel,
         class NeTreeSortFilterProxyModel,
         class NeEditor,
         class NE,
         typename SNE = void>
class TreeViewBase : public CuriouslyRecurringTemplateBase<TreeViewPhantom, Derived> {
   friend Derived;
private:
   /**
    * \brief Constructor
    *
    *        Note that we pass nullptr as parent to m_model and m_treeSortFilterProxy constructors because they are
    *        value members of this class, and we do not want them put in the QObject tree (which would try to call their
    *        destructors when parent is destroyed).
    */
   TreeViewBase() :
      m_model          {nullptr},
      m_treeSortFilterProxy{nullptr},
      m_contextMenus   {this->derived()} {
      this->m_treeSortFilterProxy.setSourceModel(&this->m_model);
      this->m_treeSortFilterProxy.setDynamicSortFilter(false);
      this->m_treeSortFilterProxy.setRecursiveFilteringEnabled(true);
      // Column numbers start from 0.  First one is the name.
      this->m_treeSortFilterProxy.setFilterKeyColumn(0);
      this->derived().setModel(&this->m_treeSortFilterProxy);
      this->derived().connect(&this->m_model, &NeTreeModel::expandFolder, &this->derived(), &Derived::expandFolder);

      //
      // See also TreeView::TreeView for some QTreeView settings
      //
      this->derived().setAllColumnsShowFocus(true);
      this->derived().setContextMenuPolicy(Qt::CustomContextMenu);
      this->derived().setExpanded(this->derived().getRootIndex(), true);
      this->derived().setSortingEnabled(true);
      this->derived().sortByColumn(0, Qt::AscendingOrder);
      this->derived().resizeColumnToContents(0);

      return;
   }

public:
   ~TreeViewBase() = default;

   /**
    * \brief Initialise all the things that TBD cannot be done in the constructor
    */
   void init(NeEditor & editor) {
      this->m_editor = &editor;

      this->derived().connect(&this->derived(), &QAbstractItemView::doubleClicked   , &this->derived(), &Derived::activated  );

      return;
   }

protected:
   TreeModel & doTreeModel() {
      return this->m_model;
   }

   TreeNode * doTreeNode(QModelIndex const & viewIndex) const {
      QModelIndex const modelIndex = this->m_treeSortFilterProxy.mapToSource(viewIndex);
      return this->m_model.treeNode(modelIndex);
   }

   void doActivated(QModelIndex const & viewIndex) {
      TreeNode const * node = this->m_model.treeNode(this->m_treeSortFilterProxy.mapToSource(viewIndex));
      if (!node) {
         qWarning() << Q_FUNC_INFO << "No node at viewIndex" << viewIndex;
         return;
      }

      auto const nodeType = node->classifier();

      if (nodeType == TreeNodeClassifier::Folder) {
         // default behavior is fine, but no warning
         qDebug() << Q_FUNC_INFO << "Folder";
         return;
      }

      if (nodeType == TreeNodeClassifier::Root) {
         qDebug() << Q_FUNC_INFO << "Root";
         return;
      }

      if constexpr (std::same_as<NE, Recipe>) {
         //
         // Recipe trees can hold Recipes and BrewLogs
         //
         if (nodeType == TreeNodeClassifier::PrimaryItem) {
            auto recipe = this->getItem<Recipe>(viewIndex);
            this->m_editor->setRecipe(recipe.get());
            this->derived().setCurrentIndex(viewIndex);
         } else {
            Q_ASSERT(nodeType == TreeNodeClassifier::SecondaryItem);
            this->m_editor->setBrewLogByIndex(viewIndex);
         }
      } else {
         if (auto item = this->getItem<NE>(viewIndex)) {
            this->m_editor->setEditItem(item);
            this->m_editor->show();
         }
      }
      return;
   }

   void doContextMenu(QPoint const & point) {
      QModelIndex selectedViewIndex = this->derived().indexAt(point);
      //
      // We show the context menu even if nothing "valid" is under the cursor, as user may want to create a root-level
      // folder, or import from a file.
      //
      // Note that the CommonContextMenuHelper::Selected struct holds enough info for us to work out what to show in the
      // context menu but not necessarily all the info needed to perform every possible action on that menu.  (Eg, to
      // export things, we need a list of each selected primary item.  We don't pass that in at this stage because it's
      // not needed just to show the context menu.)
      //
      CommonContextMenuHelper::Selected<NE, SNE> selected = this->getNumbersSelected();
      if (selectedViewIndex.isValid()) {
         TreeNode * selectedNode = this->doTreeNode(selectedViewIndex);
         if (selectedNode->classifier() == TreeNodeClassifier::PrimaryItem) {
            auto const & primaryNode = static_cast<TreeItemNode<NE> &>(*selectedNode);
            auto primaryItem = primaryNode.underlyingItem();
            QModelIndex translated = this->m_treeSortFilterProxy.mapToSource(selectedViewIndex);
            selected.firstPrimary = primaryItem;
            if constexpr (std::is_same_v<NE, Recipe>) {
               selected.fpAncestorsVisible = (primaryItem->hasAncestors() && this->m_model.showChild(translated));
            }
         } else if (selectedNode->classifier() == TreeNodeClassifier::SecondaryItem) {
            if constexpr (!IsVoid<SNE>) {
               auto const & secondaryNode = static_cast<TreeItemNode<SNE> &>(*selectedNode);
               auto secondaryItem = secondaryNode.underlyingItem();
               selected.firstSecondary = secondaryItem;
            }
         } else {
            selected.firstPrimary = this->getFirstSelectedPrimary();
         }
      } else {
         //
         // If you click outside the tree, when something is selected, we won't have something under the cursor.  In
         // that event, we'll assume you don't want to do anything with any selected items.
         //
//         this->derived().clearSelection();
         selected = {};
      }

      this->m_contextMenus.showContextMenu(this->derived().mapToGlobal(point), selected);

      return;
   }

   /**
    * \brief Called from \c Derived::changeEvent.  On \c QEvent::LanguageChange, update the text of the context menus,
    *        which are built once, when we are constructed.
    *
    *        (The tree's items and headers get their text from the model each time they are drawn, and Qt redraws every
    *        widget when the language changes, so we don't need to do anything for them.)
    */
   void doChangeEvent(QEvent const * const event) {
      if (event->type() == QEvent::LanguageChange) {
         this->m_contextMenus.retranslateUi();
      }
      return;
   }

public:
   template<class T>
   std::shared_ptr<T> getItem(QModelIndex const & viewIndex) const {
      if (!viewIndex.isValid()) {
         return nullptr;
      }
      TreeNode * treeNode = this->doTreeNode(viewIndex);
      auto const nodeType = treeNode->classifier();
      // Should be impossible for treeNode to be root, as otherwise viewIdex above would be invalid
      Q_ASSERT(nodeType != TreeNodeClassifier::Root);
      if (nodeType == TreeNodeClassifier::Folder) {
         return nullptr;
      }
      if constexpr (std::same_as<NE, T>) {
         if (nodeType != TreeNodeClassifier::PrimaryItem) {
            return nullptr;
         }
         TreeItemNode<NE> const & primaryTreeNode = static_cast<TreeItemNode<NE> &>(*treeNode);
         return primaryTreeNode.underlyingItem();
      } else if constexpr (!IsVoid<SNE>) {
         static_assert(std::same_as<SNE, T>);
         if (nodeType != TreeNodeClassifier::SecondaryItem) {
            return nullptr;
         }
         TreeItemNode<SNE> const & primaryTreeNode = static_cast<TreeItemNode<SNE> &>(*treeNode);
         return primaryTreeNode.underlyingItem();
      }
   }


   QModelIndex indexOfNode(TreeNode * node) const {
      return this->m_treeSortFilterProxy.mapFromSource(this->m_model.indexOfNode(node));
   }

   QModelIndex parentIndex(QModelIndex const & viewIndex) {
      if (!viewIndex.isValid()) {
         return QModelIndex();
      }
      QModelIndex const modelIndex = this->m_treeSortFilterProxy.mapToSource(viewIndex);
      if (modelIndex.isValid()) {
         qDebug() << Q_FUNC_INFO << "modelIndex:" << modelIndex;
         return this->m_treeSortFilterProxy.mapFromSource(this->m_model.parent(modelIndex));
      }

      return QModelIndex();
   }

   QModelIndex getRootIndex() {
      return this->m_treeSortFilterProxy.mapFromSource(this->m_model.getRootIndex());
   }

   QModelIndex findElement(NE const * ne) {
      qDebug() << Q_FUNC_INFO << *ne;
      return this->m_treeSortFilterProxy.mapFromSource(this->m_model.findElement(ne));
   }

   //
   // See comment on TreeModelBase::findElement for why we cannot just use `SNE const &` as the parameter type
   //
   QModelIndex findElement(SNE const * sne) requires (!IsVoid<SNE>) {
      qDebug() << Q_FUNC_INFO << *sne;
      return this->m_treeSortFilterProxy.mapFromSource(this->m_model.findElement(sne));
   }

   /**
    * \brief Ask the user for a new name for an item we are about to copy
    *
    * \return The new name for the copy, or empty string if this item is to be skipped or \c std::nullopt to abort
    *         copying all selected items.
    */
   std::optional<QString> askCopyConfirmation(QString currentItemName) {
      QInputDialog copyConfirmationDialog;

      // Gotta build this hard, so we can say "cancel all"
      copyConfirmationDialog.setWindowTitle(TreeViewTranslations::tr("Copy %1").arg(NE::localisedName().toStdString().c_str()));
      copyConfirmationDialog.setLabelText(TreeViewTranslations::tr("Enter a unique name for the copy of %1.").arg(currentItemName));
      copyConfirmationDialog.setToolTip(TreeViewTranslations::tr("An empty name will skip copying this %1.").arg(NE::localisedName().toStdString().c_str()));
      copyConfirmationDialog.setCancelButtonText(TreeViewTranslations::tr("Cancel All"));

      if (copyConfirmationDialog.exec() == QDialog::Accepted) {
         return copyConfirmationDialog.textValue();
      }

      return std::nullopt;
   }

   void doSetSelected(QModelIndex const & viewIndex) {
      if (!viewIndex.isValid()) {
         return;
      }
      qDebug() << Q_FUNC_INFO << "New selected index:" << viewIndex;
      //
      // Note that it is important to set the QItemSelectionModel::Rows flag as well, rather than just
      // QItemSelectionModel::Select on its own, otherwise only the cell will be selected, and not the entire row.
      // If the entire row is not selected, then (a) the selection will look a bit odd and (b) the row won't be
      // included in this->derived().selectionModel()->selectedRows(), which will break other things.
      //
      // We clear any existing selection, so that this item is the only one selected.  Otherwise, eg, creating a new
      // recipe while another recipe was selected in the tree would leave both selected, and actions that work on the
      // selected recipe (eg Brew It!) would act on whichever of them came first, which might not be the one being shown.
      //
      this->derived().selectionModel()->select(viewIndex,
                                               QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
      TreeNode const * treeNode = this->doTreeNode(viewIndex);
      if (QModelIndex parentIndex = this->parentIndex(viewIndex);
          treeNode->classifier() == TreeNodeClassifier::Folder && !this->derived().isExpanded(parentIndex)) {
         this->derived().setExpanded(parentIndex, true);
      }
      this->derived().scrollTo(viewIndex, QAbstractItemView::PositionAtCenter);
      return;
   }

   /**
    * \brief Return indexes of all selected items.
    *
    *        According to https://runebook.dev/en/docs/qt/qitemselectionmodel/selectedRows, calling
    *        QItemSelectionModel::selectedRows() doesn't necessarily give you each and every selected row.  Moreover,
    *        we observe that it can sometimes give you a row that isn't selected but isn't invalid either (eg when you
    *        click outside the tree).
    *
    *        QItemSelectionModel::selection() is more reliable.  It gives a list of ranges, for each of which we can
    *        loop through to get selected items.
    *
    *        We still need to deal with the case that, if the user clicked outside the tree (but still in the tree's
    *        viewport), you get an invalid QModelIndex instead of nothing selected, but it does seem to be consistently
    *        invalid in that instance, so we can filter it out.
    *
    * @return
    */
   QModelIndexList getSelectedModelIndexes() const {
      QModelIndexList selectedModelIndexes;
      for (QItemSelectionRange const & range : this->derived().selectionModel()->selection()) {
         for (int row = range.top(); row <= range.bottom(); ++row) {
            if (QModelIndex const viewIndex = range.model()->index(row, 0, range.parent());
                viewIndex.isValid()) {
               if (QModelIndex const modelIndex = this->m_treeSortFilterProxy.mapToSource(viewIndex);
                   modelIndex.isValid()) {
                  qDebug() << Q_FUNC_INFO << "¥¥¥ modelIndex" << modelIndex << "is selected";
                  selectedModelIndexes.append(modelIndex);
               }
            }
         }
      }

      return selectedModelIndexes;
   }

   /**
    * \brief Returns a (possibly empty) list of all the selected Primary items
    */
   QList<std::shared_ptr<NE>> getMultipleSelectedPrimary() const {
      QList<std::shared_ptr<NE>> selectedItems;
      for (QModelIndex const & modelIndex : this->getSelectedModelIndexes()) {
         TreeNode * treeNode = this->m_model.treeNode(modelIndex);
         // Normally leave this commented out unless we're specifically debugging issues with tree selections
//         qDebug() << Q_FUNC_INFO << *treeNode << "is selected";
         if (treeNode->classifier() == TreeNodeClassifier::PrimaryItem) {
            TreeItemNode<NE> const & primaryTreeNode = static_cast<TreeItemNode<NE> &>(*treeNode);
            selectedItems.append(primaryTreeNode.underlyingItem());
         }
      }

      return selectedItems;
   }

   /**
    * \brief Returns the first (if any) selected Primary item
    */
   std::shared_ptr<NE> getFirstSelectedPrimary() const {
      for (QModelIndex const & modelIndex : this->getSelectedModelIndexes()) {
         if (TreeNode * treeNode = this->m_model.treeNode(modelIndex);
             treeNode->classifier() == TreeNodeClassifier::PrimaryItem) {
            TreeItemNode<NE> const & primaryTreeNode = static_cast<TreeItemNode<NE> &>(*treeNode);
            return primaryTreeNode.underlyingItem();
         }
      }
      return nullptr;
   }

   QList<std::shared_ptr<Folder<NE>>> getMultipleSelectedFolders() const requires (HasFolder<NE>) {
      QList<std::shared_ptr<Folder<NE>>> selectedFolders;
      for (QModelIndex const & modelIndex : this->getSelectedModelIndexes()) {
         if (TreeNode * treeNode = this->m_model.treeNode(modelIndex);
             treeNode->classifier() == TreeNodeClassifier::Folder) {
            TreeFolderNode<NE> const & treeFolderNode = static_cast<TreeFolderNode<NE> &>(*treeNode);
            selectedFolders.append(treeFolderNode.underlyingItem());
         }
      }

      return selectedFolders;
   }

   /**
    * \brief Gets the folder (or containing folder), if any, for the first selected item.  Thus, if the first selected
    *        item is a folder, that is returned.  Otherwise, the item's containing folder, if any, is returned.
    *
    *        NB: Not all trees support folders.  Specifically, the StockPurchase/StockUse trees do not have folders.
    */
   std::shared_ptr<Folder<NE>> getCurrentFolder() const requires (HasFolder<NE>) {
      for (QModelIndex const & modelIndex : this->getSelectedModelIndexes()) {
         if (auto folder = this->m_model.folder(modelIndex)) {
            return folder;
         }
      }
      return nullptr;
   }

   /**
    * \brief Says whether \c doDeleteSelected would actually delete anything, so that the caller can enable or disable
    *        its Delete control accordingly
    */
   bool doSelectionIsDeletable() const {
      auto const selected = this->getNumbersSelected();
      //
      // A folder with undeletable contents can't be deleted either, but we only tell the user that when they try, as
      // the folder itself is not the problem.
      //
      return selected.numDeletablePrimary > 0 || selected.numSecondary > 0 || selected.numFolders > 0;
   }

   CommonContextMenuHelper::Selected<NE, SNE> getNumbersSelected() const {
      CommonContextMenuHelper::Selected<NE, SNE> selected;

      for (QModelIndex const & modelIndex : this->getSelectedModelIndexes()) {
         switch (TreeNode const * treeNode = this->m_model.treeNode(modelIndex);
                 treeNode->classifier()) {
            case TreeNodeClassifier::PrimaryItem  :
               ++selected.numPrimary;
               if (CommonContextMenuHelper::isDeletable(
                      *static_cast<TreeItemNode<NE> const *>(treeNode)->underlyingItem()
                   )) {
                  ++selected.numDeletablePrimary;
               }
               break;
            case TreeNodeClassifier::SecondaryItem: ++selected.numSecondary; break;
            case TreeNodeClassifier::Folder       : ++selected.numFolders  ; break;
            case TreeNodeClassifier::Root         :
               // I think this should be impossible, but OK to ignore if happens
               break;
               // No default as we want the compiler to warn us if we missed an option above
         }
      }

      return selected;
   }

   /**
    * \brief Copy selected items
    *
    *        Note that we only directly copy primary items.  It doesn't make sense to copy secondary items (because they
    *        belong to primary items -- eg you wouldn't copy an individual \c BrewLog or a \c MashStep in the tree
    *        view).  We also don't support copying folders.  (It could be a future enhancement, but I'm not sure there's
    *        much need for it.)
    *
    *        Of course, when you copy a primary item, its secondary items are copied too, but that's handled elsewhere.
    */
   void doCopy(QModelIndexList const & selectedViewIndexes) {
      QList<std::pair<QModelIndex, QString>> modelIndexToNewName;

      //
      // We have to do two loops here -- one to construct the list of items we going to copy and another to copy and
      // insert them.  This is because, as soon as we insert an item (either directly or in response to a signal from
      // the relevant ObjectStore), the QModelIndex objects in selectedViewIndexes will be invalidated.
      //
      QList<std::pair<TreeNode *, QString>> rawToBeCopied;
      for (QModelIndex viewIndex : selectedViewIndexes) {
         QModelIndex modelIndex = this->m_treeSortFilterProxy.mapToSource(viewIndex);
         TreeNode const * treeNode = this->m_model.treeNode(modelIndex);
         if (treeNode->classifier() != TreeNodeClassifier::PrimaryItem) {
            // Only support copying primary items, so skip any secondary ones or folders
            continue;
         }

         std::optional<QString> newItemName = this->askCopyConfirmation(treeNode->name());

         if (!newItemName) {
            // Null return means user clicked "Cancel All"
            return;
         }

         // Empty name just means skip current item
         if (newItemName->isEmpty()) {
            continue;
         }

         modelIndexToNewName.append(std::make_pair(modelIndex, *newItemName));
      }

      // If we get here, call the model to do the copy
      this->m_model.copyItems(modelIndexToNewName);
      return;
   }

   /**
    * \brief Get all the primary items (eg recipes) in a folder, including those in any folders inside it.  NB: This is
    *        everything in the folder, regardless of whether it is currently hidden by the search filter, because that's
    *        what gets deleted when we delete the folder.
    */
   static QList<std::shared_ptr<NE>> primaryItemsInFolder(TreeNode const & folderNode) {
      QList<std::shared_ptr<NE>> primaryItems;
      for (TreeNode * childNode : folderNode.rawChildren()) {
         if (childNode->classifier() == TreeNodeClassifier::PrimaryItem) {
            primaryItems.append(static_cast<TreeItemNode<NE> &>(*childNode).underlyingItem());
         } else if (childNode->classifier() == TreeNodeClassifier::Folder) {
            primaryItems.append(primaryItemsInFolder(*childNode));
         }
      }
      return primaryItems;
   }

   /**
    * \brief Check whether anything in a folder stops us deleting it.  You can't delete a locked item (eg an example
    *        mash profile), or one that is used in a recipe (eg a hop), so we don't delete a folder that contains any
    *        such items -- otherwise deleting the folder would be a way round these restrictions.
    *
    * \param itemsInFolder Usually the result of calling \c primaryItemsInFolder
    *
    * \return Localised text to show the user, saying what is in the way, or empty string if nothing is
    */
   static QString folderDeletionBlockers(QList<std::shared_ptr<NE>> const & itemsInFolder) {
      QStringList lockedItems;
      QStringList itemsInUse ;
      for (auto const & item : itemsInFolder) {
         if (CommonContextMenuHelper::isDeletable(*item)) {
            continue;
         }
         // Now we know there's a problem, work out what it is, so that we can tell the user
         if constexpr (IsLockable<NE>) {
            if (item->locked()) {
               lockedItems.append(item->name());
               continue;
            }
         }
         itemsInUse.append(item->name());
      }

      QStringList problems;
      if (!lockedItems.isEmpty()) {
         problems.append(TreeViewTranslations::tr("Locked: %1"         ).arg(namesForMessage(lockedItems)));
      }
      if (!itemsInUse.isEmpty()) {
         problems.append(TreeViewTranslations::tr("Used in recipes: %1").arg(namesForMessage(itemsInUse )));
      }
      if (problems.isEmpty()) {
         return QString{};
      }

      return QString{"%1\n\n%2"}.arg(
         TreeViewTranslations::tr("Cannot delete this folder, as the following cannot be deleted:"),
         problems.join("\n")
      );
   }

   /**
    * \brief Join item names together for \c folderDeletionBlockers, keeping the list short enough to show in a message
    *        box
    */
   static QString namesForMessage(QStringList const & names) {
      constexpr int maxToShow = 10;
      if (names.size() <= maxToShow) {
         return names.join(", ");
      }
      QStringList const shown = names.first(maxToShow);
      return TreeViewTranslations::tr("%1 and %n other(s)", "", names.size() - maxToShow).arg(shown.join(", "));
   }

   /**
    * \brief Delete the selected nodes (and their contents) and return the closest node that could become the new
    *        selected one.  Eg, if nodes [n, m] are to be deleted then, if node m+1 exists, it will become node n after
    *        the deletion and thus the new current selection.  If there is no node m+1, then node n-1, if it exists,
    *        will become the selected one.  (The actual logic is a bit more complicated than this because we have to
    *        account for folders, but this gives the idea.)
    *
    * \return \c std::nullopt if the user cancelled the deletion
    */
   std::optional<QModelIndex> doDeleteItems(QModelIndexList const & selectedViewIndexes) {
      //
      // Later on we're going to want to have the node just before or after the ones we deleted, so we can make it the
      // selected one.  The QModelIndex objects won't be valid after we modify the tree structure, so we want to get the
      // tree node in the loop below.
      //
      QModelIndex newSelectedViewIndex;
      if (QModelIndex const & firstToDelete = selectedViewIndexes.constFirst();
          firstToDelete.row() > 0) {
         newSelectedViewIndex = this->m_treeSortFilterProxy.index(firstToDelete.row() - 1,
                                                                  firstToDelete.column(),
                                                                  firstToDelete.parent());
      } else {
         QModelIndex const & lastToDelete = selectedViewIndexes.constLast();
         newSelectedViewIndex = this->m_treeSortFilterProxy.index(lastToDelete.row() + 1,
                                                                  lastToDelete.column(),
                                                                  lastToDelete.parent());
      }
      TreeNode * newSelectedTreeNode = nullptr;
      if (newSelectedViewIndex.isValid()) {
         newSelectedTreeNode = this->doTreeNode(newSelectedViewIndex);
      }

      QModelIndexList modelIndexesToDelete;

      auto confirmDelete = QMessageBox::NoButton;

      // Time to lay down the boogie
      for (QModelIndex viewIndex : selectedViewIndexes) {
         QModelIndex modelIndex = m_treeSortFilterProxy.mapToSource(viewIndex);
         TreeNode * treeNode = this->m_model.treeNode(modelIndex);
         if (!treeNode->rawParent()) {
            // You can't delete the root element
            continue;
         }

         if constexpr (IsLockable<NE>) {
            // You cannot delete a locked recipe (or locked mash etc)
            if  (treeNode->classifier() == TreeNodeClassifier::PrimaryItem) {
               if (TreeItemNode<NE> const & primaryTreeNode = static_cast<TreeItemNode<NE> &>(*treeNode);
                   primaryTreeNode.underlyingItem()->locked()) {
                  continue;
               }
            }
         }

         //
         // Deleting a folder deletes everything in it, so we have to make the same checks on its contents as we would
         // if the user were deleting them individually
         //
         if (treeNode->classifier() == TreeNodeClassifier::Folder) {
            if (QString const blockers = folderDeletionBlockers(primaryItemsInFolder(*treeNode));
                !blockers.isEmpty()) {
               QMessageBox::warning(&this->derived(),
                                    TreeViewTranslations::tr("Cannot delete folder"),
                                    blockers,
                                    QMessageBox::Ok);
               // Skip the current item
               continue;
            }
         }

         //
         // When we ask the user for confirmation "Delete Hop such-and-such?", we want to flag up to them if that Hop
         // (or Style, Equipment, Mash, etc) is used in any Recipes.  If so, we want to prevent them from deleting it.
         // TODO: This is similar logic to that in CatalogBase, and we should combine in one place at some point.
         //
         // But this is not meaningful in the following cases:
         //    - deleting a Recipe (because a Recipe is not used in another Recipe);
         //    - deleting a StockPurchase (because StockPurchase is not used in a Recipe)
         //    - deleting a secondary item (eg BrewLog), because it is only used by its parent.
         //
         // TODO: We should, somewhere, handle the case of a Recipe being deleted that has BrewLogs referred to by a
         //       StockUse subclass.  For soft delete, we maybe just need to update the UI to not show there is a
         //       BrewLog for that StockUse.  For hard delete, need to remove the BrewLog ID from the StockUse.
         //
         QString confirmationMessage = TreeViewTranslations::tr("Delete %1 #%2 \"%3\"?").arg(
                                          treeNode->localisedClassName()
                                       ).arg(
                                          treeNode->underlyingItemKey()
                                       ).arg(
                                          treeNode->name()
                                       );
         if constexpr (!std::same_as<NE, Recipe> && !std::is_base_of_v<StockPurchase, NE>) {
            if (treeNode->classifier() == TreeNodeClassifier::PrimaryItem) {
               TreeItemNode<NE> const & primaryTreeNode = static_cast<TreeItemNode<NE> &>(*treeNode);
               if (int const numRecipesUsedIn = primaryTreeNode.underlyingItem()->numRecipesUsedIn();
                   0 == numRecipesUsedIn) {
                  //
                  // When the item is not used in any recipes, we show that as reassurance
                  //
                  confirmationMessage.append(
                     QString{" (%1)"}.arg(Recipe::usedInRecipes(*primaryTreeNode.underlyingItem()))
                  );
               } else {
                  QMessageBox::warning(&this->derived(),
                                       TreeViewTranslations::tr("%1 in use").arg(NE::localisedName()),
                                       TreeViewTranslations::tr("Cannot delete this %1, as it is used in %n recipe(s)", "", numRecipesUsedIn).arg(NE::localisedName()),
                                       QMessageBox::Ok);
                  // Skip the current item
                  continue;
               }

            }
         }

         if constexpr (std::same_as<NE, Recipe>) {
            QString warning;
            if (treeNode->classifier() == TreeNodeClassifier::PrimaryItem) {
               TreeItemNode<NE> const & primaryTreeNode = static_cast<TreeItemNode<NE> &>(*treeNode);
               warning = RecipeUtils::deletionWarning(*primaryTreeNode.underlyingItem());
            } else if (treeNode->classifier() == TreeNodeClassifier::Folder) {
               warning = RecipeUtils::folderDeletionWarning(primaryItemsInFolder(*treeNode));
            }
            if (!warning.isEmpty()) {
               confirmationMessage.append(QString{"\n\n%1"}.arg(warning));
            }
         }

         // If we have already said "Yes To All", we skip asking for subsequent items
         if (confirmDelete != QMessageBox::YesToAll) {
            confirmDelete = QMessageBox::question(
               &this->derived(),
               TreeViewTranslations::tr("Delete %1").arg(treeNode->localisedClassName()),
               confirmationMessage,
               QMessageBox::Yes | QMessageBox::YesToAll | QMessageBox::No | QMessageBox::Cancel,
               QMessageBox::No
            );
         }

         if (confirmDelete == QMessageBox::Cancel) {
            // Cancel means abort the entire operation
            return std::nullopt;
         }

         if (confirmDelete == QMessageBox::No) {
            // No just means skip the current item
            continue;
         }

         modelIndexesToDelete.append(modelIndex);
      }

      if (modelIndexesToDelete.empty()) {
         // User clicked No to all items
         return std::nullopt;
      }

      // If we get here, call the model to delete the victims
      this->m_model.deleteItems(modelIndexesToDelete);

      // If newSelectedTreeNode is null, this will just return the index of the root node
      return this->indexOfNode(newSelectedTreeNode);
   }

   /**
    * \brief Edit the first of the selected items
    */
   void doEditSelected() {
      QModelIndexList selected = this->derived().selectionModel()->selectedRows();
      if (selected.size() == 0) {
         return;
      }

      this->doActivated(selected.first());

      return;
   }

   /**
    * \brief Subclass should call this from its \c addSelectedToRecipe slot
    */
   void doAddSelectedToRecipe() const {
      this->m_contextMenus.addToOrSetForRecipe(this->getFirstSelectedPrimary());
      return;
   }

   void doCopySelected() {
      QModelIndexList selected = this->derived().selectionModel()->selectedRows();
      this->doCopy(selected);
      return;
   }

   void doDeleteSelected() {
      QModelIndexList selected = this->derived().selectionModel()->selectedRows();

      QModelIndex start = selected.first();
      qDebug() << Q_FUNC_INFO << "Delete starting from row" << start.row();
      if (std::optional<QModelIndex> const newSelected = this->doDeleteItems(selected);
          newSelected && newSelected->isValid()) {
         TreeNode * node = this->doTreeNode(*newSelected);
         qDebug() << Q_FUNC_INFO << "Row" << newSelected->row() << "(" << *newSelected << ") is" << *node;
         this->doSetSelected(*newSelected);
      }

      return;
   }

   void doRenameSelected() {
      // I don't think I can figure out what the behavior will be if you select many items
      QModelIndexList const indexes = this->derived().selectionModel()->selectedRows();
      if (indexes.empty()) {
         return;
      }

      QModelIndex const startIndex = indexes.at(0);

      TreeNode * treeNode = this->doTreeNode(startIndex);
      if (!treeNode->rawParent()) {
         // You can't rename the root element
         return;
      }
      auto const nodeType = treeNode->classifier();
      if (nodeType == TreeNodeClassifier::PrimaryItem) {
         TreeItemNode<NE> const & primaryTreeNode = static_cast<TreeItemNode<NE> &>(*treeNode);
         this->m_contextMenus.renamePrimaryItem(*primaryTreeNode.underlyingItem());
         return;
      }

      // Don't rename anything other than a folder
      if (nodeType != TreeNodeClassifier::Folder) {
         return;
      }

      //
      // Don't try to compile code for renaming folders if they aren't supported on this tree!
      //
      if constexpr (HasFolder<NE>) {
         TreeFolderNode<NE> & treeFolderNode = static_cast<TreeFolderNode<NE> &>(*treeNode);

         auto folder = treeFolderNode.underlyingItem();

         //
         // The while loop here is to allow the user to correct things if their new name fails validation.  We start with
         // the current name in the edit box, but leave the user's edit next time if validation fails.
         //
         QString newName = folder->name();
         bool requestNewName = true;
         while (requestNewName) {
            bool clickedOk = false;
            newName = QInputDialog::getText(&this->derived(),
                                            TreeViewTranslations::tr("Folder name"),
                                            TreeViewTranslations::tr("Folder name:"),
                                            QLineEdit::Normal,
                                            newName,
                                            &clickedOk);
            if (!clickedOk) {
               // User clicked cancel
               return;
            }

            //
            // Where we can, we simply correct the user's input:
            //
            //   - Since we use '/' as a delimiter in folder paths, it would be confusing to allow it in folder names.
            //     Rather than issue an error of a name has a '/', we just remove those characters.
            //
            //   - Extraneous whitespace in names if often a source of confusion.  QString::simplified() removes whitespace
            //     from the start and the end of the string and replaces each sequence of internal whitespace (including
            //     tabs, newlines, etc) with a single space
            //
            // Note that the order of these operations is significant (and eg means "a / b" becomes "a b" not "a  b".
            //
            newName.remove('/');
            newName = newName.simplified();

            if (newName.isEmpty()) {
               QMessageBox messageBox;
               messageBox.setIcon(QMessageBox::Critical);
               messageBox.setWindowTitle(TreeViewTranslations::tr("Invalid Name"));
               messageBox.setText(TreeViewTranslations::tr("Folder name cannot be blank (and cannot contain '/')"));
               messageBox.exec();
               continue;
            }

            requestNewName = false;
         }

         qDebug() << Q_FUNC_INFO << "Renaming folder" << folder->fullPath() << "to" << newName;
         folder->setName(newName);
      }

      return;
   }

   /**
    * \brief Gets the folder (or containing folder), if any, for the supplied index -- via \c TreeModelBase::folder
    */
   Folder<NE> const * folderRaw(QModelIndex const & viewIndex) const requires (HasFolder<NE>) {
      QModelIndex const modelIndex{this->m_treeSortFilterProxy.mapToSource(viewIndex)};
      return this->m_model.folderRaw(modelIndex);
   }

   /**
    * \brief Sometimes when multiple items are selected, we only want the first one
    */
   QModelIndex getFirstSelected() {
      QModelIndexList const indexes = this->derived().selectionModel()->selectedRows();
      return indexes.at(0);
   }

   //! \brief Create a new folder - No-op version
   void doNewFolder() requires (HasNoFolder<NE>) {
      return;
   }

   //! \brief Create a new folder - substantive version
   void doNewFolder() requires (HasFolder<NE>) {
      //
      // In previous versions of the code, we pre-populated this dialogue box with the folder path of the
      // currently-selected element.  This has the mild advantage that you can create paths outside the one you're in
      // (eg if current selected element is in folder /foo/bar, you can create /hum/bug which gives folder "bug" inside
      // root folder "hum").  However, I think on balance it's the wrong approach because it's different from how most
      // file system GUIs work.  Instead, we take it as given that whatever folder(s) you specify are created inside the
      // current folder.  If that turns out not to be what you wanted then you can delete them or drag them to the right
      // place.
      //
      QString pathToCreate = QInputDialog::getText(&this->derived(),
                                                   TreeViewTranslations::tr("Folder name"),
                                                   TreeViewTranslations::tr("Folder name:"),
                                                   QLineEdit::Normal);
      // Bail out if the user clicks cancel or does not specify a name
      if (pathToCreate.isEmpty()) {
         return;
      }

      // Do some input validation here.

      // Nice little builtin to collapse leading and following white space
      pathToCreate = pathToCreate.simplified();
      if (pathToCreate.isEmpty()) {
         QMessageBox::critical(&this->derived(),
                               TreeViewTranslations::tr("Bad Name"),
                               TreeViewTranslations::tr("A folder name must have at least one non-whitespace character in it"));
         return;
      }

      //
      // We allow the user to make a chain of nested folders using the '/' separator.  Not sure whether this is hugely
      // important, but it's existing functionality so default approach is to leave it in place.
      //
      auto const names = pathToCreate.split("/", Qt::SkipEmptyParts);
      if (names.isEmpty()) {
         QMessageBox::critical(&this->derived(),
                               TreeViewTranslations::tr("Bad Name"),
                               TreeViewTranslations::tr("A folder name must have at least one non-/ character in it"));
         return;
      }

      auto currentFolder = this->getCurrentFolder();
      for (auto const & name : names) {
         auto newFolder = std::make_shared<Folder<NE>>(name);
         newFolder->setContainedInFolder(currentFolder);
         ObjectStoreWrapper::insert(newFolder);
      }

      return;
   }

   void doExpandFolder(NeTreeModel const * const sender, QModelIndex const & index) {
      if (sender != &this->m_model) {
         // This shouldn't happen, because we should only be listening for signals from our model, but it's harmless if
         // it does.
         qWarning() << Q_FUNC_INFO << "Ignoring expandFolder signal not sent from our model";
         return;
      }

      if (index.isValid()) {
         qDebug() << Q_FUNC_INFO << "index:" << index;
         if (QModelIndex const translatedIndex{this->m_treeSortFilterProxy.mapFromSource(index)};
             translatedIndex.isValid() && !this->derived().isExpanded(translatedIndex)) {
            this->derived().expand(translatedIndex);
         }
      }

      return;
   }

   void doNewItem(Folder<NE> const * folder) requires (HasFolder<NE>) {
      if constexpr (std::same_as<NE, Recipe>) {
         // MainWindow::newRecipeInFolder
         this->m_editor->newRecipeInFolder(folder);
      } else {
         this->m_editor->newEditItem(folder);
      }
      return;
   }

   void doNewItem() {
      if constexpr (HasFolder<NE>) {
         Folder<NE> const * folder = nullptr;
         // This is a little weird. There is an edge case where nothing is selected and you click the big blue + button.
         if (QModelIndexList const indexes = this->derived().selectionModel()->selectedRows();
             !indexes.empty()) {
            folder = this->folderRaw(indexes.at(0));
         }
         this->doNewItem(folder);
      } else {
         this->m_editor->newEditItem();
      }

      return;
   }

   /**
    * \brief Subclass should call this from its \c showStockPurchases slot
    */
   void doShowStockPurchases() const {
      if constexpr (CanHaveStockPurchase<NE>) {
         std::shared_ptr<NE> selected = this->getFirstSelectedPrimary();
         // Unlike with doNewStockPurchase, if nothing is selected, we still want to do something: pull up the relevant
         // window & tab, but with no filter applied.
         WindowDistributor::get<StockWindow>().showStockPurchasesFor(selected.get());
      }
      return;
   }

   /**
    * \brief Subclass should call this from its \c newStockPurchase slot
    */
   void doNewStockPurchase() const {
      if constexpr (CanHaveStockPurchase<NE>) {
         if (std::shared_ptr<NE> selected = this->getFirstSelectedPrimary()) {
            WindowDistributor::editorForNewStockPurchase(selected.get());
         }
      }
      return;
   }

   void doNewStockPurchase() {
      if constexpr (CanHaveStockPurchase<NE>) {
         NE * ingredientRaw = nullptr;

         QModelIndex const selectedIndex = this->getFirstSelected();
         TreeNode * selectedNode = this->doTreeNode(selectedIndex);
         if (selectedNode->classifier() == TreeNodeClassifier::PrimaryItem) {
            TreeItemNode<NE> const & primaryTreeNode = static_cast<TreeItemNode<NE> &>(*selectedNode);
            ingredientRaw = primaryTreeNode.underlyingItem().get();
         }

         WindowDistributor::editorForNewStockPurchase(ingredientRaw);
      }
      return;
   }

   /**
    * \brief Subclass should call this from its \c exportSelected slot
    */
   void doExportSelected() const {
      //
      // Note that we don't have to worry about secondary items here, as the export will deal with that automatically.
      // Eg, if you export a Recipe and the export format supports BrewLogs, then the Recipe's BrewLogs will get
      // included in the export without us having to explicitly specify them.
      //
      QList<std::shared_ptr<NE>> selectedItems = this->getMultipleSelectedPrimary();

      //
      // For similar reasons, we don't have to pass in a list of folders.
      //
      // However, if a folder is selected then we do need to (recursively) add the primary items of its contents to the
      // list we give exportItems.  We also want to pass the folder under the cursor, if there is one, so that the
      // export can handle relative paths.  Eg, suppose we have a folder "/foo/bar" containing two primary items:
      //
      //    /foo/bar/hum
      //    /foo/bar/bug
      //
      // If you select "/foo/bar/hum" and "/foo/bar/bug", then they should get exported with baseFolderPath "/foo/bar",
      // so that, in the export, each item has path "".  Thus the export contains:
      //
      //    hum
      //    bug
      //
      // If you select folder "/foo/bar" then the same two items should get exported, but this time with baseFolderPath
      // "/foo", so that, in the export, each item has path "bar".  Thus the export contains:
      //
      //    bar/hum  (ie item hum with folder path bar)
      //    bar/bug
      //
      // What about if the user has selected folder "/foo/bar" and primary item "/baz/qux"?  In that case, we want
      // baseFolderPath of "/", so that the export contains:
      //
      //    foo/bar/hum
      //    foo/bar/bug
      //    baz/qux
      //
      // This is simple to do, because we just find the common path prefix of all selected folders and items.
      //
      // The ALTERNATIVE would be to try to construct an export containing:
      //
      //    bar/hum
      //    bar/bug
      //    qux
      //
      // This would reflect the fact that the user selected "bar" and "qux", but it's somewhat more work to achieve
      // because we'd now have to pass a separate relative path for each item we're exporting.  If it turns out that
      // there is strong user desire for this behaviour then we'll implement it.  But, for now, simplicity wins, and we
      // go with the prior option.
      //
      QString baseFolderPath{""};
      if constexpr (HasFolder<NE>) {
         QList<std::shared_ptr<Folder<NE>>> selectedFolders = this->getMultipleSelectedFolders();
         bool doneFirstFolder = false;
         for (auto const & folder : selectedFolders) {
            //
            // We're looking for the longest common path of all the folders.  The path of the first folder is the first
            // candidate path.  As we examine subsequent folders, this candidate path can get shorter.  It can never get
            // longer.
            //
            if (!doneFirstFolder) {
               //
               // Note that we can't assume baseFolderPath being empty means we're on the first folder: we might
               // already have processed two folders with no common path.
               //
               baseFolderPath = folder->path();
               doneFirstFolder = true;

               //
               // At the moment, selectedItems contains just the primary items directly selected by the user.  So this
               // is a good time to get the common path prefix from them
               //
               for (auto const & selectedItem : selectedItems) {
                  FolderCommon::commonPathPrefix(baseFolderPath, selectedItem->containedInFolderPath());
               }
            } else if (!baseFolderPath.isEmpty()) {
               //
               // Conversely, if baseFolderPath is empty at any point after the first folder, there is no point
               // searching for a shorter common path!  Hence we only come into this branch if it is not empty.
               //
               FolderCommon::commonPathPrefix(baseFolderPath, folder->path());
            }

            //
            // Add contents of folder to selectedItems
            //
            selectedItems.append(folder->descendantItems());
         }
      }

      this->m_contextMenus.exportItems(baseFolderPath, CastAndConvert::toConstRaw(selectedItems));
      return;
   }

   /**
    * \brief Subclass should call this from its \c importFiles slot
    *
    *        NOTE: We import whatever is in the files, so, if you click "import" from the Fermentables catalog and
    *              supply a file of Styles and Hops then we'll import those even though you were not in the Styles or
    *              Hops bit of the UI.  I think that's reasonable behaviour.  If it turns out that being able to
    *              filter the imports (eg only import Fermentable records from this file) is important to a lot of
    *              users, then we could have a rethink.
    */
   void doImportFromFiles() const {
      if constexpr (HasFolder<NE>) {
         auto folder = this->getCurrentFolder();
         ImportExport::importFromFiles(folder ? folder->fullPath() : "/");
      } else {
         ImportExport::importFromFiles("/");
      }
      return;
   }

   /**
    * \brief Subclass should call this from its \c mergeSelected slot
    */
   void doMergeSelected() const {
      QList<std::shared_ptr<NE>> const selectedItems = this->getMultipleSelectedPrimary();
      this->m_contextMenus.mergeItems(selectedItems);
      return;
   }

   /**
    * \brief Does what it says on the tin
    */
   void filter(QString searchExpression) {
      qDebug() << Q_FUNC_INFO << "Setting filter to" << searchExpression;
      this->m_treeSortFilterProxy.setFilterCaseSensitivity(Qt::CaseInsensitive);
      this->m_treeSortFilterProxy.setFilterFixedString(searchExpression);
      return;
   }

   //================================================ Member Variables =================================================
   NeTreeModel            m_model;
   NeTreeSortFilterProxyModel m_treeSortFilterProxy;
   NeEditor             * m_editor = nullptr;

   CommonContextMenus<Derived, NE, SNE, true> m_contextMenus;

   // We use the same trick here as in TreeNodeBase to have a member variable that only exists when there is a secondary
   // item (eg BrewLog in RecipeTreeView or MashStep in MashTreeView).
   struct Empty { };
       [[no_unique_address]] std::conditional_t<IsVoid<SNE>, Empty, QMenu> m_secondaryContextMenu;
};

class MainWindow;
//
// This is a horrible trick to make the macros below work
//
using RecipeEditor = MainWindow;

/**
 * \brief Derived classes should include this in their header file, right after Q_OBJECT
 *
 *        Note we have to be careful about comment formats in macro definitions
 */
#define TREE_VIEW_COMMON_DECL(NeName, ...) \
   /* This allows TableViewBase to call protected and private members of Derived */   \
   friend class TreeViewBase<NeName##TreeView,                                        \
                             NeName##TreeModel,                                       \
                             NeName##TreeSortFilterProxyModel,                        \
                             NeName##Editor,                                          \
                             NeName __VA_OPT__(, __VA_ARGS__)>;                       \
                                                                                      \
   public:                                                                            \
      explicit NeName##TreeView(QWidget * parent = nullptr);                          \
      virtual ~NeName##TreeView();                                                    \
                                                                                      \
      virtual void setSelected(QModelIndex const & index) override;                   \
      virtual TreeModel & treeModel() override;                                       \
      virtual TreeNode * treeNode(QModelIndex const & index) const override;          \
      virtual void copy(QModelIndexList const & selectedViewIndexes) override;        \
      virtual std::optional<QModelIndex> deleteItems(QModelIndexList const & selectedViewIndexes) override; \
      virtual void   copySelected() override;                                         \
      virtual void deleteSelected() override;                                         \
      virtual bool selectionIsDeletable() const override;                             \
      virtual void renameSelected();                                                  \
      virtual void   editSelected();                                                  \
                                                                                      \
   protected:                                                                         \
      virtual void changeEvent(QEvent * event) override;                              \
                                                                                      \
   public slots:                                                                      \
      virtual void activated(QModelIndex const & viewIndex) override;                 \
      void contextMenu(QPoint const & point);                                         \
      void newFolder();                                                               \
      void expandFolder(QModelIndex const & viewIndex);                               \
      void newItem();                                                                 \
      void showStockPurchases() const;                                                \
      void newStockPurchase() const;                                                  \
      virtual void exportSelected() const override;                                   \
      void addSelectedToRecipe() const;                                               \
      void importFromFiles() const;                                                   \
      void mergeSelected() const;                                                     \

/**
 * \brief Derived classes should include this in their .cpp file
 *
 *        Note we have to be careful about comment formats in macro definitions
 *
 *        NB: Mostly I have tried to make these macro-included function bodies trivial.  Macros are a bit clunky, so we
 *            only really want to use them for the things that are hard to do other ways.
 */
#define TREE_VIEW_COMMON_CODE(NeName, ...) \
   NeName##TreeView::NeName##TreeView(QWidget * parent) :                            \
      TreeView{parent},                                                              \
      TreeViewBase<NeName##TreeView,                                                 \
                   NeName##TreeModel,                                                \
                   NeName##TreeSortFilterProxyModel,                                 \
                   NeName##Editor,                                                   \
                   NeName __VA_OPT__(, __VA_ARGS__)>{} {                             \
         return;                                                                     \
      }                                                                              \
   NeName##TreeView::~NeName##TreeView() = default;                                  \
                                                                                     \
   void NeName##TreeView::setSelected(QModelIndex const & index) {                   \
      this->doSetSelected(index);                                                    \
      return;                                                                        \
   }                                                                                 \
   TreeModel & NeName##TreeView::treeModel() { return this->doTreeModel(); }         \
   TreeNode * NeName##TreeView::treeNode(QModelIndex const & index) const {          \
      return this->doTreeNode(index);                                                \
   }                                                                                 \
   void NeName##TreeView::copy(QModelIndexList const & selectedViewIndexes) {        \
      this->doCopy(selectedViewIndexes);                                             \
      return;                                                                        \
   }                                                                                 \
   std::optional<QModelIndex> NeName##TreeView::deleteItems(QModelIndexList const & selectedViewIndexes) {  \
      return this->doDeleteItems(selectedViewIndexes);                               \
   }                                                                                 \
   void NeName##TreeView::  copySelected() { this->  doCopySelected(); return; }     \
   void NeName##TreeView::deleteSelected() { this->doDeleteSelected(); return; }     \
   bool NeName##TreeView::selectionIsDeletable() const {                             \
      return this->doSelectionIsDeletable();                                         \
   }                                                                                 \
   void NeName##TreeView::renameSelected() { this->doRenameSelected(); return; }     \
   void NeName##TreeView::  editSelected() { this->  doEditSelected(); return; }     \
                                                                                     \
   void NeName##TreeView::activated(QModelIndex const & viewIndex) {                 \
      this->doActivated(viewIndex);                                                  \
      return;                                                                        \
   }                                                                                 \
   void NeName##TreeView::contextMenu(QPoint const & point) {                        \
      this->doContextMenu(point);                                                    \
      return;                                                                        \
   }                                                                                 \
                                                                                     \
   void NeName##TreeView::newFolder() {                                                    \
      this->doNewFolder();                                                                 \
      return;                                                                              \
   }                                                                                       \
   void NeName##TreeView::expandFolder(QModelIndex const & viewIndex) {                    \
      this->doExpandFolder(qobject_cast<NeName##TreeModel *>(this->sender()), viewIndex);  \
      return;                                                                              \
   }                                                                                       \
   void NeName##TreeView::newItem() { this->doNewItem(); return; }                         \
   void NeName##TreeView::showStockPurchases () const { this->doShowStockPurchases (); return; } \
   void NeName##TreeView::newStockPurchase   () const { this->doNewStockPurchase   (); return; } \
   void NeName##TreeView::addSelectedToRecipe() const { this->doAddSelectedToRecipe(); return; } \
   void NeName##TreeView::exportSelected     () const { this->doExportSelected     (); return; } \
   void NeName##TreeView::importFromFiles    () const { this->doImportFromFiles    (); return; } \
   void NeName##TreeView::mergeSelected      () const { this->doMergeSelected      (); return; } \
   void NeName##TreeView::changeEvent(QEvent * event) {                                    \
      this->doChangeEvent(event);                                                          \
      this->TreeView::changeEvent(event);                                                  \
      return;                                                                              \
   }                                                                                       \

#endif