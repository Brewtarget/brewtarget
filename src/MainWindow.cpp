/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * MainWindow.cpp is part of Brewtarget, and is copyright the following authors 2009-2027:
 *   • Aidan Roberts <aidanr67@gmail.com>
 *   • A.J. Drobnich <aj.drobnich@gmail.com>
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Dan Cavanagh <dan@dancavanagh.com>
 *   • Daniel Moreno <danielm5@users.noreply.github.com>
 *   • Daniel Pettersson <pettson81@gmail.com>
 *   • David Grundberg <individ@acc.umu.se>
 *   • Jonatan Pålsson <jonatan.p@gmail.com>
 *   • Kregg Kemper <gigatropolis@yahoo.com>
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Markus Mårtensson <mackan.90@gmail.com>
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Maxime Lavigne <duguigne@gmail.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Ryan Hoobler <rhoob@yahoo.com>
 *   • Rodrigo F Andreoli <rodrigoandriollo@gmail.com>
 *   • Samuel Östling <MrOstling@gmail.com>
 *   • Ted Wright <tedwright@users.sourceforge.net>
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
#include "MainWindow.h"

#if defined(Q_OS_WIN)
   #include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex> // For std::once_flag etc
#include <tuple>

#include <QAction>
#include <QBrush>
#include <QDesktopServices>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QIcon>
#include <QIODevice>
#include <QLinearGradient>
#include <QLineEdit>
#include <QList>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QPen>
#include <QPixmap>
#include <QScreen>
#include <QSpacerItem>
#include <QSize>
#include <QString>
#include <QTextStream>
#include <QtGui>
#include <QToolButton>
#include <QUndoStack>
#include <QUrl>
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>

#include "AboutDialog.h"
#include "Application.h"
#include "BrewLogWidget.h"
#include "BeerColorWidget.h"
#include "BrewReadyBeersWindow.h"
#include "BtDatePopup.h"
#include "BtHorizontalTabs.h"
#include "BtTabWidget.h"
#include "HelpDialog.h"
#include "Html.h"
#include "Localization.h"
#include "MashAutoAdjuster.h"
#include "OptionDialog.h"
#include "PrintAndPreviewDialog.h"
#include "RangedSlider.h"
#include "RecipeFormatter.h"
#include "StockFormatter.h"
#include "StockWindow.h"
#include "calculations/Algorithms.h"
#include "calculations/ColorMethods.h"
#include "catalogs/BoilCatalog.h"
#include "catalogs/EquipmentCatalog.h"
#include "catalogs/FermentableCatalog.h"
#include "catalogs/FermentationCatalog.h"
#include "catalogs/HopCatalog.h"
#include "catalogs/MashCatalog.h"
#include "catalogs/MiscCatalog.h"
#include "catalogs/StyleCatalog.h"
#include "catalogs/WaterCatalog.h"
#include "catalogs/YeastCatalog.h"
#include "config.h"
#include "config/PersistentSettings.h"
#include "database/Database.h"
#include "database/ObjectStoreWrapper.h"
#include "editors/BoilEditor.h"
#include "editors/BoilStepEditor.h"
#include "editors/EquipmentEditor.h"
#include "editors/FermentableEditor.h"
#include "editors/FermentationEditor.h"
#include "editors/FermentationStepEditor.h"
#include "editors/HopEditor.h"
#include "editors/MashEditor.h"
#include "editors/MashStepEditor.h"
#include "editors/MiscEditor.h"
#include "editors/StyleEditor.h"
#include "editors/WaterEditor.h"
#include "editors/YeastEditor.h"
#include "measurement/Measurement.h"
#include "measurement/Unit.h"
#include "model/RecipeUtils.h"
#include "model/Boil.h"
#include "model/BrewLog.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Fermentation.h"
#include "model/FermentationStep.h"
#include "model/Folder.h"
#include "model/Mash.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionYeast.h"
#include "model/StockPurchaseFermentable.h"
#include "model/StockPurchaseHop.h"
#include "model/StockPurchaseMisc.h"
#include "model/StockPurchaseYeast.h"
#include "model/Style.h"
#include "model/Yeast.h"
#include "qtModels/sortFilterProxyModels/FermentableSortFilterProxyModel.h"
#include "qtModels/sortFilterProxyModels/RecipeAdditionFermentableSortFilterProxyModel.h"
#include "qtModels/sortFilterProxyModels/RecipeAdditionHopSortFilterProxyModel.h"
#include "qtModels/sortFilterProxyModels/RecipeAdditionMiscSortFilterProxyModel.h"
#include "qtModels/sortFilterProxyModels/RecipeAdditionYeastSortFilterProxyModel.h"
#include "qtModels/sortFilterProxyModels/StyleSortFilterProxyModel.h"
#include "qtModels/tableModels/BoilStepTableModel.h"
#include "qtModels/tableModels/FermentableTableModel.h"
#include "qtModels/tableModels/FermentationStepTableModel.h"
#include "qtModels/tableModels/MashStepTableModel.h"
#include "qtModels/tableModels/RecipeAdditionFermentableTableModel.h"
#include "qtModels/tableModels/RecipeAdditionHopTableModel.h"
#include "qtModels/tableModels/RecipeAdditionMiscTableModel.h"
#include "qtModels/tableModels/RecipeAdditionYeastTableModel.h"
#include "serialization/ImportExport.h"
#include "tools/AlcoholTool.h"
#include "tools/AncestorDialog.h"
#include "tools/UnitConversionTool.h"
#include "tools/HydrometerTool.h"
#include "tools/OgCorrectionTool.h"
#include "tools/PitchDialog.h"
#include "tools/PrimingDialog.h"
#include "tools/RefractoDialog.h"
#include "tools/ScaleRecipeTool.h"
#include "tools/StrikeWaterDialog.h"
#include "tools/TimerMainDialog.h"
#include "undoRedo/RelationalUndoableUpdate.h"
#include "undoRedo/Undoable.h"
#include "undoRedo/UndoableAddOrRemove.h"
#include "undoRedo/UndoableAddOrRemoveList.h"
#include "utils/BtStringConst.h"
#include "utils/FuzzyCompare.h"
#include "utils/VeriTable.h"
#include "utils/OptionalHelpers.h"

#ifdef MANUALLY_INCLUDE_MOC
   // Explicitly doing this include reduces potential problems with AUTOMOC when compiling with CMake
   #include "moc_MainWindow.cpp"
#endif

namespace {
   using VoidFunctionNoParams = void (MainWindow::*)(void);

   template<class NE> constexpr VoidFunctionNoParams callbackFunctionFor();
   template<> constexpr VoidFunctionNoParams callbackFunctionFor<Style       >() { return &MainWindow::updateStyleInUi;        }
   template<> constexpr VoidFunctionNoParams callbackFunctionFor<Equipment   >() { return &MainWindow::updateEquipmentInUi;    }
   template<> constexpr VoidFunctionNoParams callbackFunctionFor<Mash        >() { return &MainWindow::updateMashInUi;         }
   template<> constexpr VoidFunctionNoParams callbackFunctionFor<Boil        >() { return &MainWindow::updateBoilInUi;         }
   template<> constexpr VoidFunctionNoParams callbackFunctionFor<Fermentation>() { return &MainWindow::updateFermentationInUi; }
   template<> constexpr VoidFunctionNoParams callbackFunctionFor<Water       >() { return nullptr; }

   /**
    * \brief Generates the pop-up you see when you hover over the application logo image above the trees, which is
    *        supposed to show the database type you are connected to, and some useful related information.
    */
   QString getLabelToolTip() {
      Database const & database = Database::instance();
      QString toolTip{};
      QTextStream toolTipAsStream{&toolTip};
      toolTipAsStream <<
         "<html><head><style type=\"text/css\">" << Html::getCss(":/css/tooltip.css") << "</style></head>"
         "<body>"
         "<div id=\"headerdiv\">"
         "<table id=\"tooltip\">"
         "<caption>Using " << DatabaseHelper::getNameFromDbTypeName(database.dbType()) << "</caption>";
      auto connectionParms = database.displayableConnectionParms();
      for (auto parm : connectionParms) {
         toolTipAsStream <<
            "<tr><td class=\"left\">" << parm.first << ": </td><td class=\"value\">" << parm.second << "</td>";
      }
      toolTipAsStream << "</table></body></html>";
      return toolTip;
   }

   // We only want one instance of MainWindow, but we'd also like to be able to delete it when the program shuts down
   MainWindow * mainWindowInstance = nullptr;

   void createMainWindowInstance() {
      mainWindowInstance = new MainWindow();
      return;
   }

   /**
    *
    */
   //
   // Lower end of the OG and FG sliders.  (Note that we also use this as the lower end of the "preferred" range when
   // the Style doesn't specify a minimum.)
   //
   double constexpr densitySliderMin_sg = 1.000;
   double constexpr ogSliderMax_sg      = 1.120;
   double constexpr fgSliderMax_sg      = 1.030;

   //! Range of the IBU slider
   double constexpr ibuSliderMin =   0.0;
   double constexpr ibuSliderMax = 120.0;

   /**
    * \brief Where a Style does not specify one or both ends of a range (eg because there is no meaningful OG range for
    *        a specialty style), we use the corresponding end(s) of the slider as the end(s) of the "preferred" range.
    *        This is the same approach as for ABV in \c MainWindow::displayRangesEtcForCurrentRecipeStyle.
    */
   QPair<double, double> rangeOrSliderLimits(std::optional<double> const minValue,
                                             std::optional<double> const maxValue,
                                             double const sliderMin,
                                             double const sliderMax) {
      return {minValue.value_or(sliderMin), maxValue.value_or(sliderMax)};
   }

   void updateDensitySlider(RangedSlider & slider,
                            SmartLabel const & label,
                            std::optional<double> const minCanonicalValue,
                            std::optional<double> const maxCanonicalValue,
                            double const maxPossibleCanonicalValue) {
      auto const [preferredMin, preferredMax] = rangeOrSliderLimits(minCanonicalValue,
                                                                    maxCanonicalValue,
                                                                    densitySliderMin_sg,
                                                                    maxPossibleCanonicalValue);
      slider.setPreferredRange(label.getRangeToDisplay(preferredMin       , preferredMax             ));
      slider.setRange         (label.getRangeToDisplay(densitySliderMin_sg, maxPossibleCanonicalValue));

      Measurement::UnitSystem const & displayUnitSystem = label.getDisplayUnitSystem();
      if (displayUnitSystem == Measurement::UnitSystems::density_Plato) {
         slider.setPrecision(1);
         slider.setTickMarks(2, 5);
      } else {
         slider.setPrecision(3);
         slider.setTickMarks(0.010, 2);
      }
      return;
   }

   //
   // Range of colors, in SRM, shown on the color bar.  Note that the bar's background gradient (see
   // MainWindow::impl::updateColorBarGradient) has to cover the same range.
   //
   double constexpr colorBarMin_srm =  1.0;
   double constexpr colorBarMax_srm = 44.0;

   /**
    *
    */
   void updateColorSlider(RangedSlider & slider,
                          SmartLabel const & label,
                          std::optional<double> const minCanonicalValue,
                          std::optional<double> const maxCanonicalValue) {
      auto const [preferredMin, preferredMax] = rangeOrSliderLimits(minCanonicalValue,
                                                                    maxCanonicalValue,
                                                                    colorBarMin_srm,
                                                                    colorBarMax_srm);
      slider.setPreferredRange(label.getRangeToDisplay(preferredMin   , preferredMax   ));
      slider.setRange         (label.getRangeToDisplay(colorBarMin_srm, colorBarMax_srm));

      Measurement::UnitSystem const & displayUnitSystem = label.getDisplayUnitSystem();
      slider.setTickMarks(displayUnitSystem == Measurement::UnitSystems::color_StandardReferenceMethod ? 10 : 40, 2);

      return;
   }

   /**
    * \brief Set the text of a label, with or without a warning sign after it.  (A separate icon would take up space in
    *        the layout even when hidden.)
    *
    * \param label
    * \param text  Needs to match the label's text in mainWindow.ui, so that it gets the same translation
    * \param showWarning
    */
   void setLabelText(QLabel & label, QString const & text, bool const showWarning) {
      if (!showWarning) {
         label.setText(text);
         return;
      }
      //
      // I've tried a couple of approaches here.  Using Unicode character ⚠ (U+26A0) works, but is a bit bland.  The
      // next character in the range (U+26A1) is more colourful, but doesn't render properly in every font.  So,
      // instead, we go the hard way and use markup to insert our own image.
      //
      QFontMetrics const fontMetrics(label.font());
      int const iconSize = fontMetrics.height(); // Alternatively, .capHeight() would be a bit smaller.
      label.setText(
         QString{
            "%1 <img src=\":/images/warning.svg\" width=\"%2\" height=\"%2\" style=\"vertical-align: middle;\">"
         }.arg(text).arg(iconSize)
      );
      return;
   }
}

// This private implementation class holds all private non-virtual members of MainWindow
class MainWindow::impl {
public:
   explicit impl(MainWindow & self) :
      m_self{self},
      m_fermentableAdditionsVeriTable{},
      m_hopAdditionsVeriTable        {},
      m_miscAdditionsVeriTable       {},
      m_yeastAdditionsVeriTable      {} {
      return;
   }

   ~impl() = default;

   /**
    * \brief Configure the tables and their proxies
    *
    *        Anything creating new tables models, filter proxies and configuring the two should go in here
    */
   void setupTables() {
      this->m_fermentableAdditionsVeriTable.setup(m_self. fermentableAdditionTable, this->m_fermentableEditor.get(), m_self.pushButton_removeFerm , m_self.pushButton_editFerm );
      this->        m_hopAdditionsVeriTable.setup(m_self.         hopAdditionTable, this->        m_hopEditor.get(), m_self.pushButton_removeHop  , m_self.pushButton_editHop  );
      this->       m_miscAdditionsVeriTable.setup(m_self.        miscAdditionTable, this->       m_miscEditor.get(), m_self.pushButton_removeMisc , m_self.pushButton_editMisc );
      this->      m_yeastAdditionsVeriTable.setup(m_self.       yeastAdditionTable, this->      m_yeastEditor.get(), m_self.pushButton_removeYeast, m_self.pushButton_editYeast);

      // Make the fermentable table show grain percentages in row headers.
      this->m_fermentableAdditionsVeriTable.m_tableModel->setDisplayPercentages(true);

      // RecipeAdditionHop table show IBUs in row headers.
      this->m_hopAdditionsVeriTable.m_tableModel->setShowIBUs(true);

      // Enable sorting in the main tables.
      this->m_fermentableAdditionsVeriTable.setSortColumn(RecipeAdditionFermentableTableModel::ColumnIndex::Amount);
      this->        m_hopAdditionsVeriTable.setSortColumn(        RecipeAdditionHopTableModel::ColumnIndex::Time  );
      this->       m_miscAdditionsVeriTable.setSortColumn(       RecipeAdditionMiscTableModel::ColumnIndex::Time  );
      this->      m_yeastAdditionsVeriTable.setSortColumn(      RecipeAdditionYeastTableModel::ColumnIndex::Name  );

      return;
   }

   //! \brief Previously called setupContextMenu
   void setupTreeViews() {

      m_self.treeView_recipe->init(*this->m_ancestorDialog, *this->m_optionDialog);

      m_self.treeView_style          ->init(*this->m_styleEditor          );
      m_self.treeView_equipment      ->init(*this->m_equipmentEditor      );
      m_self.treeView_mash           ->init(*this->m_mashEditor           );
      m_self.treeView_boil           ->init(*this->m_boilEditor           );
      m_self.treeView_fermentation   ->init(*this->m_fermentationEditor   );
      m_self.treeView_fermentable    ->init(*this->m_fermentableEditor    );
      m_self.treeView_hop            ->init(*this->m_hopEditor            );
      m_self.treeView_misc           ->init(*this->m_miscEditor           );
      m_self.treeView_yeast          ->init(*this->m_yeastEditor          );
      m_self.treeView_water          ->init(*this->m_waterEditor          );

      connect(m_self.treeView_recipe, &RecipeTreeView::recipeSpawn, &m_self, &MainWindow::versionedRecipe);
      return;
   }

   /**
    * \brief Create the dialogs, including the file dialogs
    *
    *        Most dialogs are initialized in here. That should include any initial configurations as well.
    */
   void setupDialogs() {
      // Catalogs
      m_boilCatalog         = std::make_unique<        BoilCatalog>(&m_self);
      m_equipmentCatalog    = std::make_unique<   EquipmentCatalog>(&m_self);
      m_fermentableCatalog  = std::make_unique< FermentableCatalog>(&m_self);
      m_fermentationCatalog = std::make_unique<FermentationCatalog>(&m_self);
      m_hopCatalog          = std::make_unique<         HopCatalog>(&m_self);
      m_mashCatalog         = std::make_unique<        MashCatalog>(&m_self);
      m_miscCatalog         = std::make_unique<        MiscCatalog>(&m_self);
      m_styleCatalog        = std::make_unique<       StyleCatalog>(&m_self);
      m_waterCatalog        = std::make_unique<       WaterCatalog>(&m_self);
      m_yeastCatalog        = std::make_unique<       YeastCatalog>(&m_self);

      // Editors
      m_boilEditor                 = std::make_unique<BoilEditor                >(&m_self);
      m_boilStepEditor             = std::make_unique<BoilStepEditor            >(&m_self);
      m_equipmentEditor            = std::make_unique<EquipmentEditor           >(&m_self);
      m_fermentableEditor          = std::make_unique<FermentableEditor         >(&m_self);
      m_fermentationEditor         = std::make_unique<FermentationEditor        >(&m_self);
      m_fermentationStepEditor     = std::make_unique<FermentationStepEditor    >(&m_self);
      m_hopEditor                  = std::make_unique<HopEditor                 >(&m_self);
      m_mashEditor                 = std::make_unique<MashEditor                >(&m_self);
      m_mashStepEditor             = std::make_unique<MashStepEditor            >(&m_self);
      m_miscEditor                 = std::make_unique<MiscEditor                >(&m_self);
      m_styleEditor                = std::make_unique<StyleEditor               >(&m_self);
      m_waterEditor                = std::make_unique<WaterEditor               >(&m_self);
      m_yeastEditor                = std::make_unique<YeastEditor               >(&m_self);

      // Other
      m_aboutDialog                = std::make_unique<AboutDialog               >(&m_self);
      m_helpDialog                 = std::make_unique<HelpDialog                >(&m_self);
      m_stockWindow                = std::make_unique<StockWindow               >(&m_self);
      // No parent -- see comment in BrewReadyBeersWindow.h
      m_brewReadyBeersWindow       = std::make_unique<BrewReadyBeersWindow      >(nullptr);
      m_optionDialog               = std::make_unique<OptionDialog              >(&m_self);
      m_recipeScaler               = std::make_unique<ScaleRecipeTool           >(&m_self);
      m_recipeFormatter            = std::make_unique<RecipeFormatter           >(&m_self);
      m_printAndPreviewDialog      = std::make_unique<PrintAndPreviewDialog     >(&m_self);
      m_ogCorrectionTool           = std::make_unique<OgCorrectionTool          >(&m_self);
      m_unitConversionTool         = std::make_unique<UnitConversionTool        >(&m_self);
      m_hydrometerTool             = std::make_unique<HydrometerTool            >(&m_self);
      m_alcoholTool                = std::make_unique<AlcoholTool               >(&m_self);
      m_timerMainDialog            = std::make_unique<TimerMainDialog           >(&m_self);
      m_primingDialog              = std::make_unique<PrimingDialog             >(&m_self);
      m_strikeWaterDialog          = std::make_unique<StrikeWaterDialog         >(&m_self);
      m_refractoDialog             = std::make_unique<RefractoDialog            >(&m_self);
      m_pitchDialog                = std::make_unique<PitchDialog               >(&m_self);
      m_btDatePopup                = std::make_unique<BtDatePopup               >(&m_self);
      m_ancestorDialog             = std::make_unique<AncestorDialog            >(&m_self);

      return;
   }

   /**
    * \brief Configure combo boxes and their list models
    *
    *        Any new combo boxes, along with their list models, should be initialized here
    */
   void setupComboBoxes() {
      m_self.   equipmentComboBox->init();
      m_self.       styleComboBox->init();
      m_self.        mashComboBox->init();
      m_self.        boilComboBox->init();
      m_self.fermentationComboBox->init();

      return;
   }

   /**
    * \brief Use this for adding \c RecipeAdditionHop etc
    *
    * \param ra The recipe addition object - eg \c RecipeAdditionFermentable, \c RecipeAdditionHop, etc
    */
   template<class RA>
   void doRecipeAddition(std::shared_ptr<RA> ra) {
      Q_ASSERT(ra);

      Undoable::doOrRedoUpdate(
         newUndoableAddOrRemove(*this->m_recipeObs,
                                &Recipe::addAddition<RA>,
                                ra,
                                &Recipe::removeAddition<RA>,
                                QString(tr("Add %1 to recipe")).arg(RA::localisedName()))
      );

      //
      // Since we just added an ingredient, switch the focus to the tab that lists that type of ingredient.  We rely here
      // on the individual tabs following a naming convention (recipeHopTab, recipeFermentableTab, etc)
      // Note that we want the untranslated class name because this is not for display but to refer to a QWidget inside
      // tabWidget_ingredients
      //
      auto const widgetName = QString("recipe%1Tab").arg(RA::IngredientClass::staticMetaObject.className());
      qDebug() << Q_FUNC_INFO << widgetName;
      QWidget * widget = this->m_self.tabWidget_ingredients->findChild<QWidget *>(widgetName);
      Q_ASSERT(widget);
      this->m_self.tabWidget_ingredients->setCurrentWidget(widget);

      // We don't need to call this->pimpl->m_hopAdditionsTableModel->addHop(hop) here (or the equivalent for
      // fermentable, misc or yeast) because the change to the recipe will already have triggered the necessary updates
      // to this->pimpl->m_hopAdditionsTableModel/this->pimpl->m_fermentableTableModel/etc.
      return;
   }

