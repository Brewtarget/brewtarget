/*======================================================================================================================
 * NewRecipeDialog.h is part of Brewtarget, and is copyright the following authors 2026:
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
#ifndef NEWRECIPEDIALOG_H
#define NEWRECIPEDIALOG_H
#pragma once

#include <memory>
#include <optional>

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QString>
#include <QWidget>

class Boil;
class Fermentation;
class Mash;

/**
 * \brief What the user chose in \c NewRecipeDialog.  Also used directly (eg by \c ScreenshotTaker) to create a recipe
 *        without asking the user anything -- in which case the defaults give a new boil and fermentation and no mash,
 *        which is what we always used to do.
 */
struct NewRecipeChoices {
   QString name;

   //! If \c true, create a new mash for the recipe (and open it in the mash editor).  Otherwise, use \c mash.
   bool createMash = false;
   //! Ignored if \c createMash is \c true.  Otherwise, the existing mash to use, or \c nullptr for no mash.
   std::shared_ptr<Mash> mash = nullptr;

   //! The existing boil to use, or \c nullptr to create a new one.  (Every recipe has a boil.)
   std::shared_ptr<Boil> boil = nullptr;

   //! The existing fermentation to use, or \c nullptr to create a new one.  (Every recipe has a fermentation.)
   std::shared_ptr<Fermentation> fermentation = nullptr;
};

/**
 * \brief Shown when the user creates a new \c Recipe.  Asks for its name, and whether to use an existing mash, boil and
 *        fermentation, or create new ones.  (For the mash, there is also the option of not having one.)
 *
 *        Unlike Hops, Fermentables etc, which are created in their editor (see \c EditorBase::newEditItem), a new
 *        Recipe is stored as soon as it is created, so this is where we ask for its name.
 *
 *        This dialog is created afresh each time it is needed, and is only ever shown modally, so we don't need to
 *        worry about retranslating it if the user changes language.
 */
class NewRecipeDialog : public QDialog {
   Q_OBJECT

public:
   NewRecipeDialog(QWidget * parent = nullptr);
   virtual ~NewRecipeDialog();

   /**
    * \brief Show the dialog and return what the user chose, or \c std::nullopt if they cancelled.
    */
   static std::optional<NewRecipeChoices> ask(QWidget * parent);

   //! \brief What the user chose.  Only meaningful if the user clicked OK.
   NewRecipeChoices choices() const;

private:
   //! Enable OK only once there's a (non-blank) name
   void nameChanged(QString const & text);

   QLineEdit        * m_lineEdit_name;
   QComboBox        * m_comboBox_mash;
   QComboBox        * m_comboBox_boil;
   QComboBox        * m_comboBox_fermentation;
   QDialogButtonBox * m_buttonBox;
};

#endif
