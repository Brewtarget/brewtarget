/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/Hop.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Kregg Kemper <gigatropolis@yahoo.com>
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
#include "model/Hop.h"

#include <QDebug>
#include <QObject>

#include "database/ObjectStoreWrapper.h"
#include "model/Folder.h"
#include "model/StockPurchaseHop.h"
#include "model/NamedParameterBundle.h"
#include "model/Recipe.h"
#include "utils/AutoCompare.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_Hop.cpp"
#endif

QString Hop::localisedName() { return tr("Hop"); }
QString Hop::localisedName_alpha_pct            () { return tr("% Alpha"             ); }
QString Hop::localisedName_alphaMax_pct         () { return tr("Max % Alpha"         ); }
QString Hop::localisedName_alphaMin_pct         () { return tr("Min % Alpha"         ); }
QString Hop::localisedName_beta_pct             () { return tr("% Beta"              ); }
QString Hop::localisedName_betaMax_pct          () { return tr("Max % Beta"          ); }
QString Hop::localisedName_betaMin_pct          () { return tr("Min % Beta"          ); }
QString Hop::localisedName_bPinene_pct          () { return tr("β-Pinene"            ); }
QString Hop::localisedName_caryophyllene_pct    () { return tr("Caryophyllene"       ); }
QString Hop::localisedName_cohumulone_pct       () { return tr("Cohumulone"          ); }
QString Hop::localisedName_farnesene_pct        () { return tr("Farnesene"           ); }
QString Hop::localisedName_form                 () { return tr("Form"                ); }
QString Hop::localisedName_geraniol_pct         () { return tr("Geraniol"            ); }
QString Hop::localisedName_sixMonthAlphaLoss_pct() { return tr("Six Month Alpha Loss"); }
QString Hop::localisedName_humulene_pct         () { return tr("Humulene"            ); }
QString Hop::localisedName_limonene_pct         () { return tr("Limonene"            ); }
QString Hop::localisedName_linalool_pct         () { return tr("Linalool"            ); }
QString Hop::localisedName_myrcene_pct          () { return tr("Myrcene"             ); }
QString Hop::localisedName_nerol_pct            () { return tr("Nerol"               ); }
QString Hop::localisedName_notes                () { return tr("Notes"               ); }
QString Hop::localisedName_origin               () { return tr("Origin"              ); }
QString Hop::localisedName_pinene_pct           () { return tr("Pinene"              ); }
QString Hop::localisedName_polyphenols_pct      () { return tr("Polyphenols"         ); }
QString Hop::localisedName_producer             () { return tr("Producer"            ); }
QString Hop::localisedName_productId            () { return tr("Product ID"          ); }
QString Hop::localisedName_substitutes          () { return tr("Substitutes"         ); }
QString Hop::localisedName_totalOil_mlPer100g   () { return tr("Total Oil"           ); }
QString Hop::localisedName_type                 () { return tr("Type"                ); }
QString Hop::localisedName_xanthohumol_pct      () { return tr("Xanthohumol"         ); }
QString Hop::localisedName_year                 () { return tr("Year"                ); }

// Note that Hop::typeStringMapping and Hop::formStringMapping are as defined by BeerJSON, but we also use them for the
// DB and for the UI.  We can't use them for BeerXML as it only supports subsets of these types.
EnumStringMapping const Hop::formStringMapping {
   {Hop::Form::Leaf   , "leaf"      },
   {Hop::Form::Pellet , "pellet"    },
   {Hop::Form::Plug   , "plug"      },
   {Hop::Form::Extract, "extract"   },
   {Hop::Form::WetLeaf, "leaf (wet)"},
   {Hop::Form::Powder , "powder"    },
};

EnumDisplayNameMapping const Hop::formDisplayNames {"Hop", {
   {Hop::Form::Leaf   , QT_TRANSLATE_NOOP("Hop", "Leaf"   )},
   {Hop::Form::Pellet , QT_TRANSLATE_NOOP("Hop", "Pellet" )},
   {Hop::Form::Plug   , QT_TRANSLATE_NOOP("Hop", "Plug"   )},
   {Hop::Form::Extract, QT_TRANSLATE_NOOP("Hop", "Extract")},
   {Hop::Form::WetLeaf, QT_TRANSLATE_NOOP("Hop", "Wet Leaf")},
   {Hop::Form::Powder , QT_TRANSLATE_NOOP("Hop", "Powder" )},
}};

