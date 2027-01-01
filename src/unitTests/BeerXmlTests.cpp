/*======================================================================================================================
 * unitTests/BeerXmlTests.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "unitTests/BeerXmlTests.h"

#include <memory>
#include <optional>

#include <QByteArray>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QMap>
#include <QString>
#include <QStringEncoder>
#include <QStringList>
#include <QTextStream>
#include <QtTest/QtTest>

#include "config.h"
#include "database/ObjectStoreWrapper.h"
#include "measurement/Amount.h"
#include "measurement/Unit.h"
#include "model/Boil.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Mash.h"
#include "model/MashStep.h"
#include "model/Misc.h"
#include "model/Recipe.h"
#include "model/RecipeAdditionFermentable.h"
#include "model/RecipeAdditionHop.h"
#include "model/RecipeAdditionMisc.h"
#include "model/RecipeAdditionYeast.h"
#include "model/Style.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "serialization/json/dotBeer/DotBeer.h"
#include "serialization/xml/BeerXml.h"
#include "serialization/xml/BeerXmlPreprocessor.h"
#include "serialization/xml/BeerXmlRepairer.h"
#include "serialization/xml/XmlDocument.h"
#include "serialization/xml/XmlErrorHandler.h"
#include "serialization/xml/XmlLibHelpers.h"
#include "serialization/xml/XmlSchema.h"
#include "serialization/xml/XmlSchemaOutline.h"
#include "unitTests/TestData.h"
#include "unitTests/TestEnvironment.h"
#include "unitTests/TestRegistry.h"
#include "utils/ImportRecordCount.h"

REGISTER_TEST_CLASS(BeerXmlTests)

namespace {
   using UnitTests::findByName;
   using UnitTests::fuzzyComp;

   QString const lenientSchemaPath{":/schemas/beerxml/v1/BeerXml.xsd"};

   QString strictSchemaPath() {
      return QDir{CONFIG_TEST_DATA_DIR}.filePath("beerXml/BeerXmlStrict.xsd");
   }

   /**
    * \brief Check a BeerXML document against one of our schemas
    * \return Errors found, or empty string if there weren't any
    */
   QString validate(QString const & schemaPath, QByteArray const & beerXml) {
      auto const documentData = BeerXmlPreprocessor::preprocess(beerXml);
      if (!documentData) {
         return "Not XML";
      }
      XmlErrorHandler errorHandler;
      QString message;
      QTextStream messageStream{&message};
      try {
         XmlDocument const document{*documentData, "test", &errorHandler};
         XmlSchema const schema{schemaPath, errorHandler};
         if (schema.validate(document, errorHandler, messageStream) && !errorHandler.failed()) {
            return "";
         }
      } catch (std::runtime_error const & error) {
         message += error.what();
      }
      return errorHandler.getErrors() + message;
   }

   //! \brief Write things to a BeerXML file, and return the contents
   class Exporter {
   public:
      explicit Exporter(QString const & fileName = "exported.xml") :
         m_file{UnitTests::TestEnvironment::tempDir().filePath(fileName)} {
         if (!this->m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            throw std::runtime_error("Could not open temporary file");
         }
         BeerXML::getInstance().createXmlFile(this->m_file);
         return;
      }
      template<class NE> Exporter & add(QList<NE const *> const & objects, QString const & baseFolder = "") {
         BeerXML::getInstance().toXml(baseFolder, objects, this->m_file);
         return *this;
      }
      QByteArray contents() {
         this->m_file.close();
         QFile file{this->m_file.fileName()};
         return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
      }

   private:
      QFile m_file;
   };

   //! \brief Write out one object.  (We usually want to look at how something in a recipe comes out.)
   template<class NE> QByteArray exportOne(NE const & object) {
      return Exporter{}.add(QList<NE const *>{&object}).contents();
   }

   struct ImportResult {
      bool    succeeded = false;
      QString message   = {};
   };

   ImportResult importXml(QByteArray const & beerXml, QString const & folder = "") {
      QString const filePath = UnitTests::TestEnvironment::tempDir().filePath("import.xml");
      {
         QFile file{filePath};
         if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(beerXml) != beerXml.size()) {
            return {false, "Could not write temporary file"};
         }
      }
      ImportResult result;
      QTextStream messageStream{&result.message};
      result.succeeded = BeerXML::getInstance().importFromXML(folder, filePath, messageStream);
      messageStream.flush();
      return result;
   }

   QByteArray const xmlHeader{"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"};

   //! \brief A recipe with only the fields we need, plus whatever is supplied
   QByteArray makeRecipeXml(QString const & name, QString const & content) {
      return xmlHeader + QString{
         "<RECIPES><RECIPE><NAME>%1</NAME><VERSION>1</VERSION><TYPE>All Grain</TYPE>\n%2\n</RECIPE></RECIPES>\n"
      }.arg(name, content).toUtf8();
   }

   //! \brief The parts of the default content that contain recipes
   bool importDefaultRecipes(QString & message) {
      QDir const dataDir{QDir{CONFIG_TEST_DATA_DIR}.filePath("../data")};
      QTextStream messageStream{&message};
      return
         DotBeer::import("", dataDir.filePath("DefaultContent001-OriginalDefaultData.beer"), messageStream) &&
         DotBeer::import("", dataDir.filePath("DefaultContent005-Fermentables-Recipes.beer"), messageStream) &&
         DotBeer::import("", dataDir.filePath("DefaultContent006-MashAndWaterProfiles.beer"), messageStream);
   }

   /**
    * \brief The parts of the BeerXML standard that we knowingly do not comply with, because we allow a recipe not to have a
    *        style, and any recipe not to have a mash, but the standard doesn't, and it wouldn't be helpful to invent one.
    */
   bool canBeValidBeerXml(Recipe const & recipe) {
      return recipe.style() != nullptr;
   }

   //! \brief All the things in the database that we can write to BeerXML
   QByteArray exportEverything() {
      Exporter exporter;
      exporter.add(UnitTests::allConst<Hop        >());
      exporter.add(UnitTests::allConst<Fermentable>());
      exporter.add(UnitTests::allConst<Yeast      >());
      exporter.add(UnitTests::allConst<Misc       >());
      exporter.add(UnitTests::allConst<Water      >());
      exporter.add(UnitTests::allConst<Style      >());
      exporter.add(UnitTests::allConst<Mash       >());
      exporter.add(UnitTests::allConst<Equipment  >());
      QList<Recipe const *> recipes = UnitTests::allConst<Recipe>();
      recipes.removeIf([](Recipe const * recipe) { return !canBeValidBeerXml(*recipe); });
      exporter.add(recipes);
      return exporter.contents();
   }

   template<class RA, class NE>
   std::shared_ptr<RA> addToRecipe(Recipe & recipe, NE & ingredient, Measurement::Amount const & amount) {
      auto addition = std::make_shared<RA>(recipe, ingredient);
      addition->setAmount(amount);
      recipe.addAddition(addition);
      return addition;
   }

   template<class NE> std::shared_ptr<NE> makeAndStore(QString const & name) {
      auto object = std::make_shared<NE>(name);
      ObjectStoreWrapper::insert(object);
      return object;
   }

   /**
    * \brief Do everything up to (but not including) validation on part of a file
    */
   class RepairedDocument {
   public:
      explicit RepairedDocument(QByteArray const & beerXml) :
         m_document{BeerXmlPreprocessor::preprocess(beerXml).value_or(QByteArray{}), "test", &m_errorHandler} {
         XmlSchemaOutline const schemaOutline{lenientSchemaPath};
         ImportRecordCount stats;
         BeerXmlRepairer::repair(this->m_document, schemaOutline, stats);
         // Warnings only get shown if something was read in
         stats.processedOk("test");
         QTextStream messageStream{&this->m_message};
         stats.writeToUserMessage(messageStream);
         messageStream.flush();
         return;
      }

      //! \return Values of all nodes matching the XPath, separated by '|'
      QString values(QString const & xPath) {
         auto const nodes = this->m_document.xPathResult(*xmlDocGetRootElement(this->m_document.get()), xPath);
         QStringList result;
         for (std::size_t ii = 0; ii < nodes.numNodes(); ++ii) {
            result.append(XmlLibHelpers::textContentWithComments(*nodes.node(static_cast<int>(ii))));
         }
         return result.join('|');
      }

      QString const & message() const { return this->m_message; }

      //! \return Errors, or empty string if the document is now valid
      QString validate() {
         XmlErrorHandler errorHandler;
         QString message;
         QTextStream messageStream{&message};
         XmlSchema const schema{lenientSchemaPath, errorHandler};
         schema.validate(this->m_document, errorHandler, messageStream);
         return errorHandler.getErrors();
      }

   private:
      XmlErrorHandler m_errorHandler = XmlErrorHandler{};
      XmlDocument     m_document;
      QString         m_message = {};
   };

   //! \brief Names of all the fields in each type of record in a schema
   void collectTags(XmlSchemaOutline::Record const & record, QString const & recordTag, QMap<QString, QStringList> & tags) {
      if (tags.contains(recordTag)) {
         return;
      }
      tags.insert(recordTag, record.fields.keys());
      for (auto field = record.fields.constBegin(); field != record.fields.constEnd(); ++field) {
         if (field->record) {
            collectTags(*field->record, field.key(), tags);
         }
      }
      return;
   }
}

