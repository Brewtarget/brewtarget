/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/Yeast.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Samuel Östling <MrOstling@gmail.com>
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
#include "model/Yeast.h"

#include <algorithm>
#include <cmath>

#include <QDebug>

#include <boost/container/flat_set.hpp>

#include "database/ObjectStoreWrapper.h"
#include "measurement/Measurement.h"
#include "measurement/PhysicalConstants.h"
#include "measurement/Unit.h"
#include "model/Folder.h"
#include "model/StockPurchaseYeast.h"
#include "model/NamedParameterBundle.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionYeast.h"
#include "utils/AutoCompare.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_Yeast.cpp"
#endif

QString Yeast::localisedName() { return tr("Yeast"); }
QString Yeast::localisedName_alcoholTolerance_pct     () { return tr("Alcohol Tolerance"           ); }
QString Yeast::localisedName_attenuationTypical_pct   () { return tr("Typical Attenuation"         ); }
QString Yeast::localisedName_attenuationMax_pct       () { return tr("Max Attenuation"             ); }
QString Yeast::localisedName_attenuationMin_pct       () { return tr("Min Attenuation"             ); }
QString Yeast::localisedName_bestFor                  () { return tr("Best For"                    ); }
QString Yeast::localisedName_flocculation             () { return tr("Flocculation"                ); }
QString Yeast::localisedName_form                     () { return tr("Form"                        ); }
QString Yeast::localisedName_glucoamylasePositive     () { return tr("Glucoamylase Positive"       ); }
QString Yeast::localisedName_killerNeutral            () { return tr("Killer Neutral"              ); }
QString Yeast::localisedName_killerProducingK1Toxin   () { return tr("Killer Producing K1 Toxin"   ); }
QString Yeast::localisedName_killerProducingK28Toxin  () { return tr("Killer Producing K28 Toxin"  ); }
QString Yeast::localisedName_killerProducingK2Toxin   () { return tr("Killer Producing K2 Toxin"   ); }
QString Yeast::localisedName_killerProducingKlusToxin () { return tr("Killer Producing Klus Toxin" ); }
QString Yeast::localisedName_laboratory               () { return tr("Laboratory"                  ); }
QString Yeast::localisedName_maxReuse                 () { return tr("Max Reuse"                   ); }
QString Yeast::localisedName_maxTemperature_c         () { return tr("Max Temperature"             ); }
QString Yeast::localisedName_minTemperature_c         () { return tr("Min Temperature"             ); }
QString Yeast::localisedName_notes                    () { return tr("Notes"                       ); }
QString Yeast::localisedName_cellsPerPacket_billions  () { return tr("Cells Per Packet (Billions)" ); }
QString Yeast::localisedName_packetSize               () { return tr("Packet Size"                 ); }
QString Yeast::localisedName_packetSizeQuantity       () { return tr("Packet Size Quantity"        ); }
QString Yeast::localisedName_packetSizeUnit           () { return tr("Packet Size Unit"            ); }
QString Yeast::localisedName_phenolicOffFlavorPositive() { return tr("Phenolic Off Flavor Positive"); }
QString Yeast::localisedName_productId                () { return tr("Product ID"                  ); }
QString Yeast::localisedName_type                     () { return tr("Type"                        ); }

