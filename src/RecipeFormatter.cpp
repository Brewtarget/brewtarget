/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * RecipeFormatter.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Daniel Pettersson <pettson81@gmail.com>
 *   • Greg Greenaae <ggreenaae@gmail.com>
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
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
#include "RecipeFormatter.h"

#include <QClipboard>
#include <QDebug>
#include <QObject>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QStringList>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>

#include "Html.h"
#include "Localization.h"
#include "MainWindow.h"
#include "calculations/ColorMethods.h"
#include "calculations/IbuMethods.h"
#include "config/PersistentSettings.h"
#include "measurement/Measurement.h"
#include "measurement/Unit.h"
#include "model/BrewLog.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Instruction.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Misc.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/RecipeUtils.h"
#include "model/Style.h"
#include "model/Water.h"
#include "model/Yeast.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_RecipeFormatter.cpp"
#endif

namespace {
   //! Get the maximum number of characters in a list of strings.
   unsigned int getMaxLength(QStringList & list) {
      int maxlen = 0;
      for (int ii = 0; ii < list.count(); ++ii) {
         if (list.at(ii).size() > maxlen) {
            maxlen = list.at(ii).size();
         }
      }

      return static_cast<unsigned int>(maxlen);
   }

   //! Prepend a string with spaces until its final length is the given length.
   QString padToLength(QString const & str, unsigned int length ) {
      // The 0 is redundant. It makes me feel better
      return QString("%1").arg(str, 0 - static_cast<int>(length), ' ');
   }

   //! Same as \b padToLength but with multiple strings.
   void padAllToMaxLength(QStringList & list, unsigned int padding = 2) {
      unsigned int maxlen = getMaxLength(list);
      int size = list.count();
      for (int ii = 0; ii < size; ++ii) {
         // Add a padding so that text doesn't run together.
         list.replace(ii, padToLength( list.at(ii), maxlen + padding ) );
      }
      return;
   }

   //! Return the text wrapped with the given length
   QString wrapText( const QString &text, int wrapLength ) {
      QStringList line = text.split("\n");
      QString wrappedText("");

      int nbLines = line.size();
      for (int i = 0; i < nbLines; ++i)
      {
         QString currentLine = line.at(i);
         int len = currentLine.length();
         int pos = (wrapLength > len-1) ? len-1 : wrapLength;

         while( pos < len-1 )
         {
            int splitPos = pos;
            while( currentLine.at(splitPos) != ' ' && splitPos > 0 )
               splitPos--;
            if ( currentLine.at(splitPos) == ' ' ) //String without whitespace won't be split
            {
               currentLine.replace(splitPos, 1, '\n');
            }
            else //If the first part of the string doesn't contain a whitspace, look for the next one to split the line
            {
               splitPos = pos;
               while( currentLine.at(splitPos) != ' ' && splitPos < len-1 )
                  splitPos++;
               if ( currentLine.at(splitPos) == ' ' )
               {
                  currentLine.replace(splitPos, 1, '\n');
               }
            }
            pos = splitPos + wrapLength;
         }

         wrappedText += currentLine;
         if (i < nbLines - 1)
            wrappedText += "\n";
      }
      return wrappedText;
   }

   QList<std::shared_ptr<RecipeAdditionHop>> sortHopAdditionsByTime(Recipe * rec) {
      QList<std::shared_ptr<RecipeAdditionHop>> sorted = rec->hopAdditions();

      std::sort(sorted.begin(), sorted.end(), RecipeAddition::lessThanByTime<RecipeAdditionHop>);
      return sorted;
   }

   QList<std::shared_ptr<RecipeAdditionMisc>> sortMiscAdditionsByTime(Recipe * rec) {
      QList<std::shared_ptr<RecipeAdditionMisc>> sorted = rec->miscAdditions();

      std::sort(sorted.begin(), sorted.end(), RecipeAddition::lessThanByTime<RecipeAdditionMisc>);
      return sorted;
   }

   QList<std::shared_ptr<RecipeAdditionFermentable>> sortFermentableAdditionsByWeight(Recipe* rec) {
      QList<std::shared_ptr<RecipeAdditionFermentable>> sorted = rec->fermentableAdditions();

      std::sort(sorted.begin(), sorted.end(), RecipeAdditionFermentable::lessThanByWeight<RecipeAdditionFermentable>);
      return sorted;
   }

}


// This private implementation class holds all private non-virtual members of RecipeFormatter
class RecipeFormatter::impl {
public:

   /**
    * Constructor
    */
   impl() : textSeparator{nullptr},
            rec{nullptr} {
      return;
   }

   /**
    * Destructor
    */
   ~impl() = default;


   //! Get a plaintext view.
   QString getTextFormat() {
      QString ret = "";
      QString tmp = "";
      if (this->rec == nullptr) {
         return "";
      }

      auto style = this->rec->style();

      ret += QString("%1 - %2 (%3%4)\n").arg( rec->name())
            .arg( style ? style->name() : tr("unknown style"))
            .arg( style ? style->categoryNumber() : tr("N/A"))
            .arg( style ? style->styleLetter() : "");
      ret += this->getTextSeparator();
      ret += this->buildStatTableTxt();
      if ((tmp = this->buildFermentableTableTxt()) != "") {
         ret += "\n" + tr("Fermentables") + "\n";
         ret += this->getTextSeparator();
         ret += tmp;
      }
      if ((tmp = this->buildHopsTableTxt()) != "") {
         ret += "\n" + tr("Hops") + "\n";
         ret += this->getTextSeparator();
         ret += tmp;
      }
      if ((tmp = this->buildMiscTableTxt()) != "") {
         ret += "\n" + tr("Miscs") + "\n";
         ret += this->getTextSeparator();
         ret += tmp;
      }
      if ((tmp = this->buildYeastTableTxt()) != "") {
         ret += "\n" + tr("Yeasts") + "\n";
         ret += this->getTextSeparator();
         ret += tmp;
      }
      if ((tmp = this->buildMashTableTxt()) != "") {
         ret += "\n" + tr("Mash") + "\n";
         ret += this->getTextSeparator();
         ret += tmp;
      }
      if ((tmp = rec->notes()) != "" ) {
         ret += "\n" + tr("Notes") + "\n";
         ret += getTextSeparator();
         ret += tmp;
      }
      if ((tmp = this->buildInstructionTableTxt()) != "") {
         ret += "\n" + tr("Instructions") + "\n";
         ret += this->getTextSeparator();
         ret += tmp;
      }

      return ret;
   }

