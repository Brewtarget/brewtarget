/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/Mash.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Mattias Måhl <mattias@kejsarsten.com>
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
#include "model/Mash.h"

#include <iostream>
#include <string>

#include <QObject>

#include "MashAutoAdjuster.h"
#include "database/ObjectStoreWrapper.h"
#include "model/Folder.h"
#include "model/MashStep.h"
#include "model/NamedParameterBundle.h"
#include "model/Recipe.h"
#include "model/RecipeUtils.h"
#include "utils/AutoCompare.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_Mash.cpp"
#endif

QString Mash::localisedName() { return tr("Mash"); }
QString Mash::localisedName_keptInSync           () { return tr("Automatically Adjust"     ); }
QString Mash::localisedName_grainTemp_c          () { return tr("Initial Grain Temperature"); }
QString Mash::localisedName_notes                () { return tr("Notes"                    ); }
QString Mash::localisedName_firstSpargePh        () { return tr("Sparge pH"                ); }
QString Mash::localisedName_firstSpargeTemp_c    () { return tr("Sparge Temperature"       ); }
QString Mash::localisedName_totalMashWater_l     () { return tr("Mash Water"               ); } // Shorter than "Total Mash Water"
QString Mash::localisedName_totalTime_mins       () { return tr("Total Time"               ); }
QString Mash::localisedName_initialTunTemp_c     () { return tr("Tun Temperature"          ); }

bool Mash::compareWith(NamedEntity const & other, QList<BtStringConst const *> * propertiesThatDiffer) const {
   // Base class (NamedEntity) will have ensured this cast is valid
   Mash const & rhs = static_cast<Mash const &>(other);
   // Base class will already have ensured names are equal
   return (
      AUTO_PROPERTY_COMPARE(this, rhs, m_grainTemp_c          , PropertyNames::Mash::grainTemp_c          , propertiesThatDiffer) &&
      // We deliberately don't compare m_initialTunTemp_c -- see comment in model/Mash.h
      // Parent classes have to be equal too
      this->FolderPropertyBase<Mash>             ::doCompareWith(rhs, propertiesThatDiffer) &&
      this->LockablePropertyBase<Mash>::doCompareWith(rhs, propertiesThatDiffer) &&
      this->StepOwnerBase<Mash, MashStep>::doCompareWith(rhs, propertiesThatDiffer)
   );
}

ObjectStore & Mash::getObjectStoreTypedInstance() const {
   return ObjectStoreTyped<Mash>::getInstance();
}

TypeLookup const Mash::typeLookup {
   "Mash",
   {
      PROPERTY_TYPE_LOOKUP_ENTRY(Mash, keptInSync           , m_keptInSync           , BOOL_INFO_NO_YES                          ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Mash, grainTemp_c          , m_grainTemp_c          , Measurement::PhysicalQuantity::Temperature, DisplayInfo::Precision{1}),
      PROPERTY_TYPE_LOOKUP_ENTRY(Mash, notes                , m_notes                ,           NonPhysicalQuantity::String     ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Mash, firstSpargeTemp_c    , firstSpargeTemp_c      , Measurement::PhysicalQuantity::Temperature),
      PROPERTY_TYPE_LOOKUP_NO_MV(Mash, firstSpargePh        , firstSpargePh          , Measurement::PhysicalQuantity::Acidity    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Mash, initialTunTemp_c     , m_initialTunTemp_c     , Measurement::PhysicalQuantity::Temperature),
      PROPERTY_TYPE_LOOKUP_NO_MV(Mash, totalMashWater_l     , totalMashWater_l       , Measurement::PhysicalQuantity::Volume     , DisplayInfo::Precision{1}), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Mash, totalTime_mins       , totalTime_mins         , Measurement::PhysicalQuantity::Time       , DisplayInfo::Precision{0}), // Calculated, not in DB
   },
   // Parent classes lookup
   {&NamedEntity::typeLookup,
    std::addressof(FolderPropertyBase<Mash>::typeLookup),
    std::addressof(LockablePropertyBase<Mash>::typeLookup),
    std::addressof(StepOwnerBase<Mash, MashStep>::typeLookup)}
};
static_assert(std::is_base_of<FolderPropertyBase<Mash>, Mash>::value);

