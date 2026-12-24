/**
 * \file   main.c
 * \brief  winemanager: a GTK program for managing the winetracker
 *         database.
 *
 * Usage: winemanager [-d "dbname=winetracker host=db"] [-c FILE]
 *
 * Settings come from -c, or else ~/.config/winemanager.conf, or else are
 * built in (winemanager.conf). The database is the one in their
 * [database] group, set on the Setup tab, unless one is given with -d or
 * the WINETRACKER_DB environment variable. If winemanager cannot connect
 * to it (or it has no tables yet), the Setup tab is the only tab, so
 * that it can be put right.
 * Each task has its own tab; the tabs are listed in gPages below.
 */

#include <stdlib.h>
#include <string.h>
#include <gtk/gtk.h>
#include "db.h"
#include "form.h"
#include "withdraw.h"
#include "configtab.h"
#include "resolve.h"
#include "import.h"
#include "edit.h"
#include "config.h"
#include "settings.h"
#include "setuptab.h"
#include "dbsetup.h"

/** Window title. */
#define WINDOW_TITLE "Wine Tracker: manage the database"

/** Style of the tabs: the chosen tab has the pale background a tab has
    when the mouse is over it, and its name in bold, so it stands out
    whether or not the window has the focus. The colour comes from the
    theme (shaded as Adwaita shades a tab under the mouse), so it suits
    a dark theme too. */
#define TAB_CSS                                                         \
    "notebook > header tab:checked {"                                   \
    "    background-color: shade(@theme_bg_color, 0.96);"               \
    "}"                                                                 \
    "notebook > header tab:checked label {"                             \
    "    font-weight: bold;"                                            \
    "}"

/** Command-line options. */
typedef struct
{
    char *conninfo;   /**< Database connection string, or NULL to
                           use the settings' [database]           */
    char *override;   /**< "-d" or "WINETRACKER_DB" if conninfo
                           came from there                        */
    char *config;     /**< Settings file, or NULL for the default */
} Options;

/**
 * \brief  Builds the contents of one tab.
 * \param[in] conn    Database connection
 * \param[in] config  Settings (the Config tab changes them)
 * \return  The tab's contents
 */
typedef GtkWidget *(*PageBuilder)(PGconn *conn, Config *config);

/** A tab of the main window. */
typedef struct
{
    const char  *title;   /**< Tab title             */
    PageBuilder  build;   /**< Builds its contents   */
} Page;

/**
 * \brief  Builds the Add wine tab: the form for gWineForm (forms.c).
 * \param[in] conn    Database connection
 * \param[in] config  Settings (default values)
 * \return  The tab's contents
 */
static GtkWidget *AddWinePage(PGconn *conn, Config *config)
{
    return(FormNew(&gWineForm, conn, config));
}

/**
 * \brief  Builds the Withdraw Wine tab (withdraw.c).
 * \param[in] conn    Database connection
 * \param[in] config  Settings
 * \return  The tab's contents
 */
static GtkWidget *WithdrawPage(PGconn *conn, Config *config)
{
    return(WithdrawNew(conn, config));
}

/**
 * \brief  Builds the Resolve tab (resolve.c).
 * \param[in] conn    Database connection
 * \param[in] config  Settings (the "at home" status name)
 * \return  The tab's contents
 */
static GtkWidget *ResolvePage(PGconn *conn, Config *config)
{
    return(ResolveNew(conn, config));
}

/**
 * \brief  Builds the Import tab (import.c).
 * \param[in] conn    Database connection
 * \param[in] config  Settings (the status names)
 * \return  The tab's contents
 */
static GtkWidget *ImportPage(PGconn *conn, Config *config)
{
    return(ImportNew(conn, config));
}

/**
 * \brief  Builds the Edit tab (edit.c).
 * \param[in] conn    Database connection
 * \param[in] config  Settings (the status names)
 * \return  The tab's contents
 */
static GtkWidget *EditPage(PGconn *conn, Config *config)
{
    return(EditNew(conn, config));
}

