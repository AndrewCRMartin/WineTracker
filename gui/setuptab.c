/**
 * \file   setuptab.c
 * \brief  The Setup tab: the database, the web site's settings and its
 *         logins.
 *
 * Everything but where the web pages are installed is set up here, and
 * the tab works without a database: when winemanager cannot connect (or
 * the database has no tables yet) it is the only tab.
 *
 * - The database (name, computer, PostgreSQL username and password) is
 *   kept in the settings file, readable only by its owner. "Create
 *   database" makes it (on this computer, with sudo) and its tables
 *   (dbsetup.c).
 * - The web site's settings, in the web folder's .htconfig.pl: the same
 *   database name and computer, and the networks logins work from.
 * - The users who can log in, in .htpasswd, owned by the web server.
 * Files the user cannot read or write (always .htpasswd, which belongs to
 * the web server), and making a database, need sudo (sudo.c), which asks
 * for the user's password when it needs it.
 */

#include <string.h>
#include <unistd.h>
#include "setuptab.h"
#include "configtab.h"
#include "dbsetup.h"
#include "message.h"
#include "sudo.h"
#include "webfiles.h"
#include "db.h"

/** The command line winemanager was started with, to restart it. */
static char **gArgv = NULL;

/** "-d" or "WINETRACKER_DB" if the database was given that way, which
    is used instead of the one on this tab, or NULL. */
static char *gOverride = NULL;

/** Why winemanager cannot be used yet (no database), or NULL. */
static char *gProblem = NULL;

/** TRUE if that is because it has not been set up yet. */
static gboolean gWelcome = FALSE;

/** Everything the tab needs to remember. */
typedef struct
{
    PGconn       *conn;      /**< Database connection, or NULL        */
    Config       *config;    /**< The settings                        */
    char         *inUse;     /**< Connection string in use            */
    GtkWidget    *name;      /**< Database name                       */
    GtkWidget    *host;      /**< Computer it is on                   */
    GtkWidget    *user;      /**< PostgreSQL username                 */
    GtkWidget    *password;  /**< PostgreSQL password                 */
    GtkWidget    *folder;    /**< Folder the web pages are in         */
    GtkWidget    *networks;  /**< Networks logins work from           */
    GtkWidget    *blocked;   /**< Addresses that never may log in     */
    GtkListStore *users;     /**< Usernames                           */
    GtkWidget    *view;      /**< The list of users                   */
    GtkWidget    *login;     /**< Username to add, change or remove   */
    GtkWidget    *pass1;     /**< New password                        */
    GtkWidget    *pass2;     /**< New password again                  */
    GtkWidget    *message;   /**< Message line                        */
    gboolean      shown;     /**< TRUE once the users have been read  */
} SetupTab;

/**
 * \brief  Remembers how winemanager was started, for the tab. Call it
 *         before SetupTabNew().
 * \param[in] argv      The command line, to restart winemanager with
 * \param[in] override  "-d" or "WINETRACKER_DB" if the database was
 *                      given that way, or NULL
 * \param[in] problem   Why winemanager cannot use the database, or NULL
 * \param[in] welcome   TRUE if that is because it has not been set up
 *                      yet (the first time it is run)
 */
void SetupTabStart(char **argv, const char *override, const char *problem,
                   gboolean welcome)
{
    g_strfreev(gArgv);
    g_free(gOverride);
    g_free(gProblem);
    gArgv     = g_strdupv(argv);
    gOverride = g_strdup(override);
    gProblem  = g_strdup(problem);
    gWelcome  = welcome;
}

/**
 * \brief  Frees the tab's data when its widgets are destroyed.
 * \param[in] data  The SetupTab
 */
static void SetupTabFree(gpointer data)
{
    SetupTab *tab = data;

    SudoSetAsk(NULL, NULL);
    g_object_unref(tab->users);
    g_free(tab->inUse);
    g_free(tab);
}

/**
 * \brief  Makes a text box.
 * \param[in] width   Width in characters
 * \param[in] hidden  TRUE for a password, shown as dots
 * \return  The text box
 */
