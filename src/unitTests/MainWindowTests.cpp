/*======================================================================================================================
 * unitTests/MainWindowTests.cpp is part of Brewtarget, and is copyright the following authors 2026-2027:
 *   • Matt Young <mfsy@yahoo.com>
 *   • Rodrigo F Andreoli <rodrigoandriollo@gmail.com>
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
#include "unitTests/MainWindowTests.h"

#include <memory>
#include <utility>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QChar>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QHash>
#include <QItemSelectionModel>
#include <QKeySequence>
#include <QLabel>
#include <QList>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QString>
#include <QStringList>
#include <QTableView>
#include <QTimer>
#include <QTranslator>
#include <QXmlStreamReader>
#include <QtTest/QtTest>

#include "BrewLogWidget.h"
#include "catalogs/FermentableCatalog.h"
#include "catalogs/HopCatalog.h"
#include "catalogs/MiscCatalog.h"
#include "config.h"
#include "database/ObjectStoreWrapper.h"
#include "editors/FermentableEditor.h"
#include "editors/HopEditor.h"
#include "editors/MiscEditor.h"
#include "editors/WaterEditor.h"
#include "Localization.h"
#include "MainWindow.h"
#include "measurement/Amount.h"
#include "measurement/Unit.h"
#include "model/BrewLog.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionYeast.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "tools/MergeDialog.h"
#include "tools/PitchDialog.h"
#include "undoRedo/Undoable.h"
#include "unitTests/TestData.h"
#include "unitTests/TestRegistry.h"
#include "utils/FuzzyCompare.h"
#include "utils/NamedEntityMerge.h"
#include "widgets/RecipeWaterWidget.h"

REGISTER_TEST_CLASS(MainWindowTests)

MainWindowTests::MainWindowTests() = default;

MainWindowTests::~MainWindowTests() = default;

namespace {
   /**
    * \brief Supplies translations directly from a .ts file in the source tree.  (We don't use the .qm files because
    *        where they are depends on which build system is being used, and they are not necessarily built before the
    *        tests are run.)
    */
   class TsFileTranslator : public QTranslator {
   public:
      //! \return Empty string if the file was read OK, or a description of the problem otherwise
      QString readFile(QString const & filePath) {
         QFile file{filePath};
         if (!file.open(QIODevice::ReadOnly)) {
            return QString{"Could not open %1: %2"}.arg(filePath, file.errorString());
         }

         QString context;
         QString source;
         QXmlStreamReader xml{&file};
         while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement) {
               continue;
            }
            if (xml.name() == QLatin1String{"name"}) {
               context = xml.readElementText();
            } else if (xml.name() == QLatin1String{"source"}) {
               source = xml.readElementText();
            } else if (xml.name() == QLatin1String{"translation"}) {
               // As in the real .qm files, we include unfinished translations, but not ones that are no longer used
               QString const type = xml.attributes().value("type").toString();
               // We're not interested here in translations with plural forms, but we do have to skip over them
               QString const translation = xml.readElementText(QXmlStreamReader::SkipChildElements);
               if (type != "vanished" && type != "obsolete" && !translation.isEmpty()) {
                  this->m_translations.insert(std::pair{context, source}, translation);
               }
            }
         }
         return xml.hasError() ? QString{"Error reading %1: %2"}.arg(filePath, xml.errorString()) : QString{};
      }

      // QCoreApplication::installTranslator ignores empty translators.  We don't want that because bt_en.ts has no
      // translations in it.
      virtual bool isEmpty() const override { return false; }

      virtual QString translate(char const * context,
                                char const * sourceText,
                                [[maybe_unused]] char const * disambiguation = nullptr,
                                [[maybe_unused]] int n = -1) const override {
         // Per https://doc.qt.io/qt-6/qtranslator.html#translate, null string means no translation
         return this->m_translations.value(std::pair{QString::fromUtf8(context), QString::fromUtf8(sourceText)},
                                           QString{});
      }

   private:
      //! Key is context and source text
      QHash<std::pair<QString, QString>, QString> m_translations;
   };

   //! \brief The keyboard shortcuts for all the menu and toolbar commands, keyed by the name of the \c QAction
   QMap<QString, QKeySequence> getShortcuts(MainWindow const & mainWindow) {
      QMap<QString, QKeySequence> shortcuts;
      for (QAction const * action : mainWindow.findChildren<QAction *>(Qt::FindDirectChildrenOnly)) {
         if (!action->shortcut().isEmpty()) {
            shortcuts.insert(action->objectName(), action->shortcut());
         }
      }
      return shortcuts;
   }

   //! \brief The labels in the main window that have a letter to jump to the corresponding field, eg "&Name"
   QList<QLabel const *> getLabelsWithLetters(MainWindow const & mainWindow) {
      QList<QLabel const *> labels;
      for (QLabel const * label : mainWindow.findChildren<QLabel *>()) {
         // QLabel ignores ampersands if there is no buddy.  The check on window() is to skip labels in any dialogs that
         // are children of the main window.
         if (label->buddy() && label->window() == &mainWindow && !QKeySequence::mnemonic(label->text()).isEmpty()) {
            labels.append(label);
         }
      }
      return labels;
   }

   /**
    * \brief The text of everything in the main window that has a letter (menus, items on them, and labels), keyed by
    *        object name
    */
   QMap<QString, QString> getTextsWithLetters(MainWindow const & mainWindow) {
      QMap<QString, QString> texts;
      for (QAction const * action : mainWindow.findChildren<QAction *>()) {
         // The action for a menu or sub-menu doesn't have a name, but the menu itself does.  Things we create at
         // run-time, eg for brew logs, don't have names, but they don't have letters either.
         QString const name = action->menu() ? action->menu()->objectName() : action->objectName();
         if (!name.isEmpty() && !QKeySequence::mnemonic(action->text()).isEmpty()) {
            texts.insert(name, action->text());
         }
      }
      for (QLabel const * label : getLabelsWithLetters(mainWindow)) {
         texts.insert(label->objectName(), label->text());
      }
      return texts;
   }

   //! \brief Text of each item seen so far, keyed by its letter (in the form returned by \c QKeySequence::mnemonic)
   using ItemsByLetter = QHash<QKeySequence, QString>;

   /**
    * \brief Whether a letter can only be typed with an input method (as is the case for Chinese, Japanese and Korean).
    *        Input methods don't work in combination with the Alt key, so such a letter is no use on a menu or label.
    *        Eg, in Chinese, we need "文件(&F)" rather than "&文件".
    *
    *        Note that we don't check for accented letters that need a dead key (eg "Ú" on a Spanish keyboard, but not
    *        on a Hungarian one), as this depends on the keyboard layout.
    */
   bool needsInputMethod(QKeySequence const & letter) {
      switch (QChar::script(static_cast<char32_t>(letter[0].key()))) {
         case QChar::Script_Han:
         case QChar::Script_Hiragana:
         case QChar::Script_Katakana:
         case QChar::Script_Hangul:
            return true;
         default:
            return false;
      }
   }

   /**
    * \brief If \c text has a letter that can't be typed, or the same letter as something already in \c itemsByLetter,
    *        append a description of this to \c problems.  Otherwise, add it to \c itemsByLetter.
    */
   void checkLetter(QString const & text,
                    QString const & where,
                    ItemsByLetter & itemsByLetter,
                    QStringList   & problems) {
      // This is the same function that QMenu, QMenuBar and QLabel use.  It ignores "&&" (which is a literal ampersand).
      QKeySequence const letter = QKeySequence::mnemonic(text);
      if (letter.isEmpty()) {
         return;
      }
      if (needsInputMethod(letter)) {
         problems.append(QString{"%1: can't type the letter in \"%2\""}.arg(where, text));
      } else if (itemsByLetter.contains(letter)) {
         problems.append(QString{"%1: \"%2\" and \"%3\""}.arg(where, itemsByLetter.value(letter), text));
      } else {
         itemsByLetter.insert(letter, text);
      }
      return;
   }

   /**
    * \brief Check for items on \c menu that share a letter, or have one that can't be typed, then do the same for its
    *        sub-menus
    *
    * \param menu          \c QMenu or \c QMenuBar
    * \param menuName      Used in the descriptions
    * \param itemsByLetter Anything not on the menu that nevertheless must not share a letter with something on it
    * \param problems      What we append the descriptions to
    */
   void findProblems(QWidget const & menu,
                     QString const & menuName,
                     ItemsByLetter   itemsByLetter,
                     QStringList   & problems) {
      for (QAction const * action : menu.actions()) {
         if (action->isSeparator()) {
            continue;
         }
         checkLetter(action->text(), menuName, itemsByLetter, problems);
         if (action->menu()) {
            findProblems(*action->menu(), action->menu()->objectName(), ItemsByLetter{}, problems);
         }
      }
      return;
   }

   /**
    * \brief Find everything in the main window that has a letter that can't be typed, or that shares a letter with
    *        something else that is active at the same time
    */
   QStringList findProblems(MainWindow const & mainWindow) {
      QStringList problems;
      //
      // Alt plus the letter is what you press both for the menus on the menu bar and to jump to a field, so all of
      // these have to be different from each other.  (Strictly, it would be OK for two labels to share a letter if they
      // were on different tabs, but we don't need that at the moment.)
      //
      ItemsByLetter itemsByLetter;
      for (QLabel const * label : getLabelsWithLetters(mainWindow)) {
         checkLetter(label->text(), "Labels", itemsByLetter, problems);
      }
      findProblems(*mainWindow.menuBar(), "Menu bar", itemsByLetter, problems);
      return problems;
   }
}

