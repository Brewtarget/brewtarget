/*======================================================================================================================
 * uiUtils/IndicateAlwaysOnHand.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef UIUTILS_INDICATEALWAYSONHAND_H
#define UIUTILS_INDICATEALWAYSONHAND_H
#pragma once

#include <QIcon>
#include <QString>
#include <QVariant>

class Ingredient;

/**
 * \brief How we show, in catalogs and trees, that an ingredient is set to "assume always on hand" (see
 *        \c Ingredient::assumeAlwaysOnHand): an icon (an infinity symbol on a green disc) immediately after the
 *        ingredient's name, plus a line in the tooltip.  See also \c TrailingIcon.
 */
namespace IndicateAlwaysOnHand {

   //! \brief One line of text explaining the icon, for tooltips
   QString toolTip();

   /**
    * \return The icon (as a \c QVariant suitable for returning from a model's \c data() for \c TrailingIcon::role)
    *         if \c ingredient is set to "assume always on hand", otherwise an invalid \c QVariant
    */
   QVariant trailingIcon(Ingredient const & ingredient);
}

#endif