static GtkWidget *MakeEntry(int width, gboolean hidden)
{
    GtkWidget *entry = gtk_entry_new();

    gtk_entry_set_width_chars(GTK_ENTRY(entry), width);
    if(hidden)
    {
        gtk_entry_set_visibility(GTK_ENTRY(entry), FALSE);
        gtk_entry_set_input_purpose(GTK_ENTRY(entry),
                                    GTK_INPUT_PURPOSE_PASSWORD);
    }
    return(entry);
}

/**
 * \brief  Gets the text in a text box without spaces at either end.
 * \param[in] entry  The text box
 * \return  The text (free it with g_free())
 */
static char *EntryText(GtkWidget *entry)
{
    return(g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(entry)))));
}

/**
 * \brief  Asks the user for their password, for sudo.
 * \param[in] again  TRUE if the last one was not accepted
 * \param[in] data   The tab
 * \return  The password (free it with SudoFreePassword()), or NULL if
 *          Cancel was pressed
 */
static char *AskPassword(gboolean again, gpointer data)
{
    SetupTab  *tab    = data;
    GtkWidget *top    = gtk_widget_get_toplevel(tab->message);
    GtkWidget *dialog = gtk_message_dialog_new(
                            GTK_IS_WINDOW(top) ? GTK_WINDOW(top) : NULL,
                            GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
                            GTK_BUTTONS_OK_CANCEL, "%s", again
                            ? "That password was not accepted. Try again:"
                            : "Your password, please");
    GtkWidget *entry  = MakeEntry(30, TRUE);
    char      *answer = NULL;

    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),
        "Changing the database or the web site's files needs your password "
        "(for sudo). It is kept until winemanager ends.");
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_OK);
    gtk_box_pack_end(GTK_BOX(gtk_message_dialog_get_message_area(
                         GTK_MESSAGE_DIALOG(dialog))), entry, FALSE, FALSE, 0);
    gtk_widget_show_all(dialog);
    if(gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_OK)
        answer = g_strdup(gtk_entry_get_text(GTK_ENTRY(entry)));
    gtk_entry_set_text(GTK_ENTRY(entry), "");
    gtk_widget_destroy(dialog);
    return(answer);
}

/**
 * \brief  Asks a yes-or-no question in a dialog box.
 * \param[in] widget    A widget in the window it belongs to
 * \param[in] question  The question
 * \return  TRUE if the answer was yes
 */
static gboolean AskYesNo(GtkWidget *widget, const char *question)
{
    GtkWidget *top    = gtk_widget_get_toplevel(widget);
    GtkWidget *dialog = gtk_message_dialog_new(
                            GTK_IS_WINDOW(top) ? GTK_WINDOW(top) : NULL,
                            GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
                            GTK_BUTTONS_YES_NO, "%s", question);
    gboolean   yes    = (gtk_dialog_run(GTK_DIALOG(dialog)) ==
                         GTK_RESPONSE_YES);

    gtk_widget_destroy(dialog);
    return(yes);
}

/**
 * \brief  Makes the connection string for the database in the boxes.
 * \param[in] tab  The tab
 * \return  The connection string (free it with g_free())
 */
static char *BoxConnInfo(SetupTab *tab)
{
    char *name     = EntryText(tab->name);
    char *host     = EntryText(tab->host);
    char *user     = EntryText(tab->user);
    char *conninfo = ConfigMakeConnInfo(name, host, user,
                         gtk_entry_get_text(GTK_ENTRY(tab->password)));

    g_free(name);
    g_free(host);
    g_free(user);
    return(conninfo);
}

/**
 * \brief  Called when Test is pressed: tries to connect to the database
 *         in the boxes.
 * \param[in] button  The button (unused)
 * \param[in] data    The tab
 */
static void OnTest(GtkButton *button, gpointer data)
{
    SetupTab *tab      = data;
    char     *conninfo = BoxConnInfo(tab);
    GString  *error    = g_string_new(NULL);
    PGconn   *conn     = DbConnect(conninfo, error);

    (void)button;
    if(conn != NULL)
    {
        char *text = g_strdup_printf("Connected to the database %s.",
                                     PQdb(conn));
        MessageShow(tab->message, MESSAGE_SUCCESS, text);
        g_free(text);
        PQfinish(conn);
    }
    else
        MessageShow(tab->message, MESSAGE_ERROR, error->str);

    g_string_free(error, TRUE);
    g_free(conninfo);
}