BeerXmlTests::BeerXmlTests() : UnitTests::TestClassBase() {
   return;
}

BeerXmlTests::~BeerXmlTests() = default;

void BeerXmlTests::testExportIsStrictlyValid() {
   QString message;
   QVERIFY2(importDefaultRecipes(message), qPrintable(message));

   //
   // As well as the default content, we want things that BeerXML does not have an exact equivalent for, and things with
   // almost nothing set
   //
   auto recipe = makeAndStore<Recipe>("Awkward recipe & <more>");
   auto style  = makeAndStore<Style>("Bare style");
   auto mash   = makeAndStore<Mash>("Bare mash");
   recipe->setStyle(style);
   recipe->setMash(mash);
   auto mashStep = std::make_shared<MashStep>("Bare step");
   ObjectStoreWrapper::insert(mashStep);
   mash->add(mashStep);
   recipe->setEquipment(makeAndStore<Equipment>("Bare equipment"));
   makeAndStore<Water>("Bare water");

   auto hop         = makeAndStore<Hop        >("Bare hop"        );
   auto fermentable = makeAndStore<Fermentable>("Bare fermentable");
   auto misc        = makeAndStore<Misc       >("Bare misc"       );
   auto yeast       = makeAndStore<Yeast      >("Bare yeast"      );
   auto sizedYeast  = makeAndStore<Yeast      >("Packet size yeast");
   sizedYeast->setPacketSize(Measurement::Amount{11.5, Measurement::Units::grams});
   addToRecipe<RecipeAdditionHop        >(*recipe, *hop        , {0.5, Measurement::Units::liters   });
   addToRecipe<RecipeAdditionFermentable>(*recipe, *fermentable, {5.0, Measurement::Units::kilograms});
   addToRecipe<RecipeAdditionMisc       >(*recipe, *misc       , {3.0, Measurement::Units::numberOf });
   addToRecipe<RecipeAdditionYeast      >(*recipe, *yeast      , {2.0, Measurement::Units::numberOf });
   auto const yeastAddition =
      addToRecipe<RecipeAdditionYeast   >(*recipe, *sizedYeast , {2.0, Measurement::Units::numberOf });
   // There used to be a bug where this meant ATTENUATION was written twice
   yeastAddition->setAttenuation_pct(82.0);

   // NB: This doesn't have a boil either
   auto emptyRecipe = makeAndStore<Recipe>("Recipe without ingredients");
   emptyRecipe->setStyle(style);
   emptyRecipe->setMash(mash);

   QByteArray const beerXml = exportEverything();
   QVERIFY(beerXml.contains("<RECIPES>"));
   QString const strictErrors = validate(strictSchemaPath(), beerXml);
   QVERIFY2(strictErrors.isEmpty(), qPrintable(strictErrors));
   // This is a bit of a double-check, as testSchemasConsistent also covers this
   QString const lenientErrors = validate(lenientSchemaPath, beerXml);
   QVERIFY2(lenientErrors.isEmpty(), qPrintable(lenientErrors));

   // Make sure the validation would have found something if there was something to find
   QVERIFY(!validate(strictSchemaPath(), QByteArray{beerXml}.replace("<MISCS>", "<MUSICS>")).isEmpty());
   QVERIFY(!validate(strictSchemaPath(), "<HOPS><HOP><NAME>No other fields</NAME></HOP></HOPS>").isEmpty());
   return;
}

void BeerXmlTests::testSchemasConsistent() {
   QMap<QString, QStringList> strictTags;
   QMap<QString, QStringList> lenientTags;
   XmlSchemaOutline const strictOutline{strictSchemaPath()};
   XmlSchemaOutline const lenientOutline{lenientSchemaPath};
   collectTags( strictOutline.root(), "BEER_XML",  strictTags);
   collectTags(lenientOutline.root(), "BEER_XML", lenientTags);
   QVERIFY(strictTags.contains("RECIPE") && strictTags.contains("MASH_STEP"));

   QStringList problems;
   for (auto record = strictTags.constBegin(); record != strictTags.constEnd(); ++record) {
      for (QString const & tag : record.value()) {
         if (!lenientTags.value(record.key()).contains(tag)) {
            problems.append(QString{"%1 in %2 is only in the strict schema"}.arg(tag, record.key()));
         }
      }
   }
   QVERIFY(UnitTests::noProblems(problems));

   // Quick check that we're reading types correctly
   auto const * const hop = lenientOutline.root().field("HOPS")->record->field("HOP")->record;
   QCOMPARE(lenientOutline.root().field("HOPS")->record->listOf(), QString{"HOP"});
   QVERIFY(hop->listOf().isEmpty());
   QVERIFY(hop->field("NAME")->isRequired);
   auto const alphaType = hop->field("ALPHA")->simpleType;
   QCOMPARE(alphaType->name, QString{"SimplePercentage"});
   QVERIFY(alphaType->minimum == 0.0 && alphaType->maximum == 100.0);
   QVERIFY(hop->field("USE")->simpleType->allowedValues.contains("Dry Hop"));
   return;
}

