/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/SerializationRecord.h is part of Brewtarget, and is copyright the following authors 2020-2026:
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#ifndef SERIALIZATION_SERIALIZATIONRECORD_H
#define SERIALIZATION_SERIALIZATIONRECORD_H
#pragma once

#include <memory>
#include <optional>
#include <variant>

#include <QDebug>
#include <QList>
#include <QTextStream>
#include <QVariant>

#include "model/Boil.h"
#include "model/Fermentation.h"
#include "model/Mash.h"
#include "model/NamedEntity.h"
#include "model/NamedParameterBundle.h"
#include "model/Recipe.h"
#include "model/RecipeUtils.h"
#include "serialization/NullSentinel.h"
#include "utils/CuriouslyRecurringTemplateBase.h"
#include "utils/EnumStringMapping.h"
#include "utils/ImportRecordCount.h"
#include "utils/OptionalHelpers.h"

class SerializationRecordDefinition;

/**
 * \brief Base class for \c XmlRecord and \c JsonRecord
 *
 * TODO: There is more common functionality that could be pulled out into this base class, most easily by templating it
 *
 * TODO: I think this could be templated on Coding and RecordDefinition
 */
template<class Derived> class SerializationRecordPhantom;
template<typename Derived, typename CodingType, typename RecordDefinitionType>
class SerializationRecord : public CuriouslyRecurringTemplateBase<SerializationRecordPhantom, Derived> {
public:
   /**
    * At various stages of reading in a JSON or XML file, we need to distinguish between three cases:
    *   \c Succeeded - everything went OK and we should continue
    *   \c Failed - there was a problem and we should stop trying to read in the file
    *   \c FoundDuplicate - we realised that the record we are processing is a duplicate of one we already have in the
    *                       DB, in which case we should skip over this record and carry on processing the rest of the
    *                       file
    */
   enum class ProcessingResult {
      Succeeded,
      Failed,
      FoundDuplicate
   };

   SerializationRecord(CodingType const & coding,
                       RecordDefinitionType const & recordDefinition) :
      m_namedParameterBundle{NamedParameterBundle::OperationMode::NotStrict},
      m_namedEntity{nullptr},
      m_coding{coding},
      m_recordDefinition{recordDefinition},
      m_childRecordSets{} {
      return;
   }

   // Need a virtual destructor as we have virtual member functions
   virtual ~SerializationRecord() = default;

   /**
    * \brief Getter for the NamedParameterBundle we read in from this record
    *
    *        This is needed for the same reasons as \c getNamedEntity() below
    *
    * \return Reference to an object that the caller does NOT own
    */
   [[nodiscard]] NamedParameterBundle const & getNamedParameterBundle() const {
      return this->m_namedParameterBundle;
   }

   /**
    * \brief Getter for the NamedEntity we are reading in from this record
    *
    *        This is needed to allow one \c SerializationRecord (or subclass) object to read the data from another (eg
    *        for \c JsonRecipeRecord to work with contained \c JsonRecord objects).  (The protected access on
    *        \c SerializationRecord::namedEntity only allows an instance of a derived class to access this field on its
    *        own instance.)
    *
    * \return Shared pointer, which will contain nullptr for the root record
    */
   [[nodiscard]] std::shared_ptr<NamedEntity> getNamedEntity() const {
      return this->m_namedEntity;
   }

protected:
   virtual SerializationRecordDefinition const & recordDefinition() const = 0;

   //==================================================================================================================
   // Helper functions shared by XmlRecord and JsonRecord.  These rely on XmlRecordDefinition and JsonRecordDefinition
   // having FieldDefinition structs with the same member names (type, xPath, propertyPath, valueDecoder, nullSentinel)
   // and FieldType enums that share the names of the "common" field types (RequiredConstant, Enum, etc).
   //==================================================================================================================
   using FieldDefinition = typename RecordDefinitionType::FieldDefinition;
   using FieldType       = typename RecordDefinitionType::FieldType;

   /**
    * \brief For a \c Record or \c ListOfRecords field, get the definition of the contained record(s).  It's a coding
    *        error to call this for any other type of field.
    */
   [[nodiscard]] static RecordDefinitionType const & getChildRecordDefinition(FieldDefinition const & fieldDefinition) {
      Q_ASSERT(std::holds_alternative<RecordDefinitionType const *>(fieldDefinition.valueDecoder));
      Q_ASSERT(std::get              <RecordDefinitionType const *>(fieldDefinition.valueDecoder));
      return *std::get<RecordDefinitionType const *>(fieldDefinition.valueDecoder);
   }

