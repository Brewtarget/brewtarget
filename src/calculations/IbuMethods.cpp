/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * calculations/IbuMethods.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Daniel Pettersson <pettson81@gmail.com>
 *   • Mattias Måhl <mattias@kejsarsten.com>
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
#include "calculations/IbuMethods.h"

#include <algorithm>        // For std::max, std::min
#include <array>
#include <limits>
#include <numbers>          // For std::numbers::pi
#include <span>
#include <utility>          // For std::move
#include <vector>

#include <cmath>

#include <QCoreApplication>
#include <QDebug>
#include <QLocale>
#include <QObject>
#include <QString>
#include <qglobal.h> // For Q_ASSERT and Q_UNREACHABLE

#include "calculations/Algorithms.h"
#include "config/PersistentSettings.h"
#include "measurement/Measurement.h"
#include "measurement/PhysicalConstants.h"
#include "measurement/Unit.h"
#include "model/Fermentation.h"
#include "utils/FuzzyCompare.h"

namespace {
   //! Add this to a Celsius temperature to get Kelvin
   double constexpr kelvinOffset = -PhysicalConstants::absoluteZero;

   //
   // Constants in Tinseth's formula -- see comments in calculateDecimalAlphaAcidUtilization below
   //
   double constexpr tinseth_bignessScale     = 1.65;
   double constexpr tinseth_bignessBase      = 0.000125;
   //! Controls the shape of the utilization vs. time curve
   double constexpr tinseth_timeConstant     = 0.04;
   //! Controls the maximum utilization value
   double constexpr tinseth_maxUtilization   = 4.15;

   /**
    * \brief Tinseth's "bigness factor", which accounts for reduced utilization due to higher wort gravities
    *
    *           Bigness factor = 1.65 * 0.000125^(wort gravity - 1)
    */
   double tinsethBignessFactor(double const wortGravity_sg) {
      return tinseth_bignessScale * std::pow(tinseth_bignessBase, wortGravity_sg - 1.0);
   }

   double circleAreaFromRadius(double const radius) {
      return std::numbers::pi * radius * radius;
   }

   /**
    * \brief This intermediate calculation is used in Tinseth's formula and the mIBU formula
    *
    * \param wortGravity_sg
    * \param timeInBoil_minutes usually measured from the point at which hops are added until flameout
    */
   double calculateDecimalAlphaAcidUtilization(double const wortGravity_sg,
                                               double const timeInBoil_minutes) {
      //
      // TODO This is Tinseth's "Utilization Table" from which we could probably get a better value for
      //      decimalAlphaAcidUtilization via look-up and interpolation.
      //
      // Decimal Alpha Acid Utilization vs. Boil Time and Wort Original Gravity
      //
      // Boil  | Original Gravity
      // Time  |
      // (min) | 1.030  1.040  1.050  1.060  1.070  1.080  1.090  1.100  1.110  1.120  1.130
      // ------+ -----  -----  -----  -----  -----  -----  -----  -----  -----  -----  -----
      //    0  | 0.000  0.000  0.000  0.000  0.000  0.000  0.000  0.000  0.000  0.000  0.000
      //    3  | 0.034  0.031  0.029  0.026  0.024  0.022  0.020  0.018  0.017  0.015  0.014
      //    6  | 0.065  0.059  0.054  0.049  0.045  0.041  0.038  0.035  0.032  0.029  0.026
      //    9  | 0.092  0.084  0.077  0.070  0.064  0.059  0.054  0.049  0.045  0.041  0.037
      //   12  | 0.116  0.106  0.097  0.088  0.081  0.074  0.068  0.062  0.056  0.052  0.047
      //   15  | 0.137  0.125  0.114  0.105  0.096  0.087  0.080  0.073  0.067  0.061  0.056
      //   18  | 0.156  0.142  0.130  0.119  0.109  0.099  0.091  0.083  0.076  0.069  0.063
      //   21  | 0.173  0.158  0.144  0.132  0.120  0.110  0.101  0.092  0.084  0.077  0.070
      //   24  | 0.187  0.171  0.157  0.143  0.131  0.120  0.109  0.100  0.091  0.083  0.076
      //   27  | 0.201  0.183  0.168  0.153  0.140  0.128  0.117  0.107  0.098  0.089  0.082
      //   30  | 0.212  0.194  0.177  0.162  0.148  0.135  0.124  0.113  0.103  0.094  0.086
      //   33  | 0.223  0.203  0.186  0.170  0.155  0.142  0.130  0.119  0.108  0.099  0.091
      //   36  | 0.232  0.212  0.194  0.177  0.162  0.148  0.135  0.124  0.113  0.103  0.094
      //   39  | 0.240  0.219  0.200  0.183  0.167  0.153  0.140  0.128  0.117  0.107  0.098
      //   42  | 0.247  0.226  0.206  0.189  0.172  0.158  0.144  0.132  0.120  0.110  0.101
      //   45  | 0.253  0.232  0.212  0.194  0.177  0.162  0.148  0.135  0.123  0.113  0.103
      //   48  | 0.259  0.237  0.216  0.198  0.181  0.165  0.151  0.138  0.126  0.115  0.105
      //   51  | 0.264  0.241  0.221  0.202  0.184  0.169  0.154  0.141  0.129  0.118  0.108
      //   54  | 0.269  0.246  0.224  0.205  0.188  0.171  0.157  0.143  0.131  0.120  0.109
      //   57  | 0.273  0.249  0.228  0.208  0.190  0.174  0.159  0.145  0.133  0.121  0.111
      //   60  | 0.276  0.252  0.231  0.211  0.193  0.176  0.161  0.147  0.135  0.123  0.112
      //   70  | 0.285  0.261  0.238  0.218  0.199  0.182  0.166  0.152  0.139  0.127  0.116
      //   80  | 0.291  0.266  0.243  0.222  0.203  0.186  0.170  0.155  0.142  0.130  0.119
      //   90  | 0.295  0.270  0.247  0.226  0.206  0.188  0.172  0.157  0.144  0.132  0.120
      //  120  | 0.301  0.275  0.252  0.230  0.210  0.192  0.176  0.161  0.147  0.134  0.123
      //

      //
      // This is the short-cut way to get decimalAlphaAcidUtilization
      //
      double const boilTimeFactor = (1.0 - exp(-tinseth_timeConstant * timeInBoil_minutes)) / tinseth_maxUtilization;
      double const bignessFactor  = tinsethBignessFactor(wortGravity_sg);
      double const decimalAlphaAcidUtilization = bignessFactor * boilTimeFactor;
      qDebug() <<
         Q_FUNC_INFO << "boilTimeFactor:" << boilTimeFactor << "; bignessFactor:" << bignessFactor <<
         "; decimalAlphaAcidUtilization" << decimalAlphaAcidUtilization;
      return decimalAlphaAcidUtilization;
   }

   /*!
    * \brief Calculates the IBU by Tinseth's formula, as described at http://www.realbeer.com/hops/research.html
    */
   Ibu::Breakdown tinseth(IbuMethods::IbuCalculationParms const & parms) {
      //
      // Tinseth's formula only models isomerization during the boil
      //
      if (parms.postBoilAddition) {
         return {};
      }
      //
      // Tinseth's formula is:
      //
      //    IBUs = decimal alpha acid utilization * mg/l of added alpha acids
      //
      // where:
      //
      //    mg/l of added alpha acids = decimal AA rating * grams hops * 1000
      //                                -------------------------------------
      //                                  volume of finished beer in liters
      //
      // and either:
      //
      //    decimal alpha acid utilization comes from look-up table
      //
      // or:
      //
      //    decimal alpha acid utilization = Bigness factor * Boil Time factor
      //
      // where:
      //
      //    Bigness factor = 1.65 * 0.000125^(wort gravity - 1)
      //
      //       "The Bigness factor accounts for reduced utilization due to higher wort gravities.  Use an average
      //       gravity value for the entire boil to account for changes in the wort volume."
      //
      // and:
      //
      //    Boil Time factor = 1 - e^(-0.04 * time in mins)
      //                       ----------------------------
      //                                   4.15
      //
      // Tinseth comments:
      //       "The numbers 1.65 and 0.000125 are empirically derived to fit my data.  The number 0.04 controls the
      //    shape of the utilization vs. time curve.  The factor 4.15 controls the maximum utilization value--make it
      //    smaller if your kettle utilization is higher than mine.
      //       "I'd suggest fiddling with 4.15 if necessary to match your system; only play with the other three if you
      //    like to muck around. I make no guarantees if you do.
      //       "The really cool thing about these new equations is that they are easily customizable.  I believe the
      //    basic form is correct; by playing with the different factors, different brewers should be able to make them
      //    fit their breweries perfectly."
      //
      double const mgPerLiterOfAddedAlphaAcids = (parms.AArating * parms.hops_grams * 1000) / parms.postBoilVolume_liters;
      double const decimalAlphaAcidUtilization = calculateDecimalAlphaAcidUtilization(parms.wortGravity_sg,
                                                                                      parms.timeInBoil_minutes);
      double const result = decimalAlphaAcidUtilization * mgPerLiterOfAddedAlphaAcids;
      qDebug() <<
         Q_FUNC_INFO << "mgPerLiterOfAddedAlphaAcids: " << mgPerLiterOfAddedAlphaAcids <<
         "; decimalAlphaAcidUtilization" << decimalAlphaAcidUtilization << " = " << result;
      return {.boil_ibus = result};
   }

   Ibu::Breakdown rager(IbuMethods::IbuCalculationParms const & parms) {
      //
      // Rager's formula only models isomerization during the boil.  Note that, because of the shape of the tanh curve,
      // it gives a non-zero utilization (about 5%) at 0 minutes in the boil.  That's part of the formula for additions
      // at the end of the boil, but it would be wrong to apply it to hops added after flameout, as it would give the
      // same IBUs regardless of how long the hops steep or at what temperature.
      //
      if (parms.postBoilAddition) {
         return {};
      }
      double const utilization = (18.11 + 13.86 * tanh((parms.timeInBoil_minutes - 31.32) / 18.17)) / 100.0;

      double const gravityFactor = (parms.wortGravity_sg > 1.050) ? (parms.wortGravity_sg - 1.050)/0.2 : 0.0;

      return {
         .boil_ibus =
            (parms.hops_grams * utilization * parms.AArating * 1000) / (parms.postBoilVolume_liters * (1 + gravityFactor))
      };
   }