/**
 * \brief  Called when "Create database" is pressed: makes the database
 *         in the boxes and its tables, if they are missing.
 * \param[in] button  The button (unused)
 * \param[in] data    The tab
 */
static void OnCreate(GtkButton *button, gpointer data)
{
    SetupTab *tab   = data;
    char     *name  = EntryText(tab->name);
    char     *host  = EntryText(tab->host);
    char     *user  = EntryText(tab->user);
    GString  *done  = g_string_new(NULL);
    GString  *error = g_string_new(NULL);

    (void)button;
    MessageShow(tab->message, MESSAGE_PLAIN, "Working...");
    while(gtk_events_pending())
        gtk_main_iteration();
    if(DbCreate(name, host, user, gtk_entry_get_text(GTK_ENTRY(tab->password)),
               done, error))
    {
        g_string_append(done, " Press Save to use it.");
        MessageShow(tab->message, MESSAGE_SUCCESS, done->str);
    }
    else
        MessageShow(tab->message, MESSAGE_ERROR, error->str);
    g_string_free(done, TRUE);
    g_string_free(error, TRUE);
    g_free(name);
    g_free(host);
    g_free(user);
}

/**
 * \brief  Adds a row of buttons to a grid, under its boxes.
 * \param[in] grid    The grid
 * \param[in] row     Row number
 * \param[in] first   The first button
 * \param[in] second  The second button, or NULL
 */
static void AddButtons(GtkWidget *grid, int row, GtkWidget *first,
                       GtkWidget *second)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);

    gtk_box_pack_start(GTK_BOX(box), first, FALSE, FALSE, 0);
    if(second != NULL)
        gtk_box_pack_start(GTK_BOX(box), second, FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(grid), box, 1, row, 2, 1);
}

/**
 * \brief  Makes the section for the database.
 * \param[in] tab  The tab
 * \return  The section
 */
static GtkWidget *BuildDatabaseSection(SetupTab *tab)
{
    GtkWidget *grid   = gtk_grid_new();
    GtkWidget *test   = gtk_button_new_with_mnemonic("_Test connection");
    GtkWidget *create = gtk_button_new_with_mnemonic(
                            "_Create database");

    tab->name     = MakeEntry(24, FALSE);
    tab->host     = MakeEntry(24, FALSE);
    tab->user     = MakeEntry(24, FALSE);
    tab->password = MakeEntry(24, TRUE);
    ConfigTabRow(grid, 0, "Database _name", tab->name, NULL);
    ConfigTabRow(grid, 1, "_Host", tab->host,
                 "blank for this computer through PostgreSQL's local "
                 "socket, localhost, or a computer's name");
    ConfigTabRow(grid, 2, "_User", tab->user,
                 "PostgreSQL username for winemanager; blank: your login "
                 "name");
    ConfigTabRow(grid, 3, "_Password", tab->password,
                 "blank: none, or from ~/.pgpass");
    AddButtons(grid, 4, test, create);
    g_signal_connect(test, "clicked", G_CALLBACK(OnTest), tab);
    g_signal_connect(create, "clicked", G_CALLBACK(OnCreate), tab);

    if(gOverride != NULL)
    {
        char      *text = g_strdup_printf("winemanager was given a database "
                                          "with %s, which it uses instead "
                                          "of this one.", gOverride);
        GtkWidget *note = gtk_label_new(text);

        gtk_label_set_xalign(GTK_LABEL(note), 0.0);
        gtk_grid_attach(GTK_GRID(grid), note, 0, 5, 3, 1);
        g_free(text);
    }
    return(ConfigTabSection("Database (for winemanager and the web site)",
                            grid));
}

/**
 * \brief  Makes a dimmed note that wraps.
 * \param[in] text  The note
 * \return  The label
 */
static GtkWidget *MakeNote(const char *text)
{
    GtkWidget *note = gtk_label_new(text);

    gtk_label_set_xalign(GTK_LABEL(note), 0.0);
    gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(note), 90);
    gtk_style_context_add_class(gtk_widget_get_style_context(note),
                                GTK_STYLE_CLASS_DIM_LABEL);
    return(note);
}

