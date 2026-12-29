/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * calculations/Algorithms.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Eric Tamme <etamme@gmail.com>
 *   • Matt Young <mfsy@yahoo.com>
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
#include "calculations/Algorithms.h"

#include <algorithm> // Of course, we stand on the shoulders of the standard library, rather than reinvent the wheel
#include <cmath>

#include <QDebug>
#include <QVector>

#include "measurement/PhysicalConstants.h"
#include "measurement/SucroseConversion.h"
#include "measurement/Unit.h"

namespace {

   double constexpr ROOT_PRECISION = 0.0000001;

   /**
    * \brief returns base^pow for the special case when pow is a positive integer
    *        (The more general case is already covered by pow() in the standard library.)
    */
   double intPow(double const base, unsigned int pow) {
      double ret = 1;
      for(; pow > 0; pow--) {
         ret *= base;
      }
      return ret;
   }

   /**
    * This struct and \c gravityDifferenceFactors are used for the ABV calculation in \c Algorithms::abvFromOgAndFg
    * It's a straight lift of the table at
    * https://www.gov.uk/government/publications/excise-notice-226-beer-duty/excise-notice-226-beer-duty--2#calculation-strength
    * except that we've multiplied the OG differences by 10 so we can represent them as integers
    */
   struct AbvFactorForGravityDifference {
      int excessGravityDiffx10_Min;
      int excessGravityDiffx10_Max;
      double pctAbv_Min;
      double pctAbv_Max;
      double factorToUse;
   };
   QVector<AbvFactorForGravityDifference> const gravityDifferenceFactors {
      { 00,   69,  0.0,  0.8, 0.125},
      { 70,  104,  0.8,  1.3, 0.126},
      {105,  172,  1.3,  2.1, 0.127},
      {173,  261,  2.2,  3.3, 0.128},
      {262,  360,  3.3,  4.6, 0.129},
      {361,  465,  4.6,  6.0, 0.130},
      {466,  571,  6.0,  7.5, 0.131},
      {572,  679,  7.5,  9.0, 0.132},
      {680,  788,  9.0, 10.5, 0.133},
      {789,  897, 10.5, 12.0, 0.134},
      {898, 1007, 12.0, 13.6, 0.135}
   };

   /**
    * \brief Below the start of the sucrose conversion table (0°Bx = SG 1.00000), we extrapolate linearly, using the
    *        slope of the first part of the table.  We take the slope over the first 2°Bx (20 rows) rather than just the
    *        first row, because the table's specific gravities are rounded to 5 decimal places, which makes the slope
    *        of any single 0.1°Bx step noticeably imprecise.  Over 2°Bx, the curvature of the relationship is
    *        negligible.
    *
    *        This gives 0.2564°Bx per "gravity point" (0.001 SG).  (The cubic formula we used to use for Plato gives
    *        similar values in this region: at SG 0.990 the two differ by about 0.05°P.)
    */
   double sucroseTableExtrapolationSlope_brixPerSg() {
      static double const slope = [](){
         Measurement::SucroseConversion const & first = Measurement::sucroseConversions[0];
         Measurement::SucroseConversion const & other = Measurement::sucroseConversions[20];
         return (other.degreesBrix - first.degreesBrix) / (other.apparentSgAt2020C - first.apparentSgAt2020C);
      }();
      return slope;
   }

   /**
    * \brief Diastatic power below which we don't use the standard conversion formula, in degrees Lintner and in the
    *        corresponding (per that formula) number of Windisch-Kolbach units.  See comments in
    *        \c Algorithms::LintnerToWindischKolbach.
    */
   constexpr double standardWindischKolbachFormulaMin_lintner = 20.0;
   constexpr double standardWindischKolbachFormulaMin_wk      = 3.5 * standardWindischKolbachFormulaMin_lintner - 16.0;