   //! Get an HTML view.
   QString getHtmlFormat() {
      QString pDoc = this->buildHtmlHeader();
      pDoc += this->buildStatTableHtml();
      pDoc += this->buildFermentableTableHtml();
      pDoc += this->buildHopsTableHtml();
      pDoc += this->buildMiscTableHtml();
      pDoc += this->buildYeastTableHtml();
      pDoc += this->buildMashTableHtml();
      pDoc += this->buildNotesHtml();
      pDoc += this->buildInstructionTableHtml();
      pDoc += this->buildBrewLogsHtml();

      pDoc += this->buildHtmlFooter();

      return pDoc;
   }

   QString getTextSeparator() {
      if (this->textSeparator.get() != nullptr) {
         return *this->textSeparator;
      }

      this->textSeparator.reset(new QString{});
      for(int ii = 0; ii < 80; ++ii ) {
         this->textSeparator->append('=');
      }

      this->textSeparator->append('\n');
      return *this->textSeparator;
   }

   QString buildHtmlHeader() {
      return Html::createHeader(RecipeFormatter::tr("Recipe"), ":css/recipe.css");
   }

   QString buildStatTableHtml() {
      QString header;
      QString body;

      if (this->rec == nullptr) {
         return "";
      }

      auto style = rec->style();

      body += QString("<div id=\"headerdiv\">");
      // NOTE: QTextBrowser does not support the caption tag
      body += QString("<h1>%1 - %2 (%3%4)</h1>")
            .arg(this->rec->name())
            .arg(style ? style->name() : tr("unknown style"))
            .arg(style ? style->categoryNumber() : tr("N/A") )
            .arg(style ? style->styleLetter() : "" );

      body += QString("<table id=\"header\">");
      body += QString("<tr>"
                     "<td class=\"label\">%1</td>"
                     "<td class=\"value\">%2</td>"
                     "</tr>")
            .arg(tr("Brewer"))
            .arg(this->rec->brewer());
      QString dateToDisplay = "";
      auto recipeDate = this->rec->date();
      if (recipeDate) {
         dateToDisplay = Localization::displayDate(*recipeDate);
      }
      body += QString("<tr>"
                     "<td class=\"label\">%1</td>"
                     "<td class=\"value \">%2</td>"
                     "</tr>")
            .arg(tr("Date"))
            .arg(dateToDisplay);
      body += "</table>";

      // Build the top table
      // Build the first row: Batch Size and Boil Size.
      // NOTE: using getBatchSize_l() and/or getBoilSize_l() only gives the
      // *target* batch and boil size.  I think we want the actual (aka,
      // estimated) sizes

      body += "<table id=\"title\">";
      body += QString("<tr>"
                     "<td align=\"left\" class=\"left\">%1</td>"
                     "<td width=\"20%\" class=\"value\">%2</td>")
            .arg(tr("Batch Size"))
            .arg(Measurement::displayAmount(Measurement::Amount{rec->finalVolume_l(), Measurement::Units::liters}));
      body += QString("<td width=\"40%\" align=\"right\" class=\"right\">%1</td>"
                     "<td class=\"value\">%2</td>"
                     "</tr>")
            .arg(tr("Pre-Boil Size"))
            .arg(Measurement::displayAmount(
               Measurement::Amount{rec->calculatedPreBoilVolume_l(), Measurement::Units::liters}
            ));
      // Second row: Boil Time and Brewhouse Efficiency
      body += QString("<tr>"
                     "<td align=\"left\" class=\"left\">%1</td>"
                     "<td class=\"value\">%2</td>")
            .arg(tr("Boil Time"))
            .arg(Measurement::displayAmount(Measurement::Amount{
                                               rec->boil() == nullptr ? 0.0 : valueOr(rec->boil()->boilTime_mins(), Boil::default_boilTime_mins),
                                               Measurement::Units::minutes
                                            }));
      body += QString("<td align=\"right\" class=\"right\">%1</td>"
                     "<td class=\"value\">%2</td></tr>")
            .arg(Recipe::localisedName_brewhouseEfficiency_pct())
            .arg(Measurement::displayQuantity(rec->brewhouseEfficiency_pct(), 0, NonPhysicalQuantity::Percentage));

      // Third row: OG and FG
      body += QString("<tr>"
                     "<td align=\"left\" class=\"left\">%1</td>"
                     "<td class=\"value\">%2</td>")
            .arg(tr("OG"))
            .arg(Measurement::displayAmount(Measurement::Amount{rec->og(), Measurement::Units::specificGravity}, 3));
      body += QString("<td align=\"right\" class=\"right\">%1</td>"
                     "<td class=\"value\">%2</td></tr>")
            .arg(tr("FG"))
            .arg(Measurement::displayAmount(Measurement::Amount{rec->fg(), Measurement::Units::specificGravity}, 3));

      // Fourth row: ABV and Bitterness.  We need to set the bitterness string up first
      body += QString("<tr>"
                     "<td align=\"left\" class=\"left\">%1</td>"
                     "<td class=\"value\">%2%</td>")
            .arg(tr("ABV"))
            .arg(Measurement::displayQuantity(rec->ABV_pct(), 1));
      body += QString("<td align=\"right\" class=\"right\">%1</td>"
                     "<td class=\"value\">%2 (%3)</td></tr>")
            .arg(tr("IBU"))
            .arg(Measurement::displayQuantity(rec->IBU(), 1))
            .arg(IbuMethods::localisedFormulaName() );

      // Fifth row: Color and calories.  Set up the color string first
      body += QString("<tr>"
                     "<td align=\"left\" class=\"left\">%1</td>"
                     "<td class=\"value\">%2 (%3)</td>")
            .arg(tr("Color"))
            .arg(Measurement::displayAmount(Measurement::Amount{rec->color_srm(), Measurement::Units::srm}, 1))
            .arg(ColorMethods::formulaName());

      bool displayMetricVolumes =
         Measurement::getDisplayUnitSystem(Measurement::PhysicalQuantity::Volume) ==
         Measurement::UnitSystems::volume_Metric;
      body += QString("<td align=\"right\" class=\"right\">%1</td>"
                     "<td class=\"value\">%2</td></tr>")
            .arg(displayMetricVolumes ? tr("Estimated calories (per 33 cl)") : tr("Estimated calories (per 12 oz)"))
            .arg(Measurement::displayQuantity(rec->caloriesPerServing_kcal(displayMetricVolumes), 0) );

      // Most recipes don't have any of these, so there are only rows for the ones that apply
      for (auto const & [name, value] : this->topUpWaterEntries()) {
         body += QString("<tr>"
                        "<td align=\"left\" class=\"left\">%1</td>"
                        "<td class=\"value\">%2</td>"
                        "<td></td><td></td></tr>").arg(name, value);
      }

      body += "</table>";

      return header + body;

   }

