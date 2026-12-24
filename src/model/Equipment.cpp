/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/Equipment.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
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
#include "model/Equipment.h"

#include <algorithm>  // std::copy_n
#include <cmath>      // std::abs
#include <cstddef>    // std::size_t

#include "database/ObjectStoreWrapper.h"
#include "model/Folder.h"
#include "model/NamedParameterBundle.h"
#include "model/Recipe.h"
#include "utils/AutoCompare.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_Equipment.cpp"
#endif

namespace {
   /**
    * \brief Comparison of hop absorption rates for \c Equipment::compareWith.
    *
    *        BeerXML and BeerJSON have no hop absorption fields, so equipment read from them has the rates not set.  So,
    *        when we are looking for a duplicate (eg on import), a rate that is not set on one side matches any value on
    *        the other.  Otherwise re-importing equipment the user already has, or a recipe that uses it, would create a
    *        duplicate, as existing equipment was given rates of 0 when we added them (see migrate_to_24 in
    *        DatabaseSchemaHelper.cpp).  When we are listing the properties that differ, we still list a set rate versus
    *        a not-set one.
    */
   bool hopAbsorptionMatches(std::optional<double> const & lhs,
                             std::optional<double> const & rhs,
                             bool const listingDifferences) {
      if (!listingDifferences && (!lhs || !rhs)) {
         return true;
      }
      return Utils::AutoCompare(lhs, rhs);
   }

   /**
    * \brief You can't pass `char const *` as a template parameter.  This struct is the standard workaround.
    * @tparam N
    */
   template<std::size_t N>
   struct FixedString {
      char value[N];
      constexpr FixedString(char const (&str)[N]) {
         std::copy_n(str, N, value);
      }
   };

   /**
    * \brief Rather than write out the same logic several times in \c Equipment::clearUnusedOptionalVessels(), we have a
    *        template function lambda that takes the getters and setters for the vessel attributes.  (And with the magic
    *        of template type deduction we don't even need to specify all the function pointer types.)  Some vessels
    *        don't have weight or specific heat, in which case we pass nullptr.
    *
    * \return \c true if we changed anything, \c false if we didn't
    */
   template<FixedString vesselName,
            auto getVolume      ,
            auto getLoss        ,
            auto setLoss        ,
            auto getWeight      , // Can be nullptr,
            auto setWeight      , // Can be nullptr,
            auto getSpecificHeat, // Can be nullptr,
            auto setSpecificHeat, // Can be nullptr,
            auto getType        ,
            auto setType        ,
            auto getNotes       ,
            auto setNotes       >
   bool clearIfUnused(Equipment & equipment) {
      if ((equipment.*getVolume)() > 0.0) {
         return false;
      }

      bool vesselChanged = false;

      if ((equipment.*getLoss)() != 0.0) {
         (equipment.*setLoss)(0.0);
         vesselChanged = true;
      }

      if constexpr (getWeight != nullptr) {
         if ((equipment.*getWeight)()) {
            (equipment.*setWeight)(std::nullopt);
            vesselChanged = true;
         }
      }

      if constexpr (getSpecificHeat != nullptr) {
         if ((equipment.*getSpecificHeat)()) {
            (equipment.*setSpecificHeat)(std::nullopt);
            vesselChanged = true;
         }
      }

      if constexpr (getType != nullptr) {
         if (!(equipment.*getType)().isEmpty()) {
            (equipment.*setType)("");
            vesselChanged = true;
         }
      }

      if constexpr (getNotes != nullptr) {
         if (!(equipment.*getNotes)().isEmpty()) {
            (equipment.*setNotes)("");
            vesselChanged = true;
         }
      }

      if (vesselChanged) {
         qDebug() <<
            Q_FUNC_INFO << equipment << "Clearing attributes of" << vesselName.value << "as it has zero volume";
         return true;
      }

      return false;
   }

}

QString Equipment::localisedName                            () { return tr("Equipment"); }
QString Equipment::localisedName_agingVesselLoss_l          () { return tr("Aging Vessel Loss"          ); }
QString Equipment::localisedName_agingVesselNotes           () { return tr("Aging Vessel Notes"         ); }
QString Equipment::localisedName_agingVesselType            () { return tr("Aging Vessel Type"          ); }
QString Equipment::localisedName_agingVesselVolume_l        () { return tr("Aging Vessel Volume"        ); }
QString Equipment::localisedName_boilingPoint_c             () { return tr("Boiling Point"              ); }
QString Equipment::localisedName_evapRate_pctHr             () { return tr("Evaporation Rate"           ); }
QString Equipment::localisedName_fvBatchSize_l       () { return tr("Default Batch Size"         ); }
QString Equipment::localisedName_fvLoss_l            () { return tr("Fermentor Loss"             ); }
QString Equipment::localisedName_fvNotes             () { return tr("Fermentor Notes"            ); }
QString Equipment::localisedName_fvType              () { return tr("Fermentor Type"             ); }
QString Equipment::localisedName_fvVolume_l          () { return tr("Fermentor Volume"           ); }
QString Equipment::localisedName_hltLoss_l                  () { return tr("HLT Loss"                   ); }
QString Equipment::localisedName_hltNotes                   () { return tr("HLT Notes"                  ); }
QString Equipment::localisedName_hltSpecificHeat_calGC      () { return tr("HLT Specific Heat"          ); }
QString Equipment::localisedName_hltType                    () { return tr("HLT Type"                   ); }
QString Equipment::localisedName_hltVolume_l                () { return tr("HLT Volume"                 ); }
QString Equipment::localisedName_hltWeight_kg               () { return tr("HLT Weight"                 ); }
QString Equipment::localisedName_hopUtilization_pct         () { return tr("Hop Utilization"            ); }
QString Equipment::localisedName_kettleBoilSize_l           () { return tr("Default Pre-Boil Size"      ); }
QString Equipment::localisedName_kettleEvaporationPerHour_l () { return tr("Kettle Evaporation Per Hour"); }
QString Equipment::localisedName_kettleInternalDiameter_cm  () { return tr("Kettle Internal Diameter"   ); }
QString Equipment::localisedName_kettleNotes                () { return tr("Kettle Notes"               ); }
QString Equipment::localisedName_kettleOpeningDiameter_cm   () { return tr("Kettle Opening Diameter"    ); }
QString Equipment::localisedName_kettleOutflowPerMinute_l   () { return tr("Kettle Outflow Per Minute"  ); }
QString Equipment::localisedName_kettleSpecificHeat_calGC   () { return tr("Kettle Specific Heat"       ); }
QString Equipment::localisedName_kettleTrubChillerLoss_l    () { return tr("Kettle Trub Chiller Loss"   ); }
QString Equipment::localisedName_kettleType                 () { return tr("Kettle Type"                ); }
QString Equipment::localisedName_kettleVolume_l             () { return tr("Kettle Volume"              ); }
QString Equipment::localisedName_kettleWeight_kg            () { return tr("Kettle Weight"              ); }
QString Equipment::localisedName_lauterTunDeadspaceLoss_l   () { return tr("Lauter Tun Deadspace Loss"  ); }
QString Equipment::localisedName_lauterTunNotes             () { return tr("Lauter Tun Notes"           ); }
QString Equipment::localisedName_lauterTunSpecificHeat_calGC() { return tr("Lauter Tun Specific Heat"   ); }
QString Equipment::localisedName_lauterTunType              () { return tr("Lauter Tun Type"            ); }
QString Equipment::localisedName_lauterTunVolume_l          () { return tr("Lauter Tun Volume"          ); }
QString Equipment::localisedName_lauterTunWeight_kg         () { return tr("Lauter Tun Weight"          ); }
QString Equipment::localisedName_foundationVolume_l         () { return tr("Foundation Volume"          ); }
QString Equipment::localisedName_grainAbsorption_LKg        () { return tr("Grain Absorption"           ); }
QString Equipment::localisedName_hopAbsorptionLeaf_LKg      () { return tr("Hop Absorption (Leaf)"      ); }
QString Equipment::localisedName_hopAbsorptionPellet_LKg    () { return tr("Hop Absorption (Pellets)"   ); }
QString Equipment::localisedName_mashTunLoss_l              () { return tr("Mash Tun Loss"              ); }
QString Equipment::localisedName_mashTunNotes               () { return tr("Mash Tun Notes"             ); }
QString Equipment::localisedName_mashTunSpecificHeat_calGC  () { return tr("Mash Tun Specific Heat"     ); }
QString Equipment::localisedName_mashTunType                () { return tr("Mash Tun Type"              ); }
QString Equipment::localisedName_mashTunVolume_l            () { return tr("Mash Tun Volume"            ); }
QString Equipment::localisedName_mashTunWeight_kg           () { return tr("Mash Tun Weight"            ); }
QString Equipment::localisedName_packagingVesselLoss_l      () { return tr("Packaging Vessel Loss"      ); }
QString Equipment::localisedName_packagingVesselNotes       () { return tr("Packaging Vessel Notes"     ); }
QString Equipment::localisedName_packagingVesselType        () { return tr("Packaging Vessel Type"      ); }
QString Equipment::localisedName_packagingVesselVolume_l    () { return tr("Packaging Vessel Volume"    ); }
QString Equipment::localisedName_topUpKettle_l              () { return tr("Top Up Kettle"              ); }
QString Equipment::localisedName_topUpWater_l               () { return tr("Top Up Water"               ); }