   /**
    * \brief Extension of std::lower_bound to find an interpolated conversion in a sorted range
    *
    * \param first As \c std::lower_bound, first \c T in the sorted range
    * \param last  Different from \c std::lower_bound, last \c T in the sorted range
    * \param value As \c std::lower_bound, a \c T struct containing the value to convert
    * \param getFrom Lambda to extract the "from" value from a struct of the type \c T
    * \param getTo Lambda to extract the "to" value from a struct of the type \c T
    * \param whatFrom Description for logging of what we're converting from
    * \param whatTo   Description for logging of what we're converting from
    *
    *        We use straight-line interpolation between neighbouring points.  For the sucrose conversion table, this is
    *        far more accurate than the table itself: with points every 0.1°Bx, the error from interpolating linearly is
    *        of the order of 10⁻⁸ SG, whereas the table's specific gravities are rounded to 5 decimal places (ie ±5×10⁻⁶
    *        SG).  A higher-order interpolation would mostly just reproduce the rounding noise.  It is also how such
    *        tables were constructed in the first place: eg National Bureau of Standards Letter Circular LC 770
    *        (https://nvlpubs.nist.gov/nistpubs/Legacy/LC/nbslettercircular770.pdf) says that, in its table, "the values
    *        for the fractional degrees Brix were obtained by straight-line interpolation between the computed values
    *        for whole degrees".
    */
   template<class ForwardIt, class T, class GetFrom, class GetTo>
   double interpolatedConversion(ForwardIt first,
                                 ForwardIt last,
                                 T const & value,
                                 GetFrom getFrom,
                                 GetTo getTo,
                                 char const * const whatFrom,
                                 char const * const whatTo) {
      auto const firstLarger = std::lower_bound(
         first,
         last + 1,
         value,
         [& getFrom](T const & lhs, T const & rhs) {return getFrom(lhs) < getFrom(rhs);}
      );

      if (firstLarger == last + 1) {
         // We're off the end of the array
         qWarning() <<
            Q_FUNC_INFO << whatFrom << getFrom(value) << "too large to convert to " << whatTo <<
            " so using max value of" << getTo(*last);
         return getTo(*last);
      }

      // The lower bound is the first element that does not satisfy "element < value" (where value is what we're searching
      // for.
      Q_ASSERT(getFrom(*firstLarger) >= getFrom(value));

      // If we found an exact match, then return that
      if (getFrom(*firstLarger) == getFrom(value)) {
         return getTo(*firstLarger);
      }

      if (firstLarger == first) {
         qWarning() <<
            Q_FUNC_INFO << whatFrom << getFrom(value) << "too small to convert to " << whatTo <<
            " so using min value of" << getTo(*first);
         return getTo(*first);
      }

      // Since firstLarger is the first element not to satisfy element < value, its predecessor must, by definition,
      // satisfy this
      auto const lastSmaller = firstLarger - 1;
      Q_ASSERT(getFrom(*lastSmaller) < getFrom(value));

      // Now we just do a linear interpolation
      // positionInRange will be between 0 and 1 and tells us, in relative terms, where the supplied SG is in relation to
      // lastSmaller and firstLarger.  Eg 0.5 would mean it was exactly half-way between the two.
      Q_ASSERT(getFrom(*lastSmaller) < getFrom(*firstLarger));

      // NB: No logging here, as this is called a lot (eg for every SG <-> Plato conversion)
      double const positionInRange =
         (getFrom(value) - getFrom(*lastSmaller)) / (getFrom(*firstLarger) - getFrom(*lastSmaller));

      Q_ASSERT(positionInRange >= 0.0);
      Q_ASSERT(positionInRange <= 1.0);

      return positionInRange * (getTo(*firstLarger) - getTo(*lastSmaller)) + getTo(*lastSmaller);
   }

}

Polynomial::Polynomial() :
   m_coeffs() {
   return;
}

Polynomial::Polynomial(Polynomial const & other) :
   m_coeffs(other.m_coeffs) {
   return;
}

Polynomial::Polynomial(size_t order) :
   m_coeffs(order + 1, 0.0) {
   return;
}

Polynomial::Polynomial(double const * coeffs, size_t order) :
   m_coeffs(coeffs, coeffs + order + 1) {
   return;
}

Polynomial & Polynomial::operator<<(double coeff) {
   m_coeffs.push_back(coeff);
   return *this;
}