void MainWindowTests::testShortcuts() {
   MainWindow const & mainWindow = MainWindow::instance();
   auto const shortcuts = getShortcuts(mainWindow);

   QMap<QKeySequence, QString> actionNames;
   for (auto ii = shortcuts.cbegin(); ii != shortcuts.cend(); ++ii) {
      QVERIFY2(!actionNames.contains(ii.value()),
               qPrintable(QString{"%1 is the shortcut for both %2 and %3"}.arg(
                  ii.value().toString(QKeySequence::PortableText), actionNames.value(ii.value()), ii.key()
               )));
      actionNames.insert(ii.value(), ii.key());
   }

   // Ctrl+Y is Redo on Windows, so should not be used for anything else.  We check this explicitly so that we would
   // also notice the problem when running the tests on other platforms.
   QString const ctrlY = actionNames.value(Qt::CTRL | Qt::Key_Y, "actionRedo");
   QCOMPARE(ctrlY, "actionRedo");

   // The letter on a label does nothing if the label's buddy can't have the focus, eg because it is a plain QWidget
   // containing the field rather than the field itself
   auto const labels = getLabelsWithLetters(mainWindow);
   QVERIFY(!labels.isEmpty());
   for (QLabel const * label : labels) {
      QVERIFY2(label->buddy()->focusPolicy() != Qt::NoFocus, qPrintable(label->text()));
   }
   return;
}

