/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * BeerColorWidget.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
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
#include "BeerColorWidget.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <QContextMenuEvent>
#include <QEvent>
#include <QFontMetricsF>
#include <QHelpEvent>
#include <QImage>
#include <QLinearGradient>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QMenu>
#include <QPalette>
#include <QPointer>
#include <QPolygonF>
#include <QToolTip>
#include <QWheelEvent>

#include "RangedSlider.h"
#include "calculations/ColorMethods.h"
#include "measurement/PhysicalQuantity.h"
#include "utils/BtStringConst.h"
#include "utils/TypeInfo.h"
#include "widgets/SmartAmountSettings.h"
#include "widgets/UnitAndScalePopUpMenu.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_BeerColorWidget.cpp"
#endif

namespace {
   //
   // Sizes of things, as multiples of the font's line spacing (so that we scale sensibly on high DPI displays).
   //
   double constexpr arrowLength_lines    = 1.5 ; // Gap between bottom of color bar and rim of glass
   double constexpr bowlHeight_lines     = 6.0 ;
   double constexpr heelHeight_lines     = 0.5 ; // Solid glass between bottom of beer and start of flare to the foot
   double constexpr flareHeight_lines    = 0.5 ;
   double constexpr footHeight_lines     = 0.15;
   //! Width of foot as a fraction of the width of the rim
   double constexpr footWidthRatio        = 0.8 ;
   double constexpr bottomMargin_lines    = 0.25;
   double constexpr arrowHeadLength_lines = 0.5 ;
   double constexpr arrowHeadWidth_lines  = 0.5 ;
   double constexpr handleRadius_lines    = 0.4 ;
   double constexpr referenceTick_lines   = 0.3 ;
   //! Gap either side of the width text, where it sits in the line
   double constexpr textPadding_lines   = 0.25;
   //! How close (vertically) the mouse has to be to the line to grab it
   double constexpr grabDistance_lines  = 0.5 ;

   //! Snap to the reference width when dragging within this distance of it
   double constexpr snapDistance_cm = 0.15;
   double constexpr keyStep_cm      = 0.1 ;
   double constexpr pageStep_cm     = 1.0 ;
   double constexpr wheelStep_cm    = 0.25;

   //! Number of entries in the lookup table we build to color the beer in the glass
   int constexpr colorLookupSize = 512;

   //! Default number of decimal places for showing glass width
   unsigned int constexpr defaultPrecision = 1;

   //
   // So that the user can choose metric or US customary units (and precision) for the glass width, in the same way as
   // for other fields, we need a TypeInfo for it.  Note that SmartAmountSettings holds a reference to this, so it needs
   // to be static.
   //
   BtStringConst const pathLengthPropertyName{"pathLength_cm"};
   QString localisedName_pathLength() { return BeerColorWidget::tr("Glass Width"); }
   TypeInfo const pathLengthTypeInfo = TypeInfo::construct<double>(pathLengthPropertyName,
                                                                   localisedName_pathLength,
                                                                   nullptr,
                                                                   Measurement::PhysicalQuantity::Length);
}

class BeerColorWidget::impl {
public:
   explicit impl(BeerColorWidget & self) :
      m_self{self},
      m_widthSettings{"MainWindow", "beerColorWidget_pathLength", pathLengthTypeInfo, nullptr} {
      return;
   }

   ~impl() = default;

   /**
    * \brief Positions of everything we draw, in our widget's coordinates.  All recalculated each time, as the color
    *        bar can move or resize independently of us.
    */
   struct Geometry {
      double  lineSpacing;
      //! The color bar's graphical area
      QRectF  bar;
      //! Where the arrow touches the bar
      double  arrowX;
      //! Middle of the glass
      double  glassX;
      double  rimY;
      double  bowlBottomY;
      //! Pixels per cm for drawing the glass
      double  scale;
      double  rimHalfWidth;
      double  baseHalfWidth;

      //! Width of beer, in cm, at a given y-coordinate (not bounded to the glass)
      double pathLengthAt(double const y) const {
         return maxPathLength_cm - (maxPathLength_cm - minPathLength_cm) * (y - this->rimY) / (this->bowlBottomY - this->rimY);
      }