void BeerXmlTests::testRepairs_data() {
   QTest::addColumn<QString>("beerXml");   // Without the header
   QTest::addColumn<QString>("xPath");     // From inside the root
   QTest::addColumn<QString>("expected");  // Empty if the field should be removed
   QTest::addColumn<bool   >("isReported");

   auto const inRecipe = [](QString const & content) {
      return QString{"<RECIPES><RECIPE><NAME>R</NAME>%1</RECIPE></RECIPES>"}.arg(content);
   };
   auto const inStyle = [](QString const & content) {
      return QString{"<STYLES><STYLE><NAME>S</NAME>%1</STYLE></STYLES>"}.arg(content);
   };
   auto const inHop = [](QString const & content) {
      return QString{"<HOPS><HOP><NAME>H</NAME>%1</HOP></HOPS>"}.arg(content);
   };
   auto const inYeast = [](QString const & content) {
      return QString{"<YEASTS><YEAST><NAME>Y</NAME>%1</YEAST></YEASTS>"}.arg(content);
   };
   auto const inMash = [](QString const & content) {
      return QString{"<MASHS><MASH><NAME>M</NAME>%1</MASH></MASHS>"}.arg(content);
   };
   auto const steps = [&inMash](QStringList const & temperatures) {
      return inMash("<MASH_STEPS><MASH_STEP><STEP_TEMP>" +
                    temperatures.join("</STEP_TEMP></MASH_STEP><MASH_STEP><STEP_TEMP>") +
                    "</STEP_TEMP></MASH_STEP></MASH_STEPS>");
   };
   QString const recipePath{"RECIPES/RECIPE/"};
   QString const stylePath {"STYLES/STYLE/"  };
   QString const hopPath   {"HOPS/HOP/"      };
   QString const yeastPath {"YEASTS/YEAST/"  };
   QString const mashPath  {"MASHS/MASH/"    };
   QString const stepPath  {"MASHS/MASH/MASH_STEPS/MASH_STEP/"};

   //
   // Things that should not be changed
   //
   QTest::newRow("ordinary gravity"    ) << inStyle("<OG_MIN>1.0500000</OG_MIN>") << stylePath + "OG_MIN" << "1.0500000" << false;
   QTest::newRow("enum with comment"   ) << inHop("<TYPE>Aroma<!--Flavor--></TYPE>") << hopPath + "TYPE" << "Aroma<!--Flavor-->" << false;
   QTest::newRow("consistent display"  ) << inStyle("<OG_MIN>1.050</OG_MIN><DISPLAY_OG_MIN>12.4 Plato</DISPLAY_OG_MIN>") << stylePath + "OG_MIN" << "1.050" << false;
   QTest::newRow("notes with spaces"   ) << inHop("<NOTES> a\n b </NOTES>") << hopPath + "NOTES" << " a\n b " << false;
   QTest::newRow("notes that say none" ) << inHop("<NOTES>None</NOTES>") << hopPath + "NOTES" << "None" << false;
   QTest::newRow("yield of one percent") << "<FERMENTABLES><FERMENTABLE><NAME>F</NAME><YIELD>1</YIELD></FERMENTABLE></FERMENTABLES>" << "FERMENTABLES/FERMENTABLE/YIELD" << "1" << false;
   QTest::newRow("yield of zero"       ) << "<FERMENTABLES><FERMENTABLE><NAME>F</NAME><YIELD>0</YIELD></FERMENTABLE></FERMENTABLES>" << "FERMENTABLES/FERMENTABLE/YIELD" << "0" << false;
   QTest::newRow("mash in Celsius"     ) << steps({"50", "67.5", "78"}) << stepPath + "STEP_TEMP" << "50|67.5|78" << false;
   QTest::newRow("kveik in Celsius"    ) << inYeast("<MAX_TEMPERATURE>44</MAX_TEMPERATURE>") << yeastPath + "MAX_TEMPERATURE" << "44" << false;

   //
   // Specific gravity -- same as when the user types a value in the UI, unless the display field says something different
   //
   QTest::newRow("gravity points"      ) << inStyle("<OG_MIN>13</OG_MIN>"    ) << stylePath + "OG_MIN" << "1.013" << true;
   QTest::newRow("gravity missing dot" ) << inStyle("<OG_MIN>1053.0</OG_MIN>") << stylePath + "OG_MIN" << "1.053" << true;
   QTest::newRow("gravity of zero"     ) << inStyle("<OG_MIN>0</OG_MIN>"     ) << stylePath + "OG_MIN" << "" << false;
   QTest::newRow("gravity negative"    ) << inStyle("<OG_MIN>-5</OG_MIN>"    ) << stylePath + "OG_MIN" << "" << true;
   QTest::newRow("gravity in Plato"    ) << inStyle("<OG_MIN>12.4</OG_MIN><DISPLAY_OG_MIN>12.4 Plato</DISPLAY_OG_MIN>") << stylePath + "OG_MIN[starts-with(., '1.05')]/../NAME" << "S" << true;
   QTest::newRow("low gravity in Plato") << inStyle("<FG_MIN>1.8</FG_MIN><DISPLAY_FG_MIN>1.8 Plato</DISPLAY_FG_MIN>") << stylePath + "FG_MIN[starts-with(., '1.007')]/../NAME" << "S" << true;
   QTest::newRow("gravity display SG"  ) << inStyle("<OG_MIN>1.05</OG_MIN><DISPLAY_OG_MIN>1.050 SG</DISPLAY_OG_MIN>") << stylePath + "OG_MIN" << "1.05" << false;
   // We calculate these, so no point in bothering the user
   QTest::newRow("recipe gravity"      ) << inRecipe("<OG>13</OG>") << recipePath + "OG" << "1.013" << false;

   //
   // Temperature
   //
   QTest::newRow("mash in Fahrenheit"  ) << steps({"104", "152", "168"}) << stepPath + "STEP_TEMP" << "40|66.667|75.556" << true;
   QTest::newRow("mash, display in F"  ) << inMash("<MASH_STEPS><MASH_STEP><STEP_TEMP>95</STEP_TEMP><DISPLAY_STEP_TEMP>95.0 F</DISPLAY_STEP_TEMP></MASH_STEP></MASH_STEPS>") << stepPath + "STEP_TEMP" << "35" << true;
   QTest::newRow("odd end temperature" ) << inMash("<MASH_STEPS><MASH_STEP><STEP_TEMP>74</STEP_TEMP><END_TEMP>111</END_TEMP></MASH_STEP></MASH_STEPS>") << stepPath + "*" << "74" << true;
   QTest::newRow("grain stays Celsius" ) << inMash("<GRAIN_TEMP>22</GRAIN_TEMP><SPARGE_TEMP>168</SPARGE_TEMP>") << mashPath + "GRAIN_TEMP" << "22" << false;
   QTest::newRow("sparge Fahrenheit"   ) << inMash("<GRAIN_TEMP>22</GRAIN_TEMP><SPARGE_TEMP>167</SPARGE_TEMP>") << mashPath + "SPARGE_TEMP" << "75" << false;
   QTest::newRow("yeast in Fahrenheit" ) << inYeast("<MIN_TEMPERATURE>50</MIN_TEMPERATURE><MAX_TEMPERATURE>59</MAX_TEMPERATURE>") << yeastPath + "*[contains(name(), 'TEMPERATURE')]" << "10|15" << true;
   QTest::newRow("temperature unit"    ) << inYeast(QString::fromUtf8("<MAX_TEMPERATURE>68 °F</MAX_TEMPERATURE>")) << yeastPath + "MAX_TEMPERATURE" << "20" << true;
   QTest::newRow("ridiculous temp"     ) << inYeast("<MAX_TEMPERATURE>999</MAX_TEMPERATURE>") << yeastPath + "MAX_TEMPERATURE" << "" << true;

   //
   // Other quantities
   //
   QTest::newRow("volume with unit"    ) << inRecipe("<BATCH_SIZE>5 gal</BATCH_SIZE>") << recipePath + "BATCH_SIZE" << "18.92705892" << true;
   QTest::newRow("volume same unit"    ) << inRecipe("<BATCH_SIZE>20 L</BATCH_SIZE>") << recipePath + "BATCH_SIZE" << "20" << false;
   QTest::newRow("volume display gal"  ) << inRecipe("<BATCH_SIZE>5</BATCH_SIZE><DISPLAY_BATCH_SIZE>5.0 gal</DISPLAY_BATCH_SIZE>") << recipePath + "BATCH_SIZE" << "18.92705892" << true;
   QTest::newRow("unknown unit"        ) << inRecipe("<BATCH_SIZE>20 firkins</BATCH_SIZE>") << recipePath + "BATCH_SIZE" << "" << true;
   QTest::newRow("time in days"        ) << inHop("<TIME>7 days</TIME>") << hopPath + "TIME" << "10080" << true;
   QTest::newRow("pH missing dot"      ) << inMash("<PH>54</PH>") << mashPath + "PH" << "5.4" << false;
   QTest::newRow("pH of zero"          ) << inMash("<PH>0</PH>") << mashPath + "PH" << "" << false;
   QTest::newRow("specific heat in SI" ) << inMash("<TUN_SPECIFIC_HEAT>1255.2</TUN_SPECIFIC_HEAT>") << mashPath + "TUN_SPECIFIC_HEAT" << "0.3" << true;
   QTest::newRow("fraction not percent") << inRecipe("<EFFICIENCY>0.72</EFFICIENCY>") << recipePath + "EFFICIENCY" << "72" << true;
   QTest::newRow("percent sign"        ) << inHop("<ALPHA>5.5%</ALPHA>") << hopPath + "ALPHA" << "5.5" << false;
   QTest::newRow("percent too big"     ) << inHop("<ALPHA>550</ALPHA>") << hopPath + "ALPHA" << "" << true;

   //
   // Number formats
   //
   QTest::newRow("decimal comma"       ) << inHop("<ALPHA>5,5</ALPHA>") << hopPath + "ALPHA" << "5.5" << false;
   QTest::newRow("thousands separator" ) << inHop("<TIME>1,440.0</TIME>") << hopPath + "TIME" << "1440" << false;
   QTest::newRow("scientific notation" ) << inHop("<AMOUNT>2.5E-2</AMOUNT>") << hopPath + "AMOUNT" << "0.025" << false;
   QTest::newRow("stray character"     ) << inStyle("<CARB_MAX>2.4></CARB_MAX>") << stylePath + "CARB_MAX" << "2.4" << false;
   QTest::newRow("not a number at all" ) << inHop("<ALPHA>banana</ALPHA>") << hopPath + "ALPHA" << "" << true;
   for (QString const placeholder : {"", " ", "-", "NaN", "N/A", "unknown", "null"}) {
      QTest::newRow(qPrintable(QString{"placeholder '%1'"}.arg(placeholder))) <<
         inHop(QString{"<ALPHA>%1</ALPHA>"}.arg(placeholder)) << hopPath + "ALPHA" << "" << false;
   }

   //
   // Fields with a fixed set of values
   //
   QTest::newRow("lower case boolean"  ) << inRecipe("<FORCED_CARBONATION>true</FORCED_CARBONATION>") << recipePath + "FORCED_CARBONATION" << "TRUE" << false;
   QTest::newRow("boolean yes"         ) << inRecipe("<FORCED_CARBONATION>Yes</FORCED_CARBONATION>") << recipePath + "FORCED_CARBONATION" << "TRUE" << false;
   QTest::newRow("boolean 0"           ) << inRecipe("<FORCED_CARBONATION>0</FORCED_CARBONATION>") << recipePath + "FORCED_CARBONATION" << "FALSE" << false;
   QTest::newRow("enum wrong case"     ) << inYeast("<FLOCCULATION>medium</FLOCCULATION>") << yeastPath + "FLOCCULATION" << "Medium" << false;
   QTest::newRow("enum missing space"  ) << inHop("<USE>DryHop</USE>") << hopPath + "USE" << "Dry Hop" << false;
   QTest::newRow("enum synonym"        ) << inHop("<USE>Hop Stand</USE>") << hopPath + "USE" << "Aroma" << false;
   QTest::newRow("enum not in BeerXML" ) << inHop("<FORM>Extract</FORM>") << hopPath + "FORM" << "Pellet<!--Extract-->" << false;
   QTest::newRow("yeast type weizen"   ) << inYeast("<TYPE>Weizen</TYPE>") << yeastPath + "TYPE" << "Wheat" << false;
   QTest::newRow("yeast type other"    ) << inYeast("<TYPE>Other</TYPE>") << yeastPath + "TYPE" << "Ale<!--Other-->" << false;
   QTest::newRow("enum not recognised" ) << inHop("<USE>Garnish</USE>") << hopPath + "USE" << "" << true;

   //
   // Structure
   //
   QTest::newRow("unknown tag"         ) << inHop("<FOO>bar</FOO><ALPHA>5</ALPHA>") << hopPath + "*" << "H|5" << false;
   QTest::newRow("error after unknown" ) << inHop("<FOO>bar</FOO><ALPHA>banana</ALPHA>") << hopPath + "*" << "H" << true;
   QTest::newRow("tag in wrong case"   ) << "<Hops><Hop><Name>H</Name></Hop></Hops>" << hopPath + "NAME" << "H" << false;
   QTest::newRow("no record set"       ) << "<HOP><NAME>H1</NAME></HOP><HOP><NAME>H2</NAME></HOP>" << hopPath + "NAME" << "H1|H2" << false;
   QTest::newRow("no set in recipe"    ) << inRecipe("<HOP><NAME>H1</NAME></HOP><HOP><NAME>H2</NAME></HOP>") << recipePath + hopPath + "NAME" << "H1|H2" << false;
   QTest::newRow("root element"        ) << "<BeerXML><HOPS><HOP><NAME>H</NAME></HOP></HOPS></BeerXML>" << hopPath + "NAME" << "H" << false;
   QTest::newRow("namespace"           ) << "<HOPS xmlns=\"http://example.com/\" id=\"1\"><HOP><NAME>H</NAME></HOP></HOPS>" << hopPath + "NAME" << "H" << false;
   QTest::newRow("two lots of hops"    ) << inRecipe("<HOPS><HOP><NAME>H1</NAME></HOP></HOPS><HOPS><HOP><NAME>H2</NAME></HOP></HOPS>") << recipePath + hopPath + "NAME" << "H1|H2" << false;
   QTest::newRow("duplicate field"     ) << inHop("<ALPHA>5</ALPHA><ALPHA>6</ALPHA>") << hopPath + "ALPHA" << "5" << false;
   QTest::newRow("tags inside notes"   ) << inHop("<NOTES>Very <b>hoppy</b><br/></NOTES>") << hopPath + "NOTES" << "Very hoppy" << false;
   QTest::newRow("stray text"          ) << "<HOPS>oops<HOP><NAME>H</NAME></HOP></HOPS>" << hopPath + "NAME" << "H" << false;

   //
   // Missing or odd names and types
   //
   QTest::newRow("no name"             ) << "<HOPS><HOP><ALPHA>5</ALPHA></HOP></HOPS>" << hopPath + "NAME" << "Unnamed" << true;
   QTest::newRow("name with newline"   ) << "<HOPS><HOP><NAME>\n  A\n  B\n</NAME></HOP></HOPS>" << hopPath + "NAME" << "A B" << false;
   QTest::newRow("style without name"  ) << inRecipe("<STYLE><NAME></NAME><OG_MIN>0</OG_MIN></STYLE>") << recipePath + "STYLE/NAME" << "" << false;
   QTest::newRow("no recipe type"      ) << inRecipe("") << recipePath + "TYPE" << "All Grain" << false;
   QTest::newRow("vague recipe type"   ) << "<RECIPES><RECIPE><NAME>R</NAME><TYPE>Beer</TYPE></RECIPE></RECIPES>" << recipePath + "TYPE" << "All Grain" << false;
   QTest::newRow("SRM is not Lovibond" ) << "<FERMENTABLES><FERMENTABLE><NAME>F</NAME><COLOR>60</COLOR><DISPLAY_COLOR>60.0 SRM</DISPLAY_COLOR></FERMENTABLE></FERMENTABLES>" << "FERMENTABLES/FERMENTABLE/COLOR" << "60" << false;
   QTest::newRow("color in EBC"        ) << inStyle("<COLOR_MIN>25</COLOR_MIN><DISPLAY_COLOR_MIN>25 EBC</DISPLAY_COLOR_MIN>") << stylePath + "COLOR_MIN" << "12.7" << true;
   QTest::newRow("no type but extract" ) << inRecipe("<FERMENTABLES><FERMENTABLE><NAME>F</NAME><TYPE>Dry Extract</TYPE></FERMENTABLE></FERMENTABLES>") << recipePath + "TYPE" << "Extract" << false;

   //
   // Amounts in recipes.  (More on this in testAmounts.)
   //
   QTest::newRow("packet of yeast"     ) << inRecipe("<YEASTS><YEAST><NAME>Y</NAME><AMOUNT>1</AMOUNT><DISPLAY_AMOUNT>1 pkg</DISPLAY_AMOUNT></YEAST></YEASTS>") << recipePath + yeastPath + "UNIT" << "number_of" << false;
   QTest::newRow("yeast in ml"         ) << inRecipe("<YEASTS><YEAST><NAME>Y</NAME><AMOUNT>0.125</AMOUNT><DISPLAY_AMOUNT>1 pkg</DISPLAY_AMOUNT></YEAST></YEASTS>") << recipePath + yeastPath + "UNIT" << "" << false;
   QTest::newRow("whole dry yeast"     ) << inRecipe("<YEASTS><YEAST><NAME>Y</NAME><FORM>Dry</FORM><AMOUNT>2</AMOUNT></YEAST></YEASTS>") << recipePath + yeastPath + "UNIT" << "number_of" << true;
   QTest::newRow("starter"             ) << inRecipe("<YEASTS><YEAST><NAME>Y</NAME><FORM>Liquid</FORM><AMOUNT>2</AMOUNT></YEAST></YEASTS>") << recipePath + yeastPath + "UNIT" << "" << false;
   QTest::newRow("hop in ounces"       ) << inRecipe("<HOPS><HOP><NAME>H</NAME><AMOUNT>2</AMOUNT><DISPLAY_AMOUNT>2.00 oz</DISPLAY_AMOUNT></HOP></HOPS>") << recipePath + hopPath + "AMOUNT" << "0.056699046" << true;
   return;
}

