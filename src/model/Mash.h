/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/Mash.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Jeff Bailey <skydvr38@verizon.net>
 *   • Kregg Kemper <gigatropolis@yahoo.com>
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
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
#ifndef MODEL_MASH_H
#define MODEL_MASH_H
#pragma once

#include <memory> // For PImpl

#include <QList>
#include <QMetaProperty>
#include <QSqlRecord>
#include <QString>
#include <QVariant>
#include <QVector>

#include "model/FolderPropertyBase.h"
#include "model/LockablePropertyBase.h"
#include "model/NamedEntity.h"
#include "model/MashStep.h"
#include "model/StepOwnerBase.h"

class MashCatalog;
class MashEditor;
class MashItemDelegate;
class MashSortFilterProxyModel;
class MashTableModel;

//======================================================================================================================
//========================================== Start of property name constants ==========================================
// See comment in model/NamedEntity.h
#define AddPropertyName(property) namespace PropertyNames::Mash { inline BtStringConst const property{#property}; }
AddPropertyName(grainTemp_c          )
AddPropertyName(initialTunTemp_c     )
AddPropertyName(keptInSync           )
AddPropertyName(notes                )
AddPropertyName(ph                   )
AddPropertyName(spargeTemp_c         )
AddPropertyName(totalMashWater_l     )
AddPropertyName(totalTime_mins       )
#undef AddPropertyName
//=========================================== End of property name constants ===========================================
//======================================================================================================================

/*!
 * \class Mash
 *
 * \brief Model class for a mash record in the database.
 *
 *        Mashes have a freestanding existence and can be shared between Recipes, so they should have names:
 *          - When the user saves a Mash in the editor without a name, \c EditorBase gives it a default one.
 *          - A Mash that a Recipe creates for itself (see \c Recipe::nonOptMash) is named after the Recipe.
 *          - A Mash read in from a file without a name (which is valid in BeerXML) is named after the Recipe it is in
 *            (see \c SerializationRecord::nameAfterContainingRecipeIfNeeded) or, if it is not in a Recipe, gets a
 *            default name (see \c ObjectStoreUtils::normaliseName).  Either way, \c ObjectStoreUtils::normaliseName
 *            ensures the name does not clash with an existing one.
 */
