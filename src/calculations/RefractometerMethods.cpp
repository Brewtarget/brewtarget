/*======================================================================================================================
 * calculations/RefractometerMethods.cpp is part of Brewtarget, and is copyright the following authors 2026:
 *   • Matt Young <mfsy@yahoo.com>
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
#include "calculations/RefractometerMethods.h"

#include <QDebug>
#include <QObject>
#include <QString>
#include <qglobal.h> // For Q_ASSERT and Q_UNREACHABLE

#include "calculations/Algorithms.h"
#include "config/PersistentSettings.h"

namespace {
   //
   // In all the formulae below:
   //    ri = original refractometer reading in Brix, divided by the wort correction factor (or, equivalently, the
   //         original extract in Plato)
   //    rf = current refractometer reading in Brix, divided by the wort correction factor
   // and the result is the apparent specific gravity (ie as a hydrometer would read it).
   //
   // Note that Brix and Plato are, for our purposes, the same.
   //

   //
   // From Petr Novotný, "Revisiting The Refractometer", Zymurgy, July/August 2017.  The coefficients are also given at
   // https://github.com/m-schmidt/BrewingComputations/blob/master/Refractometer.hs and in various other places.
   //
   double novotnyQuadratic(double const ri, double const rf) {
      return 1.0 +
             0.00001335 * ri * ri -
             0.00003239 * ri * rf +
             0.00002916 * rf * rf -
             0.002421   * ri      +
             0.006219   * rf;
   }

   double novotnyLinear(double const ri, double const rf) {
      return 1.0 - 0.002349 * ri + 0.006276 * rf;
   }

   //
   // From Sean Terrill, http://seanterrill.com/2011/04/07/refractometer-fg-results/
   //
   double terrillCubic(double const ri, double const rf) {
      return 1.0                       -
             0.0044993   * ri           +
             0.011774    * rf           +
             0.00027581  * ri * ri      -
             0.0012717   * rf * rf      -
             0.0000072800 * ri * ri * ri +
             0.000063293 * rf * rf * rf;
   }

   double terrillLinear(double const ri, double const rf) {
      return 1.0 - 0.00085683 * ri + 0.0034941 * rf;
   }
}

QString RefractometerMethods::localisedName_formula() { return QObject::tr("Formula"); }

EnumStringMapping const RefractometerMethods::formulaStringMapping {
   {RefractometerMethods::RefractometerFormula::NovotnyQuadratic, "novotnyQuadratic"},
   {RefractometerMethods::RefractometerFormula::NovotnyLinear   , "novotnyLinear"   },
   {RefractometerMethods::RefractometerFormula::TerrillCubic    , "terrillCubic"    },
   {RefractometerMethods::RefractometerFormula::TerrillLinear   , "terrillLinear"   },
};

EnumDisplayNameMapping const RefractometerMethods::formulaDisplayNames {"QObject", {
   {RefractometerMethods::RefractometerFormula::NovotnyQuadratic, QT_TRANSLATE_NOOP("QObject", "Novotný (quadratic)")},
   {RefractometerMethods::RefractometerFormula::NovotnyLinear   , QT_TRANSLATE_NOOP("QObject", "Novotný (linear)"   )},
   {RefractometerMethods::RefractometerFormula::TerrillCubic    , QT_TRANSLATE_NOOP("QObject", "Terrill (cubic)"    )},
   {RefractometerMethods::RefractometerFormula::TerrillLinear   , QT_TRANSLATE_NOOP("QObject", "Terrill (linear)"   )},
}};

TypeLookup const RefractometerMethods::typeLookup {
   "RefractometerMethods",
   {
      PROPERTY_TYPE_LOOKUP_ENTRY(RefractometerMethods, formula, formula, ENUM_INFO(RefractometerMethods::formula)),
   }
};

RefractometerMethods::RefractometerFormula RefractometerMethods::formula =
   RefractometerMethods::RefractometerFormula::NovotnyQuadratic;

double RefractometerMethods::wortCorrectionFactor = RefractometerMethods::default_wortCorrectionFactor;

void RefractometerMethods::loadSettings() {
   PersistentSettings::readEnum(PersistentSettings::Names::refractometer_formula,
                                RefractometerMethods::formulaStringMapping,
                                RefractometerMethods::formula,
                                RefractometerMethods::RefractometerFormula::NovotnyQuadratic);

   bool ok = false;
   double const savedWcf = PersistentSettings::value_ck(
      PersistentSettings::Names::refractometer_wortCorrectionFactor,
      RefractometerMethods::default_wortCorrectionFactor
   ).toDouble(&ok);
   if (ok && RefractometerMethods::isPlausibleWortCorrectionFactor(savedWcf)) {
      RefractometerMethods::wortCorrectionFactor = savedWcf;
   } else {
      qWarning() <<
         Q_FUNC_INFO << "Ignoring implausible saved wort correction factor" << savedWcf << "; using default of" <<
         RefractometerMethods::default_wortCorrectionFactor;
      RefractometerMethods::wortCorrectionFactor = RefractometerMethods::default_wortCorrectionFactor;
   }
   return;
}

void RefractometerMethods::saveSettings() {
   PersistentSettings::insert_ck(PersistentSettings::Names::refractometer_formula,
                                 RefractometerMethods::formulaStringMapping[RefractometerMethods::formula]);
   PersistentSettings::insert_ck(PersistentSettings::Names::refractometer_wortCorrectionFactor,
                                 RefractometerMethods::wortCorrectionFactor);
   return;
}

bool RefractometerMethods::isPlausibleWortCorrectionFactor(double const wcf) {
   return RefractometerMethods::minPlausibleWortCorrectionFactor <= wcf &&
          wcf <= RefractometerMethods::maxPlausibleWortCorrectionFactor;
}

double RefractometerMethods::apparentSg(double const originalExtract_plato, double const currentReading_brix) {
   double wcf = RefractometerMethods::wortCorrectionFactor;
   if (!RefractometerMethods::isPlausibleWortCorrectionFactor(wcf)) {
      // Should be impossible given the checks elsewhere, but avoid dividing by zero etc just in case
      qWarning() << Q_FUNC_INFO << "Invalid wort correction factor" << wcf << "; using default";
      wcf = RefractometerMethods::default_wortCorrectionFactor;
   }
   double const ri = originalExtract_plato;
   double const rf = currentReading_brix / wcf;

   switch (RefractometerMethods::formula) {
      case RefractometerMethods::RefractometerFormula::NovotnyQuadratic: return novotnyQuadratic(ri, rf);
      case RefractometerMethods::RefractometerFormula::NovotnyLinear   : return novotnyLinear   (ri, rf);
      case RefractometerMethods::RefractometerFormula::TerrillCubic    : return terrillCubic    (ri, rf);
      case RefractometerMethods::RefractometerFormula::TerrillLinear   : return terrillLinear   (ri, rf);
   }
   // It's a coding error if we get here
   Q_UNREACHABLE();
}

std::optional<double> RefractometerMethods::impliedWortCorrectionFactor(double const reading_brix, double const sg) {
   if (sg <= 1.0 || reading_brix <= 0.0) {
      return std::nullopt;
   }
   double const truePlato = Algorithms::SG_20C20C_toPlato(sg);
   if (truePlato <= 0.0) {
      return std::nullopt;
   }
   return reading_brix / truePlato;
}
