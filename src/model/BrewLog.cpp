/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/BrewLog.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Greg Meess <Daedalus12@gmail.com>
 *   • Jonatan Pålsson <jonatan.p@gmail.com>
 *   • Kregg Kemper <gigatropolis@yahoo.com>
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
 =====================================================================================================================*/
#include "model/BrewLog.h"

#include <algorithm>
#include <QDebug>
#include <QObject>
#include <QString>

#include "calculations/Algorithms.h"
#include "database/ObjectStoreWrapper.h"
#include "Localization.h"
#include "model/Boil.h"
#include "model/Equipment.h"
#include "model/Fermentation.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/NamedParameterBundle.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionYeast.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_BrewLog.cpp"
#endif

QString BrewLog::localisedName                              () { return tr("Brew Log"                          ); }
QString BrewLog::localisedName_brewDate                     () { return tr("Brew Date"                         ); }
QString BrewLog::localisedName_computedAlcoholByVolume_pct  () { return tr("ABV"                               ); }
QString BrewLog::localisedName_computedAttenuation_pct      () { return tr("Attenuation"                       ); }
QString BrewLog::localisedName_computedBrewhouseEfficiency_pct() { return tr("Brewhouse Efficiency"              ); }
QString BrewLog::localisedName_computedGrainToKettleEfficiency_pct() { return tr("Grain to Kettle Efficiency"        ); }
QString BrewLog::localisedName_expectedAlcoholByVolume_pct  () { return tr("Planned ABV"                       ); }
QString BrewLog::localisedName_expectedAttenuation_pct      () { return tr("Projected Attenuation"             ); }
QString BrewLog::localisedName_expectedBoilOff_l            () { return tr("Expected Boil-Off"                 ); }
QString BrewLog::localisedName_expectedBrewhouseEfficiency_pct() { return tr("Projected Brewhouse Efficiency"    ); }
QString BrewLog::localisedName_expectedFinalGravity_sg      () { return tr("Projected FG"                      ); }
QString BrewLog::localisedName_expectedMashFinalTemp_c      () { return tr("Projected Mash Final Temperature"  ); }
QString BrewLog::localisedName_expectedOriginalGravity_sg   () { return tr("Planned OG"                        ); }
QString BrewLog::localisedName_expectedPreBoilGravity_sg    () { return tr("Expected pre-boil specific gravity"); }
QString BrewLog::localisedName_expectedPreBoilVolume_l      () { return tr("Projected Volume Into Boil Kettle" ); }
QString BrewLog::localisedName_expectedStrikeTemp_c         () { return tr("Projected Strike Temperature"      ); }
QString BrewLog::localisedName_expectedTopUpPreFermentation_l() { return tr("Projected Top-Up Water (Pre-Fermentation)"); }
QString BrewLog::localisedName_expectedTopUpPreBoil_l        () { return tr("Projected Top-Up Water (Pre-Boil)"        ); }
QString BrewLog::localisedName_expectedVolumeIntoFv_l       () { return tr("Projected Volume Into Fermentation Vessel"); }
QString BrewLog::localisedName_fermentDate                  () { return tr("Ferment Date"                      ); }
QString BrewLog::localisedName_forecastAlcoholByVolume_pct  () { return tr("Projected ABV"                     ); }
QString BrewLog::localisedName_forecastOriginalGravity_sg   () { return tr("Projected OG"                      ); }
QString BrewLog::localisedName_measuredFinalGravity_sg      () { return tr("Measured FG"                       ); }
QString BrewLog::localisedName_measuredFinalVolume_l        () { return tr("Final Volume"                      ); }
QString BrewLog::localisedName_measuredMashFinalTemp_c      () { return tr("Mash Final Temperature"            ); }
QString BrewLog::localisedName_measuredOriginalGravity_sg   () { return tr("OG"                                ); }
QString BrewLog::localisedName_measuredPitchTemp_c          () { return tr("Measured Pitch Temperature"        ); }
QString BrewLog::localisedName_measuredPostBoilVolume_l     () { return tr("Post-Boil Volume"                  ); }
QString BrewLog::localisedName_measuredPreBoilGravity_sg    () { return tr("Measured pre-boil specific gravity"); }
QString BrewLog::localisedName_measuredPreBoilVolume_l      () { return tr("Volume Into Boil Kettle"           ); }
QString BrewLog::localisedName_measuredStrikeTemp_c         () { return tr("Strike Temperature"                ); }
QString BrewLog::localisedName_measuredTopUpPreFermentation_l() { return tr("Top-Up Water (Pre-Fermentation)"   ); }
QString BrewLog::localisedName_measuredTopUpPreBoil_l        () { return tr("Top-Up Water (Pre-Boil)"           ); }
QString BrewLog::localisedName_measuredVolumeIntoFv_l       () { return tr("Volume Into Fermentation Vessel"   ); }
QString BrewLog::localisedName_measuredWortClarity          () { return tr("Wort Clarity"                      ); }
QString BrewLog::localisedName_notes                        () { return tr("Notes"                             ); }
QString BrewLog::localisedName_projFermPoints               () { return tr("Projected Fermentation Points"     ); }

std::strong_ordering BrewLog::operator<=>(BrewLog const & other) const {
   // If two BrewLogs have the same Date, then we use name (ie batch number) to break the tie
   return Utils::Auto3WayCompare(this->m_brewDate, other.m_brewDate,
                                 this->name()     , other.name());
}

bool BrewLog::compareWith(NamedEntity const & other, QList<BtStringConst const *> * propertiesThatDiffer) const {
   // Base class (NamedEntity) will have ensured this cast is valid
   BrewLog const & rhs = static_cast<BrewLog const &>(other);
   // Base class will already have ensured names are equal
   return (
      AUTO_PROPERTY_COMPARE(this, rhs, m_brewDate   , PropertyNames::BrewLog::brewDate   , propertiesThatDiffer)
   );
}

ObjectStore & BrewLog::getObjectStoreTypedInstance() const {
   return ObjectStoreTyped<BrewLog>::getInstance();
}

