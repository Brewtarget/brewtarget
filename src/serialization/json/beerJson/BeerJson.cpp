/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/json/beerJson/BeerJson.cpp is part of Brewtarget, and is copyright the following authors 2021-2026:
 *   • Matt Young <mfsy@yahoo.com>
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
#include "serialization/json/beerJson/BeerJson.h"

#include <cstdlib>

// We could just include <boost/json.hpp> which pulls all the Boost.JSON headers in, but that seems overkill
#include <boost/json/array.hpp>
#include <boost/json/kind.hpp>
#include <boost/json/object.hpp>
#include <boost/json/parse_options.hpp>
#include <boost/json/parse.hpp>
#include <boost/json/string.hpp>

#include <QDebug>

#include "calculations/IbuMethods.h"
#include "database/ObjectStoreWrapper.h"
#include "model/Boil.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Fermentation.h"
#include "model/FermentationStep.h"
#include "model/Hop.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/RecipeUtils.h"
#include "model/Style.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "serialization/ImportExport.h"
#include "serialization/json/JsonCoding.h"
#include "serialization/json/JsonMeasureableUnitsMapping.h"
#include "serialization/json/JsonNamedEntityRecord.h"
#include "serialization/json/JsonRecord.h"
#include "serialization/json/JsonRecordDefinition.h"
#include "serialization/json/JsonSchema.h"
#include "serialization/json/JsonUtils.h"
#include "utils/OStreamWriterForQFile.h"

namespace {
   // See below for more comments on this.  If and when BeerJSON evolves then we will want separate constants for
   // min/max versions we can read plus whatever version we write.
   BtStringConst const beerJsonVersionWeSupport{"2.06"};

   // These are only used in BEER_JSON_RECORD_DEFN<Equipment>
   BtStringConst const nameForHlt            {"Hot Liquor Tank" };
   BtStringConst const nameForMashTun        {"Mash Tun"        };
   BtStringConst const nameForLauterTun      {"Lauter Tun"      };
   BtStringConst const nameForKettle         {"Brew Kettle"     };
   BtStringConst const nameForFermentor      {"Fermentor"       };
   BtStringConst const nameForAgingVessel    {"Aging Vessel"    };
   BtStringConst const nameForPackagingVessel{"Packaging Vessel"};

   //
   // These are mappings we use in multiple places
   //
   JsonMeasureableUnitsMapping const BEER_JSON_MASS_UNIT_MAPPER {
      // MassUnitType in measurable_units.json in BeerJSON schema
      {{"mg", &Measurement::Units::milligrams},
       { "g", &Measurement::Units::grams     },
       {"kg", &Measurement::Units::kilograms },
       {"lb", &Measurement::Units::pounds    },
       {"oz", &Measurement::Units::ounces    }}
   };

   JsonMeasureableUnitsMapping const BEER_JSON_VOLUME_UNIT_MAPPER {
      // VolumeUnitType in measurable_units.json in BeerJSON schema
      // Note that BeerJSON does not support imperial cups, imperial tablespoons or imperial teaspoons
      {{"ml"   , &Measurement::Units::milliliters         },
       {"l"    , &Measurement::Units::liters              },
       {"tsp"  , &Measurement::Units::us_teaspoons        },
       {"tbsp" , &Measurement::Units::us_tablespoons      },
       {"floz" , &Measurement::Units::us_fluidOunces      },
       {"cup"  , &Measurement::Units::us_cups             },
       {"pt"   , &Measurement::Units::us_pints            },
       {"qt"   , &Measurement::Units::us_quarts           },
       {"gal"  , &Measurement::Units::us_gallons          },
       {"bbl"  , &Measurement::Units::us_barrels          },
       {"ifloz", &Measurement::Units::imperial_fluidOunces},
       {"ipt"  , &Measurement::Units::imperial_pints      },
       {"iqt"  , &Measurement::Units::imperial_quarts     },
       {"igal" , &Measurement::Units::imperial_gallons    },
       {"ibbl" , &Measurement::Units::imperial_barrels    }}
   };

   // NB: Length is not currently part of the BeerJSON standard.  What we put here for our extension fields is our best
   //     guess at what length units might look like if they were to be included in a future version of BeerJSON.
   JsonMeasureableUnitsMapping const BEER_JSON_LENGTH_MAPPER {
      {{"cm" , &Measurement::Units::centimeters},
       {"mm" , &Measurement::Units::millimeters},
       {"m"  , &Measurement::Units::meters     },
       {"in" , &Measurement::Units::inches     },
       {"ft" , &Measurement::Units::feet       }}
   };

   JsonMeasureableUnitsMapping const BEER_JSON_COUNT_UNIT_MAPPER {
      //
      // Strictly, we can ignore the "unit" field of a BeerJSON UnitType, but it's easier to just do the trivial mapping
      // here so that we can reuse all the same measurement handling code.
      //
      {{"1"            , &Measurement::Units::numberOf},
       {"unit"         , &Measurement::Units::numberOf},
       {"each"         , &Measurement::Units::numberOf},
       {"dimensionless", &Measurement::Units::numberOf},
       {"pkg"          , &Measurement::Units::numberOf}}
   };

   ListOfJsonMeasureableUnitsMappings const BEER_JSON_MASS_OR_VOLUME_UNIT_MAPPER {
      {&BEER_JSON_MASS_UNIT_MAPPER, &BEER_JSON_VOLUME_UNIT_MAPPER}
   };

   ListOfJsonMeasureableUnitsMappings const BEER_JSON_MASS_VOLUME_OR_COUNT_UNIT_MAPPER {
      {&BEER_JSON_MASS_UNIT_MAPPER, &BEER_JSON_VOLUME_UNIT_MAPPER, &BEER_JSON_COUNT_UNIT_MAPPER}
   };

   JsonMeasureableUnitsMapping const BEER_JSON_TEMPERATURE_UNIT_MAPPER {
      // TemperatureUnitType in measurable_units.json in BeerJSON schema
      {{"C", &Measurement::Units::celsius   },
       {"F", &Measurement::Units::fahrenheit}}
   };

   JsonMeasureableUnitsMapping const BEER_JSON_COLOR_UNIT_MAPPER {
      // ColorUnitType in measurable_units.json in BeerJSON schema
      {{"EBC" , &Measurement::Units::ebc     },
       {"SRM" , &Measurement::Units::srm     },
       {"Lovi", &Measurement::Units::lovibond}}
   };

   JsonMeasureableUnitsMapping const BEER_JSON_DIASTATIC_POWER_UNIT_MAPPER {
      // DiastaticPowerUnitType in measurable_units.json in BeerJSON schema
      {{"Lintner", &Measurement::Units::lintner},
       {"WK",      &Measurement::Units::wk}}
   };

   // BitternessUnitType in measurable_units.json in BeerJSON schema
   JsonSingleUnitSpecifier const BEER_JSON_BITTERNESS_UNIT{{"IBUs"}};

   JsonMeasureableUnitsMapping const BEER_JSON_CARBONATION_UNIT_MAPPER {
      // CarbonationUnitType in measurable_units.json in BeerJSON schema
      {{"vols", &Measurement::Units::carbonationVolumes      },
       {"g/l" , &Measurement::Units::carbonationGramsPerLiter}}
   };

   JsonMeasureableUnitsMapping const BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER {
      // ConcentrationUnitType in measurable_units.json in BeerJSON schema
      {{"ppm" , &Measurement::Units::partsPerMillionMass},
       {"ppb" , &Measurement::Units::partsPerBillionMass},
       {"mg/l", &Measurement::Units::milligramsPerLiter }}
   };

   JsonMeasureableUnitsMapping const BEER_JSON_DENSITY_UNIT_MAPPER {
      // GravityUnitType in measurable_units.json in BeerJSON schema
      // (See comments in measurement/Unit.h and measurement/PhysicalQuantity.h for why we stick with "density" in our
      // naming.)
      // Note that DensityUnitType is identically defined in measurable_units.json, but does not appear to be referenced
      // anywhere else.
      {{"sg"   , &Measurement::Units::specificGravity},
       {"plato", &Measurement::Units::plato          },
       {"brix" , &Measurement::Units::brix           }}
   };

   // PercentUnitType in measurable_units.json in BeerJSON schema
   JsonSingleUnitSpecifier const BEER_JSON_PERCENT_UNIT{{"%"}};

   // AcidityUnitType in measurable_units.json in BeerJSON schema
   JsonSingleUnitSpecifier const BEER_JSON_ACIDITY_UNIT{{"pH"}};

   JsonMeasureableUnitsMapping const BEER_JSON_TIME_UNIT_MAPPER {
      // TimeUnitType in measurable_units.json in BeerJSON schema.  value is an integer, unlike dotBeer, so fields
      // that use this mapper are WholeValueWithUnits.
      {{"sec" , &Measurement::Units::seconds},
       {"min" , &Measurement::Units::minutes},
       {"hr"  , &Measurement::Units::hours  },
       {"day" , &Measurement::Units::days   },
       {"week", &Measurement::Units::weeks  }}
   };

   JsonMeasureableUnitsMapping const BEER_JSON_VISCOSITY_UNIT_MAPPER {
      // ViscosityUnitType in measurable_units.json in BeerJSON schema
      {{"cP",    &Measurement::Units::centipoise       },
       {"mPa-s", &Measurement::Units::millipascalSecond}}
   };

   JsonMeasureableUnitsMapping const BEER_JSON_SPECIFIC_HEAT_UNIT_MAPPER {
      // SpecificHeatUnitType in measurable_units.json in BeerJSON schema
      {{"Cal/(g C)" , &Measurement::Units::caloriesPerCelsiusPerGram},
       {"J/(kg K)"  , &Measurement::Units::joulesPerKelvinPerKg     },
       {"BTU/(lb F)", &Measurement::Units::btuPerFahrenheitPerPound }}
   };

   JsonMeasureableUnitsMapping const BEER_JSON_SPECIFIC_VOLUME_UNIT_MAPPER {
      // SpecificVolumeUnitType in measurable_units.json in BeerJSON schema
      {{"l/kg"   , &Measurement::Units::litresPerKilogram     },
       {"l/g"    , &Measurement::Units::litresPerGram         },
       {"m^3/kg" , &Measurement::Units::cubicMetersPerKilogram},
       {"qt/lb"  , &Measurement::Units::us_quartsPerPound     },
       {"gal/lb" , &Measurement::Units::us_gallonsPerPound    },
       {"gal/oz" , &Measurement::Units::us_gallonsPerOunce    },
       {"floz/oz", &Measurement::Units::us_fluidOuncesPerOunce},
       {"ft^3/lb", &Measurement::Units::cubicFeetPerPound     }}
   };

   //
   // See comment on JsonRecordDefinition::StringOutputValidator
   //
   std::optional<QString> BEER_JSON_STYLE_LETTER_VALIDATOR(QString const & str) {
      if (!str.isEmpty()) {
         QString const firstLetter = str.first(1).toUpper();
         static const QRegularExpression aToZ("[A-Z]");
         if (firstLetter.contains(aToZ)) {
            return firstLetter;
         }
      };
      return std::nullopt;
   }

