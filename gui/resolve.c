/**
 * \file   resolve.c
 * \brief  The Resolve tab: take bottles recorded as drunk off the
 *         collection.
 *
 * Each wine at home in the drunk table has a row: what it is, its
 * year and region, its bottles in
 * the collection and drunk, a box for how many to resolve (starting at
 * the number drunk), and Resolve and Delete buttons. Resolve all
 * resolves every row as one transaction. See drunk.c for what
 * resolving does to the tables.
 */

#include "resolve.h"
#include "drunk.h"
#include "message.h"

/** Column headings, in order. */
static const char *gHeadings[] =
{
    "Wine", "Year", "Region", "In collection", "Drunk", "To resolve"
};

/** The tab (described below). */
typedef struct Resolve Resolve;

/** One row of the list. */
typedef struct
{
    Resolve *tab;      /**< The tab it belongs to                 */
    int      key;      /**< collectionid                          */
    char    *wine;     /**< Description with year, for messages   */
    GtkWidget *spin;   /**< Bottles to resolve                    */
} ResolveRow;

/** Everything the tab needs to remember. */
struct Resolve
{
    PGconn       *conn;  /**< Database connection                   */
    const Config *config;/**< Settings (the "at home" status)       */
    GtkWidget *grid;     /**< The rows                              */
    GtkWidget *all;      /**< The Resolve all button                */
    GtkWidget *message;  /**< Message line                          */
    GPtrArray *rows;     /**< ResolveRows                           */
};

/**
 * \brief  Frees a ResolveRow.
 * \param[in] data  The row
 */
static void ResolveRowFree(gpointer data)
{
    ResolveRow *row = data;

    g_free(row->wine);
    g_free(row);
}

/**
 * \brief  Frees the tab's data when its widgets are destroyed.
 * \param[in] data  The Resolve
 */
static void ResolveFree(gpointer data)
{
    Resolve *tab = data;

    g_ptr_array_unref(tab->rows);
    g_free(tab);
}

/**
 * \brief  Asks the user to confirm something.
 * \param[in] widget  Any widget in the window, to place the question
 * \param[in] text    The question
 * \param[in] button  Text of the button that goes ahead
 * \return  TRUE if the user chose to go ahead
 */
static gboolean Confirm(GtkWidget *widget, const char *text,
                        const char *button)
{
    GtkWidget *top    = gtk_widget_get_toplevel(widget);
    GtkWidget *dialog = gtk_message_dialog_new(
                            GTK_IS_WINDOW(top) ? GTK_WINDOW(top) : NULL,
                            GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
                            GTK_BUTTONS_NONE, "%s", text);
    int        answer;

    gtk_dialog_add_buttons(GTK_DIALOG(dialog), "_Cancel",
                           GTK_RESPONSE_CANCEL, button, GTK_RESPONSE_OK,
                           NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_OK);
    answer = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    return(answer == GTK_RESPONSE_OK);
}

/**
 * \brief  Makes a label for a cell of the list.
 * \param[in] text    The text
 * \param[in] number  TRUE to right-align it
 * \return  The label
 */
static GtkWidget *Cell(const char *text, gboolean number)
{
    GtkWidget *label = gtk_label_new(text);

    gtk_label_set_xalign(GTK_LABEL(label), number ? 1.0 : 0.0);
    gtk_label_set_ellipsize(GTK_LABEL(label), number ? PANGO_ELLIPSIZE_NONE
                                                    : PANGO_ELLIPSIZE_END);
    return(label);
}

static gboolean FillGrid(Resolve *tab);

/**
 * \brief  Called when a row's Resolve button is pressed: resolves the
 *         number of bottles in its box.
 * \param[in] button  The button (unused)
 * \param[in] data    The ResolveRow
 */
static void OnResolve(GtkButton *button, gpointer data)
{
    ResolveRow *row   = data;
    Resolve    *tab   = row->tab;
    GString    *error = g_string_new(NULL);
    int         key   = row->key;
    int         count = gtk_spin_button_get_value_as_int(
                                            GTK_SPIN_BUTTON(row->spin));
    char       *wine  = g_strdup(row->wine);

    (void)button;
    if(DrunkResolve(tab->conn, 1, &key, &count, error))
    {
        char *text = g_strdup_printf("Resolved %d bottle%s of %s.", count,
                                     (count == 1) ? "" : "s", wine);

        FillGrid(tab);                    /* row is freed here */
        MessageShow(tab->message, MESSAGE_SUCCESS, text);
        g_free(text);
    }
    else
    {
        MessageShow(tab->message, MESSAGE_ERROR, error->str);
    }
    g_free(wine);
    g_string_free(error, TRUE);
}

/**
 * \brief  Called when a row's Delete button is pressed: after asking,
 *         removes the wine from the drunk table without changing the
 *         collection.
 * \param[in] button  The button
 * \param[in] data    The ResolveRow
 */
