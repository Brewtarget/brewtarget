/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * BeerColorWidget.h is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Jeff Bailey <skydvr38@verizon.net>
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#ifndef BEERCOLORWIDGET_H
#define BEERCOLORWIDGET_H
#pragma once

#include <memory>

#include <QWidget>

class QContextMenuEvent;
class QEvent;
class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QWheelEvent;

class RangedSlider;

/**
 * \brief Shows the beer in a tapered glass underneath the color bar (a \c RangedSlider), with an arrow up to where the
 *        recipe's color is on the bar, and a horizontal line, which the user can drag up and down, showing which width
 *        of glass the colors on the bar are for.
 *
 *        As explained in \c ColorMethods::srmToDisplayColor, the same beer looks darker through a wider glass, so
 *        colors on the bar are only meaningful for a given width.  The tapered glass shows the recipe's beer at all
 *        widths from \c minPathLength_cm (at the bottom) to \c maxPathLength_cm (at the rim), much like Figure 11.1
 *        of A. J. deLange, "Color", in "Brewing Materials and Processes", Elsevier, 2016.  The glass is drawn to scale,
 *        and each pixel is colored for the width of beer that light passes through at that point (so the middle of
 *        the glass is darker than the edges, as with a real round glass).  Consequently, the middle of the glass,
 *        where the horizontal line crosses it, is the same color as the bar at the arrow.
 *
 *        The width the line is set to is used for the bar's colors: we emit \c pathLengthChanged when the user moves
 *        it, and it is up to the owner of the color bar to regenerate the bar's background.  The width is shown, as
 *        text in the line, in metric or US customary units, as chosen by the user via a right-click menu, in the same
 *        way as for other fields.
 *
 *        Layout: we need to draw right up to the bottom edge of the color bar, and the glass needs to be able to
 *        overhang the ends of the bar.  So the caller should place us in its grid layout spanning the color bar's row
 *        and an otherwise empty row below it of height \c heightBelowColorBar() (less the layout's vertical spacing),
 *        across all columns, and beneath the color bar (and its label) in z-order -- see \c MainWindow::setupRanges.
 *        We only paint below the color bar, so it and its label are unaffected.
 */
class BeerColorWidget : public QWidget {
   Q_OBJECT

public:
   //! Width of beer at the bottom of the glass, and therefore the minimum width we offer for the color bar
   static constexpr double minPathLength_cm =  2.0;
   //! Width of beer at the rim of the glass, and therefore the maximum width we offer for the color bar
   static constexpr double maxPathLength_cm =  8.0;
   //! Height of the beer in the glass.  This, with the widths above, gives the shape of the glass.
   static constexpr double bowlHeight_cm    = 16.0;

   BeerColorWidget(QWidget * parent = nullptr);
   ~BeerColorWidget();

   /**
    * \brief Set the color bar we are drawn underneath.  We follow its value and geometry, so we need to be told when
    *        it is deleted, but in practice it is owned by the same parent as us.
    */
   void setColorBar(RangedSlider * colorBar);

   //! \brief Set the color of the beer to show in the glass
   void setSrm(double srm);
   double srm() const;

   //! \brief The width of beer, in cm, for which the color bar should be drawn.  Selected by the user.
   double pathLength_cm() const;
   //! \brief Values outside \c minPathLength_cm to \c maxPathLength_cm are clamped.  Emits \c pathLengthChanged.
   void setPathLength_cm(double pathLength_cm);

   //! \brief How much vertical space, in pixels, we need below the color bar (including any layout spacing)
   int heightBelowColorBar() const;

   virtual QSize sizeHint() const override;
   virtual QSize minimumSizeHint() const override;

signals:
   void pathLengthChanged(double pathLength_cm);

protected:
   virtual bool eventFilter(QObject * watched, QEvent * event) override;
   virtual bool event(QEvent * event) override;
   virtual void contextMenuEvent     (QContextMenuEvent * event) override;
   virtual void paintEvent           (QPaintEvent * event) override;
   virtual void mousePressEvent      (QMouseEvent * event) override;
   virtual void mouseMoveEvent       (QMouseEvent * event) override;
   virtual void mouseReleaseEvent    (QMouseEvent * event) override;
   virtual void mouseDoubleClickEvent(QMouseEvent * event) override;
   virtual void wheelEvent           (QWheelEvent * event) override;
   virtual void keyPressEvent        (QKeyEvent   * event) override;

private:
   // Private implementation details - see https://herbsutter.com/gotw/_100/
   class impl;
   std::unique_ptr<impl> pimpl;
};

#endif