//==================================================== CONSTRUCTORS ====================================================

Mash::Mash(QString name) :
   NamedEntity{name},
   FolderPropertyBase<Mash>{},
   LockablePropertyBase<Mash>{},
   StepOwnerBase<Mash, MashStep>{},
   m_grainTemp_c          {20.0},
   m_notes                {""  },
   m_initialTunTemp_c     {std::nullopt},
   m_keptInSync           {false} {

   CONSTRUCTOR_END
   return;
}

Mash::Mash(NamedParameterBundle const & namedParameterBundle) :
   NamedEntity                {namedParameterBundle},
   FolderPropertyBase<Mash>{namedParameterBundle},
   LockablePropertyBase<Mash>{namedParameterBundle},
   StepOwnerBase<Mash, MashStep>{},
   SET_REGULAR_FROM_NPB(m_grainTemp_c          , namedParameterBundle, PropertyNames::Mash::grainTemp_c          ),
   SET_REGULAR_FROM_NPB(m_notes                , namedParameterBundle, PropertyNames::Mash::notes                , ""),
   SET_REGULAR_FROM_NPB(m_initialTunTemp_c     , namedParameterBundle, PropertyNames::Mash::initialTunTemp_c     ),
   SET_REGULAR_FROM_NPB(m_keptInSync           , namedParameterBundle, PropertyNames::Mash::keptInSync           , false) {

   //
   // TUN_TEMP is a required field in BeerXML, and Brewtarget 5.1.x and earlier wrote 0°C when it was not set (because
   // that's what the old Mash default constructor set it to).  As in the database migration to schema 21 (see
   // DatabaseSchemaHelper.cpp), we treat exactly 0°C as "not set", so that an imported recipe gives the same strike
   // temperature as its migrated database equivalent, rather than one calculated as though the tun had to be heated up
   // from freezing point.
   //
   if (this->m_initialTunTemp_c && *this->m_initialTunTemp_c == 0.0) {
      this->m_initialTunTemp_c = std::nullopt;
   }

   CONSTRUCTOR_END
   return;
}

Mash::Mash(Mash const & other) :
   NamedEntity{other},
   FolderPropertyBase<Mash>{other},
   LockablePropertyBase<Mash>{other},
   StepOwnerBase<Mash, MashStep>{other},
   m_grainTemp_c          {other.m_grainTemp_c          },
   m_notes                {other.m_notes                },
   m_initialTunTemp_c     {other.m_initialTunTemp_c     },
   m_keptInSync           {other.m_keptInSync           } {

   CONSTRUCTOR_END
   return;
}

Mash::~Mash() = default;

//============================================= "GETTER" MEMBER FUNCTIONS ==============================================
double                Mash::grainTemp_c          () const { return this->m_grainTemp_c          ; }
QString               Mash::notes                () const { return this->m_notes                ; }
std::optional<double> Mash::initialTunTemp_c     () const { return this->m_initialTunTemp_c     ; }
bool                  Mash::keptInSync               () const { return this->m_keptInSync              ; }

//============================================= "SETTER" MEMBER FUNCTIONS ==============================================
void Mash::setGrainTemp_c          (double                const   val) { SET_AND_NOTIFY(PropertyNames::Mash::grainTemp_c          , this->m_grainTemp_c          , val                                              ); return; }
void Mash::setNotes                (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Mash::notes                , this->m_notes                , val                                              ); return; }
void Mash::setInitialTunTemp_c     (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Mash::initialTunTemp_c     , this->m_initialTunTemp_c     , val                                              ); return; }
void Mash::setKeptInSync               (bool                  const   val) { SET_AND_NOTIFY(PropertyNames::Mash::keptInSync           , this->m_keptInSync           , val                                              ); return; }

// === other methods ===
std::optional<double> Mash::firstSpargeTemp_c() const {
   for (auto const & step : this->mashSteps()) {
      if (step->isSparge()) {
         //
         // Usually the temperature of the sparge water isn't the same as the temperature we want the grain bed to
         // reach.  But, if we don't know the former, the latter is the best we can do.
         //
         auto const infuseTemp_c = step->infuseTemp_c();
         return (infuseTemp_c && *infuseTemp_c > 0.0) ? infuseTemp_c : step->startTemp_c();
      }
   }
   return std::nullopt;
}