size_t Polynomial::order() const {
   return m_coeffs.size()-1;
}

double Polynomial::operator[](size_t n) const {
   Q_ASSERT( n <= m_coeffs.size() );
   return m_coeffs[n];
}

double & Polynomial::operator[] (size_t n) {
   Q_ASSERT( n < m_coeffs.size() );
   return m_coeffs[n];
}

double Polynomial::eval(double x) const {
   double ret = 0.0;

   for(size_t i = order(); i > 0; --i) {
      ret += m_coeffs[i] * intPow( x, i );
   }
   ret += m_coeffs[0];

   return ret;
}

double Polynomial::rootFind( double x0, double x1 ) const {
   double guesses[] = { x0, x1 };
   double newGuess = x0;
   double maxAllowableSeparation = qAbs( x0 - x1 ) * 1e3;

   while( qAbs( guesses[0] - guesses[1] ) > ROOT_PRECISION ) {
      newGuess = guesses[1] - (guesses[1] - guesses[0]) * eval(guesses[1]) / ( eval(guesses[1]) - eval(guesses[0]) );

      guesses[0] = guesses[1];
      guesses[1] = newGuess;

      if( qAbs( guesses[0] - guesses[1] ) > maxAllowableSeparation ) {
         return HUGE_VAL;
      }
   }

   return newGuess;
}

//======================================================================================================================

double Algorithms::round(double const value, int const precision) {
   double const powerOfTen = std::pow(10, precision);
   return std::round(value * powerOfTen) / powerOfTen;
}

double Algorithms::SG_20C20C_toPlato(double const sg) {
   //
   // Degrees Plato and degrees Brix are both percent sucrose by mass.  The difference is only in which published table
   // of sucrose solution densities you use, and the Brix tables we use were themselves built from Plato's density
   // measurements -- see eg National Bureau of Standards Letter Circular LC 770
   // (https://nvlpubs.nist.gov/nistpubs/Legacy/LC/nbslettercircular770.pdf), which says the table there is "based on
   // the density values of Plato, which are considered the most reliable of those available", and
   // https://en.wikipedia.org/wiki/Brix for the history of the various tables.
   //
   // So we use the same conversion, based on the USDA sucrose conversion table, for both.  (We used to use a cubic
   // best-fit formula for Plato.  This agreed with the table to within about 0.005°P between SG 1.000 and 1.100, but
   // diverged by up to 0.07°P at higher gravities.)
   //
   return Algorithms::SgAt20CToBrix(sg);
}

double Algorithms::PlatoToSG_20C20C(double const plato) {
   // See comment in SG_20C20C_toPlato above
   return Algorithms::BrixToSgAt20C(plato);
}

double Algorithms::LintnerToWindischKolbach(double const lintner) {
   //
   // Windisch-Kolbach units are the amount of maltose formed, in 30 minutes at 20°C, by the enzymes from 100g of malt --
   // see https://en.wikipedia.org/wiki/Windisch%E2%80%93Kolbach_unit and
   // https://www.mebak.org/en/methode/r-200-23-031/diastatic-power-of-malt/2675.  So, 0 WK means no diastatic power, the
   // same as 0 Lintner, and negative values are meaningless.
   //
   // The standard conversion is WK = 3.5 × Lintner - 16.  This is what the European Brewery Convention (EBC) gives in its
   // method for measuring diastatic power -- see
   // https://brewingscience.de/index.php/brewingscience/article/download/439/337/836.  However, it can't be correct for
   // very low values, as it gives negative numbers below about 4.6 Lintner.
   //
   // As far as we know, there is no published low-range dataset that supports a better formula for barley malt.  (There
   // is one for sorghum malt, at https://cdn.aussiehomebrewer.com/attach/6/6029-G-2004-1229-210.pdf.  It is consistent
   // with a straight line through 0, but the slope is very different from that of the standard formula, so we can't use
   // it for other malts.)  So, for low values, we just use a straight line between 0 and the standard formula.  This
   // ensures that we never convert to a negative number, and that, whatever the value, we can convert it back again.
   //
   // The point at which we switch over is our own choice.  It is the lowest non-zero diastatic power of the malts in our
   // default content.  Real malts are nearly always either above this or have no diastatic power at all.
   //
   return lintner >= standardWindischKolbachFormulaMin_lintner ?
      3.5 * lintner - 16.0 :
      lintner * standardWindischKolbachFormulaMin_wk / standardWindischKolbachFormulaMin_lintner;
}