   /*!
    * \brief Calculates the IBU by Greg Noonan's formula
    */
   Ibu::Breakdown noonan(IbuMethods::IbuCalculationParms const & parms) {
      //
      // As with Rager, Noonan's formula gives non-zero IBUs at 0 minutes in the boil, but does not model post-boil
      // isomerization, so we don't want to apply it to hops added after flameout.
      //
      if (parms.postBoilAddition) {
         return {};
      }

      //
      // Noonan's method comes as tables in his book ("New Brewing Lager Beer", Brewers Publications, 1996).  We use the
      // values given by Michael L. Hall in "What's Your IBU?" (Zymurgy Special Edition, 1997), Table 1 (utilization by
      // boil time) and Table 2 (boil gravity correction factors).  Per Hall, the overall utilization is the boil time
      // utilization multiplied by the gravity correction.  (Hall notes that Noonan only gives his gravity correction
      // implicitly, in table form, so this is Hall's reading of Noonan's tables.)
      //
      // NB: We used to use a degree 7 polynomial fitted to the utilization table.  This went badly wrong between table
      //     points above 60 minutes -- eg giving nearly three times the IBUs for an 80 minute addition, and negative
      //     IBUs above about 92 minutes.
      //
      // Hall gives utilization every 2.5 minutes, up to 90 minutes.  (His values are themselves linear between Noonan's
      // points, so we interpolate linearly between them.)  Beyond 90 minutes, we assume no further increase.
      //
      static IbuMethods::UtilizationTable const utilizationTable{
         {IbuMethods::UtilizationTable::Lookup::Linear,
          { 0.0,  2.5,  5.0,  7.5, 10.0, 12.5, 15.0, 17.5, 20.0, 22.5, 25.0, 27.5, 30.0,
                 32.5, 35.0, 37.5, 40.0, 42.5, 45.0, 47.5, 50.0, 52.5, 55.0, 57.5, 60.0,
                 62.5, 65.0, 67.5, 70.0, 72.5, 75.0, 77.5, 80.0, 82.5, 85.0, 87.5, 90.0}},
          { 5.0,  5.0,  5.0,  5.8,  6.5,  7.2,  8.0,  9.2, 10.3, 11.5, 12.7, 13.8, 15.0,
                 16.1, 17.2, 18.2, 19.3, 20.4, 21.5, 22.6, 23.7, 24.8, 25.8, 26.9, 28.0,
                 28.2, 28.5, 28.8, 29.0, 29.2, 29.5, 29.8, 30.0, 30.2, 30.5, 30.8, 31.0}
      };

      //
      // Hall gives Noonan's gravity correction for 30 and 60 minute boils.  The keys are the upper bounds of each
      // gravity band -- eg 1.050 and below is 1.0, and above 1.050 up to 1.065 is 0.9333 (30 min) or 0.9286 (60 min).
      // Above 1.100 (the end of Hall's table) we use the last band.  For boil times between 30 and 60 minutes, we
      // interpolate linearly between the two columns; outside that, we use the nearer column.
      //
      static IbuMethods::UtilizationTable const gravityCorrectionTable{
         {IbuMethods::UtilizationTable::Lookup::Linear, {30.0, 60.0}},
         {IbuMethods::UtilizationTable::Lookup::StepUpperBound, {1.050 , 1.065 , 1.075 , 1.085 , 1.100 }},
         {
            {1.0000, 0.9333, 0.8667, 0.8667, 0.8000}, // 30 minutes
            {1.0000, 0.9286, 0.8571, 0.8214, 0.7500}, // 60 minutes
         }
      };

      double const utilization_pct   = utilizationTable.lookUp(parms.timeInBoil_minutes);
      double const gravityCorrection = gravityCorrectionTable.lookUp(parms.timeInBoil_minutes, parms.wortGravity_sg);
      double const result =
         (utilization_pct / 100.0) * gravityCorrection * parms.AArating * parms.hops_grams * 1000.0 /
         parms.postBoilVolume_liters;
      return {.boil_ibus = result};
   }

   /**
    * \brief For formulae (Rager, Daniels) that use Rager's boil gravity correction: 1 + (SG - 1.050) / 0.2 for gravities
    *        above 1.050, and 1 otherwise.  (Michael Hall writes this as a utilization factor Fbg = 1 / (1 + 5(SG -
    *        1.050)), which is the same thing.)
    */
   double ragerGravityCorrection(double const boilGravity_sg) {
      return (boilGravity_sg > 1.050) ? 1.0 + (boilGravity_sg - 1.050) / 0.2 : 1.0;
   }

   bool isPelletOrPowder(IbuMethods::IbuCalculationParms const & parms) {
      return parms.hopForm && (*parms.hopForm == IbuMethods::HopForm::Pellet ||
                               *parms.hopForm == IbuMethods::HopForm::Powder);
   }

   /*!
    * \brief Calculates the IBU by Mark Garetz's formula, from his book "Using Hops: The Complete Guide to Hops for the
    *        Craft Brewer" (HopTech, 1994), as summarised by Michael L. Hall in "What's Your IBU?" (Zymurgy Special
    *        Edition, 1997) and elsewhere.
    *
    *        IBU = (Utilization × AA × hop grams × 1000) / (Volume (l) × CA)
    *
    *        where the combined adjustment CA = GF × HF × TF and:
    *
    *         - the concentration factor CF = final volume / pre-boil volume
    *         - the boil gravity BG = (CF × (OG − 1)) + 1
    *         - the gravity factor GF = ((BG − 1.050) / 0.2) + 1 (for BG > 1.050; otherwise 1)
    *         - the hopping rate factor HF = (CF × total IBUs / 260) + 1 -- see \c IbuMethods::garetzHoppingRateFactor
    *         - the temperature (ie altitude) factor TF = (elevation in feet / 27,500) + 1.  We don't currently know the
    *           brewer's elevation, so we assume sea level, ie TF = 1.
    *
    *        Garetz also has a pellet factor of 1.10 for pellets boiled for up to 30 minutes.  (Hall gives it as for
    *        10-30 minutes, but the utilization is 0 for under 10 minutes anyway.)
    *
    *        Garetz's other optional factors (yeast, filtering, hop bags) are all nominally 1.0 and, per Hall, "you may
    *        omit any that don't seem necessary".  We do not currently have the information to set them, so we omit
    *        them.
    */
   Ibu::Breakdown garetz(IbuMethods::IbuCalculationParms const & parms) {
      // Garetz does not model post-boil isomerization
      if (parms.postBoilAddition) {
         return {};
      }

      //
      // Garetz's utilization table.  Note that there is no utilization below 10 minutes.  Values are as tabulated by
      // Michael Hall, who gives values to 90 minutes; we assume no further increase beyond that.
      //
      static IbuMethods::UtilizationTable const utilizationTable{
         {IbuMethods::UtilizationTable::Lookup::StepUpperBound,
          {10.0, 15.0, 20.0, 25.0, 30.0, 35.0, 40.0, 45.0, 50.0, 60.0, 70.0, 80.0, 90.0}},
          { 0.0,  2.0,  5.0,  8.0, 11.0, 14.0, 16.0, 18.0, 19.0, 20.0, 21.0, 22.0, 23.0}
      };
      double utilization_pct = utilizationTable.lookUp(parms.timeInBoil_minutes);
      if (isPelletOrPowder(parms) && parms.timeInBoil_minutes <= 30.0) {
         utilization_pct *= 1.10;
      }

      double const finalVolume_liters = parms.kettleVolumeAtFlameout_liters.value_or(parms.postBoilVolume_liters);
      double const concentrationFactor =
         (parms.preBoilVolume_liters && *parms.preBoilVolume_liters > 0.0) ?
         finalVolume_liters / *parms.preBoilVolume_liters : 1.0;
      //
      // For a partial boil (ie where water is added after the boil), Garetz would use a "final volume" that includes the
      // added water and the actual OG.  This is the same as, and we find it clearer to say, volume and gravity before the
      // water is added.
      //
      double const undilutedOg_sg = parms.undilutedOg_sg.value_or(parms.wortGravity_sg);
      double const boilGravity_sg = (concentrationFactor * (undilutedOg_sg - 1.0)) + 1.0;
      double const gravityFactor = ragerGravityCorrection(boilGravity_sg);
      double const temperatureFactor = 1.0;
      double const combinedAdjustments = gravityFactor * parms.hoppingRateFactor * temperatureFactor;

      double const result =
         (utilization_pct / 100.0) * parms.AArating * parms.hops_grams * 1000.0 /
         (parms.postBoilVolume_liters * combinedAdjustments);
      qDebug() <<
         Q_FUNC_INFO << "utilization_pct:" << utilization_pct << "; concentrationFactor:" << concentrationFactor <<
         "; boilGravity_sg:" << boilGravity_sg << "; gravityFactor:" << gravityFactor << "; hoppingRateFactor:" <<
         parms.hoppingRateFactor << " = " << result;
      return {.boil_ibus = result};
   }

   /*!
    * \brief Calculates the IBU by Ray Daniels' formula, from his book "Designing Great Beers" (Brewers Publications,
    *        1996), as summarised by Michael L. Hall in "What's Your IBU?" (Zymurgy Special Edition, 1997).
    *
    *        IBU = (Utilization × AA × hop grams × 1000) / (Volume (l) × C_gravity × HF)
    *
    *        Daniels' utilization is a step function of boil time, with separate tables for whole hops and pellets.  Per
    *        Hall, Daniels uses Rager's boil gravity correction (C_gravity) and Garetz's hopping rate factor (HF).
    *
    *        NOTE: The pellet value for 75+ minutes (34%) is from the book as best we know, but could not be checked
    *              against a second source.  It is consistent with the other pellet values being about 125% of the
    *              whole-hop ones (which also matches Daniels' recommendation to use a factor of 1 to 1.25 for pellets).
    */
   Ibu::Breakdown daniels(IbuMethods::IbuCalculationParms const & parms) {
      // Daniels does not model post-boil isomerization
      if (parms.postBoilAddition) {
         return {};
      }

      //
      // Here the time ranges are [lower bound, next lower bound), eg 0-9 minutes (inclusive) is 5% for whole hops, and
      // 10 minutes is in the next band.
      //
      static IbuMethods::UtilizationTable::Axis const timeAxis{
         IbuMethods::UtilizationTable::Lookup::StepLowerBound,
         {0.0, 10.0, 20.0, 30.0, 45.0, 60.0, 75.0}
      };
      static IbuMethods::UtilizationTable const pelletTable   {timeAxis, {6.0, 15.0, 19.0, 24.0, 27.0, 30.0, 34.0}};
      static IbuMethods::UtilizationTable const wholeHopTable {timeAxis, {5.0, 12.0, 15.0, 19.0, 22.0, 24.0, 27.0}};
      double const utilization_pct =
         (isPelletOrPowder(parms) ? pelletTable : wholeHopTable).lookUp(parms.timeInBoil_minutes);

      double const gravityCorrection = ragerGravityCorrection(parms.wortGravity_sg);
      double const result =
         (utilization_pct / 100.0) * parms.AArating * parms.hops_grams * 1000.0 /
         (parms.postBoilVolume_liters * gravityCorrection * parms.hoppingRateFactor);
      qDebug() <<
         Q_FUNC_INFO << "utilization_pct:" << utilization_pct << "; gravityCorrection:" << gravityCorrection <<
         "; hoppingRateFactor:" << parms.hoppingRateFactor << " = " << result;
      return {.boil_ibus = result};
   }

