/**
 * \file   dbsetup.h
 * \brief  Creating the database and its tables, and bringing them up to
 *         date.
 */

#ifndef DBSETUP_H
#define DBSETUP_H

#include <glib.h>
#include <libpq-fe.h>

/** The version of the tables this winemanager uses: the schema_version
    that db/create.sql and db/update.sql set (change all three together).
    winemanager offers to run db/update.sql on older tables. */
#define DB_SCHEMA_VERSION 2

gboolean DbCreate(const char *name, const char *host, const char *user,
                  const char *password, GString *done, GString *error);
gboolean DbHasTables(PGconn *conn);
gboolean DbNeedsUpdate(PGconn *conn);
gboolean DbUpdate(PGconn *conn, GString *error);

#endif
