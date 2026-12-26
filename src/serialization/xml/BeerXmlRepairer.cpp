/*======================================================================================================================
 * serialization/xml/BeerXmlRepairer.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "serialization/xml/BeerXmlRepairer.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include <libxml2/libxml/tree.h>

#include <QCoreApplication>
#include <QDebug>
#include <QHash>
#include <QMap>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

#include "measurement/PhysicalQuantity.h"
#include "measurement/Unit.h"
#include "serialization/xml/XmlDocument.h"
#include "serialization/xml/XmlLibHelpers.h"
#include "serialization/xml/XmlSchemaOutline.h"
#include "utils/ImportRecordCount.h"
#include "utils/TypeInfo.h" // For InputSanitiser

namespace {

   using ValueType  = XmlSchemaOutline::ValueType;
   using SimpleType = XmlSchemaOutline::SimpleType;
   using Field      = XmlSchemaOutline::Field;
   using Record     = XmlSchemaOutline::Record;

   //================================================= Reference data ==================================================

   /**
    * \brief For the types in BeerXml.xsd that have a unit of measurement, what it is.  Types not listed here are either
    *        not numeric or don't have units.
    *
    *        NB: This can't be a global variable, as we don't control the order in which it would be initialised
    *        relative to the things it refers to.
    */
   Measurement::Unit const * unitForType(QString const & typeName) {
      static QHash<QString, Measurement::Unit const *> const unitsByTypeName {
         {"AcidityOrBasicityIn_pH"          , &Measurement::Units::pH                       },
         {"ColorInLovibond"                 , &Measurement::Units::lovibond                 },
         {"DurationInDays"                  , &Measurement::Units::days                     },
         {"DurationInMinutes"               , &Measurement::Units::minutes                  },
         {"FermentationTemperatureInCelsius", &Measurement::Units::celsius                  },
         {"InternationalBitternessUnits"    , &Measurement::Units::ibu                      },
         {"SpecificGravity"                 , &Measurement::Units::specificGravity          },
         {"SpecificHeatInCalPerGramCelsius" , &Measurement::Units::caloriesPerCelsiusPerGram},
         {"StandardReferenceMethod"         , &Measurement::Units::srm                      },
         {"TemperatureInCelsius"            , &Measurement::Units::celsius                  },
         {"VolumeInLiters"                  , &Measurement::Units::liters                   },
         {"WeightInKg"                      , &Measurement::Units::kilograms                },
      };
      return unitsByTypeName.value(typeName, nullptr);
   }

   //! \brief These are the types where a value between 0 and 1 (exclusive) is assumed to be a fraction rather than a percentage
   bool isNeverFraction(QString const & typeName) {
      return typeName == "PercentageNotFraction" || typeName == "AttenuationPercentage";
   }

   //! \brief Name of the type in BeerXml.xsd where the units depend on AMOUNT_IS_WEIGHT
   auto const massOrVolumeType = QStringLiteral("AmountInKgOrLiters");

   //! \brief Name of the type in BeerXml.xsd for TRUE or FALSE
   auto const booleanType = QStringLiteral("ShoutyBoolean");

   /**
    * \brief The BeerXML standard has, as optional extensions, various "display" fields that show the same thing as
    *        another field but with units, eg "<DISPLAY_OG>11.6 Plato</DISPLAY_OG>".  Usually, this is the name of the
    *        other field with "DISPLAY_" in front.  These are the other cases.
    */
   QHash<QString, QStringList> const otherDisplayTags {
      {"CARBONATION_TEMP", {"DISPLAY_CARB_TEMP" }},
      {"FG"              , {"EST_FG"            }},
      {"INFUSE_AMOUNT"   , {"DISPLAY_INFUSE_AMT"}},
      {"MAX_TEMPERATURE" , {"DISP_MAX_TEMP"     }},
      {"MIN_TEMPERATURE" , {"DISP_MIN_TEMP"     }},
      {"OG"              , {"EST_OG"            }},
   };

   //! \brief Alternative names for tags that we have seen in the wild.  Key is the name in the form given by \c toKey.
   QHash<QString, QString> const tagAliases {
      {"rating" , "TASTE_RATING"},
      {"mashes" , "MASHS"       },
      {"batches", "RECIPES"     },
      {"grains" , "FERMENTABLES"},
      {"grain"  , "FERMENTABLE" },
   };

   /**
    * \brief These fields are not used when we read a file, so no need to tell the user if there's something wrong with
    *        them.  For RECIPE, this is because we calculate them.  For MASH, see comments in model/Mash.h.  For
    *        EQUIPMENT, it's because the boiling point of water is now a setting (see
    *        PhysicalConstants::boilingPointOfWater_c).
    */
   bool isIgnoredOnImport(QString const & recordTag, QString const & tag) {
      return (recordTag == "RECIPE"    && (tag == "OG" || tag == "FG"         )) ||
             (recordTag == "MASH"      && (tag == "PH" || tag == "SPARGE_TEMP")) ||
             (recordTag == "EQUIPMENT" && tag == "BOILING_POINT"               );
   }

   /**
    * \brief For comparing things without worrying about upper/lower case, spaces and punctuation.  Eg this gives
    *        "dryhop" for each of "Dry Hop", "DRY_HOP" and "dry-hop".
    */
   QString toKey(QString const & text) {
      QString key;
      for (QChar const ch : text) {
         if (ch.isLetterOrNumber()) {
            key += ch.toLower();
         }
      }
      return key;
   }

   //! \brief What people write to mean "not set".  (These are all in the form given by \c toKey.)
   bool isPlaceholder(QString const & value) {
      static QStringList const placeholders {
         "", "na", "nan", "none", "null", "nil", "unknown", "undefined", "notset", "notavailable", "notapplicable",
         "tbd", "tbc", "inf", "infinity"
      };
      // NB: Things such as "-", "--" and "?" give an empty key
      return placeholders.contains(toKey(value));
   }

   /**
    * \brief For the fields that have a fixed set of values, these are other things that we know how to interpret.
    *
    *        First key is record and field.  Second key is what's in the file (in the form given by \c toKey).  Value is
    *        what we should replace it with, which can include a comment if that is what we'd write out ourselves (see
    *        \c EnumStringMapping definitions in BeerXml.cpp).
    */
   QHash<QString, QHash<QString, QString>> const & synonyms() {
      static QHash<QString, QHash<QString, QString>> const result {
         {"HOP/USE", {
            {"boiling"     , "Boil"      }, {"kettle"          , "Boil"      }, {"bittering"   , "Boil"      },
            {"flameout"    , "Aroma"     }, {"hopstand"        , "Aroma"     }, {"knockout"    , "Aroma"     },
            {"postboil"    , "Aroma"     }, {"steep"           , "Aroma"     }, {"steeping"    , "Aroma"     },
            {"whirlpool"   , "Aroma"     },
            {"dryhopping"  , "Dry Hop"   }, {"dryhopped"       , "Dry Hop"   }, {"dryhops"     , "Dry Hop"   },
            {"firstworthop", "First Wort"}, {"firstworthopping", "First Wort"}, {"fwh"         , "First Wort"},
            {"mashhop"     , "Mash"      }, {"mashhopping"     , "Mash"      },
         }},
         {"HOP/TYPE", {
            {"bitter"           , "Bittering"         },
            {"aromaandbittering", "Both"              }, {"aromabittering", "Both"              },
            {"bitteringandaroma", "Both"              }, {"bitteringaroma", "Both"              },
            {"dual"             , "Both"              }, {"dualpurpose"   , "Both"              },
            {"flavor"           , "Aroma<!--Flavor-->"}, {"flavour"       , "Aroma<!--Flavor-->"},
         }},
         {"HOP/FORM", {
            {"pellets"      , "Pellet"              }, {"plugs"     , "Plug"               },
            {"cone"         , "Leaf"                }, {"cones"     , "Leaf"               },
            {"leaves"       , "Leaf"                }, {"whole"     , "Leaf"               },
            {"wholecone"    , "Leaf"                }, {"wholecones", "Leaf"               },
            {"wholehop"     , "Leaf"                }, {"wholeleaf" , "Leaf"               },
            {"fresh"        , "Leaf<!--WetLeaf-->"  }, {"wet"       , "Leaf<!--WetLeaf-->" },
            {"extract"      , "Pellet<!--Extract-->"},
            {"cryo"         , "Pellet<!--Powder-->" }, {"lupulin"   , "Pellet<!--Powder-->"},
            {"lupulinpowder", "Pellet<!--Powder-->" }, {"powder"    , "Pellet<!--Powder-->"},
         }},
         {"FERMENTABLE/TYPE", {
            {"acidulatedmalt"    , "Grain"              }, {"basemalt"         , "Grain"              },
            {"caramelcrystalmalt", "Grain"              }, {"caramelmalt"      , "Grain"              },
            {"crystalmalt"       , "Grain"              }, {"grains"           , "Grain"              },
            {"kilnedmalt"        , "Grain"              }, {"malt"             , "Grain"              },
            {"roastedmalt"       , "Grain"              }, {"smokedmalt"       , "Grain"              },
            {"specialtymalt"     , "Grain"              },
            {"sugars"            , "Sugar"              },
            {"liquidextract"     , "Extract"            }, {"liquidmaltextract", "Extract"            },
            {"lme"               , "Extract"            }, {"maltextract"      , "Extract"            },
            {"dme"               , "Dry Extract"        }, {"drymaltextract"   , "Dry Extract"        },
            {"adjuncts"          , "Adjunct"            }, {"other"            , "Adjunct"            },
            {"otheradjunct"      , "Adjunct"            },
            {"fruit"             , "Adjunct<!--Fruit-->"}, {"honey"            , "Adjunct<!--Honey-->"},
            {"juice"             , "Adjunct<!--Juice-->"},
         }},
         {"MISC/TYPE", {
            {"acid"          , "Water Agent"}, {"salt"         , "Water Agent"}, {"waterchemistry", "Water Agent"},
            {"watertreatment", "Water Agent"},
            {"clarifier"     , "Fining"     }, {"finings"      , "Fining"     },
            {"flavoring"     , "Flavor"     }, {"flavour"      , "Flavor"     }, {"flavouring"    , "Flavor"     },
            {"herbs"         , "Herb"       }, {"spices"       , "Spice"      },
            {"nutrient"      , "Other"      }, {"yeastnutrient", "Other"      }, {"misc"          , "Other"      },
            {"wood"          , "Other"      },
         }},
         {"MISC/USE", {
            {"flameout"    , "Boil"     }, {"kettle"      , "Boil"     }, {"knockout" , "Boil"    },
            {"whirlpool"   , "Boil"     },
            {"mashin"      , "Mash"     }, {"sparge"      , "Mash"     }, {"strike"   , "Mash"    },
            {"fermentation", "Primary"  }, {"fermenter"   , "Primary"  }, {"fermentor", "Primary" },
            {"aging"       , "Secondary"}, {"conditioning", "Secondary"},
            {"bottle"      , "Bottling" }, {"keg"         , "Bottling" }, {"kegging"  , "Bottling"},
            {"packaging"   , "Bottling" },
         }},
         {"YEAST/TYPE", {
            {"bacteria"     , "Ale<!--Bacteria-->"   }, {"brett"        , "Ale<!--Brett-->"        },
            {"brettanomyces", "Ale<!--Brett-->"      }, {"kveik"        , "Ale<!--Kveik-->"        },
            {"lacto"        , "Ale<!--Lacto-->"      }, {"lactobacillus", "Ale<!--Lacto-->"        },
            {"malolactic"   , "Ale<!--Malolactic-->" }, {"mixedculture" , "Ale<!--Mixed-culture-->"},
            {"pedio"        , "Ale<!--Pedio-->"      }, {"pediococcus"  , "Ale<!--Pedio-->"        },
            {"spontaneous"  , "Ale<!--Spontaneous-->"},
            {"hybrid"       , "Ale"                  }, {"weizen"       , "Wheat"                  },
            {"other"        , "Wheat"                }, // See comment on BEER_XML_YEAST_TYPE_MAPPER in BeerXml.cpp
         }},
         {"YEAST/FORM", {
            {"dried" , "Dry"               }, {"powder" , "Dry"   },
            {"slurry", "Liquid"            }, {"starter", "Liquid"}, {"vial", "Liquid"},
            {"dregs" , "Liquid<!--dregs-->"},
         }},
         {"YEAST/FLOCCULATION", {
            {"verylow"   , "Low<!--very low-->"     },
            {"lowmedium" , "Medium<!--medium low-->"}, {"mediumlow" , "Medium<!--medium low-->"},
            {"average"   , "Medium"                 }, {"med"       , "Medium"                 },
            {"moderate"  , "Medium"                 },
            {"highmedium", "High<!--medium high-->" }, {"mediumhigh", "High<!--medium high-->" },
         }},
         {"MASH_STEP/TYPE", {
            {"directheat" , "Temperature"                  }, {"heat"     , "Temperature"                },
            {"ramp"       , "Temperature"                  },
            {"batchsparge", "Infusion<!-- Batch Sparge -->"}, {"flysparge", "Infusion<!-- Fly Sparge -->"},
            {"mashin"     , "Infusion"                     }, {"sparge"   , "Infusion<!-- Fly Sparge -->"},
         }},
         {"RECIPE/TYPE", {
            {"biab"             , "All Grain"              }, {"brewinabag", "All Grain"                 }, {"fullmash", "All Grain"},
            {"minimash"         , "Partial Mash"           }, {"partial"   , "Partial Mash"              },
            {"extractwithgrains", "Partial Mash"           },
            {"maltextract"      , "Extract"                },
            {"cider"            , "All Grain<!-- Cider -->"}, {"kombucha"  , "All Grain<!-- Kombucha -->"},
            {"mead"             , "All Grain<!-- Mead -->" }, {"soda"      , "All Grain<!-- Soda -->"    },
            {"wine"             , "All Grain<!-- Wine -->" },
         }},
         {"STYLE/TYPE", {
            {"hybrid"  , "Mixed"}, {"beer"       , "Mixed"}, {"other"  , "Mixed"},
            // Some versions of Brewfather put the type of recipe here
            {"allgrain", "Mixed"}, {"partialmash", "Mixed"}, {"extract", "Mixed"},
         }},
      };
      return result;
   }

   /**
    * \brief Where a field is not optional for us, but our normal default isn't a good choice for when it's not in the
    *        file, this is what to use.
    */
   QHash<QString, QString> const defaultValues {
      // Our default is the first item in the enum, but "Spice" and "Lager" are less likely to be right than these
      {"MISC/TYPE" , "Other"},
      {"STYLE/TYPE", "Mixed"},
   };

   //! \brief Things that programs write after the amount to say that it's packets of yeast, etc
   bool isCountUnit(QString const & unitName) {
      static QStringList const countUnits {
         "pkg", "pkgs", "pkt", "pkts", "pk", "pks", "pack", "packs", "package", "packages", "packet", "packets",
         "sachet", "sachets", "vial", "vials", "pouch", "pouches", "item", "items", "each", "ea", "unit", "units",
         "piece", "pieces", "tablet", "tablets"
      };
      return countUnits.contains(toKey(unitName));
   }

   //================================================= Parsing numbers =================================================

   struct ParsedNumber {
      double  value         = 0.0;
      int     decimalPlaces = 0;
      QString unitName      = {}; //!< Whatever came after the number, minus any punctuation
   };

   /**
    * \brief Parse a number that might be followed by a unit (which we do not try to interpret here)
    *
    *        BeerXML requires the decimal separator to be a point, but some programs use whatever is normal for the
    *        language of the user's computer.
    *
    * \return \c std::nullopt if there isn't a number at the start of the text
    */
   std::optional<ParsedNumber> parseNumber(QString const & text) {
      static QRegularExpression const pattern{
         R"(^[\s~≈=]*([+\-−]?)\s*([0-9][0-9.,]*|[.,][0-9]+)(?:[eE]([+\-]?[0-9]{1,3})(?![A-Za-z0-9]))?\s*(.*)$)",
         QRegularExpression::DotMatchesEverythingOption
      };
      auto const match = pattern.match(text);
      if (!match.hasMatch()) {
         return std::nullopt;
      }

      QString digits = match.captured(2);
      // Might be the end of a sentence, or similar
      while (digits.endsWith(u'.') || digits.endsWith(u',')) {
         digits.chop(1);
      }

      //
      // If there is only one separator, assume it's a decimal one.  If there is more than one type, the last one is the
      // decimal one.  If there is more than one of the same type, it's not a decimal separator.
      //
      qsizetype const lastPoint = digits.lastIndexOf(u'.');
      qsizetype const lastComma = digits.lastIndexOf(u',');
      QChar const decimalSeparator = lastPoint > lastComma ? u'.' : u',';
      if (digits.count(decimalSeparator) > 1) {
         digits.remove(u'.').remove(u',');
      } else {
         digits.remove(decimalSeparator == u'.' ? u',' : u'.').replace(u',', u'.');
      }

      ParsedNumber result;
      if (qsizetype const position = digits.indexOf(u'.'); position >= 0) {
         result.decimalPlaces = static_cast<int>(digits.size() - position - 1);
      }
      if (QString const exponent = match.captured(3); !exponent.isEmpty()) {
         digits += "e" + exponent;
      }
      bool parsedOk = false;
      result.value = digits.toDouble(&parsedOk);
      if (!parsedOk || !std::isfinite(result.value)) {
         return std::nullopt;
      }
      if (!match.captured(1).isEmpty() && match.captured(1) != "+") {
         result.value = -result.value;
      }

      // Eg the sample files on the BeerXML website have "<CARB_MAX>2.4></CARB_MAX>"
      result.unitName = match.captured(4).trimmed();
      static QRegularExpression const strayPunctuation{R"(^[\s>.,;:]+|[\s.,;:]+$)"};
      result.unitName.remove(strayPunctuation);
      return result;
   }

   //! \brief Same format as we use when writing files (see XmlRecord::toXml)
   QString toText(double const value) {
      // Rounding avoids, eg, 0.07 × 100 giving 7.000000000000001
      double const magnitude = std::pow(10.0, 9);
      double const rounded = std::abs(value) < 1.0e6 ? std::round(value * magnitude) / magnitude : value;
      return QString::number(rounded, 'f', QLocale::FloatingPointShortest);
   }

   /**
    * \brief Whether libxml2 will accept this as an xs:decimal, xs:integer etc.  NB: It has a limit of 24 digits.
    */
   bool isPlainNumber(QString const & text) {
      static QRegularExpression const pattern{R"(^[+\-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)$)"};
      return text.size() <= 24 && pattern.match(text).hasMatch();
   }

   bool isInRange(double const value, SimpleType const & type) {
      return (!type.minimum || value >= *type.minimum) && (!type.maximum || value <= *type.maximum);
   }

   //! \brief For units where we don't need to do any conversion, and don't need to worry about what the field is
   bool isUnitWithoutEffect(QString const & unitName) {
      static QStringList const names {"%", "pct", "percent", "ppm", "mg/l", "vol", "vols", "volumes"};
      return unitName.isEmpty() || names.contains(unitName.toLower());
   }

   double convert(double const value, Measurement::Unit const & from, Measurement::Unit const & to) {
      return to.fromCanonical(from.toCanonical(value).quantity);
   }

   //=================================================== Editing XML ===================================================

   bool isElement(xmlNode const & node) {
      return node.type == XML_ELEMENT_NODE;
   }

   QString tagOf(xmlNode const & node) {
      return XmlLibHelpers::toQString(node.name);
   }

   std::vector<xmlNode *> childElements(xmlNode const & node) {
      std::vector<xmlNode *> children = XmlLibHelpers::childNodes(&node);
      std::erase_if(children, [](xmlNode const * child) { return !isElement(*child); });
      return children;
   }

   xmlNode * findChild(xmlNode const & node, QString const & tag) {
      for (xmlNode * child : childElements(node)) {
         if (tagOf(*child) == tag) {
            return child;
         }
      }
      return nullptr;
   }

   void removeNode(xmlNode * node) {
      xmlUnlinkNode(node);
      xmlFreeNode(node);
      return;
   }

   /**
    * \brief Replace whatever is in the node with the supplied text, which may have a comment on the end, eg
    *        "Aroma<!--Flavor-->".
    */
   void setContent(xmlNode & node, QString const & content) {
      for (xmlNode * child : XmlLibHelpers::childNodes(&node)) {
         removeNode(child);
      }
      qsizetype const commentStart = content.indexOf("<!--");
      QByteArray const text = content.left(commentStart).toUtf8();
      xmlNodeAddContent(&node, XmlLibHelpers::asXmlCharString(text));
      if (commentStart >= 0) {
         QByteArray const comment = content.mid(commentStart + 4).chopped(3).toUtf8();
         xmlAddChild(&node, xmlNewDocComment(node.doc, XmlLibHelpers::asXmlCharString(comment)));
      }
      return;
   }

   xmlNode * addChild(xmlNode & parent, QString const & tag, QString const & content = {}) {
      QByteArray const rawTag = tag.toUtf8();
      xmlNode * const child = xmlNewDocNode(parent.doc, nullptr, XmlLibHelpers::asXmlCharString(rawTag), nullptr);
      // So that we have the right line number if we need to show it
      child->line = parent.line;
      xmlAddChild(&parent, child);
      if (!content.isEmpty()) {
         setContent(*child, content);
      }
      return child;
   }

   void rename(xmlNode & node, QString const & tag) {
      QByteArray const rawTag = tag.toUtf8();
      xmlNodeSetName(&node, XmlLibHelpers::asXmlCharString(rawTag));
      return;
   }

   //==================================================== Repairer =====================================================

   class Repairer {
      Q_DECLARE_TR_FUNCTIONS(BeerXmlRepairer)

   public:
      explicit Repairer(ImportRecordCount & stats) : m_stats{stats} {
         return;
      }

      void repair(xmlNode & rootNode, Record const & rootRecord) {
         this->removeAttributes(rootNode);
         this->fixStructure(rootNode, rootRecord);
         this->fixValues(rootNode, rootRecord);
         return;
      }

   private:
      //-------------------------------------------------- Reporting ---------------------------------------------------

      static QString shorten(QString const & text) {
         QString const simplified = text.simplified();
         return simplified.size() > 40 ? simplified.left(40) + "…" : simplified;
      }

      //! \brief Text to tell the user which field we changed
      static QString describe(xmlNode const & recordNode, xmlNode const & fieldNode) {
         QString const recordTag = tagOf(recordNode);
         xmlNode const * const nameNode = findChild(recordNode, "NAME");
         QString const name = nameNode ? shorten(XmlLibHelpers::textContent(*nameNode)) : QString{};
         return name.isEmpty() ?
            //: %1 is a line number.  %2 and %3 are the names of XML tags.
            tr("line %1, %2: %3").arg(xmlGetLineNo(&fieldNode)).arg(recordTag, tagOf(fieldNode)) :
            //: %1 is a line number.  %2 and %4 are the names of XML tags.  %3 is, eg, the name of a hop.
            tr("line %1, %2 “%3”: %4").arg(xmlGetLineNo(&fieldNode)).arg(recordTag, name, tagOf(fieldNode));
      }

      //! \brief A change where there's some guesswork involved, so the user might want to check it
      void changeAndReport(xmlNode const & recordNode,
                           xmlNode & fieldNode,
                           QString const & newContent,
                           QString const & newContentToShow = {}) {
         QString const oldContent = shorten(XmlLibHelpers::textContent(fieldNode));
         QString const message = QString{"%1 %2 → %3"}.arg(
            describe(recordNode, fieldNode),
            oldContent,
            newContentToShow.isEmpty() ? newContent : newContentToShow
         );
         qInfo() << Q_FUNC_INFO << message;
         if (!isIgnoredOnImport(tagOf(recordNode), tagOf(fieldNode))) {
            this->m_stats.changedOnImport(
               tr("Some values in the file do not look right, so have been changed"),
               message,
               ImportRecordCount::ListStyle::Bullets
            );
         }
         setContent(fieldNode, newContent);
         return;
      }

      //! \brief A change that shouldn't make any difference to the meaning, so no need to trouble the user
      void changeQuietly(xmlNode const & recordNode, xmlNode & fieldNode, QString const & newContent) {
         qInfo().noquote() <<
            Q_FUNC_INFO << describe(recordNode, fieldNode) << shorten(XmlLibHelpers::textContent(fieldNode)) << "→" <<
            newContent;
         setContent(fieldNode, newContent);
         return;
      }

      void removeAndReport(xmlNode const & recordNode, xmlNode * fieldNode) {
         QString const message = QString{"%1 %2"}.arg(
            describe(recordNode, *fieldNode),
            shorten(XmlLibHelpers::textContent(*fieldNode))
         );
         qWarning() << Q_FUNC_INFO << message;
         if (!isIgnoredOnImport(tagOf(recordNode), tagOf(*fieldNode))) {
            this->m_stats.changedOnImport(
               tr("Some values in the file are not valid, so have been ignored"),
               message,
               ImportRecordCount::ListStyle::Bullets
            );
         }
         removeNode(fieldNode);
         return;
      }

      static void removeQuietly(xmlNode const & recordNode, xmlNode * node, char const * const reason) {
         qInfo().noquote() <<
            Q_FUNC_INFO << "Ignoring" << describe(recordNode, *node) << shorten(XmlLibHelpers::textContent(*node)) <<
            "-" << reason;
         removeNode(node);
         return;
      }

      //-------------------------------------------------- Structure ---------------------------------------------------

      /**
       * \brief BeerXML doesn't use attributes or namespaces, so they are safe to ignore.  Namespaces, in particular,
       *        would stop us finding anything.
       */
      void removeAttributes(xmlNode & node) {
         xmlSetNs(&node, nullptr);
         xmlFreeNsList(node.nsDef);
         node.nsDef = nullptr;
         xmlFreePropList(node.properties);
         node.properties = nullptr;
         for (xmlNode * child : childElements(node)) {
            this->removeAttributes(*child);
         }
         return;
      }

      /**
       * \brief Find the name of the field in this record that corresponds to the supplied tag.  Empty string if there
       *        isn't one.
       */
      static QString findTag(Record const & record, QString const & tag) {
         // This is the normal case
         if (record.field(tag)) {
            return tag;
         }
         QString const key = toKey(tag);
         for (QString const & candidate : record.fields.keys()) {
            if (toKey(candidate) == key) {
               return candidate;
            }
         }
         if (QString const alias = tagAliases.value(key); record.field(alias)) {
            return alias;
         }
         return "";
      }

      //! \brief Eg for "HOP" inside a RECIPE, returns "HOPS".  Empty string if there is nothing suitable.
      static QString findListFor(Record const & record, QString const & tag) {
         for (auto field = record.fields.constBegin(); field != record.fields.constEnd(); ++field) {
            if (field->record && !field->record->listOf().isEmpty() && !findTag(*field->record, tag).isEmpty()) {
               return field.key();
            }
         }
         return "";
      }

      //! \brief Whether a tag we don't recognise has anything directly inside it that would be valid in \c record
      static bool hasContentFor(Record const & record, xmlNode const & node) {
         auto const children = childElements(node);
         return std::any_of(
            children.begin(),
            children.end(),
            [&record](xmlNode const * child) {
               return !findTag(record, tagOf(*child)).isEmpty() || !findListFor(record, tagOf(*child)).isEmpty();
            }
         );
      }

      void fixStructure(xmlNode & recordNode, Record const & record) {
         QMap<QString, xmlNode *> fieldsFound;
         std::vector<xmlNode *> children = XmlLibHelpers::childNodes(&recordNode);
         // NB: We can add to the list as we are going through it, so don't use iterators here
         for (std::size_t ii = 0; ii < children.size(); ++ii) {
            xmlNode * child = children.at(ii);
            if (!isElement(*child)) {
               if (child->type != XML_COMMENT_NODE && !xmlIsBlankNode(child)) {
                  qInfo() << Q_FUNC_INFO << "Ignoring stray text:" << shorten(XmlLibHelpers::textContent(*child));
                  removeNode(child);
               }
               continue;
            }

            QString tag = findTag(record, tagOf(*child));
            if (tag.isEmpty()) {
               if (QString const listTag = findListFor(record, tagOf(*child)); !listTag.isEmpty()) {
                  // This is something that should be inside another tag but isn't
                  xmlNode * listNode = fieldsFound.value(listTag, nullptr);
                  if (!listNode) {
                     listNode = findChild(recordNode, listTag);
                  }
                  if (!listNode) {
                     listNode = addChild(recordNode, listTag);
                     listNode->line = child->line;
                     children.push_back(listNode);
                  }
                  qInfo() << Q_FUNC_INFO << "Moving" << tagOf(*child) << "inside" << listTag;
                  xmlUnlinkNode(child);
                  xmlAddChild(listNode, child);
                  if (fieldsFound.contains(listTag)) {
                     // We already looked at everything inside this one, so need to do so again
                     this->fixStructure(*listNode, *record.field(listTag)->record);
                  }
                  continue;
               }
               if (this->m_depth == 0 && hasContentFor(record, *child)) {
                  // This is probably a root element, which BeerXML ought to have but doesn't.  So look inside it.
                  qInfo() << Q_FUNC_INFO << "Looking inside" << tagOf(*child);
                  for (xmlNode * grandchild : childElements(*child)) {
                     xmlUnlinkNode(grandchild);
                     xmlAddChild(&recordNode, grandchild);
                     children.push_back(grandchild);
                  }
               }
               removeQuietly(recordNode, child, "tag not recognised");
               continue;
            }

            if (tag != tagOf(*child)) {
               qInfo() << Q_FUNC_INFO << "Treating" << tagOf(*child) << "as" << tag;
               rename(*child, tag);
            }

            Field const & field = *record.field(tag);
            if (xmlNode * const existing = fieldsFound.value(tag, nullptr); existing && !field.canRepeat) {
               this->handleDuplicate(recordNode, *existing, child, field);
               continue;
            }

            if (field.record) {
               ++this->m_depth;
               this->fixStructure(*child, *field.record);
               --this->m_depth;
            } else if (!childElements(*child).empty()) {
               // Eg "<b>" or "<br/>" in notes
               qInfo() << Q_FUNC_INFO << "Ignoring tags inside" << tag;
               setContent(*child, XmlLibHelpers::textContent(*child));
            }
            fieldsFound.insert(tag, child);
         }
         return;
      }

      void handleDuplicate(xmlNode & recordNode, xmlNode & existing, xmlNode * duplicate, Field const & field) {
         if (field.record && !field.record->listOf().isEmpty()) {
            // Eg two lots of <HOPS>...</HOPS> in one recipe
            qInfo() << Q_FUNC_INFO << "Merging second" << tagOf(existing);
            for (xmlNode * child : childElements(*duplicate)) {
               xmlUnlinkNode(child);
               xmlAddChild(&existing, child);
            }
            this->fixStructure(existing, *field.record);
            removeNode(duplicate);
            return;
         }
         if (!field.record && isPlaceholder(XmlLibHelpers::textContent(existing))) {
            setContent(existing, XmlLibHelpers::textContent(*duplicate));
         }
         removeQuietly(recordNode, duplicate, "duplicate");
         return;
      }

      //---------------------------------------------------- Values ----------------------------------------------------

      /**
       * \return \c false if there's nothing useful in the record, so the caller should remove it
       */
      bool fixValues(xmlNode & recordNode, Record const & record) {
         QString const recordTag = tagOf(recordNode);
         bool const isInRecipe = this->m_isInRecipe;
         if (recordTag == "RECIPE") {
            this->m_isInRecipe = true;
         }

         // These depend on more than one field, so we need to do them before we've changed anything
         if (isInRecipe && record.field("AMOUNT_IS_WEIGHT")) {
            this->fixAmountUnits(recordNode);
         }
         if (recordTag != "MASH_STEP") {
            this->fixTemperatures({&recordNode}, record);
         }
         if (recordTag == "MASH_STEPS") {
            this->fixTemperatures(childElements(recordNode), *record.field("MASH_STEP")->record);
         }

         for (xmlNode * child : childElements(recordNode)) {
            // Can't be null because fixStructure would have removed anything not recognised
            Field const & field = *record.field(tagOf(*child));
            if (field.record) {
               if (!this->fixValues(*child, *field.record)) {
                  removeQuietly(recordNode, child, "no name");
               }
            } else {
               this->fixSimpleField(recordNode, child, *field.simpleType);
            }
         }

         this->supplyDefaults(recordNode, record);
         bool const isUseful = this->fixName(recordNode, record);
         this->m_isInRecipe = isInRecipe;
         return isUseful;
      }

      void supplyDefaults(xmlNode & recordNode, Record const & record) {
         QString const recordTag = tagOf(recordNode);
         for (auto field = record.fields.constBegin(); field != record.fields.constEnd(); ++field) {
            QString const defaultValue = defaultValues.value(recordTag + "/" + field.key());
            if (!defaultValue.isEmpty() && !findChild(recordNode, field.key())) {
               qInfo() << Q_FUNC_INFO << "No" << field.key() << "in" << recordTag << "so using" << defaultValue;
               addChild(recordNode, field.key(), defaultValue);
            }
         }

         if (recordTag == "RECIPE" && !findChild(recordNode, "TYPE")) {
            // By this point, any mash and fermentables have already been fixed
            bool hasGrain   = false;
            bool hasExtract = false;
            if (xmlNode const * const fermentables = findChild(recordNode, "FERMENTABLES")) {
               for (xmlNode const * fermentable : childElements(*fermentables)) {
                  xmlNode const * const typeNode = findChild(*fermentable, "TYPE");
                  QString const type = typeNode ? XmlLibHelpers::textContent(*typeNode) : QString{};
                  hasGrain   = hasGrain   || type == "Grain";
                  hasExtract = hasExtract || type == "Extract" || type == "Dry Extract";
               }
            }
            addChild(recordNode, "TYPE", !hasExtract ? "All Grain" : hasGrain ? "Partial Mash" : "Extract");
         }
         return;
      }

      /**
       * \brief Check a record that's supposed to have a name does have one, and that it's all on one line
       *
       * \return \c false if the absence of a name means there's nothing useful in the record
       */
      bool fixName(xmlNode & recordNode, Record const & record) {
         Field const * const nameField = record.field("NAME");
         if (!nameField) {
            return true;
         }
         xmlNode * nameNode = findChild(recordNode, "NAME");
         QString const name = nameNode ? XmlLibHelpers::textContent(*nameNode) : QString{};
         if (QString const simplifiedName = name.simplified(); !simplifiedName.isEmpty()) {
            if (name != name.trimmed() || name.contains(u'\n')) {
               this->changeQuietly(recordNode, *nameNode, simplifiedName);
            }
            return true;
         }
         if (!nameField->isRequired) {
            return true;
         }

         QString const recordTag = tagOf(recordNode);
         if (this->m_isInRecipe && (recordTag == "STYLE" || recordTag == "EQUIPMENT")) {
            // This is what some programs do when no style or equipment is chosen for the recipe
            return false;
         }

         if (!nameNode) {
            nameNode = addChild(recordNode, "NAME");
         }
         this->changeAndReport(recordNode, *nameNode, tr("Unnamed"));
         return true;
      }

      void fixSimpleField(xmlNode & recordNode, xmlNode * fieldNode, SimpleType const & type) {
         QString const tag = tagOf(*fieldNode);
         if (type.valueType == ValueType::Text) {
            // Mostly there's nothing that can be wrong with text, and we want to keep it exactly as is
            return;
         }

         QString const content = XmlLibHelpers::textContent(*fieldNode);
         QString const trimmedContent = content.trimmed();
         if (isPlaceholder(trimmedContent)) {
            removeQuietly(recordNode, fieldNode, "not set");
            return;
         }

         if (type.valueType == ValueType::Enumeration) {
            this->fixEnumeration(recordNode, fieldNode, type, content);
            return;
         }

         if (tag == "VERSION") {
            // We don't use this, so it's not worth bothering the user about
            if (!isPlainNumber(trimmedContent) || trimmedContent.contains(u'.')) {
               removeQuietly(recordNode, fieldNode, "version not valid");
            }
            return;
         }

         this->fixNumber(recordNode, fieldNode, type, trimmedContent);
         return;
      }

      void fixEnumeration(xmlNode & recordNode, xmlNode * fieldNode, SimpleType const & type, QString const & content) {
         if (type.allowedValues.contains(content)) {
            return;
         }

         QString const key = toKey(content);
         if (type.name == booleanType) {
            static QStringList const trueValues {"true" , "t", "yes", "y", "1", "on" };
            static QStringList const falseValues{"false", "f", "no" , "n", "0", "off"};
            if (trueValues.contains(key)) {
               this->changeQuietly(recordNode, *fieldNode, "TRUE");
            } else if (falseValues.contains(key)) {
               this->changeQuietly(recordNode, *fieldNode, "FALSE");
            } else {
               this->removeAndReport(recordNode, fieldNode);
            }
            return;
         }

         for (QString const & allowedValue : type.allowedValues) {
            if (toKey(allowedValue) == key) {
               this->changeQuietly(recordNode, *fieldNode, allowedValue);
               return;
            }
         }

         QString const synonym = synonyms().value(tagOf(recordNode) + "/" + tagOf(*fieldNode)).value(key);
         if (!synonym.isEmpty()) {
            this->changeQuietly(recordNode, *fieldNode, synonym);
            return;
         }

         if (tagOf(recordNode) == "RECIPE" && key == "beer") {
            // It's true, but not helpful.  We'll work out the type in supplyDefaults.
            removeQuietly(recordNode, fieldNode, "too vague");
            return;
         }

         this->removeAndReport(recordNode, fieldNode);
         return;
      }

      void fixNumber(xmlNode & recordNode, xmlNode * fieldNode, SimpleType const & type, QString const & content) {
         auto const parsed = parseNumber(content);
         if (!parsed) {
            this->removeAndReport(recordNode, fieldNode);
            return;
         }

         double value = parsed->value;
         // Whether the difference between what was in the file and what we are using is something the user should check
         bool isGuess = false;

         Measurement::Unit const * const unit = this->unitForField(recordNode, type);
         if (!isUnitWithoutEffect(parsed->unitName)) {
            // It says in the standard that there should not be a unit here, but, if there is one, we should use it
            Measurement::Unit const * const actualUnit = findUnit(parsed->unitName, unit);
            if (!actualUnit) {
               this->removeAndReport(recordNode, fieldNode);
               return;
            }
            if (actualUnit != unit) {
               value = convert(value, *actualUnit, *unit);
               isGuess = true;
            }
         } else if (Measurement::Unit const * const displayUnit = this->unitFromDisplayField(recordNode,
                                                                                             *fieldNode,
                                                                                             *parsed,
                                                                                             unit)) {
            value = convert(value, *displayUnit, *unit);
            isGuess = true;
         } else if (unit && value == 0.0 && !isInRange(value, type)) {
            // Eg zero for a gravity just means it's not set
            removeQuietly(recordNode, fieldNode, "0 means not set");
            return;
         } else if (unit && !isInRange(value, type)) {
            // This is the same logic as we use when the user types something into a field in the UI
            if (auto const sanitised = unit->sanitise(value); sanitised && *sanitised != value) {
               value = *sanitised;
               isGuess = true;
            }
         } else if (isNeverFraction(type.name) && parsed->unitName.isEmpty()) {
            // This is also the same as in the UI
            value = InputSanitiser::fractionToPercentage(value);
            isGuess = value != parsed->value;
         }

         if (type.valueType == ValueType::Integer && value != std::round(value)) {
            value = std::round(value);
            isGuess = true;
         }

         if (!isInRange(value, type)) {
            this->removeAndReport(recordNode, fieldNode);
         } else if (isGuess) {
            this->changeAndReport(recordNode, *fieldNode, toText(value));
         } else if (!isPlainNumber(content)) {
            this->changeQuietly(recordNode, *fieldNode, toText(value));
         }
         return;
      }

      //! \return Unit that the BeerXML standard says is used for the field, or \c nullptr if there isn't one
      Measurement::Unit const * unitForField(xmlNode const & recordNode, SimpleType const & type) const {
         if (type.name == massOrVolumeType) {
            return isWeight(recordNode) ? &Measurement::Units::kilograms : &Measurement::Units::liters;
         }
         return unitForType(type.name);
      }

      static bool isWeight(xmlNode const & recordNode) {
         xmlNode const * const isWeightNode = findChild(recordNode, "AMOUNT_IS_WEIGHT");
         static QStringList const trueValues {"true", "t", "yes", "y", "1"};
         return isWeightNode && trueValues.contains(toKey(XmlLibHelpers::textContent(*isWeightNode)));
      }

      /**
       * \brief Find a unit that measures the same thing as another one.
       *
       * \return \c nullptr if we don't recognise the name
       */
      static Measurement::Unit const * findUnit(QString const & unitName, Measurement::Unit const * const similarTo) {
         if (!similarTo || unitName.isEmpty()) {
            return nullptr;
         }
         // Some programs write, eg, "°C" and some just "C"
         QString const name = QString{unitName}.remove(u'°').remove(u'º').trimmed();
         Measurement::PhysicalQuantity const physicalQuantity = similarTo->getPhysicalQuantity();
         if (Measurement::Unit const * const unit = Measurement::Unit::getUnit(name, physicalQuantity)) {
            if (physicalQuantity == Measurement::PhysicalQuantity::Color && unit != &Measurement::Units::ebc) {
               //
               // A lot of brewing software treats SRM and Lovibond as the same thing.  Eg, BeerSmith shows 60°L crystal
               // malt as "60.0 SRM".  So we can't conclude anything from which one is used.
               //
               return similarTo;
            }
            return unit;
         }
         // This is a common alternative that isn't in the list that we accept from the user
         if (physicalQuantity == Measurement::PhysicalQuantity::Gravity && toKey(name).startsWith("sg")) {
            return &Measurement::Units::specificGravity;
         }
         return nullptr;
      }

      /**
       * \brief Get the "display" version of a field, if there is one, and if it is for the same number.
       *
       *        Normally, eg, OG will be 1.05 and DISPLAY_OG will be "12.4 Plato", which is fine, and tells us nothing
       *        useful. But, if OG is 12.39 and DISPLAY_OG is "12.4 Plato" then we know the program has written the
       *        wrong units.
       */
      static std::optional<ParsedNumber> matchingDisplayField(xmlNode const & recordNode,
                                                              QString const & tag,
                                                              double const value) {
         QStringList const displayTags = QStringList{"DISPLAY_" + tag} + otherDisplayTags.value(tag);
         for (QString const & displayTag : displayTags) {
            if (xmlNode const * const displayNode = findChild(recordNode, displayTag)) {
               auto const display = parseNumber(XmlLibHelpers::textContent(*displayNode));
               if (display && display->value != 0.0 && !display->unitName.isEmpty() &&
                   std::abs(display->value - value) <= roundingError(*display)) {
                  return display;
               }
            }
         }
         return std::nullopt;
      }

      static double roundingError(ParsedNumber const & number) {
         // The extra bit is because eg 0.125 might get rounded up or down, and to avoid problems with floating point
         // numbers
         return 0.5001 * std::pow(10.0, -number.decimalPlaces);
      }

      /**
       * \return The unit in which the field is actually written, if that's not the one it should be, or \c nullptr if
       *         everything looks OK (or we can't tell).
       */
      static Measurement::Unit const * unitFromDisplayField(xmlNode const & recordNode,
                                                            xmlNode const & fieldNode,
                                                            ParsedNumber const & number,
                                                            Measurement::Unit const * const correctUnit) {
         if (!correctUnit) {
            return nullptr;
         }
         auto const display = matchingDisplayField(recordNode, tagOf(fieldNode), number.value);
         if (!display) {
            return nullptr;
         }
         Measurement::Unit const * const displayUnit = findUnit(display->unitName, correctUnit);
         if (!displayUnit || displayUnit == correctUnit) {
            return nullptr;
         }
         // Eg 1 liter would be shown as "1 qt" if rounded to the nearest quart
         double const correctDisplay = convert(number.value, *correctUnit, *displayUnit);
         if (std::abs(correctDisplay - display->value) <= roundingError(*display) + 0.01 * std::abs(display->value)) {
            return nullptr;
         }
         return displayUnit;
      }

      /**
       * \brief If any of a group of temperatures looks like it's in Fahrenheit then assume the others are too (provided
       *        that makes sense).  Eg if a mash has steps at 104, 152 and 168, then the first one is not 104°C.
       *
       *        We don't have to deal here with the cases where the units are written in the file -- either in the field
       *        itself or the corresponding "display" one -- as that's done in fixNumber.
       */
      void fixTemperatures(std::vector<xmlNode *> const & recordNodes, Record const & record) {
         struct Temperature {
            xmlNode *          recordNode;
            xmlNode *          fieldNode;
            SimpleType const * type;
            double             value;
         };
         std::vector<Temperature> temperatures;
         bool someInFahrenheit = false;
         for (xmlNode * recordNode : recordNodes) {
            for (xmlNode * fieldNode : childElements(*recordNode)) {
               SimpleType const * const type = record.field(tagOf(*fieldNode))->simpleType.get();
               if (!type || unitForType(type->name) != &Measurement::Units::celsius) {
                  continue;
               }
               auto const number = parseNumber(XmlLibHelpers::textContent(*fieldNode));
               if (!number || !number->unitName.isEmpty() ||
                   matchingDisplayField(*recordNode, tagOf(*fieldNode), number->value)) {
                  continue;
               }
               temperatures.push_back({recordNode, fieldNode, type, number->value});
               someInFahrenheit = someInFahrenheit || (
                  !isInRange(number->value, *type) && isInRange(toCelsius(number->value), *type)
               );
            }
         }
         if (!someInFahrenheit) {
            return;
         }
         //
         // Check we'll get sensible results.  For mash steps, it should be all or nothing.  Otherwise, it's quite
         // common for only some of the temperatures to be wrong (eg because the program has a default for grain
         // temperature).
         //
         auto const isLikely = [](Temperature const & temperature) {
            double const inCelsius = toCelsius(temperature.value);
            double const lowestLikely =
               tagOf(*temperature.recordNode) == "MASH_STEP"                 ? 30.0 : // Below any mash rest
               temperature.type->name == "FermentationTemperatureInCelsius" ?  0.0 :
                                                                               10.0;  // Eg cold grain
            return inCelsius >= lowestLikely && isInRange(inCelsius, *temperature.type);
         };
         if (tagOf(*recordNodes.front()) == "MASH_STEP" &&
             !std::all_of(temperatures.begin(), temperatures.end(), isLikely)) {
            return;
         }
         for (Temperature const & temperature : temperatures) {
            if (isLikely(temperature)) {
               this->changeAndReport(*temperature.recordNode,
                                     *temperature.fieldNode,
                                     toText(std::round(toCelsius(temperature.value) * 1000.0) / 1000.0));
            }
         }
         return;
      }

      static double toCelsius(double const fahrenheit) {
         return convert(fahrenheit, Measurement::Units::fahrenheit, Measurement::Units::celsius);
      }

      /**
       * \brief For MISC and YEAST in a recipe, AMOUNT is supposed to be either in kilograms or in liters.  There is no
       *        way, in the standard, to say "2 packets of yeast" or "3 vanilla pods".  So what some programs do is to
       *        put the number in AMOUNT regardless.  If we can tell that's what's happened, then we add our own UNIT
       *        field to say so.
       *
       *        Also, some programs forget to set AMOUNT_IS_WEIGHT.
       */
      void fixAmountUnits(xmlNode & recordNode) {
         xmlNode * const amountNode = findChild(recordNode, "AMOUNT");
         if (!amountNode || findChild(recordNode, "UNIT")) {
            return;
         }
         auto const amount = parseNumber(XmlLibHelpers::textContent(*amountNode));
         if (!amount) {
            return;
         }
         xmlNode const * const isWeightNode = findChild(recordNode, "AMOUNT_IS_WEIGHT");
         bool const isWeightKnown = isWeightNode && !isPlaceholder(XmlLibHelpers::textContent(*isWeightNode));

         QString unitName = amount->unitName;
         if (unitName.isEmpty()) {
            auto const display = matchingDisplayField(recordNode, "AMOUNT", amount->value);
            if (display) {
               unitName = display->unitName;
            }
         }
         if (isCountUnit(unitName)) {
            qInfo() << Q_FUNC_INFO << describe(recordNode, *amountNode) << amount->value << "is number of" << unitName;
            setContent(*amountNode, toText(amount->value));
            addChild(recordNode, "UNIT", "number_of");
            return;
         }

         // If we have a unit that's definitely (or definitely not) a weight then that's better than AMOUNT_IS_WEIGHT
         if (unitName.isEmpty() && !isWeightKnown) {
            if (xmlNode const * const displayNode = findChild(recordNode, "DISPLAY_AMOUNT")) {
               auto const display = parseNumber(XmlLibHelpers::textContent(*displayNode));
               if (display) {
                  unitName = display->unitName;
               }
            }
         }
         if (findUnit(unitName, &Measurement::Units::kilograms)) {
            this->setIsWeight(recordNode, true);
         } else if (findUnit(unitName, &Measurement::Units::liters)) {
            this->setIsWeight(recordNode, false);
         } else if (tagOf(recordNode) == "YEAST" && !isWeight(recordNode) &&
                    amount->value >= 1.0 && amount->value <= 10.0 && amount->value == std::round(amount->value)) {
            // Nobody measures dry yeast in liters.  NB: We can't assume this for liquid yeast as it might be a starter.
            xmlNode const * const formNode = findChild(recordNode, "FORM");
            if (formNode && toKey(XmlLibHelpers::textContent(*formNode)) == "dry") {
               //: Eg "1 → 1 packet(s)"
               this->changeAndReport(recordNode, *amountNode, toText(amount->value),
                                     tr("%1 packet(s)").arg(toText(amount->value)));
               addChild(recordNode, "UNIT", "number_of");
            }
         }
         return;
      }

      void setIsWeight(xmlNode & recordNode, bool const newValue) {
         if (isWeight(recordNode) == newValue) {
            return;
         }
         qInfo() << Q_FUNC_INFO << "Setting AMOUNT_IS_WEIGHT to" << newValue << "on" << tagOf(recordNode);
         QString const newContent = newValue ? "TRUE" : "FALSE";
         if (xmlNode * const isWeightNode = findChild(recordNode, "AMOUNT_IS_WEIGHT")) {
            setContent(*isWeightNode, newContent);
         } else {
            addChild(recordNode, "AMOUNT_IS_WEIGHT", newContent);
         }
         return;
      }

      //=============================================== Member Variables ===============================================
      ImportRecordCount & m_stats;
      int                 m_depth      = 0;
      bool                m_isInRecipe = false;
   };
}

void BeerXmlRepairer::repair(XmlDocument & document,
                             XmlSchemaOutline const & schemaOutline,
                             ImportRecordCount & stats) {
   xmlNode * const rootNode = xmlDocGetRootElement(document.get());
   if (!rootNode || tagOf(*rootNode) != schemaOutline.rootTag()) {
      // This would be a coding error, as it's BeerXmlPreprocessor that puts the root node there.  Validation will fail.
      qCritical() << Q_FUNC_INFO << "Root node missing or wrong";
      return;
   }
   Repairer{stats}.repair(*rootNode, schemaOutline.root());
   return;
}