   /**
    * \brief Intermediate step used by mIBU formula: the additional decimal alpha acid utilization from isomerization
    *        after flameout.
    *
    *        Per Hosom, the instantaneous rate of utilization is the derivative of Tinseth's utilization curve (with
    *        respect to time since the hops were added), multiplied by a relative rate that depends on the wort
    *        temperature -- see \c IbuMethods::relativeUtilization.  We integrate this from flameout (or, for post-boil
    *        additions, from when the hops are added) for \c coolTime_minutes.  Per Hosom, after forced cooling, the
    *        contribution is zero.
    *
    *        Also per Hosom, the relative rate is taken to be 1.0 (ie as at boiling) for the first 5 minutes after the
    *        hops are added.  He describes this as an oversimplification to account for non-IAA components (which are
    *        less dependent on temperature), but better than ignoring them altogether.  This only affects hops added
    *        less than 5 minutes before flameout or after flameout.
    *
    * \param coolTime_minutes How long after flameout (or, for post-boil additions, after the hops are added) the hops
    *                         are in hot wort.
    */
   double computePostBoilUtilization(IbuMethods::IbuCalculationParms const & parms,
                                     double const coolTime_minutes) {
      if (coolTime_minutes <= 0.0) {
         return 0.0;
      }

      //
      // The rate of natural cooling depends on the volume of wort actually in the kettle, which is not necessarily the
      // same as postBoilVolume_liters (eg if there are losses between the kettle and the fermenter).  This is also what
      // we do for SMPH -- see Smph::naturalCoolingRate.
      //
      double const b = IbuMethods::naturalCoolingRate(
         parms.kettleVolumeAtFlameout_liters.value_or(parms.postBoilVolume_liters),
         parms.kettleInternalDiameter_cm.value_or(45.0),
         parms.kettleOpeningDiameter_cm .value_or(45.0)
      );

      //
      // The integrand is smooth (apart from the step at 5 minutes, and at segment boundaries), so the midpoint rule with
      // steps of 0.01 minutes is plenty accurate.  (We used to use steps of 0.001 minutes with the left-hand rule, which
      // was about 30,000 iterations per hop addition for a 30-minute cool time.)
      //
      // After flameout, what matters is the gravity of the wort at flameout, which can be higher than the average
      // gravity during the boil (because of evaporation and late fermentable additions).
      double const bignessFactor =
         tinsethBignessFactor(parms.flameoutWortGravity_sg.value_or(parms.wortGravity_sg));
      int    const numSteps      = std::max(1, static_cast<int>(std::ceil(coolTime_minutes / 0.01)));
      double const stepSize      = coolTime_minutes / numSteps;
      double decimalAlphaAcidUtilization = 0.0;
      for (int ii = 0; ii < numSteps; ++ii) {
         double const timeIntoCooling_minutes = (ii + 0.5) * stepSize;
         double const timeSinceAddition_minutes = parms.timeInBoil_minutes + timeIntoCooling_minutes;
         // Derivative of Tinseth's utilization with respect to time since the hops were added
         double const dU = bignessFactor * tinseth_timeConstant *
                           exp(-tinseth_timeConstant * timeSinceAddition_minutes) / tinseth_maxUtilization;
         double const relativeUtilization =
            (timeSinceAddition_minutes < 5.0) ? 1.0 : IbuMethods::relativeUtilization(
               IbuMethods::postBoilWortTemperature_c(parms.postBoilDelay_minutes + timeIntoCooling_minutes,
                                                     parms.postBoilTemperatureProfile,
                                                     b)
            );
         decimalAlphaAcidUtilization += dU * relativeUtilization * stepSize;
      }
      return decimalAlphaAcidUtilization;
   }

   /*!
    * \brief Calculates the IBU by the mIBU formula, developed by John-Paul Hosom, and described at
    *        https://alchemyoverlord.wordpress.com/2015/05/12/a-modified-ibu-measurement-especially-for-late-hopping/
    */
   Ibu::Breakdown mIbu(IbuMethods::IbuCalculationParms const & parms) {
      //
      // If we don't know how long the hops are in hot wort after flameout, we assume immediate forced cooling, in which
      // case, per Hosom, mIBU gives the same results as Tinseth.
      //
      double const coolTime_minutes = parms.coolTime_minutes.value_or(0.0);
      if (!parms.coolTime_minutes) {
         qDebug() << Q_FUNC_INFO << "Cool time not set, so assuming immediate forced cooling";
      } else if (coolTime_minutes > 0.0) {
         //
         // We supply fallback values below, but they likely won't be great.  (Kettle geometry only matters when we are
         // modelling natural cooling, but it's simplest to check here.)
         //
         if (!parms.kettleInternalDiameter_cm) { qInfo() << Q_FUNC_INFO << "kettleInternalDiameter_cm not set!"; }
         if (!parms.kettleOpeningDiameter_cm ) { qInfo() << Q_FUNC_INFO << "kettleOpeningDiameter_cm  not set!"; }
      }

      double const mgPerLiterOfAddedAlphaAcids =
         (parms.AArating * parms.hops_grams * 1000.0) / parms.postBoilVolume_liters;

      // For post-boil additions, the hops have spent no time in the boil
      double const boilUtilization =
         parms.postBoilAddition ? 0.0 : calculateDecimalAlphaAcidUtilization(parms.wortGravity_sg,
                                                                             parms.timeInBoil_minutes);
      double const postBoilUtilization = computePostBoilUtilization(parms, coolTime_minutes);

      qDebug() <<
         Q_FUNC_INFO << "boilUtilization:" << boilUtilization << "; postBoilUtilization:" << postBoilUtilization <<
         "; mgPerLiterOfAddedAlphaAcids:" << mgPerLiterOfAddedAlphaAcids;

      return {
         .boil_ibus     = boilUtilization     * mgPerLiterOfAddedAlphaAcids,
         .postBoil_ibus = postBoilUtilization * mgPerLiterOfAddedAlphaAcids,
      };
   }

   /**
    * \brief Constants and helper functions for the SMPH model.
    *
    *        The SMPH model was developed by John-Paul Hosom.  (Per Hosom, the name is "simply a sequence of four
    *        letters, not an acronym", although it acknowledges the work of Shellhammer, Malowicki and Peacock on which
    *        the model is built.)  It is described in "A Summary of Factors Affecting IBUs" (referred to below as
    *        [Summary]):
    *        https://jphosom.github.io/alchemyoverlord/blog/11-a-summary-of-factors-affecting-ibus/alchemyoverlord-blog-content11.html
    *        with an overview at
    *        https://jphosom.github.io/alchemyoverlord/blog/31-ibus-and-the-smph-model/alchemyoverlord-blog-content31.html
    *        Equation numbers below are those in [Summary].
    *
    *        However, the definitive reference is Hosom's own calculator, at
    *        https://jphosom.github.io/alchemyoverlord/ibu_SMPH.html, whose source is
    *        https://github.com/jphosom/alchemyoverlord/blob/master/js/ibu_SMPH.js (version 1.0.7 at the time of
    *        writing), referred to below as [Calculator].  This is the code that Hosom used to fit the model's parameters
    *        to measured IBUs (via https://github.com/jphosom/alchemyoverlord/blob/master/js/ibu_SMPH_search.js), and it
    *        has been updated since [Summary] was written.  Where the two differ, we follow [Calculator].  The main
    *        differences are:
    *
    *         - The pH loss factor for non-IAA (1.1785 × pH − 5.776) comes from the later blog post "The Effect of pH on
    *           Utilization and IBUs", and is only applied to oxidized alpha acids
    *         - Oxidized beta acids are a proportion (oBA_boilFactor) of the beta acids lost during storage, with no
    *           boil, gravity or pH loss factors (cf [40], [41] and [43])
    *         - Hop polyphenols do not have a flocculation loss factor (cf [49])
    *         - The gravity loss factor [26] uses an "effective steep time", which includes time in hot wort after
    *           flameout, weighted by the relative rate of isomerization at the wort temperature (as in mIBU)
    *         - When there are several kettle additions, the alpha-acid solubility limit ([24], [25]) is applied
    *           incrementally (see \c IbuMethods::smphDissolvedAlphaAcidsBeforeAdditions_ppm)
    *         - Malt polyphenol IBUs depend on the post-boil pH (cf [45]), relative to an unadjusted pH of 5.75
    *         - The conversion from concentrations to IBUs uses 50/69.68 rather than 5/7 (cf [4])
    *         - Post-boil isomerization stops once the wort drops below 50°C
    *         - Various constants have slightly different values, eg the age loss factor [28] uses a maximum age of 15
    *           rather than 16 weeks
    *
    *        In outline:
    *
    *          IBU = 50/69.68 × ([IAA]_beer + [oAA]_beer × scale_oAA + [oBA]_beer × scale_oBA + [PP_hops]_beer ×
    *                           scale_PPhops) + IBU_malt                                                      cf [46]
    *
    *        where IAA = isomerized alpha acids, oAA = oxidized alpha acids, oBA = oxidized beta acids, PP = polyphenols,
    *        all concentrations in ppm.  The malt polyphenol term doesn't depend on the hops, so we return it from
    *        \c IbuMethods::recipeLevelIbus rather than including it in any one hop addition.
    *
    *        [IAA] comes from Mark Malowicki's model of alpha-acid isomerization and IAA degradation as first-order
    *        reactions with temperature-dependent rate constants, integrated over the boil and post-boil temperature
    *        profile.  The other components dissolve quickly and so don't depend on boil time.  Each component is
    *        then reduced by various loss factors (LF_xxx).
    *
    *        Wort clarity and krausen handling come from \c IbuCalculationParms::wortClarity and
    *        \c IbuCalculationParms::krausenHandling.  If these are not set, we assume average clarity and medium
    *        krausen deposits on the fermenter walls (ie neither mixed back in nor blown off), both of which give a loss
    *        factor of 1.0, as in [Calculator].
    *
    *        Where the model has inputs that we do not currently have in Brewken, we use the following assumptions (all
    *        of which give a loss factor of 1.0, except beer age):
    *
    *         - Finings: none
    *         - Filtering: none
    *         - Age of beer: 1 week, which is the default in [Calculator] and what Hosom uses in his worked examples
    *         - Hops: well-preserved, ie the alpha-acid rating is correct on brew day ([Calculator]'s "freshness
    *           factor", aka AA_decayfactor, is 1.0)
    *         - Boiling point: 100°C, unless the caller supplies \c IbuCalculationParms::boilingPoint_c (from
    *           \c PersistentSettings::Names::boilingPoint_c)
    *
    *        We do not (yet) model dry hopping, which [Calculator] does (albeit, per Hosom, only as a rough
    *        approximation).
    */
   namespace Smph {
      // Parameter values estimated by Hosom from 347 measured IBU values -- [Summary] section 4.3.  (Earlier versions
      // of the model used different values -- eg 240 and 490 ppm for the solubility limits.)
      double constexpr lossFactorBoil           = 0.51;
      double constexpr oAABoilFactor            = 0.11;
      double constexpr oAAAgeScale              = 0.33;
      double constexpr alphaAcidLimitMin_ppm    = 200.0;
      double constexpr alphaAcidLimitMax_ppm    = 580.0;

      // Other parameters, per [Calculator] where it conflicts with [Summary]
      double constexpr lossFactorFerment        = 0.85;          // Section 3.3
      double constexpr scaleOAA                 = 0.9155;        // [38]
      double constexpr oBABoilFactor            = 0.07125;       // [Calculator] vs 0.071 in [40]
      double constexpr scaleOBA                 = 0.85;          // [44]
      double constexpr defaultPolyphenolRating  = 0.04;          // Section 3.4.4
      double constexpr lossFactorPPPrecipitate  = 0.20;          // [48]
      double constexpr lossFactorPPFerment      = 0.70;          // Section 3.4.4
      double constexpr pelletOAAFactor          = 2.0;           // F(form) in [35] -- Section 3.4.1
      double constexpr freshHopsDryingDays      = 3.5;           // [35]
      double constexpr defaultSixMonthAlphaLoss = 0.32;          // "average value over many varieties"
      double constexpr defaultPostBoilPh        = 5.75;          // Where all the pH factors are 1.0
      double constexpr unadjustedPh             = 5.75;          // For malt polyphenols
      double constexpr minimumIsomerizationTemp_c = 50.0;
      //
      // Per [Calculator], "even though 51.2 is more accurate, 50.0 is used to actually measure IBUs".  The hop
      // polyphenol scaling factor is then 0.022 (from Parkin) × 69.68 / 50.0 (cf [52]).
      //
      double constexpr ibuPerIaaPpm             = 50.0/69.68;           // [Calculator] vs 5.0/7.0 in [4]
      double constexpr scalePPHops              = 0.022 / ibuPerIaaPpm; // [Calculator] vs 7.0/5.0 * 0.022 in [52]
      double constexpr beerAge_weeks            = 1.0;           // See comment above
      double constexpr hopFreshnessFactor       = 1.0;           // See comment above

