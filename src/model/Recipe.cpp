/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * model/Recipe.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Greg Greenaae <ggreenaae@gmail.com>
 *   • Greg Meess <Daedalus12@gmail.com>
 *   • Jonathon Harding <github@jrhardin.net>
 *   • Kregg Kemper <gigatropolis@yahoo.com>
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Rodrigo F Andreoli <rodrigoandriollo@gmail.com>
 *   • Théophane Martin <theophane.m@gmail.com>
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
#include "model/Recipe.h"

#include <algorithm>
#include <cmath> // For pow/log and std::isnan
#include <compare>
#include <tuple>

#include <boost/container/flat_set.hpp>

#include <QDate>
#include <QDebug>
#include <QInputDialog>
#include <QList>
#include <QObject>
#include <QTimer>

#include "calculations/Algorithms.h"
#include "calculations/ColorMethods.h"
#include "calculations/IbuMethods.h"
#include "calculations/MashFermentability.h"
#include "config/PersistentSettings.h"
#include "database/ObjectStoreWrapper.h"
#include "Localization.h"
#include "MashAutoAdjuster.h"
#include "WaterAutoAdjuster.h"
#include "measurement/Amount.h"
#include "measurement/Measurement.h"
#include "measurement/PhysicalConstants.h"
#include "measurement/Unit.h"
#include "model/Boil.h"
#include "model/BoilStep.h"
#include "model/BrewLog.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Fermentation.h"
#include "model/FermentationStep.h"
#include "model/Folder.h"
#include "model/Hop.h"
#include "model/Instruction.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Misc.h"
#include "model/NamedParameterBundle.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/RecipeUtils.h"
#include "model/Style.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "utils/AutoCompare.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_Recipe.cpp"
#endif

/**
 * \brief We are often in the position where we have an optional \c Recipe attribute that itself has an optional
 *        attribute.  Eg the \c Recipe could have an \c Equipment, and if it does, the \c Equipment could have a
 *        \c hopUtilization_pct value.  If either the recipe's attribute (eg Equipment) or the attribute's attribute (eg
 *        Equipment::hopUtilization_pct) is unset, we want to use some default value.  This templated function does the
 *        "defaulting" logic to save us repeating the same boilerplate everywhere.
 *
 * @tparam NE
 * @tparam MemberFunction
 * @tparam defaultValue
 * @param ne
 * @return
 */
template <class NE, auto MemberFunction, double defaultValue>
double getValueOrDefault(NE const * ne) {
   if (ne) {
      auto const value = std::invoke(MemberFunction, ne);
      return value.value_or(defaultValue);
   }
   return defaultValue;
}

namespace {
   /**
    * \brief This class is used to assist the creation and ordering of Instructions.
    *
    *        For each stage (RecipeAddition::Stage) of the Recipe, it's easiest to generate instructions by type -- eg
    *        all the Hop additions to the Mash, then all the Misc additions to the Mash etc.  However, we want end up
    *        with the instructions in time order for the stage -- eg first Misc addition might be between second and
    *        third Hop additions.  So what we do is generate PreInstructions (which, unlike Instruction, don't have the
    *        EnumeratedBase::sequenceNumber field), then sort them by time (within the stage), then use these
    *        sorted PreInstructions to generate a correctly-ordered list of Instructions for the Recipe stage.
    *
    *        TBD: Maybe we could just generate Instructions directly and then sort them.
    */
   struct PreInstruction {
      RecipeAddition::Stage stage        ; // Not part of Instruction, but used for sorting
      std::optional<int>    step         ; // Not part of Instruction, but used for sorting
      double                interval_mins; // Instruction::interval_mins
      QString               name         ; // Instruction::name
      QString               directions   ; // Instruction::directions

      PreInstruction(RecipeAddition::Stage const   stage,
                     std::optional<int>    const   step,
                     double                const   interval_mins,
                     QString               const & name,
                     QString               const & directions) :
         stage        {stage        },
         step         {step         },
         interval_mins{interval_mins},
         name         {name         },
         directions   {directions   } {
         return;
      }
      /**
       * Since we will, amongst other things, be storing PreInstruction in a QVector, it needs to be
       * default-constructable.  We don't however inherently care about what the default values are because we will
       * never rely on them.
       */
      PreInstruction() : PreInstruction(RecipeAddition::Stage::Packaging, std::nullopt, 0.0, "", "") { return; }
      ~PreInstruction() = default;

      //
      // For sorting, we only care about stage, time and step.  It suits us that the standard behaviour of <=> for
      // std::optional<int>, gives std::nullopt as lower than all other possible values.
      //

      auto operator<=>(PreInstruction const & other) const {
         // We need to invert the natural ordering of interval_mins because it is "time remaining" rather than "time
         // elapsed".  The tie needs references to lvalues, so we can't do this "in place" in its constructor.
         auto const thisInvertInterval_mins = -this->interval_mins;
         auto const otherInvertInterval_mins = -other.interval_mins;
         return std::tie(this->stage, this->step, thisInvertInterval_mins) <=>
                std::tie(other.stage, other.step, otherInvertInterval_mins);
      }

      bool operator==(PreInstruction const & other) const {
         // For equality, we don't have to worry about the inversion of interval_mins.
         return std::tie(this->stage, this->step, this->interval_mins) ==
                std::tie(other.stage, other.step, other.interval_mins);
      }

      /**
       * @brief Generate an Instruction from a PreInstruction
       * @return
       */
      std::shared_ptr<Instruction> toInstruction() const {
         auto instruction = std::make_shared<Instruction>();
         instruction->setName(this->name);
         instruction->setDirections(this->directions);
         instruction->setInterval_mins(this->interval_mins);
         return instruction;
      }
   };

   /**
    * \brief Convenience function for logging
    */
   template<class S>
   S & operator<<(S & stream, PreInstruction const & preInstruction) {
      stream <<
         "PreInstruction" << preInstruction.name << "@" << preInstruction.stage << ":" << preInstruction.step << ":" <<
         preInstruction.interval_mins;
      return stream;
   }
}

//
// These specialisations are above the impl class because they need to be defined before they are used in this file,
// otherwise we'll get a "specialization after instantiation" error on GCC.
//
// After we modified a property via a templated member function of Recipe, we need to tell the object store to
// update the database.  These template specialisations map from property type to property name.
//
template<> BtStringConst const & Recipe::propertyNameFor<Boil                     >() { return PropertyNames::Recipe::boilId              ; }
template<> BtStringConst const & Recipe::propertyNameFor<Equipment                >() { return PropertyNames::Recipe::equipmentId         ; }
template<> BtStringConst const & Recipe::propertyNameFor<Fermentation             >() { return PropertyNames::Recipe::fermentationId      ; }
template<> BtStringConst const & Recipe::propertyNameFor<Mash                     >() { return PropertyNames::Recipe::mashId              ; }
template<> BtStringConst const & Recipe::propertyNameFor<Style                    >() { return PropertyNames::Recipe::styleId             ; }
// NB it is fermentableAdditions not fermentableAdditionIds that we want to use here, etc
template<> BtStringConst const & Recipe::propertyNameFor<RecipeAdditionFermentable>() { return PropertyNames::Recipe::fermentableAdditions; }
template<> BtStringConst const & Recipe::propertyNameFor<RecipeAdditionHop        >() { return PropertyNames::Recipe::hopAdditions        ; }
template<> BtStringConst const & Recipe::propertyNameFor<RecipeAdditionMisc       >() { return PropertyNames::Recipe::miscAdditions       ; }
template<> BtStringConst const & Recipe::propertyNameFor<RecipeAdditionYeast      >() { return PropertyNames::Recipe::yeastAdditions      ; }

// This private implementation class holds all private non-virtual members of Recipe
class Recipe::impl {
public:

   /**
    * Constructors
    */
   explicit impl(Recipe & self) :
      // NB: Other member variables default initializers are with their declarations
      m_self                 {self} {
      return;
   }

   impl(Recipe & self, [[maybe_unused]] NamedParameterBundle const & namedParameterBundle) :
      // For the moment at least, we don't need any info from namedParameterBundle in this constuctor.
      // Eg see comments in model/OwnedSet.h for more info on why owned sets do not need only minimal construction.
      impl(self) {
      return;
   }

   impl(Recipe & self, Recipe const & other) :
      m_self                 {self},
      m_ABV_pct              {other.pimpl->m_ABV_pct              },
      m_color_mcu            {other.pimpl->m_color_mcu            },
      m_boilGrav             {other.pimpl->m_boilGrav             },
      m_endOfBoilGravity_sg  {other.pimpl->m_endOfBoilGravity_sg  },
      m_IBU                  {other.pimpl->m_IBU                  },
      m_ibuFormula           {other.pimpl->m_ibuFormula           },
      m_ibus                 {other.pimpl->m_ibus                 },
      m_ibuRangeProblems     {other.pimpl->m_ibuRangeProblems     },
      m_wortFromMash_l       {other.pimpl->m_wortFromMash_l       },
      m_calculatedPreBoilVolume_l{other.pimpl->m_calculatedPreBoilVolume_l},
      m_postBoilVolume_l     {other.pimpl->m_postBoilVolume_l     },
      m_finalVolume_l        {other.pimpl->m_finalVolume_l        },
      m_packagedVolume_l     {other.pimpl->m_packagedVolume_l     },
      m_finalVolumeNoLosses_l{other.pimpl->m_finalVolumeNoLosses_l},
      m_kettleHopAbsorption_l{other.pimpl->m_kettleHopAbsorption_l},
      m_caloriesPerLiter     {other.pimpl->m_caloriesPerLiter     },
      m_grainsInMash_kg      {other.pimpl->m_grainsInMash_kg      },
      m_grains_kg            {other.pimpl->m_grains_kg            },
      m_totalFermentables_kg {other.pimpl->m_totalFermentables_kg },
      m_og_fermentable       {other.pimpl->m_og_fermentable       },
      m_fg_fermentable       {other.pimpl->m_fg_fermentable       } {
      return;
   }

   /**
    * Destructor
    */
   ~impl() = default;

   template<typename T>
   T getCalculated(T & memberVariable) {
      if (this->m_self.m_uninitializedCalcs) {
         this->m_self.recalcAll();
      }
      return memberVariable;
   }

   /**
    * \brief Called from Recipe::hardDeleteOrphanedEntities
    */
   template<class NE> void hardDeleteOrphanedStepOwner() {
      auto stepOwner = this->m_self.get<NE>();
      if (stepOwner && stepOwner->name() == "") {
         qDebug() <<
            Q_FUNC_INFO << "Checking whether our unnamed" << NE::staticMetaObject.className() << "is used elsewhere";
         auto recipesUsingThisStepOwner = ObjectStoreWrapper::findAllMatching<Recipe>(
            [stepOwner](Recipe const * rec) {
               return rec->uses(*stepOwner);
            }
         );
         if (1 == recipesUsingThisStepOwner.size()) {
            qDebug() <<
               Q_FUNC_INFO << "Deleting unnamed" << NE::staticMetaObject.className() << "# " << stepOwner->key() <<
               " used only by Recipe #" << this->m_self.key();
            Q_ASSERT(recipesUsingThisStepOwner.at(0)->key() == this->m_self.key());
            ObjectStoreWrapper::hardDelete<NE>(*stepOwner);
         }
      }

      return;
   }

   /**
    * \brief Called to set Mash, Boil, Fermentation, Style, Equipment, Water, etc.
    *
    * \param val   the Mash/Boil/Fermentation/Style/Equipment to set
    * \param idVar reference to the Recipe member variable storing the ID of Mash/Boil/Fermentation/Style/Equipment
    * \param property
    *
    * \tparam OtherIdGetters  A list of pointers to getter functions for other member variables that store IDs of \c NE
    *                         objects.
    */
   template<class NE, BtStringConst const & property, auto... OtherIdGetters>
   void set(std::shared_ptr<NE> val, int & idVar) {
      if (!ObjectStoreWrapper::setRelational<NE, Recipe, OtherIdGetters...>(this->m_self, val, idVar) || idVar < 0) {
         return;
      }

      qDebug() << Q_FUNC_INFO << "Setting" << property << "to" << idVar;
      this->m_self.propagatePropertyChange(property);

      this->m_self.connect(val.get(), &NamedEntity::changed, &this->m_self, &Recipe::acceptChangeToContainedObject);
      emit this->m_self.changed(this->m_self.metaProperty(*property), QVariant::fromValue<NE *>(val.get()));

      this->m_self.recalcAll();
      // Eg a new mash or new equipment means the mash might need adjusting (if it is set to adjust automatically)
      this->m_self.scheduleMashAutoAdjust();
      // Similarly, a new mash or new water profile means the water agents might need adjusting
      this->m_self.scheduleWaterAutoAdjust();
      return;
   }

   /**
    * Convenience function to get the length of each recipe stage.  No general case, only specialisations, which have to
    * be defined below outside the impl class.
    *
    * @tparam stage
    * @return
    */
   template<RecipeAddition::Stage stage> double stageLength_mins() const;

   /**
    * @brief Generate the (pre-)instructions for the Mash itself, ie water additions, temperature changes etc
    *
    * @param totalWaterAdded_l IN
    * @param preInstructions OUT
    * @return
    */
   void instructionsForMash(double & totalWaterAdded_l,
                            QVector<PreInstruction> & preInstructions) const {
      auto const mash = this->m_self.mash();
      if (!mash) {
         // We shouldn't actually be called if there is no mash...
         return;
      }
      //
      // NB: Souring steps are not included in the mash's total time (see Mash::totalTime_mins), as they typically take
      //     a day or more, so we don't count them in the time remaining either.
      //
      double timeRemaining = mash->totalTime_mins();

      for (auto const & step : mash->mashSteps()) {
         QStringList sentences;
         if (step->isInfusion()) {
            sentences << tr("Add %1 water at %2 to mash to bring it to %3.")
                  .arg(Measurement::displayAmount(Measurement::Amount{step->amount_l(), Measurement::Units::liters}, 1))
                  .arg(Measurement::displayAmount(Measurement::Amount{step->infuseTemp_c().value_or(step->startTemp_c()), Measurement::Units::celsius}, 1))
                  .arg(Measurement::displayAmount(Measurement::Amount{step->startTemp_c(), Measurement::Units::celsius}, 1));
            totalWaterAdded_l += step->amount_l();
         } else if (step->isTemperature()) {
            sentences << tr("Heat mash to %1.").arg(
               Measurement::displayAmount(Measurement::Amount{step->startTemp_c(), Measurement::Units::celsius}, 1)
            );
         } else if (step->isDecoction()) {
            sentences << tr("Bring %1 of the mash to a boil and return to the mash tun to bring it to %2.")
                  .arg(Measurement::displayAmount(Measurement::Amount{step->amount_l(),
                                                                      Measurement::Units::liters}, 1))
                  .arg(Measurement::displayAmount(Measurement::Amount{step->startTemp_c(),
                                                                      Measurement::Units::celsius}, 1));
         } else if (step->isSouring()) {
            //
            // If the souring culture is in the recipe, as a yeast addition to this mash step, we name it
            //
            QStringList cultures;
            for (auto const & yeastAddition : this->m_self.yeastAdditions()) {
               if (yeastAddition->stage() == RecipeAddition::Stage::Mash &&
                   yeastAddition->step() == step->sequenceNumber()) {
                  if (auto const yeast = yeastAddition->yeast(); yeast) {
                     cultures << tr("%1 of %2").arg(yeast->displayAmount(yeastAddition->amount()), yeast->name());
                  }
               }
            }
            QString const culture = cultures.isEmpty() ? tr("the souring culture") : cultures.join(tr(" and "));
            QString const temperature =
               Measurement::displayAmount(Measurement::Amount{step->startTemp_c(), Measurement::Units::celsius}, 1);
            if (step->isWortSouring()) {
               //
               // Kettle souring.  Many brewers first boil the wort briefly (or at least bring it to pasteurisation
               // temperature) to kill off whatever came in on the grain, but practice varies, so we just mention it.
               //
               sentences << tr("Cool the wort to %1 (after a short boil if you are pasteurising it first) and pitch "
                               "%2.").arg(temperature, culture);
            } else {
               sentences << tr("Bring the mash to %1 and pitch %2.").arg(temperature, culture);
            }
         }

         if (step->isSouring()) {
            if (auto const startAcidity_pH = step->startAcidity_pH(); startAcidity_pH) {
               sentences << tr("The pH at the start should be about %1.").arg(*startAcidity_pH, 0, 'f', 1);
            }
         }
         QString const holdTime = Measurement::displayAmount(
            Measurement::Amount{step->stepTime_mins(), Measurement::Units::minutes}, 0
         );
         if (auto const endAcidity_pH = step->endAcidity_pH(); step->isSouring() && endAcidity_pH) {
            // For a souring step, the pH is what really matters; the time is just a guide
            sentences << tr("Hold for about %1, or until the pH reaches %2.").arg(holdTime)
                                                                             .arg(*endAcidity_pH, 0, 'f', 1);
         } else {
            sentences << tr("Hold for %1.").arg(holdTime);
         }

         preInstructions.push_back(
            PreInstruction(RecipeAddition::Stage::Mash,
                           step->sequenceNumber(),
                           timeRemaining,
                           QString("%1 - %2").arg(MashStep::typeDisplayNames[step->type()]).arg(step->name()),
                           sentences.join(" "))
         );
         if (!step->isSouring()) {
            timeRemaining -= step->stepTime_mins();
         }
      }
      return;
   }

   template<typename AdditionType, RecipeAddition::Stage stage>
   void instructionsForRecipeAddition(AdditionType const & addition, QVector<PreInstruction> & preInstructions) const {
      if (addition->stage() == stage) {
         std::optional<int> const step = addition->step();
         std::optional<double> stepLength_mins = std::nullopt;
         if (step) {
            // stepTime_mins() will return either double or std::optional<double> depending on whether it's a required
            // field for that step type (eg yes for Mash, no for Boil).
            //
            // TBD: We could probably do some sort of templating here to avoid this clunky if/else
            if constexpr (RecipeAddition::Stage::Mash == stage) {
               if (auto const mash = this->m_self.mash();
                   mash && *step <= static_cast<int>(mash->numSteps())) {
                  stepLength_mins = mash->stepAt(*step)->stepTime_mins();
               }
            } else if constexpr (RecipeAddition::Stage::Boil == stage) {
               if (auto const boil = this->m_self.boil();
                   boil && *step <= static_cast<int>(boil->numSteps())) {
                  stepLength_mins = boil->stepAt(*step)->stepTime_mins();
               }
            } else if constexpr (RecipeAddition::Stage::Fermentation == stage) {
               if (auto const fermentation = this->m_self.fermentation();
                   fermentation && *step <= static_cast<int>(fermentation->numSteps())) {
                  stepLength_mins = fermentation->stepAt(*step)->stepTime_mins();
               }
            } else if constexpr (RecipeAddition::Stage::Packaging == stage) {
               // We don't yet fully support packaging
               stepLength_mins = std::nullopt;
            }
         } else {
            // If step is not specified, we use the whole stage length instead
            stepLength_mins = this->stageLength_mins<stage>();
         }

         double additionDuration_mins{0.0};
         if (addition->duration_mins()) {
            // If we have a duration, this will take precedence over the calculated one
            additionDuration_mins = *addition->duration_mins();
         } else if constexpr (RecipeAddition::Stage::Boil == stage) {
            //
            // For the boil, addAtTime_mins is measured back from the end of the addition's step, and an addition with a
            // step but no time is made at the start of that step.  For additions before or during the boil proper,
            // what we want to show is how long the addition spends in the boil; for post-boil additions (eg whirlpool),
            // it's how long the addition steeps in its step.  See https://github.com/Brewtarget/brewtarget/issues/1168
            //
            auto const timing = this->m_self.boilAdditionTiming(*addition);
            additionDuration_mins = timing.postBoil ? timing.untilEndOfStep_mins.value_or(0.0) :
                                                      timing.boilProper_mins;
         } else {
            // If addAtTime_mins is not set, we assume addition happens at the start of the stage
            additionDuration_mins =
               this->stageLength_mins<stage>() - addition->addAfterStart_mins(stepLength_mins).value_or(0.0);
            //
            // We don't (yet) know the length of the fermentation or packaging stages (stageLength_mins returns 0 for
            // them), so, eg, a dry hop addition 4 days into fermentation with no duration would otherwise come out as
            // lasting -4 days.  Apart from being meaningless in the instructions, a negative duration is not valid in a
            // dotBeer (or BeerJSON) file.
            //
            additionDuration_mins = std::max(0.0, additionDuration_mins);
         }
         //
         // When the duration is 0 -- either because we're adding something at the end of the stage or because we
         // don't have a length for the stage, we want to show "at end of [stage name]" rather than "for 0 minutes",
         // hence the extra layer of indirection below in string construction.
         //
         // We take advantage of compile-time string literal concatenation to make things a bit more readable in the
         // source code.
         //
         QString str;
         switch (stage) {
            case RecipeAddition::Stage::Mash:
               str = tr("Put %1 %2 into mash" "%3.");
               break;
            case RecipeAddition::Stage::Boil:
               if constexpr (std::same_as<AdditionType, RecipeAdditionHop>) {
                  auto const boil = this->m_self.boil();
                  if (addition->isFirstWort(boil.get())) {
                     str = tr("Put %1 %2 into first wort" "%3.");
                  } else if (addition->isAroma(boil.get())) {
                     str = tr("Steep %1 %2 in wort" "%3.");
                  } else {
                     str = tr("Put %1 %2 into boil" "%3.");
                  }
               } else {
                  str = tr("Put %1 %2 into boil" "%3.");
               }
               break;
            case RecipeAddition::Stage::Fermentation:
               if constexpr (std::same_as<AdditionType, RecipeAdditionHop>) {
                  str = tr("Put %1 %2 into fermentor" "%3.");
               } else {
                  if (step == 1) {
                     str = tr("Put %1 %2 into primary" "%3.");
                  } else {
                     str = tr("Put %1 %2 into secondary" "%3.");
                  }
               }
               break;
            case RecipeAddition::Stage::Packaging:
               str = tr("Use %1 %2 at bottling" "%3.");
               break;
            // NB: No default case as we want compiler to warn us if we missed a value above
         }
         QString const durationString{
            qFuzzyIsNull(additionDuration_mins) ?
               tr(" at end of %1").arg(RecipeAddition::stageDisplayNames[stage]) :
               tr(" for %1").arg(
                  Measurement::displayAmount(Measurement::Amount{additionDuration_mins,
                                                                 Measurement::Units::minutes}, 0)
               )
         };

         str = str.arg(Measurement::displayAmount(addition->amount(), 1))
                  .arg(addition->ingredientRaw()->name())
                  .arg(durationString);

         //
         // A boil addition without a step is treated as being in the boil proper (see Recipe::boilAdditionTiming), so,
         // for sorting, we put it in the (last) boil proper step.  Otherwise, because std::nullopt sorts before all
         // other step values, it would come before "Start boil".
         //
         std::optional<int> sortStep = step;
         if constexpr (RecipeAddition::Stage::Boil == stage) {
            if (!sortStep) {
               if (auto const boil = this->m_self.boil(); boil) {
                  sortStep = boil->boilProperSteps().second;
               }
            }
         }

         preInstructions.push_back(
            PreInstruction(addition->stage(),
                           sortStep,
                           additionDuration_mins,
                           // localisedName() gives tr("Hop"), tr("Misc"), etc
                           tr("%1 addition").arg(addition->ingredientRaw()->localisedName()),
                           str)
         );
      }
      return;
   }

   /**
    * @brief Generate the (pre-)instructions for Hop additions for the given Recipe stage.
    *
    * @param preInstructions OUT
    */
   template<RecipeAddition::Stage stage>
   void instructionsForHopAdditions(QVector<PreInstruction> & preInstructions) const {
      //
      // Recipe additions have two time fields: addAtTime_mins and duration_mins.  The latter is often unset, signifying
      // that the addition remains for the duration (eg until the end of the boil).  Per the comments in
      // \c RecipeAddition.h, for additions to the boil, addAtTime_mins is measured backwards from the end of the
      // boil -- ie "time before the end of the boil" etc.  We express this in the instructions as "Add Hop X for Y
      // minutes".
      //

      // TBD: What about hopAddition->addAtTime_mins()?
      for (auto const & hopAddition : m_self.hopAdditions()) {
         this->instructionsForRecipeAddition<decltype(hopAddition), stage>(hopAddition, preInstructions);
      }
      return;
   }

   /**
    * @brief Generate the (pre-)instructions for Misc additions for the given Recipe stage.
    *
    *        On the template parameters, it's simpler to have an int than std::optional<int>, so we use 0 to represent
    *        std::nullopt.
    *
    * @param preInstructions OUT
    */
   template<RecipeAddition::Stage stage>
   void instructionsForMiscAdditions(QVector<PreInstruction> & preInstructions) const {
      for (auto const & miscAddition : m_self.miscAdditions()) {
         this->instructionsForRecipeAddition<decltype(miscAddition), stage>(miscAddition, preInstructions);
      }
      return;
   }

   /**
    * @brief
    * @param timeRemaining IN
    * @param preInstructions OUT
    */
   void instructionsForBoilFermentables(double const timeRemaining,
                                        QVector<PreInstruction> & preInstructions) const {
      bool foundBoilFermentables = false;
      QString str = tr("Boil or steep ");
      for (auto const & fermentableAddition : m_self.fermentableAdditions()) {
         if (fermentableAddition->stage() != RecipeAddition::Stage::Boil ||
            fermentableAddition->addAfterBoil() || fermentableAddition->fermentable()->isExtract()) {
            continue;
         }

         foundBoilFermentables = true;
         str += QString("%1 %2, ")
               .arg(Measurement::displayAmount(fermentableAddition->amount(), 1))
               .arg(fermentableAddition->name());
      }
      str += ".";

      // Unlike Hops and Miscs, we don't call out the individual Fermentables in the instructions
      if (foundBoilFermentables) {
         preInstructions.push_back(
            PreInstruction(RecipeAddition::Stage::Boil,
                           std::nullopt,
                           timeRemaining,
                           tr("Boil/steep fermentables"),
                           str)
         );
      }
      return;
   }

   void instructionsForExtracts(double const timeRemaining,
                                QVector<PreInstruction> & preInstructions) const {
      bool foundExtracts = false;
      QString str = tr("Raise water to boil and then remove from heat. Stir in  ");
      for (auto const & fermentableAddition : m_self.fermentableAdditions()) {
         if (fermentableAddition->fermentable()->isExtract()) {
            foundExtracts = true;
            str += QString("%1 %2, ")
                  .arg(Measurement::displayAmount(fermentableAddition->amount(), 1))
                  .arg(fermentableAddition->fermentable()->name());
         }
      }
      if (foundExtracts) {
         str += ".";
         preInstructions.push_back(
            PreInstruction(RecipeAddition::Stage::Boil,
                           std::nullopt,
                           timeRemaining,
                           tr("Add Extracts to water"),
                           str)
         );
      }

      return;
   }

   /**
    * \brief This does the logic for \c nonOptBoil, \c nonOptFermentation, etc
    *
    * \param itemId IN/OUT
    */
   template<class T>
   std::shared_ptr<T> nonOptionalItem(int & itemId) {
      if (itemId < 0) {
         //
         // Mashes (and, in principle, Boils and Fermentations) have a freestanding existence and can be shared between
         // Recipes, so it's helpful to give a newly-created one a name.  (The user can change it in the editor.)
         //
         std::shared_ptr<T> item{
            std::make_shared<T>(Recipe::tr("%1 for %2").arg(T::localisedName(), this->m_self.name()))
         };
         BtStringConst const & propertyName = Recipe::propertyNameFor<T>();
         this->m_self.setAndNotify(propertyName, itemId, ObjectStoreWrapper::insert(item));
         //
         // As in set() above, we need to know when the new item changes (eg so that changes to a Boil's steps update
         // our volumes, gravities and IBUs).  Otherwise, we would only find out after the Recipe was next loaded from
         // the DB (see Recipe::connectSignals).
         //
         this->m_self.connect(item.get(), &NamedEntity::changed, &this->m_self, &Recipe::acceptChangeToContainedObject);
         //
         // A Boil or Fermentation with no steps isn't much use (and isn't valid in dotBeer or BeerJSON), so, as in
         // MainWindow when creating a new Recipe, we give a newly-created one a minimal profile.  (This needs to happen
         // after we've linked it to the Recipe, as Boil::ensureStandardProfile uses the Recipe's Mash and
         // Fermentation to choose start and end temperatures.)
         //
         if constexpr (std::same_as<T, Boil>) {
            item->ensureStandardProfile();
         } else if constexpr (std::same_as<T, Fermentation>) {
            item->add(std::make_shared<FermentationStep>(
               Recipe::tr("Primary fermentation for %1").arg(this->m_self.name())
            ));
         }
      }
      return ObjectStoreWrapper::getById<T>(itemId);
   }

   /**
    * \brief Returns the boil size in liters, or the supplied value if there is either no boil or no boil size set on
    *        the boil.
    */
   double boilSizeInLitersOr(double const defaultValue) const {
      auto const boil = this->m_self.boil();
      if (!boil) {
         return defaultValue;
      }
      return boil->preBoilSize_l().value_or(defaultValue);
   }