bool Equipment::compareWith(NamedEntity const & other, QList<BtStringConst const *> * propertiesThatDiffer) const {
   // Base class (NamedEntity) will have ensured this cast is valid
   Equipment const & rhs = static_cast<Equipment const &>(other);
   // Base class will already have ensured names are equal
   return (
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleBoilSize_l          , PropertyNames::Equipment::kettleBoilSize_l          , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_fvBatchSize_l             , PropertyNames::Equipment::fvBatchSize_l             , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_mashTunVolume_l           , PropertyNames::Equipment::mashTunVolume_l           , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_mashTunWeight_kg          , PropertyNames::Equipment::mashTunWeight_kg          , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_mashTunSpecificHeat_calGC , PropertyNames::Equipment::mashTunSpecificHeat_calGC , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_topUpWater_l              , PropertyNames::Equipment::topUpWater_l              , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleTrubChillerLoss_l   , PropertyNames::Equipment::kettleTrubChillerLoss_l   , propertiesThatDiffer) &&
      // We don't compare m_evapRate_pctHr as we never use it: per comments in evapRate_pctHr() and setEvapRate_pctHr(), it
      // follows from kettleEvaporationPerHour_l and kettleBoilSize_l.  If we did compare it, equipment read in from a
      // dotBeer file (where we only have kettleEvaporationPerHour_l) would never match equipment created in the program.
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleEvaporationPerHour_l, PropertyNames::Equipment::kettleEvaporationPerHour_l, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_lauterTunDeadspaceLoss_l  , PropertyNames::Equipment::lauterTunDeadspaceLoss_l  , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_topUpKettle_l             , PropertyNames::Equipment::topUpKettle_l             , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_hopUtilization_pct        , PropertyNames::Equipment::hopUtilization_pct        , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleNotes               , PropertyNames::Equipment::kettleNotes               , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_grainAbsorption_LKg       , PropertyNames::Equipment::grainAbsorption_LKg       , propertiesThatDiffer) &&
      // See comment on hopAbsorptionMatches for why we don't use AUTO_PROPERTY_COMPARE for the hop absorption rates
      Utils::LogIfFalse(
         *this, rhs, "m_hopAbsorptionPellet_LKg",
         Utils::AutoPropertyCompare(
            hopAbsorptionMatches(this->m_hopAbsorptionPellet_LKg, rhs.m_hopAbsorptionPellet_LKg,
                                 propertiesThatDiffer != nullptr),
            PropertyNames::Equipment::hopAbsorptionPellet_LKg,
            propertiesThatDiffer
         )
      ) &&
      Utils::LogIfFalse(
         *this, rhs, "m_hopAbsorptionLeaf_LKg",
         Utils::AutoPropertyCompare(
            hopAbsorptionMatches(this->m_hopAbsorptionLeaf_LKg, rhs.m_hopAbsorptionLeaf_LKg,
                                 propertiesThatDiffer != nullptr),
            PropertyNames::Equipment::hopAbsorptionLeaf_LKg,
            propertiesThatDiffer
         )
      ) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_boilingPoint_c            , PropertyNames::Equipment::boilingPoint_c            , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleInternalDiameter_cm , PropertyNames::Equipment::kettleInternalDiameter_cm , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleOpeningDiameter_cm  , PropertyNames::Equipment::kettleOpeningDiameter_cm  , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_foundationVolume_l        , PropertyNames::Equipment::foundationVolume_l        , propertiesThatDiffer) &&
      //
      // Previously we did not compare any of the fields below (ie those added for BeerJSON support).  This meant, eg,
      // that, when importing a file, an Equipment record that differed from one already in the database only in, say,
      // its mash tun loss or lauter tun volume would be treated as a duplicate (and so not imported).  Since these
      // fields can affect calculations, we now compare them all.
      //
      AUTO_PROPERTY_COMPARE(this, rhs, m_hltType                    , PropertyNames::Equipment::hltType                    , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_mashTunType                , PropertyNames::Equipment::mashTunType                , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_lauterTunType              , PropertyNames::Equipment::lauterTunType              , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleType                 , PropertyNames::Equipment::kettleType                 , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_fvType                     , PropertyNames::Equipment::fvType                     , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_agingVesselType            , PropertyNames::Equipment::agingVesselType            , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_packagingVesselType        , PropertyNames::Equipment::packagingVesselType        , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_hltVolume_l                , PropertyNames::Equipment::hltVolume_l                , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleVolume_l             , PropertyNames::Equipment::kettleVolume_l             , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_fvVolume_l                 , PropertyNames::Equipment::fvVolume_l                 , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_lauterTunVolume_l          , PropertyNames::Equipment::lauterTunVolume_l          , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_agingVesselVolume_l        , PropertyNames::Equipment::agingVesselVolume_l        , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_packagingVesselVolume_l    , PropertyNames::Equipment::packagingVesselVolume_l    , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_hltLoss_l                  , PropertyNames::Equipment::hltLoss_l                  , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_mashTunLoss_l              , PropertyNames::Equipment::mashTunLoss_l              , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_fvLoss_l                   , PropertyNames::Equipment::fvLoss_l                   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_agingVesselLoss_l          , PropertyNames::Equipment::agingVesselLoss_l          , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_packagingVesselLoss_l      , PropertyNames::Equipment::packagingVesselLoss_l      , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleOutflowPerMinute_l   , PropertyNames::Equipment::kettleOutflowPerMinute_l   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_hltWeight_kg               , PropertyNames::Equipment::hltWeight_kg               , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_lauterTunWeight_kg         , PropertyNames::Equipment::lauterTunWeight_kg         , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleWeight_kg            , PropertyNames::Equipment::kettleWeight_kg            , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_hltSpecificHeat_calGC      , PropertyNames::Equipment::hltSpecificHeat_calGC      , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_lauterTunSpecificHeat_calGC, PropertyNames::Equipment::lauterTunSpecificHeat_calGC, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_kettleSpecificHeat_calGC   , PropertyNames::Equipment::kettleSpecificHeat_calGC   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_hltNotes                   , PropertyNames::Equipment::hltNotes                   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_mashTunNotes               , PropertyNames::Equipment::mashTunNotes               , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_lauterTunNotes             , PropertyNames::Equipment::lauterTunNotes             , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_fvNotes                    , PropertyNames::Equipment::fvNotes                    , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_agingVesselNotes           , PropertyNames::Equipment::agingVesselNotes           , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_packagingVesselNotes       , PropertyNames::Equipment::packagingVesselNotes       , propertiesThatDiffer)
   );
}

ObjectStore & Equipment::getObjectStoreTypedInstance() const {
   return ObjectStoreTyped<Equipment>::getInstance();
}