      double boilingPoint_c(IbuMethods::IbuCalculationParms const & parms) {
         return parms.boilingPoint_c.value_or(PhysicalConstants::boilingPointOfWater_c);
      }

      //! Malowicki's rate constant (per minute) for isomerization of alpha acids [13]
      double k1(double const temp_K) { return 7.9e11 * std::exp(-11858.0 / temp_K); }
      //! Malowicki's rate constant (per minute) for degradation of isomerized alpha acids [15]
      double k2(double const temp_K) { return 4.1e12 * std::exp(-12994.0 / temp_K); }

      /**
       * \brief The "soft" alpha-acid solubility limit of [24] and [25].  As in [Calculator], if there are already some
       *        alpha acids dissolved in the kettle, we work out what concentration would have given that amount
       *        dissolved, add the new alpha acids to it, and then re-apply the limit.
       *
       * \param alreadyDissolved_ppm Alpha acids already dissolved in the wort, before this addition
       * \param added_ppm Alpha acids being added
       *
       * \return Total alpha acids dissolved after the addition
       */
      double dissolvedAfterAddition_ppm(double const alreadyDissolved_ppm, double const added_ppm) {
         double const slope = -std::log(1.0 - (alphaAcidLimitMin_ppm / alphaAcidLimitMax_ppm)) / alphaAcidLimitMin_ppm;
         double withoutLimit_ppm = alreadyDissolved_ppm;
         if (alreadyDissolved_ppm > alphaAcidLimitMin_ppm) {
            // If we're already at the maximum, any further additions dissolve nothing
            withoutLimit_ppm = (alreadyDissolved_ppm < alphaAcidLimitMax_ppm) ?
               -std::log(1.0 - alreadyDissolved_ppm / alphaAcidLimitMax_ppm) / slope :
               std::numeric_limits<double>::max() / 2.0;
         }
         withoutLimit_ppm += added_ppm;
         if (withoutLimit_ppm <= alphaAcidLimitMin_ppm) {
            return withoutLimit_ppm;
         }
         return alphaAcidLimitMax_ppm * (1.0 - std::exp(-slope * withoutLimit_ppm));
      }

      /**
       * \brief Gravity loss factor [26].  \c effectiveSteepTime_minutes is the time the hops are in contact with hot
       *        wort, weighted by the relative rate of isomerization -- see comment above.
       */
      double lossFactorGravity(double const originalGravity_sg, double const effectiveSteepTime_minutes) {
         double const points = originalGravity_sg - 1.0;
         if (points <= 0.0 || effectiveSteepTime_minutes <= 30.0) {
            return 1.0;
         }
         double const s = (effectiveSteepTime_minutes >= 40.0) ? 4.91 :
                          0.391 * (effectiveSteepTime_minutes - 30.0) + 1.0;
         return 1.0 - 2.0 * std::exp(-1.0 / (s * points));
      }

      //! cf [28].  Per [Calculator], "after 15 weeks, losses seem to stabilize".
      double lossFactorAge(double const age_weeks) {
         return 0.35 * std::exp(-0.073 * std::min(age_weeks, 15.0)) + 0.65;
      }

      //
      // NB: These two linear fits come from experiments on ordinary (unsoured) wort.  For a kettle sour, the pH is well
      //     below that range (typically 3.2 - 3.6), so the results are an extrapolation, and should be taken with a
      //     pinch of salt.  In particular, the non-IAA factor reaches zero at pH 4.9, so, for any soured wort, oxidized
      //     alpha acids contribute no IBUs.  Like [Calculator] (from v1.0.7, "prevent negative loss factor with low
      //     pH"), we clamp both at zero, but otherwise apply them as they are.
      //
      //! [Summary] Section 3.3.
      double lossFactorPhIaa(double const pH) { return std::max(0.0, 0.071 * pH + 0.592); }
      //! From "The Effect of pH on Utilization and IBUs", per [Calculator].
      double lossFactorPhOAA(double const pH) { return std::max(0.0, 1.178506 * pH - 5.776411); }

      /**
       * \brief Wort clarity loss factor for IAA, per \c getWortClarityValue in [Calculator]'s ibu.js.  (Per
       *        [Calculator], clarity affects only IAA, not the other bittering compounds.)
       */
      double lossFactorWortClarity(std::optional<Measurement::Qualitative::WortClarity> const wortClarity) {
         if (wortClarity) {
            switch (*wortClarity) {
               case Measurement::Qualitative::WortClarity::VeryClear      : return 1.30;
               case Measurement::Qualitative::WortClarity::Clear          : return 1.20;
               case Measurement::Qualitative::WortClarity::SomewhatClear  : return 1.10;
               case Measurement::Qualitative::WortClarity::Average        : return 1.00;
               case Measurement::Qualitative::WortClarity::SomewhatCloudy : return 0.90;
               case Measurement::Qualitative::WortClarity::Cloudy         : return 0.80;
               case Measurement::Qualitative::WortClarity::VeryCloudy     : return 0.70;
               case Measurement::Qualitative::WortClarity::ExtremelyCloudy: return 0.60;
            }
         }
         return 1.0;
      }

      /**
       * \brief Krausen loss factor for IAA, per \c getKrausenValue in [Calculator]'s ibu.js.  The values are normalised
       *        so that medium deposits on the fermenter walls (the default) is 1.0.
       */
      double lossFactorKrausenIaa(std::optional<Fermentation::KrausenHandling> const krausenHandling) {
         if (krausenHandling) {
            switch (*krausenHandling) {
               case Fermentation::KrausenHandling::MixedIn                     : return 1.1268; // = 1.0/0.8875
               case Fermentation::KrausenHandling::MinorDeposits               : return 1.05  ;
               case Fermentation::KrausenHandling::MediumDeposits              : return 1.00  ;
               case Fermentation::KrausenHandling::HeavyDeposits               : return 0.95  ;
               case Fermentation::KrausenHandling::VeryHeavyDeposits           : return 0.90  ;
               case Fermentation::KrausenHandling::BlownOffSlowFermentation    : return 0.938 ;
               case Fermentation::KrausenHandling::BlownOffNormalFermentation  : return 0.833 ;
               case Fermentation::KrausenHandling::BlownOffVigorousFermentation: return 0.729 ;
            }
         }
         return 1.0;
      }

      /**
       * \brief Krausen loss factor for the non-IAA bittering compounds (oAA, oBA and hop polyphenols), per
       *        \c compute_LF_nonIAA_krausen in [Calculator].  Hosom found that krausen losses of these compounds are
       *        about three times the IAA losses (which can make this factor quite a bit more or less than 1.0).
       */
      double lossFactorKrausenNonIaa(std::optional<Fermentation::KrausenHandling> const krausenHandling) {
         double constexpr nonIaaKrausenFactor = 3.0;
         return 1.0 - nonIaaKrausenFactor * (1.0 - lossFactorKrausenIaa(krausenHandling));
      }

      //! Per Garetz, as cited in [Summary] Section 3.3
      double lossFactorFlocculation(std::optional<Yeast::Flocculation> const flocculation) {
         if (flocculation) {
            switch (*flocculation) {
               case Yeast::Flocculation::VeryLow   :
               case Yeast::Flocculation::Low       : return 1.05;
               case Yeast::Flocculation::MediumLow :
               case Yeast::Flocculation::Medium    :
               case Yeast::Flocculation::MediumHigh: return 1.00;
               case Yeast::Flocculation::High      :
               case Yeast::Flocculation::VeryHigh  : return 0.95;
            }

         }
         return 1.0;
      }

      /**
       * \brief Proportion of the alpha-acid rating that is oxidized alpha acids from before the hops reach the kettle
       *        -- ie the "oAA_fresh + oAA_storage" part of [35], divided by AA_harvest.  With well-preserved hops
       *        (freshness factor of 1), the storage part is zero, so this is just the oxidation during drying.
       *
       *        Per [Calculator], the Garetz hop decay rate constant k (per day) is such that a proportion
       *        \c sixMonthAlphaLoss of alpha acids is lost after half a year (182.5 days) at room temperature in loose
       *        storage.
       */
      double preKettleAlphaAcidOxidation(std::optional<double> const sixMonthAlphaLoss) {
         double const loss = std::clamp(sixMonthAlphaLoss.value_or(defaultSixMonthAlphaLoss), 0.0, 0.99);
         double const k_perDay = -std::log(1.0 - loss) / 182.5;
         double const oAAFresh = 1.0 - std::exp(-k_perDay * freshHopsDryingDays);
         return oAAFresh + oAAAgeScale * (1.0 - hopFreshnessFactor);
      }

      /**
       * \brief Advance the alpha acid and IAA concentrations by \c duration_minutes at a constant temperature, using the
       *        exact solution of Malowicki's differential equations ([20] and [21]) for constant rate constants.
       */
      void advance(double & alphaAcids_ppm, double & iaa_ppm, double const temp_K, double const duration_minutes) {
         double const rateK1 = k1(temp_K);
         double const rateK2 = k2(temp_K);
         double const decayAA  = std::exp(-rateK1 * duration_minutes);
         double const decayIAA = std::exp(-rateK2 * duration_minutes);
         double const formedIaa_ppm = (std::abs(rateK2 - rateK1) > 1.0e-12) ?
            alphaAcids_ppm * rateK1 / (rateK2 - rateK1) * (decayAA - decayIAA) :
            alphaAcids_ppm * rateK1 * duration_minutes * decayAA;
         iaa_ppm = iaa_ppm * decayIAA + formedIaa_ppm;
         alphaAcids_ppm *= decayAA;
         return;
      }

      //! Step size, in minutes, for integrating over the post-boil temperature profile
      double constexpr postBoilStep_minutes = 0.01;

      double naturalCoolingRate(IbuMethods::IbuCalculationParms const & parms) {
         return IbuMethods::naturalCoolingRate(
            parms.kettleVolumeAtFlameout_liters.value_or(parms.postBoilVolume_liters),
            parms.kettleInternalDiameter_cm.value_or(45.0),
            parms.kettleOpeningDiameter_cm .value_or(45.0)
         );
      }
   }

