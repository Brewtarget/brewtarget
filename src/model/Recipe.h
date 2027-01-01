/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/Recipe.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Greg Meess <Daedalus12@gmail.com>
 *   • Jeff Bailey <skydvr38@verizon.net>
 *   • Kregg Kemper <gigatropolis@yahoo.com>
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Théophane Martin <theophane.m@gmail.com>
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
#ifndef MODEL_RECIPE_H
#define MODEL_RECIPE_H
#pragma once

#include <memory> // For PImpl
#include <type_traits> // For std::is_base_of

#include <QDate>
#include <QList>
#include <QMutex>
#include <QSqlRecord>
#include <QString>
#include <QVariant>
#include <QVector>

#include "config.h"
#include "database/ObjectStoreWrapper.h"
#include "measurement/Qualitative.h"
#include "model/Ibu.h"
#include "model/Ingredient.h"
#include "model/FolderPropertyBase.h"
#include "model/NamedEntity.h"
#include "model/OwnedSet.h"

//======================================================================================================================
//========================================== Start of property name constants ==========================================
// See comment in model/NamedEntity.h
#define AddPropertyName(property) namespace PropertyNames::Recipe { inline BtStringConst const property{#property}; }
AddPropertyName(ABV_pct                )
AddPropertyName(IBU                    )
AddPropertyName(IBUs                   )
AddPropertyName(ibuRangeWarning        )
AddPropertyName(ageTemp_c              )
AddPropertyName(age_days               )
AddPropertyName(age_mins               )
AddPropertyName(ancestorId             )
AddPropertyName(apparentAttenuation_pct)
AddPropertyName(assistantBrewer        )
AddPropertyName(batchSize_l            )
AddPropertyName(beerAcidity_pH         )
AddPropertyName(boil                   )
AddPropertyName(boilGrav               )
AddPropertyName(boilId                 )
AddPropertyName(calculatedPreBoilVolume_l)
AddPropertyName(brewLogs               )
AddPropertyName(brewer                 )
AddPropertyName(calcsEnabled           )
AddPropertyName(energyContent_kcalL    )
AddPropertyName(caloriesPerUsPint      )
AddPropertyName(carbonationTemp_c      )
AddPropertyName(carbonation_vols       )
AddPropertyName(color_srm              )
AddPropertyName(date                   )
AddPropertyName(brewhouseEfficiency_pct)
AddPropertyName(endOfBoilGravity_sg    )
AddPropertyName(equipment              )
AddPropertyName(equipmentId            )
AddPropertyName(fermentableAdditions   )
AddPropertyName(fermentation           )
AddPropertyName(fermentationId         )
AddPropertyName(fg                     )
AddPropertyName(fgCalcUsesMash         )
AddPropertyName(finalVolume_l          )
AddPropertyName(packagedVolume_l       )
AddPropertyName(forcedCarbonation      )
AddPropertyName(grainsInMash_kg        )
AddPropertyName(grains_kg              )
AddPropertyName(totalFermentables_kg   )
AddPropertyName(hopAdditions           )
AddPropertyName(ibuFormula             )
AddPropertyName(instructions           )
AddPropertyName(kegPrimingFactor       )
AddPropertyName(locked                 )
AddPropertyName(mash                   )
AddPropertyName(mashId                 )
AddPropertyName(miscAdditions          )
AddPropertyName(notes                  )
AddPropertyName(numAncestors           )
AddPropertyName(og                     )
AddPropertyName(points                 )
AddPropertyName(postBoilVolume_l       )
AddPropertyName(primingSugarEquiv      )
AddPropertyName(primingSugarName       )
AddPropertyName(roWaterMash_pct        )
AddPropertyName(roWaterSparge_pct      )
AddPropertyName(roWaterTopUp_pct       )
AddPropertyName(targetMashAcidity_pH   )
AddPropertyName(topUpPreFermentation_l )
AddPropertyName(topUpPreBoil_l         )
AddPropertyName(waterKeptInSync        )
AddPropertyName(waterTreatedSeparately )
AddPropertyName(style                  )
AddPropertyName(styleId                )
AddPropertyName(tasteNotes             )
AddPropertyName(tasteRating            )
AddPropertyName(type                   )
AddPropertyName(waterBase              )
AddPropertyName(waterBaseId            )
AddPropertyName(waterTarget            )
AddPropertyName(waterTargetId          )
AddPropertyName(wortClarity            )
AddPropertyName(wortFromMash_l         )
AddPropertyName(yeastAdditions         )
#undef AddPropertyName
//=========================================== End of property name constants ===========================================
//======================================================================================================================

// Forward declarations
class Boil;
class BoilStep;
class BrewLog;
class Equipment;
class Fermentable;
class Fermentation;
class FermentationStep;
class Instruction;
class Mash;
class MashStep;
class RecipeAddition;
class RecipeAdditionFermentable;
class RecipeAdditionHop;
class RecipeAdditionMisc;
class RecipeAdditionYeast;
class Style;
class Water;
class Yeast;
namespace IbuMethods {
   struct RangeProblem;
}


/*!
 * \class Recipe
 *
 * \brief Model class for recipe records in the database.
 */