static void OnDelete(GtkButton *button, gpointer data)
{
    ResolveRow *row   = data;
    Resolve    *tab   = row->tab;
    GString    *error = g_string_new(NULL);
    char       *wine  = g_strdup(row->wine);
    char       *ask   = g_strdup_printf("Delete the drunk bottles of %s "
                                        "without taking them off the "
                                        "collection?", wine);

    if(Confirm(GTK_WIDGET(button), ask, "_Delete"))
    {
        if(DrunkDelete(tab->conn, row->key, error))
        {
            char *text = g_strdup_printf("Deleted the drunk bottles of "
                                         "%s.", wine);
            FillGrid(tab);                /* row is freed here */
            MessageShow(tab->message, MESSAGE_SUCCESS, text);
            g_free(text);
        }
        else
        {
            MessageShow(tab->message, MESSAGE_ERROR, error->str);
        }
    }
    g_free(ask);
    g_free(wine);
    g_string_free(error, TRUE);
}

/**
 * \brief  Adds the row for one wine to the list.
 * \param[in] tab   The tab
 * \param[in] item  The wine
 * \param[in] y     Grid row to use
 */
static void AddItemRow(Resolve *tab, const DrunkItem *item, int y)
{
    ResolveRow *row     = g_new0(ResolveRow, 1);
    GtkWidget  *name    = Cell(item->wine, FALSE);
    GtkWidget  *resolve = gtk_button_new_with_label("Resolve");
    GtkWidget  *delete  = gtk_button_new_with_label("Delete");
    char        bottles[16], drunk[16];

    row->tab  = tab;
    row->key  = item->key;
    row->wine = g_strdup_printf("%s%s%s", item->wine,
                                *item->wine ? ", " : "", item->vintage);
    g_ptr_array_add(tab->rows, row);

    /* Up to every bottle in the collection; starts at the number drunk */
    row->spin = gtk_spin_button_new_with_range(0, MAX(item->bottles, 0), 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(row->spin),
                              MIN(item->drunk, item->bottles));
    gtk_widget_set_sensitive(resolve, item->bottles > 0);

    g_snprintf(bottles, sizeof(bottles), "%d", item->bottles);
    g_snprintf(drunk, sizeof(drunk), "%d", item->drunk);
    gtk_widget_set_hexpand(name, TRUE);
    gtk_grid_attach(GTK_GRID(tab->grid), name, 0, y, 1, 1);
    gtk_grid_attach(GTK_GRID(tab->grid), Cell(item->vintage, FALSE),
                    1, y, 1, 1);
    gtk_grid_attach(GTK_GRID(tab->grid), Cell(item->region, FALSE),
                    2, y, 1, 1);
    gtk_grid_attach(GTK_GRID(tab->grid), Cell(bottles, TRUE), 3, y, 1, 1);
    gtk_grid_attach(GTK_GRID(tab->grid), Cell(drunk, TRUE), 4, y, 1, 1);
    gtk_grid_attach(GTK_GRID(tab->grid), row->spin, 5, y, 1, 1);
    gtk_grid_attach(GTK_GRID(tab->grid), resolve, 6, y, 1, 1);
    gtk_grid_attach(GTK_GRID(tab->grid), delete, 7, y, 1, 1);

    g_signal_connect(resolve, "clicked", G_CALLBACK(OnResolve), row);
    g_signal_connect(delete, "clicked", G_CALLBACK(OnDelete), row);
}

/**
 * \brief  Adds the column headings to the list.
 * \param[in] tab  The tab
 */
static void AddHeadings(Resolve *tab)
{
    guint i;

    for(i = 0; i < G_N_ELEMENTS(gHeadings); i++)
    {
        char      *markup = g_markup_printf_escaped("<b>%s</b>",
                                                    gHeadings[i]);
        GtkWidget *label  = Cell(NULL, i >= 3);

        gtk_label_set_markup(GTK_LABEL(label), markup);
        gtk_grid_attach(GTK_GRID(tab->grid), label, (int)i, 0, 1, 1);
        g_free(markup);
    }
}

/**
 * \brief  Reads the drunk table and rebuilds the list.
 * \param[in] tab  The tab
 * \return  TRUE if it was read; if not, the reason is shown
 */
static gboolean FillGrid(Resolve *tab)
{
    GString   *error = g_string_new(NULL);
    GPtrArray *items = DrunkList(tab->conn, tab->config->homeStatus,
                                 error);
    GList     *old   = gtk_container_get_children(GTK_CONTAINER(tab->grid));
    GList     *l;
    guint      i;

    for(l = old; l != NULL; l = l->next)
        gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);
    g_ptr_array_set_size(tab->rows, 0);

    if(items == NULL)
        MessageShow(tab->message, MESSAGE_ERROR, error->str);
    else if(items->len == 0)
        gtk_grid_attach(GTK_GRID(tab->grid), Cell("Nothing to resolve: no "
                        "bottles at home are recorded as drunk.", FALSE),
                        0, 0, 1, 1);
    else
    {
        AddHeadings(tab);
        for(i = 0; i < items->len; i++)
            AddItemRow(tab, g_ptr_array_index(items, i), (int)i + 1);
    }

    gtk_widget_set_sensitive(tab->all, tab->rows->len > 0);
    gtk_widget_show_all(tab->grid);
    if(items != NULL)
        g_ptr_array_unref(items);
    g_string_free(error, TRUE);
    return(items != NULL);
}