TypeLookup const Equipment::typeLookup {
   "Equipment",
   {
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleBoilSize_l           , m_kettleBoilSize_l           , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, fvBatchSize_l       , m_fvBatchSize_l       , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, mashTunVolume_l            , m_mashTunVolume_l            , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, mashTunWeight_kg           , m_mashTunWeight_kg           , Measurement::PhysicalQuantity::Mass                ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, mashTunSpecificHeat_calGC  , m_mashTunSpecificHeat_calGC  , Measurement::PhysicalQuantity::SpecificHeatCapacity),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, topUpWater_l               , m_topUpWater_l               , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleTrubChillerLoss_l    , m_kettleTrubChillerLoss_l    , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, evapRate_pctHr             , m_evapRate_pctHr             ,           NonPhysicalQuantity::Percentage          ), // The "per hour" bit is fixed, so we simplify
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleEvaporationPerHour_l , m_kettleEvaporationPerHour_l , Measurement::PhysicalQuantity::Volume              ), // The "per hour" bit is fixed, so we simplify
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, lauterTunDeadspaceLoss_l   , m_lauterTunDeadspaceLoss_l   , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, topUpKettle_l              , m_topUpKettle_l              , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, hopUtilization_pct         , m_hopUtilization_pct         ,           NonPhysicalQuantity::Percentage          ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleNotes                , m_kettleNotes                ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, grainAbsorption_LKg        , m_grainAbsorption_LKg        , Measurement::PhysicalQuantity::VolumePerMass      ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, hopAbsorptionPellet_LKg    , m_hopAbsorptionPellet_LKg    , Measurement::PhysicalQuantity::VolumePerMass      ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, hopAbsorptionLeaf_LKg      , m_hopAbsorptionLeaf_LKg      , Measurement::PhysicalQuantity::VolumePerMass      ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, foundationVolume_l         , m_foundationVolume_l         , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, boilingPoint_c             , m_boilingPoint_c             , Measurement::PhysicalQuantity::Temperature         ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleInternalDiameter_cm  , m_kettleInternalDiameter_cm  , Measurement::PhysicalQuantity::Length              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleOpeningDiameter_cm   , m_kettleOpeningDiameter_cm   , Measurement::PhysicalQuantity::Length              ),
      // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, hltType                    , m_hltType                    ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, mashTunType                , m_mashTunType                ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, lauterTunType              , m_lauterTunType              ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleType                 , m_kettleType                 ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, fvType              , m_fvType              ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, agingVesselType            , m_agingVesselType            ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, packagingVesselType        , m_packagingVesselType        ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, hltVolume_l                , m_hltVolume_l                , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleVolume_l             , m_kettleVolume_l             , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, lauterTunVolume_l          , m_lauterTunVolume_l          , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, fvVolume_l                 , m_fvVolume_l                 , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, agingVesselVolume_l        , m_agingVesselVolume_l        , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, packagingVesselVolume_l    , m_packagingVesselVolume_l    , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, hltLoss_l                  , m_hltLoss_l                  , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, mashTunLoss_l              , m_mashTunLoss_l              , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, fvLoss_l            , m_fvLoss_l            , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, agingVesselLoss_l          , m_agingVesselLoss_l          , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, packagingVesselLoss_l      , m_packagingVesselLoss_l      , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleOutflowPerMinute_l   , m_kettleOutflowPerMinute_l   , Measurement::PhysicalQuantity::Volume              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, hltWeight_kg               , m_hltWeight_kg               , Measurement::PhysicalQuantity::Mass                ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, lauterTunWeight_kg         , m_lauterTunWeight_kg         , Measurement::PhysicalQuantity::Mass                ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleWeight_kg            , m_kettleWeight_kg            , Measurement::PhysicalQuantity::Mass                ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, hltSpecificHeat_calGC      , m_hltSpecificHeat_calGC      , Measurement::PhysicalQuantity::SpecificHeatCapacity),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, lauterTunSpecificHeat_calGC, m_lauterTunSpecificHeat_calGC, Measurement::PhysicalQuantity::SpecificHeatCapacity),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, kettleSpecificHeat_calGC   , m_kettleSpecificHeat_calGC   , Measurement::PhysicalQuantity::SpecificHeatCapacity),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, hltNotes                   , m_hltNotes                   ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, mashTunNotes               , m_mashTunNotes               ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, lauterTunNotes             , m_lauterTunNotes             ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, fvNotes             , m_fvNotes             ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, agingVesselNotes           , m_agingVesselNotes           ,           NonPhysicalQuantity::String              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Equipment, packagingVesselNotes       , m_packagingVesselNotes       ,           NonPhysicalQuantity::String              ),
   },
   // Parent classes lookup
   {&NamedEntity::typeLookup,
    std::addressof(FolderPropertyBase<Equipment>::typeLookup)}
};
static_assert(std::is_base_of<FolderPropertyBase<Equipment>, Equipment>::value);

//=============================CONSTRUCTORS=====================================
Equipment::Equipment(QString name) :
   NamedEntity{name},
   FolderPropertyBase<Equipment>{},
   m_kettleBoilSize_l           {22.927      },
   m_fvBatchSize_l              {18.927      },
   m_mashTunVolume_l            {0.0         },
   m_mashTunWeight_kg           {std::nullopt},
   m_mashTunSpecificHeat_calGC  {std::nullopt},
   m_topUpWater_l               {std::nullopt},
   m_kettleTrubChillerLoss_l    {1.0         },
   m_evapRate_pctHr             {std::nullopt}, // Previously 0.0
   m_kettleEvaporationPerHour_l {std::nullopt}, // Previously 4.0
   m_lauterTunDeadspaceLoss_l   {0.0         },
   m_topUpKettle_l              {std::nullopt},
   m_hopUtilization_pct         {std::nullopt}, // Previously 100.0
   m_kettleNotes                {""          },
   m_grainAbsorption_LKg        {std::nullopt}, // Previously 1.086
   m_hopAbsorptionPellet_LKg    {std::nullopt},
   m_hopAbsorptionLeaf_LKg      {std::nullopt},
   m_foundationVolume_l         {0.0         },
   m_boilingPoint_c             {100.0       },
   m_kettleInternalDiameter_cm  {std::nullopt},
   m_kettleOpeningDiameter_cm   {std::nullopt},
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   m_hltType                    {""          },
   m_mashTunType                {""          },
   m_lauterTunType              {""          },
   m_kettleType                 {""          },
   m_fvType                     {""          },
   m_agingVesselType            {""          },
   m_packagingVesselType        {""          },
   m_hltVolume_l                {0.0         },
   m_kettleVolume_l             {0.0         },
   m_lauterTunVolume_l          {0.0         },
   m_fvVolume_l                 {0.0         },
   m_agingVesselVolume_l        {0.0         },
   m_packagingVesselVolume_l    {0.0         },
   m_hltLoss_l                  {0.0         },
   m_mashTunLoss_l              {0.0         },
   m_fvLoss_l                   {0.0         },
   m_agingVesselLoss_l          {0.0         },
   m_packagingVesselLoss_l      {0.0         },
   m_kettleOutflowPerMinute_l   {std::nullopt},
   m_hltWeight_kg               {std::nullopt},
   m_lauterTunWeight_kg         {std::nullopt},
   m_kettleWeight_kg            {std::nullopt},
   m_hltSpecificHeat_calGC      {std::nullopt},
   m_lauterTunSpecificHeat_calGC{std::nullopt},
   m_kettleSpecificHeat_calGC   {std::nullopt},
   m_hltNotes                   {""          },
   m_mashTunNotes               {""          },
   m_lauterTunNotes             {""          },
   m_fvNotes                    {""          },
   m_agingVesselNotes           {""          },
   m_packagingVesselNotes       {""          } {

   CONSTRUCTOR_END
   return;
}

