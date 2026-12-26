/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/RecipeAdditionYeast.cpp is part of Brewtarget, and is copyright the following authors 2023-2026:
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
#include "model/RecipeAdditionYeast.h"

#include "database/ObjectStoreTyped.h"
#include "database/ObjectStoreWrapper.h"
#include "model/NamedParameterBundle.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_RecipeAdditionYeast.cpp"
#endif

QString RecipeAdditionYeast::localisedName() { return tr("Yeast Addition"); }
QString RecipeAdditionYeast::localisedName_addToSecondary   () { return tr("Add To Secondary"); }
QString RecipeAdditionYeast::localisedName_attenuation_pct  () { return tr("Attenuation"     ); }
QString RecipeAdditionYeast::localisedName_yeast            () { return tr("Yeast"           ); }
QString RecipeAdditionYeast::localisedName_timesCultured    () { return tr("Times Cultured"  ); }
QString RecipeAdditionYeast::localisedName_cellCountBillions() { return tr("Cell Count"      ); }

QString RecipeAdditionYeast::instanceNameTemplate() { return tr("Addition of %1 yeast"); }

ObjectStore & RecipeAdditionYeast::getObjectStoreTypedInstance() const {
   return ObjectStoreTyped<RecipeAdditionYeast>::getInstance();
}

bool RecipeAdditionYeast::compareWith(NamedEntity const & other,
                                       QList<BtStringConst const *> * propertiesThatDiffer) const {
   // Base class (NamedEntity) will have ensured this cast is valid
   RecipeAdditionYeast const & rhs = static_cast<RecipeAdditionYeast const &>(other);
   return (
      // Parent classes have to be equal
      this->RecipeAddition    ::compareWith  (rhs, propertiesThatDiffer) &&
      this->RecipeAdditionBase::doCompareWith(rhs, propertiesThatDiffer) &&
      this->IngredientAmount  ::doCompareWith(rhs, propertiesThatDiffer)
   );
}