   // This Identifier struct is a "trick" to use overloading to get around the fact that we can't specialise a templated
   // function inside the class declaration.
   template<typename T> struct Identifier { typedef T type; };
   auto & stepEditor(Identifier<MashStep        > const) const { return *this->        m_mashStepEditor; }
   auto & stepEditor(Identifier<BoilStep        > const) const { return *this->        m_boilStepEditor; }
   auto & stepEditor(Identifier<FermentationStep> const) const { return *this->m_fermentationStepEditor; }
   template<class StepClass> auto & getStepEditor() const { return this->stepEditor(Identifier<StepClass>{}); }

   // Here we have a parameter anyway, so we can just use overloading directly
   //
   // For each of Mash, Boil and Fermentation, the widgets we use to show whether the Recipe's one is shared and/or
   // locked, and to disable changes to it when it is locked.  (Same Identifier trick as for stepEditor.)
   //
   QLabel & statusLabel(Identifier<Mash        > const) const { return *this->m_self.label_mashStatus        ; }
   QLabel & statusLabel(Identifier<Boil        > const) const { return *this->m_self.label_boilStatus        ; }
   QLabel & statusLabel(Identifier<Fermentation> const) const { return *this->m_self.label_fermentationStatus; }
   QWidget & stepsWidget(Identifier<Mash        > const) const { return *this->m_self.mashStepsWidget        ; }
   QWidget & stepsWidget(Identifier<Boil        > const) const { return *this->m_self.boilStepsWidget        ; }
   QWidget & stepsWidget(Identifier<Fermentation> const) const { return *this->m_self.fermentationStepsWidget; }
   QWidget & comboBox(Identifier<Mash        > const) const { return *this->m_self.mashComboBox        ; }
   QWidget & comboBox(Identifier<Boil        > const) const { return *this->m_self.boilComboBox        ; }
   QWidget & comboBox(Identifier<Fermentation> const) const { return *this->m_self.fermentationComboBox; }
   QMetaObject::Connection & sharingConnection(Identifier<Mash        > const) { return this->m_mashSharingConnection        ; }
   QMetaObject::Connection & sharingConnection(Identifier<Boil        > const) { return this->m_boilSharingConnection        ; }
   QMetaObject::Connection & sharingConnection(Identifier<Fermentation> const) { return this->m_fermentationSharingConnection; }

   /**
    * \brief Show whether the current Recipe's Mash / Boil / Fermentation is shared with other recipes and/or locked,
    *        and stop the user changing its steps on the Recipe's tab if it is locked (including because it is used by
    *        a locked recipe -- see \c RecipeUtils::lockReason).
    *
    *        Should be called whenever the Recipe changes (including when it is locked/unlocked).
    */
   template<class NE> void updateProcessStatus() {
      QLabel & label = this->statusLabel(Identifier<NE>{});
      QWidget & steps = this->stepsWidget(Identifier<NE>{});
      QMetaObject::Connection & connection = this->sharingConnection(Identifier<NE>{});
      QObject::disconnect(connection);

      bool const recipeLocked = this->m_recipeObs && this->m_recipeObs->locked();
      // You can't change which mash etc a locked recipe uses
      this->comboBox(Identifier<NE>{}).setEnabled(this->m_recipeObs && !recipeLocked);

      // See comment on Recipe::get for why we need template keyword here
      std::shared_ptr<NE> const item = this->m_recipeObs ? this->m_recipeObs->template get<NE>() : nullptr;
      if (!item) {
         label.clear();
         label.setToolTip("");
         steps.setEnabled(this->m_recipeObs && !recipeLocked);
         return;
      }

      //
      // Watch the item so that we update if, eg, it gets locked or unlocked in its editor
      //
      connection = this->m_self.connect(
         item.get(),
         &NamedEntity::changed,
         &this->m_self,
         [this](QMetaProperty prop, [[maybe_unused]] QVariant val) {
            if (prop.name() == PropertyNames::LockablePropertyBase::locked) {
               this->updateProcessStatus<NE>();
            }
            return;
         }
      );

      RecipeUtils::LockReason const lockReason = RecipeUtils::lockReason(*item);
      qsizetype const numOtherRecipes = RecipeUtils::recipesUsing(*item).size() - 1;
      QStringList summary;
      if (lockReason == RecipeUtils::LockReason::ItemLocked) {
         summary.append(MainWindow::tr("Locked"));
      } else if (lockReason == RecipeUtils::LockReason::UsedByLockedRecipe && !recipeLocked) {
         // If the current recipe is locked, that's already shown elsewhere, so we don't need to say it here
         summary.append(MainWindow::tr("Used by a locked recipe"));
      }
      if (numOtherRecipes > 0) {
         summary.append(MainWindow::tr("Shared with %n other recipe(s)", "", numOtherRecipes));
      } else {
         summary.append(MainWindow::tr("Used only by this recipe"));
      }
      QString toolTip = RecipeUtils::describeSharingAndLocking(*item, this->m_recipeObs);
      if constexpr (std::is_same_v<NE, Mash>) {
         // See MashStepTableModel::validate
         MashStepTableModel const * const model = this->m_self.mashStepsWidget->tableModel();
         if (model && model->hasProblems()) {
            summary.append(MainWindow::tr("⚠ Problems found"));
            toolTip += "\n\n" + model->allProblemsDisplayable();
         }
      }
      label.setText(summary.join(MainWindow::tr(" · ")));
      label.setToolTip(toolTip);
      steps.setEnabled(lockReason == RecipeUtils::LockReason::NotLocked);
      return;
   }

   /**
    * \brief Show the strike water for the current Recipe's Mash and, if that isn't right for the recipe, what we would
    *        suggest instead -- see \c MashAutoAdjuster::strikeWater.
    *
    *        Should be called whenever the Recipe changes.  Not everything that affects the strike water changes one of
    *        the Recipe's calculated values (eg the initial grain temperature on the Mash only affects the strike water
    *        temperature), so we also watch the Mash and the Equipment directly.
    */
   void updateStrikeWater() {
      QObject::disconnect(this->m_strikeWaterMashConnection     );
      QObject::disconnect(this->m_strikeWaterEquipmentConnection);

      QLabel & label = *this->m_self.label_strikeWater;
      if (!this->m_recipeObs) {
         label.clear();
         label.setToolTip("");
         return;
      }
      auto update = [this]([[maybe_unused]] QMetaProperty prop, [[maybe_unused]] QVariant val) {
         this->updateStrikeWater();
         return;
      };
      if (auto const mash = this->m_recipeObs->mash(); mash) {
         this->m_strikeWaterMashConnection =
            this->m_self.connect(mash.get(), &NamedEntity::changed, &this->m_self, update);
      }
      if (auto const equipment = this->m_recipeObs->equipment(); equipment) {
         this->m_strikeWaterEquipmentConnection =
            this->m_self.connect(equipment.get(), &NamedEntity::changed, &this->m_self, update);
      }

      auto const display = [](MashAutoAdjuster::StrikeWater::Values const & values) -> QString {
         QString const amount = values.amount_l ?
            Measurement::displayAmount(Measurement::Amount{*values.amount_l, Measurement::Units::liters}, 1) : QString{};
         QString const temp = values.temp_c ?
            Measurement::displayAmount(Measurement::Amount{*values.temp_c, Measurement::Units::celsius}, 1) : QString{};
         return amount.isEmpty() ? temp : temp.isEmpty() ? amount : MainWindow::tr("%1 at %2").arg(amount, temp);
      };

      auto const strikeWater = MashAutoAdjuster::strikeWater(*this->m_recipeObs);
      QString const actual    = strikeWater ? display(strikeWater->actual) : QString{};
      QString const suggested = strikeWater && strikeWater->suggested ? display(*strikeWater->suggested) : QString{};

      QString text = "";
      if (!actual.isEmpty() && !suggested.isEmpty()) {
         text = MainWindow::tr("Strike water: %1 (suggested: %2)").arg(actual, suggested);
      } else if (!actual.isEmpty()) {
         text = MainWindow::tr("Strike water: %1").arg(actual);
      } else if (!suggested.isEmpty()) {
         text = MainWindow::tr("Suggested strike water: %1").arg(suggested);
      }
      QString toolTip = "";
      if (!text.isEmpty()) {
         toolTip = MainWindow::tr("The water for the first step of the mash.");
         if (!suggested.isEmpty()) {
            toolTip += "  " + MainWindow::tr(
               "The suggestion is based on the grain, equipment and mash thickness.  To use it, click Auto-Adjust in the "
               "Mash Editor."
            );
         }
      }
      label.setText(text);
      label.setToolTip(toolTip);
      return;
   }

   //! \brief Show the total amount of hops in the current Recipe.  Should be called whenever the Recipe changes.
   void updateTotalHops() {
      QString const totalHops = this->m_recipeObs ? RecipeUtils::describeHopTotals(*this->m_recipeObs) : QString{};
      this->m_self.label_totalHops->setText(totalHops.isEmpty() ? QString{} : MainWindow::tr("Total: %1").arg(totalHops));
      return;
   }

   void updateAllProcessStatuses() {
      this->updateProcessStatus<Mash        >();
      this->updateProcessStatus<Boil        >();
      this->updateProcessStatus<Fermentation>();
      return;
   }

   void setStepOwner(std::shared_ptr<Mash> stepOwner) {
      this->m_recipeObs->setMash(stepOwner);
      this->m_mashStepEditor->setOwner(stepOwner);
      this->m_self.mashStepsWidget->setOwner(stepOwner);
      return;
   }
   void setStepOwner(std::shared_ptr<Boil> stepOwner) {
      this->m_recipeObs->setBoil(stepOwner);
      this->m_boilStepEditor->setOwner(stepOwner);
      this->m_self.boilStepsWidget->setOwner(stepOwner);
      return;
   }
   void setStepOwner(std::shared_ptr<Fermentation> stepOwner) {
      this->m_recipeObs->setFermentation(stepOwner);
      this->m_fermentationStepEditor->setOwner(stepOwner);
      this->m_self.fermentationStepsWidget->setOwner(stepOwner);
      return;
   }

   template<class StepClass> void showStepEditor(std::shared_ptr<StepClass> step) {
      auto & stepEditor = this->getStepEditor<StepClass>();
      stepEditor.setEditItem(step);
      stepEditor.setVisible(true);
      return;
   }

   //! \brief Fix pixel dimensions according to dots-per-inch (DPI) of screen we're on.
   void setSizesInPixelsBasedOnDpi() {
      //
      // Default icon sizes are fine for low DPI monitors, but need changing on high-DPI systems.
      //
      // Fortunately, the icons are already SVGs, so we don't need to do anything more complicated than tell Qt what size
      // in pixels to render them.
      //
      // For the moment, we assume we don't need to change the icon size after set-up.  (In theory, it would be nice
      // to detect, on a multi-monitor system, whether we have moved from a high DPI to a low DPI screen or vice versa.
      // See https://doc.qt.io/qt-5/qdesktopwidget.html#screen-geometry for more on this.
      // But, for now, TBD how important a use case that is.  Perhaps a future enhancement...)
      //
      // Low DPI monitors are 72 or 96 DPI typically.  High DPI monitors can be 168 DPI (as reported by logicalDpiX(),
      // logicalDpiX()).  Default toolbar icon size of 22×22 looks fine on low DPI monitor.  So it seems 1/4-inch is a
      // good width and height for these icons.  Therefore divide DPI by 4 to get icon size.
      //
      auto const dpiX = this->m_self.logicalDpiX();
      auto const dpiY = this->m_self.logicalDpiY();
      qDebug() << QString("Logical DPI: %1,%2.  Physical DPI: %3,%4")
         .arg(dpiX)
         .arg(dpiY)
         .arg(this->m_self.physicalDpiX())
         .arg(this->m_self.physicalDpiY());
      auto const defaultToolBarIconSize = this->m_self.toolBar->iconSize();
      qDebug() <<
         Q_FUNC_INFO << "Default toolbar icon size:" << defaultToolBarIconSize.width() << "×" <<
         defaultToolBarIconSize.height();
      this->m_self.toolBar->setIconSize(QSize(dpiX/4,dpiY/4));

      //
      // Historically, tab icon sizes were, by default, smaller (16×16), but it seems more logical for them to be the same
      // size as the toolbar ones.
      //
      auto defaultTabIconSize = this->m_self.tabWidget_Trees->iconSize();
      qDebug() <<
         Q_FUNC_INFO << "Default tab icon size:" << defaultTabIconSize.width() << "×" << defaultTabIconSize.height();
      this->m_self.tabWidget_Trees->setIconSize(QSize(dpiX/4,dpiY/4));

      //
      // Default logo size is 100×30 pixels, which is actually the wrong aspect ratio for the underlying image (currently
      // 265 × 66 - ie aspect ratio of 4.015:1).
      //
      // Setting height to be 1/3 inch seems plausible for the default size, but looks a bit wrong in practice.  Using 1/2
      // height looks better.  Then width 265/66 × height.  (Note that we actually put the fraction in double literals to
      // avoid premature rounding.)
      //
      // This is a bit more work to implement because it's a PNG image in a QLabel object
      //
#ifdef   BUILDING_BREWKEN
      qDebug() <<
         Q_FUNC_INFO << "Logo default size:" << this->m_self.label_Brewken->width() << "×" <<
         this->m_self.label_Brewken->height();
      this->m_self.label_Brewken->setScaledContents(true);
      this->m_self.label_Brewken->setFixedSize(
         static_cast<int>((265.0/66.0) * dpiX/2),  // width = 265/66 × height = 265/66 × half an inch = (265/66) × (dpiX/2)
         dpiY/2                                    // height = half an inch = dpiY/2
      );
      qDebug() <<
         Q_FUNC_INFO << "Logo new size:" << this->m_self.label_Brewken->width() << "×" <<
         this->m_self.label_Brewken->height();
#elifdef BUILDING_BREWTARGET
      qDebug() <<
         Q_FUNC_INFO << "Logo default size:" << this->m_self.label_Brewtarget->width() << "×" <<
         this->m_self.label_Brewtarget->height();
      this->m_self.label_Brewtarget->setScaledContents(true);
      this->m_self.label_Brewtarget->setFixedSize(
         static_cast<int>((265.0/66.0) * dpiX/2),  // width = 265/66 × height = 265/66 × half an inch = (265/66) × (dpiX/2)
         dpiY/2                                    // height = half an inch = dpiY/2
      );
      qDebug() <<
         Q_FUNC_INFO << "Logo new size:" << this->m_self.label_Brewtarget->width() << "×" <<
         this->m_self.label_Brewtarget->height();
#endif
      return;
   }

   //! \brief Find an open brew log tab
   [[nodiscard]] BrewLogWidget * findBrewLogWidget(BrewLog const & brewLog) const {
      for (int ii = 0; ii < this->m_self.tabWidget_recipeView->count(); ++ii) {
         if (this->m_self.tabWidget_recipeView->widget(ii)->objectName() ==
             BrewLogWidget::staticMetaObject.className()) {
            auto blw = qobject_cast<BrewLogWidget*>(this->m_self.tabWidget_recipeView->widget(ii));
            if (&brewLog == blw->brewLog()) {
               return blw;
            }
         }
      }
      return nullptr;
   }

   //! \brief The text we use for a brew log, both on its tab and on the "> Recipe > Past Brews" menu
   [[nodiscard]] static QString getBrewLogText(BrewLog const & brewLog) {
      QString const batchNumber{brewLog.name().simplified()};
      // Show batch number if and only if it is set
      return batchNumber.isEmpty() ?
         brewLog.brewDate_short() :
         QString{"%1 - %2"}.arg(brewLog.brewDate_short(), batchNumber);
   }

   void updateBrewLogTabText(BrewLog const & brewLog, BrewLogWidget const & widget) const {
      auto const tabIndex = this->m_self.tabWidget_recipeView->indexOf(&widget);
      this->m_self.tabWidget_recipeView->setTabText(tabIndex, getBrewLogText(brewLog));
      this->m_self.tabWidget_recipeView->setTabToolTip(
         tabIndex,
         tr("Brew Log #%1 for brew on %2").arg(brewLog.key()).arg(brewLog.brewDate_short())
      );
      this->m_self.tabWidget_recipeView->setTabWhatsThis(
         tabIndex,
         tr("Brew Log for brew on %1").arg(brewLog.brewDate_short())
      );
      return;
   }

   void updateBrewLogTabText(BrewLog const & brewLog) const {
      // See if this BrewLog is open in a tab
      if (BrewLogWidget const * widget = this->findBrewLogWidget(brewLog)) {
         this->updateBrewLogTabText(brewLog, *widget);
      }
      return;
   }

   //! Update the text of all the open brew log tabs
   void updateAllBrewLogTabTexts() const {
      for (int ii = 0; ii < this->m_self.tabWidget_recipeView->count(); ++ii) {
         if (auto const * blw = qobject_cast<BrewLogWidget const *>(this->m_self.tabWidget_recipeView->widget(ii))) {
            if (blw->brewLog()) {
               this->updateBrewLogTabText(*blw->brewLog(), *blw);
            }
         }
      }
      return;
   }

   /**
    * \brief Set the window title and the other bits of text that, in the constructor, we set in code instead of taking
    *        them from mainWindow.ui.  (Note that this means the generated retranslateUi will overwrite them.)
    */
   void setTextsReplacingUiFile() {
      for (QWidget * const widget : {static_cast<QWidget *>(this->m_self.label_brewhouseEfficiency),
                                     static_cast<QWidget *>(this->m_self.lineEdit_brewhouseEfficiency)}) {
         widget->setToolTip(Recipe::explanationOfBrewhouseEfficiency());
      }
      this->m_self.setWindowTitle(QString{"%1 - %2"}.arg(CONFIG_APPLICATION_NAME_UC, CONFIG_VERSION_STRING) );
      this->m_self.actionAbout->setText   (tr("About %1").arg(CONFIG_APPLICATION_NAME_UC));
      this->m_self.actionAbout->setToolTip(tr("About %1").arg(CONFIG_APPLICATION_NAME_UC));
      return;
   }

   //! Set the pop-up you see when you hover over the application logo -- see \c getLabelToolTip
   void setLogoToolTip() {
#ifdef   BUILDING_BREWKEN
      this->m_self.label_Brewken->setToolTip(getLabelToolTip());
#elifdef BUILDING_BREWTARGET
      this->m_self.label_Brewtarget->setToolTip(getLabelToolTip());
#endif
      return;
   }

   /**
    * \brief Called from \c MainWindow::changeEvent when the user has changed language.
    *
    *        Qt sends \c QEvent::LanguageChange to every widget, so child widgets that set their own text (trees, combo
    *        boxes, the mash steps table, etc) take care of themselves, and anything whose text comes from a model (eg
    *        table cells and headers) gets redrawn.  What we need to do here is (a) update the text that comes from
    *        mainWindow.ui and (b) redo all the text we set in code, including what (a) overwrites.
    */
   void retranslate() {
      this->m_self.retranslateUi(&this->m_self);
      this->setTextsReplacingUiFile();
      // The rest only makes sense once initialiseAndMakeVisible has run
      if (this->m_initialised) {
         this->setLogoToolTip();
         this->m_self.setUndoRedoEnable();
         this->updateAllProcessStatuses();
         this->updateAllBrewLogTabTexts();
         this->updateIbuWarning();
         this->updateBatchSizeWarning();
         this->updateStrikeWater();
         this->updateTotalHops();
      }
      return;
   }

   /**
    * \brief If any inputs to the IBU calculation are outside the range the IBU formula was designed for, we add a
    *        warning sign to the IBU label, with the details in its tooltip.
    */
   void updateIbuWarning() {
      if (!this->m_recipeObs) {
         return;
      }
      QString const ibuRangeWarning = this->m_recipeObs->ibuRangeWarning();
      setLabelText(*this->m_self.bitternessIBULabel, MainWindow::tr("IBU"), !ibuRangeWarning.isEmpty());
      this->m_self.bitternessIBULabel->setToolTip(ibuRangeWarning);
      this->m_self.bitternessIBULabel->setAccessibleDescription(ibuRangeWarning);
      return;
   }

   /**
    * \brief Most of the time, the gravity at the end of the boil is the same as OG, so we only show it when it's not (eg
    *        because there is top-up water in the fermenter).
    */
   void updateEndOfBoilGravity() {
      if (!this->m_recipeObs) {
         return;
      }
      double const endOfBoilGravity_sg = this->m_recipeObs->endOfBoilGravity_sg();
      this->m_self.value_endOfBoilSg->setQuantity(endOfBoilGravity_sg);
      // Not worth showing if it would look the same as OG
      bool const differsFromOg = !Utils::FuzzyCompare(endOfBoilGravity_sg, this->m_recipeObs->og());
      this->m_self.label_endOfBoilSg->setVisible(differsFromOg);
      this->m_self.value_endOfBoilSg->setVisible(differsFromOg);
      return;
   }

   /**
    * \brief If the calculated batch size is not close to the target one, we add a warning sign to its label, and say
    *        what to do about it in the tooltip.
    */
   void updateBatchSizeWarning() {
      if (!this->m_recipeObs) {
         return;
      }
      QString toolTip = MainWindow::tr(
         "Calculated volume into fermenter: from mash water, top-up water, boil-off and kettle losses."
      );
      QString warning = "";
      std::optional<double> const shortfall_l = this->m_recipeObs->batchSizeShortfall_l();
      if (shortfall_l) {
         warning = QString{"%1  %2"}.arg(
            *shortfall_l > 0.0 ?
               MainWindow::tr("⚠ Less than the stated target for the recipe.") :
               MainWindow::tr("⚠ More than the stated target for the recipe."),
            this->m_recipeObs->mash() ?
               MainWindow::tr("Check pre-boil volume, top-up water and mash water.  "
                              "(Auto-Adjust in Mash Editor sets mash water to give pre-boil volume.)") :
               MainWindow::tr("Check pre-boil volume and top-up water.")
         );
         toolTip = QString{"<p>%1</p><p>%2</p>"}.arg(toolTip, warning);
      }
      setLabelText(*this->m_self.label_finalVolume, MainWindow::tr("Calculated"), shortfall_l.has_value());
      this->m_self.label_finalVolume->setToolTip(toolTip);
      this->m_self.value_finalVolume->setToolTip(toolTip);
      this->m_self.label_finalVolume->setAccessibleDescription(warning);
      return;
   }