      //! y-coordinate at which the beer is a given width
      double yFor(double const pathLength_cm) const {
         return this->rimY + (this->bowlBottomY - this->rimY) * (maxPathLength_cm - pathLength_cm) / (maxPathLength_cm - minPathLength_cm);
      }

      //! Half-width, in pixels, of the glass at a given path length
      double halfWidthFor(double const pathLength_cm) const {
         return pathLength_cm * this->scale / 2.0;
      }

   };

   double lineSpacing() const {
      return QFontMetricsF(m_self.font(), &m_self).lineSpacing();
   }

   Geometry geometry() const {
      Geometry geom;
      geom.lineSpacing = this->lineSpacing();

      if (this->m_colorBar) {
         QPointF const offset = m_self.mapFromGlobal(this->m_colorBar->mapToGlobal(QPointF(0.0, 0.0)));
         geom.bar    = this->m_colorBar->graphicalArea().translated(offset);
         geom.arrowX = offset.x() + this->m_colorBar->xForValue(this->m_colorBar->value());
      } else {
         geom.bar    = QRectF(0.0, 0.0, m_self.width(), 0.0);
         geom.arrowX = m_self.width() / 2.0;
      }

      double const bowlHeight_px = bowlHeight_lines * geom.lineSpacing;
      geom.scale         = bowlHeight_px / bowlHeight_cm;
      geom.rimHalfWidth  = maxPathLength_cm * geom.scale / 2.0;
      geom.baseHalfWidth = minPathLength_cm * geom.scale / 2.0;
      geom.rimY          = geom.bar.bottom() + arrowLength_lines * geom.lineSpacing;
      geom.bowlBottomY   = geom.rimY + bowlHeight_px;

      // The glass is allowed to overhang the ends of the bar, but not to go outside our own area.
      double const minGlassX = geom.rimHalfWidth + 1.0;
      double const maxGlassX = std::max(minGlassX, m_self.width() - geom.rimHalfWidth - 1.0);
      geom.glassX = std::clamp(geom.arrowX, minGlassX, maxGlassX);
      return geom;
   }

   //! Area, including the handles and width text, in which the mouse can grab the line
   QRectF lineGrabArea(Geometry const & geom) const {
      double const lineY = geom.yFor(this->m_pathLength_cm);
      double const grab = grabDistance_lines * geom.lineSpacing;
      double const handleRadius = handleRadius_lines * geom.lineSpacing;
      QRectF result{QPointF(geom.bar.left() - handleRadius, lineY - grab),
                    QPointF(geom.bar.right() + handleRadius, lineY + grab)};
      return result;
   }

   QRectF bowlArea(Geometry const & geom) const {
      return QRectF(QPointF(geom.glassX - geom.rimHalfWidth, geom.rimY),
                    QPointF(geom.glassX + geom.rimHalfWidth, geom.bowlBottomY));
   }

   bool isOverControl(QPointF const & point) const {
      Geometry const geom = this->geometry();
      return this->lineGrabArea(geom).contains(point) || this->bowlArea(geom).contains(point);
   }

   //! Displays a width in the units chosen by the user (or the default units if they haven't chosen)
   QString displayWidth(double const width_cm) const {
      return this->m_widthSettings.displayQuantity(width_cm, defaultPrecision);
   }

   QString widthText() const {
      return this->displayWidth(this->m_pathLength_cm);
   }

   void popUpUnitsMenu(QPoint const & globalPosition) {
      std::unique_ptr<QMenu> const menu =
         UnitAndScalePopUpMenu::create(&m_self,
                                       Measurement::PhysicalQuantity::Length,
                                       this->m_widthSettings.getForcedSystemOfMeasurement(),
                                       this->m_widthSettings.getForcedRelativeScale(),
                                       this->m_widthSettings.getForcedDecimalPlaces());
      std::optional<UnitAndScalePopUpMenu::Selection> const selection =
         UnitAndScalePopUpMenu::exec(*menu, globalPosition);
      if (selection) {
         UnitAndScalePopUpMenu::applySelection(*selection, this->m_widthSettings);
         m_self.update();
      }
      return;
   }

