/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * calculations/ColorMethods.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Mattias Måhl <mattias@kejsarsten.com>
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
#include "calculations/ColorMethods.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <QColor>
#include <QDebug>
#include <QString>
#include <QObject>
#include <qglobal.h> // For Q_ASSERT and Q_UNREACHABLE

#include "config/PersistentSettings.h"

namespace {
   //
   // https://babblehomebrewers.wordpress.com/wp-content/uploads/2015/06/estimating-beer-color.pdf and
   // https://byo.com/images/28-33_Beer_Color.pdf both give:
   //    SRM = 1.49 × (MCU ^ 0.69)
   //
   // However, https://beersmith.com/forum/index.php?threads/how-beersmith-calculates-recipe-srm.6244/ and
   // http://brewwiki.com/index.php/Estimating_Color give:
   //    SRM = 1.4922 × (MCU ^ 0.6859)
   //
   double morey(double const mcu) {
      return 1.4922 * pow( mcu, 0.6859 );
   }

   // From Palmer's "How to Brew"
   double daniel(double const mcu) {
      return 0.2 * mcu + 8.4;
   }

   // From Palmer's "How to Brew"
   double mosher(double const mcu) {
      return 0.3 * mcu + 4.7;
   }

   //
   // Data for converting a beer color to something we can show on screen.  See comment in ColorMethods.h for the
   // model.
   //
   // Both SRM and EBC are defined as a multiple of the absorbance at 430 nm measured over a 1 cm path:
   //    SRM = 12.7 × A₄₃₀
   //    EBC = 25.0 × A₄₃₀
   //
   double constexpr srmPerAbsorbance = 12.7;

   //
   // A. J. deLange's approximation of the "average" beer spectrum gives the absorption at any wavelength, relative to
   // that at 430 nm, as the sum of two exponentials decaying away from 430 nm.  See:
   //    • A. J. deLange, "Color", chapter 11 of "Brewing Materials and Processes", Elsevier, 2016, pp. 199-249,
   //      https://doi.org/10.1016/B978-0-12-799954-8.00011-3
   //    • https://en.wikipedia.org/wiki/Standard_Reference_Method
   //
   double constexpr referenceWavelength_nm = 430.0;
   double constexpr shortDecayWeight       =  0.02465;
   double constexpr shortDecay_nm          = 17.591;
   double constexpr longDecayWeight        =  0.97535;
   double constexpr longDecay_nm           = 82.122;

   /**
    * \brief One wavelength sample of the CIE 1931 2° standard colorimetric observer color matching functions (x̄, ȳ, z̄)
    *        and the relative spectral power distribution of CIE standard illuminant D65.  Values are from:
    *           • https://cie.co.at/datatable/cie-1931-colour-matching-functions-2-degree-observer
    *           • https://cie.co.at/datatable/cie-standard-illuminant-d65
    */
   struct CieSample {
      double xBar;
      double yBar;
      double zBar;
      double sD65;
   };