   /**
    * \brief Whether the field is "optional" in our internal data model.  If it is, then, for whatever underlying type T
    *        it is, the property is accessed via a \c QVariant holding \c std::optional<T> rather than \c T.
    *
    *        (Note we can't do this mapping inside NamedParameterBundle, as we don't have the type information there.
    *        We could conceivably do it in the constructors that take a NamedParameterBundle parameter, but it gets
    *        messy to have different types there than on the Q_PROPERTY setters.)
    *
    *        Note that:
    *          - propertyPath is not actually a property path when the field type is RequiredConstant
    *          - when propertyPath is not set, there is nothing to look up (because this is a field we don't support,
    *            usually an "extension tag", or, in JSON, it's the definition of a Local ID).  In practice, the fields
    *            on our objects associated with a Local ID are never optional because we already use -1 as a special
    *            value for "not set".
    */
   [[nodiscard]] bool isPropertyOptional(FieldDefinition const & fieldDefinition) const {
      if (fieldDefinition.type == FieldType::RequiredConstant || fieldDefinition.propertyPath.isNull()) {
         return false;
      }
      return fieldDefinition.propertyPath.getTypeInfo(*this->m_recordDefinition.m_typeLookup).isOptional();
   }

   /**
    * \brief When reading, convert the string for an enum field to the corresponding enum value
    *
    * \param parsedValue Where the value is returned (wrapped in \c std::optional if \c propertyIsOptional is set)
    * \return \c true if the value was recognised, \c false otherwise
    */
   [[nodiscard]] bool parseEnum(FieldDefinition const & fieldDefinition,
                                QString const & value,
                                bool const propertyIsOptional,
                                QVariant & parsedValue) const {
      // It's definitely a coding error if there is no mapping for a field declared as Enum!
      Q_ASSERT(std::holds_alternative<EnumStringMapping const *>(fieldDefinition.valueDecoder));
      Q_ASSERT(std::get              <EnumStringMapping const *>(fieldDefinition.valueDecoder));
      auto const match = std::get<EnumStringMapping const *>(fieldDefinition.valueDecoder)->stringToEnumAsInt(value);
      if (!match) {
         // This is probably a coding error as the schema validation should already have verified that the value is
         // one of the expected ones.
         qWarning() <<
            Q_FUNC_INFO << "Ignoring " << this->m_recordDefinition.m_namedEntityClassName << " node " <<
            fieldDefinition.xPath << "=" << value << " as value not recognised";
         return false;
      }
      parsedValue = Optional::variantFromRaw(*match, propertyIsOptional);
      return true;
   }

   /**
    * \brief When writing, convert the value of an enum property to its string representation
    *
    *        A non-optional enum should always be convertible to an int; and we always ensure that an optional one is
    *        returned as std::optional<int> when accessed via the Qt property system.
    *
    * \param value The property value.  NB: Will be modified (to remove any \c std::optional wrapper).
    * \return The string to write, or \c std::nullopt if the property is optional and not set
    */
   [[nodiscard]] std::optional<QString> enumToString(FieldDefinition const & fieldDefinition,
                                                     QVariant & value,
                                                     bool const propertyIsOptional) const {
      // It's definitely a coding error if there is no mapping for a field declared as Enum!
      Q_ASSERT(std::holds_alternative<EnumStringMapping const *>(fieldDefinition.valueDecoder));
      Q_ASSERT(std::get              <EnumStringMapping const *>(fieldDefinition.valueDecoder));
      if (!Optional::removeOptionalWrapperIfPresent<int>(value, propertyIsOptional)) {
         return std::nullopt;
      }
      auto const match =
         std::get<EnumStringMapping const *>(fieldDefinition.valueDecoder)->enumAsIntToValue(value.toInt());
      // It's a coding error if we couldn't find a string representation for the enum
      Q_ASSERT(match && !match->isEmpty());
      return match;
   }

   /**
    * \brief When reading, this does the common final steps once we have tried to parse a non-record field: bail if we
    *        couldn't parse something we need; apply any null sentinel; store the value in \c m_namedParameterBundle.
    *
    *        What we do if we couldn't parse the value depends.  If it was a value that we didn't need to set on the
    *        Hop/Yeast/Recipe/Etc object, then we can just ignore the problem and carry on processing.  But, if this was
    *        a field we were expecting to use, then it's a problem that we couldn't parse it and we should bail.
    *
    * \param valueForLogging The raw value from the file (\c QString for XML, \c boost::json::value for JSON).  Only
    *                        used for logging and error messages.
    *
    * \return \c false if there was a problem and we should stop reading, \c true otherwise
    */
   template<class V>
   [[nodiscard]] bool storeParsedValue(FieldDefinition const & fieldDefinition,
                                       bool const propertyIsOptional,
                                       bool const parsedValueOk,
                                       QVariant & parsedValue,
                                       V const & valueForLogging,
                                       QTextStream & userMessage) {
      if (fieldDefinition.propertyPath.isNull()) {
         // This is a field we don't use, so we don't care whether we were able to parse it
         return true;
      }

      if (!parsedValueOk) {
         userMessage <<
            "Could not parse " << this->m_recordDefinition.m_namedEntityClassName << " node " <<
            fieldDefinition.xPath << "=" << valueForLogging << " into " << fieldDefinition.propertyPath.asXPath();
         return false;
      }

      // If this is a field that is required in the file format but optional for us, then the null sentinel for the
      // field means the property should be unset.  See comment in serialization/NullSentinel.h.
      if (Serialization::applyNullSentinelOnRead(fieldDefinition.nullSentinel, propertyIsOptional, parsedValue)) {
         qInfo() <<
            Q_FUNC_INFO << "Treating" << this->m_recordDefinition.m_namedEntityClassName << "node" <<
            fieldDefinition.xPath << "=" << valueForLogging << "as \"not set\"";
      }
      this->m_namedParameterBundle.insert(fieldDefinition.propertyPath, parsedValue);
      return true;
   }