EnumStringMapping const Yeast::typeStringMapping {
   {Yeast::Type::Ale         , "ale"          },
   {Yeast::Type::Lager       , "lager"        },
   {Yeast::Type::Wheat       , "wheat"        },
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

EnumDisplayNameMapping const Yeast::typeDisplayNames {"Yeast", {
   {Yeast::Type::Ale         , QT_TRANSLATE_NOOP("Yeast", "Ale"          )},
   {Yeast::Type::Lager       , QT_TRANSLATE_NOOP("Yeast", "Lager"        )},
   {Yeast::Type::Wheat       , QT_TRANSLATE_NOOP("Yeast", "Wheat"        )},
   {Yeast::Type::Other       , QT_TRANSLATE_NOOP("Yeast", "Other"        )},
   {Yeast::Type::Wine        , QT_TRANSLATE_NOOP("Yeast", "Wine"         )},
   {Yeast::Type::Champagne   , QT_TRANSLATE_NOOP("Yeast", "Champagne"    )},
   {Yeast::Type::Bacteria    , QT_TRANSLATE_NOOP("Yeast", "Bacteria"     )},
   {Yeast::Type::Brett       , QT_TRANSLATE_NOOP("Yeast", "Brett"        )},
   {Yeast::Type::Kveik       , QT_TRANSLATE_NOOP("Yeast", "Kveik"        )},
   {Yeast::Type::Lacto       , QT_TRANSLATE_NOOP("Yeast", "Lacto"        )},
   {Yeast::Type::Malolactic  , QT_TRANSLATE_NOOP("Yeast", "Malolactic"   )},
   {Yeast::Type::MixedCulture, QT_TRANSLATE_NOOP("Yeast", "Mixed-culture")},
   {Yeast::Type::Pedio       , QT_TRANSLATE_NOOP("Yeast", "Pedio"        )},
   {Yeast::Type::Spontaneous , QT_TRANSLATE_NOOP("Yeast", "Spontaneous"  )},
}};

EnumStringMapping const Yeast::formStringMapping {
   {Yeast::Form::Liquid , "liquid" },
   {Yeast::Form::Dry    , "dry"    },
   {Yeast::Form::Slant  , "slant"  },
   {Yeast::Form::Culture, "culture"},
   {Yeast::Form::Dregs  , "dregs"  },
};

EnumDisplayNameMapping const Yeast::formDisplayNames  {"Yeast", {
   {Yeast::Form::Liquid , QT_TRANSLATE_NOOP("Yeast", "Liquid" )},
   {Yeast::Form::Dry    , QT_TRANSLATE_NOOP("Yeast", "Dry"    )},
   {Yeast::Form::Slant  , QT_TRANSLATE_NOOP("Yeast", "Slant"  )},
   {Yeast::Form::Culture, QT_TRANSLATE_NOOP("Yeast", "Culture")},
   {Yeast::Form::Dregs  , QT_TRANSLATE_NOOP("Yeast", "Dregs"  )},
}};

EnumStringMapping const Yeast::flocculationStringMapping {
   {Yeast::Flocculation::VeryLow   , "very low"   },
   {Yeast::Flocculation::Low       , "low"        },
   {Yeast::Flocculation::MediumLow , "medium low" },
   {Yeast::Flocculation::Medium    , "medium"     },
   {Yeast::Flocculation::MediumHigh, "medium high"},
   {Yeast::Flocculation::High      , "high"       },
   {Yeast::Flocculation::VeryHigh  , "very high"  },
};

EnumDisplayNameMapping const Yeast::flocculationDisplayNames {"Yeast", {
   {Yeast::Flocculation::VeryLow   , QT_TRANSLATE_NOOP("Yeast", "Very Low"   )},
   {Yeast::Flocculation::Low       , QT_TRANSLATE_NOOP("Yeast", "Low"        )},
   {Yeast::Flocculation::MediumLow , QT_TRANSLATE_NOOP("Yeast", "Medium Low" )},
   {Yeast::Flocculation::Medium    , QT_TRANSLATE_NOOP("Yeast", "Medium"     )},
   {Yeast::Flocculation::MediumHigh, QT_TRANSLATE_NOOP("Yeast", "Medium High")},
   {Yeast::Flocculation::High      , QT_TRANSLATE_NOOP("Yeast", "High"       )},
   {Yeast::Flocculation::VeryHigh  , QT_TRANSLATE_NOOP("Yeast", "Very High"  )},
}};


bool Yeast::compareWith(NamedEntity const & other, QList<BtStringConst const *> * propertiesThatDiffer) const {
   // Base class (NamedEntity) will have ensured this cast is valid
   Yeast const & rhs = static_cast<Yeast const &>(other);
   // Base class will already have ensured names are equal
    bool const outlinesAreEqual{
      // "Outline" fields: In BeerJSON, all these fields are in the YeastBase type
      AUTO_PROPERTY_COMPARE(this, rhs, m_type      , PropertyNames::Yeast::type      , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_form      , PropertyNames::Yeast::form      , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_laboratory, PropertyNames::Yeast::laboratory, propertiesThatDiffer) && // = producer in BeerJSON
      AUTO_PROPERTY_COMPARE(this, rhs, m_productId , PropertyNames::Yeast::productId , propertiesThatDiffer)
   };

   // If either object is an outline (see comment in model/OutlineableNamedEntity.h) then there is no point comparing
   // any more fields.  Note that an object will only be an outline whilst it is being read in from a BeerJSON file.
   if (this->m_outline || rhs.m_outline) {
      return outlinesAreEqual;
   }

   return (
      outlinesAreEqual &&
      // Remaining BeerJSON fields -- excluding inventories
      AUTO_PROPERTY_COMPARE(this, rhs, m_minTemperature_c         , PropertyNames::Yeast::minTemperature_c         , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_maxTemperature_c         , PropertyNames::Yeast::maxTemperature_c         , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_alcoholTolerance_pct     , PropertyNames::Yeast::alcoholTolerance_pct     , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_flocculation             , PropertyNames::Yeast::flocculation             , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_attenuationMin_pct       , PropertyNames::Yeast::attenuationMin_pct       , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_attenuationMax_pct       , PropertyNames::Yeast::attenuationMax_pct       , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_notes                    , PropertyNames::Yeast::notes                    , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_bestFor                  , PropertyNames::Yeast::bestFor                  , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_maxReuse                 , PropertyNames::Yeast::maxReuse                 , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_phenolicOffFlavorPositive, PropertyNames::Yeast::phenolicOffFlavorPositive, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_glucoamylasePositive     , PropertyNames::Yeast::glucoamylasePositive     , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_killerProducingK1Toxin   , PropertyNames::Yeast::killerProducingK1Toxin   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_killerProducingK2Toxin   , PropertyNames::Yeast::killerProducingK2Toxin   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_killerProducingK28Toxin  , PropertyNames::Yeast::killerProducingK28Toxin  , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_killerProducingKlusToxin , PropertyNames::Yeast::killerProducingKlusToxin , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_killerNeutral            , PropertyNames::Yeast::killerNeutral            , propertiesThatDiffer) &&
      // Our own extensions
      AUTO_PROPERTY_COMPARE(this, rhs, m_cellsPerPacket_billions  , PropertyNames::Yeast::cellsPerPacket_billions  , propertiesThatDiffer) &&
      // NB: We compare packetSize rather than packetSizeQuantity and packetSizeUnit, because the latter is meaningless
      // when the former is not set.
      AUTO_PROPERTY_COMPARE_FN(this, rhs, packetSize              , PropertyNames::Yeast::packetSize               , propertiesThatDiffer)
   );
}

ObjectStore & Yeast::getObjectStoreTypedInstance() const {
   return ObjectStoreTyped<Yeast>::getInstance();
}

TypeLookup const Yeast::typeLookup {
   "Yeast",
   {
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, type                     , m_type                     , ENUM_INFO(Yeast::type)                       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, form                     , m_form                     , ENUM_INFO(Yeast::form)                       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, laboratory               , m_laboratory               ,           NonPhysicalQuantity::String        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, productId                , m_productId                ,           NonPhysicalQuantity::String        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, minTemperature_c         , m_minTemperature_c         , Measurement::PhysicalQuantity::Temperature   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, maxTemperature_c         , m_maxTemperature_c         , Measurement::PhysicalQuantity::Temperature   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, flocculation             , m_flocculation             , ENUM_INFO(Yeast::flocculation)               ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, notes                    , m_notes                    ,           NonPhysicalQuantity::String        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, bestFor                  , m_bestFor                  ,           NonPhysicalQuantity::String        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, maxReuse                 , m_maxReuse                 ,           NonPhysicalQuantity::OrdinalNumeral),
      // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, alcoholTolerance_pct     , m_alcoholTolerance_pct     ,           NonPhysicalQuantity::Percentage    , DisplayInfo::Precision{1}),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, attenuationMin_pct       , m_attenuationMin_pct       ,           NonPhysicalQuantity::Percentage, DisplayInfo::Precision{1}, nullptr, InputSanitiser::fractionToPercentage),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, attenuationMax_pct       , m_attenuationMax_pct       ,           NonPhysicalQuantity::Percentage, DisplayInfo::Precision{1}, nullptr, InputSanitiser::fractionToPercentage),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, phenolicOffFlavorPositive, m_phenolicOffFlavorPositive, BOOL_INFO_NO_YES                             ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, glucoamylasePositive     , m_glucoamylasePositive     , BOOL_INFO_NO_YES                             ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, killerProducingK1Toxin   , m_killerProducingK1Toxin   , BOOL_INFO_NO_YES                             ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, killerProducingK2Toxin   , m_killerProducingK2Toxin   , BOOL_INFO_NO_YES                             ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, killerProducingK28Toxin  , m_killerProducingK28Toxin  , BOOL_INFO_NO_YES                             ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, killerProducingKlusToxin , m_killerProducingKlusToxin , BOOL_INFO_NO_YES                             ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, killerNeutral            , m_killerNeutral            , BOOL_INFO_NO_YES                             ),
      // ⮜⮜⮜ All below are our own extensions -- ie not in BeerXML or BeerJSON ⮞⮞⮞
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, cellsPerPacket_billions  , m_cellsPerPacket_billions  ,           NonPhysicalQuantity::Dimensionless , DisplayInfo::Precision{1}),
      PROPERTY_TYPE_LOOKUP_NO_MV(Yeast, packetSize               , packetSize                 , Yeast::validPacketSizeMeasures, DisplayInfo::Precision{1}),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, packetSizeQuantity       , m_packetSizeQuantity       , Yeast::validPacketSizeMeasures),
      PROPERTY_TYPE_LOOKUP_ENTRY(Yeast, packetSizeUnit           , m_packetSizeUnit                                                          ),
      // Legacy property for BeerXML
      PROPERTY_TYPE_LOOKUP_NO_MV(Yeast, attenuationTypical_pct   , attenuationTypical_pct     ,           NonPhysicalQuantity::Percentage    ),
   },
   // Parent classes lookup
   {&Ingredient::typeLookup,
    &IngredientBase<Yeast>::typeLookup,
    &FolderPropertyBase<Yeast>::typeLookup}
};
static_assert(std::is_base_of<Ingredient, Yeast>::value);


