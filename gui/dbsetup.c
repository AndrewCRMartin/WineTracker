/**
 * \file   dbsetup.c
 * \brief  Creating the database and its tables, and bringing them up to
 *         date.
 *
 * DbCreate(): if the database (or the PostgreSQL role to connect as) does
 * not exist and it is on this computer, the roles (the user's and the
 * web server's) and the database, owned by the user, are made as the
 * PostgreSQL superuser, postgres, with sudo (sudo.c). Then, connected as
 * the user, a database with no tables gets them from db/create.sql.
 *
 * DbNeedsUpdate() and DbUpdate(): tables made by an older version are
 * brought up to date with db/update.sql, when winemanager starts.
 * Both scripts are built into the program (sqlfiles.h, made by the
 * Makefile).
 */

#include <string.h>
#include <unistd.h>
#include <glib/gstdio.h>
#include <libpq-fe.h>
#include "dbsetup.h"
#include "config.h"
#include "sudo.h"
#include "webfiles.h"
#include "sqlfiles.h"

/** Makes the roles if they are missing (as postgres): %s are the owner
    twice and the web server's user twice. */
#define ROLES_SQL                                                       \
    "DO $$ BEGIN\n"                                                     \
    "  IF NOT EXISTS (SELECT 1 FROM pg_roles WHERE rolname = '%s') THEN\n" \
    "    CREATE ROLE \"%s\" LOGIN;\n"                                    \
    "  END IF;\n"                                                       \
    "  IF NOT EXISTS (SELECT 1 FROM pg_roles WHERE rolname = '%s') THEN\n" \
    "    CREATE ROLE \"%s\" LOGIN;\n"                                    \
    "  END IF;\n"                                                       \
    "END $$;\n"

/** Makes the database if it is missing (as postgres): %s are the
    database, the owner and the database again. */
#define DATABASE_SQL                                                    \
    "SELECT format('CREATE DATABASE %%I OWNER %%I', '%s', '%s')\n"      \
    "  WHERE NOT EXISTS (SELECT 1 FROM pg_database\n"                   \
    "                    WHERE datname = '%s') \\gexec\n"

/**
 * \brief  Tells whether a host means this computer.
 * \param[in] host  The host ("" for the local socket)
 * \return  TRUE if it is this computer
 */
static gboolean IsThisComputer(const char *host)
{
    return((*host == '\0') || (*host == '/') ||
           !strcmp(host, "localhost") || !strcmp(host, "127.0.0.1") ||
           !strcmp(host, "::1"));
}

/**
 * \brief  Makes the PostgreSQL roles and the database as the superuser,
 *         postgres, with sudo, if they are missing.
 * \param[in]  name   Database name
 * \param[in]  owner  Role that owns it
 * \param[in]  web    The web server's user (a role is made for it)
 * \param[out] error  Set to the reason if they cannot be made
 * \return  TRUE if they are there now
 */
static gboolean MakeDatabase(const char *name, const char *owner,
                             const char *web, GString *error)
{
    char       *sql    = g_strdup_printf(ROLES_SQL DATABASE_SQL, owner,
                                         owner, web, web, name, owner, name);
    char       *file   = NULL;
    int         fd     = g_file_open_tmp("winemanager-XXXXXX.sql", &file,
                                         NULL);
    gboolean    ok     = (fd >= 0);
    const char *command[] = { "psql", "-X", "-q", "-v", "ON_ERROR_STOP=1",
                              "-d", "postgres", "-f", file, NULL };

    if(ok)
    {
        close(fd);
        /* postgres must be able to read it; it holds no secrets */
        ok = g_file_set_contents(file, sql, -1, NULL) &&
             (g_chmod(file, 0644) == 0);
    }
    if(!ok)
        g_string_printf(error, "Cannot write the commands for PostgreSQL.");
    ok = ok && SudoRun("postgres", command, error);
    if(file != NULL)
        g_remove(file);
    g_free(file);
    g_free(sql);
    return(ok);
}

/**
 * \brief  Connects to the database, making it first if it is on this
 *         computer and it (or the role to connect as) does not exist.
 * \param[in]  name      Database name
 * \param[in]  host      Computer it is on ("" for this one)
 * \param[in]  user      PostgreSQL username ("" for the login name)
 * \param[in]  password  Password ("" for none)
 * \param[out] done      What was done is added to it
 * \param[out] error     Set to the reason if it cannot connect
 * \return  The connection, or NULL
 */