   // Adds instructions to the recipe.
   void instructionsForPostBoilFermentables(QVector<PreInstruction> & preInstructions) const {
      bool foundPostBoilFermentables = false;

      QString str = tr("Add ");
      for (auto const & fermentableAddition : this->m_self.fermentableAdditions()) {
         if (!fermentableAddition->addAfterBoil()) {
            continue;
         }

         foundPostBoilFermentables = true;
         str += QString("%1 %2, ")
               .arg(Measurement::displayAmount(fermentableAddition->amount(), 1))
               .arg(fermentableAddition->fermentable()->name());
      }

      if (foundPostBoilFermentables) {
         str += tr("to the boil at knockout.");
         //
         // Knockout is the end of the boil proper, so we use the same step and time as the "Flameout" instruction in
         // Recipe::generateInstructions.  (If we used std::nullopt for the step, this instruction would get sorted
         // before all the other boil instructions.)  If there's no boil, there are no boil steps to sort among.
         //
         auto const boil = this->m_self.boil();
         std::optional<int> const knockoutStep =
            boil ? std::optional<int>{boil->boilProperSteps().second} : std::nullopt;
         preInstructions.push_back(
            PreInstruction(RecipeAddition::Stage::Boil,
                           knockoutStep,
                           0.0,
                           tr("Knockout additions"),
                           str)
         );
      }

      return;
   }

   void instructionsForPostBoil(QVector<PreInstruction> & preInstructions) const {
      auto const equipment = this->m_self.equipment();
      if (!equipment) {
         return;
      }

      auto const boil = this->m_self.boil();
      if (!boil) {
         return;
      }

      //
      // Use the volumes we already calculated, rather than work them out again here.  (We used to do the latter, but
      // without allowing for the volume of any extract or sugar, so we'd give different figures from the recipe tab.)
      //
      QString str = tr("At the end of the boil, you should have %1 wort, with a gravity of %2.").arg(
         Measurement::displayAmount(Measurement::Amount{this->m_self.postBoilVolume_l(), Measurement::Units::liters}, 1),
         Measurement::displayAmount(Measurement::Amount{this->m_self.endOfBoilGravity_sg(),
                                                        Measurement::Units::specificGravity}, 3)
      );
      str += tr("\nYou anticipate losing %1 to trub and chiller loss.").arg(
         Measurement::displayAmount(Measurement::Amount{equipment->kettleTrubChillerLoss_l(),
                                                        Measurement::Units::liters}, 1)
      );
      if (double const hopAbsorption_l = this->m_self.kettleHopAbsorption_l(equipment.get()); hopAbsorption_l > 0.0) {
         str += tr("\nYou anticipate losing %1 with the hops.").arg(
            Measurement::displayAmount(Measurement::Amount{hopAbsorption_l, Measurement::Units::liters}, 1)
         );
      }
      double const topUpPreFermentation_l = this->m_self.topUpPreFermentation_l().value_or(0.0);
      if (topUpPreFermentation_l > 0.0) {
         str += tr("\nAdd %1 top up water into primary.").arg(
            Measurement::displayAmount(
               Measurement::Amount{topUpPreFermentation_l, Measurement::Units::liters}, 1
            )
         );
      }
      str += tr("\nThe final volume in the primary is %1.").arg(
         Measurement::displayAmount(Measurement::Amount{this->m_self.finalVolume_l(), Measurement::Units::liters}, 1)
      );
      if (double const laterLosses_l = this->lossesAfterFermenterFill_l();
          laterLosses_l > 0.0) {
         //
         // NB: We give the losses rather than a volume to package, because finalVolume_l is calculated from the mash water,
         // whereas Recipe::packagedVolume_l (shown on the recipe tab) starts from the target batch size, and we don't
         // want to show two different "packaged" figures when the mash water doesn't give the target volumes.
         //
         str += tr("\nAllow for losing about %1 between the fermenter and packaging (what is left in the fermenter, "
                   "including with any dry hops, and in any aging or packaging vessel).").arg(
            Measurement::displayAmount(Measurement::Amount{laterLosses_l, Measurement::Units::liters}, 1)
         );
      }

      preInstructions.push_back(
         PreInstruction(RecipeAddition::Stage::Fermentation,
                        std::nullopt,
                        0.0,
                        tr("Post boil"),
                        str)
      );

      return;
   }

   void instructionsForMashFermentables(QVector<PreInstruction> & preInstructions) const {
      auto const namesAndAmounts{this->m_self.getFermentableAdditionNameAndAmounts()};
      if (namesAndAmounts.empty()) {
         qWarning() << Q_FUNC_INFO << "No fermentables in Mash for" << this->m_self;
         return;
      }
      preInstructions.push_back(
         PreInstruction(RecipeAddition::Stage::Mash,
                        std::nullopt,
                        0.0,
                        tr("Add grains"),
                        tr("Add %1 to the mash tun.").arg(namesAndAmounts.join(", ")))
      );
      return;
   }

   void instructionsForMashWater(QVector<PreInstruction> & preInstructions) const {
      if (!this->m_self.mash()) {
         return;
      }
      QList<QString> const waterToHeat = this->m_self.getInfusionWaterToHeat();
      if (waterToHeat.empty()) {
         qWarning() << Q_FUNC_INFO << "No infusion steps in Mash for" << this->m_self;
         return;
      }
      preInstructions.push_back(
         PreInstruction(RecipeAddition::Stage::Mash,
                        std::nullopt,
                        0.0,
                        tr("Heat water"),
                        tr("Bring %1 for upcoming infusions.").arg(waterToHeat.join(", ")))
      );
      return;
   }

   void instructionsForFirstWortHops(QVector<PreInstruction> & preInstructions) const {
      auto const namesAndAmounts{this->m_self.getHopAdditionNameAndAmounts(true)};
      if (namesAndAmounts.empty()) {
         return;
      }

      preInstructions.push_back(
         PreInstruction(RecipeAddition::Stage::Boil,
                        1, // First wort hops are added at the start of the boil
                        0.0,
                        tr("First wort hopping"),
                        tr("Do first wort hopping with %1.").arg(namesAndAmounts.join(", ")))
      );
      return;
   }

   void instructionsForTopOff(QVector<PreInstruction> & preInstructions) const {
      double const effectiveTopUpPreBoil_l = this->m_self.effectiveTopUpPreBoil_l();
      if (effectiveTopUpPreBoil_l <= 0.0) {
         return;
      }

      double wortInBoil_l = this->m_self.wortFromMash_l();
      if (auto const equipment = this->m_self.equipment(); equipment) {
         wortInBoil_l -= equipment->getLauteringDeadspaceLoss_l();
      }
      // If there wasn't a mash, there's no wort yet (and wortInBoil_l can be negative -- see comment in
      // recalcVolumeEstimates)
      QString str;
      if (wortInBoil_l > 0.0) {
         QString const wort = Measurement::displayAmount(Measurement::Amount{wortInBoil_l, Measurement::Units::liters}, 1);
         if (auto const gravity_sg = this->m_self.gravityBeforePreBoilTopUp_sg(); gravity_sg) {
            str = tr("You should now have %1 wort, with a gravity of %2.").arg(
               wort,
               Measurement::displayAmount(Measurement::Amount{*gravity_sg, Measurement::Units::specificGravity}, 3)
            );
         } else {
            str = tr("You should now have %1 wort.").arg(wort);
         }
      }

      wortInBoil_l += effectiveTopUpPreBoil_l;
      str += tr(" Add %1 water to the kettle, bringing pre-boil volume to %2.")
                  .arg(Measurement::displayAmount(Measurement::Amount{effectiveTopUpPreBoil_l, Measurement::Units::liters}, 1))
                  .arg(Measurement::displayAmount(Measurement::Amount{wortInBoil_l, Measurement::Units::liters}, 1));
      // The figure we just gave does not include any extract or sugar, as that's yet to be added
      if (double const extractVolume_l = this->m_self.postMashAdditionVolume_l(); extractVolume_l > 0.0) {
         str += tr(" (This will be %1 once extract and/or sugar is added.)").arg(
            Measurement::displayAmount(Measurement::Amount{wortInBoil_l + extractVolume_l, Measurement::Units::liters}, 1)
         );
      }

      preInstructions.push_back(
         PreInstruction(RecipeAddition::Stage::Boil,
                        1,
                        0.0,
                        tr("Pre-boil"),
                        str.trimmed())
      );

      return;
   }

   // Batch size without losses.
   /**
    * \brief What happens to the wort between the end of the boil and the fermenter: some of it is left behind (see
    *        \c Recipe::kettleLoss_l) and the rest might get diluted (see \c Recipe::topUpPreFermentation_l).
    *
    *        Everything here is worked out backwards from the target batch size.  This is because we want gravities, color
    *        and so on to be for what the recipe is designed to give, whether or not there's currently the right amount of
    *        water in the mash.
    */
   struct KettleToFermenter {
      //! \brief Wort in the kettle at the end of the boil
      double endOfBoil_l = 0.0;
      //! \brief Wort that gets from the kettle to the fermenter (before any water is added there)
      double transferred_l = 0.0;
      //! \brief The proportion of the wort, and thus of the sugar in it, that gets from the kettle to the fermenter
      double transferredFraction = 1.0;
      //! \brief How many times bigger the volume in the fermenter is after topping up than before.  1.0 means no top-up.
      double dilutionFactor = 1.0;
   };

   KettleToFermenter kettleToFermenter() const {
      double const batchSize_l  = this->m_self.batchSize_l();
      double const kettleLoss_l = this->m_self.kettleLoss_l(); // This is 0 if we have no equipment
      double topUpPreFermentation_l = this->m_self.topUpPreFermentation_l().value_or(0.0);
      if (topUpPreFermentation_l >= batchSize_l) {
         // This would mean nothing comes from the kettle, so it must be a mistake (or the user is half-way through changing
         // things).  There's no sensible answer, so the best we can do is ignore it.
         topUpPreFermentation_l = 0.0;
      }
      KettleToFermenter ret;
      ret.transferred_l = batchSize_l - topUpPreFermentation_l;
      ret.endOfBoil_l   = ret.transferred_l + kettleLoss_l;
      if (ret.transferred_l > 0.0) {
         ret.transferredFraction = ret.transferred_l / ret.endOfBoil_l;
         ret.dilutionFactor      = batchSize_l       / ret.transferred_l;
      }
      return ret;
   }

   /**
    * \brief The batch size we would have if no wort were lost between the kettle and the fermenter (and the extra wort
    *        were diluted as much as the rest).  If there is no top-up water added to the fermenter, this is just the batch
    *        size plus the kettle losses.
    */
   double batchSizeNoLosses_l() const {
      auto const kettleToFermenter = this->kettleToFermenter();
      return kettleToFermenter.endOfBoil_l * kettleToFermenter.dilutionFactor;
   }

   /**
    * \brief How much, of a given amount of sugar that isn't from grain, ends up in the fermenter.  We lose some of what
    *        goes in the kettle, but not what is added directly to the fermenter.
    *
    * \param existing_kg The total amount, including \c addedInFermenter_kg
    * \param addedInFermenter_kg
    */
   double existingSugarsIntoFermenter_kg(double const existing_kg, double const addedInFermenter_kg) const {
      return (existing_kg - addedInFermenter_kg) * this->kettleToFermenter().transferredFraction + addedInFermenter_kg;
   }

   /**
    * \brief The proportion of the grain's potential sugar that gets into the kettle.  It's higher than the brewhouse
    *        efficiency because the latter also allows for the wort that gets left behind in the kettle.
    */
   double grainToKettleEfficiency() const {
      return (this->m_self.brewhouseEfficiency_pct() / 100.0) / this->kettleToFermenter().transferredFraction;
   }