EnumStringMapping const Hop::typeStringMapping {
   {Hop::Type::Bittering              , "bittering"              },
   {Hop::Type::Aroma                  , "aroma"                  },
   {Hop::Type::AromaAndBittering      , "aroma/bittering"        }, // Previous seralisation (still used for BeerXML) was "Both"
   {Hop::Type::Flavor                 , "flavor"                 },
   {Hop::Type::BitteringAndFlavor     , "bittering/flavor"       },
   {Hop::Type::AromaAndFlavor         , "aroma/flavor"           },
   {Hop::Type::AromaBitteringAndFlavor, "aroma/bittering/flavor" },
};

EnumDisplayNameMapping const Hop::typeDisplayNames {"Hop", {
   {Hop::Type::Bittering              , QT_TRANSLATE_NOOP("Hop", "Bittering"                )},
   {Hop::Type::Aroma                  , QT_TRANSLATE_NOOP("Hop", "Aroma"                    )},
   {Hop::Type::AromaAndBittering      , QT_TRANSLATE_NOOP("Hop", "Aroma & Bittering"        )},
   {Hop::Type::Flavor                 , QT_TRANSLATE_NOOP("Hop", "Flavor"                   )},
   {Hop::Type::BitteringAndFlavor     , QT_TRANSLATE_NOOP("Hop", "Bittering & Flavor"       )},
   {Hop::Type::AromaAndFlavor         , QT_TRANSLATE_NOOP("Hop", "Aroma & Flavor"           )},
   {Hop::Type::AromaBitteringAndFlavor, QT_TRANSLATE_NOOP("Hop", "Aroma, Bittering & Flavor")},
}};