void MainWindowTests::testMenuLetters_data() {
   QTest::addColumn<QString>("languageCode");
   for (auto const & language : Localization::languageInfo()) {
      QTest::newRow(language.nameInEnglish) << language.languageCode;
   }
   return;
}

void MainWindowTests::testMenuLetters() {
   QFETCH(QString, languageCode);

   MainWindow & mainWindow = MainWindow::instance();
   auto const shortcutsInEnglish = getShortcuts(mainWindow);
   auto const textsInEnglish     = getTextsWithLetters(mainWindow);

   TsFileTranslator translator;
   languageCode.replace('-', '_');
   QString const error = translator.readFile(
      QDir{CONFIG_TEST_DATA_DIR}.filePath(QString{"../translations/bt_%1.ts"}.arg(languageCode))
   );
   QVERIFY2(error.isEmpty(), qPrintable(error));

   // Installing a translator posts a LanguageChange event to the main window, which makes it update all its text
   QVERIFY(QCoreApplication::installTranslator(&translator));
   QCoreApplication::sendPostedEvents(nullptr, QEvent::LanguageChange);

   // Get everything we need before we check anything, because QVERIFY etc return from the function on failure
   QString const fileMenuTitle = mainWindow.menuFile->title();
   QString const expectedTitle = QCoreApplication::translate("mainWindow", "&File");
   auto    const shortcuts     = getShortcuts(mainWindow);
   auto    const texts         = getTextsWithLetters(mainWindow);
   QStringList   problems      = findProblems(mainWindow);

   QCoreApplication::removeTranslator(&translator);
   QCoreApplication::sendPostedEvents(nullptr, QEvent::LanguageChange);

   // Check that the language really did change
   QCOMPARE(fileMenuTitle, expectedTitle);

   // Anything that has a letter in English should have one in every other language
   for (auto ii = textsInEnglish.cbegin(); ii != textsInEnglish.cend(); ++ii) {
      if (!texts.contains(ii.key())) {
         problems.append(QString{"%1: no letter in translation of \"%2\""}.arg(ii.key(), ii.value()));
      }
   }

   QVERIFY2(problems.isEmpty(), qPrintable(problems.join("; ")));
   QCOMPARE(shortcuts, shortcutsInEnglish);
   return;
}