   /**
    * \brief When writing, for a \c Record field, get the child entity.
    *
    *        Things get a bit tricky here because we want a pointer to the child entity (call it of class ChildEntity
    *        for the sake of argument) and moreover we need to be able to cast that pointer to a pointer to
    *        NamedEntity.  However, the property could be any of the following forms:
    *           ChildEntity *                               -- eg Equipment *
    *           std::shared_ptr<ChildEntity>                -- eg std::shared_ptr<Mash>
    *           std::optional<std::shared_ptr<ChildEntity>> -- eg std::optional<std::shared_ptr<Boil>>
    *
    *        So we need to handle each possibility.
    *
    * \return The child entity, or null if there isn't one.  NB: In the raw pointer case, the returned shared pointer
    *         is non-owning (constructed with the aliasing constructor and an empty owner).  This is fine because the
    *         caller only uses it while writing out \c namedEntityToExport.
    */
   [[nodiscard]] std::shared_ptr<NamedEntity> getChildNamedEntity(FieldDefinition const & fieldDefinition,
                                                                  RecordDefinitionType const & childRecordDefinition,
                                                                  NamedEntity const & namedEntityToExport) const {
      // It's a coding error if the type is not _some_ sort of pointer
      auto const & typeInfo = fieldDefinition.propertyPath.getTypeInfo(*this->m_recordDefinition.m_typeLookup);
      Q_ASSERT(typeInfo.pointerType != TypeInfo::PointerType::NotPointer);
      QVariant const childNamedEntityVariant = fieldDefinition.propertyPath.getValue(namedEntityToExport);

      if (typeInfo.pointerType == TypeInfo::PointerType::RawPointer) {
         // For a raw pointer, the cast is simple as it can happen during the extraction from QVariant
         return std::shared_ptr<NamedEntity>{std::shared_ptr<NamedEntity>{},
                                             childNamedEntityVariant.value<NamedEntity *>()};
      }

      // Should be the only possibility left
      Q_ASSERT(typeInfo.pointerType == TypeInfo::PointerType::SharedPointer);
      // For a shared pointer it's a bit more tricky as we can't directly extract the uncast pointer from the QVariant,
      // so we need a little help to apply std::static_pointer_cast.
      Q_ASSERT(childRecordDefinition.m_upAndDownCasters.m_pointerDowncaster);
      return childRecordDefinition.m_upAndDownCasters.m_pointerDowncaster(childNamedEntityVariant);
   }

   /**
    * \brief When writing, for a \c ListOfRecords field, get the child entities.
    *
    *        Accessing lists of objects via the Qt Property system, we get a bunch of different things inside the
    *        returned QVariant (QList<std::shared_ptr<BrewLog>>, QList<std::shared_ptr<RecipeAdditionHop>> etc) that
    *        have no common base class.  So we would not normally be able to easily extract from the QVariant in generic
    *        code.  However, the child record definition has a pointer to the relevant instantiation of
    *        \c NamedEntityCasters::downcastList, which will correctly convert the QVariant to
    *        QList<std::shared_ptr<NamedEntity>>.
    */
   [[nodiscard]] static QList<std::shared_ptr<NamedEntity>> getChildNamedEntities(
      RecordDefinitionType const & childRecordDefinition,
      QVariant const & propertyValue
   ) {
      Q_ASSERT(childRecordDefinition.m_upAndDownCasters.m_listDowncaster);
      return childRecordDefinition.m_upAndDownCasters.m_listDowncaster(propertyValue);
   }

   /**
    * \brief Subclasses need to implement this to populate this->namedEntity with a suitably-constructed object using
    *        the contents of \c this->m_namedParameterBundle
    */
   virtual void constructNamedEntity() {
      // Base class does not have a NamedEntity or a container, so nothing to do
      // Strictly, it's a coding error if this function is called, as caller should first check whether there is a
      // NamedEntity, and subclasses that do have one should override this function.
      qCritical().noquote() << Q_FUNC_INFO << Logging::getStackTrace();
      Q_ASSERT(false && "Trying to construct named entity for base record");
      return;
   }

   /**
    * \brief Subclasses can implement this to fill in anything that we require \c this->m_namedEntity to have, but which
    *        was missing from the file and could not be caught by validating the file against its schema (eg because the
    *        BeerXML or BeerJSON rules are less strict than ours).  It is called before we look for duplicates.
    *
    *        This is implemented by NAMED_ENTITY_RECORD_COMMON_DECL (see NamedEntityRecordBase.h)
    *
    * \return If we changed something the user should know about, a message to pass to
    *         \c ImportRecordCount::changedOnImport, otherwise \c std::nullopt
    */
   virtual std::optional<QString> supplyMissingValues() {
      return std::nullopt;
   }