double Algorithms::WindischKolbachToLintner(double const windischKolbach) {
   // See comment in LintnerToWindischKolbach above
   return windischKolbach >= standardWindischKolbachFormulaMin_wk ?
      (windischKolbach + 16.0) / 3.5 :
      windischKolbach * standardWindischKolbachFormulaMin_lintner / standardWindischKolbachFormulaMin_wk;
}

double Algorithms::SgAt20CToBrix(double const sg) {
   //
   // Strictly, Brix (or Plato) is "the sugar content of an aqueous solution", so a specific gravity below 1.000 does not
   // correspond to any amount of sugar.  However, fully-fermented beer often has an apparent specific gravity below
   // 1.000 (because alcohol is less dense than water), and brewers (and formulae such as Balling's) use the
   // corresponding negative "apparent extract".  So, below the start of the table, we extrapolate -- see
   // sucroseTableExtrapolationSlope_brixPerSg.
   //
   Measurement::SucroseConversion const & firstRow = Measurement::sucroseConversions[0];
   if (sg < firstRow.apparentSgAt2020C) {
      return firstRow.degreesBrix + (sg - firstRow.apparentSgAt2020C) * sucroseTableExtrapolationSlope_brixPerSg();
   }

   //
   // A lot of people use the Wikipedia conversion formula from specific gravity to Brix (well, the more accurate of the
   // two offered on https://en.wikipedia.org/wiki/Brix.  See eg
   // https://beermaverick.com/brix-plato-specific-gravity-converter/).
   //
   // Note that Wikipedia says this formula "should not be used above S = 1.17874 (40 °Bx)".
   //
   // You can simplify the calculation by using Horner's method (https://en.wikipedia.org/wiki/Horner%27s_method) to
   // evaluate the formula (as offered at
   // https://www.vcalc.com/wiki/MichaelBartmess/Degrees+Brix%2C+Bx%2C+to+SG and in various other places) to give code
   // as follows:
   //
   //    if (sg <= 1.17874) {
   //       return ((182.4601*sg - 775.6821)*sg + 1262.7794)*sg - 669.5622;
   //    }
   //
   // There is a different formula (brix = 143.254 * sg^3 - 648.670 * sg^2 + 1125.805 * sg - 620.389) at
   // https://www.vinolab.hr/calculator/gravity-density-sugar-conversions-en19, that is "based on an expression from a
   // polynomial fit to a large data set", but it doesn't say what data set was used.  I don't know whether that's more
   // or less accurate than the Wikipedia formula.
   //
   // In either case, such formulae are a "best fit curve" to observed data.  Since we have 800 points of observed data,
   // we can do something more accurate.  We search that data and either find an exact match or we find the two nearest
   // values above and below the one we are looking for, and we then do a linear interpolation on those.  Effectively,
   // we're drawing straight lines between all the observed data points.  For the number of points we have, I think it's
   // a good approximation.
   //


   //
   // The zeros in searchingFor are dummy values.  We need the struct for std::lower_bound below
   //
   // The advantage of using std::lower_bound over std::find_if is that, provided you give it random-access iterators,
   // the former does O(log N) binary search rather than O(N) linear search.
   //
   Measurement::SucroseConversion const searchingFor{0, 0, sg};
   return interpolatedConversion(
      &Measurement::sucroseConversions[0],
      &Measurement::sucroseConversions[Measurement::sucroseConversions_size - 1],
      searchingFor,
      [](Measurement::SucroseConversion const & value) {return value.apparentSgAt2020C; },
      [](Measurement::SucroseConversion const & value) {return value.degreesBrix; },
      "Specific gravity",
      "Brix"
   );
}