std::optional<double> Mash::firstSpargePh() const {
   for (auto const & step : this->mashSteps()) {
      if (step->isSparge()) {
         return step->startAcidity_pH();
      }
   }
   return std::nullopt;
}

double Mash::totalMashWater_l() const {
   double waterAdded_l = 0.0;

   for (auto step : this-> mashSteps()) {
      if (step->isInfusion()) {
         waterAdded_l += step->amount_l();
      }
   }

   return waterAdded_l;
}

double Mash::totalInfusionAmount_l() const {
   double waterAdded_l = 0.0;

   for (auto const & step :  this->mashSteps()) {
      if (step->isInfusion() && !step->isSparge() ) {
         waterAdded_l += step->amount_l();
      }
   }

   return waterAdded_l;
}

double Mash::totalSpargeAmount_l() const {
   double waterAdded_l = 0.0;

   for (auto const & step : this->mashSteps()) {
      if (step->isSparge()) {
         waterAdded_l += step->amount_l();
      }
   }

   return waterAdded_l;
}

double Mash::totalTime_mins() const {
   double totalTime = 0.0;
   for (auto const & step : this->mashSteps()) {
      // See comment in model/Mash.h for why we don't count souring steps
      if (!step->isSouring()) {
         totalTime += step->stepTime_mins();
      }
   }
   return totalTime;
}

bool Mash::hasSparge() const {
   for (auto step : this->mashSteps()) {
      if (step->isSparge()) {
         return true;
      }
   }
   return false;
}

std::optional<double> Mash::finalRestTemp_c() const {
   QList<std::shared_ptr<MashStep>> restSteps;
   for (auto const & step : this->mashSteps()) {
      if (step->isSparge() || step->isWortSouring()) {
         break;
      }
      if (!step->isSouring()) {
         restSteps.append(step);
      }
   }
   if (restSteps.isEmpty()) {
      return std::nullopt;
   }

   if (restSteps.size() > 1 && restSteps.last()->startTemp_c() >= Mash::mashOutMinTemp_c) {
      restSteps.removeLast();
   }
   MashStep const & lastStep = *restSteps.last();
   return lastStep.endTemp_c().value_or(lastStep.startTemp_c());
}

void Mash::acceptSetMemberChange(QMetaProperty prop, QVariant val) {
   QObject * const signalSender = this->sender();
   this->doAcceptSetMemberChange(signalSender, prop, val);

   //
   // If we are kept in sync with our recipe, then a change to one of the things in a step that the mash calculation
   // uses as an input (eg the step temperature, or a pinned amount) means we need adjusting.  We do this here, rather
   // than in Recipe::acceptChangeToContainedObject (which handles the other things that trigger an adjustment),
   // because the signal the recipe gets from us about a change to a step doesn't say which step or which property.
   //
   // Changes to the outputs of the calculation (eg an amount that is not pinned) must not trigger an adjustment, not
   // least as it is the adjustment that makes them.  See MashAutoAdjuster::affectsAdjustment.  (When the user types
   // in a new value for one of the outputs, it gets pinned -- see MashStepTableModel::setData -- which makes it an
   // input.)
   //
   if (this->m_keptInSync && !MashAutoAdjuster::isApplying()) {
      MashStep const * const mashStep = qobject_cast<MashStep const *>(signalSender);
      if (mashStep && mashStep->ownerId() == this->key() &&
          MashAutoAdjuster::affectsAdjustment(*mashStep, prop.name())) {
         // MashAutoAdjuster::autoAdjust will check that we are used by exactly one recipe
         for (Recipe * recipe : RecipeUtils::recipesUsing(*this)) {
            recipe->scheduleMashAutoAdjust();
         }
      }
   }
   return;
}

// This class supports NamedEntity::numRecipesUsedIn
IMPLEMENT_NUM_RECIPES_USED_IN(Mash)

// Boilerplate code for FolderPropertyBase
FOLDER_BASE_COMMON_CODE(Mash)

// Boilerplate code for LockablePropertyBase
LOCKABLE_BASE_COMMON_CODE(Mash)

// Insert boiler-plate wrapper functions that call down to StepOwnerBase
STEP_OWNER_COMMON_CODE(Mash, mash)