class Recipe : public NamedEntity,
               public FolderPropertyBase<Recipe> {
   Q_OBJECT
   FOLDER_BASE_DECL(Recipe)

   // See model/FolderPropertyBase.h for info, getters and setters for these properties
   Q_PROPERTY(int     containedInFolderId     READ containedInFolderId     WRITE setContainedInFolderId  )
   Q_PROPERTY(QString containedInFolderPath   READ containedInFolderPath   WRITE setContainedInFolderPath)

   /**
    * \brief \c MainWindow is a friend so it can access \c Recipe::recalcAll() and \c Recipe::recalcIfNeeded()
    *        \c BrewDayScrollWidget is a friend so it can access \c Recipe::m_instructions
    *        \c RecipeCalcTests is a friend so it can call \c Recipe::recalcAll() to check that our cached calculated
    *        values are what a full recalculation would give.
    *
    *        In the long run, we should fix this, so that \c MainWindow doesn't need to call private member functions on
    *        \c Recipe.
    */
   friend class MainWindow;
   friend class BrewDayScrollWidget;
   friend class RecipeCalcTests;

public:
   /**
    * \brief See comment in model/NamedEntity.h
    */
   static QString localisedName();
   static QString localisedName_ABV_pct                ();
   static QString localisedName_IBU                    ();
   static QString localisedName_IBUs                   ();
   static QString localisedName_ibuRangeWarning        ();
   static QString localisedName_ageTemp_c              ();
   static QString localisedName_age_days               ();
   static QString localisedName_age_mins               ();
   static QString localisedName_ancestorId             ();
   static QString localisedName_apparentAttenuation_pct();
   static QString localisedName_assistantBrewer             ();
   static QString localisedName_batchSize_l            ();
   static QString localisedName_beerAcidity_pH         ();
   static QString localisedName_boil                   ();
   static QString localisedName_boilGrav               ();
   static QString localisedName_boilId                 ();
   static QString localisedName_calculatedPreBoilVolume_l();
   static QString localisedName_brewLogs               ();
   static QString localisedName_brewer                 ();
   static QString localisedName_calcsEnabled           ();
   static QString localisedName_energyContent_kcalL    ();
   static QString localisedName_caloriesPerUsPint      ();
   static QString localisedName_carbonationTemp_c      ();
   static QString localisedName_carbonation_vols       ();
   static QString localisedName_color_srm              ();
   static QString localisedName_date                   ();
   static QString localisedName_brewhouseEfficiency_pct();
   static QString localisedName_endOfBoilGravity_sg    ();
   static QString localisedName_equipment              ();
   static QString localisedName_equipmentId            ();
   static QString localisedName_fermentableAdditions   ();
   static QString localisedName_fermentation           ();
   static QString localisedName_fermentationId         ();
   static QString localisedName_fg                     ();
   static QString localisedName_fgCalcUsesMash         ();
   static QString localisedName_finalVolume_l          ();
   static QString localisedName_packagedVolume_l       ();
   static QString localisedName_forcedCarbonation      ();
   static QString localisedName_grainsInMash_kg        ();
   static QString localisedName_grains_kg              ();
   static QString localisedName_totalFermentables_kg   ();
   static QString localisedName_hopAdditions           ();
   static QString localisedName_ibuFormula             ();
   static QString localisedName_instructions           ();
   static QString localisedName_kegPrimingFactor       ();
   static QString localisedName_locked                 ();
   static QString localisedName_mash                   ();
   static QString localisedName_mashId                 ();
   static QString localisedName_miscAdditions          ();
   static QString localisedName_notes                  ();
   static QString localisedName_numAncestors           ();
   static QString localisedName_og                     ();
   static QString localisedName_points                 ();
   static QString localisedName_postBoilVolume_l       ();
   static QString localisedName_primingSugarEquiv      ();
   static QString localisedName_primingSugarName       ();
   static QString localisedName_roWaterMash_pct        ();
   static QString localisedName_roWaterSparge_pct      ();
   static QString localisedName_roWaterTopUp_pct       ();
   static QString localisedName_targetMashAcidity_pH   ();
   static QString localisedName_topUpPreFermentation_l ();
   static QString localisedName_topUpPreBoil_l         ();
   static QString localisedName_waterKeptInSync        ();
   static QString localisedName_waterTreatedSeparately ();
   static QString localisedName_style                  ();
   static QString localisedName_styleId                ();
   static QString localisedName_tasteNotes             ();
   static QString localisedName_tasteRating            ();
   static QString localisedName_type                   ();
   static QString localisedName_waterBase              ();
   static QString localisedName_waterBaseId            ();
   static QString localisedName_waterTarget            ();
   static QString localisedName_waterTargetId          ();
   static QString localisedName_wortClarity            ();
   static QString localisedName_wortFromMash_l         ();
   static QString localisedName_yeastAdditions         ();

   /**
    * \brief Mapping of names to types for the Qt properties of this class.  See \c NamedEntity::typeLookup for more
    *        info.
    */
   static TypeLookup const typeLookup;
   TYPE_LOOKUP_GETTER

   explicit Recipe(QString name);
   explicit Recipe(NamedParameterBundle const & namedParameterBundle);
   Recipe(Recipe const & other);

   ~Recipe() override;

   /**
    * \brief Some default values we use in calculations when no value is set
    */
   //! @{
   static constexpr double default_brewhouseEfficiency_pct = 70.0; // See also PersistentSettings::Names::defaultBrewhouseEfficiency_pct
   static constexpr double default_batchSize_l    = 18.93; // 5 gallons See also PersistentSettings::Names::defaultBatchSize_l
   //! @}

   /**
    * \brief Value of \c fgCalcUsesMash for new recipes (including ones being imported from files, as BeerXML, BeerJSON
    *        and dotBeer do not store this setting).  This is a user preference, set in the Options dialog (see
    *        \c PersistentSettings::Names::defaultFgCalcUsesMash), which is off unless the user turns it on.
    */
   static bool defaultFgCalcUsesMash();

   //! \brief The type of recipe
   enum class Type {
      Extract    ,
      PartialMash,
      AllGrain   ,
      // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
      Cider      ,
      Kombucha   ,
      Soda       ,
      Other      ,
      Mead       ,
      Wine       ,
   };
   // This allows us to store the above enum class in a QVariant
   Q_ENUM(Type)

   /*!
    * \brief Mapping between \c Recipe::Type and string values suitable for serialisation in DB, BeerJSON, etc (but
    *        \b not BeerXML)
    *
    *        This can also be used to obtain the number of values of \c Type, albeit at run-time rather than
    *        compile-time.  (One day, C++ will have reflection and we won't need to do things this way.)
    */
   static EnumStringMapping const typeStringMapping;

   /*!
    * \brief Localised names of \c Recipe::Type values suitable for displaying to the end user
    */
   static EnumDisplayNameMapping const typeDisplayNames;

   //=============================================== REGULAR PROPERTIES ================================================
   //
   // Note that boilSize_l and boilTime_min, which were previously properties of Recipe are now moved to Boil.  Given
   // Recipe r:
   //   - to SET a boil size of `double boilSizeLiters`, call `r.nonOptBoil()->setPreBoilSize_l(boilSizeLiters)`;
   //   - to SET a boil time of `double boilTimeMinutes`, call `r.nonOptBoil()->setBoilTime_mins(boilTimeMinutes)`.
   //
   //! \brief The \b Type
   Q_PROPERTY(Type    type               READ type               WRITE setType             )
   //! \brief The brewer.  This becomes "author" in BeerJSON
   Q_PROPERTY(QString brewer             READ brewer             WRITE setBrewer           )
   /**
    * \brief The batch size is the target size of the finished batch (in liters) aka the volume into the fermentor.
    */
   Q_PROPERTY(double  batchSize_l        READ batchSize_l        WRITE setBatchSize_l      )
   /**
    * \brief Brewhouse efficiency is the percentage of the grain's potential sugar that ends up in the fermenter.
    *
    *        This is the definition to use throughout the code (and the UI and the manual), as there are lots of other
    *        sorts of efficiency, and even brewhouse efficiency isn't always defined in the same way.  In particular:
    *
    *           - It covers everything that is lost along the way: starch that isn't converted, sugar left behind in the mash
    *             tun, wort left behind in the kettle, and so on.  (Some people instead define brewhouse efficiency as
    *             what gets into the kettle.  We call that "grain to kettle" efficiency.  It's also often called mash
    *             efficiency.)
    *           - "Grain" means everything whose sugar has to come from starch, ie for which \c Fermentable::isExistingSugar is
    *             \c false.
    *           - Extract, sugar, honey, fruit and so on (ie things for which \c Fermentable::isExistingSugar is \c true) do not
    *             count, neither in what we could get nor in what we did get.  So, for an all-extract brew, brewhouse
    *             efficiency is meaningless.  See also \c isPredominantlyExtract.
    *
    *        This is the same as "brewhouse" in the EfficiencyType of BeerJSON (and hence dotBeer), and EFFICIENCY in
    *        the recipe record of BeerXML.
    *
    *        See \c BrewLog::computedBrewhouseEfficiency_pct for what the brewer actually achieved.  It's important that
    *        the two are consistent, so that someone can take the figure from a brew log and use it in the recipe.
    */
   Q_PROPERTY(double  brewhouseEfficiency_pct READ brewhouseEfficiency_pct WRITE setBrewhouseEfficiency_pct)
   //! \brief The assistant brewer.  This becomes "coauthor" in BeerJSON
   Q_PROPERTY(QString assistantBrewer         READ assistantBrewer         WRITE setAssistantBrewer       )
   //! \brief The notes.
   Q_PROPERTY(QString notes              READ notes              WRITE setNotes            )
   //! \brief The tasting notes.
   Q_PROPERTY(QString tasteNotes         READ tasteNotes         WRITE setTasteNotes       )
   /**
    * \brief Decimal number between zero and 50.0 denoting the taste rating – corresponds to the 50 point BJCP rating
    *        system.
    *
    *        The BJCP Beer Scoresheet divides the evaluation into five major areas, each scored on whole points:
    *           - Aroma: 12 points
    *           - Appearance: 3 points
    *           - Flavor: 20 points
    *           - Mouthfeel: 5 points
    *           - Overall Impression: 10 points
    *        That adds up to a maximum possible score of 50 points.
    *
    *        The scoresheet breaks the results into these general ranges:
    *           - Outstanding: 45 to 50 – World-class example of style
    *           - Excellent: 38 to 44 – Exemplifies style well and requires only minor fine-tuning
    *           - Very Good: 30 to 37 – Generally within style parameters with some minor flaws
    *           - Good: 21 to 29 – Misses the mark on style and/or has minor flaws
    *           - Fair: 14 to 20 – Off flavors, aromas or major style deficiencies
    *           - Problematic: 0 to 13 – Major off flavors and aromas dominate
    *
    *        NB: The type here is deliberately `double` not `int`.  Although an individual BJCP judge’s score is a whole
    *        number, the score a brewer actually gets back is not necessarily an integer as some competitions report the
    *        average of two or three judges’ scores.  Equally, a brewer who tastes a batch several times might also want
    *        to record an average.
    *
    *        ⮜⮜⮜ Optional in BeerXML, BeerJSON and dotBeer.  (In BeerJSON and dotBeer, \c taste is optional, but,
    *            if present, requires both \c notes and \c rating.) ⮞⮞⮞
    */
   Q_PROPERTY(std::optional<double> tasteRating        READ tasteRating        WRITE setTasteRating      )
   /**
    * \brief The number of days to age the beer after bottling.  This is an optional field in BeerXML, but is not
    *        directly part of BeerJSON. .:TBD:. We should probably map this and ageTemp_c to the BeerJSON equivalent --
    *        just as soon as we work out what that is!
    */
   Q_PROPERTY(std::optional<double> age_days           READ age_days           WRITE setAge_days         )
   /**
    * \brief This is just \c age_days in minutes, which is our canonical unit for time.  It is needed for dotBeer, where
    *        the time can be in any units.
    */
   Q_PROPERTY(std::optional<double> age_mins           READ age_mins           STORED false              )
   //! \brief The temp in C as beer is ageing after bottling.
   Q_PROPERTY(std::optional<double> ageTemp_c          READ ageTemp_c          WRITE setAgeTemp_c        )
   /**
    * \brief In BeerXML, a recipe has a date which is supposed to be when it was brewed.  This is slightly meaningless
    *        unless you take it to mean "first brewed".  We then take that to be the "created" date in BeerJSON and our
    *        UI.
    *        NB: In both BeerXML and BeerJSON, this is an optional field
    */
   Q_PROPERTY(std::optional<QDate>   date               READ date               WRITE setDate             )
   /**
    * \brief The carbonation in volumes of CO2 at standard temperature and pressure (STP).
    *        NB: In both BeerXML and BeerJSON, this is an optional field
    */
   Q_PROPERTY(std::optional<double>  carbonation_vols   READ carbonation_vols   WRITE setCarbonation_vols )
   /**
    * \brief Whether the beer is force carbonated.
    *
    *        This, and the other four carbonation and priming fields below, are only here so that we don't lose what's
    *        in a BeerXML file.  They are not used in any calculations or shown in the UI.  They are deliberately not
    *        part of dotBeer (or BeerJSON), for the reasons explained in a comment in Recipe.beer.schema.
    */
   Q_PROPERTY(bool    forcedCarbonation  READ forcedCarbonation  WRITE setForcedCarbonation)
   /**
    * \brief The name of the priming sugar.
    *
    *        TBD: This is not currently exposed in the UI.
    *
    *        The field is optional in BeerXML and not supported in BeerJSON or dotBeer (where instead you would have an
    *        extra entry in fermentable_additions with, respectively, timing.use or timing.stage set to add_to_package).
    */
   Q_PROPERTY(QString primingSugarName   READ primingSugarName   WRITE setPrimingSugarName )
   /**
    * \brief The temperature in °C while carbonating.  NB: This is part of BeerXML, but not BeerJSON.
    *        ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
    *
    *        TBD: This is not currently exposed in the UI.
    */
   Q_PROPERTY(std::optional<double> carbonationTemp_c  READ carbonationTemp_c  WRITE setCarbonationTemp_c)
   /**
    * \brief The factor required to convert this priming agent to an equivalent amount of glucose monohyrate.
    *        NB: This is part of BeerXML, but not BeerJSON.  ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
    */
   Q_PROPERTY(std::optional<double> primingSugarEquiv  READ primingSugarEquiv  WRITE setPrimingSugarEquiv)
   /**
    * \brief The factor required to convert the amount of sugar required for bottles to keg (usually about 0.5).
    *        NB: This is part of BeerXML, but not BeerJSON.  ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
    */
   Q_PROPERTY(std::optional<double> kegPrimingFactor   READ kegPrimingFactor   WRITE setKegPrimingFactor )
   //! \brief Whether the recipe is locked against changes
   Q_PROPERTY(bool    locked             READ locked             WRITE setLocked           )

   /**
    * \brief Whether calculations are enabled.  By default, all the automatic calculations are enabled.  However, it is
    *        helpful to be able to disable them when we are reading a recipe in from serialisation, otherwise, we can
    *        end up trying to calculate things before we've finished reading in data (eg for fermentable additions).
    *
    *        TBD: Should perhaps move this up to \c NamedEntity.
    */
   Q_PROPERTY(bool calcsEnabled   READ calcsEnabled   WRITE setCalcsEnabled   STORED false)

   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   //! \brief The final beer pH at the end of fermentation.
   Q_PROPERTY(std::optional<double> beerAcidity_pH               READ beerAcidity_pH                WRITE setBeerAcidity_pH)
   //! \brief The total apparent attenuation of the finished beer after fermentation.
   Q_PROPERTY(std::optional<double> apparentAttenuation_pct      READ apparentAttenuation_pct       WRITE setApparentAttenuation_pct)


   //=========================================== CALCULATED STORED PROPERTIES ==========================================
   // These are optional in both BeerXML and BeerJSON, but they don't need to be optional here.  When reading in from
   // BeerXML or BeerJSON, we ignore the values if they are present, as we'll recalculate them ourselves.
   //
   // Same goes for ABV_pct, IBU, color_srm below (which are optional BeerJSON fields but not part of BeerXML)
   //
   /**
    * \brief The calculated OG, in other words the expected OG
    *
    *        In BeerXML, this is "The measured original (pre-fermentation) specific gravity of the beer", but we put
    *        measured values in BrewLog, as they may differ between brews.
    */
   Q_PROPERTY(double  og                 READ og                 WRITE setOg)
   /**
    * \brief The calculated FG, in other words the expected FG
    *
    *        In BeerXML, this is "The measured final gravity of the finished beer", but, as with OG, we put measured
    *        values in BrewLog.
    */
   Q_PROPERTY(double  fg                 READ fg                 WRITE setFg)

   //========================================= CALCULATED UNSTORED PROPERTIES ==========================================
   // These need to listen for changes to the uncalculated properties they depend on, and re-emit changed() when
   // appropriate.
   //! \brief The calculated points (1000*(\c og()-1.0)).
   Q_PROPERTY(double  points              READ points              STORED false)
   //! \brief The calculated ABV in percent.
   Q_PROPERTY(double  ABV_pct             READ ABV_pct             STORED false)
  //! \brief The calculated color in SRM.  Derived from \c color_mcu via \c ColorMethods::mcuToSrm.
   Q_PROPERTY(double  color_srm           READ color_srm           STORED false)
   //! \brief The calculated gravity at the start of the boil.   TODO This should be renamed boilSg or boilGravity_sg or boilDensity_sg for consistency
   Q_PROPERTY(double  boilGrav            READ boilGrav            STORED false)
   /**
    * \brief The calculated gravity of the wort in the kettle at the end of the boil (ie at flameout).
    *
    *        We deliberately don't call this "post-boil gravity" because that could be misread as the gravity of what goes
    *        into the fermenter, which is OG.  The two are often the same.  (Losing some of the wort between the kettle and
    *        the fermenter doesn't change its gravity.)  But they differ if:
    *           - water is added to the fermenter (\c topUpPreFermentation_l), in which case this is higher than OG; or
    *           - sugar is added after flameout, whether in the kettle or the fermenter, in which case this is lower than OG
    *             (unless there is also top-up water).
    *
    *        Like OG, this is what the recipe is designed to give -- ie it assumes there is the right amount of wort in the
    *        kettle to give the target batch size.
    */
   Q_PROPERTY(double  endOfBoilGravity_sg READ endOfBoilGravity_sg STORED false)
   //! \brief The calculated IBUs.
   Q_PROPERTY(double  IBU                 READ IBU                 STORED false)
   //! \brief The formula used to calculate IBUs.
   Q_PROPERTY(Ibu::Formula  ibuFormula   READ ibuFormula   STORED false)

   //! \brief IBU contributions from each hop.
   Q_PROPERTY(QList<double> IBUs          READ IBUs                STORED false)
   /**
    * \brief If any inputs to the IBU calculation are outside the range the IBU formula was designed for, a description
    *        of each (translated), separated by blank lines; otherwise empty.  See \c IbuMethods::RangeProblem.
    */
   Q_PROPERTY(QString ibuRangeWarning    READ ibuRangeWarning     STORED false)
   //! \brief The calculated wort coming from the mash in liters.
   Q_PROPERTY(double  wortFromMash_l      READ wortFromMash_l      STORED false)
   //! \brief The calculated preboil volume in liters.
   Q_PROPERTY(double  calculatedPreBoilVolume_l READ calculatedPreBoilVolume_l STORED false)
   //! \brief The calculated postboil volume in liters.
   Q_PROPERTY(double  postBoilVolume_l    READ postBoilVolume_l    STORED false)
   //! \brief The calculated final volume into the primary in liters.
   Q_PROPERTY(double  finalVolume_l       READ finalVolume_l       STORED false)
   /**
    * \brief The volume of beer we expect to package, in liters: the (target) batch size, less what is left behind in the
    *        fermenter (\c Equipment::fvLoss_l), what the dry hops absorb (\c dryHopAbsorption_l), and the losses in the
    *        aging and packaging vessels, if they are used (ie have a non-zero volume).  BeerSmith calls this "bottling
    *        volume".  It is what priming sugar calculations should be based on.
    *
    *        Like the brew log, this starts from the target batch size rather than \c finalVolume_l (which is calculated
    *        from the water in the mash), so it is what the recipe is designed to give.  If there is no equipment, it is
    *        just the batch size.
    */
   Q_PROPERTY(double  packagedVolume_l    READ packagedVolume_l    STORED false)
   //! \brief The calculated energy content, in kiloalories per liter. (kcal/L).
   Q_PROPERTY(double  energyContent_kcalL READ energyContent_kcalL STORED false)
   /**
    * \brief The calculated Calories per US pint (16 US fl oz). (kcal).
    *
    *        For display, use \c caloriesPerServing_kcal, or \c energyContent_kcalL and the relevant unit (eg
    *        \c Measurement::Units::kilocaloriesPer33cl) to convert.  This property only exists because BeerJSON's
    *        \c calories_per_pint is a plain number rather than a measurement with units.
    */
   Q_PROPERTY(double  caloriesPerUsPint   READ caloriesPerUsPint   STORED false)
   /**
    * \brief The amount of grains in the mash in kg.  This includes other solid adjuncts such as flaked cereals and rice
    *        hulls, even if their type is not \c Fermentable::Type::Grain, but not sugars, extracts, etc.
    */
   Q_PROPERTY(double  grainsInMash_kg     READ grainsInMash_kg     STORED false)
   //! \brief The total amount of grains in the recipe in kg.  See \c grainsInMash_kg for what this includes.
   Q_PROPERTY(double  grains_kg           READ grains_kg           STORED false)
   /**
    * \brief The total amount, in kg, of all the fermentables in the recipe, ie not just grains but also sugars, extracts,
    *        etc, whenever they are added.  Anything measured by volume (eg liquid extract) is converted to its mass.
    */
   Q_PROPERTY(double  totalFermentables_kg READ totalFermentables_kg STORED false)

   //============================================== RELATIONAL PROPERTIES ==============================================
   // NB: the setBlahId() calls are needed by ObjectStore and are not intended for more general use.
   // NB: Each of Mash, Boil, Fermentation is technically optional on a Recipe, so it is valid for getters to return
   //     null pointer (aka "empty shared_ptr").
   Q_PROPERTY(std::shared_ptr<Mash        > mash            READ mash               WRITE setMash           STORED false)
   Q_PROPERTY(int                           mashId          READ getMashId          WRITE setMashId)
   Q_PROPERTY(std::shared_ptr<Boil        > boil            READ boil               WRITE setBoil           STORED false)
   Q_PROPERTY(int                           boilId          READ getBoilId          WRITE setBoilId)
   Q_PROPERTY(std::shared_ptr<Fermentation> fermentation    READ fermentation       WRITE setFermentation   STORED false)
   Q_PROPERTY(int                           fermentationId  READ getFermentationId  WRITE setFermentationId)
   //! \brief \c Equipment an optional \c Recipe field in BeerXML but is not part of \c Recipe at all in BeerJSON
   Q_PROPERTY(std::shared_ptr<Equipment   > equipment       READ equipment          WRITE setEquipment      STORED false)
   Q_PROPERTY(int            equipmentId     READ getEquipmentId     WRITE setEquipmentId)
   Q_PROPERTY(std::shared_ptr<Style       > style           READ style              WRITE setStyle          STORED false)
   Q_PROPERTY(int            styleId         READ getStyleId         WRITE setStyleId)

   /**
    * \brief These are not part of BeerXML or BeerJSON.  (They both have the concept of a list of amounts of one or
    *        more Waters that a Recipe uses, but it doesn't really tie in with the amount field in MashStep.)
    *
    *        BeerJSON models a list of WaterAdditionType on Recipe (RecipeType.ingredients.water_additions), but it's
    *        not obvious how to interpret multiple entries on that list.  Nor is it evident how to reconcile
    *        WaterAdditionType.amount with MashStepType.amount.
    *
    *        We prefer a simpler approach, where you can optionally specify the ideal water profile for this recipe
    *        (\c waterTarget) and/or the brewer's local water profile (\c waterBase).  If both of these are set, then,
    *        ideally, the Recipe should include the water agents etc required to modify base to target.  In particular:
    *           - Misc ingredients of type Misc::Type::WaterAgent can add salt ions or acidity to the base profile water
    *           - Acidulated malts (originally developed for German brewers working under Reinheitsgebot) can replace
    *             acid additions
    *           - Using some proportion of Reverse Osmosis (RO) water can dilute a base-profile water that has a higher
    *             mineral content than the target.
    */
   Q_PROPERTY(std::shared_ptr<Water> waterBase      READ waterBase         WRITE setWaterBase      STORED false)
   Q_PROPERTY(int                    waterBaseId    READ getWaterBaseId    WRITE setWaterBaseId    STORED false)
   Q_PROPERTY(std::shared_ptr<Water> waterTarget    READ waterTarget       WRITE setWaterTarget    STORED false)
   Q_PROPERTY(int                    waterTargetId  READ getWaterTargetId  WRITE setWaterTargetId  STORED false)
   //
   // Top-up water
   //
   // In BeerXML, these are TOP_UP_KETTLE and TOP_UP_WATER on EQUIPMENT, and we used to have them on Equipment too.
   // However, they are really about the recipe.  In particular, for an extract recipe, they are most or all of the
   // water, and the right amount depends on the volume of the extract.  (Our default content used to have a separate
   // copy of the same equipment for each of a number of extract recipes, just because each one had a different value
   // for TOP_UP_KETTLE.)  Also, when you brew someone else's recipe on your own equipment, you still need to know how
   // much water to add.
   //
   // So, when we read a BeerXML file, we take the values from the EQUIPMENT inside the RECIPE.  Similarly, that's where
   // we put them when we write BeerXML.  (There is nowhere to put values from an EQUIPMENT that is not part of a
   // RECIPE, so we ignore those.)
   //
   // Neither field is in BeerJSON.  In dotBeer, they are top_up_pre_boil and top_up_pre_fermentation
   // (added in 1.3.0).
   //
   // We name them after the stage at which the water is added, as that avoids the ambiguities of just using the vessel
   // name.
   //
   /**
    * \brief Volume of water added after the mash (if any) and before the boil.                  ⮜⮜⮜ Optional ⮞⮞⮞
    *
    *        It usually goes in the kettle, but could be added to the wort in, eg, the mash tun.  Either way, it is part
    *        of the pre-boil volume.
    *
    *        See \c effectiveTopUpPreBoil_l for what we use in calculations when this is not set.
    */
   Q_PROPERTY(std::optional<double> topUpPreBoil_l       READ topUpPreBoil_l       WRITE setTopUpPreBoil_l)
   /**
    * \brief Volume of water added to the wort after the boil and before fermentation, usually in the fermentation
    *        vessel, to make up the batch size.  Eg this is how "partial boils" work, where the kettle is too small
    *        to boil the whole batch.  Note that \c batchSize_l includes this water.                    ⮜⮜⮜ Optional ⮞⮞⮞
    *
    *        If not set, there isn't any.
    */
   Q_PROPERTY(std::optional<double> topUpPreFermentation_l READ topUpPreFermentation_l WRITE setTopUpPreFermentation_l)
   //! \brief percent of the mash water that is RO (reverse osmosis)
   Q_PROPERTY(double roWaterMash_pct       READ roWaterMash_pct       WRITE setRoWaterMash_pct)
   //! \brief percent of the sparge water that is RO (reverse osmosis)
   Q_PROPERTY(double roWaterSparge_pct     READ roWaterSparge_pct     WRITE setRoWaterSparge_pct)
   /**
    * \brief percent of the top-up water (both pre-boil and pre-fermentation) that is RO (reverse osmosis).  As with the
    *        mash and sparge water, the rest is \c waterBase.
    */
   Q_PROPERTY(double roWaterTopUp_pct      READ roWaterTopUp_pct      WRITE setRoWaterTopUp_pct)
   /**
    * \brief The mash pH we are aiming for.  If set, the water "Auto-Adjust" (see \c WaterAutoAdjuster) works out how
    *        much acid to add to get it.  If not set, acids are left alone.
    */
   Q_PROPERTY(std::optional<double> targetMashAcidity_pH READ targetMashAcidity_pH WRITE setTargetMashAcidity_pH)
   /**
    * \brief Whether the water agents (salts and, if \c targetMashAcidity_pH is set, acid) should be recalculated
    *        automatically (see \c WaterAutoAdjuster::autoAdjust) when something they depend on changes -- eg the water
    *        profiles, the amount of water in the mash or the grain bill.  This is the water equivalent of
    *        \c Mash::keptInSync, and is shown as "Keep in sync with recipe" on the Water tab.
    */
   Q_PROPERTY(bool waterKeptInSync READ waterKeptInSync WRITE setWaterKeptInSync)
   /**
    * \brief How the brewer adds water agents (salts and acids) to the brewing water:
    *           - \c false (the default): all the water (mash and sparge) is treated together, at the start of the
    *             brew day, eg in the hot liquor tank.  Each water agent addition at \c Stage::Mash is dissolved in all
    *             the water, so (with one exception, below) its \c RecipeAddition::step is ignored.
    *           - \c true: each lot of water is treated separately.  Where a \c Stage::Mash water agent addition goes is
    *             then also given by its \c RecipeAddition::step.
    *
    *        Either way, an addition's \c RecipeAddition::stage and \c RecipeAddition::step say where it goes:
    *                - any stage other than \c Stage::Mash (eg \c Stage::Boil for salts added to the kettle) = not in
    *                  the mash, so it counts towards the final water profile but not the mash pH, and the water
    *                  "Auto-Adjust" leaves it alone (unless there is no mash -- see below);
    *                - \c Stage::Mash with a step that is a souring wort (ie kettle souring) step = also not in the
    *                  mash, as the wort has been run off by then (whether or not the water is treated separately);
    *                - otherwise, if the water is treated together, \c Stage::Mash = all the water;
    *                - otherwise (ie treated separately), \c Stage::Mash with a step that is a sparge step = the sparge
    *                  water (all of it, as we don't distinguish between different sparge steps);
    *                - otherwise, \c Stage::Mash with any other step, or no step = the mash water (ie the strike water
    *                  and any other infusions, as we don't distinguish between them).
    *
    *        Top-up water (\c effectiveTopUpPreBoil_l and \c topUpPreFermentation_l) is not part of "all the water" above, as
    *        it isn't treated before it is added.  To put salts in it, add them to the kettle.
    *
    *        If the recipe doesn't have a mash, all its water is top-up water.  Water agents at \c Stage::Mash or
    *        \c Stage::Boil then both go in the kettle, and the water "Auto-Adjust" can change them.
    *
    *        In all cases, the final water profile (what we compare with \c waterTarget) is that of all the water, including
    *        top-up water, mixed together.  What differs is the mash pH, which depends only on what is in the mash water.
    *
    *        This is stored in dotBeer (as \c water_treated_separately) but is not part of BeerXML or BeerJSON.
    *
    *        When mash steps are reordered, inserted or deleted, the \c step of additions is updated accordingly (see
    *        \c Recipe::renumberAdditionSteps).
    */
   Q_PROPERTY(bool waterTreatedSeparately READ waterTreatedSeparately WRITE setWaterTreatedSeparately)
   /**
    * \brief Whether the calculation of final gravity (and hence ABV etc) takes account of the mash profile, ie whether
    *        the temperatures and times of the mash steps make the wort more or less fermentable than the "typical"
    *        wort that yeast attenuation figures assume.  See \c MashFermentability for the details.  Shown on the
    *        recipe's Mash tab as "Use mash profile in FG calculation".
    *
    *        If this is off, FG is calculated from the yeast attenuation alone, as it always used to be.  Brewers who
    *        set attenuation figures on their yeast additions to reflect their own mashes will probably want it off.
    *
    *        This is a preference about how we do the calculation rather than part of the recipe itself, so it is not
    *        stored in dotBeer (in the same way as \c waterKeptInSync).  Existing recipes in the database have it off,
    *        so that upgrading does not change their FG.  New and imported recipes get \c defaultFgCalcUsesMash.
    */
   Q_PROPERTY(bool fgCalcUsesMash READ fgCalcUsesMash WRITE setFgCalcUsesMash)
   /**
    * \brief The \b expected clarity of the wort when it is transferred to the fermenter -- ie what the brewer
    *        anticipates, given the recipe, equipment and process (eg whether kettle finings are used, or whether the
    *        wort is whirlpooled).  If not set, the SMPH IBU calculation assumes \c WortClarity::Average.  What was
    *        actually seen on a given brew day goes in \c BrewLog::measuredWortClarity.
    *
    *        NB: This is optional, so we need to access it via \c std::optional<int> rather than
    *            \c std::optional<Measurement::Qualitative::WortClarity>.
    */
   Q_PROPERTY(std::optional<int> wortClarity READ wortClarityAsInt WRITE setWortClarityAsInt)

   // These QList properties should only emit changed() when their size changes, or when
   // one of their elements is replaced by another with a different key.
   //! \brief The fermentable additions.
   Q_PROPERTY(QList<std::shared_ptr<RecipeAdditionFermentable>> fermentableAdditions   READ fermentableAdditions   WRITE setFermentableAdditions   STORED false)
   //! \brief The hop additions.
   Q_PROPERTY(QList<std::shared_ptr<RecipeAdditionHop>>         hopAdditions           READ hopAdditions           WRITE setHopAdditions           STORED false)
   //! \brief The misc additions.
   Q_PROPERTY(QList<std::shared_ptr<RecipeAdditionMisc>>        miscAdditions          READ miscAdditions          WRITE setMiscAdditions          STORED false)
   //! \brief The yeast additions.
   Q_PROPERTY(QList<std::shared_ptr<RecipeAdditionYeast>>       yeastAdditions         READ yeastAdditions         WRITE setYeastAdditions         STORED false)
   //! \brief The brew logs.
   Q_PROPERTY(QList<std::shared_ptr<BrewLog>>                   brewLogs               READ brewLogs               WRITE setBrewLogs               STORED false)
   //! \brief The instructions.
   Q_PROPERTY(QList<std::shared_ptr<Instruction>>               instructions           READ instructions           WRITE setInstructions           STORED false)

   //! \brief The immediate ancestor
   Q_PROPERTY(int    ancestorId READ getAncestorId WRITE setAncestorId)

   //! \brief The total number of ancestors
   Q_PROPERTY(int numAncestors READ numAncestors STORED false)

   /**
    * \brief We need to override \c NamedEntity::setKey to do some extra ancestor stuff
    */
   virtual void setKey(int key) override;

   /**
    * \brief Connect relevant \c Fermentable, \c Hop changed signals etc to this \c Recipe.
    *
    *        This is needed because each Recipe needs to know when one of its constituent parts has been modified, eg
    *        if the alpha acid on a hop is modified then that will affect the recipe's IBU.
    *
    *        Called from \c ObjectStoreTyped::postLoadInit
    */
   void connectSignals();

   /**
    * \brief Use this for adding \c RecipeAdditionHop, etc.
    *
    *        Note that we don't need an equivalent for \c BrewLog or \c Instruction because they are generated by
    *        \c Recipe itself.
    */
   template<class NE> std::shared_ptr<NE> addAddition(std::shared_ptr<NE> addition);

   /**
    * \brief Use this for removing \c RecipeAdditionHop, etc.
    */
   template<class NE> std::shared_ptr<NE> removeAddition(std::shared_ptr<NE> addition);

   /*!
    * \brief Returns whether \c val is used in this recipe
    */
   template<class T> bool uses(T const & val) const;

   /*!
    * \brief Find the first recipe that uses \c var
    *
    *        See below for specialisations (which have to be outside the class definition).
    */
   template<class T> static Recipe * findFirstThatUses(T const & var) {
      return ObjectStoreWrapper::findFirstMatching<Recipe>( [& var](Recipe * rec) {return rec->uses(var);} );
   }

   /**
    * \brief Return a count of how many recipes use the supplied object
    *
    *        Implementations are done in the .cpp file to avoid having to pull in lots of other headers here.
    *        There are different implementations for different types of things we're counting, hence the multiple
    *        declarations here.  (I got compiler errors on GCC if I tried to have one declaration here but multiple
    *        variants with different requires clauses in the .cpp file.)
    */
   template<class IngredientType>
   static int numRecipesUsing(IngredientType const & ingredient) requires (std::is_base_of_v<Ingredient, IngredientType>);
   template<class T>
   static int numRecipesUsing(T const & var) requires (!std::is_base_of_v<Ingredient, T>);

   //! \brief Return a display text "Used in x recipes" based on \c numRecipesUsing for the supplied object
   template<class T> static QString usedInRecipes(T const & var) {
      int const numRecipes = Recipe::numRecipesUsing(var);
//      qDebug() << Q_FUNC_INFO << var << "is used in" << numRecipes << "recipes";
      return Recipe::tr("Used in %n recipe(s)", "", numRecipes);
   }

   //! \brief Automagically generate a list of instructions.
   void generateInstructions();

   /**
    * \brief Although a \c Recipe typically generates its own Instructions, which the user can then edit, we need to be
    *        able to set them so we can read in \c Instruction records from BeerXML files (where we include them as an
    *        extension to the BeerXML base standard).
    */
   void add(std::shared_ptr<Instruction> instruction);

   /*!
    * Finds the next ingredient to add that has a time
    * less than time. Changes time to be the time of the found
    * ingredient, or if none are found, -1. Returns a string
    * in the form "Add %1 to %2 at %3".
    */
   QString nextAddToBoil(double & time) const;

   /**
    * \brief Because we don't want prior versions (aka snapshots aka ancestors) of a recipe to show in the top level
    *        lists/trees of all recipes, we override \c NamedEntity::subsidiary() to return \c true of a Recipe is an
    *        ancestor.
    */
   virtual bool subsidiary() const override;

   //! \brief convenience method to set ancestors
   void setAncestor(Recipe & ancestor);

   /**
    * \brief Usually called before deleting a Recipe.  Unlinks this Recipe from its its ancestors (aka previous
    *        versions) and set the most recent of these to be editable again.
    * \return The immediately previous version, or \c nullptr if there is none
    */
   Recipe * revertToPreviousVersion();

   //============================================ "GETTER" MEMBER FUNCTIONS ============================================
   Type    type              () const;
   QString brewer            () const;
   double  batchSize_l       () const;
   double  brewhouseEfficiency_pct() const;
   QString assistantBrewer        () const;
   QString notes             () const;
   QString tasteNotes        () const;
   std::optional<double> tasteRating       () const;
   double  og                () const;
   double  fg                () const;
   std::optional<double>  age_days          () const;
   std::optional<double>  age_mins          () const;
   std::optional<double>  ageTemp_c         () const;
   std::optional<QDate>   date              () const;
   std::optional<double>  carbonation_vols  () const;
   bool    forcedCarbonation () const;
   QString primingSugarName  () const;
   std::optional<double> carbonationTemp_c () const;
   std::optional<double> primingSugarEquiv () const;
   std::optional<double> kegPrimingFactor  () const;
   bool    locked            () const;
   bool    calcsEnabled      () const;
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   std::optional<double> beerAcidity_pH()          const;
   std::optional<double> apparentAttenuation_pct() const;

   double roWaterMash_pct  () const;
   double roWaterSparge_pct() const;
   double roWaterTopUp_pct () const;
   std::optional<double> targetMashAcidity_pH() const;
   std::optional<double> topUpPreBoil_l        () const;
   std::optional<double> topUpPreFermentation_l() const;
   bool waterKeptInSync() const;
   bool waterTreatedSeparately() const;
   bool fgCalcUsesMash() const;
   std::optional<Measurement::Qualitative::WortClarity> wortClarity     () const;
   std::optional<int>                                   wortClarityAsInt() const;

   // === Calculated getters ===
   double        points                  () const;
   double        ABV_pct                 () const;
   double        color_mcu               () const; // Calculated color in MCU (Malt Color Units) - used by color_srm().
   double        color_srm               () const;
   double        boilGrav                () const;
   double        endOfBoilGravity_sg     () const;
   /**
    * \brief The calculated gravity of the wort from the mash before the kettle is topped up with water.  (\c boilGrav is
    *        the gravity after topping up.)
    *
    *        Returns \c std::nullopt if the question does not arise, ie if there is no mash, no grain in it, or no top-up
    *        water (\c topUpPreBoil_l).
    */
   std::optional<double> gravityBeforePreBoilTopUp_sg() const;
   double        IBU                     () const;
   Ibu::Formula  ibuFormula() const;
   /**
    * \brief For a grain-based recipe, returns the part of the boil water that comes from post-mash top-up.
    *
    *        If a grain-based recipe also uses some malt extracts and/or sugars, then they need to be diluted to working
    *        strength by adding water.  We assume this is done at the end of the mash.
    *
    *        This is used by \c targetCollectedWortVol_l and \c targetTotalMashVol_l
    */
   double        postMashAdditionVolume_l() const;

   /**
    * \brief How much water gets added after the mash (if any) and before the boil.  This is \c topUpPreBoil_l if
    *        it is set.  Otherwise it is 0, unless the recipe has neither grain nor any mash water (eg an all-extract recipe).  In that case,
    *        all the water has to be added to the kettle, so we assume that enough is added to give the recipe's
    *        pre-boil volume.
    *
    *        (We treat 0 as not set because, without a mash, 0 would mean the recipe has no water, which is not useful!)
    */
   double        effectiveTopUpPreBoil_l() const;
   /**
    * \brief The volume of wort that needs to reach the boil kettle from the mash (ie after any lautering losses) to give
    *        the target pre-boil volume, allowing for any pre-boil top-up and post-mash additions (see
    *        \c postMashAdditionVolume_l).
    */
   double        targetCollectedWortVol_l() const;
   /**
    * \brief The total volume of water (strike water, plus any further infusions, plus sparge water) that needs to go
    *        into the mash to give \c targetCollectedWortVol_l.  This is \c targetCollectedWortVol_l plus what the grain
    *        absorbs plus what is lost in the mash/lauter tun(s) (\c Equipment::getLauteringDeadspaceLoss_l).
    *
    *        Note that \c Equipment::foundationVolume_l does not affect this, as it is recovered with the wort.
    *        It only affects how the total is split between strike water and sparge water (see \c targetStrikeWater_l).
    */
   double        targetTotalMashVol_l    () const;
   /**
    * \brief How much more water the mash needs (or, if negative, how much less) to give the target pre-boil volume,
    *        ie \c targetTotalMashVol_l less the water actually in the mash (\c Mash::totalMashWater_l).
    *
    *        Returns \c std::nullopt if the question does not arise, ie if there is no mash, no grain in the mash or no
    *        target pre-boil volume.
    */
   std::optional<double> mashWaterShortfall_l() const;
   /**
    * \brief How far (as a proportion) a calculated volume can be from its target before we warn the user about it.  See
    *        \c batchSizeShortfall_l and \c MainWindow::impl::confirmMashWaterForBrewing.
    */
   static constexpr double volumeTolerance = 0.05;
   /**
    * \brief How much less wort (or, if negative, how much more) the recipe would actually put in the fermenter than the
    *        target, ie \c batchSize_l less \c finalVolume_l.  This can be more than \c batchSize_l, because
    *        \c finalVolume_l is negative if there is not enough water to cover the losses.
    *
    *        Returns \c std::nullopt if the volumes are close enough (see \c volumeTolerance) or there is no target.
    */
   std::optional<double> batchSizeShortfall_l() const;
   /**
    * \brief The volume of wort lost with kettle hops, ie, for each boil-stage hop addition measured by weight
    *        (including first wort, flameout and whirlpool additions), the mass of hops times the rate given by
    *        \c Equipment::hopAbsorption_LKg for its form.  Mash hops and dry hops are not included.  (For the latter,
    *        see \c dryHopAbsorption_l.)
    *
    * \param equipment If set, use this equipment.  Otherwise, use the recipe's equipment (and return 0.0 if the recipe
    *                  does not have equipment.
    */
   double kettleHopAbsorption_l(Equipment const * equipment = nullptr) const;
   /**
    * \brief As \c kettleHopAbsorption_l, but for dry hops, ie fermentation-stage hop additions measured by weight.  This
    *        comes out of the packaged volume (see \c packagedVolume_l).  Hops added at packaging (eg keg hops) are not
    *        included, as the beer they hold stays in the package.
    */
   double dryHopAbsorption_l(Equipment const * equipment = nullptr) const;
   /**
    * \brief Everything lost in the kettle: \c Equipment::kettleTrubChillerLoss_l plus \c kettleHopAbsorption_l.  0 if
    *        we don't have any equipment.
    */
   double kettleLoss_l() const;
   /**
    * \brief The pre-boil volume to use for this recipe with \c equipment (which need not yet be ours) -- eg when the
    *        user sets the recipe's equipment, or scales the recipe.  This is \c Equipment::defaultPreBoilSize_l for
    *        our boil time and pre-fermentation top-up (\c topUpPreFermentation_l), plus what the kettle hops absorb
    *        (\c kettleHopAbsorption_l).
    *
    * \param batchSize_l If supplied, the pre-boil size is for this batch size rather than the equipment's default batch
    *                    size (\c Equipment::fvBatchSize_l).  Since none of the losses or the boil-off depend on the
    *                    batch size, this just means adding on the difference between the two batch sizes.
    */
   double defaultPreBoilSize_l(Equipment const & equipment,
                               std::optional<double> const batchSize_l = std::nullopt) const;
   /**
    * \brief Result of \c preBoilSizeForNewBatchSize_l
    */
   struct PreBoilSizeForNewBatchSize {
      //! Why, if at all, we can't change the pre-boil size when we otherwise would
      enum class Blocker {
         None,
         //! The boil is locked, or used by a locked recipe (or this recipe is locked)
         Locked,
         //! The boil is shared with other recipes
         Shared
      };
      //! The new pre-boil size, or \c std::nullopt if it should not (or cannot) be changed
      std::optional<double> newPreBoilSize_l = std::nullopt;
      Blocker blocker = Blocker::None;
   };

   /**
    * \brief When the user changes the recipe's (target) batch size to \c newBatchSize_l, this gives the new pre-boil
    *        size for our boil, if it should be changed, or, if it should be changed but can't, why not.
    *
    *        Losses and boil-off don't depend on the batch size, so the pre-boil size moves litre-for-litre with the
    *        batch size.  We do this whether or not the current pre-boil size is one we calculated, so that any
    *        allowance the user has added on is kept.  (See https://github.com/Brewtarget/brewtarget/issues/938.)
    *
    *        As with \c updatePreBoilSizeForKettleHops, we don't change a boil that is locked or shared with other
    *        recipes.
    */
   PreBoilSizeForNewBatchSize preBoilSizeForNewBatchSize_l(double const newBatchSize_l) const;
   /**
    * \brief The strike water (ie first infusion) needed for the supplied mash thickness, where the thickness is the
    *        ratio of water to grain in the grain bed.  This is the water for the grain bed plus
    *        \c Equipment::strikeWaterAllowance_l (ie the foundation water and mash tun loss, which have to be in the
    *        mash tun too).
    */
   double        targetStrikeWater_l(double const mashThickness_LKg) const;
   /**
    * \brief The inverse of \c targetStrikeWater_l: for the supplied strike water volume, what is the thickness of the
    *        grain bed?  Returns \c std::nullopt if there are no grains in the mash.
    */
   std::optional<double> mashThicknessForStrikeWater_LKg(double const strikeWater_l) const;

   /**
    * \brief The heat capacity (aka thermal mass) in kcal/°C of the vessel the mash happens in, for strike and infusion
    *        temperature calculations.
    *
    *        This comes from the recipe's equipment (see \c Equipment::mashVesselHeatCapacity_kcalC), which, in
    *        particular, gives 0 when the mash happens in the kettle (because the strike water is heated in the same
    *        vessel).  If there is no equipment, or it has a mash tun with no weight or specific heat, we return 0, ie we
    *        ignore the tun.
    *
    *        NB: Following BeerJSON (which dropped it), we ignore BeerXML's EQUIP_ADJUST flag.  (Previously we stored it
    *        on the Mash, but ignored it in some calculations and not others, which was inconsistent.)  Similarly, we
    *        no longer have tun weight and specific heat on the Mash -- see \c XmlRecipeRecord for how we handle
    *        BeerXML's MASH TUN_WEIGHT and TUN_SPECIFIC_HEAT fields.
    */
   double mashTunHeatCapacity_kcalC() const;

   /**
    * \brief The temperature of the mash tun before the strike water goes in.  If not set on the Mash (\c tunTemp_c),
    *        we assume it is the same as the grain (\c Mash::grainTemp_c), ie at room temperature.  If there is no mash,
    *        we assume 20°C.
    */
   double mashTunTemp_c() const;

   double        wortFromMash_l          () const;
   double        calculatedPreBoilVolume_l() const;
   double        postBoilVolume_l        () const;
   double        finalVolume_l           () const;
   double        packagedVolume_l        () const;
   double        energyContent_kcalL     () const;
   double        caloriesPerUsPint       () const;
   /**
    * \brief For display: Calories (kcal) per typical serving, which is 33cl if \c metric is \c true, or 12 US fl oz
    *        otherwise.
    */
   double        caloriesPerServing_kcal(bool const metric) const;
   double        grainsInMash_kg         () const;
   double        grains_kg               () const;
   double        totalFermentables_kg    () const;
   QList<double> IBUs                    () const;
   QString       ibuRangeWarning         () const;
   //! \brief Structured version of \c ibuRangeWarning
   QList<IbuMethods::RangeProblem> ibuRangeProblems() const;

   /**
    * \brief It's useful to have this templated way of getting all the \c NamedEntity objects of a particular type (eg
    *        all \c BrewLog or all \c RecipeAdditionHop objects) that are owned by a given \c Recipe.
    */
   template<typename NE> QList<std::shared_ptr<NE>> allOwned() const;

   // Relational getters
   QList<std::shared_ptr<RecipeAdditionFermentable>> fermentableAdditions   () const;
   QList<std::shared_ptr<RecipeAdditionHop>>         hopAdditions           () const;
   QList<std::shared_ptr<RecipeAdditionMisc>>        miscAdditions          () const;
   QList<std::shared_ptr<RecipeAdditionYeast>>       yeastAdditions         () const;
   QList<std::shared_ptr<BrewLog>>                   brewLogs               () const;
   QList<std::shared_ptr<Instruction>>               instructions           () const;
   /**
    * \brief The yeast additions that ferment the beer, ie all of them except those at the \c Mash or \c Boil stage.
    *        The latter are souring cultures (eg Lactobacillus pitched for a kettle sour -- see
    *        \c MashStep::isSouring), which are killed in the boil, so they don't affect the attenuation (and hence FG)
    *        or the flocculation used in IBU calculations.
    *
    *        However, something has to ferment the beer so, if \b all the yeast additions are at the \c Mash or \c Boil
    *        stage, we return all of them.  This is because, up to and including version 5.4.0, yeasts were, by default,
    *        added at the \c Mash stage (which made no difference to anything).  We correct this for recipes in the
    *        database (see \c migrate_to_25 in \c DatabaseSchemaHelper.cpp), but we can also come across it in dotBeer
    *        and BeerJSON files.
    */
   QList<std::shared_ptr<RecipeAdditionYeast>>       fermentingYeastAdditions() const;
   QList<std::shared_ptr<Recipe>>                    ancestors              () const;
   QList<Recipe *>                                   ancestorsRaw           () const;
   std::shared_ptr<Equipment>                        equipment              () const;
   int                                               getEquipmentId         () const;
   std::shared_ptr<Style>                            style                  () const;
   int                                               getStyleId             () const;
   std::shared_ptr<Water>                            waterBase       () const;
   int                                               getWaterBaseId  () const;
   std::shared_ptr<Water>                            waterTarget     () const;
   int                                               getWaterTargetId() const;

   std::shared_ptr<Mash>                        mash              () const;
   //! \brief This will create a \c Mash object if it doesn't exist
   std::shared_ptr<Mash>                        nonOptMash        ();
   int                                          getMashId         () const;

   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   std::shared_ptr<Boil        >                boil              () const;
   //! \brief This will create a \c Boil object if it doesn't exist
   std::shared_ptr<Boil>                        nonOptBoil        ();
   int                                          getBoilId         () const;
   std::shared_ptr<Fermentation>                fermentation      () const;
   //! \brief This will create a \c Fermentation object if it doesn't exist
   std::shared_ptr<Fermentation>                nonOptFermentation();
   int                                          getFermentationId () const;

   /**
    * \brief This is used in the class implementation and in templated code elsewhere to convert a Mash, Boil,
    *        Fermentation, Equipment, etc class to its corresponding Recipe property name.
    */
   template<class NE> static BtStringConst const & propertyNameFor();

   /**
    * \brief This is used in places such as \c EditorWithRecipeBase where we want to do templated code for Mash, Boil,
    *        Fermentation, etc.
    *
    *        No general implementation.  Only specialisations, all defined in model/Recipe.cpp.
    *
    *        NOTE: When calling this from a template where \c NE is a template parameter, you need to write
    *              \c recipe->template \c get<NE>() rather than just \c recipe->get<NE>().  This is because \c get is a
    *              member template being called with a dependent template argument, so the compiler needs to be told
    *              that the \c < starts a template argument list rather than being a less-than operator.  (GCC lets you
    *              get away without it in some cases, but Clang does not: "use 'template' keyword to treat 'get' as a
    *              dependent template name".)
    */
   template<class NE> std::shared_ptr<NE> get() const;

   int getAncestorId() const;
   int numAncestors () const;

   void setEquipment   (std::shared_ptr<Equipment   > val);
   void setStyle       (std::shared_ptr<Style       > val);
   void setMash        (std::shared_ptr<Mash        > val);
   void setBoil        (std::shared_ptr<Boil        > val);
   void setFermentation(std::shared_ptr<Fermentation> val);
   void setWaterBase   (std::shared_ptr<Water       > val);
   void setWaterTarget (std::shared_ptr<Water       > val);

   /**
    * \brief Similar to \c get
    */
   template<class NE> void set(std::shared_ptr<NE> val);

   template<typename RA> void setAdditions(QList<std::shared_ptr<RA>> val);
   void setFermentableAdditions    (QList<std::shared_ptr<RecipeAdditionFermentable    >> val);
   void setHopAdditions            (QList<std::shared_ptr<RecipeAdditionHop            >> val);
   void setMiscAdditions           (QList<std::shared_ptr<RecipeAdditionMisc           >> val);
   void setYeastAdditions          (QList<std::shared_ptr<RecipeAdditionYeast          >> val);
   void setBrewLogs                (QList<std::shared_ptr<BrewLog                      >> val);
   void setInstructions            (QList<std::shared_ptr<Instruction                  >> val);

   /**
    * \brief These calls are intended for use by the ObjectStore when pulling data from the database.  As such they do
    *        not do additional work (eg to ensure that an ingredient being added is a child).
    */
   //! @{
   void setEquipmentId   (int const id);
   void setStyleId       (int const id);
   void setMashId        (int const id);
   void setBoilId        (int const id);
   void setFermentationId(int const id);
   void setWaterBaseId   (int const id);
   void setWaterTargetId (int const id);
   void setAncestorId    (int ancestorId, bool notify = true);
   //! @}

   void setRoWaterMash_pct  (double const val);
   void setRoWaterSparge_pct(double const val);
   void setRoWaterTopUp_pct (double const val);
   void setTargetMashAcidity_pH(std::optional<double> const val);
   void setTopUpPreBoil_l        (std::optional<double> const val);
   void setTopUpPreFermentation_l(std::optional<double> const val);
   void setWaterKeptInSync(bool const val);
   void setWaterTreatedSeparately(bool const val);
   void setFgCalcUsesMash(bool const val);
   void setWortClarity     (std::optional<Measurement::Qualitative::WortClarity> const val);
   void setWortClarityAsInt(std::optional<int>                                   const val);

   // Other junk.
   bool hasAncestors() const;
   bool isMyAncestor(Recipe const & maybe) const;
   bool hasDescendants() const;

   // Helpers
   //! \brief Get the IBUs from a given \c hop addition.
   double ibuFromHopAddition(RecipeAdditionHop const & hopAddition) const;

   /**
    * \brief Get the IBU components for a given hop addition.  See \c Ibu::Breakdown for the components;
    *        \c ibuFromHopAddition returns their sum.
    */
   Ibu::Breakdown ibuBreakdownFromHopAddition(RecipeAdditionHop const & hopAddition) const;

   /**
    * \brief For an addition to the boil stage (ie one whose \c RecipeAddition::stage is
    *        \c RecipeAddition::Stage::Boil), this tells us when the addition happens relative to the "boil proper" (see
    *        \c Boil::boilTime_mins).
    *
    *        This matters because \c RecipeAddition::addAtTime_mins is measured backwards from the end of the
    *        addition's \b step, not from the end of the boil proper, and because an addition with a step but no time
    *        is made at the \b start of that step.  So, eg, with the standard three-step boil profile (pre-boil, boil
    *        proper, post-boil), a hop addition to step 3 with addAtTime_mins of 20 is a whirlpool/steep addition 20
    *        minutes before the end of the post-boil step; it has not spent 20 minutes in the boil.
    *
    *        For post-boil steps, ramp time (\c BoilStep::rampTime_mins) is time that passes before the step begins.  So
    *        it counts towards the time after flameout and the time in hot wort, and an addition with a step but no time
    *        is made at the end of that step's ramp.  (See also \c Boil::postBoilProfile.)
    */
   struct BoilAdditionTiming {
      /**
       * \brief \c true if the addition is made after the end of the boil proper (eg flameout, whirlpool or hop stand
       *        additions), \c false if it is made before or during the boil proper (including first wort additions).
       */
      bool postBoil = false;

      /**
       * \brief How long the addition spends in the boil proper.  Always 0 for post-boil additions.
       */
      double boilProper_mins = 0.0;

      /**
       * \brief For post-boil additions, how long after the end of the boil proper (ie flameout) the addition is made.
       *        Always 0 for additions that are not post-boil.
       */
      double afterFlameout_mins = 0.0;

      /**
       * \brief For post-boil additions, how long the addition remains in the hot wort -- ie from when it is added
       *        until the end of the post-boil step(s), or for \c RecipeAddition::duration_mins if that is set and
       *        shorter.  \c std::nullopt if not known (eg because a step length is not set and there is no duration).
       *        Always \c std::nullopt for additions that are not post-boil.
       */
      std::optional<double> postBoilRemaining_mins = std::nullopt;

      /**
       * \brief For post-boil additions, how long from when the addition is made until the end of the step in which it
       *        is made.  \c std::nullopt if not known.  Always \c std::nullopt for additions that are not post-boil.
       */
      std::optional<double> untilEndOfStep_mins = std::nullopt;
   };

   /**
    * \brief See comment on \c BoilAdditionTiming.  Caller's responsibility to ensure that \c addition is an addition to
    *        the boil.  (If it is not, we log an error and return a default-constructed \c BoilAdditionTiming.)
    */
   BoilAdditionTiming boilAdditionTiming(RecipeAddition const & addition) const;

   /**
    * \brief Checks that the step of each ingredient addition (\c RecipeAddition::step) actually exists in this Recipe's
    *        Mash, Boil or Fermentation (as appropriate for the addition's stage).  Where it does not, we log a warning
    *        and do our best to correct it: a step number after the last step is changed to the last step; a step
    *        number less than 1 is changed to 1; and, if there is no Mash/Boil/Fermentation (or it has no steps), the
    *        step is unset.  (Steps are not checked for \c RecipeAddition::Stage::Packaging, as we don't model
    *        packaging steps.)
    *
    *        This is used when reading in Recipes from files (where we can't guarantee the steps make sense) and before
    *        writing them out (as the user could have, eg, deleted a mash step after adding an ingredient to it).
    *
    * \return The number of additions that were corrected
    */
   int correctAdditionSteps();

   /**
    * \brief Called (via \c StepRenumbering::stepsRenumbered) when the steps of this Recipe's Mash, Boil or
    *        Fermentation have been inserted, removed or reordered, to update the step numbers of the additions at the
    *        corresponding stage.
    *
    * \tparam StepOwnerClass \c Mash, \c Boil or \c Fermentation
    * \param oldToNew See \c OwnedSetHelper::oldToNewPositions
    *
    * \return The number of additions that were changed
    */
   template<class StepOwnerClass>
   int renumberAdditionSteps(QVector<std::optional<int>> const & oldToNew);

   /**
    * \brief Get names and amounts of fermentables added to the mash
    */
   QList<QString> getFermentableAdditionNameAndAmounts() const;

   /**
    * \brief Get names and amounts of hop additions
    *
    * \param firstWort
    */
   QList<QString> getHopAdditionNameAndAmounts(bool firstWort) const;

   /**
    * \brief For the "Heat water" brew instruction, lists the water that needs to be heated for the mash's infusion
    *        (including sparge) steps, as "<amount> water to <temperature>", one entry per step.  Non-infusion steps
    *        (temperature, decoction, etc) add no water, so are not included.
    *
    *        If the equipment has a hot liquor tank (ie \c Equipment::hltVolume_l is non-zero) with a loss
    *        (\c Equipment::hltLoss_l), there is a final entry for the extra water to heat to allow for that.
    */
   QList<QString> getInfusionWaterToHeat() const;

   /**
    * This structure holds some intermediate values that are used for calculating OG, brewhouse efficiency, etc.
    *
    * It covers everything that goes into the fermenter, including anything added during fermentation, as we count that
    * towards OG.  However, it does \b not include anything added at packaging, ie priming sugar.  That is too late to
    * be part of either OG or FG, both of which are for the beer before it is packaged.  (Typically, it would otherwise
    * add 2 or 3 points to the calculated OG.)
    */
   struct Sugars {
      /**
       * Mass of sugars present before the mash (and is therefore *not* affected by \c brewhouseEfficiency_pct).
       *
       * This is Fermentable additions for which \c Fermentable::isExistingSugar() is true, ie of type:
       *    Fermentable::Type::Sugar
       *    Fermentable::Type::Extract
       *    Fermentable::Type::Dry_Extract
       *    Fermentable::Type::Fruit
       *    Fermentable::Type::Juice
       *    Fermentable::Type::Honey
       */
      double existingSugars_all_kg = 0.0;
      /**
       * The part of \c existingSugars_all_kg that yeast cannot ferment (eg lactose), per
       * \c Fermentable::fermentableFraction_pct
       */
      double existingSugars_nonFermentable_kg = 0.0;
      /**
       * The part of \c existingSugars_all_kg that is added in the fermenter, and so is not affected by losses between the
       * kettle and the fermenter
       */
      double existingSugarsAddedInFermenter_all_kg = 0.0;
      /**
       * The part of \c existingSugarsAddedInFermenter_all_kg that yeast cannot ferment
       */
      double existingSugarsAddedInFermenter_nonFermentable_kg = 0.0;
      /**
       * Total sugars from Fermentable additions whose extract has to come from starch converted in the mash (ie for
       * which \c Fermentable::isExistingSugar() is false: grains and "other" adjuncts)
       */
      double sugarsFromStarch_all_kg = 0.0;
      /**
       * The part of \c sugarsFromStarch_all_kg that yeast cannot ferment, per \c Fermentable::fermentableFraction_pct.
       * NB: Like \c sugarsFromStarch_all_kg, this is \b before applying \c brewhouseEfficiency_pct.
       */
      double sugarsFromStarch_nonFermentable_kg = 0.0;
   };

   Sugars sugarTotals() const;

   /**
    * \brief The part of the sugar (as sucrose equivalent) counted in OG that is not yet in the wort when we measure the
    *        pre-boil gravity.  Eg, for extract added near the end of the boil.
    */
   struct LateSugars {
      //! \brief Added to the kettle during or after the boil.  Some of this will be lost with the wort left in the kettle.
      double inKettle_kg    = 0.0;
      //! \brief Added in the fermenter
      double inFermenter_kg = 0.0;
   };

   LateSugars lateSugars() const;

   /**
    * \brief What we show the user (eg in tooltips) to explain what \c brewhouseEfficiency_pct is.  This is here so that
    *        the user gets the same explanation everywhere.
    */
   static QString explanationOfBrewhouseEfficiency();

   /**
    * \brief Returns \c true if most (or all) of the potential sugar in the recipe is from extract, sugar, honey, etc,
    *        rather than from grain.
    *
    *        In this case, it isn't meaningful to work out the brewhouse efficiency from the measurements in a brew log.
    *        With no grain at all, there is nothing to calculate.  With only a little grain, any inaccuracy in the
    *        measurements makes a huge difference.  Eg, with 0.5 kg of grain in 20 liters, if a hydrometer reading is
    *        out by one gravity point, the calculated efficiency is out by about 13 percentage points.
    *
    *        Note that this is about the ingredients, so doesn't depend on \c type, which is just what the user chose.
    */
   bool isPredominantlyExtract() const;

   /**
    * \brief How much of the extract, sugar, honey, etc (see \c Fermentable::isExistingSugar) should end up in the
    *        fermenter, allowing for what gets left behind in the kettle.  Does not include sugar from grain.
    */
   double existingSugarsIntoFermenter_kg() const;

   /**
    * \brief The proportion of the wort in the kettle at the end of the boil that should make it into the fermenter.
    *        (The same proportion applies to the sugar in it.)  This is 1.0 if there are no kettle losses.
    */
   double kettleToFermenterFraction() const;

   /**
    * \brief The sugar that is, or could be, in the kettle at the start of the boil.  This does not include any
    *        fermentables added later (eg extract added near the end of the boil).
    */
   struct PreBoilSugars {
      //! \brief The most sugar we could have from grain, ie if none were lost before the kettle
      double maxFromGrain_kg = 0.0;
      //! \brief Extract, sugar, honey, etc -- see \c Fermentable::isExistingSugar
      double existing_kg     = 0.0;
   };

   PreBoilSugars preBoilSugars() const;

   // Setters that are not slots
   void setType              (Type    const   val);
   void setBrewer            (QString const & val);
   void setBatchSize_l       (double  const   val);
   void setBrewhouseEfficiency_pct(double  const   val);
   void setAssistantBrewer        (QString const & val);
   void setNotes             (QString const & val);
   void setTasteNotes        (QString const & val);
   void setTasteRating       (std::optional<double>  const   val);
   void setOg                (double  const   val);
   void setFg                (double  const   val);
   void setAge_days          (std::optional<double>  const   val);
   void setAgeTemp_c         (std::optional<double>  const   val);
   void setDate              (std::optional<QDate>   const   val);
   void setCarbonation_vols  (std::optional<double>  const   val);
   void setForcedCarbonation (bool    const   val);
   void setPrimingSugarName  (QString const & val);
   void setCarbonationTemp_c (std::optional<double>  const   val);
   void setPrimingSugarEquiv (std::optional<double>  const   val);
   void setKegPrimingFactor  (std::optional<double>  const   val);
   void setLocked            (bool    const   val);
   void setCalcsEnabled      (bool    const   val);
   void setHasDescendants    (bool    const   val);
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   void setBeerAcidity_pH         (std::optional<double> const val);
   void setApparentAttenuation_pct(std::optional<double> const val);

   /**
    * \brief A Recipe owns some of its contained objects, so needs to delete those if it itself is being deleted
    */
   virtual void hardDeleteOwnedEntities() override;

   /**
    * \brief Deleting a Recipe usually results in an orphaned Mash record (which cannot be removed by
    *        \c hardDeleteOwnedEntities because of the direction of foreign key constraints) and needs to be deleted
    *        immediately after the Recipe record has been removed from the database.
    */
   virtual void hardDeleteOrphanedEntities() override;

   /**
    * \brief This does all the work for the acceptChangeToXxxxx functions below (which can't be templated because the Qt
    *        MOC does not allow it).
    */
   template<class Owned> void acceptChange(QMetaProperty prop, QVariant val);

   /**
    * \brief If our mash is set to adjust automatically (see \c Mash::autoAdjust), arrange for
    *        \c MashAutoAdjuster::autoAdjust to be called the next time we get back to the event loop.  (Multiple calls before
    *        then result in only one adjustment.)  Called when something the mash calculation depends on changes, eg the
    *        grain bill, the equipment or the boil.
    */
   void scheduleMashAutoAdjust();

   /**
    * \brief Called when the kettle hops change (eg a hop addition is added, removed or changed, or the form of a hop
    *        changes).  If our pre-boil size is the calculated default -- \c Equipment::defaultPreBoilSize_l (either as
    *        is, or adjusted for our batch size -- see \c defaultPreBoilSize_l), with or without the old allowance for
    *        kettle hops -- then we update it to allow for the new kettle hops.  So the
    *        pre-boil size follows the hops, but not if the user has deliberately chosen a different one.
    *
    *        We don't change a boil that is locked or shared with other recipes.  And we don't do this when the hop
    *        absorption rates on the equipment change, because, in that case, \c EquipmentEditor offers to update the
    *        pre-boil sizes of the recipes using the equipment (see \c EquipmentEditor::offerToUpdateRecipeSizes).
    */
   void updatePreBoilSizeForKettleHops();

   /**
    * \brief Water equivalent of \c scheduleMashAutoAdjust.  If \c waterKeptInSync is set, arrange for
    *        \c WaterAutoAdjuster::autoAdjust to be called the next time we get back to the event loop.
    *
    *        NB: Changes to the water agents themselves do not trigger this, as the adjustment changes them!  (Also, the
    *        user would not expect their own changes to be overwritten immediately, and undoing an auto-adjust would
    *        otherwise redo it straight away.)
    */
   void scheduleWaterAutoAdjust();

signals:
   //! Emitted when the number (or order) of instructions changes, or when you should call instructions() again.
   void ownedItemsChanged();

public slots:
   void acceptChangeToContainedObject(QMetaProperty prop, QVariant val);
   // It would be neat if we could template these slots, but the Qt MOC does not allow it, and will give "error:
   // Template function as signal or slot".  These slot functions just call the obvious
   void acceptChangeToRecipeAdditionFermentable    (QMetaProperty prop, QVariant val);
   void acceptChangeToRecipeAdditionHop            (QMetaProperty prop, QVariant val);
   void acceptChangeToRecipeAdditionMisc           (QMetaProperty prop, QVariant val);
   void acceptChangeToRecipeAdditionYeast          (QMetaProperty prop, QVariant val);
   void acceptChangeToBrewLog                      (QMetaProperty prop, QVariant val);
   void acceptChangeToInstruction                  (QMetaProperty prop, QVariant val);

protected:
   virtual bool compareWith(NamedEntity const & other, QList<BtStringConst const *> * propertiesThatDiffer) const override;
   virtual ObjectStore & getObjectStoreTypedInstance() const override;

private:
   // Private implementation details - see https://herbsutter.com/gotw/_100/
   class impl;
   std::unique_ptr<impl> pimpl;

   // Cached properties that are written directly to db
   Type                  m_type                   = Type::AllGrain;
   QString               m_brewer                 = "";
   QString               m_assistantBrewer             = QString{"%1: free beer software"}.arg(CONFIG_APPLICATION_NAME_UC);
   double                m_batchSize_l            = 0.0;
   // NB: Where the user is creating a new recipe, MainWindow overrides this with the user's preferred default (see
   //     PersistentSettings::Names::defaultBrewhouseEfficiency_pct).  Otherwise, 0% would mean no sugar from the grain.
   double                m_brewhouseEfficiency_pct = Recipe::default_brewhouseEfficiency_pct;
   std::optional<double> m_age_days               = std::nullopt;
   std::optional<double> m_ageTemp_c              = std::nullopt;
   std::optional<QDate>  m_date                   ;
   std::optional<double> m_carbonation_vols       = std::nullopt;
   bool                  m_forcedCarbonation      = false;
   QString               m_primingSugarName       = "";
   std::optional<double> m_carbonationTemp_c      = std::nullopt;
   std::optional<double> m_primingSugarEquiv      = std::nullopt;
   std::optional<double> m_kegPrimingFactor       = std::nullopt;
   QString               m_notes                  = "";
   QString               m_tasteNotes             = "";
   std::optional<double> m_tasteRating            = std::nullopt;

   int                   m_styleId                = -1;
   int                   m_equipmentId            = -1;
   int                   m_mashId                 = -1;
   int                   m_boilId                 = -1;
   int                   m_fermentationId         = -1;
   int                   m_waterBaseId            = -1;
   int                   m_waterTargetId          = -1;
   std::optional<double> m_beerAcidity_pH          = std::nullopt;
   std::optional<double> m_apparentAttenuation_pct = std::nullopt;

   double m_roWaterMash_pct     = 0.0;
   double m_roWaterSparge_pct   = 0.0;
   double m_roWaterTopUp_pct    = 0.0;
   std::optional<double> m_targetMashAcidity_pH = std::nullopt;
   std::optional<double> m_topUpPreBoil_l         = std::nullopt;
   std::optional<double> m_topUpPreFermentation_l = std::nullopt;
   bool m_waterKeptInSync       = false;
   bool m_waterTreatedSeparately = false;
   bool m_fgCalcUsesMash        = false;
   std::optional<Measurement::Qualitative::WortClarity> m_wortClarity = std::nullopt;

   OwnedSet<Recipe, RecipeAdditionFermentable, PropertyNames::Recipe::fermentableAdditions, &Recipe::acceptChangeToRecipeAdditionFermentable> m_fermentableAdditions;
   OwnedSet<Recipe, RecipeAdditionHop        , PropertyNames::Recipe::hopAdditions        , &Recipe::acceptChangeToRecipeAdditionHop        > m_hopAdditions        ;
   OwnedSet<Recipe, RecipeAdditionMisc       , PropertyNames::Recipe::miscAdditions       , &Recipe::acceptChangeToRecipeAdditionMisc       > m_miscAdditions       ;
   OwnedSet<Recipe, RecipeAdditionYeast      , PropertyNames::Recipe::yeastAdditions      , &Recipe::acceptChangeToRecipeAdditionYeast      > m_yeastAdditions      ;

   /**
    * \brief Each \c BrewLog is a record of a brew day.  We assume that if you're copying a \c Recipe, it is in order
    *        to modify it into a new \c Recipe, in which case it does not make sense to bring the original brew logs
    *        across to the copy.
    */
   OwnedSet<Recipe, BrewLog                 , PropertyNames::Recipe::brewLogs           , &Recipe::acceptChangeToBrewLog,
                                               OwnedSetOptions{.copyable = false}         > m_brewLogs           ;
   /**
    * \brief Instructions are copyable, but they differ from Recipe's other owned sets in being numbered
    */
   OwnedSet<Recipe, Instruction              , PropertyNames::Recipe::instructions        , &Recipe::acceptChangeToInstruction,
                                               OwnedSetOptions{.enumerated = true}        > m_instructions        ;

   /**
    * \brief It's sometimes useful to be able to access the above member variables by type.  This templated member
    *        function allows that.  See Recipe.cpp for specialisations.
    */
   template<class RA> auto & ownedSetFor() const;
   template<class RA> auto & ownedSetFor();

   // Calculated, but stored...BeerXML is weird sometimes.
   // These are mutable because updates to these cached values aren't, in and of themselves, modifications to the
   // recipe.  An update might be triggered by some other change to the recipe or it might be done just because the
   // cached value is stale.
   mutable double m_og = 1.0;
   mutable double m_fg = 1.0;

   bool m_locked       = false;
   bool m_calcsEnabled = true;
   //! See \c scheduleMashAutoAdjust
   bool m_mashAutoAdjustScheduled = false;
   //! See \c scheduleWaterAutoAdjust
   bool m_waterAutoAdjustScheduled = false;

   // True when constructed, indicates whether recalcAll has been called.
   bool   m_uninitializedCalcs      = true;
   QMutex m_uninitializedCalcsMutex;
   QMutex m_recalcMutex            ;

   // version things
   int                                    m_ancestor_id = -1;
   mutable QList<std::shared_ptr<Recipe>> m_ancestors;
   mutable bool                           m_hasDescendants = false;

   // Some recalculators for calculated properties.
   void recalcIfNeeded(QString classNameOfWhatWasAddedOrChanged);

   /**
    * Recalculates all the calculated properties.
    *
    * WARNING: this call took 0.15s in rev 916!
    */
   void recalcAll();
};

// Need specialisations for abstract types
template<> inline Recipe * Recipe::findFirstThatUses([[maybe_unused]] NamedEntity const & var) { return nullptr; }

BT_DECLARE_METATYPES(Recipe)
#endif