// The default values below are set for the following fields that are not part of BeerXML 1.0 standard and so will
// not be present in BeerXML files (unless we wrote them) but will be present in the database:
//    - kettleEvaporationPerHour_l
//    - grainAbsorption_LKg
//    - boilingPoint_c
//    - kettleInternalDiameter_cm
//    - kettleOpeningDiameter_cm
//
Equipment::Equipment(NamedParameterBundle const & namedParameterBundle) :
   NamedEntity{namedParameterBundle},
   FolderPropertyBase<Equipment>{namedParameterBundle},
   SET_REGULAR_FROM_NPB (m_kettleBoilSize_l           , namedParameterBundle, PropertyNames::Equipment::kettleBoilSize_l           , 0.0),
   SET_REGULAR_FROM_NPB (m_mashTunVolume_l            , namedParameterBundle, PropertyNames::Equipment::mashTunVolume_l            ),
   SET_REGULAR_FROM_NPB (m_mashTunWeight_kg           , namedParameterBundle, PropertyNames::Equipment::mashTunWeight_kg           , std::nullopt),
   SET_REGULAR_FROM_NPB (m_mashTunSpecificHeat_calGC  , namedParameterBundle, PropertyNames::Equipment::mashTunSpecificHeat_calGC  , std::nullopt),
   SET_REGULAR_FROM_NPB (m_topUpWater_l               , namedParameterBundle, PropertyNames::Equipment::topUpWater_l               , std::nullopt),
   SET_REGULAR_FROM_NPB (m_kettleTrubChillerLoss_l    , namedParameterBundle, PropertyNames::Equipment::kettleTrubChillerLoss_l    ),
   SET_REGULAR_FROM_NPB (m_evapRate_pctHr             , namedParameterBundle, PropertyNames::Equipment::evapRate_pctHr             ),
   SET_REGULAR_FROM_NPB (m_kettleEvaporationPerHour_l , namedParameterBundle, PropertyNames::Equipment::kettleEvaporationPerHour_l , std::nullopt),
   SET_REGULAR_FROM_NPB (m_lauterTunDeadspaceLoss_l   , namedParameterBundle, PropertyNames::Equipment::lauterTunDeadspaceLoss_l   ),
   SET_REGULAR_FROM_NPB (m_topUpKettle_l              , namedParameterBundle, PropertyNames::Equipment::topUpKettle_l              , std::nullopt),
   SET_REGULAR_FROM_NPB (m_hopUtilization_pct         , namedParameterBundle, PropertyNames::Equipment::hopUtilization_pct         , std::nullopt),
   SET_REGULAR_FROM_NPB (m_kettleNotes                , namedParameterBundle, PropertyNames::Equipment::kettleNotes                , ""),
   SET_REGULAR_FROM_NPB (m_grainAbsorption_LKg        , namedParameterBundle, PropertyNames::Equipment::grainAbsorption_LKg        , std::nullopt),
   SET_REGULAR_FROM_NPB (m_hopAbsorptionPellet_LKg    , namedParameterBundle, PropertyNames::Equipment::hopAbsorptionPellet_LKg    , std::nullopt),
   SET_REGULAR_FROM_NPB (m_hopAbsorptionLeaf_LKg      , namedParameterBundle, PropertyNames::Equipment::hopAbsorptionLeaf_LKg      , std::nullopt),
   SET_REGULAR_FROM_NPB (m_foundationVolume_l         , namedParameterBundle, PropertyNames::Equipment::foundationVolume_l         , 0.0         ),
   SET_REGULAR_FROM_NPB (m_boilingPoint_c             , namedParameterBundle, PropertyNames::Equipment::boilingPoint_c             , 100.0),
   SET_REGULAR_FROM_NPB (m_kettleInternalDiameter_cm  , namedParameterBundle, PropertyNames::Equipment::kettleInternalDiameter_cm  , std::nullopt),
   SET_REGULAR_FROM_NPB (m_kettleOpeningDiameter_cm   , namedParameterBundle, PropertyNames::Equipment::kettleOpeningDiameter_cm   , std::nullopt),
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   SET_REGULAR_FROM_NPB (m_hltType                    , namedParameterBundle, PropertyNames::Equipment::hltType                    , ""          ),
   SET_REGULAR_FROM_NPB (m_mashTunType                , namedParameterBundle, PropertyNames::Equipment::mashTunType                , ""          ),
   SET_REGULAR_FROM_NPB (m_lauterTunType              , namedParameterBundle, PropertyNames::Equipment::lauterTunType              , ""          ),
   SET_REGULAR_FROM_NPB (m_kettleType                 , namedParameterBundle, PropertyNames::Equipment::kettleType                 , ""          ),
   SET_REGULAR_FROM_NPB (m_fvType                     , namedParameterBundle, PropertyNames::Equipment::fvType                     , ""          ),
   SET_REGULAR_FROM_NPB (m_agingVesselType            , namedParameterBundle, PropertyNames::Equipment::agingVesselType            , ""          ),
   SET_REGULAR_FROM_NPB (m_packagingVesselType        , namedParameterBundle, PropertyNames::Equipment::packagingVesselType        , ""          ),
   SET_REGULAR_FROM_NPB (m_hltVolume_l                , namedParameterBundle, PropertyNames::Equipment::hltVolume_l                , 0.0         ),
   SET_REGULAR_FROM_NPB (m_lauterTunVolume_l          , namedParameterBundle, PropertyNames::Equipment::lauterTunVolume_l          , 0.0         ),
   SET_REGULAR_FROM_NPB (m_agingVesselVolume_l        , namedParameterBundle, PropertyNames::Equipment::agingVesselVolume_l        , 0.0         ),
   SET_REGULAR_FROM_NPB (m_packagingVesselVolume_l    , namedParameterBundle, PropertyNames::Equipment::packagingVesselVolume_l    , 0.0         ),
   SET_REGULAR_FROM_NPB (m_hltLoss_l                  , namedParameterBundle, PropertyNames::Equipment::hltLoss_l                  , 0.0         ),
   SET_REGULAR_FROM_NPB (m_mashTunLoss_l              , namedParameterBundle, PropertyNames::Equipment::mashTunLoss_l              , 0.0         ),
   SET_REGULAR_FROM_NPB (m_fvLoss_l                   , namedParameterBundle, PropertyNames::Equipment::fvLoss_l                   , 0.0         ),
   SET_REGULAR_FROM_NPB (m_agingVesselLoss_l          , namedParameterBundle, PropertyNames::Equipment::agingVesselLoss_l          , 0.0         ),
   SET_REGULAR_FROM_NPB (m_packagingVesselLoss_l      , namedParameterBundle, PropertyNames::Equipment::packagingVesselLoss_l      , 0.0         ),
   SET_REGULAR_FROM_NPB (m_kettleOutflowPerMinute_l   , namedParameterBundle, PropertyNames::Equipment::kettleOutflowPerMinute_l   , std::nullopt),
   SET_REGULAR_FROM_NPB (m_hltWeight_kg               , namedParameterBundle, PropertyNames::Equipment::hltWeight_kg               , std::nullopt),
   SET_REGULAR_FROM_NPB (m_lauterTunWeight_kg         , namedParameterBundle, PropertyNames::Equipment::lauterTunWeight_kg         , std::nullopt),
   SET_REGULAR_FROM_NPB (m_kettleWeight_kg            , namedParameterBundle, PropertyNames::Equipment::kettleWeight_kg            , std::nullopt),
   SET_REGULAR_FROM_NPB (m_hltSpecificHeat_calGC      , namedParameterBundle, PropertyNames::Equipment::hltSpecificHeat_calGC      , std::nullopt),
   SET_REGULAR_FROM_NPB (m_lauterTunSpecificHeat_calGC, namedParameterBundle, PropertyNames::Equipment::lauterTunSpecificHeat_calGC, std::nullopt),
   SET_REGULAR_FROM_NPB (m_kettleSpecificHeat_calGC   , namedParameterBundle, PropertyNames::Equipment::kettleSpecificHeat_calGC   , std::nullopt),
   SET_REGULAR_FROM_NPB (m_hltNotes                   , namedParameterBundle, PropertyNames::Equipment::hltNotes                   , ""          ),
   SET_REGULAR_FROM_NPB (m_mashTunNotes               , namedParameterBundle, PropertyNames::Equipment::mashTunNotes               , ""          ),
   SET_REGULAR_FROM_NPB (m_lauterTunNotes             , namedParameterBundle, PropertyNames::Equipment::lauterTunNotes             , ""          ),
   SET_REGULAR_FROM_NPB (m_fvNotes                    , namedParameterBundle, PropertyNames::Equipment::fvNotes                    , ""          ),
   SET_REGULAR_FROM_NPB (m_agingVesselNotes           , namedParameterBundle, PropertyNames::Equipment::agingVesselNotes           , ""          ),
   SET_REGULAR_FROM_NPB (m_packagingVesselNotes       , namedParameterBundle, PropertyNames::Equipment::packagingVesselNotes       , ""          ) {

   //
   // Vessel capacities (kettleVolume_l, fvVolume_l) and default volumes (fvBatchSize_l, kettleBoilSize_l) are
   // separate things, but each format only gives us some of them:
   //    - BeerXML has BATCH_SIZE and BOIL_SIZE, but no capacities (other than our extension tags).  The vessels must be
   //      at least as big as the default volumes, so that's the best guess for their capacities.
   //    - BeerJSON has capacities but no default volumes.  Previously we treated the fermenter capacity as the batch
   //      size, so we continue to use it as a fallback.
   //    - dotBeer has capacities and default_batch_size, but no default pre-boil volume.
   //
   bool const hasKettleBoilSize = namedParameterBundle.contains(PropertyNames::Equipment::kettleBoilSize_l);
   bool const hasFvBatchSize    = namedParameterBundle.contains(PropertyNames::Equipment::fvBatchSize_l   );
   bool const hasKettleVolume   = namedParameterBundle.contains(PropertyNames::Equipment::kettleVolume_l  );
   bool const hasFvVolume       = namedParameterBundle.contains(PropertyNames::Equipment::fvVolume_l      );
   //
   // NB: Order matters here.  We must read whichever of fvBatchSize_l and fvVolume_l we have from the bundle before we
   // use it to fill in the other.  (Previously, we copied m_fvVolume_l into m_fvBatchSize_l before m_fvVolume_l had
   // been read, so, for BeerJSON, we lost the fallback batch size.)
   //
   ASSIGN_REGULAR_FROM_NPB(m_fvBatchSize_l, namedParameterBundle, PropertyNames::Equipment::fvBatchSize_l, 0.0);
   ASSIGN_REGULAR_FROM_NPB(m_fvVolume_l   , namedParameterBundle, PropertyNames::Equipment::fvVolume_l   , 0.0);
   if (!hasFvBatchSize && hasFvVolume) {
      this->m_fvBatchSize_l = this->m_fvVolume_l;
   }
   if (!hasFvVolume && hasFvBatchSize) {
      this->m_fvVolume_l = this->m_fvBatchSize_l;
   }
   if (!hasKettleVolume && hasKettleBoilSize) {
      this->m_kettleVolume_l = this->m_kettleBoilSize_l;
   } else {
      ASSIGN_REGULAR_FROM_NPB(m_kettleVolume_l  , namedParameterBundle, PropertyNames::Equipment::kettleVolume_l, 0.0);
   }


   //
   // A BeerXML file written by another program will typically give us the evaporation rate only as EVAP_RATE (ie
   // evapRate_pctHr, a percentage of boil size per hour) and not as our REAL_EVAP_RATE extension tag (ie
   // kettleEvaporationPerHour_l).  Since we only use the latter in calculations, we need to set it from the former in
   // this case.  (Otherwise, we would silently ignore the evaporation rate in the file and use our default.)
   //
   if (!this->m_kettleEvaporationPerHour_l &&
       this->m_evapRate_pctHr &&
       *this->m_evapRate_pctHr > 0.0 &&
       this->m_kettleBoilSize_l > 0.0) {
      this->m_kettleEvaporationPerHour_l = *this->m_evapRate_pctHr / 100.0 * this->m_kettleBoilSize_l;
   }

   //
   // When we don't have a default pre-boil volume, we calculate one (which needs the batch size and evaporation rate,
   // so has to come after we've set those).
   //
   if (!hasKettleBoilSize && this->m_fvBatchSize_l > 0.0) {
      this->m_kettleBoilSize_l = this->calculatedPreBoilSize_l();
   }

   //
   // If the default pre-boil volume won't fit in the kettle, something is wrong.  Most likely, when we calculated the
   // pre-boil volume above, the default batch size is too big (eg because it is a manufacturer's nominal figure that
   // assumes a shorter boil or a lower boil-off rate).  We don't try to fix things here, as we don't know which figure
   // is wrong, but we can at least log it.  (The equipment editor will also warn the user about this if they edit the
   // equipment.)
   //
   if (this->m_kettleVolume_l > 0.0 && this->m_kettleBoilSize_l > this->m_kettleVolume_l) {
      if (!hasKettleBoilSize) {
         qWarning() <<
            Q_FUNC_INFO << "Equipment" << this->name() << ": default batch size (" << this->m_fvBatchSize_l <<
            "L) plus kettle loss (" << this->m_kettleTrubChillerLoss_l << "L) plus an hour's boil-off needs a "
            "pre-boil volume of" << this->m_kettleBoilSize_l << "L, which is more than the kettle volume (" <<
            this->m_kettleVolume_l << "L).  The default batch size is probably too big.";
      } else {
         qWarning() <<
            Q_FUNC_INFO << "Equipment" << this->name() << ": default pre-boil volume (" << this->m_kettleBoilSize_l <<
            "L) is more than the kettle volume (" << this->m_kettleVolume_l << "L)";
      }
   }

   CONSTRUCTOR_END
   return;
}

