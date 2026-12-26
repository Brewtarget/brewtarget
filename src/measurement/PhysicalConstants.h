/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * measurement/PhysicalConstants.h is part of Brewtarget, and is copyright the following authors 2009-2026:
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#ifndef MEASUREMENT_PHYSICALCONSTANTS_H
#define MEASUREMENT_PHYSICALCONSTANTS_H
#pragma once

//
// TBD: Strictly speaking, we should perhaps put everything here in the PhysicalConstants namespace (below).  For the
//      moment, at least, I have not done this because it would make usage even more unwieldy (eg
//      PhysicalConstants::MolarMasses::Bicarbonate_gramsPerMole instead of MolarMasses::Bicarbonate_gramsPerMole).
//      This does make it mildly less obvious where to look for, eg, MolarMasses definitions, but I don't think it's
//      going to baffle anyone.
//

/**
 * Per https://en.wikipedia.org/wiki/Mole_(unit), in chemistry, one mole is an aggregate of exactly 6.02214076 × 10²³
 * elementary entities which can be atoms, molecules, ions, ion pairs, or other particles.
 *
 * Of course, no-one wants to keep repeating 6.02214076 × 10²³, so this number has a name: the Avogadro constant (aka
 * Avogadro's number).  And it is generally written as 'N' followed by subscript 'A'.  That's a bit hard for us to
 * represent in source code, so we write NAv instead.  (N_A is another common representation in source code.)
 *
 * The value of NAv was chosen to make other sums easier -- eg the mass of 1 mole of carbon-12 is 12 grams.  Thus,
 * the molar mass of carbon-12 is 12 g/mol, which corresponds to carbon-12's atomic weight of 12.  (Strictly, the units
 * for atomic mass and molecular mass are Daltons, but we don't need to worry about that!)
 */
namespace MolarMass {
   //
   // These values come from https://iupac.qmul.ac.uk/AtWt/, which lists atomic weights for all elements.  For molecules
   // etc, we "do the math" (which is fortunately trivial).
   //
   // For elements, the comment at the end of each line shows the original figure(s) from the source.  Note that "a
   // number in parentheses indicates the uncertainty in the last digit of the atomic weight".
   //
   // For a dozen elements, including magnesium, there is a range of atomic weights because such "elements [have] two or
   // more stable isotopes [and thus] have variability of atomic-weight values in natural terrestrial materials".
   // Fortunately, the source also provides a single suggested value to use "for material where the origin of the sample
   // is unknown", so this is what we use below in such cases.
   //
   // NOTE that we treat the molar mass of an ion (eg Cl⁻) as the same as that of its corresponding element (eg Cl).
   // Strictly speaking, an ion's molar mass differs from that of the neutral atom by the mass of the electrons gained
   // or lost, but the difference is far below the precision of most chemical calculations.
   //
   // At first, in line with our general convention about including units in variable names, I had "_gramsPerMole" on
   // the end of all these names -- eg Calcium_gramsPerMole, Magnesium_gramsPerMole.  However, this gets cumbersome in a
   // few places.  So, given that the units of molar mass are always grams per mole, even in the USA(!), we make an
   // exception and do not specify them in the constant names here.  Where relevant, we still use the "_gramsPerMole"
   // suffix on variables elsewhere in the code.
   //

   // ======== Elements ========
   double constexpr Calcium    = 40.0784      ; // 40.078(4)         <- Ca
   double constexpr Carbon     = 12.0112      ; // 12.011(2)         <- C
   double constexpr Chlorine   = 35.45        ; // 35.45             <- Cl
   double constexpr Hydrogen   =  1.00802     ; //  1.0080(2)        <- H
   double constexpr Magnesium  = 24.3052      ; // 24.305(2)         <- Mg
   double constexpr Oxygen     = 15.9991      ; // 15.999(1)         <- O
   double constexpr Phosphorus = 30.9737619985; // 30.973 761 998(5) <- P
   double constexpr Sodium     = 22.989769282 ; // 22.989 769 28(2)  <- Na
   double constexpr Sulfur	    = 32.062       ; // 32.06(2)          <- S

   // ======== Monatomic Ions with different names from their corresponding elements ========
   double constexpr Chloride  =	Chlorine;

   // ======== Polyatomic ions ========
   double constexpr Bicarbonate = Hydrogen + Carbon + 3 * Oxygen; // <- HCO₃⁻
   double constexpr Carbonate   = Carbon     + 3 * Oxygen;        // <- CO₃²⁻
   double constexpr Sulfate     = Sulfur     + 4 * Oxygen;        // <- SO₄²⁻
   double constexpr Phosphate   = Phosphorus + 4 * Oxygen;        // <- PO₄³⁻
   double constexpr Hydroxide   = Hydrogen   + Oxygen;            // <- OH⁻

