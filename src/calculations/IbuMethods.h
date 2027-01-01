/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * calculations/IbuMethods.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Daniel Pettersson <pettson81@gmail.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Rodrigo F Andreoli <rodrigoandriollo@gmail.com>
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
#ifndef CALCULATIONS_IBUMETHODS_H
#define CALCULATIONS_IBUMETHODS_H
#pragma once

#include <optional>
#include <vector>

#include <QList>
#include <QString>

#include "measurement/Qualitative.h"
#include "measurement/Unit.h"
#include "model/Boil.h"
#include "model/Fermentation.h"
#include "model/Ibu.h"
#include "model/Yeast.h"
#include "utils/BtStringConst.h"
#include "utils/EnumStringMapping.h"

class QString;

//======================================================================================================================
//========================================== Start of property name constants ==========================================
// See comment in model/NamedEntity.h
//
// Of course, since IbuMethods is a namespace rather than a class, it doesn't have properties in the same way that the
// model classes (Hop, Recipe, etc) do.  However, it useful in certain places (eg combo box set-up) to treat it as a
// sort of singleton class.  Hence the property names here.
//
#define AddPropertyName(property) namespace PropertyNames::IbuMethods { inline BtStringConst const property{#property}; }
AddPropertyName(formula)
#undef AddPropertyName
//=========================================== End of property name constants ===========================================
//======================================================================================================================

/*!
 * \namespace IbuMethods
 *
 * \brief Make IBU calculations.
 */
namespace IbuMethods {
   QString localisedName_formula();

   /*!
    * \brief Mapping between \c Ibu::Formula and string values suitable for serialisation in
    *        \c PersistentSettings, etc.
    *
    *        This can also be used to obtain the number of values of \c Type, albeit at run-time rather than
    *        compile-time.  (One day, C++ will have reflection and we won't need to do things this way.)
    */
   extern EnumStringMapping const formulaStringMapping;

   /**
    * \brief Same as \c formulaStringMapping but with use of upper case letters (eg "Tinseth" rather than "tinseth",
    *        "mIBU" rather than "mibu").
    *
    */
   extern EnumStringMapping const formulaStringMappingUc;

   /**
    * \brief How much of the IBUs from an equivalent 60-minute boil addition we get from mash hops, eg 0.1 for 10%.  This
    *        is set by the user in the Options dialog.
    */
   double getMashHopAdjustment();

   //! \brief Same as \c getMashHopAdjustment but for first wort hops, eg 1.1 for 110%
   double getFirstWortHopAdjustment();

   /*!
    * \brief Localised names of \c Ibu::Formula values suitable for displaying to the end user
    */
   extern EnumDisplayNameMapping const formulaDisplayNames;

   extern Ibu::Formula formula;

   extern TypeLookup const typeLookup;

   /**
    * \brief Read in from persistent settings
    */
   void loadFormula();

   /**
    * \brief Write out to persistent settings
    */
   void saveFormula();

   /**
    * \brief Return the localised bitterness formula's name
    */
   QString localisedFormulaName();

   /**
    * \brief The forms of hops that the IBU formulae distinguish between.  This is deliberately simpler than
    *        \c Hop::Form (so we don't need to depend on the model here), and the caller does the mapping.
    *
    *         - \c Whole covers whole cones, including wet (fresh) hops
    *         - \c Plug is whole cones compressed into plugs
    *         - \c Pellet is standard (eg T-90) pellets
    *         - \c Powder is lupulin powder / concentrated pellets (eg Cryo)
    *         - \c Extract is CO₂ or similar extract
    */
   enum class HopForm {
      Whole  ,
      Plug   ,
      Pellet ,
      Powder ,
      Extract,
   };

