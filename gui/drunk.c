/**
 * \file   drunk.c
 * \brief  Bottles recorded as drunk (the drunk table), and resolving
 *         them against the collection.
 *
 * The web page's Remove button adds to the drunk table rather than
 * changing the collection. Resolving takes bottles off both: the
 * collection's count goes down by the number resolved, and so does the
 * drunk count, whose row is deleted when it reaches 0. A wine may have
 * more than one drunk row; resolving leaves at most one.
 */

#include <stdlib.h>
#include "drunk.h"
#include "db.h"
#include "fields.h"

/** Each wine at home in the drunk table (only wine at home can be
    drunk), with its total drunk. $1 is the status name for "at home". */
#define LIST_SQL                                                        \
    "SELECT c.collectionid, CONCAT_WS(', ', NULLIF(TRIM(p.name), ''), " \
    "NULLIF(TRIM(w.name), '')), " SHOW_VINTAGE ", "                     \
    "COALESCE(TRIM(r.name), ''), c.bottles, d.drunk "                   \
    "FROM (SELECT collectionid, SUM(bottles) AS drunk FROM drunk "      \
    "GROUP BY collectionid) d "                                         \
    "JOIN collection c ON c.collectionid = d.collectionid "             \
    "LEFT JOIN producers p ON p.prodid = c.prodid "                     \
    "LEFT JOIN winenames w ON w.winenameid = c.winenameid "             \
    "LEFT JOIN region r ON r.regionid = c.regionid "                    \
    "LEFT JOIN status st ON st.statusid = c.statusid "                  \
    "WHERE TRIM(st.name) = $1 "                                         \
    "ORDER BY 2, c.vintage"

/**
 * \brief  Frees a DrunkItem.
 * \param[in] data  The item
 */
static void DrunkItemFree(gpointer data)
{
    DrunkItem *item = data;

    g_free(item->wine);
    g_free(item->vintage);
    g_free(item->region);
    g_free(item);
}

/**
 * \brief  Lists the wines at home with bottles recorded as drunk.
 * \param[in]  conn        Database connection
 * \param[in]  homeStatus  Status name for wine at home
 * \param[out] error       Set to the reason if they cannot be read
 * \return  DrunkItems (free with g_ptr_array_unref()), or NULL
 */
GPtrArray *DrunkList(PGconn *conn, const char *homeStatus, GString *error)
{
    const char *params[1] = { homeStatus };
    PGresult  *result = NULL;
    GPtrArray *items  = NULL;
    int        row;

    if(!DbCheckConnection(conn, error))
        return(NULL);
    result = DbRunQuery(conn, LIST_SQL, 1, params, error);
    if(result == NULL)
        return(NULL);

    items = g_ptr_array_new_with_free_func(DrunkItemFree);
    for(row = 0; row < PQntuples(result); row++)
    {
        DrunkItem *item = g_new0(DrunkItem, 1);

        item->key     = atoi(PQgetvalue(result, row, 0));
        item->wine    = g_strdup(PQgetvalue(result, row, 1));
        item->vintage = g_strdup(PQgetvalue(result, row, 2));
        item->region  = g_strdup(PQgetvalue(result, row, 3));
        item->bottles = atoi(PQgetvalue(result, row, 4));
        item->drunk   = atoi(PQgetvalue(result, row, 5));
        g_ptr_array_add(items, item);
    }
    PQclear(result);
    return(items);
}

/**
 * \brief  Runs a command with one or two integer parameters.
 * \param[in]  conn   Database connection
 * \param[in]  sql    The SQL, using $1 (and $2 if b is used)
 * \param[in]  a      First parameter
 * \param[in]  b      Second parameter, or -1 for none
 * \param[out] error  Set to the reason if it failed
 * \return  TRUE if it worked
 */
static gboolean RunWithInts(PGconn *conn, const char *sql, int a, int b,
                            GString *error)
{
    char        textA[16], textB[16];
    const char *params[2] = { textA, textB };
    PGresult   *result    = NULL;

    g_snprintf(textA, sizeof(textA), "%d", a);
    g_snprintf(textB, sizeof(textB), "%d", b);
    result = DbRunQuery(conn, sql, (b < 0) ? 1 : 2, params, error);
    if(result == NULL)
        return(FALSE);
    PQclear(result);
    return(TRUE);
}

