/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * measurement/SystemOfMeasurement.cpp is part of Brewtarget, and is copyright the following authors 2022-2026:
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#include "measurement/SystemOfMeasurement.h"

#include "utils/EnumStringMapping.h"

EnumStringMapping const Measurement::systemOfMeasurementStringMapping {
   {Measurement::SystemOfMeasurement::Imperial                    , "Imperial"                    },
   {Measurement::SystemOfMeasurement::UsCustomary                 , "UsCustomary"                 },
   {Measurement::SystemOfMeasurement::Metric                      , "Metric"                      },
   {Measurement::SystemOfMeasurement::MetricAlternate             , "MetricAlternate"             },
   {Measurement::SystemOfMeasurement::UniversalStandard           , "UniversalStandard"           },
   {Measurement::SystemOfMeasurement::StandardReferenceMethod     , "StandardReferenceMethod"     },
   {Measurement::SystemOfMeasurement::EuropeanBreweryConvention   , "EuropeanBreweryConvention"   },
   {Measurement::SystemOfMeasurement::Lovibond                    , "Lovibond"                    },
   {Measurement::SystemOfMeasurement::SpecificGravity             , "SpecificGravity"             },
   {Measurement::SystemOfMeasurement::GravityPoints               , "GravityPoints"               },
   {Measurement::SystemOfMeasurement::Plato                       , "Plato"                       },
   {Measurement::SystemOfMeasurement::Brix                        , "Brix"                        },
   {Measurement::SystemOfMeasurement::Lintner                     , "Lintner"                     },
   {Measurement::SystemOfMeasurement::WindischKolbach             , "WindischKolbach"             },
   {Measurement::SystemOfMeasurement::CarbonationVolumes          , "CarbonationVolumes"          },
   {Measurement::SystemOfMeasurement::CarbonationMassPerVolume    , "CarbonationMassPerVolume"    },
   {Measurement::SystemOfMeasurement::BrewingConcentration        , "BrewingConcentration"        },
   {Measurement::SystemOfMeasurement::SpecificHeatCapacityCalories, "SpecificHeatCapacityCalories"},
   {Measurement::SystemOfMeasurement::SpecificHeatCapacityJoules  , "SpecificHeatCapacityJoules"  },
   {Measurement::SystemOfMeasurement::SpecificHeatCapacityBtus    , "SpecificHeatCapacityBtus"    },
   {Measurement::SystemOfMeasurement::HeatCapacityKilocalories    , "HeatCapacityKilocalories"    },
   {Measurement::SystemOfMeasurement::HeatCapacityJoules          , "HeatCapacityJoules"          },
   {Measurement::SystemOfMeasurement::HeatCapacityBtus            , "HeatCapacityBtus"            },
};

