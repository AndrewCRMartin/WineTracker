/**
 * \file   db.c
 * \brief  Reading from, adding to and changing the winetracker database.
 *
 * Everything here is driven by the FormSpec and Field tables in
 * forms.c. Table and column names come from those tables and are put
 * into the SQL directly; anything the user typed is passed as a
 * parameter, never pasted into the SQL.
 *
 * The tables have no sequences, so new keys are MAX(key) + 1, as in
 * db/populate.pl. Each table is locked before its key is chosen, so two
 * copies of the program cannot pick the same key.
 */

#include <stdlib.h>
#include <string.h>
#include "db.h"

/**
 * \brief  Runs a query with text parameters and checks that it worked.
 * \param[in]  conn     Database connection
 * \param[in]  sql      The SQL, with $1, $2 ... for the parameters
 * \param[in]  nParams  Number of parameters
 * \param[in]  params   The parameters as text
 * \param[out] error    Set to the database's message if it failed
 * \return  The result, or NULL if it failed; free it with PQclear()
 */
PGresult *DbRunQuery(PGconn *conn, const char *sql, int nParams,
                     const char * const *params, GString *error)
{
    PGresult *result = PQexecParams(conn, sql, nParams, NULL, params,
                                    NULL, NULL, 0);
    ExecStatusType status = PQresultStatus(result);

    if((status != PGRES_COMMAND_OK) && (status != PGRES_TUPLES_OK))
    {
        g_string_printf(error, "Database error: %s",
                        PQresultErrorMessage(result));
        while((error->len > 0) &&
              g_ascii_isspace(error->str[error->len - 1]))
            g_string_truncate(error, error->len - 1);
        PQclear(result);
        return(NULL);
    }
    return(result);
}

/**
 * \brief  Runs a command that has no parameters and returns no rows.
 * \param[in]  conn   Database connection
 * \param[in]  sql    The command
 * \param[out] error  Set to the database's message if it failed
 * \return  TRUE if it worked
 */
gboolean DbRunCommand(PGconn *conn, const char *sql, GString *error)
{
    PGresult *result = DbRunQuery(conn, sql, 0, NULL, error);

    if(result == NULL)
        return(FALSE);
    PQclear(result);
    return(TRUE);
}

/**
 * \brief  Runs a query that returns one value, e.g. a key.
 * \param[in]  conn     Database connection
 * \param[in]  sql      The SQL, with $1, $2 ... for the parameters
 * \param[in]  nParams  Number of parameters
 * \param[in]  params   The parameters as text
 * \param[out] error    Set to the database's message if it failed
 * \return  The value (free it with g_free()), or NULL if the query
 *          failed or found no rows (error is empty if no rows)
 */
char *DbQueryValue(PGconn *conn, const char *sql, int nParams,
                   const char * const *params, GString *error)
{
    PGresult *result = DbRunQuery(conn, sql, nParams, params, error);
    char     *value  = NULL;

    if(result == NULL)
        return(NULL);
    if((PQntuples(result) > 0) && !PQgetisnull(result, 0, 0))
        value = g_strdup(PQgetvalue(result, 0, 0));
    PQclear(result);
    return(value);
}

/**
 * \brief  Locks a table against changes by anyone else, so that what
 *         is read from it stays true until the transaction ends.
 *
 * Must be called inside a transaction; the lock lasts until it ends.
 * Reading the table is still allowed, so the web pages keep working.
 *
 * \param[in]  conn   Database connection
 * \param[in]  table  Table name
 * \param[out] error  Set to the database's message if it failed
 * \return  TRUE if the table is locked
 */
gboolean DbLockTable(PGconn *conn, const char *table, GString *error)
{
    char    *sql = g_strdup_printf("LOCK TABLE %s IN SHARE ROW "
                                   "EXCLUSIVE MODE", table);
    gboolean ok  = DbRunCommand(conn, sql, error);

    g_free(sql);
    return(ok);
}

/**
 * \brief  Locks a table and works out the next free key in it.
 *
 * Must be called inside a transaction; the lock lasts until it ends.
 *
 * \param[in]  conn   Database connection
 * \param[in]  table  Table name
 * \param[in]  key    Its integer primary key
 * \param[out] error  Set to the database's message if it failed
 * \return  The new key as text (free it with g_free()), or NULL
 */
char *DbNextKey(PGconn *conn, const char *table, const char *key,
                GString *error)
{
    char *sql   = NULL;
    char *value = NULL;

    if(!DbLockTable(conn, table, error))
        return(NULL);

    sql   = g_strdup_printf("SELECT COALESCE(MAX(%s), 0) + 1 FROM %s",
                            key, table);
    value = DbQueryValue(conn, sql, 0, NULL, error);
    g_free(sql);
    return(value);
}

