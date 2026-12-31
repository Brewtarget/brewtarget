/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/BrewLog.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Jeff Bailey <skydvr38@verizon.net>
 *   • Jonatan Pålsson <jonatan.p@gmail.com>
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
#ifndef MODEL_BREWLOG_H
#define MODEL_BREWLOG_H
#pragma once

#include <optional>

#include <QDate>
#include <QDomDocument>
#include <QDomNode>
#include <QSqlRecord>
#include <QString>
#include <QStringList>

#include "measurement/Qualitative.h"
#include "model/OwnedByRecipe.h"
#include "model/Recipe.h" // For Recipe::WortClarity

//======================================================================================================================
//========================================== Start of property name constants ==========================================
// See comment in model/NamedEntity.h
#define AddPropertyName(property) namespace PropertyNames::BrewLog { inline BtStringConst const property{#property}; }
AddPropertyName(brewDate                     )
AddPropertyName(computedAlcoholByVolume_pct  )
AddPropertyName(computedAttenuation_pct      )
AddPropertyName(computedBrewhouseEfficiency_pct)
AddPropertyName(computedGrainToKettleEfficiency_pct)
AddPropertyName(expectedAlcoholByVolume_pct  )
AddPropertyName(expectedAttenuation_pct      )
AddPropertyName(expectedBoilOff_l            )
AddPropertyName(expectedBrewhouseEfficiency_pct)
AddPropertyName(expectedFinalGravity_sg      )
AddPropertyName(expectedMashFinalTemp_c      )
AddPropertyName(expectedOriginalGravity_sg   )
AddPropertyName(expectedPreBoilGravity_sg    )
AddPropertyName(expectedPreBoilVolume_l      )
AddPropertyName(expectedStrikeTemp_c         )
AddPropertyName(expectedTopUpPreFermentation_l)
AddPropertyName(expectedTopUpPreBoil_l       )
AddPropertyName(expectedVolumeIntoFv_l       )
AddPropertyName(fermentDate                  )
AddPropertyName(forecastAlcoholByVolume_pct  )
AddPropertyName(forecastOriginalGravity_sg   )
AddPropertyName(measuredFinalGravity_sg      )
AddPropertyName(measuredFinalVolume_l        )
AddPropertyName(measuredMashFinalTemp_c      )
AddPropertyName(measuredOriginalGravity_sg   )
AddPropertyName(measuredPitchTemp_c          )
AddPropertyName(measuredPostBoilVolume_l     )
AddPropertyName(measuredPreBoilGravity_sg    )
AddPropertyName(measuredPreBoilVolume_l      )
AddPropertyName(measuredStrikeTemp_c         )
AddPropertyName(measuredTopUpPreFermentation_l)
AddPropertyName(measuredTopUpPreBoil_l       )
AddPropertyName(measuredVolumeIntoFv_l       )
AddPropertyName(measuredWortClarity          )
AddPropertyName(notes                        )
#undef AddPropertyName
//=========================================== End of property name constants ===========================================
//======================================================================================================================

// Forward declarations;
class Recipe;

/*!
 * \class BrewLog
 *
 * \brief Model for a brew log, which records what you did on brewday (and afterwards through fermentation up to having
 *        the finished beer).
 *
 *        The "name" of a BrewLog is used as "batch number" in the UI -- ie the brewer's own unique identifier for this
 *        brew.  It can contain numbers and/or letters and/or symbols, so, "number" might seem a bit of a misnomer;
 *        nonetheless, it is the standard term for such an identifying code.
 *
 *        NOTE that \c BrewLog is not part of the official BeerXML or BeerJSON standards.  We add it in to our BeerXML
 *             files, because we can, but TBD whether this is possible with BeerJSON.
 */