TypeLookup const BrewLog::typeLookup {
   "BrewLog",
   {
      // Note that we need Enums to be treated as ints for the purposes of type lookup
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedBoilOff_l            , m_expectedBoilOff_l            , Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, brewDate                     , m_brewDate                     ,           NonPhysicalQuantity::Date       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, computedAlcoholByVolume_pct  , m_computedAlcoholByVolume_pct  ,           NonPhysicalQuantity::Percentage ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, computedAttenuation_pct      , m_computedAttenuation_pct      ,           NonPhysicalQuantity::Percentage ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, computedBrewhouseEfficiency_pct, m_computedBrewhouseEfficiency_pct,           NonPhysicalQuantity::Percentage ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, computedGrainToKettleEfficiency_pct, m_computedGrainToKettleEfficiency_pct,           NonPhysicalQuantity::Percentage ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedAlcoholByVolume_pct  , m_expectedAlcoholByVolume_pct  ,           NonPhysicalQuantity::Percentage ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedAttenuation_pct      , m_expectedAttenuation_pct      ,           NonPhysicalQuantity::Percentage ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedBrewhouseEfficiency_pct, m_expectedBrewhouseEfficiency_pct,           NonPhysicalQuantity::Percentage ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedFinalGravity_sg      , m_expectedFinalGravity_sg      , Measurement::PhysicalQuantity::Gravity    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedMashFinalTemp_c      , m_expectedMashFinalTemp_c      , Measurement::PhysicalQuantity::Temperature),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedOriginalGravity_sg   , m_expectedOriginalGravity_sg   , Measurement::PhysicalQuantity::Gravity    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedPreBoilGravity_sg    , m_expectedPreBoilGravity_sg    , Measurement::PhysicalQuantity::Gravity    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedPreBoilVolume_l      , m_expectedPreBoilVolume_l      , Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedStrikeTemp_c         , m_expectedStrikeTemp_c         , Measurement::PhysicalQuantity::Temperature),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedTopUpPreBoil_l       , m_expectedTopUpPreBoil_l       , Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedTopUpPreFermentation_l, m_expectedTopUpPreFermentation_l, Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, expectedVolumeIntoFv_l, m_expectedVolumeIntoFv_l, Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, fermentDate                  , m_fermentDate                  ,           NonPhysicalQuantity::Date       ),
      PROPERTY_TYPE_LOOKUP_NO_MV(BrewLog, forecastAlcoholByVolume_pct  , forecastAlcoholByVolume_pct    ,           NonPhysicalQuantity::Percentage ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, forecastOriginalGravity_sg   , m_forecastOriginalGravity_sg   , Measurement::PhysicalQuantity::Gravity    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredFinalGravity_sg      , m_measuredFinalGravity_sg      , Measurement::PhysicalQuantity::Gravity    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredFinalVolume_l        , m_measuredFinalVolume_l        , Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredMashFinalTemp_c      , m_measuredMashFinalTemp_c      , Measurement::PhysicalQuantity::Temperature),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredOriginalGravity_sg   , m_measuredOriginalGravity_sg   , Measurement::PhysicalQuantity::Gravity    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredPitchTemp_c          , m_measuredPitchTemp_c          , Measurement::PhysicalQuantity::Temperature),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredPostBoilVolume_l     , m_measuredPostBoilVolume_l     , Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredPreBoilGravity_sg    , m_measuredPreBoilGravity_sg    , Measurement::PhysicalQuantity::Gravity    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredPreBoilVolume_l      , m_measuredPreBoilVolume_l      , Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredStrikeTemp_c         , m_measuredStrikeTemp_c         , Measurement::PhysicalQuantity::Temperature),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredTopUpPreBoil_l       , m_measuredTopUpPreBoil_l       , Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredTopUpPreFermentation_l, m_measuredTopUpPreFermentation_l, Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredVolumeIntoFv_l, m_measuredVolumeIntoFv_l, Measurement::PhysicalQuantity::Volume     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, measuredWortClarity   , m_measuredWortClarity   , ENUM_INFO(Measurement::Qualitative::wortClarity)            ),
      PROPERTY_TYPE_LOOKUP_ENTRY(BrewLog, notes                        , m_notes                        ,           NonPhysicalQuantity::String     ),
   },
   // Parent class lookup
   {&OwnedByRecipe::typeLookup}
};

// Initializers
BrewLog::BrewLog(QString name) :
   BrewLog(QDate::currentDate(), name) {

   CONSTRUCTOR_END
   return;
}

BrewLog::BrewLog(Recipe const & recipe) :
   BrewLog(QDate::currentDate(), "") {
   this->m_recipeId = recipe.key();

   CONSTRUCTOR_END
   return;
}

BrewLog::BrewLog(QDate dateNow, QString const & name) :
   OwnedByRecipe      {name},
   loading            {false  },
   m_brewDate         {dateNow},
   m_fermentDate      {dateNow} {

   CONSTRUCTOR_END
   return;
}