   //
   // We use a templated variable name as small short-cut for exporting lists of top-level objects.  Eg, if we have a
   // `QList<Hop const *>` and `QList<Fermentable const *>` that we want to export, then the compiler can automatically
   // work out that the JsonRecordDefinition objects for mapping them to BeerJSON are BEER_JSON_RECORD_DEFN<Hop>
   // and BEER_JSON_RECORD_DEFN<Fermentable> respectively.  This saves us having to have a look-up table in
   // BeerJson::Exporter::add().
   //
   // Note, however, that for reading things in from a JSON, things work differently (because we can't know at compile
   // time what a JSON file contains!), so the templated names don't buy us anything there.  Instead,
   // BEER_JSON_RECORD_DEFN_ROOT tells us how to read in top-level records from a BeerJSON file.
   //
   // In both cases, each JsonRecordDefinition object contains links to any other JsonRecordDefinition objects needed to
   // read/write contained records (eg BEER_JSON_RECORD_DEFN<Mash> contains a link to
   // BEER_JSON_RECORD_DEFN<MashStep>).
   //
   // Note too, that although we mostly use them for consistency, not all of the JsonRecordDefinition objects _need_
   // templated names.  It's only used for top-level records (see ../schemas/beerjson/1.0/beer.json and the parameters
   // of ImportExport::exportToFile).  So, eg, BEER_JSON_RECORD_DEFN<MashStep> could just as easily be called
   // BEER_JSON_RECORD_DEFN_MASH_STEP because it's only referred to inside the BEER_JSON_RECORD_DEFN<Mash>
   // definition.  In a small number of cases, we _need_ to use a different name.  (Eg BEER_JSON_RECORD_DEFN<Style> is
   // used for the top-level lists of Styles, but cannot be used inside BEER_JSON_RECORD_DEFN<Recipe>, where BeerJSON
   // uses a cut-down style definition, so we use BEER_JSON_RECORD_DEFN_STYLE_IN_RECIPE instead.
   //
   // Also, some JsonRecordDefinition objects _cannot_ have templated BEER_JSON_RECORD_DEFN names, because they
   // would clash.  Eg, we need a slightly different Hop record mapping from BEER_JSON_RECORD_DEFN<Hop> inside
   // BEER_JSON_RECORD_DEFN<RecipeAdditionHop> (recipes/ingredients/hop_additions) than we do at
   // top level, so we need a separate BEER_JSON_RECORD_DEFN_HOP_IN_ADDITION record.
   //
   //
   // We only use specialisations of this template.  GCC doesn't mind not having a definition for the default cases (as
   // it's not used) but other compilers do.
   //
   // NOTE: If you find this default version of JsonRecordDefinition being used, it's a bug and probably means you
   //       forgot to define the appropriate specialisation below!
   //
   template<class NE> JsonRecordDefinition const BEER_JSON_RECORD_DEFN {
      "not_used", // JSON record name
      nullptr,
      "not_used", // namedEntityClassName
      "not_used", // localisedEntityName
      {},         // upAndDownCasters
      JsonRecordDefinition::create<JsonRecord>,
      std::initializer_list<JsonRecordDefinition::FieldDefinition>{},
      JsonRecordDefinition::RecordType::Normal
   };