/**
 * \brief  Describes a number of bottles and wines, e.g. "3 bottles of
 *         2 wines".
 * \param[in] bottles  Number of bottles
 * \param[in] wines    Number of wines
 * \return  The text; free it with g_free()
 */
static char *CountText(int bottles, int wines)
{
    return(g_strdup_printf("%d bottle%s of %d wine%s", bottles,
                           (bottles == 1) ? "" : "s", wines,
                           (wines == 1) ? "" : "s"));
}

/**
 * \brief  Called when Resolve all is pressed: after asking, resolves
 *         every row by the number in its box, as one transaction.
 *         Rows set to 0 are left alone.
 * \param[in] button  The button
 * \param[in] data    The tab
 */
static void OnResolveAll(GtkButton *button, gpointer data)
{
    Resolve *tab    = data;
    GString *error  = g_string_new(NULL);
    int     *keys   = g_new0(int, tab->rows->len + 1);
    int     *counts = g_new0(int, tab->rows->len + 1);
    int      n      = 0, total = 0;
    guint    i;
    char    *what   = NULL;
    char    *text   = NULL;

    for(i = 0; i < tab->rows->len; i++)
    {
        ResolveRow *row = g_ptr_array_index(tab->rows, i);

        counts[n] = gtk_spin_button_get_value_as_int(
                                            GTK_SPIN_BUTTON(row->spin));
        keys[n]   = row->key;
        total    += counts[n];
        if(counts[n] > 0)
            n++;
    }

    what = CountText(total, n);
    text = g_strdup_printf("Resolve %s?", what);
    if(n == 0)
    {
        MessageShow(tab->message, MESSAGE_PLAIN, "Every row is set to 0, "
                    "so there is nothing to resolve.");
    }
    else if(Confirm(GTK_WIDGET(button), text, "_Resolve all"))
    {
        if(DrunkResolve(tab->conn, n, keys, counts, error))
        {
            FillGrid(tab);
            g_string_printf(error, "Resolved %s.", what);
            MessageShow(tab->message, MESSAGE_SUCCESS, error->str);
        }
        else
        {
            MessageShow(tab->message, MESSAGE_ERROR, error->str);
        }
    }
    g_free(text);
    g_free(what);
    g_free(keys);
    g_free(counts);
    g_string_free(error, TRUE);
}

/**
 * \brief  Reloads the list whenever the tab is shown, so bottles
 *         removed on the web pages meanwhile appear.
 * \param[in] widget  The tab (unused)
 * \param[in] data    The tab's data
 */
static void OnShown(GtkWidget *widget, gpointer data)
{
    (void)widget;
    FillGrid(data);
}

/**
 * \brief  Builds the Resolve tab.
 * \param[in] conn    Database connection
 * \param[in] config  Settings (the "at home" status name)
 * \return  A widget holding the whole tab
 */
GtkWidget *ResolveNew(PGconn *conn, const Config *config)
{
    Resolve   *tab    = g_new0(Resolve, 1);
    GtkWidget *box    = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *intro  = gtk_label_new("Bottles removed on the web pages "
                                      "are recorded as drunk. Only wine "
                                      "at home is listed, as only that "
                                      "can be drunk. Resolve takes them "
                                      "off the collection; Delete "
                                      "forgets them.");

    tab->conn   = conn;
    tab->config = config;
    tab->rows = g_ptr_array_new_with_free_func(ResolveRowFree);
    g_object_set_data_full(G_OBJECT(box), "resolve", tab, ResolveFree);

    tab->grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(tab->grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(tab->grid), 12);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), tab->grid);
    gtk_widget_set_vexpand(scroll, TRUE);

    tab->message = MessageNew();
    tab->all     = gtk_button_new_with_mnemonic("Resolve _all");
    gtk_style_context_add_class(gtk_widget_get_style_context(tab->all),
                                GTK_STYLE_CLASS_SUGGESTED_ACTION);
    g_signal_connect(tab->all, "clicked", G_CALLBACK(OnResolveAll), tab);
    gtk_box_pack_start(GTK_BOX(bottom), ExitButtonNew(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bottom), tab->message, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(bottom), tab->all, FALSE, FALSE, 0);

    gtk_label_set_xalign(GTK_LABEL(intro), 0.0);
    gtk_label_set_line_wrap(GTK_LABEL(intro), TRUE);
    gtk_container_set_border_width(GTK_CONTAINER(box), 18);
    gtk_box_pack_start(GTK_BOX(box), intro, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), bottom, FALSE, FALSE, 0);
    g_signal_connect(box, "map", G_CALLBACK(OnShown), tab);
    return(box);
}
