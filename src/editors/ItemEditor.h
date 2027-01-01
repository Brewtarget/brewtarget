/*======================================================================================================================
 * editors/ItemEditor.h is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#ifndef EDITORS_ITEMEDITOR_H
#define EDITORS_ITEMEDITOR_H
#pragma once

#include <QList>

class NamedEntity;

/**
 * \brief Non-templated interface to all the editor windows (see \c EditorBase), for when something outside an editor
 *        needs to know whether an item is being edited.
 *
 *        There is more than one instance of most editor classes -- eg the trees on the main window and the
 *        "View > Hops" window each have their own \c HopEditor, and the water tab has two of its own \c WaterEditor
 *        objects -- so this saves the caller having to know where they all are.
 */
class ItemEditor {
public:
   virtual ~ItemEditor();

   //! \return \c true if this editor is on the screen and is showing \c item
   virtual bool isEditing(NamedEntity const & item) const = 0;

   //! \return \c true if the user would lose something if we closed the editor or re-read the item
   virtual bool hasUnsavedChanges() const = 0;

   //! \brief Re-read everything from the item being edited
   virtual void refresh() = 0;

   //! \brief Put this editor in front of other windows
   virtual void bringToFront() = 0;

   //! \return All the editors for which \c isEditing(item) is \c true.  (Usually there is at most one.)
   static QList<ItemEditor *> findAllEditing(NamedEntity const & item);
};

#endif