   /**
    * \brief Names and values of things we only show when the recipe has top-up water.
    */
   QList<std::pair<QString, QString>> topUpWaterEntries() const {
      QList<std::pair<QString, QString>> ret;
      auto append = [&ret](QString const & name, double const quantity, Measurement::Unit const & unit, int const precision) {
         ret.append({name, Measurement::displayAmount(Measurement::Amount{quantity, unit}, precision)});
         return;
      };
      // NB: Recipe::effectiveTopUpPreBoil_l, rather than Recipe::topUpPreBoil_l, as we also want to say how
      //     much water is needed in an extract recipe.
      if (double const effectiveTopUpPreBoil_l = this->rec->effectiveTopUpPreBoil_l(); effectiveTopUpPreBoil_l > 0.0) {
         append(Recipe::localisedName_topUpPreBoil_l(), effectiveTopUpPreBoil_l, Measurement::Units::liters, 1);
      }
      if (double const topUpPreFermentation_l = this->rec->topUpPreFermentation_l().value_or(0.0); topUpPreFermentation_l > 0.0) {
         append(Recipe::localisedName_topUpPreFermentation_l(), topUpPreFermentation_l, Measurement::Units::liters, 1);
         append(Recipe::localisedName_endOfBoilGravity_sg(),
                this->rec->endOfBoilGravity_sg(),
                Measurement::Units::specificGravity,
                3);
      }
      return ret;
   }

   QString buildStatTableTxt() {
      if (this->rec == nullptr) {
         return "";
      }

      QStringList entry, value;

      entry.append(tr("Batch Size"));
      value.append(QString("%1").arg(Measurement::displayAmount(Measurement::Amount{rec->finalVolume_l(),
                                                                                    Measurement::Units::liters})));
      entry.append(tr("Pre-Boil Size"));
      value.append(QString("%1").arg(Measurement::displayAmount(Measurement::Amount{rec->calculatedPreBoilVolume_l(),
                                                                                    Measurement::Units::liters})));
      entry.append(tr("Boil Time"));
      value.append(
         QString("%1").arg(
            Measurement::displayAmount(Measurement::Amount{rec->boil() == nullptr ? 0.0 : valueOr(rec->boil()->boilTime_mins(), Boil::default_boilTime_mins),
                                                           Measurement::Units::minutes})
         )
      );
      entry.append(Recipe::localisedName_brewhouseEfficiency_pct());
      value.append(Measurement::displayQuantity(rec->brewhouseEfficiency_pct(), 0, NonPhysicalQuantity::Percentage));
      entry.append(tr("OG"));
      value.append(QString("%1").arg(Measurement::displayAmount(Measurement::Amount{rec->og(),
                                                                                    Measurement::Units::specificGravity}, 3)));
      entry.append(tr("FG"));
      value.append(QString("%1").arg(Measurement::displayAmount(Measurement::Amount{rec->fg(),
                                                                                    Measurement::Units::specificGravity}, 3)));
      entry.append(tr("ABV"));
      value.append(QString("%1%").arg(Measurement::displayQuantity(rec->ABV_pct(), 1)));
      entry.append(tr("Bitterness"));
      value.append(QString("%1 %2 (%3)").arg(Measurement::displayQuantity(rec->IBU(), 1))
                                        .arg(tr("IBU"))
                                        .arg(IbuMethods::localisedFormulaName()));
      entry.append(tr("Color"));
      value.append(QString("%1 (%2)").arg(Measurement::displayAmount(Measurement::Amount{rec->color_srm(),
                                                                                         Measurement::Units::srm}, 1))
                                     .arg(ColorMethods::formulaName()));
      for (auto const & [entryName, entryValue] : this->topUpWaterEntries()) {
         entry.append(entryName);
         value.append(entryValue);
      }

      padAllToMaxLength(entry);
      padAllToMaxLength(value);

      QString ret = "";
      for (int ii = 0; ii < entry.size(); ++ii) {
         ret += entry.at(ii) + value.at(ii) + "\n";
      }

      return ret;
   }

   QString buildFermentableTableHtml() {
      if (this->rec == nullptr) {
         return "";
      }

      QString ftable;
      auto fermentableAdditions = sortFermentableAdditionsByWeight(this->rec);

      int size = fermentableAdditions.size();
      if ( size < 1 ) {
         return "";
      }

      ftable = QString("<h3>%1</h3>").arg(tr("Fermentables"));
      ftable += QString("<table id=\"fermentables\">");
      // Set up the header row.
      ftable += QString("<tr>"
                        "<th align=\"left\" width=\"20%\">%1</th>"
                        "<th align=\"left\" width=\"10%\">%2</th>"
                        "<th align=\"left\" width=\"10%\">%3</th>"
                        "<th align=\"left\" width=\"10%\">%4</th>"
                        "<th align=\"left\" width=\"10%\">%5</th>"
                        "<th align=\"left\" width=\"10%\">%6</th>"
                        "<th align=\"left\" width=\"10%\">%7</th>"
                        "</tr>")
            .arg(tr("Name"))
            .arg(tr("Type"))
            .arg(tr("Amount"))
            .arg(tr("Mashed"))
            .arg(tr("Late"))
            .arg(tr("Extract Yield Dry Basis Fine Grind (DBFG)"))
            .arg(tr("Color"));
      // Now add a row for each fermentable
      for (auto const & fermentableAddition : fermentableAdditions) {
         auto const & fermentable = fermentableAddition->fermentable();
         auto const yield = fermentable->effectiveFineGrindYield_pct();
         ftable += QString("<tr><td>%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td><td>%6%</td><td>%7</td></tr>")
               .arg(fermentable->name())
               .arg(Fermentable::typeDisplayNames[fermentable->type()])
               .arg(Measurement::displayAmount(fermentableAddition->amount()))
               .arg(fermentableAddition->stage() == RecipeAddition::Stage::Mash ? tr("Yes") : tr("No") )
               .arg(fermentableAddition->addAfterBoil() ? tr("Yes") : tr("No"))
               .arg(yield ? Measurement::displayQuantity(*yield, 0) : "?")
               .arg(Measurement::displayAmount(Measurement::Amount{fermentable->color_srm(), Measurement::Units::srm}, 1));
      }
      // Rows for the totals (QTextBrowser does not know the caption tag)
      auto appendTotal = [&ftable](QString const & name, double const total_kg) {
         ftable += QString("<tr><td><b>%1</b></td><td>%2</td><td>%3</td><td>%4</td><td>%5</td><td>%6</td><td>%7</td></tr>")
                  .arg(name)
                  .arg("&mdash;" )
                  .arg(Measurement::displayAmount(Measurement::Amount{total_kg, Measurement::Units::kilograms}))
                  .arg("&mdash;")
                  .arg("&mdash;")
                  .arg("&mdash;")
                  .arg("&mdash;");
         return;
      };
      appendTotal(tr("Total"), rec->totalFermentables_kg());
      if (rec->grainsInMash_kg() > 0.0) {
         appendTotal(tr("Grain in mash"), rec->grainsInMash_kg());
      }
      ftable += "</table>";
      return ftable;
   }