class Mash : public NamedEntity,
             public FolderPropertyBase<Mash>,
             public LockablePropertyBase<Mash>,
             public StepOwnerBase<Mash, MashStep> {
   Q_OBJECT
   FOLDER_BASE_DECL(Mash)
   LOCKABLE_BASE_DECL(Mash)
   STEP_OWNER_COMMON_DECL(Mash, mash)
   // See model/FolderPropertyBase.h for info, getters and setters for these properties
   Q_PROPERTY(int     containedInFolderId     READ containedInFolderId     WRITE setContainedInFolderId  )
   Q_PROPERTY(QString containedInFolderPath   READ containedInFolderPath   WRITE setContainedInFolderPath)
   // See model/LockablePropertyBase.h for info, getters and setters for this property
   Q_PROPERTY(bool    locked                  READ locked                  WRITE setLocked               )
   // See model/StepOwnerBase.h for info, getters and setters for these properties
   Q_PROPERTY(QList<std::shared_ptr<MashStep>> steps   READ steps   WRITE setSteps   STORED false)
   Q_PROPERTY(unsigned int numSteps   READ numSteps   STORED false)

public:
   /**
    * \brief See comment in model/NamedEntity.h
    */
   static QString localisedName();
   static QString localisedName_grainTemp_c          ();
   static QString localisedName_initialTunTemp_c     ();
   static QString localisedName_keptInSync           ();
   static QString localisedName_notes                ();
   static QString localisedName_ph                   ();
   static QString localisedName_spargeTemp_c         ();
   static QString localisedName_totalMashWater_l     ();
   static QString localisedName_totalTime_mins       ();

   //
   // Aliases to make it easier to template various functions that are essentially the same across different NamedEntity
   // subclasses.
   //
   using CatalogClass              = MashCatalog;
   using EditorClass               = MashEditor;
   using ItemDelegateClass         = MashItemDelegate;
   using SortFilterProxyModelClass = MashSortFilterProxyModel;
   using TableModelClass           = MashTableModel;

   /**
    * \brief Mapping of names to types for the Qt properties of this class.  See \c NamedEntity::typeLookup for more
    *        info.
    */
   static TypeLookup const typeLookup;
   TYPE_LOOKUP_GETTER

   explicit Mash(QString name = "");
   explicit Mash(NamedParameterBundle const & namedParameterBundle);
   Mash(Mash const & other);

   ~Mash() override;

   //=================================================== PROPERTIES ====================================================
   //! \brief The initial grain temp in Celsius.
   Q_PROPERTY(double                grainTemp_c               READ grainTemp_c               WRITE setGrainTemp_c  )
   //! \brief The notes.
   Q_PROPERTY(QString               notes                     READ notes                     WRITE setNotes  )

   /**
    * \brief The initial tun temp in Celsius.  ⮜⮜⮜ Optional in BeerXML.  Not part of BeerJSON. ⮞⮞⮞
    *
    *        If not set, we assume the tun is at the same temperature as the grain (see \c Recipe::mashTunTemp_c).  This
    *        only matters for the first infusion, and only when the mash happens in a separate mash tun with a known
    *        weight and specific heat.  It is, in effect, the "start temperature" of the tun, just as \c grainTemp_c is
    *        for the grain, and is quite separate from the start temperature of the first mash step (which is the
    *        target temperature of the mash after the strike water has been added).
    *
    *        BeerJSON dropped this field, along with TUN_WEIGHT, TUN_SPECIFIC_HEAT and EQUIP_ADJUST, presumably because
    *        they describe the equipment and how it is used on the day rather than the recipe.  We no longer store the
    *        other three: the tun's weight and specific heat are on \c Equipment (\c Equipment::mashTunWeight_kg and
    *        \c Equipment::mashTunSpecificHeat_calGC), and we always take account of the tun where we have figures for
    *        it.  (See \c XmlRecipeRecord for how we handle these fields when reading BeerXML.)
    */
   Q_PROPERTY(std::optional<double> initialTunTemp_c          READ initialTunTemp_c          WRITE setInitialTunTemp_c)
   //! \brief The sparge temp in C.             ⮜⮜⮜ Optional in BeerXML.  Not part of BeerJSON. ⮞⮞⮞
   Q_PROPERTY(std::optional<double> spargeTemp_c              READ spargeTemp_c              WRITE setSpargeTemp_c  )
   //! \brief The pH of the sparge.             ⮜⮜⮜ Optional in BeerXML.  Not part of BeerJSON. ⮞⮞⮞
   Q_PROPERTY(std::optional<double> ph                        READ ph                        WRITE setPh  )

   /**
    * \brief Whether the mash should be automatically adjusted (eg infusion amounts and temperatures recalculated) when
    *        the \c Recipe that uses it changes (eg when the grain bill changes).  ⮜⮜⮜ Not part of BeerXML or BeerJSON,
    *        and deliberately not part of dotBeer. ⮞⮞⮞
    *
    *        Since the adjustments depend on the \c Recipe, a kept-in-sync mash should be used by at most one
    *        \c Recipe.  It is the UI's job to enforce this (eg by offering to make a copy when the user tries to use a
    *        kept-in-sync mash in a second recipe).  It doesn't break anything if this flag is set on a mash that is not
    *        used by any recipe (eg because the recipe was deleted) -- the Mash Editor turns it off in that case.
    *
    *        We could have called this feature auto-auto-adjust, but that makes my head hurt!
    */
   Q_PROPERTY(bool                  keptInSync                READ keptInSync                WRITE setKeptInSync   )

   //! \brief The total water that went into the mash (ie all the mash water, sparge and strike) in liters. Calculated.
   Q_PROPERTY(double totalMashWater_l   READ totalMashWater_l  STORED false )
   /**
    * \brief The total mash time in minutes. Calculated.
    *
    *        This does not include souring steps (see \c MashStep::isSouring), as these typically last one or more days
    *        rather than minutes.  Including them would make the mash look like it takes days and throw out the timings
    *        in the brewing instructions.
    */
   Q_PROPERTY(double totalTime_mins     READ totalTime_mins    STORED false )

   SUPPORT_NUM_RECIPES_USED_IN

   // ⮜⮜⮜ BeerJSON support does not require any additional properties on this class! ⮞⮞⮞

   //============================================ "GETTER" MEMBER FUNCTIONS ============================================
   double                grainTemp_c              () const;
   QString               notes                    () const;
   std::optional<double> initialTunTemp_c                () const;
   std::optional<double> spargeTemp_c             () const;
   std::optional<double> ph                       () const;
   bool                  keptInSync               () const;

   //============================================ "SETTER" MEMBER FUNCTIONS ============================================
   void setGrainTemp_c              (double                const   val);
   void setNotes                    (QString               const & val);
   void setInitialTunTemp_c                (std::optional<double> const   val);
   void setSpargeTemp_c             (std::optional<double> const   val);
   void setPh                       (std::optional<double> const   val);
   void setKeptInSync               (bool                  const   val);

   // Calculated getters
   double totalMashWater_l() const;
   //! \brief all the infusion water, excluding sparge
   double totalInfusionAmount_l() const;
   //! \brief all the sparge water
   double totalSpargeAmount_l() const;
   double totalTime_mins() const;

   bool hasSparge() const;

   /**
    * \brief The temperature at the end of the last rest of the mash, ie before any mash-out or sparge.  This is what
    *        \c BrewLog records as the (expected) final mash temperature.
    *
    *        Sparge steps (and kettle souring steps) come after the mash proper, so we ignore them (and anything after
    *        them).  We also ignore any souring mash step, as that comes after the saccharification rest(s).  Then,
    *        if there is more than one remaining step and the last one is at or above \c mashOutMinTemp_c, we take it
    *        to be a mash-out and use the step before it.
    *
    * \return \c std::nullopt if there are no (non-sparge) steps
    */
   std::optional<double> finalRestTemp_c() const;

   /**
    * \brief The lowest temperature we treat as a mash-out (rather than a saccharification rest) in
    *        \c finalRestTemp_c.  Saccharification rests are usually no higher than about 72°C, whereas a mash-out is
    *        typically 76–78°C.
    */
   static constexpr double mashOutMinTemp_c = 75.0;

public slots:
   void acceptSetMemberChange(QMetaProperty, QVariant);

signals:
   // Emitted when the number of steps change, or when you should call mashSteps() again.
   void ownedItemsChanged();

protected:
   virtual bool compareWith(NamedEntity const & other, QList<BtStringConst const *> * propertiesThatDiffer) const override;
   virtual ObjectStore & getObjectStoreTypedInstance() const override;

private:
   double                m_grainTemp_c          ;
   QString               m_notes                ;
   std::optional<double> m_initialTunTemp_c     ;
   std::optional<double> m_spargeTemp_c         ;
   std::optional<double> m_ph                   ;
   bool                  m_keptInSync           ;
};

BT_DECLARE_METATYPES(Mash)

#endif