   /**
    * \brief Subclasses need to implement this to set the containing folder (or ignore it for classes that do not
    *        support folders)
    *
    *        This is implemented by NAMED_ENTITY_RECORD_COMMON_DECL (see NamedEntityRecordBase.h)
    *
    * @param targetFolderPath
    */
   virtual void setFolderPath([[maybe_unused]] QString const & targetFolderPath) {
      qCritical().noquote() << Q_FUNC_INFO << Logging::getStackTrace();
      Q_ASSERT(false && "Trying to set folder path for base record");
      return;
   }

   /**
    * \brief Subclasses need to implement this to store this->namedEntity in the appropriate ObjectStore
    * \return the ID of the newly-inserted object
    */
   virtual int storeNamedEntityInDb() {
      qCritical().noquote() << Q_FUNC_INFO << Logging::getStackTrace();
      Q_ASSERT(false && "Trying to store named entity for base record");
      return -1;
   }

public:
   /**
    * \brief Subclasses need to implement this to delete \c this->m_namedEntity from the appropriate ObjectStore (this
    *        is in the event of problems detected after the call to this->storeNamedEntityInDb()
    */
   virtual void deleteNamedEntityFromDb() {
      qCritical().noquote() << Q_FUNC_INFO << Logging::getStackTrace();
      Q_ASSERT(false && "Trying to delete named entity for base record");
      return;
   }

   /**
    * \brief This determines whether we include this record in the stats we show the user (about how many records were
    *        read in or skipped from a file.  By default it returns \c false.  Subclasses should return \c false for
    *        types of record that are entirely owned and contained by other records (eg \c MashStep records are just
    *        part of a \c Mash, so we tell the user about reading in a \c Mash but not about reading in a \c MashStep)
    *        and \c true otherwise.
    */
   [[nodiscard]] virtual bool includedInStats() const {
      return false;
   }

