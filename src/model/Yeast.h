/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/Yeast.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Jeff Bailey <skydvr38@verizon.net>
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
#ifndef MODEL_YEAST_H
#define MODEL_YEAST_H
#pragma once

#include <QSqlRecord>
#include <QString>
#include <QStringList>

#include "model/FolderPropertyBase.h"
#include "model/Ingredient.h"
#include "model/IngredientBase.h"
#include "model/IngredientAmount.h"
#include "utils/EnumStringMapping.h"

class YeastCatalog;
class YeastEditor;
class StockPurchaseYeast;
class YeastItemDelegate;
class RecipeAdditionYeast;
class YeastSortFilterProxyModel;
class YeastTableModel;

//======================================================================================================================
//========================================== Start of property name constants ==========================================
// See comment in model/NamedEntity.h
#define AddPropertyName(property) namespace PropertyNames::Yeast { inline BtStringConst const property{#property}; }
AddPropertyName(alcoholTolerance_pct     )
AddPropertyName(attenuationTypical_pct   ) // Calculated
AddPropertyName(attenuationMax_pct       )
AddPropertyName(attenuationMin_pct       )
AddPropertyName(bestFor                  )
AddPropertyName(flocculation             )
AddPropertyName(form                     )
AddPropertyName(glucoamylasePositive     )
AddPropertyName(killerNeutral            )
AddPropertyName(killerProducingK1Toxin   )
AddPropertyName(killerProducingK28Toxin  )
AddPropertyName(killerProducingK2Toxin   )
AddPropertyName(killerProducingKlusToxin )
AddPropertyName(laboratory               )
AddPropertyName(maxReuse                 )
AddPropertyName(maxTemperature_c         )
AddPropertyName(minTemperature_c         )
AddPropertyName(notes                    )
AddPropertyName(cellsPerPacket_billions  )
AddPropertyName(packetSize               )
AddPropertyName(packetSizeQuantity       ) // Only used for DB
AddPropertyName(packetSizeUnit           ) // Only used for DB
AddPropertyName(phenolicOffFlavorPositive)
AddPropertyName(productId                )
AddPropertyName(type                     )
#undef AddPropertyName
//=========================================== End of property name constants ===========================================
//======================================================================================================================

/*!
 * \class Yeast
 *
 * \brief Model for yeast records in the database.
 *
 *        Since BeerJSON, this is expanded to include other microbes used in brewing.   For the moment, we retain the
 *        name Yeast however.
 */