   // NOTE: Field mappings below are mostly in the same order as in schemas/beerjson/1.0/beer.json  HOWEVER, we vary the
   //       order slightly to allow for the fact that some records need to refer to each other -- eg
   //       BEER_JSON_RECORD_DEFN<Mash> refers to BEER_JSON_RECORD_DEFN<MashStep>, so the latter is defined
   //       before the former.
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Top-level field mappings for BeerJSON files
   //
   // The root of a BeerJSON document is an object named "beerjson".  Inside this are some or all of the following
   // objects (where "[]" means "array of"):
   //
   //   Object Name                BeerJSON Type                Required or Optional
   //   -----------                -------------                --------------------
   //   version:                   VersionType                  required
   //   fermentables:              FermentableType[]            optional
   //   miscellaneous_ingredients: MiscellaneousType[]          optional
   //   hop_varieties:             VarietyInformation[]         optional
   //   cultures:                  CultureInformation[]         optional
   //   profiles:                  WaterBase[]                  optional
   //   styles:                    StyleType[]                  optional
   //   mashes:                    MashProcedureType[]          optional
   //   fermentations:             FermentationProcedureType[]  optional
   //   recipes:                   RecipeType[]                 optional
   //   equipments:                EquipmentType[]              optional
   //   boil:                      BoilProcedureType[]          optional
   //   packaging:                 PackagingProcedureType[]     optional
   //
   // The BeerJSON schema is strict about some things but not about others.  Eg, you can't add in your own top-level
   // object (which, eg, since JSON doesn't allow comments, would be useful to use to record information about the
   // program that wrote the file), but you can add extra fields to individual records (eg we could add a "foobar" field
   // inside each hop record and it would pass validation against the BeerJSON schema.
   //
   // Note that the way ingredients are included inside recipes is more nuanced than in BeerXML.  In BeerXML, you can
   // have eg a Hop record both as an element inside a top-level list of Hops (ie hop varieties) and as an ingredient
   // inside a Recipe.  In BeerJSON, the distinction is made between records in a top-level list of hops, which are
   // stored in VarietyInformation objects, and hop additions in a recipe, which are stored in HopAdditionType records.
   // (We might wish that VarietyInformation were named HopVariety, and HopAdditionType simply HopAddition, but such
   // naming oddities are considerably less egregious than a number of the problems with BeerXML, so it's still
   // progress.)
   //
   // VarietyInformation and HopAdditionType share some common fields, specifically those in HopVarietyBase.  (Although
   // it's NOT actually what's going on, it's helpful in some respects to think of HopVarietyBase as an abstract base
   // class from which VarietyInformation and HopAdditionType both inherit, because that's APPROXIMATELY the effect we
   // get.  Actually, JSON schemas do not actually support inheritance and, strictly speaking, what's happening is
   // schema combination which is not quite the same thing, but this is more something we would need to worry about if
   // we were designing our own schema.)  Anyway, we try to avoid duplicating definitions by having a similar structure.
   //
   // There are similar distinctions for fermentables, miscellaneous ingredients and so on.
   //
   // For historical reasons, we use Hop objects both for "hop variety" (when the object has no parent) and "use of a
   // hop in a recipe" (when the object has a parent Hop object, which should be its hop variety).  (And, again, the
   // same applies to Fermentable, Misc, Yeast and so on.)
   //
   // TBD: BeerJSON makes the distinction between, eg, a Style that you load in from the top-level "styles" array and
   //      one that you specify in a Recipe.  The latter is a subset of the former.  We need to decide how to resolve
   //      this.  Similarly, a FermentableAddition has different fields from a Fermentable.
   //
   // It would be nice to be able to make the JsonRecordDefinition::FieldDefinitions constants constexpr rather than
   // just const, but this is not yet easy because QVector cannot be constexpr, std::vector cannot yet be constexpr,
   // std::array (which can be constexpr) cannot deduce its own length when used with non-trivial types, and the
   // proposed std::make_array is still experimental and not yet actually part of std.  (There are various workarounds
   // with template metaprogramming but it's all a bit painful compared with the marginal benefit we would get.)
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for fermentables BeerJSON records - see schemas/beerjson/1.0/fermentable.json
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_FermentableBase {
      // Type                                                 XPath                           Q_PROPERTY                                        Value Decoder
      {JsonRecordDefinition::FieldType::String              , "name"                        , PropertyNames::NamedEntity::name                , {}, Serialization::emptyString()},
      {JsonRecordDefinition::FieldType::Enum                , "type"                        , PropertyNames::Fermentable::type                , &Fermentable::typeStringMapping      },
      {JsonRecordDefinition::FieldType::String              , "origin"                      , PropertyNames::Fermentable::origin              ,                                      },
      {JsonRecordDefinition::FieldType::String              , "producer"                    , PropertyNames::Fermentable::producer            ,                                      },
      {JsonRecordDefinition::FieldType::String              , "product_id"                  , PropertyNames::Fermentable::productId           ,                                      },
      {JsonRecordDefinition::FieldType::Enum                , "grain_group"                 , PropertyNames::Fermentable::grainGroup          , &Fermentable::grainGroupStringMapping},
      {JsonRecordDefinition::FieldType::SingleUnitValue     , "yield/fine_grind"            , PropertyNames::Fermentable::fineGrindYield_pct  , &BEER_JSON_PERCENT_UNIT              },
      {JsonRecordDefinition::FieldType::SingleUnitValue     , "yield/coarse_grind"          , PropertyNames::Fermentable::coarseGrindYield_pct, &BEER_JSON_PERCENT_UNIT              },
      {JsonRecordDefinition::FieldType::SingleUnitValue     , "yield/fine_coarse_difference", PropertyNames::Fermentable::coarseFineDiff_pct  , &BEER_JSON_PERCENT_UNIT              },
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "yield/potential"             , PropertyNames::Fermentable::potentialYield_sg   , &BEER_JSON_DENSITY_UNIT_MAPPER       },
      // Note that, when reading from BeerJSON, we always convert things to canonical units for storage, hence why we use
      // Fermentable::color_srm here even though we use Fermentable::color_lovibond for BeerXML and for DB storage.
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "color"                       , PropertyNames::Fermentable::color_srm           , &BEER_JSON_COLOR_UNIT_MAPPER         },
   };
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_FermentableType_ExclBase {
      // Type                                                       XPath               Q_PROPERTY                                          Value Decoder
      {JsonRecordDefinition::FieldType::String                    , "notes"           , PropertyNames::Fermentable::notes                 ,                                       },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "moisture"        , PropertyNames::Fermentable::moisture_pct          , &BEER_JSON_PERCENT_UNIT               },
      {JsonRecordDefinition::FieldType::Double                    , "alpha_amylase"   , PropertyNames::Fermentable::alphaAmylase_dextUnits,                                       },
      {JsonRecordDefinition::FieldType::MeasurementWithUnits      , "diastatic_power" , PropertyNames::Fermentable::diastaticPower_lintner, &BEER_JSON_DIASTATIC_POWER_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "protein"         , PropertyNames::Fermentable::protein_pct           , &BEER_JSON_PERCENT_UNIT               },
      // kolbach_index changed from Double to PercentType in BeerJSON 1.0.2
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "kolbach_index"   , PropertyNames::Fermentable::kolbachIndex_pct      , &BEER_JSON_PERCENT_UNIT               },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "max_in_batch"    , PropertyNames::Fermentable::maxInBatch_pct        , &BEER_JSON_PERCENT_UNIT               },
      {JsonRecordDefinition::FieldType::Bool                      , "recommend_mash"  , PropertyNames::Fermentable::recommendMash         ,                                       },
      {JsonRecordDefinition::FieldType::OneOfMeasurementsWithUnits, "inventory/amount", PropertyNames::Ingredient::totalInventory         , &BEER_JSON_MASS_OR_VOLUME_UNIT_MAPPER },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "glassy"          , PropertyNames::Fermentable::hardnessPrpGlassy_pct , &BEER_JSON_PERCENT_UNIT               },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "plump"           , PropertyNames::Fermentable::kernelSizePrpPlump_pct, &BEER_JSON_PERCENT_UNIT               },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "half"            , PropertyNames::Fermentable::hardnessPrpHalf_pct   , &BEER_JSON_PERCENT_UNIT               },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "mealy"           , PropertyNames::Fermentable::hardnessPrpMealy_pct  , &BEER_JSON_PERCENT_UNIT               },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "thru"            , PropertyNames::Fermentable::kernelSizePrpThin_pct , &BEER_JSON_PERCENT_UNIT               },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "friability"      , PropertyNames::Fermentable::friability_pct        , &BEER_JSON_PERCENT_UNIT               },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "di_ph"           , PropertyNames::Fermentable::di_ph                 , &BEER_JSON_ACIDITY_UNIT               },
      {JsonRecordDefinition::FieldType::MeasurementWithUnits      , "viscosity"       , PropertyNames::Fermentable::viscosity_cP          , &BEER_JSON_VISCOSITY_UNIT_MAPPER      },
      {JsonRecordDefinition::FieldType::MeasurementWithUnits      , "dms_p"           , PropertyNames::Fermentable::dmsP_ppm              , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits      , "fan"             , PropertyNames::Fermentable::fan_ppm               , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "fermentability"  , PropertyNames::Fermentable::fermentability_pct    , &BEER_JSON_PERCENT_UNIT               },
      {JsonRecordDefinition::FieldType::MeasurementWithUnits      , "beta_glucan"     , PropertyNames::Fermentable::betaGlucan_ppm        , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
   };

   // As mentioned above, it would be really nice to do this at compile time, but haven't yet found a nice way to do so
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Fermentable> {
      std::in_place_type_t<Fermentable>{},
      "fermentables", // JSON record name
      {BeerJson_FermentableBase, BeerJson_FermentableType_ExclBase}
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for hop_varieties BeerJSON records - see schemas/beerjson/1.0/hop.json
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_HopBase {
      // Type                                            XPath         Q_PROPERTY                        Value Decoder
      {JsonRecordDefinition::FieldType::String         , "name"      , PropertyNames::NamedEntity::name, {}, Serialization::emptyString()},
      {JsonRecordDefinition::FieldType::String         , "producer"  , PropertyNames::Hop::producer    },
      {JsonRecordDefinition::FieldType::String         , "product_id", PropertyNames::Hop::productId   },
      {JsonRecordDefinition::FieldType::String         , "origin"    , PropertyNames::Hop::origin      },
      {JsonRecordDefinition::FieldType::String         , "year"      , PropertyNames::Hop::year        },
      {JsonRecordDefinition::FieldType::Enum           , "form"      , PropertyNames::Hop::form        , &Hop::formStringMapping},
      {JsonRecordDefinition::FieldType::SingleUnitValue, "alpha_acid", PropertyNames::Hop::alpha_pct   , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue, "beta_acid" , PropertyNames::Hop::beta_pct    , &BEER_JSON_PERCENT_UNIT},
   };
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_HopType_ExclBase {
      // Type                                                       XPath                                Q_PROPERTY                                 Value Decoder
      {JsonRecordDefinition::FieldType::Enum                      , "type"                             , PropertyNames::Hop::type                 , &Hop::typeStringMapping},
      {JsonRecordDefinition::FieldType::String                    , "notes"                            , PropertyNames::Hop::notes                },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "percent_lost"                     , PropertyNames::Hop::sixMonthAlphaLoss_pct, &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::String                    , "substitutes"                      , PropertyNames::Hop::substitutes          },
      {JsonRecordDefinition::FieldType::Double                    , "oil_content/total_oil_ml_per_100g", PropertyNames::Hop::totalOil_mlPer100g   },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/humulene"             , PropertyNames::Hop::humulene_pct         , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/caryophyllene"        , PropertyNames::Hop::caryophyllene_pct    , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/cohumulone"           , PropertyNames::Hop::cohumulone_pct       , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/myrcene"              , PropertyNames::Hop::myrcene_pct          , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/farnesene"            , PropertyNames::Hop::farnesene_pct        , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/geraniol"             , PropertyNames::Hop::geraniol_pct         , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/b_pinene"             , PropertyNames::Hop::bPinene_pct          , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/linalool"             , PropertyNames::Hop::linalool_pct         , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/limonene"             , PropertyNames::Hop::limonene_pct         , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/nerol"                , PropertyNames::Hop::nerol_pct            , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/pinene"               , PropertyNames::Hop::pinene_pct           , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/polyphenols"          , PropertyNames::Hop::polyphenols_pct      , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "oil_content/xanthohumol"          , PropertyNames::Hop::xanthohumol_pct      , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::OneOfMeasurementsWithUnits, "inventory/amount"                 , PropertyNames::Ingredient::totalInventory, &BEER_JSON_MASS_OR_VOLUME_UNIT_MAPPER},
   };
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Hop> {
      std::in_place_type_t<Hop>{},
      "hop_varieties", // JSON record name
      {BeerJson_HopBase, BeerJson_HopType_ExclBase}
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for miscellaneous_ingredients BeerJSON records - see schemas/beerjson/1.0/misc.json
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_MiscBase {
      // Type                                   XPath         Q_PROPERTY                        Value Decoder
      {JsonRecordDefinition::FieldType::String, "name"      , PropertyNames::NamedEntity::name, {}, Serialization::emptyString()},
      {JsonRecordDefinition::FieldType::String, "producer"  , PropertyNames::Misc::producer   },
      {JsonRecordDefinition::FieldType::String, "product_id", PropertyNames::Misc::productId  },
      {JsonRecordDefinition::FieldType::Enum  , "type"      , PropertyNames::Misc::type       , &Misc::typeStringMapping},
   };
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_MiscType_ExclBase {
      // Type                                                       XPath               Q_PROPERTY                                 Value Decoder
      {JsonRecordDefinition::FieldType::String                    , "use_for"         , PropertyNames::Misc::useFor              },
      {JsonRecordDefinition::FieldType::String                    , "notes"           , PropertyNames::Misc::notes               },
      {JsonRecordDefinition::FieldType::OneOfMeasurementsWithUnits, "inventory/amount", PropertyNames::Ingredient::totalInventory, &BEER_JSON_MASS_OR_VOLUME_UNIT_MAPPER},
   };
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Misc> {
      std::in_place_type_t<Misc>{},
      "miscellaneous_ingredients", // JSON record name
      {BeerJson_MiscBase, BeerJson_MiscType_ExclBase}
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for cultures BeerJSON records - see schemas/beerjson/1.0/culture.json
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   /**
    * \brief This is the same as \c Yeast::typeStringMapping, except for Wheat.
    *
    *        BeerJSON 1.0 does not have "wheat" as a culture type, so we have to write something else, otherwise the file
    *        would not be valid.  "ale" is better than "other", because (a) it's true and (b) it's what we have seen used for
    *        these yeasts in BeerJSON files (including in what used to be our own default content).
    *
    *        Because Ale comes before Wheat, reading "ale" gives Ale.
    *
    *        "wheat" is added in BeerJSON 3.0 (see https://github.com/beerjson/beerjson/issues/217) so, once we move to
    *        that, we'll no longer need this, and can just use \c Yeast::typeStringMapping
    */
   EnumStringMapping const BEER_JSON_YEAST_TYPE_MAPPER {
      {Yeast::Type::Ale         , "ale"          },
      {Yeast::Type::Lager       , "lager"        },
      {Yeast::Type::Wheat       , "ale"          },
      {Yeast::Type::Other       , "other"        },
      {Yeast::Type::Wine        , "wine"         },
      {Yeast::Type::Champagne   , "champagne"    },
      {Yeast::Type::Bacteria    , "bacteria"     },
      {Yeast::Type::Brett       , "brett"        },
      {Yeast::Type::Kveik       , "kveik"        },
      {Yeast::Type::Lacto       , "lacto"        },
      {Yeast::Type::Malolactic  , "malolactic"   },
      {Yeast::Type::MixedCulture, "mixed-culture"},
      {Yeast::Type::Pedio       , "pedio"        },
      {Yeast::Type::Spontaneous , "spontaneous"  },
   };
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_YeastBase {
      // Type                                   XPath         Q_PROPERTY                        Value Decoder
      {JsonRecordDefinition::FieldType::String, "name"      , PropertyNames::NamedEntity::name, {}, Serialization::emptyString()},
      {JsonRecordDefinition::FieldType::Enum  , "type"      , PropertyNames::Yeast::type      , &BEER_JSON_YEAST_TYPE_MAPPER},
      {JsonRecordDefinition::FieldType::Enum  , "form"      , PropertyNames::Yeast::form      , &Yeast::formStringMapping},
      {JsonRecordDefinition::FieldType::String, "producer"  , PropertyNames::Yeast::laboratory},
      {JsonRecordDefinition::FieldType::String, "product_id", PropertyNames::Yeast::productId },
   };
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_YeastType_ExclBase {
      // Type                                                       XPath               Q_PROPERTY                                          Value Decoder
      {JsonRecordDefinition::FieldType::MeasurementWithUnits      , "temperature_range/minimum", PropertyNames::Yeast::minTemperature_c         , &BEER_JSON_TEMPERATURE_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits      , "temperature_range/maximum", PropertyNames::Yeast::maxTemperature_c         , &BEER_JSON_TEMPERATURE_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "alcohol_tolerance"        , PropertyNames::Yeast::alcoholTolerance_pct     , &BEER_JSON_PERCENT_UNIT           },
      {JsonRecordDefinition::FieldType::Enum                      , "flocculation"             , PropertyNames::Yeast::flocculation             , &Yeast::flocculationStringMapping },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "attenuation_range/minimum", PropertyNames::Yeast::attenuationMin_pct       , &BEER_JSON_PERCENT_UNIT           },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "attenuation_range/maximum", PropertyNames::Yeast::attenuationMax_pct       , &BEER_JSON_PERCENT_UNIT           },
      {JsonRecordDefinition::FieldType::String                    , "notes"                    , PropertyNames::Yeast::notes                    },
      {JsonRecordDefinition::FieldType::String                    , "best_for"                 , PropertyNames::Yeast::bestFor                  },
      {JsonRecordDefinition::FieldType::Int                       , "max_reuse"                , PropertyNames::Yeast::maxReuse                 },
      {JsonRecordDefinition::FieldType::Bool                      , "pof"                      , PropertyNames::Yeast::phenolicOffFlavorPositive},
      {JsonRecordDefinition::FieldType::Bool                      , "glucoamylase"             , PropertyNames::Yeast::glucoamylasePositive     },
//    TODO: Another complexity is that, for yeast/culture, inventory/amount has sub-fields:
//          liquid  -- VolumeType
//          dry     -- MassType
//          slant   -- VolumeType
//          culture -- VolumeType
//      Hopefully this will change -- see https://github.com/beerjson/beerjson/issues/239
//      {JsonRecordDefinition::FieldType::OneOfMeasurementsWithUnits, "inventory/amount"         , PropertyNames::Ingredient::totalInventory   , &BEER_JSON_MASS_OR_VOLUME_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::Bool                      , "zymocide/no1"             , PropertyNames::Yeast::killerProducingK1Toxin   },
      {JsonRecordDefinition::FieldType::Bool                      , "zymocide/no2"             , PropertyNames::Yeast::killerProducingK2Toxin   },
      {JsonRecordDefinition::FieldType::Bool                      , "zymocide/no28"            , PropertyNames::Yeast::killerProducingK28Toxin  },
      {JsonRecordDefinition::FieldType::Bool                      , "zymocide/klus"            , PropertyNames::Yeast::killerProducingKlusToxin },
      {JsonRecordDefinition::FieldType::Bool                      , "zymocide/neutral"         , PropertyNames::Yeast::killerNeutral            },
   };
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Yeast> {
      std::in_place_type_t<Yeast>{},
      "cultures", // JSON record name
      {BeerJson_YeastBase, BeerJson_YeastType_ExclBase}
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for water BeerJSON records - see schemas/beerjson/1.0/water.json
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_WaterBase {
      // Type                                                 XPath          Q_PROPERTY                             Value Decoder
      {JsonRecordDefinition::FieldType::String              , "name"       , PropertyNames::NamedEntity::name     , {}, Serialization::emptyString()},
      {JsonRecordDefinition::FieldType::String              , "producer"   , BtString::NULL_STR                   }, // Not supported as not sure what this means for water...
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "calcium"    , PropertyNames::Water::calcium_ppm    , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "bicarbonate", PropertyNames::Water::bicarbonate_ppm, &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "carbonate"  , PropertyNames::Water::carbonate_ppm  , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "potassium"  , PropertyNames::Water::potassium_ppm  , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "iron"       , PropertyNames::Water::iron_ppm       , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "nitrate"    , PropertyNames::Water::nitrate_ppm    , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "nitrite"    , PropertyNames::Water::nitrite_ppm    , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      // BeerJSON attribute is flouride but should be fluoride -- see https://github.com/beerjson/beerjson/issues/214
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "flouride"   , PropertyNames::Water::fluoride_ppm   , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "sulfate"    , PropertyNames::Water::sulfate_ppm    , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "chloride"   , PropertyNames::Water::chloride_ppm   , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "sodium"     , PropertyNames::Water::sodium_ppm     , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "magnesium"  , PropertyNames::Water::magnesium_ppm  , &BEER_JSON_MASS_FRACT_OR_CONC_UNIT_MAPPER},
   };
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_WaterType_ExclBase {
      // Type                                            XPath    Q_PROPERTY                   Value Decoder
      // When https://github.com/beerjson/beerjson/issues/218 is fixed, we'll replace the line below with this one:
//      {JsonRecordDefinition::FieldType::SingleUnitValue, "pH"   , PropertyNames::Water::ph   , &BEER_JSON_ACIDITY_UNIT},
      {JsonRecordDefinition::FieldType::Double, "pH"   , PropertyNames::Water::ph   },
      {JsonRecordDefinition::FieldType::String, "notes", PropertyNames::Water::notes},
   };

   // As mentioned above, it would be really nice to do this at compile time, but haven't yet found a nice way to do so
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Water> {
      std::in_place_type_t<Water>{},
      "profiles", // JSON record name -- note that it's "profiles" NOT "waters".  (But in a Recipe, it's "water_additions"!)
      {BeerJson_WaterBase, BeerJson_WaterType_ExclBase}
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for styles BeerJSON records - see schemas/beerjson/1.0/style.json
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_StyleBase {
      // Type                                   XPath              Q_PROPERTY                           Value Decoder
      {JsonRecordDefinition::FieldType::String, "name"           , PropertyNames::NamedEntity::name    , {}, Serialization::emptyString()},
      {JsonRecordDefinition::FieldType::String, "category"       , PropertyNames::Style::category      , {}, Serialization::emptyString()},
      {JsonRecordDefinition::FieldType::Int   , "category_number", PropertyNames::Style::categoryNumber},
      {JsonRecordDefinition::FieldType::String, "style_letter"   , PropertyNames::Style::styleLetter   , &BEER_JSON_STYLE_LETTER_VALIDATOR},
      {JsonRecordDefinition::FieldType::String, "style_guide"    , PropertyNames::Style::styleGuide    , {}, Serialization::emptyString()},
      {JsonRecordDefinition::FieldType::Enum  , "type"           , PropertyNames::Style::type          , &Style::typeStringMapping},
   };
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_StyleType_ExclBase {
      // Type                                                       XPath                                Q_PROPERTY                              Value Decoder
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "original_gravity/minimum"              , PropertyNames::Style::ogMin            , &BEER_JSON_DENSITY_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "original_gravity/maximum"              , PropertyNames::Style::ogMax            , &BEER_JSON_DENSITY_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "final_gravity/minimum"                 , PropertyNames::Style::fgMin            , &BEER_JSON_DENSITY_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "final_gravity/maximum"                 , PropertyNames::Style::fgMax            , &BEER_JSON_DENSITY_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::SingleUnitValue     , "international_bitterness_units/minimum", PropertyNames::Style::ibuMin           , &BEER_JSON_BITTERNESS_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue     , "international_bitterness_units/maximum", PropertyNames::Style::ibuMax           , &BEER_JSON_BITTERNESS_UNIT},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "color/minimum"                         , PropertyNames::Style::colorMin_srm     , &BEER_JSON_COLOR_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "color/maximum"                         , PropertyNames::Style::colorMax_srm     , &BEER_JSON_COLOR_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "carbonation/minimum"                   , PropertyNames::Style::carbMin_vol      , &BEER_JSON_CARBONATION_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "carbonation/maximum"                   , PropertyNames::Style::carbMax_vol      , &BEER_JSON_CARBONATION_UNIT_MAPPER},
      {JsonRecordDefinition::FieldType::SingleUnitValue     , "alcohol_by_volume/minimum"             , PropertyNames::Style::abvMin_pct       , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::SingleUnitValue     , "alcohol_by_volume/maximum"             , PropertyNames::Style::abvMax_pct       , &BEER_JSON_PERCENT_UNIT},
      {JsonRecordDefinition::FieldType::String              , "notes"                                 , PropertyNames::Style::notes            },
      {JsonRecordDefinition::FieldType::String              , "aroma"                                 , PropertyNames::Style::aroma            },
      {JsonRecordDefinition::FieldType::String              , "appearance"                            , PropertyNames::Style::appearance       },
      {JsonRecordDefinition::FieldType::String              , "flavor"                                , PropertyNames::Style::flavor           },
      {JsonRecordDefinition::FieldType::String              , "mouthfeel"                             , PropertyNames::Style::mouthfeel        },
      {JsonRecordDefinition::FieldType::String              , "overall_impression"                    , PropertyNames::Style::overallImpression},
      {JsonRecordDefinition::FieldType::String              , "ingredients"                           , PropertyNames::Style::ingredients      },
      {JsonRecordDefinition::FieldType::String              , "examples"                              , PropertyNames::Style::examples         },
   };
   // Top-level Style records have all the fields...
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Style> {
      std::in_place_type_t<Style>{},
      "styles", // JSON record name
      {BeerJson_StyleBase, BeerJson_StyleType_ExclBase}
   };
   // ...but the ones inside recipes only have the bare minimum
   JsonRecordDefinition const BEER_JSON_RECORD_DEFN_STYLE_IN_RECIPE {
      std::in_place_type_t<Style>{},
      "styles", // JSON record name
      {BeerJson_StyleBase}
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for mash steps BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<MashStep> {
      std::in_place_type_t<MashStep>{},
      "mash_steps", // JSON record name (not actually used as MashStep always part of a Mash
      {
         // Type                                                 XPath                 Q_PROPERTY                                       Value Decoder
         {JsonRecordDefinition::FieldType::String              , "name"              , PropertyNames::NamedEntity::name               , {}, Serialization::emptyString()},
         {JsonRecordDefinition::FieldType::Enum                , "type"              , PropertyNames::MashStep::type                  , &MashStep::typeStringMapping          },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "amount"            , PropertyNames::MashStep::amount_l              , &BEER_JSON_VOLUME_UNIT_MAPPER         },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "step_temperature"  , PropertyNames::StepBase::startTemp_c           , &BEER_JSON_TEMPERATURE_UNIT_MAPPER    },
         {JsonRecordDefinition::FieldType::WholeValueWithUnits , "step_time"         , PropertyNames::StepBase::stepTime_mins         , &BEER_JSON_TIME_UNIT_MAPPER           },
         {JsonRecordDefinition::FieldType::WholeValueWithUnits , "ramp_time"         , PropertyNames::StepBase::rampTime_mins         , &BEER_JSON_TIME_UNIT_MAPPER           },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "end_temperature"   , PropertyNames::    Step::endTemp_c             , &BEER_JSON_TEMPERATURE_UNIT_MAPPER    },
         {JsonRecordDefinition::FieldType::String              , "description"       , PropertyNames::    Step::description           },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "water_grain_ratio" , PropertyNames::MashStep::liquorToGristRatio_lKg, &BEER_JSON_SPECIFIC_VOLUME_UNIT_MAPPER},
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "infuse_temperature", PropertyNames::MashStep::infuseTemp_c          , &BEER_JSON_TEMPERATURE_UNIT_MAPPER    },
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "start_ph"          , PropertyNames::    Step::startAcidity_pH       , &BEER_JSON_ACIDITY_UNIT               },
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "end_ph"            , PropertyNames::    Step::endAcidity_pH         , &BEER_JSON_ACIDITY_UNIT               },
      }
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for mashes BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Mash> {
      std::in_place_type_t<Mash>{},
      "mashes", // JSON record name
      {
         // Type                                                 XPath                Q_PROPERTY                        Value Decoder
         {JsonRecordDefinition::FieldType::String              , "name"             , PropertyNames::NamedEntity::name, {}, Serialization::emptyString()},
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "grain_temperature", PropertyNames::Mash::grainTemp_c, &BEER_JSON_TEMPERATURE_UNIT_MAPPER},
         {JsonRecordDefinition::FieldType::String              , "notes"            , PropertyNames::Mash::notes      },
         // mash_steps has minItems: 1, so an empty list would still not validate.  No sentinel; omitted when empty.
         {JsonRecordDefinition::FieldType::ListOfRecords       , "mash_steps"       , PropertyNames::StepOwnerBase::steps, &BEER_JSON_RECORD_DEFN<MashStep>},
      }
   };


   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for fermentation_steps BeerJSON records
   //
   // NB: Although FermentationStep inherits (via StepExtended) from Step, the rampTime_mins field is not used and
   //     should not be stored in the DB or serialised.  See comment in model/Step.h.
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<FermentationStep> {
      std::in_place_type_t<FermentationStep>{},
      "fermentation_steps", // JSON record name
      {
         // Type                                                 XPath                Q_PROPERTY                                    Value Decoder
         {JsonRecordDefinition::FieldType::String              , "name"             , PropertyNames::NamedEntity::name            , {}, Serialization::emptyString()},
         {JsonRecordDefinition::FieldType::String              , "description"      , PropertyNames::Step::description            },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "start_temperature", PropertyNames::    StepBase::startTemp_c    , &BEER_JSON_TEMPERATURE_UNIT_MAPPER},
         {JsonRecordDefinition::FieldType::MeasurementWithUnits,   "end_temperature", PropertyNames::        Step::  endTemp_c    , &BEER_JSON_TEMPERATURE_UNIT_MAPPER},
         {JsonRecordDefinition::FieldType::WholeValueWithUnits , "step_time"        , PropertyNames::StepBase::stepTime_mins      , &BEER_JSON_TIME_UNIT_MAPPER       },
         {JsonRecordDefinition::FieldType::Bool                , "free_rise"        , PropertyNames::FermentationStep::freeRise   },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "start_gravity"    , PropertyNames::StepExtended::startGravity_sg,  &BEER_JSON_DENSITY_UNIT_MAPPER   },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits,   "end_gravity"    , PropertyNames::StepExtended::  endGravity_sg,  &BEER_JSON_DENSITY_UNIT_MAPPER   },
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "start_ph"         , PropertyNames::Step::startAcidity_pH        ,  &BEER_JSON_ACIDITY_UNIT          },
         {JsonRecordDefinition::FieldType::SingleUnitValue     ,   "end_ph"         , PropertyNames::Step::  endAcidity_pH        ,  &BEER_JSON_ACIDITY_UNIT          },
         {JsonRecordDefinition::FieldType::String              , "vessel"           , PropertyNames::FermentationStep::vessel     },
      }
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for fermentations BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Fermentation> {
      std::in_place_type_t<Fermentation>{},
      "fermentations", // JSON record name
      {
         // Type                                          XPath                 Q_PROPERTY                                      Value Decoder
         {JsonRecordDefinition::FieldType::String       , "name"              , PropertyNames::NamedEntity::name              , {}, Serialization::emptyString()},
         {JsonRecordDefinition::FieldType::String       , "description"       , PropertyNames::Fermentation::description      },
         {JsonRecordDefinition::FieldType::String       , "notes"             , PropertyNames::Fermentation::notes            },
         // fermentation_steps has minItems: 1, so an empty list would still not validate.  No sentinel; omitted when empty.
         {JsonRecordDefinition::FieldType::ListOfRecords, "fermentation_steps", PropertyNames::StepOwnerBase::steps, &BEER_JSON_RECORD_DEFN<FermentationStep>},
      }
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for equipments BeerJSON records
   //
   // Yes, all the permutations below are technically allowed in BeerJSON.  I think this is a place where simplifying
   // the schema won out over precision.  Where possible, we simply ignore the field permutations that don't seem to
   // make sense (eg grain_absorption_rate on Hot Liquor Tank) or seem unimportant (eg drain_rate_per_minute on HLT).
   // However, note that some fields are required on all vessels, in particular "loss" and "maximum_volume".
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Equipment> {
      std::in_place_type_t<Equipment>{},
      "equipments", // JSON record name
      {
         //
         // NOTE, per comment above, that we deliberately do not support certain things, on the grounds that they are
         // either meaningless or unimportant.
         //
         // There are a couple of other "uglinesses" from mismatches between how we model equipment (in the Equipment
         // class) and how things are structured in BeerJSON:
         //   - We write out all possible vessels even when some of them do not exist.  This might cause problems for
         //     other software.  If so, we'll need to add more logic to our export.
         //   - In BeerJSON, each individual vessel (EquipmentItemType) must have a name, as well the group of vessels
         //     (EquipmentType) needing to have one.  Internally, we only have a name for the group (Equipment).
         //     For the moment, we get round this by writing a fixed name for each vessel and ignoring vessel names when
         //     we read a BeerJSON file.
         //

         //
         // BeerJSON has no equivalent of PropertyNames::Equipment::foundationVolume_l (the volume below a false
         // bottom or malt pipe that has to be filled before the grain is covered, but which drains out with the wort --
         // see comments in model/Equipment.h).  The only volume BeerJSON records for a vessel, apart from its maximum,
         // is "loss", which means wort that is NOT recovered.  So we cannot write it as part of the mash tun's loss
         // without changing the meaning of the data.  Instead, we do not write it at all, which means that:
         //   - Exporting to BeerJSON and reading the file back in will give a foundation volume of 0.
         //   - Total water, and the wort that reaches the boil, will be calculated correctly from the BeerJSON data.
         //   - However, strike water will be calculated as if there were no space below the false bottom / malt pipe,
         //     so the mash will be thicker than intended (or, equivalently, the brewer needs to add the foundation
         //     volume to the strike water by hand and take it off the sparge water).
         // (Equally, other programs reading the file will not be able to know about the foundation volume, but most of
         // them would not use it anyway.)  To keep the field, use dotBeer (or, with Brewken/Brewtarget, BeerXML, where
         // we write it as an extension tag).
         //
         // Similarly, BeerJSON's "maximum_volume" is the capacity of a vessel (kettleVolume_l, fvVolume_l etc).
         // BeerJSON has nowhere to record the default batch size (fvBatchSize_l) or pre-boil volume
         // (kettleBoilSize_l) that a new recipe using this equipment should start with, so these are lost on export.
         // On import, we use the fermenter capacity as the default batch size (which is what we used to do, when we
         // treated the two as the same thing) and calculate a default pre-boil volume from it -- see the Equipment
         // NamedParameterBundle constructor.
         //
         // In BeerJSON, grain_absorption_rate is on the individual vessels, and we read and write it on the "Mash Tun".
         // Internally (as in dotBeer), we don't require a separate mash tun -- if there isn't one, the mash happens in
         // the kettle (see Equipment::mashesInKettle).  But, because BeerJSON has nowhere else for grain absorption, we
         // still write a "Mash Tun" item in this case, with a maximum_volume of 0.  (When we read it back in, a mash tun
         // of 0 volume means, as before, that there is no separate mash tun.)
         //

         // Type                                                 XPath / Q_PROPERTY / Value Decoder
         {JsonRecordDefinition::FieldType::String              , "name"                                               ,
                                                                 PropertyNames::NamedEntity::name                     , {}, Serialization::emptyString()},
         {JsonRecordDefinition::FieldType::RequiredConstant    , "equipment_items[form=\"HLT\"]/name"                 , nameForHlt},
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"HLT\"]/type"                 ,
                                                                 PropertyNames::Equipment::hltType                    },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"HLT\"]/maximum_volume"       ,
                                                                 PropertyNames::Equipment::hltVolume_l                ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                        },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"HLT\"]/loss"                 ,
                                                                 PropertyNames::Equipment::hltLoss_l                  ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                        },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"HLT\"]/grain_absorption_rate",
                                                                 BtString::NULL_STR                                   ,
                                                                 &BEER_JSON_SPECIFIC_VOLUME_UNIT_MAPPER               }, // Assume meaningless for HLT.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"HLT\"]/boil_rate_per_hour"   ,
                                                                 BtString::NULL_STR                                   ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                        }, // Assume meaningless for HLT.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"HLT\"]/drain_rate_per_minute",
                                                                 BtString::NULL_STR                                   ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                        }, // Assume unimportant for HLT.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"HLT\"]/weight"               ,
                                                                 PropertyNames::Equipment::hltWeight_kg               ,
                                                                 &BEER_JSON_MASS_UNIT_MAPPER                          },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"HLT\"]/specific_heat"        ,
                                                                 PropertyNames::Equipment::hltSpecificHeat_calGC      ,
                                                                 &BEER_JSON_SPECIFIC_HEAT_UNIT_MAPPER                 },
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"HLT\"]/notes"                ,
                                                                 PropertyNames::Equipment::hltNotes                   },
         {JsonRecordDefinition::FieldType::RequiredConstant    , "equipment_items[form=\"Mash Tun\"]/name"            , nameForMashTun},
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Mash Tun\"]/type"            ,
                                                                 PropertyNames::Equipment::mashTunType                },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Mash Tun\"]/maximum_volume"  ,
                                                                 PropertyNames::Equipment::mashTunVolume_l            ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                        },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Mash Tun\"]/loss"            ,
                                                                 PropertyNames::Equipment::mashTunLoss_l              ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                        },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Mash Tun\"]/grain_absorption_rate",
                                                                 PropertyNames::Equipment::grainAbsorption_LKg             ,
                                                                 &BEER_JSON_SPECIFIC_VOLUME_UNIT_MAPPER                    },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Mash Tun\"]/boil_rate_per_hour"   ,
                                                                 BtString::NULL_STR                                        ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                             }, // Assume meaningless for Mash Tun.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Mash Tun\"]/drain_rate_per_minute",
                                                                 BtString::NULL_STR                                        ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                             }, // Assume meaningless for Mash Tun.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Mash Tun\"]/weight"               ,
                                                                 PropertyNames::Equipment::mashTunWeight_kg                ,
                                                                 &BEER_JSON_MASS_UNIT_MAPPER                               },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Mash Tun\"]/specific_heat"        ,
                                                                 PropertyNames::Equipment::mashTunSpecificHeat_calGC       ,
                                                                 &BEER_JSON_SPECIFIC_HEAT_UNIT_MAPPER                      },
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Mash Tun\"]/notes"                ,
                                                                 PropertyNames::Equipment::mashTunNotes                    },
         {JsonRecordDefinition::FieldType::RequiredConstant    , "equipment_items[form=\"Lauter Tun\"]/name"               , nameForLauterTun},
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Lauter Tun\"]/type"               ,
                                                                 PropertyNames::Equipment::lauterTunType                   },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Lauter Tun\"]/maximum_volume"     ,
                                                                 PropertyNames::Equipment::lauterTunVolume_l               ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                             },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Lauter Tun\"]/loss"               ,
                                                                 PropertyNames::Equipment::lauterTunDeadspaceLoss_l        ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                             },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Lauter Tun\"]/grain_absorption_rate",
                                                                 BtString::NULL_STR                                          ,
                                                                 &BEER_JSON_SPECIFIC_VOLUME_UNIT_MAPPER                      }, // Assume meaningless for Lauter Tun.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Lauter Tun\"]/boil_rate_per_hour"   ,
                                                                 BtString::NULL_STR                                          ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                               }, // Assume meaningless for Lauter Tun.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Lauter Tun\"]/drain_rate_per_minute",
                                                                 BtString::NULL_STR                                          ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                               }, // Assume unimportant for Lauter Tun.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Lauter Tun\"]/weight"               ,
                                                                 PropertyNames::Equipment::lauterTunWeight_kg                ,
                                                                 &BEER_JSON_MASS_UNIT_MAPPER                                 },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Lauter Tun\"]/specific_heat"        ,
                                                                 PropertyNames::Equipment::lauterTunSpecificHeat_calGC       ,
                                                                 &BEER_JSON_SPECIFIC_HEAT_UNIT_MAPPER                        },
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Lauter Tun\"]/notes"                ,
                                                                 PropertyNames::Equipment::lauterTunNotes                    },
         {JsonRecordDefinition::FieldType::RequiredConstant    , "equipment_items[form=\"Brew Kettle\"]/name"                , nameForKettle},
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Brew Kettle\"]/type"                ,
                                                                 PropertyNames::Equipment::kettleType                        },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Brew Kettle\"]/maximum_volume"      ,
                                                                 PropertyNames::Equipment::kettleVolume_l                    ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                               },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Brew Kettle\"]/loss"                ,
                                                                 PropertyNames::Equipment::kettleTrubChillerLoss_l           ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                               },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Brew Kettle\"]/grain_absorption_rate",
                                                                 BtString::NULL_STR                                           ,
                                                                 &BEER_JSON_SPECIFIC_VOLUME_UNIT_MAPPER                       }, // Assume meaningless for Kettle.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Brew Kettle\"]/boil_rate_per_hour"   ,
                                                                 PropertyNames::Equipment::kettleEvaporationPerHour_l         ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                                },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Brew Kettle\"]/drain_rate_per_minute",
                                                                 PropertyNames::Equipment::kettleOutflowPerMinute_l           ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                                 },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Brew Kettle\"]/weight"       ,
                                                                 PropertyNames::Equipment::kettleWeight_kg            ,
                                                                 &BEER_JSON_MASS_UNIT_MAPPER                          },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Brew Kettle\"]/specific_heat",
                                                                 PropertyNames::Equipment::kettleSpecificHeat_calGC   ,
                                                                 &BEER_JSON_SPECIFIC_HEAT_UNIT_MAPPER                 },
         //
         // The next two fields are not part of the BeerJSON 1.0 standard.  But the BeerJSON validation schema currently
         // allows extensions here, and it's conceivable that a future version of BeerJSON might incorporate these or
         // similar fields.
         //
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Brew Kettle\"]/internal_diameter",
                                                                 PropertyNames::Equipment::kettleInternalDiameter_cm      ,
                                                                 &BEER_JSON_LENGTH_MAPPER                                 },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Brew Kettle\"]/opening_diameter",
                                                                 PropertyNames::Equipment::kettleOpeningDiameter_cm      ,
                                                                 &BEER_JSON_LENGTH_MAPPER                                },
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Brew Kettle\"]/notes"        ,
                                                                 PropertyNames::Equipment::kettleNotes                },
         {JsonRecordDefinition::FieldType::RequiredConstant    , "equipment_items[form=\"Fermenter\"]/name"           , nameForFermentor},
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Fermenter\"]/type"           ,
                                                                 PropertyNames::Equipment::fvType              },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Fermenter\"]/maximum_volume" ,
                                                                 PropertyNames::Equipment::fvVolume_l          ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                        },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Fermenter\"]/loss"           ,
                                                                 PropertyNames::Equipment::fvLoss_l            ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                        },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Fermenter\"]/grain_absorption_rate",
                                                                 BtString::NULL_STR                                         ,
                                                                 &BEER_JSON_SPECIFIC_VOLUME_UNIT_MAPPER                     }, // Assume meaningless for Fermentor.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Fermenter\"]/boil_rate_per_hour"   ,
                                                                 BtString::NULL_STR                                         ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                              }, // Assume meaningless for Fermentor.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Fermenter\"]/drain_rate_per_minute",
                                                                 BtString::NULL_STR                                         ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                              }, // Assume unimportant for Fermentor.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Fermenter\"]/weight"               ,
                                                                 BtString::NULL_STR                                         ,
                                                                 &BEER_JSON_MASS_UNIT_MAPPER                                }, // Assume unimportant for Fermentor.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Fermenter\"]/specific_heat"        ,
                                                                 BtString::NULL_STR                                         ,
                                                                 &BEER_JSON_SPECIFIC_HEAT_UNIT_MAPPER                       }, // Assume unimportant for Fermentor.
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Fermenter\"]/notes"                ,
                                                                 PropertyNames::Equipment::fvNotes                   },
         {JsonRecordDefinition::FieldType::RequiredConstant    , "equipment_items[form=\"Aging Vessel\"]/name"              , nameForAgingVessel},
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Aging Vessel\"]/type"              ,
                                                                 PropertyNames::Equipment::agingVesselType                  },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Aging Vessel\"]/maximum_volume"    ,
                                                                 PropertyNames::Equipment::agingVesselVolume_l              ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                              },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Aging Vessel\"]/loss"              ,
                                                                 PropertyNames::Equipment::agingVesselLoss_l                ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                              },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Aging Vessel\"]/grain_absorption_rate",
                                                                 BtString::NULL_STR                                            ,
                                                                 &BEER_JSON_SPECIFIC_VOLUME_UNIT_MAPPER                        }, // Assume meaningless for Aging Vessel.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Aging Vessel\"]/boil_rate_per_hour"   ,
                                                                 BtString::NULL_STR                                            ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                                 }, // Assume meaningless for Aging Vessel.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Aging Vessel\"]/drain_rate_per_minute",
                                                                 BtString::NULL_STR                                            ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                                 }, // Assume unimportant for Aging Vessel.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Aging Vessel\"]/weight"               ,
                                                                 BtString::NULL_STR                                            ,
                                                                 &BEER_JSON_MASS_UNIT_MAPPER                                   }, // Assume unimportant for Aging Vessel.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Aging Vessel\"]/specific_heat"        ,
                                                                 BtString::NULL_STR                                            ,
                                                                 &BEER_JSON_SPECIFIC_HEAT_UNIT_MAPPER                          }, // Assume unimportant for Aging Vessel.
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Aging Vessel\"]/notes"                ,
                                                                 PropertyNames::Equipment::agingVesselNotes                    },
         {JsonRecordDefinition::FieldType::RequiredConstant    , "equipment_items[form=\"Packaging Vessel\"]/name"             , nameForPackagingVessel},
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Packaging Vessel\"]/type"             ,
                                                                 PropertyNames::Equipment::packagingVesselType                 },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Packaging Vessel\"]/maximum_volume"   ,
                                                                 PropertyNames::Equipment::packagingVesselVolume_l             ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                                 },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Packaging Vessel\"]/loss"             ,
                                                                 PropertyNames::Equipment::packagingVesselLoss_l               ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                                 },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Packaging Vessel\"]/grain_absorption_rate",
                                                                 BtString::NULL_STR                                                ,
                                                                 &BEER_JSON_SPECIFIC_VOLUME_UNIT_MAPPER                            }, // Assume meaningless for Packaging Vessel.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Packaging Vessel\"]/boil_rate_per_hour"   ,
                                                                 BtString::NULL_STR                                                ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                                     }, // Assume meaningless for Packaging Vessel.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Packaging Vessel\"]/drain_rate_per_minute",
                                                                 BtString::NULL_STR                                                ,
                                                                 &BEER_JSON_VOLUME_UNIT_MAPPER                                     }, // Assume unimportant for Packaging Vessel.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Packaging Vessel\"]/weight"               ,
                                                                 BtString::NULL_STR                                                ,
                                                                 &BEER_JSON_MASS_UNIT_MAPPER                                       }, // Assume unimportant for Packaging Vessel.
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "equipment_items[form=\"Packaging Vessel\"]/specific_heat"        ,
                                                                 BtString::NULL_STR                                                ,
                                                                 &BEER_JSON_SPECIFIC_HEAT_UNIT_MAPPER                              }, // Assume unimportant for Packaging Vessel.
         {JsonRecordDefinition::FieldType::String              , "equipment_items[form=\"Packaging Vessel\"]/notes"                ,
                                                                 PropertyNames::Equipment::packagingVesselNotes                    },
      }
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for the FermentableBase part of FermentableAdditionType BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   JsonRecordDefinition const BEER_JSON_RECORD_DEFN_FERMENTABLE_IN_ADDITION {
      std::in_place_type_t<Fermentable>{},
      "fermentable base", // JSON record name
      {BeerJson_FermentableBase},
      JsonRecordDefinition::RecordType::Outline
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for the HopBase part of HopAdditionType BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   JsonRecordDefinition const BEER_JSON_RECORD_DEFN_HOP_IN_ADDITION {
      std::in_place_type_t<Hop>{},
      "hop base", // JSON record name
      {BeerJson_HopBase},
      JsonRecordDefinition::RecordType::Outline
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for the MiscBase part of MiscAdditionType BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   JsonRecordDefinition const BEER_JSON_RECORD_DEFN_MISC_IN_ADDITION {
      std::in_place_type_t<Misc>{},
      "misc base", // JSON record name
      {BeerJson_MiscBase},
      JsonRecordDefinition::RecordType::Outline
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for the YeastBase part of YeastAdditionType BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   JsonRecordDefinition const BEER_JSON_RECORD_DEFN_YEAST_IN_ADDITION {
      std::in_place_type_t<Yeast>{},
      "yeast base", // JSON record name
      {BeerJson_YeastBase},
      JsonRecordDefinition::RecordType::Outline
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for the WaterBase part of WaterAdditionType BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   JsonRecordDefinition const BEER_JSON_RECORD_DEFN_WATER_IN_ADDITION {
      std::in_place_type_t<Water>{},
      "water base", // JSON record name
      {BeerJson_WaterBase},
      JsonRecordDefinition::RecordType::Outline
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for fermentable_additions, hop_additions, misc_additions, yeast_additions, water_additions BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // The timing bit is the same across Fermentable, Hop, Misc and Yeast
   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_IngredientAdditionType_Timing {
      // Type                                                       XPath                      Q_PROPERTY                                       Value Decoder
      {JsonRecordDefinition::FieldType::WholeValueWithUnits       , "timing/time"            , PropertyNames::RecipeAddition::addAtTime_mins ,  &BEER_JSON_TIME_UNIT_MAPPER          },
      {JsonRecordDefinition::FieldType::WholeValueWithUnits       , "timing/duration"        , PropertyNames::RecipeAddition::duration_mins  ,  &BEER_JSON_TIME_UNIT_MAPPER          },
      {JsonRecordDefinition::FieldType::Bool                      , "timing/continuous"      , BtString::NULL_STR                            }, // Not supported -- see comment in model/RecipeAddition.h
      {JsonRecordDefinition::FieldType::MeasurementWithUnits      , "timing/specific_gravity", PropertyNames::RecipeAddition::addAtGravity_sg,  &BEER_JSON_DENSITY_UNIT_MAPPER       },
      {JsonRecordDefinition::FieldType::SingleUnitValue           , "timing/pH"              , PropertyNames::RecipeAddition::addAtAcidity_pH,  &BEER_JSON_ACIDITY_UNIT              },
      {JsonRecordDefinition::FieldType::Int                       , "timing/step"            , PropertyNames::RecipeAddition::step           },
      {JsonRecordDefinition::FieldType::Enum                      , "timing/use"             , PropertyNames::RecipeAddition::stage          ,  &RecipeAddition::stageStringMapping  },
   };

   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_IngredientAdditionType_Volume {
      // Type                                                 XPath     Q_PROPERTY                                Value Decoder
      {JsonRecordDefinition::FieldType::MeasurementWithUnits, "amount", PropertyNames::IngredientAmount::amount,  &BEER_JSON_VOLUME_UNIT_MAPPER},
   };

   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_IngredientAdditionType_MassOrVolume {
      // Type                                                       XPath     Q_PROPERTY                                Value Decoder
      {JsonRecordDefinition::FieldType::OneOfMeasurementsWithUnits, "amount", PropertyNames::IngredientAmount::amount,  &BEER_JSON_MASS_OR_VOLUME_UNIT_MAPPER},
   };

   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_IngredientAdditionType_MassVolumeOrCount {
      // Type                                                       XPath     Q_PROPERTY                                Value Decoder
      {JsonRecordDefinition::FieldType::OneOfMeasurementsWithUnits, "amount", PropertyNames::IngredientAmount::amount,  &BEER_JSON_MASS_VOLUME_OR_COUNT_UNIT_MAPPER},
   };

   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_FermentableAdditionType_Base {
      // Type                                   XPath  Q_PROPERTY                                              Value Decoder
      {JsonRecordDefinition::FieldType::Record, ""   , PropertyNames::RecipeAdditionFermentable::fermentable,  &BEER_JSON_RECORD_DEFN_FERMENTABLE_IN_ADDITION},
   };
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<RecipeAdditionFermentable> {
      std::in_place_type_t<RecipeAdditionFermentable>{},
      "fermentable_additions", // JSON record name
      {BeerJson_IngredientAdditionType_Timing, BeerJson_IngredientAdditionType_MassOrVolume, BeerJson_FermentableAdditionType_Base}
   };

   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_HopAdditionType_Base {
      // Type                                   XPath  Q_PROPERTY                              Value Decoder
      {JsonRecordDefinition::FieldType::Record, ""   , PropertyNames::RecipeAdditionHop::hop,  &BEER_JSON_RECORD_DEFN_HOP_IN_ADDITION},
   };
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<RecipeAdditionHop> {
      std::in_place_type_t<RecipeAdditionHop>{},
      "hop_additions", // JSON record name
      {BeerJson_IngredientAdditionType_Timing, BeerJson_IngredientAdditionType_MassOrVolume, BeerJson_HopAdditionType_Base}
   };

   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_MiscAdditionType_Base {
      // Type                                   XPath  Q_PROPERTY                                Value Decoder
      {JsonRecordDefinition::FieldType::Record, ""   , PropertyNames::RecipeAdditionMisc::misc,  &BEER_JSON_RECORD_DEFN_MISC_IN_ADDITION},
   };
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<RecipeAdditionMisc> {
      std::in_place_type_t<RecipeAdditionMisc>{},
      "misc_additions", // JSON record name
      {BeerJson_IngredientAdditionType_Timing, BeerJson_IngredientAdditionType_MassVolumeOrCount, BeerJson_MiscAdditionType_Base}
   };

   std::initializer_list<JsonRecordDefinition::FieldDefinition> const BeerJson_YeastAdditionType_Base {
      // Type                                   XPath  Q_PROPERTY                                  Value Decoder
      {JsonRecordDefinition::FieldType::Record, ""   , PropertyNames::RecipeAdditionYeast::yeast,  &BEER_JSON_RECORD_DEFN_YEAST_IN_ADDITION},
   };
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<RecipeAdditionYeast> {
      std::in_place_type_t<RecipeAdditionYeast>{},
      "yeast_additions", // JSON record name
      {BeerJson_IngredientAdditionType_Timing, BeerJson_IngredientAdditionType_MassVolumeOrCount, BeerJson_YeastAdditionType_Base}
   };

   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<BoilStep> {
      std::in_place_type_t<BoilStep>{},
      "boil_steps", // JSON record name (not actually used as BoilStep always part of a Boil)
      {
         // Type                                                 XPath                Q_PROPERTY                                    Value Decoder
         {JsonRecordDefinition::FieldType::String              , "name"             , PropertyNames:: NamedEntity::name           , {}, Serialization::emptyString()},
         {JsonRecordDefinition::FieldType::String              , "description"      , PropertyNames::        Step::description    },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "start_temperature", PropertyNames::    StepBase::startTemp_c    , &BEER_JSON_TEMPERATURE_UNIT_MAPPER  },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "end_temperature"  , PropertyNames::        Step::endTemp_c      , &BEER_JSON_TEMPERATURE_UNIT_MAPPER  },
         {JsonRecordDefinition::FieldType::WholeValueWithUnits , "ramp_time"        , PropertyNames::    StepBase::rampTime_mins  , &BEER_JSON_TIME_UNIT_MAPPER         },
         {JsonRecordDefinition::FieldType::WholeValueWithUnits , "step_time"        , PropertyNames::    StepBase::stepTime_mins  , &BEER_JSON_TIME_UNIT_MAPPER         },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "start_gravity"    , PropertyNames::StepExtended::startGravity_sg, &BEER_JSON_DENSITY_UNIT_MAPPER      },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "end_gravity"      , PropertyNames::StepExtended::  endGravity_sg, &BEER_JSON_DENSITY_UNIT_MAPPER      },
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "start_ph"         , PropertyNames::        Step::startAcidity_pH, &BEER_JSON_ACIDITY_UNIT             },
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "end_ph"           , PropertyNames::        Step::endAcidity_pH  , &BEER_JSON_ACIDITY_UNIT             },
         {JsonRecordDefinition::FieldType::Enum                , "chilling_type"    , PropertyNames::    BoilStep::chillingType   , &BoilStep::chillingTypeStringMapping},
      }
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for boil BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Boil> {
      std::in_place_type_t<Boil>{},
      "boil", // JSON record name.  Note that it's singular (for some unexplained reason)
      {
         // Type                                                 XPath            Q_PROPERTY                          Value Decoder
         // name is not required on a BeerJSON boil; only boil_time is.
         {JsonRecordDefinition::FieldType::String              , "name"         , PropertyNames::NamedEntity::name  },
         {JsonRecordDefinition::FieldType::String              , "description"  , PropertyNames::Boil::description  },
         {JsonRecordDefinition::FieldType::String              , "notes"        , PropertyNames::Boil::notes        },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "pre_boil_size", PropertyNames::Boil::preBoilSize_l, &BEER_JSON_VOLUME_UNIT_MAPPER   },
         {JsonRecordDefinition::FieldType::WholeValueWithUnits , "boil_time"    , PropertyNames::Boil::boilTime_mins, &BEER_JSON_TIME_UNIT_MAPPER     },
         {JsonRecordDefinition::FieldType::ListOfRecords       , "boil_steps"   , PropertyNames::StepOwnerBase::steps, &BEER_JSON_RECORD_DEFN<BoilStep>},
      }
   };

   /**
    * \brief BeerJSON's IBUMethodType only has "Rager", "Tinseth", "Garetz" and "Other", so we map our other formulae to
    *        "Other".  (BeerJSON also asks that "Other" be used if a formula is modified in any way, eg to support
    *        whirlpool/flameout additions.  We take the view that it is more useful to say which formula the IBUs are
    *        based on, even though we make some generic adjustments, eg for hop form and first wort hopping.)
    *
    *        Because several of our formulae map to "Other", the mapping from string to enum isn't well-defined: reading
    *        "Other" gives the first match (Noonan).  This doesn't matter, as, per the comments in the Recipe record
    *        definition below, we ignore the formula when reading in.
    */
   EnumStringMapping const BEER_JSON_IBU_FORMULA_MAPPER {
      {Ibu::Formula::Tinseth, "Tinseth"},
      {Ibu::Formula::Rager  , "Rager"  },
      {Ibu::Formula::Noonan , "Other"  },
      {Ibu::Formula::Garetz , "Garetz" },
      {Ibu::Formula::Daniels, "Other"  },
      {Ibu::Formula::mIbu   , "Other"  },
      {Ibu::Formula::Smph   , "Other"  },
      {Ibu::Formula::Mosher , "Other"  },
      {Ibu::Formula::Burch  , "Other"  },
   };

   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for recipes BeerJSON records
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   template<> JsonRecordDefinition const BEER_JSON_RECORD_DEFN<Recipe> {
      std::in_place_type_t<Recipe>{},
      "recipes", // JSON record name
      {
         // Type                                                 XPath                      Q_PROPERTY                                Value Decoder
         {JsonRecordDefinition::FieldType::String              , "name"                   , PropertyNames::NamedEntity::name        , {}, Serialization::emptyString()},
         {JsonRecordDefinition::FieldType::Enum                , "type"                   , PropertyNames::Recipe::type             , &Recipe::typeStringMapping},
         {JsonRecordDefinition::FieldType::String              , "author"                 , PropertyNames::Recipe::brewer           , {}, Serialization::emptyString()},
         {JsonRecordDefinition::FieldType::String              , "coauthor"               , PropertyNames::Recipe::assistantBrewer       },
         {JsonRecordDefinition::FieldType::DateOrDateTimeLocal                , "created"                , PropertyNames::Recipe::date             },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "batch_size"             , PropertyNames::Recipe::batchSize_l      , &BEER_JSON_VOLUME_UNIT_MAPPER},
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "efficiency/brewhouse"   , PropertyNames::Recipe::brewhouseEfficiency_pct, &BEER_JSON_PERCENT_UNIT      },
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "efficiency/conversion"  , BtString::NULL_STR                      , &BEER_JSON_PERCENT_UNIT      }, // .:TBD:. Do we want to support this optional BeerJSON field?
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "efficiency/lauter"      , BtString::NULL_STR                      , &BEER_JSON_PERCENT_UNIT      }, // .:TBD:. Do we want to support this optional BeerJSON field?
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "efficiency/mash"        , BtString::NULL_STR                      , &BEER_JSON_PERCENT_UNIT      }, // .:TBD:. Do we want to support this optional BeerJSON field?
         {JsonRecordDefinition::FieldType::Record              , "style"                  , PropertyNames::Recipe::style,
                                                                                            &BEER_JSON_RECORD_DEFN_STYLE_IN_RECIPE},
         {JsonRecordDefinition::FieldType::ListOfRecords       , "ingredients/"
                                                                 "fermentable_additions"  , PropertyNames::Recipe::fermentableAdditions,
                                                                                            &BEER_JSON_RECORD_DEFN<RecipeAdditionFermentable>,
                                                                                            Serialization::emptyList()},
         {JsonRecordDefinition::FieldType::ListOfRecords       , "ingredients/"
                                                                 "hop_additions"          , PropertyNames::Recipe::hopAdditions,
                                                                                            &BEER_JSON_RECORD_DEFN<RecipeAdditionHop>},
         {JsonRecordDefinition::FieldType::ListOfRecords       , "ingredients/"
                                                                 "miscellaneous_additions", PropertyNames::Recipe::miscAdditions,
                                                                                            &BEER_JSON_RECORD_DEFN<RecipeAdditionMisc>},
         {JsonRecordDefinition::FieldType::ListOfRecords       , "ingredients/"
                                                                 "culture_additions"      , PropertyNames::Recipe::yeastAdditions,
                                                                                            &BEER_JSON_RECORD_DEFN<RecipeAdditionYeast>},
         // NOTE that, per comments elsewhere, we no longer support the ingredients/water_additions array.  It feels
         // like it's a slightly incomplete part of both BeerXML and BeerJSON.
         {JsonRecordDefinition::FieldType::Record              , "mash"                   , PropertyNames::Recipe::mash,
                                                                                            &BEER_JSON_RECORD_DEFN<Mash>},
         {JsonRecordDefinition::FieldType::String              , "notes"                  , PropertyNames::Recipe::notes         },
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "original_gravity"       , PropertyNames::Recipe::og            , &BEER_JSON_DENSITY_UNIT_MAPPER},
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "final_gravity"          , PropertyNames::Recipe::fg            , &BEER_JSON_DENSITY_UNIT_MAPPER},
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "alcohol_by_volume"      , PropertyNames::Recipe::ABV_pct       , &BEER_JSON_PERCENT_UNIT       },
         //
         // BeerJSON's ibu_estimate field is an IBUEstimateType object, whose only field is method (which ideally should
         // be renamed per https://github.com/beerjson/beerjson/issues/223).  There is nowhere for the estimated IBUs
         // themselves.
         //
         // As with dotBeer, we write out the formula, but ignore it on reading in (by dint of the Recipe constructor not
         // looking for it in the NamedParameterBundle -- per comments in JsonRecord::load), because the formula is a
         // global setting rather than an attribute of the recipe.  See BEER_JSON_IBU_FORMULA_MAPPER above.
         //
         {JsonRecordDefinition::FieldType::Enum                , "ibu_estimate/method"    , PropertyNames::Recipe::ibuFormula    , &BEER_JSON_IBU_FORMULA_MAPPER},
         {JsonRecordDefinition::FieldType::MeasurementWithUnits, "color_estimate"         , PropertyNames::Recipe::color_srm     , &BEER_JSON_COLOR_UNIT_MAPPER  },
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "beer_pH"                , PropertyNames::Recipe::beerAcidity_pH, &BEER_JSON_ACIDITY_UNIT       },
         // TBD: IDK why this has no units in contrast with styles/carbonation/minimum and styles/carbonation/maximum
         //      See https://github.com/beerjson/beerjson/issues/207
         {JsonRecordDefinition::FieldType::Double              , "carbonation"            , PropertyNames::Recipe::carbonation_vols       },
         {JsonRecordDefinition::FieldType::SingleUnitValue     , "apparent_attenuation"   , PropertyNames::Recipe::apparentAttenuation_pct,
                                                                                            &BEER_JSON_PERCENT_UNIT                       },
         {JsonRecordDefinition::FieldType::Record              , "fermentation"           , PropertyNames::Recipe::fermentation           ,
                                                                                            &BEER_JSON_RECORD_DEFN<Fermentation>    },
         {JsonRecordDefinition::FieldType::Record              , "packaging"              , BtString::NULL_STR                }, // .:TODO:. We should add support for this
         {JsonRecordDefinition::FieldType::Record              , "boil"                   , PropertyNames::Recipe::boil       ,
                                                                                            &BEER_JSON_RECORD_DEFN<Boil>},
         {JsonRecordDefinition::FieldType::String              , "taste/notes"            , PropertyNames::Recipe::tasteNotes, {}, Serialization::emptyString()},
         //
         // The taste rating is optional for us, but, if the (optional) taste object is present, it requires a
         // rating.  Since taste/notes is always written (see above), we write 0 for an unset rating.  A rating of 0 is
         // not realistic (even "Problematic" beers typically score more than that), so, on reading, we treat 0 as "not
         // set".
         //
         {JsonRecordDefinition::FieldType::Double              , "taste/rating"           , PropertyNames::Recipe::tasteRating, {}, Serialization::NullSentinel{0.0}},
         // BeerJSON and BeerXML don't say explicitly, but it's reasonable to assume this is a US pint
         // Note that we write this out but ignore it on reading in (by dint of the Recipe constructor not looking for
         // it in the NamedParameterBundle -- per comments in JsonRecord::load and XmlRecord::load).
         {JsonRecordDefinition::FieldType::Double              , "calories_per_pint"      , PropertyNames::Recipe::caloriesPerUsPint},
      }
   };


   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for packaging BeerJSON records TODO
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
//      JsonRecordDefinition::create< JsonNamedEntityRecord< Packaging > >,


   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   // Field mappings for root of BeerJSON document
   //»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»»
   JsonRecordDefinition const BEER_JSON_RECORD_DEFN_ROOT {
      "beerjson", // JSON record name
      nullptr,
      "",         // NamedEntity class name
      "",         // Localised name
      {},         // upAndDownCasters
      JsonRecordDefinition::create<JsonRecord>,
      {
         // Type                                             Name                         Q_PROPERTY            Value Decoder
         {JsonRecordDefinition::FieldType::RequiredConstant, "version"                  , beerJsonVersionWeSupport},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "fermentables"             , BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Fermentable >},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "miscellaneous_ingredients", BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Misc        >},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "hop_varieties"            , BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Hop         >},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "cultures"                 , BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Yeast       >},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "profiles"                 , BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Water       >},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "styles"                   , BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Style       >},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "mashes"                   , BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Mash        >},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "recipes"                  , BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Recipe      >},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "equipments"               , BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Equipment   >},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "fermentations"            , BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Fermentation>},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "boil"                     , BtString::NULL_STR  , &BEER_JSON_RECORD_DEFN<Boil        >},
         {JsonRecordDefinition::FieldType::ListOfRecords   , "packaging"                , BtString::NULL_STR  , /* TODO */}
      },
      JsonRecordDefinition::RecordType::Normal
   };

   //
   // The mapping we use between BeerJSON structure and our own object structure
   //
   JsonCoding const BEER_JSON_1_CODING{
      // Yes, it is odd that BeerJSON 1.0 uses version number 2.06.  AFAICT this is because BeerJSON 1.0 took its
      // starting point as the unfinished BeerXML 2.01 specification.
      "BeerJSON 1.0",
      *beerJsonVersionWeSupport, // "2.06",
      JsonSchema::Id::BeerJSON_2_1,
      BEER_JSON_RECORD_DEFN_ROOT
   };

   //=-=-=-=-=-=-=-=-

   /**
    * \brief This function first validates the input file against a JSON schema (https://json-schema.org/)
    */
   bool validateAndLoad(QString const & targetFolderPath, QString const & fileName, QTextStream & userMessage) {
      boost::json::value inputDocument;
      try {
         inputDocument = JsonUtils::loadJsonDocument(fileName);
      } catch (std::exception const & exception) {
         qWarning() <<
            Q_FUNC_INFO << "Caught exception while reading" << fileName << ":" << exception.what();
         userMessage << exception.what();
         return false;
      }

      //
      // If there are ever multiple versions of BeerJSON, this is where we'll work out which one to use for reading
      // this file.  For now, we just log some info.
      //
      // Note that, at this point, because we have not yet validated it against a JSON schema, we can't make any
      // assumptions about the input document - hence all the if statements in the block of code here.
      //
      // The root of a JSON document should be an object named "beerjson"
      //
      QString beerJsonVersion = "";
      if (!inputDocument.is_object()) {
         qWarning() << Q_FUNC_INFO << "Root of" << fileName << "is not a JSON object";
      } else {
         boost::json::object const & documentRoot = inputDocument.as_object();
         if (!documentRoot.contains("beerjson")) {
            qWarning() << Q_FUNC_INFO << "No beerjson root object found in" << fileName;
         } else {
            boost::json::value const & beerJsonValue = documentRoot.at("beerjson");
            if (!beerJsonValue.is_object()) {
               qWarning() << Q_FUNC_INFO << "beerjson element in" << fileName << "is not a JSON object";
            } else {
               boost::json::object const & beerJson = beerJsonValue.as_object();
               boost::json::value const * bjVer = beerJson.if_contains("version");
               if (!bjVer) {
                  qWarning() << Q_FUNC_INFO << "No version found in" << fileName;
               } else {
                  //
                  // Version is a JSON number (in JavaScript’s double-precision floating-point format).  It would be
                  // nice if we could get hold of the raw string from the JSON file (because, really, version is
                  // integer-dot-integer so a string would be easier to parse).  However, AFAICT, there isn't a way to
                  // do this with Boost.JSON.
                  //
                  qDebug() << Q_FUNC_INFO << "Version" << *bjVer << "(" << bjVer->kind() << ")";
                  double const * bjVersion = bjVer->if_double();
                  if (!bjVersion) {
                     qDebug() << Q_FUNC_INFO << "Could not parse version" << bjVer << "in" << fileName;
                  } else {
                     qDebug() << Q_FUNC_INFO << "BeerJSON version of" << fileName << "is" << *bjVersion;
                     beerJsonVersion = QString::number(*bjVersion);
                  }
               }
            }
         }
      }

      if (beerJsonVersion.isEmpty()) {
         qWarning() << Q_FUNC_INFO << "Unable to read BeerJSON version from" << fileName;
         userMessage << "Invalid BeerJSON file: could not read version number";
         return false;
      }

      //
      // Per above, for the moment, we assume everything is BeerJSON 1.0 (using version number 2.06 per comment above)
      // and validate against that schema.
      //
      // Obviously, in time, if and when BeerJSON evolves, we'll want to do something less hard-coded here!
      //
      if (beerJsonVersion != beerJsonVersionWeSupport) {
         qWarning() <<
            Q_FUNC_INFO << "BeerJSON version " << beerJsonVersion << "differs from what we are expecting (" <<
            beerJsonVersionWeSupport << ")";
      }

      // If you want to check what Boost.JSON read from the file (eg to debug escaping issues etc), uncomment the next
      // line.
//      qDebug() << Q_FUNC_INFO << "JSON file read in is:" << inputDocument;

      return BEER_JSON_1_CODING.validateLoadAndStoreInDb(targetFolderPath, inputDocument, userMessage);
   }

   //
   // Fixes we make to the model before we write it out, for things that are valid in our model but not in BeerJSON (see
   // DotBeer.cpp for the dotBeer equivalent).  Default does nothing.
   //
   template<class NE> void prepareForExport([[maybe_unused]] NE & ne) {
      return;
   }

   // In BeerJSON, a mash or fermentation must have at least one step.  (There is no such rule for a boil.)
   template<> void prepareForExport(Mash         & mash        ) { ImportExport::ensureHasSteps(mash        ); return; }
   template<> void prepareForExport(Fermentation & fermentation) { ImportExport::ensureHasSteps(fermentation); return; }

   // Unlike in dotBeer, a BeerJSON recipe contains its mash and fermentation, rather than referring to them
   template<> void prepareForExport(Recipe & recipe) {
      if (auto mash = recipe.mash(); mash) {
         ImportExport::ensureHasSteps(*mash);
      }
      if (auto fermentation = recipe.fermentation(); fermentation) {
         ImportExport::ensureHasSteps(*fermentation);
      }
      return;
   }

   //
   // Post-processing of the generated JSON for top-level records, for things that are required in BeerJSON but which
   // we can't easily express in the JsonRecordDefinition (see DotBeer.cpp for the dotBeer equivalent).  Default does
   // nothing.
   //
   template<class NE> void tidyJson([[maybe_unused]] boost::json::array & outputArray) {
      return;
   }

   //
   // A BeerJSON fermentable must have a yield object, with at least one of fine_grind, coarse_grind,
   // fine_coarse_difference and potential.  Our own rule is slightly stricter (see Fermentable::hasYield), so we
   // shouldn't have any fermentables without a yield.  But this is a safety net to ensure that, if we do, we still
   // write a valid file.  If there is no yield, we write a fine grind yield of 0, which is what the calculations assume
   // anyway.
   //
   template<> void tidyJson<Fermentable>(boost::json::array & outputArray) {
      for (auto & fermentableValue : outputArray) {
         auto & fermentable = fermentableValue.as_object();
         auto const yield = fermentable.find("yield");
         if (yield == fermentable.end() || !yield->value().is_object() || yield->value().as_object().empty()) {
            qWarning() <<
               Q_FUNC_INFO << "Fermentable" << fermentable.at("name").as_string().c_str() << "has no yield, so writing "
               "fine grind yield of 0";
            fermentable["yield"] = boost::json::object{
               {"fine_grind", boost::json::object{{"unit", "%"}, {"value", 0.0}}}
            };
         }
      }
      return;
   }

   //
   // BeerJSON ranges require both minimum and maximum, but we allow either to be unset (eg BeerXML's MIN_TEMPERATURE and
   // MAX_TEMPERATURE on YEAST are each optional).  See JsonUtils::removeIncompleteRanges.
   //
   template<> void tidyJson<Yeast>(boost::json::array & outputArray) {
      JsonUtils::removeIncompleteRanges(outputArray, {"temperature_range", "attenuation_range"});
      return;
   }

   template<> void tidyJson<Style>(boost::json::array & outputArray) {
      JsonUtils::removeIncompleteRanges(outputArray, {"original_gravity", "final_gravity",
                                                      "international_bitterness_units", "color", "carbonation",
                                                      "alcohol_by_volume"});
      return;
   }

}


