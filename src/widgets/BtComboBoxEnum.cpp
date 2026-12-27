/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * widgets/BtComboBoxEnum.cpp is part of Brewtarget, and is copyright the following authors 2023-2026:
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
#include "widgets/BtComboBoxEnum.h"

#include <QEvent>

#include "widgets/SmartLineEdit.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_BtComboBoxEnum.cpp"
#endif

// This private implementation class holds all private non-virtual members of BtComboBoxEnum
class BtComboBoxEnum::impl {
public:
   impl(BtComboBoxEnum & self) :
      m_self              {self },
      m_initialised       {false},
      m_editorName        {"Uninitialised m_editorName!"    },
      m_comboBoxName      {"Uninitialised m_comboBoxName!"  },
      m_comboBoxFqName    {"Uninitialised m_comboBoxFqName!"},
      m_nameMapping       {nullptr},
      m_displayNameMapping{nullptr},
      m_typeInfo          {nullptr},
      m_controlledFields  {} {
      return;
   }

   ~impl() = default;

   /**
    * \brief Does the parts of initialisation that are common to both versions of \c BtComboBoxEnum::init.  Needs to be
    *        called after \c m_typeInfo and \c m_controlledFields have been set (if they are going to be).
    */
   void init(char const * const             editorName        ,
             char const * const             comboBoxName      ,
             char const * const             comboBoxFqName    ,
             EnumStringMapping      const & nameMapping       ,
             EnumDisplayNameMapping const & displayNameMapping,
             std::vector<int>       const * restrictTo        ) {
      this->m_editorName         =  editorName        ;
      this->m_comboBoxName       =  comboBoxName      ;
      this->m_comboBoxFqName     =  comboBoxFqName    ;
      this->m_nameMapping        = &nameMapping       ;
      this->m_displayNameMapping = &displayNameMapping;

      // It's a coding error if we already have any items in the combo box.  (This could eg happen if any were defined in
      // the .ui file.)
      Q_ASSERT(0 == this->m_self.count());

      // If this is an optional enum, then we need a blank value.  (See isOptional() for why this does not apply when we
      // are controlling the physical quantity of other fields.)
      if (this->m_self.isOptional()) {
         this->m_self.addItem("", "");
      }

      // It's a coding error if the two enum mappings do not have the same number of entries
      auto const numEnumVals = this->m_nameMapping->size();
      Q_ASSERT(this->m_displayNameMapping->size() == numEnumVals);
      if (restrictTo) {
         for (int const enumVal : *restrictTo) {
            this->addEnumVal(enumVal);
         }
      } else {
         for (int enumVal = 0; enumVal < numEnumVals; ++enumVal) {
            this->addEnumVal(enumVal);
         }
      }

      //
      // By default, a QComboBox "will adjust to its contents the first time it is shown", which means that, on some
      // platforms at least, if it somehow gets shown before it is populated, then it will be far too narrow.
      //
      this->m_self.setSizeAdjustPolicy(QComboBox::AdjustToContents);

      this->m_initialised = true;
      return;
   }

   void addEnumVal(int const enumVal) {
      this->m_self.addItem(*this->m_displayNameMapping->enumAsIntToValue(enumVal),
                           *this->m_nameMapping       ->enumAsIntToValue(enumVal));
      return;
   }

   BtComboBoxEnum &             m_self              ;
   bool                         m_initialised       ;
   char const *                 m_editorName        ;
   char const *                 m_comboBoxName      ;
   char const *                 m_comboBoxFqName    ;
   EnumStringMapping      const * m_nameMapping       ;
   EnumDisplayNameMapping const * m_displayNameMapping;
   //! Null if the enum is not a property of a model class
   TypeInfo          const *    m_typeInfo          ;
   std::vector<SmartLineEdit *> m_controlledFields  ;

};

BtComboBoxEnum::BtComboBoxEnum(QWidget * parent) :
   QComboBox{parent},
   pimpl {std::make_unique<impl>(*this)} {
   // QOverload is needed on next line because the signal currentIndexChanged is overloaded in QComboBox - see
   // https://doc.qt.io/qt-5/qcombobox.html#currentIndexChanged
   connect(this, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BtComboBoxEnum::onIndexChanged);
   return;
}

BtComboBoxEnum::~BtComboBoxEnum() = default;