//============================CONSTRUCTORS======================================

Yeast::Yeast(QString const & name) :
   Ingredient{name},
   FolderPropertyBase{},
   m_type                     {Yeast::Type::Ale},
   m_form                     {Yeast::Form::Liquid},
   m_laboratory               {""},
   m_productId                {""},
   m_minTemperature_c         {std::nullopt},
   m_maxTemperature_c         {std::nullopt},
   m_flocculation             {std::nullopt},
   m_notes                    {""},
   m_bestFor                  {""},
   m_maxReuse                 {std::nullopt},
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   m_alcoholTolerance_pct     {std::nullopt},
   m_attenuationMin_pct       {std::nullopt},
   m_attenuationMax_pct       {std::nullopt},
   m_phenolicOffFlavorPositive{std::nullopt},
   m_glucoamylasePositive     {std::nullopt},
   m_killerProducingK1Toxin   {std::nullopt},
   m_killerProducingK2Toxin   {std::nullopt},
   m_killerProducingK28Toxin  {std::nullopt},
   m_killerProducingKlusToxin {std::nullopt},
   m_killerNeutral            {std::nullopt},
   m_cellsPerPacket_billions  {std::nullopt},
   m_packetSizeQuantity       {std::nullopt},
   m_packetSizeUnit           {&Measurement::Units::kilograms} {

   CONSTRUCTOR_END
   return;
}