double Algorithms::BrixToSgAt20C(double const brix) {
   //
   // Converting Brix to Specific Gravity is "just" the inverse of SgAt20CToBrix()
   //
   // If we were taking the formulaic approach, we might think of algebraically finding the inverse of the "best fit"
   // cubic function.  However, doing this directly would give something horrifically unwieldy.  Eg, if you ask
   // Wolfram Alpha (https://www.wolframalpha.com/) for the inverse function of
   //    y = ((182.4601*x - 775.6821)*x + 1262.7794)*x - 669.5622
   // it gives you:
   //    y = 1.41708 - 2.63482×10^-7 (
   //           4.46934×10^6 sqrt(1.12359×10^21 x^2 - 1.8305×10^23 x + 1.14483×10^25)
   //           - 1.49813×10^17 x + 1.22034×10^19
   //        )^(1/3) + (1.13417×10^6) / (
   //          4.46934×10^6 sqrt(1.12359×10^21 x^2 - 1.8305×10^23 x + 1.14483×10^25) - 1.49813×10^17 x + 1.22034×10^19
   //        )^(1/3)
   // as the simpler of two answers!
   //
   // Apparently, according to BYO Magazine, there is also SG = (Brix / (258.6-((Brix / 258.2)*227.1))) + 1, but I've
   // only found indirect reference to that at https://www.brewersfriend.com/brix-converter/
   // The same formula is offered at https://brucrafter.com/convert-brix-to-sg/
   //
   // We could use an approximate method to find the roots of the "best fit" cubic function:
   //
   //    Polynomial sgToBrixFormula {
   //       Polynomial() << -669.5622 << 1262.7794 << -775.6821 << 182.4601
   //    };
   //    sgToBrixFormula[0] -= brix;
   //    return sgToBrixFormula.rootFind(minPlausibleSpecificGravity, maxPlausibleSpecificGravity);
   //
   // However, instead, we use the same approach as in SgAt20CToBrix of interpolating the USDA observed data.  Because
   // we interpolate linearly between the same pairs of points in both directions, the two functions are exact inverses
   // of each other (to within floating-point rounding).
   //
   // As in SgAt20CToBrix, we extrapolate below the start of the table, which here means negative Brix.
   //
   Measurement::SucroseConversion const & firstRow = Measurement::sucroseConversions[0];
   if (brix < firstRow.degreesBrix) {
      return firstRow.apparentSgAt2020C + (brix - firstRow.degreesBrix) / sucroseTableExtrapolationSlope_brixPerSg();
   }

   Measurement::SucroseConversion const searchingFor{0, brix, 0};

   return interpolatedConversion(
      &Measurement::sucroseConversions[0],
      &Measurement::sucroseConversions[Measurement::sucroseConversions_size - 1],
      searchingFor,
      [](Measurement::SucroseConversion const & value) {return value.degreesBrix; },
      [](Measurement::SucroseConversion const & value) {return value.apparentSgAt2020C; },
      "Brix",
      "Specific gravity"
   );


}

double Algorithms::platoFromSugarMassAndWortVolume(double const sugar_kg, double const wort_l) {
   //
   // We used to estimate this by assuming that the volume of the wort was the volume of the water plus the volume of
   // the sugar (as solid sucrose, ie mass / 1.587 kg/L), and that water weighs 1 kg/L.  That was a good approximation
   // (within 0.0002 SG for typical worts), but it's better to use the same calculation as everywhere else.
   //
   return Algorithms::WortComposition::fromExtractAndVolume(sugar_kg, wort_l).plato();
}

double Algorithms::refractiveIndex(double plato) {
   // Implements the method found at:
   // http://primetab.com/formulas.html
   return 1.33302 + 0.001427193*plato + 0.000005791157*plato*plato;
}

double Algorithms::Balling::realExtract_plato(double const originalExtract_plato, double const apparentExtract_plato) {
   return (0.1808 * originalExtract_plato) + (0.8192 * apparentExtract_plato);
}