   void closeBrewLogTab(BrewLog const & brewLog) const {
      BrewLogWidget* widget = this->findBrewLogWidget(brewLog);
      if (!widget) {
         qDebug() << Q_FUNC_INFO << "Could not find tab for BrewLog" << brewLog;
         return;
      }

      qDebug() << Q_FUNC_INFO << "Closing tab for BrewLog" << brewLog;

      this->m_self.disconnect(&brewLog, &NamedEntity::changed, &this->m_self, nullptr);
      auto const tabIndex = this->m_self.tabWidget_recipeView->indexOf(widget);
      this->m_self.tabWidget_recipeView->removeTab(tabIndex);

      return;
   }

   //! Clean out any brew logs
   void closeAllBrewLogTabs() const {
      qDebug() << Q_FUNC_INFO << "Closing all BrewLog tabs";
      this->m_self.tabWidget_recipeView->setCurrentIndex(0);

      // Start closing from the right (highest index) down. Anything else dumps
      // core in the most unpleasant of fashions
      int const maxTabNum = this->m_self.tabWidget_recipeView->count() - 1;
      for (int ii = maxTabNum; ii > 0; --ii) {
         if (this->m_self.tabWidget_recipeView->widget(ii)->objectName() ==
             BrewLogWidget::staticMetaObject.className()) {

            BrewLogWidget const * bnw = qobject_cast<BrewLogWidget*>(this->m_self.tabWidget_recipeView->widget(ii));
            if (bnw) {
               this->m_self.disconnect(bnw->brewLog(), &NamedEntity::changed, &this->m_self, nullptr);
            }

            this->m_self.tabWidget_recipeView->removeTab(ii);
         }
      }
      return;
   }

   void setBrewLog(BrewLog & brewLog) const {
      BrewLogWidget* widget = this->findBrewLogWidget(brewLog);
      if (!widget) {
         widget = new BrewLogWidget(this->m_self.tabWidget_recipeView);
         widget->setBrewLog(&brewLog);
         this->m_self.tabWidget_recipeView->addTab(widget, brewLog.brewDate_short());
         this->m_self.connect(&brewLog, &NamedEntity::changed, &this->m_self, &MainWindow::brewLogChanged);
      }

      this->updateBrewLogTabText(brewLog, *widget);
      this->m_self.tabWidget_recipeView->setCurrentWidget(widget);
      return;
   }

   /**
    * \brief Open a brew log in a tab (or switch to its tab if it is already open) and select it in the recipe tree.
    *
    *        If the brew log does not belong to the current recipe, we first switch to the recipe it does belong to, so
    *        that the recipe shown in the main window is always the one that was brewed.  NB: With versioning, this can
    *        mean switching to an ancestor (aka snapshot) of the current recipe.
    */
   void openBrewLog(BrewLog & brewLog) {
      RecipeTreeView & treeView = *this->m_self.treeView_recipe;
      if (auto const recipe = brewLog.recipe()) {
         if (recipe.get() != this->m_recipeObs) {
            // Note that this closes any brew log tabs that are open for the previous recipe
            this->m_self.setRecipe(recipe.get());
         }
         // Usually setRecipe will already have done this, but not if the recipe was already the current one
         treeView.ensureShown(*recipe);
      } else {
         // This shouldn't happen, but we can still show the brew log
         qWarning() << Q_FUNC_INFO << "No recipe for" << brewLog;
      }

      this->setBrewLog(brewLog);
      this->m_self.setTreeSelection(treeView.findElement(&brewLog));
      return;
   }

   void setBrewLogByIndex(QModelIndex const & index) {
      // NB: index might not be valid after the call to openBrewLog, as that can change the structure of the tree
      if (auto const brewLog = this->m_self.treeView_recipe->getItem<BrewLog>(index)) {
         this->openBrewLog(*brewLog);
      }
      return;
   }

   /**
    * \brief Fill in the "> Recipe > Past Brews" sub-menu with the brew logs of all versions of the current recipe, most
    *        recent first.
    *
    *        We do this each time the Recipe menu is about to be shown.  This is simpler than trying to update the
    *        sub-menu every time the current recipe changes, or a brew log is added, deleted, modified, etc.
    */
   void populatePastBrewsMenu() {
      QMenu & menu = *this->m_self.menuPastBrews;
      menu.clear();

      //
      // With versioning, BrewLogs belong to the version of the Recipe that was brewed, so we need to include those of
      // other versions of the current Recipe.  We start from the latest version because opening a BrewLog can make an
      // older version the current Recipe (see openBrewLog), and that should not make more recent brews disappear from
      // the menu.
      //
      QList<std::shared_ptr<BrewLog>> brewLogs;
      if (this->m_recipeObs) {
         brewLogs = RecipeUtils::brewLogsForRecipeAndAncestors(*RecipeUtils::latestVersion(*this->m_recipeObs));
      }
      std::sort(brewLogs.begin(),
                brewLogs.end(),
                [](std::shared_ptr<BrewLog> const & lhs, std::shared_ptr<BrewLog> const & rhs) {
                   // For two brews on the same day, assume the one with the higher ID is more recent
                   return std::make_tuple(lhs->brewDate(), lhs->key()) > std::make_tuple(rhs->brewDate(), rhs->key());
                });

      for (auto const & brewLog : brewLogs) {
         // Batch number is free text, so we have to stop Qt treating any ampersand in it as marking a keyboard shortcut
         QAction * action = menu.addAction(getBrewLogText(*brewLog).replace("&", "&&"));
         // The action lives until the next time we populate the menu, so it should not keep a deleted BrewLog alive
         std::weak_ptr<BrewLog> const weakBrewLog{brewLog};
         this->m_self.connect(action, &QAction::triggered, &this->m_self, [this, weakBrewLog]() {
            if (auto const selectedBrewLog = weakBrewLog.lock()) {
               this->openBrewLog(*selectedBrewLog);
            }
         });
      }

      menu.setEnabled(!brewLogs.isEmpty());
      return;
   }

   /**
    * \brief If the current recipe has been deleted, switch to another one, so that the main window does not carry on
    *        showing (and Brew It! etc do not act on) a recipe that no longer exists.
    */
   void replaceDeletedCurrentRecipe() {
      if (!this->m_recipeObs || !this->m_recipeObs->deleted()) {
         return;
      }

      // After a deletion, the tree normally selects an adjacent item.  If that's a Recipe then it's the obvious choice.
      std::shared_ptr<Recipe> replacement = this->m_self.treeView_recipe->getFirstSelectedPrimary();
      if (!replacement || replacement->deleted()) {
         auto const recipes = ObjectStoreWrapper::getAllDisplayable<Recipe>();
         replacement = recipes.isEmpty() ? nullptr : recipes.first();
      }
      if (replacement) {
         this->m_self.setRecipe(replacement.get());
      }
      return;
   }

   /**
    * \brief Gets the first selected BrewLog
    */
   std::shared_ptr<BrewLog> getSelectedBrewLog() {
      for (QModelIndex selected : this->m_self.treeView_recipe->selectionModel()->selectedRows()) {
         if (auto brewLog = this->m_self.treeView_recipe->getItem<BrewLog>(selected)) {
            return brewLog;
         }
      }
      return nullptr;
   }

   //! \brief copies an existing brewLog to a new brewday
   BrewLog * copySelectedBrewLog() {
      auto const selectedBrewLog = this->getSelectedBrewLog();
      if (!selectedBrewLog) {
         return nullptr;
      }

      auto newBrewLog = std::make_shared<BrewLog>(*selectedBrewLog);
      newBrewLog->setBrewDate();
      ObjectStoreWrapper::insert(newBrewLog);

      this->openBrewLog(*newBrewLog);

      return newBrewLog.get();
   }

   /**
    * \brief If the recipe is a snapshot (aka ancestor), rather than the latest version, tell the user and ask whether
    *        to go ahead anyway.  Opening an old brew log makes the snapshot that was brewed the current recipe (see
    *        \c openBrewLog), and a snapshot usually has the same name as the latest version, so it would otherwise be
    *        easy to brew an old version by accident.
    *
    * \return \c true if we should go ahead and create the brew log, \c false otherwise
    */
   bool confirmSnapshotForBrewing(Recipe const & recipe) {
      auto const latestVersion = RecipeUtils::latestVersion(recipe);
      if (latestVersion->key() == recipe.key()) {
         return true;
      }

      QMessageBox::StandardButton const answer = QMessageBox::question(
         &this->m_self,
         MainWindow::tr("Recipe is a snapshot"),
         MainWindow::tr("This is a snapshot of an earlier version of \"%1\", not the latest version of the "
                        "recipe.").arg(latestVersion->name()) + "\n\n" +
            MainWindow::tr("To brew the latest version, open it from the recipe tree first.  Do you want to brew this "
                           "snapshot anyway?"),
         QMessageBox::Yes | QMessageBox::No,
         QMessageBox::No
      );
      return answer == QMessageBox::Yes;
   }

   /**
    * \brief If the water in the recipe's mash will not give (roughly) the target pre-boil volume, eg because the recipe
    *        has been scaled or its grain bill or equipment changed since the mash water was worked out, tell the user
    *        and ask whether to go ahead anyway.  (The brew log assumes the recipe's volumes are what the brewer is
    *        aiming for -- see BrewLog::populateNote.)
    *
    *        We use the same tolerance as for the warning sign on the calculated batch size on the recipe tab.
    *
    * \return \c true if we should go ahead and create the brew log, \c false otherwise
    */
   bool confirmMashWaterForBrewing(Recipe const & recipe) {
      std::optional<double> const shortfall_l = recipe.mashWaterShortfall_l();
      if (!shortfall_l) {
         return true;
      }
      double const preBoil_l = recipe.boil()->preBoilSize_l().value_or(0.0);
      if (std::abs(*shortfall_l) <= Recipe::volumeTolerance * preBoil_l) {
         return true;
      }

      auto const displayLiters = [](double const liters) {
         return Measurement::displayAmount(Measurement::Amount{liters, Measurement::Units::liters});
      };
      QString const message = (*shortfall_l > 0.0 ?
         MainWindow::tr("The mash in this recipe has %1 of water, but needs %2 to give the target pre-boil volume of "
                        "%3 (allowing for grain absorption and losses in the mash tun).  So you would get less wort "
                        "than the recipe expects.") :
         MainWindow::tr("The mash in this recipe has %1 of water, but only needs %2 to give the target pre-boil "
                        "volume of %3 (allowing for grain absorption and losses in the mash tun).  So you would get "
                        "more wort than the recipe expects.")
      ).arg(displayLiters(recipe.mash()->totalMashWater_l()),
            displayLiters(recipe.targetTotalMashVol_l()),
            displayLiters(preBoil_l));

      QMessageBox::StandardButton const answer = QMessageBox::question(
         &this->m_self,
         MainWindow::tr("Mash water does not match recipe"),
         message + "\n\n" +
            MainWindow::tr("You can fix this with Auto-Adjust in the mash editor.  Do you want to brew this recipe "
                           "anyway?"),
         QMessageBox::Yes | QMessageBox::No,
         QMessageBox::No
      );
      return answer == QMessageBox::Yes;
   }

   /**
    * \brief Creates a new BrewLog for the current Recipe.  Called from MainWindow::brewItHelper().
    */
   BrewLog * createBrewLog() {
      //
      // We always brew the Recipe shown in the main window, regardless of what is selected in the tree.  (If the user
      // right-clicks on a Recipe in the tree and selects "Brew It!" then RecipeTreeView::brewItHelper will already have
      // made that the current Recipe.)
      //
      Recipe * const recipe = this->m_recipeObs;
      if (!recipe || recipe->deleted()) {
         // I think this is only possible if there are no Recipes at all, but we might as well cover all the bases.
         return nullptr;
      }

      if (!this->confirmSnapshotForBrewing(*recipe)) {
         return nullptr;
      }

      if (!this->confirmMashWaterForBrewing(*recipe)) {
         return nullptr;
      }

      auto brewLog = std::make_shared<BrewLog>(*recipe);
      brewLog->populateNote(recipe);
      brewLog->setBrewDate();
      ObjectStoreWrapper::insert(brewLog);

      this->openBrewLog(*brewLog);

      return brewLog.get();
   }

   /**
    * \brief Reduces the inventory by the selected recipes
    */
   void reduceInventory(BrewLog & brewLog) {
      std::shared_ptr<Recipe> rec = brewLog.recipe();
      if (!rec) {
         // This shouldn't happen
         qCritical() << Q_FUNC_INFO << "No recipe for" << brewLog;
         return;
      }

      // Make sure everything is properly set and selected
      if (rec.get() != this->m_recipeObs) {
         this->m_self.setRecipe(rec.get());
      }

      //
      // Where possible, reduce ingredient stocks by the amounts used in the recipe -- ie create StockUses.
      //
      // If there is a mismatch between the measurement type in the addition and that in the inventory (eg mass vs
      // volume), then we cannot create a meaningful StockUse.  In such case(s), we warn the user at the end so that she
      // can make manual inventory adjustments.
      //
      QStringList mismatches;
      auto reduce = [&]<class StockPurchaseClass>(auto const & additions) {
         for (auto const & addition : additions) {
            StockReductionResult const result = StockPurchaseClass::reduceTotalInventory(*addition->ingredientRaw(),
                                                                                         addition->amount(),
                                                                                         brewLog);
            if (result.mismatchedStockMeasure) {
               mismatches.append(
                  tr("%1 (%2): recipe uses %3 but stock is measured by %4 -- %5 not taken from stock").arg(
                     addition->ingredientRaw()->name().toHtmlEscaped()
                  ).arg(
                     addition->ingredientRaw()->localisedName()
                  ).arg(
                     Measurement::physicalQuantityDisplayNames[addition->amount().unit->getPhysicalQuantity()]
                  ).arg(
                     Measurement::physicalQuantityDisplayNames[*result.mismatchedStockMeasure]
                  ).arg(
                     Measurement::displayAmount(result.notTakenFromStock)
                  )
               );
            }
         }
      };
      reduce.template operator()<StockPurchaseFermentable>(rec->fermentableAdditions());
      reduce.template operator()<StockPurchaseHop        >(rec->hopAdditions        ());
      reduce.template operator()<StockPurchaseMisc       >(rec->miscAdditions       ());
      reduce.template operator()<StockPurchaseYeast      >(rec->yeastAdditions      ());

      if (!mismatches.isEmpty()) {
         qWarning() << Q_FUNC_INFO << "Inventory measure mismatches:" << mismatches;
         QMessageBox::warning(
            &this->m_self,
            tr("Inventory not fully updated"),
            tr("The following ingredient(s) are measured differently in the recipe and in your inventory, so the "
               "amount(s) used could not (all) be deducted from inventory.") +
            "<ul><li>" + mismatches.join("</li><li>") + "</li></ul>"
         );
      }

      return;
   }


   /**
    * \brief (Re)generate the color bar's background for the glass width currently selected in m_beerColorWidget
    */
   void updateColorBarGradient() {
      double const pathLength_cm =
         this->m_beerColorWidget ? this->m_beerColorWidget->pathLength_cm() : ColorMethods::defaultPathLength_cm;
      // Gradient stops are as a fraction of the bar's width
      QLinearGradient gradient(0, 0, 1, 0);
      gradient.setCoordinateMode(QGradient::ObjectBoundingMode);
      int constexpr numStops = 64;
      for (int ii = 0; ii < numStops; ++ii) {
         double const fraction = static_cast<double>(ii) / static_cast<double>(numStops - 1);
         double const srm = colorBarMin_srm + fraction * (colorBarMax_srm - colorBarMin_srm);
         gradient.setColorAt(fraction, ColorMethods::srmToDisplayColor(srm, pathLength_cm));
      }
      m_self.styleRangeWidget_srm->setBackgroundBrush(gradient);
      return;
   }

   //================================================ MEMBER VARIABLES =================================================
   MainWindow & m_self;

   //! Owned by Qt (as a child widget of recipe_range_bars).  Set up in MainWindow::setupRanges.
   BeerColorWidget * m_beerColorWidget = nullptr;

   Recipe * m_recipeObs = nullptr;

   VeriTable<RecipeAdditionFermentable> m_fermentableAdditionsVeriTable;
   VeriTable<RecipeAdditionHop        > m_hopAdditionsVeriTable        ;
   VeriTable<RecipeAdditionMisc       > m_miscAdditionsVeriTable       ;
   VeriTable<RecipeAdditionYeast      > m_yeastAdditionsVeriTable      ;

   // All initialised in setupDialogs
   std::unique_ptr<        BoilCatalog>         m_boilCatalog;
   std::unique_ptr<   EquipmentCatalog>    m_equipmentCatalog;
   std::unique_ptr< FermentableCatalog>  m_fermentableCatalog;
   std::unique_ptr<FermentationCatalog> m_fermentationCatalog;
   std::unique_ptr<         HopCatalog>          m_hopCatalog;
   std::unique_ptr<        MashCatalog>         m_mashCatalog;
   std::unique_ptr<        MiscCatalog>         m_miscCatalog;
   std::unique_ptr<       StyleCatalog>        m_styleCatalog;
   std::unique_ptr<       WaterCatalog>        m_waterCatalog;
   std::unique_ptr<       YeastCatalog>        m_yeastCatalog;

   std::unique_ptr<            BoilEditor>             m_boilEditor;
   std::unique_ptr<        BoilStepEditor>         m_boilStepEditor;
   std::unique_ptr<       EquipmentEditor>        m_equipmentEditor;
   std::unique_ptr<     FermentableEditor>      m_fermentableEditor;
   std::unique_ptr<    FermentationEditor>     m_fermentationEditor;
   std::unique_ptr<FermentationStepEditor> m_fermentationStepEditor;
   std::unique_ptr<             HopEditor>              m_hopEditor;
   std::unique_ptr<            MashEditor>             m_mashEditor;
   std::unique_ptr<        MashStepEditor>         m_mashStepEditor;
   std::unique_ptr<            MiscEditor>             m_miscEditor;
   std::unique_ptr<           StyleEditor>            m_styleEditor;
   std::unique_ptr<           WaterEditor>            m_waterEditor;
   std::unique_ptr<           YeastEditor>            m_yeastEditor;

   //
   // TBD: Have another look at the naming of these windows -- dialog vs tool etc
   //
   std::unique_ptr<AboutDialog          > m_aboutDialog          ;
   std::unique_ptr<AlcoholTool          > m_alcoholTool          ;
   std::unique_ptr<AncestorDialog       > m_ancestorDialog       ;
   std::unique_ptr<BtDatePopup          > m_btDatePopup          ;
   std::unique_ptr<UnitConversionTool   > m_unitConversionTool   ;
   std::unique_ptr<HelpDialog           > m_helpDialog           ;
   std::unique_ptr<HydrometerTool       > m_hydrometerTool       ;

   // See updateProcessStatus
   QMetaObject::Connection m_mashSharingConnection;
   QMetaObject::Connection m_boilSharingConnection;
   QMetaObject::Connection m_fermentationSharingConnection;

   // See updateStrikeWater
   QMetaObject::Connection m_strikeWaterMashConnection;
   QMetaObject::Connection m_strikeWaterEquipmentConnection;

   std::unique_ptr<OgCorrectionTool     > m_ogCorrectionTool     ;
   std::unique_ptr<OptionDialog         > m_optionDialog         ;
   std::unique_ptr<PitchDialog          > m_pitchDialog          ;
   std::unique_ptr<PrimingDialog        > m_primingDialog        ;
   std::unique_ptr<PrintAndPreviewDialog> m_printAndPreviewDialog;
   std::unique_ptr<RecipeFormatter      > m_recipeFormatter      ;
   std::unique_ptr<RefractoDialog       > m_refractoDialog       ;
   std::unique_ptr<ScaleRecipeTool      > m_recipeScaler         ;
   std::unique_ptr<StrikeWaterDialog    > m_strikeWaterDialog    ;
   std::unique_ptr<StockWindow          > m_stockWindow          ;
   std::unique_ptr<BrewReadyBeersWindow > m_brewReadyBeersWindow ;
   std::unique_ptr<TimerMainDialog      > m_timerMainDialog      ;

   QString highSS, lowSS, goodSS, boldSS; // Palette replacements

   //! Set to \c true at the end of \c MainWindow::initialiseAndMakeVisible
   bool m_initialised = false;
};


MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), pimpl{std::make_unique<impl>(*this)} {
   qDebug() << Q_FUNC_INFO;

   // Need to call this parent class method to get all the widgets added (I think).
   this->setupUi(this);

   // This only needs the actions created by setupUi
   this->setupShortCuts();

   // Initialise smart labels etc early, but after call to this->setupUi() because otherwise member variables such as
   // label_name will not yet be set.
   //
   // TBD: Not sure what original difference was supposed to be between label_targetBatchSize & label_batchSize or
   //      between label_targetBoilSize and label_boilSize.
   //
   SMART_FIELD_INIT(MainWindow, label_name             , lineEdit_name          , Recipe, PropertyNames::NamedEntity::name           );
   SMART_FIELD_INIT(MainWindow, label_targetBatchSize  , lineEdit_batchSize     , Recipe, PropertyNames::Recipe::batchSize_l         , 2);
   SMART_FIELD_INIT(MainWindow, label_finalVolume      , value_finalVolume      , Recipe, PropertyNames::Recipe::finalVolume_l       , 2);
   SMART_FIELD_INIT(MainWindow, label_packagedVolume   , value_packagedVolume   , Recipe, PropertyNames::Recipe::packagedVolume_l    , 2);
   SMART_FIELD_INIT(MainWindow, label_targetBoilSize   , value_preBoilSize      , Boil  , PropertyNames::Boil::preBoilSize_l         , 2);
   SMART_FIELD_INIT(MainWindow, label_brewhouseEfficiency , lineEdit_brewhouseEfficiency , Recipe, PropertyNames::Recipe::brewhouseEfficiency_pct, 1);
   SMART_FIELD_INIT(MainWindow, label_topUpPreFermentation, lineEdit_topUpPreFermentation, Recipe, PropertyNames::Recipe::topUpPreFermentation_l, 2);
   SMART_FIELD_INIT(MainWindow, label_topUpPreBoil        , lineEdit_topUpPreBoil        , Recipe, PropertyNames::Recipe::topUpPreBoil_l        , 2);
   SMART_FIELD_INIT(MainWindow, label_boilTime         , value_boilTime         , Boil  , PropertyNames::Boil::boilTime_mins         , 0);
   SMART_FIELD_INIT(MainWindow, label_boilSg           , value_boilSg           , Recipe, PropertyNames::Recipe::boilGrav            , 3);
   SMART_FIELD_INIT(MainWindow, label_endOfBoilSg      , value_endOfBoilSg      , Recipe, PropertyNames::Recipe::endOfBoilGravity_sg , 3);
   SMART_FIELD_INIT(MainWindow, label_totalFermentables, value_totalFermentables, Recipe, PropertyNames::Recipe::totalFermentables_kg, 2);
   SMART_FIELD_INIT(MainWindow, label_grainsInMash     , value_grainsInMash     , Recipe, PropertyNames::Recipe::grainsInMash_kg     , 2);

   SMART_FIELD_INIT_NO_SF(MainWindow, label_og       , Recipe, PropertyNames::Recipe::og         );
   SMART_FIELD_INIT_NO_SF(MainWindow, label_fg       , Recipe, PropertyNames::Recipe::fg         );
   SMART_FIELD_INIT_NO_SF(MainWindow, label_color    , Recipe, PropertyNames::Recipe::color_srm  );

   // Stop things looking ridiculously tiny on high DPI displays
   this->pimpl->setSizesInPixelsBasedOnDpi();

   // Horizontal tabs, please -- even on Mac OS, as the tabs contain square icons
   tabWidget_Trees->tabBar()->setStyle(new BtHorizontalTabs(true));

   //-------------------------------------------------------------------------------------------------------------------
   // NOTE for testing internationalization
   //
   // Older versions of the software had some commented-out code here to allow a "forced" locale via a code edit:
   //
   //    QLocale german(QLocale::German,QLocale::Germany);
   //    QLocale::setDefault(german);
   //
   // However, this is no longer needed.  Per code and comments in Localization.cpp, a forced locale can be set at
   // runtime via the config file, eg:
   //
   //    forcedLocale=fr_FR
   //
   //-------------------------------------------------------------------------------------------------------------------

   // If the database doesn't load, we bail
   if (!Database::instance().loadSuccessful() ) {
      qCritical() << Q_FUNC_INFO << "Could not load database";

      // Ask the application nicely to quit
      QCoreApplication::quit();
      // If it didn't, we ask more firmly
      QCoreApplication::exit(1);
      // If the framework won't play ball, we invoke a higher power.
      exit(1);
   }

   // Now let's ensure all the data is read in from the DB
   QString errorMessage{};
   if (!InitialiseAllObjectStores(errorMessage)) {
      bool bail = true;
      if (Application::isInteractive()) {
         // Can't use QErrorMessage here as it's not flexible enough for what we need
         QMessageBox dataLoadErrorMessageBox;
         dataLoadErrorMessageBox.setWindowTitle(tr("Error Loading Data"));
         dataLoadErrorMessageBox.setText(errorMessage);
         dataLoadErrorMessageBox.setInformativeText(
            tr("The program may not work if you ignore this error.\n\n"
               "See logs for more details.\n\n"
               "If you need help, please open an issue "
               "at %1").arg(CONFIG_GITHUB_URL)
         );
         dataLoadErrorMessageBox.setStandardButtons(QMessageBox::Ignore | QMessageBox::Close);
         dataLoadErrorMessageBox.setDefaultButton(QMessageBox::Close);
         int ret = dataLoadErrorMessageBox.exec();
         if (ret == QMessageBox::Close) {
            qDebug() << Q_FUNC_INFO << "User clicked \"Close\".  Exiting.";
         } else {
            qWarning() <<
               Q_FUNC_INFO << "User clicked \"Ignore\" after errors loading data.  PROGRAM MAY NOT FUNCTION CORRECTLY!";
            bail = false;
         }
      }
      if (bail) {
         // Either the user clicked Close, or we're not interactive.  Either way, we quit in the same way as above.
         //
         // NB: We are still inside the MainWindow constructor, ie before QApplication::exec() has been called, so
         //     QCoreApplication::quit() / exit() would be no-ops and exit(1) is what actually terminates the program.
         //     That bypasses Application::cleanup(), so we must close the DB connections ourselves here, otherwise
         //     the static Database object is destroyed with connections still open.
         //
         qDebug() << Q_FUNC_INFO << "Unloading database...";
         Database::instance().unload();
         qDebug() << Q_FUNC_INFO << "Exiting...";
         exit(1);
      }
   }

   // Set the window title and a couple of other strings.  (This replaces the corresponding texts in the mainWindow.ui
   // file.)
   this->pimpl->setTextsReplacingUiFile();

   // Null out the recipe
   this->pimpl->m_recipeObs = nullptr;

   return;
}

void MainWindow::changeEvent(QEvent * event) {
   if (event->type() == QEvent::LanguageChange) {
      this->pimpl->retranslate();
   }
   this->QMainWindow::changeEvent(event);
   return;
}

void MainWindow::initialiseAndMakeVisible() {
   qDebug() << Q_FUNC_INFO;

   this->setupCSS();
   // initialize all of the dialog windows
   this->pimpl->setupDialogs();
   // initialize the ranged sliders
   this->setupRanges();
   // the dialogs have to be setup before this is called
   this->pimpl->setupComboBoxes();
   // do all the work to configure the tables models and their proxies
   this->pimpl->setupTables();
   // Once more with the context menus too
   this->pimpl->setupTreeViews();
   // do all the work for checkboxes (just one right now)
   this->setUpStateChanges();

   // Connect menu item slots to triggered() signals
   this->setupTriggers();
   // Connect pushbutton slots to clicked() signals
   this->setupClicks();
   // connect combobox slots to activate() signals
   this->setupActivate();
   // connect signal slots for the line edits
   this->setupTextEdit();
   // connect the remaining labels
   this->setupLabels();
   // set up the drag/drop parts
   this->setupDrops();

   this->recipeWaterWidget->init(*this->pimpl->m_miscEditor,
                                 *this->pimpl->m_miscCatalog,
                                 *this->pimpl->m_fermentableEditor,
                                 *this->pimpl->m_fermentableCatalog);

   connect(&ObjectStoreTyped<BrewLog>::getInstance(),
           &ObjectStoreTyped<BrewLog>::signalObjectDeleted,
           this,
           &MainWindow::brewLogDeleted);

   // We use a queued connection so that, by the time we are called, the recipe tree has finished updating itself
   connect(&ObjectStoreTyped<Recipe>::getInstance(),
           &ObjectStoreTyped<Recipe>::signalObjectDeleted,
           this,
           [this]() { this->pimpl->replaceDeletedCurrentRecipe(); },
           Qt::QueuedConnection);

   //
   // Read in any new ingredients, styles, example recipes etc
   //
   // (In the past this was done in Application::run() because we were reading raw DB files.  Now that default
   // ingredients etc are stored in BeerXML and BeerJSON, we need to read them in a bit later, after the MainWindow
   // object exists (ie after its constructor finishes running!) and after the call InitialiseAllObjectStores.)
   //
   Database::instance().checkForNewDefaultData();

   // This sets up things that might have been 'remembered' (ie stored in the config file) from a previous run of the
   // program - eg window size, which is stored in MainWindow::closeEvent().
   // Breaks the naming convention, doesn't it?
   this->restoreSavedState();

   // Set up the pretty tool tip. It doesn't really belong anywhere, so here it is
   // .:TODO:. When we allow users to change databases without restarting, we'll need to make sure to call this whenever
   // the database is changed (as setToolTip() just takes static text as its parameter).
   this->pimpl->setLogoToolTip();
   this->setVisible(true);
   this->pimpl->m_initialised = true;

   emit initialisedAndVisible();

   qDebug() << Q_FUNC_INFO << "MainWindow initialisation complete";
   return;
}


// See https://herbsutter.com/gotw/_100/ for why we need to explicitly define the destructor here (and not in the header file)
MainWindow::~MainWindow() = default;

MainWindow & MainWindow::instance() {
   //
   // Since C++11, there is a standard thread-safe way to ensure a function is called exactly once
   //
   static std::once_flag initFlag_MainWindow;

   std::call_once(initFlag_MainWindow, createMainWindowInstance);

   Q_ASSERT(mainWindowInstance);
   return *mainWindowInstance;
}

void MainWindow::DeleteMainWindow() {
   delete mainWindowInstance;
   mainWindowInstance = nullptr;
}

// Setup the keyboard shortcuts
void MainWindow::setupShortCuts() {
   //
   // Please add any new shortcuts here rather than in mainWindow.ui.  If they are in the .ui file, then (unless you
   // remember to mark them notr="true") they are translatable strings, and we have had problems with translations that
   // were not valid key sequences (eg "Crtl+Q"), or that were the usual shortcut for something else (eg Ctrl+S for
   // Exit).
   //
   // Where there is a standard shortcut, we let Qt give us the right one for the platform.  See
   // https://doc.qt.io/qt-6/qkeysequence.html#standard-shortcuts for what these are.  In particular, note that Redo is
   // Ctrl+Y on Windows and Ctrl+Shift+Z elsewhere, so Ctrl+Y must not be used for anything else.
   //
   // (We don't use QKeySequence::Quit for Exit because it is not defined on Windows.)
   //
   this->actionNewRecipe     ->setShortcut(QKeySequence::New   );
   this->actionPrint         ->setShortcut(QKeySequence::Print );
   this->actionExit          ->setShortcut(Qt::CTRL | Qt::Key_Q);
   this->actionCopySelected  ->setShortcut(QKeySequence::Copy  );
   this->actionDeleteSelected->setShortcut(QKeySequence::Delete);
   this->actionUndo          ->setShortcut(QKeySequence::Undo  );
   this->actionRedo          ->setShortcut(QKeySequence::Redo  );

   this->actionEquipments  ->setShortcut(Qt::CTRL | Qt::Key_E);
   this->actionStyles      ->setShortcut(Qt::CTRL | Qt::Key_T);
   this->actionFermentables->setShortcut(Qt::CTRL | Qt::Key_F);
   this->actionHops        ->setShortcut(Qt::CTRL | Qt::Key_H);
   this->actionMiscs       ->setShortcut(Qt::CTRL | Qt::Key_M);
   this->actionYeasts      ->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_Y);
   return;
}

void MainWindow::setUpStateChanges() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
   connect(checkBox_locked, &QCheckBox::checkStateChanged, this, &MainWindow::lockRecipe);
#else
   connect(checkBox_locked, &QCheckBox::stateChanged     , this, &MainWindow::lockRecipe);
#endif
   return;
}

// Any manipulation of CSS for the MainWindow should be in here
void MainWindow::setupCSS() {
   // Different palettes for some text. This is all done via style sheets now.
   QColor wPalette = tabWidget_recipeView->palette().color(QPalette::Active,QPalette::Base);

   //
   // NB: Using pixels for font sizes in Qt is bad because, given the significant variations in pixels-per-inch (aka
   // dots-per-inch / DPI) between "normal" and "high DPI" displays, a size specified in pixels will most likely be
   // dramatically wrong on some displays.  The simple solution is instead to use points (which are device independent)
   // to specify font size.
   //
   this->pimpl->goodSS = QString("QLineEdit:read-only { color: #008800; background: %1 }").arg(wPalette.name());
   this->pimpl->lowSS  = QString("QLineEdit:read-only { color: #0000D0; background: %1 }").arg(wPalette.name());
   this->pimpl->highSS = QString("QLineEdit:read-only { color: #D00000; background: %1 }").arg(wPalette.name());
   this->pimpl->boldSS = QString("QLineEdit:read-only { font: bold 10pt; color: #000000; background: %1 }").arg(wPalette.name());

   // Disabled fields should change color, but not become unreadable. Mucking
   // with the css seems the most reasonable way to do that.
   QString tabDisabled = QString("QWidget:disabled { color: #000000; background: #F0F0F0 }");
   tab_recipe->setStyleSheet(tabDisabled);
   tabWidget_ingredients->setStyleSheet(tabDisabled);

   return;
}

// Configures the range widgets for the bubbles
void MainWindow::setupRanges() {
   //
   // The right-hand side of the Recipe pane shows the following:
   //    OG
   //    FG
   //    ABV
   //    Bitterness (IBU)
   //    IBU/GU
   //    Color (with BeerColorWidget below it)
   //    Batch Size
   //    Boil Size
   //

   styleRangeWidget_og->setRange(1.000, 1.120);
   styleRangeWidget_og->setPrecision(3);
   styleRangeWidget_og->setTickMarks(0.010, 2);

   styleRangeWidget_fg->setRange(1.000, 1.030);
   styleRangeWidget_fg->setPrecision(3);
   styleRangeWidget_fg->setTickMarks(0.010, 2);

   styleRangeWidget_abv->setRange(0.0, 15.0);
   styleRangeWidget_abv->setPrecision(1);
   styleRangeWidget_abv->setTickMarks(1, 2);

   styleRangeWidget_ibu->setRange(ibuSliderMin, ibuSliderMax);
   styleRangeWidget_ibu->setPrecision(1);
   styleRangeWidget_ibu->setTickMarks(10, 2);

   styleRangeWidget_srm->setRange(colorBarMin_srm, colorBarMax_srm);
   styleRangeWidget_srm->setPrecision(1);
   styleRangeWidget_srm->setTickMarks(10, 2);
   // Need to change appearance of color slider
   {
      // The styleRangeWidget_srm should display a "window" to show acceptable colors for the style
      styleRangeWidget_srm->setPreferredRangeBrush(QColor(0,0,0,0));
      styleRangeWidget_srm->setPreferredRangePen(QPen(Qt::black, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

      //
      // Rather than a marker on the bar, which would obscure the color we are pointing to, the BeerColorWidget below
      // the bar has an arrow pointing to the current color.
      //
      styleRangeWidget_srm->setMarkerBrush(QBrush(Qt::NoBrush));

      //
      // The BeerColorWidget shows the beer in a glass under the color bar, and lets the user choose the width of glass
      // the colors on the bar are for.  See comments in BeerColorWidget.h for why we lay it out like this.
      //
      int const colorBarIndex = this->gridLayout_sliders->indexOf(this->styleRangeWidget_srm);
      int colorBarRow = 0, colorBarColumn = 0, colorBarRowSpan = 0, colorBarColumnSpan = 0;
      this->gridLayout_sliders->getItemPosition(colorBarIndex,
                                                &colorBarRow,
                                                &colorBarColumn,
                                                &colorBarRowSpan,
                                                &colorBarColumnSpan);
      auto * beerColorWidget = new BeerColorWidget(this->recipe_range_bars);
      this->pimpl->m_beerColorWidget = beerColorWidget;
      this->gridLayout_sliders->addWidget(beerColorWidget, colorBarRow, 0, 2, this->gridLayout_sliders->columnCount());
      this->gridLayout_sliders->addItem(
         new QSpacerItem(0,
                         std::max(0, beerColorWidget->heightBelowColorBar() - this->gridLayout_sliders->verticalSpacing()),
                         QSizePolicy::Minimum,
                         QSizePolicy::Fixed),
         colorBarRow + 1,
         colorBarColumn
      );
      beerColorWidget->lower();
      beerColorWidget->setColorBar(this->styleRangeWidget_srm);
      beerColorWidget->setPathLength_cm(
         PersistentSettings::value_ck(PersistentSettings::Names::colorBarPathLength_cm,
                                      ColorMethods::defaultPathLength_cm).toDouble()
      );
      connect(beerColorWidget, &BeerColorWidget::pathLengthChanged, this, [this](double const pathLength_cm) {
         PersistentSettings::insert_ck(PersistentSettings::Names::colorBarPathLength_cm, pathLength_cm);
         this->pimpl->updateColorBarGradient();
         return;
      });

      // The styleRangeWidget_srm should display beer color in the background
      this->pimpl->updateColorBarGradient();
   }
   return;
}

// Anything resulting in a restoreState() (see PersistentSettings::restoreUiState) should go in here
void MainWindow::restoreSavedState() {

   // If we saved a size the last time we ran, use it
   if (PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry   , *this, BtString::EMPTY_STR)) {
       PersistentSettings::restoreUiState (PersistentSettings::Names::windowState, *this, BtString::EMPTY_STR);
   } else {
      // otherwise, guess a reasonable size at 1/4 of the screen.
      QScreen const * screen = this->screen();
      QRect const desktop = screen->availableGeometry();
      int const width = desktop.width();
      int const height = desktop.height();
      this->resize(width/2,height/2);

      // Or we could do the same in one line:
      // this->resize(this->screen().availableGeometry().size() * 0.5);
   }

   // If we saved the selected recipe name the last time we ran, select it and show it.
   int key = -1;
   if (PersistentSettings::contains_ck(PersistentSettings::Names::recipeKey)) {
      key = PersistentSettings::value_ck(PersistentSettings::Names::recipeKey).toInt();
   } else {
      auto const firstRecipeWeFind = ObjectStoreTyped<Recipe>::getInstance().findFirstMatching(
         // This trivial lambda gives us the first recipe in the list, if there is one
         []([[maybe_unused]] std::shared_ptr<Recipe> obj) {return true;}
      );
      if (firstRecipeWeFind) {
         key = firstRecipeWeFind->key();
      }
   }
   if (key > -1) {
      // We can't assume that the "remembered" recipe exists.  The user might have restored to an older DB file since
      // the last time the program was run.
      Recipe * recipe = ObjectStoreWrapper::getByIdRaw<Recipe>(key);
      qDebug() << Q_FUNC_INFO << "Recipe #" << key << (recipe ? "found" : "not found");
      if (recipe) {
         // We trust setRecipe to do any necessary checks and UI updates
         this->setRecipe(recipe);
      }
   }

   // UI restore state
   PersistentSettings::restoreUiState(PersistentSettings::Names::splitter_vertical_State         , *this->splitter_vertical             );
   PersistentSettings::restoreUiState(PersistentSettings::Names::splitter_horizontal_State       , *this->splitter_horizontal           );
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_recipe_headerState     , *this->treeView_recipe     ->header());
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_style_headerState      , *this->treeView_style      ->header());
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_equipment_headerState  , *this->treeView_equipment  ->header());
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_fermentable_headerState, *this->treeView_fermentable->header());
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_hop_headerState        , *this->treeView_hop        ->header());
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_misc_headerState       , *this->treeView_misc       ->header());
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_yeast_headerState      , *this->treeView_yeast      ->header());
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_mash_headerState       , *this->treeView_mash       ->header());
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_boil_headerState       , *this->treeView_boil       ->header());
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_fermentation_headerState, *this->treeView_fermentation->header());
   PersistentSettings::restoreUiState(PersistentSettings::Names::treeView_water_headerState      , *this->treeView_water      ->header());

   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_boilCatalog        , *this->pimpl->m_boilCatalog        );
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_equipmentCatalog   , *this->pimpl->m_equipmentCatalog   );
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_fermentableCatalog , *this->pimpl->m_fermentableCatalog );
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_fermentationCatalog, *this->pimpl->m_fermentationCatalog);
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_hopCatalog         , *this->pimpl->m_hopCatalog         );
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_mashCatalog        , *this->pimpl->m_mashCatalog        );
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_miscCatalog        , *this->pimpl->m_miscCatalog        );
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_styleCatalog       , *this->pimpl->m_styleCatalog       );
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_waterCatalog       , *this->pimpl->m_waterCatalog       );
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_yeastCatalog       , *this->pimpl->m_yeastCatalog       );

   this->pimpl->m_boilCatalog        ->restoreUiState(PersistentSettings::Names::uiState_boilCatalog        );
   this->pimpl->m_equipmentCatalog   ->restoreUiState(PersistentSettings::Names::uiState_equipmentCatalog   );
   this->pimpl->m_fermentableCatalog ->restoreUiState(PersistentSettings::Names::uiState_fermentableCatalog );
   this->pimpl->m_fermentationCatalog->restoreUiState(PersistentSettings::Names::uiState_fermentationCatalog);
   this->pimpl->m_hopCatalog         ->restoreUiState(PersistentSettings::Names::uiState_hopCatalog         );
   this->pimpl->m_mashCatalog        ->restoreUiState(PersistentSettings::Names::uiState_mashCatalog        );
   this->pimpl->m_miscCatalog        ->restoreUiState(PersistentSettings::Names::uiState_miscCatalog        );
   this->pimpl->m_styleCatalog       ->restoreUiState(PersistentSettings::Names::uiState_styleCatalog       );
   this->pimpl->m_waterCatalog       ->restoreUiState(PersistentSettings::Names::uiState_waterCatalog       );
   this->pimpl->m_yeastCatalog       ->restoreUiState(PersistentSettings::Names::uiState_yeastCatalog       );

   this->        mashStepsWidget->restoreUiState(PersistentSettings::Names::        mashStepTableWidget_headerState, PersistentSettings::Sections::MainWindow);
   this->        boilStepsWidget->restoreUiState(PersistentSettings::Names::        boilStepTableWidget_headerState, PersistentSettings::Sections::MainWindow);
   this->fermentationStepsWidget->restoreUiState(PersistentSettings::Names::fermentationStepTableWidget_headerState, PersistentSettings::Sections::MainWindow);

   this->pimpl->m_fermentableAdditionsVeriTable.m_tableModel->restoreUiState(PersistentSettings::Names::fermentableAdditionTable_headerState, PersistentSettings::Sections::MainWindow);
   this->pimpl->        m_hopAdditionsVeriTable.m_tableModel->restoreUiState(PersistentSettings::Names::        hopAdditionTable_headerState, PersistentSettings::Sections::MainWindow);
   this->pimpl->       m_miscAdditionsVeriTable.m_tableModel->restoreUiState(PersistentSettings::Names::       miscAdditionTable_headerState, PersistentSettings::Sections::MainWindow);
   this->pimpl->      m_yeastAdditionsVeriTable.m_tableModel->restoreUiState(PersistentSettings::Names::      yeastAdditionTable_headerState, PersistentSettings::Sections::MainWindow);

   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_optionsDialog, *this->pimpl->m_optionDialog);
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_stockWindow  , *this->pimpl->m_stockWindow);
   PersistentSettings::restoreGeometry(PersistentSettings::Names::geometry_brewReadyBeersWindow, *this->pimpl->m_brewReadyBeersWindow);
   this->pimpl->m_stockWindow->restoreUiState();
   return;
}