void BeerXmlTests::testRepairs() {
   QFETCH(QString, beerXml);
   QFETCH(QString, xPath);
   QFETCH(QString, expected);
   QFETCH(bool   , isReported);

   RepairedDocument document{xmlHeader + beerXml.toUtf8()};
   QCOMPARE(document.values(xPath), expected);
   QVERIFY2(document.message().contains(QChar{0x26A0}) == isReported, qPrintable(document.message()));
   // Whatever we did, the result should be something that we can read in
   QString const errors = document.validate();
   QVERIFY2(errors.isEmpty(), qPrintable(errors));
   return;
}

void BeerXmlTests::testNoRepairsToOwnFiles() {
   QString message;
   QVERIFY2(importDefaultRecipes(message), qPrintable(message));
   // The first file of default content is BeerXML, so check that too
   QVERIFY2(!message.contains(QChar{0x26A0}), qPrintable(message));

   RepairedDocument const document{exportEverything()};
   QVERIFY2(!document.message().contains(QChar{0x26A0}), qPrintable(document.message()));
   return;
}

void BeerXmlTests::testAmounts() {
   auto const misc = [](QString const & name, QString const & fields) {
      return QString{
         "<MISC><NAME>%1</NAME><VERSION>1</VERSION><TYPE>Other</TYPE><USE>Boil</USE><TIME>5</TIME>%2</MISC>\n"
      }.arg(name, fields);
   };
   auto const yeast = [](QString const & name, QString const & fields) {
      return QString{
         "<YEAST><NAME>%1</NAME><VERSION>1</VERSION><TYPE>Ale</TYPE><FORM>Liquid</FORM>%2</YEAST>\n"
      }.arg(name, fields);
   };
   ImportResult const result = importXml(makeRecipeXml(
      "Amounts",
      "<MISCS>" +
         misc("Misc by weight"      , "<AMOUNT>0.010</AMOUNT><AMOUNT_IS_WEIGHT>TRUE</AMOUNT_IS_WEIGHT>"          ) +
         misc("Misc by volume"      , "<AMOUNT>0.020</AMOUNT><AMOUNT_IS_WEIGHT>FALSE</AMOUNT_IS_WEIGHT>"         ) +
         misc("Misc unspecified"    , "<AMOUNT>0.030</AMOUNT>"                                                   ) +
         misc("Misc display weight" , "<AMOUNT>0.040</AMOUNT><DISPLAY_AMOUNT>40.0 g</DISPLAY_AMOUNT>"            ) +
         misc("Misc in grams"       , "<AMOUNT>50</AMOUNT><DISPLAY_AMOUNT>50 g</DISPLAY_AMOUNT>"                 ) +
         misc("Misc items"          , "<AMOUNT>3</AMOUNT><DISPLAY_AMOUNT>3.0 items</DISPLAY_AMOUNT>"             ) +
      "</MISCS><YEASTS>" +
         yeast("Yeast by volume"    , "<AMOUNT>0.125</AMOUNT><DISPLAY_AMOUNT>125 ml</DISPLAY_AMOUNT>"
                                      "<AMOUNT_IS_WEIGHT>FALSE</AMOUNT_IS_WEIGHT>"                               ) +
         yeast("Yeast by weight"    , "<AMOUNT>0.0115</AMOUNT><AMOUNT_IS_WEIGHT>true</AMOUNT_IS_WEIGHT>"         ) +
         yeast("Yeast packets"      , "<AMOUNT>2</AMOUNT><DISPLAY_AMOUNT>2 pkg</DISPLAY_AMOUNT>"                 ) +
      "</YEASTS>"
   ));
   QVERIFY2(result.succeeded, qPrintable(result.message));
   auto const recipe = findByName<Recipe>("Amounts");
   QVERIFY(recipe);

   struct Expected {
      double                    quantity;
      Measurement::Unit const * unit;
   };
   QMap<QString, Expected> const expectedAmounts {
      {"Misc by weight"     , {0.010 , &Measurement::Units::kilograms}},
      {"Misc by volume"     , {0.020 , &Measurement::Units::liters   }},
      // The BeerXML standard says volume is the default
      {"Misc unspecified"   , {0.030 , &Measurement::Units::liters   }},
      {"Misc display weight", {0.040 , &Measurement::Units::kilograms}},
      {"Misc in grams"      , {0.050 , &Measurement::Units::kilograms}},
      {"Misc items"         , {3.0   , &Measurement::Units::numberOf }},
      {"Yeast by volume"    , {0.125 , &Measurement::Units::liters   }},
      {"Yeast by weight"    , {0.0115, &Measurement::Units::kilograms}},
      {"Yeast packets"      , {2.0   , &Measurement::Units::numberOf }},
   };
   QStringList problems;
   int numChecked = 0;
   auto const check = [&](QString const & name, Measurement::Amount const & amount) {
      auto const expected = expectedAmounts.constFind(name);
      if (expected == expectedAmounts.constEnd()) {
         problems.append(QString{"Unexpected ingredient %1"}.arg(name));
         return;
      }
      ++numChecked;
      if (amount.unit != expected->unit || !fuzzyComp(amount.quantity, expected->quantity, 0.000001)) {
         problems.append(QString{"%1 is %2 %3"}.arg(name).arg(amount.quantity).arg(amount.unit->getDisplayAbbreviation()));
      }
      return;
   };
   auto const checkAll = [&](Recipe const & recipeToCheck) {
      numChecked = 0;
      for (auto const & addition : recipeToCheck. miscAdditions()) { check(addition->misc() ->name(), addition->amount()); }
      for (auto const & addition : recipeToCheck.yeastAdditions()) { check(addition->yeast()->name(), addition->amount()); }
      return;
   };
   checkAll(*recipe);
   QVERIFY(UnitTests::noProblems(problems));
   QCOMPARE(numChecked, expectedAmounts.size());

   //
   // Same again after exporting and importing
   //
   QByteArray exported = exportOne(*recipe);
   QVERIFY2(exported.contains("<DISPLAY_AMOUNT>2 pkg</DISPLAY_AMOUNT>"), exported.constData());
   ImportResult const secondResult = importXml(exported.replace("<NAME>Amounts</NAME>", "<NAME>Amounts again</NAME>"));
   QVERIFY2(secondResult.succeeded, qPrintable(secondResult.message));
   QVERIFY(findByName<Recipe>("Amounts again"));
   checkAll(*findByName<Recipe>("Amounts again"));
   QVERIFY(UnitTests::noProblems(problems));
   QCOMPARE(numChecked, expectedAmounts.size());

   //
   // If we know the size of the packet then we use it to give a sensible amount
   //
   auto const yeastWithPacketSize = findByName<Yeast>("Yeast packets");
   QVERIFY(yeastWithPacketSize);
   yeastWithPacketSize->setPacketSize(Measurement::Amount{11.5, Measurement::Units::grams});
   QByteArray const exportedWithSize = exportOne(*recipe);
   QVERIFY2(exportedWithSize.contains("<AMOUNT>0.023</AMOUNT>") &&
            exportedWithSize.contains("<DISPLAY_AMOUNT>2 pkg</DISPLAY_AMOUNT>") &&
            !exportedWithSize.contains("<UNIT>number_of</UNIT>\n      <STAGE>add_to_fermentation"),
            exportedWithSize.constData());
   return;
}

