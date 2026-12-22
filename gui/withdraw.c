/**
 * \file   withdraw.c
 * \brief  The Withdraw Wine tab: find a wine held in bond or elsewhere
 *         and move it home.
 *
 * The list shows every wine with bottles left that is not at home.
 * Each wine's type is shown with its colour from the web pages' charts
 * (typecolour.c), and clicking a column's heading sorts by it (again to
 * reverse it). Typing in the search box narrows it to wines containing
 * every word typed. Choosing a wine shows what its price will be at
 * home; Move moves the number of bottles chosen (see move.c).
 */

#include <string.h>
#include "withdraw.h"
#include "move.h"
#include "message.h"
#include "typecolour.h"

/** Columns of the list's model. */
enum
{
    COL_INDEX,     /**< Index of the StockItem in Withdraw.items    */
    COL_STATUS,    /**< Where it is held                            */
    COL_LOCATION,  /**< Location where it is held                   */
    COL_REGION,    /**< Region                                      */
    COL_WINE,      /**< Wine name                                   */
    COL_TYPE,      /**< Type, e.g. Red                              */
    COL_SWATCH,    /**< The type's colour (GdkPixbuf)               */
    COL_VINTAGE,   /**< Vintage, as text                            */
    COL_YEAR,      /**< Vintage for sorting: NV first, [2010] as
                        2010                                        */
    COL_SIZE,      /**< Bottle size                                 */
    COL_BOTTLES,   /**< Bottles left                                */
    COL_PRICE,     /**< Price per bottle, as text                   */
    COL_COST,      /**< Price per bottle, for sorting               */
    COL_SEARCH,    /**< All the text, case-folded, for searching    */
    N_COLS
};

/**
 * \brief  Gives the type of each column of the list's model.
 * \param[out] types  The types, in enum order
 */
static void ModelTypes(GType types[N_COLS])
{
    int i;

    for(i = 0; i < N_COLS; i++)
        types[i] = G_TYPE_STRING;
    types[COL_INDEX]   = G_TYPE_INT;
    types[COL_SWATCH]  = GDK_TYPE_PIXBUF;
    types[COL_YEAR]    = G_TYPE_INT;
    types[COL_BOTTLES] = G_TYPE_INT;
    types[COL_COST]    = G_TYPE_DOUBLE;
}

/** A column shown in the list. */
typedef struct
{
    const char *title;   /**< Column heading                        */
    int         column;  /**< Model column it shows                 */
    int         sort;    /**< Model column it is sorted by          */
    int         swatch;  /**< Model column of a colour shown before
                              it, or -1                             */
    gboolean    number;  /**< TRUE to right-align it                */
    int         chars;   /**< Width in characters, longer text being
                              cut short with "...", or 0 to fit it  */
} ListColumn;

/** The columns shown, in order. Clicking a heading sorts by it. */
static const ListColumn gColumns[] =
{
    { "Held",     COL_STATUS,   COL_STATUS,   -1,         FALSE, 0  },
    { "Region",   COL_REGION,   COL_REGION,   -1,         FALSE, 0  },
    { "Wine",     COL_WINE,     COL_WINE,     -1,         FALSE, 24 },
    { "Type",     COL_TYPE,     COL_TYPE,     COL_SWATCH, FALSE, 0  },
    { "Vintage",  COL_VINTAGE,  COL_YEAR,     -1,         FALSE, 0  },
    { "Size",     COL_SIZE,     COL_SIZE,     -1,         FALSE, 0  },
    { "Bottles",  COL_BOTTLES,  COL_BOTTLES,  -1,         TRUE,  0  },
    { "Price",    COL_PRICE,    COL_COST,     -1,         TRUE,  0  },
    { "Location", COL_LOCATION, COL_LOCATION, -1,         FALSE, 0  },
};