bool Hop::compareWith(NamedEntity const & other, QList<BtStringConst const *> * propertiesThatDiffer) const {
   // Base class (NamedEntity) will have ensured this cast is valid
   Hop const & rhs = static_cast<Hop const &>(other);
   // Base class will already have ensured names are equal
   bool const outlinesAreEqual{
      // "Outline" fields: In BeerJSON, all these fields are in the HopBase type
      AUTO_PROPERTY_COMPARE(this, rhs, m_producer    , PropertyNames::Hop::producer    , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_productId   , PropertyNames::Hop::productId   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_origin      , PropertyNames::Hop::origin      , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_year        , PropertyNames::Hop::year        , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_form        , PropertyNames::Hop::form        , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_alpha_pct   , PropertyNames::Hop::alpha_pct   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_alphaMin_pct, PropertyNames::Hop::alphaMin_pct, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_alphaMax_pct, PropertyNames::Hop::alphaMax_pct, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_beta_pct    , PropertyNames::Hop::beta_pct    , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_betaMin_pct , PropertyNames::Hop::betaMin_pct , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_betaMax_pct , PropertyNames::Hop::betaMax_pct , propertiesThatDiffer)
   };

   // If either object is an outline (see comment in model/OutlineableNamedEntity.h) then there is no point comparing
   // any more fields.  Note that an object will only be an outline whilst it is being read in from a BeerJSON file.
   if (this->m_outline || rhs.m_outline) {
      return outlinesAreEqual;
   }

   return (
      outlinesAreEqual &&

      // Remaining BeerJSON fields -- excluding inventories
      AUTO_PROPERTY_COMPARE(this, rhs, m_type                 , PropertyNames::Hop::type                 , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_notes                , PropertyNames::Hop::notes                , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_sixMonthAlphaLoss_pct, PropertyNames::Hop::sixMonthAlphaLoss_pct, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_substitutes          , PropertyNames::Hop::substitutes          , propertiesThatDiffer) &&
      // Oil content
      AUTO_PROPERTY_COMPARE(this, rhs, m_totalOil_mlPer100g   , PropertyNames::Hop::totalOil_mlPer100g   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_humulene_pct         , PropertyNames::Hop::humulene_pct         , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_caryophyllene_pct    , PropertyNames::Hop::caryophyllene_pct    , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_cohumulone_pct       , PropertyNames::Hop::cohumulone_pct       , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_myrcene_pct          , PropertyNames::Hop::myrcene_pct          , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_farnesene_pct        , PropertyNames::Hop::farnesene_pct        , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_geraniol_pct         , PropertyNames::Hop::geraniol_pct         , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_bPinene_pct          , PropertyNames::Hop::bPinene_pct          , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_linalool_pct         , PropertyNames::Hop::linalool_pct         , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_limonene_pct         , PropertyNames::Hop::limonene_pct         , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_nerol_pct            , PropertyNames::Hop::nerol_pct            , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_pinene_pct           , PropertyNames::Hop::pinene_pct           , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_polyphenols_pct      , PropertyNames::Hop::polyphenols_pct      , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE(this, rhs, m_xanthohumol_pct      , PropertyNames::Hop::xanthohumol_pct      , propertiesThatDiffer)
   );
}

ObjectStore & Hop::getObjectStoreTypedInstance() const {
   return ObjectStoreTyped<Hop>::getInstance();
}

TypeLookup const Hop::typeLookup {
   "Hop",
   {
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, alpha_pct            , m_alpha_pct            , NonPhysicalQuantity::Percentage   , DisplayInfo::Precision{1}),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, alphaMin_pct         , m_alphaMin_pct         , NonPhysicalQuantity::Percentage   , DisplayInfo::Precision{1}),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, alphaMax_pct         , m_alphaMax_pct         , NonPhysicalQuantity::Percentage   , DisplayInfo::Precision{1}),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, form                 , m_form                 , ENUM_INFO(Hop::form)              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, beta_pct             , m_beta_pct             , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, betaMin_pct          , m_betaMin_pct          , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, betaMax_pct          , m_betaMax_pct          , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, origin               , m_origin               , NonPhysicalQuantity::String       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, type                 , m_type                 , ENUM_INFO(Hop::type)              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, notes                , m_notes                , NonPhysicalQuantity::String       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, sixMonthAlphaLoss_pct, m_sixMonthAlphaLoss_pct, NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, substitutes          , m_substitutes          , NonPhysicalQuantity::String       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, humulene_pct         , m_humulene_pct         , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, caryophyllene_pct    , m_caryophyllene_pct    , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, cohumulone_pct       , m_cohumulone_pct       , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, myrcene_pct          , m_myrcene_pct          , NonPhysicalQuantity::Percentage   ),
      // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, totalOil_mlPer100g   , m_totalOil_mlPer100g   , NonPhysicalQuantity::Dimensionless), // Not really dimensionless...
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, farnesene_pct        , m_farnesene_pct        , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, geraniol_pct         , m_geraniol_pct         , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, bPinene_pct          , m_bPinene_pct          , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, linalool_pct         , m_linalool_pct         , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, limonene_pct         , m_limonene_pct         , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, nerol_pct            , m_nerol_pct            , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, pinene_pct           , m_pinene_pct           , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, polyphenols_pct      , m_polyphenols_pct      , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, xanthohumol_pct      , m_xanthohumol_pct      , NonPhysicalQuantity::Percentage   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, producer             , m_producer             , NonPhysicalQuantity::String       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, productId            , m_productId            , NonPhysicalQuantity::String       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Hop, year                 , m_year                 , NonPhysicalQuantity::String       ),
   },
   // Parent classes lookup
   {&Ingredient::typeLookup,
    &IngredientBase<Hop>::typeLookup,
    &FolderPropertyBase<Hop>::typeLookup}
};
static_assert(std::is_base_of<Ingredient, Hop>::value);

Hop::Hop(QString const & name) :
   Ingredient{name},
   FolderPropertyBase  {} {

   CONSTRUCTOR_END
   return;
}