BrewLog::BrewLog(NamedParameterBundle const & namedParameterBundle) :
   OwnedByRecipe{namedParameterBundle},
   loading            {false},
   SET_REGULAR_FROM_NPB (m_brewDate                     , namedParameterBundle, PropertyNames::BrewLog::brewDate                     ),
   SET_REGULAR_FROM_NPB (m_fermentDate                  , namedParameterBundle, PropertyNames::BrewLog::fermentDate                  ),
   SET_REGULAR_FROM_NPB (m_notes                        , namedParameterBundle, PropertyNames::BrewLog::notes                        ),
   SET_REGULAR_FROM_NPB (m_measuredPreBoilGravity_sg    , namedParameterBundle, PropertyNames::BrewLog::measuredPreBoilGravity_sg    ),
   SET_REGULAR_FROM_NPB (m_computedAlcoholByVolume_pct  , namedParameterBundle, PropertyNames::BrewLog::computedAlcoholByVolume_pct  ),
   SET_REGULAR_FROM_NPB (m_computedGrainToKettleEfficiency_pct, namedParameterBundle, PropertyNames::BrewLog::computedGrainToKettleEfficiency_pct),
   SET_REGULAR_FROM_NPB (m_computedBrewhouseEfficiency_pct, namedParameterBundle, PropertyNames::BrewLog::computedBrewhouseEfficiency_pct),
   SET_REGULAR_FROM_NPB (m_measuredPreBoilVolume_l      , namedParameterBundle, PropertyNames::BrewLog::measuredPreBoilVolume_l      ),
   SET_REGULAR_FROM_NPB (m_measuredStrikeTemp_c         , namedParameterBundle, PropertyNames::BrewLog::measuredStrikeTemp_c         ),
   SET_REGULAR_FROM_NPB (m_measuredMashFinalTemp_c      , namedParameterBundle, PropertyNames::BrewLog::measuredMashFinalTemp_c      ),
   SET_REGULAR_FROM_NPB (m_measuredOriginalGravity_sg   , namedParameterBundle, PropertyNames::BrewLog::measuredOriginalGravity_sg   ),
   SET_REGULAR_FROM_NPB (m_measuredPostBoilVolume_l     , namedParameterBundle, PropertyNames::BrewLog::measuredPostBoilVolume_l     ),
   SET_REGULAR_FROM_NPB (m_measuredVolumeIntoFv_l, namedParameterBundle, PropertyNames::BrewLog::measuredVolumeIntoFv_l),
   SET_REGULAR_FROM_NPB (m_measuredPitchTemp_c          , namedParameterBundle, PropertyNames::BrewLog::measuredPitchTemp_c          ),
   SET_REGULAR_FROM_NPB (m_measuredFinalGravity_sg      , namedParameterBundle, PropertyNames::BrewLog::measuredFinalGravity_sg      ),
   SET_REGULAR_FROM_NPB (m_computedAttenuation_pct      , namedParameterBundle, PropertyNames::BrewLog::computedAttenuation_pct      ),
   SET_REGULAR_FROM_NPB (m_measuredFinalVolume_l        , namedParameterBundle, PropertyNames::BrewLog::measuredFinalVolume_l        ),
   SET_REGULAR_FROM_NPB (m_expectedBoilOff_l            , namedParameterBundle, PropertyNames::BrewLog::expectedBoilOff_l            ),
   SET_REGULAR_FROM_NPB (m_expectedPreBoilGravity_sg    , namedParameterBundle, PropertyNames::BrewLog::expectedPreBoilGravity_sg    ),
   SET_REGULAR_FROM_NPB (m_expectedPreBoilVolume_l      , namedParameterBundle, PropertyNames::BrewLog::expectedPreBoilVolume_l      ),
   SET_REGULAR_FROM_NPB (m_expectedStrikeTemp_c         , namedParameterBundle, PropertyNames::BrewLog::expectedStrikeTemp_c         ),
   SET_REGULAR_FROM_NPB (m_expectedMashFinalTemp_c      , namedParameterBundle, PropertyNames::BrewLog::expectedMashFinalTemp_c      ),
   SET_REGULAR_FROM_NPB (m_expectedOriginalGravity_sg   , namedParameterBundle, PropertyNames::BrewLog::expectedOriginalGravity_sg   ),
   SET_REGULAR_FROM_NPB (m_forecastOriginalGravity_sg   , namedParameterBundle, PropertyNames::BrewLog::forecastOriginalGravity_sg   ),
   SET_REGULAR_FROM_NPB (m_expectedVolumeIntoFv_l, namedParameterBundle, PropertyNames::BrewLog::expectedVolumeIntoFv_l),
   SET_REGULAR_FROM_NPB (m_expectedFinalGravity_sg      , namedParameterBundle, PropertyNames::BrewLog::expectedFinalGravity_sg      ),
   SET_REGULAR_FROM_NPB (m_expectedBrewhouseEfficiency_pct, namedParameterBundle, PropertyNames::BrewLog::expectedBrewhouseEfficiency_pct),
   SET_REGULAR_FROM_NPB (m_expectedAlcoholByVolume_pct  , namedParameterBundle, PropertyNames::BrewLog::expectedAlcoholByVolume_pct  ),
   SET_REGULAR_FROM_NPB (m_expectedAttenuation_pct      , namedParameterBundle, PropertyNames::BrewLog::expectedAttenuation_pct      ),
   SET_OPT_ENUM_FROM_NPB(m_measuredWortClarity          , Measurement::Qualitative::WortClarity, namedParameterBundle, PropertyNames::BrewLog::measuredWortClarity),
   SET_REGULAR_FROM_NPB (m_expectedTopUpPreBoil_l       , namedParameterBundle, PropertyNames::BrewLog::expectedTopUpPreBoil_l       , std::nullopt),
   SET_REGULAR_FROM_NPB (m_measuredTopUpPreBoil_l       , namedParameterBundle, PropertyNames::BrewLog::measuredTopUpPreBoil_l       , std::nullopt),
   SET_REGULAR_FROM_NPB (m_expectedTopUpPreFermentation_l, namedParameterBundle, PropertyNames::BrewLog::expectedTopUpPreFermentation_l, std::nullopt),
   SET_REGULAR_FROM_NPB (m_measuredTopUpPreFermentation_l, namedParameterBundle, PropertyNames::BrewLog::measuredTopUpPreFermentation_l, std::nullopt) {

   CONSTRUCTOR_END
   return;
}

BrewLog::BrewLog(BrewLog const & other) :
   OwnedByRecipe                  {other                                },
   m_brewDate                     {other.m_brewDate                     },
   m_fermentDate                  {other.m_fermentDate                  },
   m_notes                        {other.m_notes                        },
   m_measuredPreBoilGravity_sg    {other.m_measuredPreBoilGravity_sg    },
   m_computedAlcoholByVolume_pct  {other.m_computedAlcoholByVolume_pct  },
   m_computedGrainToKettleEfficiency_pct{other.m_computedGrainToKettleEfficiency_pct},
   m_computedBrewhouseEfficiency_pct{other.m_computedBrewhouseEfficiency_pct},
   m_measuredPreBoilVolume_l      {other.m_measuredPreBoilVolume_l      },
   m_measuredStrikeTemp_c         {other.m_measuredStrikeTemp_c         },
   m_measuredMashFinalTemp_c      {other.m_measuredMashFinalTemp_c      },
   m_measuredOriginalGravity_sg   {other.m_measuredOriginalGravity_sg   },
   m_measuredPostBoilVolume_l     {other.m_measuredPostBoilVolume_l     },
   m_measuredVolumeIntoFv_l{other.m_measuredVolumeIntoFv_l},
   m_measuredPitchTemp_c          {other.m_measuredPitchTemp_c          },
   m_measuredFinalGravity_sg      {other.m_measuredFinalGravity_sg      },
   m_computedAttenuation_pct      {other.m_computedAttenuation_pct      },
   m_measuredFinalVolume_l        {other.m_measuredFinalVolume_l        },
   m_expectedBoilOff_l            {other.m_expectedBoilOff_l            },
   m_expectedPreBoilGravity_sg    {other.m_expectedPreBoilGravity_sg    },
   m_expectedPreBoilVolume_l      {other.m_expectedPreBoilVolume_l      },
   m_expectedStrikeTemp_c         {other.m_expectedStrikeTemp_c         },
   m_expectedMashFinalTemp_c      {other.m_expectedMashFinalTemp_c      },
   m_expectedOriginalGravity_sg   {other.m_expectedOriginalGravity_sg   },
   m_forecastOriginalGravity_sg   {other.m_forecastOriginalGravity_sg   },
   m_expectedVolumeIntoFv_l{other.m_expectedVolumeIntoFv_l},
   m_expectedFinalGravity_sg      {other.m_expectedFinalGravity_sg      },
   m_expectedBrewhouseEfficiency_pct{other.m_expectedBrewhouseEfficiency_pct},
   m_expectedAlcoholByVolume_pct  {other.m_expectedAlcoholByVolume_pct  },
   m_expectedAttenuation_pct      {other.m_expectedAttenuation_pct      },
   m_measuredWortClarity          {other.m_measuredWortClarity          },
   m_expectedTopUpPreBoil_l       {other.m_expectedTopUpPreBoil_l       },
   m_measuredTopUpPreBoil_l       {other.m_measuredTopUpPreBoil_l       },
   m_expectedTopUpPreFermentation_l {other.m_expectedTopUpPreFermentation_l},
   m_measuredTopUpPreFermentation_l {other.m_measuredTopUpPreFermentation_l} {

   CONSTRUCTOR_END
   return;
}

