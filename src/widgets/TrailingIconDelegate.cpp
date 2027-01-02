/*======================================================================================================================
 * widgets/TrailingIconDelegate.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "widgets/TrailingIconDelegate.h"

#include <algorithm>

#include <QApplication>
#include <QStyle>
#include <QWidget>

namespace {
   QStyle * styleFor(QStyleOptionViewItem const & option) {
      return option.widget ? option.widget->style() : QApplication::style();
   }

   /**
    * \brief The icon should look the same height as a capital letter in the item's font, so that it looks the same size
    *        as the text next to it.  (QFontMetrics::height() is the whole line height, including room for descenders
    *        and accents, which makes the icon look too big.)
    *
    *        Icons usually have a little empty space round the edge (eg the disc in iconAssumeAlwaysOnHand.svg has a radius
    *        of 30 in a 64 x 64 box), so we draw into a square that is one pixel bigger all round than the capital
    *        letters.  See also \c iconTopFor.
    */
   int iconSizeFor(QStyleOptionViewItem const & option) {
      return std::max(1, option.fontMetrics.capHeight()) + 2;
   }

   /**
    * \brief Where the baseline of the text is, given the rectangle the style lays the text out in.  This mirrors how the
    *        text is positioned vertically in QCommonStylePrivate::viewItemDrawText (ie one line of text, aligned within
    *        the rectangle according to the vertical part of \c displayAlignment).
    *
    *        NB: If \c displayAlignment has no vertical part, Qt puts the text at the top of the rectangle, not in the
    *            middle (see QStyle::alignedRect).  This is the usual case for our tables and trees, because
    *            \c PropertyHelper::getAlignment only gives a horizontal alignment.
    */
   int baselineFor(QStyleOptionViewItem const & option, QRect const & textRect) {
      int const lineHeight = option.fontMetrics.height();
      int lineTop = textRect.top();
      if (option.displayAlignment & Qt::AlignVCenter) {
         lineTop += (textRect.height() - lineHeight) / 2;
      } else if (option.displayAlignment & Qt::AlignBottom) {
         lineTop += textRect.height() - lineHeight;
      }
      return lineTop + option.fontMetrics.ascent();
   }

   /**
    * \brief Where the top of the icon should be, so that it lines up with the capital letters of the text.  Per the
    *        comment on \c iconSizeFor, the icon goes from one pixel above the top of the capital letters to one pixel
    *        below the baseline.  (We work from the baseline, rather than from the middle of the letters, to avoid
    *        rounding errors from halving odd numbers.)
    */
   int iconTopFor(QStyleOptionViewItem const & option, QRect const & textRect) {
      return baselineFor(option, textRect) + 1 - iconSizeFor(option);
   }

   //! \brief Gap between the end of the text and the icon -- the width of a space, as for the IBU warning sign
   int spacingFor(QStyleOptionViewItem const & option) {
      return option.fontMetrics.horizontalAdvance(QChar{' '});
   }

   /**
    * \brief Margin that Qt's styles leave either side of the text in an item view cell.  This mirrors what
    *        QCommonStyle does (QCommonStylePrivate::viewItemDrawText).
    */
   int textMarginFor(QStyleOptionViewItem const & option) {
      return styleFor(option)->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, option.widget) + 1;
   }
}

QIcon TrailingIcon::get(QModelIndex const & index) {
   QVariant const data = index.data(TrailingIcon::role);
   if (!data.isValid() || !data.canConvert<QIcon>()) {
      return QIcon{};
   }
   return data.value<QIcon>();
}

void TrailingIcon::paint(QPainter * painter, QStyleOptionViewItem & option, QIcon const & icon) {
   Q_ASSERT(!icon.isNull());
   QWidget const * widget = option.widget;
   QStyle const * style = styleFor(option);
   int const iconSize   = iconSizeFor(option);
   int const spacing    = spacingFor(option);
   int const textMargin = textMarginFor(option);

   //
   // Shorten the text (with "…") if necessary, so that there is room for the icon after it.  Then let the style draw
   // the cell as normal (background, selection, focus, text etc).
   //
   QRect const textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &option, widget);
   int const maxTextWidth = std::max(0, textRect.width() - 2 * textMargin - spacing - iconSize);
   option.text = option.fontMetrics.elidedText(option.text, option.textElideMode, maxTextWidth);
   style->drawControl(QStyle::CE_ItemViewItem, &option, painter, widget);

   //
   // Now work out where the text ended up, and put the icon immediately after it.  We treat the text and the icon as
   // one block for the purposes of horizontal alignment, so that, eg, centred text with an icon is still centred.
   //
   int const textWidth = option.fontMetrics.horizontalAdvance(option.text);
   int const blockWidth = textWidth + (textWidth > 0 ? spacing : 0) + iconSize;
   QRect const blockRect = QStyle::alignedRect(
      option.direction,
      QStyle::visualAlignment(option.direction, option.displayAlignment) & Qt::AlignHorizontal_Mask,
      QSize{blockWidth, textRect.height()},
      textRect.adjusted(textMargin, 0, -textMargin, 0)
   );
   int const iconLeft = (option.direction == Qt::RightToLeft) ? blockRect.left() : blockRect.right() + 1 - iconSize;
   // Line the icon up with the capital letters of the text
   QRect const iconRect{iconLeft, iconTopFor(option, textRect), iconSize, iconSize};
   QIcon::Mode const mode = (option.state & QStyle::State_Enabled) ? QIcon::Normal : QIcon::Disabled;
   icon.paint(painter, iconRect, Qt::AlignCenter, mode);
   return;
}

QSize TrailingIcon::sizeHint(QSize const & size, QStyleOptionViewItem const & option) {
   int const iconSize = iconSizeFor(option);
   return QSize{size.width() + spacingFor(option) + iconSize, std::max(size.height(), iconSize)};
}

TrailingIconDelegate::~TrailingIconDelegate() = default;

void TrailingIconDelegate::paint(QPainter * painter,
                                 QStyleOptionViewItem const & option,
                                 QModelIndex const & index) const {
   QIcon const icon = TrailingIcon::get(index);
   if (icon.isNull()) {
      this->QStyledItemDelegate::paint(painter, option, index);
      return;
   }
   QStyleOptionViewItem opt{option};
   this->initStyleOption(&opt, index);
   TrailingIcon::paint(painter, opt, icon);
   return;
}

QSize TrailingIconDelegate::sizeHint(QStyleOptionViewItem const & option, QModelIndex const & index) const {
   QSize const size = this->QStyledItemDelegate::sizeHint(option, index);
   if (TrailingIcon::get(index).isNull()) {
      return size;
   }
   QStyleOptionViewItem opt{option};
   this->initStyleOption(&opt, index);
   return TrailingIcon::sizeHint(size, opt);
}
