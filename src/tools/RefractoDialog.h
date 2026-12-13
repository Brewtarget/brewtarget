/*======================================================================================================================
 * tools/RefractoDialog.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Matt Young <mfsy@yahoo.com>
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
#ifndef TOOLS_REFRACTODIALOG_H
#define TOOLS_REFRACTODIALOG_H
#pragma once

#include <optional>

#include <QDialog>
#include <QWidget>
#include "ui_refractoDialog.h"

/*!
 * \class RefractoDialog
 *
 * \brief Dialog for calculating refractometer stuff.
 *
 *        See \c RefractometerMethods for the formulae and the wort correction factor.
 */
class RefractoDialog : public QDialog, public Ui::refractoDialog {
   Q_OBJECT
public:
   explicit RefractoDialog(QWidget* parent = 0);
   ~RefractoDialog() override;

private slots:
   void calculate();
   //! \brief Called when the user picks a different formula
   void formulaChanged();
   //! \brief Sets the wort correction factor to the value implied by the original reading and hydrometer OG
   void useImpliedWcf();

private:
   void clearOutputFields();

   /**
    * \brief If the user has given us both an original refractometer reading and a hydrometer OG, this is the wort
    *        correction factor that they imply.
    */
   std::optional<double> m_impliedWcf = std::nullopt;
protected:
   /**
    * \brief Overrides \c QWidget::changeEvent so that, on \c QEvent::LanguageChange, we update our text to the new
    *        language.
    */
   void changeEvent(QEvent * event) override;
};

#endif