   /**
    * \brief Parameters for the various IBU calculation formulae
    *
    * \param AArating decimal alpha-acid rating of the hops added in [0,1] (0.04 means 4% AA for example)
    * \param hops_grams - mass of hops in grams
    * \param postBoilVolume_liters - In some explanations, the phrase “finished volume of beer” is used, implying
    *        “volume into fermentor” ie after both boil-off _and_ any trub & chiller loss. However, the comments at
    *        https://alchemyoverlord.wordpress.com/2015/05/12/a-modified-ibu-measurement-especially-for-late-hopping/
    *        say that Tinseth himself confirmed "Post boil volume is correct" because "We are concerned with the mg/L
    *        and any portions of a liter lost post boil doesn’t affect the calculation".
    * \param wortGravity_sg - (Used in Tinseth, Rager, Noonan, Daniels, Mosher and mIBU)  Average specific gravity of
    *                         the wort while the hops are in the boil -- ie from when they are added until flameout.
    *                         For post-boil additions, the gravity at flameout.
    * \param flameoutWortGravity_sg - (Only used in mIBU)  Specific gravity of the wort at flameout, for isomerization
    *                                 after flameout.  If not set, we use \c wortGravity_sg.
    * \param timeInBoil_minutes - minutes that the hops are in the boil: usually measured from the point at which hops
    *                             are added until flameout
    *
    * \param coolTime_minutes - How long, after flameout (or, for post-boil additions, after the hops are added) the
    *        hops are in hot wort.  Only used by formulae that model post-boil isomerization (mIbu and SMPH).
    *        \c std::nullopt means the caller doesn't know, and it is up to each formula to decide what to assume.
    *        (Per https://alchemyoverlord.wordpress.com/2015/05/12/a-modified-ibu-measurement-especially-for-late-hopping/
    *        if we quickly cool the wort at flameout, then the cool time is zero and the mIbu method gives the same
    *        results as the original Tinseth formula, so this is what mIbu assumes when the cool time is not known.)
    *        If \c postBoilTemperatureProfile is set, this will typically be the time to the end of that profile, but
    *        it does not have to be.  Beyond the end of the profile, we assume natural cooling.
    * \param kettleInternalDiameter_cm - (Only used in mIbu)  This is the interior diameter of the kettle at the surface
    *                                    of the wort, and is used to calculate the surface area of wort exposed to air.
    * \param kettleOpeningDiameter_cm - (Only used in mIbu)  This is the interior diameter of the opening in the kettle
    *                                   through which steam can escape, and is used to calculate the surface area of
    *                                   that same opening.
    * \param postBoilDelay_minutes - (Only used in mIbu)  For hops added after flameout (eg whirlpool or hop stand
    *                                additions), how many minutes after flameout they are added.  In this case,
    *                                \c timeInBoil_minutes should be 0 and \c coolTime_minutes should be the time from
    *                                when the hops are added until forced cooling.  The delay matters because the wort
    *                                will already have cooled somewhat by the time the hops are added.
    * \param postBoilAddition - \c true if the hops are added after flameout (eg whirlpool or hop stand additions).
    *                           Formulae that do not model post-boil isomerization give no IBUs for such additions.
    *                           (Note that this is not the same as \c timeInBoil_minutes being 0 -- eg Rager's formula
    *                           gives some IBUs for a hop added right at the end of the boil.)
    * \param dryHop - \c true for a dry hop (a fermentation or packaging addition).  Only used in Burch.  This is not the
    *                 same as \c postBoilAddition, which is for hops added to hot wort.
    * \param postBoilTemperatureProfile - (Only used in mIbu and SMPH)  Wort temperature profile after flameout -- see
    *                                     \c Boil::PostBoil::TemperatureSegment.  If empty, we assume natural cooling from
    *                                     flameout, per Hosom's model.
    *
    * The remaining parameters are optional, and are used only by some formulae.  Where a formula needs one that isn't
    * set, it falls back to a documented default.
    *
    * \param hopForm - Used by Garetz (pellet factor), Daniels and Mosher (separate utilization tables for pellets) and
    *                  SMPH (pellets produce about twice as many oxidized alpha acids during the boil as cones).  For
    *                  all other formulae, we apply Brewken's long-standing generic adjustment (+10% for pellets, +2%
    *                  for plugs).  If not set, we assume whole hops.
    * \param betaAcidRating - (Only used in SMPH)  Decimal beta-acid rating of the hops in [0,1].  If not set, we ignore
    *                         oxidized beta acids.  (In SMPH, oxidized beta acids only come from the beta acids lost
    *                         during storage, so they are zero for well-preserved hops, which is what we currently
    *                         assume -- see comments in IbuMethods.cpp.)
    * \param sixMonthAlphaLoss - (Only used in SMPH)  Decimal proportion of alpha acids lost after six months' storage at
    *                            room temperature (aka "Hop Stability Index" in BeerXML), from which we get the Garetz
    *                            hop decay rate constant.  If not set, we use 0.32, which Hosom's calculator uses as the
    *                            average over many varieties.
    * \param polyphenolRating - (Only used in SMPH)  Decimal polyphenol content of the hops in [0,1].  If not set, we
    *                           use Hosom's suggested 0.04.
    * \param undilutedOg_sg - (Used in Garetz and SMPH)  What the original gravity would be if no water were added after
    *                         the boil.  This is the same as original gravity, except when there is a partial boil (see
    *                         \c dilutionAfterBoil).  If not set, we use \c wortGravity_sg.
    * \param dilutionAfterBoil - (Used in SMPH and, via \c garetzHoppingRateFactor, in Garetz and Daniels)  How many times
    *                            bigger the volume of the wort is after water is added to it in the fermenter than before.
    *                            1.0 (the default) means no water is added.  2.0 would be, eg, 10 L wort topped up with
    *                            10 L water.  (The other formulae don't need this because they work directly from the
    *                            volume of wort in the fermenter, ie \c postBoilVolume_liters.)
    * \param preBoilVolume_liters - (Only used in Garetz)  Volume at the start of the boil, used for the "concentration
    *                               factor".  If not set, we assume no concentration during the boil.
    * \param kettleVolumeAtFlameout_liters - (Used in Garetz, mIBU and SMPH)  Wort volume in the kettle at the end of
    *                                        the boil.  (In mIBU and SMPH, this is used for the rate of natural cooling
    *                                        after flameout.)  If not set, we use \c postBoilVolume_liters.
    * \param kettleDissolvedAlphaAcids_ppm - (Only used in SMPH)  Concentration of dissolved (and not yet isomerized)
    *                                        alpha acids already in the kettle, from earlier additions, immediately
    *                                        before these hops are added.  This is used for SMPH's alpha-acid solubility
    *                                        limit, and the caller can get it from
    *                                        \c smphDissolvedAlphaAcidsBeforeAdditions_ppm.  If not set, we assume
    *                                        there are none (ie this is the only kettle addition).
    * \param kettleVolumeAtAddition_liters - (Only used in SMPH)  Wort volume in the kettle at the time these hops are
    *                                        added, used for SMPH's alpha-acid solubility limit.  If not set, we use
    *                                        \c kettleVolumeAtFlameout_liters.
    * \param hoppingRateFactor - (Used in Garetz and Daniels)  The Garetz "hopping rate factor", which depends on the
    *                            total IBUs of the recipe -- see \c garetzHoppingRateFactor.  The caller is responsible
    *                            for working this out (because it depends on all the hop additions in the recipe).
    * \param postBoilPh - (Only used in SMPH)  pH of the wort at the end of the boil.  If not set, we use 5.75, the
    *                     value at which SMPH's pH loss factors are 1.0 (and at which it assumes there has been no pH
    *                     adjustment, which matters for malt polyphenols -- see \c recipeLevelIbus).
    * \param yeastFlocculation - (Only used in SMPH)  If not set, we assume medium.
    * \param wortClarity - (Only used in SMPH)  Clarity of the wort going into the fermenter.  If not set, we assume
    *                      average.
    * \param krausenHandling - (Only used in SMPH)  What happens to the krausen during fermentation.  If not set, we
    *                          assume medium deposits on the fermenter walls.
    * \param boilingPoint_c - (Only used in SMPH)  The temperature at which the wort boils, which is lower at altitude
    *                         (see \c PhysicalConstants::boilingPointOfWater_c).  This matters because SMPH models
    *                         isomerization of alpha acids (via Malowicki's temperature-dependent rate constants),
    *                         whereas the other formulae are based on measurements made at (or near) sea level.  If
    *                         not set, we use 100°C.
    */
   struct IbuCalculationParms {
      double AArating;
      double hops_grams;
      double postBoilVolume_liters;
      double wortGravity_sg;
      std::optional<double> flameoutWortGravity_sg    = std::nullopt;
      double timeInBoil_minutes;   // Seems unlikely in reality that there would be fractions of a minute
      std::optional<double> coolTime_minutes          = std::nullopt;
      std::optional<double> kettleInternalDiameter_cm = std::nullopt;
      std::optional<double> kettleOpeningDiameter_cm  = std::nullopt;
      double                postBoilDelay_minutes     = 0.0;
      bool                  postBoilAddition          = false;
      bool                  dryHop                    = false;
      std::vector<Boil::PostBoil::TemperatureSegment> postBoilTemperatureProfile = {};
      std::optional<HopForm>           hopForm                       = std::nullopt;
      std::optional<double>            betaAcidRating                = std::nullopt;
      std::optional<double>            sixMonthAlphaLoss             = std::nullopt;
      std::optional<double>            polyphenolRating              = std::nullopt;
      std::optional<double>            undilutedOg_sg                = std::nullopt;
      double                           dilutionAfterBoil             = 1.0;
      std::optional<double>            preBoilVolume_liters          = std::nullopt;
      std::optional<double>            kettleVolumeAtFlameout_liters = std::nullopt;
      std::optional<double>            kettleDissolvedAlphaAcids_ppm = std::nullopt;
      std::optional<double>            kettleVolumeAtAddition_liters = std::nullopt;
      double                           hoppingRateFactor             = 1.0;
      std::optional<double>            postBoilPh                    = std::nullopt;
      std::optional<Yeast::Flocculation> yeastFlocculation             = std::nullopt;
      std::optional<Measurement::Qualitative::WortClarity> wortClarity     = std::nullopt;
      std::optional<Fermentation::KrausenHandling>         krausenHandling = std::nullopt;
      std::optional<double>            boilingPoint_c                = std::nullopt;
   };