/**
 * \brief  Connects to the database.
 * \param[in]  conninfo  libpq connection string, e.g.
 *                       "dbname=winetracker host=db"
 * \param[out] error     Set to the reason if it failed
 * \return  The connection, or NULL; close it with PQfinish()
 */
PGconn *DbConnect(const char *conninfo, GString *error)
{
    PGconn *conn = PQconnectdb(conninfo);

    if(PQstatus(conn) != CONNECTION_OK)
    {
        /* Not the connection string itself, which may hold a password */
        const char *host = (conn != NULL) ? PQhost(conn) : NULL;

        g_string_printf(error, "Cannot connect to the database %s on %s: "
                        "%s", (conn && PQdb(conn)) ? PQdb(conn) : "",
                        (host && (*host != '/')) ? host : "this computer",
                        conn ? PQerrorMessage(conn) : "out of memory");
        while((error->len > 0) &&
              g_ascii_isspace(error->str[error->len - 1]))
            g_string_truncate(error, error->len - 1);
        PQfinish(conn);
        return(NULL);
    }

    /* GTK works in UTF-8 */
    PQsetClientEncoding(conn, "UTF8");
    return(conn);
}

/**
 * \brief  Checks that the connection is still open, and reopens it if
 *         the server dropped it (e.g. after a restart).
 * \param[in]  conn   Database connection
 * \param[out] error  Set to the reason if it cannot be reopened
 * \return  TRUE if the connection can be used
 */
gboolean DbCheckConnection(PGconn *conn, GString *error)
{
    if(PQstatus(conn) == CONNECTION_OK)
        return(TRUE);

    PQreset(conn);
    if(PQstatus(conn) == CONNECTION_OK)
    {
        PQsetClientEncoding(conn, "UTF8");
        return(TRUE);
    }

    g_string_printf(error, "Lost the database connection: %s",
                    PQerrorMessage(conn));
    return(FALSE);
}

/**
 * \brief  Lists the values already stored for a field, for its
 *         pull-down: the names in its lookup table, or the different
 *         values in its column of the form's table.
 * \param[in]  conn   Database connection
 * \param[in]  form   The form the field belongs to
 * \param[in]  field  The field
 * \param[out] error  Set to the database's message if it failed
 * \return  The values (char *, free with g_ptr_array_unref()), or NULL
 */
GPtrArray *DbListValues(PGconn *conn, const FormSpec *form,
                        const Field *field, GString *error)
{
    const char *table  = field->table ? field->table : form->table;
    const char *column = field->table ? field->name  : field->column;
    char       *show   = NULL;
    char       *sql    = NULL;
    PGresult   *result = NULL;
    GPtrArray  *values = NULL;
    int         row;

    /* Show each value once, as text, in the order of the stored values */
    show = field->show ? g_strdup(field->show)
                       : g_strdup_printf("TRIM(CAST(%s AS TEXT))", column);
    sql  = g_strdup_printf("SELECT v FROM (SELECT %s AS v, %s AS k "
                           "FROM %s) x WHERE v <> '' GROUP BY v "
                           "ORDER BY MIN(k)", show, column, table);
    result = DbRunQuery(conn, sql, 0, NULL, error);
    g_free(show);
    g_free(sql);
    if(result == NULL)
        return(NULL);

    values = g_ptr_array_new_with_free_func(g_free);
    for(row = 0; row < PQntuples(result); row++)
        g_ptr_array_add(values, g_strdup(PQgetvalue(result, row, 0)));
    PQclear(result);
    return(values);
}

/**
 * \brief  Finds the longest text a field's column can hold.
 * \param[in] conn   Database connection
 * \param[in] form   The form the field belongs to
 * \param[in] field  The field
 * \return  The number of characters, or 0 if there is no limit
 *          (e.g. a number column) or it cannot be found
 */
int DbTextLength(PGconn *conn, const FormSpec *form, const Field *field)
{
    const char *params[2];
    GString    *error  = g_string_new(NULL);
    char       *length = NULL;
    int         result = 0;

    params[0] = field->table ? field->table : form->table;
    params[1] = field->table ? field->name  : field->column;
    length = DbQueryValue(conn,
                        "SELECT character_maximum_length "
                        "FROM information_schema.columns "
                        "WHERE table_name = $1 AND column_name = $2 "
                        "AND table_schema = ANY (current_schemas(false)) "
                        "ORDER BY character_maximum_length LIMIT 1",
                        2, params, error);
    if(length != NULL)
        result = atoi(length);

    g_free(length);
    g_string_free(error, TRUE);
    return(result);
}