   //============================================== Calculation Functions ==============================================
   /**
    * Calculates: m_grains_kg            = total mass of grains in recipe
    *             m_grainsInMash_kg      = total mass of grains in mash
    *             m_totalFermentables_kg = total mass of all fermentables in recipe
    *
    * What matters for the mash (how much water it needs, how much room it takes up, etc) is everything solid that stays
    * in the grain bed.  So, besides things whose type is "Grain", we count "Other Adjunct".  Different data sources use
    * different types for the same things, so, eg, flaked cereals can be either.  It also includes rice hulls, which don't
    * add any extract, but do absorb water.  Anything where Fermentable::isExistingSugar is true just dissolves or, in the
    * case of fruit, is mostly water already.
    *
    * Emits changed(grains_kg), changed(grainsInMash_kg), changed(totalFermentables_kg). Depends on: --.
    */
   void recalcGrains() {
      double calculatedGrains_kg = 0.0;
      double calculatedGrainsInMash_kg = 0.0;
      double calculatedTotalFermentables_kg = 0.0;

      for (auto const & fermentableAddition : this->m_self.fermentableAdditions()) {
         qDebug() << Q_FUNC_INFO << "fermentableAddition:" << *fermentableAddition;
         if (!fermentableAddition->fermentable()) {
            continue;
         }
         // Note that this also copes with things measured by volume.  (I wouldn't have thought you would want to measure
         // grain by volume, but liquid extract is another matter.)
         double const mass_kg = fermentableAddition->mass_kg();
         calculatedTotalFermentables_kg += mass_kg;
         if (!fermentableAddition->fermentable()->isExistingSugar()) {
            calculatedGrains_kg += mass_kg;
            if (fermentableAddition->stage() == RecipeAddition::Stage::Mash) {
               calculatedGrainsInMash_kg += mass_kg;
            }
         }
      }

      if (!qFuzzyCompare(calculatedGrains_kg, this->m_grains_kg)) {
         qDebug() <<
            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
            "Calculated weight of grains: " << calculatedGrains_kg << ", stored weight: " << this->m_grains_kg;
         this->m_grains_kg = calculatedGrains_kg;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::grains_kg),
                                      this->m_grains_kg);
         }
      }

      if (!qFuzzyCompare(calculatedGrainsInMash_kg, this->m_grainsInMash_kg)) {
         qDebug() <<
            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
            "Calculated weight of grains in mash: " << calculatedGrainsInMash_kg << ", stored weight: " <<
            this->m_grainsInMash_kg;
         this->m_grainsInMash_kg = calculatedGrainsInMash_kg;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::grainsInMash_kg),
                                      this->m_grainsInMash_kg);
         }
      }

      if (!qFuzzyCompare(calculatedTotalFermentables_kg, this->m_totalFermentables_kg)) {
         this->m_totalFermentables_kg = calculatedTotalFermentables_kg;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::totalFermentables_kg),
                                      this->m_totalFermentables_kg);
         }
      }
      return;
   }


   /**
    * Emits changed(wortFromMash_l), changed(calculatedPreBoilVolume_l), changed(finalVolume_l),
    * changed(postBoilVolume_l).
    * Depends on: m_grainsInMash_kg
    */
   void recalcVolumeEstimates() {
      double calculatedWortFromMash_l = 0.0;

      auto equipment = this->m_self.equipment();

      // wortFromMash_l ==========================
      //
      // Extract recipes usually don't have a mash, but can have some grain that gets steeped in the water in the kettle.
      // This grain still absorbs water, so we need to allow for that.  In this case, the figure we calculate here will be
      // negative, because the water is in Recipe::effectiveTopUpPreBoil_l, which gets added on below.
      //
      // If there is grain, but neither a mash nor any water in the kettle, it's probably because the user hasn't yet set up
      // the mash, so there's nothing useful we can calculate.
      //
      auto const mash = this->m_self.mash();
      if (mash || this->m_self.topUpPreBoil_l().value_or(0.0) > 0.0) {
         double const waterAdded_l = mash ? mash->totalMashWater_l() : 0.0;
         double const absorption_lKg{
            equipment ? equipment->grainAbsorption_LKg().value_or(Equipment::default_grainAbsorption_LKg) :
                        PhysicalConstants::grainAbsorption_Lkg
         };

         calculatedWortFromMash_l = (waterAdded_l - absorption_lKg * this->m_grainsInMash_kg);
      }

      // calculatedPreBoilVolume_l =================

      double tmp = 0.0;
      if (equipment) {
         tmp = calculatedWortFromMash_l - equipment->getLauteringDeadspaceLoss_l();
      } else {
         tmp = calculatedWortFromMash_l;
      }

      tmp += this->m_self.effectiveTopUpPreBoil_l();

      // Need to account for extract/sugar volume also.
      tmp += this->m_self.postMashAdditionVolume_l();

      if (tmp <= 0.0) {
         // Give up.
         tmp = this->boilSizeInLitersOr(0.0);
      }

      double const calculatedBoilVolume_l = tmp;

      // postBoilVolume_l ===========================

      auto const boil = this->m_self.boil();
      double const calculatedPostBoilVolume_l {
         (equipment && boil) ? equipment->wortEndOfBoil_l(calculatedBoilVolume_l, boil->boilTime_mins()) :
                     this->m_self.batchSize_l() // Give up.
      };

      // finalVolume_l ==============================

      // NOTE: the following figure is not based on the other volume estimates
      // since we want to show og,fg,ibus,etc. as if the collected wort is correct.
      this->m_finalVolumeNoLosses_l = this->batchSizeNoLosses_l();
      this->m_kettleHopAbsorption_l = this->m_self.kettleHopAbsorption_l();
      double calculatedFinalVolume_l = 0.0;
      if (equipment) {
         calculatedFinalVolume_l =
            calculatedPostBoilVolume_l +
            this->m_self.topUpPreFermentation_l().value_or(0.0) -
            this->m_self.kettleLoss_l();
      } else {
         //
         // Without equipment, we don't know the evaporation or any of the losses, so we just use the post-boil volume
         // (which, in this case, is the batch size -- see above).  NB: We must set calculatedFinalVolume_l rather than
         // m_finalVolume_l here, otherwise the latter just gets overwritten with 0 below.  (We used to do this, with
         // calculatedBoilVolume_l - 4.0, which was "just shooting in the dark".)
         //
         calculatedFinalVolume_l = calculatedPostBoilVolume_l;
      }

      if (!qFuzzyCompare(calculatedWortFromMash_l, this->m_wortFromMash_l)) {
//         qDebug() <<
//            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
//            "Calculated wort from mash: " << calculatedWortFromMash_l << ", stored: " << this->m_wortFromMash_l;
         this->m_wortFromMash_l = calculatedWortFromMash_l;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::wortFromMash_l),
                                      this->m_wortFromMash_l);
         }
      }

      //
      // Note that m_calculatedPreBoilVolume_l is the pre-boil volume we calculate from what comes out of the mash
      // (plus any top-up and extract volume), which is not necessarily the same as the planned pre-boil size
      // (Boil::preBoilSize_l).  (It used to be called m_boilVolume_l.)
      //
      if (!qFuzzyCompare(calculatedBoilVolume_l, this->m_calculatedPreBoilVolume_l)) {
//         qDebug() <<
//            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
//            "Calculated boil volume: " << calculatedBoilVolume_l << ", stored: " <<
//            this->m_calculatedPreBoilVolume_l;
         this->m_calculatedPreBoilVolume_l = calculatedBoilVolume_l;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::calculatedPreBoilVolume_l),
                                      this->m_calculatedPreBoilVolume_l);
         }
      }

      if (!qFuzzyCompare(calculatedFinalVolume_l, this->m_finalVolume_l)) {
//         qDebug() <<
//            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
//            "Calculated final volume: " << calculatedFinalVolume_l << ", stored: " << this->m_finalVolume_l;
         this->m_finalVolume_l = calculatedFinalVolume_l;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::finalVolume_l),
                                      this->m_finalVolume_l);
         }
      }

      if (!qFuzzyCompare(calculatedPostBoilVolume_l, this->m_postBoilVolume_l)) {
         qDebug() <<
            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
            "Calculated post boil volume: " << calculatedPostBoilVolume_l << ", stored: " << this->m_postBoilVolume_l;
         this->m_postBoilVolume_l = calculatedPostBoilVolume_l;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::postBoilVolume_l),
                                      this->m_postBoilVolume_l);
         }
      }

      // packagedVolume_l ===========================
      if (double const calculatedPackagedVolume_l = this->calculatePackagedVolume_l();
          !qFuzzyCompare(calculatedPackagedVolume_l, this->m_packagedVolume_l)) {
         this->m_packagedVolume_l = calculatedPackagedVolume_l;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::packagedVolume_l),
                                      this->m_packagedVolume_l);
         }
      }
      return;
   }

   /**
    * \brief Everything lost between the fermenter being filled and the beer being packaged: what is left behind in the
    *        fermenter, what the dry hops absorb, and the losses in the aging and packaging vessels, if they are used (ie
    *        have a volume).  0 if there is no equipment.
    */
   double lossesAfterFermenterFill_l() const {
      auto const equipment = this->m_self.equipment();
      if (!equipment) {
         return 0.0;
      }
      double losses_l = equipment->fvLoss_l() + this->m_self.dryHopAbsorption_l(equipment.get());
      if (equipment->agingVesselVolume_l() > 0.0) {
         losses_l += equipment->agingVesselLoss_l();
      }
      if (equipment->packagingVesselVolume_l() > 0.0) {
         losses_l += equipment->packagingVesselLoss_l();
      }
      return losses_l;
   }

   /**
    * \brief See comment on \c Recipe::packagedVolume_l
    */
   double calculatePackagedVolume_l() const {
      return std::max(this->m_self.batchSize_l() - this->lossesAfterFermenterFill_l(), 0.0);
   }

   /**
    * \brief We only use \c color_mcu as a starting point to calculate \c color_srm.  However, it is \c color_mcu rather
    *        than \c color_srm that we cache because, if the user changes \c ColorMethods::formula, then it changes how
    *        we derive SRM from MCU.
    *
    *        Emits changed(color_srm). Depends on: \c m_finalVolume_l
    */
   void recalcColor_mcu() {

      //
      // Per https://theamateurbrewer.com/beer-color-the-relationship-between-lovibond-srm-and-ebc/
      //
      //    MCU = (Weight of grain in lbs) * (Color of grain in degrees Lovibond) / (Volume of Batch in Gallons)
      //
      // Since each malt will likely have a different Lovibond value, we calculate each individually and then add them
      // together.
      //
      double const kgPerLiterToPoundsPerGallon =                  // = 8.34540445202
         Measurement::Units::pounds    .fromCanonical(1.0) /        // = 2.20462262185 lb per kg
         Measurement::Units::us_gallons.fromCanonical(1.0);         // = 0.264172052358 gal per L
      double const commonMultiplier = kgPerLiterToPoundsPerGallon / this->m_finalVolumeNoLosses_l;

      double calculatedColor_mcu = 0.0;

      for (auto const & fermentableAddition : this->m_self.fermentableAdditions()) {
         // Color is per unit mass, so, for something measured by volume (eg liquid extract), we need its mass
         calculatedColor_mcu +=
            fermentableAddition->mass_kg() *
            fermentableAddition->fermentable()->color_lovibond() *
            commonMultiplier;
      }

      if (!qFuzzyCompare(this->m_color_mcu, calculatedColor_mcu)) {
         this->m_color_mcu = calculatedColor_mcu;
         if (!this->m_self.m_uninitializedCalcs) {
            //
            // Because client code mostly cares about SRM rather than MCU color measurements, it is color_srm that we
            // emit the signal for.
            //
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::color_srm),
                                      this->m_self.color_srm());
         }
      }

      return;
   }

   /**
    * \brief Map a \c MashStep::Type onto what \c MashFermentability needs to know about it
    */
   static MashFermentability::StepType fermentabilityStepType(MashStep::Type const type) {
      switch (type) {
         case MashStep::Type::Infusion   : return MashFermentability::StepType::Infusion   ;
         case MashStep::Type::Temperature: return MashFermentability::StepType::Temperature;
         case MashStep::Type::Decoction  : return MashFermentability::StepType::Decoction  ;
         case MashStep::Type::FlySparge  : return MashFermentability::StepType::Sparge     ;
         case MashStep::Type::BatchSparge: return MashFermentability::StepType::Sparge     ;
         case MashStep::Type::SouringMash: return MashFermentability::StepType::Other      ;
         case MashStep::Type::SouringWort: return MashFermentability::StepType::Other      ;
         // NB: No default case, so that the compiler will warn us if a new MashStep::Type is added and not handled here
      }
      // Should be unreachable
      return MashFermentability::StepType::Other;
   }

   /**
    * \brief Mass-weighted average diastatic power of everything added to the mash (by weight), for
    *        \c MashFermentability::enzymeLevels.
    *
    *        Things other than grains (sugars, extracts, fruit, etc) have no enzymes, so, if their diastatic power is
    *        not set, we count it as zero.  But if a grain does not have diastatic power set, we have no idea how much
    *        enzyme it brings, so we return \c std::nullopt, which means "assume a typical base malt".
    */
   std::optional<double> mashDiastaticPower_lintner() const {
      double totalMass_kg = 0.0;
      double totalDiastaticPowerTimesMass = 0.0;
      for (auto const & fermentableAddition : this->m_self.fermentableAdditions()) {
         if (fermentableAddition->stage() != RecipeAddition::Stage::Mash) {
            continue;
         }
         auto const fermentable = fermentableAddition->fermentable();
         if (!fermentable) {
            continue;
         }
         std::optional<double> const diastaticPower_lintner = fermentable->diastaticPower_lintner();
         if (!diastaticPower_lintner && fermentable->type() == Fermentable::Type::Grain) {
            qDebug() <<
               Q_FUNC_INFO << "No diastatic power for" << fermentable->name() << "so assuming typical enzyme levels";
            return std::nullopt;
         }
         double const mass_kg = fermentableAddition->mass_kg();
         totalMass_kg += mass_kg;
         totalDiastaticPowerTimesMass += mass_kg * diastaticPower_lintner.value_or(0.0);
      }
      if (totalMass_kg <= 0.0) {
         return std::nullopt;
      }
      return totalDiastaticPowerTimesMass / totalMass_kg;
   }

   /**
    * \brief Overall thickness of the mash (litres of water per kg of grain), for \c MashFermentability::enzymeLevels.
    *
    *        This uses all the water infused into the mash (but not sparge water), less any strike water allowance
    *        (water under a false bottom etc, which isn't mixed with the grain), in the same way as
    *        \c Recipe::mashThicknessForStrikeWater_LKg.  (We don't call that function as it would go via
    *        \c Recipe::grainsInMash_kg, which can trigger a recalculation, and we're in the middle of one.)  In a mash
    *        with several infusions, the mash gets thinner as it goes along, but, for simplicity, we just use the
    *        thickness once all the water is in.
    *
    * \return \c std::nullopt if we can't work it out (eg no water amounts set), which means "assume typical"
    */
   std::optional<double> mashThickness_lKg(Mash const & mash) const {
      if (this->m_grainsInMash_kg <= 0.0) {
         return std::nullopt;
      }
      double const strikeWaterAllowance_l =
         this->m_self.equipment() ? this->m_self.equipment()->strikeWaterAllowance_l() : 0.0;
      double const water_l = mash.totalInfusionAmount_l() - strikeWaterAllowance_l;
      if (water_l <= 0.0) {
         return std::nullopt;
      }
      return water_l / this->m_grainsInMash_kg;
   }

   /**
    * \brief If \c Recipe::fgCalcUsesMash is set, works out what to multiply yeast attenuation by to allow for the mash
    *        profile.  See \c MashFermentability::attenuationMultiplier.
    *
    * \return \c std::nullopt if attenuation should not be adjusted -- eg because \c fgCalcUsesMash is off, there is no
    *         mash, or the mash has no steps that the model can use
    */
   std::optional<double> mashAttenuationMultiplier() const {
      if (!this->m_self.m_fgCalcUsesMash) {
         return std::nullopt;
      }
      auto const mash = this->m_self.mash();
      if (!mash) {
         return std::nullopt;
      }

      std::vector<MashFermentability::Step> steps;
      for (auto const & mashStep : mash->steps()) {
         steps.push_back(MashFermentability::Step{
            .kind          = fermentabilityStepType(mashStep->type()),
            .stepTemp_c    = mashStep->startTemp_c(),
            .endTemp_c     = mashStep->endTemp_c(),
            .stepTime_mins = mashStep->stepTime_mins(),
            .rampTime_mins = mashStep->rampTime_mins()
         });
      }

      std::optional<double> const multiplier = MashFermentability::attenuationMultiplier(
         MashFermentability::buildProfile(steps),
         MashFermentability::enzymeLevels(this->mashDiastaticPower_lintner(), this->mashThickness_lKg(*mash))
      );
      if (!multiplier) {
         qDebug() <<
            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") mash" << mash->name() <<
            "does not give a usable mash profile, so FG not adjusted for it";
      }
      return multiplier;
   }

   /**
    * Emits changed(og), changed(fg).
    * Depends on: if fgCalcUsesMash is set, the mash steps, m_grainsInMash_kg and the diastatic power of the fermentables
    * in the mash
    */
   void recalcOgFg() {

      this->m_og_fermentable = this->m_fg_fermentable = 0.0;

      // The first time through really has to get the m_og and m_fg from the
      // database, not use the initialized values of 1. I (maf) tried putting
      // this in the initialize, but it just hung. So I moved it here, but only
      // if we aren't initialized yet.
      //
      // GSG: This doesn't work, this og and fg are already set to 1.0 so
      // until we load these values from the database on startup, we have
      // to calculate.
      if (this->m_self.m_uninitializedCalcs) {
         this->m_self.m_og = Localization::toDouble(this->m_self, PropertyNames::Recipe::og, Q_FUNC_INFO);
         this->m_self.m_fg = Localization::toDouble(this->m_self, PropertyNames::Recipe::fg, Q_FUNC_INFO);
      }

      // Find out how much sugar we have.
      auto const sugars = this->m_self.sugarTotals();
      double const brewhouseEfficiency = this->m_self.brewhouseEfficiency_pct() / 100.0;

      //
      // OG is the concentration of sugar in the fermenter, so what we need is how much sugar gets into the fermenter:
      //
      //    - For sugar that comes from starch in the mash, brewhouse efficiency already allows for everything that is lost
      //      along the way, including between the kettle and the fermenter.
      //    - Other sugar (from extract etc) in the kettle is not affected by efficiency, but we lose some of it with the
      //      wort that doesn't make it from the kettle to the fermenter.
      //    - Other sugar added in the fermenter is not affected by either.
      //
      // The volume it is dissolved in is then the batch size, including any top-up water.
      //
      // (We used to divide by the batch size plus the kettle losses.  For sugar from starch, this meant that the efficiency
      // here was really the efficiency into the kettle, and so not the same thing as we calculate in the brew log.  For
      // other sugar, it meant that we deducted the kettle losses twice.)
      //
      // Total sugars, including non-fermentable ones
      double const sugar_kg = sugars.sugarsFromStarch_all_kg * brewhouseEfficiency +
                              this->existingSugarsIntoFermenter_kg(sugars.existingSugars_all_kg,
                                                                   sugars.existingSugarsAddedInFermenter_all_kg);
      // The part of sugar_kg that is not fermentable.  (The part of this from mashed ingredients will usually be zero, as
      // Fermentable::fermentableFraction_pct is not normally set for malts.)
      double const nonFermentableSugars_kg =
         sugars.sugarsFromStarch_nonFermentable_kg * brewhouseEfficiency +
         this->existingSugarsIntoFermenter_kg(sugars.existingSugars_nonFermentable_kg,
                                              sugars.existingSugarsAddedInFermenter_nonFermentable_kg);
      double const batchSize_l = this->m_self.batchSize_l();
      double plato = Algorithms::platoFromSugarMassAndWortVolume(sugar_kg, batchSize_l);

      double const calculatedOg = Algorithms::PlatoToSG_20C20C(plato);    // og from all sugars
      double tmp_pnts = (calculatedOg - 1) * 1000.0; // points from all sugars

      // Uncomment for diagnosing problems with calculations
//      qDebug() <<
//         Q_FUNC_INFO << "sugar_kg:" << sugar_kg << ", batchSize_l:" << batchSize_l <<
//         ", plato:" << plato << ", calculatedOg:" << calculatedOg << ", tmp_pnts:" << tmp_pnts;

      double tmp_nonferm_pnts;
      if (nonFermentableSugars_kg != 0.0) {
         double ferm_kg = sugar_kg - nonFermentableSugars_kg;  // Mass of only fermentable sugars
         plato = Algorithms::platoFromSugarMassAndWortVolume(ferm_kg, batchSize_l);   // Plato from fermentable sugars
         this->m_og_fermentable = Algorithms::PlatoToSG_20C20C(plato);    // og from only fermentable sugars
         plato = Algorithms::platoFromSugarMassAndWortVolume(nonFermentableSugars_kg, batchSize_l);   // Plate from non-fermentable sugars
         tmp_nonferm_pnts = ((Algorithms::PlatoToSG_20C20C(plato)) - 1) * 1000.0; // og points from non-fermentable sugars
      } else {
         this->m_og_fermentable = calculatedOg;
         tmp_nonferm_pnts = 0.0;
      }

      // Calculate FG
      // First, get the yeast with the greatest attenuation.  (We ignore any souring culture pitched in the mash or
      // kettle -- see Recipe::fermentingYeastAdditions.)
      double attenuation_pct = 0.0;
      auto const fermentingYeastAdditions = this->m_self.fermentingYeastAdditions();
      for (auto yeastAddition : fermentingYeastAdditions) {
         // For each yeast addition, prefer the attenuation specified for that addition if available, otherwise as the
         // underlying yeast object for a typical value -- which in the worst case can be Yeast::DefaultAttenuation_pct,
         // but is usually the mean of Yeast::attenuationMin_pct() and Yeast::attenuationMax_pct().
         double const valueForThisAddition =
            yeastAddition->attenuation_pct().value_or(yeastAddition->yeast()->attenuationTypical_pct());
         if (valueForThisAddition > attenuation_pct) {
            attenuation_pct = valueForThisAddition;
         }
      }
      // This means we have yeast, but they neglected to provide attenuation percentages.
      if (fermentingYeastAdditions.size() > 0 && attenuation_pct <= 0.0)  {
         attenuation_pct = Yeast::DefaultAttenuation_pct; // Use an average attenuation.
      }

      //
      // Yeast attenuation figures implicitly assume a "typical" wort.  If the user has asked us to (see
      // Recipe::fgCalcUsesMash), adjust for how much more or less fermentable this recipe's mash profile makes the wort
      // than that.  See MashFermentability.h for the details.
      //
      if (attenuation_pct > 0.0) {
         std::optional<double> const multiplier = this->mashAttenuationMultiplier();
         if (multiplier) {
            double const adjusted_pct = MashFermentability::adjustedAttenuation_pct(attenuation_pct, *multiplier);
            qDebug() <<
               Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") yeast attenuation" <<
               attenuation_pct << "% adjusted for mash profile (× " << *multiplier << ") to" << adjusted_pct << "%";
            attenuation_pct = adjusted_pct;
         }
      }

      double calculatedFg;
      if (nonFermentableSugars_kg != 0.0) {
         double tmp_ferm_pnts = (tmp_pnts - tmp_nonferm_pnts) * (1.0 - attenuation_pct / 100.0); // fg points from fermentable sugars
         tmp_pnts = tmp_ferm_pnts + tmp_nonferm_pnts;  // FG points from both fermentable and non-fermentable sugars
         //tmp_pnts *= (1.0 - attenuation_pct/100.0);  // WTF, this completely ignores all the calculations about non-fermentable sugars and just converts everything!
         calculatedFg =  1 + tmp_pnts / 1000.0; // new FG value
         this->m_fg_fermentable =  1 + tmp_ferm_pnts / 1000.0; // FG from fermentables only
      } else {
         tmp_pnts *= (1.0 - attenuation_pct / 100.0);
         calculatedFg =  1 + tmp_pnts / 1000.0;
         this->m_fg_fermentable = calculatedFg;
      }

      // Uncomment for diagnosing problems with calculations
//      qDebug() <<
//         Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
//         "attenuation_pct:" << attenuation_pct << ", m_og_fermentable:" << this->m_og_fermentable <<
//         ", m_fg_fermentable: " << this->m_fg_fermentable;

      if (!qFuzzyCompare(this->m_self.m_og, calculatedOg)) {
         qDebug() <<
            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
            "Calculated OG: " << calculatedOg << ", stored: " << this->m_self.m_og;
         this->m_self.m_og = calculatedOg;
         // NOTE: We don't want to do this on the first load of the recipe.
         // NOTE: We are we recalculating all of these on load? Shouldn't we be
         // reading these values from the database somehow?
         //
         // GSG: Yes we can, but until the code is added to intialize these calculated
         // values from the database, we can calculate them on load. They should be
         // the same as the database values since the database values were set with
         // these functions in the first place.
         if (!this->m_self.m_uninitializedCalcs) {
            this->m_self.propagatePropertyChange(PropertyNames::Recipe::og, false);
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::og    ), this->m_self.m_og);
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::points), (this->m_self.m_og - 1.0) * 1e3);
         }
      }

      if (!qFuzzyCompare(this->m_self.m_fg, calculatedFg)) {
         qDebug() <<
            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
            "Calculated FG: " << calculatedFg << ", stored: " << this->m_self.m_fg;
         this->m_self.m_fg = calculatedFg;
         if (!this->m_self.m_uninitializedCalcs) {
            this->m_self.propagatePropertyChange(PropertyNames::Recipe::fg, false);
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::fg), this->m_self.m_fg);
         }
      }
      return;
   }

   /**
    * Emits changed(ABV_pct). Depends on: m_og, m_fg
    */
   void recalcABV_pct() {
      double const calculatedABV_pct = Algorithms::abvFromOgAndFg(this->m_og_fermentable, this->m_fg_fermentable);
      if (!qFuzzyCompare(calculatedABV_pct, m_ABV_pct)) {
         qDebug() <<
            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
            "Calculated ABV: " << calculatedABV_pct << ", stored: " << this->m_ABV_pct;
         this->m_ABV_pct = calculatedABV_pct;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::ABV_pct), this->m_ABV_pct);
         }
      }
      return;
   }

   /**
    * \brief Which fermentable sugars are in the kettle during the boil proper, and when they get there.  We use this
    *        for the pre-boil gravity (\c recalcBoilGrav) and for the gravity of the wort that each hop addition sees
    *        (\c kettleGravity_sg and \c averageKettleGravity_sg).
    *
    *        Except where otherwise stated, amounts are after applying efficiency to sugars from starch.  Because
    *        brewhouse efficiency refers to how much sugar we get into the fermenter, there is more than that in the
    *        kettle. So we have to add back what will be left behind with the wort that is lost between the two -- see
    *        \c grainToKettleEfficiency.
    */
   struct KettleSugars {
      /**
       * \brief Sugar in the wort from the start of the boil proper -- ie from the mash, plus any boil additions made
       *        before or at the start of the boil proper (including in a pre-boil step).
       */
      double atStartOfBoil_kg = 0.0;

      /**
       * \brief The part of \c atStartOfBoil_kg that is not from grain
       */
      double existingAtStartOfBoil_kg = 0.0;

      /**
       * \brief What the rest of \c atStartOfBoil_kg (ie the part that is from grain) would be if we got all the
       *        potential sugar out of the grain and into the kettle
       */
      double maxFromGrainAtStartOfBoil_kg = 0.0;

      /**
       * \brief The part of \c atStartOfBoil_kg that is in the wort when it comes out of the mash.  This excludes any extract
       *        and sugar with the mash additions because we assume (see \c Recipe::postMashAdditionVolume_l) that these are
       *        added afterwards.
       */
      double fromMash_kg = 0.0;

      struct InBoilAddition {
         double addedBeforeFlameOut_mins;
         double sugar_kg;
      };

      /**
       * \brief Sugar added part-way through the boil proper (eg extract added 15 minutes before flameout), as pairs of
       *        (minutes before flameout, kg).
       */
      std::vector<InBoilAddition> inBoilAdditions = {};

      /**
       * \brief Sugar in the kettle a given number of minutes before flameout.
       */
      double inKettle_kg(double const minutesBeforeFlameout) const {
         double total_kg = this->atStartOfBoil_kg;
         // We don't want to use structured bindings here because both members of the struct are the same type, so, if
         // the order in the struct changed then the compiler wouldn't spot that a bug had been introduced here.
         for (auto const & inBoilAddition : this->inBoilAdditions) {
            if (inBoilAddition.addedBeforeFlameOut_mins >= minutesBeforeFlameout) {
               total_kg += inBoilAddition.sugar_kg;
            }
         }
         return total_kg;
      }
   };

   /**
    * \brief See comment on \c KettleSugars.
    *
    *        Additions made after the end of the boil proper (eg at flameout), during fermentation (eg fruit in
    *        secondary) or at packaging (eg lactose or priming sugar) are not in the wort during the boil, so do not
    *        count here.  See https://github.com/Brewtarget/brewtarget/issues/438.
    */
   KettleSugars kettleSugars() const {
      KettleSugars ret;
      auto const boil = this->m_self.boil();
      double const boilTime_mins = boil ? boil->boilTime_mins() : Boil::default_boilTime_mins;
      double const grainToKettleEfficiency = this->grainToKettleEfficiency();

      for (auto const & fermentableAddition : this->m_self.fermentableAdditions()) {
         auto const stage = fermentableAddition->stage();
         if (stage == RecipeAddition::Stage::Fermentation || stage == RecipeAddition::Stage::Packaging) {
            continue;
         }

         auto const fermentable = fermentableAddition->fermentable();
         bool   const isExistingSugar = fermentable && fermentable->isExistingSugar();
         double const maxSugar_kg = fermentableAddition->equivSucrose_kg();
         double const sugar_kg = maxSugar_kg * (isExistingSugar ? 1.0 : grainToKettleEfficiency);

         if (stage == RecipeAddition::Stage::Boil) {
            auto const timing = this->m_self.boilAdditionTiming(*fermentableAddition);
            if (timing.postBoil) {
               continue;
            }
            //
            // Additions in a pre-boil step, or with no step or time, come out as being in the boil proper for the whole
            // of the boil.  We allow a little tolerance for rounding in the step lengths.
            //
            if (timing.boilProper_mins < boilTime_mins - 0.01) {
               ret.inBoilAdditions.emplace_back(
                  KettleSugars::InBoilAddition{
                     .addedBeforeFlameOut_mins = std::max(0.0, timing.boilProper_mins),
                     .sugar_kg = sugar_kg
                  }
               );
               continue;
            }
         }

         ret.atStartOfBoil_kg += sugar_kg;
         if (isExistingSugar) {
            ret.existingAtStartOfBoil_kg     += sugar_kg;
         } else {
            ret.maxFromGrainAtStartOfBoil_kg += maxSugar_kg;
         }
         if (stage == RecipeAddition::Stage::Mash && fermentable && !fermentable->isExistingSugar()) {
            ret.fromMash_kg += sugar_kg;
         }
      }

      return ret;
   }

   /**
    * \brief See comment on \c Recipe::endOfBoilGravity_sg.
    *
    *        Emits changed(endOfBoilGravity_sg).
    */
   void recalcEndOfBoilGravity_sg() {
      double const calculatedEndOfBoilGravity_sg =
         Algorithms::WortComposition::fromExtractAndVolume(this->kettleSugars().inKettle_kg(0.0),
                                                           this->kettleToFermenter().endOfBoil_l).sg();
      if (!qFuzzyCompare(calculatedEndOfBoilGravity_sg, this->m_endOfBoilGravity_sg)) {
         this->m_endOfBoilGravity_sg = calculatedEndOfBoilGravity_sg;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::endOfBoilGravity_sg),
                                      this->m_endOfBoilGravity_sg);
         }
      }
      return;
   }

   /**
    * Emits changed(boilGrav). Depends on: _postBoilVolume_l, _boilVolume_l
    *
    * NB: This is the \b pre-boil gravity -- eg it's what we put in the brew log as the expected pre-boil gravity.  So it
    *     only counts sugars that are in the wort at the start of the boil proper, and not, eg, extract added 15 minutes
    *     before the end of the boil.  For IBU calculations, we use the gravity of the wort while the hops are in it --
    *     see \c averageKettleGravity_sg.
    */
   void recalcBoilGrav() {
      double const sugar_kg = this->kettleSugars().atStartOfBoil_kg;

      //
      // Pre-boil size is optional (in BeerJSON and dotBeer as well as for us), and there might not be a Boil at all.
      // Per the comment on Boil::preBoilSize_l, we then fall back to the batch size.  (If we used 0 here, as we
      // previously did, the boil gravity would come out at the maximum our conversion allows (about 2.33 SG), which in
      // turn gives near-zero IBUs.)
      //
      double const boilSize_l = this->boilSizeInLitersOr(this->m_self.batchSize_l());
      double const calculatedBoilGrav{
         (boilSize_l <= 0.0) ?
         1.0 :
         Algorithms::PlatoToSG_20C20C(
            Algorithms::platoFromSugarMassAndWortVolume(sugar_kg, boilSize_l)
         )
      };
      if (!qFuzzyCompare(calculatedBoilGrav, this->m_boilGrav)) {
         qDebug() <<
            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
            "Calculated Boil Grav: " << calculatedBoilGrav << ", stored: " << this->m_boilGrav;
         this->m_boilGrav = calculatedBoilGrav;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::boilGrav), this->m_boilGrav);
         }
      }
      return;
   }

   /**
    * \brief The inputs to IBU calculations that are the same for every hop addition in the recipe -- see
    *        \c ibuContext().
    */
   struct IbuContext {
      //! Parameters common to all additions.  The per-addition fields are filled in by \c ibuBreakdown().
      IbuMethods::IbuCalculationParms commonParms;
      double fwhAdjust      = 1.0;
      double mashHopAdjust  = 0.0;
      double hopUtilization = 1.0;
      //! We store this because working it out involves searching for the boil steps, and we need it hundreds of times in
      //! \c averageKettleGravity_sg.
      double boilTime_mins  = 0.0;
      /**
       * \brief For SMPH's alpha-acid solubility limit, for each boil addition, the volume of wort in the kettle when it
       *        is added and the concentration of alpha acids already dissolved in the kettle at that point.  See
       *        \c IbuMethods::smphDissolvedAlphaAcidsBeforeAdditions_ppm.
       */
      struct KettleAddition {
         RecipeAdditionHop const * hopAddition;
         double kettleVolume_l;
         double dissolvedAlphaAcidsBefore_ppm;
      };
      std::vector<KettleAddition> kettleAdditions = {};
      //! What sugar is in the kettle when, for the wort gravity that each hop addition sees
      KettleSugars kettleSugars = {};
   };

   /**
    * \brief How many minutes before flameout a boil addition is made (negative for post-boil additions).  First wort
    *        additions count as being in the boil for the whole of the boil.
    */
   double minutesBeforeFlameout(RecipeAdditionHop const & hopAddition, double const boilTime_mins) const {
      if (hopAddition.isFirstWort(this->m_self.boil().get())) {
         return boilTime_mins;
      }
      auto const timing = this->m_self.boilAdditionTiming(hopAddition);
      return timing.postBoil ? -timing.afterFlameout_mins : timing.boilProper_mins;
   }

   /**
    * \brief Volume of wort in the kettle a given number of minutes before flameout.  If we know the pre-boil volume, we
    *        interpolate linearly between it and the post-boil volume.  (Post-boil, the volume is the post-boil volume.)
    */
   static double kettleVolume_l(IbuMethods::IbuCalculationParms const & commonParms,
                                double const boilTime_mins,
                                double const minutesBeforeFlameout) {
      double const atFlameout_l = commonParms.kettleVolumeAtFlameout_liters.value_or(commonParms.postBoilVolume_liters);
      if (!commonParms.preBoilVolume_liters || minutesBeforeFlameout <= 0.0 || boilTime_mins <= 0.0) {
         return atFlameout_l;
      }
      double const proportionOfBoilRemaining = std::min(1.0, minutesBeforeFlameout / boilTime_mins);
      return atFlameout_l + (*commonParms.preBoilVolume_liters - atFlameout_l) * proportionOfBoilRemaining;
   }

   /**
    * \brief Gravity of the wort in the kettle a given number of minutes before flameout (or at flameout if
    *        \c minutesBeforeFlameout is 0 or less), taking into account both the sugars added up to that point and the
    *        volume of wort at that point (which decreases during the boil due to evaporation).
    *
    *        NB: \c context.commonParms must already have its volume fields set.
    */
   double kettleGravity_sg(IbuContext const & context, double const minutesBeforeFlameout) const {
      double const volume_l = kettleVolume_l(context.commonParms,
                                             context.boilTime_mins,
                                             std::max(0.0, minutesBeforeFlameout));
      if (volume_l <= 0.0) {
         return 1.0;
      }
      return Algorithms::PlatoToSG_20C20C(
         Algorithms::platoFromSugarMassAndWortVolume(
            context.kettleSugars.inKettle_kg(std::max(0.0, minutesBeforeFlameout)), volume_l
         )
      );
   }

   /**
    * \brief Average gravity of the wort over the last \c minutesBeforeFlameout minutes of the boil -- ie the gravity
    *        seen by hops added that many minutes before flameout.  (This is what Tinseth means by "the average gravity
    *        value for the entire boil to account for changes in the wort volume", and it is also what the other
    *        formulae that use \c IbuCalculationParms::wortGravity_sg need.)
    *
    *        For hops added at or after flameout, this is just the gravity at flameout.
    *
    *        The gravity is a smooth function of time (as the wort evaporates) apart from steps when fermentables are
    *        added, so the midpoint rule with steps of (at most) 0.1 minutes is plenty accurate.
    */
   double averageKettleGravity_sg(IbuContext const & context, double const minutesBeforeFlameout) const {
      if (!std::isfinite(minutesBeforeFlameout) || minutesBeforeFlameout <= 0.0) {
         return this->kettleGravity_sg(context, 0.0);
      }
      int    const numSteps = std::max(1, static_cast<int>(std::ceil(minutesBeforeFlameout / 0.1)));
      double const stepSize = minutesBeforeFlameout / numSteps;
      double total = 0.0;
      for (int ii = 0; ii < numSteps; ++ii) {
         total += this->kettleGravity_sg(context, (ii + 0.5) * stepSize);
      }
      return total / numSteps;
   }

   /**
    * \brief Work out the recipe-level inputs to the IBU calculations.  This includes, for formulae that need it, the
    *        Garetz hopping rate factor, which depends on all the hop additions in the recipe.
    */
   IbuContext ibuContext() const {
      IbuContext context;
      context.fwhAdjust     = IbuMethods::getFirstWortHopAdjustment();
      context.mashHopAdjust = IbuMethods::getMashHopAdjustment();

      auto const equipment = this->m_self.equipment();
      context.hopUtilization = getValueOrDefault<Equipment,
                                                 &Equipment::hopUtilization_pct,
                                                 Equipment::default_hopUtilization_pct>(equipment.get()) / 100.0;

      auto const boil = this->m_self.boil();

      //
      // TBD: At the moment, we assume a default boil time if there is no boil on the recipe.  This is almost certainly
      //      wrong.  For the moment, we leave it as a bit of a hack and say "You won't get valid numbers without a boil".
      //      However, in future we should get rid of Boil::default_boilTime_mins and add proper support for no-boil
      //      recipes.
      //
      double const boilTime_mins = boil ? boil->boilTime_mins() : Boil::default_boilTime_mins;
      context.boilTime_mins = boilTime_mins;

      //
      // For hops in the boil proper, the time in hot wort after flameout is the length of the post-boil steps (if known).
      // If we don't know, we leave it unset, and it's up to each IBU formula what to assume.
      //
      auto const profile = boil ? boil->postBoilProfile() : Boil::PostBoil{};

      IbuMethods::IbuCalculationParms & parms = context.commonParms;
      // For Tinseth this needs to be "volume of finished beer in liters", hence m_batchSize_l rather than
      // m_finalVolumeNoLosses_l
      parms.postBoilVolume_liters = this->m_self.m_batchSize_l;
      // The wort gravity depends on how long each hop addition is in the boil, so we can only set it once we have the
      // kettle volumes (below).  It then gets overridden for each boil addition in ibuBreakdown().
      context.kettleSugars = this->kettleSugars();
      parms.timeInBoil_minutes         = boilTime_mins; // But see ibuBreakdown()
      parms.coolTime_minutes           = profile.duration_mins;
      parms.postBoilTemperatureProfile = profile.segments;
      //
      // If water is added to the fermenter, what matters for the hops is the wort before it was diluted.  Without any such
      // water, this is just OG.
      //
      parms.dilutionAfterBoil          = this->kettleToFermenter().dilutionFactor;
      parms.undilutedOg_sg             = 1.0 + (this->m_self.m_og - 1.0) * parms.dilutionAfterBoil;
      if (this->m_postBoilVolume_l > 0.0) {
         parms.kettleVolumeAtFlameout_liters = this->m_postBoilVolume_l;
      }
      // Only SMPH uses this -- see comments in IbuMethods.h
      parms.boilingPoint_c =
         PersistentSettings::value_ck(PersistentSettings::Names::boilingPoint_c,
                                      PhysicalConstants::boilingPointOfWater_c).toDouble();
      if (equipment) {
         parms.kettleInternalDiameter_cm = equipment->kettleInternalDiameter_cm();
         parms.kettleOpeningDiameter_cm  = equipment->kettleOpeningDiameter_cm ();
      }
      if (boil) {
         parms.preBoilVolume_liters = boil->preBoilSize_l();
         //
         // The post-boil pH is the end pH of the last boil step, up to the end of the boil proper, that has one.
         //
         auto const boilSteps = boil->boilSteps();
         int const lastBoilProperStep = boil->boilProperSteps().second; // NB: 1-based
         for (int ii = 0; ii < std::min(lastBoilProperStep, static_cast<int>(boilSteps.size())); ++ii) {
            if (boilSteps[ii]->endAcidity_pH()) {
               parms.postBoilPh = boilSteps[ii]->endAcidity_pH();
            }
         }
      }
      //
      // If none of the boil steps has a pH, but the wort was kettle soured, then we start from the pH at the end of the
      // souring (ie of the last souring wort step that has an end pH).  This is the pre-boil pH, so we estimate the
      // post-boil pH from it the same way SMPH does (see IbuMethods::smphPostBoilPh).  This is a much better estimate
      // than assuming the wort is unsoured, as the pH matters a lot in SMPH -- see comments in IbuMethods.cpp.
      //
      if (!parms.postBoilPh) {
         if (auto const mash = this->m_self.mash(); mash) {
            for (auto const & mashStep : mash->mashSteps()) {
               if (mashStep->isWortSouring() && mashStep->endAcidity_pH()) {
                  parms.postBoilPh = IbuMethods::smphPostBoilPh(*mashStep->endAcidity_pH(),
                                                                boil ? boil->boilTime_mins() : 0.0);
               }
            }
         }
      }
      //
      // For Tinseth (and other methods that use wortGravity_sg) we want "the average gravity value for the entire boil
      // to account for changes in the wort volume".  This is right for first wort and mash hops; for other boil
      // additions, ibuBreakdown() uses the average over the time the hops are actually in the boil.  For formulae that
      // model post-boil isomerization, what matters after flameout is the gravity at flameout.
      //
      parms.wortGravity_sg         = this->averageKettleGravity_sg(context, boilTime_mins);
      parms.flameoutWortGravity_sg = this->kettleGravity_sg       (context, 0.0          );
      qDebug() <<
         Q_FUNC_INFO << "Average boil gravity:" << parms.wortGravity_sg << ", gravity at flameout:" <<
         *parms.flameoutWortGravity_sg;

      // Normally there's only one yeast.  If there's more than one, we'll take the flocculation of the first one.  (A
      // souring culture pitched in the mash or kettle is gone by the time of fermentation, so we ignore it -- see
      // Recipe::fermentingYeastAdditions.)
      for (auto const & yeastAddition : this->m_self.fermentingYeastAdditions()) {
         if (auto const yeast = yeastAddition->yeast()) {
            parms.yeastFlocculation = yeast->flocculation();
            break;
         }
      }

      parms.wortClarity = this->m_self.wortClarity();
      if (auto const fermentation = this->m_self.fermentation()) {
         parms.krausenHandling = fermentation->krausenHandling();
      }

      if (IbuMethods::formula == Ibu::Formula::Smph) {
         std::vector<IbuMethods::KettleAlphaAcidAddition> kettleAlphaAcidAdditions;
         for (auto const & hopAddition : this->m_self.hopAdditions()) {
            if (hopAddition->stage() == RecipeAddition::Stage::Boil && hopAddition->amountIsWeight()) {
               double const minutesBeforeFlameout = this->minutesBeforeFlameout(*hopAddition, boilTime_mins);
               double const volume_l = kettleVolume_l(parms, boilTime_mins, minutesBeforeFlameout);
               kettleAlphaAcidAdditions.push_back({
                  .minutesBeforeFlameout = minutesBeforeFlameout,
                  .alphaAcids_mg         = hopAddition->hop()->alpha_pct() / 100.0 * hopAddition->quantity() * 1.0e6,
                  .kettleVolume_liters   = volume_l
               });
               context.kettleAdditions.push_back({.hopAddition                   = hopAddition.get(),
                                                  .kettleVolume_l                = volume_l,
                                                  .dissolvedAlphaAcidsBefore_ppm = 0.0});
            }
         }
         auto const dissolvedBefore_ppm =
            IbuMethods::smphDissolvedAlphaAcidsBeforeAdditions_ppm(kettleAlphaAcidAdditions, parms);
         for (std::size_t ii = 0; ii < context.kettleAdditions.size(); ++ii) {
            context.kettleAdditions[ii].dissolvedAlphaAcidsBefore_ppm = dissolvedBefore_ppm[ii];
         }
      }

      if (IbuMethods::usesHoppingRateFactor(IbuMethods::formula)) {
         // At this point, parms.hoppingRateFactor is 1.0
         double totalIbus = 0.0;
         for (auto const & hopAddition : this->m_self.hopAdditions()) {
            totalIbus += this->ibuBreakdown(*hopAddition, context).total();
         }
         double const atFlameout_l = parms.kettleVolumeAtFlameout_liters.value_or(parms.postBoilVolume_liters);
         double const concentrationFactor =
            (parms.preBoilVolume_liters && *parms.preBoilVolume_liters > 0.0) ?
            atFlameout_l / *parms.preBoilVolume_liters : 1.0;
         // The total IBUs are for the finished beer, and the "final volume" in the concentration factor for the hopping rate
         // factor has to match.  So we need to include any water added after the boil.
         parms.hoppingRateFactor =
            IbuMethods::garetzHoppingRateFactor(totalIbus, concentrationFactor * parms.dilutionAfterBoil);
         qDebug() <<
            Q_FUNC_INFO << "Total IBUs before hopping rate factor:" << totalIbus << ", concentration factor:" <<
            concentrationFactor << ", hopping rate factor:" << parms.hoppingRateFactor;
      }

      return context;
   }

   /**
    * \brief IBUs from one hop addition, given the recipe-level inputs in \c context.
    * \param rangeProblems If not \c nullptr, any inputs that are outside the range the IBU formula was designed for
    *                      (see \c IbuMethods::checkInputRanges) are appended to this list.
    */
   Ibu::Breakdown ibuBreakdown(RecipeAdditionHop const & hopAddition,
                               IbuContext const & context,
                               QList<IbuMethods::RangeProblem> * rangeProblems = nullptr) const {
      // It's a coding error to ask one recipe about another's hop additions!  Uncomment the log statement here if the
      // assert is firing.
//      qDebug() << Q_FUNC_INFO << this->m_self << " / " << hopAddition << "; hopAddition.recipeId():" << hopAddition.recipeId();
      Q_ASSERT(hopAddition.recipeId() == this->m_self.key());

      auto const hop = hopAddition.hop();

      // .:TBD:.  What to do if hopAddition is measured by volume?
      //
      // Per https://beersmith.com/blog/2016/08/31/using-hop-extracts-for-beer-brewing/, for CO2 Hop Extract, a first
      // approximation would be 1 gram hop = 1 ml of hop extract.
      //
      // The same page suggests that, for Isomerized Hop Extract,
      //    IBU = (extract_vol_ml * alpha_content_pct * 1000) / (volume_beer_liters)
      //
      if (!hopAddition.amountIsWeight()) {
         qCritical() << Q_FUNC_INFO << "Using Hop volume as weight - THIS IS PROBABLY WRONG!";
      }

      IbuMethods::IbuCalculationParms parms = context.commonParms;
      parms.AArating   = hop->alpha_pct() / 100.0;
      parms.hops_grams = hopAddition.quantity() * 1000.0;
      if (hop->beta_pct             ()) { parms.betaAcidRating    = *hop->beta_pct             () / 100.0; }
      if (hop->sixMonthAlphaLoss_pct()) { parms.sixMonthAlphaLoss = *hop->sixMonthAlphaLoss_pct() / 100.0; }
      if (hop->polyphenols_pct      ()) { parms.polyphenolRating  = *hop->polyphenols_pct      () / 100.0; }
      if (hop->form()) {
         switch (*hop->form()) {
            case Hop::Form::Leaf   :
            case Hop::Form::WetLeaf: parms.hopForm = IbuMethods::HopForm::Whole  ; break;
            case Hop::Form::Plug   : parms.hopForm = IbuMethods::HopForm::Plug   ; break;
            case Hop::Form::Pellet : parms.hopForm = IbuMethods::HopForm::Pellet ; break;
            case Hop::Form::Powder : parms.hopForm = IbuMethods::HopForm::Powder ; break;
            case Hop::Form::Extract: parms.hopForm = IbuMethods::HopForm::Extract; break;
         }
      }

      qDebug() <<
         Q_FUNC_INFO << "Hop Utilization =" << context.hopUtilization << ", Hop Addition" << hopAddition <<
         ", stage =" << hopAddition.stage() << ", grams =" << parms.hops_grams << ", AArating = " << parms.AArating;

      Ibu::Breakdown ibus;
      if (hopAddition.stage() == RecipeAddition::Stage::Boil) {
         auto const boil = this->m_self.boil();
         if (!hopAddition.isFirstWort(boil.get())) {
            //
            // Note that we cannot just use hopAddition.addAtTime_mins() here, because that is measured from the end of
            // the addition's step, which is not necessarily the boil proper.  Eg a whirlpool addition 20 minutes before
            // the end of the post-boil step has not spent 20 minutes in the boil!  Similarly, if the addition has a
            // step but no time, it is made at the start of that step.  See
            // https://github.com/Brewtarget/brewtarget/issues/1167
            //
            auto const timing = this->m_self.boilAdditionTiming(hopAddition);
            qDebug() <<
               Q_FUNC_INFO << "Boil addition: postBoil =" << timing.postBoil << ", boilProper_mins =" <<
               timing.boilProper_mins << ", afterFlameout_mins =" << timing.afterFlameout_mins <<
               ", postBoilRemaining_mins =" << timing.postBoilRemaining_mins;
            parms.timeInBoil_minutes = timing.boilProper_mins;
            //
            // The hops see the average gravity of the wort from when they are added until flameout, which depends on
            // evaporation and on when any fermentables are added (eg late extract additions).  For post-boil additions,
            // this is just the gravity at flameout.
            //
            parms.wortGravity_sg = this->averageKettleGravity_sg(context, timing.boilProper_mins);
            if (timing.postBoil) {
               // The hops are only in the hot wort from when they are added until the end of the post-boil steps.
               // (This only matters for formulae, such as mIBU and SMPH, that model post-boil isomerization.  Other
               // formulae give no IBUs for post-boil additions.)  If we don't know how long that is, we leave it unset,
               // and it's up to each IBU formula what to assume.
               parms.postBoilAddition      = true;
               parms.postBoilDelay_minutes = timing.afterFlameout_mins;
               parms.coolTime_minutes      = timing.postBoilRemaining_mins;
            }
         }

         //
         // For SMPH's alpha-acid solubility limit, we need the volume of wort in the kettle when these hops are added,
         // and the concentration of alpha acids already dissolved from earlier additions.
         //
         for (auto const & kettleAddition : context.kettleAdditions) {
            if (kettleAddition.hopAddition == &hopAddition) {
               parms.kettleVolumeAtAddition_liters = kettleAddition.kettleVolume_l;
               parms.kettleDissolvedAlphaAcids_ppm = kettleAddition.dissolvedAlphaAcidsBefore_ppm;
               break;
            }
         }

         ibus = IbuMethods::getIbuBreakdown(parms);
         if (rangeProblems) {
            rangeProblems->append(IbuMethods::checkInputRanges(parms));
         }
         if (hopAddition.isFirstWort(boil.get())) {
            ibus *= context.fwhAdjust;
         }
      } else if ((hopAddition.stage() == RecipeAddition::Stage::Fermentation ||
                  hopAddition.stage() == RecipeAddition::Stage::Packaging) &&
                 IbuMethods::modelsDryHopBitterness(IbuMethods::formula)) {
         // Burch gives dry hops 5% utilization.  Both fermentation and packaging additions are dry hops
         // (RecipeAdditionHop::use()).  Other formulae do not count them.  A whirlpool or hop stand is a post-boil
         // addition, handled above, and stays at 0 for Burch.
         parms.dryHop = true;
         ibus = IbuMethods::getIbuBreakdown(parms);
         if (rangeProblems) {
            rangeProblems->append(IbuMethods::checkInputRanges(parms));
         }
      } else if (hopAddition.stage() == RecipeAddition::Stage::Mash && context.mashHopAdjust > 0.0) {
         ibus = IbuMethods::getIbuBreakdown(parms);
         if (rangeProblems) {
            rangeProblems->append(IbuMethods::checkInputRanges(parms));
         }
         ibus *= context.mashHopAdjust;
      } else {
         qDebug() << Q_FUNC_INFO << "No IBUs from " << hopAddition;
      }

      // Adjust for equipment hop utilization.  (Hop form is handled in IbuMethods.)
      ibus *= context.hopUtilization;

      qDebug() <<
         Q_FUNC_INFO << "IBUs:" << ibus.boil_ibus << "(boil) +" << ibus.postBoil_ibus << "(post-boil) +" <<
         ibus.nonIaa_ibus << "(non-IAA, including dry hop)";
      return ibus;
   }

   void recalcIBU() {
      qDebug() << Q_FUNC_INFO << "Recalculating IBU from" << this->m_IBU;

      double calculatedIbu = 0.0;

      // Bitterness due to hops...
      //
      // Note that, normally, we don't want to take a reference to a smart pointer.  However, in this context, it's safe
      // (because the hop additions aren't going to change while we look at them) and it gets rid of a compiler warning.
      this->m_ibus.clear();
      QList<IbuMethods::RangeProblem> rangeProblems;
      auto const context = this->ibuContext();
      for (auto const & hopAddition : this->m_self.hopAdditions()) {
         double const tmp = this->ibuBreakdown(*hopAddition, context, &rangeProblems).total();
         qDebug() << Q_FUNC_INFO << *hopAddition << "gave IBU" << tmp;
         this->m_ibus.append(tmp);
         calculatedIbu += tmp;
      }
      qDebug() << Q_FUNC_INFO << "Calculated IBU from hops" << calculatedIbu;

      // Some formulae (currently only SMPH) give some IBUs that aren't from any one hop addition
      calculatedIbu += IbuMethods::recipeLevelIbus(this->m_self.m_og, context.commonParms.postBoilPh);

      // Note which formula we used
      this->m_ibuFormula = IbuMethods::formula;

      //
      // NB: We used to add bitterness from pre-hopped extracts here, using the BeerXML IBU_GAL_PER_LB field.  That
      //     field was dropped in BeerJSON, was rarely (if ever) used, and was confusing to enter (since kit makers
      //     give the IBUs of the finished beer, not "IBUs per pound per gallon").  Users with a pre-hopped kit can
      //     instead add a notional hop addition to the recipe that gives the bitterness stated on the kit.
      //

      if (!qFuzzyCompare(calculatedIbu, this->m_IBU)) {
         qDebug() <<
            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
            "Calculated IBU: " << calculatedIbu << ", stored: " << this->m_IBU;
         this->m_IBU = calculatedIbu;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::IBU), this->m_IBU);
         }
      }

      //
      // Most problems (eg pH or OG out of range) are the same for every hop addition, so we only want to report each
      // one once.  NB: The range problems can change without the IBUs changing (eg if the pH changes and the formula
      // doesn't use it), so we have to check them separately.
      //
      QList<IbuMethods::RangeProblem> uniqueRangeProblems;
      for (auto const & problem : rangeProblems) {
         if (!uniqueRangeProblems.contains(problem)) {
            uniqueRangeProblems.append(problem);
         }
      }
      if (uniqueRangeProblems != this->m_ibuRangeProblems) {
         this->m_ibuRangeProblems = uniqueRangeProblems;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::ibuRangeWarning),
                                      this->m_self.ibuRangeWarning());
         }
      }

      return;
   }

   /**
    * Emits changed(calories). Depends on: m_og, m_fg.
    */
   void recalcCalories() {
      //
      // The Journal of the Institute of Brewing (JIB) is published by the Institute of Brewing and Distilling.
      // On pages 320-321 of Volume 88 of the JIB, dated "September - October 1982", there is an article on "Calculation
      // of Calorific Value of Beer" submitted by P A Martin on behalf of the IOB (Institute of Brewing) Analysis
      // Committee.
      //
      // The article discusses four methods for calculating the calories in beer, and, in summary, recommends calculating
      // Calories/100ml as follows:
      //    1.1 Estimate the alcohol content of the beer ... [and] convert ... to alcohol g/100ml
      //    1.2 Estimate total carbohydrate of the beer (g/100ml as glucose) ...
      //    1.3 Estimate protein content of the beer (g/100ml)
      //    2.1 Calories/100ml = [alcohol (g/100ml) × 7] +
      //                         [total carbohydrate (as glucose g/100ml) × 3.75] +
      //                         [protein (g/100ml) × 4]
      //    2.2 In a collaborative trial the precision of the method was ±2.02 Calories for highly attenuated beers and
      //        ±3.06 Calories for normally fermented products.
      //
      // TODO: We should come back to this at some point...
      //
      // The formula in here are taken from http://hbd.org/ensmingr/
      //

      // Need to translate OG and FG into plato

      double const startPlato  = Measurement::Units::plato.fromCanonical(this->m_self.m_og);
      double const finishPlato = Measurement::Units::plato.fromCanonical(this->m_self.m_fg);

      double const realExtract = Algorithms::Balling::realExtract_plato  (startPlato, finishPlato);
      double const abw         = Algorithms::Balling::alcoholByWeight_pct(startPlato, realExtract);

      // The final results of this formula are calories per 100 ml.
      // The 10.0 puts it in terms of liters.
      double calculatedCaloriesPerLiter = ((6.9 * abw) + 4.0 * (realExtract - 0.1)) * this->m_self.m_fg * 10.0;

      // If there are no fermentables in the recipe, if there is no mash, etc.,
      //  then the calories/12 oz ends up negative. Since negative doesn't make
      //  sense, set it to 0
      if (calculatedCaloriesPerLiter < 0.0) {
         calculatedCaloriesPerLiter = 0.0;
      }

      if (!qFuzzyCompare(calculatedCaloriesPerLiter, this->m_caloriesPerLiter)) {
         qDebug() <<
            Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << ") "
            "Calculated calories/liter: " << calculatedCaloriesPerLiter << ", stored: " << this->m_caloriesPerLiter;
         this->m_caloriesPerLiter = calculatedCaloriesPerLiter;
         if (!this->m_self.m_uninitializedCalcs) {
            emit this->m_self.changed(this->m_self.metaProperty(*PropertyNames::Recipe::energyContent_kcalL),
                                      this->m_caloriesPerLiter);
         }
      }
      return;
   }

   /**
    * \brief Called by \c Recipe::uses for "ingredient" types, where we want to know whether a given, eg, \c Hop is used
    *        in this \c Recipe via a \c RecipeAdditionHop.
    *
    *        See below for specialisation for Water (which has to be outside the class definition).
    */
   template<class IngredientType> bool usesIngredient(IngredientType const & ingredient) const {
      auto recipeAddition = ObjectStoreWrapper::findFirstMatching<typename IngredientType::RecipeAdditionClass>(
         [&](IngredientType::RecipeAdditionClass * addition) {
            return addition->recipeId() == m_self.key() && addition->ingredient()->key() == ingredient.key();
         }
      );
      if (recipeAddition) {
         return true;
      }
      return false;
   }

   /**
    * \brief Make sure we hear about changes to the ingredient (eg \c Hop) that a \c RecipeAddition refers to
    */
   template<class RA> void connectSignalForAdditionIngredient(RA const & addition) {
      typename RA::IngredientClass * ingredient = addition.ingredientRaw();
      if (!ingredient) {
         return;
      }
      // Two additions can have the same ingredient, and we only want to know once about each change to it
      m_self.connect(ingredient,
                     &NamedEntity::changed,
                     &m_self,
                     &Recipe::acceptChangeToContainedObject,
                     Qt::UniqueConnection);
      return;
   }

   /**
    * \brief
    */
   template<class OS> void connectSignalsForAllAdditionIngredients(OS const & additionsSet) {
      //
      // We don't need to check whether we had the same ingredient already, as connectSignalForAdditionIngredient won't
      // connect the same signal twice
      //
      for (auto addition : additionsSet.items()) {
         this->connectSignalForAdditionIngredient(*addition);
      }
      return;
   }

   /**
    *
    *
    */
   std::optional<int> numStepsFor(RecipeAddition::Stage const stage) {
      switch (stage) {
         case RecipeAddition::Stage::Mash:
            if (auto const mash = this->m_self.mash(); mash) { return static_cast<int>(mash->numSteps()); }
            return 0;
         case RecipeAddition::Stage::Boil:
            if (auto const boil = this->m_self.boil(); boil) { return static_cast<int>(boil->numSteps()); }
            return 0;
         case RecipeAddition::Stage::Fermentation:
            if (auto const fermentation = this->m_self.fermentation(); fermentation) {
               return static_cast<int>(fermentation->numSteps());
            }
            return 0;
         case RecipeAddition::Stage::Packaging:
            // We don't model packaging steps, so there is nothing to check against
            return std::nullopt;
         // No default case as we want the compiler to warn us if we missed a case above
      }
      Q_UNREACHABLE();
   };

   /**
    * \brief Does the substantive work for Recipe::correctAdditionSteps for an individual addition type
    */
   template<class Additions>
   int correctStepsFor(Additions const & additions) {
      int numCorrected = 0;
      for (auto const & addition : additions) {
         std::optional<int> const step = addition->step();
         if (!step) {
            continue;
         }
         std::optional<int> const numSteps = this->numStepsFor(addition->stage());
         if (!numSteps) {
            continue;
         }
         std::optional<int> correctedStep = step;
         if (*numSteps <= 0) {
            correctedStep = std::nullopt;
         } else if (*step > *numSteps) {
            correctedStep = *numSteps;
         } else if (*step < 1) {
            correctedStep = 1;
         }
         if (correctedStep != step) {
            qWarning() <<
               Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << "):" << *addition <<
               "is for step" << *step << "of" << RecipeAddition::stageStringMapping[addition->stage()] <<
               "but there are" << *numSteps << "step(s), so changing step to" << correctedStep;
            addition->setStep(correctedStep);
            ++numCorrected;
         }
      }

      return numCorrected;
   }

   /**
    * \brief Does the substantive work for Recipe::renumberAdditionSteps for an individual addition type
    */
   template<class Additions>
   int renumberStepsFor(Additions const & additions,
                        RecipeAddition::Stage const stage,
                        QVector<std::optional<int>> const & oldToNew) {
      int numChanged = 0;
      for (auto const & addition : additions) {
         if (addition->stage() != stage) {
            continue;
         }
         std::optional<int> const step = addition->step();
         // Steps that were already out of range are left for correctAdditionSteps to deal with
         if (!step || *step < 1 || *step > oldToNew.size()) {
            continue;
         }
         std::optional<int> const newStep = oldToNew[*step - 1];
         if (newStep != step) {
            qInfo() <<
               Q_FUNC_INFO << "Recipe #" << this->m_self.key() << "(" << this->m_self.name() << "):" << *addition <<
               "moving from step" << *step << "to" << newStep << "of" << RecipeAddition::stageStringMapping[stage];
            addition->setStep(newStep);
            ++numChanged;
         }
      }
      return numChanged;
   }

   /**
    * \brief Volume absorbed by hop additions (measured by weight) at the given stage -- see
    *        \c Recipe::kettleHopAbsorption_l and \c Recipe::dryHopAbsorption_l
    *
    * \param equipment If null, use the recipe's equipment and, if that is not set, return 0.0.
    * \param stage
    */
   double hopAbsorptionAtStage_l(Equipment const * equipment,
                                 RecipeAddition::Stage const stage) {
      if (!equipment) {
         equipment = this->m_self.equipment().get();
         if (!equipment) {
            return 0.0;
         }
      }
      double absorption_l = 0.0;
      for (auto const & hopAddition : this->m_self.hopAdditions()) {
         if (hopAddition->stage() == stage && hopAddition->amountIsWeight()) {
            if (Hop const * hop = hopAddition->hop()) {
               absorption_l += hopAddition->quantity() * equipment->hopAbsorption_LKg(hop->form());
            }
         }
      }
      return absorption_l;
   }

   //================================================ Member variables =================================================
   Recipe & m_self;

   // Calculated properties.
   double        m_ABV_pct              {0.0};
   double        m_color_mcu            {0.0};
   double        m_boilGrav             {0.0};
   double        m_endOfBoilGravity_sg  {1.0};
   double        m_IBU                  {0.0};
   Ibu::Formula m_ibuFormula{IbuMethods::formula};
   QList<double> m_ibus                 {};
   QList<IbuMethods::RangeProblem> m_ibuRangeProblems{};
   double        m_wortFromMash_l       {0.0};
   double        m_calculatedPreBoilVolume_l{0.0};
   double        m_postBoilVolume_l     {0.0};
   double        m_finalVolume_l        {0.0};
   double        m_packagedVolume_l     {0.0};
   // Final volume before any losses out of the kettle, used in calculations for sg/ibu/etc.
   double        m_finalVolumeNoLosses_l{0.0};
   // What the kettle hops absorbed when we last calculated volumes -- see Recipe::updatePreBoilSizeForKettleHops
   double        m_kettleHopAbsorption_l{0.0};
   double        m_caloriesPerLiter     {0.0};
   double        m_grainsInMash_kg      {0.0};
   double        m_grains_kg            {0.0};
   double        m_totalFermentables_kg {0.0};
   double        m_og_fermentable       {0.0};
   double        m_fg_fermentable       {0.0};

};