   // ======== Molecules ========
   double constexpr Water             = 2 * Hydrogen + Oxygen   ; // <- H₂O
   double constexpr CarbonDioxide     = Carbon + 2 * Oxygen     ; // <- CO₂
   double constexpr CalciumChloride_Anhydrous   = Calcium + 2 * Chloride                 ; // <- CaCl₂
   double constexpr CalciumChloride_Dihydrate   = CalciumChloride_Anhydrous + 2 * Water  ; // <- CaCl₂·2H₂O
   double constexpr CalciumCarbonate  = Calcium + Carbonate     ; // <- CaCO₃
   double constexpr CalciumSulfate    = Calcium + Sulfate       ; // <- CaSO₄
   double constexpr LacticAcid        = 3 * Carbon + 6 * Hydrogen + 3 * Oxygen; // <- CH₃CH(OH)CO₂H (extended formula) / C₃H₆O₃ (regular formula)
   double constexpr MagnesiumSulfate  = Magnesium + Sulfate     ; // <- MgSO₄
   double constexpr MagnesiumChloride = Magnesium + 2 * Chloride; // <- MgCl₂
   double constexpr SodiumChloride    = Sodium + Chloride       ; // <- NaCl (AKA regular salt)
   double constexpr SodiumBicarbonate = Sodium + Bicarbonate    ; // <- NaHCO₃
   double constexpr PhosphoricAcid    = 3 * Hydrogen + Phosphate; // <- H₃PO₄
   double constexpr SulfuricAcid      = 2 * Hydrogen + Sulfate  ; // <- H₂SO₄
   double constexpr HydrochloricAcid  = Hydrogen + Chloride     ; // <- HCl

   double constexpr CalciumHydroxide              = Calcium + 2 * Hydroxide; // <- Ca(OH)₂ = pickling lime
   double constexpr CalciumSulfate_Dihydrate      = CalciumSulfate    + 2 * Water; // <- CaSO₄·2H₂O = gypsum
   double constexpr MagnesiumSulfate_Heptahydrate = MagnesiumSulfate  + 7 * Water; // <- MgSO₄·7H₂O = Epsom Salt
   double constexpr MagnesiumChloride_Hexahydrate = MagnesiumChloride + 6 * Water; // <- MgCl₂·6H₂O

   // ======== Sugars ========
   double constexpr Glucose            = 6 * Carbon + 12 * Hydrogen + 6 * Oxygen ; // <- C₆H₁₂O₆ (aka dextrose)
   double constexpr GlucoseMonohydrate = Glucose + Water                         ; // <- C₆H₁₂O₆·H₂O (aka corn sugar)
   double constexpr Sucrose            = 12 * Carbon + 22 * Hydrogen + 11 * Oxygen; // <- C₁₂H₂₂O₁₁ (aka table sugar)
}


/*!
 * \brief Collection of other physical constants like density of materials.
 */
namespace PhysicalConstants {

   /**
    * \brief Densities of materials, in kg per L.
    *
    *        Where a density varies significantly with temperature, the comment says which temperature it is for.  (For
    *        water at other temperatures, see \c waterAt_kgL.)
    */
   namespace Density {
      //! \brief Sucrose (solid)
      double constexpr sucrose_kgL = 1.587;
      //! \brief This estimate for grain density is from my own (Philip G. Lee) experiments.
      double constexpr grain_kgL = 0.963;
      //! \brief Liquid malt extract
      double constexpr liquidExtract_kgL = 1.412;
      //! \brief Dry malt extract
      double constexpr dryExtract_kgL = sucrose_kgL;
      //! \brief Typical density of honey.  (Varies with water content, but is generally 1.38–1.45.)
      double constexpr honey_kgL = 1.42;
      /**
       * \brief Typical density of fruit juice.  (Most unconcentrated juices are in the range 1.04–1.06, eg apple juice
       *        is typically around SG 1.045–1.050.)
       */
      double constexpr juice_kgL = 1.05;
      /**
       * \brief Density of (air-free) water at 1 atm, as a function of temperature.
       *
       *        This is the formula from Tanaka et al, "Recommended table for the density of water between 0 °C and
       *        40 °C based on recent experimental reports", Metrologia 38 (2001), pp 301-309
       *        (https://doi.org/10.1088/0026-1394/38/4/3), which is the formula recommended by the CIPM (International
       *        Committee for Weights and Measures) for metrological use.  Its stated uncertainty over 0 °C to 40 °C is
       *        about 1 part per million.
       *
       *        Outside that range, it is still close to the published figures: eg at 60 °C, 80 °C and 100 °C it gives
       *        983.2, 971.7 and 958.1 kg/m³ respectively, against 983.2, 971.8 and 958.4 in the table at
       *        https://openstax.org/books/chemistry/pages/e-water-properties.  So it is fine for brewing purposes up to
       *        boiling point.
       *
       *        (We previously used a 5th-order polynomial whose source is unknown, and which was out by as much as
       *        1.3×10⁻⁴ kg/L -- eg giving a density above 1 kg/L at 4 °C.)
       *
       * \param celsius Temperature in °C
       *
       * \return Density in kg/L
       */
      constexpr double waterAt_kgL(double const celsius) {
         double constexpr a1 =     -3.983035; // °C
         double constexpr a2 =    301.797   ; // °C
         double constexpr a3 = 522528.9     ; // °C²
         double constexpr a4 =     69.34881 ; // °C
         double constexpr a5 =    999.974950; // kg/m³
         double const t = celsius;
         return a5 * (1.0 - ((t + a1) * (t + a1) * (t + a2)) / (a3 * (t + a4))) / 1000.0;
      }