   /**
    * \return \c true if \c ibuFormula models isomerization after flameout (and therefore gives IBUs for whirlpool, hop
    *         stand etc additions), \c false otherwise.
    */
   bool modelsPostBoilIsomerization(Ibu::Formula const ibuFormula);

   /**
    * \return \c true if \c ibuFormula uses the Garetz hopping rate factor, in which case the caller needs to supply
    *         \c IbuCalculationParms::hoppingRateFactor -- see \c garetzHoppingRateFactor.
    */
   bool usesHoppingRateFactor(Ibu::Formula const ibuFormula);

   /**
    * \return \c true if \c ibuFormula takes account of hop form itself, \c false if we apply Brewken's generic
    *         adjustment for pellets and plugs (see \c IbuCalculationParms::hopForm).
    */
   bool handlesHopForm(Ibu::Formula const ibuFormula);

   /**
    * \return \c true if \c ibuFormula gives IBUs for dry hops (ie hops added at the fermentation or packaging stage).
    */
   bool modelsDryHopBitterness(Ibu::Formula const ibuFormula);

   /**
    * \return \c true if \c ibuFormula takes account of wort pH (\c IbuCalculationParms::postBoilPh), \c false if it
    *         implicitly assumes the pH of ordinary wort.
    */
   bool modelsPh(Ibu::Formula const ibuFormula);