void MainWindowTests::testBrewLogColors() {
   BrewLog brewLog{"Color test"};
   brewLog.setExpectedOriginalGravity_sg  (1.046);
   brewLog.setExpectedAlcoholByVolume_pct (4.6  );
   brewLog.setComputedAlcoholByVolume_pct (4.6  );
   brewLog.setExpectedBrewhouseEfficiency_pct(70.0 );
   brewLog.setComputedBrewhouseEfficiency_pct(60.0 );
   brewLog.setForecastOriginalGravity_sg  (1.040);

   BrewLogWidget widget;
   QString const low  = BrewLogWidget::tr("Lower than expected." );
   QString const good = BrewLogWidget::tr("As expected."         );
   QString const high = BrewLogWidget::tr("Higher than expected.");

   //
   // It's important to check for "too low" on the very first brew log shown, as we used to say this was OK.  Similarly, we
   // used to compare the forecast OG with itself, and so always say it was OK.
   //
   widget.setBrewLog(&brewLog);
   QCOMPARE(widget.lcdnumber_computedBrewhouseEfficiency ->toolTip(), low );
   QCOMPARE(widget.lcdnumber_forecastOriginalGravity->toolTip(), low );
   QCOMPARE(widget.lcdnumber_expectedOriginalGravity->toolTip(), good);
   QCOMPARE(widget.lcdnumber_computedAlcoholByVolume->toolTip(), good);

   // The color should change as soon as the result does
   brewLog.setComputedBrewhouseEfficiency_pct(71.0 );
   brewLog.setForecastOriginalGravity_sg(1.047);
   widget.showChanges();
   QCOMPARE(widget.lcdnumber_computedBrewhouseEfficiency ->toolTip(), good);
   QCOMPARE(widget.lcdnumber_forecastOriginalGravity->toolTip(), good);

   brewLog.setComputedBrewhouseEfficiency_pct(80.0 );
   brewLog.setForecastOriginalGravity_sg(1.049);
   widget.showChanges();
   QCOMPARE(widget.lcdnumber_computedBrewhouseEfficiency ->toolTip(), high);
   QCOMPARE(widget.lcdnumber_forecastOriginalGravity->toolTip(), high);
   QString const highStyle = widget.lcdnumber_computedBrewhouseEfficiency->styleSheet();

   // No result yet is not the same as a low result
   brewLog.setComputedBrewhouseEfficiency_pct(0.0);
   widget.showChanges();
   QCOMPARE(widget.lcdnumber_computedBrewhouseEfficiency->toolTip(), QString{});
   QVERIFY(widget.lcdnumber_computedBrewhouseEfficiency->styleSheet() != highStyle);

   //
   // If the recipe is predominantly extract, we shouldn't show an efficiency, even if there is one stored, but should
   // say why
   //
   auto extract = std::make_shared<Fermentable>("Color test extract");
   extract->setType(Fermentable::Type::Dry_Extract);
   extract->setFineGrindYield_pct(95.0);
   ObjectStoreWrapper::insert(extract);
   auto recipe = std::make_shared<Recipe>("Color test recipe");
   ObjectStoreWrapper::insert(recipe);
   recipe->setBatchSize_l(20.0);
   auto addition = std::make_shared<RecipeAdditionFermentable>(*recipe, *extract);
   addition->setStage(RecipeAddition::Stage::Boil);
   addition->setQuantity(3.0);
   recipe->addAddition(addition);
   auto extractBrewLog = std::make_shared<BrewLog>(*recipe);
   extractBrewLog->populateNote(recipe.get());
   ObjectStoreWrapper::insert(extractBrewLog);
   extractBrewLog->setComputedBrewhouseEfficiency_pct(90.9);
   widget.setBrewLog(extractBrewLog.get());
   QCOMPARE(widget.lcdnumber_computedBrewhouseEfficiency->text(), BrewLogWidget::tr("N/A"));
   QCOMPARE(widget.lcdnumber_computedBrewhouseEfficiency->toolTip(), BrewLog::explanationOfNoBrewhouseEfficiency());

   // It should still be like that after a change of language
   QEvent languageChange{QEvent::LanguageChange};
   QCoreApplication::sendEvent(&widget, &languageChange);
   QCOMPARE(widget.lcdnumber_computedBrewhouseEfficiency->toolTip(), BrewLog::explanationOfNoBrewhouseEfficiency());

   // And we should go back to normal for the next brew log
   brewLog.setComputedBrewhouseEfficiency_pct(71.0);
   widget.setBrewLog(&brewLog);
   QCOMPARE(widget.lcdnumber_computedBrewhouseEfficiency->toolTip(), good);

   widget.setBrewLog(nullptr);
   return;
}

