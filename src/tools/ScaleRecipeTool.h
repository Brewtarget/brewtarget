/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * tools/ScaleRecipeTool.h is part of Brewtarget, and is copyright the following authors 2009-2026:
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
 =====================================================================================================================*/
#ifndef TOOLS_SCALERECIPETOOL_H
#define TOOLS_SCALERECIPETOOL_H
#pragma once

#include <memory>

#include <QButtonGroup>
#include <QEvent>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QWidget>
#include <QWizardPage>

#include "widgets/BtComboBoxNamedEntity.h"

// Forward declarations
class Equipment;
class EquipmentListModel;
class Recipe;

/*!
 * \brief Wizard to scale a recipe's ingredients to match a new \c Equipment
 */
class ScaleRecipeTool : public QWizard {
   Q_OBJECT

public:
   explicit ScaleRecipeTool(QWidget* parent = nullptr);
   //! \brief Set the observed \c Recipe
   void setRecipe(Recipe* rec);

   /**
    * \brief Does the actual work of scaling a recipe (without any interaction with the user).
    *
    * \param recipe
    * \param equipment The new equipment.  The recipe will be scaled to its batch size.
    * \param newBrewhouseEfficiency_pct must be more than 0
    */
   static void scale(Recipe & recipe,
                     std::shared_ptr<Equipment> equipment,
                     double const newBrewhouseEfficiency_pct);

public slots:
   void accept() override;

private:
   //! \brief Scale the observed recipe and tell the user what we did
   void scaleObservedRecipe(Equipment* equip, double const newBrewhouseEfficiency_pct);

   Recipe * m_recObs;
};

//================================================ ScaleRecipeIntroPage ================================================

/**
 * \brief
 */
class ScaleRecipeIntroPage : public QWizardPage {

   Q_OBJECT

public:
   explicit ScaleRecipeIntroPage(QWidget* parent = nullptr);

public slots:
   void doLayout();
   void retranslateUi();

protected:
   void changeEvent(QEvent* event) override;

private:
   QVBoxLayout* layout;
   QLabel* label;
};

//============================================== ScaleRecipeEquipmentPage ==============================================

/**
 * \brief
 */
class ScaleRecipeEquipmentPage : public QWizardPage {

   Q_OBJECT

public:
   explicit ScaleRecipeEquipmentPage(QWidget* parent = nullptr);

public slots:
   void doLayout();
   void retranslateUi();

protected:
   void changeEvent(QEvent* event) override;

private:

   QFormLayout *         layout;
   QLabel *              m_equipLabel;
   BtComboBoxEquipment * m_equipComboBox;
   QLabel *              m_brewhouseEfficiencyLabel;
   QLineEdit *           m_brewhouseEfficiencyLineEdit;
};

#endif