/** The tabs, in order. To add a task, write a PageBuilder and add it. */
static const Page gPages[] =
{
    { "Add wine",      AddWinePage },
    { "Withdraw Wine", WithdrawPage },
    { "Resolve",       ResolvePage },
    { "Edit",          EditPage },
    { "Import",        ImportPage },
    { "Config",        ConfigTabNew },
    { "Setup",         SetupTabNew },
};

/**
 * \brief  Starts GTK and reads the command line.
 * \param[in,out] argc     Argument count
 * \param[in,out] argv     Arguments
 * \param[out]    options  The options
 * \return  FALSE if the command line was wrong (the reason has been
 *          printed)
 */
static gboolean ParseOptions(int *argc, char ***argv, Options *options)
{
    GError       *error     = NULL;
    GOptionEntry  entries[] =
    {
        { "database", 'd', 0, G_OPTION_ARG_STRING, &options->conninfo,
          "Database connection, instead of the one in the settings",
          "CONNINFO" },
        { "config", 'c', 0, G_OPTION_ARG_FILENAME, &options->config,
          "Settings file, default ~/.config/winemanager.conf", "FILE" },
        { NULL, 0, 0, 0, NULL, NULL, NULL }
    };

    if(!gtk_init_with_args(argc, argv, "- manage the winetracker database",
                           entries, NULL, &error))
    {
        g_printerr("%s\n", error ? error->message : "Cannot start GTK");
        g_clear_error(&error);
        return(FALSE);
    }

    if(options->conninfo != NULL)
        options->override = g_strdup("-d");
    else if((options->conninfo = g_strdup(g_getenv("WINETRACKER_DB")))
            != NULL)
        options->override = g_strdup("WINETRACKER_DB");
    return(TRUE);
}

/**
 * \brief  Shows an error in a dialog box and waits for it to be closed.
 * \param[in] text  The message
 */
static void ShowError(const char *text)
{
    GtkWidget *dialog = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_ERROR,
                                               GTK_BUTTONS_CLOSE, "%s",
                                               text);

    gtk_window_set_title(GTK_WINDOW(dialog), WINDOW_TITLE);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

/**
 * \brief  Styles the tabs of every window (see TAB_CSS).
 */
static void StyleTabs(void)
{
    GtkCssProvider *css    = gtk_css_provider_new();
    GdkScreen      *screen = gdk_screen_get_default();

    gtk_css_provider_load_from_data(css, TAB_CSS, -1, NULL);
    if(screen != NULL)
        gtk_style_context_add_provider_for_screen(screen,
                                    GTK_STYLE_PROVIDER(css),
                                    GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
}

/**
 * \brief  Builds the main window, with a tab for each page in gPages,
 *         or if there is no database connection just the Setup tab (the
 *         tabs are hidden when there is only one).
 * \param[in] conn    Database connection, or NULL
 * \param[in] config  Settings
 * \return  The window
 */
static GtkWidget *BuildWindow(PGconn *conn, Config *config)
{
    const int  nPages   = (conn != NULL) ? (int)G_N_ELEMENTS(gPages) : 1;
    const Page *pages   = (conn != NULL) ? gPages
                                         : &gPages[G_N_ELEMENTS(gPages) - 1];
    GtkWidget *window   = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    GtkWidget *notebook = gtk_notebook_new();
    int        i;

    StyleTabs();
    gtk_window_set_title(GTK_WINDOW(window), WINDOW_TITLE);
    gtk_window_set_default_size(GTK_WINDOW(window), 900, -1);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    for(i = 0; i < nPages; i++)
    {
        gtk_notebook_append_page(GTK_NOTEBOOK(notebook),
                                 pages[i].build(conn, config),
                                 gtk_label_new(pages[i].title));
    }
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(notebook), nPages > 1);
    gtk_notebook_set_show_border(GTK_NOTEBOOK(notebook), FALSE);

    gtk_container_add(GTK_CONTAINER(window), notebook);
    return(window);
}