   /*!
    * \brief Calculates the IBU by the SMPH model -- see comments on \c Smph namespace above.
    */
   Ibu::Breakdown smph(IbuMethods::IbuCalculationParms const & parms) {
      //
      // Per [17], concentrations are relative to the post-boil volume of wort in the kettle (since any losses after the
      // end of the boil don't change concentrations).  If water is added in the fermenter, that does change concentrations,
      // so we allow for it at the end.
      //
      double const volume_liters = parms.kettleVolumeAtFlameout_liters.value_or(parms.postBoilVolume_liters);
      double const ppmPerGramOfHops = 1000.0 / volume_liters;
      double const undilutedOg_sg = parms.undilutedOg_sg.value_or(parms.wortGravity_sg);
      double const postBoilPh = parms.postBoilPh.value_or(Smph::defaultPostBoilPh);

      double const alphaAcids_ppm = Smph::hopFreshnessFactor * parms.AArating * parms.hops_grams * ppmPerGramOfHops; // [17]

      //
      // Alpha-acid solubility limit.  This depends on the concentration of alpha acids in the kettle at the time the
      // hops are added (so, for early additions, in the pre-boil volume), and on what is already dissolved from earlier
      // additions.  We work out what proportion of this addition's alpha acids dissolve.
      //
      double const volumeAtAddition_liters = parms.kettleVolumeAtAddition_liters.value_or(volume_liters);
      double const addedAtAddition_ppm =
         Smph::hopFreshnessFactor * parms.AArating * parms.hops_grams * 1000.0 / volumeAtAddition_liters;
      double const alreadyDissolved_ppm = std::max(0.0, parms.kettleDissolvedAlphaAcids_ppm.value_or(0.0));
      double const lossFactorHoppingRate = (addedAtAddition_ppm > 0.0) ?
         (Smph::dissolvedAfterAddition_ppm(alreadyDissolved_ppm, addedAtAddition_ppm) - alreadyDissolved_ppm) /
         addedAtAddition_ppm : 1.0;

      //
      // Isomerized alpha acids.  During the boil proper, the temperature is constant (boiling), so we can use the exact
      // solution (equivalent to [16]).  After flameout, we step through the temperature profile, using the exact
      // solution for each (small) step, until the wort is too cool for any further isomerization.  As with mIBU, if
      // we don't know how long the hops are in hot wort after flameout, we assume immediate forced cooling.
      //
      // At the same time, we work out the "effective steep time" for the gravity loss factor.  At boiling, the
      // relative rate of isomerization is (just over) 1, so the effective steep time is the actual steep time.  (At
      // altitude, the wort boils at a lower temperature, so it's less.)
      //
      double dissolvedAlphaAcids_ppm = alphaAcids_ppm * lossFactorHoppingRate;
      double iaa_ppm = 0.0;
      double effectiveSteepTime_minutes = 0.0;
      double const boilingPoint_c = Smph::boilingPoint_c(parms);
      if (!parms.postBoilAddition && parms.timeInBoil_minutes > 0.0) {
         Smph::advance(dissolvedAlphaAcids_ppm, iaa_ppm, boilingPoint_c + kelvinOffset, parms.timeInBoil_minutes);
         effectiveSteepTime_minutes += parms.timeInBoil_minutes *
                                       std::clamp(IbuMethods::relativeUtilization(boilingPoint_c), 0.0, 1.0);
      }
      double const iaaAtFlameout_ppm = iaa_ppm;

      double const coolTime_minutes = std::max(0.0, parms.coolTime_minutes.value_or(0.0));
      if (coolTime_minutes > 0.0) {
         double const b = Smph::naturalCoolingRate(parms);
         int    const numSteps = std::max(1, static_cast<int>(std::ceil(coolTime_minutes / Smph::postBoilStep_minutes)));
         double const stepSize = coolTime_minutes / numSteps;
         for (int ii = 0; ii < numSteps; ++ii) {
            double const midStep_minutes = parms.postBoilDelay_minutes + (ii + 0.5) * stepSize;
            double const temp_c = IbuMethods::postBoilWortTemperature_c(midStep_minutes,
                                                                       parms.postBoilTemperatureProfile,
                                                                       b,
                                                                       boilingPoint_c);
            if (temp_c < Smph::minimumIsomerizationTemp_c) {
               break;
            }
            Smph::advance(dissolvedAlphaAcids_ppm, iaa_ppm, temp_c + kelvinOffset, stepSize);
            effectiveSteepTime_minutes += stepSize * std::clamp(IbuMethods::relativeUtilization(temp_c), 0.0, 1.0);
         }
      }

      //
      // Loss factors.  Note that the gravity loss factor depends on how long the hops were in hot wort.
      //
      double const lossFactorGravity       = Smph::lossFactorGravity(undilutedOg_sg, effectiveSteepTime_minutes);
      double const lossFactorFlocculation  = Smph::lossFactorFlocculation(parms.yeastFlocculation);
      double const lossFactorAge           = Smph::lossFactorAge(Smph::beerAge_weeks);
      double const lossFactorWortClarity   = Smph::lossFactorWortClarity(parms.wortClarity);
      double const lossFactorKrausenIaa    = Smph::lossFactorKrausenIaa(parms.krausenHandling);
      double const lossFactorKrausenNonIaa = Smph::lossFactorKrausenNonIaa(parms.krausenHandling);
      // Finings and filtering loss factors are 1.0 -- see comments above
      double const lossFactorFerment       = Smph::lossFactorFerment * lossFactorFlocculation;

      double const lossFactorIaa =
         Smph::lossFactorBoil * lossFactorGravity * Smph::lossFactorPhIaa(postBoilPh) * lossFactorWortClarity *
         lossFactorFerment * lossFactorKrausenIaa * lossFactorAge;

      // Per [Calculator], wort clarity does not affect oAA, but krausen does (more so than for IAA)
      double const lossFactorOAA =
         Smph::lossFactorBoil * lossFactorGravity * Smph::lossFactorPhOAA(postBoilPh) * lossFactorFerment *
         lossFactorKrausenNonIaa * lossFactorAge;

      // Per [Calculator], "Assume that pH and OG have little effect on oBA" (and oBA_boilFactor already accounts for
      // the boil)
      double const lossFactorOBA = lossFactorFerment * lossFactorKrausenNonIaa * lossFactorAge;

      // Per [Calculator], "Assume hop [PP] doesn't change much with age, pH, or OG", but "assume krausen, finings,
      // filtering affect hop PP the same as other nonIAA"
      double const lossFactorPPHops =
         Smph::lossFactorPPPrecipitate * Smph::lossFactorPPFerment * lossFactorKrausenNonIaa;

      //
      // Oxidized alpha acids, cf [35], [36] and [37].  Per [Summary] Section 3.4.2, these are produced quickly when
      // hops are added to hot wort, so (unlike IAA) they don't depend on how long the hops are in the wort.  (Hosom
      // also found that production doesn't depend much on temperature, at least between 80°C and boiling -- see
      // https://jphosom.github.io/alchemyoverlord/blog/26-the-production-of-oxidized-alpha-acids-at-hop-stand-temperatures/alchemyoverlord-blog-content26.html)
      // Oxidation during the boil is limited to alpha acids that have not already oxidized, hence max() rather than
      // sum.
      //
      bool const pellets = isPelletOrPowder(parms);
      double const oAA = parms.AArating * std::max(Smph::preKettleAlphaAcidOxidation(parms.sixMonthAlphaLoss),
                                                   Smph::hopFreshnessFactor *
                                                   (pellets ? Smph::pelletOAAFactor : 1.0) *
                                                   lossFactorHoppingRate * Smph::oAABoilFactor);
      double const oAABeer_ppm = oAA * parms.hops_grams * ppmPerGramOfHops * lossFactorOAA;

      //
      // Oxidized beta acids, cf [41], [42] and [43].  Per [Calculator], these are a proportion of the beta acids lost
      // during storage.
      //
      double const oBA = Smph::oBABoilFactor * parms.betaAcidRating.value_or(0.0) * (1.0 - Smph::hopFreshnessFactor);
      double const oBABeer_ppm = oBA * parms.hops_grams * ppmPerGramOfHops * lossFactorOBA;

      //
      // Hop polyphenols, cf [47], [48] and [49]
      //
      double const ppHopsBeer_ppm =
         parms.polyphenolRating.value_or(Smph::defaultPolyphenolRating) * parms.hops_grams * ppmPerGramOfHops *
         lossFactorPPHops;

      Ibu::Breakdown result{
         .boil_ibus     = Smph::ibuPerIaaPpm * iaaAtFlameout_ppm * lossFactorIaa,
         .postBoil_ibus = Smph::ibuPerIaaPpm * (iaa_ppm - iaaAtFlameout_ppm) * lossFactorIaa,
         .nonIaa_ibus   = Smph::ibuPerIaaPpm * (oAABeer_ppm    * Smph::scaleOAA +
                                                oBABeer_ppm    * Smph::scaleOBA +
                                                ppHopsBeer_ppm * Smph::scalePPHops)
      };
      result *= 1.0 / parms.dilutionAfterBoil;
      qDebug() <<
         Q_FUNC_INFO << "alphaAcids_ppm:" << alphaAcids_ppm << "; lossFactorHoppingRate:" << lossFactorHoppingRate <<
         "; iaaAtFlameout_ppm:" << iaaAtFlameout_ppm << "; iaa_ppm:" << iaa_ppm << "; effectiveSteepTime_minutes:" <<
         effectiveSteepTime_minutes << "; lossFactorIaa:" << lossFactorIaa << "; oAABeer_ppm:" << oAABeer_ppm <<
         "; oBABeer_ppm:" << oBABeer_ppm << "; ppHopsBeer_ppm:" << ppHopsBeer_ppm << " = " << result.boil_ibus <<
         "+" << result.postBoil_ibus << "+" << result.nonIaa_ibus;
      return result;
   }

   /*!
    * \brief Calculates the IBU by Randy Mosher's tables, from The Brewer's Companion (1994), pp. 160-161, as tabulated
    *        from Mosher & Finkel and published by Thesseling et al. (2019), Table 3.
    *
    *        IBU = (Utilization × AA × hop grams × 1000) / Volume (l)
    *
    *        Pellets and powder use a separate grid.  Whole hops, plugs and extract use the whole-hop grid.  There is no
    *        extra pellet factor on top of that grid.  Mosher does not model post-boil isomerization.
    *
    *        Between listed boil times or gravities the value is linearly interpolated.  Gravity outside 1.030–1.090
    *        uses the nearest column.  Boils longer than 90 minutes keep the 90-minute row.  From 0 to 5 minutes the
    *        value is interpolated from 0% at 0 minutes up to the 5-minute cell.
    */
   Ibu::Breakdown mosher(IbuMethods::IbuCalculationParms const & parms) {
      if (parms.postBoilAddition || parms.postBoilVolume_liters <= 0.0) {
         return {};
      }
      static IbuMethods::UtilizationTable::Axis const timeAxis{
         IbuMethods::UtilizationTable::Lookup::Linear, {0.0, 5.0, 15.0, 30.0, 45.0, 60.0, 90.0}
      };
      static IbuMethods::UtilizationTable::Axis const gravityAxis{
         IbuMethods::UtilizationTable::Lookup::Linear, {1.030, 1.040, 1.050, 1.060, 1.070, 1.080, 1.090}
      };

      // Rows are boil time, columns are specific gravity, values are utilization percent.  Gravity and hop form are
      // already in the cells.
      static IbuMethods::UtilizationTable const wholeHopTable{
         timeAxis, gravityAxis,
         {
            { 0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0},
            { 5.0,  5.0,  4.0,  4.0,  3.0,  3.0,  3.0},
            {12.0, 12.0, 11.0, 11.0, 11.0, 10.0,  9.0},
            {17.0, 17.0, 16.0, 16.0, 15.0, 15.0, 13.0},
            {21.0, 21.0, 20.0, 19.0, 18.0, 17.0, 16.0},
            {24.0, 23.0, 23.0, 22.0, 21.0, 20.0, 18.0},
            {28.0, 27.0, 26.0, 26.0, 25.0, 23.0, 21.0},
         }
      };

      static IbuMethods::UtilizationTable const pelletTable{
         timeAxis, gravityAxis,
         {
            { 0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0},
            { 6.0,  6.0,  5.0,  5.0,  4.0,  4.0,  3.0},
            {15.0, 15.0, 14.0, 14.0, 13.0, 13.0, 11.0},
            {22.0, 21.0, 21.0, 20.0, 19.0, 18.0, 16.0},
            {26.0, 26.0, 25.0, 24.0, 23.0, 22.0, 21.0},
            {29.0, 28.0, 28.0, 27.0, 26.0, 25.0, 23.0},
            {35.0, 34.0, 33.0, 32.0, 31.0, 29.0, 27.0},
         }
      };

      // Powder follows the pellet grid, as in the other table-based formulae.
      double const utilization_pct = (isPelletOrPowder(parms) ? pelletTable : wholeHopTable).lookUp(
         parms.timeInBoil_minutes, parms.wortGravity_sg);
      double const result =
         (utilization_pct / 100.0) * parms.AArating * parms.hops_grams * 1000.0 / parms.postBoilVolume_liters;
      qDebug() << Q_FUNC_INFO << "utilization_pct:" << utilization_pct << " = " << result;
      return {.boil_ibus = result};
   }