double Algorithms::Balling::alcoholByWeight_pct(double const originalExtract_plato, double const realExtract_plato) {
   double constexpr massLostPer100gOfWort = (Balling::co2PerEthanol + Balling::yeastPerEthanol) / 100.0;
   return (originalExtract_plato - realExtract_plato) /
          (Balling::extractPerEthanol - (massLostPer100gOfWort * originalExtract_plato));
}

Algorithms::WortComposition Algorithms::WortComposition::fromSgAndVolume(double const sg, double const volume_l) {
   // Plato is the percentage, by mass, of extract in the wort
   double const wortMass_kg = sg * PhysicalConstants::Density::water_kgL * volume_l;
   double const extract_kg  = wortMass_kg * Algorithms::SG_20C20C_toPlato(sg) / 100.0;
   return WortComposition{.extract_kg = extract_kg, .water_kg = wortMass_kg - extract_kg};
}

Algorithms::WortComposition Algorithms::WortComposition::fromExtractAndVolume(double const extract_kg,
                                                                              double const volume_l) {
   if (extract_kg <= 0.0 || volume_l <= 0.0) {
      // No sugar means water.  No volume means nothing.
      return WortComposition::fromSgAndVolume(1.0, std::max(volume_l, 0.0));
   }
   //
   // The extract in a given volume of wort increases with specific gravity (since both the Plato value and the mass of
   // the wort increase), so we can find the right specific gravity by bisection.  The range is from water (SG 1.000)
   // up to the end of the sucrose conversion table.  60 iterations is more than enough to get down to the limit of
   // double precision.
   //
   double lowSg  = 1.0;
   double highSg = Measurement::sucroseConversions[Measurement::sucroseConversions_size - 1].apparentSgAt2020C;
   if (WortComposition::fromSgAndVolume(highSg, volume_l).extract_kg < extract_kg) {
      qWarning() <<
         Q_FUNC_INFO << extract_kg << "kg of extract in" << volume_l << "L is beyond the sucrose conversion table";
      lowSg = highSg;
   }
   for (int ii = 0; ii < 60 && lowSg < highSg; ++ii) {
      double const midSg = (lowSg + highSg) / 2.0;
      if (WortComposition::fromSgAndVolume(midSg, volume_l).extract_kg < extract_kg) {
         lowSg = midSg;
      } else {
         highSg = midSg;
      }
   }
   double const wortMass_kg = lowSg * PhysicalConstants::Density::water_kgL * volume_l;
   return WortComposition{.extract_kg = extract_kg, .water_kg = wortMass_kg - extract_kg};
}

double Algorithms::WortComposition::mass_kg() const {
   return this->extract_kg + this->water_kg;
}

double Algorithms::WortComposition::plato() const {
   double const totalMass_kg = this->mass_kg();
   // Rather than divide by zero, we say that no wort has a concentration of 0°P, like water
   if (totalMass_kg <= 0.0) {
      return 0.0;
   }
   return 100.0 * this->extract_kg / totalMass_kg;
}

double Algorithms::WortComposition::sg() const {
   return Algorithms::PlatoToSG_20C20C(this->plato());
}

double Algorithms::WortComposition::volume_l() const {
   return this->mass_kg() / (this->sg() * PhysicalConstants::Density::water_kgL);
}

Algorithms::WortComposition Algorithms::WortComposition::withWaterAdded(double const water_l) const {
   return WortComposition{
      .extract_kg = this->extract_kg,
      .water_kg   = this->water_kg + (water_l * PhysicalConstants::Density::water_kgL)
   };
}

double Algorithms::WortComposition::waterToAddForSg_l(double const targetSg) const {
   double const targetPlato = Algorithms::SG_20C20C_toPlato(targetSg);
   if (targetPlato <= 0.0) {
      return 0.0;
   }
   // Extract mass is unchanged, so the target total mass is extract / (target Plato / 100)
   double const targetMass_kg = 100.0 * this->extract_kg / targetPlato;
   return (targetMass_kg - this->mass_kg()) / PhysicalConstants::Density::water_kgL;
}