   /**
    * \brief An input to an IBU calculation that is outside the range a formula was designed for, so that the result is
    *        less reliable than usual.  We only report problems where we know the range (and can say where it comes
    *        from), so the absence of a problem means "no known problem" rather than "within range".
    */
   struct RangeProblem {
      enum class Kind {
         //! Outside the range of the data the formula (or the relevant part of it) was fitted to, so the result is an
         //  extrapolation
         OutsideData,
         //! The formula doesn't take account of this input at all, so implicitly assumes a typical value, but the
         //  value is well outside the typical range
         NotModelled,
      };

      Kind         kind;
      Ibu::Formula formula;
      //! Name of the input (untranslated -- see \c description)
      char const * input;
      double       value;
      double       min;
      double       max;
      //! For displaying \c value, \c min and \c max in the user's preferred units.  \c nullptr if unitless (eg pH).
      Measurement::Unit const * unit;
      //! Where the range comes from (untranslated, as it's a citation)
      char const * source;

      /**
       * Not defaulted, as we want fuzzy comparison of the \c double members, so that rounding errors don't make us
       * report the same problem twice.  NB: Needs to be updated if members are added to the struct.
       */
      bool operator==(RangeProblem const & other) const;

      //! \return One or two sentences, translated, saying what the problem is and where the range comes from
      [[nodiscard]] QString description() const;
   };

