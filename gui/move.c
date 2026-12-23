/**
 * \file   move.c
 * \brief  Finding wines held away from home, and moving them home.
 *
 * Bottles left are the bottles bought less those recorded in the drunk
 * table, as on the web pages. Moving all the bottles left changes the
 * wine's status; moving fewer splits it, leaving the rest where they
 * are and adding a new entry for the bottles moved. Wine leaving bond
 * has duty and VAT added to its price (see config.c).
 */

#include <stdlib.h>
#include "move.h"
#include "db.h"
#include "fields.h"

/** Every wine with its bottles left, as table s. */
#define STOCK_SQL                                                       \
    "(SELECT c.*, c.bottles - COALESCE((SELECT SUM(d.bottles) "         \
    "FROM drunk d WHERE d.collectionid = c.collectionid), 0) "          \
    "AS remaining FROM collection c) s "                                \
    "LEFT JOIN status st ON st.statusid = s.statusid "                  \
    "LEFT JOIN sizes z ON z.sizeid = s.sizeid "

/** Columns read for each wine, in StockItem order. */
#define LIST_SQL                                                        \
    "SELECT s.collectionid, COALESCE(TRIM(st.name), ''), "              \
    "COALESCE(TRIM(r.name), ''), COALESCE(TRIM(p.name), ''), "          \
    "COALESCE(TRIM(w.name), ''), " SHOW_VINTAGE ", "                    \
    "COALESCE(TRIM(z.name), ''), s.remaining, COALESCE(s.price, 0), "   \
    "COALESCE(TRIM(l.name), ''), COALESCE(TRIM(t.name), ''), "          \
    "COALESCE(s.vintage, 0), COALESCE(s.bottles, 0) "                   \
    "FROM " STOCK_SQL                                                   \
    "LEFT JOIN locations l ON l.locid = s.locid "                       \
    "LEFT JOIN types t ON t.typeid = s.typeid "                         \
    "LEFT JOIN region r ON r.regionid = s.regionid "                    \
    "LEFT JOIN producers p ON p.prodid = s.prodid "                     \
    "LEFT JOIN winenames w ON w.winenameid = s.winenameid "             \
    "WHERE $2 = 'all' OR "                                              \
    "(s.remaining > 0 AND COALESCE(TRIM(st.name), '') <> $1) "          \
    "ORDER BY 2, 3, 5, s.vintage"

/**
 * \brief  Frees a StockItem.
 * \param[in] data  The item
 */
static void StockItemFree(gpointer data)
{
    StockItem *item = data;

    g_free(item->status);
    g_free(item->location);
    g_free(item->region);
    g_free(item->producer);
    g_free(item->wine);
    g_free(item->type);
    g_free(item->vintage);
    g_free(item->size);
    g_free(item);
}

/**
 * \brief  Lists the wines that have bottles left and are not at home,
 *         or every wine.
 * \param[in]  conn    Database connection
 * \param[in]  config  Settings (for the status names)
 * \param[in]  all     TRUE to list every wine in the database
 * \param[out] error   Set to the reason if they cannot be read
 * \return  StockItems (free with g_ptr_array_unref()), or NULL
 */
GPtrArray *MoveListStock(PGconn *conn, const Config *config, gboolean all,
                         GString *error)
{
    const char *params[2] = { config->homeStatus, all ? "all" : "stock" };
    PGresult   *result    = NULL;
    GPtrArray  *items     = NULL;
    int         row;

    if(!DbCheckConnection(conn, error))
        return(NULL);
    result = DbRunQuery(conn, LIST_SQL, 2, params, error);
    if(result == NULL)
        return(NULL);

    items = g_ptr_array_new_with_free_func(StockItemFree);
    for(row = 0; row < PQntuples(result); row++)
    {
        StockItem *item = g_new0(StockItem, 1);

        item->key      = atoi(PQgetvalue(result, row, 0));
        item->status   = g_strdup(PQgetvalue(result, row, 1));
        item->region   = g_strdup(PQgetvalue(result, row, 2));
        item->producer = g_strdup(PQgetvalue(result, row, 3));
        item->wine     = g_strdup(PQgetvalue(result, row, 4));
        item->vintage  = g_strdup(PQgetvalue(result, row, 5));
        item->size     = g_strdup(PQgetvalue(result, row, 6));
        item->bottles  = atoi(PQgetvalue(result, row, 7));
        item->price    = g_ascii_strtod(PQgetvalue(result, row, 8), NULL);
        item->location = g_strdup(PQgetvalue(result, row, 9));
        item->type     = g_strdup(PQgetvalue(result, row, 10));
        item->year     = atoi(PQgetvalue(result, row, 11));
        item->bought   = atoi(PQgetvalue(result, row, 12));
        item->inBond   = !g_strcmp0(item->status, config->bondStatus);
        g_ptr_array_add(items, item);
    }
    PQclear(result);
    return(items);
}

