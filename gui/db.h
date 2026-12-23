/**
 * \file   db.h
 * \brief  Reading from, adding to and changing the winetracker database.
 */

#ifndef DB_H
#define DB_H

#include <glib.h>
#include <libpq-fe.h>
#include "fields.h"

/** Connection used when neither -d nor WINETRACKER_DB says otherwise. */
#include "dbconn.h"   /* DB_DEFAULT_CONNINFO, made by the Makefile */

/* General helpers, also used by move.c */
PGresult  *DbRunQuery(PGconn *conn, const char *sql, int nParams,
                      const char * const *params, GString *error);
gboolean   DbRunCommand(PGconn *conn, const char *sql, GString *error);
char      *DbQueryValue(PGconn *conn, const char *sql, int nParams,
                        const char * const *params, GString *error);
gboolean   DbLockTable(PGconn *conn, const char *table, GString *error);
char      *DbNextKey(PGconn *conn, const char *table, const char *key,
                     GString *error);

/* Connecting, and adding, reading and changing rows of a form */
PGconn    *DbConnect(const char *conninfo, GString *error);
gboolean   DbCheckConnection(PGconn *conn, GString *error);
GPtrArray *DbListValues(PGconn *conn, const FormSpec *form,
                        const Field *field, GString *error);
int        DbTextLength(PGconn *conn, const FormSpec *form,
                        const Field *field);
gboolean   DbAddRow(PGconn *conn, const FormSpec *form,
                    const char * const *texts, int *newKey,
                    int *badField, GString *error);
char     **DbReadRow(PGconn *conn, const FormSpec *form, int key,
                     GString *error);
gboolean   DbUpdateRow(PGconn *conn, const FormSpec *form, int key,
                       const char * const *texts, int *badField,
                       GString *error);
gboolean   DbAddRows(PGconn *conn, const FormSpec *form, int nRows,
                     const char * const * const *rows, int *firstKey,
                     int *badRow, int *badField, GString *error);

#endif