double Algorithms::abvFromOgAndFg(double og, double fg) {
   // Assert the parameters were supplied in the right order by checking that FG cannot by higher than OG
   Q_ASSERT(og >= fg);

   //
   // Previously, in different places in the code, we either used a very rough rule of thumb:
   //
   //    double calculatedABV_pct = (og - fg) * 130
   //
   // or we used the FALLBACK METHOD described below.
   //
   // The current calculation method we use comes from the UK Laboratory of the Government Chemist.  It is what HM
   // Revenue and Customs (HMRC) encourage UK microbreweries to use to calculate ABV if they have "no or minimal
   // laboratory facilities" and is described here:
   // https://www.gov.uk/government/publications/excise-notice-226-beer-duty/excise-notice-226-beer-duty--2#calculation-strength.
   // (Larger breweries in the UK are expected to use distillation analysis per
   // https://www.gov.uk/government/publications/excise-notice-226-beer-duty/excise-notice-226-beer-duty--2#distillation-analysis
   // or any method producing the same results.)
   //
   // AIUI this method is more accurate than the simpler formulas more traditionally proposed to homebrewers.  That
   // said, it is not intended to give results accurate to more than one decimal place.  HMRC say "For duty purposes ...
   // the percentage of alcohol by volume (ABV) in the beer ... should be expressed to one decimal place, for example,
   // 4.19% ABV becomes 4.1% ABV. Ignore figures after the first decimal place."  (See
   // https://www.gov.uk/government/publications/excise-notice-226-beer-duty/excise-notice-226-beer-duty--2#alcohol-strength)
   //

   //
   // It's worth reiterating some definitions here.  Although OG and FG are often expressed in terms of SPECIFIC GRAVITY
   // (see https://en.wikipedia.org/wiki/Relative_density), the definition HMRC will almost certainly be using is in
   // terms of EXCESS GRAVITY.  Per https://beerandbrewing.com/dictionary/c9EBwhgZpA/: "Original gravity is expressed as
   // the density above that of distilled water and in the UK is called the excess gravity. Water is deemed to have a
   // density at STP of 1.000.  If the wort density is 1.048, it will have 48° of excess gravity and an OG of 48.
   //    "Internationally, different units are used to express OG that are unique to the brewing industry and include
   // degrees Plato, degrees Balling, or percent dry matter of the wort, Brix % (for sucrose only). ... The numerical
   // figure for these units approximates one-quarter of the excess gravity. In the example above 48/4 = 12% dry matter
   // by weight or 12° Balling or 12° Plato."
   //
   // First convert our OG and FG from specific gravity to excess gravity (which is what we call "gravity points" -- see
   // Measurement::Units::gravityPoints), then take the the difference and round it to
   // one decimal place.  Except do everything ×10 because it makes the subsequent look-up easier.
   //
   int excessGravityDiffx10 = std::round(10.0 * (Measurement::Units::gravityPoints.fromCanonical(og) -
                                                Measurement::Units::gravityPoints.fromCanonical(fg)));
   double const excessGravityDiff = excessGravityDiffx10 / 10.0;
   qDebug() <<
      Q_FUNC_INFO << "OG (as SG) =" << og << ", FG (as SG) =" << fg << ", excess gravity diff =" << excessGravityDiff <<
      "(×10 =" << excessGravityDiffx10 << ")";

   //
   // Working to one decimal place and multiplying by 10 means we're working with integers for the excess gravity
   // difference, which makes everything simple for this lookup, and means we don't have to think about floating point
   // rounding errors.
   //
   auto const matchingGravityDifferenceRec = std::find_if(
      gravityDifferenceFactors.cbegin(),
      gravityDifferenceFactors.cend(),
      [excessGravityDiffx10](AbvFactorForGravityDifference const & rec) {
         return (rec.excessGravityDiffx10_Min <= excessGravityDiffx10 &&
                 excessGravityDiffx10 <= rec.excessGravityDiffx10_Max);
      }
   );

   //
   // FALLBACK METHOD
   //
   // From http://www.brewersfriend.com/2011/06/16/alcohol-by-volume-calculator-updated/:
   //    "[This] formula, and variations on it, comes from Ritchie Products Ltd, (Zymurgy, Summer 1995, vol. 18, no. 2)
   //    Michael L. Hall’s article Brew by the Numbers: Add Up What’s in Your Beer, and Designing Great Beers by
   //    Daniels.
   //    ...
   //    The relationship between the change in gravity, and the change in ABV is not linear. All these equations are
   //    approximations."
   //
   double const abvByFallbackMethod = (76.08 * (og - fg) / (1.775 - og)) * (fg / 0.794);

   if (matchingGravityDifferenceRec == gravityDifferenceFactors.cend()) {
      qCritical() <<
         Q_FUNC_INFO << "Could not find gravity difference record for difference of " <<
         (excessGravityDiffx10 / 10.0) << "so using fallback method";
      return abvByFallbackMethod;
   }

   double const abvByHmrcMethod = excessGravityDiff * matchingGravityDifferenceRec->factorToUse;

   qDebug() <<
      Q_FUNC_INFO << "ABV old method:" << abvByFallbackMethod << "% , new method:" << abvByHmrcMethod << "% (used factor" <<
      matchingGravityDifferenceRec->factorToUse << "and should be in range" <<
      matchingGravityDifferenceRec->pctAbv_Min << "% -" << matchingGravityDifferenceRec->pctAbv_Max << "%)";

   // The tables from UK HMRC have some sanity-check data, so let's use it!
   if (abvByHmrcMethod < matchingGravityDifferenceRec->pctAbv_Min ||
       abvByHmrcMethod > matchingGravityDifferenceRec->pctAbv_Max) {
      qWarning() <<
         Q_FUNC_INFO << "Calculated ABV of" << abvByHmrcMethod << "% is outside expected range (" <<
         matchingGravityDifferenceRec->pctAbv_Min << "% -" << matchingGravityDifferenceRec->pctAbv_Max << "%)";
   }

   return abvByHmrcMethod;
}