static PGconn *ConnectOrMake(const char *name, const char *host,
                             const char *user, const char *password,
                             GString *done, GString *error)
{
    char       *conninfo = ConfigMakeConnInfo(name, host, user, password);
    PGconn     *conn     = PQconnectdb(conninfo);
    const char *owner    = *user ? user : g_get_user_name();
    const char *web      = WebServerUser();

    if((PQstatus(conn) != CONNECTION_OK) && IsThisComputer(host) &&
       (web != NULL) && strstr(PQerrorMessage(conn), "does not exist") &&
       WebCheckName(owner, "PostgreSQL username", error) &&
       MakeDatabase(name, owner, web, error))
    {
        g_string_append_printf(done, "Made the database %s, owned by %s. ",
                               name, owner);
        PQfinish(conn);
        conn = PQconnectdb(conninfo);
    }
    if((PQstatus(conn) != CONNECTION_OK) && (error->len == 0))
        g_string_printf(error, "Cannot connect to the database %s: %s",
                        name, PQerrorMessage(conn));
    if(PQstatus(conn) != CONNECTION_OK)
    {
        PQfinish(conn);
        conn = NULL;
    }
    g_free(conninfo);
    return(conn);
}

/**
 * \brief  Ignores the database's notices, such as "relation already
 *         exists, skipping" when db/update.sql has nothing to do.
 * \param[in] data     Unused
 * \param[in] message  The notice (unused)
 */
static void IgnoreNotice(void *data, const char *message)
{
    (void)data;
    (void)message;
}

/**
 * \brief  Runs SQL, which may be several commands.
 * \param[in]  conn   Database connection
 * \param[in]  sql    The SQL
 * \param[out] error  Set to the database's message if it failed
 * \return  TRUE if it worked
 */
static gboolean RunSql(PGconn *conn, const char *sql, GString *error)
{
    PGresult *result = PQexec(conn, sql);
    gboolean  ok     = (PQresultStatus(result) == PGRES_COMMAND_OK) ||
                       (PQresultStatus(result) == PGRES_TUPLES_OK);

    if(!ok && (error != NULL))
        g_string_printf(error, "Database error: %s",
                        PQresultErrorMessage(result));
    PQclear(result);
    return(ok);
}

/**
 * \brief  Tells whether a query's single value is "t" (true).
 * \param[in] conn  Database connection
 * \param[in] sql   The query
 * \return  TRUE if it is
 */
static gboolean IsTrue(PGconn *conn, const char *sql)
{
    PGresult *result = PQexec(conn, sql);
    gboolean  yes    = (PQresultStatus(result) == PGRES_TUPLES_OK) &&
                       (PQntuples(result) == 1) &&
                       !strcmp(PQgetvalue(result, 0, 0), "t");

    PQclear(result);
    return(yes);
}

/**
 * \brief  Makes the tables with db/create.sql, giving the web server's
 *         role (if it has one) the rights it needs.
 * \param[in]  conn   Database connection
 * \param[in]  web    The web server's role, or NULL if it has none
 * \param[out] error  Set to the database's message if it failed
 * \return  TRUE if they were made
 */
static gboolean MakeTables(PGconn *conn, const char *web, GString *error)
{
    char   **lines = g_strsplit(CREATE_SQL, "\n", -1);
    GString *sql   = g_string_new(NULL);
    gboolean ok    = FALSE;
    char    *to    = g_strdup_printf(" TO \"%s\";", web ? web : "");
    int      i;

    for(i = 0; lines[i] != NULL; i++)
    {
        char *apache = strstr(lines[i], " TO apache;");
        if((apache != NULL) && (web == NULL))
            continue;             /* no web role: leave its rights out */
        if(apache != NULL)
        {
            *apache = '\0';
            g_string_append_printf(sql, "%s%s\n", lines[i], to);
        }
        else
            g_string_append_printf(sql, "%s\n", lines[i]);
    }
    ok = RunSql(conn, sql->str, error);
    g_free(to);
    g_string_free(sql, TRUE);
    g_strfreev(lines);
    return(ok);
}

/**
 * \brief  Tells whether the database has a table.
 * \param[in] conn   Database connection
 * \param[in] table  The table's name
 * \return  TRUE if it has
 */
static gboolean HasTable(PGconn *conn, const char *table)
{
    char    *query = g_strdup_printf("SELECT EXISTS (SELECT 1 FROM "
                                     "information_schema.tables WHERE "
                                     "table_schema = current_schema() AND "
                                     "table_name = '%s')", table);
    gboolean yes   = IsTrue(conn, query);

    g_free(query);
    return(yes);
}

/**
 * \brief  Finds the web server's role, if the database has one.
 * \param[in] conn  Database connection
 * \return  Its name, or NULL
 */