   /**
    * \brief Check the inputs for one hop addition against the ranges known for the current formula
    *        (\c IbuMethods::formula)
    *
    * \return The problems found, if any
    */
   [[nodiscard]] QList<RangeProblem> checkInputRanges(IbuCalculationParms const & parms);

   /**
    * \brief A table of utilization (or of a correction factor) by boil time and, optionally, wort gravity, as used by
    *        the formulae that come as published tables rather than equations (Garetz, Daniels, etc).
    *
    *        Each axis says how to look up values between its keys:
    *          - \c StepLowerBound: each key is the (inclusive) lower bound of its band, ie key[i] <= x < key[i+1].  Eg
    *            Daniels' "0-9 minutes", "10-19 minutes", etc are keys 0, 10, ...
    *          - \c StepUpperBound: each key is the (inclusive) upper bound of its band, ie key[i-1] < x <= key[i].  Eg
    *            Garetz's "up to 10 minutes", "over 10 and up to 15 minutes", etc are keys 10, 15, ...
    *          - \c Linear: linear interpolation between keys.
    *
    *        Outside the keys, we always clamp to the nearest key's value.  (So, eg, a boil longer than the last entry
    *        gets the last entry's utilization.)
    */
   class UtilizationTable {
   public:
      enum class Lookup {
         StepLowerBound,
         StepUpperBound,
         Linear        ,
      };

      struct Axis {
         Lookup              lookup;
         //! Must be in strictly increasing order
         std::vector<double> keys;
      };

      /**
       * \brief Table that depends only on boil time
       *
       * \param timeAxis
       * \param values One per key of \c timeAxis
       */
      UtilizationTable(Axis timeAxis, std::vector<double> values);

      /**
       * \brief Table that depends on boil time and wort gravity
       *
       * \param timeAxis
       * \param gravityAxis
       * \param values One row per key of \c timeAxis, each with one value per key of \c gravityAxis
       */
      UtilizationTable(Axis timeAxis, Axis gravityAxis, std::vector<std::vector<double>> values);

      /**
       * \param time_minutes
       * \param gravity_sg Ignored for a table that only depends on boil time
       */
      [[nodiscard]] double lookUp(double const time_minutes, double const gravity_sg = 1.0) const;

   private:
      Axis                             m_timeAxis;
      std::optional<Axis>              m_gravityAxis;
      std::vector<std::vector<double>> m_values;
   };

   /**
    * \brief The Garetz "hopping rate factor", HF = 1 + (CF × IBU / 260), where CF is the concentration factor (final
    *        volume / pre-boil volume) and IBU is the total ("desired") IBUs of the recipe.  Because the total IBUs
    *        themselves depend on HF (since every hop addition is divided by it), we solve for HF directly: if U is the
    *        total IBUs \b before dividing by HF, then IBU = U / HF, so HF satisfies HF² - HF - (CF × U / 260) = 0.  (This
    *        is the same as the "simplified" form of the hopping rate factor described by Michael Hall.)
    *
    * \param totalIbusBeforeHoppingRateFactor Sum of the IBUs of all hop additions, calculated with a hopping rate
    *                                         factor of 1.0
    * \param concentrationFactor Final volume (including any water added after the boil) divided by pre-boil volume
    */
   double garetzHoppingRateFactor(double const totalIbusBeforeHoppingRateFactor, double const concentrationFactor);

   /**
    * \brief Some formulae give some IBUs that do not come from any particular hop addition.  (Currently, this is only
    *        SMPH, which includes the contribution of malt polyphenols.)
    *
    * \param originalGravity_sg
    * \param postBoilPh - (Only used in SMPH)  As \c IbuCalculationParms::postBoilPh.  Malt-derived IBUs increase as the
    *                     pH is lowered from 5.75 (which SMPH takes to be the pH before any adjustment).
    */
   double recipeLevelIbus(double const originalGravity_sg, std::optional<double> const postBoilPh = std::nullopt);

