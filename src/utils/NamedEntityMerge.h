/*======================================================================================================================
 * utils/NamedEntityMerge.h is part of Brewtarget, and is copyright the following authors 2026-2027:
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
#ifndef UTILS_NAMEDENTITYMERGE_H
#define UTILS_NAMEDENTITYMERGE_H
#pragma once

#include <memory>
#include <optional>

#include <QList>
#include <QString>
#include <QStringList>

#include "utils/BtStringConst.h"

/**
 * \brief Functions for merging two or more records (eg because they are the same hop from two different sources).
 *
 *        These are separate from the UI code (see \c CommonContextMenus::mergeItems and \c MergeDialog) so that we can
 *        unit test them.
 *
 *        The sequence is:
 *           - Call \c chooseWhichToKeep, which puts the item that we will keep at the start of the list
 *           - Call \c fieldsThatDiffer to find out what choices the user has
 *           - Call \c merge with what the user chose
 *
 *        Implementations are in the .cpp file, with explicit instantiations for all the classes we allow to be merged:
 *        \c Boil, \c Equipment, \c Fermentable, \c Fermentation, \c Hop, \c Mash, \c Misc, \c Style, \c Water, \c
 *        Yeast.
 */
namespace NamedEntityMerge {

   /**
    * \brief Something that is not the same on all the items to be merged, along with what we need to know to show it to
    *        the user.  (Deliberately not templated on the type of item, so that the UI code doesn't have to be.)
    */
   struct Field {
      BtStringConst const * propertyName;

      //! What to call this field when we show it to the user
      QString label;

      /**
       * What to show the user as the value of this field on each item (in the same order as the items).  This is plain
       * text, but can be more than one line.
       */
      QStringList values;

      //! Index of the item whose value we suggest using
      qsizetype suggested;

      //! \c true if this is a text field, and thus the user can supply some other value for it
      bool isText = false;

      /**
       * Some fields only make sense together, eg the minimum and maximum of a range.  We should not allow the user to
       * take one of these from one item and the other from another.  Fields with the same (non-zero) value here have to
       * be taken from the same item.  Such fields are always next to each other in the list we return.
       */
      int linkedGroup = 0;
   };

   /**
    * \brief What to use for one of the fields that differ
    */
   struct Choice {
      BtStringConst const * propertyName;

      //! Index of the item whose value we should use.  Ignored if \c text is set.
      qsizetype item = 0;

      //! For a text field only, the value to use if it's not the one from any of the items
      std::optional<QString> text = std::nullopt;
   };

   /**
    * \brief Decide which item to keep when we merge them, by sorting the list so that the one to keep is first.
    *
    *        A locked item can't be deleted, so we have to keep it.  Otherwise, we keep whichever item is used in the
    *        most recipes.  If two items are used in the same number of recipes, we prefer the newer one (ie the one with
    *        the higher ID).
    *
    *        The order of the other items matters too, as we use it in \c fieldsThatDiffer to decide which value to suggest.
    *
    *        This is mostly invisible to the user, as we can take each field from whichever item they like.
    */
   template<class NE> void chooseWhichToKeep(QList<std::shared_ptr<NE>> & items);

   /**
    * \brief The fields that differ between items, and that the user should thus know about before we merge them.
    *
    *        This is what \c NamedEntity::getPropertiesThatDiffer gives us, plus some things which that function
    *        deliberately ignores, because they should not stop two items from being treated as the same when we are
    *        importing (see \c ModelPropertyTests for details), but which would nonetheless be lost in a merge.  We
    *        leave out anything where the difference is too small to show up in what we would display.
    *
    *        For each field, we suggest using the value from the first item where it is not blank.
    *
    * \param items Should already have been sorted by \c chooseWhichToKeep
    */
   template<class NE> [[nodiscard]] QList<Field> fieldsThatDiffer(QList<std::shared_ptr<NE>> const & items);

   /**
    * \return The total number of fields we compare in \c fieldsThatDiffer, ie the most that it could return
    */
   template<class NE> [[nodiscard]] qsizetype numFieldsCompared();

   /**
    * \return The number of recipes that use at least one of the items, and so will use the merged one.  (This can be less
    *         than the sum of \c numRecipesUsedIn for each item, as a recipe might use more than one of them.)
    */
   template<class NE> [[nodiscard]] qsizetype numRecipesUsingAny(QList<std::shared_ptr<NE>> const & items);

   /**
    * \brief Merge items by updating the first one with the values that have been chosen, making everything that uses
    *        any of the others use the first one instead, and then (soft) deleting the others.
    *
    *        If the items are mashes, and the one we keep ends up being used by more than one recipe, then we turn off
    *        \c Mash::keptInSync on it.
    *
    *        Everything is done in one DB transaction.  If there is a problem writing to the DB, then we'll tell the
    *        user about it in the usual way (see \c Database::tellUserAboutWriteFailure).
    *
    *        This never creates new versions of recipes, even if they have been brewed.  What we are changing is our
    *        record of an ingredient (etc), not which ingredient the recipe uses.  Moreover, a new version would be a
    *        copy of the recipe from before the change, and would thus still be using an item we are about to delete.
    *
    * \param items   The first of these is the one we'll keep
    * \param choices Any field that differs but is not in this list will be left as it is on the first item.  If the
    *                first item is locked then we can't change it, so this list needs to be empty.
    *
    * \return \c true if the merge succeeded.  \c false if it did not, in which case nothing in the DB is changed.
    *         (This is either because there was a problem writing to the DB or because of something being locked.)
    */
   template<class NE> [[nodiscard]] bool merge(QList<std::shared_ptr<NE>> const & items,
                                               QList<Choice> const & choices = {});
}

#endif