/**
 * \brief  Makes the section for the web site's settings.
 * \param[in] tab  The tab
 * \return  The section
 */
static GtkWidget *BuildWebSection(SetupTab *tab)
{
    GtkWidget *grid = gtk_grid_new();

    tab->folder   = MakeEntry(40, FALSE);
    tab->networks = MakeEntry(40, FALSE);
    tab->blocked  = MakeEntry(40, FALSE);
    ConfigTabRow(grid, 0, "_Folder", tab->folder,
                 "where the web pages are installed; blank: none here");
    ConfigTabRow(grid, 1, "_Networks", tab->networks,
                 "logins work from these");
    ConfigTabRow(grid, 2, "Ne_ver from", tab->blocked,
                 "addresses or networks that never may");
    gtk_grid_attach(GTK_GRID(grid), MakeNote(
        "Separate them with spaces. A network is an address and how many "
        "of its bits are fixed: 192.168.0.0/24 is 192.168.0.0 to "
        "192.168.0.255. Put a proxy in Never from: visits from the "
        "internet come through it, so they look local. Save writes these, "
        "and the database name and host, to .htconfig.pl in the folder."),
        0, 3, 3, 1);
    return(ConfigTabSection("Web site", grid));
}

/**
 * \brief  Reads the web site's settings from its folder into the boxes.
 * \param[in] tab  The tab
 */
static void ShowWebSettings(SetupTab *tab)
{
    char       *folder   = EntryText(tab->folder);
    GString    *error    = g_string_new(NULL);
    WebSettings settings = { NULL, NULL, NULL, NULL };

    if((*folder != '\0') && WebReadSettings(folder, &settings, error))
    {
        gtk_entry_set_text(GTK_ENTRY(tab->networks), settings.networks);
        gtk_entry_set_text(GTK_ENTRY(tab->blocked), settings.blocked);
    }
    else if(*folder != '\0')
        MessageShow(tab->message, MESSAGE_ERROR, error->str);
    WebClearSettings(&settings);
    g_string_free(error, TRUE);
    g_free(folder);
}

/**
 * \brief  Lists the users who can log in to the web site, reading
 *         .htpasswd with sudo.
 * \param[in] tab  The tab
 * \return  TRUE if they were read
 */
static gboolean FillUsers(SetupTab *tab)
{
    char      *folder = EntryText(tab->folder);
    GString   *error  = g_string_new(NULL);
    GPtrArray *users  = WebReadUsers(folder, error);
    guint      i;

    gtk_list_store_clear(tab->users);
    for(i = 0; (users != NULL) && (i < users->len); i++)
        gtk_list_store_insert_with_values(tab->users, NULL, -1,
                                          0, users->pdata[i], -1);
    if(users == NULL)
        MessageShow(tab->message, MESSAGE_ERROR, error->str);
    else
        g_ptr_array_unref(users);
    tab->shown = (users != NULL);
    g_string_free(error, TRUE);
    g_free(folder);
    return(tab->shown);
}

/**
 * \brief  Called when "Show users" is pressed: lists the users.
 * \param[in] button  The button (unused)
 * \param[in] data    The tab
 */
static void OnShowUsers(GtkButton *button, gpointer data)
{
    SetupTab *tab = data;
    int       n   = 0;

    (void)button;
    if(!FillUsers(tab))
        return;
    n = gtk_tree_model_iter_n_children(GTK_TREE_MODEL(tab->users), NULL);
    MessageShow(tab->message, MESSAGE_PLAIN, (n > 0)
                ? "Choose a user to change their password or remove them."
                : "There are no users yet.");
}

/**
 * \brief  Called when a user is chosen in the list: puts their name in
 *         the Username box.
 * \param[in] selection  The list's selection
 * \param[in] data       The tab
 */