   void setPathLengthFromY(double const y, bool const snap) {
      double pathLength_cm = this->geometry().pathLengthAt(y);
      if (snap && std::abs(pathLength_cm - ColorMethods::defaultPathLength_cm) < snapDistance_cm) {
         pathLength_cm = ColorMethods::defaultPathLength_cm;
      }
      m_self.setPathLength_cm(pathLength_cm);
      return;
   }

   /**
    * \brief Draw the beer in the glass to a cached image, if we don't already have it for the current color and size.
    *
    *        Per Beer-Lambert, the color only depends on the product of SRM and path length, so we make a lookup table
    *        of colors for the range of paths we need, rather than calling \c ColorMethods::srmToDisplayColor for every
    *        pixel.
    */
   QImage const & beerImage(Geometry const & geom, double const devicePixelRatio) {
      QSize const imageSize{static_cast<int>(std::ceil(2.0 * geom.rimHalfWidth * devicePixelRatio)),
                            static_cast<int>(std::ceil((geom.bowlBottomY - geom.rimY) * devicePixelRatio))};
      if (!this->m_beerImage.isNull() &&
          this->m_beerImageSrm == this->m_srm &&
          this->m_beerImage.size() == imageSize &&
          this->m_beerImage.devicePixelRatio() == devicePixelRatio) {
         return this->m_beerImage;
      }

      std::array<QRgb, colorLookupSize> lookup;
      for (int ii = 0; ii < colorLookupSize; ++ii) {
         double const pathLength_cm = maxPathLength_cm * ii / static_cast<double>(colorLookupSize - 1);
         lookup[ii] = ColorMethods::srmToDisplayColor(this->m_srm, pathLength_cm).rgba();
      }

      QImage image{imageSize, QImage::Format_ARGB32_Premultiplied};
      image.fill(Qt::transparent);
      double const pixelsPerCm = geom.scale * devicePixelRatio;
      double const centre = imageSize.width() / 2.0;
      for (int row = 0; row < imageSize.height(); ++row) {
         double const depth_cm = (row + 0.5) / pixelsPerCm;
         double const radius_cm =
            (maxPathLength_cm - (maxPathLength_cm - minPathLength_cm) * depth_cm / bowlHeight_cm) / 2.0;
         QRgb * line = reinterpret_cast<QRgb *>(image.scanLine(row));
         for (int column = 0; column < imageSize.width(); ++column) {
            double const offset_cm = (column + 0.5 - centre) / pixelsPerCm;
            if (std::abs(offset_cm) < radius_cm) {
               // Light passes through a chord of the round glass
               double const chord_cm = 2.0 * std::sqrt(radius_cm * radius_cm - offset_cm * offset_cm);
               int const index = static_cast<int>(std::lround(chord_cm / maxPathLength_cm * (colorLookupSize - 1)));
               line[column] = lookup[std::clamp(index, 0, colorLookupSize - 1)];
            }
         }
      }
      image.setDevicePixelRatio(devicePixelRatio);

      this->m_beerImage    = image;
      this->m_beerImageSrm = this->m_srm;
      return this->m_beerImage;
   }