class BrewLog : public OwnedByRecipe {
   Q_OBJECT

public:
   /**
    * \brief See comment in model/NamedEntity.h
    */
   static QString localisedName();
   static QString localisedName_expectedBoilOff_l            ();
   static QString localisedName_brewDate                     ();
   static QString localisedName_computedAlcoholByVolume_pct  ();
   static QString localisedName_computedAttenuation_pct      ();
   static QString localisedName_computedBrewhouseEfficiency_pct();
   static QString localisedName_computedGrainToKettleEfficiency_pct();
   static QString localisedName_expectedAlcoholByVolume_pct  ();
   static QString localisedName_expectedAttenuation_pct      ();
   static QString localisedName_expectedBrewhouseEfficiency_pct();
   static QString localisedName_expectedFinalGravity_sg      ();
   static QString localisedName_expectedMashFinalTemp_c      ();
   static QString localisedName_expectedOriginalGravity_sg   ();
   static QString localisedName_expectedPreBoilGravity_sg    ();
   static QString localisedName_expectedPreBoilVolume_l      ();
   static QString localisedName_expectedStrikeTemp_c         ();
   static QString localisedName_expectedTopUpPreFermentation_l();
   static QString localisedName_expectedTopUpPreBoil_l        ();
   static QString localisedName_expectedVolumeIntoFv_l       ();
   static QString localisedName_fermentDate                  ();
   static QString localisedName_forecastAlcoholByVolume_pct  ();
   static QString localisedName_forecastOriginalGravity_sg   ();
   static QString localisedName_measuredFinalGravity_sg      ();
   static QString localisedName_measuredFinalVolume_l        ();
   static QString localisedName_measuredMashFinalTemp_c      ();
   static QString localisedName_measuredOriginalGravity_sg   ();
   static QString localisedName_measuredPitchTemp_c          ();
   static QString localisedName_measuredPostBoilVolume_l     ();
   static QString localisedName_measuredPreBoilGravity_sg    ();
   static QString localisedName_measuredPreBoilVolume_l      ();
   static QString localisedName_measuredStrikeTemp_c         ();
   static QString localisedName_measuredTopUpPreFermentation_l();
   static QString localisedName_measuredTopUpPreBoil_l        ();
   static QString localisedName_measuredVolumeIntoFv_l       ();
   static QString localisedName_measuredWortClarity          ();
   static QString localisedName_notes                        ();
   static QString localisedName_projFermPoints               ();

   /**
    * \brief Mapping of names to types for the Qt properties of this class.  See \c NamedEntity::typeLookup for more
    *        info.
    */
   static TypeLookup const typeLookup;
   TYPE_LOOKUP_GETTER

   explicit BrewLog(QString name = "");
   explicit BrewLog(Recipe const & recipe);
   explicit BrewLog(QDate dateNow, QString const & name = "");
   explicit BrewLog(NamedParameterBundle const & namedParameterBundle);
   BrewLog(BrewLog const & other);

   ~BrewLog() override;

   /**
    * \brief BrewLog instances are ordered by date rather than name, so we have to override \c NamedEntity ordering
    */
   std::strong_ordering operator<=>(BrewLog const & other) const;

   //=================================================== PROPERTIES ====================================================
   //! The date of the brewday
   Q_PROPERTY(QDate   brewDate            READ brewDate            WRITE setBrewDate         )
   //! The date fermentation was deemed finished and final gravity readings were taken
   Q_PROPERTY(QDate   fermentDate         READ fermentDate         WRITE setFermentDate      )

   Q_PROPERTY(QString notes               READ notes               WRITE setNotes            )

   //
   // For a lot of properties, we have "planned" vs "actual" values.  In the past, we have used the term "projected" to
   // mean both "what was originally expected" and "what is expected based on current information" -- eg "projected OG"
   // was initially set to the value obtained from the Recipe, and then updated based on measured pre-boil gravity and
   // pre-boil volume, etc.  This is potentially confusing, so we now try to be more rigorous about distinguishing
   // between different types of value.  We use the following terms:
   //
   //    "expected" = Mostly from the Recipe (either directly or by calculation)
   //    "measured" = Supplied by the brewer for this batch -- eg measured OG and FG
   //    "computed" = Derived from values supplied by the brewer -- eg ABV calculated from measured OG and FG
   //    "forecast" = An interim value derived from values supplied by the brewer, but to be superseded by a measured
   //                 value -- eg forecast of OG at the start of the boil
   //
   // These are not necessarily the "best" adjectives (so the wording we use in the UI might be different), but, for the
   // code, they at have the merit of being the same length, which makes related variable names etc line up neatly. :-)
   //