bool BeerJson::import(QString const & targetFolderPath, QString const & filename, QTextStream & userMessage) {
   return ImportExport::runImport(
      [&](QTextStream & loadMessage) { return validateAndLoad(targetFolderPath, filename, loadMessage); },
      userMessage
   );
}

namespace BeerJson {
   //
   // This private implementation class holds all private non-virtual members of Exporter
   //
   class Exporter::impl {
   public:

      /**
      * Constructor
      */
      impl(Exporter & self,
         QFileDevice & outFile,
         QTextStream & userMessage) : self{self},
                                      m_outFile{outFile},
                                      m_userMessage{userMessage} {
         // We have to pass in jsonVersionWeSupport as a double, not a char * or a std::string, otherwise it will get
         // quotes put around it.
         this->outputDocument["beerjson"] = { {"version", std::atof(*beerJsonVersionWeSupport)} };
         return;
      }

      /**
      * Destructor
      */
      ~impl() = default;

      Exporter & self;
      QFileDevice & m_outFile;
      QTextStream & m_userMessage;
      bool m_writtenToFile = false;
      bool m_failed = false;

      boost::json::object outputDocument = {};

   };

   Exporter::Exporter(QFileDevice & outFile, QTextStream & userMessage) :
      pimpl{std::make_unique<impl>(*this, outFile, userMessage)} {
      return;
   }