void MainWindowTests::testPitchRateCalculator() {
   using UnitTests::fuzzyComp;
   auto yeast = std::make_shared<Yeast>("Pitch Rate Test Yeast");
   yeast->setForm(Yeast::Form::Liquid);
   ObjectStoreWrapper::insert(yeast);
   auto addition = std::make_shared<RecipeAdditionYeast>("Pitch Rate Test Yeast Addition");
   addition->setYeast(yeast.get());
   addition->setMeasure(Measurement::PhysicalQuantity::Count);
   addition->setQuantity(2.0);

   PitchDialog dialog;
   dialog.setWortVolume_l(20.0);
   dialog.setWortDensity(1.050);

   auto recalculate = [&dialog, &addition]() {
      dialog.setRecipeYeast(addition.get(), 1);
      dialog.calculate();
      return dialog.label_recipeYeast->text();
   };

   //
   // Liquid yeast produced today is 100% viable, and we assume 100 billion cells per pack unless the yeast says otherwise.
   // Default pitch rate is 0.75 million cells per milliliter per degree Plato, so, at 12.4°P, we need ~186 billion.
   //
   QCOMPARE(dialog.spinBox_Viability->value(), 100);
   QString text = recalculate();
   double const billionsNeeded = dialog.lineEdit_cells->getNonOptValue<double>();
   QVERIFY2(fuzzyComp(billionsNeeded, 186.0, 1.0), qPrintable(QString::number(billionsNeeded)));
   QVERIFY2(text.contains("that is 2 packs without"), qPrintable(text));
   QVERIFY2(text.contains("200 billion cells" ), qPrintable(text));

   // If we need 2.5 packs' worth of cells, that's 3 packs if they are fresh, but 4 if only 80% of the cells are alive
   yeast->setCellsPerPacket_billions(billionsNeeded / 2.5);
   text = recalculate();
   QVERIFY2(text.contains("that is 3 packs without"), qPrintable(text));
   QVERIFY2(text.contains("(80% of what is needed)"), qPrintable(text));
   QVERIFY(fuzzyComp(dialog.lineEdit_vials->getNonOptValue<double>(), 2.5, 0.01));
   dialog.spinBox_Viability->setValue(80);
   text = recalculate();
   QVERIFY2(text.contains("that is 4 packs without"), qPrintable(text));
   QVERIFY2(text.contains("(64% of what is needed)"), qPrintable(text));

   // If the recipe says how many viable cells it pitches, that's the total, so it doesn't change the number of packs we
   // need, and we shouldn't multiply it by the number of packs or by the viability.
   addition->setCellCountBillions(billionsNeeded * 1.5);
   text = recalculate();
   QVERIFY2(text.contains("that is 4 packs without"), qPrintable(text));
   QVERIFY2(text.contains("(150% of what is needed)"), qPrintable(text));
   addition->setCellCountBillions(std::nullopt);

   // If a fresh pack has just enough cells, we should only need one
   dialog.spinBox_Viability->setValue(100);
   yeast->setCellsPerPacket_billions(billionsNeeded + 0.1);
   text = recalculate();
   QVERIFY2(text.contains("that is 1 pack without"), qPrintable(text));

   //
   // For dry yeast, without any information about the packets, we assume 10 billion cells per gram, and can't say how many
   // packets are needed.  Viability is only for liquid yeast.
   //
   dialog.spinBox_Viability->setValue(50);
   yeast->setForm(Yeast::Form::Dry);
   yeast->setCellsPerPacket_billions(std::nullopt);
   text = recalculate();
   QVERIFY2(!text.contains("that is"), qPrintable(text));
   QVERIFY2(!text.contains("billion"), qPrintable(text));
   double const defaultGrams = dialog.lineEdit_yeast->getNonOptCanonicalQty() * 1000.0;
   QVERIFY2(fuzzyComp(defaultGrams, billionsNeeded / 10.0, 0.1), qPrintable(QString::number(defaultGrams)));

   // With just the size of the packet, we use the default number of cells per gram
   yeast->setPacketSize(Measurement::Amount{11.5, Measurement::Units::grams});
   text = recalculate();
   QVERIFY2(text.contains("that is 2 packets ("), qPrintable(text));
   QVERIFY2(text.contains("230 billion cells"), qPrintable(text));

   // With the number of cells too, we use that (here 5 billion per gram)
   yeast->setCellsPerPacket_billions(57.5);
   text = recalculate();
   QVERIFY2(text.contains("that is 4 packets ("), qPrintable(text));
   QVERIFY2(text.contains("115 billion cells"), qPrintable(text));
   double const grams = dialog.lineEdit_yeast->getNonOptCanonicalQty() * 1000.0;
   QVERIFY2(fuzzyComp(grams, billionsNeeded / 5.0, 0.1), qPrintable(QString::number(grams)));

   // With only the number of cells, we can still work out the number of packets
   yeast->setPacketSize(std::nullopt);
   text = recalculate();
   QVERIFY2(text.contains("that is 4 packets."), qPrintable(text));
   QVERIFY2(text.contains("115 billion cells"), qPrintable(text));
   return;
}