Hop::Hop(NamedParameterBundle const & namedParameterBundle) :
   Ingredient           {namedParameterBundle},
   FolderPropertyBase   {namedParameterBundle},
   SET_REGULAR_FROM_NPB (m_alpha_pct            , namedParameterBundle, PropertyNames::Hop::alpha_pct            ),
   SET_REGULAR_FROM_NPB (m_alphaMin_pct         , namedParameterBundle, PropertyNames::Hop::alphaMin_pct         , std::nullopt),
   SET_REGULAR_FROM_NPB (m_alphaMax_pct         , namedParameterBundle, PropertyNames::Hop::alphaMax_pct         , std::nullopt),
   SET_OPT_ENUM_FROM_NPB(m_form                 , Hop::Form, namedParameterBundle, PropertyNames::Hop::form      ),
   SET_REGULAR_FROM_NPB (m_beta_pct             , namedParameterBundle, PropertyNames::Hop::beta_pct             , std::nullopt),
   SET_REGULAR_FROM_NPB (m_betaMin_pct          , namedParameterBundle, PropertyNames::Hop::betaMin_pct          , std::nullopt),
   SET_REGULAR_FROM_NPB (m_betaMax_pct          , namedParameterBundle, PropertyNames::Hop::betaMax_pct          , std::nullopt),
   SET_REGULAR_FROM_NPB (m_origin               , namedParameterBundle, PropertyNames::Hop::origin               ),
   SET_OPT_ENUM_FROM_NPB(m_type                 , Hop::Type, namedParameterBundle, PropertyNames::Hop::type      ),
   SET_REGULAR_FROM_NPB (m_notes                , namedParameterBundle, PropertyNames::Hop::notes                ),
   SET_REGULAR_FROM_NPB (m_sixMonthAlphaLoss_pct, namedParameterBundle, PropertyNames::Hop::sixMonthAlphaLoss_pct),
   SET_REGULAR_FROM_NPB (m_substitutes          , namedParameterBundle, PropertyNames::Hop::substitutes          ),
   SET_REGULAR_FROM_NPB (m_humulene_pct         , namedParameterBundle, PropertyNames::Hop::humulene_pct         ),
   SET_REGULAR_FROM_NPB (m_caryophyllene_pct    , namedParameterBundle, PropertyNames::Hop::caryophyllene_pct    ),
   SET_REGULAR_FROM_NPB (m_cohumulone_pct       , namedParameterBundle, PropertyNames::Hop::cohumulone_pct       ),
   SET_REGULAR_FROM_NPB (m_myrcene_pct          , namedParameterBundle, PropertyNames::Hop::myrcene_pct          ),
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   SET_REGULAR_FROM_NPB (m_totalOil_mlPer100g   , namedParameterBundle, PropertyNames::Hop::totalOil_mlPer100g   , std::nullopt),
   SET_REGULAR_FROM_NPB (m_farnesene_pct        , namedParameterBundle, PropertyNames::Hop::farnesene_pct        , std::nullopt),
   SET_REGULAR_FROM_NPB (m_geraniol_pct         , namedParameterBundle, PropertyNames::Hop::geraniol_pct         , std::nullopt),
   SET_REGULAR_FROM_NPB (m_bPinene_pct          , namedParameterBundle, PropertyNames::Hop::bPinene_pct          , std::nullopt),
   SET_REGULAR_FROM_NPB (m_linalool_pct         , namedParameterBundle, PropertyNames::Hop::linalool_pct         , std::nullopt),
   SET_REGULAR_FROM_NPB (m_limonene_pct         , namedParameterBundle, PropertyNames::Hop::limonene_pct         , std::nullopt),
   SET_REGULAR_FROM_NPB (m_nerol_pct            , namedParameterBundle, PropertyNames::Hop::nerol_pct            , std::nullopt),
   SET_REGULAR_FROM_NPB (m_pinene_pct           , namedParameterBundle, PropertyNames::Hop::pinene_pct           , std::nullopt),
   SET_REGULAR_FROM_NPB (m_polyphenols_pct      , namedParameterBundle, PropertyNames::Hop::polyphenols_pct      , std::nullopt),
   SET_REGULAR_FROM_NPB (m_xanthohumol_pct      , namedParameterBundle, PropertyNames::Hop::xanthohumol_pct      , std::nullopt),
   SET_REGULAR_FROM_NPB (m_producer             , namedParameterBundle, PropertyNames::Hop::producer             , ""          ),
   SET_REGULAR_FROM_NPB (m_productId            , namedParameterBundle, PropertyNames::Hop::productId            , ""          ),
   SET_REGULAR_FROM_NPB (m_year                 , namedParameterBundle, PropertyNames::Hop::year                 , ""          ) {

   CONSTRUCTOR_END
   return;
}