/**
 * \brief  Works out a wine's price at home from what is stored now:
 *         duty and VAT are added if it is in bond.
 *
 * Must be called inside the transaction that moves it, with the
 * collection table locked.
 *
 * \param[in]  conn      Database connection
 * \param[in]  config    Settings
 * \param[in]  key       collectionid
 * \param[in]  nBottles  Bottles being moved
 * \param[out] whole     TRUE if they are all the bottles left
 * \param[out] newPrice  Price per bottle at home
 * \param[out] error     Set to the reason if it cannot be moved
 * \return  TRUE if the bottles can be moved
 */
static gboolean PriceAtHome(PGconn *conn, const Config *config, int key,
                            int nBottles, gboolean *whole,
                            double *newPrice, GString *error)
{
    char       keyText[16];
    const char *params[1] = { keyText };
    PGresult   *result    = NULL;
    gboolean    ok        = FALSE;

    g_snprintf(keyText, sizeof(keyText), "%d", key);
    result = DbRunQuery(conn, "SELECT s.remaining, COALESCE(s.price, 0), "
                        "COALESCE(TRIM(st.name), ''), "
                        "COALESCE(TRIM(z.name), '') FROM " STOCK_SQL
                        "WHERE s.collectionid = $1", 1, params, error);
    if(result == NULL)
        return(FALSE);

    if(PQntuples(result) != 1)
        g_string_printf(error, "Wine %d is no longer in the database.", key);
    else if(!g_strcmp0(PQgetvalue(result, 0, 2), config->homeStatus))
        g_string_printf(error, "Wine %d is already %s.", key,
                        config->homeStatus);
    else if(atoi(PQgetvalue(result, 0, 0)) < nBottles)
        g_string_printf(error, "Wine %d has only %s bottles left.", key,
                        PQgetvalue(result, 0, 0));
    else
    {
        *whole    = (atoi(PQgetvalue(result, 0, 0)) == nBottles);
        *newPrice = g_ascii_strtod(PQgetvalue(result, 0, 1), NULL);
        ok = g_strcmp0(PQgetvalue(result, 0, 2), config->bondStatus) ||
             ConfigDutyPaidPrice(config, PQgetvalue(result, 0, 3),
                                 *newPrice, newPrice, error);
    }
    PQclear(result);
    return(ok);
}

/**
 * \brief  Copies a wine to a new entry with a new key, column by
 *         column, so that columns added to the table later are copied
 *         too.
 *
 * Must be called inside a transaction with the collection table locked.
 *
 * \param[in]  conn    Database connection
 * \param[in]  key     collectionid of the wine to copy, as text
 * \param[out] newKey  collectionid of the copy, as text (free with
 *                     g_free())
 * \param[out] error   Set to the reason if it cannot be copied
 * \return  TRUE if the copy was made
 */
static gboolean CopyWine(PGconn *conn, const char *key, char **newKey,
                         GString *error)
{
    const char *params[2];
    char       *columns = NULL;
    char       *sql     = NULL;
    PGresult   *result  = NULL;

    columns = DbQueryValue(conn, "SELECT string_agg(column_name, ', ' "
                           "ORDER BY ordinal_position) FROM "
                           "information_schema.columns WHERE table_name = "
                           "'collection' AND table_schema = "
                           "current_schema() AND column_name <> "
                           "'collectionid'", 0, NULL, error);
    *newKey = (columns != NULL) ?
              DbNextKey(conn, "collection", "collectionid", error) : NULL;
    if(*newKey == NULL)
    {
        g_free(columns);
        return(FALSE);
    }

    sql = g_strdup_printf("INSERT INTO collection (collectionid, %s) "
                          "SELECT $1, %s FROM collection "
                          "WHERE collectionid = $2", columns, columns);
    params[0] = *newKey;
    params[1] = key;
    result    = DbRunQuery(conn, sql, 2, params, error);
    g_free(sql);
    g_free(columns);
    if(result == NULL)
        return(FALSE);
    PQclear(result);
    return(TRUE);
}

/**
 * \brief  Sets a wine's status, price and (if bottles is not NULL) its
 *         number of bottles.
 * \param[in]  conn     Database connection
 * \param[in]  key      collectionid, as text
 * \param[in]  status   statusid to set, as text
 * \param[in]  price    Price per bottle, as text
 * \param[in]  bottles  Number of bottles, as text, or NULL to keep it
 * \param[out] error    Set to the reason if it failed
 * \return  TRUE if the wine was updated
 */