/**
 * \brief Specialisation needed for Water as it's a bit different from other ingredients
 */
template<> bool Recipe::impl::usesIngredient(Water const & ingredient) const {
   auto const ingredientId = ingredient.key();
   if (ingredientId == m_self.m_waterBaseId || ingredientId == m_self.m_waterTargetId) {
      return true;
   }
   return false;
}

template<> double Recipe::impl::stageLength_mins<RecipeAddition::Stage::Mash>() const {
   if (auto const mash = this->m_self.mash();
       mash && mash->mashSteps().size() > 0) {
      return mash->totalTime_mins();
   }
   // No Mash so mash length is zero
   return 0.0;
}
template<> double Recipe::impl::stageLength_mins<RecipeAddition::Stage::Boil>() const {
   if (auto const boil = this->m_self.boil();
       boil) {
      return boil->boilTime_mins();
   }
   // No Boil so mash length is zero
   return 0.0;
}
template<> double Recipe::impl::stageLength_mins<RecipeAddition::Stage::Fermentation>() const {
   return 0.0;
}
template<> double Recipe::impl::stageLength_mins<RecipeAddition::Stage::Packaging>() const {
   return 0.0;
}

template<> auto & Recipe::ownedSetFor<RecipeAdditionFermentable>() const { return this->m_fermentableAdditions; }
template<> auto & Recipe::ownedSetFor<RecipeAdditionHop        >() const { return this->m_hopAdditions        ; }
template<> auto & Recipe::ownedSetFor<RecipeAdditionMisc       >() const { return this->m_miscAdditions       ; }
template<> auto & Recipe::ownedSetFor<RecipeAdditionYeast      >() const { return this->m_yeastAdditions      ; }
template<> auto & Recipe::ownedSetFor<BrewLog                  >() const { return this->m_brewLogs           ; }
template<> auto & Recipe::ownedSetFor<Instruction              >() const { return this->m_instructions        ; }
//
// Maybe there is a clever way to do these non-const versions without the copy-and-paste repetition, but the auto
// return type (which saves an even bigger copy-and-paste) makes it hard.
//
template<> auto & Recipe::ownedSetFor<RecipeAdditionFermentable>() { return this->m_fermentableAdditions; }
template<> auto & Recipe::ownedSetFor<RecipeAdditionHop        >() { return this->m_hopAdditions        ; }
template<> auto & Recipe::ownedSetFor<RecipeAdditionMisc       >() { return this->m_miscAdditions       ; }
template<> auto & Recipe::ownedSetFor<RecipeAdditionYeast      >() { return this->m_yeastAdditions      ; }
template<> auto & Recipe::ownedSetFor<BrewLog                 >() { return this->m_brewLogs           ; }
template<> auto & Recipe::ownedSetFor<Instruction              >() { return this->m_instructions        ; }


QString Recipe::localisedName() { return tr("Recipe"); }
QString Recipe::localisedName_ABV_pct                () { return tr("ABV"                    ); }
QString Recipe::localisedName_age_days               () { return tr("Age"                    ); }
QString Recipe::localisedName_age_mins               () { return tr("Age"                    ); }
QString Recipe::localisedName_ageTemp_c              () { return tr("Age Temp"               ); }
QString Recipe::localisedName_ancestorId             () { return tr("Ancestor ID"            ); }
QString Recipe::localisedName_apparentAttenuation_pct() { return tr("Apparent Attenuation"   ); }
QString Recipe::localisedName_assistantBrewer        () { return tr("Assistant Brewer"       ); }
QString Recipe::localisedName_batchSize_l            () { return tr("BatchSize"              ); }
QString Recipe::localisedName_beerAcidity_pH         () { return tr("Beer Acidity"           ); }
QString Recipe::localisedName_boil                   () { return tr("Boil"                   ); }
QString Recipe::localisedName_boilGrav               () { return tr("Boil Gravity"           ); }
QString Recipe::localisedName_boilId                 () { return tr("Boil ID"                ); }
QString Recipe::localisedName_calculatedPreBoilVolume_l() { return tr("Boil Volume"            ); }
QString Recipe::localisedName_brewer                 () { return tr("Brewer"                 ); }
QString Recipe::localisedName_brewLogs               () { return tr("Brew Logs"              ); }
QString Recipe::localisedName_calcsEnabled           () { return tr("Calculations Enabled"   ); }
QString Recipe::localisedName_energyContent_kcalL    () { return tr("Calories Per Liter"     ); }
QString Recipe::localisedName_caloriesPerUsPint      () { return tr("Calories Per US Pint"   ); }
QString Recipe::localisedName_carbonationTemp_c      () { return tr("Carbonation Temperature"); }
QString Recipe::localisedName_carbonation_vols       () { return tr("Carbonation"            ); }
QString Recipe::localisedName_color_srm              () { return tr("Color"                  ); }
QString Recipe::localisedName_date                   () { return tr("Date Created"           ); }
QString Recipe::localisedName_endOfBoilGravity_sg    () { return tr("End-of-Boil Gravity"    ); }
QString Recipe::localisedName_brewhouseEfficiency_pct() { return tr("Brewhouse Efficiency"   ); }
QString Recipe::localisedName_equipment              () { return tr("Equipment"              ); }
QString Recipe::localisedName_equipmentId            () { return tr("Equipment ID"           ); }
QString Recipe::localisedName_fermentableAdditions   () { return tr("Fermentable Additions"  ); }
QString Recipe::localisedName_fermentation           () { return tr("Fermentation"           ); }
QString Recipe::localisedName_fermentationId         () { return tr("Fermentation ID"        ); }
QString Recipe::localisedName_fg                     () { return tr("FG"                     ); }
QString Recipe::localisedName_finalVolume_l          () { return tr("Final Volume"           ); }
QString Recipe::localisedName_packagedVolume_l       () { return tr("Packaged Volume"        ); }
QString Recipe::localisedName_forcedCarbonation      () { return tr("Forced Carbonation"     ); }
QString Recipe::localisedName_grainsInMash_kg        () { return tr("Grains In Mash"         ); }
QString Recipe::localisedName_grains_kg              () { return tr("Grains"                 ); }
QString Recipe::localisedName_totalFermentables_kg   () { return tr("Total Fermentables"     ); }
QString Recipe::localisedName_hopAdditions           () { return tr("Hop Additions"          ); }
QString Recipe::localisedName_ibuFormula             () { return tr("IBU Formula"            ); }
QString Recipe::localisedName_IBU                    () { return tr("IBU"                    ); }
QString Recipe::localisedName_IBUs                   () { return tr("IBUs"                   ); }
QString Recipe::localisedName_ibuRangeWarning        () { return tr("IBU Range Warning"      ); }
QString Recipe::localisedName_instructions           () { return tr("Instructions"           ); }
QString Recipe::localisedName_kegPrimingFactor       () { return tr("Keg Priming Factor"     ); }
QString Recipe::localisedName_locked                 () { return tr("Locked"                 ); }
QString Recipe::localisedName_mash                   () { return tr("Mash"                   ); }
QString Recipe::localisedName_mashId                 () { return tr("Mash ID"                ); }
QString Recipe::localisedName_miscAdditions          () { return tr("Misc Additions"         ); }
QString Recipe::localisedName_notes                  () { return tr("Notes"                  ); }
QString Recipe::localisedName_numAncestors           () { return tr("Snapshots"              ); } // "Number of Snapshots" is too long, and number is clear from context
QString Recipe::localisedName_og                     () { return tr("OG"                     ); }
QString Recipe::localisedName_points                 () { return tr("Points"                 ); }
QString Recipe::localisedName_postBoilVolume_l       () { return tr("Post Boil Volume"       ); }
QString Recipe::localisedName_primingSugarEquiv      () { return tr("Priming Sugar Equiv"    ); }
QString Recipe::localisedName_primingSugarName       () { return tr("Priming Sugar Name"     ); }
QString Recipe::localisedName_roWaterMash_pct        () { return tr("Percentage reverse-osmosis water in mash"  ); }
QString Recipe::localisedName_roWaterSparge_pct      () { return tr("Percentage reverse-osmosis water in sparge"); }
QString Recipe::localisedName_roWaterTopUp_pct       () { return tr("Percentage reverse-osmosis water in top-up"); }
QString Recipe::localisedName_targetMashAcidity_pH   () { return tr("Target Mash pH"         ); }
QString Recipe::localisedName_topUpPreFermentation_l () { return tr("Pre-Fermentation Top-Up Water"); }
QString Recipe::localisedName_topUpPreBoil_l         () { return tr("Pre-Boil Top-Up Water"        ); }
QString Recipe::localisedName_waterKeptInSync        () { return tr("Keep Water in Sync"     ); }
QString Recipe::localisedName_waterTreatedSeparately () { return tr("Treat Mash and Sparge Water Separately"); }
QString Recipe::localisedName_fgCalcUsesMash         () { return tr("Use Mash Profile in FG Calculation"); }
QString Recipe::localisedName_style                  () { return tr("Style"                  ); }
QString Recipe::localisedName_styleId                () { return tr("Style ID"               ); }
QString Recipe::localisedName_tasteNotes             () { return tr("Taste Notes"            ); }
QString Recipe::localisedName_tasteRating            () { return tr("Taste Rating"           ); }
QString Recipe::localisedName_type                   () { return tr("Type"                   ); }
QString Recipe::localisedName_waterBase              () { return tr("Base Water Profile"     ); }
QString Recipe::localisedName_waterBaseId            () { return tr("Base Water Profile ID"  ); }
QString Recipe::localisedName_waterTarget            () { return tr("Target Water Profile"   ); }
QString Recipe::localisedName_waterTargetId          () { return tr("Target Water Profile ID"); }
QString Recipe::localisedName_wortClarity            () { return tr("Expected Wort Clarity"  ); }
QString Recipe::localisedName_wortFromMash_l         () { return tr("Wort From Mash"         ); }
QString Recipe::localisedName_yeastAdditions         () { return tr("Yeast Additions"        ); }

// Note that Recipe::typeStringMapping and Recipe::FormMapping are as defined by BeerJSON, but we also use them for the DB and
// for the UI.  We can't use them for BeerXML as it only supports subsets of these types.
EnumStringMapping const Recipe::typeStringMapping {
   {Recipe::Type::Extract    , "extract"     },
   {Recipe::Type::PartialMash, "partial mash"},
   {Recipe::Type::AllGrain   , "all grain"   },
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   {Recipe::Type::Cider      , "cider"       },
   {Recipe::Type::Kombucha   , "kombucha"    },
   {Recipe::Type::Soda       , "soda"        },
   {Recipe::Type::Other      , "other"       },
   {Recipe::Type::Mead       , "mead"        },
   {Recipe::Type::Wine       , "wine"        },
};