   QString buildFermentableTableTxt() {
      if (this->rec == nullptr) {
         return "";
      }

      QString ret = "";
      auto fermentableAdditions = sortFermentableAdditionsByWeight(this->rec);
      int size = fermentableAdditions.size();
      if (size > 0) {
         QStringList names  {tr("Name"  )};
         QStringList types  {tr("Type"  )};
         QStringList amounts{tr("Amount")};
         QStringList masheds{tr("Mashed")};
         QStringList lates  {tr("Late"  )};
         QStringList yields {tr("Yield" )};
         QStringList colors {tr("Color" )};

         for (auto const & fermentableAddition : fermentableAdditions) {
            auto const & fermentable = fermentableAddition->fermentable();
            names.append(fermentable->name());
            types.append(Fermentable::typeDisplayNames[fermentable->type()]);
            amounts.append(Measurement::displayAmount(fermentableAddition->amount()));
            masheds.append(fermentableAddition->stage() == RecipeAddition::Stage::Mash ? tr("Yes") : tr("No"));
            lates.append(fermentableAddition->addAfterBoil() ? tr("Yes") : tr("No"));
            if (auto const yield = fermentable->effectiveFineGrindYield_pct(); yield) {
               yields.append(QString("%1%").arg(Measurement::displayQuantity(*yield, 0)));
            } else {
               yields.append("?");
            }
            colors.append( QString("%1").arg(Measurement::displayAmount(Measurement::Amount{fermentable->color_srm(),
                                                                                            Measurement::Units::srm}, 1)));
         }

         padAllToMaxLength(names);
         padAllToMaxLength(types);
         padAllToMaxLength(amounts);
         padAllToMaxLength(masheds);
         padAllToMaxLength(lates);
         padAllToMaxLength(yields);
         padAllToMaxLength(colors);

         for (int ii = 0; ii < size+1; ++ii) {
            ret += names.at(ii) + types.at(ii) + amounts.at(ii) + masheds.at(ii) + lates.at(ii) + yields.at(ii) + colors.at(ii) + "\n";
         }

         ret += QString("%1 %2\n").arg(tr("Total:")).arg(
            Measurement::displayAmount(Measurement::Amount{rec->totalFermentables_kg(), Measurement::Units::kilograms})
         );
         if (rec->grainsInMash_kg() > 0.0) {
            ret += QString("%1 %2\n").arg(tr("Grain in mash:")).arg(
               Measurement::displayAmount(Measurement::Amount{rec->grainsInMash_kg(), Measurement::Units::kilograms})
            );
         }
      }
      return ret;
   }

   QString buildHopsTableHtml() {
      if (this->rec == nullptr) {
         return "";
      }

      auto hopAdditions = sortHopAdditionsByTime(rec);

      int size = hopAdditions.size();
      if ( size < 1 ) {
         return "";
      }

      QString hTable = QString("<h3>%1</h3>").arg(tr("Hops"));
      hTable += QString("<table id=\"hopAdditions\">");
      // Set up the header row.
      hTable += QString("<tr>"
                        "<th align=\"left\" width=\"20%\">%1</th>"
                        "<th align=\"left\" width=\"10%\">%2</th>"
                        "<th align=\"left\" width=\"10%\">%3</th>"
                        "<th align=\"left\" width=\"10%\">%4</th>"
                        "<th align=\"left\" width=\"10%\">%5</th>"
                        "<th align=\"left\" width=\"10%\">%6</th>"
                        "<th align=\"left\" width=\"10%\">%7</th>"
                        "</tr>")
            .arg(tr("Name"))
            .arg(tr("Alpha"))
            .arg(tr("Amount"))
            .arg(tr("Add During"))
            .arg(tr("Time"))
            .arg(tr("Form"))
            .arg(tr("IBU"));

      for(int ii = 0; ii < size; ++ii) {
         auto hopAddition = hopAdditions[ii];
         hTable += QString("<tr><td>%1</td><td>%2%</td><td>%3</td><td>%4</td><td>%5</td><td>%6</td><td>%7</td></tr>")
               .arg(hopAddition->hop()->name())
               .arg(Measurement::displayQuantity(hopAddition->hop()->alpha_pct(), 1) )
               .arg(Measurement::displayAmount(hopAddition->amount()))
               .arg(RecipeAddition::stageDisplayNames[hopAddition->stage()])
               // TBD: If we end up having hop additions that are not time based (which is technically allowed now we're
               //      following the BeerJSON model instead of the BeerXML one) then we'll need to rework this a bit
               //      (along with other places we use `hopAddition->addAtTime_mins().value_or(0.0)`
               .arg(Measurement::displayAmount(Measurement::Amount{hopAddition->addAtTime_mins().value_or(0.0), Measurement::Units::minutes}))
               .arg(Hop::formDisplayNames[hopAddition->hop()->form()])
               .arg(Measurement::displayQuantity(rec->ibuFromHopAddition(*hopAddition), 1) );
      }
      // The description of the total can be longer than an individual amount, so we let it go across several columns
      hTable += QString("<tr><td><b>%1</b></td><td>&mdash;</td><td colspan=\"5\">%2</td></tr>")
               .arg(tr("Total"), RecipeUtils::describeHopTotals(*rec));
      hTable += "</table>";
      return hTable;
   }

   QString buildHopsTableTxt() {
      if (this->rec == nullptr) {
         return "";
      }

      QString ret = "";
      auto hopAdditions = sortHopAdditionsByTime(this->rec);
      int size = hopAdditions.size();
      if (size > 0) {
         QStringList names  {tr("Name"      )};
         QStringList alphas {tr("Alpha"     )};
         QStringList amounts{tr("Amount"    )};
         QStringList stages {tr("Add During")};
         QStringList times  {tr("Time"      )};
         QStringList forms  {tr("Form"      )};
         QStringList ibus   {tr("IBU"       )};

         for (int ii = 0; ii < size; ++ii) {
            auto hopAddition = hopAdditions[ii];

            names.append(hopAddition->name());
            alphas.append(QString("%1%").arg(Measurement::displayQuantity(hopAddition->hop()->alpha_pct(), 1)));
            amounts.append(Measurement::displayAmount(hopAddition->amount()));
            stages.append(RecipeAddition::stageDisplayNames[hopAddition->stage()]);
            times.append(Measurement::displayAmount(Measurement::Amount{hopAddition->addAtTime_mins().value_or(0.0), Measurement::Units::minutes}));
            forms.append(Hop::formDisplayNames[hopAddition->hop()->form()]);
            ibus.append(QString("%1").arg( Measurement::displayQuantity(rec->ibuFromHopAddition(*hopAddition), 1)));
         }

         padAllToMaxLength(names);
         padAllToMaxLength(alphas);
         padAllToMaxLength(amounts);
         padAllToMaxLength(stages);
         padAllToMaxLength(times);
         padAllToMaxLength(forms);
         padAllToMaxLength(ibus);

         for (int ii = 0; ii < size + 1; ++ii) {
            ret += names.at(ii) + alphas.at(ii) + amounts.at(ii) + stages.at(ii) + times.at(ii) + forms.at(ii) + ibus.at(ii) + "\n";
         }
         ret += QString("%1 %2\n").arg(tr("Total:"), RecipeUtils::describeHopTotals(*this->rec));
      }
      return ret;
   }

