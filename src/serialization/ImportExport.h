/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/ImportExport.h is part of Brewtarget, and is copyright the following authors 2013-2026:
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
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
#ifndef SERIALIZATION_IMPORTEXPORT_H
#define SERIALIZATION_IMPORTEXPORT_H
#pragma once

#include <functional>
#include <optional>

#include <QList>
#include <QTextStream>

class Equipment;
class Fermentable;
class Hop;
class Misc;
class Recipe;
class StockPurchaseFermentable;
class StockPurchaseHop;
class StockPurchaseMisc;
class StockPurchaseYeast;
class Style;
class Water;
class Yeast;
class Mash;
class Boil;
class Fermentation;

namespace ImportExport {
   /**
    * Everything we want to export should be in one of these lists
    */
   struct Lists {
      QList<Recipe       const *> const * recipes       = nullptr;
      QList<Equipment    const *> const * equipments    = nullptr;
      QList<Fermentable  const *> const * fermentables  = nullptr;
      QList<Hop          const *> const * hops          = nullptr;
      QList<Misc         const *> const * miscs         = nullptr;
      QList<Style        const *> const * styles        = nullptr;
      QList<Water        const *> const * waters        = nullptr;
      QList<Yeast        const *> const * yeasts        = nullptr;
      QList<Mash         const *> const * mashes        = nullptr;
      QList<Boil         const *> const * boils         = nullptr;
      QList<Fermentation const *> const * fermentations = nullptr;
      //
      // Stock purchases can only be exported to dotBeer.  When they are, the ingredient that each one is for is also
      // exported, as the stock purchase refers to it.  (In contrast, exporting an ingredient does not export its stock
      // purchases.)
      //
      QList<StockPurchaseFermentable const *> const * stockPurchaseFermentables = nullptr;
      QList<StockPurchaseHop         const *> const * stockPurchaseHops         = nullptr;
      QList<StockPurchaseMisc        const *> const * stockPurchaseMiscs        = nullptr;
      QList<StockPurchaseYeast       const *> const * stockPurchaseYeasts       = nullptr;

      //! \brief True if any of the lists other than the stock purchase ones is non-empty
      bool hasNonStockItems() const {
         return (this->recipes       && !this->recipes      ->isEmpty()) ||
                (this->equipments    && !this->equipments   ->isEmpty()) ||
                (this->fermentables  && !this->fermentables ->isEmpty()) ||
                (this->hops          && !this->hops         ->isEmpty()) ||
                (this->miscs         && !this->miscs        ->isEmpty()) ||
                (this->styles        && !this->styles       ->isEmpty()) ||
                (this->waters        && !this->waters       ->isEmpty()) ||
                (this->yeasts        && !this->yeasts       ->isEmpty()) ||
                (this->mashes        && !this->mashes       ->isEmpty()) ||
                (this->boils         && !this->boils        ->isEmpty()) ||
                (this->fermentations && !this->fermentations->isEmpty());
      }

      //! \brief True if any of the stock purchase lists is non-empty
      bool hasStockPurchases() const {
         return (this->stockPurchaseFermentables && !this->stockPurchaseFermentables->isEmpty()) ||
                (this->stockPurchaseHops         && !this->stockPurchaseHops        ->isEmpty()) ||
                (this->stockPurchaseMiscs        && !this->stockPurchaseMiscs       ->isEmpty()) ||
                (this->stockPurchaseYeasts       && !this->stockPurchaseYeasts      ->isEmpty());
      }
   };

   /**
    * \brief Import recipes, hops, equipment, etc from BeerXML or BeerJSON files either specified by the user or in the
    *        parameter.
    *
    *        For export, we let the user choose between BeerXML and BeerJSON by the file extension they choose.  This is
    *        similar to how other programs work (eg LibreOffice, Gimp), so I think it's OK, but we'll see what feedback
    *        is on usability.
    *
    * \param targetFolderPath The folder to put things in (will be created if doesn't exist).
    *                         "" or "/" means don't put in a folder.
    * \param inputFiles If \c std::nullopt (ie not supplied) then user will be prompted for file(s) through the UI
    *
    * \return \c true if succeeded, \c false otherwise
    */
   bool importFromFiles(QString const & targetFolderPath, std::optional<QStringList> inputFiles = std::nullopt);

