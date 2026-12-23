/**
 * \file   settings.c
 * \brief  Duty, strength, VAT and the litres in each bottle size: kept
 *         in the database, so that the web site uses them too.
 *
 * The duty rate, strength and VAT are rows of the settings table (name,
 * value); the litres are a column of the sizes table. They are read
 * into the Config when winemanager starts and when the Withdraw Wine
 * and Config tabs are shown, and the Config tab saves them. The web
 * site's In-bond page reads the same rows. A database made before they
 * were added is brought up to date by db/update.sql.
 */

#include <stddef.h>
#include "settings.h"
#include "db.h"

/** Added to an error when the settings cannot be read. */
#define UPDATE_HINT                                                     \
    "\nThe database may need bringing up to date: run db/update.sql "    \
    "(see INSTALL.md, Updating)."

/** A row of the settings table and the Config field it goes in. */
typedef struct
{
    const char *name;     /**< Name in the settings table         */
    const char *meaning;  /**< What it is, for messages           */
    double      highest;  /**< Largest value allowed              */
    size_t      offset;   /**< Offset of its double in Config     */
} Setting;

/** The settings kept in the settings table. */
static const Setting gSettings[] =
{
    { "duty_rate", "duty rate", 1000.0, offsetof(Config, dutyRate) },
    { "abv",       "strength",  100.0,  offsetof(Config, abv)      },
    { "vat",       "VAT",       100.0,  offsetof(Config, vat)      },
};

/** Number of settings in gSettings. */
#define N_SETTINGS (sizeof(gSettings) / sizeof(gSettings[0]))

/**
 * \brief  Finds the Config field a setting goes in.
 * \param[in] config   The settings
 * \param[in] setting  The setting
 * \return  Its field
 */
static double *SettingField(Config *config, const Setting *setting)
{
    return((double *)((char *)config + setting->offset));
}

/**
 * \brief  Reads the duty rate, strength and VAT from the settings table.
 * \param[in]  conn    Database connection
 * \param[out] config  Its dutyRate, abv and vat are set
 * \param[out] error   Set to the reason if they cannot be read
 * \return  TRUE if every one is there and in range
 */
static gboolean LoadRates(PGconn *conn, Config *config, GString *error)
{
    PGresult *result = DbRunQuery(conn, "SELECT TRIM(name), TRIM(value) "
                                  "FROM settings", 0, NULL, error);
    gboolean  ok     = (result != NULL);
    size_t    i;
    int       row;

    for(i = 0; ok && (i < N_SETTINGS); i++)
    {
        const Setting *s     = &gSettings[i];
        char          *end   = NULL;
        double         value = -1.0;

        for(row = 0; row < PQntuples(result); row++)
            if(!g_strcmp0(PQgetvalue(result, row, 0), s->name))
                value = g_ascii_strtod(PQgetvalue(result, row, 1), &end);
        if((end == NULL) || (*end != '\0') || (value < 0.0) ||
           (value > s->highest))
        {
            g_string_printf(error, "The %s (%s in the database's settings "
                            "table) must be a number from 0 to %g.",
                            s->meaning, s->name, s->highest);
            ok = FALSE;
        }
        else
            *SettingField(config, s) = value;
    }
    if(result != NULL)
        PQclear(result);
    return(ok);
}

/**
 * \brief  Reads the litres in each bottle size from the sizes table.
 * \param[in]  conn    Database connection
 * \param[out] config  Its litres table is filled in (0 for a size with
 *                     no litres)
 * \param[out] error   Set to the reason if they cannot be read
 * \return  TRUE if they were read
 */
static gboolean LoadLitres(PGconn *conn, Config *config, GString *error)
{
    PGresult *result = DbRunQuery(conn, "SELECT TRIM(name), "
                                  "COALESCE(litres, 0) FROM sizes WHERE "
                                  "TRIM(name) <> ''", 0, NULL, error);
    int       row;

    if(result == NULL)
        return(FALSE);
    g_hash_table_remove_all(config->litres);
    for(row = 0; row < PQntuples(result); row++)
        ConfigSetLitres(config, PQgetvalue(result, row, 0),
                        g_ascii_strtod(PQgetvalue(result, row, 1), NULL));
    PQclear(result);
    return(TRUE);
}