   QString buildMiscTableHtml() {
      if (this->rec == nullptr) {
         return "";
      }

      auto miscAdditions = sortMiscAdditionsByTime(this->rec);
      int size = miscAdditions.size();
      if ( size < 1 ) {
         return "";
      }

      QString mtable = QString("<h3>%1</h3>").arg(tr("Misc"));
      mtable += QString("<table id=\"misc\">");
      // Set up the header row.
      mtable += QString("<tr>"
                        "<th align=\"left\" width=\"20%\">%1</th>"
                        "<th align=\"left\" width=\"10%\">%2</th>"
                        "<th align=\"left\" width=\"10%\">%3</th>"
                        "<th align=\"left\" width=\"10%\">%4</th>"
                        "<th align=\"left\" width=\"10%\">%5</th>"
                        "</tr>")
            .arg(tr("Name"))
            .arg(tr("Type"))
            .arg(tr("Use"))
            .arg(tr("Amount"))
            .arg(tr("Time"));
      for (int ii = 0; ii < size; ++ii) {
         auto miscAddition = miscAdditions[ii];
         auto misc = miscAddition->misc();

         mtable += QString("<tr><td>%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td></tr>")
               .arg(misc->name())
               .arg(Misc::typeDisplayNames[misc->type()])
               .arg(RecipeAdditionMisc::useDisplayNames[miscAddition->use()])
               .arg(Measurement::displayAmount(miscAddition->amount()))
               // TBD: If we end up having misc additions that are not time based (which is technically allowed now we're
               //      following the BeerJSON model instead of the BeerXML one) then we'll need to rework this a bit
               //      (along with other places we use `miscAddition->addAtTime_mins().value_or(0.0)`
               .arg(Measurement::displayAmount(Measurement::Amount{miscAddition->addAtTime_mins().value_or(0.0), Measurement::Units::minutes}));
      }
      mtable += "</table>";
      return mtable;

   }

   QString buildMiscTableTxt() {
      if (this->rec == nullptr) {
         return "";
      }
      QString ret = "";

      auto miscAdditions = sortMiscAdditionsByTime(this->rec);
      int size = miscAdditions.size();
      if( size > 0 ) {
         QStringList names, types, uses, amounts, times;

         names.append(tr("Name"));
         types.append(tr("Type"));
         uses.append(tr("Use"));
         amounts.append(tr("Amount"));
         times.append(tr("Time"));

         for (int ii = 0; ii < size; ++ii) {
            auto miscAddition = miscAdditions[ii];
            auto misc = miscAddition->misc();
            names.append(misc->name());
            types.append(Misc::typeDisplayNames[misc->type()]);
            uses.append(RecipeAdditionMisc::useDisplayNames[miscAddition->use()]);
            amounts.append(Measurement::displayAmount(miscAddition->amount()));
            times.append(Measurement::displayAmount(Measurement::Amount{miscAddition->addAtTime_mins().value_or(0.0), Measurement::Units::minutes}));
         }

         padAllToMaxLength(names);
         padAllToMaxLength(types);
         padAllToMaxLength(uses);
         padAllToMaxLength(amounts);
         padAllToMaxLength(times);

         for (int ii = 0; ii < size+1; ++ii) {
            ret += names.at(ii) + types.at(ii) + uses.at(ii) + amounts.at(ii) + times.at(ii) + "\n";
         }
      }
      return ret;
   }

   QString buildYeastTableHtml() {
      if (this->rec == nullptr) {
         return "";
      }

      auto yeastAdditions = this->rec->yeastAdditions();
      int size = yeastAdditions.size();
      if (size < 1) {
         return "";
      }

      QString ytable = QString("<h3>%1</h3>").arg(tr("Yeast"));
      ytable += QString("<table id=\"yeast\">");
      // Set up the header row.
      ytable += QString("<tr>"
                        "<th width=\"20%\" align=\"left\">%1</th>"
                        "<th width=\"10%\" align=\"left\">%2</th>"
                        "<th width=\"10%\" align=\"left\">%3</th>"
                        "<th width=\"10%\" align=\"left\">%4</th>"
                        "<th width=\"10%\" align=\"left\">%5</th></tr>")
            .arg(tr("Name"))
            .arg(tr("Type"))
            .arg(tr("Form"))
            .arg(tr("Amount"))
            .arg(tr("Stage"));
      for (int ii = 0; ii < size; ++ii) {
         auto yeastAddition = yeastAdditions[ii];
         auto yeast = yeastAddition->yeast();

         ytable += QString("<tr><td>%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td></tr>")
               .arg(yeast->name())
               .arg(Yeast::typeDisplayNames[yeast->type()])
               .arg(Yeast::formDisplayNames[yeast->form()])
               .arg(yeast->displayAmount(yeastAddition->amount()))
               .arg(yeastAddition->step() > 1 ? tr("Secondary") : tr("Primary"));
      }
      ytable += "</table>";
      return ytable;
   }

   QString buildYeastTableTxt() {
      if (this->rec == nullptr) {
         return "";
      }

      QString ret = "";
      auto yeastAdditions = this->rec->yeastAdditions();
      int size = yeastAdditions.size();
      if (size > 0) {
         QStringList names, types, forms, amounts, stages;

         names.append(tr("Name"));
         types.append(tr("Type"));
         forms.append(tr("Form"));
         amounts.append(tr("Amount"));
         stages.append(tr("Stage"));

         for (int ii = 0; ii < size; ++ii) {
            auto yeastAddition = yeastAdditions[ii];
            auto yeast = yeastAddition->yeast();
            names.append(yeast->name());
            types.append(Yeast::typeDisplayNames[yeast->type()]);
            forms.append(Yeast::formDisplayNames[yeast->form()]);
            amounts.append(yeast->displayAmount(yeastAddition->amount()));
            stages.append(yeastAddition->step() > 1 ? tr("Secondary") : tr("Primary"));
         }

         padAllToMaxLength(names);
         padAllToMaxLength(types);
         padAllToMaxLength(forms);
         padAllToMaxLength(amounts);
         padAllToMaxLength(stages);

         for (int ii = 0; ii < size+1; ++ii) {
            ret += names.at(ii) + types.at(ii) + forms.at(ii) + amounts.at(ii) + stages.at(ii) + "\n";
         }
      }
      return ret;
   }