Yeast::Yeast(NamedParameterBundle const & namedParameterBundle) :
   Ingredient        {namedParameterBundle},
   FolderPropertyBase{namedParameterBundle},
   SET_REGULAR_FROM_NPB (m_type                             , namedParameterBundle, PropertyNames::Yeast::type                     ),
   SET_REGULAR_FROM_NPB (m_form                             , namedParameterBundle, PropertyNames::Yeast::form                     ),
   SET_REGULAR_FROM_NPB (m_laboratory                       , namedParameterBundle, PropertyNames::Yeast::laboratory               ),
   SET_REGULAR_FROM_NPB (m_productId                        , namedParameterBundle, PropertyNames::Yeast::productId                ),
   SET_REGULAR_FROM_NPB (m_minTemperature_c                 , namedParameterBundle, PropertyNames::Yeast::minTemperature_c         , std::nullopt),
   SET_REGULAR_FROM_NPB (m_maxTemperature_c                 , namedParameterBundle, PropertyNames::Yeast::maxTemperature_c         , std::nullopt),
   SET_OPT_ENUM_FROM_NPB(m_flocculation, Yeast::Flocculation, namedParameterBundle, PropertyNames::Yeast::flocculation             ),
   SET_REGULAR_FROM_NPB (m_notes                            , namedParameterBundle, PropertyNames::Yeast::notes                    ),
   SET_REGULAR_FROM_NPB (m_bestFor                          , namedParameterBundle, PropertyNames::Yeast::bestFor                  ),
   SET_REGULAR_FROM_NPB (m_maxReuse                         , namedParameterBundle, PropertyNames::Yeast::maxReuse                 , std::nullopt),
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   SET_REGULAR_FROM_NPB (m_alcoholTolerance_pct             , namedParameterBundle, PropertyNames::Yeast::alcoholTolerance_pct     , std::nullopt),
   SET_REGULAR_FROM_NPB (m_attenuationMin_pct               , namedParameterBundle, PropertyNames::Yeast::attenuationMin_pct       , std::nullopt),
   SET_REGULAR_FROM_NPB (m_attenuationMax_pct               , namedParameterBundle, PropertyNames::Yeast::attenuationMax_pct       , std::nullopt),
   SET_REGULAR_FROM_NPB (m_phenolicOffFlavorPositive        , namedParameterBundle, PropertyNames::Yeast::phenolicOffFlavorPositive, std::nullopt),
   SET_REGULAR_FROM_NPB (m_glucoamylasePositive             , namedParameterBundle, PropertyNames::Yeast::glucoamylasePositive     , std::nullopt),
   SET_REGULAR_FROM_NPB (m_killerProducingK1Toxin           , namedParameterBundle, PropertyNames::Yeast::killerProducingK1Toxin   , std::nullopt),
   SET_REGULAR_FROM_NPB (m_killerProducingK2Toxin           , namedParameterBundle, PropertyNames::Yeast::killerProducingK2Toxin   , std::nullopt),
   SET_REGULAR_FROM_NPB (m_killerProducingK28Toxin          , namedParameterBundle, PropertyNames::Yeast::killerProducingK28Toxin  , std::nullopt),
   SET_REGULAR_FROM_NPB (m_killerProducingKlusToxin         , namedParameterBundle, PropertyNames::Yeast::killerProducingKlusToxin , std::nullopt),
   SET_REGULAR_FROM_NPB (m_killerNeutral                    , namedParameterBundle, PropertyNames::Yeast::killerNeutral            , std::nullopt),
   SET_REGULAR_FROM_NPB (m_cellsPerPacket_billions          , namedParameterBundle, PropertyNames::Yeast::cellsPerPacket_billions  , std::nullopt),
   m_packetSizeQuantity       {std::nullopt},
   m_packetSizeUnit           {&Measurement::Units::kilograms} {
   //
   // From the DB, we get packetSizeQuantity and packetSizeUnit; from dotBeer, we get packetSize.  This is the same as
   // for IngredientAmount::amount, so we use the same NamedParameterBundle logic.
   //
   std::optional<Measurement::Amount> const packetSize =
      namedParameterBundle.amountVal<std::optional<Measurement::Amount>>(PropertyNames::Yeast::packetSize,
                                                                         PropertyNames::Yeast::packetSizeQuantity,
                                                                         PropertyNames::Yeast::packetSizeUnit,
                                                                         Measurement::Units::kilograms);
   if (packetSize) {
      Measurement::Amount const canonicalPacketSize = packetSize->toCanonical();
      this->m_packetSizeQuantity = canonicalPacketSize.quantity;
      this->m_packetSizeUnit     = canonicalPacketSize.unit;
   }

   // If we're being constructed from a BeerXML file, then we might only have typical attenuation rather than min and
   // max.  Best we can do in that scenario is set min and max to the supplied value.
   if (namedParameterBundle.contains(PropertyNames::Yeast::attenuationTypical_pct)) {
      if (!this->m_attenuationMin_pct) { ASSIGN_REGULAR_FROM_NPB(m_attenuationMin_pct, namedParameterBundle, PropertyNames::Yeast::attenuationTypical_pct); }
      if (!this->m_attenuationMax_pct) { ASSIGN_REGULAR_FROM_NPB(m_attenuationMax_pct, namedParameterBundle, PropertyNames::Yeast::attenuationTypical_pct); }
   }

   CONSTRUCTOR_END
   return;
}