EnumDisplayNameMapping const Measurement::systemOfMeasurementDisplayNames {"QObject", {
   // TBD: Maybe we need a better display name for BrewingConcentration.  "Mass Fraction or Mass Concentration for
   //      Brewers" seems a bit unwieldy though!
   {Measurement::SystemOfMeasurement::Imperial                    , QT_TRANSLATE_NOOP("QObject", "British Imperial"                       )},
   {Measurement::SystemOfMeasurement::UsCustomary                 , QT_TRANSLATE_NOOP("QObject", "US Customary"                           )},
   {Measurement::SystemOfMeasurement::Metric                      , QT_TRANSLATE_NOOP("QObject", "Metric"                                 )},
   {Measurement::SystemOfMeasurement::MetricAlternate             , QT_TRANSLATE_NOOP("QObject", "Metric Alternate"                       )},
   {Measurement::SystemOfMeasurement::UniversalStandard           , QT_TRANSLATE_NOOP("QObject", "Universal Standard"                     )},
   {Measurement::SystemOfMeasurement::StandardReferenceMethod     , QT_TRANSLATE_NOOP("QObject", "SRM (Standard Reference Method)"        )},
   {Measurement::SystemOfMeasurement::EuropeanBreweryConvention   , QT_TRANSLATE_NOOP("QObject", "EBC (European Brewery Convention)"      )},
   {Measurement::SystemOfMeasurement::Lovibond                    , QT_TRANSLATE_NOOP("QObject", "Lovibond"                               )},
   {Measurement::SystemOfMeasurement::SpecificGravity             , QT_TRANSLATE_NOOP("QObject", "SG (Specific Gravity)"                  )},
   {Measurement::SystemOfMeasurement::GravityPoints               , QT_TRANSLATE_NOOP("QObject", "Gravity Points"                         )},
   {Measurement::SystemOfMeasurement::Plato                       , QT_TRANSLATE_NOOP("QObject", "Plato"                                  )},
   {Measurement::SystemOfMeasurement::Brix                        , QT_TRANSLATE_NOOP("QObject", "Brix"                                   )},
   {Measurement::SystemOfMeasurement::Lintner                     , QT_TRANSLATE_NOOP("QObject", "Lintner"                                )},
   {Measurement::SystemOfMeasurement::WindischKolbach             , QT_TRANSLATE_NOOP("QObject", "Windisch Kolbach"                       )},
   {Measurement::SystemOfMeasurement::CarbonationVolumes          , QT_TRANSLATE_NOOP("QObject", "Carbonation Volumes"                    )},
   {Measurement::SystemOfMeasurement::CarbonationMassPerVolume    , QT_TRANSLATE_NOOP("QObject", "Carbonation Mass Per Volume"            )},
   {Measurement::SystemOfMeasurement::BrewingConcentration        , QT_TRANSLATE_NOOP("QObject", "Brewing Concentration"                  )},
   {Measurement::SystemOfMeasurement::SpecificHeatCapacityCalories, QT_TRANSLATE_NOOP("QObject", "Specific Heat Capacity Calories per ...")}, // calories per degree Celsius per gram
   {Measurement::SystemOfMeasurement::SpecificHeatCapacityJoules  , QT_TRANSLATE_NOOP("QObject", "Specific Heat Capacity Joules per ..."  )}, // joules per degree Kelvin per kg
   {Measurement::SystemOfMeasurement::SpecificHeatCapacityBtus    , QT_TRANSLATE_NOOP("QObject", "Specific Heat Capacity BTUs per ..."    )}, // BTUs Per degree Fahrenheit per pound
   {Measurement::SystemOfMeasurement::HeatCapacityKilocalories    , QT_TRANSLATE_NOOP("QObject", "Heat Capacity Kilocalories per ..."     )}, // kilocalories per degree Celsius
   {Measurement::SystemOfMeasurement::HeatCapacityJoules          , QT_TRANSLATE_NOOP("QObject", "Heat Capacity Joules per ..."           )}, // joules per degree Kelvin
   {Measurement::SystemOfMeasurement::HeatCapacityBtus            , QT_TRANSLATE_NOOP("QObject", "Heat Capacity BTUs per ..."             )}, // BTUs Per degree Fahrenheit
}};

QString Measurement::getDisplayName(Measurement::SystemOfMeasurement const systemOfMeasurement) {
   // It's a coding error if we don't find a result (in which case EnumDisplayNameMapping::enumToValue will log an error
   // and throw an exception).
   return Measurement::systemOfMeasurementDisplayNames[systemOfMeasurement];
}

QString Measurement::getUniqueName(SystemOfMeasurement systemOfMeasurement) {
   // It's a coding error if we don't find a result (in which case EnumStringMapping::enumToValue will log an error and
   // throw an exception).
   return Measurement::systemOfMeasurementStringMapping[systemOfMeasurement];
}

std::optional<Measurement::SystemOfMeasurement> Measurement::getFromUniqueName(QString const & uniqueName) {
   return Measurement::systemOfMeasurementStringMapping.stringToEnumOrNull<Measurement::SystemOfMeasurement>(uniqueName);
}