Equipment::Equipment(Equipment const & other) :
   NamedEntity          {other},
   FolderPropertyBase<Equipment>{other},
   m_kettleBoilSize_l           {other.m_kettleBoilSize_l           },
   m_fvBatchSize_l              {other.m_fvBatchSize_l              },
   m_mashTunVolume_l            {other.m_mashTunVolume_l            },
   m_mashTunWeight_kg           {other.m_mashTunWeight_kg           },
   m_mashTunSpecificHeat_calGC  {other.m_mashTunSpecificHeat_calGC  },
   m_topUpWater_l               {other.m_topUpWater_l               },
   m_kettleTrubChillerLoss_l    {other.m_kettleTrubChillerLoss_l    },
   m_evapRate_pctHr             {other.m_evapRate_pctHr             },
   m_kettleEvaporationPerHour_l {other.m_kettleEvaporationPerHour_l },
   m_lauterTunDeadspaceLoss_l   {other.m_lauterTunDeadspaceLoss_l   },
   m_topUpKettle_l              {other.m_topUpKettle_l              },
   m_hopUtilization_pct         {other.m_hopUtilization_pct         },
   m_kettleNotes                {other.m_kettleNotes                },
   m_grainAbsorption_LKg        {other.m_grainAbsorption_LKg        },
   m_hopAbsorptionPellet_LKg    {other.m_hopAbsorptionPellet_LKg    },
   m_hopAbsorptionLeaf_LKg      {other.m_hopAbsorptionLeaf_LKg      },
   m_foundationVolume_l         {other.m_foundationVolume_l         },
   m_boilingPoint_c             {other.m_boilingPoint_c             },
   m_kettleInternalDiameter_cm  {other.m_kettleInternalDiameter_cm  },
   m_kettleOpeningDiameter_cm   {other.m_kettleOpeningDiameter_cm   },
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   m_hltType                    {other.m_hltType                    },
   m_mashTunType                {other.m_mashTunType                },
   m_lauterTunType              {other.m_lauterTunType              },
   m_kettleType                 {other.m_kettleType                 },
   m_fvType                     {other.m_fvType                     },
   m_agingVesselType            {other.m_agingVesselType            },
   m_packagingVesselType        {other.m_packagingVesselType        },
   m_hltVolume_l                {other.m_hltVolume_l                },
   m_kettleVolume_l             {other.m_kettleVolume_l             },
   m_lauterTunVolume_l          {other.m_lauterTunVolume_l          },
   m_fvVolume_l                 {other.m_fvVolume_l                 },
   m_agingVesselVolume_l        {other.m_agingVesselVolume_l        },
   m_packagingVesselVolume_l    {other.m_packagingVesselVolume_l    },
   m_hltLoss_l                  {other.m_hltLoss_l                  },
   m_mashTunLoss_l              {other.m_mashTunLoss_l              },
   m_fvLoss_l                   {other.m_fvLoss_l                   },
   m_agingVesselLoss_l          {other.m_agingVesselLoss_l          },
   m_packagingVesselLoss_l      {other.m_packagingVesselLoss_l      },
   m_kettleOutflowPerMinute_l   {other.m_kettleOutflowPerMinute_l   },
   m_hltWeight_kg               {other.m_hltWeight_kg               },
   m_lauterTunWeight_kg         {other.m_lauterTunWeight_kg         },
   m_kettleWeight_kg            {other.m_kettleWeight_kg            },
   m_hltSpecificHeat_calGC      {other.m_hltSpecificHeat_calGC      },
   m_lauterTunSpecificHeat_calGC{other.m_lauterTunSpecificHeat_calGC},
   m_kettleSpecificHeat_calGC   {other.m_kettleSpecificHeat_calGC   },
   m_hltNotes                   {other.m_hltNotes                   },
   m_mashTunNotes               {other.m_mashTunNotes               },
   m_lauterTunNotes             {other.m_lauterTunNotes             },
   m_fvNotes                    {other.m_fvNotes                    },
   m_agingVesselNotes           {other.m_agingVesselNotes           },
   m_packagingVesselNotes       {other.m_packagingVesselNotes       } {

   CONSTRUCTOR_END
   return;
}