Yeast::Yeast(Yeast const & other) :
   Ingredient        {other},
   FolderPropertyBase{other},
   m_type                     {other.m_type                     },
   m_form                     {other.m_form                     },
   m_laboratory               {other.m_laboratory               },
   m_productId                {other.m_productId                },
   m_minTemperature_c         {other.m_minTemperature_c         },
   m_maxTemperature_c         {other.m_maxTemperature_c         },
   m_flocculation             {other.m_flocculation             },
   m_notes                    {other.m_notes                    },
   m_bestFor                  {other.m_bestFor                  },
   m_maxReuse                 {other.m_maxReuse                 },
   m_alcoholTolerance_pct     {other.m_alcoholTolerance_pct     },
   m_attenuationMin_pct       {other.m_attenuationMin_pct       },
   m_attenuationMax_pct       {other.m_attenuationMax_pct       },
   m_phenolicOffFlavorPositive{other.m_phenolicOffFlavorPositive},
   m_glucoamylasePositive     {other.m_glucoamylasePositive     },
   m_killerProducingK1Toxin   {other.m_killerProducingK1Toxin   },
   m_killerProducingK2Toxin   {other.m_killerProducingK2Toxin   },
   m_killerProducingK28Toxin  {other.m_killerProducingK28Toxin  },
   m_killerProducingKlusToxin {other.m_killerProducingKlusToxin },
   m_killerNeutral            {other.m_killerNeutral            },
   m_cellsPerPacket_billions  {other.m_cellsPerPacket_billions  },
   m_packetSizeQuantity       {other.m_packetSizeQuantity       },
   m_packetSizeUnit           {other.m_packetSizeUnit           } {

   CONSTRUCTOR_END
   return;
}

Yeast::~Yeast() = default;