BrewLog::~BrewLog() = default;

void BrewLog::populateNote(Recipe * recipe) {
   this->m_recipeId = recipe->key();

   // Since we have the recipe, lets set some defaults The order in which
   // these are done is very specific. Please do not modify them without some
   // serious testing.

   //
   // Everything needs volumes of one type or another, so do them first.
   //
   // The expected volumes are the ones the recipe is designed around, which are also the ones its gravities are
   // calculated for: the pre-boil gravity is for the target pre-boil volume (falling back to the batch size if there
   // isn't one -- see Recipe::boilGrav) and the OG is for the batch size.  The measured volumes start out the same, for
   // the brewer to overwrite with what they actually get.
   //
   // We used to take the post-boil volume and the volume into the fermenter from the volumes the recipe calculates from
   // the water in the mash (Recipe::postBoilVolume_l and Recipe::finalVolume_l).  So, if there was not enough water in
   // the mash, the brew log would show the full pre-boil volume but less wort going into the fermenter than the batch
   // size, which was confusing.  Not having enough mash water is a problem with the recipe, so we now warn about it
   // when the brewer starts the brew (see MainWindow).
   //
   auto const boil  = recipe->boil();
   auto const equip = recipe->equipment();
   double const boilTime_mins = boil ? boil->boilTime_mins() : Boil::default_boilTime_mins;
   double const batchSize_l   = recipe->batchSize_l();
   double const preBoil_l     = boil ? boil->preBoilSize_l().value_or(batchSize_l) : batchSize_l;
   double const postBoil_l    = equip ? std::max(equip->wortEndOfBoil_l(preBoil_l, boilTime_mins), 0.0) : preBoil_l;
   this->setExpectedPreBoilVolume_l(preBoil_l  );
   this->setMeasuredPreBoilVolume_l(preBoil_l  );
   this->setMeasuredPostBoilVolume_l(postBoil_l);
   this->setExpectedVolumeIntoFv_l (batchSize_l);
   this->setMeasuredVolumeIntoFv_l (batchSize_l);
   // The final volume is what goes into the keg or bottles (as the brew log widget's tooltip says), so we start from
   // the packaged volume the recipe is designed to give, ie the batch size less losses in the fermenter (including to
   // dry hops) and in any aging or packaging vessel.
   this->setMeasuredFinalVolume_l  (recipe->packagedVolume_l());
   // As with other measured values, we start from what the recipe expects
   this->setMeasuredWortClarity(recipe->wortClarity());
   //
   // Same for top-up water.  NB: For pre-boil, this is Recipe::effectiveTopUpPreBoil_l, rather than
   // Recipe::topUpPreBoil_l, because we want to include the water in a recipe without a mash.
   //
   std::optional<double> const topUpPreBoil_l =
      recipe->effectiveTopUpPreBoil_l() > 0.0 ? std::optional<double>{recipe->effectiveTopUpPreBoil_l()} : std::nullopt;
   std::optional<double> const topUpPreFermentation_l =
      recipe->topUpPreFermentation_l().value_or(0.0) > 0.0 ? recipe->topUpPreFermentation_l() : std::nullopt;
   this->setExpectedTopUpPreBoil_l(topUpPreBoil_l);
   this->setMeasuredTopUpPreBoil_l(topUpPreBoil_l);
   this->setExpectedTopUpPreFermentation_l(topUpPreFermentation_l);
   this->setMeasuredTopUpPreFermentation_l(topUpPreFermentation_l);

   if (equip) {
      this->setExpectedBoilOff_l(
         equip->kettleEvaporationPerHour_l().value_or(Equipment::default_kettleEvaporationPerHour_l) * (boilTime_mins/60.0)
      );
   }

   // Out of the gate, we expect projected to be the measured.
   this->setMeasuredPreBoilGravity_sg( recipe->boilGrav() );
   this->setExpectedPreBoilGravity_sg(recipe->boilGrav() );

   if (recipe->mash()) {
      if (auto const steps = recipe->mash()->mashSteps();
          !steps.isEmpty()) {
         if (auto const firstStep = steps.at(0); firstStep) {
            double const strikeTemp = firstStep->infuseTemp_c().value_or(firstStep->startTemp_c());
            this->setMeasuredStrikeTemp_c(strikeTemp);
            this->setExpectedStrikeTemp_c(strikeTemp);
         }
      }

      // Final temperature of the mash proper, ie before any mash-out or sparge
      if (std::optional<double> const finalRestTemp_c = recipe->mash()->finalRestTemp_c(); finalRestTemp_c) {
         this->setMeasuredMashFinalTemp_c(*finalRestTemp_c);
         this->setExpectedMashFinalTemp_c(*finalRestTemp_c);
      }
   }

   this->setMeasuredOriginalGravity_sg(recipe->og());
   this->setExpectedOriginalGravity_sg(recipe->og());
   this->setForecastOriginalGravity_sg(recipe->og());

   auto const fermentation = recipe->fermentation();
   if (fermentation &&
       fermentation->primary() &&
       fermentation->primary()->startTemp_c()) {
      this->setMeasuredPitchTemp_c(*fermentation->primary()->startTemp_c()); // Replaces parent->primaryTemp_c()
   }

   this->setMeasuredFinalGravity_sg( recipe->fg());
   this->setExpectedFinalGravity_sg( recipe->fg() );

   this->setExpectedBrewhouseEfficiency_pct(recipe->brewhouseEfficiency_pct());
   this->setComputedBrewhouseEfficiency_pct(recipe->isPredominantlyExtract() ? 0.0 : recipe->brewhouseEfficiency_pct());
   this->setExpectedAlcoholByVolume_pct( recipe->ABV_pct());

   //
   // As in Recipe's FG calculation, we use the highest attenuation of the yeasts that ferment the beer (ie ignoring
   // any souring culture pitched in the mash or kettle -- see Recipe::fermentingYeastAdditions), preferring the
   // attenuation specified for the addition, if there is one, over the yeast's typical value.
   //
   double atten_pct = -1.0;
   for (auto const & yeastAddition : recipe->fermentingYeastAdditions()) {
      double const additionAtten_pct =
         yeastAddition->attenuation_pct().value_or(yeastAddition->yeast()->attenuationTypical_pct());
      if (additionAtten_pct > atten_pct) {
         atten_pct = additionAtten_pct;
      }
   }

   if (atten_pct < 0.0) {
      atten_pct = Yeast::DefaultAttenuation_pct; // Use an average attenuation;
   }
   this->setExpectedAttenuation_pct(atten_pct);
   return;
}