static void OnUserChosen(GtkTreeSelection *selection, gpointer data)
{
    SetupTab     *tab   = data;
    GtkTreeModel *model = NULL;
    GtkTreeIter   iter;
    char         *user  = NULL;

    if(!gtk_tree_selection_get_selected(selection, &model, &iter))
        return;
    gtk_tree_model_get(model, &iter, 0, &user, -1);
    gtk_entry_set_text(GTK_ENTRY(tab->login), user);
    gtk_entry_set_text(GTK_ENTRY(tab->pass1), "");
    gtk_entry_set_text(GTK_ENTRY(tab->pass2), "");
    g_free(user);
}

/**
 * \brief  Called when "Add or change password" is pressed: adds the
 *         user in the Username box, or gives them a new password.
 * \param[in] button  The button (unused)
 * \param[in] data    The tab
 */
static void OnSetPassword(GtkButton *button, gpointer data)
{
    SetupTab   *tab    = data;
    char       *user   = EntryText(tab->login);
    char       *folder = EntryText(tab->folder);
    const char *pass   = gtk_entry_get_text(GTK_ENTRY(tab->pass1));
    GString    *error  = g_string_new(NULL);
    gboolean    added  = FALSE;
    char       *text   = NULL;

    (void)button;
    if(strcmp(pass, gtk_entry_get_text(GTK_ENTRY(tab->pass2))))
        MessageShow(tab->message, MESSAGE_ERROR,
                    "The two passwords are not the same.");
    else if(!WebSetPassword(folder, user, pass, &added, error))
        MessageShow(tab->message, MESSAGE_ERROR, error->str);
    else
    {
        text = added ? g_strdup_printf("Added %s: they can log in to the "
                                       "web site now.", user)
                     : g_strdup_printf("Changed the password of %s.", user);
        gtk_entry_set_text(GTK_ENTRY(tab->pass1), "");
        gtk_entry_set_text(GTK_ENTRY(tab->pass2), "");
        FillUsers(tab);
        MessageShow(tab->message, MESSAGE_SUCCESS, text);
    }
    g_free(text);
    g_free(folder);
    g_free(user);
    g_string_free(error, TRUE);
}

/**
 * \brief  Called when Remove is pressed: removes the user in the
 *         Username box, after asking.
 * \param[in] button  The button (unused)
 * \param[in] data    The tab
 */
static void OnRemove(GtkButton *button, gpointer data)
{
    SetupTab *tab      = data;
    char     *user     = EntryText(tab->login);
    char     *folder   = EntryText(tab->folder);
    char     *question = g_strdup_printf("Remove %s? They will no longer be "
                                         "able to log in to the web site, "
                                         "and are logged out now.", user);
    GString  *error    = g_string_new(NULL);
    char     *text     = NULL;

    (void)button;
    if(*user == '\0')
        MessageShow(tab->message, MESSAGE_ERROR, "Choose a user to remove: "
                    "press Show users to list them.");
    else if(!AskYesNo(tab->message, question))
        MessageShow(tab->message, MESSAGE_PLAIN, "Nobody was removed.");
    else if(!WebRemoveUser(folder, user, error))
        MessageShow(tab->message, MESSAGE_ERROR, error->str);
    else
    {
        text = g_strdup_printf("Removed %s.", user);
        gtk_entry_set_text(GTK_ENTRY(tab->login), "");
        FillUsers(tab);
        MessageShow(tab->message, MESSAGE_SUCCESS, text);
    }
    g_free(text);
    g_free(question);
    g_free(folder);
    g_free(user);
    g_string_free(error, TRUE);
}

/**
 * \brief  Makes the list of users.
 * \param[in] tab  The tab
 * \return  The list, in a scrolled window
 */
static GtkWidget *BuildUserList(SetupTab *tab)
{
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);

    tab->users = gtk_list_store_new(1, G_TYPE_STRING);
    tab->view  = gtk_tree_view_new_with_model(GTK_TREE_MODEL(tab->users));
    gtk_tree_view_insert_column_with_attributes(GTK_TREE_VIEW(tab->view),
        -1, "Users", gtk_cell_renderer_text_new(), "text", 0, NULL);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(tab->view)),
                     "changed", G_CALLBACK(OnUserChosen), tab);

    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll),
                                        GTK_SHADOW_IN);
    gtk_widget_set_size_request(scroll, 200, 150);
    gtk_container_add(GTK_CONTAINER(scroll), tab->view);
    return(scroll);
}