EnumDisplayNameMapping const Recipe::typeDisplayNames {"Recipe", {
   {Recipe::Type::Extract    , QT_TRANSLATE_NOOP("Recipe", "Extract"     )},
   {Recipe::Type::PartialMash, QT_TRANSLATE_NOOP("Recipe", "Partial Mash")},
   {Recipe::Type::AllGrain   , QT_TRANSLATE_NOOP("Recipe", "All Grain"   )},
   // ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
   {Recipe::Type::Cider      , QT_TRANSLATE_NOOP("Recipe", "Cider"       )},
   {Recipe::Type::Kombucha   , QT_TRANSLATE_NOOP("Recipe", "Kombucha"    )},
   {Recipe::Type::Soda       , QT_TRANSLATE_NOOP("Recipe", "Soda"        )},
   {Recipe::Type::Other      , QT_TRANSLATE_NOOP("Recipe", "Other"       )},
   {Recipe::Type::Mead       , QT_TRANSLATE_NOOP("Recipe", "Mead"        )},
   {Recipe::Type::Wine       , QT_TRANSLATE_NOOP("Recipe", "Wine"        )},
}};

bool Recipe::compareWith(NamedEntity const & other, QList<BtStringConst const *> * propertiesThatDiffer) const {
   // Base class (NamedEntity) will have ensured this cast is valid
   Recipe const & rhs = static_cast<Recipe const &>(other);

   // Base class will already have ensured names are equal
   return (
      AUTO_PROPERTY_COMPARE   (this, rhs, m_type          , PropertyNames::Recipe::type          , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE   (this, rhs, m_batchSize_l   , PropertyNames::Recipe::batchSize_l   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE   (this, rhs, m_brewhouseEfficiency_pct, PropertyNames::Recipe::brewhouseEfficiency_pct, propertiesThatDiffer) &&
      // Not set means the same as 0 for both of the next two
      Utils::LogIfFalse(
         *this, rhs, "m_topUpPreBoil_l",
         Utils::AutoPropertyCompare(
            Utils::AutoCompare(this->m_topUpPreBoil_l.value_or(0.0), rhs.m_topUpPreBoil_l.value_or(0.0)),
            PropertyNames::Recipe::topUpPreBoil_l,
            propertiesThatDiffer
         )
      ) &&
      Utils::LogIfFalse(
         *this, rhs, "m_topUpPreFermentation_l",
         Utils::AutoPropertyCompare(
            Utils::AutoCompare(this->m_topUpPreFermentation_l.value_or(0.0), rhs.m_topUpPreFermentation_l.value_or(0.0)),
            PropertyNames::Recipe::topUpPreFermentation_l,
            propertiesThatDiffer
         )
      ) &&
      AUTO_PROPERTY_COMPARE   (this, rhs, m_age_days      , PropertyNames::Recipe::age_days      , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE   (this, rhs, m_ageTemp_c     , PropertyNames::Recipe::ageTemp_c     , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE_ID(this, rhs, Style, m_styleId, PropertyNames::Recipe::styleId       , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE_ID(this, rhs, Mash , m_mashId , PropertyNames::Recipe::mashId        , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE_ID(this, rhs, Boil , m_boilId , PropertyNames::Recipe::boilId        , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE_ID(this, rhs, Fermentation, m_fermentationId, PropertyNames::Recipe::fermentationId, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE_ID(this, rhs, Water, m_waterBaseId  , PropertyNames::Recipe::waterBaseId  , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE_ID(this, rhs, Water, m_waterTargetId, PropertyNames::Recipe::waterTargetId, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE   (this, rhs, m_wortClarity   , PropertyNames::Recipe::wortClarity   , propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE   (this, rhs, m_waterTreatedSeparately, PropertyNames::Recipe::waterTreatedSeparately, propertiesThatDiffer) &&
      //
      // We don't include any of the following in the equality test:
      //    - Calculated values such as m_og and m_fg, since, if everything else is the same, they should match
      //    - BrewLogs as those are records of actually brewing a Recipe and shouldn't form part of determining whether
      //      two Recipes are identical.
      //    - Instructions, since these are generated from the Recipe
      //    - Equipment, as you could brew the same recipe on different sets of equipment
      //
      // The order of the additions does not matter, but we don't have to worry about this here, as AutoCompare handles it
      // for us.
      AUTO_PROPERTY_COMPARE_FN(this, rhs, fermentableAdditions, PropertyNames::Recipe::fermentableAdditions, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE_FN(this, rhs,         hopAdditions, PropertyNames::Recipe::        hopAdditions, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE_FN(this, rhs,        miscAdditions, PropertyNames::Recipe::       miscAdditions, propertiesThatDiffer) &&
      AUTO_PROPERTY_COMPARE_FN(this, rhs,       yeastAdditions, PropertyNames::Recipe::      yeastAdditions, propertiesThatDiffer) &&
      //
      // Parent classes have to match too.
      //
      this->FolderPropertyBase<Recipe>::doCompareWith(rhs, propertiesThatDiffer)
   );
}

ObjectStore & Recipe::getObjectStoreTypedInstance() const {
   return ObjectStoreTyped<Recipe>::getInstance();
}

TypeLookup const Recipe::typeLookup {
   "Recipe",
   {
      // Note that the age_days properties is dimensionless because:
      //    - It's not meaningful to measure it with greater precision
      //    - The canonical unit for Measurement::PhysicalQuantity::Time is Measurement::Units::minutes, so we'd have to
      //      either store as minutes or do some special-case handling to say we're not storing in canonical units.
      //      Both would be ugly -- but doable, as we have done elsewhere
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, type               , m_type              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, brewer             , m_brewer            ,           NonPhysicalQuantity::String        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, assistantBrewer    , m_assistantBrewer        ,           NonPhysicalQuantity::String        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, batchSize_l        , m_batchSize_l       , Measurement::PhysicalQuantity::Volume        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, brewhouseEfficiency_pct, m_brewhouseEfficiency_pct,           NonPhysicalQuantity::Percentage, std::nullopt, nullptr, InputSanitiser::fractionToPercentage),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, age_days           , m_age_days          ,           NonPhysicalQuantity::Dimensionless ), // See comment above for why Dimensionless, not Time
      PROPERTY_TYPE_LOOKUP_RD_MF(Recipe, age_mins           , age_mins            , Measurement::PhysicalQuantity::Time          ), // This is what we use to read and write dotBeer
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, ageTemp_c          , m_ageTemp_c         , Measurement::PhysicalQuantity::Temperature   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, date               , m_date              ,           NonPhysicalQuantity::Date          ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, carbonation_vols   , m_carbonation_vols  , Measurement::PhysicalQuantity::Carbonation   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, forcedCarbonation  , m_forcedCarbonation , BOOL_INFO_NO_YES                             ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, primingSugarName   , m_primingSugarName  ,           NonPhysicalQuantity::String        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, carbonationTemp_c  , m_carbonationTemp_c , Measurement::PhysicalQuantity::Temperature   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, primingSugarEquiv  , m_primingSugarEquiv ,           NonPhysicalQuantity::Dimensionless ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, kegPrimingFactor   , m_kegPrimingFactor  ,           NonPhysicalQuantity::Dimensionless ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, notes              , m_notes             ,           NonPhysicalQuantity::String        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, tasteNotes         , m_tasteNotes        ,           NonPhysicalQuantity::String        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, tasteRating        , m_tasteRating       ,           NonPhysicalQuantity::Dimensionless ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, styleId            , m_styleId           ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, mashId             , m_mashId            ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, boilId             , m_boilId            ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, fermentationId     , m_fermentationId    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, equipmentId        , m_equipmentId       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, waterBaseId        , m_waterBaseId       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, waterTargetId      , m_waterTargetId     ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, og                 , m_og                , Measurement::PhysicalQuantity::Gravity       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, fg                 , m_fg                , Measurement::PhysicalQuantity::Gravity       ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, locked             , m_locked            ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, calcsEnabled       , m_calcsEnabled      ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, ancestorId         , m_ancestor_id       ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, numAncestors       , numAncestors        ,        NonPhysicalQuantity::CardinalNumber),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, ABV_pct            , ABV_pct             ,           NonPhysicalQuantity::Percentage   ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, boilGrav           , boilGrav            , Measurement::PhysicalQuantity::Gravity      ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, endOfBoilGravity_sg, endOfBoilGravity_sg , Measurement::PhysicalQuantity::Gravity      ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, calculatedPreBoilVolume_l, calculatedPreBoilVolume_l, Measurement::PhysicalQuantity::Volume), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, energyContent_kcalL, energyContent_kcalL , Measurement::PhysicalQuantity::EnergyPerVolume), // Calculated, not in DB
      // Only used for BeerJSON -- see comment in model/Recipe.h
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, caloriesPerUsPint  , caloriesPerUsPint,         NonPhysicalQuantity::Dimensionless),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, color_srm          , color_srm         , Measurement::PhysicalQuantity::Color     ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, finalVolume_l      , finalVolume_l     , Measurement::PhysicalQuantity::Volume    ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, packagedVolume_l   , packagedVolume_l  , Measurement::PhysicalQuantity::Volume    ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, grainsInMash_kg    , grainsInMash_kg   , Measurement::PhysicalQuantity::Mass      ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, grains_kg          , grains_kg         , Measurement::PhysicalQuantity::Mass      ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, totalFermentables_kg, totalFermentables_kg, Measurement::PhysicalQuantity::Mass ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, ibuFormula         , ibuFormula        ,           NonPhysicalQuantity::Enum      ), // Cached, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, IBU                , IBU               , Measurement::PhysicalQuantity::Bitterness), // Calculated, not in DB
//      PROPERTY_TYPE_LOOKUP_ENTRY(PropertyNames::Recipe::IBUs              , Recipe::m_IBUs              ),
//      PROPERTY_TYPE_LOOKUP_ENTRY(PropertyNames::Recipe::points            , Recipe::m_points            ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, postBoilVolume_l       , postBoilVolume_l  , Measurement::PhysicalQuantity::Volume     ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, wortFromMash_l         , wortFromMash_l    , Measurement::PhysicalQuantity::Volume     ), // Calculated, not in DB
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, style                  , style               ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, mash                   , mash                ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, boil                   , boil                ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, fermentation           , fermentation        ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, equipment              , equipment           ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, waterBase              , waterBase           ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, waterTarget            , waterTarget         ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, brewLogs               , brewLogs            ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, fermentableAdditions   , fermentableAdditions),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, hopAdditions           , hopAdditions        ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, miscAdditions          , miscAdditions       ),
      PROPERTY_TYPE_LOOKUP_NO_MV(Recipe, yeastAdditions         , yeastAdditions      ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, beerAcidity_pH         , m_beerAcidity_pH         , Measurement::PhysicalQuantity::Acidity   ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, apparentAttenuation_pct, m_apparentAttenuation_pct,           NonPhysicalQuantity::Percentage, std::nullopt, nullptr, InputSanitiser::fractionToPercentage),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, roWaterMash_pct        , m_roWaterMash_pct  ,           NonPhysicalQuantity::Percentage        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, roWaterSparge_pct      , m_roWaterSparge_pct,           NonPhysicalQuantity::Percentage        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, roWaterTopUp_pct       , m_roWaterTopUp_pct ,           NonPhysicalQuantity::Percentage        ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, targetMashAcidity_pH   , m_targetMashAcidity_pH, Measurement::PhysicalQuantity::Acidity      ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, topUpPreBoil_l         , m_topUpPreBoil_l        , Measurement::PhysicalQuantity::Volume    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, topUpPreFermentation_l , m_topUpPreFermentation_l, Measurement::PhysicalQuantity::Volume    ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, waterKeptInSync        , m_waterKeptInSync  , BOOL_INFO_NO_YES                              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, waterTreatedSeparately , m_waterTreatedSeparately, BOOL_INFO_NO_YES                         ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, fgCalcUsesMash         , m_fgCalcUsesMash   , BOOL_INFO_NO_YES                              ),
      PROPERTY_TYPE_LOOKUP_ENTRY(Recipe, wortClarity            , m_wortClarity      , ENUM_INFO(Measurement::Qualitative::wortClarity)),

   },
   // Parent classes lookup
   {&NamedEntity::typeLookup,
    std::addressof(FolderPropertyBase<Recipe>::typeLookup)}
};
static_assert(std::is_base_of<FolderPropertyBase<Recipe>, Recipe>::value);

Recipe::Recipe(QString name) :
   NamedEntity              {name},
   FolderPropertyBase<Recipe>       {},
   pimpl                    {std::make_unique<impl>(*this)},
   m_assistantBrewer             {QString{"%1: free beer software"}.arg(CONFIG_APPLICATION_NAME_UC)},
   m_date                   {QDate::currentDate()}, // Date is allowed to be blank, but we default it to today
   m_fgCalcUsesMash         {Recipe::defaultFgCalcUsesMash()},
   m_fermentableAdditions   {*this               },
   m_hopAdditions           {*this               },
   m_miscAdditions          {*this               },
   m_yeastAdditions         {*this               },
   m_brewLogs               {*this               },
   m_instructions           {*this               } {

   CONSTRUCTOR_END
   return;
}

Recipe::Recipe(NamedParameterBundle const & namedParameterBundle) :
   NamedEntity          {namedParameterBundle},
   FolderPropertyBase<Recipe>   {namedParameterBundle},
   pimpl                {std::make_unique<impl>(*this, namedParameterBundle)},
   SET_REGULAR_FROM_NPB (m_type                   , namedParameterBundle, PropertyNames::Recipe::type                   ),
   SET_REGULAR_FROM_NPB (m_brewer                 , namedParameterBundle, PropertyNames::Recipe::brewer                 , ""),
   SET_REGULAR_FROM_NPB (m_assistantBrewer             , namedParameterBundle, PropertyNames::Recipe::assistantBrewer             , ""),
   SET_REGULAR_FROM_NPB (m_batchSize_l            , namedParameterBundle, PropertyNames::Recipe::batchSize_l            ),
   SET_REGULAR_FROM_NPB (m_brewhouseEfficiency_pct, namedParameterBundle, PropertyNames::Recipe::brewhouseEfficiency_pct, Recipe::default_brewhouseEfficiency_pct),
   SET_REGULAR_FROM_NPB (m_age_days               , namedParameterBundle, PropertyNames::Recipe::age_days               , std::nullopt),
   SET_REGULAR_FROM_NPB (m_ageTemp_c              , namedParameterBundle, PropertyNames::Recipe::ageTemp_c              , std::nullopt),
   SET_REGULAR_FROM_NPB (m_date                   , namedParameterBundle, PropertyNames::Recipe::date                   ),
   SET_REGULAR_FROM_NPB (m_carbonation_vols       , namedParameterBundle, PropertyNames::Recipe::carbonation_vols       ),
   SET_REGULAR_FROM_NPB (m_forcedCarbonation      , namedParameterBundle, PropertyNames::Recipe::forcedCarbonation      ),
   SET_REGULAR_FROM_NPB (m_primingSugarName       , namedParameterBundle, PropertyNames::Recipe::primingSugarName       , ""),
   SET_REGULAR_FROM_NPB (m_carbonationTemp_c      , namedParameterBundle, PropertyNames::Recipe::carbonationTemp_c      , std::nullopt),
   SET_REGULAR_FROM_NPB (m_primingSugarEquiv      , namedParameterBundle, PropertyNames::Recipe::primingSugarEquiv      , std::nullopt),
   SET_REGULAR_FROM_NPB (m_kegPrimingFactor       , namedParameterBundle, PropertyNames::Recipe::kegPrimingFactor       , std::nullopt),
   SET_REGULAR_FROM_NPB (m_notes                  , namedParameterBundle, PropertyNames::Recipe::notes                  , ""),
   SET_REGULAR_FROM_NPB (m_tasteNotes             , namedParameterBundle, PropertyNames::Recipe::tasteNotes             , ""),
   SET_REGULAR_FROM_NPB (m_tasteRating            , namedParameterBundle, PropertyNames::Recipe::tasteRating            , std::nullopt),
   // Although some of these IDs are not really optional, we need default values for them for when reading from BeerXML or BeerJSON
   SET_REGULAR_FROM_NPB (m_styleId                , namedParameterBundle, PropertyNames::Recipe::styleId                , -1),
   SET_REGULAR_FROM_NPB (m_equipmentId            , namedParameterBundle, PropertyNames::Recipe::equipmentId            , -1),
   SET_REGULAR_FROM_NPB (m_mashId                 , namedParameterBundle, PropertyNames::Recipe::mashId                 , -1),
   SET_REGULAR_FROM_NPB (m_boilId                 , namedParameterBundle, PropertyNames::Recipe::boilId                 , -1),
   SET_REGULAR_FROM_NPB (m_fermentationId         , namedParameterBundle, PropertyNames::Recipe::fermentationId         , -1),
   SET_REGULAR_FROM_NPB (m_waterBaseId            , namedParameterBundle, PropertyNames::Recipe::waterBaseId            , -1),
   SET_REGULAR_FROM_NPB (m_waterTargetId          , namedParameterBundle, PropertyNames::Recipe::waterTargetId          , -1),
   SET_REGULAR_FROM_NPB (m_beerAcidity_pH         , namedParameterBundle, PropertyNames::Recipe::beerAcidity_pH         , std::nullopt),
   SET_REGULAR_FROM_NPB (m_apparentAttenuation_pct, namedParameterBundle, PropertyNames::Recipe::apparentAttenuation_pct, std::nullopt),
   SET_REGULAR_FROM_NPB (m_roWaterMash_pct        , namedParameterBundle, PropertyNames::Recipe::roWaterMash_pct        , 0.0),
   SET_REGULAR_FROM_NPB (m_roWaterSparge_pct      , namedParameterBundle, PropertyNames::Recipe::roWaterSparge_pct      , 0.0),
   SET_REGULAR_FROM_NPB (m_roWaterTopUp_pct       , namedParameterBundle, PropertyNames::Recipe::roWaterTopUp_pct       , 0.0),
   SET_REGULAR_FROM_NPB (m_targetMashAcidity_pH   , namedParameterBundle, PropertyNames::Recipe::targetMashAcidity_pH   , std::nullopt),
   SET_REGULAR_FROM_NPB (m_topUpPreBoil_l         , namedParameterBundle, PropertyNames::Recipe::topUpPreBoil_l         , std::nullopt),
   SET_REGULAR_FROM_NPB (m_topUpPreFermentation_l , namedParameterBundle, PropertyNames::Recipe::topUpPreFermentation_l , std::nullopt),
   SET_REGULAR_FROM_NPB (m_waterKeptInSync        , namedParameterBundle, PropertyNames::Recipe::waterKeptInSync        , false),
   SET_REGULAR_FROM_NPB (m_waterTreatedSeparately , namedParameterBundle, PropertyNames::Recipe::waterTreatedSeparately , false),
   // This will be in the bundle when we read from the database, but not when importing from a file (see comment on
   // Recipe::fgCalcUsesMash in model/Recipe.h)
   SET_REGULAR_FROM_NPB (m_fgCalcUsesMash         , namedParameterBundle, PropertyNames::Recipe::fgCalcUsesMash         , Recipe::defaultFgCalcUsesMash()),
   SET_OPT_ENUM_FROM_NPB(m_wortClarity            , Measurement::Qualitative::WortClarity, namedParameterBundle, PropertyNames::Recipe::wortClarity),

   // See comment in model/OwnedSet.h for why an OwnedSet never needs to read from NamedParameterBundle
   m_fermentableAdditions{*this},
   m_hopAdditions        {*this},
   m_miscAdditions       {*this},
   m_yeastAdditions      {*this},
   m_brewLogs            {*this},
   m_instructions        {*this},
   // Note that, although we read them in here, the OG and FG are going to get recalculated when someone first tries to
   // access them.
   SET_REGULAR_FROM_NPB (m_og                     , namedParameterBundle, PropertyNames::Recipe::og                     ),
   SET_REGULAR_FROM_NPB (m_fg                     , namedParameterBundle, PropertyNames::Recipe::fg                     ),
   SET_REGULAR_FROM_NPB (m_locked                 , namedParameterBundle, PropertyNames::Recipe::locked                 , false),
                         m_calcsEnabled           {true},
                         m_uninitializedCalcs     {true},
                         m_uninitializedCalcsMutex{},
                         m_recalcMutex            {},
   SET_REGULAR_FROM_NPB (m_ancestor_id            , namedParameterBundle, PropertyNames::Recipe::ancestorId             , -1),
                         m_ancestors              {},
                         m_hasDescendants         {false} {
   // At this stage, we haven't set any Hops, Fermentables, etc.  This is deliberate because the caller typically needs
   // to access subsidiary records to obtain this info.   Callers will usually use setters (setHopIds, etc but via
   // setProperty) to finish constructing the object.

   // The bundle will have age_days (DB, BeerXML) or age_mins (dotBeer) or neither, but not both
   if (namedParameterBundle.contains(PropertyNames::Recipe::age_mins)) {
      if (auto const age_mins = namedParameterBundle.val<std::optional<double>>(PropertyNames::Recipe::age_mins)) {
         this->m_age_days = *age_mins / minutesInADay;
      }
   }

   CONSTRUCTOR_END
   return;
}

Recipe::Recipe(Recipe const & other) :
   NamedEntity{other},
   FolderPropertyBase<Recipe>{other},
   // The impl copy constructor calls the OwnedSet copy constructor for each type of recipe addition etc which, in turn
   // does a deep copy of the corresponding additions.
   pimpl{std::make_unique<impl>(*this, other)},
   m_type                   {other.m_type              },
   m_brewer                 {other.m_brewer            },
   m_assistantBrewer             {other.m_assistantBrewer        },
   m_batchSize_l            {other.m_batchSize_l       },
   m_brewhouseEfficiency_pct{other.m_brewhouseEfficiency_pct},
   m_age_days               {other.m_age_days          },
   m_ageTemp_c              {other.m_ageTemp_c         },
   m_date                   {QDate::currentDate()      }, // When you copy a recipe, you typically want the copy to have
                                                          // today's date rather than the date of the recipe you're
                                                          // copying.
   m_carbonation_vols       {other.m_carbonation_vols  },
   m_forcedCarbonation      {other.m_forcedCarbonation },
   m_primingSugarName       {other.m_primingSugarName  },
   m_carbonationTemp_c      {other.m_carbonationTemp_c },
   m_primingSugarEquiv      {other.m_primingSugarEquiv },
   m_kegPrimingFactor       {other.m_kegPrimingFactor  },
   m_notes                  {other.m_notes             },
   m_tasteNotes             {other.m_tasteNotes        },
   m_tasteRating            {other.m_tasteRating       },
   m_styleId                {other.m_styleId           },  // We _do_ want to refer to the same style as the Recipe we're copying
   m_equipmentId            {other.m_equipmentId       },  // Ditto equipment
   m_mashId                 {other.m_mashId            },  // Ditto mash
   m_boilId                 {other.m_boilId            },  // Ditto boil
   m_fermentationId         {other.m_fermentationId    },  // Ditto fermentation
   m_waterBaseId            {other.m_waterBaseId       },
   m_waterTargetId          {other.m_waterTargetId     },
   m_beerAcidity_pH         {other.m_beerAcidity_pH         },
   m_apparentAttenuation_pct{other.m_apparentAttenuation_pct},
   m_roWaterMash_pct        {other.m_roWaterMash_pct        },
   m_roWaterSparge_pct      {other.m_roWaterSparge_pct      },
   m_roWaterTopUp_pct       {other.m_roWaterTopUp_pct       },
   m_targetMashAcidity_pH   {other.m_targetMashAcidity_pH   },
   m_topUpPreBoil_l         {other.m_topUpPreBoil_l         },
   m_topUpPreFermentation_l {other.m_topUpPreFermentation_l },
   m_waterKeptInSync        {other.m_waterKeptInSync        },
   m_waterTreatedSeparately {other.m_waterTreatedSeparately },
   m_fgCalcUsesMash         {other.m_fgCalcUsesMash         },
   m_wortClarity            {other.m_wortClarity            },
   // Owned sets need the correct owner, but otherwise can handle whatever deep copying is needed.
   m_fermentableAdditions   {*this, other.m_fermentableAdditions},
   m_hopAdditions           {*this, other.m_hopAdditions        },
   m_miscAdditions          {*this, other.m_miscAdditions       },
   m_yeastAdditions         {*this, other.m_yeastAdditions      },
   m_brewLogs               {*this, other.m_brewLogs           },
   m_instructions           {*this, other.m_instructions        },
   m_og                     {other.m_og                },
   m_fg                     {other.m_fg                },
   m_locked                 {other.m_locked            },
   m_calcsEnabled           {other.m_calcsEnabled      },
   m_uninitializedCalcs     {true                      },
   m_uninitializedCalcsMutex{},
   m_recalcMutex            {},
   // Copying a Recipe doesn't copy its descendants
   m_ancestor_id            {-1                        },
   m_ancestors              {},
   m_hasDescendants         {false                     } {
   setObjectName("Recipe"); // .:TBD:. Would be good to understand whether/why we need this

   //
   // We don't want to be versioning something while we're still constructing it
   //
   NamedEntityModifyingMarker modifyingMarker(*this);

   this->connectSignals();

   this->recalcAll();

   // This turns on writing to the DB and sending signals when things change.  However, we do this _after_ calling
   // recalcAll() as the newly constructed object will not yet be stored in the DB and won't yet have anyone listening
   // to its signals.
   CONSTRUCTOR_END
   return;
}

// See https://herbsutter.com/gotw/_100/ for why we need to explicitly define the destructor here (and not in the
// header file)
Recipe::~Recipe() = default;

void Recipe::setKey(int key) {
   this->NamedEntity::setKey(key);

   qDebug() << Q_FUNC_INFO << "Promulgating key for Recipe #" << key;

   //
   // This function is called because we've just inserted a new Recipe in the DB and we now know its primary key.
   // Various things that we own, such as Instructions and RecipeAdditions, need to know about our key.
   //
   this->m_fermentableAdditions.doSetKey(key);
   this->m_hopAdditions        .doSetKey(key);
   this->m_miscAdditions       .doSetKey(key);
   this->m_yeastAdditions      .doSetKey(key);
   this->m_brewLogs            .doSetKey(key);
   this->m_instructions        .doSetKey(key);

   //
   // A mash that adjusts automatically to its recipe (see Mash::autoAdjust) can't be shared between recipes.  So, if we
   // are a copy of a recipe that has one (eg because the user copied the recipe, or we are a new version of it), we
   // need our own copy of the mash.
   //
   if (auto const mash = this->mash(); mash && mash->keptInSync()) {
      QList<Recipe *> const otherRecipesUsingMash = ObjectStoreWrapper::findAllMatching<Recipe>(
         [this, &mash](Recipe const * recipe) {
            // NB: Can't use Recipe::uses<Mash> here as it is specialised further down this file
            return recipe != this && !recipe->deleted() && recipe->m_mashId == mash->key();
         }
      );
      if (!otherRecipesUsingMash.isEmpty()) {
         std::shared_ptr<Mash> copy = ObjectStoreWrapper::insertCopyOf(*mash);
         copy->setName(Mash::tr("%1 (copy for %2)").arg(mash->name(), this->name()));
         qInfo() << Q_FUNC_INFO << "Recipe #" << key << "using" << *copy << "instead of auto-adjusting" << *mash;
         this->setMash(copy);
      }
   }

   // By convention, a new Recipe with no ancestor should have itself as its own ancestor.  So we need to check whether
   // to set that default here (which will then result in a DB update).  Otherwise, ancestor ID would remain as null.
   //
   // .:TBD:. Would it really be so bad for Ancestor ID to be NULL in the DB when there is no direct ancestor?
   //
   if (this->m_ancestor_id <= 0) {
      qDebug() << Q_FUNC_INFO << "Setting default ancestor ID on Recipe #" << key;

      // We want to store the new ancestor ID in the DB, but we don't want to signal the UI about this change, so
      // suppress signal sending.
      this->setAncestorId(key, false);
   }
   return;
}

void Recipe::connectSignals() {
   auto equipment = this->equipment();
   if (equipment) {
      // We used to have special signals for changes to Equipment's boilSize_l and boilTime_min properties, but these
      // are now picked up in Recipe::acceptChangeToContainedObject from the generic `changed` signal
      connect(equipment.get(), &NamedEntity::changed, this, &Recipe::acceptChangeToContainedObject);
   }

   auto mash = this->mash();
   if (mash) {
      connect(mash.get(), &NamedEntity::changed, this, &Recipe::acceptChangeToContainedObject);
   }

   // Changes to the water profiles affect the water agents if they are kept in sync (see scheduleWaterAutoAdjust)
   for (auto const & water : {this->waterBase(), this->waterTarget()}) {
      if (water) {
         connect(water.get(), &NamedEntity::changed, this, &Recipe::acceptChangeToContainedObject);
      }
   }

   auto boil = this->boil();
   if (boil) {
      connect(boil.get(), &NamedEntity::changed, this, &Recipe::acceptChangeToContainedObject);
   }

   auto fermentation = this->fermentation();
   if (fermentation) {
      connect(fermentation.get(), &NamedEntity::changed, this, &Recipe::acceptChangeToContainedObject);
   }

   this->m_fermentableAdditions.connectAllItemChangedSignals();
   this->        m_hopAdditions.connectAllItemChangedSignals();
   this->       m_miscAdditions.connectAllItemChangedSignals();
   this->      m_yeastAdditions.connectAllItemChangedSignals();

   //
   // OwnedSet::connectAllItemChangedSignals handles connection of signals from the RecipeAdditionHops etc, but not from
   // the Hops etc to which the RecipeAdditions refer, so we do that here.
   //
   // I think it's technically not necessary to connect to changes in Misc ingredients, as there are none that would
   // affect Recipe calculations, but it doesn't hurt and it's neater to handle everything the same way.
   //
   this->pimpl->connectSignalsForAllAdditionIngredients(this->m_fermentableAdditions);
   this->pimpl->connectSignalsForAllAdditionIngredients(this->        m_hopAdditions);
   this->pimpl->connectSignalsForAllAdditionIngredients(this->       m_miscAdditions);
   this->pimpl->connectSignalsForAllAdditionIngredients(this->      m_yeastAdditions);

   return;
}

void Recipe::generateInstructions() {
   if (this->m_instructions.size() > 0) {
      this->m_instructions.removeAll();
   }

   //
   // The original approach here was to add instructions in the "correct" order with a bit of sorting along the way for
   // things in the same "group" (eg hop additions to the boil).  As a simplification we now include stage, step and
   // time in PreInstruction so we can add instructions in any order and rely on the sort at the end.
   //
   // TBD: There is therefore scope to simplify the code below further -- eg we don't need to separate out the Mash and
   //      Boil additions of each type.
   //
   QVector<PreInstruction> preInstructions;

   // Mash instructions
   if (auto const mash = this->mash();
       mash && mash->numSteps() > 0) {
      double totalWaterAdded_l = 0.0;
      /*** prepare mashed fermentables ***/
      this->pimpl->instructionsForMashFermentables(preInstructions);

      /*** Prepare water additions ***/
      this->pimpl->instructionsForMashWater(preInstructions);

      /*** Generate the mash instructions ***/
      this->pimpl->instructionsForMash(totalWaterAdded_l, preInstructions);

      /*** Hops mash additions ***/
      this->pimpl->instructionsForHopAdditions<RecipeAddition::Stage::Mash>(preInstructions);

      /*** Misc mash additions ***/
      this->pimpl->instructionsForMiscAdditions<RecipeAddition::Stage::Mash>(preInstructions);

   } // END mash instructions.

   // First wort hopping
   this->pimpl->instructionsForFirstWortHops(preInstructions);

   // Need to top up the kettle before boil?
   this->pimpl->instructionsForTopOff(preInstructions);

   // Boil instructions
   if (auto const boil = this->boil();
       boil && boil->numSteps() > 0) {

      // Find boil time.
      double const boilTime_mins = boil->boilTime_mins();

      //
      // Find the first and last steps of the boil proper (numbered from 1), so that "Start boil" comes after anything
      // done during the ramp-up (eg first wort hopping, topping up the kettle) and "Flameout" comes before any
      // post-boil (eg whirlpool) additions.  If there's no step that's identifiably the boil proper, we fall back to
      // the first and last steps of the boil.  (Same test for "boil proper" as Boil::boilTime_mins().)
      //
      auto const [firstBoilProperStep, lastBoilProperStep] = boil->boilProperSteps();

      //
      // If there is no boil, or it has no length, we omit the "Start boil" and "Flameout" instructions.  In such a
      // case, boil additions are all shown as being made at the end of the boil.
      //
      bool const hasBoilProper = !qFuzzyIsNull(boilTime_mins);

      // NB: Because we use a stable sort below, this will come before boil additions made at the start of the boil
      // proper (which have the same step and interval).
      if (hasBoilProper) {
         preInstructions.push_back(
            PreInstruction(
               RecipeAddition::Stage::Boil,
               firstBoilProperStep,
               boilTime_mins,
               tr("Start boil"),
               tr("Bring the wort to a boil and hold for %1.").arg(
                  Measurement::displayAmount(Measurement::Amount{boilTime_mins, Measurement::Units::minutes}, 0)
               )
            )
         );
      }

      // Get fermentables unless we haven't added yet
      this->pimpl->instructionsForBoilFermentables(boilTime_mins, preInstructions);

      // add the instructions for including Extracts to wort
      // (std::max is so we do not get a negative time -- which is not valid in a dotBeer file -- when there is no boil.)
      this->pimpl->instructionsForExtracts(std::max(0.0, boilTime_mins - 1), preInstructions);

      // Boiled hops
      this->pimpl->instructionsForHopAdditions<RecipeAddition::Stage::Boil>(preInstructions);

      // Boiled miscs
      this->pimpl->instructionsForMiscAdditions<RecipeAddition::Stage::Boil>(preInstructions);

      // FLAMEOUT
      //
      // Flameout is the end of the boil proper, so it comes after any additions at the end of the boil (which, because
      // we use a stable sort below, will have been added to preInstructions before this) and before any post-boil
      // additions (which are in later steps).
      if (hasBoilProper) {
         preInstructions.push_back(
            PreInstruction(RecipeAddition::Stage::Boil,
                           lastBoilProperStep,
                           0.0,
                           tr("Flameout"),
                           tr("Stop boiling the wort."))
         );
      }

      // END boil instructions.
   }


   //
   // NB: Post-boil (eg flameout, whirlpool, hop stand) hop and misc additions are boil additions in post-boil steps of
   // the boil, so they were all covered by the Boil stage calls above.  Do not add a separate pass for "aroma" hops
   // here, otherwise those additions will appear twice in the instructions.  (See
   // https://github.com/Brewtarget/brewtarget/issues/1028.)
   //

   // Fermentation instructions

   /*** Fermentables added after boil ***/
   this->pimpl->instructionsForPostBoilFermentables(preInstructions);

   /*** post boil ***/
   this->pimpl->instructionsForPostBoil(preInstructions);

   if (auto const fermentation = this->fermentation();
       fermentation) {
      /*** Primary yeast ***/
      QString str = tr("Cool wort and pitch ");
      for (auto const & yeastAddition : this->fermentingYeastAdditions()) {
         // If no step is specified, we assume primary fermentation
         if (1 == yeastAddition->step().value_or(1)) {
            auto const yeast = yeastAddition->yeast();
            str += tr("%1 of %2 %3 yeast, ").arg(yeast->displayAmount(yeastAddition->amount()),
                                                 yeast->name(),
                                                 Yeast::typeDisplayNames[yeast->type()]);
         }
      }
      str += tr("to the primary.");

      preInstructions.push_back(
         PreInstruction(RecipeAddition::Stage::Fermentation,
                        1,
                        0.0,
                        tr("Pitch yeast"),
                        str)
      );

      /*** End primary yeast ***/

      /*** Primary & Secondary misc ***/
      this->pimpl->instructionsForMiscAdditions<RecipeAddition::Stage::Fermentation>(preInstructions);

      preInstructions.push_back(
         PreInstruction(RecipeAddition::Stage::Fermentation,
                        1,
                        0.0,
                        tr("Ferment"),
                        tr("Let ferment until FG is %1.").arg(
                           Measurement::displayAmount(Measurement::Amount{fg(), Measurement::Units::specificGravity}, 3)
                        ))
      );

      if (fermentation->numSteps() > 1) {
         preInstructions.push_back(
            PreInstruction(RecipeAddition::Stage::Fermentation,
                           2,
                           0.0,
                           tr("Transfer to secondary"),
                           tr("Transfer beer to secondary."))
         );
      }

      /*** Dry hopping ***/
      this->pimpl->instructionsForHopAdditions<RecipeAddition::Stage::Fermentation>(preInstructions);

   }

   // Add instructions in correct order.  NB: This needs to be a stable sort, so that, eg, "Flameout" comes after hop
   // additions at the end of the boil.
   std::ranges::stable_sort(preInstructions, std::less<PreInstruction>());
   for (auto const & preInstruction: preInstructions) {
      this->m_instructions.add(preInstruction.toInstruction());
   }

   // END fermentation instructions. Let everybody know that now is the time
   // to update instructions
   emit changed(metaProperty(*PropertyNames::Recipe::instructions), static_cast<int>(this->m_instructions.size()));

   return;
}

void Recipe::add(std::shared_ptr<Instruction> instruction) {
   this->m_instructions.add(instruction);
   return;
}


QString Recipe::nextAddToBoil(double & time) const {
   double max = 0;
   bool foundSomething = false;
   QString ret;

   // Search hop additions
   for (auto const & hopAddition : this->hopAdditions()) {
      if (hopAddition->stage() != RecipeAddition::Stage::Boil) {
         continue;
      }
      if (!hopAddition->addAtTime_mins()) {
         continue;
      }
      double const addAtTime_mins = *hopAddition->addAtTime_mins();
      if (addAtTime_mins < time && addAtTime_mins > max) {
         ret = tr("Add %1 %2 to boil at %3.")
               .arg(Measurement::displayAmount(hopAddition->amount(), 1))
               .arg(hopAddition->hop()->name())
               .arg(Measurement::displayAmount(Measurement::Amount{addAtTime_mins, Measurement::Units::minutes}, 0));

         max = addAtTime_mins;
         foundSomething = true;
      }
   }

   // Search misc additions
   for (auto const & miscAddition : this->miscAdditions()) {
      if (miscAddition->stage() != RecipeAddition::Stage::Boil) {
         continue;
      }
      if (!miscAddition->addAtTime_mins()) {
         continue;
      }
      double const addAtTime_mins = *miscAddition->addAtTime_mins();
      if (addAtTime_mins < time && addAtTime_mins > max) {
         ret = tr("Add %1 %2 to boil at %3.");
         ret = ret.arg(Measurement::displayAmount(miscAddition->amount(), 1));
         ret = ret.arg(miscAddition->misc()->name());
         ret = ret.arg(Measurement::displayAmount(Measurement::Amount{addAtTime_mins, Measurement::Units::minutes}, 0));
         max = addAtTime_mins;
         foundSomething = true;
      }
   }

   time = foundSomething ? max : -1.0;
   return ret;
}

//============================Relational Setters===============================
template<class RA> std::shared_ptr<RA> Recipe::addAddition(std::shared_ptr<RA> addition) {
   // It's a coding error if we've ended up with a null shared_ptr
   Q_ASSERT(addition);

   this->ownedSetFor<RA>().add(addition);

   //
   // OwnedSet::add handles connection of signals from RecipeAdditionHop etc, but not from the Hop etc to which the
   // RecipeAddition refers, so we do that here.
   //
   this->pimpl->connectSignalForAdditionIngredient(*addition);

   this->recalcIfNeeded(addition->ingredient()->metaObject()->className());
   return addition;
}
template std::shared_ptr<RecipeAdditionFermentable> Recipe::addAddition(std::shared_ptr<RecipeAdditionFermentable> addition);
template std::shared_ptr<RecipeAdditionHop        > Recipe::addAddition(std::shared_ptr<RecipeAdditionHop        > addition);
template std::shared_ptr<RecipeAdditionMisc       > Recipe::addAddition(std::shared_ptr<RecipeAdditionMisc       > addition);
template std::shared_ptr<RecipeAdditionYeast      > Recipe::addAddition(std::shared_ptr<RecipeAdditionYeast      > addition);

template<> bool Recipe::uses(Fermentable const & val) const { return this->pimpl->usesIngredient(val); }
template<> bool Recipe::uses(Hop         const & val) const { return this->pimpl->usesIngredient(val); }
template<> bool Recipe::uses(Misc        const & val) const { return this->pimpl->usesIngredient(val); }
template<> bool Recipe::uses(Water       const & val) const { return this->pimpl->usesIngredient(val); }
template<> bool Recipe::uses(Yeast       const & val) const { return this->pimpl->usesIngredient(val); }
template<> bool Recipe::uses<Equipment   > (Equipment    const & val) const { return val.key() == this->m_equipmentId   ; }
template<> bool Recipe::uses<Style       > (Style        const & val) const { return val.key() == this->m_styleId       ; }
template<> bool Recipe::uses<Mash        > (Mash         const & val) const { return val.key() == this->m_mashId        ; }
// ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
template<> bool Recipe::uses<Boil        > (Boil         const & val) const { return val.key() == this->m_boilId        ; }
template<> bool Recipe::uses<Fermentation> (Fermentation const & val) const { return val.key() == this->m_fermentationId; }
template<> bool Recipe::uses<RecipeAdditionFermentable>(RecipeAdditionFermentable const & val) const { return val.recipeId() == this->key(); }
template<> bool Recipe::uses<RecipeAdditionHop        >(RecipeAdditionHop         const & val) const { return val.recipeId() == this->key(); }
template<> bool Recipe::uses<RecipeAdditionMisc       >(RecipeAdditionMisc        const & val) const { return val.recipeId() == this->key(); }
template<> bool Recipe::uses<RecipeAdditionYeast      >(RecipeAdditionYeast       const & val) const { return val.recipeId() == this->key(); }

// Version for ingredients
template<class IngredientType>
int Recipe::numRecipesUsing(IngredientType const & ingredient) requires (std::is_base_of_v<Ingredient, IngredientType>) {
   //
   // Although it would work to just write the following, it is at least an order of magnitude slower:
   //
   //    return ObjectStoreWrapper::numMatching<Recipe>( [& var](Recipe const * rec) {return rec->uses(var);} );
   //
   boost::container::flat_set<int> matchingRecipeIds;
   return ObjectStoreWrapper::numMatching<typename IngredientType::RecipeAdditionClass>(
      [&](typename IngredientType::RecipeAdditionClass const * addition) {
         //
         // Note that we want to exclude deleted RecipeAdditions and deleted Recipes.
         // In theory a recipe addition should always have a recipe, but in practice it's possible for unowned recipe
         // additions to exist in the database :-/ so we filter them out.
         //
         if (!addition->deleted() &&
             addition->recipeId() > 0 &&
             !addition->recipe()->deleted() &&
             addition->ingredientId() == ingredient.key()) {
            // Emplace returns std::pair<iterator, bool>.  The bool component of this is true if and only if the
            // insertion took place (ie the item wasn't already in the set).
            return matchingRecipeIds.emplace(addition->recipeId()).second;
         }
         return false;
      }
   );
}
template int Recipe::numRecipesUsing(Fermentable const & ingredient);
template int Recipe::numRecipesUsing(Hop         const & ingredient);
template int Recipe::numRecipesUsing(Misc        const & ingredient);
template int Recipe::numRecipesUsing(Yeast       const & ingredient);
template int Recipe::numRecipesUsing(Water       const & ingredient);

// Version for other things used in recipe
template<class T>
int Recipe::numRecipesUsing(T const & var) requires (!std::is_base_of_v<Ingredient, T>) {
   //
   // This implementation is used for things that a Recipe only has at most one of, so this implementation is fine.
   //
   return ObjectStoreWrapper::numMatching<Recipe>(
      [& var](Recipe const * rec) {
         // Note that we want to exclude deleted recipes from the count
         return !rec->deleted() && rec->uses(var);
      }
   );
}
template int Recipe::numRecipesUsing(Equipment    const & var);
template int Recipe::numRecipesUsing(Style        const & var);
template int Recipe::numRecipesUsing(Mash         const & var);
template int Recipe::numRecipesUsing(Boil         const & var);
template int Recipe::numRecipesUsing(Fermentation const & var);


template<class RA> std::shared_ptr<RA> Recipe::removeAddition(std::shared_ptr<RA> addition) {
   // It's a coding error to supply a null shared pointer
   Q_ASSERT(addition);

   this->ownedSetFor<RA>().remove(addition);

   //
   // OwnedSet deals with signal connections for the RecipeAddition itself, but we have to handle the underlying
   // ingredient here.  The logic is a bit more complicated than in addAddition, because we have to deal with the case
   // of, eg, two RecipeAdditionHop objects referring to the same Hop.
   //
   // The object pointed to by the `addition` shared pointer is still valid at this stage, even though it will have been
   // hard deleted from the DB.
   //
   typename RA::IngredientClass * ingredient = addition->ingredientRaw();
   std::shared_ptr<RA> additionForSameIngredient = this->ownedSetFor<RA>().findFirstMatching(
      [& ingredient](std::shared_ptr<RA> ra) { return ra->ingredientRaw()->key() == ingredient->key(); }
   );
   if (!additionForSameIngredient) {
      disconnect(ingredient, nullptr, this, nullptr);
   }

   this->recalcIfNeeded(addition->ingredient()->metaObject()->className());

   // The caller now owns the removed object unless and until they pass it in to Recipe::add() (typically to undo the
   // remove).
   return addition;
}
template std::shared_ptr<RecipeAdditionFermentable> Recipe::removeAddition(std::shared_ptr<RecipeAdditionFermentable> addition);
template std::shared_ptr<RecipeAdditionHop        > Recipe::removeAddition(std::shared_ptr<RecipeAdditionHop        > addition);
template std::shared_ptr<RecipeAdditionMisc       > Recipe::removeAddition(std::shared_ptr<RecipeAdditionMisc       > addition);
template std::shared_ptr<RecipeAdditionYeast      > Recipe::removeAddition(std::shared_ptr<RecipeAdditionYeast      > addition);

// .:TBD:. We need to think about when/how we're going to detect changes to the Boil object referred to by this->m_boilId...

void Recipe::setMash              (std::shared_ptr<Mash        > const val) { this->pimpl->set<Mash        , PropertyNames::Recipe::mashId        >(val, this->m_mashId        ); return; }
void Recipe::setBoil              (std::shared_ptr<Boil        > const val) { this->pimpl->set<Boil        , PropertyNames::Recipe::boilId        >(val, this->m_boilId        ); return; }
void Recipe::setFermentation      (std::shared_ptr<Fermentation> const val) { this->pimpl->set<Fermentation, PropertyNames::Recipe::fermentationId>(val, this->m_fermentationId); return; }
void Recipe::setStyle             (std::shared_ptr<Style       > const val) { this->pimpl->set<Style       , PropertyNames::Recipe::styleId       >(val, this->m_styleId       ); return; }
void Recipe::setEquipment         (std::shared_ptr<Equipment   > const val) { this->pimpl->set<Equipment   , PropertyNames::Recipe::equipmentId   >(val, this->m_equipmentId   ); return; }
//
// At first glance, this may look the wrong way around, but it is not.  The second template parameter is for getter
// member functions for _other_ Water parameters than the one being set.
//
void Recipe::setWaterBase  (std::shared_ptr<Water> const val) { this->pimpl->set<Water, PropertyNames::Recipe::waterBaseId  , &Recipe::getWaterTargetId>(val, this->m_waterBaseId  ); return; }
void Recipe::setWaterTarget(std::shared_ptr<Water> const val) { this->pimpl->set<Water, PropertyNames::Recipe::waterTargetId, &Recipe::getWaterBaseId  >(val, this->m_waterTargetId); return; }

template<> void Recipe::set(std::shared_ptr<Mash        > const val) { this->setMash        (val); return; }
template<> void Recipe::set(std::shared_ptr<Boil        > const val) { this->setBoil        (val); return; }
template<> void Recipe::set(std::shared_ptr<Fermentation> const val) { this->setFermentation(val); return; }
template<> void Recipe::set(std::shared_ptr<Style       > const val) { this->setStyle       (val); return; }
template<> void Recipe::set(std::shared_ptr<Equipment   > const val) { this->setEquipment   (val); return; }
template<> void Recipe::set(std::shared_ptr<Water       > const val) { this->setWaterTarget (val); return; }

template<typename RA> void Recipe::setAdditions(QList<std::shared_ptr<RA>> val) {
   this->ownedSetFor<RA>().setAll(val);

   // We don't call recalcIfNeeded here, on the assumption that this function is only used during deserialisation (eg
   // from BeerXML or BeerJSON), so there will likely be multiple calls to it before it is worth doing the calculations.
   return;
}

void Recipe::setFermentableAdditions    (QList<std::shared_ptr<RecipeAdditionFermentable    >> val) { this->setAdditions(val); return; }
void Recipe::setHopAdditions            (QList<std::shared_ptr<RecipeAdditionHop            >> val) { this->setAdditions(val); return; }
void Recipe::setMiscAdditions           (QList<std::shared_ptr<RecipeAdditionMisc           >> val) { this->setAdditions(val); return; }
void Recipe::setYeastAdditions          (QList<std::shared_ptr<RecipeAdditionYeast          >> val) { this->setAdditions(val); return; }
void Recipe::setBrewLogs                (QList<std::shared_ptr<BrewLog                      >> val) { this->setAdditions(val); return; }
void Recipe::setInstructions            (QList<std::shared_ptr<Instruction                  >> val) { this->setAdditions(val); return; }

// Note that, because these setBlahId member functions are supposed only to be used by ObjectStore, and are not intended
// for more general use, they do not call setAndNotify
void Recipe::setStyleId             (int const id) { this->m_styleId              = id; return; }
void Recipe::setEquipmentId         (int const id) { this->m_equipmentId          = id; return; }
void Recipe::setMashId              (int const id) { this->m_mashId               = id; return; }
void Recipe::setBoilId              (int const id) { this->m_boilId               = id; return; }
void Recipe::setFermentationId      (int const id) { this->m_fermentationId       = id; return; }
void Recipe::setWaterBaseId  (int const id) { this->m_waterBaseId   = id; return; }
void Recipe::setWaterTargetId(int const id) { this->m_waterTargetId = id; return; }

//============================================= "SETTER" MEMBER FUNCTIONS ==============================================
void Recipe::setType(Recipe::Type const val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::type, this->m_type, val);
   return;
}

void Recipe::setBrewer(QString const & var) {
   SET_AND_NOTIFY(PropertyNames::Recipe::brewer, this->m_brewer, var);
   return;
}

void Recipe::setBatchSize_l(double var) {
   SET_AND_NOTIFY(PropertyNames::Recipe::batchSize_l,
                      this->m_batchSize_l,
                      this->enforceMin(var, "batch size"));

   // NOTE: this is bad, but we have to call recalcAll(), because the estimated
   // boil/batch volumes depend on the target volumes when there are no mash
   // steps to actually provide an estimate for the volumes.
   recalcAll();
   this->scheduleMashAutoAdjust();
}

void Recipe::setBrewhouseEfficiency_pct(double val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::brewhouseEfficiency_pct,
                      this->m_brewhouseEfficiency_pct,
                      this->enforceMinAndMax(val, "efficiency", 0.0, 100.0, 70.0));

   // If you change the efficency, you really should recalc. And I'm afraid it
   // means recalc all, since og and fg will change, which means your ratios
   // change
   recalcAll();
}

void Recipe::setAssistantBrewer(const QString & val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::assistantBrewer, this->m_assistantBrewer, val);
   return;
}