// menu items with a SIGNAL of triggered() should go in here.
void MainWindow::setupTriggers() {
   // Connect actions defined in *.ui files to methods in code
   connect(actionExit                      , &QAction::triggered, this                                      , &QWidget::close                    ); // > File > Exit
   connect(actionAbout                     , &QAction::triggered, this->pimpl->m_aboutDialog.get()          , &QWidget::show                     ); // > About > About Brewken
   connect(actionHelp                      , &QAction::triggered, this->pimpl->m_helpDialog.get()           , &QWidget::show                     ); // > About > Help

   connect(actionNewRecipe                 , &QAction::triggered, this                                      , &MainWindow::newRecipe             ); // > File > New Recipe
   connect(actionImportFromXml             , &QAction::triggered, this                                      , &MainWindow::importFiles           ); // > File > Import Recipes
   connect(actionExportCurrentRecipe       , &QAction::triggered, this                                      , &MainWindow::exportCurrentRecipe   ); // > File > Export Current Recipe to File
   connect(actionExportSelected            , &QAction::triggered, this                                      , &MainWindow::exportSelected        ); // > File > Export Selected to File
   connect(actionExportEverything          , &QAction::triggered, this                                      , &MainWindow::exportEverything      ); // > File > Export Everything to File
   //
   // "Export Current Recipe to File" only makes sense if there is a current recipe, and "Export Selected to File" only
   // makes sense if something is selected in one of the trees
   //
   connect(menuFile, &QMenu::aboutToShow, this, [this]() {
      this->actionExportCurrentRecipe->setEnabled(this->pimpl->m_recipeObs != nullptr);
      TreeView const * activeTreeView = this->getActiveTreeView();
      this->actionExportSelected->setEnabled(activeTreeView &&
                                             activeTreeView->selectionModel()->hasSelection());
   });
   connect(actionCopySelected              , &QAction::triggered, this                                      , &MainWindow::copySelected          ); // > Edit > Copy Selected
   connect(actionUndo                      , &QAction::triggered, this                                      , &MainWindow::editUndo              ); // > Edit > Undo
   connect(actionRedo                      , &QAction::triggered, this                                      , &MainWindow::editRedo              ); // > Edit > Redo
   connect(actionOptions                   , &QAction::triggered, this->pimpl->m_optionDialog.get()         , &OptionDialog::display             ); // > Edit > Options
   this->setUndoRedoEnable();
   connect(actionEquipments                , &QAction::triggered, this->pimpl->m_equipmentCatalog.get()     , &QWidget::show                     ); // > View > Equipments
   connect(actionMashes                    , &QAction::triggered, this->pimpl->m_mashCatalog.get()          , &QWidget::show                     ); // > View > Mash Profiles
   connect(actionBoils                     , &QAction::triggered, this->pimpl->m_boilCatalog.get()          , &QWidget::show                     ); // > View > Boil Profiles
   connect(actionFermentations             , &QAction::triggered, this->pimpl->m_fermentationCatalog.get()  , &QWidget::show                     ); // > View > Fermentation Profiles

   connect(actionStyles                    , &QAction::triggered, this->pimpl->m_styleCatalog.get()         , &QWidget::show                     ); // > View > Styles
   connect(actionFermentables              , &QAction::triggered, this->pimpl->m_fermentableCatalog.get()   , &QWidget::show                     ); // > View > Fermentables
   connect(actionHops                      , &QAction::triggered, this->pimpl->m_hopCatalog.get()           , &QWidget::show                     ); // > View > Hops
   connect(actionMiscs                     , &QAction::triggered, this->pimpl->m_miscCatalog.get()          , &QWidget::show                     ); // > View > Miscs
   connect(actionYeasts                    , &QAction::triggered, this->pimpl->m_yeastCatalog.get()         , &QWidget::show                     ); // > View > Yeasts
   connect(actionWaters                    , &QAction::triggered, this->pimpl->m_waterCatalog.get()         , &QWidget::show                     ); // > View > Waters
   connect(actionInventory                 , &QAction::triggered, this->pimpl->m_stockWindow.get()          , &QWidget::show                     ); // > View > Inventory
   connect(actionManual                    , &QAction::triggered, this                                      , &MainWindow::openManual            ); // > About > Manual
   connect(actionManualOnline              , &QAction::triggered, this                                      , &MainWindow::openOnlineManual      ); // > About > Manual (Online)
   connect(actionScale_Recipe              , &QAction::triggered, this->pimpl->m_recipeScaler.get()         , &QWidget::show                     ); // > Tools > Scale Recipe
   connect(action_recipeToTextClipboard    , &QAction::triggered, this->pimpl->m_recipeFormatter.get()      , &RecipeFormatter::toTextClipboard  ); // > Tools > Recipe to Clipboard as Text
   connect(actionUnitConversionTool        , &QAction::triggered, this->pimpl->m_unitConversionTool.get()   , &QWidget::show                     ); // > Tools > Unit Conversion Tool
   connect(actionHydrometer_Temp_Adjustment, &QAction::triggered, this->pimpl->m_hydrometerTool.get()       , &QWidget::show                     ); // > Tools > Hydrometer Temp Adjustment
   connect(actionAlcohol_Percentage_Tool   , &QAction::triggered, this->pimpl->m_alcoholTool.get()          , &QWidget::show                     ); // > Tools > Alcohol
   connect(actionOriginalGravityCorrectionTool, &QAction::triggered, this->pimpl->m_ogCorrectionTool.get()  , &QWidget::show                     ); // > Tools > Original Gravity Correction Tool
   // > Tools > Priming Calculator.  We start from the volume, carbonation, OG and FG of the current recipe, if there
   // is one.
   connect(actionPriming_Calculator, &QAction::triggered, this, [this]() {
      if (this->pimpl->m_recipeObs) {
         this->pimpl->m_primingDialog->setFromRecipe(*this->pimpl->m_recipeObs);
      }
      this->pimpl->m_primingDialog->show();
   });
   connect(actionStrikeWater_Calculator    , &QAction::triggered, this->pimpl->m_strikeWaterDialog.get()    , &QWidget::show                     ); // > Tools > Strike Water Calculator
   connect(actionRefractometer_Tools       , &QAction::triggered, this->pimpl->m_refractoDialog.get()       , &QWidget::show                     ); // > Tools > Refractometer Tools
   connect(actionPitch_Rate_Calculator     , &QAction::triggered, this                                      , &MainWindow::showPitchDialog       ); // > Tools > Pitch Rate Calculator
   connect(actionTimers                    , &QAction::triggered, this->pimpl->m_timerMainDialog.get()      , &QWidget::show                     ); // > Tools > Timers
   connect(actionBrewReadyBeers            , &QAction::triggered, this->pimpl->m_brewReadyBeersWindow.get() , &QWidget::show                     ); // > Tools > Brew-Ready Beers
   //
   // When the user double-clicks a recipe in the "Brew-Ready Beers" window, we show it on its Stock Check tab, using
   // the same rule for matching stock to ingredients as in the window, so the two agree.
   //
   connect(this->pimpl->m_brewReadyBeersWindow.get(), &BrewReadyBeersWindow::recipeChosen, this, [this](Recipe * recipe) {
      if (!recipe) {
         return;
      }
      this->setTreeSelection(this->treeView_recipe->findElement(recipe));
      this->setRecipe(recipe);
      this->stockCheckWidget->setStockMatching(
         this->pimpl->m_brewReadyBeersWindow->checkBox_matchByName->isChecked() ? StockMatching::ByName :
                                                                                StockMatching::ExactIngredient
      );
      this->tabWidget_recipeView->setCurrentWidget(this->tab_stockCheck);
      // Bring the main window to the front and give it focus, so the user can see the recipe they chose
      if (this->isMinimized()) {
         this->showNormal();
      }
      this->raise();
      this->activateWindow();
      return;
   });
   connect(actionAncestors                 , &QAction::triggered, this                                      , &MainWindow::setAncestor           ); // > Tools > Ancestors
   connect(actionDeleteSelected            , &QAction::triggered, this                                      , &MainWindow::deleteSelected        );
   //
   // Unlike the other actions above, Delete needs to grey out when what's selected can't actually be deleted (eg a
   // locked mash profile, or a hop that is used in a recipe).  Otherwise the user clicks Delete and we tell them we're
   // not going to do it, which is annoying.  (A folder is different -- see CommonContextMenus::exec -- because the
   // folder itself could be deleted; it's its contents that are in the way, which we do need to explain.)
   //
   for (TreeView * treeView : this->tabWidget_Trees->findChildren<TreeView *>()) {
      connect(treeView->selectionModel(), &QItemSelectionModel::selectionChanged,
              this, &MainWindow::updateDeleteSelectedEnabled);
   }
   connect(this->tabWidget_Trees, &QTabWidget::currentChanged, this, &MainWindow::updateDeleteSelectedEnabled);
   this->updateDeleteSelectedEnabled();
   connect(action_brewit                   , &QAction::triggered, this                                      , &MainWindow::brewItHelper          );
   connect(menuRecipe                      , &QMenu::aboutToShow  , this, [this]() { this->pimpl->populatePastBrewsMenu(); }); // > Recipe > Past Brews
   //One Dialog to rule them all, at least all printing and export.
   connect(actionPrint                     , &QAction::triggered, this->pimpl->m_printAndPreviewDialog.get(), &QWidget::show                     ); // > File > Print and Preview

   // postgresql cannot backup or restore yet. I would like to find some way
   // around this, but for now just disable
   if (Database::instance().dbType() == Database::DbType::PostgreSQL) {
      actionBackup_Database->setEnabled(false);                                                     // > File > Database > Backup
      actionRestore_Database->setEnabled(false);                                                    // > File > Database > Restore
   } else {
      connect(actionBackup_Database , &QAction::triggered, this, &MainWindow::backup           );   // > File > Database > Backup
      connect(actionRestore_Database, &QAction::triggered, this, &MainWindow::restoreFromBackup);   // > File > Database > Restore
   }
   return;
}

// pushbuttons with a SIGNAL of clicked() should go in here.
void MainWindow::setupClicks() {
   //
   // Note that, if the third parameter to connect is null, we'll get a warning log along the lines of
   // `QObject::connect(QPushButton, Unknown): invalid nullptr parameter`.  Assuming this is the only (or at least the
   // first) warning, a quick way to diagnose these is to set the environment variable QT_FATAL_WARNINGS and re-run the
   // program.  This will force a core dump when the warning occurs, and then, from the core file, you can see the call
   // stack.
   //
   connect(this->pushButton_editEquipment   , &QAbstractButton::clicked, this, &MainWindow::editRecipeEquipment   );
   connect(this->pushButton_editStyle       , &QAbstractButton::clicked, this, &MainWindow::editRecipeStyle       );
   connect(this->pushButton_editMash        , &QAbstractButton::clicked, this, &MainWindow::editRecipeMash        );
   connect(this->pushButton_editBoil        , &QAbstractButton::clicked, this, &MainWindow::editRecipeBoil        );
   connect(this->pushButton_editFermentation, &QAbstractButton::clicked, this, &MainWindow::editRecipeFermentation);
   // NB: clicked() is only emitted when the user changes the checkbox, not when we call setChecked() in showChanges()
   connect(this->checkBox_fgCalcUsesMash    , &QAbstractButton::clicked, this, &MainWindow::updateRecipeFgCalcUsesMash);

   connect(this->pushButton_addFerm       , &QAbstractButton::clicked, this->pimpl-> m_fermentableCatalog.get(), &QWidget::show);
   connect(this->pushButton_addHop        , &QAbstractButton::clicked, this->pimpl->         m_hopCatalog.get(), &QWidget::show);
   connect(this->pushButton_addMisc       , &QAbstractButton::clicked, this->pimpl->        m_miscCatalog.get(), &QWidget::show);
   connect(this->pushButton_addYeast      , &QAbstractButton::clicked, this->pimpl->       m_yeastCatalog.get(), &QWidget::show);
   // NB: We don't currently have pushButton_addWater

   connect(this->pushButton_removeFerm    , &QAbstractButton::clicked, this, &MainWindow::removeSelectedFermentableAddition);
   connect(this->pushButton_removeHop     , &QAbstractButton::clicked, this, &MainWindow::removeSelectedHopAddition        );
   connect(this->pushButton_removeMisc    , &QAbstractButton::clicked, this, &MainWindow::removeSelectedMiscAddition       );
   connect(this->pushButton_removeYeast   , &QAbstractButton::clicked, this, &MainWindow::removeSelectedYeastAddition      );

   connect(this->pushButton_editFerm      , &QAbstractButton::clicked, this, &MainWindow::editFermentableOfSelectedFermentableAddition);
   connect(this->pushButton_editHop       , &QAbstractButton::clicked, this, &MainWindow::editHopOfSelectedHopAddition                );
   connect(this->pushButton_editMisc      , &QAbstractButton::clicked, this, &MainWindow::editMiscOfSelectedMiscAddition              );
   connect(this->pushButton_editYeast     , &QAbstractButton::clicked, this, &MainWindow::editYeastOfSelectedYeastAddition            );

   // Show in the summary next to the mash if any of its steps don't make sense (see MashStepTableModel::validate)
   connect(this->mashStepsWidget->tableModel(),
           &MashStepTableModel::validationChanged,
           this,
           [this]() { this->pimpl->updateProcessStatus<Mash>(); return; });

   return;
}

// comboBoxes with a SIGNAL of activated() should go in here.
void MainWindow::setupActivate() {
   connect(this->   equipmentComboBox, QOverload<int>::of(&QComboBox::activated), this, &MainWindow::updateRecipeEquipment   );
   connect(this->       styleComboBox, QOverload<int>::of(&QComboBox::activated), this, &MainWindow::updateRecipeStyle       );
   connect(this->        mashComboBox, QOverload<int>::of(&QComboBox::activated), this, &MainWindow::updateRecipeMash        );
   connect(this->        boilComboBox, QOverload<int>::of(&QComboBox::activated), this, &MainWindow::updateRecipeBoil        );
   connect(this->fermentationComboBox, QOverload<int>::of(&QComboBox::activated), this, &MainWindow::updateRecipeFermentation);
   return;
}

// lineEdits with either an editingFinished() or a textModified() should go in here
void MainWindow::setupTextEdit() {
   connect(this->lineEdit_name      , &QLineEdit::editingFinished,  this, &MainWindow::updateRecipeName);
   connect(this->lineEdit_batchSize , &SmartLineEdit::textModified, this, &MainWindow::updateRecipeBatchSize);
   connect(this->lineEdit_brewhouseEfficiency, &SmartLineEdit::textModified, this, &MainWindow::updateRecipeBrewhouseEfficiency);
   connect(this->lineEdit_topUpPreFermentation, &SmartLineEdit::textModified, this, &MainWindow::updateRecipeTopUpPreFermentation);
   connect(this->lineEdit_topUpPreBoil        , &SmartLineEdit::textModified, this, &MainWindow::updateRecipeTopUpPreBoil);
   return;
}

// anything using a SmartLabel::changedUnitsOrPrecision signal should go in here
void MainWindow::setupLabels() {
   // These are the sliders. I need to consider these harder, but small steps
   connect(this->label_og,       &SmartLabel::changedUnitsOrPrecision, this, &MainWindow::redisplayLabel);
   connect(this->label_fg,       &SmartLabel::changedUnitsOrPrecision, this, &MainWindow::redisplayLabel);
   connect(this->label_color, &SmartLabel::changedUnitsOrPrecision, this, &MainWindow::redisplayLabel);
   return;
}

// anything with a BtTabWidget::set* signal should go in here
void MainWindow::setupDrops() {
   // drag and drop. maybe
   this->tabWidget_recipeView ->setMimeAccepted(DEF_CONFIG_MIME_PREFIX "-Recipe");
   this->tabWidget_ingredients->setMimeAccepted(DEF_CONFIG_MIME_PREFIX "-Ingredient");
   connect(this->tabWidget_recipeView,  &BtTabWidget::setRecipe,       this, &MainWindow::setRecipe);
   connect(this->tabWidget_recipeView,  &BtTabWidget::setEquipment,    this, &MainWindow::droppedRecipeEquipment);
   connect(this->tabWidget_recipeView,  &BtTabWidget::setStyle,        this, &MainWindow::droppedRecipeStyle);
   connect(this->tabWidget_ingredients, &BtTabWidget::setFermentables, this, &MainWindow::droppedRecipeFermentable);
   connect(this->tabWidget_ingredients, &BtTabWidget::setHops,         this, &MainWindow::droppedRecipeHop);
   connect(this->tabWidget_ingredients, &BtTabWidget::setMiscs,        this, &MainWindow::droppedRecipeMisc);
   connect(this->tabWidget_ingredients, &BtTabWidget::setYeasts,       this, &MainWindow::droppedRecipeYeast);
   return;
}

void MainWindow::deleteSelected() {
   TreeView * activeTreeView = this->getActiveTreeView();

   // This happens after startup when nothing is selected
   if (!activeTreeView) {
      qDebug() << Q_FUNC_INFO << "Nothing selected, so nothing to delete";
      return;
   }
   activeTreeView->deleteSelected();

   return;
}

void MainWindow::updateDeleteSelectedEnabled() {
   TreeView const * activeTreeView = this->getActiveTreeView();
   this->actionDeleteSelected->setEnabled(activeTreeView && activeTreeView->selectionIsDeletable());
   return;
}

void MainWindow::setAncestor() {
   Recipe * recipe = this->pimpl->m_recipeObs;
   if (!recipe) {
      QModelIndexList indexes = treeView_recipe->selectionModel()->selectedRows();
      recipe = treeView_recipe->getItem<Recipe>(indexes[0]).get();
   }

   this->pimpl->m_ancestorDialog->setAncestor(recipe);
   this->pimpl->m_ancestorDialog->show();
   return;
}


// Can handle null recipes.
void MainWindow::setRecipe(Recipe * recipe) {
   if (!recipe) {
      // This is a coding error (unless maybe there are no recipes), but we can recover by bailing out here
      qWarning() << Q_FUNC_INFO << "Null Recipe!";
      qWarning().noquote() << Q_FUNC_INFO << Logging::getStackTrace();
      return;
   }

   if (recipe == this->pimpl->m_recipeObs) {
      qDebug() << Q_FUNC_INFO << "Recipe " << recipe << "already set";
      return;
   }

   qDebug() << Q_FUNC_INFO << "Recipe #" << recipe->key() << ":" << recipe->name();

   // Make sure this MainWindow is paying attention...
   if (this->pimpl->m_recipeObs) {
      disconnect(this->pimpl->m_recipeObs, nullptr, this, nullptr);
      auto const boil = this->pimpl->m_recipeObs->boil();
      if (boil) {
         disconnect(boil.get(), nullptr, this, nullptr);
      }
   }
   this->pimpl->m_recipeObs = recipe;

   this->displayRangesEtcForCurrentRecipeStyle();

   // Reset all previous recipe shit.
   this->pimpl->m_fermentableAdditionsVeriTable.m_tableModel->observeRecipe(recipe);
   this->pimpl->        m_hopAdditionsVeriTable.m_tableModel->observeRecipe(recipe);
   this->pimpl->       m_miscAdditionsVeriTable.m_tableModel->observeRecipe(recipe);
   this->pimpl->      m_yeastAdditionsVeriTable.m_tableModel->observeRecipe(recipe);

   this->pimpl->closeAllBrewLogTabs();

   // Tell some of our other widgets to observe the new recipe.
   this->brewDayScrollWidget->setRecipe(recipe);
   this->pimpl->m_recipeFormatter->setRecipe(recipe);
   this->pimpl->m_ogCorrectionTool->setRecipe(recipe);
   this->recipeExtrasWidget->setRecipe(recipe);
   this->recipeNotesWidget->setRecipe(recipe);
   this->recipeWaterWidget->setRecipe(recipe);
   this->stockCheckWidget->setRecipe(recipe);
   this->equipmentComboBox->setItem(recipe->equipment());
   if (recipe->equipment()) {
      this->pimpl->m_equipmentEditor->setEditItem(recipe->equipment());
   }
   this->styleComboBox->setItem(recipe->style());
   if (recipe->style()) {
      this->pimpl->m_styleEditor->setEditItem(recipe->style());
   }

   //
   // Note that on mashStepsWidget, boilStepsWidget etc, we want to call setRecipe rather than setMash, setBoil etc.
   // This means they automatically get updated if/when the recipe's mash/boil/etc changes.
   //

   this->mashComboBox->setItem(recipe->mash());
   this->mashStepsWidget->setRecipe(recipe);

   this->boilComboBox->setItem(recipe->boil());
   this->boilStepsWidget->setRecipe(recipe);

   this->fermentationComboBox->setItem(recipe->fermentation());
   this->fermentationStepsWidget->setRecipe(recipe);

   this->pimpl->m_recipeScaler->setRecipe(recipe);

   // Set the locked flag as required
   checkBox_locked->setCheckState(recipe->locked() ? Qt::Checked : Qt::Unchecked);
   lockRecipe(recipe->locked() ? Qt::Checked : Qt::Unchecked);

   checkBox_locked->setEnabled(true);

   checkBox_locked->setCheckState( recipe->locked() ? Qt::Checked : Qt::Unchecked);
   lockRecipe(recipe->locked() ? Qt::Checked : Qt::Unchecked);

   // changes in how the data is loaded means we may not have fired all the signals we should have
   // this makes sure the signals are fired. This is likely a 5kg hammer driving a finishing nail.
   recipe->recalcAll();

   // If you don't connect this late, every previous set of an attribute
   // causes this signal to be slotted, which then causes showChanges() to be
   // called.
   connect(this->pimpl->m_recipeObs, &NamedEntity::changed, this, &MainWindow::recipeChanged);
   auto const boil = this->pimpl->m_recipeObs->boil();
   if (boil) {
      connect(boil.get(), &NamedEntity::changed, this, &MainWindow::recipeChanged);
   }

   treeView_recipe->ensureShown(*this->pimpl->m_recipeObs);
   QModelIndex const rIdx = treeView_recipe->findElement(this->pimpl->m_recipeObs);
   this->setTreeSelection(rIdx);

   this->showChanges();

   emit newRecipeSelected();

   return;
}

