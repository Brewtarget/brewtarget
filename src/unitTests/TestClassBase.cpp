/*======================================================================================================================
 * unitTests/TestClassBase.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "unitTests/TestClassBase.h"

#include <algorithm>
#include <memory>

#include <QList>
#include <QMap>
#include <QSet>
#include <QString>

#include "database/ObjectStoreWrapper.h"
#include "model/Boil.h"
#include "model/BrewLog.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Fermentation.h"
#include "model/Folder.h"
#include "model/Hop.h"
#include "model/Mash.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/Style.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "unitTests/TestEnvironment.h"

class UnitTests::TestClassBase::impl {
public:
   //! \brief Make a note of what is already in the database
   void rememberExisting() {
      this->forEachType([this]<class NE>() {
         QSet<int> & existingIds = this->m_existingIds[ObjectStoreTyped<NE>::getInstance().name()];
         for (NE const * ne : ObjectStoreWrapper::getAllRaw<NE>()) {
            existingIds.insert(ne->key());
         }
      });
      return;
   }

   //! \brief Delete everything that wasn't there when \c rememberExisting was called
   void deleteNew() {
      // Recipes can refer to each other, which would otherwise stop some of them from being deleted
      for (Recipe * recipe : ObjectStoreWrapper::getAllRaw<Recipe>()) {
         recipe->setAncestorId(recipe->key(), false);
      }

      this->forEachType([this]<class NE>() {
         QSet<int> const existingIds = this->m_existingIds.value(ObjectStoreTyped<NE>::getInstance().name());
         QList<std::shared_ptr<NE>> objects = ObjectStoreWrapper::getAll<NE>();
         // Newest first, so that folders get deleted before the ones that contain them
         std::sort(objects.begin(),
                   objects.end(),
                   [](auto const & lhs, auto const & rhs) { return lhs->key() > rhs->key(); });
         for (auto const & object : objects) {
            // Deleting one thing can result in others being deleted (eg a recipe's mash), which sets their ID to -1
            if (object->key() > 0 && !existingIds.contains(object->key())) {
               ObjectStoreWrapper::hardDelete(object);
            }
         }
      });
      return;
   }

private:
   /**
    * \brief Call the supplied templated lambda for each type of object we need to deal with.  The order matters because
    *        we can't delete something that is still being used by something else.  We don't need to include things that
    *        get deleted along with whatever owns them (eg mash steps, brew logs).
    */
   template<class Function> static void forEachType(Function && function) {
      function.template operator()<StockPurchaseFermentable>();
      function.template operator()<StockPurchaseHop        >();
      function.template operator()<StockPurchaseMisc       >();
      function.template operator()<StockPurchaseYeast      >();
      function.template operator()<Recipe                  >();
      function.template operator()<Mash                    >();
      function.template operator()<Boil                    >();
      function.template operator()<Fermentation            >();
      function.template operator()<Equipment               >();
      function.template operator()<Fermentable             >();
      function.template operator()<Hop                     >();
      function.template operator()<Misc                    >();
      function.template operator()<Style                   >();
      function.template operator()<Water                   >();
      function.template operator()<Yeast                   >();
      function.template operator()<Folder<Recipe      >    >();
      function.template operator()<Folder<Mash        >    >();
      function.template operator()<Folder<Boil        >    >();
      function.template operator()<Folder<Fermentation>    >();
      function.template operator()<Folder<Equipment   >    >();
      function.template operator()<Folder<Fermentable >    >();
      function.template operator()<Folder<Hop         >    >();
      function.template operator()<Folder<Misc        >    >();
      function.template operator()<Folder<Style       >    >();
      function.template operator()<Folder<Water       >    >();
      function.template operator()<Folder<Yeast       >    >();
      return;
   }

   //! Key is the name of the class of object
   QMap<QString, QSet<int>> m_existingIds;
};

UnitTests::TestClassBase::TestClassBase() : QObject(), pimpl{std::make_unique<impl>()} {
   return;
}

UnitTests::TestClassBase::~TestClassBase() = default;

void UnitTests::TestClassBase::initTestClass() {
   return;
}

void UnitTests::TestClassBase::cleanupTestClass() {
   return;
}

void UnitTests::TestClassBase::initTestCase() {
   // See comment in header file for why we need to do this here
   TestEnvironment::useApplicationLogging();
   this->pimpl->rememberExisting();
   this->initTestClass();
   return;
}

void UnitTests::TestClassBase::cleanupTestCase() {
   this->cleanupTestClass();
   this->pimpl->deleteNew();
   return;
}