   Exporter::~Exporter() {
      (void)this->close();
      return;
   }

   template<class NE> void Exporter::add(QList<NE const *> const & nes) {
      if (this->pimpl->m_failed) {
         return;
      }

      // Any corrections we make in prepareForExport should not create new versions of Recipes
      RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

      QList< std::shared_ptr<NamedEntity> > objectsToWrite;
      objectsToWrite.reserve(nes.size());
      for (NE const * ne : nes) {
         //
         // We have to cast away const on ne, as otherwise we'll end up with static_pointer to const that's harder to
         // cast away.  Or we'd have to write const and non-const versions of all the functions we're calling, which
         // is strictly correct but a bit overkill here.
         //
         std::shared_ptr<NE> neToWrite = ObjectStoreWrapper::getSharedFromRaw(const_cast<NE *>(ne));
         prepareForExport(*neToWrite);
         objectsToWrite.append(std::static_pointer_cast<NamedEntity>(neToWrite));
      }
      boost::json::array outputArray;
      // BeerJSON doesn't support folder paths, so we just hard-code the first argument here, as it won't be used
      if (!JsonRecord::listToJson(QString{""},
                                  objectsToWrite,
                                  outputArray,
                                  BEER_JSON_1_CODING,
                                  BEER_JSON_RECORD_DEFN<NE>,
                                  this->pimpl->m_userMessage)) {
         this->pimpl->m_failed = true;
         return;
      }
      tidyJson<NE>(outputArray);
      this->pimpl->outputDocument["beerjson"].get_object()[*BEER_JSON_RECORD_DEFN<NE>.m_recordName] = outputArray;
      return;
   }