// When a recipe is locked, many fields need to be disabled.
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
void MainWindow::lockRecipe(Qt::CheckState const state) {
#else
void MainWindow::lockRecipe(int const state) {
#endif
   if (!this->pimpl->m_recipeObs) {
      return;
   }

   // If I am locking a recipe (lock == true ), I want to disable fields
   // (enable == false). If I am unlocking (lock == false), I want to enable
   // fields (enable == true). This just makes that easy
   bool const lockIt  {state == Qt::Checked};
   bool const enabled {!lockIt};

   // Lock/unlock the recipe, then disable/enable the fields. I am leaving the
   // name field as editable. I may regret that, but if you are defining an
   // inheritance tree, you may want to remove strings from the ancestoral
   // names
   this->pimpl->m_recipeObs->setLocked(lockIt);

   // I could disable tab_recipe, but would not prevent you from unlocking the
   // recipe because that field would also be disabled
   qWidget_styleBox->setEnabled(enabled);
   qWidget_equipmentBox->setEnabled(enabled);
   lineEdit_batchSize->setEnabled(enabled);
   lineEdit_brewhouseEfficiency->setEnabled(enabled);
   lineEdit_topUpPreFermentation->setEnabled(enabled);
   lineEdit_topUpPreBoil->setEnabled(enabled);
   checkBox_fgCalcUsesMash->setEnabled(enabled);

   // Locking (or unlocking) a recipe changes whether it can be deleted, so the Delete control may need to change too.
   // (Enabling/disabling of the equivalent context menu item is handled in CommonContextMenus::exec.)
   this->updateDeleteSelectedEnabled();

   //
   // In the past we have made the following call here:
   //
   //    treeView_recipe->setDragDropMode(lockIt ? QAbstractItemView::NoDragDrop : QAbstractItemView::DragDrop);
   //
   // However, this prevents any recipe being dragged anywhere, including moving a (non-locked) recipe from one folder
   // to another, which can be confusing.
   //
   // TODO: Check locked recipes cannot be updated (at the model level) and find a better way to show that in the UI.
   //

   tabWidget_ingredients->setAcceptDrops( enabled );

   // Onto the tables.  The VeriTable takes care of the table itself and of the Remove and Edit buttons (which also
   // depend on what is selected).
   this->pimpl->m_fermentableAdditionsVeriTable.setEditable(enabled);
   this->pimpl->        m_hopAdditionsVeriTable.setEditable(enabled);
   this->pimpl->       m_miscAdditionsVeriTable.setEditable(enabled);
   this->pimpl->      m_yeastAdditionsVeriTable.setEditable(enabled);
   pushButton_addFerm ->setEnabled(enabled);
   pushButton_addHop  ->setEnabled(enabled);
   pushButton_addMisc ->setEnabled(enabled);
   pushButton_addYeast->setEnabled(enabled);

   this->pimpl-> m_fermentableCatalog->setEnableAddToRecipe(enabled);
   this->pimpl->  m_hopCatalog->setEnableAddToRecipe(enabled);
   this->pimpl-> m_miscCatalog->setEnableAddToRecipe(enabled);
   this->pimpl->m_yeastCatalog->setEnableAddToRecipe(enabled);

   //
   // A locked recipe's mash, boil and fermentation are, in effect, locked too (see RecipeUtils::lockReason), as is
   // the choice of which mash etc the recipe uses.
   //
   this->pimpl->updateAllProcessStatuses();
   return;
}

void MainWindow::recipeChanged(QMetaProperty prop, [[maybe_unused]] QVariant val) {
   QObject const * sender = this->sender();
   QString const propName(prop.name());
   qDebug() << Q_FUNC_INFO << "sender:" << sender << "; propName:" << propName;

   if (propName == PropertyNames::Recipe::equipment) {
      auto equipment = this->pimpl->m_recipeObs->equipment();
      this->pimpl->m_equipmentEditor->setEditItem(equipment);
   } else if (propName == PropertyNames::Recipe::style) {
      auto style = this->pimpl->m_recipeObs->style();
      this->pimpl->m_styleEditor->setEditItem(style);
   }

   //
   // When the recipe starts using a different equipment, style, mash etc, the change notification is for the ID
   // property (see Recipe::impl::set).  Most of the time, the change came from the drop-down here, so it's already
   // showing the right thing, but not always -- eg if the user clicked "Make a copy for this recipe" in the editor.
   //
   if      (propName == PropertyNames::Recipe::equipmentId   ) { this->updateEquipmentInUi   (); }
   else if (propName == PropertyNames::Recipe::styleId       ) { this->updateStyleInUi       (); }
   else if (propName == PropertyNames::Recipe::mashId        ) { this->updateMashInUi        (); }
   else if (propName == PropertyNames::Recipe::boilId        ) { this->updateBoilInUi        (); }
   else if (propName == PropertyNames::Recipe::fermentationId) { this->updateFermentationInUi(); }

   this->showChanges(&prop);
   return;
}

void MainWindow::showChanges(QMetaProperty* prop) {
   if (this->pimpl->m_recipeObs == nullptr) {
      return;
   }

   bool updateAll = (prop == nullptr);
   QString propName;
   if (prop) {
      propName = prop->name();
   }
   qDebug() << Q_FUNC_INFO << "propName:" << propName;

   // May St. Stevens preserve me
   this->lineEdit_name      ->setText    (this->pimpl->m_recipeObs->name          ());
   this->lineEdit_batchSize ->setQuantity(this->pimpl->m_recipeObs->batchSize_l   ());
   this->lineEdit_brewhouseEfficiency->setQuantity(this->pimpl->m_recipeObs->brewhouseEfficiency_pct());
   this->lineEdit_topUpPreFermentation->setQuantity(this->pimpl->m_recipeObs->topUpPreFermentation_l());
   this->lineEdit_topUpPreBoil        ->setQuantity(this->pimpl->m_recipeObs->topUpPreBoil_l        ());
   // TODO: One day we'll want to do some work to properly handle no-boil recipes....
   std::optional<double> const boilSize = this->pimpl->m_recipeObs->boil() ? this->pimpl->m_recipeObs->boil()->preBoilSize_l() : std::nullopt;
   this->value_preBoilSize->setQuantity(boilSize);
   this->value_boilTime->setQuantity(this->pimpl->m_recipeObs->boil() ? this->pimpl->m_recipeObs->boil()->boilTime_mins() : 0.0);
   this->value_boilSg  ->setQuantity(this->pimpl->m_recipeObs->boilGrav());
   this->pimpl->updateEndOfBoilGravity();
   this->value_totalFermentables->setQuantity(this->pimpl->m_recipeObs->totalFermentables_kg());
   this->value_grainsInMash     ->setQuantity(this->pimpl->m_recipeObs->grainsInMash_kg     ());
   this->lineEdit_name      ->setCursorPosition(0);
   this->lineEdit_batchSize ->setCursorPosition(0);
   this->lineEdit_brewhouseEfficiency->setCursorPosition(0);
   this->lineEdit_topUpPreFermentation->setCursorPosition(0);
   this->lineEdit_topUpPreBoil        ->setCursorPosition(0);
   this->checkBox_fgCalcUsesMash->setChecked(this->pimpl->m_recipeObs->fgCalcUsesMash());
/*
   lineEdit_calcBatchSize->setText(this->pimpl->m_recipeObs);
   lineEdit_calcBoilSize->setText(this->pimpl->m_recipeObs);
*/

   // Color manipulation
/*
   if( 0.95*this->pimpl->m_recipeObs->batchSize_l() <= this->pimpl->m_recipeObs->finalVolume_l() && this->pimpl->m_recipeObs->finalVolume_l() <= 1.05*this->pimpl->m_recipeObs->batchSize_l() )
      lineEdit_calcBatchSize->setStyleSheet(this->pimpl->goodSS);
   else if( this->pimpl->m_recipeObs->finalVolume_l() < 0.95*this->pimpl->m_recipeObs->batchSize_l() )
      lineEdit_calcBatchSize->setStyleSheet(this->pimpl->lowSS);
   else
      lineEdit_calcBatchSize->setStyleSheet(this->pimpl->highSS);

   double const plannedBoilSize_l          = this->pimpl->m_recipeObs->boilSize_l();
   double const calculatedPreBoilVolume_l = this->pimpl->m_recipeObs->calculatedPreBoilVolume_l();
   if (0.95 * plannedBoilSize_l <= calculatedPreBoilVolume_l && calculatedPreBoilVolume_l <= 1.05 * plannedBoilSize_l) {
      lineEdit_calcBoilSize->setStyleSheet(this->pimpl->goodSS);
   } else if (calculatedPreBoilVolume_l < 0.95 * plannedBoilSize_l) {
      lineEdit_calcBoilSize->setStyleSheet(this->pimpl->lowSS);
   } else {
      lineEdit_calcBoilSize->setStyleSheet(this->pimpl->highSS);
   }
*/

   auto const style = this->pimpl->m_recipeObs->style();
   if (style) {
      updateDensitySlider(*this->styleRangeWidget_og, *this->label_og, style->ogMin(), style->ogMax(), ogSliderMax_sg);
   }
   this->styleRangeWidget_og->setValue(this->label_og->getAmountToDisplay(this->pimpl->m_recipeObs->og()));

   if (style) {
      updateDensitySlider(*this->styleRangeWidget_fg, *this->label_fg, style->fgMin(), style->fgMax(), fgSliderMax_sg);
   }
   this->styleRangeWidget_fg->setValue(this->label_fg->getAmountToDisplay(this->pimpl->m_recipeObs->fg()));

   this->styleRangeWidget_abv->setValue(this->pimpl->m_recipeObs->ABV_pct());
   this->styleRangeWidget_ibu->setValue(this->pimpl->m_recipeObs->IBU());

   this->pimpl->updateIbuWarning();
   this->pimpl->updateBatchSizeWarning();
   this->pimpl->updateStrikeWater();
   this->pimpl->updateTotalHops();

   this->value_finalVolume->setQuantity(this->pimpl->m_recipeObs->finalVolume_l());
   this->value_packagedVolume->setQuantity(this->pimpl->m_recipeObs->packagedVolume_l());


   // Colors need the same basic treatment as gravity
   if (style) {
      updateColorSlider(*this->styleRangeWidget_srm,
                        *this->label_color,
                        style->colorMin_srm(),
                        style->colorMax_srm());
   }
   this->styleRangeWidget_srm->setValue(this->label_color->getAmountToDisplay(this->pimpl->m_recipeObs->color_srm()));
   if (this->pimpl->m_beerColorWidget) {
      this->pimpl->m_beerColorWidget->setSrm(this->pimpl->m_recipeObs->color_srm());
   }

   // In some, incomplete, recipes, OG is approximately 1.000, which then makes GU close to 0 and thus IBU/GU insanely
   // large.  Besides being meaningless, such a large number takes up a lot of space.  So, where gravity units are
   // below 1, we just show IBU on the IBU/GU slider.
   auto gravityUnits = (this->pimpl->m_recipeObs->og()-1)*1000;
   if (gravityUnits < 1) {
      gravityUnits = 1;
   }
   this->ibuGuSlider->setValue(this->pimpl->m_recipeObs->IBU()/gravityUnits);

   // See if we need to change the mash in the table.
   if (this->pimpl->m_recipeObs->mash() && (updateAll || propName == PropertyNames::Recipe::mash)) {
      this->mashStepsWidget->setOwner(this->pimpl->m_recipeObs->mash());
   }
   // See if we need to change the boil in the table.
   if (this->pimpl->m_recipeObs->boil() &&
       (updateAll ||
        propName == PropertyNames::Recipe::boil ||
        propName == PropertyNames::StepOwnerBase::steps)) {
      this->boilStepsWidget->setOwner(this->pimpl->m_recipeObs->boil());
   }
   // See if we need to change the fermentation in the table.
   if (this->pimpl->m_recipeObs->fermentation() && (updateAll || propName == PropertyNames::Recipe::fermentation)) {
      this->fermentationStepsWidget->setOwner(this->pimpl->m_recipeObs->fermentation());
   }

   // Not sure about this, but I am annoyed that modifying the hop usage
   // modifiers isn't automatically updating my display
   if (updateAll) {
     this->pimpl->m_recipeObs->recalcIfNeeded(Hop::staticMetaObject.className());
     this->pimpl->m_hopAdditionsVeriTable.m_sortFilterProxyModel->invalidate();
   }
   return;
}

void MainWindow::updateRecipeName() {
   if (this->pimpl->m_recipeObs == nullptr || ! lineEdit_name->isModified()) {
      return;
   }

   Undoable::doOrRedoUpdate(*this->pimpl->m_recipeObs,
                        TYPE_INFO(Recipe, NamedEntity, name),
                        lineEdit_name->text(),
                        tr("Change Recipe Name"));
   return;
}

void MainWindow::displayRangesEtcForCurrentRecipeStyle() {
   if (!this->pimpl->m_recipeObs) {
      return;
   }

   auto const style = this->pimpl->m_recipeObs->style();
   if (style) {
      //
      // If min and/or max of a range is not set on the Style, then use some sensible outer limit(s).  See comment in
      // rangeOrSliderLimits.
      //
      auto const [ogMin, ogMax] =
         rangeOrSliderLimits(style->ogMin(), style->ogMax(), densitySliderMin_sg, ogSliderMax_sg);
      this->styleRangeWidget_og->setPreferredRange(this->label_og->getRangeToDisplay(ogMin, ogMax));

      auto const [fgMin, fgMax] =
         rangeOrSliderLimits(style->fgMin(), style->fgMax(), densitySliderMin_sg, fgSliderMax_sg);
      this->styleRangeWidget_fg->setPreferredRange(this->label_fg->getRangeToDisplay(fgMin, fgMax));

      this->styleRangeWidget_abv->setPreferredRange(style->abvMin_pct().value_or(0.0), style->abvMax_pct().value_or(50.0));
      this->styleRangeWidget_ibu->setPreferredRange(
         rangeOrSliderLimits(style->ibuMin(), style->ibuMax(), ibuSliderMin, ibuSliderMax)
      );

      auto const [colorMin, colorMax] =
         rangeOrSliderLimits(style->colorMin_srm(), style->colorMax_srm(), colorBarMin_srm, colorBarMax_srm);
      this->styleRangeWidget_srm->setPreferredRange(this->label_color->getRangeToDisplay(colorMin, colorMax));
   }

   return;
}

//
// This is used both when the user picks something from one of the drop-downs on the recipe tab (via
// updateRecipeFromSelected) and when they drag it onto the recipe (via droppedRecipeEquipment etc), so that the two
// behave the same way.
//
//
// NB: In this member template, lupdate files unqualified calls to tr() under the name of the template parameter (NE)
//     rather than MainWindow, so we have to write MainWindow::tr() -- see "IMPORTANT NOTE ABOUT TRANSLATABLE
//     STRINGS" in utils/CuriouslyRecurringTemplateBase.h.
//
template<class NE> void MainWindow::setForRecipe(std::shared_ptr<NE> val) {
   if (!val || !this->pimpl->m_recipeObs) {
      return;
   }

   //
   // The drop-downs emit QComboBox::activated even when the user re-selects the item already chosen.  Nothing would
   // change, but we don't want to put a no-op on the undo stack, or (for equipment) ask about batch size etc.
   //
   if (auto const current = this->pimpl->m_recipeObs->get<NE>(); current && current->key() == val->key()) {
      return;
   }

   if constexpr (std::is_same_v<NE, Mash>) {
      //
      // A mash that adjusts automatically to the recipe that uses it (see Mash::autoAdjust) can't be shared with another
      // recipe, so we offer to use a copy instead.
      //
      if (val && this->pimpl->m_recipeObs && val->keptInSync()) {
         QList<Recipe *> otherRecipes = RecipeUtils::recipesUsing(*val);
         otherRecipes.removeAll(this->pimpl->m_recipeObs);
         if (!otherRecipes.isEmpty()) {
            QMessageBox messageBox{this};
            messageBox.setIcon(QMessageBox::Question);
            messageBox.setWindowTitle(MainWindow::tr("Use a copy of mash?"));
            messageBox.setText(
               MainWindow::tr("The mash \"%1\" adjusts automatically to the recipe that uses it (\"%2\"), so it can't be shared "
                  "with another recipe.").arg(val->name(), otherRecipes.first()->name())
            );
            messageBox.setInformativeText(MainWindow::tr("Do you want to use a copy of it for this recipe?"));
            QPushButton * copyButton = messageBox.addButton(MainWindow::tr("Use a copy"), QMessageBox::AcceptRole);
            messageBox.addButton(QMessageBox::Cancel);
            messageBox.setDefaultButton(copyButton);
            messageBox.exec();
            if (messageBox.clickedButton() != copyButton) {
               // Put the drop-down back to showing the recipe's current mash
               this->updateMashInUi();
               return;
            }
            std::shared_ptr<Mash> copy = ObjectStoreWrapper::insertCopyOf(*val);
            copy->setName(Mash::tr("%1 (copy for %2)").arg(val->name(), this->pimpl->m_recipeObs->name()));
            val = copy;
         }
      }
   }

   // We need to hang on to this QUndoCommand pointer because there might be other updates linked to it - see below
   auto update = newRelationalUndoableUpdate(
      *this->pimpl->m_recipeObs,
      &Recipe::set<NE>,
      this->pimpl->m_recipeObs->get<NE>(),
      val,
      callbackFunctionFor<NE>(),
      MainWindow::tr("Change %1 on %2 Recipe").arg(NE::localisedName()).arg(this->pimpl->m_recipeObs->name())
   );

   if constexpr (std::is_same_v<NE, Equipment>) {
      //
      // Offer to make the recipe's batch size and pre-boil size match the new equipment.  (We don't ask if they already
      // match.)
      //
      // NB: We used to copy the mash tun weight and specific heat from the equipment to the mash here.  We no longer
      // need to, as calculations now take them from the recipe's equipment (falling back to the deprecated fields on
      // the Mash only if the equipment doesn't have them) -- see Recipe::mashTunHeatCapacity_kcalC.
      //
      Recipe & recipe = *this->pimpl->m_recipeObs;
      auto const existingBoil = recipe.boil();
      double const newBatchSize_l   = val->fvBatchSize_l();
      // This allows for the recipe's boil time and kettle hops -- see Recipe::defaultPreBoilSize_l
      double const newPreBoilSize_l = recipe.defaultPreBoilSize_l(*val);

      static constexpr double tolerance_l = 0.001;
      bool const batchSizeMatches   = std::abs(recipe.batchSize_l() - newBatchSize_l) < tolerance_l;
      std::optional<double> const existingPreBoilSize_l =
         existingBoil ? existingBoil->preBoilSize_l() : std::nullopt;
      bool const preBoilSizeMatches =
         existingPreBoilSize_l && std::abs(*existingPreBoilSize_l - newPreBoilSize_l) < tolerance_l;

      if (!batchSizeMatches || !preBoilSizeMatches) {
         QMessageBox::StandardButton const answer = QMessageBox::question(
            this,
            MainWindow::tr("Use equipment sizes?"),
            MainWindow::tr("Would you like to set the recipe's batch size to %1 and pre-boil size to %2, as specified by the "
               "equipment \"%3\"?").arg(
               Measurement::displayAmount(Measurement::Amount{newBatchSize_l  , Measurement::Units::liters}),
               Measurement::displayAmount(Measurement::Amount{newPreBoilSize_l, Measurement::Units::liters}),
               val->name()
            ),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes
         );
         if (answer == QMessageBox::Yes) {
            //
            // We want these updates to undo/redo if and when the equipment change is undone/redone.  Setting the parent
            // field on a QUndoCommand makes that parent the owner, responsible for invoking, deleting, etc.
            // Technically the descriptions of these subcommands won't ever be seen by the user, but there's no harm in
            // setting them.
            //
            if (!batchSizeMatches) {
               new SimpleUndoableUpdate(recipe, TYPE_INFO(Recipe, batchSize_l), newBatchSize_l,
                                        MainWindow::tr("Change Batch Size"), update);
            }
            if (!preBoilSizeMatches) {
               new SimpleUndoableUpdate(*recipe.nonOptBoil(), TYPE_INFO(Boil, preBoilSize_l), newPreBoilSize_l,
                                        MainWindow::tr("Change Pre-Boil Size"), update);
            }
         }
      }
   }

   // This will do the update and any related ones - see above
   Undoable::doOrRedoUpdate(update);
   return;
}

template<> std::shared_ptr<Style       > MainWindow::getSelected() { return this->       styleComboBox->getItem(); }
template<> std::shared_ptr<Equipment   > MainWindow::getSelected() { return this->   equipmentComboBox->getItem(); }
template<> std::shared_ptr<Mash        > MainWindow::getSelected() { return this->        mashComboBox->getItem(); }
template<> std::shared_ptr<Boil        > MainWindow::getSelected() { return this->        boilComboBox->getItem(); }
template<> std::shared_ptr<Fermentation> MainWindow::getSelected() { return this->fermentationComboBox->getItem(); }
template<> std::shared_ptr<Water       > MainWindow::getSelected() { return nullptr; }

template<class NE> void MainWindow::updateRecipeFromSelected() {
   if (!this->pimpl->m_recipeObs) {
      return;
   }
   std::shared_ptr<NE> selected = this->getSelected<NE>();
   this->setForRecipe(selected);
   return;
}
//
// Instantiate the above template function for the types that are going to use it
// (This is all just a trick to allow the template definition to be here in the .cpp file and not in the header.)
//
// The specialisation for Water below is not currently hugely meaningful, but it's simpler to have it as a no-op than
// add a bunch of special case code in the CatalogBase class.
//
template void MainWindow::updateRecipeFromSelected<Style       >();
template void MainWindow::updateRecipeFromSelected<Equipment   >();
template void MainWindow::updateRecipeFromSelected<Mash        >();
template void MainWindow::updateRecipeFromSelected<Boil        >();
template void MainWindow::updateRecipeFromSelected<Fermentation>();
template void MainWindow::updateRecipeFromSelected<Water       >();

void MainWindow::updateRecipeStyle       () { this->updateRecipeFromSelected<Style       >(); return; }
void MainWindow::updateRecipeEquipment   () { this->updateRecipeFromSelected<Equipment   >(); return; }
void MainWindow::updateRecipeMash        () { this->updateRecipeFromSelected<Mash        >(); return; }
void MainWindow::updateRecipeBoil        () { this->updateRecipeFromSelected<Boil        >(); return; }
void MainWindow::updateRecipeFermentation() { this->updateRecipeFromSelected<Fermentation>(); return; }

void MainWindow::updateStyleInUi() {
   if (this->pimpl->m_recipeObs) {
      auto style = this->pimpl->m_recipeObs->style();
      this->styleComboBox->setItem(style);
      this->displayRangesEtcForCurrentRecipeStyle();
   }
   return;
}

void MainWindow::updateEquipmentInUi() {
   if (this->pimpl->m_recipeObs) {
      auto equipment = this->pimpl->m_recipeObs->equipment();
      this->equipmentComboBox->setItem(equipment);
   }
   return;
}

void MainWindow::updateMashInUi() {
   if (this->pimpl->m_recipeObs) {
      this->mashComboBox->setItem(this->pimpl->m_recipeObs->mash());
   }
   this->pimpl->updateProcessStatus<Mash>();
   return;
}
void MainWindow::updateBoilInUi() {
   if (this->pimpl->m_recipeObs) {
      this->boilComboBox->setItem(this->pimpl->m_recipeObs->boil());
   }
   this->pimpl->updateProcessStatus<Boil>();
   return;
}
void MainWindow::updateFermentationInUi() {
   if (this->pimpl->m_recipeObs) {
      this->fermentationComboBox->setItem(this->pimpl->m_recipeObs->fermentation());
   }
   this->pimpl->updateProcessStatus<Fermentation>();
   return;
}

void MainWindow::droppedRecipeEquipment(Equipment * kitRaw) {
   // equip may be null.
   if (!kitRaw) {
      return;
   }

   // Same behaviour as choosing the equipment from the drop-down on the recipe tab
   this->setForRecipe(ObjectStoreWrapper::getSharedFromRaw(kitRaw));
   return;
}

// This isn't called when we think it is...!
void MainWindow::droppedRecipeStyle(Style * styleRaw) {
   if (!this->pimpl->m_recipeObs) {
      qDebug() << Q_FUNC_INFO;
      return;
   }
   // When the style is changed, we also need to update what is shown on the Style button
   qDebug() << Q_FUNC_INFO << "Do or redo";
   auto style = ObjectStoreWrapper::getSharedFromRaw(styleRaw);
   Undoable::doOrRedoUpdate(
      newRelationalUndoableUpdate(*this->pimpl->m_recipeObs,
                                  &Recipe::setStyle,
                                  this->pimpl->m_recipeObs->style(),
                                  style,
                                  &MainWindow::displayRangesEtcForCurrentRecipeStyle,
                                  tr("Change Recipe Style"))
   );

   return;
}

// Well, aint this a kick in the pants. Apparently I can't template a slot
void MainWindow::droppedRecipeFermentable(QList<Fermentable *> fermentables) {
   if (!this->pimpl->m_recipeObs) {
      return;
   }

   if (tabWidget_ingredients->currentWidget() != recipeFermentableTab) {
      tabWidget_ingredients->setCurrentWidget(recipeFermentableTab);
   }

   QList<std::shared_ptr<RecipeAdditionFermentable>> fermentableAdditions =
      RecipeAdditionFermentable::create(*this->pimpl->m_recipeObs, fermentables);

   Undoable::doOrRedoUpdate(
      newUndoableAddOrRemoveList(*this->pimpl->m_recipeObs,
                                 &Recipe::addAddition<RecipeAdditionFermentable>,
                                 fermentableAdditions,
                                 &Recipe::removeAddition<RecipeAdditionFermentable>,
                                 tr("Drop fermentable(s) on a recipe"))
   );
   return;
}

void MainWindow::droppedRecipeHop(QList<Hop *> hops) {
   if (!this->pimpl->m_recipeObs) {
      return;
   }

   if (tabWidget_ingredients->currentWidget() != recipeHopTab) {
      tabWidget_ingredients->setCurrentWidget(recipeHopTab);
   }

   auto hopAdditions = RecipeAdditionHop::create(*this->pimpl->m_recipeObs, hops);

   Undoable::doOrRedoUpdate(
      newUndoableAddOrRemoveList(*this->pimpl->m_recipeObs,
                                 &Recipe::addAddition<RecipeAdditionHop>,
                                 hopAdditions,
                                 &Recipe::removeAddition<RecipeAdditionHop>,
                                 tr("Drop hop(s) on a recipe"))
   );
   return;
}

void MainWindow::droppedRecipeMisc(QList<Misc *> miscs) {
   if (!this->pimpl->m_recipeObs) {
      return;
   }

   if (tabWidget_ingredients->currentWidget() != recipeMiscTab) {
      tabWidget_ingredients->setCurrentWidget(recipeMiscTab);
   }

   auto miscAdditions = RecipeAdditionMisc::create(*this->pimpl->m_recipeObs, miscs);

   Undoable::doOrRedoUpdate(
      newUndoableAddOrRemoveList(*this->pimpl->m_recipeObs,
                                 &Recipe::addAddition<RecipeAdditionMisc>,
                                 miscAdditions,
                                 &Recipe::removeAddition<RecipeAdditionMisc>,
                                 tr("Drop misc(s) on a recipe"))
   );
   return;
}

void MainWindow::droppedRecipeYeast(QList<Yeast *> yeasts) {
   if (!this->pimpl->m_recipeObs) {
      return;
   }

   if (tabWidget_ingredients->currentWidget() != recipeYeastTab) {
      tabWidget_ingredients->setCurrentWidget(recipeYeastTab);
   }

   auto yeastAdditions = RecipeAdditionYeast::create(*this->pimpl->m_recipeObs, yeasts);

   Undoable::doOrRedoUpdate(
      newUndoableAddOrRemoveList(*this->pimpl->m_recipeObs,
                                 &Recipe::addAddition<RecipeAdditionYeast>,
                                 yeastAdditions,
                                 &Recipe::removeAddition<RecipeAdditionYeast>,
                                 tr("Drop yeast(s) on a recipe"))
   );
   return;
}

void MainWindow::updateRecipeBatchSize() {
   if (!this->pimpl->m_recipeObs) {
      return;
   }

   Recipe & recipe = *this->pimpl->m_recipeObs;
   double const newBatchSize_l = lineEdit_batchSize->getNonOptCanonicalQty();
   auto update = new SimpleUndoableUpdate(recipe, TYPE_INFO(Recipe, batchSize_l), newBatchSize_l,
                                          tr("Change Batch Size"));

   //
   // The pre-boil size (and hence the mash water) needs to move with the batch size -- see
   // Recipe::preBoilSizeForNewBatchSize_l.  As in setForRecipe<Equipment>, we make this a child of the batch size
   // update, so that the two are undone/redone together.
   //
   auto const preBoil = recipe.preBoilSizeForNewBatchSize_l(newBatchSize_l);
   if (preBoil.newPreBoilSize_l) {
      new SimpleUndoableUpdate(*recipe.boil(), TYPE_INFO(Boil, preBoilSize_l), *preBoil.newPreBoilSize_l,
                               tr("Change Pre-Boil Size"), update);
   }

   Undoable::doOrRedoUpdate(update);

   //
   // If the pre-boil size should have moved with the batch size but couldn't, the user needs to know, otherwise the
   // volumes (and the mash water) won't match the new batch size.  We show the message for longer than updateStatus
   // does, as there's a bit more to read.
   //
   using Blocker = Recipe::PreBoilSizeForNewBatchSize::Blocker;
   if (preBoil.blocker != Blocker::None && this->statusBar()) {
      this->statusBar()->showMessage(
         preBoil.blocker == Blocker::Locked ?
            tr("Pre-boil size not changed to match the new batch size, because the boil is locked.  You can change "
               "it on the Boil tab.") :
            tr("Pre-boil size not changed to match the new batch size, because the boil is shared with other "
               "recipes.  You can change it on the Boil tab."),
         10000
      );
   }
   return;
}

void MainWindow::updateRecipeFgCalcUsesMash(bool const checked) {
   if (!this->pimpl->m_recipeObs) {
      return;
   }

   Undoable::doOrRedoUpdate(*this->pimpl->m_recipeObs,
                        TYPE_INFO(Recipe, fgCalcUsesMash),
                        checked,
                        tr("Change Use Mash Profile in FG Calculation"));
   return;
}

void MainWindow::updateRecipeBrewhouseEfficiency() {
   qDebug() << Q_FUNC_INFO << lineEdit_brewhouseEfficiency->getNonOptValue<double>();
   if (!this->pimpl->m_recipeObs) {
      return;
   }

   Undoable::doOrRedoUpdate(*this->pimpl->m_recipeObs,
                        TYPE_INFO(Recipe, brewhouseEfficiency_pct),
                        lineEdit_brewhouseEfficiency->getNonOptValue<double>(),
                        tr("Change Brewhouse Efficiency"));
   return;
}

void MainWindow::updateRecipeTopUpPreFermentation() {
   if (!this->pimpl->m_recipeObs) {
      return;
   }
   Undoable::doOrRedoUpdate(*this->pimpl->m_recipeObs,
                            TYPE_INFO(Recipe, topUpPreFermentation_l),
                            lineEdit_topUpPreFermentation->getOptCanonicalQty(),
                            tr("Change Pre-Fermentation Top-Up"));
   return;
}

void MainWindow::updateRecipeTopUpPreBoil() {
   if (!this->pimpl->m_recipeObs) {
      return;
   }
   Undoable::doOrRedoUpdate(*this->pimpl->m_recipeObs,
                            TYPE_INFO(Recipe, topUpPreBoil_l),
                            lineEdit_topUpPreBoil->getOptCanonicalQty(),
                            tr("Change Pre-Boil Top-Up"));
   return;
}

template<class NE>
void MainWindow::addIngredientToRecipe(NE & ne) {
   if (!this->pimpl->m_recipeObs) {
      return;
   }
   auto neAddition = std::make_shared<typename NE::RecipeAdditionClass>(*this->pimpl->m_recipeObs, ne);

   //
   // The newly-constructed RecipeAdditionXxx object will, via the IngredientAmount constructor, have its type of
   // measurement set by IngredientClass::defaultMeasure.  So, eg, for Misc, this will be
   // Measurement::PhysicalQuantity::Mass.  However, if the user has any stock purchases of this ingredient, we can look
   // at those to take a better guess at the measurement type.  Eg, if we see that a purchase of Lactic Acid was
   // measured by volume, then we can set that as the measurement type in preference to mass.
   //
   std::optional<Measurement::PhysicalQuantity> const physicalQuantity = NE::StockPurchaseClass::getBestMeasure(ne);
   if (physicalQuantity) {
      neAddition->setMeasure(*physicalQuantity);
   }

   this->pimpl->doRecipeAddition(neAddition);
   return;
}
//
// Instantiate the above template function for the types that are going to use it
// (This is all just a trick to allow the template definition to be here in the .cpp file and not in the header.)
//
template void MainWindow::addIngredientToRecipe(Fermentable & ne);
template void MainWindow::addIngredientToRecipe(Hop         & ne);
template void MainWindow::addIngredientToRecipe(Misc        & ne);
template void MainWindow::addIngredientToRecipe(Yeast       & ne);

void MainWindow::removeSelectedFermentableAddition() { this->pimpl->m_fermentableAdditionsVeriTable.removeSelected(); return; }
void MainWindow::removeSelectedHopAddition        () { this->pimpl->        m_hopAdditionsVeriTable.removeSelected(); return; }
void MainWindow::removeSelectedMiscAddition       () { this->pimpl->       m_miscAdditionsVeriTable.removeSelected(); return; }
void MainWindow::removeSelectedYeastAddition      () { this->pimpl->      m_yeastAdditionsVeriTable.removeSelected(); return; }

//
// There is no general case for MainWindow::getEditor(), only specialisations.
//
template<>   Equipment::EditorClass & MainWindow::getEditor<  Equipment>() const { return *this->pimpl->  m_equipmentEditor; }
template<> Fermentable::EditorClass & MainWindow::getEditor<Fermentable>() const { return *this->pimpl->m_fermentableEditor; }
template<>         Hop::EditorClass & MainWindow::getEditor<        Hop>() const { return *this->pimpl->        m_hopEditor; }
template<>        Misc::EditorClass & MainWindow::getEditor<       Misc>() const { return *this->pimpl->       m_miscEditor; }
template<>       Style::EditorClass & MainWindow::getEditor<      Style>() const { return *this->pimpl->      m_styleEditor; }
template<>       Yeast::EditorClass & MainWindow::getEditor<      Yeast>() const { return *this->pimpl->      m_yeastEditor; }

template<>             Mash::EditorClass & MainWindow::getEditor<            Mash>() const { return *this->pimpl->            m_mashEditor; }
template<>             Boil::EditorClass & MainWindow::getEditor<            Boil>() const { return *this->pimpl->            m_boilEditor; }
template<>     Fermentation::EditorClass & MainWindow::getEditor<    Fermentation>() const { return *this->pimpl->    m_fermentationEditor; }
template<>         MashStep::EditorClass & MainWindow::getEditor<        MashStep>() const { return *this->pimpl->        m_mashStepEditor; }
template<>         BoilStep::EditorClass & MainWindow::getEditor<        BoilStep>() const { return *this->pimpl->        m_boilStepEditor; }
template<> FermentationStep::EditorClass & MainWindow::getEditor<FermentationStep>() const { return *this->pimpl->m_fermentationStepEditor; }

//
// There is no general case for MainWindow::getCatalog(), only specialisations.
//
template<>   Equipment::CatalogClass & MainWindow::getCatalog<  Equipment>() const { return *this->pimpl->  m_equipmentCatalog; }
template<> Fermentable::CatalogClass & MainWindow::getCatalog<Fermentable>() const { return *this->pimpl->m_fermentableCatalog; }
template<>         Hop::CatalogClass & MainWindow::getCatalog<        Hop>() const { return *this->pimpl->        m_hopCatalog; }
template<>        Misc::CatalogClass & MainWindow::getCatalog<       Misc>() const { return *this->pimpl->       m_miscCatalog; }
template<>       Style::CatalogClass & MainWindow::getCatalog<      Style>() const { return *this->pimpl->      m_styleCatalog; }
template<>       Water::CatalogClass & MainWindow::getCatalog<      Water>() const { return *this->pimpl->      m_waterCatalog; }
template<>       Yeast::CatalogClass & MainWindow::getCatalog<      Yeast>() const { return *this->pimpl->      m_yeastCatalog; }

//
// There is no general case for MainWindow::getWindow(), only specialisations.
//
template<> StockWindow & MainWindow::getWindow<StockWindow>() const { return *this->pimpl->m_stockWindow; }


namespace {
   /**
    * \brief Get everything of a given type that has not been deleted, for \c MainWindow::exportEverything
    */
   template<class NE>
   QList<NE const *> allNotDeleted() {
      QList<NE const *> result;
      for (auto const & item : ObjectStoreWrapper::getAll<NE>()) {
         if (!item->deleted()) {
            result.append(item.get());
         }
      }
      return result;
   }
}

void MainWindow::exportCurrentRecipe() {
   if (!this->pimpl->m_recipeObs) {
      // Normally the menu item is disabled in this case, but this is belt-and-braces
      return;
   }

   QList<Recipe const *> recipes;
   recipes.append(this->pimpl->m_recipeObs);

   // "/" means we keep the recipe's full folder path
   bool const exportResult = ImportExport::exportToFile(QString{"/"}, recipes);
   this->updateStatus(exportResult ? tr("Wrote recipe to file") : tr("Error writing recipe to file"));
   return;
}

void MainWindow::exportEverything() {
   QList<Recipe                   const *> const recipes                   = allNotDeleted<Recipe                  >();
   QList<Equipment                const *> const equipments                = allNotDeleted<Equipment               >();
   QList<Fermentable              const *> const fermentables              = allNotDeleted<Fermentable             >();
   QList<Hop                      const *> const hops                      = allNotDeleted<Hop                     >();
   QList<Misc                     const *> const miscs                     = allNotDeleted<Misc                    >();
   QList<Style                    const *> const styles                    = allNotDeleted<Style                   >();
   QList<Water                    const *> const waters                    = allNotDeleted<Water                   >();
   QList<Yeast                    const *> const yeasts                    = allNotDeleted<Yeast                   >();
   QList<Mash                     const *> const mashes                    = allNotDeleted<Mash                    >();
   QList<Boil                     const *> const boils                     = allNotDeleted<Boil                    >();
   QList<Fermentation             const *> const fermentations             = allNotDeleted<Fermentation            >();
   QList<StockPurchaseFermentable const *> const stockPurchaseFermentables = allNotDeleted<StockPurchaseFermentable>();
   QList<StockPurchaseHop         const *> const stockPurchaseHops         = allNotDeleted<StockPurchaseHop        >();
   QList<StockPurchaseMisc        const *> const stockPurchaseMiscs        = allNotDeleted<StockPurchaseMisc       >();
   QList<StockPurchaseYeast       const *> const stockPurchaseYeasts       = allNotDeleted<StockPurchaseYeast      >();

   ImportExport::Lists const exportLists{
      .recipes                   = &recipes                  ,
      .equipments                = &equipments               ,
      .fermentables              = &fermentables             ,
      .hops                      = &hops                     ,
      .miscs                     = &miscs                    ,
      .styles                    = &styles                   ,
      .waters                    = &waters                   ,
      .yeasts                    = &yeasts                   ,
      .mashes                    = &mashes                   ,
      .boils                     = &boils                    ,
      .fermentations             = &fermentations            ,
      .stockPurchaseFermentables = &stockPurchaseFermentables,
      .stockPurchaseHops         = &stockPurchaseHops        ,
      .stockPurchaseMiscs        = &stockPurchaseMiscs       ,
      .stockPurchaseYeasts       = &stockPurchaseYeasts      ,
   };
   if (!exportLists.hasNonStockItems() && !exportLists.hasStockPurchases()) {
      QMessageBox msgBox{QMessageBox::Information, tr("Nothing to export"), tr("There is nothing to export")};
      msgBox.exec();
      return;
   }

   // "/" means we keep the full folder path of everything we export
   bool const exportResult = ImportExport::exportToFile(QString{"/"}, exportLists);
   this->updateStatus(exportResult ? tr("Wrote everything to file") : tr("Error writing to file"));
   return;
}

Recipe* MainWindow::currentRecipe() {
   return this->pimpl->m_recipeObs;
}

void MainWindow::setUndoRedoEnable() {
   QUndoStack & undoStack { Undoable::getStack() };
   this->actionUndo->setEnabled(undoStack.canUndo());
   this->actionRedo->setEnabled(undoStack.canRedo());

   this->actionUndo->setText(QString(tr("Undo %1").arg(undoStack.undoText())));
   this->actionRedo->setText(QString(tr("Redo %1").arg(undoStack.redoText())));

   return;
}

// For undo/redo, we use Qt's Undo framework
void MainWindow::editUndo() {
   QUndoStack & undoStack { Undoable::getStack() };
   if (!undoStack.canUndo()) {
      qDebug() << "Undo called but nothing to undo";
   } else {
      undoStack.undo();
   }

   this->setUndoRedoEnable();
   return;
}

void MainWindow::editRedo() {
   QUndoStack & undoStack { Undoable::getStack() };
   if (!undoStack.canRedo()) {
      qDebug() << "Redo called but nothing to redo";
   } else {
      undoStack.redo();
   }

   this->setUndoRedoEnable();
   return;
}

template<> void MainWindow::remove(std::shared_ptr<RecipeAdditionHop        > item) { this->pimpl->        m_hopAdditionsVeriTable.remove(item); return; }
template<> void MainWindow::remove(std::shared_ptr<RecipeAdditionFermentable> item) { this->pimpl->m_fermentableAdditionsVeriTable.remove(item); return; }
template<> void MainWindow::remove(std::shared_ptr<RecipeAdditionMisc       > item) { this->pimpl->       m_miscAdditionsVeriTable.remove(item); return; }
template<> void MainWindow::remove(std::shared_ptr<RecipeAdditionYeast      > item) { this->pimpl->      m_yeastAdditionsVeriTable.remove(item); return; }

void MainWindow::editFermentableOfSelectedFermentableAddition() { this->pimpl->m_fermentableAdditionsVeriTable.editSelected(); return; }
void MainWindow::editMiscOfSelectedMiscAddition              () { this->pimpl->       m_miscAdditionsVeriTable.editSelected(); return; }
void MainWindow::editHopOfSelectedHopAddition                () { this->pimpl->        m_hopAdditionsVeriTable.editSelected(); return; }
void MainWindow::editYeastOfSelectedYeastAddition            () { this->pimpl->      m_yeastAdditionsVeriTable.editSelected(); return; }

std::shared_ptr<Recipe>  MainWindow::newRecipe() {
   std::optional<NewRecipeChoices> const choices = NewRecipeDialog::ask(this);
   if (!choices) {
      return nullptr;
   }
   return this->createRecipe(*choices);
}

std::shared_ptr<Recipe> MainWindow::createRecipe(QString const & name) {
   return this->createRecipe(NewRecipeChoices{.name = name});
}

std::shared_ptr<Recipe> MainWindow::createRecipe(NewRecipeChoices const & choices) {
   QString const & name = choices.name;
   std::shared_ptr<Recipe> newRec = std::make_shared<Recipe>(name);

   // bad things happened -- let somebody know
   if (!newRec) {
      QMessageBox::warning(this,
                           tr("Error creating recipe"),
                           tr("An error was returned while creating %1").arg(name));
      return nullptr;
   }
   ObjectStoreWrapper::insert(newRec);

   //
   // .:TODO:. For the moment, we still assume that every Recipe has a Boil and a Fermentation, so the user can choose
   // an existing one or have us create a new one, but not have none.
   //
   // If we create the boil, we also set its sizes etc below.  If the user chose an existing one, we leave it alone, as
   // other recipes might be using it.
   //
   std::shared_ptr<Boil> newBoil = nullptr;
   if (choices.boil) {
      newRec->setBoil(choices.boil);
   } else {
      newBoil = std::make_shared<Boil>(tr("Automatically-created Boil for %1").arg(name));
      // NB: Recipe::setBoil will ensure Boil is stored in the database
      newRec->setBoil(newBoil);
      // Since we're auto-creating a Boil, it might as well start out with the "standard" profile
      newBoil->ensureStandardProfile();
   }

   if (choices.fermentation) {
      newRec->setFermentation(choices.fermentation);
   } else {
      std::shared_ptr<Fermentation> newFermentation =
         std::make_shared<Fermentation>(tr("Automatically-created Fermentation for %1").arg(name));
      // NB: Recipe::setFermentation will ensure Fermentation is stored in the database
      newRec->setFermentation(newFermentation);
      //
      // As with the Boil, we give the new Fermentation a minimal profile -- in this case a single primary fermentation
      // step -- which the user can then edit.  This is the same thing the database migration does for older Recipes
      // ("we assume everything has a primary fermentation").  Apart from anything else, a Fermentation must have at
      // least one step in dotBeer (and BeerJSON), so a new Recipe would otherwise not be exportable until the user had
      // added one.
      //
      newFermentation->add(std::make_shared<FermentationStep>(tr("Primary fermentation for %1").arg(name)));
   }

   //
   // If the user chose an existing mash, use it.  (If they asked for a new mash, we create it at the end, once this is
   // the current recipe -- see below.)
   //
   if (!choices.createMash && choices.mash) {
      std::shared_ptr<Mash> mash = choices.mash;
      //
      // As in setForRecipe<Mash>, a mash that adjusts automatically to the recipe that uses it (see Mash::autoAdjust)
      // can't be shared with another recipe.  Here, we don't ask, because the user has just chosen the mash for a new
      // recipe, so there is nothing else sensible to do other than use a copy.
      //
      if (mash->keptInSync() && !RecipeUtils::recipesUsing(*mash).isEmpty()) {
         std::shared_ptr<Mash> copy = ObjectStoreWrapper::insertCopyOf(*mash);
         copy->setName(Mash::tr("%1 (copy for %2)").arg(mash->name(), name));
         mash = copy;
      }
      newRec->setMash(mash);
   }

   // Set the following stuff so everything appears nice
   // and the calculations don't divide by zero... things like that.
   newRec ->setBatchSize_l   (PersistentSettings::value_ck(PersistentSettings::Names::defaultBatchSize_l   , Recipe::default_batchSize_l).toDouble());
   newRec ->setBrewhouseEfficiency_pct(PersistentSettings::value_ck(PersistentSettings::Names::defaultBrewhouseEfficiency_pct, Recipe::default_brewhouseEfficiency_pct).toDouble());
   if (newBoil) {
      newBoil->setPreBoilSize_l (PersistentSettings::value_ck(PersistentSettings::Names::defaultPreBoilSize_l , Boil::default_preBoilSize_l).toDouble());
      newBoil->setBoilTime_mins (PersistentSettings::value_ck(PersistentSettings::Names::defaultBoilTime_mins , Boil::default_boilTime_mins).toDouble());
   }

   // We need a valid key, so insert the recipe before we add equipment
   if (QVariant const defEquipKey = PersistentSettings::value_ck(PersistentSettings::Names::defaultEquipmentKey, -1);
       defEquipKey != -1) {
      // I really want to do this before we've written the object to the
      // database
      if (auto const equipment = ObjectStoreWrapper::getById<Equipment>(defEquipKey.toInt())) {
         newRec->setBatchSize_l( equipment->fvBatchSize_l() );
         if (newBoil) {
            newBoil->setPreBoilSize_l( equipment->defaultPreBoilSize_l(newBoil->boilTime_mins()) );
         }
         newRec->setEquipment(equipment);
      }
   }

   this->setTreeSelection(treeView_recipe->findElement(newRec.get()));
   this->setRecipe(newRec.get());

   //
   // Now that the new recipe is the current one, if the user asked for a new mash, we open the mash editor in the same
   // way as if they had clicked "Edit mash" on a recipe without a mash.  This means the user can add steps to the new
   // mash straight away, and that it only gets added to the recipe if they click Save.
   //
   if (choices.createMash) {
      this->editRecipeMash();
   }

   return newRec;
}

std::shared_ptr<Recipe> MainWindow::newRecipeInFolder(Folder<Recipe> const * folder) {
   auto newRec = this->newRecipe();
   // newRec will be null if the user cancelled the new recipe dialog
   if (newRec) {
      newRec->setContainedInFolder(folder);
   }
   return newRec;
}

void MainWindow::setTreeSelection(QModelIndex index) {
   qDebug() << Q_FUNC_INFO;

   if (!index.isValid()) {
      qDebug() << Q_FUNC_INFO << "Index invalid";
      return;
   }

   // We are only ever called with an index from the recipe tree, which is not necessarily the tree that's being shown
   this->treeView_recipe->setSelected(index);

   return;
}

void MainWindow::brewItHelper() {
   auto brewLog = this->pimpl->createBrewLog();
   if (brewLog) {
      this->pimpl->reduceInventory(*brewLog);
   }
   return;
}

void MainWindow::brewAgainHelper() {
   auto brewLog = this->pimpl->copySelectedBrewLog();
   if (brewLog) {
      this->pimpl->reduceInventory(*brewLog);
   }
   return;
}

void MainWindow::backup() {
   // NB: QDir does all the necessary magic of translating '/' to whatever current platform's directory separator is
   QString defaultBackupFileName = QDir::currentPath() + "/" + Database::getDefaultBackupFileName();
   QString backupFileName = QFileDialog::getSaveFileName(this, tr("Backup Database"), defaultBackupFileName);
   qDebug() << QString("Database backup filename \"%1\"").arg(backupFileName);

   // If the filename returned from the dialog is empty, it means the user clicked cancel, so we should stop trying to do the backup
   if (!backupFileName.isEmpty())
   {
      bool success = Database::instance().backupToFile(backupFileName);

      if( ! success )
         QMessageBox::warning( this, tr("Oops!"), tr("Could not copy the files for some reason."));
   }
}

void MainWindow::restoreFromBackup() {
   if (QMessageBox::question(
          this,
          tr("A Warning"),
          tr("This will obliterate your current set of recipes and ingredients. Do you want to continue?"),
          QMessageBox::Yes, QMessageBox::No
       ) == QMessageBox::No) {
      return;
   }

   QString restoreDbFile = QFileDialog::getOpenFileName(this, tr("Choose File"), "", tr("SQLite (*.sqlite)"));
   bool success = Database::instance().restoreFromFile(restoreDbFile);

   if (!success) {
      QMessageBox::warning( this, tr("Oops!"), tr("Operation failed.  See log file for more details.") );
   } else {
      QMessageBox::information(this, tr("Restart"), tr("Please restart %1.").arg(CONFIG_APPLICATION_NAME_UC));
      //TODO: do this without requiring restarting :)
   }
   return;
}

// Imports all the recipes, hops, equipment or whatever from a DotBeer, BeerXML or BeerJSON file into the database.
void MainWindow::importFiles() {
   ImportExport::importFromFiles("");
   return;
}

void MainWindow::editRecipeEquipment() {
   if (this->pimpl->m_recipeObs && ! this->pimpl->m_recipeObs->equipment()) {
      QMessageBox::warning(this, tr("No equipment"), tr("You must select or define an equipment profile first."));
   } else {
      this->pimpl->m_equipmentEditor->setEditItem(this->pimpl->m_recipeObs->equipment());
      this->pimpl->m_equipmentEditor->show();
   }
   return;
}

void MainWindow::editRecipeStyle() {
   if ( this->pimpl->m_recipeObs && ! this->pimpl->m_recipeObs->style() ) {
      QMessageBox::warning( this, tr("No style"), tr("You must select a style first."));
   } else {
      this->pimpl->m_styleEditor->setEditItem(this->pimpl->m_recipeObs->style());
      this->pimpl->m_styleEditor->show();
   }
   return;
}

void MainWindow::editRecipeMash() {
   // If the recipe doesn't have a mash, this will create one for the user to edit
   this->pimpl->m_mashEditor->doEditForRecipe(this->pimpl->m_recipeObs);
   return;
}

void MainWindow::editRecipeBoil() {
   // If the recipe doesn't have a boil, this will create one for the user to edit
   this->pimpl->m_boilEditor->doEditForRecipe(this->pimpl->m_recipeObs);
   return;
}

void MainWindow::editRecipeFermentation() {
   // If the recipe doesn't have a fermentation, this will create one for the user to edit
   this->pimpl->m_fermentationEditor->doEditForRecipe(this->pimpl->m_recipeObs);
   return;
}

void MainWindow::closeEvent(QCloseEvent* /*event*/) {
   //
   // If the user quits with the mash, boil or fermentation editor still open, treat it as Cancel.  In particular, if the
   // editor is showing a new item that it created for the current recipe (see EditorBase::doEditForRecipe), and the
   // user has not saved it, this means it gets deleted rather than being left in the database, unused by any recipe.
   //
   if (this->pimpl->m_mashEditor        ->isVisible()) { this->pimpl->m_mashEditor        ->clearAndClose(); }
   if (this->pimpl->m_boilEditor        ->isVisible()) { this->pimpl->m_boilEditor        ->clearAndClose(); }
   if (this->pimpl->m_fermentationEditor->isVisible()) { this->pimpl->m_fermentationEditor->clearAndClose(); }

   Application::saveSystemOptions();
   PersistentSettings::insert_ck(PersistentSettings::Names::geometry, saveGeometry());
   PersistentSettings::insert_ck(PersistentSettings::Names::windowState, saveState());
   if (this->pimpl->m_recipeObs) {
      PersistentSettings::insert_ck(PersistentSettings::Names::recipeKey, this->pimpl->m_recipeObs->key());
   }

   // UI save state
   PersistentSettings::saveUiState(PersistentSettings::Names::splitter_vertical_State         , *this->splitter_vertical             );
   PersistentSettings::saveUiState(PersistentSettings::Names::splitter_horizontal_State       , *this->splitter_horizontal           );
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_recipe_headerState     , *this->treeView_recipe     ->header());
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_style_headerState      , *this->treeView_style      ->header());
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_equipment_headerState  , *this->treeView_equipment  ->header());
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_fermentable_headerState, *this->treeView_fermentable->header());
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_hop_headerState        , *this->treeView_hop        ->header());
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_misc_headerState       , *this->treeView_misc       ->header());
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_yeast_headerState      , *this->treeView_yeast      ->header());
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_mash_headerState       , *this->treeView_mash       ->header());
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_boil_headerState       , *this->treeView_boil       ->header());
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_fermentation_headerState, *this->treeView_fermentation->header());
   PersistentSettings::saveUiState(PersistentSettings::Names::treeView_water_headerState      , *this->treeView_water      ->header());

   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_boilCatalog           , *this->pimpl->m_boilCatalog           );
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_equipmentCatalog      , *this->pimpl->m_equipmentCatalog      );
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_fermentableCatalog    , *this->pimpl->m_fermentableCatalog    );
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_fermentationCatalog   , *this->pimpl->m_fermentationCatalog   );
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_hopCatalog            , *this->pimpl->m_hopCatalog            );
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_mashCatalog           , *this->pimpl->m_mashCatalog           );
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_miscCatalog           , *this->pimpl->m_miscCatalog           );
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_styleCatalog          , *this->pimpl->m_styleCatalog          );
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_waterCatalog          , *this->pimpl->m_waterCatalog          );
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_yeastCatalog          , *this->pimpl->m_yeastCatalog          );

   this->pimpl->m_boilCatalog           ->saveUiState(PersistentSettings::Names::uiState_boilCatalog           );
   this->pimpl->m_equipmentCatalog      ->saveUiState(PersistentSettings::Names::uiState_equipmentCatalog      );
   this->pimpl->m_fermentableCatalog    ->saveUiState(PersistentSettings::Names::uiState_fermentableCatalog    );
   this->pimpl->m_fermentationCatalog   ->saveUiState(PersistentSettings::Names::uiState_fermentationCatalog   );
   this->pimpl->m_hopCatalog            ->saveUiState(PersistentSettings::Names::uiState_hopCatalog            );
   this->pimpl->m_mashCatalog           ->saveUiState(PersistentSettings::Names::uiState_mashCatalog           );
   this->pimpl->m_miscCatalog           ->saveUiState(PersistentSettings::Names::uiState_miscCatalog           );
   this->pimpl->m_styleCatalog          ->saveUiState(PersistentSettings::Names::uiState_styleCatalog          );
   this->pimpl->m_waterCatalog          ->saveUiState(PersistentSettings::Names::uiState_waterCatalog          );
   this->pimpl->m_yeastCatalog          ->saveUiState(PersistentSettings::Names::uiState_yeastCatalog          );

   this->        mashStepsWidget->saveUiState(PersistentSettings::Names::        mashStepTableWidget_headerState, PersistentSettings::Sections::MainWindow);
   this->        boilStepsWidget->saveUiState(PersistentSettings::Names::        boilStepTableWidget_headerState, PersistentSettings::Sections::MainWindow);
   this->fermentationStepsWidget->saveUiState(PersistentSettings::Names::fermentationStepTableWidget_headerState, PersistentSettings::Sections::MainWindow);

   this->pimpl->m_fermentableAdditionsVeriTable.m_tableModel->saveUiState(PersistentSettings::Names::fermentableAdditionTable_headerState, PersistentSettings::Sections::MainWindow);
   this->pimpl->        m_hopAdditionsVeriTable.m_tableModel->saveUiState(PersistentSettings::Names::        hopAdditionTable_headerState, PersistentSettings::Sections::MainWindow);
   this->pimpl->       m_miscAdditionsVeriTable.m_tableModel->saveUiState(PersistentSettings::Names::       miscAdditionTable_headerState, PersistentSettings::Sections::MainWindow);
   this->pimpl->      m_yeastAdditionsVeriTable.m_tableModel->saveUiState(PersistentSettings::Names::      yeastAdditionTable_headerState, PersistentSettings::Sections::MainWindow);

   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_optionsDialog, *this->pimpl->m_optionDialog);
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_stockWindow  , *this->pimpl->m_stockWindow);
   PersistentSettings::saveGeometry(PersistentSettings::Names::geometry_brewReadyBeersWindow, *this->pimpl->m_brewReadyBeersWindow);
   // The Brew-Ready Beers window has no parent (see comment in BrewReadyBeersWindow.h) so won't close automatically
   this->pimpl->m_brewReadyBeersWindow->close();
   this->pimpl->m_stockWindow->saveUiState();

   // After unloading the database, can't make any more queries to it, so first
   // make the main window disappear so that redraw events won't inadvertently
   // cause any more queries.
   setVisible(false);
   return;
}

