/*======================================================================================================================
 * editors/ItemEditor.cpp is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#include "editors/ItemEditor.h"

#include <QApplication>
#include <QWidget>

ItemEditor::~ItemEditor() = default;

QList<ItemEditor *> ItemEditor::findAllEditing(NamedEntity const & item) {
   QList<ItemEditor *> editors;
   // Although editors have parents, they are windows in their own right, so they are included in this list
   for (QWidget * const widget : QApplication::topLevelWidgets()) {
      // Need dynamic_cast rather than qobject_cast, as ItemEditor does not inherit from QObject
      if (auto * const editor = dynamic_cast<ItemEditor *>(widget);
          editor && editor->isEditing(item)) {
         editors.append(editor);
      }
   }
   return editors;
}