   //
   // Instantiate the above template function for the types that are going to use it
   // (This is all just a trick to allow the template definition to be here in the .cpp file and not in the header,
   // which means, amongst other things, that we can reference the pimpl.)
   //
   template void Exporter::add(QList<Hop          const *> const & nes);
   template void Exporter::add(QList<Fermentable  const *> const & nes);
   template void Exporter::add(QList<Yeast        const *> const & nes);
   template void Exporter::add(QList<Misc         const *> const & nes);
   template void Exporter::add(QList<Water        const *> const & nes);
   template void Exporter::add(QList<Style        const *> const & nes);
   template void Exporter::add(QList<MashStep     const *> const & nes);
   template void Exporter::add(QList<Mash         const *> const & nes);
   template void Exporter::add(QList<Fermentation const *> const & nes);
   template void Exporter::add(QList<Boil         const *> const & nes);
   template void Exporter::add(QList<Equipment    const *> const & nes);
   // Following two lines are commented out as neither Instruction nor BrewLog is part of BeerJSON.
//   template void Exporter::add(QList<Instruction const *> const & nes);
//   template void Exporter::add(QList<BrewLog    const *> const & nes);
   template void Exporter::add(QList<Recipe      const *> const & nes);

   bool Exporter::close() {
      if (this->pimpl->m_failed) {
         return false;
      }
      if (this->pimpl->m_writtenToFile) {
         return true;
      }

      OStreamWriterForQFile outStream(this->pimpl->m_outFile);
      JsonUtils::serialize(outStream, this->pimpl->outputDocument, "  ");

      if (this->pimpl->m_outFile.error() != QFileDevice::NoError || !this->pimpl->m_outFile.flush()) {
         this->pimpl->m_userMessage << this->pimpl->m_outFile.errorString();
         this->pimpl->m_failed = true;
         return false;
      }
      this->pimpl->m_writtenToFile = true;

      return true;
   }

}