Equipment::~Equipment() = default;

//============================================= "GETTER" MEMBER FUNCTIONS ==============================================

double                Equipment::kettleBoilSize_l           () const { return m_kettleBoilSize_l           ; }
double                Equipment::fvBatchSize_l              () const { return m_fvBatchSize_l              ; }
double                Equipment::mashTunVolume_l            () const { return m_mashTunVolume_l            ; }
std::optional<double> Equipment::mashTunWeight_kg           () const { return m_mashTunWeight_kg           ; }
std::optional<double> Equipment::mashTunSpecificHeat_calGC  () const { return m_mashTunSpecificHeat_calGC  ; }
std::optional<double> Equipment::topUpWater_l               () const { return m_topUpWater_l               ; }
double                Equipment::kettleTrubChillerLoss_l    () const { return m_kettleTrubChillerLoss_l    ; }
std::optional<double> Equipment::evapRate_pctHr             () const {
   //
   // We only store evapRate_pctHr for BeerXML, and we want it to be consistent with kettleEvaporationPerHour_l (which
   // is what we use).  Rather than try to keep it in step every time boil size or evaporation rate changes, we
   // calculate it when we have the information to do so.
   //
   if (this->m_kettleEvaporationPerHour_l && this->m_kettleBoilSize_l > 0.0) {
      return *this->m_kettleEvaporationPerHour_l / this->m_kettleBoilSize_l * 100.0;
   }
   return m_evapRate_pctHr;
}
std::optional<double> Equipment::kettleEvaporationPerHour_l () const { return m_kettleEvaporationPerHour_l ; }
double                Equipment::lauterTunDeadspaceLoss_l   () const { return m_lauterTunDeadspaceLoss_l   ; }
std::optional<double> Equipment::topUpKettle_l              () const { return m_topUpKettle_l              ; }
std::optional<double> Equipment::hopUtilization_pct         () const { return m_hopUtilization_pct         ; }
QString               Equipment::kettleNotes                () const { return m_kettleNotes                ; }
std::optional<double> Equipment::grainAbsorption_LKg        () const { return m_grainAbsorption_LKg        ; }
std::optional<double> Equipment::hopAbsorptionPellet_LKg    () const { return m_hopAbsorptionPellet_LKg    ; }
std::optional<double> Equipment::hopAbsorptionLeaf_LKg      () const { return m_hopAbsorptionLeaf_LKg      ; }
double                Equipment::foundationVolume_l         () const { return m_foundationVolume_l         ; }
double                Equipment::boilingPoint_c             () const { return m_boilingPoint_c             ; }
std::optional<double> Equipment::kettleInternalDiameter_cm  () const { return m_kettleInternalDiameter_cm  ; }
std::optional<double> Equipment::kettleOpeningDiameter_cm   () const { return m_kettleOpeningDiameter_cm   ; }
// ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
QString               Equipment::hltType                    () const { return m_hltType                    ; }
QString               Equipment::mashTunType                () const { return m_mashTunType                ; }
QString               Equipment::lauterTunType              () const { return m_lauterTunType              ; }
QString               Equipment::kettleType                 () const { return m_kettleType                 ; }
QString               Equipment::fvType                     () const { return m_fvType                     ; }
QString               Equipment::agingVesselType            () const { return m_agingVesselType            ; }
QString               Equipment::packagingVesselType        () const { return m_packagingVesselType        ; }
double                Equipment::hltVolume_l                () const { return m_hltVolume_l                ; }
double                Equipment::kettleVolume_l             () const { return m_kettleVolume_l             ; }
double                Equipment::lauterTunVolume_l          () const { return m_lauterTunVolume_l          ; }
double                Equipment::fvVolume_l                 () const { return m_fvVolume_l                 ; }
double                Equipment::agingVesselVolume_l        () const { return m_agingVesselVolume_l        ; }
double                Equipment::packagingVesselVolume_l    () const { return m_packagingVesselVolume_l    ; }
double                Equipment::hltLoss_l                  () const { return m_hltLoss_l                  ; }
double                Equipment::mashTunLoss_l              () const { return m_mashTunLoss_l              ; }
double                Equipment::fvLoss_l                   () const { return m_fvLoss_l                   ; }
double                Equipment::agingVesselLoss_l          () const { return m_agingVesselLoss_l          ; }
double                Equipment::packagingVesselLoss_l      () const { return m_packagingVesselLoss_l      ; }
std::optional<double> Equipment::kettleOutflowPerMinute_l   () const { return m_kettleOutflowPerMinute_l   ; }
std::optional<double> Equipment::hltWeight_kg               () const { return m_hltWeight_kg               ; }
std::optional<double> Equipment::lauterTunWeight_kg         () const { return m_lauterTunWeight_kg         ; }
std::optional<double> Equipment::kettleWeight_kg            () const { return m_kettleWeight_kg            ; }
std::optional<double> Equipment::hltSpecificHeat_calGC      () const { return m_hltSpecificHeat_calGC      ; }
std::optional<double> Equipment::lauterTunSpecificHeat_calGC() const { return m_lauterTunSpecificHeat_calGC; }
std::optional<double> Equipment::kettleSpecificHeat_calGC   () const { return m_kettleSpecificHeat_calGC   ; }
QString               Equipment::hltNotes                   () const { return m_hltNotes                   ; }
QString               Equipment::mashTunNotes               () const { return m_mashTunNotes               ; }
QString               Equipment::lauterTunNotes             () const { return m_lauterTunNotes             ; }
QString               Equipment::fvNotes                    () const { return m_fvNotes                    ; }
QString               Equipment::agingVesselNotes           () const { return m_agingVesselNotes           ; }
QString               Equipment::packagingVesselNotes       () const { return m_packagingVesselNotes       ; }

//============================================= "SETTER" MEMBER FUNCTIONS ==============================================

// The logic through here is similar to what's in Hop. Unfortunately, the additional signals don't allow quite the
// compactness.
void Equipment::setKettleBoilSize_l         (double                const val) { SET_AND_NOTIFY(PropertyNames::Equipment::kettleBoilSize_l         , this->m_kettleBoilSize_l         , this->enforceMin(val, "boil size"        )); }
void Equipment::setFvBatchSize_l            (double                const val) { SET_AND_NOTIFY(PropertyNames::Equipment::fvBatchSize_l            , this->m_fvBatchSize_l            , this->enforceMin(val, "batch size"       )); }
void Equipment::setMashTunVolume_l          (double                const val) { SET_AND_NOTIFY(PropertyNames::Equipment::mashTunVolume_l          , this->m_mashTunVolume_l          , this->enforceMin(val, "tun volume"       )); }
void Equipment::setMashTunWeight_kg         (std::optional<double> const val) { SET_AND_NOTIFY(PropertyNames::Equipment::mashTunWeight_kg         , this->m_mashTunWeight_kg         , this->enforceMin(val, "tun weight"       )); }
void Equipment::setMashTunSpecificHeat_calGC(std::optional<double> const val) { SET_AND_NOTIFY(PropertyNames::Equipment::mashTunSpecificHeat_calGC, this->m_mashTunSpecificHeat_calGC, this->enforceMin(val, "tun specific heat")); }
void Equipment::setTopUpWater_l             (std::optional<double> const val) { SET_AND_NOTIFY(PropertyNames::Equipment::topUpWater_l             , this->m_topUpWater_l             , this->enforceMin(val, "top-up water"     )); }
void Equipment::setKettleTrubChillerLoss_l  (double                const val) { SET_AND_NOTIFY(PropertyNames::Equipment::kettleTrubChillerLoss_l  , this->m_kettleTrubChillerLoss_l  , this->enforceMin(val, "trub chiller loss")); }