/**
 * \brief  If the database's tables were made by an older version of
 *         winemanager, asks whether to bring them up to date (keeping
 *         every wine), and does if the answer is yes.
 * \param[in]  conn   Database connection
 * \param[out] error  Set to the reason if updating them failed
 * \return  FALSE if they were to be updated but could not be
 */
static gboolean UpdateIfOld(PGconn *conn, GString *error)
{
    GtkWidget *dialog = NULL;
    gboolean   yes    = FALSE;

    if(!DbNeedsUpdate(conn))
        return(TRUE);
    dialog = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL,
                                    GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
                                    "Bring the database up to date?");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),
        "The database %s was set up by an older version of winemanager. "
        "This version needs some changes to its tables (db/update.sql); "
        "every wine is kept. Until then, the web site and winemanager may "
        "not work fully.", PQdb(conn));
    gtk_window_set_title(GTK_WINDOW(dialog), WINDOW_TITLE);
    yes = (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_YES);
    gtk_widget_destroy(dialog);
    if(yes && !DbUpdate(conn, error))
    {
        g_string_prepend(error, "The database could not be brought up to "
                         "date (only its owner may do that). ");
        return(FALSE);
    }
    return(TRUE);
}

/**
 * \brief  Connects to the database: the one given with -d or
 *         WINETRACKER_DB, or else the one in the settings, and reads the
 *         settings kept there. If it cannot (or the database has no
 *         tables yet), the reason is given to the Setup tab. If it has not
 *         been set up yet, that is just the start of setting it up; if it
 *         has, something is wrong, and the reason is printed too.
 * \param[in] options  The options
 * \param[in] config   The settings
 * \param[in] argv     The command line, for the Setup tab to restart
 *                     winemanager with
 * \return  The connection, or NULL
 */
static PGconn *Connect(const Options *options, Config *config, char **argv)
{
    GString *error    = g_string_new(NULL);
    char    *conninfo = (options->conninfo != NULL)
                        ? g_strdup(options->conninfo)
                        : ConfigConnInfo(config);
    PGconn  *conn     = DbConnect(conninfo, error);
    gboolean welcome  = (options->conninfo == NULL) &&
                        !ConfigHasGroup(config, "database");

    if(conn == NULL)
        welcome = welcome || (strstr(error->str, "does not exist") != NULL);
    else if(!UpdateIfOld(conn, error))
    {
        PQfinish(conn);
        conn = NULL;
    }
    else if(!SettingsLoad(conn, config, error))
    {
        welcome = !DbHasTables(conn);          /* none made yet */
        PQfinish(conn);
        conn = NULL;
    }
    if((conn == NULL) && !welcome)
        g_printerr("%s\n", error->str);
    SetupTabStart(argv, options->override,
                  (conn == NULL) ? error->str : NULL, welcome);
    g_free(conninfo);
    g_string_free(error, TRUE);
    return(conn);
}

/**
 * \brief  Main program: reads the settings, connects to the database
 *         and shows the tabs (just the Setup tab if it cannot use it).
 * \param[in] argc  Argument count
 * \param[in] argv  Arguments
 * \return  0 on success, 1 if the settings file is not usable
 */
int main(int argc, char **argv)
{
    Options  options = { NULL, NULL, NULL };
    GString *error   = g_string_new(NULL);
    char   **command = g_strdupv(argv);   /* before GTK takes options */
    Config  *config  = NULL;
    PGconn  *conn    = NULL;

    if(!ParseOptions(&argc, &argv, &options))
        return(1);

    if((config = ConfigLoad(options.config, error)) == NULL)
    {
        g_printerr("%s\n", error->str);
        ShowError(error->str);
        return(1);
    }
    conn = Connect(&options, config, command);

    gtk_widget_show_all(BuildWindow(conn, config));
    gtk_main();

    if(conn != NULL)
        PQfinish(conn);
    ConfigFree(config);
    g_string_free(error, TRUE);
    g_strfreev(command);
    g_free(options.conninfo);
    g_free(options.override);
    g_free(options.config);
    return(0);
}