//============================================= "GETTER" MEMBER FUNCTIONS ==============================================
QDate   BrewLog::brewDate         () const { return this->m_brewDate; }
QString BrewLog::brewDate_str     () const { return this->m_brewDate.toString(); }
QString BrewLog::brewDate_short   () const { return Localization::displayDateUserFormated(this->m_brewDate); }
QDate   BrewLog::fermentDate      () const { return this->m_fermentDate; }
QString BrewLog::fermentDate_str  () const { return this->m_fermentDate.toString(); }
QString BrewLog::fermentDate_short() const { return Localization::displayDateUserFormated(this->m_fermentDate); }
QString BrewLog::notes            () const { return this->m_notes            ; }
double  BrewLog::measuredPreBoilGravity_sg    () const { return this->m_measuredPreBoilGravity_sg    ; }
double  BrewLog::computedAlcoholByVolume_pct  () const { return this->m_computedAlcoholByVolume_pct  ; }
double  BrewLog::computedAttenuation_pct      () const { return this->m_computedAttenuation_pct      ; }
double  BrewLog::measuredPreBoilVolume_l      () const { return this->m_measuredPreBoilVolume_l      ; }
double  BrewLog::computedGrainToKettleEfficiency_pct() const { return this->m_computedGrainToKettleEfficiency_pct; }
double  BrewLog::computedBrewhouseEfficiency_pct() const { return this->m_computedBrewhouseEfficiency_pct; }
double  BrewLog::measuredStrikeTemp_c         () const { return this->m_measuredStrikeTemp_c         ; }
double  BrewLog::measuredMashFinalTemp_c      () const { return this->m_measuredMashFinalTemp_c      ; }
double  BrewLog::measuredOriginalGravity_sg   () const { return this->m_measuredOriginalGravity_sg   ; }
double  BrewLog::measuredVolumeIntoFv_l() const { return this->m_measuredVolumeIntoFv_l; }
std::optional<Measurement::Qualitative::WortClarity> BrewLog::measuredWortClarity     () const { return this->m_measuredWortClarity; }
std::optional<int>                                   BrewLog::measuredWortClarityAsInt() const { return Optional::toOptInt(this->m_measuredWortClarity); }
double  BrewLog::measuredPostBoilVolume_l     () const { return this->m_measuredPostBoilVolume_l     ; }
double  BrewLog::measuredPitchTemp_c          () const { return this->m_measuredPitchTemp_c          ; }
double  BrewLog::measuredFinalGravity_sg      () const { return this->m_measuredFinalGravity_sg      ; }
double  BrewLog::measuredFinalVolume_l        () const { return this->m_measuredFinalVolume_l        ; }
double  BrewLog::expectedPreBoilGravity_sg    () const { return this->m_expectedPreBoilGravity_sg    ; }
double  BrewLog::expectedPreBoilVolume_l      () const { return this->m_expectedPreBoilVolume_l      ; }
double  BrewLog::expectedStrikeTemp_c         () const { return this->m_expectedStrikeTemp_c         ; }
double  BrewLog::expectedMashFinalTemp_c      () const { return this->m_expectedMashFinalTemp_c      ; }
double  BrewLog::expectedOriginalGravity_sg   () const { return this->m_expectedOriginalGravity_sg   ; }
double  BrewLog::forecastOriginalGravity_sg   () const { return this->m_forecastOriginalGravity_sg   ; }
double  BrewLog::expectedVolumeIntoFv_l() const { return this->m_expectedVolumeIntoFv_l; }
double  BrewLog::expectedFinalGravity_sg      () const { return this->m_expectedFinalGravity_sg      ; }
double  BrewLog::expectedBrewhouseEfficiency_pct() const { return this->m_expectedBrewhouseEfficiency_pct; }
double  BrewLog::expectedAlcoholByVolume_pct  () const { return this->m_expectedAlcoholByVolume_pct  ; }
double  BrewLog::expectedAttenuation_pct      () const { return this->m_expectedAttenuation_pct      ; }
double  BrewLog::expectedBoilOff_l            () const { return this->m_expectedBoilOff_l            ; }
std::optional<double> BrewLog::expectedTopUpPreBoil_l        () const { return this->m_expectedTopUpPreBoil_l        ; }
std::optional<double> BrewLog::measuredTopUpPreBoil_l        () const { return this->m_measuredTopUpPreBoil_l        ; }
std::optional<double> BrewLog::expectedTopUpPreFermentation_l() const { return this->m_expectedTopUpPreFermentation_l; }
std::optional<double> BrewLog::measuredTopUpPreFermentation_l() const { return this->m_measuredTopUpPreFermentation_l; }

double  BrewLog::expectedGrainToKettleEfficiency_pct() const {
   // The proportion of the extract that gets from the kettle to the fermenter is the same as the proportion of the wort
   double const endOfBoil_l   = this->m_expectedPreBoilVolume_l - this->m_expectedBoilOff_l;
   double const transferred_l = this->m_expectedVolumeIntoFv_l - this->m_expectedTopUpPreFermentation_l.value_or(0.0);
   if (transferred_l <= 0.0 || endOfBoil_l <= transferred_l) {
      return this->m_expectedBrewhouseEfficiency_pct;
   }
   return this->m_expectedBrewhouseEfficiency_pct * endOfBoil_l / transferred_l;
}

bool BrewLog::isBrewhouseEfficiencyMeaningful() const {
   // Unlike recipe(), owner() is OK to call if we don't have a recipe
   auto const recipe = this->owner();
   return !recipe || !recipe->isPredominantlyExtract();
}

QString BrewLog::explanationOfNoBrewhouseEfficiency() {
   return tr("This is an all-extract or predominantly-extract brew, so brewhouse efficiency isn't a meaningful measure.");
}

double  BrewLog::forecastAlcoholByVolume_pct  () const {
   // As elsewhere, 0.0 means "not (yet) measured"
   if (this->m_measuredOriginalGravity_sg <= 1.0) {
      return this->m_expectedAlcoholByVolume_pct;
   }

   //
   // We assume that the fermentation goes as the recipe expects, ie that we get the same apparent attenuation.  We work
   // this out from the expected OG and FG, rather than using m_expectedAttenuation_pct, because the latter is just the
   // figure for the yeast, so does not allow for the mash profile (see Recipe::fgCalcUsesMash) or for unfermentable
   // sugars (eg lactose).  This also means that, if the measured OG is the same as the expected one, then the forecast
   // ABV is the same as the expected one too.
   //
   double attenuation = this->m_expectedAttenuation_pct / 100.0;
   if (this->m_expectedOriginalGravity_sg > 1.0 && this->m_expectedFinalGravity_sg > 0.0) {
      attenuation = (this->m_expectedOriginalGravity_sg - this->m_expectedFinalGravity_sg) /
                    (this->m_expectedOriginalGravity_sg - 1.0);
   }
   double const forecastFinalGravity_sg = 1.0 + (this->m_measuredOriginalGravity_sg - 1.0) * (1.0 - attenuation);
   if (forecastFinalGravity_sg > this->m_measuredOriginalGravity_sg) {
      // Can only happen with a negative attenuation
      return this->m_expectedAlcoholByVolume_pct;
   }
   return Algorithms::abvFromOgAndFg(this->m_measuredOriginalGravity_sg, forecastFinalGravity_sg);
}

