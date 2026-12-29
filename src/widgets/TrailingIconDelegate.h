/*======================================================================================================================
 * widgets/TrailingIconDelegate.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef WIDGETS_TRAILINGICONDELEGATE_H
#define WIDGETS_TRAILINGICONDELEGATE_H
#pragma once

#include <QIcon>
#include <QModelIndex>
#include <QPainter>
#include <QSize>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>

/**
 * \brief Support for showing a small icon immediately after the text of an item in a table or tree view -- eg the
 *        "assume always on hand" icon after an ingredient's name.  (This is similar to how, on the recipe tab, we put a
 *        warning sign after the IBU text when the inputs are outside the valid range of the estimation method.)
 *
 *        Qt's own \c Qt::DecorationRole icon is always drawn at the side of the cell, not next to the text, which is
 *        why we need our own role and painting.
 *
 *        A model that wants a trailing icon returns a \c QIcon for \c TrailingIcon::role.  The view then needs an item
 *        delegate that calls \c TrailingIcon::paint and \c TrailingIcon::sizeHint -- either \c TrailingIconDelegate,
 *        or, for table views, one of the delegates made with \c ITEM_DELEGATE_COMMON_DECL / \c ITEM_DELEGATE_COMMON_CODE
 *        (see qtModels/tableModels/ItemDelegate.h), which do this for us.
 */
namespace TrailingIcon {
   /**
    * \brief The item data role for a trailing icon.  (Qt::UserRole itself is already used by our models for sort
    *        keys.)
    */
   constexpr int role = Qt::UserRole + 1;

   /**
    * \return The trailing icon for \c index, or a null icon if there isn't one
    */
   QIcon get(QModelIndex const & index);

   /**
    * \brief Paint an item that has a trailing icon.  The text is elided if necessary to make room for the icon.
    *
    * \param painter
    * \param option  Style option that has already been set up by \c QStyledItemDelegate::initStyleOption (which is a
    *                protected member function, so we can't call it from here)
    * \param icon    Must not be null
    */
   void paint(QPainter * painter, QStyleOptionViewItem & option, QIcon const & icon);

   /**
    * \brief Adjust the size hint for an item that has a trailing icon, to make room for the icon
    *
    * \param size    The size hint for the item without the icon
    * \param option  As for \c paint
    */
   QSize sizeHint(QSize const & size, QStyleOptionViewItem const & option);
}

/**
 * \brief Item delegate that draws \c TrailingIcon::role icons, for views that don't otherwise need their own delegate
 *        (eg tree views).
 *
 *        The table item delegates (see \c ITEM_DELEGATE_COMMON_CODE) have the same \c paint and \c sizeHint code
 *        rather than inheriting from this class.  That's because they each already inherit directly from
 *        \c QStyledItemDelegate, and \c QStyledItemDelegate::initStyleOption is protected, so the few lines that call
 *        it can't go in a free function.
 */
class TrailingIconDelegate : public QStyledItemDelegate {
public:
   using QStyledItemDelegate::QStyledItemDelegate;
   ~TrailingIconDelegate() override;

   void paint(QPainter * painter, QStyleOptionViewItem const & option, QModelIndex const & index) const override;
   QSize sizeHint(QStyleOptionViewItem const & option, QModelIndex const & index) const override;
};

#endif