/**
 * \brief  Reads the duty rate, strength, VAT and bottle litres from the
 *         database into the settings.
 * \param[in]     conn    Database connection
 * \param[in,out] config  The settings
 * \param[out]    error   Set to the reason if they cannot be read
 * \return  TRUE if they were read and are valid
 */
gboolean SettingsLoad(PGconn *conn, Config *config, GString *error)
{
    if(DbCheckConnection(conn, error) && LoadRates(conn, config, error) &&
       LoadLitres(conn, config, error))
        return(TRUE);

    g_string_append(error, UPDATE_HINT);
    return(FALSE);
}

/**
 * \brief  Writes one setting, adding its row if it has none.
 * \param[in]  conn   Database connection
 * \param[in]  name   Its name in the settings table
 * \param[in]  value  Its value
 * \param[out] error  Set to the reason if it cannot be written
 * \return  TRUE if it was written
 */
static gboolean SaveRate(PGconn *conn, const char *name, double value,
                         GString *error)
{
    char        text[G_ASCII_DTOSTR_BUF_SIZE];
    const char *params[2] = { name, text };
    PGresult   *result    = NULL;
    gboolean    added     = FALSE;

    /* Up to 6 significant figures, so 30.62 is written as 30.62 */
    g_ascii_formatd(text, sizeof(text), "%.6g", value);
    result = DbRunQuery(conn, "UPDATE settings SET value = $2 WHERE "
                        "TRIM(name) = $1", 2, params, error);
    if(result == NULL)
        return(FALSE);
    added = !g_strcmp0(PQcmdTuples(result), "0");
    PQclear(result);
    if(!added)
        return(TRUE);

    result = DbRunQuery(conn, "INSERT INTO settings (name, value) VALUES "
                        "($1, $2)", 2, params, error);
    if(result != NULL)
        PQclear(result);
    return(result != NULL);
}

/**
 * \brief  Writes the litres in each bottle size.
 * \param[in]  conn    Database connection
 * \param[in]  config  The settings
 * \param[out] error   Set to the reason if they cannot be written
 * \return  TRUE if they were written
 */
static gboolean SaveLitres(PGconn *conn, const Config *config,
                           GString *error)
{
    GHashTableIter iter;
    gpointer       name   = NULL;
    gpointer       litres = NULL;

    g_hash_table_iter_init(&iter, config->litres);
    while(g_hash_table_iter_next(&iter, &name, &litres))
    {
        char        text[G_ASCII_DTOSTR_BUF_SIZE];
        const char *params[2] = { name, text };
        PGresult   *result    = NULL;

        g_ascii_formatd(text, sizeof(text), "%.6g", *(double *)litres);
        result = DbRunQuery(conn, "UPDATE sizes SET litres = $2 WHERE "
                            "TRIM(name) = $1", 2, params, error);
        if(result == NULL)
            return(FALSE);
        PQclear(result);
    }
    return(TRUE);
}

/**
 * \brief  Writes the duty rate, strength, VAT and bottle litres in the
 *         settings to the database, all together or not at all.
 * \param[in]  conn    Database connection
 * \param[in]  config  The settings
 * \param[out] error   Set to the reason if they cannot be written
 * \return  TRUE if they were written
 */
gboolean SettingsSave(PGconn *conn, Config *config, GString *error)
{
    GString *ignored = g_string_new(NULL);
    gboolean ok      = DbCheckConnection(conn, error) &&
                       DbRunCommand(conn, "BEGIN", error);
    size_t   i;

    if(!ok)
    {
        g_string_free(ignored, TRUE);
        return(FALSE);
    }
    for(i = 0; ok && (i < N_SETTINGS); i++)
        ok = SaveRate(conn, gSettings[i].name,
                      *SettingField(config, &gSettings[i]), error);
    ok = ok && SaveLitres(conn, config, error) &&
         DbRunCommand(conn, "COMMIT", error);
    if(!ok)
        DbRunCommand(conn, "ROLLBACK", ignored);
    g_string_free(ignored, TRUE);
    return(ok);
}
