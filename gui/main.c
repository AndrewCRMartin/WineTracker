/**
 * \file   main.c
 * \brief  winemanager: a GTK program for adding wines to the
 *         winetracker database.
 *
 * Usage: winemanager [-d "dbname=winetracker host=db"]
 *
 * The database connection is taken from -d, or else the WINETRACKER_DB
 * environment variable, or else DB_DEFAULT_CONNINFO (db.h). The forms
 * shown are listed in forms.c.
 */

#include <stdlib.h>
#include <gtk/gtk.h>
#include "db.h"
#include "form.h"

/** Window title. */
#define WINDOW_TITLE "Wine Tracker: manage the database"

/**
 * \brief  Starts GTK and reads the command line.
 * \param[in,out] argc  Argument count
 * \param[in,out] argv  Arguments
 * \return  The database connection string to use, or NULL if the
 *          command line was wrong (the reason has been printed)
 */
static char *ParseOptions(int *argc, char ***argv)
{
    char         *conninfo = NULL;
    GError       *error    = NULL;
    GOptionEntry  options[] =
    {
        { "database", 'd', 0, G_OPTION_ARG_STRING, &conninfo,
          "Database connection, default \"" DB_DEFAULT_CONNINFO "\"",
          "CONNINFO" },
        { NULL, 0, 0, 0, NULL, NULL, NULL }
    };

    if(!gtk_init_with_args(argc, argv, "- add wines to winetracker",
                           options, NULL, &error))
    {
        g_printerr("%s\n", error ? error->message : "Cannot start GTK");
        g_clear_error(&error);
        return(NULL);
    }

    if(conninfo == NULL)
        conninfo = g_strdup(g_getenv("WINETRACKER_DB"));
    if(conninfo == NULL)
        conninfo = g_strdup(DB_DEFAULT_CONNINFO);
    return(conninfo);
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
 * \brief  Builds the main window, with a tab for each form in gForms
 *         (the tabs are hidden when there is only one form).
 * \param[in] conn  Database connection
 * \return  The window
 */
static GtkWidget *BuildWindow(PGconn *conn)
{
    GtkWidget *window   = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    GtkWidget *notebook = gtk_notebook_new();
    int        i;

    gtk_window_set_title(GTK_WINDOW(window), WINDOW_TITLE);
    gtk_window_set_default_size(GTK_WINDOW(window), 640, -1);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    for(i = 0; i < gNForms; i++)
    {
        gtk_notebook_append_page(GTK_NOTEBOOK(notebook),
                                 FormNew(gForms[i], conn),
                                 gtk_label_new(gForms[i]->title));
    }
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(notebook), gNForms > 1);
    gtk_notebook_set_show_border(GTK_NOTEBOOK(notebook), gNForms > 1);

    gtk_container_add(GTK_CONTAINER(window), notebook);
    return(window);
}

/**
 * \brief  Main program: connects to the database and shows the forms.
 * \param[in] argc  Argument count
 * \param[in] argv  Arguments
 * \return  0 on success, 1 if the database could not be reached
 */
int main(int argc, char **argv)
{
    char    *conninfo = ParseOptions(&argc, &argv);
    GString *error    = g_string_new(NULL);
    PGconn  *conn     = NULL;

    if(conninfo == NULL)
        return(1);

    conn = DbConnect(conninfo, error);
    if(conn == NULL)
    {
        g_printerr("%s\n", error->str);
        ShowError(error->str);
        return(1);
    }

    gtk_widget_show_all(BuildWindow(conn));
    gtk_main();

    PQfinish(conn);
    g_string_free(error, TRUE);
    g_free(conninfo);
    return(0);
}