// Setters=====================================================================
void BrewLog::setBrewDate(QDate const & date) {
   SET_AND_NOTIFY(PropertyNames::BrewLog::brewDate, this->m_brewDate, date);
   if (this->key() > 0) {
      // .:TBD:. Do we really need this special signal when we could use the generic changed one?
      emit brewDateChanged(date);
   }
   return;
}

void BrewLog::setFermentDate(QDate const & date) {
   SET_AND_NOTIFY(PropertyNames::BrewLog::fermentDate, this->m_fermentDate, date);
   return;
}

void BrewLog::setNotes(QString const& var) {
   SET_AND_NOTIFY(PropertyNames::BrewLog::notes, this->m_notes, var);
   return;
}

void BrewLog::setLoading(bool flag) { this->loading = flag; }

// These five items cause the calculated fields to change. I should do this
// with signals/slots, likely, but the *only* slot for the signal will be
// the BrewLog.
void BrewLog::setMeasuredPreBoilGravity_sg(double var) {
   SET_AND_NOTIFY(PropertyNames::BrewLog::measuredPreBoilGravity_sg, this->m_measuredPreBoilGravity_sg, var);

   // write the value to the DB if requested
   if (!this->loading) {
      this->calculateGrainToKettleEfficiency_pct();
      this->calculateOg();
   }
   return;
}

void BrewLog::setMeasuredPreBoilVolume_l(double var) {
   SET_AND_NOTIFY(PropertyNames::BrewLog::measuredPreBoilVolume_l, this->m_measuredPreBoilVolume_l, var);

   if (!this->loading) {
      this->calculateGrainToKettleEfficiency_pct();
      this->calculateOg();
      this->calculateBrewhouseEfficiency_pct();
   }
   return;
}

void BrewLog::setMeasuredOriginalGravity_sg(double var) {
   SET_AND_NOTIFY(PropertyNames::BrewLog::measuredOriginalGravity_sg, this->m_measuredOriginalGravity_sg, var);

   if (!this->loading) {
      this->calculateBrewhouseEfficiency_pct();
      this->calculateActualABV_pct();
      this->calculateAttenuation_pct();
   }
   return;
}

void BrewLog::setMeasuredVolumeIntoFv_l(double var) {
   SET_AND_NOTIFY(PropertyNames::BrewLog::measuredVolumeIntoFv_l, this->m_measuredVolumeIntoFv_l, var);

   if (!this->loading) {
      this->calculateBrewhouseEfficiency_pct();
   }
   return;
}

void BrewLog::setMeasuredTopUpPreFermentation_l(std::optional<double> const val) {
   SET_AND_NOTIFY(PropertyNames::BrewLog::measuredTopUpPreFermentation_l, this->m_measuredTopUpPreFermentation_l, val);

   if (!this->loading) {
      this->calculateOg();
   }
   return;
}

void BrewLog::setMeasuredWortClarity(std::optional<Measurement::Qualitative::WortClarity> const val) {
   SET_AND_NOTIFY(PropertyNames::BrewLog::measuredWortClarity, this->m_measuredWortClarity, val);
   return;
}

void BrewLog::setMeasuredWortClarityAsInt(std::optional<int> const val) {
   this->setMeasuredWortClarity(Optional::fromOptInt<Measurement::Qualitative::WortClarity>(val));
   return;
}

void BrewLog::setMeasuredFinalGravity_sg(double var) {
   SET_AND_NOTIFY(PropertyNames::BrewLog::measuredFinalGravity_sg, this->m_measuredFinalGravity_sg, var);

   if (!this->loading) {
      this->calculateActualABV_pct();
      this->calculateAttenuation_pct();
   }
   return;
}

void BrewLog::setComputedAlcoholByVolume_pct  (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::computedAlcoholByVolume_pct  , this->m_computedAlcoholByVolume_pct  , var); }
void BrewLog::setComputedAttenuation_pct      (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::computedAttenuation_pct      , this->m_computedAttenuation_pct      , var); }
void BrewLog::setComputedGrainToKettleEfficiency_pct(double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::computedGrainToKettleEfficiency_pct, this->m_computedGrainToKettleEfficiency_pct, var); }
void BrewLog::setComputedBrewhouseEfficiency_pct(double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::computedBrewhouseEfficiency_pct, this->m_computedBrewhouseEfficiency_pct, var); }
void BrewLog::setExpectedTopUpPreBoil_l        (std::optional<double> const val) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedTopUpPreBoil_l       , this->m_expectedTopUpPreBoil_l       , val); }
void BrewLog::setMeasuredTopUpPreBoil_l        (std::optional<double> const val) { SET_AND_NOTIFY(PropertyNames::BrewLog::measuredTopUpPreBoil_l       , this->m_measuredTopUpPreBoil_l       , val); }
void BrewLog::setExpectedTopUpPreFermentation_l(std::optional<double> const val) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedTopUpPreFermentation_l, this->m_expectedTopUpPreFermentation_l, val); }
void BrewLog::setMeasuredStrikeTemp_c         (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::measuredStrikeTemp_c         , this->m_measuredStrikeTemp_c         , var); }
void BrewLog::setMeasuredMashFinalTemp_c      (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::measuredMashFinalTemp_c      , this->m_measuredMashFinalTemp_c      , var); }
void BrewLog::setMeasuredPostBoilVolume_l     (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::measuredPostBoilVolume_l     , this->m_measuredPostBoilVolume_l     , var); }
void BrewLog::setMeasuredPitchTemp_c          (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::measuredPitchTemp_c          , this->m_measuredPitchTemp_c          , var); }
void BrewLog::setMeasuredFinalVolume_l        (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::measuredFinalVolume_l        , this->m_measuredFinalVolume_l        , var); }
void BrewLog::setExpectedPreBoilGravity_sg    (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedPreBoilGravity_sg    , this->m_expectedPreBoilGravity_sg    , var); }
void BrewLog::setExpectedPreBoilVolume_l      (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedPreBoilVolume_l      , this->m_expectedPreBoilVolume_l      , var); }
void BrewLog::setExpectedStrikeTemp_c         (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedStrikeTemp_c         , this->m_expectedStrikeTemp_c         , var); }
void BrewLog::setExpectedMashFinalTemp_c      (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedMashFinalTemp_c      , this->m_expectedMashFinalTemp_c      , var); }
void BrewLog::setExpectedOriginalGravity_sg   (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedOriginalGravity_sg   , this->m_expectedOriginalGravity_sg   , var); }
void BrewLog::setForecastOriginalGravity_sg   (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::forecastOriginalGravity_sg   , this->m_forecastOriginalGravity_sg   , var); }
void BrewLog::setExpectedVolumeIntoFv_l(double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedVolumeIntoFv_l, this->m_expectedVolumeIntoFv_l, var); }
void BrewLog::setExpectedFinalGravity_sg      (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedFinalGravity_sg      , this->m_expectedFinalGravity_sg      , var); }
void BrewLog::setExpectedBrewhouseEfficiency_pct(double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedBrewhouseEfficiency_pct, this->m_expectedBrewhouseEfficiency_pct, var); }
void BrewLog::setExpectedAlcoholByVolume_pct  (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedAlcoholByVolume_pct  , this->m_expectedAlcoholByVolume_pct  , var); }
void BrewLog::setExpectedAttenuation_pct      (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedAttenuation_pct      , this->m_expectedAttenuation_pct      , var); }
void BrewLog::setExpectedBoilOff_l            (double const var) { SET_AND_NOTIFY(PropertyNames::BrewLog::expectedBoilOff_l            , this->m_expectedBoilOff_l            , var); }