double Algorithms::correctSgForTemperature(double const measuredGravity_sg,
                                           double const readingTemp_c,
                                           double const calibrationTemp_c) {
   //
   // Typically older hydrometers are calibrated to 15°C and newer ones to 20°C
   //
   // From https://www.vinolab.hr/calculator/hydrometer-temperature-correction-en31,
   // http://www.straighttothepint.com/hydrometer-temperature-correction/ and
   // https://homebrew.stackexchange.com/questions/4137/temperature-correction-for-specific-gravity we have the
   // following formula for temperatures in Fahrenheit:
   //
   //   corrected-reading = measured-reading * (
   //     (1.00130346 - (0.000134722124 * tr) + (0.00000204052596 * tr^2) - (0.00000000232820948 * tr^3)) /
   //     (1.00130346 - (0.000134722124 * tc) + (0.00000204052596 * tc^2) - (0.00000000232820948 * tc^3))
   //   )
   // Where:
   //    tr = temperature at time of reading
   //    tc = calibration temperature of hydrometer
   //
   // All these sorts of formulae are derived from fitting a polynomial to observed results.  (See
   // https://onlinelibrary.wiley.com/doi/pdf/10.1002/j.2050-0416.1970.tb03327.x for a rather old example.)  Hence the
   // use of non-SI units -- because the people in question were working in Fahrenheit.
   //
   double const tr = Measurement::Units::fahrenheit.fromCanonical(readingTemp_c);
   double const tc = Measurement::Units::fahrenheit.fromCanonical(calibrationTemp_c);

   double const correctedGravity_sg = measuredGravity_sg * (
      (1.00130346 - 0.000134722124 * tr + 0.00000204052596 * intPow(tr,2) - 0.00000000232820948 * intPow(tr,3)) /
      (1.00130346 - 0.000134722124 * tc + 0.00000204052596 * intPow(tc,2) - 0.00000000232820948 * intPow(tc,3))
   );

   qDebug() <<
     Q_FUNC_INFO << measuredGravity_sg << "SG measured @" << readingTemp_c << "°C (" << tr << "°F) "
     "on hydrometer calibrated at" << calibrationTemp_c << "°C (" << tc << "°F) is corrected to" <<
     correctedGravity_sg << "SG";

   return correctedGravity_sg;
}