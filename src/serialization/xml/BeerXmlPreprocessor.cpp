/*======================================================================================================================
 * serialization/xml/BeerXmlPreprocessor.cpp is part of Brewtarget, and is copyright the following authors 2026:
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
#include "serialization/xml/BeerXmlPreprocessor.h"

#include <algorithm>
#include <array>

#include <libxml2/libxml/encoding.h>
#include <libxml2/libxml/tree.h>

#include <QDebug>
#include <QHash>
#include <QRegularExpression>
#include <QString>
#include <QStringDecoder>
#include <QStringView>

#include "utils/CWrappers.h"

namespace {

   /**
    * \brief Windows-1252 is the same as ISO-8859-1 except for characters 0x80 to 0x9F, for which this is the mapping.
    *        (In ISO-8859-1, these are control characters that nobody uses.)  0 means "not defined".
    */
   constexpr std::array<char16_t, 32> windows1252Specials {
      0x20AC, 0x0000, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x0000,
      0x017D, 0x0000, 0x0000, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A,
      0x0153, 0x0000, 0x017E, 0x0178
   };

   /**
    * \brief If the supplied code point is in the range where ISO-8859-1 and Windows-1252 differ, then assume the latter
    *        was intended.
    */
   constexpr char32_t fixWindows1252(char32_t const codePoint) {
      if (codePoint >= 0x80 && codePoint <= 0x9F) {
         return windows1252Specials[codePoint - 0x80];
      }
      return codePoint;
   }

   /**
    * \brief Whether a character is allowed in an XML 1.0 document -- see https://www.w3.org/TR/xml/#charsets
    */
   constexpr bool isAllowedInXml(char32_t const codePoint) {
      return codePoint == 0x09 || codePoint == 0x0A || codePoint == 0x0D ||
             (codePoint >= 0x20    && codePoint <= 0xD7FF) ||
             (codePoint >= 0xE000  && codePoint <= 0xFFFD) ||
             (codePoint >= 0x10000 && codePoint <= 0x10FFFF);
   }

   /**
    * \brief The named entities in HTML 4 (see https://www.w3.org/TR/html4/sgml/entities.html), other than the ones that
    *        are also in XML.  Some programs write these in BeerXML files, even though they are not valid there.
    */
   QHash<QStringView, char32_t> const & htmlEntities() {
      static QHash<QStringView, char32_t> const entities {
      {u"nbsp", 160}, {u"iexcl", 161}, {u"cent", 162}, {u"pound", 163}, {u"curren", 164}, {u"yen", 165},
      {u"brvbar", 166}, {u"sect", 167}, {u"uml", 168}, {u"copy", 169}, {u"ordf", 170}, {u"laquo", 171}, {u"not", 172},
      {u"shy", 173}, {u"reg", 174}, {u"macr", 175}, {u"deg", 176}, {u"plusmn", 177}, {u"sup2", 178}, {u"sup3", 179},
      {u"acute", 180}, {u"micro", 181}, {u"para", 182}, {u"middot", 183}, {u"cedil", 184}, {u"sup1", 185},
      {u"ordm", 186}, {u"raquo", 187}, {u"frac14", 188}, {u"frac12", 189}, {u"frac34", 190}, {u"iquest", 191},
      {u"Agrave", 192}, {u"Aacute", 193}, {u"Acirc", 194}, {u"Atilde", 195}, {u"Auml", 196}, {u"Aring", 197},
      {u"AElig", 198}, {u"Ccedil", 199}, {u"Egrave", 200}, {u"Eacute", 201}, {u"Ecirc", 202}, {u"Euml", 203},
      {u"Igrave", 204}, {u"Iacute", 205}, {u"Icirc", 206}, {u"Iuml", 207}, {u"ETH", 208}, {u"Ntilde", 209},
      {u"Ograve", 210}, {u"Oacute", 211}, {u"Ocirc", 212}, {u"Otilde", 213}, {u"Ouml", 214}, {u"times", 215},
      {u"Oslash", 216}, {u"Ugrave", 217}, {u"Uacute", 218}, {u"Ucirc", 219}, {u"Uuml", 220}, {u"Yacute", 221},
      {u"THORN", 222}, {u"szlig", 223}, {u"agrave", 224}, {u"aacute", 225}, {u"acirc", 226}, {u"atilde", 227},
      {u"auml", 228}, {u"aring", 229}, {u"aelig", 230}, {u"ccedil", 231}, {u"egrave", 232}, {u"eacute", 233},
      {u"ecirc", 234}, {u"euml", 235}, {u"igrave", 236}, {u"iacute", 237}, {u"icirc", 238}, {u"iuml", 239},
      {u"eth", 240}, {u"ntilde", 241}, {u"ograve", 242}, {u"oacute", 243}, {u"ocirc", 244}, {u"otilde", 245},
      {u"ouml", 246}, {u"divide", 247}, {u"oslash", 248}, {u"ugrave", 249}, {u"uacute", 250}, {u"ucirc", 251},
      {u"uuml", 252}, {u"yacute", 253}, {u"thorn", 254}, {u"yuml", 255}, {u"OElig", 338}, {u"oelig", 339},
      {u"Scaron", 352}, {u"scaron", 353}, {u"Yuml", 376}, {u"fnof", 402}, {u"circ", 710}, {u"tilde", 732},
      {u"Alpha", 913}, {u"Beta", 914}, {u"Gamma", 915}, {u"Delta", 916}, {u"Epsilon", 917}, {u"Zeta", 918},
      {u"Eta", 919}, {u"Theta", 920}, {u"Iota", 921}, {u"Kappa", 922}, {u"Lambda", 923}, {u"Mu", 924}, {u"Nu", 925},
      {u"Xi", 926}, {u"Omicron", 927}, {u"Pi", 928}, {u"Rho", 929}, {u"Sigma", 931}, {u"Tau", 932}, {u"Upsilon", 933},
      {u"Phi", 934}, {u"Chi", 935}, {u"Psi", 936}, {u"Omega", 937}, {u"alpha", 945}, {u"beta", 946}, {u"gamma", 947},
      {u"delta", 948}, {u"epsilon", 949}, {u"zeta", 950}, {u"eta", 951}, {u"theta", 952}, {u"iota", 953},
      {u"kappa", 954}, {u"lambda", 955}, {u"mu", 956}, {u"nu", 957}, {u"xi", 958}, {u"omicron", 959}, {u"pi", 960},
      {u"rho", 961}, {u"sigmaf", 962}, {u"sigma", 963}, {u"tau", 964}, {u"upsilon", 965}, {u"phi", 966},
      {u"chi", 967}, {u"psi", 968}, {u"omega", 969}, {u"thetasym", 977}, {u"upsih", 978}, {u"piv", 982},
      {u"ensp", 8194}, {u"emsp", 8195}, {u"thinsp", 8201}, {u"zwnj", 8204}, {u"zwj", 8205}, {u"lrm", 8206},
      {u"rlm", 8207}, {u"ndash", 8211}, {u"mdash", 8212}, {u"lsquo", 8216}, {u"rsquo", 8217}, {u"sbquo", 8218},
      {u"ldquo", 8220}, {u"rdquo", 8221}, {u"bdquo", 8222}, {u"dagger", 8224}, {u"Dagger", 8225}, {u"bull", 8226},
      {u"hellip", 8230}, {u"permil", 8240}, {u"prime", 8242}, {u"Prime", 8243}, {u"lsaquo", 8249}, {u"rsaquo", 8250},
      {u"oline", 8254}, {u"frasl", 8260}, {u"euro", 8364}, {u"image", 8465}, {u"weierp", 8472}, {u"real", 8476},
      {u"trade", 8482}, {u"alefsym", 8501}, {u"larr", 8592}, {u"uarr", 8593}, {u"rarr", 8594}, {u"darr", 8595},
      {u"harr", 8596}, {u"crarr", 8629}, {u"lArr", 8656}, {u"uArr", 8657}, {u"rArr", 8658}, {u"dArr", 8659},
      {u"hArr", 8660}, {u"forall", 8704}, {u"part", 8706}, {u"exist", 8707}, {u"empty", 8709}, {u"nabla", 8711},
      {u"isin", 8712}, {u"notin", 8713}, {u"ni", 8715}, {u"prod", 8719}, {u"sum", 8721}, {u"minus", 8722},
      {u"lowast", 8727}, {u"radic", 8730}, {u"prop", 8733}, {u"infin", 8734}, {u"ang", 8736}, {u"and", 8743},
      {u"or", 8744}, {u"cap", 8745}, {u"cup", 8746}, {u"int", 8747}, {u"there4", 8756}, {u"sim", 8764},
      {u"cong", 8773}, {u"asymp", 8776}, {u"ne", 8800}, {u"equiv", 8801}, {u"le", 8804}, {u"ge", 8805},
      {u"sub", 8834}, {u"sup", 8835}, {u"nsub", 8836}, {u"sube", 8838}, {u"supe", 8839}, {u"oplus", 8853},
      {u"otimes", 8855}, {u"perp", 8869}, {u"sdot", 8901}, {u"lceil", 8968}, {u"rceil", 8969}, {u"lfloor", 8970},
      {u"rfloor", 8971}, {u"lang", 9001}, {u"rang", 9002}, {u"loz", 9674}, {u"spades", 9824}, {u"clubs", 9827},
      {u"hearts", 9829}, {u"diams", 9830},
      };
      return entities;
   }

   /**
    * \brief Get the encoding from the XML declaration, or empty string if there isn't one
    */
   QByteArray declaredEncoding(QByteArray const & fileContents) {
      static QRegularExpression const pattern{R"(<\?xml\s[^>]*encoding\s*=\s*["']\s*([^"'\s>]+))"};
      // Encoding names are always ASCII so it's OK to assume Latin1 here, regardless of the actual encoding
      auto const match = pattern.match(QString::fromLatin1(fileContents.left(512)));
      return match.hasMatch() ? match.captured(1).toLatin1() : QByteArray{};
   }

   /**
    * \brief Use libxml2 to convert to UTF-8 from one of the many encodings that Qt does not reliably support on all
    *        platforms (as it depends on whether Qt was built with ICU).
    */
   std::optional<QString> decodeWithLibXml(QByteArray const & encodingName, QByteArray const & fileContents) {
      //
      // If a file says it is UTF-16, but it wasn't detected as such by our caller, then it isn't.  (This is easily
      // done, eg, in .NET by writing the XML to a string and then writing the string to a file.)
      //
      QByteArray const upperCaseName = encodingName.toUpper();
      if (upperCaseName.startsWith("UTF") || upperCaseName.startsWith("UCS") || upperCaseName.contains("10646")) {
         return std::nullopt;
      }

      xmlCharEncodingHandler * const handler = xmlFindCharEncodingHandler(encodingName.constData());
      if (!handler) {
         return std::nullopt;
      }

      CWrappers::unique_ptr<xmlBuffer, xmlBufferFree> input {xmlBufferCreate()};
      CWrappers::unique_ptr<xmlBuffer, xmlBufferFree> output{xmlBufferCreate()};
      bool succeeded =
         input && output &&
         0 == xmlBufferAdd(input.get(),
                           reinterpret_cast<xmlChar const *>(fileContents.constData()),
                           static_cast<int>(fileContents.size()));
      while (succeeded && xmlBufferLength(input.get()) > 0) {
         // What gets converted is removed from the input buffer.  It might not all be done in one go.
         int const lengthBefore = xmlBufferLength(input.get());
         (void) xmlCharEncInFunc(handler, output.get(), input.get());
         succeeded = xmlBufferLength(input.get()) < lengthBefore;
      }
      std::optional<QString> result;
      if (succeeded) {
         result = QString::fromUtf8(reinterpret_cast<char const *>(xmlBufferContent(output.get())),
                                    xmlBufferLength(output.get()));
      }
      (void) xmlCharEncCloseFunc(handler);
      return result;
   }

   /**
    * \brief Convert the bytes in the file to characters
    *
    *        The encoding given in the XML declaration is often wrong.  Eg, a program might write a fixed first line
    *        with the encoding shown in the BeerXML standard (ISO-8859-1), but then write everything else as UTF-8.
    *        Since it is very unlikely that non-ASCII text in any other encoding would happen to be valid UTF-8, we use
    *        the declared encoding only if the file isn't UTF-8.
    */
   QString decode(QByteArray const & fileContents) {
      // This checks for a Byte Order Mark and, for UTF-16 and UTF-32, for what the first character looks like
      if (auto const encoding = QStringConverter::encodingForData(fileContents, u'<')) {
         qDebug() << Q_FUNC_INFO << "Detected encoding" << QStringConverter::nameForEncoding(*encoding);
         return QStringDecoder{*encoding}.decode(fileContents);
      }

      QStringDecoder utf8Decoder{QStringConverter::Utf8, QStringConverter::Flag::Stateless};
      QString asUtf8 = utf8Decoder.decode(fileContents);
      if (!utf8Decoder.hasError()) {
         return asUtf8;
      }

      QByteArray const encodingName = declaredEncoding(fileContents);
      static QList<QByteArray> const windows1252Compatible {
         "", "ISO-8859-1", "ISO8859-1", "ISO_8859-1", "LATIN1", "LATIN-1", "US-ASCII", "ASCII", "WINDOWS-1252", "CP1252"
      };
      if (!windows1252Compatible.contains(encodingName.toUpper())) {
         if (auto const decoded = decodeWithLibXml(encodingName, fileContents)) {
            qDebug() << Q_FUNC_INFO << "Used declared encoding" << encodingName;
            return *decoded;
         }
         qWarning() << Q_FUNC_INFO << "Declared encoding" << encodingName << "is not usable";
      }

      //
      // Windows-1252 is a superset of the printable characters in ISO-8859-1, so there is no harm in assuming the
      // former when told the latter.  (This is also what web browsers do.)  We convert the characters that are
      // different when we go through the text in clean().
      //
      qDebug() << Q_FUNC_INFO << "Assuming Windows-1252 encoding.  Declared encoding:" << encodingName;
      return QString::fromLatin1(fileContents);
   }

   /**
    * \brief This does all the work of going through the file character-by-character
    */
   class Cleaner {
   public:
      explicit Cleaner(QString const & input) : m_input{input} {
         this->m_output.reserve(input.size() + input.size() / 20);
         return;
      }

      QString clean() {
         while (this->m_pos < this->m_input.size()) {
            QChar const current = this->m_input.at(this->m_pos);
            if (current == u'<') {
               this->handleMarkup();
            } else if (current == u'&') {
               this->handleReference();
            } else {
               this->copyCharacter();
            }
         }
         return this->m_output;
      }

   private:
      QStringView remaining() const {
         return QStringView{this->m_input}.sliced(this->m_pos);
      }

      //! \brief Copy one character (which might be two \c QChar) provided it's allowed in XML
      void copyCharacter() {
         QChar const current = this->m_input.at(this->m_pos++);
         if (current.isHighSurrogate()) {
            if (this->m_pos < this->m_input.size() && this->m_input.at(this->m_pos).isLowSurrogate()) {
               this->m_output += current;
               this->m_output += this->m_input.at(this->m_pos++);
            }
            return;
         }
         char32_t const codePoint = fixWindows1252(current.unicode());
         if (isAllowedInXml(codePoint)) {
            this->m_output += QChar{static_cast<char16_t>(codePoint)};
         }
         return;
      }

      void copyUpTo(qsizetype const end) {
         while (this->m_pos < end) {
            this->copyCharacter();
         }
         return;
      }

      //! \brief Skip over something, but keep the line breaks so that we don't mess up line numbers
      void skipUpTo(qsizetype const end) {
         for (; this->m_pos < end; ++this->m_pos) {
            if (this->m_input.at(this->m_pos) == u'\n') {
               this->m_output += u'\n';
            }
         }
         return;
      }

      //! \return position just after \c terminator, or the end of the input if it's not found
      qsizetype endOf(QLatin1StringView const terminator, qsizetype const from) const {
         auto const position = this->m_input.indexOf(terminator, from);
         return position < 0 ? this->m_input.size() : position + terminator.size();
      }

      void handleMarkup() {
         QStringView const text = this->remaining();
         if (text.startsWith(u"<!--")) {
            this->handleComment();
         } else if (text.startsWith(u"<![CDATA[")) {
            // Nothing has special meaning inside a CDATA section
            this->copyUpTo(this->endOf(QLatin1StringView{"]]>"}, this->m_pos));
         } else if (text.startsWith(u"<?xml", Qt::CaseInsensitive) && text.size() > 5 && text.at(5).isSpace()) {
            //
            // We've already dealt with the encoding, and we'll be adding our own XML declaration.  Doing this wherever
            // we find an XML declaration means we can cope with someone having joined several files together.
            //
            this->skipUpTo(this->endOf(QLatin1StringView{"?>"}, this->m_pos));
         } else if (text.startsWith(u"<!DOCTYPE", Qt::CaseInsensitive)) {
            this->skipDocType();
         } else if (text.size() > 1 && (text.at(1).isLetter() || text.at(1) == u'/' || text.at(1) == u'_' ||
                                        text.at(1) == u'?')) {
            this->m_output += u'<';
            ++this->m_pos;
         } else {
            // Not something that can be the start of a tag, eg "<" used to mean "less than"
            this->m_output += QLatin1StringView{"&lt;"};
            ++this->m_pos;
         }
         return;
      }

      //! \brief "--" is not allowed inside a comment (except as part of the end of it)
      void handleComment() {
         qsizetype const end = this->endOf(QLatin1StringView{"-->"}, this->m_pos + 4);
         this->copyUpTo(std::min(this->m_pos + 4, end));
         while (this->m_pos < end - 3) {
            if (this->m_input.at(this->m_pos) == u'-' && this->m_input.at(this->m_pos + 1) == u'-') {
               this->m_output += QLatin1StringView{"- "};
               ++this->m_pos;
            } else {
               this->copyCharacter();
            }
         }
         this->copyUpTo(end);
         return;
      }

      /**
       * \brief There is no use for a DOCTYPE in a BeerXML file.  And it wouldn't be valid inside the root element we're
       *        adding.  So we just ignore it.  This also means we don't have to worry about security issues with
       *        entities -- see https://en.wikipedia.org/wiki/XML_external_entity_attack and
       *        https://en.wikipedia.org/wiki/Billion_laughs_attack.
       */
      void skipDocType() {
         qsizetype end = this->endOf(QLatin1StringView{">"}, this->m_pos);
         if (QStringView{this->m_input}.sliced(this->m_pos, end - this->m_pos).contains(u'[')) {
            // There's an "internal subset", which will have other tags inside it
            end = this->endOf(QLatin1StringView{">"}, this->endOf(QLatin1StringView{"]"}, this->m_pos));
         }
         this->skipUpTo(end);
         return;
      }

      /**
       * \brief Handle "&" which is either the start of something like "&amp;" or "&#233;" or should have been written
       *        as "&amp;"
       */
      void handleReference() {
         static QRegularExpression const pattern{"&(?:([A-Za-z][A-Za-z0-9]*)|#([0-9]{1,7})|#[xX]([0-9A-Fa-f]{1,6}));"};
         auto const match = pattern.match(
            this->m_input,
            this->m_pos,
            QRegularExpression::NormalMatch,
            QRegularExpression::AnchorAtOffsetMatchOption
         );
         if (!match.hasMatch()) {
            this->m_output += QLatin1StringView{"&amp;"};
            ++this->m_pos;
            return;
         }

         if (QStringView const name = match.capturedView(1); !name.isEmpty()) {
            if (name == u"amp" || name == u"lt" || name == u"gt" || name == u"quot" || name == u"apos") {
               this->m_output += match.capturedView();
            } else if (auto const entity = htmlEntities().constFind(name); entity != htmlEntities().constEnd()) {
               this->m_output += QString{"&#%1;"}.arg(static_cast<uint>(entity.value()));
            } else {
               // Not something we recognise.  Best thing is that the user sees it exactly as it is in the file.
               this->m_output += QLatin1StringView{"&amp;"};
               this->m_output += match.capturedView().sliced(1);
            }
         } else {
            bool const isDecimal = !match.capturedView(2).isEmpty();
            char32_t const codePoint = fixWindows1252(
               isDecimal ? match.capturedView(2).toUInt() : match.capturedView(3).toUInt(nullptr, 16)
            );
            if (isAllowedInXml(codePoint)) {
               this->m_output += QString{"&#%1;"}.arg(static_cast<uint>(codePoint));
            }
         }
         this->m_pos = match.capturedEnd();
         return;
      }

      //=============================================== Member Variables ===============================================
      QString const & m_input;
      QString         m_output = {};
      qsizetype       m_pos    = 0;
   };
}

std::optional<QByteArray> BeerXmlPreprocessor::preprocess(QByteArray const & fileContents) {
   QString text = decode(fileContents);
   if (text.startsWith(QChar::ByteOrderMark)) {
      text.remove(0, 1);
   }

   if (!QStringView{text}.trimmed().startsWith(u'<')) {
      qWarning() << Q_FUNC_INFO << "File does not look like XML.  Starts with:" << text.left(100);
      return std::nullopt;
   }

   //
   // See comment in schemas/beerxml/v1/BeerXml.xsd for why we need to insert <BEER_XML>.  We _could_ make "BEER_XML"
   // some sort of constant but we wouldn't be able to use that constant in BeerXml.xsd, and using it in the few C++
   // places we need it would be cumbersome, making the code more difficult to follow.  Since we're unlikely ever to
   // need to change (or make much more widespread use of) this tag, we've gone with readability over purity, and left
   // it hard-coded.
   //
   // NB: No newline after <BEER_XML> as that would make all the line numbers in error messages wrong.
   //
   return "<?xml version=\"1.0\" encoding=\"UTF-8\"?><BEER_XML>" + Cleaner{text}.clean().toUtf8() + "\n</BEER_XML>\n";
}