   QString buildMashTableHtml() {
      if (!this->rec || !this->rec->mash()) {
         return "";
      }

      auto mashSteps = this->rec->mash()->mashSteps();
      if (mashSteps.size() == 0) {
         return "";
      }

      QString mtable = QString("<h3>%1</h3>").arg(tr("Mash"));
      mtable += "<table id=\"mash\">";

      // Header row.
      mtable += QString("<tr>"
                        "<th align=\"left\" width=\"20%\">%1</th>"
                        "<th align=\"left\" width=\"10%\">%2</th>"
                        "<th align=\"left\" width=\"10%\">%3</th>"
                        "<th align=\"left\" width=\"10%\">%4</th>"
                        "<th align=\"left\" width=\"10%\">%5</th>"
                        "<th align=\"left\" width=\"10%\">%6</th>"
                        "</tr>")
               .arg( tr("Name") )
               .arg(tr("Type"))
               .arg(tr("Amount"))
               .arg(tr("Temp"))
               .arg(tr("Target Temp"))
               .arg(tr("Time"));
      for (auto step : mashSteps) {
         QString tmp = "<tr>";
         tmp += QString("<td>%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td><td>%6</td>")
               .arg(step->name())
               .arg(MashStep::typeDisplayNames[step->type()]);

         if (step->isInfusion()) {
            tmp = tmp.arg(Measurement::displayAmount(Measurement::Amount{step->amount_l(),
                                                                         Measurement::Units::liters}))
                     .arg(Measurement::displayAmount(Measurement::Amount{step->infuseTemp_c().value_or(step->startTemp_c()),
                                                                         Measurement::Units::celsius}));
         } else if (step->isDecoction()) {
            tmp = tmp.arg( Measurement::displayAmount(Measurement::Amount{step->amount_l(),
                                                                          Measurement::Units::liters}))
                  .arg("---");
         } else {
            tmp = tmp.arg( "---" ).arg("---");
         }

         tmp = tmp.arg( Measurement::displayAmount(Measurement::Amount{step->startTemp_c(),
                                                                       Measurement::Units::celsius}));
         tmp = tmp.arg( Measurement::displayAmount(Measurement::Amount{step->stepTime_mins(),
                                                                       Measurement::Units::minutes}, 0));

         mtable += tmp + "</tr>";
      }
      if (double const totalWater_l = this->rec->mash()->totalMashWater_l(); totalWater_l > 0.0) {
         mtable += QString("<tr><td><b>%1</b></td><td>&mdash;</td><td>%2</td><td>---</td><td>---</td><td>---</td></tr>")
                  .arg(tr("Total water"),
                       Measurement::displayAmount(Measurement::Amount{totalWater_l, Measurement::Units::liters}));
      }

      mtable += "</table>";

      return mtable;
   }

   QString buildMashTableTxt() {
      if (!this->rec || !this->rec->mash()) {
         return "";
      }

      QString ret = "";

      auto mashSteps = this->rec->mash()->mashSteps();

      int size = mashSteps.size();
      if (size > 0) {
         QStringList names, types, amounts, temps, targets, times;

         names.append(tr("Name"));
         types.append(tr("Type"));
         amounts.append(tr("Amount"));
         temps.append(tr("Temp"));
         targets.append(tr("Target"));
         times.append(tr("Time"));

         for (auto step : mashSteps) {
            names.append(step->name());
            types.append(MashStep::typeDisplayNames[step->type()]);
            if ( step->isInfusion() ) {
               amounts.append(Measurement::displayAmount(Measurement::Amount{step->amount_l(),
                                                                             Measurement::Units::liters}));
               temps.append(Measurement::displayAmount(Measurement::Amount{step->infuseTemp_c().value_or(step->startTemp_c()),
                                                                           Measurement::Units::celsius}));
            } else if( step->isDecoction() ) {
               amounts.append(Measurement::displayAmount(Measurement::Amount{step->amount_l(),
                                                                             Measurement::Units::liters}));
               temps.append("---");
            } else {
               amounts.append( "---" );
               temps.append("---");
            }
            targets.append(Measurement::displayAmount(Measurement::Amount{step->startTemp_c(),
                                                                          Measurement::Units::celsius}));
            times.append(Measurement::displayAmount(Measurement::Amount{step->stepTime_mins(),
                                                                        Measurement::Units::minutes}, 0));
         }

         padAllToMaxLength(names);
         padAllToMaxLength(types);
         padAllToMaxLength(amounts);
         padAllToMaxLength(temps);
         padAllToMaxLength(targets);
         padAllToMaxLength(times);

         for (int ii = 0; ii < size+1; ++ii) {
            ret += names.at(ii) + types.at(ii) + amounts.at(ii) + temps.at(ii) + targets.at(ii) + times.at(ii) + "\n";
         }
         if (double const totalWater_l = this->rec->mash()->totalMashWater_l(); totalWater_l > 0.0) {
            ret += QString("%1 %2\n").arg(
               tr("Total water:"),
               Measurement::displayAmount(Measurement::Amount{totalWater_l, Measurement::Units::liters})
            );
         }
      }
      return ret;
   }

   QString buildNotesHtml() {
      if (this->rec == nullptr || rec->notes() == "") {
         return "";
      }

      QString notes = QString("<h3>%1</h3>").arg(tr("Notes"));
      // NOTE: (heh) Using the QTextDocument.toHtml() method doesn't really work
      // here. So we cheat and use some newer functionality
      notes += rec->notes().toHtmlEscaped();

      return notes;
   }

   QString buildInstructionTableHtml() {
      if (this->rec == nullptr) {
         return "";
      }

      auto instructions = this->rec->instructions();
      int size = instructions.size();
      if ( size < 1 ) {
         return "";
      }

      QString itable = QString("<h3>%1</h3>").arg(tr("Instructions"));
      itable += "<ol id=\"instruction\">";

      for (int ii = 0; ii < size; ++ii) {
         auto ins = instructions[ii];
         itable += QString("<li>%1</li>").arg( ins->directions());
      }

      itable += "</ol>";

      return itable;
   }