   /**
    * \brief Estimate the post-boil pH from the pre-boil pH, as SMPH does when the user only knows the pre-boil pH.
    *        Per [Calculator] (\c compute_postBoil_pH in ibu_SMPH.js), this assumes the pH drops by 0.1 per hour of
    *        boiling.  (Hosom notes there that a fit to his data "doesn't generalize as well", so he uses this simpler
    *        rule.)
    *
    * \param preBoilPh
    * \param boilTime_mins
    */
   double smphPostBoilPh(double const preBoilPh, double const boilTime_mins);

   /**
    * \brief A kettle (ie boil, including first wort) hop addition, as far as SMPH's alpha-acid solubility limit is
    *        concerned -- see \c smphDissolvedAlphaAcidsBeforeAdditions_ppm.
    */
   struct KettleAlphaAcidAddition {
      //! How many minutes before flameout the hops are added (negative for post-boil additions)
      double minutesBeforeFlameout;
      //! Mass of alpha acids added
      double alphaAcids_mg;
      //! Volume of wort in the kettle when the hops are added
      double kettleVolume_liters;
   };

   /**
    * \brief For SMPH's alpha-acid solubility limit, work out, for each of the kettle hop additions in a recipe, the
    *        concentration of dissolved alpha acids already in the kettle immediately before it is added (to pass in
    *        \c IbuCalculationParms::kettleDissolvedAlphaAcids_ppm).
    *
    *        Per Hosom's calculator, we go through the additions in time order.  Each addition dissolves as much as the
    *        solubility limit allows on top of what is already dissolved, and, between additions, the dissolved alpha
    *        acids are depleted by isomerization (at a rate that depends on the wort temperature).  Additions made at
    *        the same time are taken in the order given.
    *
    * \param additions All the kettle hop additions in the recipe.  The order only matters for additions made at the
    *                  same time.
    * \param commonParms Used for the post-boil temperature profile, and kettle dimensions and volume for natural
    *                    cooling.
    *
    * \return Concentrations (ppm), in the same order as \c additions
    */
   std::vector<double> smphDissolvedAlphaAcidsBeforeAdditions_ppm(std::vector<KettleAlphaAcidAddition> const & additions,
                                                                  IbuCalculationParms const & commonParms);

   /**
    * \return IBUs according to selected algorithm, split between boil and post-boil.
    */
   Ibu::Breakdown getIbuBreakdown(IbuCalculationParms const & parms);

   /**
    * \return IBUs according to selected algorithm.
    */
   double getIbus(IbuCalculationParms const & parms);

   /**
    * \brief Wort temperature a given time after flameout.  Exposed mainly for unit testing.
    *
    * \param minutesSinceFlameout
    * \param profile See \c Boil::PostBoil::TemperatureSegment.  Beyond the end of the profile (including when the profile is
    *                empty), we assume natural cooling from whatever the temperature was at the end of the profile
    *                (or from boiling if the profile is empty).
    * \param naturalCoolingRate_perMinute The \c b parameter of Hosom's natural cooling curve -- see
    *                                     \c naturalCoolingRate.
    * \param boilingPoint_c The temperature at which the wort boils.  The wort cannot be hotter than this (so, eg, a
    *                       profile segment "at boiling" is at this temperature), and, at flameout, natural cooling
    *                       starts from it.  Per Hosom's calculator, below 100°C, the natural cooling curve is the same
    *                       shape, just shifted down by the difference.
    */
   double postBoilWortTemperature_c(double const minutesSinceFlameout,
                                    std::vector<Boil::PostBoil::TemperatureSegment> const & profile,
                                    double const naturalCoolingRate_perMinute,
                                    double const boilingPoint_c = 100.0);

   /**
    * \brief The \c b parameter of Hosom's natural cooling curve.  Exposed mainly for unit testing.
    */
   double naturalCoolingRate(double const postBoilVolume_liters,
                             double const kettleInternalDiameter_cm,
                             double const kettleOpeningDiameter_cm);

   /**
    * \brief Hosom's relative rate of alpha acid isomerization at a given temperature, compared with at boiling.
    *        Exposed mainly for unit testing.
    */
   double relativeUtilization(double const temp_c);
}

#endif