/**
 * \brief  Makes the section for the users who can log in to the web
 *         site.
 * \param[in] tab  The tab
 * \return  The section
 */
static GtkWidget *BuildUsersSection(SetupTab *tab)
{
    GtkWidget *grid   = gtk_grid_new();
    GtkWidget *form   = gtk_grid_new();
    GtkWidget *show   = gtk_button_new_with_mnemonic("Sho_w users");
    GtkWidget *set    = gtk_button_new_with_mnemonic(
                            "_Add or change password");
    GtkWidget *remove = gtk_button_new_with_mnemonic("Re_move");
    char      *after  = g_strdup_printf("at least %d characters",
                                        WEB_MIN_PASSWORD);

    tab->login = MakeEntry(20, FALSE);
    tab->pass1 = MakeEntry(20, TRUE);
    tab->pass2 = MakeEntry(20, TRUE);
    gtk_grid_set_row_spacing(GTK_GRID(form), 6);
    gtk_grid_set_column_spacing(GTK_GRID(form), 12);
    ConfigTabRow(form, 0, "User_name", tab->login,
                 "letters, digits, . _ @ -");
    ConfigTabRow(form, 1, "Pass_word", tab->pass1, after);
    ConfigTabRow(form, 2, "A_gain", tab->pass2, NULL);
    AddButtons(form, 3, set, remove);
    g_signal_connect(show, "clicked", G_CALLBACK(OnShowUsers), tab);
    g_signal_connect(set, "clicked", G_CALLBACK(OnSetPassword), tab);
    g_signal_connect(remove, "clicked", G_CALLBACK(OnRemove), tab);

    gtk_grid_attach(GTK_GRID(grid), BuildUserList(tab), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), show, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), form, 1, 0, 1, 2);
    g_free(after);
    return(ConfigTabSection("Users who can log in to the web site (changed "
                            "straight away)", grid));
}

/**
 * \brief  Shows the saved settings in the boxes, e.g. after Revert.
 * \param[in] tab  The tab
 */
static void ShowValues(SetupTab *tab)
{
    static const char *keys[] = { "name", "host", "user", "password" };
    GtkWidget *boxes[] = { tab->name, tab->host, tab->user, tab->password };
    char      *folder  = ConfigText(tab->config, "web", "folder");
    guint      i;

    for(i = 0; i < G_N_ELEMENTS(keys); i++)
    {
        char *value = ConfigText(tab->config, "database", keys[i]);
        gtk_entry_set_text(GTK_ENTRY(boxes[i]), value ? value : "");
        g_free(value);
    }
    gtk_entry_set_text(GTK_ENTRY(tab->folder), folder ? folder : "");
    g_free(folder);
    ShowWebSettings(tab);
}

/**
 * \brief  Restarts winemanager, with the command line it was started
 *         with, so that it connects to the database now saved. Only
 *         returns if it cannot.
 * \param[in] tab  The tab
 */
static void Restart(SetupTab *tab)
{
    if(gArgv != NULL)
        execv("/proc/self/exe", gArgv);
    MessageShow(tab->message, MESSAGE_ERROR, "Saved, but winemanager could "
                "not restart itself: close it and start it again.");
}

/**
 * \brief  Checks the web site's settings in the boxes and writes them
 *         to .htconfig.pl in the web folder (with sudo) if they have
 *         changed. Nothing is written if the folder is blank.
 * \param[in]  tab      The tab
 * \param[out] changed  TRUE if .htconfig.pl was written
 * \param[out] error    Set to what is wrong
 * \return  TRUE if they are right and were written (or need not be)
 */
static gboolean SaveWeb(SetupTab *tab, gboolean *changed, GString *error)
{
    char       *folder = EntryText(tab->folder);
    WebSettings web    = { EntryText(tab->name), EntryText(tab->host),
                           NULL, NULL };
    gboolean    ok     = TRUE;

    *changed = FALSE;
    if(*folder != '\0')
        ok = WebCheckName(web.dbname, "Database name", error) &&
             ((*web.dbhost == '\0') ||
              WebCheckName(web.dbhost, "Host", error)) &&
             WebCheckAddresses(gtk_entry_get_text(GTK_ENTRY(tab->networks)),
                               "Networks", TRUE, &web.networks, error) &&
             WebCheckAddresses(gtk_entry_get_text(GTK_ENTRY(tab->blocked)),
                               "Never from", FALSE, &web.blocked, error) &&
             WebSaveSettings(folder, &web, changed, error);
    WebClearSettings(&web);
    g_free(folder);
    return(ok);
}

