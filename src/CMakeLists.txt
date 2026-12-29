#----------------------------------------------------------------------------------------------------------------------
# src/CMakeLists.txt is part of Brewtarget, and is copyright the following authors 2009-2026:
#   • Aidan Roberts <aidanr67@gmail.com>
#   • Daniel Moreno <danielm5@users.noreply.github.com>
#   • Mark de Wever <koraq@xs4all.nl>
#   • Mattias Måhl <mattias@kejsarsten.com>
#   • Matt Young<mfsy@yahoo.com>
#   • Maxime Lavigne <duguigne@gmail.com>
#   • Mik Firestone <mikfire@gmail.com>
#   • Philip Greggory Lee <rocketman768@gmail.com>
#   • Rodrigo F Andreoli <rodrigoandriollo@gmail.com>
#   • Ryan Hoobler <rhoob@yahoo.com>
#   • Théophane Martin <theophane.m@gmail.com>
#
# Brewtarget is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
# version.
#
# Brewtarget is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <http://www.gnu.org/licenses/>.
#----------------------------------------------------------------------------------------------------------------------
#
# See also ../CMakeLists.txt
#

#
# Variable that contains almost all the .cpp files in this project - specifically all the ones that are common between
# the actual application and the unit test executable.  Essentially this is everything except main.cpp and the contents
# of src/unitTests.
#
# You can recreate the body of this list by running the following from the bash prompt in the build directory:
#    find ../src -name '*.cpp' | LC_ALL=C sort | sed 's+^../src+    ${repoDir}/src+' | grep -v unitTests/ | grep -v main.cpp
#
# It is tempting to ask ourselves why we don't have CMake figure out this list itself.  Well, according to the
# documentation (https://cmake.org/cmake/help/latest/command/file.html#filesystem) "We do not recommend using GLOB to
# collect a list of source files from your source tree. If no CMakeLists.txt file changes when a source is added or
# removed then the generated build system cannot know when to ask CMake to regenerate."
#
set(filesToCompile_cpp
    ${repoDir}/src/AboutDialog.cpp
    ${repoDir}/src/Application.cpp
    ${repoDir}/src/BeerColorWidget.cpp
    ${repoDir}/src/BoilTimer.cpp
    ${repoDir}/src/BrewDayFormatter.cpp
    ${repoDir}/src/BrewDayScrollWidget.cpp
    ${repoDir}/src/BrewLogWidget.cpp
    ${repoDir}/src/BtColor.cpp
    ${repoDir}/src/BtDatePopup.cpp
    ${repoDir}/src/BtHorizontalTabs.cpp
    ${repoDir}/src/BtSplashScreen.cpp
    ${repoDir}/src/BtTabWidget.cpp
    ${repoDir}/src/BtTextEdit.cpp
    ${repoDir}/src/HelpDialog.cpp
    ${repoDir}/src/Html.cpp
    ${repoDir}/src/IbuGuSlider.cpp
    ${repoDir}/src/LatestReleaseFinder.cpp
    ${repoDir}/src/Localization.cpp
    ${repoDir}/src/Logging.cpp
    ${repoDir}/src/MainWindow.cpp
    ${repoDir}/src/MashAutoAdjuster.cpp
    ${repoDir}/src/NewRecipeDialog.cpp
    ${repoDir}/src/OptionDialog.cpp
    ${repoDir}/src/PrintAndPreviewDialog.cpp
    ${repoDir}/src/RadarChart.cpp
    ${repoDir}/src/RangedSlider.cpp
    ${repoDir}/src/RecipeFormatter.cpp
    ${repoDir}/src/ScreenshotTaker.cpp
    ${repoDir}/src/StockFormatter.cpp
    ${repoDir}/src/StockWindow.cpp
    ${repoDir}/src/StyleRangeWidget.cpp
    ${repoDir}/src/TimerListDialog.cpp
    ${repoDir}/src/TimerWidget.cpp
    ${repoDir}/src/WaterAutoAdjuster.cpp
    ${repoDir}/src/calculations/Algorithms.cpp
    ${repoDir}/src/calculations/ColorMethods.cpp
    ${repoDir}/src/calculations/IbuMethods.cpp
    ${repoDir}/src/calculations/MashFermentability.cpp
    ${repoDir}/src/calculations/Priming.cpp
    ${repoDir}/src/calculations/RefractometerMethods.cpp
    ${repoDir}/src/catalogs/BoilCatalog.cpp
    ${repoDir}/src/catalogs/EquipmentCatalog.cpp
    ${repoDir}/src/catalogs/FermentableCatalog.cpp
    ${repoDir}/src/catalogs/FermentationCatalog.cpp
    ${repoDir}/src/catalogs/HopCatalog.cpp
    ${repoDir}/src/catalogs/MashCatalog.cpp
    ${repoDir}/src/catalogs/MiscCatalog.cpp
    ${repoDir}/src/catalogs/StyleCatalog.cpp
    ${repoDir}/src/catalogs/WaterCatalog.cpp
    ${repoDir}/src/catalogs/YeastCatalog.cpp
    ${repoDir}/src/config/PersistentSettings.cpp
    ${repoDir}/src/config/PersistentSettingsMigrator.cpp
    ${repoDir}/src/database/BtSqlQuery.cpp
    ${repoDir}/src/database/Database.cpp
    ${repoDir}/src/database/DatabaseSchemaHelper.cpp
    ${repoDir}/src/database/DbTransaction.cpp
    ${repoDir}/src/database/DefaultContentLoader.cpp
    ${repoDir}/src/database/ObjectStore.cpp
    ${repoDir}/src/database/ObjectStoreTyped.cpp
    ${repoDir}/src/editors/BoilEditor.cpp
    ${repoDir}/src/editors/BoilStepEditor.cpp
    ${repoDir}/src/editors/EquipmentEditor.cpp
    ${repoDir}/src/editors/FermentableEditor.cpp
    ${repoDir}/src/editors/FermentationEditor.cpp
    ${repoDir}/src/editors/FermentationStepEditor.cpp
    ${repoDir}/src/editors/HopEditor.cpp
    ${repoDir}/src/editors/MashEditor.cpp
    ${repoDir}/src/editors/MashStepEditor.cpp
    ${repoDir}/src/editors/MiscEditor.cpp
    ${repoDir}/src/editors/StockPurchaseFermentableEditor.cpp
    ${repoDir}/src/editors/StockPurchaseHopEditor.cpp
    ${repoDir}/src/editors/StockPurchaseMiscEditor.cpp
    ${repoDir}/src/editors/StockPurchaseYeastEditor.cpp
    ${repoDir}/src/editors/StockUseIngredientEditor.cpp
    ${repoDir}/src/editors/StyleEditor.cpp
    ${repoDir}/src/editors/WaterEditor.cpp
    ${repoDir}/src/editors/YeastEditor.cpp
    ${repoDir}/src/measurement/Amount.cpp
    ${repoDir}/src/measurement/CurrencyAmount.cpp
    ${repoDir}/src/measurement/Measurement.cpp
    ${repoDir}/src/measurement/NonPhysicalQuantity.cpp
    ${repoDir}/src/measurement/PhysicalQuantity.cpp
    ${repoDir}/src/measurement/Qualitative.cpp
    ${repoDir}/src/measurement/QuantityFieldType.cpp
    ${repoDir}/src/measurement/SucroseConversion.cpp
    ${repoDir}/src/measurement/SystemOfMeasurement.cpp
    ${repoDir}/src/measurement/Unit.cpp
    ${repoDir}/src/measurement/UnitSystem.cpp
    ${repoDir}/src/model/Boil.cpp
    ${repoDir}/src/model/BoilStep.cpp
    ${repoDir}/src/model/BrewLog.cpp
    ${repoDir}/src/model/Equipment.cpp
    ${repoDir}/src/model/Fermentable.cpp
    ${repoDir}/src/model/Fermentation.cpp
    ${repoDir}/src/model/FermentationStep.cpp
    ${repoDir}/src/model/Folder.cpp
    ${repoDir}/src/model/Hop.cpp
    ${repoDir}/src/model/Ingredient.cpp
    ${repoDir}/src/model/IngredientRequirement.cpp
    ${repoDir}/src/model/Instruction.cpp
    ${repoDir}/src/model/Mash.cpp
    ${repoDir}/src/model/MashStep.cpp
    ${repoDir}/src/model/Misc.cpp
    ${repoDir}/src/model/NamedEntity.cpp
    ${repoDir}/src/model/NamedParameterBundle.cpp
    ${repoDir}/src/model/OutlineableNamedEntity.cpp
    ${repoDir}/src/model/OwnedByRecipe.cpp
    ${repoDir}/src/model/Recipe.cpp
    ${repoDir}/src/model/RecipeAddition.cpp
    ${repoDir}/src/model/RecipeAdditionFermentable.cpp
    ${repoDir}/src/model/RecipeAdditionHop.cpp
    ${repoDir}/src/model/RecipeAdditionMisc.cpp
    ${repoDir}/src/model/RecipeAdditionYeast.cpp
    ${repoDir}/src/model/RecipeUtils.cpp
    ${repoDir}/src/model/Step.cpp
    ${repoDir}/src/model/StepExtended.cpp
    ${repoDir}/src/model/StockPurchase.cpp
    ${repoDir}/src/model/StockPurchaseFermentable.cpp
    ${repoDir}/src/model/StockPurchaseHop.cpp
    ${repoDir}/src/model/StockPurchaseMisc.cpp
    ${repoDir}/src/model/StockPurchaseYeast.cpp
    ${repoDir}/src/model/StockUse.cpp
    ${repoDir}/src/model/StockUseIngredient.cpp
    ${repoDir}/src/model/Style.cpp
    ${repoDir}/src/model/Water.cpp
    ${repoDir}/src/model/Yeast.cpp
    ${repoDir}/src/qtModels/listModels/BoilListModel.cpp
    ${repoDir}/src/qtModels/listModels/EquipmentListModel.cpp
    ${repoDir}/src/qtModels/listModels/FermentableListModel.cpp
    ${repoDir}/src/qtModels/listModels/FermentationListModel.cpp
    ${repoDir}/src/qtModels/listModels/HopListModel.cpp
    ${repoDir}/src/qtModels/listModels/MashListModel.cpp
    ${repoDir}/src/qtModels/listModels/MashStepListModel.cpp
    ${repoDir}/src/qtModels/listModels/MiscListModel.cpp
    ${repoDir}/src/qtModels/listModels/RecipeAdditionFermentableListModel.cpp
    ${repoDir}/src/qtModels/listModels/RecipeAdditionHopListModel.cpp
    ${repoDir}/src/qtModels/listModels/RecipeAdditionMiscListModel.cpp
    ${repoDir}/src/qtModels/listModels/RecipeAdditionYeastListModel.cpp
    ${repoDir}/src/qtModels/listModels/RecipeListModel.cpp
    ${repoDir}/src/qtModels/listModels/StyleListModel.cpp
    ${repoDir}/src/qtModels/listModels/WaterListModel.cpp
    ${repoDir}/src/qtModels/listModels/YeastListModel.cpp
    ${repoDir}/src/qtModels/sortFilterProxyModels/NamedEntitySortFilterProxyModel.cpp
    ${repoDir}/src/qtModels/tableModels/BoilStepTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/BoilTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/BtTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/EquipmentTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/FermentableTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/FermentationStepTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/FermentationTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/HopTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/MashStepTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/MashTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/MiscTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/RecipeAdditionFermentableTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/RecipeAdditionHopTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/RecipeAdditionMiscTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/RecipeAdditionYeastTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/RecipeTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/StockCheckTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/StockUseFermentableTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/StockUseHopTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/StockUseMiscTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/StockUseYeastTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/StyleTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/WaterTableModel.cpp
    ${repoDir}/src/qtModels/tableModels/YeastTableModel.cpp
    ${repoDir}/src/serialization/ImportExport.cpp
    ${repoDir}/src/serialization/json/JsonCoding.cpp
    ${repoDir}/src/serialization/json/JsonMeasureableUnitsMapping.cpp
    ${repoDir}/src/serialization/json/JsonRecord.cpp
    ${repoDir}/src/serialization/json/JsonRecordDefinition.cpp
    ${repoDir}/src/serialization/json/JsonSchema.cpp
    ${repoDir}/src/serialization/json/JsonUtils.cpp
    ${repoDir}/src/serialization/json/JsonXPath.cpp
    ${repoDir}/src/serialization/json/beerJson/BeerJson.cpp
    ${repoDir}/src/serialization/json/dotBeer/DotBeer.cpp
    ${repoDir}/src/serialization/xml/BeerXml.cpp
    ${repoDir}/src/serialization/xml/BeerXmlPreprocessor.cpp
    ${repoDir}/src/serialization/xml/BeerXmlRepairer.cpp
    ${repoDir}/src/serialization/xml/XmlCoding.cpp
    ${repoDir}/src/serialization/xml/XmlDocument.cpp
    ${repoDir}/src/serialization/xml/XmlErrorHandler.cpp
    ${repoDir}/src/serialization/xml/XmlLibHelpers.cpp
    ${repoDir}/src/serialization/xml/XmlMashRecord.cpp
    ${repoDir}/src/serialization/xml/XmlRecipeRecord.cpp
    ${repoDir}/src/serialization/xml/XmlRecord.cpp
    ${repoDir}/src/serialization/xml/XmlRecordDefinition.cpp
    ${repoDir}/src/serialization/xml/XmlSchema.cpp
    ${repoDir}/src/serialization/xml/XmlSchemaOutline.cpp
    ${repoDir}/src/tools/AlcoholTool.cpp
    ${repoDir}/src/tools/AncestorDialog.cpp
    ${repoDir}/src/tools/HydrometerTool.cpp
    ${repoDir}/src/tools/OgCorrectionTool.cpp
    ${repoDir}/src/tools/PitchDialog.cpp
    ${repoDir}/src/tools/PrimingDialog.cpp
    ${repoDir}/src/tools/RefractoDialog.cpp
    ${repoDir}/src/tools/ScaleRecipeTool.cpp
    ${repoDir}/src/tools/StrikeWaterDialog.cpp
    ${repoDir}/src/tools/TimerMainDialog.cpp
    ${repoDir}/src/tools/UnitConversionTool.cpp
    ${repoDir}/src/trees/NamedEntityTreeModel.cpp
    ${repoDir}/src/trees/NamedEntityTreeSortFilterProxyModel.cpp
    ${repoDir}/src/trees/NamedEntityTreeView.cpp
    ${repoDir}/src/trees/RecipeTreeModel.cpp
    ${repoDir}/src/trees/RecipeTreeView.cpp
    ${repoDir}/src/trees/TreeModel.cpp
    ${repoDir}/src/trees/TreeModelChangeGuard.cpp
    ${repoDir}/src/trees/TreeNode.cpp
    ${repoDir}/src/trees/TreeView.cpp
    ${repoDir}/src/undoRedo/SimpleUndoableUpdate.cpp
    ${repoDir}/src/undoRedo/Undoable.cpp
    ${repoDir}/src/undoRedo/UndoableAutoAdjust.cpp
    ${repoDir}/src/utils/BtException.cpp
    ${repoDir}/src/utils/BtStringConst.cpp
    ${repoDir}/src/utils/BtStringStream.cpp
    ${repoDir}/src/utils/ColumnInfo.cpp
    ${repoDir}/src/utils/EnumStringMapping.cpp
    ${repoDir}/src/utils/FileSystemHelpers.cpp
    ${repoDir}/src/utils/Fonts.cpp
    ${repoDir}/src/utils/FuzzyCompare.cpp
    ${repoDir}/src/utils/ImportRecordCount.cpp
    ${repoDir}/src/utils/MetaTypes.cpp
    ${repoDir}/src/utils/OStreamWriterForQFile.cpp
    ${repoDir}/src/utils/OptionalHelpers.cpp
    ${repoDir}/src/utils/PropertyHelper.cpp
    ${repoDir}/src/utils/PropertyPath.cpp
    ${repoDir}/src/utils/TimerUtils.cpp
    ${repoDir}/src/utils/TypeInfo.cpp
    ${repoDir}/src/utils/TypeLookup.cpp
    ${repoDir}/src/utils/WindowDistributor.cpp
    ${repoDir}/src/widgets/Animator.cpp
    ${repoDir}/src/widgets/BtComboBoxBool.cpp
    ${repoDir}/src/widgets/BtComboBoxEnum.cpp
    ${repoDir}/src/widgets/BtComboBoxNamedEntity.cpp
    ${repoDir}/src/widgets/BtComboBoxObject.cpp
    ${repoDir}/src/widgets/BtLineEditCurrency.cpp
    ${repoDir}/src/widgets/BtOptionalDateEdit.cpp
    ${repoDir}/src/widgets/CommonContextMenus.cpp
    ${repoDir}/src/widgets/EnumeratedItemsWidget.cpp
    ${repoDir}/src/widgets/InfoButton.cpp
    ${repoDir}/src/widgets/InfoText.cpp
    ${repoDir}/src/widgets/LockAndShareBar.cpp
    ${repoDir}/src/widgets/RecipeExtrasWidget.cpp
    ${repoDir}/src/widgets/RecipeNotesWidget.cpp
    ${repoDir}/src/widgets/RecipeWaterWidget.cpp
    ${repoDir}/src/widgets/SelectionControl.cpp
    ${repoDir}/src/widgets/StockCheckWidget.cpp
    ${repoDir}/src/widgets/SmartAmountSettings.cpp
    ${repoDir}/src/widgets/SmartAmounts.cpp
    ${repoDir}/src/widgets/SmartDigitWidget.cpp
    ${repoDir}/src/widgets/SmartField.cpp
    ${repoDir}/src/widgets/SmartLabel.cpp
    ${repoDir}/src/widgets/SmartLineEdit.cpp
    ${repoDir}/src/widgets/SmartValueDisplay.cpp
    ${repoDir}/src/widgets/StockManager.cpp
    ${repoDir}/src/widgets/StockManagerIngredient.cpp
    ${repoDir}/src/widgets/TableViewKeys.cpp
    ${repoDir}/src/widgets/ToggleSwitch.cpp
    ${repoDir}/src/widgets/UnitAndScalePopUpMenu.cpp
)
#
# Extra files we compile for unit testing
#
set(unitTestFiles_cpp
    ${repoDir}/src/unitTests/BeerXmlTests.cpp
    ${repoDir}/src/unitTests/CoreTests.cpp
    ${repoDir}/src/unitTests/DatabaseTests.cpp
    ${repoDir}/src/unitTests/LargeFileImportTests.cpp
    ${repoDir}/src/unitTests/LocalizationTests.cpp
    ${repoDir}/src/unitTests/MashAutoAdjusterTests.cpp
    ${repoDir}/src/unitTests/MashFermentabilityTests.cpp
    ${repoDir}/src/unitTests/MeasurementTests.cpp
    ${repoDir}/src/unitTests/ModelPropertyTests.cpp
    ${repoDir}/src/unitTests/OptionDialogTests.cpp
    ${repoDir}/src/unitTests/PersistentSettingsTests.cpp
    ${repoDir}/src/unitTests/RecipeCalcTests.cpp
    ${repoDir}/src/unitTests/RecipeExtrasWidgetTests.cpp
    ${repoDir}/src/unitTests/SerializationTests.cpp
    ${repoDir}/src/unitTests/TestClassBase.cpp
    ${repoDir}/src/unitTests/TestData.cpp
    ${repoDir}/src/unitTests/TestEnvironment.cpp
    ${repoDir}/src/unitTests/TestMain.cpp
    ${repoDir}/src/unitTests/WaterAutoAdjusterTests.cpp
)