   /**
    * \brief Once the record (including all its sub-records) is loaded into memory, we this function does any final
    *        validation and data correction before then storing the object(s) in the database.  Most validation should
    *        already have been done via the XSD, but there are some validation rules have to be done in code, including
    *        checking for duplicates and name clashes.
    *
    *        For BeerXML and BeerJSON, it was fine to load all records into memory and then call this function
    *        recursively (from the root record) at the end.  However, with the introduction of Local IDs in dotBeer,
    *        we now need to call after each child of the root record is read in.  This is because, eg, we need to have
    *        all the Mashes stored in the DB before we read the Recipes.  Nonetheless, we still want the recursive
    *        behaviour for "owned" records -- eg we want to process MashSteps after storing the Mash record that owns
    *        them.
    *
    *        Child classes may override this function to extend functionality but should make sure to call this base
    *        class version to ensure child nodes are saved.
    *
    * \param targetFolderPath
    * \param containingEntity If not null, this is the entity that contains this one.  Eg, for a MashStep it should
    *                         always be the containing Mash.  For a Style inside a Recipe, this will be a pointer to
    *                         the Recipe, but for a freestanding Style, this will be null.
    * \param userMessage Where to append any error messages that we want the user to see on the screen
    * \param stats This object keeps tally of how many records (of each type) we skipped or stored
    *
    * \return \b Succeeded, if processing succeeded, \b Failed, if there was an unresolvable problem, \b FoundDuplicate
    *         if the current record is a duplicate of one already in the DB and should be skipped.
    */
   [[nodiscard]] virtual ProcessingResult normaliseAndStoreInDb(QString const & targetFolderPath,
                                                                std::shared_ptr<NamedEntity> const containingEntity,
                                                                QTextStream & userMessage,
                                                                ImportRecordCount & stats) {
      //
      // If this is a Recipe, we need to turn its calculations off until we have stored and linked all its child objects
      // (ingredient additions, mash, boil, etc).  Otherwise, when storing the Recipe in the database reads its
      // calculated properties (OG, IBU, etc), they get calculated -- and cached -- for a recipe with no ingredients.
      // (See comment in model/RecipeUtils.h.)
      //
      // Note that we hold on to our own pointer to the Recipe as, if it turns out to be a duplicate,
      // this->m_namedEntity will get changed to point to the existing Recipe of which it is a duplicate.
      //
      std::shared_ptr<Recipe> const recipe = std::dynamic_pointer_cast<Recipe>(this->m_namedEntity);
      std::optional<RecipeUtils::SuspendRecipeCalcs> suspendRecipeCalcs;
      if (recipe) {
         suspendRecipeCalcs.emplace(recipe);
      }

      std::optional<QString> missingValuesWarning = std::nullopt;
      if (this->m_namedEntity) {
         qDebug() <<
            Q_FUNC_INFO << "Normalise and store " << this->recordDefinition().m_namedEntityClassName << "(" <<
            this->m_namedEntity->metaObject()->className() << "):" << this->m_namedEntity->name();

         //
         // This needs to be before we look for duplicates, because what we already have in the DB should not be missing
         // any values we require.
         //
         missingValuesWarning = this->supplyMissingValues();

         //
         // If the object we are reading in is a duplicate of something we already have (and duplicates are not allowed)
         // then skip over this record (and any records it contains).  (This is _not_ an error, so we return true rather
         // than false in this event.)
         //
         // Note, however, that some objects -- in particular those such as Recipe that contain other objects -- need
         // to be further along in their construction (ie have had all their contained objects added) before we can
         // determine whether they are duplicates.  This is why we check again, after storing in the DB, below.
         //
         if (this->resolveDuplicates()) {
            qDebug() <<
               Q_FUNC_INFO << "(Early found) duplicate" << this->recordDefinition().m_namedEntityClassName <<
               (this->includedInStats() ? " will" : " won't") << " be included in stats";
            if (this->includedInStats()) {
               stats.skipped(*this->recordDefinition().m_namedEntityClassName);
            }
            return SerializationRecord::ProcessingResult::FoundDuplicate;
         }

         this->nameAfterContainingRecipeIfNeeded(containingEntity);
         this->normaliseName();

         // Some classes of object are owned by their containing entity and can't sensibly be saved without knowing what
         // it is.  Subclasses of XmlRecord will override setContainingEntity() to pass the info in if it is needed (or
         // ignore it if not).
         this->setContainingEntity(containingEntity);

         //
         // If this is the sort of thing that can have folders, then set its folder.  (If the record in the file said
         // what (sub)folder it was in -- see m_folderSubPath -- then that is relative to targetFolderPath.  This is
         // handled in NamedEntityRecordBase::doSetFolderPath.)
         //
         this->setFolderPath(targetFolderPath);

         // Now we're ready to store in the DB
         if (int const id = this->storeNamedEntityInDb();
             id <= 0) {
            userMessage << "Error storing " << this->m_namedEntity->metaObject()->className() <<
            " in database.  See logs for more details";
            return SerializationRecord::ProcessingResult::Failed;
         }
      }

      SerializationRecord::ProcessingResult processingResult;

      //
      // Finally (well, nearly) orchestrate storing any contained records
      //
      // Note, of course, that this still needs to be done, even if nullptr == this->m_namedEntity, because that just means
      // we're processing the root node.
      //
      if (this->normaliseAndStoreChildRecordsInDb(targetFolderPath, userMessage, stats)) {
         //
         // Now all the processing succeeded, we do that final duplicate check for any complex object such as Recipe that
         // had to be fully constructed before we could meaningfully check whether it's the same as something we already
         // have in the object store.
         //
         if (nullptr == this->m_namedEntity.get()) {
            // Child records OK and no duplicate check needed (root record), which also means no further processing
            // required.
            return SerializationRecord::ProcessingResult::Succeeded;
         }
         processingResult = this->resolveDuplicates() ? SerializationRecord::ProcessingResult::FoundDuplicate :
                                                        SerializationRecord::ProcessingResult::Succeeded;
      } else {
         // There was a problem with one of our child records
         processingResult = SerializationRecord::ProcessingResult::Failed;
      }

      if (nullptr != this->m_namedEntity.get()) {
         //
         // We potentially do stats for everything except failure
         //
         if (SerializationRecord::ProcessingResult::FoundDuplicate == processingResult) {
            qDebug() <<
               Q_FUNC_INFO << "(Late found) duplicate" << this->recordDefinition().m_namedEntityClassName << "(" <<
               this->recordDefinition().m_localisedEntityName << ") #" << this->m_namedEntity->key() <<
               (this->includedInStats() ? " will" : " won't") << " be included in stats";
            if (this->includedInStats()) {
               stats.skipped(this->recordDefinition().m_localisedEntityName);
            }
         } else {
            if (SerializationRecord::ProcessingResult::Succeeded == processingResult && this->includedInStats()) {
               qDebug() <<
                  Q_FUNC_INFO << "Completed reading" << this->recordDefinition().m_namedEntityClassName << "#" <<
                  this->m_namedEntity->key() << " (which" <<
                  (this->includedInStats() ? "will" : "won't") << "be included in stats)";
               stats.processedOk(this->recordDefinition().m_localisedEntityName);
            }
            if (SerializationRecord::ProcessingResult::Succeeded == processingResult && missingValuesWarning) {
               // This is the name after any changes made by this->normaliseName(), so the user can find the item
               stats.changedOnImport(*missingValuesWarning, this->m_namedEntity->name());
            }
         }

         //
         // Clean-up if things went wrong.  (Note that resolveDuplicates will already have deleted any newly-read-in
         // duplicate, so we don't have any clean-up to do for SerializationRecord::ProcessingResult::FoundDuplicate.)
         //
         if (SerializationRecord::ProcessingResult::Failed == processingResult) {
            //
            // If we reach here, it means there was a problem with one of our child records.  We've already stored our
            // NamedEntity record in the DB, so we need to try to undo that by deleting it.  It is the responsibility of
            // each NamedEntity subclass to take care of deleting any owned stored objects, via the virtual member function
            // NamedEntity::hardDeleteOwnedEntities().  So we don't have to worry about child records that have already
            // been stored.  (Eg if this is a Mash, and we stored it and 2 MashSteps before hitting an error on the 3rd
            // MashStep, then deleting the Mash from the DB will also result in those 2 stored MashSteps getting deleted
            // from the DB.)
            //
            qDebug() <<
               Q_FUNC_INFO << "Deleting stored" << this->recordDefinition().m_namedEntityClassName <<
               "as failed to read all child records";
            this->deleteNamedEntityFromDb();
         }
      }

      //
      // For a recipe, we can't rely on the steps of ingredient additions in a file making sense (eg a JSON schema can't
      // check that an addition to mash step 3 is in a recipe whose mash has at least 3 steps).  So, now the Recipe and
      // all its contents are stored, we correct any that don't.  (Recipe::correctAdditionSteps logs a warning for each
      // one.)  For BeerXML, there are no steps for additions in the standard, but our STEP extension tag provides them.
      //
      if (recipe && SerializationRecord::ProcessingResult::Succeeded == processingResult) {
         recipe->correctAdditionSteps();
      }

      return processingResult;
   }