      /**
       * \brief Water at 20°C, which is the reference temperature for our specific gravities (ie we use SG 20°C/20°C).
       *        ≈ 0.9982067 kg/L.
       */
      double constexpr water_kgL = waterAt_kgL(20.0);
      /**
       * \brief CO₂ gas at 0°C and 1 atm (ie "standard temperature and pressure" as used to define volumes of CO₂ for
       *        carbonation).  Note that this is the measured density, which is slightly higher than the ideal gas value
       *        of MolarMass::CarbonDioxide / 22.414 = 1.9635 g/L.
       */
      double constexpr carbonDioxideAtStp_kgL = 0.001977;
   }

   /**
    * \brief Typical value for how many liters of water get absorbed by 1 kg of grain in the mash (and so are not
    *        recovered with the wort).  The actual figure varies with the grain bill, the crush and the equipment (eg
    *        brew-in-a-bag, especially with squeezing, gives lower values), which is why it can be set per
    *        \c Equipment.
    *
    *        We use 0.5 US quarts per pound, which is the figure given in "Calculating Water Usage" in Brew Your Own
    *        magazine (https://byo.com/articles/calculating-water-usage/) as "a very reasonable assumption in most
    *        cases", and the figure most commonly used in homebrewing calculators.  (Our previous figure of 1.085 L/kg
    *        corresponds to 0.13 US gallons per pound, for which we have not found a source.)
    *
    *        0.5 US quarts = 0.5 × 0.946352946 L (exactly); 1 lb = 0.45359237 kg (exactly).
    */
   double constexpr grainAbsorption_Lkg = 0.5 * 0.946352946 / 0.45359237; // ≈ 1.0432 L/kg

   double constexpr absoluteZero = -273.15;

   /***Specific heats***/

   /**
    * \brief Specific heat capacity of water = 4184 J⋅kg⁻¹⋅K⁻¹ per https://en.wikipedia.org/wiki/Specific_heat_capacity
    *                                        = 1 c/g·C
    */
   double constexpr waterSpecificHeat_calGC = 1.0;

   /**
    * \brief Specific heat to use for grain.
    *
    *        Of course there is not one exact figure to use, but this is a reasonable approximation.
    *
    *        See International Agrophysics 1994, 8, 271-275: "Thermal characteristics of barley and oat" by
    *        Bogusława Łapczyńska-Kordon, A Zaremba, K. Kempkiewicz (available at
    *        http://www.international-agrophysics.org/Thermal-characteristics-of-barley-and-oat,139711,0,2.html) for
    *        more detailed analysis on how the specific heats of oats and barley vary by moisture content.
    */
   double constexpr grainSpecificHeat_calGC = 0.4;

   /**
    * \brief The temperature, in °C, at which water boils at sea level.
    *
    *        This is lower at higher altitudes, by about 1°C for every 300 m, so it is only the default for the user's
    *        setting, \c PersistentSettings::Names::boilingPoint_c (on the "Formulas" tab of the options).  The setting
    *        limits how hot infusions can be (see \c MashAutoAdjuster) and, in the SMPH formula, affects how much
    *        bitterness we get from hops in the boil.
    *
    *        We used to follow BeerXML and store the boiling point on \c Equipment.  However, in reality, it's a
    *        function of where the user is rather than of what equipment they have, so it's best as a local setting.
    *        This also means we don't put it in dotBeer or BeerXML files, as it would be of no use to a brewer in a
    *        different place.
    */
   double constexpr boilingPointOfWater_c = 100.0;
}

#endif