/**
 * \brief  Copies the database and web folder from their boxes into the
 *         settings and saves the settings file.
 * \param[in]  tab    The tab
 * \param[out] error  Set to the reason if it cannot be saved
 * \return  TRUE if it was saved
 */
static gboolean SaveSettings(SetupTab *tab, GString *error)
{
    static const char *keys[] = { "name", "host", "user" };
    GtkWidget *boxes[] = { tab->name, tab->host, tab->user };
    char      *folder  = EntryText(tab->folder);
    guint      i;

    for(i = 0; i < G_N_ELEMENTS(keys); i++)
    {
        char *value = EntryText(boxes[i]);
        ConfigSetText(tab->config, "database", keys[i], value);
        g_free(value);
    }
    ConfigSetText(tab->config, "database", "password",
                  gtk_entry_get_text(GTK_ENTRY(tab->password)));
    ConfigSetText(tab->config, "web", "folder", folder);
    g_free(folder);
    return(ConfigSave(tab->config, error));
}

/**
 * \brief  Called when Save is pressed: writes the web site's settings
 *         and winemanager's, then offers to restart winemanager if it
 *         should use a different database (or has none yet).
 * \param[in] button  The Save button (unused)
 * \param[in] data    The tab
 */
static void OnSave(GtkButton *button, gpointer data)
{
    SetupTab *tab      = data;
    GString  *error    = g_string_new(NULL);
    gboolean  written  = FALSE;
    char     *conninfo = NULL;
    gboolean  restart  = FALSE;

    (void)button;
    if(!SaveWeb(tab, &written, error) || !SaveSettings(tab, error))
    {
        MessageShow(tab->message, MESSAGE_ERROR, error->str);
        g_string_free(error, TRUE);
        return;
    }

    conninfo = ConfigConnInfo(tab->config);
    restart  = (gOverride == NULL) &&
               ((tab->conn == NULL) || strcmp(conninfo, tab->inUse));
    if(restart && AskYesNo(tab->message, "Saved. Restart winemanager now "
                           "to use the database?"))
        Restart(tab);
    else
        MessageShow(tab->message, MESSAGE_SUCCESS, written
                    ? "Saved, and the web site's settings changed."
                    : "Saved.");
    g_free(conninfo);
    g_string_free(error, TRUE);
}

/**
 * \brief  Called when Revert is pressed: puts back the saved settings.
 * \param[in] button  The Revert button (unused)
 * \param[in] data    The tab
 */
static void OnRevert(GtkButton *button, gpointer data)
{
    SetupTab *tab = data;

    (void)button;
    MessageShow(tab->message, MESSAGE_PLAIN, "Changes undone.");
    ShowValues(tab);
}

/**
 * \brief  Makes the Exit button, the message line, and the Revert and
 *         Save buttons.
 * \param[in] tab  The tab
 * \return  A box holding them
 */
static GtkWidget *BuildButtonRow(SetupTab *tab)
{
    GtkWidget *box    = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *revert = gtk_button_new_with_mnemonic("_Revert");
    GtkWidget *save   = gtk_button_new_with_mnemonic("_Save");

    tab->message = MessageNew();
    gtk_label_set_line_wrap(GTK_LABEL(tab->message), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(save),
                                GTK_STYLE_CLASS_SUGGESTED_ACTION);
    g_signal_connect(save, "clicked", G_CALLBACK(OnSave), tab);
    g_signal_connect(revert, "clicked", G_CALLBACK(OnRevert), tab);

    gtk_box_pack_start(GTK_BOX(box), ExitButtonNew(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), tab->message, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(box), save, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(box), revert, FALSE, FALSE, 0);
    return(box);
}

