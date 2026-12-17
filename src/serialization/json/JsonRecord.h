/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/json/JsonRecord.h is part of Brewtarget, and is copyright the following authors 2020-2026:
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#ifndef SERIALIZATION_JSON_JSONRECORD_H
#define SERIALIZATION_JSON_JSONRECORD_H
#pragma once
#include <vector>

#include <boost/json/object.hpp>
#include <boost/json/array.hpp>

#include <QTextStream>

#include "serialization/json/JsonCoding.h"
#include "serialization/json/JsonRecordDefinition.h"
#include "serialization/SerializationRecord.h"
#include "utils/EnumStringMapping.h"
#include "utils/ImportRecordCount.h"

/**
 * \brief This class holds data about a specific individual record that we are reading from or writing to a JSON
 *        document.  It uses data from a corresponding singleton const \c JsonRecordDefinition to map between our
 *        internal data structures and fields in a JSON document.
 */
class JsonRecord : public SerializationRecord<JsonRecord, JsonCoding, JsonRecordDefinition> {
public:

   /**
    * \brief Constructor should only be called by \c JsonRecordDefinition
    *
    *        To create a new \c JsonRecord call \c JsonRecordDefinition::makeRecord
    *
    * \param localIdToDbId
    * \param jsonCoding
    * \param recordData  Note that this must be a reference to \c boost::json::value.  (If you pass in a reference to
    *                    a \c boost::json::object then the compiler will use it as a parameter to construct a temporary
    *                    \c boost::json::value object, and pass the reference to that into this constructor.  That
    *                    temporary object will go out of scope immediately this constructor returns, and subsequent
    *                    calls to \c JsonRecord will then be using an invalid reference to a \c boost::json::value that
    *                    no longer exists.  Cue garbage data, core dumps etc.
    *                       Long story short, we never want to implicitly construct a new \c boost::json::value from an
    *                    \c boost::json::object, so we use the template trick below to prevent that happening for this
    *                    constructor.
    *
    * \param recordDefinition
    */
   JsonRecord(JsonRecordDefinition::LocalIdToDbId * localIdToDbId,
              JsonCoding const & jsonCoding,
              boost::json::value & recordData,
              JsonRecordDefinition const & recordDefinition);
   /**
    * \brief See constructor comment above for why we don't want to let the compiler do automatic conversions of the
    *        constructor arguments (which is what this template trick achieves).
    */
   template <typename P, typename Q, typename R, typename S> JsonRecord(P, Q, R, S) = delete;
   ~JsonRecord() override;

   virtual SerializationRecordDefinition const & recordDefinition() const override;

   /**
    * \brief From the supplied record (ie node) in an JSON document, load into memory the data it contains, including
    *        any other records nested inside it.
    *
    *        For top level records (ie those without a containing entity), this also calls \c normaliseAndStoreInDb
    *
    * \param targetFolderPath
    * \param containingRecord
    * \param userMessage Where to append any error messages that we want the user to see on the screen
    * \param stats
    *
    * \return \b true if load succeeded, \b false if there was an error
    */
   [[nodiscard]] bool load(QString const & targetFolderPath,
                           JsonRecord const * containingRecord,
                           QTextStream & userMessage,
                           ImportRecordCount & stats);

   //! \brief Override base class member function
   [[nodiscard]] virtual ProcessingResult normaliseAndStoreInDb(QString const & targetFolderPath,
                                                                std::shared_ptr<NamedEntity> containingEntity,
                                                                QTextStream & userMessage,
                                                                ImportRecordCount & stats) override;

   static bool listToJson(QString const & baseFolderPath,
                          QList< std::shared_ptr<NamedEntity> > const & objectsToWrite,
                          boost::json::array & outputArray,
                          JsonCoding const & coding,
                          JsonRecordDefinition const & recordDefinition,
                          QTextStream & userMessage);

   /**
    * \brief Convert a \c NamedEntity to JSON
    * \param namedEntityToExport The object that we want to convert to JSON
    *
    * \return \c true if succeeded, \c false otherwise
    */
   [[nodiscard]] bool toJson(QString const & baseFolderPath,
                             NamedEntity const & namedEntityToExport,
                             QTextStream & userMessage);

private:
   /**
    * \brief Load in a single child record.
    */
   [[nodiscard]] bool loadChildRecord(QString const & targetFolderPath,
                                      JsonRecordDefinition::FieldDefinition const & parentFieldDefinition,
                                      JsonRecordDefinition const & childRecordDefinition,
                                      boost::json::value & childRecordData,
                                      QTextStream & userMessage,
                                      ImportRecordCount & stats);

   /**
    * \brief Load in an array of child records.  It is for derived classes to determine whether and when they have child
    *        records to process (eg Hop records inside a Recipe).  But the algorithm for processing is generic, so we
    *        implement it in this base class.
    */
   [[nodiscard]] bool loadChildRecords(QString const & targetFolderPath,
                                       JsonRecordDefinition::FieldDefinition const & parentFieldDefinition,
                                       JsonRecordDefinition const & childRecordDefinition,
                                       boost::json::array & childRecordsData,
                                       QTextStream & userMessage,
                                       ImportRecordCount & stats);

   /**
    * \brief When reading a file, if this record turns out to be a duplicate of something we already have, then
    *        whatever we stored for it (and its child records) gets deleted.  So any local IDs we recorded for its child
    *        records (eg brew logs in a recipe) no longer refer to anything, and we need to forget them.
    */
   void forgetChildLocalIds();

   /**
    * \brief Add a value to a JSON object
    *
    * \param baseFolderPath
    * \param fieldDefinition
    * \param recordDataAsObject
    * \param key
    * \param value  The value to add.  NB this can be modified by this function (specifically to change the contents
    *               from \c std::optional<T> to \c T).  Caller is not expected to need the value after this function
    *               returns.
    * \param userMessage Where to report any export error
    * \return \c false if the value cannot be serialized
    */
   [[nodiscard]] bool insertValue(QString const & baseFolderPath,
                                  JsonRecordDefinition::FieldDefinition const & fieldDefinition,
                                  boost::json::object & recordDataAsObject,
                                  std::string_view const & key,
                                  QVariant & value,
                                  QTextStream & userMessage);

protected:
   /**
    * The underlying type of the contents of \c recordData is \c boost::json::object.  However, we need to store it as
    * \c boost::json::value to be able to use JSON pointer (aka XPath) functions (because, although you can easily
    * extract the contained \c boost::json::object from a \c boost::json::value, you cannot go in the other direction
    * and get the containing \c boost::json::value from a \c boost::json::object).
    */
   boost::json::value & m_recordData;

   /**
    * See JsonRecordDefinition::FieldType::LocalId.  This is only used when we are reading in a dotBeer file.  We need
    * to store a record's Local ID (if it has one) somewhere until we have a DB ID for it which can be stored in
    * \c m_localIdToDbId.
    */
   QString m_localId = "";

   /**
    * As with \c m_localId, this is only needed when we are reading in a file.  When we are writing one, we generate
    * local IDs from database IDs deterministically, so we don't need a look-up.
    */
   JsonRecordDefinition::LocalIdToDbId * m_localIdToDbId = nullptr;

};

#endif