   double constexpr firstWavelength_nm = 380.0;
   double constexpr wavelengthStep_nm  =   5.0;
   std::array<CieSample, 81> constexpr cieSamples{{
      { 0.001368,  0.000039,  0.006450,   49.9755}, // 380 nm
      { 0.002236,  0.000064,  0.010550,   52.3118}, // 385 nm
      { 0.004243,  0.000120,  0.020050,   54.6482}, // 390 nm
      { 0.007650,  0.000217,  0.036210,   68.7015}, // 395 nm
      { 0.014310,  0.000396,  0.067850,   82.7549}, // 400 nm
      { 0.023190,  0.000640,  0.110200,   87.1204}, // 405 nm
      { 0.043510,  0.001210,  0.207400,    91.486}, // 410 nm
      { 0.077630,  0.002180,  0.371300,   92.4589}, // 415 nm
      { 0.134380,  0.004000,  0.645600,   93.4318}, // 420 nm
      { 0.214770,  0.007300,  1.039050,    90.057}, // 425 nm
      { 0.283900,  0.011600,  1.385600,   86.6823}, // 430 nm
      { 0.328500,  0.016840,  1.622960,   95.7736}, // 435 nm
      { 0.348280,  0.023000,  1.747060,   104.865}, // 440 nm
      { 0.348060,  0.029800,  1.782600,   110.936}, // 445 nm
      { 0.336200,  0.038000,  1.772110,   117.008}, // 450 nm
      { 0.318700,  0.048000,  1.744100,    117.41}, // 455 nm
      { 0.290800,  0.060000,  1.669200,   117.812}, // 460 nm
      { 0.251100,  0.073900,  1.528100,   116.336}, // 465 nm
      { 0.195360,  0.090980,  1.287640,   114.861}, // 470 nm
      { 0.142100,  0.112600,  1.041900,   115.392}, // 475 nm
      { 0.095640,  0.139020,  0.812950,   115.923}, // 480 nm
      { 0.057950,  0.169300,  0.616200,   112.367}, // 485 nm
      { 0.032010,  0.208020,  0.465180,   108.811}, // 490 nm
      { 0.014700,  0.258600,  0.353300,   109.082}, // 495 nm
      { 0.004900,  0.323000,  0.272000,   109.354}, // 500 nm
      { 0.002400,  0.407300,  0.212300,   108.578}, // 505 nm
      { 0.009300,  0.503000,  0.158200,   107.802}, // 510 nm
      { 0.029100,  0.608200,  0.111700,   106.296}, // 515 nm
      { 0.063270,  0.710000,  0.078250,    104.79}, // 520 nm
      { 0.109600,  0.793200,  0.057250,   106.239}, // 525 nm
      { 0.165500,  0.862000,  0.042160,   107.689}, // 530 nm
      { 0.225750,  0.914850,  0.029840,   106.047}, // 535 nm
      { 0.290400,  0.954000,  0.020300,   104.405}, // 540 nm
      { 0.359700,  0.980300,  0.013400,   104.225}, // 545 nm
      { 0.433450,  0.994950,  0.008750,   104.046}, // 550 nm
      { 0.512050,  1.000000,  0.005750,   102.023}, // 555 nm
      { 0.594500,  0.995000,  0.003900,     100.0}, // 560 nm
      { 0.678400,  0.978600,  0.002750,   98.1671}, // 565 nm
      { 0.762100,  0.952000,  0.002100,   96.3342}, // 570 nm
      { 0.842500,  0.915400,  0.001800,   96.0611}, // 575 nm
      { 0.916300,  0.870000,  0.001650,    95.788}, // 580 nm
      { 0.978600,  0.816300,  0.001400,   92.2368}, // 585 nm
      { 1.026300,  0.757000,  0.001100,   88.6856}, // 590 nm
      { 1.056700,  0.694900,  0.001000,   89.3459}, // 595 nm
      { 1.062200,  0.631000,  0.000800,   90.0062}, // 600 nm
      { 1.045600,  0.566800,  0.000600,   89.8026}, // 605 nm
      { 1.002600,  0.503000,  0.000340,   89.5991}, // 610 nm
      { 0.938400,  0.441200,  0.000240,   88.6489}, // 615 nm
      { 0.854450,  0.381000,  0.000190,  87.69871}, // 620 nm
      { 0.751400,  0.321000,  0.000100,   85.4936}, // 625 nm
      { 0.642400,  0.265000,  0.000050,   83.2886}, // 630 nm
      { 0.541900,  0.217000,  0.000030,   83.4939}, // 635 nm
      { 0.447900,  0.175000,  0.000020,   83.6992}, // 640 nm
      { 0.360800,  0.138200,  0.000010,    81.863}, // 645 nm
      { 0.283500,  0.107000,  0.000000,   80.0268}, // 650 nm
      { 0.218700,  0.081600,  0.000000,   80.1207}, // 655 nm
      { 0.164900,  0.061000,  0.000000,   80.2146}, // 660 nm
      { 0.121200,  0.044580,  0.000000,   81.2462}, // 665 nm
      { 0.087400,  0.032000,  0.000000,   82.2778}, // 670 nm
      { 0.063600,  0.023200,  0.000000,    80.281}, // 675 nm
      { 0.046770,  0.017000,  0.000000,   78.2842}, // 680 nm
      { 0.032900,  0.011920,  0.000000,   74.0027}, // 685 nm
      { 0.022700,  0.008210,  0.000000,   69.7213}, // 690 nm
      { 0.015840,  0.005723,  0.000000,   70.6652}, // 695 nm
      { 0.011359,  0.004102,  0.000000,   71.6091}, // 700 nm
      { 0.008111,  0.002929,  0.000000,    72.979}, // 705 nm
      { 0.005790,  0.002091,  0.000000,    74.349}, // 710 nm
      { 0.004109,  0.001484,  0.000000,   67.9765}, // 715 nm
      { 0.002899,  0.001047,  0.000000,    61.604}, // 720 nm
      { 0.002049,  0.000740,  0.000000,   65.7448}, // 725 nm
      { 0.001440,  0.000520,  0.000000,   69.8856}, // 730 nm
      { 0.001000,  0.000361,  0.000000,   72.4863}, // 735 nm
      { 0.000690,  0.000249,  0.000000,    75.087}, // 740 nm
      { 0.000476,  0.000172,  0.000000,   69.3398}, // 745 nm
      { 0.000332,  0.000120,  0.000000,   63.5927}, // 750 nm
      { 0.000235,  0.000085,  0.000000,   55.0054}, // 755 nm
      { 0.000166,  0.000060,  0.000000,   46.4182}, // 760 nm
      { 0.000117,  0.000042,  0.000000,   56.6118}, // 765 nm
      { 0.000083,  0.000030,  0.000000,   66.8054}, // 770 nm
      { 0.000059,  0.000021,  0.000000,   65.0941}, // 775 nm
      { 0.000042,  0.000015,  0.000000,   63.3828}, // 780 nm
   }};

   /**
    * \brief The wavelength-dependent terms of the integration, precomputed because only the absorbance changes
    *        between calls.  The X, Y, Z weights are S(λ) × x̄(λ) etc, normalised so that a perfectly transmitting
    *        sample has Y = 1.0 (which is the range sRGB expects).
    */
   struct SpectrumPoint {
      double absorptionRatio;
      double xWeight;
      double yWeight;
      double zWeight;
   };