   //
   // Top-up water.  Volumes and gravities, both expected and measured, are always for AFTER any top-up water is added at the
   // corresponding point, ie:
   //    - Pre-boil volume and gravity are for all the wort in the kettle, including any water added there after the mash.
   //    - Volume into fermenter and OG are for all the wort in the fermenter, including any water added there.
   //
   // This is the same as in Recipe, and it means that extract = gravity × volume always works.  But note that post-boil
   // volume is for what is in the kettle, so is before any water is added to the fermenter.
   //

   //! Expected pre-boil specific gravity.
   Q_PROPERTY(double  expectedPreBoilGravity_sg       READ expectedPreBoilGravity_sg       WRITE setExpectedPreBoilGravity_sg    )
   //! Actual (measured) pre-boil specific gravity.
   Q_PROPERTY(double  measuredPreBoilGravity_sg       READ measuredPreBoilGravity_sg       WRITE setMeasuredPreBoilGravity_sg    )
   //! Expected volume of wort in the kettle at the start of the boil (including any top-up water)
   Q_PROPERTY(double  expectedPreBoilVolume_l         READ expectedPreBoilVolume_l         WRITE setExpectedPreBoilVolume_l      )
   //! Actual (measured) volume of wort in the kettle at the start of the boil (including any top-up water)
   Q_PROPERTY(double  measuredPreBoilVolume_l         READ measuredPreBoilVolume_l         WRITE setMeasuredPreBoilVolume_l      )
   /**
    * \brief Expected volume of water added after the mash (if any) and before the boil -- see
    *        \c Recipe::effectiveTopUpPreBoil_l.  Not set means there isn't any.
    */
   Q_PROPERTY(std::optional<double> expectedTopUpPreBoil_l READ expectedTopUpPreBoil_l WRITE setExpectedTopUpPreBoil_l)
   //! Actual volume of water added after the mash (if any) and before the boil.  Not set means not recorded.
   Q_PROPERTY(std::optional<double> measuredTopUpPreBoil_l READ measuredTopUpPreBoil_l WRITE setMeasuredTopUpPreBoil_l)
   //! Expected (planned) strike water temperature (ie water temperature immediately prior to adding grains at mash start)
   Q_PROPERTY(double  expectedStrikeTemp_c            READ expectedStrikeTemp_c            WRITE setExpectedStrikeTemp_c         )
   //! Actual (measured) strike water temperature
   Q_PROPERTY(double  measuredStrikeTemp_c            READ measuredStrikeTemp_c            WRITE setMeasuredStrikeTemp_c         )
   //! Expected (planned) final mash temperature (before any mash out)
   Q_PROPERTY(double  expectedMashFinalTemp_c         READ expectedMashFinalTemp_c         WRITE setExpectedMashFinalTemp_c      )
   //! Actual (measured) final mash temperature (before any mash out)
   Q_PROPERTY(double  measuredMashFinalTemp_c         READ measuredMashFinalTemp_c         WRITE setMeasuredMashFinalTemp_c      )
   //! Expected (planned) original (post-boil, pre-fermentation) specific gravity  TODO: At least in some places this should be computedOG!
   Q_PROPERTY(double  expectedOriginalGravity_sg      READ expectedOriginalGravity_sg      WRITE setExpectedOriginalGravity_sg   )
   //! Forecast original (post-boil, pre-fermentation) specific gravity based on measured pre-boil volume & gravity (and on
   //! the actual amount of any top-up water added to the fermenter)
   Q_PROPERTY(double  forecastOriginalGravity_sg      READ forecastOriginalGravity_sg      WRITE setForecastOriginalGravity_sg   )
   //! Actual (measured) original (post-boil, pre-fermentation) specific gravity
   Q_PROPERTY(double  measuredOriginalGravity_sg      READ measuredOriginalGravity_sg      WRITE setMeasuredOriginalGravity_sg   )
   // TBD: Do we need expectedPostBoilVolume_l ?
   //! Actual (measured) volume of wort in kettle after boil
   Q_PROPERTY(double  measuredPostBoilVolume_l        READ measuredPostBoilVolume_l        WRITE setMeasuredPostBoilVolume_l     )
   /**
    * \brief Expected volume of water added after the boil and before fermentation -- see
    *        \c Recipe::topUpPreFermentation_l.  Not set means there isn't any.
    */
   Q_PROPERTY(std::optional<double> expectedTopUpPreFermentation_l READ expectedTopUpPreFermentation_l WRITE setExpectedTopUpPreFermentation_l)
   /**
    * \brief Actual volume of water added after the boil and before fermentation.  Not set means not recorded.  This
    *        might not have been planned, eg if the brewer adds water because the gravity is too high.
    */
   Q_PROPERTY(std::optional<double> measuredTopUpPreFermentation_l READ measuredTopUpPreFermentation_l WRITE setMeasuredTopUpPreFermentation_l)
   //! Expected (planned) volume of wort into fermentor (including any top-up water)
   Q_PROPERTY(double  expectedVolumeIntoFv_l   READ expectedVolumeIntoFv_l   WRITE setExpectedVolumeIntoFv_l)
   //! Actual (measured) volume of wort into fermentor (including any top-up water)
   Q_PROPERTY(double  measuredVolumeIntoFv_l   READ measuredVolumeIntoFv_l   WRITE setMeasuredVolumeIntoFv_l)
   /**
    * \brief Actual clarity of the wort when it was transferred to the fermenter, as assessed by eye.  (Cf
    *        \c Recipe::wortClarity, which is the expected clarity.)
    *
    *        NB: This is optional, so we need to access it via \c std::optional<int> rather than
    *            \c std::optional<Measurement::Qualitative::WortClarity>.
    */
   Q_PROPERTY(std::optional<int> measuredWortClarity READ measuredWortClarityAsInt WRITE setMeasuredWortClarityAsInt)
   // TBD: Do we need expectedPitchTemp_c ?
   //! Actual (measured) temperature of wort when yeast is pitched
   Q_PROPERTY(double  measuredPitchTemp_c             READ measuredPitchTemp_c             WRITE setMeasuredPitchTemp_c          )
   //! Expected (planned) final (post-fermentation) specific gravity
   Q_PROPERTY(double  expectedFinalGravity_sg         READ expectedFinalGravity_sg         WRITE setExpectedFinalGravity_sg      )
   //! Actual (measured) final (post-fermentation) specific gravity
   Q_PROPERTY(double  measuredFinalGravity_sg         READ measuredFinalGravity_sg         WRITE setMeasuredFinalGravity_sg      )
   // TBD: Do we need expectedFinalVolume_l ?
   /**
    * Actual (measured) final (post-fermentation) volume, ie what went into the keg or bottles.  Defaults to
    * \c Recipe::packagedVolume_l.
    */
   Q_PROPERTY(double  measuredFinalVolume_l           READ measuredFinalVolume_l           WRITE setMeasuredFinalVolume_l        )
   //! Expected alcohol by volume from the Recipe.  (This does not depend on any measurements.)
   Q_PROPERTY(double  expectedAlcoholByVolume_pct     READ expectedAlcoholByVolume_pct     WRITE setExpectedAlcoholByVolume_pct  )
   /**
    * \brief Forecast alcohol by volume, based on the measured OG and the attenuation the Recipe expects.  If OG has not
    *        been measured, this is the same as \c expectedAlcoholByVolume_pct.
    *
    *        We don't store this because it only depends on other properties of \c BrewLog.
    */
   Q_PROPERTY(double  forecastAlcoholByVolume_pct     READ forecastAlcoholByVolume_pct     STORED false                          )
   //! Actual alcohol by volume based on "original" and "final" gravity readings
   Q_PROPERTY(double  computedAlcoholByVolume_pct     READ computedAlcoholByVolume_pct     WRITE setComputedAlcoholByVolume_pct  )
   //! Expected attenuation from the Recipe
   Q_PROPERTY(double  expectedAttenuation_pct         READ expectedAttenuation_pct         WRITE setExpectedAttenuation_pct      )
   //! Actual attenuation based on gravity readings
   Q_PROPERTY(double  computedAttenuation_pct         READ computedAttenuation_pct         WRITE setComputedAttenuation_pct      )
   /**
    * Brewhouse efficiency expected from the Recipe -- see \c Recipe::brewhouseEfficiency_pct for the definition
    */
   Q_PROPERTY(double  expectedBrewhouseEfficiency_pct READ expectedBrewhouseEfficiency_pct WRITE setExpectedBrewhouseEfficiency_pct)
   /**
    * Actual brewhouse efficiency, based on gravity readings.  See \c Recipe::brewhouseEfficiency_pct for the
    * definition.
    *
    * 0.0 means either "not (yet) known" or "not meaningful" (see \c isBrewhouseEfficiencyMeaningful).
    */
   Q_PROPERTY(double  computedBrewhouseEfficiency_pct READ computedBrewhouseEfficiency_pct WRITE setComputedBrewhouseEfficiency_pct)
   /**
    * Actual "grain to kettle" efficiency (also often called mash efficiency), ie the percentage of the grain's
    * potential sugar that is in the kettle at the start of the boil.  This is the same as brewhouse efficiency (see
    * \c Recipe::brewhouseEfficiency_pct), except that it doesn't include what gets left behind in the kettle.  As with
    * brewhouse efficiency, extract, sugar, etc are not included.
    *
    * We calculate and store this, but, to keep things simple for the user, we do \b not currently show it in the UI.
    * If we did, we would want to compare it with \c expectedGrainToKettleEfficiency_pct.
    *
    * As with \c computedBrewhouseEfficiency_pct, 0.0 means either "not (yet) known" or "not meaningful".
    */
   Q_PROPERTY(double  computedGrainToKettleEfficiency_pct READ computedGrainToKettleEfficiency_pct WRITE setComputedGrainToKettleEfficiency_pct)
   /**
    * Expected boil-off based on the equipment profile and the length of the boil
    */
   Q_PROPERTY(double  expectedBoilOff_l           READ expectedBoilOff_l           WRITE setExpectedBoilOff_l        )