static gboolean SetWine(PGconn *conn, const char *key, const char *status,
                        const char *price, const char *bottles,
                        GString *error)
{
    const char *params[4] = { key, status, price, bottles };
    PGresult   *result    = NULL;

    result = DbRunQuery(conn, "UPDATE collection SET statusid = $2, "
                        "price = $3, bottles = COALESCE(CAST($4 AS INT), "
                        "bottles) WHERE collectionid = $1", 4, params,
                        error);
    if(result == NULL)
        return(FALSE);
    PQclear(result);
    return(TRUE);
}

/**
 * \brief  Moves bottles of a wine home, inside a transaction that has
 *         locked the tables.
 * \param[in]  conn      Database connection
 * \param[in]  config    Settings
 * \param[in]  key       collectionid
 * \param[in]  nBottles  Bottles to move
 * \param[out] newPrice  Price per bottle at home
 * \param[out] newKey    collectionid of the bottles moved: key itself,
 *                       or a new entry if only some were moved
 * \param[out] error     Set to the reason if they cannot be moved
 * \return  TRUE if they were moved
 */
static gboolean MoveLocked(PGconn *conn, const Config *config, int key,
                           int nBottles, double *newPrice, int *newKey,
                           GString *error)
{
    const char *params[2] = { config->homeStatus, NULL };
    char        keyText[16], countText[16], priceText[32];
    char       *homeId    = NULL;
    char       *copyKey   = NULL;
    gboolean    whole     = FALSE;
    gboolean    ok        = FALSE;

    homeId = DbQueryValue(conn, "SELECT statusid FROM status WHERE "
                          "TRIM(name) = $1 ORDER BY statusid LIMIT 1",
                          1, params, error);
    if((homeId == NULL) && (error->len == 0))
        g_string_printf(error, "There is no status called \"%s\".",
                        config->homeStatus);
    if((homeId == NULL) ||
       !PriceAtHome(conn, config, key, nBottles, &whole, newPrice, error))
    {
        g_free(homeId);
        return(FALSE);
    }

    g_snprintf(keyText, sizeof(keyText), "%d", key);
    g_snprintf(countText, sizeof(countText), "%d", nBottles);
    g_ascii_formatd(priceText, sizeof(priceText), "%.2f", *newPrice);
    *newKey = key;

    if(whole)                    /* Move the whole entry          */
    {
        ok = SetWine(conn, keyText, homeId, priceText, NULL, error);
    }
    else                         /* Split off the bottles moved   */
    {
        params[0] = countText;
        params[1] = keyText;
        ok = CopyWine(conn, keyText, &copyKey, error) &&
             SetWine(conn, copyKey, homeId, priceText, countText, error);
        if(ok)
        {
            PGresult *result = DbRunQuery(conn, "UPDATE collection SET "
                                          "bottles = bottles - $1 WHERE "
                                          "collectionid = $2", 2, params,
                                          error);
            ok = (result != NULL);
            PQclear(result);
            *newKey = atoi(copyKey);
        }
    }
    g_free(copyKey);
    g_free(homeId);
    return(ok);
}

/**
 * \brief  Moves bottles of a wine home, as a single transaction: if
 *         anything fails, nothing is changed. The wine is checked
 *         again first, in case it changed since it was listed.
 * \param[in]  conn      Database connection
 * \param[in]  config    Settings
 * \param[in]  key       collectionid
 * \param[in]  nBottles  Bottles to move (at least 1)
 * \param[out] newPrice  Price per bottle at home
 * \param[out] newKey    collectionid of the bottles moved
 * \param[out] error     Set to the reason if they cannot be moved
 * \return  TRUE if they were moved
 */
gboolean MoveToHome(PGconn *conn, const Config *config, int key,
                    int nBottles, double *newPrice, int *newKey,
                    GString *error)
{
    gboolean ok = FALSE;

    g_string_truncate(error, 0);
    if(nBottles < 1)
    {
        g_string_assign(error, "Choose at least one bottle to move.");
        return(FALSE);
    }
    if(!DbCheckConnection(conn, error) ||
       !DbRunCommand(conn, "BEGIN", error))
        return(FALSE);

    /* Stop bottles being added, moved or drunk meanwhile */
    ok = DbLockTable(conn, "collection", error) &&
         DbLockTable(conn, "drunk", error) &&
         MoveLocked(conn, config, key, nBottles, newPrice, newKey, error) &&
         DbRunCommand(conn, "COMMIT", error);

    if(!ok)
    {
        GString *ignored = g_string_new(NULL);
        DbRunCommand(conn, "ROLLBACK", ignored);
        g_string_free(ignored, TRUE);
    }
    return(ok);
}