   QString buildInstructionTableTxt() {
      if (this->rec == nullptr) {
         return "";
      }

      QString ret = "";

      QStringList num, text;

      auto instructions = rec->instructions();
      int size = instructions.size();
      if ( size > 0 ) {
         for (int ii = 0; ii < size; ++ii) {
            auto ins = instructions[ii];
            num.append(QString("%1").arg(ii));
            //Wrap instruction text to 75 ( 80 (text separator length) - 5 (num colunm lenght) )
            text.append(QString("- %1").arg(wrapText(ins->directions(), 75)));
         }
         padAllToMaxLength(num, 1);
         //Set a margin to align multiple line instructions
         QString leftMargin = QString("").leftJustified(num.at(0).size() + 2, ' ');
         for (int ii = 0; ii < size; ++ii) {
            QString tmp = text.at(ii);
            tmp.replace("\n", "\n" + leftMargin);
            ret += num.at(ii) + tmp + "\n";
         }
      }
      return ret;
   }

   /**
    * NB: For the calculated values, we have to be careful to show the ones that are stored in the brew log, rather than
    *     to call BrewLog::calculateOg() and so on.  This is because the latter update the brew log.  Printing a recipe
    *     should not change its brew logs!
    */
   QString buildBrewLogsHtml() {
      if (this->rec == nullptr) {
         return "";
      }

      QString bnTable = "";
      auto const brewLogs = rec->brewLogs();
      int size = brewLogs.size();
      if ( size < 1 ) {
         return bnTable;
      }

      for(int ii = 0; ii < size; ++ii) {
         auto note = brewLogs[ii];

         bnTable += QString("<h2>%1 %2</h2>").arg(tr("Brew Date")).arg(note->brewDate_short());

         // PREBOIL, done two-by-two
         bnTable += "<table id=\"brewLog\">";
         bnTable += QString("<caption>%1</caption>").arg(tr("Preboil"));
         bnTable += QString("<tr><td class=\"left\">%1</td><td class=\"value\">%2</td><td class=\"right\">%3</td><td class=\"value\">%4</td></tr>")
                  .arg(BrewLog::localisedName_measuredPreBoilGravity_sg())
                  .arg(Measurement::displayAmount(Measurement::Amount{note->measuredPreBoilGravity_sg(),
                                                                      Measurement::Units::specificGravity}, 3))
                  .arg(BrewLog::localisedName_measuredPreBoilVolume_l())
                  .arg(Measurement::displayAmount(Measurement::Amount{note->measuredPreBoilVolume_l(),
                                                                      Measurement::Units::liters}));

         bnTable += QString("<tr><td class=\"left\">%1</td><td class=\"value\">%2</td><td class=\"right\">%3</td><td class=\"value\">%4</td></tr>")
                  .arg(BrewLog::localisedName_measuredStrikeTemp_c())
                  .arg(Measurement::displayAmount(Measurement::Amount{note->measuredStrikeTemp_c(),
                                                                      Measurement::Units::celsius}))
                  .arg(BrewLog::localisedName_measuredMashFinalTemp_c())
                  .arg(Measurement::displayAmount(Measurement::Amount{note->measuredMashFinalTemp_c(),
                                                                      Measurement::Units::celsius}));

         // Most brew logs don't have any top-up water, so we only show it if it's there
         auto addTopUpRow = [&bnTable](QString const & name, std::optional<double> const topUp_l) {
            if (topUp_l) {
               bnTable +=
                  QString("<tr><td class=\"left\">%1</td><td class=\"value\">%2</td><td></td><td></td></tr>").arg(
                     name,
                     Measurement::displayAmount(Measurement::Amount{*topUp_l, Measurement::Units::liters})
                  );
            }
            return;
         };
         addTopUpRow(BrewLog::localisedName_measuredTopUpPreBoil_l(), note->measuredTopUpPreBoil_l());

         bnTable += QString("<tr><td class=\"left\">%1</td><td class=\"value\">%2</td><td></td><td></td></tr>")
                  .arg(tr("Projected OG"))
                  .arg(Measurement::displayAmount(Measurement::Amount{note->forecastOriginalGravity_sg(),
                                                                      Measurement::Units::specificGravity}, 3));
         bnTable += "</table>";

         // POSTBOIL
         bnTable += "<table id=\"brewLog\">";
         bnTable += QString("<caption>%1</caption>").arg(tr("Postboil"));
         bnTable += QString("<tr><td class=\"left\">%1</td><td class=\"value\">%2</td><td class=\"right\">%3</td><td class=\"value\">%4</td></tr>")
                  .arg(BrewLog::localisedName_measuredOriginalGravity_sg())
                  .arg(Measurement::displayAmount(Measurement::Amount{note->measuredOriginalGravity_sg(),
                                                                      Measurement::Units::specificGravity}, 3))
                  .arg(BrewLog::localisedName_measuredPostBoilVolume_l())
                  .arg(Measurement::displayAmount(Measurement::Amount{note->measuredPostBoilVolume_l(),
                                                                      Measurement::Units::liters}));
         addTopUpRow(BrewLog::localisedName_measuredTopUpPreFermentation_l(), note->measuredTopUpPreFermentation_l());
         bnTable += QString("<tr><td class=\"left\">%1</td><td class=\"value\">%2</td><td class=\"right\">%3</td><td class=\"value\">%4</td></tr>")
                  .arg(BrewLog::localisedName_measuredVolumeIntoFv_l())
                  .arg(Measurement::displayAmount(Measurement::Amount{note->measuredVolumeIntoFv_l(),
                                                                      Measurement::Units::liters}))
                  .arg(BrewLog::localisedName_computedBrewhouseEfficiency_pct())
                  .arg(note->isBrewhouseEfficiencyMeaningful() ?
                       Measurement::displayQuantity(note->computedBrewhouseEfficiency_pct(),
                                                    2,
                                                    NonPhysicalQuantity::Percentage) :
                       tr("N/A"));
         bnTable += QString("<tr><td class=\"left\">%1</td><td class=\"value\">%2%</td></tr>")
                  .arg(tr("Projected ABV"))
                  .arg(Measurement::displayQuantity(note->forecastAlcoholByVolume_pct(), 2));
         bnTable += "</table>";
         if (!note->isBrewhouseEfficiencyMeaningful()) {
            bnTable += QString("<p>%1</p>").arg(BrewLog::explanationOfNoBrewhouseEfficiency());
         }


         // POSTFERMENT
         bnTable += "<table id=\"brewLog\">";
         bnTable += QString("<caption>%1</caption>").arg(tr("Postferment"));
         bnTable += QString("<tr><td class=\"left\">%1</td><td class=\"value\">%2</td><td class=\"right\">%3</td><td class=\"value\">%4</td></tr>")
                  .arg(BrewLog::localisedName_measuredFinalGravity_sg())
                  .arg(Measurement::displayAmount(Measurement::Amount{note->measuredFinalGravity_sg(),
                                                                      Measurement::Units::specificGravity}, 3))
                  .arg(BrewLog::localisedName_measuredFinalVolume_l())
                  .arg(Measurement::displayAmount(Measurement::Amount{note->measuredFinalVolume_l(),
                                                                      Measurement::Units::liters}));

         bnTable += QString("<tr><td class=\"left\">%1</td><td class=\"value\">%2</td><td class=\"right\">%3</td><td class=\"value\">%4</td></tr>")
                  .arg(tr("Date"))
                  .arg(note->fermentDate_short())
                  .arg(tr("ABV"))
                  .arg(Measurement::displayQuantity(note->computedAlcoholByVolume_pct(), 2));
         bnTable += "</table>";

      }

      return bnTable;
   }