   //============================================ "GETTER" MEMBER FUNCTIONS ============================================
   QDate   brewDate                     () const;
   QString brewDate_str                 () const;
   QString brewDate_short               () const;
   QDate   fermentDate                  () const;
   QString fermentDate_str              () const;
   QString fermentDate_short            () const;
   double  measuredPreBoilGravity_sg    () const;
   double  computedAlcoholByVolume_pct  () const;
   double  computedAttenuation_pct      () const;
   double  measuredPreBoilVolume_l      () const;
   double  computedGrainToKettleEfficiency_pct() const;
   double  computedBrewhouseEfficiency_pct() const;
   double  measuredStrikeTemp_c         () const;
   double  measuredMashFinalTemp_c      () const;
   double  measuredOriginalGravity_sg   () const;
   double  measuredPostBoilVolume_l     () const;
   double  measuredVolumeIntoFv_l() const;
   std::optional<Measurement::Qualitative::WortClarity> measuredWortClarity     () const;
   std::optional<int>                                   measuredWortClarityAsInt() const;
   double  measuredPitchTemp_c          () const;
   double  measuredFinalGravity_sg      () const;
   double  measuredFinalVolume_l        () const;
   double  expectedBoilOff_l            () const;
   QString notes                        () const;
   double  expectedPreBoilGravity_sg    () const;
   double  expectedPreBoilVolume_l      () const;
   double  expectedStrikeTemp_c         () const;
   double  expectedMashFinalTemp_c      () const;
   double  expectedOriginalGravity_sg   () const;
   double  forecastAlcoholByVolume_pct  () const;
   double  forecastOriginalGravity_sg   () const;
   double  expectedVolumeIntoFv_l() const;
   double  expectedFinalGravity_sg      () const;
   double  expectedBrewhouseEfficiency_pct() const;
   double  expectedAlcoholByVolume_pct  () const;
   double  expectedAttenuation_pct      () const;
   std::optional<double> expectedTopUpPreBoil_l        () const;
   std::optional<double> measuredTopUpPreBoil_l        () const;
   std::optional<double> expectedTopUpPreFermentation_l() const;
   std::optional<double> measuredTopUpPreFermentation_l() const;