/** Everything the tab needs to remember. */
typedef struct
{
    PGconn       *conn;     /**< Database connection                  */
    const Config *config;   /**< Settings (rates, status names)       */
    GPtrArray    *items;    /**< StockItems listed                    */
    GtkListStore *store;    /**< The wines                            */
    GtkTreeModel *filter;   /**< The wines matching the search        */
    GtkTreeModel *sorted;   /**< Those, sorted as the user chooses    */
    GHashTable   *swatches; /**< Colour of each type (GdkPixbuf)      */
    GtkWidget    *view;     /**< The list                             */
    GtkWidget    *search;   /**< Search box                           */
    GtkWidget    *spin;     /**< Number of bottles to move            */
    GtkWidget    *preview;  /**< What the price will be               */
    GtkWidget    *message;  /**< Message line                         */
    GtkWidget    *move;     /**< The Move button                      */
} Withdraw;

/**
 * \brief  Frees the tab's data when its widgets are destroyed.
 * \param[in] data  The Withdraw
 */
static void WithdrawFree(gpointer data)
{
    Withdraw *w = data;

    if(w->items != NULL)
        g_ptr_array_unref(w->items);
    g_object_unref(w->sorted);
    g_object_unref(w->filter);
    g_object_unref(w->store);
    g_hash_table_unref(w->swatches);
    g_free(w);
}

/**
 * \brief  Describes a wine for messages, e.g. "Sipp, Pinot Noir, 2014".
 * \param[in] item  The wine
 * \return  The description; free it with g_free()
 */
static char *DescribeItem(const StockItem *item)
{
    const char *parts[] = { item->producer, item->wine, item->vintage };
    GString    *text    = g_string_new(NULL);
    guint       i;

    for(i = 0; i < G_N_ELEMENTS(parts); i++)
    {
        if(*parts[i] != '\0')
            g_string_append_printf(text, "%s%s", text->len ? ", " : "",
                                   parts[i]);
    }
    return(g_string_free(text, FALSE));
}

/**
 * \brief  Finds the wine chosen in the list.
 * \param[in] w  The tab
 * \return  The wine, or NULL if none is chosen
 */
static StockItem *SelectedItem(Withdraw *w)
{
    GtkTreeSelection *selection;
    GtkTreeModel     *model = NULL;
    GtkTreeIter       iter;
    int               index = -1;

    selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(w->view));
    if((w->items == NULL) ||
       !gtk_tree_selection_get_selected(selection, &model, &iter))
        return(NULL);

    gtk_tree_model_get(model, &iter, COL_INDEX, &index, -1);
    if((index < 0) || ((guint)index >= w->items->len))
        return(NULL);
    return(g_ptr_array_index(w->items, index));
}

/**
 * \brief  Adds one wine to the list's model.
 * \param[in] w      The tab
 * \param[in] item   The wine
 * \param[in] index  Its index in w->items
 */
static void AddToStore(Withdraw *w, const StockItem *item, int index)
{
    GtkTreeIter iter;
    char      *price  = g_strdup_printf("£%.2f", item->price);
    char      *all    = g_strjoin(" ", item->status, item->location,
                                  item->region, item->producer, item->wine,
                                  item->type, item->vintage, item->size,
                                  NULL);
    char      *folded = g_utf8_casefold(all, -1);
    GdkPixbuf *swatch = g_hash_table_lookup(w->swatches, item->type);

    if(swatch == NULL)                  /* one swatch for each type */
    {
        swatch = TypeColourSwatch(w->view, item->type);
        g_hash_table_insert(w->swatches, g_strdup(item->type), swatch);
    }

    gtk_list_store_append(w->store, &iter);
    gtk_list_store_set(w->store, &iter, COL_INDEX, index,
                       COL_STATUS, item->status,
                       COL_LOCATION, item->location,
                       COL_REGION, item->region, COL_WINE, item->wine,
                       COL_TYPE, item->type, COL_SWATCH, swatch,
                       COL_VINTAGE, item->vintage,
                       COL_YEAR, ABS(item->year), COL_SIZE, item->size,
                       COL_BOTTLES, item->bottles, COL_PRICE, price,
                       COL_COST, item->price, COL_SEARCH, folded, -1);
    g_free(folded);
    g_free(all);
    g_free(price);
}