// calculators -- these kind of act as both setters and getters.  Likely bad
// form
double BrewLog::calculateGrainToKettleEfficiency_pct() {
   //
   // This is the same idea as brewhouse efficiency (see calculateBrewhouseEfficiency_pct below), but for what gets into
   // the kettle.  Ie, it is the percentage of the grain's potential sugar that is actually in the wort at the start of
   // the boil.  So, we don't count fermentables that are added later.  And, if there is any extract, sugar, etc in the
   // wort, we have to take that off to see what we got from the grain.
   //
   // (Between versions 5.2.0 and 5.4.0, we instead compared with the amount of sugar the recipe expected to be in the
   // kettle, so the result was 100% if everything went to plan.)
   //
   double efficiency_pct = 0.0;
   auto const recipe = this->recipe();
   if (recipe && !recipe->isPredominantlyExtract() &&
       this->m_measuredPreBoilVolume_l > 0.0 && this->m_measuredPreBoilGravity_sg > 1.0) {
      Recipe::PreBoilSugars const preBoilSugars = recipe->preBoilSugars();
      if (preBoilSugars.maxFromGrain_kg > 0.0) {
         double const actualSugar_kg =
            Algorithms::WortComposition::fromSgAndVolume(this->m_measuredPreBoilGravity_sg,
                                                         this->m_measuredPreBoilVolume_l).extract_kg;
         // If the gravity is so low that there's less sugar than we added as extract etc, a measurement must be wrong
         double const actualFromGrain_kg = std::max(0.0, actualSugar_kg - preBoilSugars.existing_kg);
         efficiency_pct = 100.0 * actualFromGrain_kg / preBoilSugars.maxFromGrain_kg;
      }
   }
   qDebug() <<
      Q_FUNC_INFO << "Measured pre-boil gravity:" << this->m_measuredPreBoilGravity_sg << ", volume:" <<
      this->m_measuredPreBoilVolume_l << "L, so grain to kettle efficiency:" << efficiency_pct << "%";

   this->setComputedGrainToKettleEfficiency_pct(efficiency_pct);
   return efficiency_pct;
}

void BrewLog::calculateMissingEfficiencies() {
   for (BrewLog * brewLog : ObjectStoreWrapper::getAllRaw<BrewLog>()) {
      if (!brewLog->owner()) {
         // Without the recipe, there's nothing we can calculate
         continue;
      }
      if (brewLog->m_computedGrainToKettleEfficiency_pct <= 0.0) {
         brewLog->calculateGrainToKettleEfficiency_pct();
      }
      if (brewLog->m_computedBrewhouseEfficiency_pct <= 0.0) {
         brewLog->calculateBrewhouseEfficiency_pct();
      }
   }
   return;
}

void BrewLog::calculateMissingExpectedAbvs() {
   for (BrewLog * brewLog : ObjectStoreWrapper::getAllRaw<BrewLog>()) {
      if (brewLog->m_expectedAlcoholByVolume_pct <= 0.0 &&
          brewLog->m_expectedOriginalGravity_sg  >  1.0 &&
          brewLog->m_expectedFinalGravity_sg     >  0.0 &&
          brewLog->m_expectedOriginalGravity_sg  >= brewLog->m_expectedFinalGravity_sg) {
         brewLog->setExpectedAlcoholByVolume_pct(
            Algorithms::abvFromOgAndFg(brewLog->m_expectedOriginalGravity_sg, brewLog->m_expectedFinalGravity_sg)
         );
      }
   }
   return;
}

void BrewLog::calculateMissingForecastOgs() {
   for (BrewLog * brewLog : ObjectStoreWrapper::getAllRaw<BrewLog>()) {
      if (brewLog->m_forecastOriginalGravity_sg <= 0.0 &&
          brewLog->m_measuredPreBoilGravity_sg  >  1.0 &&
          brewLog->m_measuredPreBoilVolume_l    >  0.0) {
         brewLog->calculateOg();
      }
   }
   return;
}