   /**
    * \brief The "grain to kettle" efficiency that corresponds to \c expectedBrewhouseEfficiency_pct.  It's higher than
    *        the latter because some of what's in the kettle is not going to make it into the fermenter.  We don't store
    *        this, or have a property for it, as it's just a point of comparison for
    *        \c computedGrainToKettleEfficiency_pct.
    */
   double  expectedGrainToKettleEfficiency_pct() const;

   /**
    * \brief Returns \c false if this is a brew where it doesn't make sense to calculate brewhouse efficiency (or grain
    *        to kettle efficiency) -- see \c Recipe::isPredominantlyExtract
    */
   bool isBrewhouseEfficiencyMeaningful() const;

   /**
    * \brief What we show the user when \c isBrewhouseEfficiencyMeaningful returns \c false
    */
   static QString explanationOfNoBrewhouseEfficiency();

   //============================================ "SETTER" MEMBER FUNCTIONS ============================================
   void setComputedAlcoholByVolume_pct  (double var);
   void setComputedAttenuation_pct      (double var);
   void setBrewDate                     (QDate   const & var = QDate::currentDate());
   void setFermentDate                  (QDate   const & var);
   void setNotes                        (QString const & var);
   void setMeasuredPreBoilGravity_sg    (double var);
   void setMeasuredPreBoilVolume_l      (double var);
   void setComputedBrewhouseEfficiency_pct(double var);
   void setComputedGrainToKettleEfficiency_pct(double var);
   void setMeasuredStrikeTemp_c         (double var);
   void setMeasuredMashFinalTemp_c      (double var);
   void setMeasuredOriginalGravity_sg   (double var);
   void setMeasuredPostBoilVolume_l     (double var);
   void setMeasuredVolumeIntoFv_l(double var);
   void setMeasuredWortClarity     (std::optional<Measurement::Qualitative::WortClarity> const val);
   void setMeasuredWortClarityAsInt(std::optional<int>                                   const val);
   void setMeasuredPitchTemp_c          (double var);
   void setMeasuredFinalGravity_sg      (double var);
   void setMeasuredFinalVolume_l        (double var);
   void setExpectedBoilOff_l            (double var);
   void setExpectedPreBoilGravity_sg    (double var);
   void setExpectedPreBoilVolume_l      (double var);
   void setExpectedStrikeTemp_c         (double var);
   void setExpectedMashFinalTemp_c      (double var);
   void setExpectedOriginalGravity_sg   (double var);
   void setForecastOriginalGravity_sg   (double var);
   void setExpectedVolumeIntoFv_l(double var);
   void setExpectedFinalGravity_sg      (double var);
   void setExpectedBrewhouseEfficiency_pct(double var);
   void setExpectedAlcoholByVolume_pct  (double var);
   void setExpectedAttenuation_pct      (double var);
   void setExpectedTopUpPreBoil_l        (std::optional<double> const val);
   void setMeasuredTopUpPreBoil_l        (std::optional<double> const val);
   void setExpectedTopUpPreFermentation_l(std::optional<double> const val);
   void setMeasuredTopUpPreFermentation_l(std::optional<double> const val);