/**
 * \brief  Finds a name in a field's lookup table, ignoring case, and
 *         adds it with a new key if it is not there yet.
 *
 * Must be called inside a transaction.
 *
 * \param[in]  conn   Database connection
 * \param[in]  field  A field with a lookup table
 * \param[in]  text   The name, trimmed
 * \param[out] error  Set to the database's message if it failed
 * \return  The key as text (free it with g_free()), or NULL
 */
static char *FindOrAddName(PGconn *conn, const Field *field,
                           const char *text, GString *error)
{
    const char *params[2];
    char       *sql    = NULL;
    char       *key    = NULL;
    PGresult   *result = NULL;

    /* Find it (the lock stops another copy adding it meanwhile) */
    if(!DbLockTable(conn, field->table, error))
        return(NULL);
    sql = g_strdup_printf("SELECT %s FROM %s WHERE LOWER(TRIM(%s)) = "
                          "LOWER($1) ORDER BY %s LIMIT 1", field->key,
                          field->table, field->name, field->key);
    params[0] = text;
    key = DbQueryValue(conn, sql, 1, params, error);
    g_free(sql);
    if((key != NULL) || (error->len != 0))
        return(key);

    /* Not there, so add it */
    key = DbNextKey(conn, field->table, field->key, error);
    if(key == NULL)
        return(NULL);
    sql = g_strdup_printf("INSERT INTO %s (%s, %s) VALUES ($1, $2)",
                          field->table, field->key, field->name);
    params[0] = key;
    params[1] = text;
    result    = DbRunQuery(conn, sql, 2, params, error);
    g_free(sql);
    if(result == NULL)
    {
        g_free(key);
        return(NULL);
    }
    PQclear(result);
    return(key);
}

/**
 * \brief  Checks the text of every field and turns it into column
 *         values, adding new names to lookup tables as needed, then
 *         adds the columns filled in automatically.
 *
 * Must be called inside a transaction.
 *
 * \param[in]  conn      Database connection
 * \param[in]  form      The form
 * \param[in]  texts     The text of each field, in form order
 * \param[out] columns   The column names and values for the new row
 * \param[out] badField  Index of the field at fault, or -1
 * \param[out] error     Set to a message for the user if it failed
 * \return  TRUE if every field was valid
 */
static gboolean BuildColumns(PGconn *conn, const FormSpec *form,
                             const char * const *texts,
                             ColumnList *columns, int *badField,
                             GString *error)
{
    int i;

    for(i = 0; i < form->nFields; i++)
    {
        const Field *field = &form->fields[i];
        char        *text  = g_strstrip(g_strdup(texts[i]));
        char        *key   = NULL;
        gboolean     ok    = TRUE;

        *badField = i;
        if(field->required && (*text == '\0'))
        {
            g_string_printf(error, "Please fill in %s.", field->label);
            ok = FALSE;
        }
        else if(field->table != NULL)
        {
            key = FindOrAddName(conn, field, text, error);
            ok  = (key != NULL) &&
                  field->convert(field, key, columns, error);
        }
        else
        {
            ok = field->convert(field, text, columns, error);
        }

        g_free(key);
        g_free(text);
        if(!ok)
            return(FALSE);
    }

    /* Columns filled in automatically, e.g. today's date */
    for(i = 0; i < form->nAutos; i++)
    {
        char *value = form->autos[i].value();

        ColumnListAdd(columns, form->autos[i].column, value);
        g_free(value);
    }

    *badField = -1;
    return(TRUE);
}

/**
 * \brief  Inserts a new row into the form's table with a new key.
 *
 * Must be called inside a transaction.
 *
 * \param[in]  conn     Database connection
 * \param[in]  form     The form
 * \param[in]  columns  Column names and values for the row
 * \param[out] newKey   The new row's key
 * \param[out] error    Set to the database's message if it failed
 * \return  TRUE if the row was added
 */