void Equipment::setEvapRate_pctHr(std::optional<double> const val) {
   // NOTE: We never use evapRate_pctHr, but we do use kettleEvaporationPerHour_l. So keep them
   //       synced, and implement the former in terms of the latter.
   //
   // BeerXML defines EVAP_RATE as a percentage of the boil size (BOIL_SIZE) per hour.  (Previously we used the batch
   // size here, which, as well as giving the wrong answer, meant we divided by zero if the batch size was not set.)
   //
   if (val && this->m_kettleBoilSize_l > 0.0) {
      this->setKettleEvaporationPerHour_l(*val/100.0 * this->m_kettleBoilSize_l);
   } else {
      this->setKettleEvaporationPerHour_l(std::nullopt);
   }
   return;
}

void Equipment::setKettleEvaporationPerHour_l(std::optional<double> const val) {
   // NOTE: We never use evapRate_pctHr, but we maintain here anyway.
   // Because both values are stored in the DB, and because we only want to call prepareForPropertyChange() once, we
   // can't use the setAndNotify() helper function
   this->prepareForPropertyChange(PropertyNames::Equipment::kettleEvaporationPerHour_l);
   this->m_kettleEvaporationPerHour_l = this->enforceMin(val, "evap rate");
   // We don't use it, but keep it current.  (See also comment in setEvapRate_pctHr.)
   if (this->m_kettleEvaporationPerHour_l && this->m_kettleBoilSize_l > 0.0) {
      this->m_evapRate_pctHr = *this->m_kettleEvaporationPerHour_l/this->m_kettleBoilSize_l * 100.0;
   } else {
      this->m_evapRate_pctHr = std::nullopt;
   }
   this->propagatePropertyChange(PropertyNames::Equipment::kettleEvaporationPerHour_l);
   this->propagatePropertyChange(PropertyNames::Equipment::evapRate_pctHr);
   return;
}

void Equipment::setLauterTunDeadspaceLoss_l   (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::lauterTunDeadspaceLoss_l     , this->m_lauterTunDeadspaceLoss_l         , this->enforceMin(val, "deadspace")); }
void Equipment::setTopUpKettle_l              (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::topUpKettle_l             , this->m_topUpKettle_l             , this->enforceMin(val, "top-up kettle")); }
void Equipment::setHopUtilization_pct         (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::hopUtilization_pct        , this->m_hopUtilization_pct        , this->enforceMin(val, "hop utilization")); }
void Equipment::setKettleNotes                (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::kettleNotes               , this->m_kettleNotes               , val); }
void Equipment::setGrainAbsorption_LKg        (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::grainAbsorption_LKg       , this->m_grainAbsorption_LKg       , this->enforceMin(val, "absorption")); }
void Equipment::setHopAbsorptionPellet_LKg    (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::hopAbsorptionPellet_LKg   , this->m_hopAbsorptionPellet_LKg   , this->enforceMin(val, "hop absorption (pellets)")); }
void Equipment::setHopAbsorptionLeaf_LKg      (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::hopAbsorptionLeaf_LKg     , this->m_hopAbsorptionLeaf_LKg     , this->enforceMin(val, "hop absorption (leaf)")); }
void Equipment::setFoundationVolume_l         (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::foundationVolume_l        , this->m_foundationVolume_l        , this->enforceMin(val, "foundation volume")); }
void Equipment::setBoilingPoint_c             (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::boilingPoint_c            , this->m_boilingPoint_c            , this->enforceMin(val, "boiling point of water")); }
void Equipment::setKettleInternalDiameter_cm  (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::kettleInternalDiameter_cm  , this->m_kettleInternalDiameter_cm  , val); }
void Equipment::setKettleOpeningDiameter_cm   (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::kettleOpeningDiameter_cm   , this->m_kettleOpeningDiameter_cm   , val); }
// ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
void Equipment::setHltType                    (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::hltType                    , this->m_hltType                    , val); }
void Equipment::setMashTunType                (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::mashTunType                , this->m_mashTunType                , val); }
void Equipment::setLauterTunType              (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::lauterTunType              , this->m_lauterTunType              , val); }
void Equipment::setKettleType                 (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::kettleType                 , this->m_kettleType                 , val); }
void Equipment::setFvType                     (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::fvType                     , this->m_fvType                     , val); }
void Equipment::setAgingVesselType            (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::agingVesselType            , this->m_agingVesselType            , val); }
void Equipment::setPackagingVesselType        (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::packagingVesselType        , this->m_packagingVesselType        , val); }
void Equipment::setHltVolume_l                (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::hltVolume_l                , this->m_hltVolume_l                , val); }
void Equipment::setKettleVolume_l             (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::kettleVolume_l             , this->m_kettleVolume_l             , this->enforceMin(val, "kettle volume")); }
void Equipment::setLauterTunVolume_l          (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::lauterTunVolume_l          , this->m_lauterTunVolume_l          , val); }
void Equipment::setFvVolume_l                 (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::fvVolume_l                 , this->m_fvVolume_l                 , this->enforceMin(val, "fermentor volume")); }
void Equipment::setAgingVesselVolume_l        (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::agingVesselVolume_l        , this->m_agingVesselVolume_l        , val); }
void Equipment::setPackagingVesselVolume_l    (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::packagingVesselVolume_l    , this->m_packagingVesselVolume_l    , val); }
void Equipment::setHltLoss_l                  (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::hltLoss_l                  , this->m_hltLoss_l                  , val); }
void Equipment::setMashTunLoss_l              (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::mashTunLoss_l              , this->m_mashTunLoss_l              , val); }
void Equipment::setFvLoss_l                   (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::fvLoss_l                   , this->m_fvLoss_l                   , val); }
void Equipment::setAgingVesselLoss_l          (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::agingVesselLoss_l          , this->m_agingVesselLoss_l          , val); }
void Equipment::setPackagingVesselLoss_l      (double                const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::packagingVesselLoss_l      , this->m_packagingVesselLoss_l      , val); }
void Equipment::setKettleOutflowPerMinute_l   (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::kettleOutflowPerMinute_l   , this->m_kettleOutflowPerMinute_l   , val); }
void Equipment::setHltWeight_kg               (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::hltWeight_kg               , this->m_hltWeight_kg               , val); }
void Equipment::setLauterTunWeight_kg         (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::lauterTunWeight_kg         , this->m_lauterTunWeight_kg         , val); }
void Equipment::setKettleWeight_kg            (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::kettleWeight_kg            , this->m_kettleWeight_kg            , val); }
void Equipment::setHltSpecificHeat_calGC      (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::hltSpecificHeat_calGC      , this->m_hltSpecificHeat_calGC      , val); }
void Equipment::setLauterTunSpecificHeat_calGC(std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::lauterTunSpecificHeat_calGC, this->m_lauterTunSpecificHeat_calGC, val); }
void Equipment::setKettleSpecificHeat_calGC   (std::optional<double> const   val) { SET_AND_NOTIFY(PropertyNames::Equipment::kettleSpecificHeat_calGC   , this->m_kettleSpecificHeat_calGC   , val); }
void Equipment::setHltNotes                   (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::hltNotes                   , this->m_hltNotes                   , val); }
void Equipment::setMashTunNotes               (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::mashTunNotes               , this->m_mashTunNotes               , val); }
void Equipment::setLauterTunNotes             (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::lauterTunNotes             , this->m_lauterTunNotes             , val); }
void Equipment::setFvNotes                    (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::fvNotes                    , this->m_fvNotes                    , val); }
void Equipment::setAgingVesselNotes           (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::agingVesselNotes           , this->m_agingVesselNotes           , val); }
void Equipment::setPackagingVesselNotes       (QString               const & val) { SET_AND_NOTIFY(PropertyNames::Equipment::packagingVesselNotes       , this->m_packagingVesselNotes       , val); }