   void paint(QPainter & painter) {
      Geometry const geom = this->geometry();
      QPalette const & palette = m_self.palette();
      QColor glassColor = palette.color(QPalette::WindowText);
      glassColor.setAlpha(160);
      QColor const highlightColor = palette.color(QPalette::Highlight);

      painter.setRenderHint(QPainter::Antialiasing);

      //
      // The beer, then the glass outline (which also hides any jaggies at the edge of the beer)
      //
      painter.drawImage(QPointF(geom.glassX - geom.rimHalfWidth, geom.rimY), this->beerImage(geom, m_self.devicePixelRatioF()));

      painter.setBrush(Qt::NoBrush);
      QPolygonF const bowl{{
         QPointF(geom.glassX - geom.rimHalfWidth , geom.rimY       ),
         QPointF(geom.glassX - geom.baseHalfWidth, geom.bowlBottomY),
         QPointF(geom.glassX + geom.baseHalfWidth, geom.bowlBottomY),
         QPointF(geom.glassX + geom.rimHalfWidth , geom.rimY       )
      }};

      //
      // Below the beer, a footed pilsner glass has a solid heel, which then flares out to the foot
      //
      double const heelBottomY   = geom.bowlBottomY + heelHeight_lines  * geom.lineSpacing;
      double const footTopY      = heelBottomY      + flareHeight_lines * geom.lineSpacing;
      double const footBottomY   = footTopY         + footHeight_lines  * geom.lineSpacing;
      double const heelHalfWidth = geom.baseHalfWidth * 0.85;
      double const footHalfWidth = geom.rimHalfWidth * footWidthRatio;
      QPainterPath base;
      base.moveTo(geom.glassX - geom.baseHalfWidth, geom.bowlBottomY);
      base.lineTo(geom.glassX - heelHalfWidth, heelBottomY);
      base.cubicTo(QPointF(geom.glassX - heelHalfWidth, footTopY),
                   QPointF(geom.glassX - footHalfWidth * 0.5, footTopY),
                   QPointF(geom.glassX - footHalfWidth, footTopY));
      base.quadTo(QPointF(geom.glassX - footHalfWidth - 1.5, (footTopY + footBottomY) / 2.0),
                  QPointF(geom.glassX - footHalfWidth, footBottomY));
      base.lineTo(geom.glassX + footHalfWidth, footBottomY);
      base.quadTo(QPointF(geom.glassX + footHalfWidth + 1.5, (footTopY + footBottomY) / 2.0),
                  QPointF(geom.glassX + footHalfWidth, footTopY));
      base.cubicTo(QPointF(geom.glassX + footHalfWidth * 0.5, footTopY),
                   QPointF(geom.glassX + heelHalfWidth, footTopY),
                   QPointF(geom.glassX + heelHalfWidth, heelBottomY));
      base.lineTo(geom.glassX + geom.baseHalfWidth, geom.bowlBottomY);
      base.closeSubpath();

      // Solid glass: mostly transparent, a bit lighter in the middle
      QColor glassTint = glassColor;
      glassTint.setAlpha(40);
      QColor glassHighlight = palette.color(QPalette::Base);
      glassHighlight.setAlpha(120);
      QLinearGradient baseGradient{QPointF(geom.glassX - footHalfWidth, 0.0), QPointF(geom.glassX + footHalfWidth, 0.0)};
      baseGradient.setColorAt(0.0 , glassTint     );
      baseGradient.setColorAt(0.35, glassHighlight);
      baseGradient.setColorAt(1.0 , glassTint     );
      painter.setPen(QPen(glassColor, 1.0));
      painter.setBrush(baseGradient);
      painter.drawPath(base);

      // The sides of the bowl, plus a highlight to suggest a curved glass surface
      painter.setPen(QPen(glassColor, 1.2));
      painter.setBrush(Qt::NoBrush);
      painter.drawPolyline(bowl);
      QColor reflection = Qt::white;
      reflection.setAlpha(90);
      painter.setPen(QPen(reflection, std::max(1.5, geom.rimHalfWidth * 0.12), Qt::SolidLine, Qt::RoundCap));
      double const reflectionTopY    = geom.rimY        + 0.1  * (geom.bowlBottomY - geom.rimY);
      double const reflectionBottomY = geom.bowlBottomY - 0.15 * (geom.bowlBottomY - geom.rimY);
      painter.drawLine(QPointF(geom.glassX - geom.halfWidthFor(geom.pathLengthAt(reflectionTopY   )) * 0.55, reflectionTopY   ),
                       QPointF(geom.glassX - geom.halfWidthFor(geom.pathLengthAt(reflectionBottomY)) * 0.55, reflectionBottomY));
      painter.setPen(QPen(glassColor, 1.2));

      // Small ticks outside the glass to mark the reference width
      double const referenceY = geom.yFor(ColorMethods::defaultPathLength_cm);
      double const referenceHalfWidth = geom.halfWidthFor(ColorMethods::defaultPathLength_cm);
      double const tickLength = referenceTick_lines * geom.lineSpacing;
      painter.drawLine(QPointF(geom.glassX - referenceHalfWidth - 2.0             , referenceY),
                       QPointF(geom.glassX - referenceHalfWidth - 2.0 - tickLength, referenceY));
      painter.drawLine(QPointF(geom.glassX + referenceHalfWidth + 2.0             , referenceY),
                       QPointF(geom.glassX + referenceHalfWidth + 2.0 + tickLength, referenceY));

      //
      // The arrow from the glass up to the bar.  The tip just touches the bottom of the bar, so we don't draw over any
      // of the colors on it.
      //
      QColor const arrowColor = palette.color(QPalette::WindowText);
      double const arrowHeadLength = arrowHeadLength_lines * geom.lineSpacing;
      double const arrowHeadHalfWidth = arrowHeadWidth_lines * geom.lineSpacing / 2.0;
      QPointF const tip{geom.arrowX, geom.bar.bottom()};
      painter.setPen(QPen(arrowColor, 2.0, Qt::SolidLine, Qt::FlatCap));
      painter.drawLine(QPointF(geom.glassX, geom.rimY - 2.0), QPointF(geom.arrowX, tip.y() + arrowHeadLength - 1.0));
      painter.setPen(Qt::NoPen);
      painter.setBrush(arrowColor);
      painter.drawPolygon(QPolygonF{{tip,
                                     tip + QPointF(-arrowHeadHalfWidth, arrowHeadLength),
                                     tip + QPointF( arrowHeadHalfWidth, arrowHeadLength)}});

      //
      // The line showing which width of glass the bar is drawn for.  We leave a gap where it crosses the glass so that
      // the beer color there (which matches the bar at the arrow) is visible.  The width itself is shown as text in the
      // line, next to the glass, on whichever side has more room.
      //
      double const lineY = geom.yFor(this->m_pathLength_cm);
      double const lineHalfGap = geom.halfWidthFor(this->m_pathLength_cm) + 2.0;
      double const handleRadius = handleRadius_lines * geom.lineSpacing;
      double const leftEnd  = geom.bar.left()  + handleRadius;
      double const rightEnd = geom.bar.right() - handleRadius;
      double gapLeft  = geom.glassX - lineHalfGap;
      double gapRight = geom.glassX + lineHalfGap;

      QString const text = this->widthText();
      double const textPadding = textPadding_lines * geom.lineSpacing;
      double const textWidth = QFontMetricsF(m_self.font(), &m_self).horizontalAdvance(text);
      QRectF textRect;
      if (rightEnd - gapRight >= gapLeft - leftEnd) {
         textRect = QRectF(gapRight + textPadding, lineY - geom.lineSpacing / 2.0, textWidth, geom.lineSpacing);
         gapRight = textRect.right() + textPadding;
      } else {
         textRect = QRectF(gapLeft - textPadding - textWidth, lineY - geom.lineSpacing / 2.0, textWidth, geom.lineSpacing);
         gapLeft = textRect.left() - textPadding;
      }

      painter.setPen(QPen(highlightColor, 2.0, Qt::SolidLine, Qt::FlatCap));
      if (std::min(gapLeft, rightEnd) > leftEnd) {
         painter.drawLine(QPointF(leftEnd, lineY), QPointF(std::min(gapLeft, rightEnd), lineY));
      }
      if (rightEnd > std::max(gapRight, leftEnd)) {
         painter.drawLine(QPointF(std::max(gapRight, leftEnd), lineY), QPointF(rightEnd, lineY));
      }
      painter.setPen(palette.color(QPalette::WindowText));
      painter.drawText(textRect, Qt::AlignCenter, text);

      //
      // The handles at each end of the line: a disc with up and down arrows.  Because the glass can overhang the ends of
      // the bar, it (or the text next to it) can be where a handle would be.  In that case, we omit the handle -- the
      // user can drag the line by the glass itself.
      //
      for (double const handleX : {geom.bar.left(), geom.bar.right()}) {
         if (handleX + handleRadius > gapLeft && handleX - handleRadius < gapRight) {
            continue;
         }
         QPointF const centre{handleX, lineY};
         painter.setPen(Qt::NoPen);
         painter.setBrush(highlightColor);
         painter.drawEllipse(centre, handleRadius, handleRadius);
         painter.setBrush(palette.color(QPalette::HighlightedText));
         double const chevronHalfWidth = handleRadius * 0.45;
         double const chevronHeight    = handleRadius * 0.4;
         double const chevronGap       = handleRadius * 0.15;
         painter.drawPolygon(QPolygonF{{centre + QPointF(0.0              , -chevronGap - chevronHeight),
                                        centre + QPointF(-chevronHalfWidth, -chevronGap),
                                        centre + QPointF( chevronHalfWidth, -chevronGap)}});
         painter.drawPolygon(QPolygonF{{centre + QPointF(0.0              ,  chevronGap + chevronHeight),
                                        centre + QPointF(-chevronHalfWidth,  chevronGap),
                                        centre + QPointF( chevronHalfWidth,  chevronGap)}});
      }

      return;
   }