//============================================= "GETTER" MEMBER FUNCTIONS ==============================================
Yeast::Type                        Yeast::type                     () const { return                    m_type                     ; }
Yeast::Form                        Yeast::form                     () const { return                    m_form                     ; }
QString                            Yeast::laboratory               () const { return                    m_laboratory               ; }
QString                            Yeast::productId                () const { return                    m_productId                ; }
std::optional<double>              Yeast::minTemperature_c         () const { return                    m_minTemperature_c         ; } // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
std::optional<double>              Yeast::maxTemperature_c         () const { return                    m_maxTemperature_c         ; } // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
std::optional<Yeast::Flocculation> Yeast::flocculation             () const { return                    m_flocculation             ; } // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
std::optional<int>                 Yeast::flocculationAsInt        () const { return Optional::toOptInt(m_flocculation)            ; } // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
QString                            Yeast::notes                    () const { return                    m_notes                    ; }
QString                            Yeast::bestFor                  () const { return                    m_bestFor                  ; }
std::optional<int>                 Yeast::maxReuse                 () const { return                    m_maxReuse                 ; } // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
// ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
std::optional<double>              Yeast::alcoholTolerance_pct     () const { return                    m_alcoholTolerance_pct     ; }
std::optional<double>              Yeast::attenuationMin_pct       () const { return                    m_attenuationMin_pct       ; }
std::optional<double>              Yeast::attenuationMax_pct       () const { return                    m_attenuationMax_pct       ; }
std::optional<bool>                Yeast::phenolicOffFlavorPositive() const { return                    m_phenolicOffFlavorPositive; }
std::optional<bool>                Yeast::glucoamylasePositive     () const { return                    m_glucoamylasePositive     ; }
std::optional<bool>                Yeast::killerProducingK1Toxin   () const { return                    m_killerProducingK1Toxin   ; }
std::optional<bool>                Yeast::killerProducingK2Toxin   () const { return                    m_killerProducingK2Toxin   ; }
std::optional<bool>                Yeast::killerProducingK28Toxin  () const { return                    m_killerProducingK28Toxin  ; }
std::optional<bool>                Yeast::killerProducingKlusToxin () const { return                    m_killerProducingKlusToxin ; }
std::optional<bool>                Yeast::killerNeutral            () const { return                    m_killerNeutral            ; }
// ⮜⮜⮜ All below are our own extensions -- ie not in BeerXML or BeerJSON ⮞⮞⮞
std::optional<double>              Yeast::cellsPerPacket_billions  () const { return                    m_cellsPerPacket_billions  ; }
std::optional<double>              Yeast::packetSizeQuantity       () const { return                    m_packetSizeQuantity       ; }
Measurement::Unit const *          Yeast::packetSizeUnit           () const { return                    m_packetSizeUnit           ; }

std::optional<Measurement::Amount> Yeast::packetSize() const {
   if (!this->m_packetSizeQuantity) {
      return std::nullopt;
   }
   return Measurement::Amount{*this->m_packetSizeQuantity, *this->m_packetSizeUnit};
}


//============================================= "SETTER" MEMBER FUNCTIONS ==============================================
// It seems a bit of overkill to enforce absolute zero as the lowest allowable temperature, but we do
void Yeast::setType                     (Yeast::Type                 const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::type                     , m_type            , val); return; }
void Yeast::setForm                     (Yeast::Form                 const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::form                     , m_form            , val); return; }
void Yeast::setLaboratory               (QString                     const & val) { SET_AND_NOTIFY(PropertyNames::Yeast::laboratory               , m_laboratory      , val); return; }
void Yeast::setProductId                (QString                     const & val) { SET_AND_NOTIFY(PropertyNames::Yeast::productId                , m_productId       , val); return; }
void Yeast::setMinTemperature_c         (std::optional<double>       const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::minTemperature_c         , m_minTemperature_c, this->enforceMin      (val, "max temp"       , PhysicalConstants::absoluteZero, 0.0  )); return; }
void Yeast::setMaxTemperature_c         (std::optional<double>       const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::maxTemperature_c         , m_maxTemperature_c, this->enforceMin      (val, "max temp"       , PhysicalConstants::absoluteZero, 0.0  )); return; }
void Yeast::setFlocculation             (std::optional<Flocculation> const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::flocculation             , m_flocculation    , val); return; }
void Yeast::setFlocculationAsInt        (std::optional<int>          const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::flocculation             , m_flocculation    , Optional::fromOptInt<Flocculation>(val)); return; }
void Yeast::setNotes                    (QString                     const & val) { SET_AND_NOTIFY(PropertyNames::Yeast::notes                    , m_notes           , val); return; }
void Yeast::setBestFor                  (QString                     const & val) { SET_AND_NOTIFY(PropertyNames::Yeast::bestFor                  , m_bestFor         , val); return; }
void Yeast::setMaxReuse                 (std::optional<int>          const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::maxReuse                 , m_maxReuse        , this->enforceMin      (val, "max reuse"      )); return; }
// ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
void Yeast::setAlcoholTolerance_pct     (std::optional<double>       const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::alcoholTolerance_pct     , m_alcoholTolerance_pct     , val); return; }
void Yeast::setAttenuationMin_pct       (std::optional<double>       const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::attenuationMin_pct       , m_attenuationMin_pct       , val); return; }
void Yeast::setAttenuationMax_pct       (std::optional<double>       const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::attenuationMax_pct       , m_attenuationMax_pct       , val); return; }
void Yeast::setPhenolicOffFlavorPositive(std::optional<bool>         const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::phenolicOffFlavorPositive, m_phenolicOffFlavorPositive, val); return; }
void Yeast::setGlucoamylasePositive     (std::optional<bool>         const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::glucoamylasePositive     , m_glucoamylasePositive     , val); return; }
void Yeast::setKillerProducingK1Toxin   (std::optional<bool>         const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::killerProducingK1Toxin   , m_killerProducingK1Toxin   , val); return; }
void Yeast::setKillerProducingK2Toxin   (std::optional<bool>         const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::killerProducingK2Toxin   , m_killerProducingK2Toxin   , val); return; }
void Yeast::setKillerProducingK28Toxin  (std::optional<bool>         const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::killerProducingK28Toxin  , m_killerProducingK28Toxin  , val); return; }
void Yeast::setKillerProducingKlusToxin (std::optional<bool>         const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::killerProducingKlusToxin , m_killerProducingKlusToxin , val); return; }
void Yeast::setKillerNeutral            (std::optional<bool>         const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::killerNeutral            , m_killerNeutral            , val); return; }
// ⮜⮜⮜ All below are our own extensions -- ie not in BeerXML or BeerJSON ⮞⮞⮞
void Yeast::setCellsPerPacket_billions  (std::optional<double>       const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::cellsPerPacket_billions  , m_cellsPerPacket_billions  , this->enforceMin(val, "cells per packet")); return; }
void Yeast::setPacketSizeQuantity       (std::optional<double>       const   val) { SET_AND_NOTIFY(PropertyNames::Yeast::packetSizeQuantity       , m_packetSizeQuantity       , this->enforceMin(val, "packet size")); return; }