   // Metasetter
   void populateNote(Recipe * recipe);
   void setLoading(bool flag);

   // Calculations
   double calculateGrainToKettleEfficiency_pct();
   double calculateBrewhouseEfficiency_pct();
   /**
    * \brief For every \c BrewLog, calculate \c computedGrainToKettleEfficiency_pct and
    *        \c computedBrewhouseEfficiency_pct if there isn't a value for them.  This needs to be called once everything
    *        has been read in from the
    *        database, because \c migrate_to_25 (in \c DatabaseSchemaHelper.cpp) removes values that were wrongly
    *        calculated by earlier versions of the software, but can't work out the right ones as it doesn't have access
    *        to \c Recipe objects.
    */
   static void calculateMissingEfficiencies();
   /**
    * \brief Set \c expectedAlcoholByVolume_pct, from the expected OG and FG, for every \c BrewLog that does not have a
    *        value for it.  As with \c calculateMissingEfficiencies, this is needed because \c migrate_to_25
    *        removes values that might have been overwritten by earlier versions of the software.
    */
   static void calculateMissingExpectedAbvs();
   /**
    * \brief Set \c forecastOriginalGravity_sg for every \c BrewLog that does not have a value for it but does have the
    *        measurements we need to work it out.  As with \c calculateMissingEfficiencies, this is needed because
    *        \c migrate_to_25 removes values that were wrongly calculated by earlier versions of the software.
    */
   static void calculateMissingForecastOgs();
   double calculateOg();
   /**
    * Actual ABV after we have measured measuredOriginalGravity_sg/measuredFinalGravity_sg.
    *
    * NB: If the user enters an FG that is larger than OG, this will return NaN
    */
   double calculateActualABV_pct();

