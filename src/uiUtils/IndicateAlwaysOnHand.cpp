/*======================================================================================================================
 * uiUtils/IndicateAlwaysOnHand.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "uiUtils/IndicateAlwaysOnHand.h"

#include <QCoreApplication>

#include "model/Ingredient.h"

QString IndicateAlwaysOnHand::toolTip() {
   return QCoreApplication::translate(
      "IndicateAlwaysOnHand",
      "Assumed always on-hand (ie ignore inventory)"
   );
}

QVariant IndicateAlwaysOnHand::trailingIcon(Ingredient const & ingredient) {
   if (!ingredient.assumeAlwaysOnHand()) {
      return QVariant{};
   }

   // QIcon is implicitly shared, so returning copies of this is cheap
   static QIcon const theIcon{QStringLiteral(":/images/iconAssumeAlwaysOnHand.svg")};
   return QVariant{theIcon};
}