/**
 * \brief  Resolves bottles of one wine: takes them off its bottles in
 *         the collection and off its drunk count (not below 0), and
 *         deletes its drunk row if that reaches 0.
 *
 * Must be called inside a transaction with the collection and drunk
 * tables locked. The counts are read again here, in case they changed
 * after the list was shown.
 *
 * \param[in]  conn   Database connection
 * \param[in]  key    collectionid
 * \param[in]  count  Bottles to resolve
 * \param[out] error  Set to the reason if it cannot be done
 * \return  TRUE if it was done
 */
static gboolean ResolveLocked(PGconn *conn, int key, int count,
                              GString *error)
{
    char        keyText[16];
    const char *params[1] = { keyText };
    char       *bottles   = NULL;
    char       *drunk     = NULL;
    int         left;

    g_snprintf(keyText, sizeof(keyText), "%d", key);
    bottles = DbQueryValue(conn, "SELECT bottles FROM collection WHERE "
                           "collectionid = $1", 1, params, error);
    drunk   = (bottles == NULL) ? NULL :
              DbQueryValue(conn, "SELECT COALESCE(SUM(bottles), 0) FROM "
                           "drunk WHERE collectionid = $1", 1, params, error);
    if((bottles == NULL) || (drunk == NULL) || (count < 1) ||
       (count > atoi(bottles)))
    {
        if(error->len == 0)
            g_string_printf(error, "Wine %d has %s bottles in the "
                            "collection, so %d cannot be resolved.", key,
                            bottles ? bottles : "no", count);
        g_free(bottles);
        g_free(drunk);
        return(FALSE);
    }

    left = MAX(atoi(drunk) - count, 0);
    g_free(bottles);
    g_free(drunk);
    return(RunWithInts(conn, "UPDATE collection SET bottles = bottles - $2 "
                       "WHERE collectionid = $1", key, count, error) &&
           RunWithInts(conn, "DELETE FROM drunk WHERE collectionid = $1",
                       key, -1, error) &&
           ((left == 0) ||
            RunWithInts(conn, "INSERT INTO drunk (collectionid, bottles) "
                        "VALUES ($1, $2)", key, left, error)));
}

/**
 * \brief  Runs work on the collection and drunk tables as a single
 *         transaction with both locked: if anything fails, nothing is
 *         changed.
 * \param[in]  conn    Database connection
 * \param[in]  nWines  Number of wines
 * \param[in]  keys    collectionid of each wine
 * \param[in]  counts  Bottles to resolve for each, or NULL to delete
 *                     each wine's drunk rows instead
 * \param[out] error   Set to the reason if it failed
 * \return  TRUE if it was all done
 */
static gboolean InTransaction(PGconn *conn, int nWines, const int *keys,
                              const int *counts, GString *error)
{
    gboolean ok = FALSE;
    int      i;

    g_string_truncate(error, 0);
    if(!DbCheckConnection(conn, error) ||
       !DbRunCommand(conn, "BEGIN", error))
        return(FALSE);

    /* Stop bottles being added or drunk meanwhile */
    ok = DbLockTable(conn, "collection", error) &&
         DbLockTable(conn, "drunk", error);
    for(i = 0; ok && (i < nWines); i++)
    {
        ok = (counts != NULL) ?
             ResolveLocked(conn, keys[i], counts[i], error) :
             RunWithInts(conn, "DELETE FROM drunk WHERE collectionid = $1",
                         keys[i], -1, error);
    }
    ok = ok && DbRunCommand(conn, "COMMIT", error);

    if(!ok)
    {
        GString *ignored = g_string_new(NULL);
        DbRunCommand(conn, "ROLLBACK", ignored);
        g_string_free(ignored, TRUE);
    }
    return(ok);
}

/**
 * \brief  Resolves bottles of one or more wines (see ResolveLocked()),
 *         all in one transaction.
 * \param[in]  conn    Database connection
 * \param[in]  nWines  Number of wines
 * \param[in]  keys    collectionid of each wine
 * \param[in]  counts  Bottles to resolve for each (at least 1)
 * \param[out] error   Set to the reason if it failed
 * \return  TRUE if every wine was resolved
 */
gboolean DrunkResolve(PGconn *conn, int nWines, const int *keys,
                      const int *counts, GString *error)
{
    return(InTransaction(conn, nWines, keys, counts, error));
}

/**
 * \brief  Deletes a wine's drunk rows without changing the collection,
 *         e.g. when bottles were marked as drunk by mistake.
 * \param[in]  conn   Database connection
 * \param[in]  key    collectionid
 * \param[out] error  Set to the reason if it failed
 * \return  TRUE if they were deleted
 */
gboolean DrunkDelete(PGconn *conn, int key, GString *error)
{
    return(InTransaction(conn, 1, &key, NULL, error));
}
