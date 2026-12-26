/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * database/DbTransaction.h is part of Brewtarget, and is copyright the following authors 2021-2026:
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
#ifndef DATABASE_DBTRANSACTION_H
#define DATABASE_DBTRANSACTION_H
#pragma once

#include <functional>

#include <QFlags> // For Q_DECLARE_FLAGS
#include <QSqlDatabase>

class Database;

/**
 * \brief RAII wrapper for transaction(), commit(), rollback() member functions of QSqlDatabase
 *
 *        \c DbTransaction objects can be nested, so that several DB updates that each have their own transaction (eg
 *        because they are done via different \c ObjectStore calls) can be combined into one that succeeds or fails as a
 *        whole.  Neither SQLite nor PostgreSQL has true nested transactions.  (If you naively try to nest them, then the
 *        inner BEGIN does nothing -- giving an error in SQLite and a warning in PostgreSQL -- but the inner COMMIT
 *        commits the OUTER transaction.)  So, we do the following:
 *           - Only the outermost \c DbTransaction (on a given DB connection) talks to the DB.
 *           - If an inner \c DbTransaction goes out of scope without \c commit() having been called, then the whole of
 *             the outermost transaction is marked as failed: nothing further can be committed in it, and it will be
 *             rolled back when the outermost \c DbTransaction goes out of scope.
 *
 *        A transaction is finished once \c commit() has succeeded, even if the \c DbTransaction object is still in scope.
 *        So, eg, if another \c DbTransaction is constructed after the outermost one was committed, then it is a new
 *        outermost transaction.
 *
 *        NOTE that rolling back a transaction does not, in itself, undo any changes to objects in memory.  However, if
 *        new objects were stored inside the transaction, they are removed from the relevant \c ObjectStore -- see
 *        \c onRollback and \c ObjectStore::insert.  Other changes (ie to objects that already existed) are not undone,
 *        which is one of the reasons we ask the user to restart the program if there is a problem with the database.
 */
class DbTransaction {
public:
   /**
    * \brief Optional extra things that a transaction can do.
    *
    *        These are flags, ie they are independent of each other and can be combined via the | operator.  We can still
    *        use an \c enum \c class because \c Q_DECLARE_FLAGS and \c Q_DECLARE_OPERATORS_FOR_FLAGS below give us
    *        type-safe versions of the operators we need.
    */
   enum class SpecialBehaviour {
      /**
       * Disable foreign keys for the duration of this transaction.  This can only be done on an outermost transaction
       * because SQLite does not allow foreign keys to be turned on or off inside a transaction.
       *
       * This must not be used on PostgreSQL, as it needs permissions that a DB user does not normally have -- see
       * comment in \c Database::setForeignKeysEnabled.
       */
      DISABLE_FOREIGN_KEYS = (1 << 0),
      /**
       * If the transaction fails, show the user the message from \c Database::writeFailureMessage().  This has no
       * effect on an inner transaction, as it is then for whoever started the outermost transaction to decide what, if
       * anything, to tell the user.
       */
      TELL_USER_ON_FAILURE = (1 << 1),
      /**
       * Don't check foreign keys until the transaction is committed, so that, eg, things can be inserted in any order.
       * If there are any invalid foreign keys at that point, then the commit fails.  Unlike \c DISABLE_FOREIGN_KEYS,
       * this does not need any special permissions on PostgreSQL.  However, there, it only has an effect on foreign
       * keys that were created as DEFERRABLE -- see comment in \c Database::deferForeignKeyChecks.
       *
       * This can only be done on an outermost transaction because it affects everything up to the final commit.
       */
      DEFER_FOREIGN_KEYS   = (1 << 2),
   };
   Q_DECLARE_FLAGS(SpecialBehaviours, SpecialBehaviour)

   /**
    * \brief Constructing a \c DbTransaction will start a DB transaction (unless there is already one in progress on
    *        this connection, in which case we become part of that one).
    */
   DbTransaction(Database & database,
                 QSqlDatabase & connection,
                 QString const & nameForLogging = "???",
                 SpecialBehaviours specialBehaviours = {});

   /**
    * \brief When a \c DbTransaction goes out of scope and its destructor is called, the transaction started in the
    *        constructor will be rolled back -- unless the caller already successfully called \c commit().  (For an
    *        inner transaction, the rollback happens when the outermost transaction finishes.)
    */
   ~DbTransaction();

   /**
    * \brief Whether it is worth trying to do anything in this transaction
    *
    *        If this returns \c false, callers should bail out without attempting any DB queries.  Otherwise, if we did
    *        not manage to start a transaction, any query that did work would be committed immediately.  The same applies
    *        on SQLite after certain errors (eg disk full) that make it roll back the whole transaction itself.  And, on
    *        PostgreSQL, once one query in a transaction has failed, all subsequent ones do too, including preparing a
    *        query, which makes \c BtSqlQuery throw an exception.
    *
    * \returns \c false if we were unable to start the transaction, or if an inner transaction already failed; \c true
    *          otherwise
    */
   [[nodiscard]] bool isOk() const;

   /**
    * \brief Commits the transaction started in the constructor.  For an inner transaction, nothing is written to the DB
    *        until the outermost transaction is committed.
    *
    * \returns \c true if the commit succeeded, \c false otherwise
    */
   [[nodiscard]] bool commit();

   /**
    * \brief Register something that needs to be done if the transaction currently in progress on a DB connection gets
    *        rolled back.  This is typically to undo something in memory that no longer makes sense if the corresponding
    *        DB change did not happen.
    *
    *        If there is a rollback, then, once it is done, the registered functions are called in the reverse of the
    *        order in which they were registered.  This means that, eg, things are removed before whatever contains them.
    *
    *        If there is no transaction in progress (eg because the caller's own transaction was not inside another one,
    *        and has now been committed) then there is nothing that could be rolled back, so this does nothing.
    *
    * \param connection
    * \param undoFunction Must not throw an exception
    */
   static void onRollback(QSqlDatabase const & connection, std::function<void()> undoFunction);

private:
   //! Update our record of what transactions are in progress, now that this one is finished
   void markFinished();

   Database & database;
   // This is intended to be a short-lived object, so it's OK to store a reference to a QSqlDatabase object
   QSqlDatabase & connection;
   // This is useful for diagnosing problems such as
   // 'Unable to start database transaction: "cannot start a transaction within a transaction Unable to begin transaction"'
   QString const nameForLogging;
   bool committed;
   SpecialBehaviours const specialBehaviours;
   //! Set in the constructor: \c true if there was no other transaction already in progress on this connection
   bool const isOutermost;

   // RAII class shouldn't be getting copied or moved
   DbTransaction(DbTransaction const &) = delete;
   DbTransaction & operator=(DbTransaction const &) = delete;
   DbTransaction(DbTransaction &&) = delete;
   DbTransaction & operator=(DbTransaction &&) = delete;

};

Q_DECLARE_OPERATORS_FOR_FLAGS(DbTransaction::SpecialBehaviours)

#endif