   [[nodiscard]] virtual bool normaliseAndStoreChildRecordsInDb(QString const & targetFolderPath,
                                                                QTextStream & userMessage,
                                                                ImportRecordCount & stats) {
      //
      // We are assuming it does not matter which order different children are processed in.
      //
      // Where there are several children of the same type, we need to process them in the same order as they were read
      // in from the XML/JSON document because, in some cases, this order matters.  In particular, in both BeerXML and
      // BeerJSON, the Mash Steps inside a Mash (eg for BeerXML the MASH_STEP tags inside a MASH_STEPS tag inside a MASH
      // tag) are stored in order without any other means of identifying order.
      //
      // So it's simplest just to process all the child records in the order they were read out of the XML document.
      // This is the advantage of storing things in a list such as QVector.  (Alternatives such as QMultiHash iterate
      // through items that share the same key in the opposite order to which they were inserted and don't offer STL
      // reverse iterators, so going backwards would be a bit clunky.)
      //
      qDebug() <<
         Q_FUNC_INFO << "this->m_childRecordSets for" << this->m_recordDefinition << "has" <<
         this->m_childRecordSets.size() << "entries";
      for (auto & childRecordSet : this->m_childRecordSets) {
         if (childRecordSet.parentFieldDefinition) {
            qDebug() <<
               Q_FUNC_INFO << this->m_recordDefinition << ": childRecordSet" << *childRecordSet.parentFieldDefinition <<
               "now holds" << childRecordSet.records.size() << "record(s)";
         } else {
            qDebug() << Q_FUNC_INFO << "Top-level record has" << childRecordSet.records.size() << "entries";
         }

         // If the list of children is empty, there is no work to do.  Explicitly move on to the next loop item.  (This
         // means that, in the code below, we know the list is non-empty, so it's valid to look at the first item etc.)
         if (0 == childRecordSet.records.size()) {
            continue;
         }

         QList< std::shared_ptr<NamedEntity> > processedChildren;
         for (auto & childRecord : childRecordSet.records) {
            // The childRecord variable is a reference to a std::unique_ptr (because the vector we're looping over owns the
            // records it contains), which is why we have all the "member of pointer" (->) operators below.
            qDebug() <<
               Q_FUNC_INFO << "Storing" << childRecord->m_recordDefinition.m_namedEntityClassName << "child of" <<
               this->m_recordDefinition.m_namedEntityClassName << ":" << this->m_namedEntity;
            if (SerializationRecord::ProcessingResult::Failed ==
               childRecord->normaliseAndStoreInDb(targetFolderPath, this->m_namedEntity, userMessage, stats)) {
               return false;
            }
            processedChildren.append(childRecord->m_namedEntity);
         }

         //
         // Now we've stored the child record (or recognised it as a duplicate of one we already hold), we want to link it
         // (or as the case may be the record it's a duplicate of) to the parent.  If this is possible via a property (eg
         // the style on a recipe), then we can just do that here.  Otherwise the work needs to be done in the appropriate
         // subclass of XmlNamedEntityRecord.
         //
         // We can't use the presence or absence of a property name to determine whether the child record can be set via
         // a property because some properties are read-only (and need to be present in the FieldDefinition for export to
         // XML to work).  Instead we distinguish between two types of records: Record, which can be set via a
         // property, and ListOfRecords, which can't.
         //
         if (childRecordSet.parentFieldDefinition) {
            auto const & fieldDefinition{*childRecordSet.parentFieldDefinition};
            Q_ASSERT(std::holds_alternative<RecordDefinitionType const *>(fieldDefinition.valueDecoder));
            Q_ASSERT(std::get              <RecordDefinitionType const *>(fieldDefinition.valueDecoder));
            RecordDefinitionType const & childRecordDefinition{
               *std::get<RecordDefinitionType const *>(fieldDefinition.valueDecoder)
            };

            auto const & propertyPath = fieldDefinition.propertyPath;
            if (!propertyPath.isNull()) {
               // It's a coding error if we had a property defined for a record that's not trying to populate a NamedEntity
               // (ie for the root record).
               if (!this->m_namedEntity) {
                  qCritical() << Q_FUNC_INFO << "Property path" << propertyPath << "set with no NamedEntity!";
                  Q_ASSERT(false);
               }

               QVariant valueToSet;
               //
               // How we set the property depends on whether this is a single child record or an array of them
               //
               if (fieldDefinition.type != RecordDefinitionType::FieldType::ListOfRecords) {
                  // It's a coding error if we ended up with more than on child when there's only supposed to be one!
                  if (processedChildren.size() > 1) {
                     qCritical() <<
                        Q_FUNC_INFO << "Only expecting one record for" << propertyPath << "property on" <<
                        this->m_recordDefinition.m_namedEntityClassName << "object, but found" << processedChildren.size();
                     Q_ASSERT(false);
                  }

                  //
                  // We need to pass a pointer to the relevant subclass of NamedEntity (call it of class ChildEntity for
                  // the sake of argument) in to the property setter (inside a QVariant).  As in JsonRecord::toJson, we
                  // need to handle any of the following forms:
                  //    ChildEntity *                               -- eg Equipment *
                  //    std::shared_ptr<ChildEntity>                -- eg std::shared_ptr<Mash>
                  //    std::optional<std::shared_ptr<ChildEntity>> -- eg std::optional<std::shared_ptr<Boil>>
                  //
                  // First we assert that they type is _some_ sort of pointer, otherwise it's a coding error.
                  //
                  auto const & typeInfo = fieldDefinition.propertyPath.getTypeInfo(*this->m_recordDefinition.m_typeLookup);
                  Q_ASSERT(typeInfo.pointerType != TypeInfo::PointerType::NotPointer);

                  if (typeInfo.pointerType == TypeInfo::PointerType::RawPointer) {
                     // For a raw pointer, we don't have to upcast as the pointer will get upcast in the setter during the
                     // extraction from QVariant
                     valueToSet = QVariant::fromValue(processedChildren.first().get());
                  } else {
                     // Should be the only possibility left.
                     Q_ASSERT(typeInfo.pointerType == TypeInfo::PointerType::SharedPointer);
                     Q_ASSERT(childRecordDefinition.m_upAndDownCasters.m_pointerUpcaster);
                     valueToSet = QVariant::fromValue(
                        childRecordDefinition.m_upAndDownCasters.m_pointerUpcaster(processedChildren.first())
                     );
                  }

               } else {
                  //
                  // Multi-item setters for class T all take a list of shared pointers to T, so we need to upcast from
                  // our list of shared pointers to NamedEntity.
                  //
                  // Note that we need the child's upcaster, not the parent's.  Eg, if we are setting the hopAdditions
                  // property on a Recipe, we need the RecipeAdditionHop upcaster to cast
                  // QList<std::shared_ptr<NamedEntity> > to QList<std::shared_ptr<RecipeAdditionHop> >
                  //
                  valueToSet =
                     childRecordSet.records.at(0)->m_recordDefinition.m_upAndDownCasters.m_listUpcaster(processedChildren);
               }

               qDebug() <<
                  Q_FUNC_INFO << "Setting" << propertyPath << "property on" <<
                  this->m_recordDefinition.m_namedEntityClassName << "with" << processedChildren.size() << "value(s):" <<
                  valueToSet;
               if (!propertyPath.setValue(*this->m_namedEntity, valueToSet)) {
                  // It's a coding error if we could not set the property we use to pass in the child records
                  qCritical() <<
                     Q_FUNC_INFO << "Could not write" << propertyPath << "property on" <<
                     this->m_recordDefinition.m_namedEntityClassName;
                  Q_ASSERT(false);
                  return false;
               }
            }
         }
      }

      return true;

   }

protected:

   /**
    * \brief Checks whether the \b NamedEntity for this record is, in all the ways that count, a duplicate of one we
    *        already have stored in the DB
    *
    *        Note that this is \b not a \c const function as, in the case that we do find a duplicate, we will update
    *        some of our internal data to point to the existing stored \c NamedEntity and delete the newly read-in
    *        duplicate.
    *
    * \return \b true if this is a duplicate and should be marked in the stats as skipped rather than stored
    */
   [[nodiscard]] virtual bool resolveDuplicates() {
      // Base class does not have a NamedEntity so nothing to check
      // Strictly, it's a coding error if this function is called, as caller should first check whether there is a
      // NamedEntity, and subclasses that do have one should override this function.
      Q_ASSERT(false && "Trying to check for duplicate NamedEntity when there is none");
      return false;
   }

   /**
    * \brief If the \b NamedEntity for this record is supposed to have globally unique names, then this method will
    *        check the current name and modify it if necessary.  NB: This function should be called _after_
    *        \b isDuplicate().
    */
   virtual void normaliseName() {
      // Base class does not have a NamedEntity so nothing to normalise
      // Strictly, it's a coding error if this function is called, as caller should first check whether there is a
      // NamedEntity, and subclasses that do have one should override this function.
      Q_ASSERT(false && "Trying to normalise name of NamedEntity when there is none");
      return;
   }