void BeerXmlTests::testRoundTripDetails() {
   QString const folderPath{"/Пиво/Ø & Å"};
   auto hop = std::make_shared<Hop>("Round trip hop");
   hop->setType(Hop::Type::AromaAndFlavor);
   hop->setForm(Hop::Form::Extract);
   hop->setContainedInFolderPath(folderPath);
   ObjectStoreWrapper::insert(hop);
   auto yeast = std::make_shared<Yeast>("Round trip yeast");
   yeast->setType(Yeast::Type::Kveik);
   yeast->setFlocculation(Yeast::Flocculation::VeryLow);
   ObjectStoreWrapper::insert(yeast);
   auto fermentable = std::make_shared<Fermentable>("Round trip fermentable");
   fermentable->setType(Fermentable::Type::Honey);
   fermentable->setFineGrindYield_pct(75.0);
   ObjectStoreWrapper::insert(fermentable);

   QByteArray exported = Exporter{}.add(QList<Hop         const *>{hop        .get()})
                                   .add(QList<Yeast       const *>{yeast      .get()})
                                   .add(QList<Fermentable const *>{fermentable.get()}).contents();
   for (char const ch : exported) {
      QVERIFY2(static_cast<unsigned char>(ch) < 0x80, "Non-ASCII character in exported file");
   }

   ImportResult const result = importXml(exported.replace("Round trip", "Returned"), "/Imported");
   QVERIFY2(result.succeeded, qPrintable(result.message));
   auto const newHop         = findByName<Hop        >("Returned hop"        );
   auto const newYeast       = findByName<Yeast      >("Returned yeast"      );
   auto const newFermentable = findByName<Fermentable>("Returned fermentable");
   QVERIFY(newHop && newYeast && newFermentable);
   QVERIFY(newHop->type() == Hop::Type::AromaAndFlavor);
   QVERIFY(newHop->form() == Hop::Form::Extract);
   QVERIFY2(newHop->containedInFolderPath().endsWith("Imported" + folderPath), qPrintable(newHop->containedInFolderPath()));
   QVERIFY(newYeast->type() == Yeast::Type::Kveik);
   QVERIFY(newYeast->flocculation() == Yeast::Flocculation::VeryLow);
   QVERIFY(newFermentable->type() == Fermentable::Type::Honey);

   // For notes, all the text should be read, regardless of how it is written
   ImportResult const notesResult = importXml(
      xmlHeader + "<HOPS><HOP><NAME>Hop with CDATA</NAME><NOTES>\n<![CDATA[Citrus & <pine>]]> <!-- hello -->flavor</NOTES></HOP></HOPS>"
   );
   QVERIFY2(notesResult.succeeded, qPrintable(notesResult.message));
   QVERIFY(findByName<Hop>("Hop with CDATA"));
   QCOMPARE(findByName<Hop>("Hop with CDATA")->notes(), QString{"\nCitrus & <pine> flavor"});
   return;
}

