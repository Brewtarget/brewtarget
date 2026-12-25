/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * database/DbTransaction.cpp is part of Brewtarget, and is copyright the following authors 2021-2026:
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
#include "database/DbTransaction.h"

#include <utility>
#include <vector>

#include <QDebug>
#include <QHash>
#include <QSqlError>

#include "database/Database.h"
#include "Logging.h"

namespace {
   /**
    * \brief What we need to know about the transaction in progress on a given DB connection
    */
   struct TransactionState {
      //! How many \c DbTransaction objects have been started but not yet finished on this connection
      int  depth  = 0;
      //! Set if we could not start the transaction, or if any inner transaction was not committed
      bool failed = false;
      //! See \c DbTransaction::onRollback
      std::vector<std::function<void()>> undoFunctions = {};
   };

   /**
    * \brief The transactions currently in progress, keyed by connection name.
    *
    *        Each thread has its own DB connections (see comment in database/Database.h), so this can be thread_local,
    *        which saves us having to do any locking.
    */
   thread_local QHash<QString, TransactionState> transactionsInProgress;
}

DbTransaction::DbTransaction(Database & database,
                             QSqlDatabase & connection,
                             QString const & nameForLogging,
                             DbTransaction::SpecialBehaviours specialBehaviours) :
   database{database},
   connection{connection},
   nameForLogging{nameForLogging},
   committed{false},
   specialBehaviours{specialBehaviours},
   isOutermost{!transactionsInProgress.contains(connection.connectionName())} {

   if (!this->isOutermost) {
      // It's a coding error to try to disable or defer foreign keys on an inner transaction -- see comments in header
      // file
      Q_ASSERT(!this->specialBehaviours.testFlag(SpecialBehaviour::DISABLE_FOREIGN_KEYS));
      Q_ASSERT(!this->specialBehaviours.testFlag(SpecialBehaviour::DEFER_FOREIGN_KEYS));
      TransactionState & state = transactionsInProgress[this->connection.connectionName()];
      ++state.depth;
      qDebug() <<
         Q_FUNC_INFO << "Database transaction" << this->nameForLogging << "is inside another (depth" << state.depth <<
         ")";
      return;
   }

   // Note that, on SQLite at least, turning foreign keys on and off has to happen outside a transaction, so we have to
   // be careful about the order in which we do things.
   if (this->specialBehaviours.testFlag(SpecialBehaviour::DISABLE_FOREIGN_KEYS)) {
      if (!this->database.setForeignKeysEnabled(false, connection)) {
         throw QString("Could not disable foreign keys for database");
      }
   }

   // Normally leave the next line commented out
//   qDebug().noquote() << Q_FUNC_INFO << Logging::getStackTrace();

   bool succeeded = this->connection.transaction();
   qDebug() <<
      Q_FUNC_INFO << "Database transaction" << this->nameForLogging << "begin: " << (succeeded ? "succeeded" : "failed");
   if (!succeeded) {
      qCritical() <<
         Q_FUNC_INFO << "Unable to start database transaction" << this->nameForLogging << ":" << connection.lastError().text();
      qCritical().noquote() << Q_FUNC_INFO << Logging::getStackTrace();
   }

   // Unlike disabling foreign keys, deferring them has to happen inside the transaction
   if (succeeded && this->specialBehaviours.testFlag(SpecialBehaviour::DEFER_FOREIGN_KEYS)) {
      succeeded = this->database.deferForeignKeyChecks(connection);
   }

   // NB: This needs to come after the throw above, because our destructor does not run if the constructor throws
   transactionsInProgress.insert(this->connection.connectionName(),
                                 TransactionState{.depth = 1, .failed = !succeeded});
   return;
}