   /*!
    * \brief Calculates the IBU by Byron Burch's utilization bands, from Brewing Quality Beers (2nd ed., 1992).
    *
    *        The book gives a range for two of the bands.  We use the midpoint: under 15 minutes is 5%, from 15 minutes
    *        up to 45 minutes is 10% (midpoint of 8–12; the unlisted 40–45 minutes stay in this band), and 45 minutes
    *        or longer is 29% (midpoint of 28–30).  A dry hop is 5%.  There is no gravity correction.  Hop form is not
    *        in the table, so the generic pellet and plug factors are applied by the caller.
    *
    *        Whirlpool and hop-stand additions are not dry hops, and Burch does not model them.
    */
   Ibu::Breakdown burch(IbuMethods::IbuCalculationParms const & parms) {
      if (parms.postBoilVolume_liters <= 0.0 || (parms.postBoilAddition && !parms.dryHop)) {
         return {};
      }
      // As in Daniels, each entry covers [lower bound, next lower bound).  The book gives 8–12% and 28–30%
      // ranges; use their midpoints, 10% and 29%.  The unlisted 40–45 minutes remain in the 10% band.
      static IbuMethods::UtilizationTable const utilizationTable{
         {IbuMethods::UtilizationTable::Lookup::StepLowerBound, {0.0, 15.0, 45.0}},
         {5.0, 10.0, 29.0}
      };
      double const utilization_pct = parms.dryHop ? 5.0 : utilizationTable.lookUp(parms.timeInBoil_minutes);
      double const result =
         (utilization_pct / 100.0) * parms.AArating * parms.hops_grams * 1000.0 / parms.postBoilVolume_liters;
      qDebug() << Q_FUNC_INFO << "utilization_pct:" << utilization_pct << " = " << result;
      return parms.dryHop ? Ibu::Breakdown{.nonIaa_ibus = result} : Ibu::Breakdown{.boil_ibus = result};
   }

   /**
    * \brief For formulae that don't handle hop form themselves, this is Brewken's long-standing adjustment.  Tinseth's
    *        table was created from whole cone data, and it seems other formulae are optimized that way as well.  So,
    *        the utilization is considered unadjusted for whole cones, and adjusted up for plugs and pellets.
    *
    *         - http://www.realbeer.com/hops/FAQ.html
    *         - https://groups.google.com/forum/#!topic/brewtarget-help/mv2qvWBC4sU
    */
   double genericHopFormFactor(std::optional<IbuMethods::HopForm> const hopForm) {
      if (hopForm) {
         switch (*hopForm) {
            case IbuMethods::HopForm::Plug  : return 1.02;
            case IbuMethods::HopForm::Pellet: return 1.10;
            default:
               break;
         }
      }
      return 1.0;
   }

   /**
    * \brief The range of an input to an IBU formula, outside which the formula is extrapolating.  See
    *        \c IbuMethods::RangeProblem.
    *
    *        We only record ranges for which we have a source.  In particular, most of the older formulae (Tinseth,
    *        Rager, Noonan, Garetz, Daniels, Mosher, Burch) were published as tables or equations without saying what
    *        data they were fitted to, so we have no ranges for them.  (The extent of a published table -- eg Tinseth's
    *        gravities of 1.030 to 1.130, or Mosher's of 1.030 to 1.090 -- is not the same thing, so we don't use it.)
    */
   struct InputRange {
      //! Untranslated name of the input, marked with QT_TRANSLATE_NOOP("IbuMethods", ...)
      char const * input;
      //! The value to check, or \c std::nullopt if not known or the range doesn't apply to this addition
      std::optional<double> (*valueOf)(IbuMethods::IbuCalculationParms const & parms);
      double min;
      double max;
      Measurement::Unit const * unit;
      char const * source;
   };

   constexpr char const * postBoilPhName = QT_TRANSLATE_NOOP("IbuMethods", "post-boil pH");

   constexpr std::array smphInputRanges {
      //
      // SMPH's pH adjustments for IAA and oxidized alpha acids come from a single experiment over a narrow range of
      // pH.  (The malt polyphenol adjustment is based on a similar range, 5.28 - 5.80 post-boil, per "The Contribution
      // of Malt Polyphenols to the IBU".  We use the hop range, as hops give most of the IBUs.)
      //
      InputRange{
         .input   = postBoilPhName,
         .valueOf = [](IbuMethods::IbuCalculationParms const & parms) { return parms.postBoilPh; },
         .min     = 5.22,
         .max     = 5.70,
         .unit    = nullptr,
         .source  = "J-P Hosom, \"The Effect of pH on Utilization and IBUs\" (post-boil pH of the samples measured)",
      },
      //
      // SMPH's gravity adjustment was fitted to data from about 1.030 to 1.075, and only affects hops in the boil for
      // 30 minutes or more.
      //
      InputRange{
         .input   = QT_TRANSLATE_NOOP("IbuMethods", "original gravity (before any top-up water)"),
         .valueOf = [](IbuMethods::IbuCalculationParms const & parms) -> std::optional<double> {
            if (parms.postBoilAddition || parms.timeInBoil_minutes < 30.0) {
               return std::nullopt;
            }
            return parms.undilutedOg_sg;
         },
         .min     = 1.030,
         .max     = 1.075,
         .unit    = &Measurement::Units::specificGravity,
         .source  = "J-P Hosom, \"Specific Gravity and IBUs\"",
      },
   };

   //
   // Formulae that don't model pH assume ordinary wort.  For the range of "ordinary", we use the range of Kappler's
   // data on pH and IAA utilization (pH 5.0 to 6.0), which Hosom uses as the basis for SMPH's IAA pH adjustment.
   // This is our judgement rather than anything the authors of these formulae say, which is why we report it
   // differently (see IbuMethods::RangeProblem::Kind::NotModelled).  In practice, it flags kettle sours.
   //
   constexpr InputRange ordinaryWortPh {
      .input   = postBoilPhName,
      .valueOf = [](IbuMethods::IbuCalculationParms const & parms) { return parms.postBoilPh; },
      .min     = 5.0,
      .max     = 6.0,
      .unit    = nullptr,
      .source  = "Kappler's data, as used in J-P Hosom, \"The Effect of pH on Utilization and IBUs\"",
   };

   /**
    * \brief What we need to know about each IBU formula itself (as opposed to its names, which are in the string and
    *        display name mappings below).  See https://github.com/Brewtarget/brewtarget/issues/1213.
    */
   struct FormulaInfo {
      Ibu::Formula formula;
      //! See \c IbuMethods::modelsPostBoilIsomerization
      bool modelsPostBoilIsomerization;
      //! See \c IbuMethods::handlesHopForm
      bool handlesHopForm;
      //! See \c IbuMethods::usesHoppingRateFactor
      bool usesHoppingRateFactor;
      //! See \c IbuMethods::modelsDryHopBitterness
      bool modelsDryHopBitterness;
      //! See \c IbuMethods::modelsPh
      bool modelsPh;
      //! Ranges of inputs the formula was fitted to, where known -- see \c InputRange
      std::span<InputRange const> inputRanges;
      Ibu::Breakdown (*calculate)(IbuMethods::IbuCalculationParms const & parms);
   };

   //
   // Rows must be in enum order.  (This is checked at compile time below.)
   //
   constexpr std::array formulaInfos {
      FormulaInfo{
         .formula                     = Ibu::Formula::Tinseth,
         .modelsPostBoilIsomerization = false,
         .handlesHopForm              = false,
         .usesHoppingRateFactor       = false,
         .modelsDryHopBitterness      = false,
         .modelsPh                    = false,
         .inputRanges                 = {},
         .calculate                   = tinseth,
      },
      FormulaInfo{
         .formula                     = Ibu::Formula::Rager,
         .modelsPostBoilIsomerization = false,
         .handlesHopForm              = false,
         .usesHoppingRateFactor       = false,
         .modelsDryHopBitterness      = false,
         .modelsPh                    = false,
         .inputRanges                 = {},
         .calculate                   = rager,
      },
      FormulaInfo{
         .formula                     = Ibu::Formula::Noonan,
         .modelsPostBoilIsomerization = false,
         .handlesHopForm              = false,
         .usesHoppingRateFactor       = false,
         .modelsDryHopBitterness      = false,
         .modelsPh                    = false,
         .inputRanges                 = {},
         .calculate                   = noonan,
      },
      FormulaInfo{
         .formula                     = Ibu::Formula::Garetz,
         .modelsPostBoilIsomerization = false,
         .handlesHopForm              = true,
         .usesHoppingRateFactor       = true,
         .modelsDryHopBitterness      = false,
         .modelsPh                    = false,
         .inputRanges                 = {},
         .calculate                   = garetz,
      },
      FormulaInfo{
         .formula                     = Ibu::Formula::Daniels,
         .modelsPostBoilIsomerization = false,
         .handlesHopForm              = true,
         .usesHoppingRateFactor       = true,
         .modelsDryHopBitterness      = false,
         .modelsPh                    = false,
         .inputRanges                 = {},
         .calculate                   = daniels,
      },
      FormulaInfo{
         .formula                     = Ibu::Formula::mIbu,
         .modelsPostBoilIsomerization = true,
         .handlesHopForm              = false,
         .usesHoppingRateFactor       = false,
         .modelsDryHopBitterness      = false,
         .modelsPh                    = false,
         .inputRanges                 = {},
         .calculate                   = mIbu,
      },
      FormulaInfo{
         .formula                     = Ibu::Formula::Smph,
         .modelsPostBoilIsomerization = true,
         .handlesHopForm              = true,
         .usesHoppingRateFactor       = false,
         .modelsDryHopBitterness      = false,
         .modelsPh                    = true,
         .inputRanges                 = smphInputRanges,
         .calculate                   = smph,
      },
      FormulaInfo{
         .formula                     = Ibu::Formula::Mosher,
         .modelsPostBoilIsomerization = false,
         .handlesHopForm              = true,
         .usesHoppingRateFactor       = false,
         .modelsDryHopBitterness      = false,
         .modelsPh                    = false,
         .inputRanges                 = {},
         .calculate                   = mosher,
      },
      FormulaInfo{
         .formula                     = Ibu::Formula::Burch,
         .modelsPostBoilIsomerization = false,
         .handlesHopForm              = false,
         .usesHoppingRateFactor       = false,
         .modelsDryHopBitterness      = true,
         .modelsPh                    = false,
         .inputRanges                 = {},
         .calculate                   = burch,
      },
   };

   constexpr bool formulaInfosAreInEnumOrder() {
      for (std::size_t ii = 0; ii < formulaInfos.size(); ++ii) {
         if (static_cast<std::size_t>(formulaInfos[ii].formula) != ii) {
            return false;
         }
      }
      return true;
   }
   static_assert(formulaInfosAreInEnumOrder(), "formulaInfos rows must be in Ibu::Formula enum order");