void BeerXmlTests::testSupplier() {
   auto const fermentable = [](QString const & name, QString const & fields) {
      return QString{
         "<FERMENTABLE><NAME>%1</NAME><VERSION>1</VERSION><TYPE>Grain</TYPE><AMOUNT>0</AMOUNT><YIELD>80</YIELD>"
         "<COLOR>3</COLOR>%2</FERMENTABLE>"
      }.arg(name, fields);
   };
   ImportResult const result = importXml(
      xmlHeader + QString{"<FERMENTABLES>%1%2%3%4</FERMENTABLES>"}.arg(
         fermentable("Supplier only"     , "<SUPPLIER>Maltster A</SUPPLIER>"),
         fermentable("Empty producer"    , "<SUPPLIER>Maltster B</SUPPLIER><PRODUCER></PRODUCER>"),
         fermentable("Producer second"   , "<SUPPLIER>Shop</SUPPLIER><PRODUCER>Maltster C</PRODUCER>"),
         fermentable("Producer first"    , "<PRODUCER>Maltster D</PRODUCER><SUPPLIER>Shop</SUPPLIER>")
      ).toUtf8()
   );
   QVERIFY2(result.succeeded, qPrintable(result.message));
   for (auto const & [name, expected] : std::initializer_list<std::pair<QString, QString>>{
           {"Supplier only"  , "Maltster A"},
           {"Empty producer" , "Maltster B"},
           {"Producer second", "Maltster C"},
           {"Producer first" , "Maltster D"}}) {
      auto const imported = findByName<Fermentable>(name);
      QVERIFY2(imported, qPrintable(name));
      QCOMPARE(imported->producer(), expected);
   }

   // Other programs only know about SUPPLIER, so we should write that as well as our own PRODUCER
   QByteArray const exported =
      Exporter{}.add(QList<Fermentable const *>{findByName<Fermentable>("Producer first").get()}).contents();
   QVERIFY2(exported.contains("<SUPPLIER>Maltster D</SUPPLIER>"), exported.constData());
   QVERIFY2(exported.contains("<PRODUCER>Maltster D</PRODUCER>"), exported.constData());
   return;
}