   //! Actual computedAttenuation_pct, based on measured measuredOriginalGravity_sg/measuredFinalGravity_sg
   double calculateAttenuation_pct();

   //! Needed by \c TreeModelBase
   static QList<std::shared_ptr<BrewLog>> ownedBy(Recipe const & recipe);

signals:
   void brewDateChanged(QDate const &);

protected:
   virtual bool compareWith(NamedEntity const & other, QList<BtStringConst const *> * propertiesThatDiffer) const override;
   virtual ObjectStore & getObjectStoreTypedInstance() const override;

private:

   bool loading;

   QDate   m_brewDate                     ;
   QDate   m_fermentDate                  ;
   QString m_notes                         = "";
   double  m_measuredPreBoilGravity_sg     = 0.0;
   double  m_computedAlcoholByVolume_pct   = 0.0;
   double  m_computedGrainToKettleEfficiency_pct = 0.0;
   double  m_computedBrewhouseEfficiency_pct = 0.0;
   double  m_measuredPreBoilVolume_l       = 0.0;
   double  m_measuredStrikeTemp_c          = 0.0;
   double  m_measuredMashFinalTemp_c       = 0.0;
   double  m_measuredOriginalGravity_sg    = 0.0;
   double  m_measuredPostBoilVolume_l      = 0.0;
   double  m_measuredVolumeIntoFv_l = 0.0;
   double  m_measuredPitchTemp_c           = 0.0;
   double  m_measuredFinalGravity_sg       = 0.0;
   double  m_computedAttenuation_pct       = 0.0;
   double  m_measuredFinalVolume_l         = 0.0;
   double  m_expectedBoilOff_l             = 0.0;
   double  m_expectedPreBoilGravity_sg     = 0.0;
   double  m_expectedPreBoilVolume_l       = 0.0;
   double  m_expectedStrikeTemp_c          = 0.0;
   double  m_expectedMashFinalTemp_c       = 0.0;
   double  m_expectedOriginalGravity_sg    = 0.0;
   double  m_forecastOriginalGravity_sg    = 0.0;
   double  m_expectedVolumeIntoFv_l = 0.0;
   double  m_expectedFinalGravity_sg       = 0.0;
   double  m_expectedBrewhouseEfficiency_pct = 0.0;
   double  m_expectedAlcoholByVolume_pct   = 0.0;
   double  m_expectedAttenuation_pct       = 0.0;
   std::optional<Measurement::Qualitative::WortClarity> m_measuredWortClarity = std::nullopt;
   std::optional<double> m_expectedTopUpPreBoil_l         = std::nullopt;
   std::optional<double> m_measuredTopUpPreBoil_l         = std::nullopt;
   std::optional<double> m_expectedTopUpPreFermentation_l = std::nullopt;
   std::optional<double> m_measuredTopUpPreFermentation_l = std::nullopt;
};

BT_DECLARE_METATYPES(BrewLog)

#endif