   /**
    * \brief Look up the row for a formula.  It's a coding error if there isn't one (eg because a value was added to
    *        \c Ibu::Formula without adding a row to \c formulaInfos).
    */
   FormulaInfo const & formulaInfo(Ibu::Formula const ibuFormula) {
      auto const index = static_cast<std::size_t>(ibuFormula);
      if (index >= formulaInfos.size()) {
         qCritical() << Q_FUNC_INFO << "Coding error: no row in formulaInfos for formula" << index;
         Q_ASSERT(false);
         return formulaInfos[0];
      }
      return formulaInfos[index];
   }

}

//
// NB: Numbers in the config file are always written with "." as the decimal separator, regardless of the user's locale, so
//     we don't want to use Localization::toDouble to read them.  (In, eg, a German locale, it would read "0.125" as 125.)
//
double IbuMethods::getMashHopAdjustment() {
   double constexpr defaultAdjustment = 0.0;
   return PersistentSettings::value_ck<double>(PersistentSettings::Names::mashHopAdjustment,
                                               defaultAdjustment).value_or(defaultAdjustment);
}

double IbuMethods::getFirstWortHopAdjustment() {
   double constexpr defaultAdjustment = 1.1;
   return PersistentSettings::value_ck<double>(PersistentSettings::Names::firstWortHopAdjustment,
                                               defaultAdjustment).value_or(defaultAdjustment);
}

QString IbuMethods::localisedName_formula() { return QObject::tr("Formula"); }

EnumStringMapping const IbuMethods::formulaStringMapping {
   {Ibu::Formula::Tinseth, "tinseth"},
   {Ibu::Formula::Rager  , "rager"  },
   {Ibu::Formula::Noonan , "noonan" },
   {Ibu::Formula::Garetz , "garetz" },
   {Ibu::Formula::Daniels, "daniels"},
   {Ibu::Formula::mIbu   , "mibu"   },
   {Ibu::Formula::Smph   , "smph"   },
   {Ibu::Formula::Mosher , "mosher" },
   {Ibu::Formula::Burch  , "burch"  },
};

//
// This is what we write to dotBeer files, so the values have to be in the enum for ibu_estimate_formula in
// schemas/dotBeer/Recipe.beer.schema.
//
EnumStringMapping const IbuMethods::formulaStringMappingUc {
   {Ibu::Formula::Tinseth, "Tinseth"},
   {Ibu::Formula::Rager  , "Rager"  },
   {Ibu::Formula::Noonan , "Noonan" },
   {Ibu::Formula::Garetz , "Garetz" },
   {Ibu::Formula::Daniels, "Daniels"},
   {Ibu::Formula::mIbu   , "mIBU"   },
   {Ibu::Formula::Smph   , "SMPH"   },
   {Ibu::Formula::Mosher , "Mosher" },
   {Ibu::Formula::Burch  , "Burch"  },
};

EnumDisplayNameMapping const IbuMethods::formulaDisplayNames {"QObject", {
   {Ibu::Formula::Tinseth, QT_TRANSLATE_NOOP("QObject", "Tinseth's approximation")},
   {Ibu::Formula::Rager  , QT_TRANSLATE_NOOP("QObject", "Rager's approximation"  )},
   {Ibu::Formula::Noonan , QT_TRANSLATE_NOOP("QObject", "Noonan's approximation" )},
   {Ibu::Formula::Garetz , QT_TRANSLATE_NOOP("QObject", "Garetz's approximation" )},
   {Ibu::Formula::Daniels, QT_TRANSLATE_NOOP("QObject", "Daniels' approximation" )},
   {Ibu::Formula::mIbu   , QT_TRANSLATE_NOOP("QObject", "mIBU"                   )},
   {Ibu::Formula::Smph   , QT_TRANSLATE_NOOP("QObject", "SMPH"                   )},
   {Ibu::Formula::Mosher , QT_TRANSLATE_NOOP("QObject", "Mosher's approximation" )},
   {Ibu::Formula::Burch  , QT_TRANSLATE_NOOP("QObject", "Burch's approximation"  )},
}};

TypeLookup const IbuMethods::typeLookup {
   "IbuMethods",
   {
      PROPERTY_TYPE_LOOKUP_ENTRY(IbuMethods, formula, formula, ENUM_INFO(IbuMethods::formula)),
   }
};

Ibu::Formula IbuMethods::formula = Ibu::Formula::Tinseth;


void IbuMethods::loadFormula() {
   PersistentSettings::readEnum(PersistentSettings::Names::ibu_formula,
                                IbuMethods::formulaStringMapping,
                                IbuMethods::formula,
                                Ibu::Formula::Tinseth);
   return;
}

void IbuMethods::saveFormula() {
   PersistentSettings::insert_ck(PersistentSettings::Names::ibu_formula,
                                 IbuMethods::formulaStringMapping[IbuMethods::formula]);
   return;
}

QString IbuMethods::localisedFormulaName() {
   return IbuMethods::formulaDisplayNames[IbuMethods::formula];
}

bool IbuMethods::modelsPostBoilIsomerization(Ibu::Formula const ibuFormula) {
   return formulaInfo(ibuFormula).modelsPostBoilIsomerization;
}

bool IbuMethods::usesHoppingRateFactor(Ibu::Formula const ibuFormula) {
   return formulaInfo(ibuFormula).usesHoppingRateFactor;
}

bool IbuMethods::handlesHopForm(Ibu::Formula const ibuFormula) {
   return formulaInfo(ibuFormula).handlesHopForm;
}

bool IbuMethods::modelsDryHopBitterness(Ibu::Formula const ibuFormula) {
   return formulaInfo(ibuFormula).modelsDryHopBitterness;
}

bool IbuMethods::modelsPh(Ibu::Formula const ibuFormula) {
   return formulaInfo(ibuFormula).modelsPh;
}

QList<IbuMethods::RangeProblem> IbuMethods::checkInputRanges(IbuMethods::IbuCalculationParms const & parms) {
   QList<RangeProblem> problems;
   auto check = [&](InputRange const & range, RangeProblem::Kind const kind) {
      std::optional<double> const value = range.valueOf(parms);
      if (value && (*value < range.min || *value > range.max)) {
         problems.append(RangeProblem{
            .kind    = kind,
            .formula = IbuMethods::formula,
            .input   = range.input,
            .value   = *value,
            .min     = range.min,
            .max     = range.max,
            .unit    = range.unit,
            .source  = range.source,
         });
      }
      return;
   };

   FormulaInfo const & info = formulaInfo(IbuMethods::formula);
   for (InputRange const & range : info.inputRanges) {
      check(range, RangeProblem::Kind::OutsideData);
   }
   if (!info.modelsPh) {
      check(ordinaryWortPh, RangeProblem::Kind::NotModelled);
   }
   return problems;
}

bool IbuMethods::RangeProblem::operator==(IbuMethods::RangeProblem const & other) const {
   return this->kind    == other.kind                     &&
          this->formula == other.formula                  &&
          this->input   == other.input                    &&
          Utils::FuzzyCompare(this->value, other.value)   &&
          Utils::FuzzyCompare(this->min  , other.min  )   &&
          Utils::FuzzyCompare(this->max  , other.max  )   &&
          this->unit    == other.unit                     &&
          this->source  == other.source;
}

QString IbuMethods::RangeProblem::description() const {
   auto display = [this](double const amount) {
      if (!this->unit) {
         // Use the locale, so the decimal separator matches the other figures in the UI
         return QLocale().toString(amount, 'f', 2);
      }
      return Measurement::displayAmount(Measurement::Amount{amount, *this->unit}, 3);
   };
   QString const formulaName  = IbuMethods::formulaDisplayNames[this->formula];
   QString const inputName    = QCoreApplication::translate("IbuMethods", this->input);
   QString const valueText    = display(this->value);
   QString const rangeText    = QString("%1 – %2").arg(display(this->min), display(this->max));
   QString const sourceText   = QObject::tr("Source: %1").arg(this->source);
   if (this->kind == RangeProblem::Kind::NotModelled) {
      return QObject::tr("%1 doesn't take account of %2, so assumes it is in the normal range for wort (%3), but it "
                         "is %4.").arg(formulaName, inputName, rangeText, valueText) + "\n" + sourceText;
   }
   return QObject::tr("%1: %2 of %3 is outside the range of the data the formula is based on (%4), so the result is "
                      "an extrapolation.").arg(formulaName, inputName, valueText, rangeText) + "\n" + sourceText;
}

double IbuMethods::garetzHoppingRateFactor(double const totalIbusBeforeHoppingRateFactor,
                                           double const concentrationFactor) {
   //
   // HF = 1 + a × IBU, where a = CF / 260, and IBU = U / HF.  So HF = 1 + a × U / HF, ie HF² - HF - a × U = 0, whose
   // positive root is HF = (1 + sqrt(1 + 4 × a × U)) / 2.
   //
   double const aTimesU = std::max(0.0, concentrationFactor / 260.0 * totalIbusBeforeHoppingRateFactor);
   return (1.0 + std::sqrt(1.0 + 4.0 * aTimesU)) / 2.0;
}

double IbuMethods::recipeLevelIbus(double const originalGravity_sg, std::optional<double> const postBoilPh) {
   if (IbuMethods::formula != Ibu::Formula::Smph) {
      return 0.0;
   }
   //
   // SMPH malt polyphenols, per [Calculator] (cf [45] in Hosom's "A Summary of Factors Affecting IBUs").  Malt-derived
   // IBUs increase as the pH is lowered from what it would be with no pH adjustment, which [Calculator] takes to be
   // 5.75.  (The finings and filtering loss factors are 1.0 -- see comments on the Smph namespace.)
   //
   double const points = std::max(0.0, originalGravity_sg - 1.0) * 1000.0;
   double const pHFactor =
      (1.7348 * (Smph::unadjustedPh - postBoilPh.value_or(Smph::defaultPostBoilPh)) / 0.70) + 1.0;
   return points * 0.0190 * pHFactor;
}

double IbuMethods::smphPostBoilPh(double const preBoilPh, double const boilTime_mins) {
   // Per [Calculator] -- see comment in header
   return preBoilPh - (std::max(0.0, boilTime_mins) * 0.10 / 60.0);
}