void BtComboBoxEnum::init(char const * const             editorName        ,
                          char const * const             comboBoxName      ,
                          char const * const             comboBoxFqName    ,
                          EnumStringMapping      const & nameMapping       ,
                          EnumDisplayNameMapping const & displayNameMapping,
                          TypeInfo               const & typeInfo          ,
                          std::vector<int>       const * restrictTo        ,
                          std::vector<SmartLineEdit *>   controlledFields  ) {
//   qDebug() << Q_FUNC_INFO << comboBoxFqName << ":" << typeInfo;

   // It's a coding error to call init twice
   Q_ASSERT(!this->pimpl->m_initialised);

   // It's a coding error if the type we're displaying is not an enum -- unless it's the special case of a
   // Measurement::ChoiceOfPhysicalQuantity-restricted Measurement::Amount value
   Q_ASSERT(typeInfo.isEnum() ||
            (typeInfo.fieldType && holds_alternative<Measurement::ChoiceOfPhysicalQuantity>(*typeInfo.fieldType)));

   // If we are dealing with Measurement::ChoiceOfPhysicalQuantity, then there usually needs to be a controlled field
   // UNLESS we are in a table model.
//   Q_ASSERT(typeInfo.isEnum() == (controlledField == nullptr));

   this->pimpl->m_typeInfo           = &typeInfo          ;
   this->pimpl->m_controlledFields   =  controlledFields  ;
   this->pimpl->init(editorName, comboBoxName, comboBoxFqName, nameMapping, displayNameMapping, restrictTo);

   // In the special case where we're handling Measurement::ChoiceOfPhysicalQuantity, we need to pick up the right
   // initial value
   if (this->pimpl->m_controlledFields.size() > 0) {
      this->autoSetFromControlledField();
   }

   return;
}

void BtComboBoxEnum::init(char const * const             editorName        ,
                          char const * const             comboBoxName      ,
                          char const * const             comboBoxFqName    ,
                          EnumStringMapping      const & nameMapping       ,
                          EnumDisplayNameMapping const & displayNameMapping,
                          std::vector<int>       const * restrictTo        ) {
   // It's a coding error to call init twice
   Q_ASSERT(!this->pimpl->m_initialised);

   this->pimpl->init(editorName, comboBoxName, comboBoxFqName, nameMapping, displayNameMapping, restrictTo);
   return;
}

void BtComboBoxEnum::autoSetFromControlledField() {
   // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//   qDebug().noquote() <<
//      Q_FUNC_INFO << this->pimpl->m_comboBoxFqName << ":" << this->pimpl->m_typeInfo->fieldType <<
//      Logging::getStackTrace();

   // It's a coding error to call this when there is no controlled field
   Q_ASSERT(this->pimpl->m_controlledFields.size() > 0);

   // Equally it's a coding error if we have a controlled field for anything other than choice of physical quantity
   Q_ASSERT(holds_alternative<Measurement::ChoiceOfPhysicalQuantity>(*this->pimpl->m_typeInfo->fieldType));

   // We pick the PhysicalQuantity up from the first controlled field (and assume the others are the same!)
   Measurement::PhysicalQuantity const physicalQuantity = this->pimpl->m_controlledFields[0]->getPhysicalQuantity();

   // Uncomment the next statement for diagnosing asserts!
//   qDebug() <<
//      Q_FUNC_INFO << "TypeInfo:" << this->pimpl->m_typeInfo->fieldType << ", physicalQuantity: " << physicalQuantity;

   this->setValue(static_cast<int>(physicalQuantity));
   return;
}


[[nodiscard]] bool BtComboBoxEnum::isOptional() const {
   //
   // When we are choosing the physical quantity (eg mass or volume) of some other field(s), it is those other fields
   // that can be optional (eg Yeast::packetSize), not the choice of physical quantity.  (If the other field is not set,
   // its physical quantity is irrelevant.)  So, in that case, there should never be a blank option.
   //
   // NB: This is called from init(), so we can't assert that m_initialised is set
   //
   return this->pimpl->m_typeInfo &&
          this->pimpl->m_typeInfo->isOptional() &&
          this->pimpl->m_controlledFields.empty();
}

void BtComboBoxEnum::setNull() {
   this->setCurrentIndex(0);
   // For an optional field, it's a coding error if the first value is not empty string
   Q_ASSERT(this->currentData().toString().isEmpty());
   return;
}