   /**
    * \brief Common wrapper for importing from one file, used by \c DotBeer::import, \c BeerJson::import and
    *        \c BeerXML::importFromXML.
    *
    *        During importation, we do not want automatic versioning turned on because, during the process of reading in
    *        a Recipe, we'll end up creating load of versions of it.  We also show a "busy" cursor while we're doing the
    *        import as, for large imports, processing can take a few seconds or so.  Both are undone (even if an
    *        exception is thrown) before this function returns.
    *
    *        The whole import is done inside a single DB transaction, so either everything in the file is imported or
    *        nothing is.  This matters most for dotBeer and BeerJSON files, where each top-level record is stored before
    *        the next one is read.  So, without this, a problem with one record (that could not be detected by validating
    *        the file against its schema) would leave us with everything that came before it.
    *
    *        If the import fails, new objects that were stored before we hit the problem are also removed from memory --
    *        see \c ObjectStore::insert.  That is all we need for a problem with the file, because importing it does not
    *        normally change existing objects.  (The exception is that a recipe in a BeerXML file can cause mash tun
    *        figures to be set on existing equipment.  But BeerXML files are read completely before we start storing
    *        things.  So, by then, the only thing that can go wrong is a problem with the database itself, in which case
    *        we ask the user to restart the program.)
    *
    * \param loadFunction Does the actual work of reading in the file.  Its parameter is where it should write any
    *                     message to show to the user (either about an error or, in the event of success, summarising what
    *                     was read in).  Should return \c true if succeeded, \c false otherwise.
    * \param userMessage Where we write the message to show to the user
    *
    * \return \c true if everything in the file was imported (or skipped as a duplicate), \c false if nothing was
    */
   bool runImport(std::function<bool(QTextStream &)> const & loadFunction, QTextStream & userMessage);

   /**
    * \brief In dotBeer and BeerJSON, a \c Mash or \c Fermentation must have at least one step (as must a \c Boil in
    *        dotBeer), but our model does not insist on this.  So, if there are no steps, we add one (or, for \c Boil,
    *        the standard profile), and log a warning, as otherwise the exported file would not be valid and could not be
    *        read back in.
    *
    *        In practice, we try to make sure these always have steps (see \c Recipe::impl::nonOptionalItem and
    *        \c MainWindow::newRecipe) but older data might not.
    *
    *        Callers should suspend recipe versioning, as this should not create a new version of a \c Recipe.
    */
   //! @{
   void ensureHasSteps(Mash         & mash        );
   void ensureHasSteps(Boil         & boil        );
   void ensureHasSteps(Fermentation & fermentation);
   //! @}

   /**
    * \brief Export recipes, hops, equipment, etc to a BeerXML or BeerJSON file specified by the user
    *        (We'll work out whether it's BeerXML or BeerJSON based on the filename extension, so doesn't need to be
    *        specified in advance.)
    *
    *        Each of the parameters is allowed to be \c nullptr or an empty list, but it is the caller's responsibility
    *        to ensure that not \b all of them are!
    *
    * \param baseFolderPath If this is set, and if the output format is dotBeer, then this prefix will be removed from
    *                       the folder path(s) of the exported objects.  Eg, if a Hop is in folder /foo/bar/hum/bug, and
    *                       baseFolderPath is set to "/foo/bar" then the dotBeer folder_path property will be written as
    *                       "hum/bug".
    *
    *                       If this is not a prefix for an object's folder path, then that folder path is written as is.
    *                       (Eg, if a Fermentable is in folder /ding/dang/dong, and baseFolderPath is set to "/foo/bar"
    *                       then the dotBeer folder_path property will be written as "ding/dang/dong".)
    * \param exportLists If this contains only stock purchases, the user is only offered dotBeer as an output format, as
    *                    neither BeerJSON nor BeerXML supports stock purchases.  If it contains stock purchases and other
    *                    things, then all three formats are offered, and, for BeerJSON and BeerXML, the stock purchases
    *                    are left out (and the user is told so).
    *
    * \return \c true if succeeded, \c false otherwise
    */
   bool exportToFile(QString const & baseFolderPath, Lists const & exportLists);

   /**
    * \brief Version for when we know we're only exporting one type of thing
    *
    */
   template<typename NE> bool exportToFile(QString const & baseFolderPath, QList<NE const *> const & items);
}

#endif