void Recipe::setNotes(const QString & val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::notes, this->m_notes, val);
   return;
}

void Recipe::setTasteNotes(const QString & val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::tasteNotes, this->m_tasteNotes, val);
   return;
}

void Recipe::setTasteRating(std::optional<double> val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::tasteRating, this->m_tasteRating, this->enforceMinAndMax(val, "taste rating", 0.0, 50.0));
   return;
}

void Recipe::setOg(double val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::og, this->m_og, this->enforceMin(val, "og", 0.0, 1.0));
   return;
}

void Recipe::setFg(double val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::fg, this->m_fg, this->enforceMin(val, "fg", 0.0, 1.0));
   return;
}

void Recipe::setAge_days(std::optional<double> val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::age_days, this->m_age_days, this->enforceMin(val, "age_days"));
   return;
}

void Recipe::setAgeTemp_c(std::optional<double> val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::ageTemp_c, this->m_ageTemp_c, val);
   return;
}

void Recipe::setDate(std::optional<QDate> const val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::date, this->m_date, val);
   return;
}

void Recipe::setCarbonation_vols(std::optional<double> const val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::carbonation_vols, this->m_carbonation_vols, this->enforceMin(val, "carb"));
   return;
}

void Recipe::setForcedCarbonation(bool val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::forcedCarbonation, this->m_forcedCarbonation, val);
   return;
}

void Recipe::setPrimingSugarName(const QString & val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::primingSugarName, this->m_primingSugarName, val);
   return;
}

void Recipe::setCarbonationTemp_c(std::optional<double> val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::carbonationTemp_c, this->m_carbonationTemp_c, val);
   return;
}

void Recipe::setPrimingSugarEquiv(std::optional<double> val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::primingSugarEquiv, this->m_primingSugarEquiv, this->enforceMin(val, "priming sugar equiv", 0.0, 1.0));
   return;
}

void Recipe::setKegPrimingFactor(std::optional<double> val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::kegPrimingFactor, this->m_kegPrimingFactor, this->enforceMin(val, "keg priming factor", 0.0, 1.0));
   return;
}

void Recipe::setBeerAcidity_pH         (std::optional<double> const val) { SET_AND_NOTIFY(PropertyNames::Recipe::beerAcidity_pH         , this->m_beerAcidity_pH         , val); return; }
void Recipe::setApparentAttenuation_pct(std::optional<double> const val) { SET_AND_NOTIFY(PropertyNames::Recipe::apparentAttenuation_pct, this->m_apparentAttenuation_pct, val); return; }
void Recipe::setRoWaterMash_pct  (double const val) { SET_AND_NOTIFY(PropertyNames::Recipe::roWaterMash_pct  , this->m_roWaterMash_pct  , val); this->scheduleWaterAutoAdjust(); return; }
void Recipe::setRoWaterSparge_pct(double const val) { SET_AND_NOTIFY(PropertyNames::Recipe::roWaterSparge_pct, this->m_roWaterSparge_pct, val); this->scheduleWaterAutoAdjust(); return; }
void Recipe::setRoWaterTopUp_pct (double const val) { SET_AND_NOTIFY(PropertyNames::Recipe::roWaterTopUp_pct , this->m_roWaterTopUp_pct , val); this->scheduleWaterAutoAdjust(); return; }
void Recipe::setTargetMashAcidity_pH(std::optional<double> const val) { SET_AND_NOTIFY(PropertyNames::Recipe::targetMashAcidity_pH, this->m_targetMashAcidity_pH, val); this->scheduleWaterAutoAdjust(); return; }
void Recipe::setTopUpPreBoil_l(std::optional<double> const val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::topUpPreBoil_l, this->m_topUpPreBoil_l, this->enforceMin(val, "pre-boil top-up water"));
   // This affects all the volumes, and how much water needs to come from the mash
   this->recalcAll();
   this->scheduleMashAutoAdjust();
   // It also dilutes the water agents
   this->scheduleWaterAutoAdjust();
   return;
}
void Recipe::setTopUpPreFermentation_l(std::optional<double> const val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::topUpPreFermentation_l, this->m_topUpPreFermentation_l, this->enforceMin(val, "pre-fermentation top-up water"));
   this->recalcAll();
   this->scheduleWaterAutoAdjust();
   return;
}
void Recipe::setWaterKeptInSync(bool const val) { SET_AND_NOTIFY(PropertyNames::Recipe::waterKeptInSync, this->m_waterKeptInSync, val); this->scheduleWaterAutoAdjust(); return; }
void Recipe::setWaterTreatedSeparately(bool const val) { SET_AND_NOTIFY(PropertyNames::Recipe::waterTreatedSeparately, this->m_waterTreatedSeparately, val); this->scheduleWaterAutoAdjust(); return; }
void Recipe::setFgCalcUsesMash(bool const val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::fgCalcUsesMash, this->m_fgCalcUsesMash, val);
   // FG changes, and so do everything that depends on it (ABV, calories, etc)
   this->recalcAll();
   return;
}
void Recipe::setWortClarity(std::optional<Measurement::Qualitative::WortClarity> const val) {
   SET_AND_NOTIFY(PropertyNames::Recipe::wortClarity, this->m_wortClarity, val);
   // Wort clarity affects IBUs in the SMPH model
   this->pimpl->recalcIBU();
   return;
}
void Recipe::setWortClarityAsInt(std::optional<int> const val) {
   this->setWortClarity(Optional::fromOptInt<Measurement::Qualitative::WortClarity>(val));
   return;
}

void Recipe::setLocked(bool const isLocked) {
   // Locking a Recipe doesn't count as changing it for the purposes of versioning or the UI, so no call to setAndNotify
   // here.
   if (this->newValueMatchesExisting(PropertyNames::Recipe::locked, this->m_locked, isLocked)) {
      return;
   }
   this->m_locked = isLocked;
   this->propagatePropertyChange(PropertyNames::Recipe::locked);
   return;
}

void Recipe::setCalcsEnabled(bool const val) {
   this->m_calcsEnabled = val;
   return;
}

QList<std::shared_ptr<Recipe>> Recipe::ancestors() const {
   // If we know we have some ancestors, and we didn't yet load them, do so now
   if (this->m_ancestor_id > 0 && this->m_ancestor_id != this->key() && this->m_ancestors.size() == 0) {
      // NB: In previous versions of the code, we included the Recipe in the list along with its ancestors, but it's
      //     now just the ancestors in the list.
      Recipe * recipe = const_cast<Recipe *>(this);
      while (recipe && recipe->m_ancestor_id > 0 && recipe->m_ancestor_id != recipe->key()) {
         qDebug() <<
            Q_FUNC_INFO << "Search ancestors for Recipe #" << recipe->key() << "with m_ancestor_id" <<
            recipe->m_ancestor_id;
         auto ancestor = ObjectStoreWrapper::getById<Recipe>(recipe->m_ancestor_id);
         if (!ancestor || ancestor->key() < 0) {
            qWarning() <<
               Q_FUNC_INFO << "Recipe #" << recipe->key() << "(" << recipe->name() << ")" <<
               "has non-existent ancestor #" << recipe->m_ancestor_id;
            break;
         }

         qDebug() << Q_FUNC_INFO << "Found ancestor Recipe #" << ancestor->key();
         ancestor->m_hasDescendants = true;
         this->m_ancestors.append(ancestor);
         recipe = ancestor.get();
      }
   }

   return this->m_ancestors;
}

// TBD: Hopefully we can get rid of this version
QList<Recipe *> Recipe::ancestorsRaw() const {
   this->ancestors();

   QList<Recipe *> ancestorsRaw;
   for (auto ancestor : this->m_ancestors) {
      ancestorsRaw.append(ancestor.get());
   }

   return ancestorsRaw;
}

bool Recipe::hasAncestors() const {
   return this->ancestors().size() > 0;
}

bool Recipe::isMyAncestor(Recipe const & maybe) const {
   return this->ancestors().contains(ObjectStoreWrapper::getShared(maybe));
}

bool Recipe::hasDescendants() const {
   return this->m_hasDescendants;
}
void Recipe::setHasDescendants(bool spawned) {
   // This is not explicitly stored in the database, so no setAndNotify call etc here
   this->m_hasDescendants = spawned;
   return;
}