   BeerColorWidget & m_self;
   QPointer<RangedSlider> m_colorBar = nullptr;
   //! Stores (via PersistentSettings) any units, scale and precision the user has chosen for showing glass width
   SmartAmountSettings m_widthSettings;
   double m_srm           = 0.0;
   double m_pathLength_cm = ColorMethods::defaultPathLength_cm;
   bool   m_dragging      = false;

   QImage m_beerImage;
   double m_beerImageSrm = -1.0;
};

BeerColorWidget::BeerColorWidget(QWidget * parent) :
   QWidget{parent},
   pimpl{std::make_unique<impl>(*this)} {
   // See class comment for why we ignore our size hints and leave it to the layout to give us the right space
   this->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
   this->setMouseTracking(true);
   this->setFocusPolicy(Qt::StrongFocus);
   return;
}

// See https://herbsutter.com/gotw/_100/ for why we need to explicitly define the destructor here (and not in the header file)
BeerColorWidget::~BeerColorWidget() = default;

void BeerColorWidget::setColorBar(RangedSlider * colorBar) {
   if (this->pimpl->m_colorBar) {
      this->pimpl->m_colorBar->removeEventFilter(this);
      disconnect(this->pimpl->m_colorBar, nullptr, this, nullptr);
   }
   this->pimpl->m_colorBar = colorBar;
   if (colorBar) {
      colorBar->installEventFilter(this);
      connect(colorBar, &RangedSlider::valueChanged, this, [this]() { this->update(); });
   }
   this->update();
   return;
}