void Yeast::setPacketSizeUnit(Measurement::Unit const * const val) {
   // It's a coding error to supply a null pointer, a unit that is not canonical, or one that isn't mass or volume
   Q_ASSERT(val);
   Q_ASSERT(val->isCanonical());
   Q_ASSERT(Measurement::isValid(Yeast::validPacketSizeMeasures, val->getPhysicalQuantity()));
   SET_AND_NOTIFY(PropertyNames::Yeast::packetSizeUnit, m_packetSizeUnit, val);
   return;
}

void Yeast::setPacketSize(std::optional<Measurement::Amount> const & val) {
   //
   // As in IngredientAmount::doSetAmount, we update one DB column per property, hence the split into two separate calls
   // here.  We then need to send a change notification for packetSize itself, as nothing else will.
   //
   bool changed = false;
   if (!val) {
      // We leave the unit as it is, as it's not meaningful when there is no quantity
      changed = SET_AND_NOTIFY(PropertyNames::Yeast::packetSizeQuantity, m_packetSizeQuantity, std::optional<double>{});
   } else {
      Measurement::Amount const canonicalVal = val->toCanonical();
      if (!Measurement::isValid(Yeast::validPacketSizeMeasures, canonicalVal.unit->getPhysicalQuantity())) {
         // It's a coding error if we get here, as the UI and serialisation should only give us mass or volume
         qCritical() << Q_FUNC_INFO << "Ignoring invalid packet size" << canonicalVal << "for yeast #" << this->key();
         Q_ASSERT(false);
         return;
      }
      // Set the unit first, so that, if we are notifying about the quantity changing, the unit is already right
      changed |= SET_AND_NOTIFY(PropertyNames::Yeast::packetSizeUnit    , m_packetSizeUnit    , canonicalVal.unit);
      changed |= SET_AND_NOTIFY(PropertyNames::Yeast::packetSizeQuantity, m_packetSizeQuantity,
                                this->enforceMin(std::optional<double>{canonicalVal.quantity}, "packet size"));
   }
   if (changed) {
      this->notifyPropertyChange(PropertyNames::Yeast::packetSize);
   }
   return;
}

double Yeast::attenuationTypical_pct() const {
   if (m_attenuationMin_pct && m_attenuationMax_pct) {
      return (*m_attenuationMin_pct + *m_attenuationMax_pct) / 2.0;
   }
   return Yeast::DefaultAttenuation_pct;
}