class Yeast : public Ingredient,
              public IngredientBase<Yeast>,
              public FolderPropertyBase<Yeast> {
   Q_OBJECT

   INGREDIENT_BASE_DECL(Yeast)
   FOLDER_BASE_DECL(Yeast)
   // See model/FolderPropertyBase.h for info, getters and setters for these properties
   Q_PROPERTY(int     containedInFolderId     READ containedInFolderId     WRITE setContainedInFolderId  )
   Q_PROPERTY(QString containedInFolderPath   READ containedInFolderPath   WRITE setContainedInFolderPath)

public:
   /**
    * \brief See comment in model/NamedEntity.h
    */
   static QString localisedName();
   static QString localisedName_alcoholTolerance_pct     ();
   static QString localisedName_attenuationTypical_pct   ();
   static QString localisedName_attenuationMax_pct       ();
   static QString localisedName_attenuationMin_pct       ();
   static QString localisedName_bestFor                  ();
   static QString localisedName_flocculation             ();
   static QString localisedName_form                     ();
   static QString localisedName_glucoamylasePositive     ();
   static QString localisedName_killerNeutral            ();
   static QString localisedName_killerProducingK1Toxin   ();
   static QString localisedName_killerProducingK28Toxin  ();
   static QString localisedName_killerProducingK2Toxin   ();
   static QString localisedName_killerProducingKlusToxin ();
   static QString localisedName_laboratory               ();
   static QString localisedName_maxReuse                 ();
   static QString localisedName_maxTemperature_c         ();
   static QString localisedName_minTemperature_c         ();
   static QString localisedName_notes                    ();
   static QString localisedName_cellsPerPacket_billions  ();
   static QString localisedName_packetSize               ();
   static QString localisedName_packetSizeQuantity       ();
   static QString localisedName_packetSizeUnit           ();
   static QString localisedName_phenolicOffFlavorPositive();
   static QString localisedName_productId                ();
   static QString localisedName_type                     ();

   /**
    * \brief Attenuation figure we use in several places where we wouldn't otherwise have a figure
    *
    *        Currently it's 75%, which is a slightly arbitrary figure mentioned at
    *        https://en.wikipedia.org/wiki/Attenuation_(brewing) as a quote from a 1956 book called "The Book Of Beer".
    */
   static double constexpr DefaultAttenuation_pct = 75.0;

   /**
    * \brief What type of yeast or other culture this is.
    *
    *        NB: This is a slightly loose classification, with overlap between some of the categories.  BeerJSON somewhat
    *        expanded the list of types from BeerXML.  It also dropped Wheat, but this was put back in BeerJSON 3.0 (see
    *        https://github.com/beerjson/beerjson/issues/217), and it is in dotBeer.
    *
    *        We don't use the type in any calculations.  It's just to help the user find and choose yeasts.
    */
   enum class Type {
      Ale         , // Saccharomyces cerevisiae strains used for beer
      Lager       , // Saccharomyces pastorianus - https://en.wikipedia.org/wiki/Saccharomyces_pastorianus
      Wheat       , // The subset of ale strains that are mainly for wheat beers, eg Hefeweizen, Witbier, American wheat.
                    // Strictly speaking, these are Saccharomyces cerevisiae too.  However, the German ones at least are a
                    // recognisable group, having mixed ancestry and, unlike most ale yeasts, working copies of the genes
                    // that give clove flavours -- see "Domestication and Divergence of Saccharomyces cerevisiae Beer
                    // Yeasts", Gallone et al, 2016 (https://pmc.ncbi.nlm.nih.gov/articles/PMC5018251).
                    //    Cultures for Berliner Weisse are not in this category, as they are usually a mixture that includes
                    // Lactobacillus and/or Brettanomyces.
                    //    NB: From when we first supported BeerJSON until version 5.4, we did not have this type, so used Other
                    // instead.
                    //    NB: This needs to be after Ale -- see BEER_JSON_YEAST_TYPE_MAPPER in BeerJson.cpp
      Other       , // Anything else, eg yeasts for cider, mead or sake
      Wine        , // Typically Saccharomyces cerevisiae and/or Saccharomyces bayanus
      Champagne   , // Wine yeast strains used for sparkling wines
      // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
      Bacteria    , // Catch-all for all brewing bacteria
      Brett       , // Brettanomyces yeast - https://www.milkthefunk.com/wiki/Brettanomyces
      Kveik       , // Kveik yeast - https://www.milkthefunk.com/wiki/Kveik
      Lacto       , // Lactobacillus bacteria - https://www.milkthefunk.com/wiki/Lactobacillus
      Malolactic  , // Lactic acid bacteria such as Oenococcus oeni used for Malolactic fermentation - https://en.wikipedia.org/wiki/Malolactic_fermentation
      MixedCulture, // A blend of 2 or more - https://www.milkthefunk.com/wiki/Mixed_Cultures
      Pedio       , // Pediococcus bacteria - https://www.milkthefunk.com/wiki/Pediococcus
      Spontaneous , // Local ambient microbes - https://www.milkthefunk.com/wiki/Spontaneous_Fermentation
   };
   // This allows us to store the above enum class in a QVariant
   Q_ENUM(Type)

   /*!
    * \brief Mapping between \c Yeast::Type and string values suitable for serialisation in DB, BeerJSON, etc (but
    *        \b not BeerXML)
    */
   static EnumStringMapping const typeStringMapping;

   /*!
    * \brief Localised names of \c Yeast::Type values suitable for displaying to the end user
    */
   static EnumDisplayNameMapping const typeDisplayNames;

   //! \brief What form the yeast comes in.
   enum class Form {
      Liquid ,
      Dry    ,
      Slant  ,
      Culture,
      // ⮜⮜⮜ Below added for BeerJSON support ⮞⮞⮞
      Dregs  ,
   };
   // This allows us to store the above enum class in a QVariant
   Q_ENUM(Form)

   /*!
    * \brief Mapping between \c Yeast::Form and string values suitable for serialisation in DB, BeerJSON, etc (but
    *        \b not BeerXML)
    */
   static EnumStringMapping const formStringMapping;

   /*!
    * \brief Localised names of \c Yeast::Form values suitable for displaying to the end user
    */
   static EnumDisplayNameMapping const formDisplayNames;

   //! \brief Flocculation refers to the ability of yeast to aggregate to form large flocs which drop out of suspension.
   enum class Flocculation {
      // BeerJSON has an entire type called QualitativeRangeType, but it's only used for this field, so, for now, we
      // treat it as an enum
      VeryLow   , // ⮜⮜⮜ Added for BeerJSON support ⮞⮞⮞
      Low       ,
      MediumLow , // ⮜⮜⮜ Added for BeerJSON support ⮞⮞⮞
      Medium    ,
      MediumHigh, // ⮜⮜⮜ Added for BeerJSON support ⮞⮞⮞
      High      ,
      VeryHigh  ,
   };
   // This allows us to store the above enum class in a QVariant
   Q_ENUM(Flocculation)

   /*!
    * \brief Mapping between \c Yeast::Flocculation and string values suitable for serialisation in DB, BeerJSON, etc
    *        (but \b not BeerXML)
    */
   static EnumStringMapping const flocculationStringMapping;

   /*!
    * \brief Localised names of \c Yeast::Flocculation values suitable for displaying to the end user
    */
   static EnumDisplayNameMapping const flocculationDisplayNames;

   /**
    * \brief This is where we centrally define how \c Yeast objects can be measured.
    */
   static constexpr auto validMeasures  = Measurement::ChoiceOfPhysicalQuantity::Mass_Volume_Count;
   static constexpr auto defaultMeasure = Measurement::PhysicalQuantity::Mass;

   /**
    * \brief Packet size is the amount of yeast in one packet, so it can be measured by mass or volume, but not by count.
    */
   static constexpr auto validPacketSizeMeasures = Measurement::ChoiceOfPhysicalQuantity::Mass_Volume;

   //
   // Aliases to make it easier to template various functions that are essentially the same across different NamedEntity
   // subclasses.
   //
   using CatalogClass              = YeastCatalog;
   using EditorClass               = YeastEditor;
   using StockPurchaseClass        = StockPurchaseYeast;
   using ItemDelegateClass         = YeastItemDelegate;
   using RecipeAdditionClass       = RecipeAdditionYeast;
   using SortFilterProxyModelClass = YeastSortFilterProxyModel;
   using TableModelClass           = YeastTableModel;

   /**
    * \brief Mapping of names to types for the Qt properties of this class.  See \c NamedEntity::typeLookup for more
    *        info.
    */
   static TypeLookup const typeLookup;
   TYPE_LOOKUP_GETTER

   explicit Yeast(QString const & name = "");
   explicit Yeast(NamedParameterBundle const & namedParameterBundle);
   Yeast(Yeast const & other);

   ~Yeast() override;

   //! \brief The \c Type.
   Q_PROPERTY(Type                   type                      READ type                      WRITE setType                     )
   //! \brief The \c Form.
   Q_PROPERTY(Form                   form                      READ form                      WRITE setForm                     )
   //! \brief The lab from which it came.  NB: In BeerJSON this is called "producer".
   Q_PROPERTY(QString                laboratory                READ laboratory                WRITE setLaboratory               )
   //! \brief The product ID.
   Q_PROPERTY(QString                productId                 READ productId                 WRITE setProductId                )
   //! \brief The minimum fermenting temperature.                  ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   Q_PROPERTY(std::optional<double>  minTemperature_c          READ minTemperature_c          WRITE setMinTemperature_c         )
   //! \brief The maximum fermenting temperature.                  ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   Q_PROPERTY(std::optional<double>  maxTemperature_c          READ maxTemperature_c          WRITE setMaxTemperature_c         )
   /**
    * \brief The \c Flocculation.                                  ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
    *        See comment on \c grainGroup in \c Fermentable for why type has to be std::optional<int> in the interface
    *        rather than std::optional<Flocculation>.
    */
   Q_PROPERTY(std::optional<int>     flocculation              READ flocculationAsInt         WRITE setFlocculationAsInt        )

   //! \brief The notes.
   Q_PROPERTY(QString                notes                     READ notes                     WRITE setNotes                    )
   //! \brief What styles the strain is best for.
   Q_PROPERTY(QString                bestFor                   READ bestFor                   WRITE setBestFor                  )
   //! \brief The maximum recommended number of reculturings.      ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   Q_PROPERTY(std::optional<int>     maxReuse                  READ maxReuse                  WRITE setMaxReuse                 )

   //! \brief This is only for BeerXML
   Q_PROPERTY(double attenuationTypical_pct     READ attenuationTypical_pct   STORED false)

   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞

   //! \brief The recommended limit of abv by the culture producer before attenuation stops.
   Q_PROPERTY(std::optional<double>  alcoholTolerance_pct      READ alcoholTolerance_pct      WRITE setAlcoholTolerance_pct     )
   //
   // Note that the optional BeerXML ATTENUATION property (which we used to store as attenuation_pct) has moved to
   // RecipeAdditionYeast, where it seems to make more sense.  The yeast itself has a typical attenuation range (hence
   // min and max) but its use in a specific recipe gives a single attenuation figure.
   //
   Q_PROPERTY(std::optional<double>  attenuationMin_pct        READ attenuationMin_pct        WRITE setAttenuationMin_pct       )
   Q_PROPERTY(std::optional<double>  attenuationMax_pct        READ attenuationMax_pct        WRITE setAttenuationMax_pct       )
   //! \brief aka POF+
   Q_PROPERTY(std::optional<bool>    phenolicOffFlavorPositive READ phenolicOffFlavorPositive WRITE setPhenolicOffFlavorPositive)
   /**
    * \brief A glucoamylase positive culture is capable of producing glucoamylase, the enzyme produced through
    *        expression of the diastatic gene, which allows yeast to attenuate dextrins and starches leading to a very
    *        low FG.  This is positive in some saison/brett yeasts as well as the new gulo hybrid by Omega yeast labs.
    */
   Q_PROPERTY(std::optional<bool>    glucoamylasePositive      READ glucoamylasePositive      WRITE setGlucoamylasePositive     )
   /**
    * \brief Killer yeast properties (also known as zymocide) are common among wine yeasts.  There are some ale and
    *        brett yeasts that are immune to some killer (aka zymocidic) properties, these are known as "killer
    *        neutral".
    *
    *        See https://www.milkthefunk.com/wiki/Saccharomyces#Killer_Wine_Yeast for more on "killer" yeasts and
    *        "killer neutral" yeasts.  BeerJSON calls these killer yeast properties "zymocide", but AFAICT "killer" is
    *        still the more widely used term, at least in relation to brewing.
    *
    *        Technically, \c killerNeutral being \c true implies all the other \c killerProducingXxxToxin properties are
    *        false, because "neutral strains do not produce toxins, nor are they killed by them".  But, for now at
    *        least, we do not enforce that logic.
    */
   Q_PROPERTY(std::optional<bool>    killerProducingK1Toxin    READ killerProducingK1Toxin     WRITE setKillerProducingK1Toxin  )
   Q_PROPERTY(std::optional<bool>    killerProducingK2Toxin    READ killerProducingK2Toxin     WRITE setKillerProducingK2Toxin  )
   Q_PROPERTY(std::optional<bool>    killerProducingK28Toxin   READ killerProducingK28Toxin    WRITE setKillerProducingK28Toxin )
   Q_PROPERTY(std::optional<bool>    killerProducingKlusToxin  READ killerProducingKlusToxin   WRITE setKillerProducingKlusToxin)
   Q_PROPERTY(std::optional<bool>    killerNeutral             READ killerNeutral              WRITE setKillerNeutral           )

   // ⮜⮜⮜ All below are our own extensions -- ie not in BeerXML or BeerJSON ⮞⮞⮞

   /**
    * \brief The amount of yeast in one packet (eg sachet, pouch, vial, smack pack) -- eg 11.5 g for a typical dry yeast
    *        sachet.  This is what one "packet" means when an amount of this yeast is measured by
    *        \c Measurement::PhysicalQuantity::Count (eg in a \c RecipeAdditionYeast or a \c StockPurchaseYeast).
    *
    *        Some cultures are sold in more than one packet size (eg Fermentis sells the same strains in 11.5 g sachets,
    *        100 g pouches and 500 g bricks), but we assume that a given brewer is unlikely to use two different packet
    *        sizes of the same strain.  If they do, they need two separate \c Yeast records.
    *
    *        Note that \c Recipe does not take a copy of the packet size.  If the packet size changes for a \c Yeast that
    *        recipes measure in packets, then the amount of yeast in those recipes changes.  (\c YeastEditor warns the
    *        user about this -- see \c numRecipesMeasuringInPackets.)
    *
    *        In dotBeer, this is \c packet_size (added in dotBeer 1.3.0).  There is no equivalent in BeerJSON.  We
    *        deliberately do not support it in BeerXML, as the BeerXML model has no concept of packets -- only of mass
    *        or volume (via \c AMOUNT and \c AMOUNT_IS_WEIGHT).  However, if it is set, we use it when writing BeerXML to
    *        convert a number of packets in a recipe to a mass or volume -- see \c XmlAmountRecord.
    *
    *        We store this in the DB as \c packetSizeQuantity and \c packetSizeUnit (similar to the way we store, eg,
    *        \c IngredientAmount::amount as \c IngredientAmount::quantity and \c IngredientAmount::unit).  Note that
    *        \c packetSizeUnit is always set (to the canonical unit of mass or volume) even when \c packetSizeQuantity is
    *        not.
    */
   Q_PROPERTY(std::optional<Measurement::Amount> packetSize         READ packetSize         WRITE setPacketSize         STORED false)
   //! \brief See \c packetSize.  Always in canonical units -- ie kilograms or liters (as given by \c packetSizeUnit).
   Q_PROPERTY(std::optional<double>              packetSizeQuantity READ packetSizeQuantity WRITE setPacketSizeQuantity)
   //! \brief See \c packetSize.  Always canonical units of mass or volume (ie kilograms or liters).
   Q_PROPERTY(Measurement::Unit const *          packetSizeUnit     READ packetSizeUnit     WRITE setPacketSizeUnit    )
   /**
    * \brief The number of viable cells, in billions, in one packet of this yeast as supplied by the producer -- ie when it
    *        was packaged, before any of them have died off.  Not set if not known.
    *
    *        This is independent of \c packetSize.  Either can be set without the other, as some producers only say how
    *        many cells there are in a packet, and others only say how much it weighs.
    *
    *        Do not confuse this with \c RecipeAdditionYeast::cellCountBillions, which is the total number of viable cells
    *        pitched in a recipe -- eg from several packets, or from a starter.
    *
    *        We only store what the producer tells us.  Working out how many packets are needed, which also depends on the
    *        age of the yeast, is done in \c PitchDialog.
    *
    *        In dotBeer, this is \c cells_per_packet_billions (added in dotBeer 1.3.0).  There is no equivalent in BeerJSON
    *        or BeerXML, and we don't store it there, for the same reasons as \c packetSize.
    */
   Q_PROPERTY(std::optional<double> cellsPerPacket_billions READ cellsPerPacket_billions WRITE setCellsPerPacket_billions)

   SUPPORT_NUM_RECIPES_USED_IN

   //============================================ "GETTER" MEMBER FUNCTIONS ============================================
   Type                        type                     () const;
   Form                        form                     () const;
   QString                     laboratory               () const;
   QString                     productId                () const;
   std::optional<double>       minTemperature_c         () const; // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   std::optional<double>       maxTemperature_c         () const; // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   std::optional<Flocculation> flocculation             () const; // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   std::optional<int>          flocculationAsInt        () const; // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   QString                     notes                    () const;
   QString                     bestFor                  () const;
   std::optional<int>          maxReuse                 () const; // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   std::optional<double>       alcoholTolerance_pct     () const;
   std::optional<double>       attenuationMin_pct       () const;
   std::optional<double>       attenuationMax_pct       () const;
   std::optional<bool>         phenolicOffFlavorPositive() const;
   std::optional<bool>         glucoamylasePositive     () const;
   std::optional<bool>         killerProducingK1Toxin   () const;
   std::optional<bool>         killerProducingK2Toxin   () const;
   std::optional<bool>         killerProducingK28Toxin  () const;
   std::optional<bool>         killerProducingKlusToxin () const;
   std::optional<bool>         killerNeutral            () const;
   // ⮜⮜⮜ All below are our own extensions -- ie not in BeerXML or BeerJSON ⮞⮞⮞
   std::optional<double>       cellsPerPacket_billions  () const;
   std::optional<Measurement::Amount> packetSize        () const;
   std::optional<double>       packetSizeQuantity       () const;
   Measurement::Unit const *   packetSizeUnit           () const;

   //============================================ "SETTER" MEMBER FUNCTIONS ============================================
   void setType                     (Type                        const   val);
   void setForm                     (Form                        const   val);
   void setLaboratory               (QString                     const & val);
   void setProductId                (QString                     const & val);
   void setMinTemperature_c         (std::optional<double>       const   val); // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   void setMaxTemperature_c         (std::optional<double>       const   val); // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   void setFlocculation             (std::optional<Flocculation> const   val); // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   void setFlocculationAsInt        (std::optional<int>          const   val); // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   void setNotes                    (QString                     const & val);
   void setBestFor                  (QString                     const & val);
   void setMaxReuse                 (std::optional<int>          const   val); // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   void setAlcoholTolerance_pct     (std::optional<double>       const   val);
   void setAttenuationMin_pct       (std::optional<double>       const   val);
   void setAttenuationMax_pct       (std::optional<double>       const   val);
   void setPhenolicOffFlavorPositive(std::optional<bool>         const   val);
   void setGlucoamylasePositive     (std::optional<bool>         const   val);
   void setKillerProducingK1Toxin   (std::optional<bool>         const   val);
   void setKillerProducingK2Toxin   (std::optional<bool>         const   val);
   void setKillerProducingK28Toxin  (std::optional<bool>         const   val);
   void setKillerProducingKlusToxin (std::optional<bool>         const   val);
   void setKillerNeutral            (std::optional<bool>         const   val);
   // ⮜⮜⮜ All below are our own extensions -- ie not in BeerXML or BeerJSON ⮞⮞⮞
   void setCellsPerPacket_billions  (std::optional<double>       const   val);
   void setPacketSize               (std::optional<Measurement::Amount> const & val);
   void setPacketSizeQuantity       (std::optional<double>       const   val);
   void setPacketSizeUnit           (Measurement::Unit const *   const   val);

   /**
    * \brief Get the best attenuation figure to use for this yeast.
    *
    *        If \c attenuationMin_pct and \c attenuationMax_pct are set, return the mean of those two figures.
    *        Otherwise returns \c Yeast::DefaultAttenuation_pct.
    */
   double attenuationTypical_pct() const;

   /**
    * \brief The number of (non-deleted) recipes that use this yeast measured in packets -- ie the ones whose amount of
    *        yeast changes if \c packetSize changes.  (Recipe snapshots are included in the count.)
    */
   int numRecipesMeasuringInPackets() const;

   /**
    * \brief Convert an amount of this yeast to the supplied physical quantity, using \c packetSize to convert between
    *        packets (\c Measurement::PhysicalQuantity::Count) and mass or volume.  Eg, if the packet size is 11.5 g,
    *        then 2 packets is 23 g, and 46 g is 4 packets.
    *
    *        This is used, eg, when a recipe measures yeast in packets but the stock is measured by mass, or vice versa.
    *        (See \c StockPurchaseBase::convertAmount.)
    *
    * \param amount The amount to convert.  Need not be in canonical units.
    * \param physicalQuantity What to convert it to
    *
    * \return The converted amount, in canonical units, or \c std::nullopt if we can't do the conversion (eg because
    *         there is no packet size, or the packet size is by mass and we want volume).  If \c amount is already in
    *         \c physicalQuantity, it is returned (in canonical units) as is.
    */
   std::optional<Measurement::Amount> convertAmount(Measurement::Amount const & amount,
                                                    Measurement::PhysicalQuantity const physicalQuantity) const;

   /**
    * \brief Text for showing an amount of this yeast (eg in a recipe printout), including the equivalent in packets or
    *        mass/volume if we know the packet size.  Eg, for a packet size of 12.5 g:
    *          - 2 packets          -> "2 packets (25 g)"
    *          - 23 g               -> "23 g (2 packets = 25 g)"  (ie what the whole number of packets would weigh)
    *          - 25 g               -> "25 g (2 packets)"
    *        Without a packet size, an amount in packets is shown as, eg, "2 packets", and other amounts are shown as
    *        normal.
    */
   QString displayAmount(Measurement::Amount const & amount) const;

signals:

protected:
   virtual bool compareWith(NamedEntity const & other, QList<BtStringConst const *> * propertiesThatDiffer) const override;
   virtual ObjectStore & getObjectStoreTypedInstance() const override;

private:
   Type                        m_type                     ;
   Form                        m_form                     ;
   QString                     m_laboratory               ;
   QString                     m_productId                ;
   std::optional<double>       m_minTemperature_c         ; // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   std::optional<double>       m_maxTemperature_c         ; // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   std::optional<Flocculation> m_flocculation             ; // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   QString                     m_notes                    ;
   QString                     m_bestFor                  ;
   std::optional<int>          m_maxReuse                 ; // ⮜⮜⮜ Optional in BeerXML ⮞⮞⮞
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   std::optional<double>       m_alcoholTolerance_pct     ;
   std::optional<double>       m_attenuationMin_pct       ;
   std::optional<double>       m_attenuationMax_pct       ;
   std::optional<bool>         m_phenolicOffFlavorPositive;
   std::optional<bool>         m_glucoamylasePositive     ;
   std::optional<bool>         m_killerProducingK1Toxin   ;
   std::optional<bool>         m_killerProducingK2Toxin   ;
   std::optional<bool>         m_killerProducingK28Toxin  ;
   std::optional<bool>         m_killerProducingKlusToxin ;
   std::optional<bool>         m_killerNeutral            ;
   // ⮜⮜⮜ All below are our own extensions -- ie not in BeerXML or BeerJSON ⮞⮞⮞
   std::optional<double>       m_cellsPerPacket_billions  ;
   // See comment on packetSize property for why we store this as two separate fields
   std::optional<double>       m_packetSizeQuantity       ;
   Measurement::Unit const *   m_packetSizeUnit           ;
};

BT_DECLARE_METATYPES(Yeast)

#endif