TreeView * MainWindow::getActiveTreeView() const {
   TreeView * activeTreeView = qobject_cast<TreeView *>(this->tabWidget_Trees->currentWidget()->focusWidget());
   return activeTreeView;
}

void MainWindow::copySelected() const {
   if (TreeView * activeTreeView = this->getActiveTreeView()) {
      activeTreeView->copySelected();
   }
   return;
}

void MainWindow::exportSelected() const {
   //
   // We just do the same as "Export" on the active tree's context menu, which knows how to handle folders, secondary
   // items (eg brew logs) etc.
   //
   TreeView const * activeTreeView = this->getActiveTreeView();
   if (!activeTreeView || !activeTreeView->selectionModel()->hasSelection()) {
      // Normally the menu item is disabled in this case, but this is belt-and-braces
      qDebug() << Q_FUNC_INFO << "Nothing selected, so nothing to export";
      QMessageBox msgBox{QMessageBox::Information,
                         tr("Nothing to export"),
                         tr("Select one or more items in one of the trees on the left to export them")};
      msgBox.exec();
      return;
   }
   activeTreeView->exportSelected();
   return;
}

void MainWindow::redisplayLabel() {
   // There is a lot of magic going on in the showChanges(). I can either
   // duplicate that magic or I can just call showChanges().
   this->showChanges();
   return;
}