DbTransaction::~DbTransaction() {
   // Normally leave the next line commented out
//   qDebug() << Q_FUNC_INFO;

   if (!this->isOutermost) {
      if (!this->committed) {
         qCritical() <<
            Q_FUNC_INFO << "Database transaction" << this->nameForLogging << "failed, so the transaction it is inside "
            "will be rolled back";
         transactionsInProgress[this->connection.connectionName()].failed = true;
         this->markFinished();
      }
      return;
   }

   std::vector<std::function<void()>> undoFunctions;
   if (!committed) {
      undoFunctions = std::move(transactionsInProgress[this->connection.connectionName()].undoFunctions);
      this->markFinished();
      bool const succeeded = this->connection.rollback();
      qDebug() <<
         Q_FUNC_INFO << "Database transaction" << this->nameForLogging << "rollback: " <<
         (succeeded ? "succeeded" : "failed");
      if (!succeeded) {
         // Note that, for some errors (eg disk full), SQLite will already have rolled back the transaction itself.  In
         // this case, we'll get a "no transaction is active" error here, which is harmless.
         qCritical() <<
            Q_FUNC_INFO << "Unable to rollback database transaction" << this->nameForLogging << ":" <<
            connection.lastError().text();
      }
   }

   // See comment above about why we need to do this _after_ the transaction has finished
   if (this->specialBehaviours.testFlag(SpecialBehaviour::DISABLE_FOREIGN_KEYS)) {
      if (!this->database.setForeignKeysEnabled(true, connection)) {
         qCritical() <<
            Q_FUNC_INFO << "Unable to re-enable foreign keys" << this->nameForLogging << ":" <<
            connection.lastError().text();
      }
   }

   //
   // By this point, there is no transaction in progress, so it doesn't matter if any of these functions starts a new one
   // (eg because removing an object causes something else to be updated).
   //
   if (!undoFunctions.empty()) {
      qInfo() <<
         Q_FUNC_INFO << "Undoing" << undoFunctions.size() << "in-memory changes from database transaction" <<
         this->nameForLogging;
      for (auto undoFunction = undoFunctions.crbegin(); undoFunction != undoFunctions.crend(); ++undoFunction) {
         (*undoFunction)();
      }
   }

   if (!this->committed && this->specialBehaviours.testFlag(SpecialBehaviour::TELL_USER_ON_FAILURE)) {
      Database::tellUserAboutWriteFailure();
   }
   return;
}

void DbTransaction::markFinished() {
   QString const connectionName = this->connection.connectionName();
   if (this->isOutermost) {
      // It's a coding error if an outer transaction finishes before an inner one
      Q_ASSERT(1 == transactionsInProgress.value(connectionName).depth);
      transactionsInProgress.remove(connectionName);
   } else {
      Q_ASSERT(transactionsInProgress.value(connectionName).depth > 1);
      --transactionsInProgress[connectionName].depth;
   }
   return;
}

bool DbTransaction::isOk() const {
   return !transactionsInProgress.value(this->connection.connectionName()).failed;
}

bool DbTransaction::commit() {
   if (!this->isOk()) {
      qCritical() <<
         Q_FUNC_INFO << "Not committing database transaction" << this->nameForLogging << "because of previous errors";
      return false;
   }

   if (!this->isOutermost) {
      // The real commit happens when the outermost transaction is committed
      this->committed = true;
      this->markFinished();
      return true;
   }

   this->committed = connection.commit();
   qDebug() <<
      Q_FUNC_INFO << "Database transaction" << this->nameForLogging << "commit: " << (this->committed ? "succeeded" : "failed");
   if (this->committed) {
      // NB: We need to do this here, rather than in the destructor, because callers might do things that start another
      //     transaction before this object goes out of scope.  (Eg ObjectStore::insert() sets the new object's key.)
      this->markFinished();
   } else {
      qCritical() <<
         Q_FUNC_INFO << "Unable to commit database transaction" << this->nameForLogging << ":" << connection.lastError().text();
   }
   return this->committed;
}

void DbTransaction::onRollback(QSqlDatabase const & connection, std::function<void()> undoFunction) {
   if (auto state = transactionsInProgress.find(connection.connectionName());
       state != transactionsInProgress.end()) {
      state->undoFunctions.push_back(std::move(undoFunction));
   }
   return;
}