bool Recipe::subsidiary() const {
   //
   // Look for a _different_ recipe whose ancestor is this one (because a recipe can be its own ancestor -- though TBD
   // we should perhaps change that some day!)
   //
   Recipe const * firstDescendant = ObjectStoreWrapper::findFirstMatching<Recipe>(
      [&](Recipe * recipe) { return (recipe->key() != this->key() && recipe->m_ancestor_id == this->key()); }
   );

   if (firstDescendant) {
      return true;
   }

   return false;
}

void Recipe::setAncestorId(int ancestorId, bool notify) {
   // Setting Recipe's ancestor ID doesn't count as changing it for the purposes of versioning or the UI, so no call to
   // setAndNotify here.  However, we do want the DB to get updated, so we do call propagatePropertyChange.
   if (this->newValueMatchesExisting(PropertyNames::Recipe::ancestorId, this->m_ancestor_id, ancestorId)) {
      return;
   }
   // Note that changing m_ancestor_id invalidates m_ancestors
   this->m_ancestor_id = ancestorId;
   this->m_ancestors.clear();
   this->propagatePropertyChange(PropertyNames::Recipe::ancestorId, notify);
   return;
}

void Recipe::setAncestor(Recipe & ancestor) {
   //
   // Typical usage is:
   //    - Recipe A is about to be modified
   //    - We create Recipe B as a deep copy of Recipe A
   //    - Recipe B becomes Recipe A's immediate ancestor, via call to this function
   //    - Recipe A is modified
   // This means that, if Recipe A already has a direct ancestor, then Recipe B needs to take it
   //
   qDebug() <<
      Q_FUNC_INFO << "Setting Recipe #" << ancestor.key() << "to be immediate prior version (ancestor) of Recipe #" <<
      this->key();

   if (this->m_ancestor_id > 0 && this->m_ancestor_id != this->key()) {
      // We already have ancestors (aka previous versions)

      if (&ancestor == this) {
         // Setting a Recipe to be its own ancestor is a kooky way of saying we want the Recipe not to have any
         // ancestors
         if (this->ancestors().size() > 0) {
            // We have some ancestors so we just have to tell the immediate one that it no longer has descendants
            this->ancestors().at(0)->setHasDescendants(false);
            this->ancestors().clear();
         }
      } else {
         // Give our existing ancestors them to the new direct ancestor (aka immediate prior version).  Note that it's
         // a coding error if this new direct ancestor already has its own ancestors.
         Q_ASSERT(ancestor.m_ancestor_id == ancestor.key() || ancestor.m_ancestor_id <= 0);
         // We need to call the setter here, rather than just set the member variable, so that the new value gets stored
         // in the DB.  Note that this has the side effect of clearing the new ancestor's m_ancestors, which is OK, as
         // they get loaded again when they are needed.
         ancestor.setAncestorId(this->m_ancestor_id, false);
      }
   }

   // Skip most of the remaining work if we're really setting "no ancestors"
   if (&ancestor != this) {
      // Either we verified the lazy-load of this->m_ancestors in the call to this->ancestors() in the if statement above
      // or it should have been empty to begin with.  In both cases, we should be good to append the new ancestor here.
      std::shared_ptr<Recipe> ancestorPointer = ObjectStoreWrapper::getById<Recipe>(ancestor.key());
      this->m_ancestors.append(ancestorPointer);

      ancestor.setLocked(true);
      ancestor.setHasDescendants(true);
   }

   this->setAncestorId(ancestor.key());

   return;
}

Recipe * Recipe::revertToPreviousVersion() {
   // If there are no ancestors then there is nothing to do
   if (!this->hasAncestors()) {
      return nullptr;
   }

   // Reactivate our immediate ancestor (aka previous version)
   Recipe * ancestor = ObjectStoreWrapper::getByIdRaw<Recipe>(this->m_ancestor_id);
   ancestor->setLocked(false);
   ancestor->setHasDescendants(false);

   // Then forget we ever had any ancestors
   this->setAncestorId(this->key());

   return ancestor;
}


//==========================Calculated Getters============================

double        Recipe::og               () const { return this->pimpl->getCalculated(this->m_og); }
double        Recipe::fg               () const { return this->pimpl->getCalculated(this->m_fg); }
double        Recipe::color_mcu        () const { return this->pimpl->getCalculated(this->pimpl->m_color_mcu       ); }
double        Recipe::color_srm        () const { return ColorMethods::mcuToSrm(this->color_mcu()); }
double        Recipe::ABV_pct          () const { return this->pimpl->getCalculated(this->pimpl->m_ABV_pct         ); }
double        Recipe::IBU              () const { return this->pimpl->getCalculated(this->pimpl->m_IBU             ); }
Ibu::Formula  Recipe::ibuFormula() const { return this->pimpl->getCalculated(this->pimpl->m_ibuFormula   ); }
QList<double> Recipe::IBUs             () const { return this->pimpl->getCalculated(this->pimpl->m_ibus            ); }

QList<IbuMethods::RangeProblem> Recipe::ibuRangeProblems() const {
   return this->pimpl->getCalculated(this->pimpl->m_ibuRangeProblems);
}

QString Recipe::ibuRangeWarning() const {
   QStringList descriptions;
   for (auto const & problem : this->ibuRangeProblems()) {
      descriptions.append(problem.description());
   }
   return descriptions.join("\n\n");
}
double        Recipe::boilGrav         () const { return this->pimpl->getCalculated(this->pimpl->m_boilGrav        ); }
double        Recipe::endOfBoilGravity_sg() const { return this->pimpl->getCalculated(this->pimpl->m_endOfBoilGravity_sg); }
double        Recipe::energyContent_kcalL() const { return this->pimpl->getCalculated(this->pimpl->m_caloriesPerLiter); }
double        Recipe::caloriesPerUsPint() const {
   return Measurement::Units::kilocaloriesPer16us_floz.fromCanonical(this->energyContent_kcalL());
}
double        Recipe::caloriesPerServing_kcal(bool const metric) const {
   auto const & unit = metric ? Measurement::Units::kilocaloriesPer33cl : Measurement::Units::kilocaloriesPer12us_floz;
   return unit.fromCanonical(this->energyContent_kcalL());
}
double        Recipe::wortFromMash_l  () const { return this->pimpl->getCalculated(this->pimpl->m_wortFromMash_l  );}
double        Recipe::calculatedPreBoilVolume_l() const { return this->pimpl->getCalculated(this->pimpl->m_calculatedPreBoilVolume_l);}
double        Recipe::postBoilVolume_l() const { return this->pimpl->getCalculated(this->pimpl->m_postBoilVolume_l);}
double        Recipe::finalVolume_l   () const { return this->pimpl->getCalculated(this->pimpl->m_finalVolume_l   );}
double        Recipe::packagedVolume_l() const { return this->pimpl->getCalculated(this->pimpl->m_packagedVolume_l);}
double        Recipe::grainsInMash_kg () const { return this->pimpl->getCalculated(this->pimpl->m_grainsInMash_kg );}
double        Recipe::grains_kg       () const { return this->pimpl->getCalculated(this->pimpl->m_grains_kg       );}
double        Recipe::totalFermentables_kg() const { return this->pimpl->getCalculated(this->pimpl->m_totalFermentables_kg);}

double Recipe::points() const {
   return (this->og() - 1.0) * 1e3;
}

//=========================Relational Getters=============================

template<> std::shared_ptr<Mash        > Recipe::get<Mash        >() const { return ObjectStoreWrapper::getRelational<Mash        >(*this, this->m_mashId        ); }
template<> std::shared_ptr<Boil        > Recipe::get<Boil        >() const { return ObjectStoreWrapper::getRelational<Boil        >(*this, this->m_boilId        ); }
template<> std::shared_ptr<Fermentation> Recipe::get<Fermentation>() const { return ObjectStoreWrapper::getRelational<Fermentation>(*this, this->m_fermentationId); }
template<> std::shared_ptr<Style       > Recipe::get<Style       >() const { return ObjectStoreWrapper::getRelational<Style       >(*this, this->m_styleId       ); }
template<> std::shared_ptr<Equipment   > Recipe::get<Equipment   >() const { return ObjectStoreWrapper::getRelational<Equipment   >(*this, this->m_equipmentId   ); }
// Unlike the above, there are up to two Waters per Recipe: waterBase and waterTarget.  In general, we expect the former
// to be the same across all recipes for a given brewery location, so it's the latter we choose to be able to set via
// this function.
template<> std::shared_ptr<Water       > Recipe::get<Water       >() const { return ObjectStoreWrapper::getRelational<Water       >(*this, this->m_waterTargetId ); }

std::shared_ptr<Mash        > Recipe::mash        () const { return this->get<Mash        >(); }
std::shared_ptr<Boil        > Recipe::boil        () const { return this->get<Boil        >(); }
std::shared_ptr<Fermentation> Recipe::fermentation() const { return this->get<Fermentation>(); }
std::shared_ptr<Style       > Recipe::style       () const { return this->get<Style       >(); }
std::shared_ptr<Equipment   > Recipe::equipment   () const { return this->get<Equipment   >(); }

std::shared_ptr<Water> Recipe::waterBase  () const { return ObjectStoreWrapper::getRelational<Water>(*this, this->m_waterBaseId  ); }
std::shared_ptr<Water> Recipe::waterTarget() const { return ObjectStoreWrapper::getRelational<Water>(*this, this->m_waterTargetId); }

std::shared_ptr<Boil        > Recipe::nonOptBoil        () { return this->pimpl->nonOptionalItem<Boil        >(this->m_boilId        ); }
std::shared_ptr<Mash        > Recipe::nonOptMash        () { return this->pimpl->nonOptionalItem<Mash        >(this->m_mashId        ); }
std::shared_ptr<Fermentation> Recipe::nonOptFermentation() { return this->pimpl->nonOptionalItem<Fermentation>(this->m_fermentationId); }

int Recipe::getStyleId       () const { return this->m_styleId       ; }
int Recipe::getEquipmentId   () const { return this->m_equipmentId   ; }
int Recipe::getMashId        () const { return this->m_mashId        ; }
int Recipe::getBoilId        () const { return this->m_boilId        ; }
int Recipe::getFermentationId() const { return this->m_fermentationId; }
int Recipe::getWaterBaseId  () const { return this->m_waterBaseId  ; }
int Recipe::getWaterTargetId() const { return this->m_waterTargetId; }

// This exists because it's helpful for places outside this class to be able to access it directly
template<typename NE> QList< std::shared_ptr<NE> > Recipe::allOwned() const {
   auto const & ownedSet{this->ownedSetFor<NE>()};
   return ownedSet.items();
}
//
// We would explicitly instantiate the above template function for the types that are going to use it, as a means to
// allow the template definition to be here in the .cpp file and not in the header (which means, amongst other things,
// that we can reference the pimpl).
//
// You might think that we don't need to do this because of the implicit instantiations in
// Recipe::fermentableAdditions() etc below, but the linker says otherwise.  (I'm guessing some optimisation happens
// inside Recipe::fermentableAdditions() etc that prevents the instantiated template being visible to other translation
// units.
//
template QList<std::shared_ptr<RecipeAdditionFermentable>> Recipe::allOwned<RecipeAdditionFermentable>() const;
template QList<std::shared_ptr<RecipeAdditionHop        >> Recipe::allOwned<RecipeAdditionHop        >() const;
template QList<std::shared_ptr<RecipeAdditionMisc       >> Recipe::allOwned<RecipeAdditionMisc       >() const;
template QList<std::shared_ptr<RecipeAdditionYeast      >> Recipe::allOwned<RecipeAdditionYeast      >() const;
template QList<std::shared_ptr<BrewLog                 >> Recipe::allOwned<BrewLog                 >() const;
template QList<std::shared_ptr<Instruction              >> Recipe::allOwned<Instruction              >() const;

QList<std::shared_ptr<RecipeAdditionFermentable>> Recipe::fermentableAdditions() const { return this->allOwned<RecipeAdditionFermentable>(); }
QList<std::shared_ptr<RecipeAdditionHop        >> Recipe::        hopAdditions() const { return this->allOwned<RecipeAdditionHop        >(); }
QList<std::shared_ptr<RecipeAdditionMisc       >> Recipe::       miscAdditions() const { return this->allOwned<RecipeAdditionMisc       >(); }
QList<std::shared_ptr<RecipeAdditionYeast      >> Recipe::      yeastAdditions() const { return this->allOwned<RecipeAdditionYeast      >(); }

QList<std::shared_ptr<RecipeAdditionYeast>> Recipe::fermentingYeastAdditions() const {
   QList<std::shared_ptr<RecipeAdditionYeast>> const allYeastAdditions = this->yeastAdditions();
   QList<std::shared_ptr<RecipeAdditionYeast>> result = allYeastAdditions;
   result.removeIf([](std::shared_ptr<RecipeAdditionYeast> const & addition) {
      return addition->stage() == RecipeAddition::Stage::Mash || addition->stage() == RecipeAddition::Stage::Boil;
   });
   // See comment in header file for why we do this
   return result.isEmpty() ? allYeastAdditions : result;
}
QList<std::shared_ptr<BrewLog                 >> Recipe::           brewLogs() const { return this->allOwned<BrewLog                 >(); }
QList<std::shared_ptr<Instruction              >> Recipe::        instructions() const { return this->allOwned<Instruction              >(); }

int Recipe::getAncestorId() const { return this->m_ancestor_id; }
int Recipe::numAncestors () const { return this->ancestors().size(); }

//============================== Other Getters ===================================
Recipe::Type           Recipe::type             () const { return m_type             ; }
QString                Recipe::brewer           () const { return m_brewer           ; }
QString                Recipe::assistantBrewer       () const { return m_assistantBrewer       ; }
QString                Recipe::notes            () const { return m_notes            ; }
QString                Recipe::tasteNotes       () const { return m_tasteNotes       ; }
QString                Recipe::primingSugarName () const { return m_primingSugarName ; }
bool                   Recipe::forcedCarbonation() const { return m_forcedCarbonation; }
double                 Recipe::batchSize_l      () const { return m_batchSize_l      ; }
double                 Recipe::brewhouseEfficiency_pct() const { return m_brewhouseEfficiency_pct; }
std::optional<double>  Recipe::tasteRating      () const { return m_tasteRating      ; }
std::optional<double>  Recipe::age_days         () const { return m_age_days         ; }
std::optional<double>  Recipe::age_mins         () const {
   return daysToMinutes(this->m_age_days);
}
std::optional<double>  Recipe::ageTemp_c        () const { return m_ageTemp_c        ; }
std::optional<double>  Recipe::carbonationTemp_c() const { return m_carbonationTemp_c; }
std::optional<double>  Recipe::primingSugarEquiv() const { return m_primingSugarEquiv; }
std::optional<double>  Recipe::kegPrimingFactor () const { return m_kegPrimingFactor ; }
std::optional<QDate>   Recipe::date             () const { return m_date             ; }
std::optional<double>  Recipe::carbonation_vols () const { return m_carbonation_vols ; }
bool                   Recipe::locked           () const { return m_locked           ; }
bool                   Recipe::calcsEnabled     () const { return m_calcsEnabled     ; }

// ⮜⮜⮜ All below added for BeerJSON support ⮞⮞⮞
std::optional<double> Recipe::beerAcidity_pH         () const { return m_beerAcidity_pH         ; }
std::optional<double> Recipe::apparentAttenuation_pct() const { return m_apparentAttenuation_pct; }

double Recipe::roWaterMash_pct  () const { return m_roWaterMash_pct  ; }
double Recipe::roWaterSparge_pct() const { return m_roWaterSparge_pct; }
double Recipe::roWaterTopUp_pct () const { return m_roWaterTopUp_pct ; }
std::optional<double> Recipe::targetMashAcidity_pH() const { return m_targetMashAcidity_pH; }
std::optional<double> Recipe::topUpPreBoil_l        () const { return m_topUpPreBoil_l        ; }
std::optional<double> Recipe::topUpPreFermentation_l() const { return m_topUpPreFermentation_l; }
bool Recipe::waterKeptInSync() const { return m_waterKeptInSync; }
bool Recipe::waterTreatedSeparately() const { return m_waterTreatedSeparately; }
bool Recipe::fgCalcUsesMash () const { return m_fgCalcUsesMash ; }
std::optional<Measurement::Qualitative::WortClarity> Recipe::wortClarity     () const { return m_wortClarity; }
std::optional<int>                 Recipe::wortClarityAsInt() const { return Optional::toOptInt(m_wortClarity); }

bool Recipe::defaultFgCalcUsesMash() {
   return PersistentSettings::value_ck(PersistentSettings::Names::defaultFgCalcUsesMash, false).toBool();
}

//==============================Recalculators==================================

void Recipe::recalcIfNeeded(QString classNameOfWhatWasAddedOrChanged) {
   qDebug() << Q_FUNC_INFO << classNameOfWhatWasAddedOrChanged;

   // Changes to the grain bill (or equipment) might mean the mash needs adjusting, if it's set to adjust automatically
   if (classNameOfWhatWasAddedOrChanged ==                 Equipment::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged ==               Fermentable::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged == RecipeAdditionFermentable::staticMetaObject.className()) {
      this->scheduleMashAutoAdjust();
   }
   //
   // The water agents depend on the grain bill (for mash pH), the amount of water in the mash, and the water profiles.  In a
   // recipe without a mash, the amount of water depends on the pre-boil volume.
   // NB: Not on the water agents (ie RecipeAdditionMisc) themselves -- see comment in header for scheduleWaterAutoAdjust.
   //
   if (classNameOfWhatWasAddedOrChanged ==               Fermentable::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged == RecipeAdditionFermentable::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged ==                      Mash::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged ==                      Boil::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged ==                     Water::staticMetaObject.className()) {
      this->scheduleWaterAutoAdjust();
   }
   // We could just compare with "Hop", "Equipment", etc but there's then no compile-time checking of typos.  Using
   // ::staticMetaObject.className() is a bit more clunky but it's safer.

   //
   // Hops used to affect only IBUs.  But kettle hops absorb wort (see kettleHopAbsorption_l), so they also affect the
   // volumes, and therefore the gravities.  And our pre-boil size may need to follow them.
   //
   if (classNameOfWhatWasAddedOrChanged ==               Hop::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged == RecipeAdditionHop::staticMetaObject.className()) {
      this->updatePreBoilSizeForKettleHops();
      this->recalcAll();
      return;
   }

   //
   // NB: Changes to a boil include changes to its steps (because Boil emits a changed signal when one of its steps
   // changes -- see OwnedSet::acceptItemChange) and adding or removing steps.  Pretty much everything can depend on the
   // boil: the length of the boil proper determines evaporation, and hence volumes and gravities; the pre-boil size
   // determines the boil gravity; and the post-boil steps determine post-boil IBUs (for formulae that model them).
   //
   if (classNameOfWhatWasAddedOrChanged ==                 Equipment::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged ==               Fermentable::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged == RecipeAdditionFermentable::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged ==                      Mash::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged ==                      Boil::staticMetaObject.className()) {
      this->recalcAll();
      return;
   }

   if (classNameOfWhatWasAddedOrChanged ==               Yeast::staticMetaObject.className() ||
       classNameOfWhatWasAddedOrChanged == RecipeAdditionYeast::staticMetaObject.className()) {
      this->pimpl->recalcOgFg();
      this->pimpl->recalcABV_pct();
      // Yeast flocculation affects IBUs in the SMPH model
      this->pimpl->recalcIBU();
      return;
   }

   // Krausen handling (on the fermentation) affects IBUs in the SMPH model
   if (classNameOfWhatWasAddedOrChanged == Fermentation::staticMetaObject.className()) {
      this->pimpl->recalcIBU();
      return;
   }

   return;
}

void Recipe::scheduleMashAutoAdjust() {
   if (this->key() <= 0 || this->m_mashAutoAdjustScheduled) {
      return;
   }
   auto const mash = this->mash();
   if (!mash || !mash->keptInSync()) {
      return;
   }
   this->m_mashAutoAdjustScheduled = true;
   // The timer is owned by us, so won't fire if we are destroyed in the meantime
   QTimer::singleShot(
      0,
      this,
      [this]() {
         this->m_mashAutoAdjustScheduled = false;
         MashAutoAdjuster::autoAdjust(*this);
         return;
      }
   );
   return;
}

void Recipe::scheduleWaterAutoAdjust() {
   if (this->key() <= 0 || this->m_waterAutoAdjustScheduled || !this->m_waterKeptInSync) {
      return;
   }
   this->m_waterAutoAdjustScheduled = true;
   // As in scheduleMashAutoAdjust, the timer is owned by us, so won't fire if we are destroyed in the meantime.
   // Because both use a zero timer, and the mash one is always scheduled at least as early as this one for any given
   // change, the mash gets adjusted before the water, which is what we want, as the water depends on the mash volumes.
   // (If the mash adjustment changes the volumes, we'll get scheduled again anyway.)
   QTimer::singleShot(
      0,
      this,
      [this]() {
         this->m_waterAutoAdjustScheduled = false;
         WaterAutoAdjuster::autoAdjust(*this);
         return;
      }
   );
   return;
}

void Recipe::recalcAll() {
   qDebug() << Q_FUNC_INFO << "Calculations " << (this->m_calcsEnabled ? "enabled" : "disabled") << "for" << *this;
   if (!this->m_calcsEnabled) {
      return;
   }

   // WARNING
   // Infinite recursion possible, since these methods will emit changed(),
   // causing other objects to call finalVolume_l() for example, which may
   // cause another call to recalcAll() and so on.
   //
   // GSG: Now only emit when m_uninitializedCalcs is true, which helps some.

   // Someone has already called this function back in the call stack, so return to avoid recursion.
   if (!this->m_recalcMutex.tryLock()) {
      return;
   }

   this->pimpl->recalcGrains();
   this->pimpl->recalcVolumeEstimates();
   this->pimpl->recalcColor_mcu();
   this->pimpl->recalcOgFg();
   this->pimpl->recalcABV_pct();
   this->pimpl->recalcBoilGrav();
   this->pimpl->recalcEndOfBoilGravity_sg();
   this->pimpl->recalcIBU();
   this->pimpl->recalcCalories();

   this->m_uninitializedCalcs = false;

   this->m_recalcMutex.unlock();

   qDebug() << Q_FUNC_INFO << "After calculations:" << *this;
   return;
}

QString Recipe::explanationOfBrewhouseEfficiency() {
   return tr("The percentage of the grain's potential sugar that ends up in the fermenter.  This allows for everything lost "
             "on the way there (eg in the mash tun and the kettle).  Extract, sugar, honey, etc are not included.");
}

Recipe::PreBoilSugars Recipe::preBoilSugars() const {
   auto const kettleSugars = this->pimpl->kettleSugars();
   return PreBoilSugars{
      .maxFromGrain_kg = kettleSugars.maxFromGrainAtStartOfBoil_kg,
      .existing_kg     = kettleSugars.existingAtStartOfBoil_kg
   };
}

bool Recipe::isPredominantlyExtract() const {
   auto const sugars = this->sugarTotals();
   return sugars.existingSugars_all_kg > sugars.sugarsFromStarch_all_kg;
}

double Recipe::existingSugarsIntoFermenter_kg() const {
   auto const sugars = this->sugarTotals();
   return this->pimpl->existingSugarsIntoFermenter_kg(sugars.existingSugars_all_kg,
                                                      sugars.existingSugarsAddedInFermenter_all_kg);
}

double Recipe::kettleToFermenterFraction() const {
   return this->pimpl->kettleToFermenter().transferredFraction;
}

Recipe::LateSugars Recipe::lateSugars() const {
   //
   // To make sure we are consistent with how OG is calculated, we start with the total that goes into the kettle, and take
   // off what is there before the boil.
   //
   auto const sugars = this->sugarTotals();
   double const inFermenter_kg = sugars.existingSugarsAddedInFermenter_all_kg;
   double const totalInKettle_kg =
      sugars.sugarsFromStarch_all_kg * this->pimpl->grainToKettleEfficiency() +
      sugars.existingSugars_all_kg - inFermenter_kg;
   return LateSugars{
      // Using std::max here just protects us against rounding errors
      .inKettle_kg    = std::max(0.0, totalInKettle_kg - this->pimpl->kettleSugars().atStartOfBoil_kg),
      .inFermenter_kg = inFermenter_kg
   };
}

Recipe::Sugars Recipe::sugarTotals() const {
   Recipe::Sugars ret;

   for (auto const & fermentableAddition : this->fermentableAdditions()) {
      // Priming sugar etc doesn't go into the fermenter
      if (fermentableAddition->stage() == RecipeAddition::Stage::Packaging) {
         continue;
      }

      auto const & fermentable = fermentableAddition->fermentable();
      qDebug() <<
         Q_FUNC_INFO << "Rec" << this->key() << "(" << this->name() << ") "
         "Ferm Add" << fermentable->key() << "(" << fermentable->name() << ") equivSucrose_kg" <<
         fermentableAddition->equivSucrose_kg() << ", isExistingSugar?" << fermentable->isExistingSugar() <<
         ", addAfterBoil?" << fermentableAddition->addAfterBoil() << ", fermentableFraction_pct" <<
         fermentable->fermentableFraction_pct();

      //
      // The part of this ingredient's extract that yeast can't ferment.  It counts towards OG and FG, but is not
      // attenuated.  Unset means 100% fermentable.
      //
      double const unfermentableShare = 1.0 - fermentable->fermentableFraction_pct().value_or(100.0) / 100.0;

      //
      // Sugar that is already present (sugars, extracts, honey, fruit, juice) is not subject to brewhouse efficiency.
      // Only
      // extract that has to be converted from starch in the mash is.  (Previously only Sugar, Extract and Dry_Extract
      // were treated as existing sugar, so eg fruit or honey additions were wrongly scaled by efficiency.)
      //
      // (What is in the kettle when, which matters for the boil gravity and IBUs, is handled separately, in
      // Recipe::impl::kettleSugars().)
      //
      if (fermentable->isExistingSugar()) {
         ret.existingSugars_all_kg += fermentableAddition->equivSucrose_kg();
         ret.existingSugars_nonFermentable_kg += fermentableAddition->equivSucrose_kg() * unfermentableShare;
         if (fermentableAddition->stage() == RecipeAddition::Stage::Fermentation) {
            ret.existingSugarsAddedInFermenter_all_kg += fermentableAddition->equivSucrose_kg();
            ret.existingSugarsAddedInFermenter_nonFermentable_kg +=
               fermentableAddition->equivSucrose_kg() * unfermentableShare;
         }
      } else {
         ret.sugarsFromStarch_all_kg += fermentableAddition->equivSucrose_kg();
         ret.sugarsFromStarch_nonFermentable_kg += fermentableAddition->equivSucrose_kg() * unfermentableShare;
      }
   }

   return ret;
}



//====================================Helpers===========================================

template<class StepOwnerClass>
int Recipe::renumberAdditionSteps(QVector<std::optional<int>> const & oldToNew) {
   RecipeAddition::Stage stage;
   if constexpr (std::is_same_v<StepOwnerClass, Mash>) {
      stage = RecipeAddition::Stage::Mash;
   } else if constexpr (std::is_same_v<StepOwnerClass, Boil>) {
      stage = RecipeAddition::Stage::Boil;
   } else {
      static_assert(std::is_same_v<StepOwnerClass, Fermentation>);
      stage = RecipeAddition::Stage::Fermentation;
   }

   // As for correctAdditionSteps, this should not create a new version of the Recipe (and the change to the steps that
   // caused it will already have done so if it needed to)
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   return this->pimpl->renumberStepsFor(this->fermentableAdditions(), stage, oldToNew) +
          this->pimpl->renumberStepsFor(this->hopAdditions        (), stage, oldToNew) +
          this->pimpl->renumberStepsFor(this->miscAdditions       (), stage, oldToNew) +
          this->pimpl->renumberStepsFor(this->yeastAdditions      (), stage, oldToNew);
}

template<class StepOwnerClass>
void StepRenumbering::stepsRenumbered(int const stepOwnerId, QVector<std::optional<int>> const & oldToNew) {
   // If the step owner isn't stored in the DB yet, no Recipe can be using it
   if (stepOwnerId <= 0) {
      return;
   }

   std::function<bool(Recipe *)> usesStepOwner;
   if constexpr (std::is_same_v<StepOwnerClass, Mash>) {
      usesStepOwner = [stepOwnerId](Recipe * recipe) { return recipe->getMashId() == stepOwnerId; };
   } else if constexpr (std::is_same_v<StepOwnerClass, Boil>) {
      usesStepOwner = [stepOwnerId](Recipe * recipe) { return recipe->getBoilId() == stepOwnerId; };
   } else {
      static_assert(std::is_same_v<StepOwnerClass, Fermentation>);
      usesStepOwner = [stepOwnerId](Recipe * recipe) { return recipe->getFermentationId() == stepOwnerId; };
   }

   // A Mash (and, in principle, a Boil or Fermentation) can be shared between Recipes, so we need to check them all
   for (auto recipe : ObjectStoreWrapper::findAllMatching<Recipe>(usesStepOwner)) {
      recipe->renumberAdditionSteps<StepOwnerClass>(oldToNew);
   }
   return;
}
template void StepRenumbering::stepsRenumbered<Mash        >(int const stepOwnerId, QVector<std::optional<int>> const & oldToNew);
template void StepRenumbering::stepsRenumbered<Boil        >(int const stepOwnerId, QVector<std::optional<int>> const & oldToNew);
template void StepRenumbering::stepsRenumbered<Fermentation>(int const stepOwnerId, QVector<std::optional<int>> const & oldToNew);

