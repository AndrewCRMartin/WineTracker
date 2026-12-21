/**
 * \file   db.h
 * \brief  Reading from and adding to the winetracker database.
 */

#ifndef DB_H
#define DB_H

#include <glib.h>
#include <libpq-fe.h>
#include "fields.h"

/** Connection used when neither -d nor WINETRACKER_DB says otherwise. */
#define DB_DEFAULT_CONNINFO "dbname=winetracker host=db"

PGconn    *DbConnect(const char *conninfo, GString *error);
gboolean   DbCheckConnection(PGconn *conn, GString *error);
GPtrArray *DbListValues(PGconn *conn, const FormSpec *form,
                        const Field *field, GString *error);
int        DbTextLength(PGconn *conn, const FormSpec *form,
                        const Field *field);
gboolean   DbAddRow(PGconn *conn, const FormSpec *form,
                    const char * const *texts, int *newKey,
                    int *badField, GString *error);

#endif