void BeerColorWidget::setSrm(double const srm) {
   if (srm != this->pimpl->m_srm) {
      this->pimpl->m_srm = srm;
      this->update();
   }
   return;
}

double BeerColorWidget::srm() const {
   return this->pimpl->m_srm;
}

double BeerColorWidget::pathLength_cm() const {
   return this->pimpl->m_pathLength_cm;
}

void BeerColorWidget::setPathLength_cm(double pathLength_cm) {
   pathLength_cm = std::clamp(pathLength_cm, minPathLength_cm, maxPathLength_cm);
   if (pathLength_cm != this->pimpl->m_pathLength_cm) {
      this->pimpl->m_pathLength_cm = pathLength_cm;
      this->update();
      emit pathLengthChanged(pathLength_cm);
   }
   return;
}

int BeerColorWidget::heightBelowColorBar() const {
   double const total_lines = arrowLength_lines + bowlHeight_lines + heelHeight_lines + flareHeight_lines +
                              footHeight_lines + bottomMargin_lines;
   return static_cast<int>(std::ceil(total_lines * this->pimpl->lineSpacing()));
}

QSize BeerColorWidget::sizeHint() const {
   // See class comment.  Width is determined by the color bar.
   return QSize(0, this->heightBelowColorBar());
}

QSize BeerColorWidget::minimumSizeHint() const {
   return QSize(0, 0);
}

bool BeerColorWidget::eventFilter(QObject * watched, QEvent * event) {
   if (watched == this->pimpl->m_colorBar) {
      switch (event->type()) {
         case QEvent::Move:
         case QEvent::Resize:
         case QEvent::Show:
            this->update();
            break;
         default:
            break;
      }
   }
   return QWidget::eventFilter(watched, event);
}

