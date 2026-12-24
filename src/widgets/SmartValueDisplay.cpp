/*======================================================================================================================
 * widgets/SmartValueDisplay.cpp is part of Brewtarget, and is copyright the following authors 2025:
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
#include "widgets/SmartValueDisplay.h"

#include <QEvent>

#include "widgets/SmartLabel.h"

SmartValueDisplay::SmartValueDisplay(QWidget *parent) :
   QLabel(parent),
   SmartField{} {
   return;
}

SmartValueDisplay::~SmartValueDisplay() = default;

QString SmartValueDisplay::getRawText() const {
   return this->text();
}

void SmartValueDisplay::setRawText(QString const & text) {
   this->QLabel::setText(text);
   return;
}

void SmartValueDisplay::connectSmartLabelSignal(SmartLabel & smartLabel) {
   // Only one of these signals will be sent, depending on whether we hold a PhysicalQuantity or a NonPhysicalQuantity
   connect(&smartLabel, &SmartLabel::changedUnitsOrPrecision, this, &SmartValueDisplay::displayChanged  );
   connect(&smartLabel, &SmartLabel::changedPrecision       , this, &SmartValueDisplay::precisionChanged);
   return;
}

void SmartValueDisplay::changeEvent(QEvent * event) {
   if (event->type() == QEvent::LanguageChange) {
      this->redisplayInNewLanguage();
   }
   this->QLabel::changeEvent(event);
   return;
}

void SmartValueDisplay::doPostInitWork() {
   return;
}

void SmartValueDisplay::displayChanged(SmartAmounts::ScaleInfo previousScaleInfo) {
   this->correctEnteredText(previousScaleInfo);
   return;
}

void SmartValueDisplay::precisionChanged() {
   this->redisplayWithNewPrecision();
   return;
}
