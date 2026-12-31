/*======================================================================================================================
 * utils/NamedEntityMerge.h is part of Brewtarget, and is copyright the following authors 2026:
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

#include <QList>
#include <QString>

#include "utils/BtStringConst.h"

/**
 * \brief Functions for merging two records (eg because they are the same hop from two different sources).
 *
 *        These are separate from the UI code (see \c CommonContextMenus::mergeItems) so that we can unit test them.
 *
 *        Implementations are in the .cpp file, with explicit instantiations for all the classes we allow to be merged:
 *        \c Boil, \c Equipment, \c Fermentable, \c Fermentation, \c Hop, \c Mash, \c Misc, \c Style, \c Water, \c Yeast.
 */
namespace NamedEntityMerge {

   /**
    * \brief Decide which of two items to keep when we merge them, swapping the two parameters if necessary.
    *
    *        A locked item can't be deleted, so we have to keep it.  Otherwise, we prefer to keep whichever item is used in
    *        more recipes.  In either case, if there is nothing to choose between the two, we leave them as they are.
    */
   template<class NE> void chooseWhichToKeep(std::shared_ptr<NE> & toKeep, std::shared_ptr<NE> & toRemove);

   /**
    * \brief Merge two items by making everything that uses \c toRemove use \c toKeep instead, and then (soft) deleting
    *        \c toRemove.  This does not change any of the fields of \c toKeep, except that we turn off
    *        \c Mash::keptInSync if the mash ends up being used by more than one recipe.
    *
    *        Everything is done in one DB transaction.  If there is a problem writing to the DB, then we'll tell the user
    *        about it in the usual way (see \c Database::tellUserAboutWriteFailure).
    *
    *        This never creates new versions of recipes, even if they have been brewed.  What we are changing is our record
    *        of an ingredient (etc), not which ingredient the recipe uses.  Moreover, a new version would be a copy of the
    *        recipe from before the change, and would thus still be using the item we are about to delete.
    *
    * \return \c true if the merge succeeded.  \c false if it did not, in which case nothing in the DB is changed.  (This
    *         is either because there was a problem writing to the DB or because \c toRemove is locked.)
    */
   template<class NE> [[nodiscard]] bool merge(std::shared_ptr<NE> toKeep, std::shared_ptr<NE> toRemove);

   /**
    * \brief The properties that differ between two items, and that the user should thus know about before we merge them.
    *
    *        This is what \c NamedEntity::getPropertiesThatDiffer gives us, plus some things which that function
    *        deliberately ignores, because they should not stop two items from being treated as the same when we are
    *        importing (see \c ModelPropertyTests for details), but which would nonetheless be lost in a merge.
    */
   template<class NE> QList<BtStringConst const *> differencesBetween(NE const & lhs, NE const & rhs);

   /**
    * \brief What to call a property when we are showing the user the differences between two items
    *
    * \param propertyName One of the ones returned by \c differencesBetween
    */
   template<class NE> QString labelFor(BtStringConst const & propertyName);

   /**
    * \brief The value of a property, as text to show to the user when we are showing the differences between two items.
    *        This is plain text, but can be more than one line.
    *
    * \param item
    * \param other        What \c item is being compared with.  For most properties, this makes no difference.  However,
    *                     for the steps of a \c Mash, \c Boil or \c Fermentation, we don't want to list every field of
    *                     every step, so we show the main ones plus any others that differ.
    * \param propertyName One of the ones returned by \c differencesBetween
    */
   template<class NE> QString valueFor(NE const & item, NE const & other, BtStringConst const & propertyName);
}

#endif