   QString buildHtmlFooter() {
      return "</div></body></html>";
   }

   std::unique_ptr<QString> textSeparator;
   Recipe* rec;

};


RecipeFormatter::RecipeFormatter(QWidget* parent) : QObject{parent},
                                                    pimpl{std::make_unique<impl>()} {
   return;
}

// See https://herbsutter.com/gotw/_100/ for why we need to explicitly define the destructor here (and not in the
// header file)
RecipeFormatter::~RecipeFormatter() = default;


void RecipeFormatter::setRecipe(Recipe* recipe) {
   this->pimpl->rec = recipe;
   return;
}



QString RecipeFormatter::getHtmlFormat(QList<Recipe*> recipes) {
   Recipe *current = this->pimpl->rec;

   QString hDoc = this->pimpl->buildHtmlHeader();

   // build a toc -- why do I do this to myself?
   hDoc += "<ul>";
   for (auto foo : recipes) {
       hDoc += QString("<li><a href=\"#%1\">%1</a></li>").arg(foo->name());
   }
   hDoc += "</ul>";

   for (auto foo : recipes) {
      this->pimpl->rec = foo;
      hDoc += QString("<a name=\"%1\"></a>").arg(foo->name());
      hDoc += this->pimpl->buildStatTableHtml();
      hDoc += this->pimpl->buildFermentableTableHtml();
      hDoc += this->pimpl->buildHopsTableHtml();
      hDoc += this->pimpl->buildMiscTableHtml();
      hDoc += this->pimpl->buildYeastTableHtml();
      hDoc += this->pimpl->buildMashTableHtml();
      hDoc += this->pimpl->buildNotesHtml();
      hDoc += this->pimpl->buildInstructionTableHtml();
      hDoc += this->pimpl->buildBrewLogsHtml();
      hDoc += "<p></p>";
   }
   hDoc += this->pimpl->buildHtmlFooter();

   this->pimpl->rec = current;
   return hDoc;
}

QString RecipeFormatter::getHtmlFormat() {
   QString pDoc = this->pimpl->buildHtmlHeader();
   pDoc += this->pimpl->buildStatTableHtml();
   pDoc += this->pimpl->buildFermentableTableHtml();
   pDoc += this->pimpl->buildHopsTableHtml();
   pDoc += this->pimpl->buildMiscTableHtml();
   pDoc += this->pimpl->buildYeastTableHtml();
   pDoc += this->pimpl->buildMashTableHtml();
   pDoc += this->pimpl->buildNotesHtml();
   pDoc += this->pimpl->buildBrewLogsHtml();
   pDoc += this->pimpl->buildHtmlFooter();

   return pDoc;
}

QString RecipeFormatter::buildHtmlHeader() {
   return this->pimpl->buildHtmlHeader();
}

QString RecipeFormatter::buildHtmlFooter() {
   return this->pimpl->buildHtmlFooter();
}

QString RecipeFormatter::getBBCodeFormat() {
   if (this->pimpl->rec == nullptr) {
      return "";
   }

   QString tmp = "";
   QRegularExpression const regexp{"(^[^\n]*\n)(.*$)"}; // Regexp to match the first line of tables

   auto style = this->pimpl->rec->style();

   QString ret = "[size=150][color=#004080][b][u]";
   ret += QString("%1 - %2 (%3%4)").arg(this->pimpl->rec->name())
         .arg( style ? style->name() : tr("unknown style"))
         .arg( style ? style->categoryNumber() : tr("N/A"))
         .arg( style ? style->styleLetter() : "");
   ret += "[/b][/u][/color][/size]\n\n";
   ret += "[pre]" + this->pimpl->buildStatTableTxt() + "[/pre]";
   if ((tmp = this->pimpl->buildFermentableTableTxt()) != "") {
      tmp.replace(regexp, "[b]\\1[/b]\\2");
      ret += "\n[color=#004080][b]" + tr("Fermentables") + "[/b][/color]\n";
      ret += "[pre]" + tmp + "[/pre]";
   }
   if ((tmp = this->pimpl->buildHopsTableTxt()) != "") {
      tmp.replace(regexp, "[b]\\1[/b]\\2");
      ret += "\n[color=#004080][b]" + tr("Hops") + "[/b][/color]\n";
      ret += "[pre]" + tmp + "[/pre]";
   }
   if ((tmp = this->pimpl->buildMiscTableTxt()) != "") {
      tmp.replace(regexp, "[b]\\1[/b]\\2");
      ret += "\n[color=#004080][b]" + tr("Miscs") + "[/b][/color]\n";
      ret += "[pre]" + tmp + "[/pre]";
   }
   if ((tmp = this->pimpl->buildYeastTableTxt()) != "") {
      tmp.replace(regexp, "[b]\\1[/b]\\2");
      ret += "\n[color=#004080][b]" + tr("Yeasts") + "[/b][/color]\n";
      ret += "[pre]" + tmp + "[/pre]";
   }
   if ((tmp = this->pimpl->buildMashTableTxt()) != "") {
      tmp.replace(regexp, "[b]\\1[/b]\\2");
      ret += "\n[color=#004080][b]" + tr("Mash") + "[/b][/color]\n";
      ret += "[pre]" + tmp + "[/pre]";
   }
   if ((tmp = this->pimpl->rec->notes()) != "") {
      ret += "\n[color=#004080][b]" + tr("Notes") + "[/b][/color]\n";
      ret += "[pre]" + tmp + "[/pre]";
   }
   if ((tmp = this->pimpl->buildInstructionTableTxt()) != "") {
      ret += "\n[color=#004080][b]" + tr("Instructions") + "[/b][/color]\n";
      ret += "[pre]" + tmp + "[/pre]";
   }

   return ret;
}

void RecipeFormatter::toTextClipboard() {
   QApplication::clipboard()->setText(this->pimpl->getTextFormat());
}