/**
 * \brief  Reads the wines that are not at home into the list.
 * \param[in] w  The tab
 * \return  TRUE if they were read; if not, the reason is shown
 */
static gboolean FillStore(Withdraw *w)
{
    GString   *error = g_string_new(NULL);
    GPtrArray *items = MoveListStock(w->conn, w->config, error);
    guint      i;

    if(items == NULL)
    {
        MessageShow(w->message, MESSAGE_ERROR, error->str);
        g_string_free(error, TRUE);
        return(FALSE);
    }

    gtk_list_store_clear(w->store);
    if(w->items != NULL)
        g_ptr_array_unref(w->items);
    w->items = items;
    for(i = 0; i < items->len; i++)
        AddToStore(w, g_ptr_array_index(items, i), (int)i);

    g_string_free(error, TRUE);
    return(TRUE);
}

/**
 * \brief  Decides whether a wine matches the search: it must contain
 *         every word typed, ignoring case.
 * \param[in] model  The list's model
 * \param[in] iter   The wine
 * \param[in] data   The tab
 * \return  TRUE to show the wine
 */
static gboolean MatchesSearch(GtkTreeModel *model, GtkTreeIter *iter,
                              gpointer data)
{
    Withdraw *w       = data;
    char     *text    = NULL;
    char     *wanted  = g_utf8_casefold(gtk_entry_get_text(
                                        GTK_ENTRY(w->search)), -1);
    char    **words   = g_strsplit_set(wanted, " \t", -1);
    gboolean  matches = TRUE;
    int       i;

    gtk_tree_model_get(model, iter, COL_SEARCH, &text, -1);
    for(i = 0; matches && (words[i] != NULL); i++)
    {
        if((*words[i] != '\0') &&
           ((text == NULL) || (strstr(text, words[i]) == NULL)))
            matches = FALSE;
    }

    g_strfreev(words);
    g_free(wanted);
    g_free(text);
    return(matches);
}

/**
 * \brief  Says what moving the chosen wine home does to its price.
 * \param[in]  w        The tab
 * \param[in]  item     The wine
 * \param[out] movable  FALSE if the price at home cannot be worked out
 * \return  The text; free it with g_free()
 */
static char *PreviewText(Withdraw *w, const StockItem *item,
                         gboolean *movable)
{
    const Config *c     = w->config;
    GString      *error = g_string_new(NULL);
    double        duty  = 0.0;
    double        price = 0.0;
    char         *text  = NULL;

    *movable = TRUE;
    if(!item->inBond)
        text = g_strdup_printf("Status is %s, so duty has been paid "
                               "already: the price stays £%.2f a bottle.",
                               item->status, item->price);
    else if(ConfigBottleDuty(c, item->size, &duty, error) &&
            ConfigDutyPaidPrice(c, item->size, item->price, &price, error))
        text = g_strdup_printf("In bond at £%.2f a bottle. Moving it home "
                               "adds duty of £%.2f a bottle (%g%% alcohol "
                               "at £%.2f a litre) and %g%% VAT: £%.2f a "
                               "bottle.", item->price, duty, c->abv,
                               c->dutyRate, c->vat, price);
    else
    {
        text     = g_strdup(error->str);
        *movable = FALSE;
    }

    g_string_free(error, TRUE);
    return(text);
}

/**
 * \brief  Shows the details of the chosen wine (or none), and allows
 *         Move only when a wine is chosen and its price at home can be
 *         worked out.
 * \param[in] selection  The list's selection (unused)
 * \param[in] data       The tab
 */