Hop::~Hop() = default;

Hop::Hop(Hop const & other) :
   Ingredient             {other},
   FolderPropertyBase     {other},
   m_alpha_pct            {other.m_alpha_pct            },
   m_alphaMin_pct         {other.m_alphaMin_pct         },
   m_alphaMax_pct         {other.m_alphaMax_pct         },
   m_form                 {other.m_form                 },
   m_beta_pct             {other.m_beta_pct             },
   m_betaMin_pct          {other.m_betaMin_pct          },
   m_betaMax_pct          {other.m_betaMax_pct          },
   m_origin               {other.m_origin               },
   m_type                 {other.m_type                 },
   m_notes                {other.m_notes                },
   m_sixMonthAlphaLoss_pct{other.m_sixMonthAlphaLoss_pct},
   m_substitutes          {other.m_substitutes          },
   m_humulene_pct         {other.m_humulene_pct         },
   m_caryophyllene_pct    {other.m_caryophyllene_pct    },
   m_cohumulone_pct       {other.m_cohumulone_pct       },
   m_myrcene_pct          {other.m_myrcene_pct          },
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   m_totalOil_mlPer100g   {other.m_totalOil_mlPer100g   },
   m_farnesene_pct        {other.m_farnesene_pct        },
   m_geraniol_pct         {other.m_geraniol_pct         },
   m_bPinene_pct          {other.m_bPinene_pct          },
   m_linalool_pct         {other.m_linalool_pct         },
   m_limonene_pct         {other.m_limonene_pct         },
   m_nerol_pct            {other.m_nerol_pct            },
   m_pinene_pct           {other.m_pinene_pct           },
   m_polyphenols_pct      {other.m_polyphenols_pct      },
   m_xanthohumol_pct      {other.m_xanthohumol_pct      },
   m_producer             {other.m_producer             },
   m_productId            {other.m_productId            },
   m_year                 {other.m_year                 } {

   CONSTRUCTOR_END
   return;
}