static const char *WebRole(PGconn *conn)
{
    const char *web   = WebServerUser();
    char       *query = g_strdup_printf("SELECT EXISTS (SELECT 1 FROM "
                                        "pg_roles WHERE rolname = '%s')",
                                        web ? web : "");

    if((web != NULL) && !IsTrue(conn, query))
        web = NULL;
    g_free(query);
    return(web);
}

/**
 * \brief  Lets the web server's role, if there is one, record bottles
 *         drunk (the web site's Remove a bottle button).
 * \param[in]  conn   Database connection
 * \param[out] error  Set to the database's message if it failed
 * \return  TRUE if it worked, or there is no such role
 */
static gboolean GrantDrunk(PGconn *conn, GString *error)
{
    const char *web   = WebRole(conn);
    char       *query = NULL;
    gboolean    ok    = TRUE;

    if(web != NULL)
    {
        query = g_strdup_printf("GRANT INSERT, UPDATE ON drunk TO \"%s\"",
                                web);
        ok    = RunSql(conn, query, error);
        g_free(query);
    }
    return(ok);
}

/**
 * \brief  Makes the database and its tables, if they are missing. The
 *         database is made only if it is on this computer (with sudo);
 *         elsewhere it must exist already. A database that has its
 *         tables is left alone.
 * \param[in]  name      Database name
 * \param[in]  host      Computer it is on ("" for this one)
 * \param[in]  user      PostgreSQL username ("" for the login name)
 * \param[in]  password  Password ("" for none)
 * \param[out] done      What was done is added to it
 * \param[out] error     Set to the reason if it failed
 * \return  TRUE if the database is there, with its tables
 */
gboolean DbCreate(const char *name, const char *host, const char *user,
                  const char *password, GString *done, GString *error)
{
    PGconn  *conn = NULL;
    gboolean ok   = TRUE;

    if(!WebCheckName(name, "Database name", error) ||
       ((conn = ConnectOrMake(name, host, user, password, done,
                              error)) == NULL))
        return(FALSE);

    PQsetNoticeProcessor(conn, IgnoreNotice, NULL);
    if(HasTable(conn, "collection"))
        g_string_append_printf(done, "The database %s is already set up: "
                               "there was nothing to make.", name);
    else if((ok = MakeTables(conn, WebRole(conn), error) &&
                  GrantDrunk(conn, error)))
        g_string_append(done, "Made the tables (with no wines yet).");
    PQfinish(conn);
    return(ok);
}

/**
 * \brief  Tells whether the database has its tables (or has not been
 *         set up yet).
 * \param[in] conn  Database connection
 * \return  TRUE if it has them
 */
gboolean DbHasTables(PGconn *conn)
{
    return(HasTable(conn, "collection"));
}

/**
 * \brief  Tells whether the database's tables are older than this
 *         version of winemanager: their schema_version, in the settings
 *         table, is lower than DB_SCHEMA_VERSION. Tables made before
 *         there was a version number are version 1. A database with no
 *         tables does not need updating (it needs creating).
 * \param[in] conn  Database connection
 * \return  TRUE if db/update.sql should be run
 */
gboolean DbNeedsUpdate(PGconn *conn)
{
    PGresult *result  = NULL;
    guint64   version = 1;

    if(!HasTable(conn, "collection"))
        return(FALSE);
    if(!HasTable(conn, "settings"))
        return(TRUE);
    result = PQexec(conn, "SELECT TRIM(value) FROM settings "
                          "WHERE name = 'schema_version'");
    if((PQresultStatus(result) == PGRES_TUPLES_OK) &&
       (PQntuples(result) == 1) &&
       !g_ascii_string_to_unsigned(PQgetvalue(result, 0, 0), 10, 0,
                                   G_MAXINT, &version, NULL))
        version = 1;
    PQclear(result);
    return(version < DB_SCHEMA_VERSION);
}

/**
 * \brief  Brings the database's tables up to date with db/update.sql,
 *         keeping every wine. Only the database's owner may.
 * \param[in]  conn   Database connection
 * \param[out] error  Set to the reason if it failed
 * \return  TRUE if it worked
 */
gboolean DbUpdate(PGconn *conn, GString *error)
{
    PQnoticeProcessor old = PQsetNoticeProcessor(conn, IgnoreNotice, NULL);
    gboolean          ok  = RunSql(conn, "BEGIN", error) &&
                            RunSql(conn, UPDATE_SQL, error) &&
                            GrantDrunk(conn, error) &&
                            RunSql(conn, "COMMIT", error);

    if(!ok)
        RunSql(conn, "ROLLBACK", NULL);
    PQsetNoticeProcessor(conn, old, NULL);
    return(ok);
}