static gboolean InsertRow(PGconn *conn, const FormSpec *form,
                          ColumnList *columns, int *newKey,
                          GString *error)
{
    GString  *sql    = g_string_new(NULL);
    GString  *places = g_string_new(NULL);
    char     *key    = DbNextKey(conn, form->table, form->key, error);
    PGresult *result = NULL;
    guint     i;

    if(key == NULL)
    {
        g_string_free(sql, TRUE);
        g_string_free(places, TRUE);
        return(FALSE);
    }

    /* INSERT INTO table (key, a, b ...) VALUES ($1, $2, $3 ...) */
    g_ptr_array_insert(columns->names, 0, (gpointer)form->key);
    g_ptr_array_insert(columns->values, 0, key);
    g_string_printf(sql, "INSERT INTO %s (", form->table);
    for(i = 0; i < columns->names->len; i++)
    {
        g_string_append_printf(sql, "%s%s", i ? ", " : "",
                               (char *)g_ptr_array_index(columns->names, i));
        g_string_append_printf(places, "%s$%u", i ? ", " : "", i + 1);
    }
    g_string_append_printf(sql, ") VALUES (%s)", places->str);

    result = DbRunQuery(conn, sql->str, (int)columns->values->len,
                      (const char * const *)columns->values->pdata, error);
    if(result != NULL)
    {
        *newKey = atoi(key);
        PQclear(result);
    }

    g_string_free(sql, TRUE);
    g_string_free(places, TRUE);
    return(result != NULL);
}

/**
 * \brief  Adds new rows from the text of a form's fields, as a single
 *         transaction: if anything fails, nothing is added.
 * \param[in]  conn      Database connection
 * \param[in]  form      The form
 * \param[in]  nRows     How many rows to add
 * \param[in]  rows      For each row, the text of each field, in form
 *                       order
 * \param[out] firstKey  The first new row's key (the others follow it)
 * \param[out] badRow    Index of the row at fault, or -1
 * \param[out] badField  Index of the field at fault, or -1
 * \param[out] error     Set to a message for the user if it failed
 * \return  TRUE if every row was added
 */
gboolean DbAddRows(PGconn *conn, const FormSpec *form, int nRows,
                   const char * const * const *rows, int *firstKey,
                   int *badRow, int *badField, GString *error)
{
    GString  *ignored = NULL;
    gboolean  ok      = FALSE;
    int       row;

    *badRow   = -1;
    *badField = -1;
    g_string_truncate(error, 0);
    if(!DbCheckConnection(conn, error) || !DbRunCommand(conn, "BEGIN", error))
        return(FALSE);

    for(ok = TRUE, row = 0; ok && (row < nRows); row++)
    {
        ColumnList *columns = ColumnListNew();
        int         key     = 0;

        *badRow = row;
        ok = BuildColumns(conn, form, rows[row], columns, badField, error) &&
             InsertRow(conn, form, columns, &key, error);
        if(row == 0)
            *firstKey = key;
        ColumnListFree(columns);
    }

    if(ok && DbRunCommand(conn, "COMMIT", error))
    {
        *badRow = -1;
        return(TRUE);
    }

    /* Undo it all, keeping the message about what went wrong */
    ignored = g_string_new(NULL);
    DbRunCommand(conn, "ROLLBACK", ignored);
    g_string_free(ignored, TRUE);
    return(FALSE);
}

/**
 * \brief  Adds a new row from the text of a form's fields, as a single
 *         transaction: if anything fails, nothing is added.
 * \param[in]  conn      Database connection
 * \param[in]  form      The form
 * \param[in]  texts     The text of each field, in form order
 * \param[out] newKey    The new row's key
 * \param[out] badField  Index of the field at fault, or -1
 * \param[out] error     Set to a message for the user if it failed
 * \return  TRUE if the row was added
 */
gboolean DbAddRow(PGconn *conn, const FormSpec *form,
                  const char * const *texts, int *newKey, int *badField,
                  GString *error)
{
    int badRow = -1;

    return(DbAddRows(conn, form, 1, &texts, newKey, &badRow, badField,
                     error));
}

/**
 * \brief  Makes the SQL showing a field of a row as text, as it would be
 *         typed into the form: the name from its lookup table, or its
 *         column (shown with field->show if given).
 * \param[in] form   The form
 * \param[in] field  The field
 * \return  The SQL (free it with g_free())
 */
static char *ShowFieldSQL(const FormSpec *form, const Field *field)
{
    if(field->table != NULL)
        return(g_strdup_printf("COALESCE((SELECT TRIM(CAST(l.%s AS TEXT)) "
                               "FROM %s l WHERE l.%s = %s.%s), '')",
                               field->name, field->table, field->key,
                               form->table, field->column));
    if(field->show != NULL)
        return(g_strdup_printf("COALESCE(%s, '')", field->show));
    return(g_strdup_printf("COALESCE(TRIM(CAST(%s AS TEXT)), '')",
                           field->column));
}