//============================================= "GETTER" MEMBER FUNCTIONS ==============================================
double                   Hop::alpha_pct            () const { return this->m_alpha_pct            ; }
std::optional<double>    Hop::alphaMin_pct         () const { return this->m_alphaMin_pct         ; }
std::optional<double>    Hop::alphaMax_pct         () const { return this->m_alphaMax_pct         ; }
std::optional<Hop::Form> Hop::form                 () const { return this->m_form                 ; }
std::optional<int>       Hop::formAsInt            () const { return Optional::toOptInt(m_form)   ; }
std::optional<double>    Hop::beta_pct             () const { return this->m_beta_pct             ; }
std::optional<double>    Hop::betaMin_pct          () const { return this->m_betaMin_pct          ; }
std::optional<double>    Hop::betaMax_pct          () const { return this->m_betaMax_pct          ; }
QString                  Hop::origin               () const { return this->m_origin               ; }
QString                  Hop::notes                () const { return this->m_notes                ; }
std::optional<Hop::Type> Hop::type                 () const { return this->m_type                 ; }
std::optional<int>       Hop::typeAsInt            () const { return Optional::toOptInt(m_type)   ; }
std::optional<double>    Hop::sixMonthAlphaLoss_pct() const { return this->m_sixMonthAlphaLoss_pct; }
QString                  Hop::substitutes          () const { return this->m_substitutes          ; }
std::optional<double>    Hop::humulene_pct         () const { return this->m_humulene_pct         ; }
std::optional<double>    Hop::caryophyllene_pct    () const { return this->m_caryophyllene_pct    ; }
std::optional<double>    Hop::cohumulone_pct       () const { return this->m_cohumulone_pct       ; }
std::optional<double>    Hop::myrcene_pct          () const { return this->m_myrcene_pct          ; }
// ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
std::optional<double>    Hop::totalOil_mlPer100g   () const { return this->m_totalOil_mlPer100g   ; }
std::optional<double>    Hop::farnesene_pct        () const { return this->m_farnesene_pct        ; }
std::optional<double>    Hop::geraniol_pct         () const { return this->m_geraniol_pct         ; }
std::optional<double>    Hop::bPinene_pct          () const { return this->m_bPinene_pct          ; }
std::optional<double>    Hop::linalool_pct         () const { return this->m_linalool_pct         ; }
std::optional<double>    Hop::limonene_pct         () const { return this->m_limonene_pct         ; }
std::optional<double>    Hop::nerol_pct            () const { return this->m_nerol_pct            ; }
std::optional<double>    Hop::pinene_pct           () const { return this->m_pinene_pct           ; }
std::optional<double>    Hop::polyphenols_pct      () const { return this->m_polyphenols_pct      ; }
std::optional<double>    Hop::xanthohumol_pct      () const { return this->m_xanthohumol_pct      ; }
QString                  Hop::producer             () const { return this->m_producer             ; }
QString                  Hop::productId            () const { return this->m_productId            ; }
QString                  Hop::year                 () const { return this->m_year                 ; }