int Yeast::numRecipesMeasuringInPackets() const {
   //
   // This is similar to Recipe::numRecipesUsing, except we only care about the recipe additions that are measured in
   // packets.
   //
   boost::container::flat_set<int> matchingRecipeIds;
   return ObjectStoreWrapper::numMatching<RecipeAdditionYeast>(
      [&](RecipeAdditionYeast const * addition) {
         if (!addition->deleted() &&
             addition->recipeId() > 0 &&
             !addition->recipe()->deleted() &&
             addition->ingredientId() == this->key() &&
             addition->measure() == Measurement::PhysicalQuantity::Count) {
            return matchingRecipeIds.emplace(addition->recipeId()).second;
         }
         return false;
      }
   );
}

std::optional<Measurement::Amount> Yeast::convertAmount(Measurement::Amount const & amount,
                                                        Measurement::PhysicalQuantity const physicalQuantity) const {
   Measurement::Amount const canonicalAmount = amount.toCanonical();
   Measurement::PhysicalQuantity const fromPhysicalQuantity = canonicalAmount.unit->getPhysicalQuantity();
   if (fromPhysicalQuantity == physicalQuantity) {
      return canonicalAmount;
   }

   std::optional<Measurement::Amount> const packetSize = this->packetSize();
   if (!packetSize || packetSize->quantity <= 0.0) {
      return std::nullopt;
   }
   Measurement::Amount const canonicalPacketSize = packetSize->toCanonical();
   Measurement::PhysicalQuantity const packetPhysicalQuantity = canonicalPacketSize.unit->getPhysicalQuantity();

   if (fromPhysicalQuantity == Measurement::PhysicalQuantity::Count && physicalQuantity == packetPhysicalQuantity) {
      // Packets to mass or volume
      return Measurement::Amount{canonicalAmount.quantity * canonicalPacketSize.quantity, *canonicalPacketSize.unit};
   }
   if (fromPhysicalQuantity == packetPhysicalQuantity && physicalQuantity == Measurement::PhysicalQuantity::Count) {
      // Mass or volume to packets
      return Measurement::Amount{canonicalAmount.quantity / canonicalPacketSize.quantity, Measurement::Units::numberOf};
   }

   // Eg packet size is by mass and we're trying to convert to or from volume
   return std::nullopt;
}

QString Yeast::displayAmount(Measurement::Amount const & amount) const {
   auto const numPacketsText = [](double const numPackets) {
      if (IngredientAmountUtils::isWholeCount(numPackets)) {
         return tr("%n packet(s)", "", static_cast<int>(std::round(numPackets)));
      }
      return tr("%L1 packets").arg(numPackets, 0, 'g', 3);
   };

   Measurement::Amount const canonicalAmount = amount.toCanonical();
   Measurement::PhysicalQuantity const physicalQuantity = canonicalAmount.unit->getPhysicalQuantity();
   std::optional<Measurement::Amount> const packetSize = this->packetSize();

   if (physicalQuantity == Measurement::PhysicalQuantity::Count) {
      QString const packets = numPacketsText(canonicalAmount.quantity);
      if (!packetSize) {
         return packets;
      }
      std::optional<Measurement::Amount> const asMassOrVolume =
         this->convertAmount(canonicalAmount, packetSize->unit->getPhysicalQuantity());
      if (!asMassOrVolume) {
         return packets;
      }
      return tr("%1 (%2)").arg(packets, Measurement::displayAmount(*asMassOrVolume));
   }

   std::optional<Measurement::Amount> const asPackets =
      packetSize ? this->convertAmount(canonicalAmount, Measurement::PhysicalQuantity::Count) : std::nullopt;
   if (!asPackets) {
      return Measurement::displayAmount(amount);
   }
   if (IngredientAmountUtils::isWholeCount(asPackets->quantity)) {
      return tr("%1 (%2)").arg(Measurement::displayAmount(amount), numPacketsText(asPackets->quantity));
   }
   //
   // Show what the whole number of packets you'd actually use would weigh (or measure)
   //
   double const wholePackets = std::max(IngredientAmountUtils::countForQuantity(asPackets->quantity), 1);
   std::optional<Measurement::Amount> const wholePacketsAmount = this->convertAmount(
      Measurement::Amount{wholePackets, Measurement::Units::numberOf}, physicalQuantity
   );
   if (!wholePacketsAmount) {
      // Shouldn't happen, because we converted the other way above
      return Measurement::displayAmount(amount);
   }
   return tr("%1 (%2 = %3)").arg(Measurement::displayAmount(amount),
                                 numPacketsText(wholePackets),
                                 Measurement::displayAmount(*wholePacketsAmount));
}

// This class supports NamedEntity::numRecipesUsedIn
IMPLEMENT_NUM_RECIPES_USED_IN(Yeast)

// Insert the boilerplate stuff for inventory
INGREDIENT_BASE_COMMON_CODE(Yeast)

// Boilerplate code for FolderPropertyBase
FOLDER_BASE_COMMON_CODE(Yeast)