void BtComboBoxEnum::setValue(int value) {
   Q_ASSERT(this->pimpl->m_initialised);
   this->setCurrentIndex(this->findData(this->pimpl->m_nameMapping->enumToValue(value)));
   // It's a coding error if we have an empty string here
   Q_ASSERT(!this->currentData().toString().isEmpty());
   return;
}


void BtComboBoxEnum::setDefault() {
   this->setCurrentIndex(0);
   return;
}

void BtComboBoxEnum::setFromVariant(QVariant const & value) {
   Q_ASSERT(this->pimpl->m_initialised);
   // We assume the QVariant holds an int or an optional int, as we do for serialisation etc, as otherwise it gets hard
   // to handle strongly-typed enums generically at runtime.
   if (this->isOptional()) {
      auto vv {value.value<std::optional<int>>()};
      if (vv) {
         this->setValue(*vv);
      } else {
         this->setNull();
      }
   } else {
      this->setValue(value.value<int>());
   }
   return;
}

QVariant BtComboBoxEnum::getAsVariant() const {
   Q_ASSERT(this->pimpl->m_initialised);
   if (this->isOptional()) {
      return QVariant::fromValue(this->getOptIntValue());
   }
   return QVariant::fromValue(this->getNonOptIntValue());
}

[[nodiscard]] std::optional<int> BtComboBoxEnum::getOptIntValue() const {
   Q_ASSERT(this->pimpl->m_initialised);
   QString const rawValue = this->currentData().toString();
   if (rawValue.isEmpty()) {
      Q_ASSERT(this->isOptional());
      return std::nullopt;
   }

   // It's a coding error if we don't recognise the values in our own combo boxes
   auto value = this->pimpl->m_nameMapping->stringToEnumAsInt(rawValue);
   Q_ASSERT(value);
   return value;
}

[[nodiscard]] int BtComboBoxEnum::getNonOptIntValue() const {
   Q_ASSERT(this->pimpl->m_initialised);
   QString const rawValue = this->currentData().toString();
   Q_ASSERT(!rawValue.isEmpty());

   // It's a coding error if we don't recognise the values in our own combo boxes
   auto value = this->pimpl->m_nameMapping->stringToEnumAsInt(rawValue);
   Q_ASSERT(value);
   return *value;
}

void BtComboBoxEnum::changeEvent(QEvent * event) {
   if (event->type() == QEvent::LanguageChange && this->pimpl->m_initialised) {
      //
      // We don't need to repopulate the combo box, just update the display text of each item.  The item data (the
      // serialisation string for the enum value) is unchanged, so the current selection stays the same, and, since
      // setItemText() does not change the current index, we don't emit currentIndexChanged.
      //
      for (int index = 0; index < this->count(); ++index) {
         QString const rawValue = this->itemData(index).toString();
         if (rawValue.isEmpty()) {
            // This is the blank entry for an optional enum, so there's nothing to translate
            continue;
         }
         std::optional<int> const enumValue = this->pimpl->m_nameMapping->stringToEnumAsInt(rawValue);
         // It's a coding error if we don't recognise the values in our own combo boxes
         Q_ASSERT(enumValue);
         if (enumValue) {
            this->setItemText(index, this->pimpl->m_displayNameMapping->enumToValue(*enumValue));
         }
      }
   }
   this->QComboBox::changeEvent(event);
   return;
}

void BtComboBoxEnum::onIndexChanged([[maybe_unused]] int const index) {
   if (this->pimpl->m_initialised && this->pimpl->m_controlledFields.size() > 0) {
      // Uncomment the next statement for diagnosing asserts!
//      qDebug() <<
//         Q_FUNC_INFO << "index:" << index << ", raw value:" << this->currentData() << ", decodes to: " <<
//         this->getOptIntValue();
      std::optional<int> const rawPhysicalQuantity = this->getOptIntValue();
      if (rawPhysicalQuantity) {
         Measurement::PhysicalQuantity const physicalQuantity =
            static_cast<Measurement::PhysicalQuantity>(*rawPhysicalQuantity);
         for (auto controlledField : this->pimpl->m_controlledFields) {
            controlledField->selectPhysicalQuantity(physicalQuantity);
         }
      }
   }
   return;
}