void MainWindow::showPitchDialog() {
   // First, copy the current recipe og and volume.
   if (this->pimpl->m_recipeObs) {
      this->pimpl->m_pitchDialog->setWortVolume_l( this->pimpl->m_recipeObs->finalVolume_l() );
      this->pimpl->m_pitchDialog->setWortDensity( this->pimpl->m_recipeObs->og() );
      // Pitch rate is about the yeast for fermentation, not any souring culture pitched in the mash or kettle
      auto const yeastAdditions = this->pimpl->m_recipeObs->fermentingYeastAdditions();
      this->pimpl->m_pitchDialog->setRecipeYeast(yeastAdditions.isEmpty() ? nullptr : yeastAdditions.first().get(),
                                                 yeastAdditions.size());
   } else {
      this->pimpl->m_pitchDialog->setRecipeYeast(nullptr, 0);
   }
   this->pimpl->m_pitchDialog->calculate();

   this->pimpl->m_pitchDialog->show();
   return;
}

void MainWindow::openManual() {
   //
   // The PDF manual is generated and installed by the Meson build if Asciidoctor PDF is available -- see meson.build.
   // We look first for one in the current language (eg manual-fr.pdf or manual-pt-BR.pdf), then fall back to English,
   // then to the online manual.  Portuguese (Portugal) uses the Brazilian Portuguese manual until a Portugal edition
   // exists.
   //
   QString const manualDir{Application::getResourceDir().canonicalPath() + "/manual/"};
   QStringList fileNames;
   QString language = Localization::getCurrentLanguage();
   if (language == "pt-PT") {
      language = "pt-BR";
   }
   if (!language.isEmpty() && language != "en") {
      fileNames << QString{"manual-%1.pdf"}.arg(language);
   }
   fileNames << "manual-en.pdf";

   for (QString const & fileName : fileNames) {
      QString const localManual{manualDir + fileName};
      if (!QFileInfo::exists(localManual)) {
         qDebug() << Q_FUNC_INFO << "No manual at" << localManual;
         continue;
      }
      qDebug() << Q_FUNC_INFO << "Opening" << localManual;
      if (QDesktopServices::openUrl(QUrl::fromLocalFile(localManual))) {
         return;
      }
      // If we found a PDF but couldn't open it, there's probably no PDF viewer, so no point trying another PDF
      qWarning() << Q_FUNC_INFO << "Unable to open" << localManual << "- trying online manual instead";
      break;
   }

   this->openOnlineManual();
   return;
}

void MainWindow::openOnlineManual() {
   //
   // The English manual is at the top level of the site, and translations are in subdirectories -- see
   // .github/workflows/manual.yml.  If you add a translation there, add its language code here.  Portuguese (Portugal)
   // currently opens the Brazilian Portuguese manual; when a Portugal edition is published, open that instead.
   //
   static QStringList const onlineTranslations{"fr", "pt-BR"};
   QString url{CONFIG_MANUAL_URL};
   QString language = Localization::getCurrentLanguage();
   if (language == "pt-PT") {
      language = "pt-BR";
   }
   if (onlineTranslations.contains(language)) {
      url += language + "/";
   }
   QUrl const onlineManual{url};
   qDebug() << Q_FUNC_INFO << "Opening" << onlineManual;
   if (!QDesktopServices::openUrl(onlineManual)) {
      QMessageBox::warning(
         this,
         tr("Unable to open manual"),
         tr("Could not open the user manual.  You can read it online at %1").arg(onlineManual.toString())
      );
   }
   return;
}

void MainWindow::changeBrewDate() {
   for (QModelIndexList const indexes = treeView_recipe->selectionModel()->selectedRows();
        QModelIndex selected : indexes) {
      auto brewLog = treeView_recipe->getItem<BrewLog>(selected);

      // No idea how this could happen, but I've seen stranger things
      if ( ! brewLog ) {
         continue;
      }

      // Pop the calendar, get the date.
      if (this->pimpl->m_btDatePopup->exec() == QDialog::Accepted) {
         QDate const newDate = this->pimpl->m_btDatePopup->selectedDate();
         Undoable::doOrRedoUpdate(*brewLog,
                                  TYPE_INFO(BrewLog, brewDate),
                                  newDate,
                                  tr("Change Brew Date"));
      }
   }
   return;
}

void MainWindow::updateStatus(QString const status) {
   if (this->statusBar()) {
      this->statusBar()->showMessage(status, 3000);
   }
   return;
}

void MainWindow::versionedRecipe(Recipe * descendant) {
   QModelIndex ndx = treeView_recipe->findElement(descendant);
   this->setRecipe(descendant);
   this->treeView_recipe->setCurrentIndex(ndx);
   return;
}

void MainWindow::brewLogDeleted([[maybe_unused]] int brewLogId, std::shared_ptr<QObject> object) {
   //
   // This function receives the ObjectStore::signalObjectDeleted signal when a BrewLog is deleted
   //
   BrewLog * deletedBrewLog = std::static_pointer_cast<BrewLog>(object).get();
   qDebug() << Q_FUNC_INFO << "BrewLog" << *deletedBrewLog << "deleted on Recipe #" << deletedBrewLog->recipeId();

   //
   // We don't check whether the BrewLog belongs to the current Recipe, because, with versioning, BrewLogs belong to
   // the version of the Recipe that was brewed.  Eg, if the current Recipe is versioned while one of its BrewLogs is
   // open in a tab, that BrewLog will now belong to the current Recipe's ancestor.  If the BrewLog isn't open in a tab,
   // closeBrewLogTab does nothing.
   //
   this->pimpl->closeBrewLogTab(*deletedBrewLog);

   return;
}

void MainWindow::brewLogChanged(QMetaProperty prop, [[maybe_unused]] QVariant value) const {
   QObject const * sender = this->sender();
   QString const propName(prop.name());
   qDebug() << Q_FUNC_INFO << "sender:" << sender << "; propName:" << propName;

   // We only care about the two fields that can be shown in the tab: brew date and batch number (which is stored as
   // name).
   if (propName != PropertyNames::BrewLog::brewDate &&
       propName != PropertyNames::NamedEntity::name) {
      return;
   }

   if (auto const * brewLog = qobject_cast<BrewLog const *>(sender)) {
      //
      // We don't have to check here whether we actually have a tab open for this BrewLog as updateBrewLogTabText()
      // will do that for us.
      //
      this->pimpl->updateBrewLogTabText(*brewLog);
   }

   return;
}

void MainWindow::setBrewLogByIndex(QModelIndex const & index) {
   this->pimpl->setBrewLogByIndex(index);
   return;
}

void MainWindow::checkAgainstLatestRelease(QVersionNumber const latestRelease) {
   Application::checkAgainstLatestRelease(latestRelease);
   return;
}