bool BeerColorWidget::event(QEvent * event) {
   if (event->type() == QEvent::ToolTip) {
      auto * helpEvent = static_cast<QHelpEvent *>(event);
      if (this->pimpl->isOverControl(helpEvent->pos())) {
         QToolTip::showText(
            helpEvent->globalPos(),
            tr("Color bar (above) is as seen through %1 of beer.\n"
               "Double-click for default (as used in BJCP color guide).\n"
               "Right-click to choose units.").arg(
               this->pimpl->widthText())
            ),
            this
         );
      } else {
         QToolTip::hideText();
         event->ignore();
      }
      return true;
   }
   return QWidget::event(event);
}

void BeerColorWidget::contextMenuEvent(QContextMenuEvent * event) {
   if (this->pimpl->isOverControl(event->pos())) {
      this->pimpl->popUpUnitsMenu(event->globalPos());
      event->accept();
      return;
   }
   event->ignore();
   return;
}

void BeerColorWidget::paintEvent([[maybe_unused]] QPaintEvent * event) {
   QPainter painter(this);
   this->pimpl->paint(painter);
   return;
}

void BeerColorWidget::mousePressEvent(QMouseEvent * event) {
   if (event->button() == Qt::LeftButton && this->pimpl->isOverControl(event->position())) {
      // Clicking anywhere in the glass moves the line there
      this->pimpl->m_dragging = true;
      this->pimpl->setPathLengthFromY(event->position().y(), true);
      event->accept();
      return;
   }
   QWidget::mousePressEvent(event);
   return;
}

void BeerColorWidget::mouseMoveEvent(QMouseEvent * event) {
   if (this->pimpl->m_dragging) {
      this->pimpl->setPathLengthFromY(event->position().y(), true);
      event->accept();
      return;
   }
   if (this->pimpl->isOverControl(event->position())) {
      this->setCursor(Qt::SizeVerCursor);
   } else {
      this->unsetCursor();
   }
   QWidget::mouseMoveEvent(event);
   return;
}

void BeerColorWidget::mouseReleaseEvent(QMouseEvent * event) {
   if (event->button() == Qt::LeftButton && this->pimpl->m_dragging) {
      this->pimpl->m_dragging = false;
      event->accept();
      return;
   }
   QWidget::mouseReleaseEvent(event);
   return;
}

void BeerColorWidget::mouseDoubleClickEvent(QMouseEvent * event) {
   if (event->button() == Qt::LeftButton && this->pimpl->isOverControl(event->position())) {
      this->setPathLength_cm(ColorMethods::defaultPathLength_cm);
      event->accept();
      return;
   }
   QWidget::mouseDoubleClickEvent(event);
   return;
}

void BeerColorWidget::wheelEvent(QWheelEvent * event) {
   // Only take wheel events over the glass or the line, so we don't get in the way of scrolling the window
   if (this->pimpl->isOverControl(event->position())) {
      double const steps = event->angleDelta().y() / 120.0;
      this->setPathLength_cm(this->pimpl->m_pathLength_cm + steps * wheelStep_cm);
      event->accept();
      return;
   }
   event->ignore();
   return;
}

void BeerColorWidget::keyPressEvent(QKeyEvent * event) {
   switch (event->key()) {
      case Qt::Key_Up      : this->setPathLength_cm(this->pimpl->m_pathLength_cm + keyStep_cm ); break;
      case Qt::Key_Down    : this->setPathLength_cm(this->pimpl->m_pathLength_cm - keyStep_cm ); break;
      case Qt::Key_PageUp  : this->setPathLength_cm(this->pimpl->m_pathLength_cm + pageStep_cm); break;
      case Qt::Key_PageDown: this->setPathLength_cm(this->pimpl->m_pathLength_cm - pageStep_cm); break;
      case Qt::Key_Home    : this->setPathLength_cm(ColorMethods::defaultPathLength_cm         ); break;
      default:
         QWidget::keyPressEvent(event);
         return;
   }
   event->accept();
   return;
}