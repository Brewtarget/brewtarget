/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/Ingredient.h is part of Brewtarget, and is copyright the following authors 2023-2026:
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
#ifndef MODEL_INGREDIENT_H
#define MODEL_INGREDIENT_H
#pragma once

#include "model/OutlineableNamedEntity.h"
#include "utils/EnumStringMapping.h"
#include "utils/TypeTraits.h"

class NamedParameterBundle;

//======================================================================================================================
//========================================== Start of property name constants ==========================================
// See comment in model/NamedEntity.h
#define AddPropertyName(property) namespace PropertyNames::Ingredient { inline BtStringConst const property{#property}; }
AddPropertyName(assumeAlwaysOnHand)
AddPropertyName(totalInventory)
#undef AddPropertyName
//=========================================== End of property name constants ===========================================
//======================================================================================================================

/**
 * \brief Subclasses of this class are actual ingredients in a recipe (eg \c Hop, \c Fermentable).
 *
 *        Ingredients are the objects for which we keep inventory.
 */
class Ingredient : public OutlineableNamedEntity {
   Q_OBJECT

public:
   /**
    * \brief See comment in model/NamedEntity.h
    */
   static QString localisedName();
   static QString localisedName_assumeAlwaysOnHand();
   static QString localisedName_totalInventory();

   /**
    * \brief Mapping of names to types for the Qt properties of this class.  See \c NamedEntity::typeLookup for more
    *        info.
    */
   static TypeLookup const typeLookup;

   explicit Ingredient(QString const & name = "");
   explicit Ingredient(NamedParameterBundle const & namedParameterBundle);
   Ingredient(Ingredient const & other);

   ~Ingredient() override;

   //=================================================== PROPERTIES ====================================================
   /**
    * \brief It's convenient to have a property that gives us current total inventory for a given \c Ingredient instance
    *        (eg \c Hop etc instance).  Implementation in \c IngredientBase calls \c getTotalInventory on the relevant
    *        subclass of \c StockPurchase to do the real work (by summation across \c StockPurchase subclass objects).
    */
   Q_PROPERTY(Measurement::Amount totalInventory   READ totalInventory   STORED false)

   /**
    * \brief If \c true, the brewer always has enough of this ingredient on hand (eg tap water salts they always have
    *        plenty of), so there is no need to track stock of it.  For the Stock Check tab, the "Brew-Ready Beers"
    *        window, etc, we then assume there is always enough of it in stock.  Default is \c false.
    *
    *        The name describes the brewer's intent rather than how we process it.  It's deliberately an explicit
    *        setting, rather than something we try to infer (eg from there being no stock purchases for the ingredient),
    *        so that the brewer stays in control of it.
    *
    *        Strictly, this is a per-brewery setting rather than an inherent attribute of the ingredient, but it is
    *        convenient and pragmatic to treat it as an ingredient attribute.  So:
    *          - It is not part of what makes two ingredients "the same" (see \c NamedEntity::isEqualTo).
    *          - It is not in BeerXML or BeerJSON, which have no notion of a brewery's stock.
    *          - It is in dotBeer, so brewers retain it when they export their data, but as an optional field that is
    *            only written when \c true, so it never appears in, eg, our DefaultContent files.
    */
   Q_PROPERTY(bool assumeAlwaysOnHand   READ assumeAlwaysOnHand   WRITE setAssumeAlwaysOnHand)

   //============================================ "GETTER" MEMBER FUNCTIONS ============================================
   [[nodiscard]] virtual Measurement::Amount totalInventory() const = 0;
   [[nodiscard]] bool assumeAlwaysOnHand() const;

   //============================================ "SETTER" MEMBER FUNCTIONS ============================================
   void setAssumeAlwaysOnHand(bool const val);

protected:
   bool m_assumeAlwaysOnHand = false;
};

#endif