//============================================= "SETTER" MEMBER FUNCTIONS ==============================================
void Hop::setAlpha_pct            (double                   const   val) { SET_AND_NOTIFY(PropertyNames::Hop::alpha_pct            , this->m_alpha_pct            , this->enforceMinAndMax(val, "alpha", 0.0, 100.0)); return; }
void Hop::setAlphaMin_pct         (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::alphaMin_pct         , this->m_alphaMin_pct         , this->enforceMinAndMax(val, "alphaMin",  0.0, 100.0)); return; }
void Hop::setAlphaMax_pct         (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::alphaMax_pct         , this->m_alphaMax_pct         , this->enforceMinAndMax(val, "alphaMax",  0.0, 100.0)); return; }
void Hop::setForm                 (std::optional<Hop::Form> const   val) { SET_AND_NOTIFY(PropertyNames::Hop::form                 , this->m_form                 , val                                             ); return; }
void Hop::setFormAsInt            (std::optional<int>       const   val) { SET_AND_NOTIFY(PropertyNames::Hop::form                 , this->m_form                 , Optional::fromOptInt<Form>(val)                 ); return; }
void Hop::setBeta_pct             (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::beta_pct             , this->m_beta_pct             , this->enforceMinAndMax(val, "beta",  0.0, 100.0)); return; }
void Hop::setBetaMin_pct          (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::betaMin_pct          , this->m_betaMin_pct          , this->enforceMinAndMax(val, "betaMin",  0.0, 100.0)); return; }
void Hop::setBetaMax_pct          (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::betaMax_pct          , this->m_betaMax_pct          , this->enforceMinAndMax(val, "betaMax",  0.0, 100.0)); return; }
void Hop::setOrigin               (QString                  const & val) { SET_AND_NOTIFY(PropertyNames::Hop::origin               , this->m_origin               , val                                             ); return; }
void Hop::setNotes                (QString                  const & val) { SET_AND_NOTIFY(PropertyNames::Hop::notes                , this->m_notes                , val                                                             ); return; }
void Hop::setType                 (std::optional<Hop::Type> const   val) { SET_AND_NOTIFY(PropertyNames::Hop::type                 , this->m_type                 , val                                                             ); return; }
void Hop::setTypeAsInt            (std::optional<int>       const   val) { SET_AND_NOTIFY(PropertyNames::Hop::type                 , this->m_type                 , Optional::fromOptInt<Type>(val));                                  return; }
void Hop::setSixMonthAlphaLoss_pct(std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::sixMonthAlphaLoss_pct, this->m_sixMonthAlphaLoss_pct, this->enforceMinAndMax(val, "sixMonthAlphaLoss_pct", 0.0, 100.0)); return; }
void Hop::setSubstitutes          (QString                  const & val) { SET_AND_NOTIFY(PropertyNames::Hop::substitutes          , this->m_substitutes          , val                                                             ); return; }
void Hop::setHumulene_pct         (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::humulene_pct         , this->m_humulene_pct         , this->enforceMinAndMax(val, "humulene",              0.0, 100.0)); return; }
void Hop::setCaryophyllene_pct    (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::caryophyllene_pct    , this->m_caryophyllene_pct    , this->enforceMinAndMax(val, "caryophyllene",         0.0, 100.0)); return; }
void Hop::setCohumulone_pct       (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::cohumulone_pct       , this->m_cohumulone_pct       , this->enforceMinAndMax(val, "cohumulone",            0.0, 100.0)); return; }
void Hop::setMyrcene_pct          (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::myrcene_pct          , this->m_myrcene_pct          , this->enforceMinAndMax(val, "myrcene",               0.0, 100.0)); return; }
// ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
void Hop::setTotalOil_mlPer100g(std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::totalOil_mlPer100g, this->m_totalOil_mlPer100g, this->enforceMinAndMax(val, "totalOil_mlPer100g", 0.0, 100.0)); return; }
void Hop::setFarnesene_pct        (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::farnesene_pct        , this->m_farnesene_pct        , this->enforceMinAndMax(val, "farnesene_pct",         0.0, 100.0)); return; }
void Hop::setGeraniol_pct         (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::geraniol_pct         , this->m_geraniol_pct         , this->enforceMinAndMax(val, "geraniol_pct",          0.0, 100.0)); return; }
void Hop::setBPinene_pct         (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::bPinene_pct         , this->m_bPinene_pct         , this->enforceMinAndMax(val, "bPinene_pct",          0.0, 100.0)); return; }
void Hop::setLinalool_pct         (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::linalool_pct         , this->m_linalool_pct         , this->enforceMinAndMax(val, "linalool_pct",          0.0, 100.0)); return; }
void Hop::setLimonene_pct         (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::limonene_pct         , this->m_limonene_pct         , this->enforceMinAndMax(val, "limonene_pct",          0.0, 100.0)); return; }
void Hop::setNerol_pct            (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::nerol_pct            , this->m_nerol_pct            , this->enforceMinAndMax(val, "nerol_pct",             0.0, 100.0)); return; }
void Hop::setPinene_pct           (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::pinene_pct           , this->m_pinene_pct           , this->enforceMinAndMax(val, "pinene_pct",            0.0, 100.0)); return; }
void Hop::setPolyphenols_pct      (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::polyphenols_pct      , this->m_polyphenols_pct      , this->enforceMinAndMax(val, "polyphenols_pct",       0.0, 100.0)); return; }
void Hop::setXanthohumol_pct      (std::optional<double>    const   val) { SET_AND_NOTIFY(PropertyNames::Hop::xanthohumol_pct      , this->m_xanthohumol_pct      , this->enforceMinAndMax(val, "xanthohumol_pct",       0.0, 100.0)); return; }
void Hop::setProducer             (QString                  const & val) { SET_AND_NOTIFY(PropertyNames::Hop::producer             , this->m_producer             , val                                                             ); return; }
void Hop::setProductId            (QString                  const & val) { SET_AND_NOTIFY(PropertyNames::Hop::productId            , this->m_productId           , val                                                             ); return; }
void Hop::setYear                 (QString                  const & val) { SET_AND_NOTIFY(PropertyNames::Hop::year                 , this->m_year                 , val                                                             ); return; }

// This class supports NamedEntity::numRecipesUsedIn
IMPLEMENT_NUM_RECIPES_USED_IN(Hop)

// Insert the boilerplate stuff for inventory
INGREDIENT_BASE_COMMON_CODE(Hop)

// Boilerplate code for FolderPropertyBase
FOLDER_BASE_COMMON_CODE(Hop)