static void OnSelectionChanged(GtkTreeSelection *selection, gpointer data)
{
    Withdraw  *w       = data;
    StockItem *item    = SelectedItem(w);
    char      *text    = NULL;
    gboolean   movable = FALSE;

    (void)selection;
    gtk_widget_set_sensitive(w->spin, item != NULL);
    gtk_widget_set_sensitive(w->move, item != NULL);
    if(item == NULL)
    {
        gtk_label_set_text(GTK_LABEL(w->preview),
                           "Choose a wine from the list.");
        return;
    }

    gtk_spin_button_set_range(GTK_SPIN_BUTTON(w->spin), 1, item->bottles);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(w->spin), item->bottles);
    text = PreviewText(w, item, &movable);
    gtk_label_set_text(GTK_LABEL(w->preview), text);
    gtk_widget_set_sensitive(w->move, movable);
    g_free(text);
}

/**
 * \brief  Narrows the list to the wines matching the search.
 * \param[in] entry  The search box (unused)
 * \param[in] data   The tab
 */
static void OnSearchChanged(GtkSearchEntry *entry, gpointer data)
{
    Withdraw *w = data;

    (void)entry;
    gtk_tree_model_filter_refilter(GTK_TREE_MODEL_FILTER(w->filter));
}

/**
 * \brief  Reloads the list whenever the tab is shown, so wines added on
 *         the other tab appear.
 * \param[in] widget  The tab (unused)
 * \param[in] data    The tab's data
 */
static void OnShown(GtkWidget *widget, gpointer data)
{
    (void)widget;
    FillStore(data);
}

/**
 * \brief  Called when Move is pressed: moves the bottles chosen home
 *         and says so.
 * \param[in] button  The Move button (unused)
 * \param[in] data    The tab
 */
static void OnMove(GtkButton *button, gpointer data)
{
    Withdraw  *w      = data;
    StockItem *item   = SelectedItem(w);
    GString   *error  = g_string_new(NULL);
    int        count  = 0;
    int        newKey = 0;
    double     price  = 0.0;

    (void)button;
    if(item == NULL)
        return;

    count = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(w->spin));
    if(MoveToHome(w->conn, w->config, item->key, count, &price, &newKey,
                  error))
    {
        char *what = DescribeItem(item);
        char *text = g_strdup_printf("Moved %d bottle%s of %s to %s at "
                                     "£%.2f a bottle (wine %d).", count,
                                     (count == 1) ? "" : "s", what,
                                     w->config->homeStatus, price, newKey);

        FillStore(w);                     /* item is freed here */
        MessageShow(w->message, MESSAGE_SUCCESS, text);
        g_free(text);
        g_free(what);
    }
    else
    {
        MessageShow(w->message, MESSAGE_ERROR, error->str);
    }
    g_string_free(error, TRUE);
}

/**
 * \brief  Makes one column of the list: its heading, an optional colour
 *         swatch, and its text. Clicking the heading sorts by it.
 * \param[in] spec  What the column shows
 * \return  The column
 */
static GtkTreeViewColumn *BuildColumn(const ListColumn *spec)
{
    GtkTreeViewColumn *column = gtk_tree_view_column_new();
    GtkCellRenderer   *text   = gtk_cell_renderer_text_new();

    gtk_tree_view_column_set_title(column, spec->title);
    if(spec->swatch >= 0)
    {
        GtkCellRenderer *swatch = gtk_cell_renderer_pixbuf_new();

        gtk_tree_view_column_pack_start(column, swatch, FALSE);
        gtk_tree_view_column_add_attribute(column, swatch, "pixbuf",
                                           spec->swatch);
    }
    if(spec->number)
        g_object_set(text, "xalign", 1.0, NULL);
    if(spec->chars > 0)
    {
        g_object_set(text, "ellipsize", PANGO_ELLIPSIZE_END,
                     "width-chars", spec->chars, NULL);
        gtk_tree_view_column_set_expand(column, TRUE);
    }
    gtk_tree_view_column_pack_start(column, text, TRUE);
    gtk_tree_view_column_add_attribute(column, text, "text", spec->column);

    gtk_tree_view_column_set_sort_column_id(column, spec->sort);
    gtk_tree_view_column_set_resizable(column, TRUE);
    return(column);
}

/**
 * \brief  Makes the list of wines, in a scrolled window.
 * \param[in] w  The tab
 * \return  The scrolled window
 */