int Recipe::correctAdditionSteps() {
   // Correcting a step should not create a new version of the Recipe
   RecipeUtils::SuspendRecipeVersioning suspendRecipeVersioning;

   int const numCorrected{
      this->pimpl->correctStepsFor(this->fermentableAdditions()) +
      this->pimpl->correctStepsFor(this->hopAdditions        ()) +
      this->pimpl->correctStepsFor(this->miscAdditions       ()) +
      this->pimpl->correctStepsFor(this->yeastAdditions      ())
   };
   return numCorrected;
}

Recipe::BoilAdditionTiming Recipe::boilAdditionTiming(RecipeAddition const & addition) const {
   BoilAdditionTiming timing;
   if (addition.stage() != RecipeAddition::Stage::Boil) {
      // It's a coding error to call this function for a non-boil addition
      qCritical() << Q_FUNC_INFO << "Called for non-boil addition" << addition;
      return timing;
   }

   auto const boil = this->boil();
   double const boilTime_mins = boil ? boil->boilTime_mins() : Boil::default_boilTime_mins;
   std::optional<double> const addAtTime_mins = addition.addAtTime_mins();
   std::optional<int>    const step           = addition.step();

   //
   // If we can't relate the addition to a step of the boil, the best we can do is to assume it's in the boil proper,
   // with addAtTime_mins measured back from the end of the boil, and no time meaning the start of the boil.
   //
   // A multi-week addAtTime is not time spent in the boil, and +infinity is the whole boil rather than "gravity at
   // flameout".  NaN and a non-positive boil contribute nothing.
   auto const minutesInBoil = [&](double const requested) {
      if (std::isnan(requested) || !std::isfinite(boilTime_mins) || boilTime_mins <= 0.0) {
         return 0.0;
      }
      return std::clamp(requested, 0.0, boilTime_mins);
   };
   auto const boilProperOnly = [&]() {
      timing.boilProper_mins = minutesInBoil(addAtTime_mins.value_or(boilTime_mins));
      return timing;
   };

   if (!boil || !step) {
      return boilProperOnly();
   }

   auto const boilSteps = boil->boilSteps();
   int const numBoilSteps = boilSteps.size();
   if (*step < 1 || *step > numBoilSteps) {
      qWarning() <<
         Q_FUNC_INFO << "Addition" << addition << "has boil step #" << *step << "but boil only has" << numBoilSteps <<
         "steps";
      return boilProperOnly();
   }

   // Remember RecipeAddition steps are numbered from 1, but lists are indexed from 0
   int const stepIndex = *step - 1;
   auto const phases = Boil::stepPhases(boilSteps);
   int lastBoilProperIndex = -1;
   for (int ii = 0; ii < numBoilSteps; ++ii) {
      if (phases[ii] == Boil::StepPhase::BoilProper) {
         lastBoilProperIndex = ii;
      }
   }
   if (lastBoilProperIndex < 0) {
      // No step of the boil is a boil proper, so we can't really make sense of the steps
      return boilProperOnly();
   }

   auto const & additionStep = boilSteps[stepIndex];
   std::optional<double> const stepLength_mins = additionStep->stepTime_mins();

   if (stepIndex > lastBoilProperIndex) {
      //
      // Addition is after the end of the boil proper -- eg flameout, whirlpool or hop stand.  So no time in the boil,
      // and addAtTime_mins is time before the end of this post-boil step.  No time means start of the step.
      //
      // Per dotBeer (and BeerJSON), a step's ramp time is the time that passes _before_ the step begins (see
      // Boil::postBoilProfile).  So, eg, a hop stand addition with no time, in a step with a ramp time, is made once
      // the wort has got to the step's start temperature, ie at the end of the ramp.  If addAtTime_mins is greater
      // than the length of the step (but not greater than the length of the step plus its ramp time), then the
      // addition is made during the ramp.
      //
      timing.postBoil = true;
      timing.boilProper_mins = 0.0;

      auto const rampTime_mins = [](auto const & boilStep) {
         return std::max(0.0, boilStep->rampTime_mins().value_or(0.0));
      };
      double const additionStepRampTime_mins = rampTime_mins(additionStep);

      // NB: This is negative if the addition is made during the ramp before the step
      double minsIntoStep = 0.0;
      if (addAtTime_mins) {
         timing.untilEndOfStep_mins = *addAtTime_mins;
         if (stepLength_mins) {
            minsIntoStep = std::max(-additionStepRampTime_mins, *stepLength_mins - *addAtTime_mins);
         }
      } else {
         timing.untilEndOfStep_mins = stepLength_mins;
      }

      timing.afterFlameout_mins = additionStepRampTime_mins + minsIntoStep;
      for (int ii = lastBoilProperIndex + 1; ii < stepIndex; ++ii) {
         timing.afterFlameout_mins += rampTime_mins(boilSteps[ii]) + boilSteps[ii]->stepTime_mins().value_or(0.0);
      }

      // Time remaining in the hot wort is the rest of this step plus all subsequent steps (including their ramps)
      timing.postBoilRemaining_mins = timing.untilEndOfStep_mins;
      for (int ii = stepIndex + 1; ii < numBoilSteps && timing.postBoilRemaining_mins; ++ii) {
         auto const subsequentStepLength_mins = boilSteps[ii]->stepTime_mins();
         if (subsequentStepLength_mins) {
            *timing.postBoilRemaining_mins += rampTime_mins(boilSteps[ii]) + *subsequentStepLength_mins;
         } else {
            timing.postBoilRemaining_mins = std::nullopt;
         }
      }

      // If the addition has an explicit duration (eg the steep time of a BeerXML aroma hop), it can't be in the hot
      // wort for longer than that.
      if (auto const duration_mins = addition.duration_mins(); duration_mins) {
         timing.postBoilRemaining_mins = timing.postBoilRemaining_mins ?
            std::min(*timing.postBoilRemaining_mins, *duration_mins) : *duration_mins;
      }
      return timing;
   }

   //
   // Addition is before or during the boil proper.  The time spent in the boil proper is the time from the addition to
   // the end of this step (if this step is boil proper) plus the length of any subsequent boil proper steps.
   //
   // If the addition is in a step before the boil proper (eg first wort hops added during the ramp up to the boil)
   // then the time in the boil proper is just the length of the boil proper.
   //
   double subsequentBoilProper_mins = 0.0;
   for (int ii = stepIndex + 1; ii <= lastBoilProperIndex; ++ii) {
      if (phases[ii] == Boil::StepPhase::BoilProper) {
         subsequentBoilProper_mins += boilSteps[ii]->stepTime_mins().value_or(0.0);
      }
   }
   if (phases[stepIndex] == Boil::StepPhase::BoilProper) {
      timing.boilProper_mins = minutesInBoil(
         // No time means start of the step
         addAtTime_mins.value_or(stepLength_mins.value_or(0.0)) + subsequentBoilProper_mins
      );
   } else {
      timing.boilProper_mins = minutesInBoil(subsequentBoilProper_mins);
   }
   return timing;
}

double Recipe::ibuFromHopAddition(RecipeAdditionHop const & hopAddition) const {
   return this->ibuBreakdownFromHopAddition(hopAddition).total();
}

Ibu::Breakdown Recipe::ibuBreakdownFromHopAddition(RecipeAdditionHop const & hopAddition) const {
   auto const ibus = this->pimpl->ibuBreakdown(hopAddition, this->pimpl->ibuContext());

   // Note which formula we used
   this->pimpl->m_ibuFormula = IbuMethods::formula;

   return ibus;
}

QList<QString> Recipe::getFermentableAdditionNameAndAmounts() const {
   QList<QString> result;
   for (auto const & fermentableAddition : this->fermentableAdditions()) {
      if (fermentableAddition->stage() == RecipeAddition::Stage::Mash) {
         static QString const format {"%1 %2"};
         result.append(
            format.arg(Measurement::displayAmount(fermentableAddition->amount(), 1))
                  .arg(fermentableAddition->fermentable()->name())
         );
      }
   }
   return result;
}

QList<QString> Recipe::getHopAdditionNameAndAmounts(bool const firstWort) const {
   QList<QString> result;
   auto const boil = this->boil();
   for (auto const & hopAddition : this->hopAdditions()) {
      if (firstWort == hopAddition->isFirstWort(boil.get())) {
         static QString const format {"%1 %2"};
         result.append(
            format.arg(Measurement::displayAmount(hopAddition->amount(), 1))
                  .arg(hopAddition->hop()->name())
         );
      }
   }
   return result;
}

QList<QString> Recipe::getInfusionWaterToHeat() const {
   QList<QString> result;

   auto const mash{ this->mash() };
   if (mash) {
      for (auto const & mashStep : mash->mashSteps()) {
         // Only infusion (including sparge) steps add water that needs heating
         if (!mashStep->isInfusion()) {
            continue;
         }
         result.append(
            tr("%1 water to %2").arg(
               Measurement::displayAmount(Measurement::Amount{mashStep->amount_l(), Measurement::Units::liters}, 1)
            ).arg(
               Measurement::displayAmount(
                  Measurement::Amount{mashStep->infuseTemp_c().value_or(mashStep->startTemp_c()),
                                      Measurement::Units::celsius}, 1
               )
            )
         );
      }
   }

   //
   // If the brewer heats their water in a hot liquor tank, whatever it can't drain also has to be heated.  This is lost
   // once, however many infusions are drawn from the tank, so it is a separate entry rather than being added to any
   // one infusion.  As with the other vessels, we only count the HLT if it is used, ie has a volume.
   //
   if (!result.isEmpty()) {
      auto const equipment = this->equipment();
      if (equipment && equipment->hltVolume_l() > 0.0 && equipment->hltLoss_l() > 0.0) {
         result.append(
            tr("plus %1 extra, which will stay in the hot liquor tank").arg(
               Measurement::displayAmount(Measurement::Amount{equipment->hltLoss_l(), Measurement::Units::liters}, 1)
            )
         );
      }
   }
   return result;
}


//==========================Accept changes from ingredients====================

void Recipe::acceptChangeToContainedObject(QMetaProperty prop, QVariant val) {
   // This tells us which object sent us the signal
   QObject * signalSender = this->sender();
   if (!signalSender) {
      qDebug() << Q_FUNC_INFO << "No sender";
      return;
   }

   QString signalSenderClassName = signalSender->metaObject()->className();
   QString propName = prop.name();
   qDebug() <<
      Q_FUNC_INFO << "Signal received from " << signalSenderClassName << ": changed" << propName << "to" << val;;

   //
   // If it's the equipment that changed then we have some extra stuff to do...
   //
   //
   // If our mash is set to adjust automatically, changes to the equipment or boil (eg pre-boil size) mean it might need
   // adjusting, as do changes to some of the mash's own fields.
   //
   // For the mash steps, there are two cases:
   //   - Steps being added, removed or re-ordered is handled here.  We get the same "steps" property change signal
   //     from the Mash for this as for a change to one of the steps, but with the new number of steps as the value
   //     (see OwnedSet::emitSetChanged) rather than an invalid QVariant (see OwnedSet::acceptItemChange).
   //   - A change to a step is handled in Mash::acceptSetMemberChange, because that is where we still know which
   //     property of which step changed.  Not all changes should trigger an adjustment: in particular, we don't want
   //     to be triggered by the changes the adjustment itself makes.
   // In neither case do we want to adjust the mash while results are being written to it (see
   // MashAutoAdjuster::isApplying).
   //
   if (qobject_cast<Equipment *>(signalSender) || qobject_cast<Boil *>(signalSender)) {
      this->scheduleMashAutoAdjust();
   } else if (qobject_cast<Mash *>(signalSender)) {
      if (propName == *PropertyNames::Mash::keptInSync            ||
          propName == *PropertyNames::Mash::grainTemp_c           ||
          propName == *PropertyNames::Mash::initialTunTemp_c) {
         this->scheduleMashAutoAdjust();
      } else if (propName == *PropertyNames::StepOwnerBase::steps && val.isValid() &&
                 !MashAutoAdjuster::isApplying()) {
         this->scheduleMashAutoAdjust();
      }
   }

   //
   // NB: We used to set our boil's pre-boil size here whenever the equipment's kettleBoilSize_l changed.  We no longer
   // do this, because it ignored the boil time (see Equipment::defaultPreBoilSize_l), whether the boil was locked or
   // shared with other recipes, and whether the user had deliberately chosen a different pre-boil size for this recipe.
   // Instead, when the user saves changes to equipment, EquipmentEditor offers to update the batch size and pre-boil
   // size of the recipes using it -- see EquipmentEditor::offerToUpdateRecipeSizes.
   //
   if (Equipment const * equipment = qobject_cast<Equipment *>(signalSender)) {
      qDebug() << Q_FUNC_INFO << "Equipment #" << equipment->key() << "(ours=" << this->m_equipmentId << ")";
      Q_ASSERT(equipment->key() == this->m_equipmentId);
   }

   //
   // ...but in general we just recalculate everything rather than try to work out whether the particular change to the
   // Hop, RecipeAdditionHop, Fermentable, RecipeAdditionFermentable, Mash, Boil, etc would make a difference to our
   // calculated fields.  This is marginally inefficient, but considerably simplifies the code here.
   //
   this->recalcIfNeeded(signalSenderClassName);

   return;
}

template<class Owned> void Recipe::acceptChange(QMetaProperty prop, QVariant val) {
   QObject * sender = this->sender();
   Owned * item = static_cast<Owned *>(sender);
   this->ownedSetFor<Owned>().acceptItemChange(*item, prop, val);

   //
   // If, say, a RecipeAdditionHop now refers to a different Hop (eg because two Hops were merged), then we need to know
   // about changes to the new Hop.  (We don't know here what the old Hop was, so we stay connected to it.  The worst this
   // can do is make us do a recalculation we didn't need.)
   //
   if constexpr (std::is_base_of_v<RecipeAddition, Owned>) {
      if (prop.name() == PropertyNames::IngredientAmount::ingredientId) {
         this->pimpl->connectSignalForAdditionIngredient(*item);
      }
   }

   QString signalSenderClassName = sender->metaObject()->className();
   this->recalcIfNeeded(signalSenderClassName);
   return;
}

void Recipe::acceptChangeToRecipeAdditionFermentable(QMetaProperty prop, QVariant val) { this->acceptChange<RecipeAdditionFermentable>(prop, val); return; }
void Recipe::acceptChangeToRecipeAdditionHop        (QMetaProperty prop, QVariant val) { this->acceptChange<RecipeAdditionHop        >(prop, val); return; }
void Recipe::acceptChangeToRecipeAdditionMisc       (QMetaProperty prop, QVariant val) { this->acceptChange<RecipeAdditionMisc       >(prop, val); return; }
void Recipe::acceptChangeToRecipeAdditionYeast      (QMetaProperty prop, QVariant val) { this->acceptChange<RecipeAdditionYeast      >(prop, val); return; }
void Recipe::acceptChangeToBrewLog                  (QMetaProperty prop, QVariant val) { this->acceptChange<BrewLog                  >(prop, val); return; }
void Recipe::acceptChangeToInstruction              (QMetaProperty prop, QVariant val) { this->acceptChange<Instruction              >(prop, val); return; }

double Recipe::postMashAdditionVolume_l() const {
   double postMashAdditionVolume_l = 0.0;
   for (auto const & fermentableAddition : this->fermentableAdditions()) {
      //
      // We only care about fermentables added to the Mash
      //
      if (fermentableAddition->stage() != RecipeAddition::Stage::Mash) {
         continue;
      }

      //
      // The volume an addition adds is its mass divided by its density.  For something measured by volume (eg liquid
      // extract in liters), this is just the volume, since RecipeAdditionFermentable::mass_kg() uses the same density
      // to get from volume to mass.
      //
      switch (auto const & fermentable = fermentableAddition->fermentable();
              fermentable->type()) {
         case Fermentable::Type::Extract:
         case Fermentable::Type::Sugar:
         case Fermentable::Type::Dry_Extract:
            postMashAdditionVolume_l += fermentableAddition->mass_kg() / fermentable->typicalDensity_kgL();
            break;

         // .:TBD:. For other types of Fermentable, we assume there is nothing to do, but maybe we should look again at
         // high sugar content items such as juice and honey.
         case Fermentable::Type::Grain:
         case Fermentable::Type::Other_Adjunct:
         case Fermentable::Type::Fruit:
         case Fermentable::Type::Juice:
         case Fermentable::Type::Honey:
            break;

         // NB: No default case as all should be explicitly covered above, and we want compiler to warn us if we missed
         // something.
      }
   }

   return postMashAdditionVolume_l;
}

double Recipe::effectiveTopUpPreBoil_l() const {
   if (this->m_topUpPreBoil_l && *this->m_topUpPreBoil_l > 0.0) {
      return *this->m_topUpPreBoil_l;
   }

   //
   // NB: If there is grain but no mash water, it's probably because the user hasn't yet set up the mash, so we
   // shouldn't assume anything about topping up.
   //
   auto const mash = this->mash();
   bool const hasMashWater = mash && mash->totalMashWater_l() > 0.0;
   if (hasMashWater || this->grainsInMash_kg() > 0.0) {
      return 0.0;
   }
   return std::max(0.0, this->pimpl->boilSizeInLitersOr(0.0) - this->postMashAdditionVolume_l());
}

std::optional<double> Recipe::gravityBeforePreBoilTopUp_sg() const {
   double const wort_l = this->targetCollectedWortVol_l();
   if (!this->mash() || this->topUpPreBoil_l().value_or(0.0) <= 0.0 || this->grainsInMash_kg() <= 0.0 || wort_l <= 0.0) {
      return std::nullopt;
   }
   return Algorithms::WortComposition::fromExtractAndVolume(this->pimpl->kettleSugars().fromMash_kg, wort_l).sg();
}

double Recipe::targetCollectedWortVol_l() const {

   double const boilSize_liters = this->pimpl->boilSizeInLitersOr(0.0);

   // Need to account for extract/sugar volume also.
   double const postMashAdditionVolume_l = this->postMashAdditionVolume_l();

   //
   // NB: We don't use effectiveTopUpPreBoil_l() here because, if there's no water in the mash yet, that can assume all
   // the water gets added to the kettle, whereas we are trying to work out how much needs to go in the mash.
   //
   double const topUpPreBoil_l = this->topUpPreBoil_l().value_or(0.0);

   //
   // NOTE: We used to subtract Equipment::getLauteringDeadspaceLoss_l() here.  But this is the wrong way round: wort
   // that is lost in the mash/lauter tun means we need to collect _more_ from the mash, not less.  (The old Mash Wizard then
   // added the loss back on when working out sparge water, so the two cancelled out, and the loss was never actually
   // allowed for.  Thus the pre-boil volume came out short by the amount of the loss.)  Now, this function is about
   // what reaches the kettle, and targetTotalMashVol_l adds on the losses.
   //
   double const returnValue = boilSize_liters - topUpPreBoil_l - postMashAdditionVolume_l;

   qDebug() <<
      Q_FUNC_INFO << "boilSize_liters:" << boilSize_liters << ", postMashAdditionVolume_l:" <<
      postMashAdditionVolume_l << ", topUpPreBoil_l:" << topUpPreBoil_l << ", returnValue:" << returnValue;

   if (returnValue < 0.0) {
      //
      // This probably means we couldn't determine boil size, but, in any case, it doesn't make sense to return a
      // negative value.
      //
      return 0.0;
   }

   return returnValue;
}

double Recipe::targetTotalMashVol_l() const {
   double const targetCollectedWortVol_l = this->targetCollectedWortVol_l();

   bool const hasEquipment = this->equipment() ? true : false;
   double const absorption_lKg =
      hasEquipment ?
         equipment()->grainAbsorption_LKg().value_or(Equipment::default_grainAbsorption_LKg) :
         PhysicalConstants::grainAbsorption_Lkg;
   double const lauteringDeadspaceLoss_l = hasEquipment ? this->equipment()->getLauteringDeadspaceLoss_l() : 0.0;

   double const grainsInMash_kg = this->grainsInMash_kg();

   //
   // NB: We do not add on Equipment::foundationVolume_l here, because it is recovered with the wort.  See
   // comments in model/Equipment.h.
   //
   double const returnValue = targetCollectedWortVol_l + absorption_lKg * grainsInMash_kg + lauteringDeadspaceLoss_l;
   qDebug() <<
      Q_FUNC_INFO << "targetCollectedWortVol_l:" << targetCollectedWortVol_l << ", absorption_lKg:" <<
      absorption_lKg << ", grainsInMash_kg:" << grainsInMash_kg << ", lauteringDeadspaceLoss_l:" <<
      lauteringDeadspaceLoss_l << ", returnValue:" << returnValue;
   return returnValue;
}

std::optional<double> Recipe::mashWaterShortfall_l() const {
   auto const mash = this->mash();
   auto const boil = this->boil();
   if (!mash || !boil || !boil->preBoilSize_l() || this->grainsInMash_kg() <= 0.0) {
      return std::nullopt;
   }
   return this->targetTotalMashVol_l() - mash->totalMashWater_l();
}

std::optional<double> Recipe::batchSizeShortfall_l() const {
   double const target_l = this->batchSize_l();
   if (target_l <= 0.0) {
      return std::nullopt;
   }
   double const shortfall_l = target_l - this->finalVolume_l();
   if (std::abs(shortfall_l) <= Recipe::volumeTolerance * target_l) {
      return std::nullopt;
   }
   return shortfall_l;
}

double Recipe::kettleHopAbsorption_l(Equipment const * equipment) const {
   return this->pimpl->hopAbsorptionAtStage_l(equipment, RecipeAddition::Stage::Boil);
}

double Recipe::dryHopAbsorption_l(Equipment const * equipment) const {
   return this->pimpl->hopAbsorptionAtStage_l(equipment, RecipeAddition::Stage::Fermentation);
}

double Recipe::kettleLoss_l() const {
   auto const equipment = this->equipment();
   return equipment ? equipment->kettleTrubChillerLoss_l() + this->kettleHopAbsorption_l(equipment.get()) : 0.0;
}

double Recipe::defaultPreBoilSize_l(Equipment const & equipment, std::optional<double> const batchSize_l) const {
   // See comment in Equipment::defaultPreBoilSize_l for why we pass in the boil time
   auto const boil = this->boil();
   double const boilTime_mins = boil ? boil->boilTime_mins() : Boil::default_boilTime_mins;
   double preBoilSize_l =
      equipment.defaultPreBoilSize_l(boilTime_mins, this->topUpPreFermentation_l().value_or(0.0)) +
      this->kettleHopAbsorption_l(&equipment);
   if (batchSize_l) {
      preBoilSize_l += *batchSize_l - equipment.fvBatchSize_l();
   }
   return std::max(preBoilSize_l, 0.0);
}

Recipe::PreBoilSizeForNewBatchSize Recipe::preBoilSizeForNewBatchSize_l(double const newBatchSize_l) const {
   using Blocker = PreBoilSizeForNewBatchSize::Blocker;
   auto const boil = this->boil();
   if (!boil || !boil->preBoilSize_l()) {
      return {};
   }

   // Same tolerance as updatePreBoilSizeForKettleHops
   static constexpr double tolerance_l = 0.001;
   double const change_l = newBatchSize_l - this->batchSize_l();
   if (std::abs(change_l) < tolerance_l) {
      return {};
   }

   Blocker blocker = Blocker::None;
   if (this->locked() || RecipeUtils::lockReason(*boil) != RecipeUtils::LockReason::NotLocked) {
      blocker = Blocker::Locked;
   } else if (RecipeUtils::recipesUsing(*boil).size() != 1) {
      blocker = Blocker::Shared;
   }
   if (blocker != Blocker::None) {
      qInfo() <<
         Q_FUNC_INFO << "Not updating pre-boil size of" << (blocker == Blocker::Locked ? "locked" : "shared") <<
         *boil << "for change of batch size on Recipe #" << this->key();
      return {.newPreBoilSize_l = std::nullopt, .blocker = blocker};
   }

   return {.newPreBoilSize_l = std::max(*boil->preBoilSize_l() + change_l, 0.0), .blocker = Blocker::None};
}

void Recipe::updatePreBoilSizeForKettleHops() {
   double const oldAbsorption_l = this->pimpl->m_kettleHopAbsorption_l;
   double const newAbsorption_l = this->kettleHopAbsorption_l();
   this->pimpl->m_kettleHopAbsorption_l = newAbsorption_l;

   // Same tolerance as EquipmentEditor::offerToUpdateRecipeSizes
   static constexpr double tolerance_l = 0.001;
   auto same = [](double const lhs, double const rhs) { return std::abs(lhs - rhs) < tolerance_l; };

   auto const equipment = this->equipment();
   auto const boil      = this->boil();
   if (this->m_uninitializedCalcs || !equipment || !boil || !boil->preBoilSize_l() ||
       same(oldAbsorption_l, newAbsorption_l)) {
      return;
   }
   if (this->locked() ||
       RecipeUtils::lockReason(*boil) != RecipeUtils::LockReason::NotLocked ||
       RecipeUtils::recipesUsing(*boil).size() != 1) {
      qDebug() << Q_FUNC_INFO << "Not updating pre-boil size of locked or shared" << *boil;
      return;
   }

   //
   // If the pre-boil size is the equipment's default without any allowance for kettle hops, that's also one we
   // calculated (eg because the recipe was created, or its equipment set, before the hops were added, or before we
   // allowed for hop absorption).
   //
   // The equipment's default is for its default batch size.  If the user has changed the recipe's batch size, the
   // pre-boil size will have moved with it (see preBoilSizeForNewBatchSize_l), so we also check against the default
   // adjusted for our batch size.  (We check the unadjusted default too, for recipes whose batch size was changed
   // before we moved the pre-boil size with it.)
   //
   double const equipmentDefault_l =
      equipment->defaultPreBoilSize_l(boil->boilTime_mins(), this->topUpPreFermentation_l().value_or(0.0));
   double const batchSizeAdjustment_l = this->batchSize_l() - equipment->fvBatchSize_l();
   double const currentPreBoil_l   = *boil->preBoilSize_l();
   std::optional<double> calculatedBase_l;
   for (double const base_l : {equipmentDefault_l + batchSizeAdjustment_l, equipmentDefault_l}) {
      if (same(currentPreBoil_l, base_l + oldAbsorption_l) || same(currentPreBoil_l, base_l)) {
         calculatedBase_l = base_l;
         break;
      }
   }
   if (!calculatedBase_l) {
      return;
   }

   double const newPreBoil_l = *calculatedBase_l + newAbsorption_l;
   if (!same(currentPreBoil_l, newPreBoil_l)) {
      qInfo() <<
         Q_FUNC_INFO << "Recipe #" << this->key() << ": kettle hop absorption now" << newAbsorption_l << "l (was" <<
         oldAbsorption_l << "l), so updating pre-boil size from" << currentPreBoil_l << "to" << newPreBoil_l;
      boil->setPreBoilSize_l(newPreBoil_l);
   }
   return;
}

double Recipe::targetStrikeWater_l(double const mashThickness_LKg) const {
   double const strikeWaterAllowance_l = this->equipment() ? this->equipment()->strikeWaterAllowance_l() : 0.0;
   return mashThickness_LKg * this->grainsInMash_kg() + strikeWaterAllowance_l;
}

std::optional<double> Recipe::mashThicknessForStrikeWater_LKg(double const strikeWater_l) const {
   double const grainsInMash_kg = this->grainsInMash_kg();
   if (grainsInMash_kg <= 0.0) {
      return std::nullopt;
   }
   double const strikeWaterAllowance_l = this->equipment() ? this->equipment()->strikeWaterAllowance_l() : 0.0;
   return (strikeWater_l - strikeWaterAllowance_l) / grainsInMash_kg;
}

double Recipe::mashTunHeatCapacity_kcalC() const {
   if (auto const equipment = this->equipment()) {
      return equipment->mashVesselHeatCapacity_kcalC().value_or(0.0);
   }
   return 0.0;
}

double Recipe::mashTunTemp_c() const {
   if (auto const mash = this->mash()) {
      return mash->initialTunTemp_c().value_or(mash->grainTemp_c());
   }
   return 20.0;
}

void Recipe::hardDeleteOwnedEntities() {
   this->m_fermentableAdditions.doHardDeleteOwnedEntities();
   this->m_hopAdditions        .doHardDeleteOwnedEntities();
   this->m_miscAdditions       .doHardDeleteOwnedEntities();
   this->m_yeastAdditions      .doHardDeleteOwnedEntities();
   this->m_brewLogs            .doHardDeleteOwnedEntities();
   this->m_instructions        .doHardDeleteOwnedEntities();

   return;
}

void Recipe::hardDeleteOrphanedEntities() {
   //
   // Strictly a Recipe does not own its Mash, Boil or Fermentation.  However, if our Mash/Boil/Fermentation does not
   // have a name and is not used by any other Recipe, then we want to delete it, on the grounds that it's not one the
   // user intended to reuse across multiple Recipes.
   //
   // However, if we try to just delete the Mash/etc in Recipe::hardDeleteOwnedEntities(), we'd get a foreign key
   // constraint violation error from the DB as, at that point, the Mash ID is still referenced by this Recipe.
   // (Unsetting the Mash ID in the Recipe record would be a bit tricky as we'd have to set it to NULL rather than just,
   // say, -1 as, otherwise we'll get a different foreign key constraint violation error (because the DB can't find a
   // Mash/etc row with ID -1!).)
   //
   // At this point, however, the Recipe record has been removed from the database, so we can safely delete any
   // orphaned Mash/etc record.
   //
   this->pimpl->hardDeleteOrphanedStepOwner<Mash        >();
   this->pimpl->hardDeleteOrphanedStepOwner<Boil        >();
   this->pimpl->hardDeleteOrphanedStepOwner<Fermentation>();
   return;
}

// Boilerplate code for FolderPropertyBase
FOLDER_BASE_COMMON_CODE(Recipe)