void BeerXmlTests::testPreprocessor_data() {
   QTest::addColumn<QByteArray>("contents");
   QTest::addColumn<QString   >("expectedName");

   QString const header  {"<?xml version=\"1.0\" encoding=\"%1\"?>\n"};
   QString const hop     {"<HOPS><HOP><NAME>%1</NAME></HOP></HOPS>\n"};
   QString const accented{QString::fromUtf8("Žatec Kölsch ½")};
   QString const latin1  {QString::fromUtf8("Kölsch ½")};

   auto const encode = [](QStringConverter::Encoding const encoding, bool const writeBom, QString const & text) {
      QStringEncoder encoder{encoding, writeBom ? QStringConverter::Flag::WriteBom : QStringConverter::Flag::Default};
      return QByteArray{encoder(text)};
   };

   QTest::newRow("UTF-8"                ) << (header.arg("UTF-8") + hop.arg(accented)).toUtf8() << accented;
   QTest::newRow("UTF-8 with BOM"       ) << "\xEF\xBB\xBF" + (header.arg("UTF-8") + hop.arg(accented)).toUtf8() << accented;
   QTest::newRow("UTF-8, says Latin-1"  ) << (header.arg("ISO-8859-1") + hop.arg(accented)).toUtf8() << accented;
   QTest::newRow("UTF-8, says UTF-16"   ) << (header.arg("utf-16") + hop.arg(accented)).toUtf8() << accented;
   QTest::newRow("UTF-8, says System"   ) << (header.arg("System") + hop.arg(accented)).toUtf8() << accented;
   QTest::newRow("Latin-1"              ) << (header.arg("ISO-8859-1") + hop.arg(latin1)).toLatin1() << latin1;
   QTest::newRow("Latin-1, says UTF-8"  ) << (header.arg("UTF-8") + hop.arg(latin1)).toLatin1() << latin1;
   QTest::newRow("Latin-1, no encoding" ) << ("<?xml version=\"1.0\"?>\n" + hop.arg(latin1)).toLatin1() << latin1;
   QTest::newRow("UTF-16 with BOM"      ) << encode(QStringConverter::Utf16, true, header.arg("UTF-16") + hop.arg(accented)) << accented;
   QTest::newRow("UTF-16 without BOM"   ) << encode(QStringConverter::Utf16LE, false, header.arg("UTF-16") + hop.arg(accented)) << accented;
   // In Windows-1252, 0x92 is a right single quote and 0x8E is Ž.  They are not valid characters in ISO-8859-1.
   QTest::newRow("Windows-1252"         ) << header.arg("Windows-1252").toLatin1() + hop.arg("%1").toLatin1().replace("%1", "Brewer\x92s \x8E") << QString::fromUtf8("Brewer’s Ž");
   QTest::newRow("1252, says Latin-1"   ) << header.arg("ISO-8859-1").toLatin1() + hop.arg("%1").toLatin1().replace("%1", "Brewer\x92s \x8E") << QString::fromUtf8("Brewer’s Ž");
   // In ISO-8859-2, 0xAE is Ž
   QTest::newRow("ISO-8859-2"           ) << header.arg("ISO-8859-2").toLatin1() + hop.arg("%1").toLatin1().replace("%1", "\xAE""atec") << QString::fromUtf8("Žatec");

   QTest::newRow("no XML declaration"   ) << hop.arg(accented).toUtf8() << accented;
   QTest::newRow("blank line at start"  ) << ("\n  \n" + header.arg("UTF-8") + hop.arg(accented)).toUtf8() << accented;
   QTest::newRow("comment at start"     ) << ("<!-- Hello -->\n" + header.arg("UTF-8") + hop.arg(accented)).toUtf8() << accented;
   QTest::newRow("all on one line"      ) << (header.arg("UTF-8").trimmed() + hop.arg(accented)).toUtf8() << accented;
   QTest::newRow("DOCTYPE"              ) << (header.arg("UTF-8") + "<!DOCTYPE HOPS [\n<!ENTITY beer \"ale\">\n]>\n" + hop.arg(accented)).toUtf8() << accented;
   QTest::newRow("two files joined"     ) << (header.arg("UTF-8") + "<HOPS></HOPS>\n" + header.arg("UTF-8") + hop.arg(accented)).toUtf8() << accented;

   auto const withName = [&](QByteArray const & name) {
      return (header.arg("UTF-8") + hop).toUtf8().replace("%1", name);
   };
   QTest::newRow("HTML entities"        ) << withName("K&ouml;lsch &amp; Bi&egrave;re&nbsp;&frac12;") << QString::fromUtf8("Kölsch & Bière\u00A0½");
   QTest::newRow("bare ampersand"       ) << withName("Hop & Glory") << "Hop & Glory";
   QTest::newRow("unknown entity"       ) << withName("Hop &foo; Glory") << "Hop &foo; Glory";
   QTest::newRow("numeric references"   ) << withName("&#381;atec &#x17D;atec &#128512;") << QString::fromUtf8("Žatec Žatec 😀");
   QTest::newRow("1252 references"      ) << withName("Brewer&#146;s") << QString::fromUtf8("Brewer’s");
   QTest::newRow("control characters"   ) << withName("Fu\x01gg\x0Ble&#2;") << "Fuggle";
   QTest::newRow("less than sign"       ) << withName("Hop < 5%") << "Hop < 5%";
   QTest::newRow("CDATA"                ) << withName("<![CDATA[Hop & <Glory>]]>") << "Hop & <Glory>";
   QTest::newRow("bad comment"          ) << withName("Fuggle<!-- a -- b --->") << "Fuggle";
   return;
}

void BeerXmlTests::testPreprocessor() {
   QFETCH(QByteArray, contents);
   QFETCH(QString   , expectedName);

   auto const documentData = BeerXmlPreprocessor::preprocess(contents);
   QVERIFY(documentData);
   XmlErrorHandler errorHandler;
   try {
      XmlDocument document{*documentData, "test", &errorHandler};
      auto const names = document.xPathResult(*xmlDocGetRootElement(document.get()), "HOPS/HOP/NAME");
      QCOMPARE(names.numNodes(), std::size_t{1});
      QCOMPARE(XmlLibHelpers::textContent(*names.node(0)), expectedName);
   } catch (std::runtime_error const & error) {
      QFAIL(qPrintable(errorHandler.getErrors()));
   }
   return;
}

void BeerXmlTests::testUnreadableFiles() {
   {
      QString message;
      QTextStream messageStream{&message};
      QVERIFY(!BeerXML::getInstance().importFromXML("", "/no/such/file.xml", messageStream));
      messageStream.flush();
      QVERIFY2(message.contains("/no/such/file.xml"), qPrintable(message));
   }
   for (QByteArray const contents : {"", "{\"beerjson\": {}}", "Dear Sir"}) {
      ImportResult const result = importXml(contents);
      QVERIFY2(!result.succeeded && result.message.contains("not a BeerXML file"), qPrintable(result.message));
   }
   {
      // Something that is XML but not BeerXML
      ImportResult const result = importXml("<?xml version=\"1.0\"?>\n<shopping><list>Eggs</list></shopping>\n");
      QVERIFY(!result.succeeded);
      QVERIFY2(result.message.contains("recognisable data"), qPrintable(result.message));
   }
   {
      // Line numbers in error messages need to match the file
      ImportResult const result = importXml(
         "<?xml version=\"1.0\"?>\n<HOPS>\n<HOP>\n<NAME>Unclosed</NAME>\n</HOPS>\n"
      );
      QVERIFY(!result.succeeded);
      QVERIFY2(result.message.contains("line 5"), qPrintable(result.message));
   }
   {
      // Same applies to the messages about corrections
      ImportResult const result = importXml(
         "<?xml version=\"1.0\"?>\n<HOPS>\n<HOP>\n<NAME>Fruity</NAME>\n<ALPHA>banana</ALPHA>\n</HOP>\n</HOPS>\n"
      );
      QVERIFY2(result.succeeded, qPrintable(result.message));
      QVERIFY2(result.message.contains(QString::fromUtf8("line 5, HOP “Fruity”: ALPHA banana")),
               qPrintable(result.message));
   }
   return;
}