/**
 * \brief  Reads a row as the text of each of a form's fields, ready to
 *         be shown in the form and edited.
 * \param[in]  conn   Database connection
 * \param[in]  form   The form
 * \param[in]  key    The row's key
 * \param[out] error  Set to the reason if it cannot be read
 * \return  The text of each field, in form order (free with
 *          g_strfreev()), or NULL
 */
char **DbReadRow(PGconn *conn, const FormSpec *form, int key,
                 GString *error)
{
    GString    *sql       = g_string_new("SELECT ");
    char       *keyText   = g_strdup_printf("%d", key);
    const char *params[1] = { keyText };
    PGresult   *result    = NULL;
    char      **texts     = NULL;
    int         i;

    for(i = 0; i < form->nFields; i++)
    {
        char *show = ShowFieldSQL(form, &form->fields[i]);

        g_string_append_printf(sql, "%s%s", i ? ", " : "", show);
        g_free(show);
    }
    g_string_append_printf(sql, " FROM %s WHERE %s = $1", form->table,
                           form->key);

    if(DbCheckConnection(conn, error))
        result = DbRunQuery(conn, sql->str, 1, params, error);
    if((result != NULL) && (PQntuples(result) == 1))
    {
        texts = g_new0(char *, form->nFields + 1);
        for(i = 0; i < form->nFields; i++)
            texts[i] = g_strdup(PQgetvalue(result, 0, i));
    }
    else if(result != NULL)
        g_string_printf(error, "There is no %s %d.", form->noun, key);

    if(result != NULL)
        PQclear(result);
    g_string_free(sql, TRUE);
    g_free(keyText);
    return(texts);
}

/**
 * \brief  Writes new values into an existing row.
 * \param[in]  conn     Database connection
 * \param[in]  form     The form
 * \param[in]  key      The row's key
 * \param[in]  columns  Column names and values
 * \param[out] error    Set to the reason if it fails
 * \return  TRUE if the row was changed
 */
static gboolean UpdateRow(PGconn *conn, const FormSpec *form, int key,
                          ColumnList *columns, GString *error)
{
    GString  *sql     = g_string_new(NULL);
    char     *keyText = g_strdup_printf("%d", key);
    PGresult *result  = NULL;
    gboolean  ok      = FALSE;
    guint     i;

    /* UPDATE table SET a = $1, b = $2 ... WHERE key = $n */
    g_string_printf(sql, "UPDATE %s SET ", form->table);
    for(i = 0; i < columns->names->len; i++)
        g_string_append_printf(sql, "%s%s = $%u", i ? ", " : "",
                               (char *)g_ptr_array_index(columns->names, i),
                               i + 1);
    g_string_append_printf(sql, " WHERE %s = $%u", form->key, i + 1);
    g_ptr_array_add(columns->values, keyText);    /* freed with them */

    result = DbRunQuery(conn, sql->str, (int)columns->values->len,
                      (const char * const *)columns->values->pdata, error);
    if(result != NULL)
    {
        ok = !strcmp(PQcmdTuples(result), "1");
        if(!ok)
            g_string_printf(error, "There is no %s %d any more.",
                            form->noun, key);
        PQclear(result);
    }
    g_string_free(sql, TRUE);
    return(ok);
}

/**
 * \brief  Changes an existing row to the text of a form's fields, as a
 *         single transaction: if anything fails, nothing is changed.
 * \param[in]  conn      Database connection
 * \param[in]  form      The form
 * \param[in]  key       The row's key
 * \param[in]  texts     The text of each field, in form order
 * \param[out] badField  Index of the field at fault, or -1
 * \param[out] error     Set to a message for the user if it failed
 * \return  TRUE if the row was changed
 */
gboolean DbUpdateRow(PGconn *conn, const FormSpec *form, int key,
                     const char * const *texts, int *badField,
                     GString *error)
{
    ColumnList *columns = ColumnListNew();
    gboolean    ok      = FALSE;

    *badField = -1;
    g_string_truncate(error, 0);
    if(DbCheckConnection(conn, error) && DbRunCommand(conn, "BEGIN", error))
    {
        ok = BuildColumns(conn, form, texts, columns, badField, error) &&
             UpdateRow(conn, form, key, columns, error) &&
             DbRunCommand(conn, "COMMIT", error);
        if(!ok)
        {
            GString *ignored = g_string_new(NULL);

            DbRunCommand(conn, "ROLLBACK", ignored);
            g_string_free(ignored, TRUE);
        }
    }
    ColumnListFree(columns);
    return(ok);
}
