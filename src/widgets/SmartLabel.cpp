/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * widgets/SmartLabel.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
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
#include "widgets/SmartLabel.h"

#include <QSettings>
#include <QDebug>
#include <QMouseEvent>
#include <QVector>

#include "Logging.h"
#include "config/PersistentSettings.h"
#include "measurement/Measurement.h"
#include "model/Style.h"
#include "model/Recipe.h"
#include "utils/OptionalHelpers.h"
#include "widgets/SmartField.h"
#include "widgets/UnitAndScalePopUpMenu.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_SmartLabel.cpp"
#endif

// This private implementation class holds all private non-virtual members of SmartLabel
class SmartLabel::impl {
public:
   impl(SmartLabel & self,
        QWidget * parent) :
      m_self        {self   },
      m_initialised {false},
      m_labelFqName {"Uninitialised m_labelFqName!"},
      m_settings    {nullptr},
      m_parent      {parent } {
      return;
   }

   ~impl() = default;

   SmartLabel &     m_self       ;
   bool             m_initialised;
   char const *     m_labelFqName;
   std::unique_ptr<SmartAmountSettings> m_settings;
   QWidget *        m_parent     ;
};

SmartLabel::SmartLabel(QWidget * parent) :
   QLabel{parent},
   SmartBase<SmartLabel>{},
   pimpl {std::make_unique<impl>(*this, parent)} {
   connect(this, &QWidget::customContextMenuRequested, this, &SmartLabel::popContextMenu);
   return;
}

SmartLabel::~SmartLabel() = default;

void SmartLabel::init(char const * const   editorName,
                      char const * const   labelName,
                      char const * const   labelFqName,
                      [[maybe_unused]] SmartField *         smartField,
                      TypeInfo     const & typeInfo) {
//   qDebug() << Q_FUNC_INFO << labelFqName << ":" << typeInfo;

   this->pimpl->m_labelFqName = labelFqName;
   this->pimpl->m_settings    = std::make_unique<SmartAmountSettings>(editorName, labelName, typeInfo, nullptr);
   this->pimpl->m_initialised = true;
   return;
}

[[nodiscard]] bool SmartLabel::isInitialised() const {
  return this->pimpl->m_initialised;
}

[[nodiscard]] SmartAmountSettings const & SmartLabel::settings() const {
   Q_ASSERT(this->pimpl->m_initialised);
   Q_ASSERT(this->pimpl->m_settings);
   return *this->pimpl->m_settings.get();
}

void SmartLabel::correctEnteredText(SmartAmounts::ScaleInfo previousScaleInfo) {
   emit changedUnitsOrPrecision(previousScaleInfo);
   return;
}

double SmartLabel::getAmountToDisplay(double const canonicalValue) const {
   Q_ASSERT(this->pimpl->m_initialised);
   // It's a coding error to call this for NonPhysicalQuantity, and we assert we never have a Mixed2PhysicalQuantities
   // for a SmartLabel that has no associated SmartField.
   Q_ASSERT(std::holds_alternative<Measurement::PhysicalQuantity>(*this->getTypeInfo().fieldType));

   auto const & canonicalUnit{
      Measurement::Unit::getCanonicalUnit(std::get<Measurement::PhysicalQuantity>(*this->getTypeInfo().fieldType))
   };
   return Measurement::quantityOfDisplayAmount(
      Measurement::Amount{canonicalValue, canonicalUnit},
      this->getForcedSystemOfMeasurement(),
      this->getForcedRelativeScale()
   );
}

QPair<double,double> SmartLabel::getRangeToDisplay(double const canonicalValueMin,
                                                   double const canonicalValueMax) const {
   // Only need next bit for debugging!
//   if (!this->pimpl->m_initialised) {
//      qCritical() << Q_FUNC_INFO << this;
//      qCritical().noquote() << Q_FUNC_INFO << this->pimpl->m_labelFqName << "Stack trace:" << Logging::getStackTrace();
//   }
   Q_ASSERT(this->pimpl->m_initialised);
   // It's a coding error to call this for NonPhysicalQuantity, and we assert we never have a Mixed2PhysicalQuantities
   // for a SmartLabel that has no associated SmartField.
   Q_ASSERT(std::holds_alternative<Measurement::PhysicalQuantity>(*this->getTypeInfo().fieldType));
   auto const & canonicalUnit{
      Measurement::Unit::getCanonicalUnit(std::get<Measurement::PhysicalQuantity>(*this->getTypeInfo().fieldType))
   };
   auto const forcedSystemOfMeasurement = this->getForcedSystemOfMeasurement();
   auto const forcedRelativeScale       = this->getForcedRelativeScale();
   return QPair<double, double>(
      Measurement::quantityOfDisplayAmount(Measurement::Amount{canonicalValueMin, canonicalUnit}, forcedSystemOfMeasurement, forcedRelativeScale),
      Measurement::quantityOfDisplayAmount(Measurement::Amount{canonicalValueMax, canonicalUnit}, forcedSystemOfMeasurement, forcedRelativeScale)
   );
}

void SmartLabel::enterEvent([[maybe_unused]] QEnterEvent * event) {
   this->textEffect(true);
   return;
}

void SmartLabel::leaveEvent([[maybe_unused]] QEvent * event) {
   this->textEffect(false);
   return;
}