void MainWindowTests::testMergeWithEditors() {
   auto older = std::make_shared<Hop>("Test Merge Editors (1)");
   auto newer = std::make_shared<Hop>("Test Merge Editors (2)");
   for (auto hop : {older, newer}) {
      ObjectStoreWrapper::insert(hop);
   }
   older->setAlpha_pct(5.0);
   older->setNotes("Notes from older");

   HopEditor editorForOlder;
   HopEditor editorForNewer;
   editorForOlder.setEditItem(older);
   editorForNewer.setEditItem(newer);
   editorForOlder.show();
   editorForNewer.show();

   Undoable::doOrRedoUpdate(*newer, TYPE_INFO(Hop, alpha_pct), 6.0, "Test change");
   QVERIFY(Undoable::getStack().canUndo());

   HopCatalog catalog{&MainWindow::instance()};
   auto * tableView = catalog.findChild<QTableView *>();
   QVERIFY(tableView);
   auto const selectHops = [&tableView]() {
      int numSelected = 0;
      tableView->clearSelection();
      for (int row = 0; row < tableView->model()->rowCount(); ++row) {
         QModelIndex const index = tableView->model()->index(row, static_cast<int>(HopTableModel::ColumnIndex::Name));
         if (index.data().toString().startsWith("Test Merge Editors")) {
            tableView->selectionModel()->select(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++numSelected;
         }
      }
      return numSelected;
   };
   QCOMPARE(selectHops(), 2);

   // The merge shows modal dialogs, so we need something to respond to them
   int numWarnings     = 0;
   int numMergeDialogs = 0;
   QTimer timer;
   connect(&timer, &QTimer::timeout, &timer, [&]() {
      for (QWidget * widget : QApplication::topLevelWidgets()) {
         if (!widget->isVisible()) {
            continue;
         }
         if (auto * messageBox = qobject_cast<QMessageBox *>(widget)) {
            ++numWarnings;
            messageBox->accept();
         } else if (auto * mergeDialog = qobject_cast<MergeDialog *>(widget)) {
            ++numMergeDialogs;
            mergeDialog->findChild<QCheckBox *>()->setChecked(true);
            mergeDialog->accept();
         }
      }
      return;
   });
   timer.start(50);

   // If there are unsaved changes, we should not do anything
   QString const notes = editorForOlder.textEdit_notes->toPlainText();
   editorForOlder.textEdit_notes->setPlainText("Unsaved");
   QVERIFY(editorForOlder.hasUnsavedChanges());
   catalog.mergeSelected();
   QCOMPARE(numWarnings    , 1);
   QCOMPARE(numMergeDialogs, 0);
   QVERIFY(!older->deleted());
   QVERIFY(!newer->deleted());
   QVERIFY(Undoable::getStack().canUndo());
   QCOMPARE(editorForOlder.textEdit_notes->toPlainText(), QString{"Unsaved"});

   // Once they're gone, it should work, and the editor for the hop that was deleted should close
   editorForOlder.textEdit_notes->setPlainText(notes);
   editorForOlder.refresh();
   catalog.mergeSelected();
   timer.stop();
   QCOMPARE(numWarnings    , 1);
   QCOMPARE(numMergeDialogs, 1);
   QVERIFY( older->deleted());
   QVERIFY(!newer->deleted());
   QCOMPARE(selectHops(), 1);
   QVERIFY(!editorForOlder.isVisible());
   QVERIFY( editorForNewer.isVisible());
   QVERIFY(!editorForNewer.hasUnsavedChanges());
   QCOMPARE(newer->notes(), QString{"Notes from older"});
   QCOMPARE(editorForNewer.textEdit_notes->toPlainText(), QString{"Notes from older"});
   QCOMPARE(newer->alpha_pct(), 6.0);

   QVERIFY(!Undoable::getStack().canUndo());
   QVERIFY(!Undoable::getStack().canRedo());
   QVERIFY(!MainWindow::instance().actionUndo->isEnabled());
   return;
}

void MainWindowTests::testMergeOnWaterTab() {
   auto toKeep   = std::make_shared<Water>("Test Merge Water Tab - Keep"  );
   auto toRemove = std::make_shared<Water>("Test Merge Water Tab - Remove");
   auto target   = std::make_shared<Water>("Test Merge Water Tab - Target");
   for (auto water : {toKeep, toRemove, target}) {
      ObjectStoreWrapper::insert(water);
   }
   auto recipe = std::make_shared<Recipe>("Test Merge Water Tab");
   ObjectStoreWrapper::insert(recipe);
   recipe->setWaterBase  (toRemove);
   recipe->setWaterTarget(target  );

   // We can't use MainWindow's editors etc, as they don't exist until MainWindow::initialiseAndMakeVisible is called
   MiscEditor         miscEditor;
   MiscCatalog        miscCatalog{&MainWindow::instance()};
   FermentableEditor  fermentableEditor;
   FermentableCatalog fermentableCatalog{&MainWindow::instance()};
   RecipeWaterWidget widget;
   widget.init(miscEditor, miscCatalog, fermentableEditor, fermentableCatalog);
   widget.setRecipe(recipe.get());
   QCOMPARE(widget.combo_waterBase  ->getItem()->key(), toRemove->key());
   QCOMPARE(widget.combo_waterTarget->getItem()->key(), target  ->key());

   QVERIFY(NamedEntityMerge::merge<Water>({toKeep, toRemove}));
   QCOMPARE(widget.combo_waterBase  ->getItem()->key(), toKeep->key());
   QCOMPARE(widget.combo_waterTarget->getItem()->key(), target->key());

   // The "Edit" button shows the editor without first telling it which water to edit, so check it has the right one
   widget.pushButton_editBaseProfile->click();
   QVERIFY( ItemEditor::findAllEditing(*toKeep  ).size() == 1);
   QVERIFY( ItemEditor::findAllEditing(*toRemove).isEmpty());

   //
   // Clearing the undo history, as we do after a merge, should not make us say that an auto-adjust was undone.  (This
   // recipe doesn't have enough in it to be adjusted, but turning on keep in sync is still something that can be undone.)
   //
   Undoable::clearStack();
   widget.checkBox_keptInSync->click();
   QVERIFY(Undoable::getStack().canUndo());
   QString const message = widget.label_autoAdjustInfo->text();
   QVERIFY(!message.isEmpty());
   Undoable::clearStack();
   QCOMPARE(widget.label_autoAdjustInfo->text(), message);
   return;
}