   std::array<SpectrumPoint, cieSamples.size()> const & spectrum() {
      static std::array<SpectrumPoint, cieSamples.size()> const precomputed = [](){
         double luminance = 0.0;
         for (auto const & sample : cieSamples) {
            luminance += sample.sD65 * sample.yBar;
         }
         double const k = 1.0 / luminance;

         std::array<SpectrumPoint, cieSamples.size()> result;
         for (std::size_t ii = 0; ii < cieSamples.size(); ++ii) {
            double const offset_nm =
               firstWavelength_nm + wavelengthStep_nm * static_cast<double>(ii) - referenceWavelength_nm;
            CieSample const & sample = cieSamples[ii];
            result[ii] = SpectrumPoint{
               shortDecayWeight * std::exp(-offset_nm / shortDecay_nm) +
                  longDecayWeight * std::exp(-offset_nm / longDecay_nm),
               k * sample.sD65 * sample.xBar,
               k * sample.sD65 * sample.yBar,
               k * sample.sD65 * sample.zBar
            };
         }
         return result;
      }();
      return precomputed;
   }

   /**
    * \brief Clamp a linear sRGB component to [0, 1], apply the sRGB gamma encoding (per
    *        https://www.w3.org/Graphics/Color/srgb) and quantise to 8 bits.
    */
   int encodeGamma(double linear) {
      linear = std::clamp(linear, 0.0, 1.0);
      double const encoded = (linear <= 0.0031308) ? 12.92 * linear : 1.055 * std::pow(linear, 1.0 / 2.4) - 0.055;
      return std::clamp(static_cast<int>(std::lround(encoded * 255.0)), 0, 255);
   }
}

QString ColorMethods::localisedName_formula() { return QObject::tr("Formula"); }

EnumStringMapping const ColorMethods::formulaStringMapping {
   {ColorMethods::ColorFormula::Mosher, "mosher"},
   {ColorMethods::ColorFormula::Daniel, "daniel"},
   {ColorMethods::ColorFormula::Morey , "morey" },
};

EnumDisplayNameMapping const ColorMethods::formulaDisplayNames {"QObject", {
   {ColorMethods::ColorFormula::Mosher, QT_TRANSLATE_NOOP("QObject", "Mosher's approximation")},
   {ColorMethods::ColorFormula::Daniel, QT_TRANSLATE_NOOP("QObject", "Daniel's approximation")},
   {ColorMethods::ColorFormula::Morey , QT_TRANSLATE_NOOP("QObject", "Morey's approximation" )},
}};

TypeLookup const ColorMethods::typeLookup {
   "ColorMethods",
   {
      PROPERTY_TYPE_LOOKUP_ENTRY(ColorMethods, formula, formula, ENUM_INFO(ColorMethods::formula)),
   }
};

ColorMethods::ColorFormula ColorMethods::formula = ColorMethods::ColorFormula::Morey;

void ColorMethods::loadFormula() {
   PersistentSettings::readEnum(PersistentSettings::Names::color_formula,
                                ColorMethods::formulaStringMapping,
                                ColorMethods::formula,
                                ColorMethods::ColorFormula::Morey);
   return;
}

void ColorMethods::saveFormula() {
   PersistentSettings::insert_ck(PersistentSettings::Names::color_formula,
                                 ColorMethods::formulaStringMapping[ColorMethods::formula]);
   return;
}

QString ColorMethods::formulaName() {
   return ColorMethods::formulaDisplayNames[ColorMethods::formula];
}

double ColorMethods::mcuToSrm(double mcu) {
   switch (ColorMethods::formula) {
      case ColorMethods::ColorFormula::Morey : return morey (mcu);
      case ColorMethods::ColorFormula::Daniel: return daniel(mcu);
      case ColorMethods::ColorFormula::Mosher: return mosher(mcu);
   }
   Q_UNREACHABLE();
}

QColor ColorMethods::srmToDisplayColor(double const srm, double const pathLength_cm) {
   //
   // Beer-Lambert law: absorbance A = a × l, and transmittance T = 10^-A.  Negative inputs make no physical sense, so
   // we treat them as zero (ie water-clear).
   //
   double const absorbance430 = std::max(srm, 0.0) / srmPerAbsorbance * std::max(pathLength_cm, 0.0);

   double x = 0.0;
   double y = 0.0;
   double z = 0.0;
   for (auto const & point : spectrum()) {
      double const transmittance = std::pow(10.0, -absorbance430 * point.absorptionRatio);
      x += transmittance * point.xWeight;
      y += transmittance * point.yWeight;
      z += transmittance * point.zWeight;
   }

   // XYZ to linear sRGB (D65 white point), then gamma encode
   return QColor{
      encodeGamma( 3.2406255 * x - 1.5372080 * y - 0.4986286 * z),
      encodeGamma(-0.9689307 * x + 1.8757561 * y + 0.0415175 * z),
      encodeGamma( 0.0557101 * x - 0.2040211 * y + 1.0569959 * z)
   };
}