TypeLookup const RecipeAdditionYeast::typeLookup {
   "RecipeAdditionYeast",
   {
      PROPERTY_TYPE_LOOKUP_NO_MV(RecipeAdditionYeast, yeast            , yeast              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(RecipeAdditionYeast, attenuation_pct  , m_attenuation_pct  , NonPhysicalQuantity::Percentage, std::nullopt, nullptr, InputSanitiser::fractionToPercentage),
      PROPERTY_TYPE_LOOKUP_ENTRY(RecipeAdditionYeast, timesCultured    , m_timesCultured    , NonPhysicalQuantity::OrdinalNumeral),
      PROPERTY_TYPE_LOOKUP_ENTRY(RecipeAdditionYeast, cellCountBillions, m_cellCountBillions, NonPhysicalQuantity::Dimensionless ),
      PROPERTY_TYPE_LOOKUP_NO_MV(RecipeAdditionYeast, addToSecondary   , addToSecondary     , BOOL_INFO_NO_YES                   ),
   },
   // Parent classes lookup.  NB: RecipeAddition not NamedEntity!
   {&RecipeAddition::typeLookup,
    std::addressof(IngredientAmount<RecipeAdditionYeast, Yeast>::typeLookup)}
};
static_assert(std::is_base_of<RecipeAddition, RecipeAdditionYeast>::value);
static_assert(std::is_base_of<IngredientAmount<RecipeAdditionYeast, Yeast>, RecipeAdditionYeast>::value);

//
// This is a compile-time check that HasTypeLookup is working properly.  It doesn't particularly belong here, but I
// didn't yet find a much better place for it to live!
//
static_assert(HasTypeLookup<Yeast>);
static_assert(!HasTypeLookup<QString>);


RecipeAdditionYeast::RecipeAdditionYeast(QString name, int const recipeId, int const ingredientId) :
   RecipeAddition{name, recipeId},
   RecipeAdditionBase<RecipeAdditionYeast, Yeast>{},
   IngredientAmount<RecipeAdditionYeast, Yeast>{ingredientId},
   m_attenuation_pct  {std::nullopt},
   m_timesCultured    {std::nullopt},
   m_cellCountBillions{std::nullopt} {

   //
   // RecipeAddition constructor will have set default stage to RecipeAddition::Stage::Mash, but, per comment below, for
   // yeast additions, it makes more sense to default it to RecipeAddition::Stage::Fermentation.  This matters because
   // yeast added in the mash is taken to be a souring culture -- see Recipe::fermentingYeastAdditions.
   //
   this->m_stage = RecipeAddition::Stage::Fermentation;

   CONSTRUCTOR_END
   return;
}

RecipeAdditionYeast::RecipeAdditionYeast(NamedParameterBundle const & namedParameterBundle) :
   RecipeAddition{namedParameterBundle},
   RecipeAdditionBase<RecipeAdditionYeast, Yeast>{},
   IngredientAmount<RecipeAdditionYeast, Yeast>{namedParameterBundle},
   SET_REGULAR_FROM_NPB (m_attenuation_pct  , namedParameterBundle, PropertyNames::RecipeAdditionYeast::attenuation_pct  ),
   SET_REGULAR_FROM_NPB (m_timesCultured    , namedParameterBundle, PropertyNames::RecipeAdditionYeast::timesCultured    ),
   SET_REGULAR_FROM_NPB (m_cellCountBillions, namedParameterBundle, PropertyNames::RecipeAdditionYeast::cellCountBillions) {
   //
   // If the addition stage is not specified then we assume it is fermentation, as this is the first stage at which it is usual
   // to add yeast.
   //
   m_stage = namedParameterBundle.val<RecipeAddition::Stage>(PropertyNames::RecipeAddition::stage,
                                                             RecipeAddition::Stage::Fermentation);
   //
   // Similarly to "use" for hops and miscs, BeerXML's ADD_TO_SECONDARY tells us the fermentation step, but we can't rely
   // on setAddToSecondary() being called, so handle it here (unless an explicit step was given).
   //
   if (!this->m_step && namedParameterBundle.contains(PropertyNames::RecipeAdditionYeast::addToSecondary)) {
      auto const addToSecondary =
         namedParameterBundle.val<std::optional<bool>>(PropertyNames::RecipeAdditionYeast::addToSecondary);
      this->m_step = (addToSecondary && *addToSecondary) ? 2 : 1;
   }

   CONSTRUCTOR_END
   return;
}

RecipeAdditionYeast::RecipeAdditionYeast(RecipeAdditionYeast const & other) :
   RecipeAddition{other},
   RecipeAdditionBase<RecipeAdditionYeast, Yeast>{},
   IngredientAmount<RecipeAdditionYeast, Yeast>{other},
   m_attenuation_pct  {other.m_attenuation_pct  },
   m_timesCultured    {other.m_timesCultured    },
   m_cellCountBillions{other.m_cellCountBillions} {

   CONSTRUCTOR_END
   return;
}

RecipeAdditionYeast::~RecipeAdditionYeast() = default;

//============================================= "GETTER" MEMBER FUNCTIONS ==============================================
std::optional<double> RecipeAdditionYeast::attenuation_pct  () const { return m_attenuation_pct; }
std::optional<int>    RecipeAdditionYeast::timesCultured    () const { return m_timesCultured  ; }
std::optional<double> RecipeAdditionYeast::cellCountBillions() const { return m_cellCountBillions  ; }
std::optional<bool>   RecipeAdditionYeast::addToSecondary   () const {
   if (1 == this->step()) {
      return false;
   }
   return true;
}

NamedEntity * RecipeAdditionYeast::ensureExists(BtStringConst const & property) {
   if (property == PropertyNames::RecipeAdditionYeast::yeast) {
      // It's a coding error if a RecipeAdditionYeast doesn't have a Yeast by the time we're accessing it via the property
      // system.
      Yeast * yeast = this->yeast();
      if (!yeast) {
         qCritical() << Q_FUNC_INFO << "No Yeast set on RecipeAdditionYeast #" << this->key();
         // Stop here on debug builds
         Q_ASSERT(false);
      }
      return yeast;
   }
   // It's a coding error if we're asked to "create" a relational property we don't know about
   qCritical() << Q_FUNC_INFO << "Don't know how to ensure property" << property << "exists";
   // Stop here on debug builds
   Q_ASSERT(false);
   return nullptr;
}

//============================================= "SETTER" MEMBER FUNCTIONS ==============================================
void RecipeAdditionYeast::setAttenuation_pct(std::optional<double> const val) {
   //
   // We set 125% here as the maximum rather than 100% to allow for diastatic yeasts (which can break down complex
   // carbohydrates into fermentable sugars, leading to higher alcohol content and drier beers).  Apparent attenuation
   // can go over 100% because alcohol is less dense than water, so the hydrometer reads below 1.000 even though there’s
   // still something dissolved.
   //
   // In practice
   //    - Diastatic ale yeasts (e.g. Belle Saison, or a brut IPA with glucoamylase): typically about 95–105% apparent.
   //      A 1.060 wort finishing at 0.998 is 103%.
   //    - Mead, wine and cider, where nearly everything is simple sugar: about 105–120%. A 1.050 cider finishing at
   //      0.995 is 110%; one finishing at 0.990 is 120%.
   //
   // So we take 125% as a sensible upper bound.
   //
   SET_AND_NOTIFY(PropertyNames::RecipeAdditionYeast::attenuation_pct,
                  m_attenuation_pct,
                  this->enforceMinAndMax(val, "pct attenuation", 0.0, 125.0, 0.0));
   return;
}
void RecipeAdditionYeast::setTimesCultured(std::optional<int>     const val) { SET_AND_NOTIFY(PropertyNames::RecipeAdditionYeast::timesCultured    , m_timesCultured    , this->enforceMin      (val, "times cultured" )); return; }
void RecipeAdditionYeast::setCellCountBillions(std::optional<double> const val) { SET_AND_NOTIFY(PropertyNames::RecipeAdditionYeast::cellCountBillions, m_cellCountBillions, this->enforceMin      (val, "cell count billions" )); return; }


void RecipeAdditionYeast::setAddToSecondary (std::optional<bool  > const val) {
   if (val && *val) {
      this->setStep(2);
   } else {
      this->setStep(1);
   }
   return;
}


// Boilerplate code for IngredientAmount and RecipeAddition
INGREDIENT_AMOUNT_COMMON_CODE(RecipeAdditionYeast, Yeast)
RECIPE_ADDITION_CODE(RecipeAdditionYeast, Yeast, yeast)