void SmartLabel::mouseReleaseEvent(QMouseEvent * event) {
   // For the moment, we want left-click and right-click to have the same effect, so when we get a left-click event, we
   // send ourselves the right-click signal, which will then fire SmartLabel::popContextMenu().
   emit this->QWidget::customContextMenuRequested(event->pos());
   return;
}

void SmartLabel::textEffect(bool enabled) {
   // Uncomment the next command for diagnosing asserts!
//   qDebug().noquote() << Q_FUNC_INFO << "Text:" << this->text() << ", Stack trace:" << Logging::getStackTrace();
   Q_ASSERT(this->pimpl->m_initialised);

   // If there are no choices for the user to make (eg we are the label for a date), then we don't want the underline
   // effect.
   if (!UnitAndScalePopUpMenu::isAvailableFor(this->getTypeInfo())) {
      return;
   }

   QFont myFont = this->font();
   myFont.setUnderline(enabled);
   this->setFont(myFont);
   return;
}

void SmartLabel::popContextMenu(QPoint const & point) {
   Q_ASSERT(this->pimpl->m_initialised);

   //
   // Not every field has something for the user to choose.  Eg, for the moment, at least, we do not allow people to
   // choose date formats per-field.  (Although you might want to mix and match metric and imperial systems in certain
   // circumstances, it's less clear that there's a benefit to mixing and matching date formats.)
   //
   if (!UnitAndScalePopUpMenu::isAvailableFor(this->getTypeInfo())) {
      return;
   }

   QObject * calledBy = this->sender();
   if (!calledBy) {
      return;
   }

   auto const widgie = qobject_cast<QWidget*>(calledBy);
   if (!widgie) {
      return;
   }

   //
   // We always make a new context menu.  It's simpler as we couldn't always reuse an existing menu because the
   // sub-menu for relative scale needs to change when a different unit system is selected.
   //
   // NB: Although the existing menu is "owned" by this->m_parent, it is fine for us (or rather the smart pointer) to
   // delete it here.  The Qt ownership in this context merely guarantees that this->m_parent will, in its own
   // destructor, delete the menu if it still exists.
   //

   //
   // For a NonPhysicalQuantity (eg a percentage) the only thing the user can choose is the number of decimal places
   //
   if (std::holds_alternative<NonPhysicalQuantity>(*this->getTypeInfo().fieldType)) {
      auto const nonPhysicalQuantity = std::get<NonPhysicalQuantity>(*this->getTypeInfo().fieldType);
      auto const forcedDecimalPlaces = this->getForcedDecimalPlaces();
      qDebug() <<
         Q_FUNC_INFO << this->pimpl->m_labelFqName << GetLoggableName(nonPhysicalQuantity) << "forcedDecimalPlaces=" <<
         forcedDecimalPlaces;
      std::unique_ptr<QMenu> const menu = UnitAndScalePopUpMenu::create(this->pimpl->m_parent,
                                                                        nonPhysicalQuantity,
                                                                        forcedDecimalPlaces);
      std::optional<UnitAndScalePopUpMenu::Selection> const selection =
         UnitAndScalePopUpMenu::exec(*menu, widgie->mapToGlobal(point));
      if (!selection) {
         return;
      }
      UnitAndScalePopUpMenu::applySelection(*selection, *this);
      emit changedPrecision();
      return;
   }

   auto const forcedSystemOfMeasurement = this->getForcedSystemOfMeasurement();
   auto const forcedRelativeScale       = this->getForcedRelativeScale();
   auto const forcedDecimalPlaces       = this->getForcedDecimalPlaces();
   qDebug() <<
      Q_FUNC_INFO << this->pimpl->m_labelFqName << "forcedSystemOfMeasurement=" << forcedSystemOfMeasurement <<
      ", forcedRelativeScale=" << forcedRelativeScale << ", forcedDecimalPlaces=" << forcedDecimalPlaces;

   auto const physicalQuantity = this->getPhysicalQuantity();
   std::unique_ptr<QMenu> const menu = UnitAndScalePopUpMenu::create(this->pimpl->m_parent,
                                                                     physicalQuantity,
                                                                     forcedSystemOfMeasurement,
                                                                     forcedRelativeScale,
                                                                     forcedDecimalPlaces);

   // If the pop-up menu has no entries, then we can bail out here
   if (menu->actions().size() == 0) {
      qDebug() << Q_FUNC_INFO << "Nothing to show for" << this->getPhysicalQuantity();
   }

   // Show the pop-up menu and get back whatever the user selected
   std::optional<UnitAndScalePopUpMenu::Selection> const selection =
      UnitAndScalePopUpMenu::exec(*menu, widgie->mapToGlobal(point));
   if (!selection) {
      return;
   }

   // Save the current settings (which may come from system-wide defaults) for the signal below
   SmartAmounts::ScaleInfo const previousScaleInfo = this->getScaleInfo();

   // This stores the new setting, but modification of the field contents won't happen until it receives the signal
   // sent below.
   UnitAndScalePopUpMenu::applySelection(*selection, *this);

   // Remember, we need the original unit, not the new one.
   //
   // Note that the changedUnitsOrPrecision signal can also be received by other slots than the
   // SmartField::lineChanged.  This is why we use a signal and why we include the SmartAmounts::ScaleInfo data (which
   // SmartField could work out itself).
   emit changedUnitsOrPrecision(previousScaleInfo);

   return;
}