void BeerXmlTests::testMissingFields() {
   //
   // We should be able to read a file with almost nothing in it
   //
   ImportResult const result = importXml(
      xmlHeader +
      "<HOPS><HOP><NAME>Bare hop</NAME></HOP></HOPS>\n"
      "<FERMENTABLES><FERMENTABLE><NAME>Bare fermentable</NAME></FERMENTABLE></FERMENTABLES>\n"
      "<YEASTS><YEAST><NAME>Bare yeast</NAME></YEAST></YEASTS>\n"
      "<MISCS><MISC><NAME>Bare misc</NAME></MISC></MISCS>\n"
      "<WATERS><WATER><NAME>Bare water</NAME></WATER></WATERS>\n"
      "<STYLES><STYLE><NAME>Bare style</NAME></STYLE></STYLES>\n"
      "<EQUIPMENTS><EQUIPMENT><NAME>Bare equipment</NAME></EQUIPMENT></EQUIPMENTS>\n"
      "<MASHS><MASH><NAME>Bare mash</NAME></MASH></MASHS>\n"
      "<RECIPES>\n"
      "<RECIPE><NAME>Bare recipe</NAME></RECIPE>\n"
      "<RECIPE><NAME>Recipe with bare ingredients</NAME>\n"
      "<HOPS><HOP><NAME>Another bare hop</NAME></HOP></HOPS>\n"
      "<FERMENTABLES><FERMENTABLE><NAME>Another bare fermentable</NAME></FERMENTABLE></FERMENTABLES>\n"
      "<YEASTS><YEAST><NAME>Another bare yeast</NAME></YEAST></YEASTS>\n"
      "<MISCS><MISC><NAME>Another bare misc</NAME></MISC></MISCS>\n"
      "<STYLE><NAME>Another bare style</NAME></STYLE><EQUIPMENT><NAME>Another bare equipment</NAME></EQUIPMENT>\n"
      "<MASH><MASH_STEPS><MASH_STEP></MASH_STEP><MASH_STEP/></MASH_STEPS></MASH></RECIPE>\n"
      "<RECIPE><NAME>Recipe with empty tags</NAME><HOPS/><FERMENTABLES></FERMENTABLES><MASH/><STYLE/></RECIPE>\n"
      "</RECIPES>\n"
   );
   QVERIFY2(result.succeeded, qPrintable(result.message));
   QVERIFY(findByName<Recipe>("Bare recipe"));
   QVERIFY(findByName<Recipe>("Recipe with empty tags"));
   auto const recipe = findByName<Recipe>("Recipe with bare ingredients");
   QVERIFY(recipe);
   QCOMPARE(recipe->        hopAdditions().size(), 1);
   QCOMPARE(recipe->fermentableAdditions().size(), 1);
   QCOMPARE(recipe->      yeastAdditions().size(), 1);
   QCOMPARE(recipe->       miscAdditions().size(), 1);
   QCOMPARE(recipe->hopAdditions().first()->amount().quantity, 0.0);
   QVERIFY(recipe->mash());
   QCOMPARE(recipe->mash()->mashSteps().size(), 2);
   // The user should be told about fermentables without a yield
   QVERIFY2(result.message.contains("Another bare fermentable"), qPrintable(result.message));
   return;
}

void BeerXmlTests::testImportFromOtherPrograms() {
   //
   // This has things we have seen (separately) in files written by several other programs: empty or missing values, no
   // <WATERS>, <MISCS> or <EQUIPMENT>, wrong units, and extra tags.
   //
   ImportResult const result = importXml(
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?><RECIPES><RECIPE>\n"
      "<NAME>Tolerance Ale</NAME><VERSION>1</VERSION><TYPE>All Grain</TYPE><BREWER></BREWER>\n"
      "<BATCH_SIZE>20</BATCH_SIZE><BOIL_SIZE>25,5</BOIL_SIZE><BOIL_TIME>60</BOIL_TIME><EFFICIENCY>0.75</EFFICIENCY>\n"
      "<OG>1053.0</OG><FG>NaN</FG><ABV>NaN</ABV><_SOME_PROGRAM_ID>42</_SOME_PROGRAM_ID>\n"
      "<STYLE><NAME>Pale &amp; Interesting</NAME><CATEGORY></CATEGORY><STYLE_GUIDE/><TYPE>All Grain</TYPE>\n"
      "<OG_MIN>10.0</OG_MIN><DISPLAY_OG_MIN>10.0 Plato</DISPLAY_OG_MIN><OG_MAX></OG_MAX><FG_MIN>8</FG_MIN></STYLE>\n"
      "<HOPS>\n"
      "<HOP><NAME>Flameout hop</NAME><ALPHA>5.5</ALPHA><AMOUNT>0.05</AMOUNT><USE>Whirlpool</USE><TIME>20</TIME></HOP>\n"
      "<HOP><NAME>Boil hop</NAME><ALPHA>5.5</ALPHA><AMOUNT>0.03</AMOUNT><USE>boil</USE><TIME>60</TIME></HOP>\n"
      "</HOPS>\n"
      "<FERMENTABLES>\n"
      "<FERMENTABLE><NAME>Pale malt</NAME><TYPE>Base Malt</TYPE><AMOUNT>5.0</AMOUNT><YIELD>80</YIELD><COLOR>-</COLOR></FERMENTABLE>\n"
      "</FERMENTABLES>\n"
      "<YEASTS><YEAST><NAME>House yeast</NAME><TYPE></TYPE><FORM>Other</FORM><AMOUNT>1</AMOUNT><DISPLAY_AMOUNT>1 pkg</DISPLAY_AMOUNT>\n"
      "<MIN_TEMPERATURE>64</MIN_TEMPERATURE><MAX_TEMPERATURE>72</MAX_TEMPERATURE></YEAST></YEASTS>\n"
      "<MASH><NAME></NAME><GRAIN_TEMP>unknown</GRAIN_TEMP><MASH_STEPS>\n"
      "<MASH_STEP><NAME>Rest</NAME><TYPE>Infusion</TYPE><STEP_TEMP>152</STEP_TEMP><STEP_TIME>60</STEP_TIME><INFUSE_AMOUNT></INFUSE_AMOUNT></MASH_STEP>\n"
      "</MASH_STEPS></MASH>\n"
      "</RECIPE></RECIPES>\n"
   );
   QVERIFY2(result.succeeded, qPrintable(result.message));

   auto const recipe = findByName<Recipe>("Tolerance Ale");
   QVERIFY(recipe);
   QVERIFY(fuzzyComp(recipe->batchSize_l()   , 20.0, 0.001));
   QVERIFY(fuzzyComp(recipe->brewhouseEfficiency_pct(), 75.0, 0.001));
   QVERIFY(recipe->boil());
   QVERIFY(fuzzyComp(recipe->boil()->preBoilSize_l().value_or(0.0), 25.5, 0.001));
   QVERIFY(recipe->style());
   QCOMPARE(recipe->style()->name(), QString{"Pale & Interesting"});
   QVERIFY(fuzzyComp(recipe->style()->ogMin().value_or(0.0), 1.040, 0.001));
   QVERIFY(fuzzyComp(recipe->style()->fgMin().value_or(0.0), 1.008, 0.0001));
   QVERIFY(!recipe->equipment());

   QCOMPARE(recipe->hopAdditions().size(), 2);
   for (auto const & addition : recipe->hopAdditions()) {
      QVERIFY(addition->use() == (addition->hop()->name() == "Boil hop" ? RecipeAdditionHop::Use::Boil :
                                                                         RecipeAdditionHop::Use::Aroma));
   }
   QCOMPARE(recipe->fermentableAdditions().size(), 1);
   QVERIFY(recipe->fermentableAdditions().first()->fermentable()->type() == Fermentable::Type::Grain);
   QCOMPARE(recipe->yeastAdditions().size(), 1);
   auto const yeastAddition = recipe->yeastAdditions().first();
   QVERIFY(yeastAddition->unit() == &Measurement::Units::numberOf);
   QVERIFY(fuzzyComp(yeastAddition->yeast()->maxTemperature_c().value_or(0.0), 22.222, 0.001));
   QVERIFY(recipe->mash());
   QCOMPARE(recipe->mash()->mashSteps().size(), 1);
   QVERIFY(fuzzyComp(recipe->mash()->mashSteps().first()->startTemp_c(), 66.667, 0.001));

   // The user should be told about guesses, but not things that don't matter
   for (char const * const expected : {"EFFICIENCY 0.75", "OG_MIN 10.0", "FG_MIN 8", "STEP_TEMP 152", "MAX_TEMPERATURE 72",
                                       "FORM Other"}) {
      QVERIFY2(result.message.contains(expected), qPrintable(result.message));
   }
   for (char const * const notExpected : {"BOIL_SIZE", "SOME_PROGRAM", "GRAIN_TEMP", "1053", "COLOR", "Whirlpool"}) {
      QVERIFY2(!result.message.contains(notExpected), qPrintable(result.message));
   }

   // Reading the same file again should find only duplicates
   ImportResult const secondResult = importXml(exportOne(*recipe));
   QVERIFY2(!secondResult.message.contains(QChar{0x26A0}), qPrintable(secondResult.message));
   return;
}