/**
 * \brief  Makes the note at the top of the tab when winemanager cannot
 *         use the database yet: a welcome, the first time, saying what
 *         to do; otherwise a warning, with the database's own message
 *         under it.
 * \return  The note
 */
static GtkWidget *BuildBanner(void)
{
    GtkWidget  *bar     = gtk_info_bar_new();
    GtkWidget  *box     = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget  *title   = gtk_label_new(NULL);
    char       *detail  = g_strdup_printf("(%s)", gProblem);
    GtkWidget  *details = MakeNote(detail);
    const char *heading = gWelcome ? "Welcome to Wine Tracker"
                                   : "winemanager cannot use its database";
    const char *text    = gWelcome
        ? "First, winemanager needs a database. For a new installation "
          "press Create database: it makes the database on this "
          "computer, and its tables. To use one that is already on "
          "another computer, put that computer's name in Host and press "
          "Test connection. Then press Save, and winemanager restarts "
          "with all its tabs."
        : "Check the database below and press Test connection (if "
          "PostgreSQL has stopped, start it), then Save. If the database "
          "is there but has no tables, press Create database.";
    char       *markup  = g_markup_printf_escaped("<b>%s</b>", heading);

    gtk_info_bar_set_message_type(GTK_INFO_BAR(bar), gWelcome
                                  ? GTK_MESSAGE_INFO : GTK_MESSAGE_WARNING);
    gtk_label_set_markup(GTK_LABEL(title), markup);
    gtk_label_set_xalign(GTK_LABEL(title), 0.0);
    gtk_box_pack_start(GTK_BOX(box), title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), MakeNote(text), FALSE, FALSE, 0);
    if(!gWelcome)
        gtk_box_pack_start(GTK_BOX(box), details, FALSE, FALSE, 0);
    else
        gtk_widget_destroy(details);
    gtk_container_add(GTK_CONTAINER(gtk_info_bar_get_content_area(
                          GTK_INFO_BAR(bar))), box);
    g_free(markup);
    g_free(detail);
    return(bar);
}

/**
 * \brief  Finds the most height the tab's boxes may ask for, so that
 *         the window opens tall enough to show them all but still fits
 *         on the screen (with room for the note, the buttons and the
 *         window's title bar).
 * \return  The height in pixels
 */
static int MaxBoxesHeight(void)
{
    GdkDisplay  *display = gdk_display_get_default();
    GdkMonitor  *monitor = display ? gdk_display_get_primary_monitor(display)
                                   : NULL;
    GdkRectangle area    = { 0, 0, 0, 900 };

    if((monitor == NULL) && (display != NULL))
        monitor = gdk_display_get_monitor(display, 0);
    if(monitor != NULL)
        gdk_monitor_get_workarea(monitor, &area);
    if(area.height <= 0)                 /* screen size not known */
        area.height = 900;
    return(MAX(area.height - 280, 300));
}

/**
 * \brief  Builds the Setup tab.
 * \param[in] conn    Database connection, or NULL if winemanager cannot
 *                    use the database yet
 * \param[in] config  The settings, changed in place when saved
 * \return  A widget holding the whole tab
 */
GtkWidget *SetupTabNew(PGconn *conn, Config *config)
{
    SetupTab  *tab    = g_new0(SetupTab, 1);
    GtkWidget *box    = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *inner  = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);

    tab->conn   = conn;
    tab->config = config;
    tab->inUse  = ConfigConnInfo(config);
    g_object_set_data_full(G_OBJECT(box), "setuptab", tab, SetupTabFree);

    gtk_box_pack_start(GTK_BOX(inner), BuildDatabaseSection(tab),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), BuildWebSection(tab), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), BuildUsersSection(tab),
                       FALSE, FALSE, 0);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), inner);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_scrolled_window_set_propagate_natural_height(
        GTK_SCROLLED_WINDOW(scroll), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll),
                                               MaxBoxesHeight());

    gtk_container_set_border_width(GTK_CONTAINER(box), 18);
    if(gProblem != NULL)
        gtk_box_pack_start(GTK_BOX(box), BuildBanner(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), BuildButtonRow(tab), FALSE, FALSE, 0);

    SudoSetAsk(AskPassword, tab);
    ShowValues(tab);
    return(box);
}