// The idea is that based on the preboil gravity, estimate what the actual OG will be.
double BrewLog::calculateOg() {
   double const expectedEndOfBoil_l = this->m_expectedPreBoilVolume_l - this->m_expectedBoilOff_l;
   if (expectedEndOfBoil_l <= 0.0) {
      return 0.0;
   }
   if (this->m_measuredPreBoilGravity_sg <= 1.0 || this->m_measuredPreBoilVolume_l <= 0.0) {
      // As elsewhere, 0.0 means "not (yet) measured".  In this case, the best forecast is what the recipe says.
      this->setForecastOriginalGravity_sg(this->m_expectedOriginalGravity_sg);
      return this->m_expectedOriginalGravity_sg;
   }
   //
   // Boiling (or topping up) changes the amount of water but not the amount of extract.  So, to get from the measured
   // pre-boil volume to the expected post-boil volume, we take out (or add) the difference as water.  (We used to
   // assume that "gravity points × volume" stays constant, which is only an approximation.)
   //
   // We also need to add any extract, sugar etc that the recipe adds after the pre-boil gravity is measured.  This doesn't
   // change the volume, because the volumes in the recipe already allow for it.
   //
   auto const recipe = this->recipe();
   Recipe::LateSugars const lateSugars = recipe ? recipe->lateSugars() : Recipe::LateSugars{};
   double const extractAtEndOfBoil_kg =
      Algorithms::WortComposition::fromSgAndVolume(this->m_measuredPreBoilGravity_sg,
                                                   this->m_measuredPreBoilVolume_l).extract_kg + lateSugars.inKettle_kg;
   double calculatedOriginalGravity_sg =
      Algorithms::WortComposition::fromExtractAndVolume(extractAtEndOfBoil_kg, expectedEndOfBoil_l).sg();
   //
   // What we have now is the gravity at the end of the boil, which is unaffected by leaving some of the wort behind in the
   // kettle.  If water and/or sugar is added in the fermenter, we need to allow for it being mixed with the wort that
   // gets that far.
   //
   // The expected volume into the fermenter includes the expected top-up water, so we have to take that off to get the
   // amount of wort.  As in Recipe, if that doesn't leave anything, the top-up water can't be right, so we ignore it.
   //
   double const expectedTopUpPreFermentation_l = this->m_expectedTopUpPreFermentation_l.value_or(0.0);
   double const topUpPreFermentation_l         = this->m_measuredTopUpPreFermentation_l.value_or(expectedTopUpPreFermentation_l);
   double const transferred_l                  = this->m_expectedVolumeIntoFv_l - expectedTopUpPreFermentation_l;
   if (transferred_l > 0.0 && (topUpPreFermentation_l > 0.0 || lateSugars.inFermenter_kg > 0.0)) {
      double const extractInFermenter_kg =
         extractAtEndOfBoil_kg * transferred_l / expectedEndOfBoil_l + lateSugars.inFermenter_kg;
      calculatedOriginalGravity_sg =
         Algorithms::WortComposition::fromExtractAndVolume(extractInFermenter_kg,
                                                           transferred_l + topUpPreFermentation_l).sg();
   }
   this->setForecastOriginalGravity_sg(calculatedOriginalGravity_sg);
   return calculatedOriginalGravity_sg;
}

double BrewLog::calculateBrewhouseEfficiency_pct() {
   //
   // See Recipe::brewhouseEfficiency_pct for the definition of brewhouse efficiency.
   //
   // It is only about sugar from grain, whereas the measured OG includes any extract, sugar, etc.  We know how much of
   // that was added, but, as some of it gets left behind in the kettle, we have to take off the amount that the recipe
   // expects to end up in the fermenter.  If everything goes to plan, we then get the same efficiency as is on the
   // recipe.
   //
   // (Up to and including version 5.4.0, we instead compared the total amount of sugar in the fermenter with the total
   // available from all fermentables.  So, when a recipe had some extract or sugar, the efficiency came out higher than
   // what was on the recipe, even if everything went to plan.)
   //
   // We use the measured volume into the fermenter if we have it (which is why setMeasuredVolumeIntoFv_l calls this
   // function), and the expected one otherwise.
   //
   // Here and elsewhere, for all the measured gravities, 0.0 means "not (yet) measured".  For OG, we also need it to be
   // more than 1.0 for the sums to make sense.
   //
   double efficiency_pct = 0.0;
   auto const recipe = this->recipe();
   double const volumeIntoFv_l = this->m_measuredVolumeIntoFv_l > 0.0 ? this->m_measuredVolumeIntoFv_l :
                                                                         this->m_expectedVolumeIntoFv_l;
   if (recipe && !recipe->isPredominantlyExtract() &&
       volumeIntoFv_l > 0.0 && this->m_measuredOriginalGravity_sg > 1.0) {
      // The maximum possible is if all the starches are converted to sugar by the mash, and none of that is lost
      double const maxFromGrain_kg = recipe->sugarTotals().sugarsFromStarch_all_kg;
      if (maxFromGrain_kg > 0.0) {
         double const actualSugar_kg =
            Algorithms::WortComposition::fromSgAndVolume(this->m_measuredOriginalGravity_sg, volumeIntoFv_l).extract_kg;
         // As above, a negative amount would mean that a measurement must be wrong
         double const actualFromGrain_kg = std::max(0.0, actualSugar_kg - recipe->existingSugarsIntoFermenter_kg());
         efficiency_pct = 100.0 * actualFromGrain_kg / maxFromGrain_kg;
      }
   }
   qDebug() <<
      Q_FUNC_INFO << "Measured OG:" << this->m_measuredOriginalGravity_sg << ", volume into FV:" << volumeIntoFv_l <<
      "L, so brewhouse efficiency:" << efficiency_pct << "%";

   this->setComputedBrewhouseEfficiency_pct(efficiency_pct);
   return efficiency_pct;
}

double BrewLog::calculateActualABV_pct() {
   //
   // We can only calculate the actual ABV once we have measured both OG and FG.  Until then, we use 0.0 to mean "not
   // known".  (Previously we used NaN, but that can't be stored in a dotBeer or BeerJSON file; and, if FG had not been
   // measured, we would calculate ABV from an FG of 0.)
   //
   double abv_pct = 0.0;
   if (this->m_measuredOriginalGravity_sg > 1.0 &&
       this->m_measuredFinalGravity_sg > 0.0 &&
       this->m_measuredOriginalGravity_sg >= this->m_measuredFinalGravity_sg) {
      abv_pct = Algorithms::abvFromOgAndFg(this->m_measuredOriginalGravity_sg, this->m_measuredFinalGravity_sg);
   }
   this->setComputedAlcoholByVolume_pct(abv_pct);
   return abv_pct;
}

double BrewLog::calculateAttenuation_pct() {
   //
   // Calculate measured attenuation based on user-reported values for post-boil OG and post-ferment FG.  As with
   // ABV, we need both to have been measured (and OG to be more than 1.0, otherwise we'd be dividing by zero or
   // getting a nonsense answer).  Similarly, if FG is more than OG then one of the measurements must be wrong.  (And a
   // negative attenuation would mean that, if we exported the recipe to a dotBeer file, we couldn't read it back in.)
   // In all these cases, we return 0.0 to mean "not known".
   //
   double attenuation_pct = 0.0;
   if (this->m_measuredOriginalGravity_sg > 1.0 &&
       this->m_measuredFinalGravity_sg > 0.0 &&
       this->m_measuredOriginalGravity_sg >= this->m_measuredFinalGravity_sg) {
      attenuation_pct = ((m_measuredOriginalGravity_sg - m_measuredFinalGravity_sg) /
                         (m_measuredOriginalGravity_sg - 1.0)) * 100.0;
   }
   this->setComputedAttenuation_pct(attenuation_pct);
   return attenuation_pct;
}

QList<std::shared_ptr<BrewLog>> BrewLog::ownedBy(Recipe const & recipe) {
   return recipe.brewLogs();
}