bool Equipment::clearUnusedOptionalVessels() {
   bool changed = false;
   changed |= clearIfUnused<"HLT",
                 &Equipment::hltVolume_l,
                 &Equipment::hltLoss_l,
                 &Equipment::setHltLoss_l,
                 &Equipment::hltWeight_kg,
                 &Equipment::setHltWeight_kg,
                 &Equipment::hltSpecificHeat_calGC,
                 &Equipment::setHltSpecificHeat_calGC,
                 &Equipment::hltType,
                 &Equipment::setHltType,
                 &Equipment::hltNotes,
                 &Equipment::setHltNotes>(*this);

   changed |= clearIfUnused<"mash tun",
                 &Equipment::mashTunVolume_l, &Equipment::mashTunLoss_l, &Equipment::setMashTunLoss_l,
                 &Equipment::mashTunWeight_kg, &Equipment::setMashTunWeight_kg,
                 &Equipment::mashTunSpecificHeat_calGC, &Equipment::setMashTunSpecificHeat_calGC,
                 &Equipment::mashTunType, &Equipment::setMashTunType,
                 &Equipment::mashTunNotes, &Equipment::setMashTunNotes>(*this);

   changed |= clearIfUnused<"lauter tun",
                 &Equipment::lauterTunVolume_l, &Equipment::lauterTunDeadspaceLoss_l,
                 &Equipment::setLauterTunDeadspaceLoss_l,
                 &Equipment::lauterTunWeight_kg, &Equipment::setLauterTunWeight_kg,
                 &Equipment::lauterTunSpecificHeat_calGC, &Equipment::setLauterTunSpecificHeat_calGC,
                 &Equipment::lauterTunType, &Equipment::setLauterTunType,
                 &Equipment::lauterTunNotes, &Equipment::setLauterTunNotes>(*this);
   changed |= clearIfUnused<"aging vessel",
                 &Equipment::agingVesselVolume_l, &Equipment::agingVesselLoss_l, &Equipment::setAgingVesselLoss_l,
                 nullptr, nullptr, nullptr, nullptr,
                 &Equipment::agingVesselType, &Equipment::setAgingVesselType,
                 &Equipment::agingVesselNotes, &Equipment::setAgingVesselNotes>(*this);
   changed |= clearIfUnused<"packaging vessel",
                 &Equipment::packagingVesselVolume_l, &Equipment::packagingVesselLoss_l,
                 &Equipment::setPackagingVesselLoss_l,
                 nullptr, nullptr, nullptr, nullptr,
                 &Equipment::packagingVesselType, &Equipment::setPackagingVesselType,
                 &Equipment::packagingVesselNotes, &Equipment::setPackagingVesselNotes>(*this);
   return changed;
}

double Equipment::effectiveMashTunLoss_l() const {
   if (!this->mashesInKettle()) {
      return this->m_mashTunLoss_l;
   }
   //
   // There's no separate mash tun, so there's no mash tun loss.  Normally, clearUnusedOptionalVessels will have
   // zeroed m_mashTunLoss_l when the user saved the equipment in the editor.  But equipment from before we treated a
   // zero mash tun volume as "mash in the kettle" might still have a loss set.  We deliberately don't zero it in the DB
   // migration (as that would be hard for the user to see or undo), so we just ignore it here.  We only log this once
   // per object, as this function gets called a lot during recipe recalculations.
   //
   if (this->m_mashTunLoss_l > 0.0 && !this->m_loggedIgnoringMashTunLoss) {
      qWarning() <<
         Q_FUNC_INFO << "Equipment" << this->name() << "(#" << this->key() << ") has mash tun loss of" <<
         this->m_mashTunLoss_l << "L but no mash tun volume.  Ignoring the loss, as, with no separate mash tun, the "
         "mash happens in the kettle.";
      this->m_loggedIgnoringMashTunLoss = true;
   }
   return 0.0;
}

double Equipment::getLauteringDeadspaceLoss_l() const {
   return this->effectiveMashTunLoss_l() + (this->m_lauterTunVolume_l > 0 ? this->m_lauterTunDeadspaceLoss_l : 0.0);
}

bool Equipment::mashesInKettle() const {
   return this->m_mashTunVolume_l <= 0.0;
}

double Equipment::mashVesselVolume_l() const {
   return this->mashesInKettle() ? this->m_kettleVolume_l : this->m_mashTunVolume_l;
}

std::optional<double> Equipment::mashVesselHeatCapacity_kcalC() const {
   if (this->mashesInKettle()) {
      return 0.0;
   }
   if (this->m_mashTunWeight_kg && this->m_mashTunSpecificHeat_calGC) {
      // kg × cal/(g·°C) = kcal/°C
      return *this->m_mashTunWeight_kg * *this->m_mashTunSpecificHeat_calGC;
   }
   return std::nullopt;
}

double Equipment::calculatedPreBoilSize_l(double const boilTime_mins) const {
   return this->m_fvBatchSize_l +
          this->m_kettleTrubChillerLoss_l -
          this->m_topUpWater_l.value_or(Equipment::default_topUpWater_l) +
          (boilTime_mins / 60.0) *
             this->m_kettleEvaporationPerHour_l.value_or(Equipment::default_kettleEvaporationPerHour_l);
}

double Equipment::strikeWaterAllowance_l() const {
   return this->m_foundationVolume_l + this->effectiveMashTunLoss_l();
}

double Equipment::defaultPreBoilSize_l(double const boilTime_mins) const {
   //
   // kettleBoilSize_l is a single figure, with no boil time attached.  If it is what we would calculate for a 60 minute
   // boil (eg because we calculated it when reading dotBeer or BeerJSON, neither of which has a default pre-boil
   // volume), then we know how to adjust it for a different boil time.  Otherwise, it was set by the user (or read from
   // BeerXML), and we don't know what boil time it was meant for, so we leave it alone.
   //
   static constexpr double tolerance_l = 0.01;
   if (std::abs(this->m_kettleBoilSize_l - this->calculatedPreBoilSize_l(60.0)) < tolerance_l) {
      return this->calculatedPreBoilSize_l(boilTime_mins);
   }
   return this->m_kettleBoilSize_l;
}

double Equipment::hopAbsorption_LKg(std::optional<Hop::Form> const form) const {
   switch (form.value_or(Hop::Form::Pellet)) {
      case Hop::Form::Pellet:
      case Hop::Form::Powder:
         return this->m_hopAbsorptionPellet_LKg.value_or(Equipment::default_hopAbsorptionPellet_LKg);
      case Hop::Form::Leaf:
      case Hop::Form::Plug:
         return this->m_hopAbsorptionLeaf_LKg.value_or(Equipment::default_hopAbsorptionLeaf_LKg);
      case Hop::Form::Extract:
      case Hop::Form::WetLeaf:
         return 0.0;
      // As usual, no default case, because we want the compiler to warn if we missed one above
   }
   Q_UNREACHABLE();
}

double Equipment::wortEndOfBoil_l(double const kettleWort_l, double const boilTime_mins) const {
   //return kettleWort_l * (1 - (boilTime_min/(double)60) * (evapRate_pctHr/(double)100) );

   return kettleWort_l - (boilTime_mins / 60.0) * kettleEvaporationPerHour_l().value_or(Equipment::default_kettleEvaporationPerHour_l);
}

// This class supports NamedEntity::numRecipesUsedIn
IMPLEMENT_NUM_RECIPES_USED_IN(Equipment)

// Boilerplate code for FolderPropertyBase
FOLDER_BASE_COMMON_CODE(Equipment)