std::vector<double> IbuMethods::smphDissolvedAlphaAcidsBeforeAdditions_ppm(
   std::vector<IbuMethods::KettleAlphaAcidAddition> const & additions,
   IbuMethods::IbuCalculationParms const & commonParms
) {
   std::vector<double> result(additions.size(), 0.0);

   //
   // Go through the additions in time order (ie largest minutesBeforeFlameout first), keeping the order of additions
   // made at the same time
   //
   std::vector<std::size_t> order(additions.size());
   for (std::size_t ii = 0; ii < order.size(); ++ii) {
      order[ii] = ii;
   }
   std::stable_sort(
      order.begin(),
      order.end(),
      [&additions](std::size_t const lhs, std::size_t const rhs) {
         return additions[lhs].minutesBeforeFlameout > additions[rhs].minutesBeforeFlameout;
      }
   );

   double const b = Smph::naturalCoolingRate(commonParms);
   double const boilingPoint_c = Smph::boilingPoint_c(commonParms);
   //
   // The dissolved alpha acids are depleted by isomerization, at rate k1, which depends on the temperature.  Before
   // flameout, we're at boiling.  After flameout, we follow the post-boil temperature profile.
   //
   auto depletionFactor = [&](double const fromMinutesBeforeFlameout, double const toMinutesBeforeFlameout) {
      double exponent = 0.0;
      if (fromMinutesBeforeFlameout > 0.0) {
         exponent += Smph::k1(boilingPoint_c + kelvinOffset) *
                     (fromMinutesBeforeFlameout - std::max(0.0, toMinutesBeforeFlameout));
      }
      double const postBoilStart_minutes = std::max(0.0, -fromMinutesBeforeFlameout);
      double const postBoilEnd_minutes   = std::max(0.0, -toMinutesBeforeFlameout  );
      if (postBoilEnd_minutes > postBoilStart_minutes) {
         double const duration_minutes = postBoilEnd_minutes - postBoilStart_minutes;
         int    const numSteps = std::max(1, static_cast<int>(std::ceil(duration_minutes / Smph::postBoilStep_minutes)));
         double const stepSize = duration_minutes / numSteps;
         for (int ii = 0; ii < numSteps; ++ii) {
            double const temp_c = IbuMethods::postBoilWortTemperature_c(postBoilStart_minutes + (ii + 0.5) * stepSize,
                                                                       commonParms.postBoilTemperatureProfile,
                                                                       b,
                                                                       boilingPoint_c);
            exponent += Smph::k1(temp_c + kelvinOffset) * stepSize;
         }
      }
      return std::exp(-exponent);
   };

   double dissolvedAlphaAcids_mg = 0.0;
   std::optional<double> previousMinutesBeforeFlameout = std::nullopt;
   for (std::size_t const idx : order) {
      auto const & addition = additions[idx];
      if (previousMinutesBeforeFlameout) {
         dissolvedAlphaAcids_mg *= depletionFactor(*previousMinutesBeforeFlameout, addition.minutesBeforeFlameout);
      }
      previousMinutesBeforeFlameout = addition.minutesBeforeFlameout;
      if (addition.kettleVolume_liters <= 0.0) {
         continue;
      }
      double const dissolved_ppm = dissolvedAlphaAcids_mg / addition.kettleVolume_liters;
      result[idx] = dissolved_ppm;
      dissolvedAlphaAcids_mg = Smph::dissolvedAfterAddition_ppm(
         dissolved_ppm, addition.alphaAcids_mg * Smph::hopFreshnessFactor / addition.kettleVolume_liters
      ) * addition.kettleVolume_liters;
   }

   return result;
}

namespace {
   /**
    * \brief Where a value falls on a \c UtilizationTable axis: we interpolate between the values at \c lower and
    *        \c upper, with \c fraction of the way from one to the other.  (For a step lookup, or outside the keys,
    *        \c lower and \c upper are the same and \c fraction is 0.)
    */
   struct AxisPosition {
      std::size_t lower;
      std::size_t upper;
      double      fraction;
   };

   AxisPosition positionOn(IbuMethods::UtilizationTable::Axis const & axis, double const value) {
      auto const & keys = axis.keys;
      std::size_t const last = keys.size() - 1;
      switch (axis.lookup) {
         case IbuMethods::UtilizationTable::Lookup::StepLowerBound: {
            // Last key that is <= value, or the first key if there isn't one
            std::size_t index = 0;
            for (std::size_t ii = 0; ii <= last && keys[ii] <= value; ++ii) {
               index = ii;
            }
            return {index, index, 0.0};
         }
         case IbuMethods::UtilizationTable::Lookup::StepUpperBound: {
            // First key that is >= value, or the last key if there isn't one
            for (std::size_t ii = 0; ii <= last; ++ii) {
               if (value <= keys[ii]) {
                  return {ii, ii, 0.0};
               }
            }
            return {last, last, 0.0};
         }
         case IbuMethods::UtilizationTable::Lookup::Linear: {
            if (value <= keys.front()) {
               return {0, 0, 0.0};
            }
            if (value >= keys.back()) {
               return {last, last, 0.0};
            }
            std::size_t index = 0;
            while (keys[index + 1] <= value) {
               ++index;
            }
            return {index, index + 1, (value - keys[index]) / (keys[index + 1] - keys[index])};
         }
      }
      Q_UNREACHABLE();
   }

   bool isValidAxis(IbuMethods::UtilizationTable::Axis const & axis) {
      if (axis.keys.empty()) {
         return false;
      }
      for (std::size_t ii = 1; ii < axis.keys.size(); ++ii) {
         if (axis.keys[ii] <= axis.keys[ii - 1]) {
            return false;
         }
      }
      return true;
   }
}

IbuMethods::UtilizationTable::UtilizationTable(Axis timeAxis, std::vector<double> values) :
   m_timeAxis   {std::move(timeAxis)},
   m_gravityAxis{std::nullopt},
   m_values     {} {
   Q_ASSERT(isValidAxis(this->m_timeAxis));
   Q_ASSERT(values.size() == this->m_timeAxis.keys.size());
   for (double const value : values) {
      this->m_values.push_back({value});
   }
   return;
}

IbuMethods::UtilizationTable::UtilizationTable(Axis timeAxis,
                                               Axis gravityAxis,
                                               std::vector<std::vector<double>> values) :
   m_timeAxis   {std::move(timeAxis   )},
   m_gravityAxis{std::move(gravityAxis)},
   m_values     {std::move(values     )} {
   Q_ASSERT(isValidAxis(this->m_timeAxis));
   Q_ASSERT(isValidAxis(*this->m_gravityAxis));
   Q_ASSERT(this->m_values.size() == this->m_timeAxis.keys.size());
   for ([[maybe_unused]] auto const & row : this->m_values) {
      Q_ASSERT(row.size() == this->m_gravityAxis->keys.size());
   }
   return;
}

double IbuMethods::UtilizationTable::lookUp(double const time_minutes, double const gravity_sg) const {
   AxisPosition const t = positionOn(this->m_timeAxis, time_minutes);
   AxisPosition const g = this->m_gravityAxis ? positionOn(*this->m_gravityAxis, gravity_sg) : AxisPosition{0, 0, 0.0};

   // Interpolate along the gravity axis for the two time rows, then along the time axis between them
   auto valueAtTimeRow = [&](std::size_t const row) {
      return this->m_values[row][g.lower] + g.fraction * (this->m_values[row][g.upper] - this->m_values[row][g.lower]);
   };
   double const lower = valueAtTimeRow(t.lower);
   double const upper = valueAtTimeRow(t.upper);
   return lower + t.fraction * (upper - lower);
}

Ibu::Breakdown IbuMethods::getIbuBreakdown(IbuMethods::IbuCalculationParms const & parms) {
   Ibu::Breakdown result = formulaInfo(IbuMethods::formula).calculate(parms);
   if (!IbuMethods::handlesHopForm(IbuMethods::formula)) {
      result *= genericHopFormFactor(parms.hopForm);
   }
   return result;
}

double IbuMethods::getIbus(IbuMethods::IbuCalculationParms const & parms) {
   return IbuMethods::getIbuBreakdown(parms).total();
}

namespace {
   //
   // Constants from Hosom's natural cooling curve, which is
   //
   //    T(t) = 53.70 * exp(-b * t) + 319.55
   //
   // where T is wort temperature in Kelvin and t is minutes since flameout.  So, in Celsius, the wort starts at 100.10°C
   // at flameout and tends towards 46.40°C.
   //
   double constexpr hosomCoolingAmplitude_c = 53.70;
   double constexpr hosomCoolingAsymptote_c = 319.55 - kelvinOffset;
   double constexpr hosomFlameoutTemp_c     = hosomCoolingAsymptote_c + hosomCoolingAmplitude_c;
   //! The boiling point for which the above constants hold (ie sea level)
   double constexpr hosomBoilingPoint_c     = 100.0;

   /**
    * \brief Natural cooling, per Hosom's curve, from a given starting temperature.  Because the curve is exponential,
    *        starting part-way along it just means scaling the amplitude.
    *
    *        If the wort boils below 100°C (eg at altitude), then, as in Hosom's calculators, the curve keeps the same
    *        shape (ie amplitude and rate) but is shifted down by the difference.
    */
   double naturalCooling_c(double const startTemp_c,
                           double const elapsed_minutes,
                           double const naturalCoolingRate_perMinute,
                           double const boilingPoint_c) {
      double const shift_c     = boilingPoint_c - hosomBoilingPoint_c;
      double const asymptote_c = hosomCoolingAsymptote_c + shift_c;
      // If we're already at or below the asymptote, we just assume the temperature stays where it is
      if (startTemp_c <= asymptote_c) {
         return startTemp_c;
      }
      //
      // Anything at or above (nominal) boiling, we treat as starting from flameout on Hosom's curve.  (Otherwise
      // starting at exactly 100°C would give very slightly different results from Hosom's own formula.)
      //
      double const effectiveStartTemp_c =
         (startTemp_c >= boilingPoint_c) ? hosomFlameoutTemp_c + shift_c : startTemp_c;
      return asymptote_c +
             (effectiveStartTemp_c - asymptote_c) * exp(-naturalCoolingRate_perMinute * elapsed_minutes);
   }
}

double IbuMethods::naturalCoolingRate(double const postBoilVolume_liters,
                                      double const kettleInternalDiameter_cm,
                                      double const kettleOpeningDiameter_cm) {
   double const surfaceArea_cm2   = circleAreaFromRadius(kettleInternalDiameter_cm/2.0);
   double const openingArea_cm2   = circleAreaFromRadius(kettleOpeningDiameter_cm /2.0);
   double const effectiveArea_cm2 = sqrt(surfaceArea_cm2 * openingArea_cm2);
   return (0.0002925 * effectiveArea_cm2 / postBoilVolume_liters) + 0.00538;
}

double IbuMethods::relativeUtilization(double const temp_c) {
   double const temp_degK = temp_c + kelvinOffset;
   return 2.39e11 * exp(-9773.0 / temp_degK);
}

double IbuMethods::postBoilWortTemperature_c(double const minutesSinceFlameout,
                                             std::vector<Boil::PostBoil::TemperatureSegment> const & profile,
                                             double const naturalCoolingRate_perMinute,
                                             double const boilingPoint_c) {
   // The wort can't be hotter than boiling (so eg a profile segment "at boiling" means at the boiling point)
   auto atMostBoiling = [boilingPoint_c](double const temp_c) { return std::min(temp_c, boilingPoint_c); };
   double elapsed_minutes = std::max(0.0, minutesSinceFlameout);
   // At flameout, we are at boiling
   double temp_c = boilingPoint_c;
   for (auto const & segment : profile) {
      if (elapsed_minutes <= segment.duration_minutes) {
         if (segment.naturalCooling) {
            return atMostBoiling(std::max(segment.endTemp_c,
                                          naturalCooling_c(segment.startTemp_c,
                                                           elapsed_minutes,
                                                           naturalCoolingRate_perMinute,
                                                           boilingPoint_c)));
         }
         if (segment.duration_minutes <= 0.0) {
            return atMostBoiling(segment.endTemp_c);
         }
         double const startTemp_c = segment.startsAtPreviousTemp ? temp_c : segment.startTemp_c;
         return atMostBoiling(startTemp_c +
                              (segment.endTemp_c - startTemp_c) * elapsed_minutes / segment.duration_minutes);
      }
      elapsed_minutes -= segment.duration_minutes;
      if (segment.naturalCooling) {
         temp_c = std::max(segment.endTemp_c,
                           naturalCooling_c(segment.startTemp_c,
                                            segment.duration_minutes,
                                            naturalCoolingRate_perMinute,
                                            boilingPoint_c));
      } else {
         temp_c = segment.endTemp_c;
      }
      temp_c = atMostBoiling(temp_c);
   }
   // Beyond the end of the profile, we assume natural cooling
   return naturalCooling_c(temp_c, elapsed_minutes, naturalCoolingRate_perMinute, boilingPoint_c);
}