   /**
    * \brief If the \b NamedEntity for this record needs to know about its containing entity (because it is owned by
    *        that containing entity), this function should set it - eg this is where a \b BrewLog gets its \b Recipe
    *        set.  For other classes, this function is a no-op.
    */
   virtual void setContainingEntity([[maybe_unused]] std::shared_ptr<NamedEntity> containingEntity) {
      // Base class does not have a NamedEntity or a container, so nothing to do
      // Strictly, it's a coding error if this function is called, as caller should first check whether there is a
      // NamedEntity, and subclasses that do have one should override this function.
      Q_ASSERT(false && "Trying to set containing entity when there is none");
      return;
   }

   // Name-value pairs containing all the field data from the XML or JSON record that will be used to construct/populate
   // this->m_namedEntity
   NamedParameterBundle m_namedParameterBundle;

   /**
    * \brief If the record we read in had a folder path (eg dotBeer \c folder_path or our BeerXML \c FOLDER_PATH
    *        extension tag), this is it.  It is relative to the folder into which we are importing.  We store it here,
    *        rather than in \c m_namedParameterBundle, because we can only apply it once we know the target folder (in
    *        \c normaliseAndStoreInDb).
    */
   std::optional<QString> m_folderSubPath = std::nullopt;

   //
   // If we created a new NamedEntity (ie Hop/Yeast/Recipe/etc) object to populate with data read in from an XML or JSON
   // file, then we need to ensure it is properly destroyed if we abort that processing.  Putting it in this RAII
   // container handles that automatically for us.
   //
   // Once the object is populated, and we give ownership to the relevant Object Store there will be another instance of
   // this shared pointer (in the object store), which is perfect because, at this point, we don't want the new
   // Hop/Yeast/Recipe/etc object to be destroyed when the XmlNamedEntityRecord or JsonNamedEntityRecord is destroyed
   // (typically at end of document processing).
   //
   std::shared_ptr<NamedEntity> m_namedEntity;

   CodingType const & m_coding;

   RecordDefinitionType const & m_recordDefinition;

   //
   // Keep track of any child (ie contained) records as we're reading in FROM a JSON file.  (NB: We don't need to do
   // this when writing out TO a JSON file as we don't have to worry about duplicate detection or construction order
   // etc.)
   //
   // This is used both for lists of children (eg hop additions in a recipe, or steps in a mash) and for single children
   // (eg boil of a recipe, mash of a recipe).
   //
   // Note that we don't use QVector here or below as it always wants to be able to copy things, which doesn't play
   // nicely with there being a std::unique_ptr inside the ChildRecordSet struct.  OTOH, std::vector is guaranteed to
   // be able to hold std_unique_ptr (provided, of course, that we use move semantics to put the elements in the
   // vector).
   //
   struct ChildRecordSet {
      /**
       * \brief This holds info about the attribute/field to which this set of child records relates.  Eg, if a recipe
       *        record has hop addition and fermentable addition child records, then it needs to know which is which and
       *        how to connect them with the recipe.
       *
       *        If it's \c nullptr then that means this is a top-level record (eg just a hop variety rather than a use
       *        of a hop in a recipe), in which, once the records are read in, there's no further work to do: the
       *        records do not need to be connected with anything else.
       */
      RecordDefinitionType::FieldDefinition const * parentFieldDefinition;

      /**
       * \brief The actual child record(s)
       */
      std::vector< std::unique_ptr<Derived> > records;
   };

   std::vector<ChildRecordSet> m_childRecordSets;

   /**
    * \brief A Mash, Boil or Fermentation can be shared between Recipes, so it's helpful for it to have a meaningful
    *        name.  If one that we read in as part of a Recipe has no name (which is valid in BeerXML, for instance), we
    *        name it after the Recipe, in the same way as \c Recipe::nonOptionalItem does for ones created in the app,
    *        eg "Mash for Oatmeal Stout".  (Otherwise \c normaliseName would call it something like "Unnamed Mash".)
    *
    *        Note that \c normaliseName (which is called afterwards) will still deal with any name clash, eg if the same
    *        file has two recipes with the same name.
    */
   void nameAfterContainingRecipeIfNeeded(std::shared_ptr<NamedEntity> const & containingEntity) {
      if (!this->m_namedEntity || !this->m_namedEntity->name().trimmed().isEmpty()) {
         return;
      }
      auto const recipe = std::dynamic_pointer_cast<Recipe>(containingEntity);
      if (!recipe) {
         return;
      }
      NamedEntity * const namedEntity = this->m_namedEntity.get();
      if (dynamic_cast<Mash *>(namedEntity) || dynamic_cast<Boil *>(namedEntity) ||
          dynamic_cast<Fermentation *>(namedEntity)) {
         namedEntity->setName(
            Recipe::tr("%1 for %2").arg(this->recordDefinition().m_localisedEntityName, recipe->name())
         );
      }
      return;
   }

   /**
    * \brief When reading, add a new (empty) \c ChildRecordSet to \c m_childRecordSets for the supplied field
    *
    * \return Reference to the new \c ChildRecordSet
    */
   ChildRecordSet & addChildRecordSet(FieldDefinition const & parentFieldDefinition) {
      this->m_childRecordSets.push_back(ChildRecordSet{&parentFieldDefinition, {}});
      return this->m_childRecordSets.back();
   }

};

#endif