static GtkWidget *BuildList(Withdraw *w)
{
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    guint      i;

    w->view = gtk_tree_view_new_with_model(w->sorted);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(w->view), FALSE);
    gtk_tree_view_set_tooltip_column(GTK_TREE_VIEW(w->view), COL_WINE);
    for(i = 0; i < G_N_ELEMENTS(gColumns); i++)
        gtk_tree_view_append_column(GTK_TREE_VIEW(w->view),
                                    BuildColumn(&gColumns[i]));
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(w->view)),
                     "changed", G_CALLBACK(OnSelectionChanged), w);

    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll),
                                        GTK_SHADOW_IN);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll),
                                               300);
    gtk_container_add(GTK_CONTAINER(scroll), w->view);
    gtk_widget_set_vexpand(scroll, TRUE);
    return(scroll);
}

/**
 * \brief  Makes the row below the list: how many bottles to move, the
 *         price preview, the Exit button, the message line and the Move
 *         button.
 * \param[in] w  The tab
 * \return  A box holding them
 */
static GtkWidget *BuildDetails(Withdraw *w)
{
    GtkWidget *box   = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *row   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *label = gtk_label_new_with_mnemonic("_Bottles to move");

    w->spin = gtk_spin_button_new_with_range(1, 1, 1);
    gtk_label_set_mnemonic_widget(GTK_LABEL(label), w->spin);
    w->preview = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(w->preview), 0.0);
    gtk_label_set_line_wrap(GTK_LABEL(w->preview), TRUE);
    gtk_box_pack_start(GTK_BOX(row), label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), w->spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), w->preview, TRUE, TRUE, 0);

    w->message = MessageNew();
    w->move = gtk_button_new_with_mnemonic("_Move home");
    gtk_style_context_add_class(gtk_widget_get_style_context(w->move),
                                GTK_STYLE_CLASS_SUGGESTED_ACTION);
    g_signal_connect(w->move, "clicked", G_CALLBACK(OnMove), w);

    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(GTK_BOX(row), ExitButtonNew(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), w->message, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(row), w->move, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    return(box);
}

/**
 * \brief  Builds the Withdraw Wine tab.
 * \param[in] conn    Database connection
 * \param[in] config  Settings (rates and status names)
 * \return  A widget holding the whole tab
 */
GtkWidget *WithdrawNew(PGconn *conn, const Config *config)
{
    Withdraw  *w    = g_new0(Withdraw, 1);
    GtkWidget *box  = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    char      *hint = g_strdup_printf("Find a wine that is not %s, choose "
                                      "it, and move it home.",
                                      config->homeStatus);
    GtkWidget *intro = gtk_label_new(hint);
    GType      types[N_COLS];

    w->conn   = conn;
    w->config = config;
    ModelTypes(types);
    w->store  = gtk_list_store_newv(N_COLS, types);
    w->filter = gtk_tree_model_filter_new(GTK_TREE_MODEL(w->store), NULL);
    gtk_tree_model_filter_set_visible_func(GTK_TREE_MODEL_FILTER(w->filter),
                                           MatchesSearch, w, NULL);
    w->sorted = gtk_tree_model_sort_new_with_model(w->filter);
    w->swatches = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
                                        g_object_unref);
    g_object_set_data_full(G_OBJECT(box), "withdraw", w, WithdrawFree);

    w->search = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(w->search), "Search by "
                                   "wine, location, region, vintage, "
                                   "producer ...");
    g_signal_connect(w->search, "search-changed",
                     G_CALLBACK(OnSearchChanged), w);
    gtk_label_set_xalign(GTK_LABEL(intro), 0.0);
    g_free(hint);

    gtk_container_set_border_width(GTK_CONTAINER(box), 18);
    gtk_box_pack_start(GTK_BOX(box), intro, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), w->search, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), BuildList(w), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), BuildDetails(w), FALSE, FALSE, 0);
    g_signal_connect(box, "map", G_CALLBACK(OnShown), w);

    OnSelectionChanged(NULL, w);
    return(box);
}
