/**
 * \file   winelist.c
 * \brief  A list of wines that can be searched and sorted, as shown on
 *         the Withdraw Wine and Edit tabs.
 *
 * Each wine's type is shown with its colour from the web pages' charts
 * (typecolour.c), and clicking a column's heading sorts by it (again to
 * reverse it). Typing in the search box narrows the list to wines
 * containing every word typed. The wines are StockItems (move.c).
 *
 * To add a column, add a model column to the enum, set it in
 * AddToStore(), and add it to gColumns.
 */

#include <string.h>
#include "winelist.h"
#include "typecolour.h"

/** Columns of the list's model. */
enum
{
    COL_INDEX,     /**< Index of the StockItem in WineList.items    */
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
    COL_BOUGHT,    /**< Bottles bought                              */
    COL_BOTTLES,   /**< Bottles left                                */
    COL_PRICE,     /**< Price per bottle, as text                   */
    COL_COST,      /**< Price per bottle, for sorting               */
    COL_SEARCH,    /**< All the text, case-folded, for searching    */
    N_COLS
};

/** Bit of ListColumn.lists for each WineListKind. */
#define IN_LIST(kind)  (1 << (kind))

/** In every kind of list. */
#define IN_ALL         (IN_LIST(WINELIST_STOCK) | IN_LIST(WINELIST_ALL))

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
                              cut short with "...", or 0 to fit it;
                              negative to take any width to spare
                              as well                               */
    int         lists;   /**< Lists it is in: IN_LIST() bits         */
} ListColumn;

/** The columns shown, in order. Clicking a heading sorts by it. */
static const ListColumn gColumns[] =
{
    { "Held",     COL_STATUS,   COL_STATUS,   -1,     FALSE, 0,  IN_ALL },
    { "Region",   COL_REGION,   COL_REGION,   -1,     FALSE, 10, IN_ALL },
    { "Wine",     COL_WINE,     COL_WINE,     -1,     FALSE, -16, IN_ALL },
    { "Type",     COL_TYPE,     COL_TYPE, COL_SWATCH, FALSE, 0,  IN_ALL },
    { "Vintage",  COL_VINTAGE,  COL_YEAR,     -1,     FALSE, 0,  IN_ALL },
    { "Size",     COL_SIZE,     COL_SIZE,     -1,     FALSE, 0,  IN_ALL },
    { "Bottles",  COL_BOUGHT,   COL_BOUGHT,   -1,     TRUE,  0,
      IN_LIST(WINELIST_ALL) },
    { "Left",     COL_BOTTLES,  COL_BOTTLES,  -1,     TRUE,  0,
      IN_LIST(WINELIST_ALL) },
    { "Bottles",  COL_BOTTLES,  COL_BOTTLES,  -1,     TRUE,  0,
      IN_LIST(WINELIST_STOCK) },
    { "Price",    COL_PRICE,    COL_COST,     -1,     TRUE,  0,  IN_ALL },
    { "Location", COL_LOCATION, COL_LOCATION, -1,     FALSE, 12, IN_ALL },
};

/** A list of wines. */
struct WineList
{
    GPtrArray    *items;    /**< StockItems listed, or NULL           */
    GtkListStore *store;    /**< The wines                            */
    GtkTreeModel *filter;   /**< The wines matching the search        */
    GtkTreeModel *sorted;   /**< Those, sorted as the user chooses    */
    GHashTable   *swatches; /**< Colour of each type (GdkPixbuf)      */
    GtkWidget    *view;     /**< The list                             */
    GtkWidget    *search;   /**< Search box                           */
    GtkWidget    *scroll;   /**< Scrolled window holding the list     */
};

/**
 * \brief  Frees a list when its widget is destroyed.
 * \param[in] data  The WineList
 */
static void WineListFree(gpointer data)
{
    WineList *list = data;

    if(list->items != NULL)
        g_ptr_array_unref(list->items);
    g_object_unref(list->sorted);
    g_object_unref(list->filter);
    g_object_unref(list->store);
    g_hash_table_unref(list->swatches);
    g_object_unref(list->search);
    g_free(list);
}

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
    types[COL_BOUGHT]  = G_TYPE_INT;
    types[COL_BOTTLES] = G_TYPE_INT;
    types[COL_COST]    = G_TYPE_DOUBLE;
}

/**
 * \brief  Describes a wine for messages, e.g. "Sipp, Pinot Noir, 2014".
 * \param[in] item  The wine
 * \return  The description; free it with g_free()
 */
char *WineListDescribe(const StockItem *item)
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
 * \brief  Gives a type's colour swatch, made once for each type.
 * \param[in] list  The list
 * \param[in] type  The type
 * \return  The swatch (owned by the list)
 */
static GdkPixbuf *Swatch(WineList *list, const char *type)
{
    GdkPixbuf *swatch = g_hash_table_lookup(list->swatches, type);

    if(swatch == NULL)
    {
        swatch = TypeColourSwatch(list->view, type);
        g_hash_table_insert(list->swatches, g_strdup(type), swatch);
    }
    return(swatch);
}

/**
 * \brief  Adds one wine to the list's model.
 * \param[in] list   The list
 * \param[in] item   The wine
 * \param[in] index  Its index in list->items
 */
static void AddToStore(WineList *list, const StockItem *item, int index)
{
    GtkTreeIter iter;
    char      *price  = g_strdup_printf("£%.2f", item->price);
    char      *all    = g_strjoin(" ", item->status, item->location,
                                  item->region, item->producer, item->wine,
                                  item->type, item->vintage, item->size,
                                  NULL);
    char      *folded = g_utf8_casefold(all, -1);

    gtk_list_store_append(list->store, &iter);
    gtk_list_store_set(list->store, &iter, COL_INDEX, index,
                       COL_STATUS, item->status,
                       COL_LOCATION, item->location,
                       COL_REGION, item->region, COL_WINE, item->wine,
                       COL_TYPE, item->type,
                       COL_SWATCH, Swatch(list, item->type),
                       COL_VINTAGE, item->vintage,
                       COL_YEAR, ABS(item->year), COL_SIZE, item->size,
                       COL_BOUGHT, item->bought,
                       COL_BOTTLES, item->bottles, COL_PRICE, price,
                       COL_COST, item->price, COL_SEARCH, folded, -1);
    g_free(folded);
    g_free(all);
    g_free(price);
}

/**
 * \brief  Puts wines in the list, in place of those it held.
 * \param[in] list   The list
 * \param[in] items  The wines (StockItems); the list keeps them
 */
void WineListSetItems(WineList *list, GPtrArray *items)
{
    guint i;

    gtk_list_store_clear(list->store);
    if(list->items != NULL)
        g_ptr_array_unref(list->items);
    list->items = items;
    for(i = 0; i < items->len; i++)
        AddToStore(list, g_ptr_array_index(items, i), (int)i);
}

/**
 * \brief  Finds the wine at a place in the list's (sorted) model.
 * \param[in] list   The list
 * \param[in] model  The model
 * \param[in] iter   The place
 * \return  The wine, or NULL
 */
static StockItem *ItemAt(WineList *list, GtkTreeModel *model,
                         GtkTreeIter *iter)
{
    int index = -1;

    gtk_tree_model_get(model, iter, COL_INDEX, &index, -1);
    if((list->items == NULL) || (index < 0) ||
       ((guint)index >= list->items->len))
        return(NULL);
    return(g_ptr_array_index(list->items, index));
}

/**
 * \brief  Finds the wine chosen in the list.
 * \param[in] list  The list
 * \return  The wine, or NULL if none is chosen
 */
StockItem *WineListSelected(WineList *list)
{
    GtkTreeSelection *selection;
    GtkTreeModel     *model = NULL;
    GtkTreeIter       iter;

    selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(list->view));
    if(!gtk_tree_selection_get_selected(selection, &model, &iter))
        return(NULL);
    return(ItemAt(list, model, &iter));
}

/**
 * \brief  Chooses a wine in the list and scrolls to it, if it is shown.
 * \param[in] list  The list
 * \param[in] key   The wine's collectionid
 */
void WineListSelectKey(WineList *list, int key)
{
    GtkTreeIter iter;
    gboolean    more = gtk_tree_model_get_iter_first(list->sorted, &iter);

    for(; more; more = gtk_tree_model_iter_next(list->sorted, &iter))
    {
        StockItem *item = ItemAt(list, list->sorted, &iter);

        if((item != NULL) && (item->key == key))
        {
            GtkTreePath *path = gtk_tree_model_get_path(list->sorted, &iter);

            gtk_tree_selection_select_iter(gtk_tree_view_get_selection(
                                       GTK_TREE_VIEW(list->view)), &iter);
            gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(list->view), path,
                                         NULL, TRUE, 0.5, 0.0);
            gtk_tree_path_free(path);
            return;
        }
    }
}

/**
 * \brief  Decides whether a wine matches the search: it must contain
 *         every word typed, ignoring case.
 * \param[in] model  The list's model
 * \param[in] iter   The wine
 * \param[in] data   The list
 * \return  TRUE to show the wine
 */
static gboolean MatchesSearch(GtkTreeModel *model, GtkTreeIter *iter,
                              gpointer data)
{
    WineList *list    = data;
    char     *text    = NULL;
    char     *wanted  = g_utf8_casefold(gtk_entry_get_text(
                                        GTK_ENTRY(list->search)), -1);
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
 * \brief  Narrows the list to the wines matching the search.
 * \param[in] entry  The search box (unused)
 * \param[in] data   The list
 */
static void OnSearchChanged(GtkSearchEntry *entry, gpointer data)
{
    WineList *list = data;

    (void)entry;
    gtk_tree_model_filter_refilter(GTK_TREE_MODEL_FILTER(list->filter));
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
    if(spec->chars != 0)
    {
        g_object_set(text, "ellipsize", PANGO_ELLIPSIZE_END,
                     "width-chars", ABS(spec->chars), NULL);
        gtk_tree_view_column_set_expand(column, spec->chars < 0);
    }
    gtk_tree_view_column_pack_start(column, text, TRUE);
    gtk_tree_view_column_add_attribute(column, text, "text", spec->column);

    gtk_tree_view_column_set_sort_column_id(column, spec->sort);
    gtk_tree_view_column_set_resizable(column, TRUE);
    return(column);
}

/**
 * \brief  Makes the list's view, with its columns, in a scrolled window.
 * \param[in] list  The list
 * \param[in] kind  Which columns to show
 */
static void BuildView(WineList *list, WineListKind kind)
{
    guint i;

    list->view = gtk_tree_view_new_with_model(list->sorted);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(list->view), FALSE);
    gtk_tree_view_set_tooltip_column(GTK_TREE_VIEW(list->view), COL_WINE);
    for(i = 0; i < G_N_ELEMENTS(gColumns); i++)
        if(gColumns[i].lists & IN_LIST(kind))
            gtk_tree_view_append_column(GTK_TREE_VIEW(list->view),
                                        BuildColumn(&gColumns[i]));

    list->scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(list->scroll),
                                        GTK_SHADOW_IN);
    gtk_scrolled_window_set_min_content_height(
        GTK_SCROLLED_WINDOW(list->scroll), 300);
    gtk_container_add(GTK_CONTAINER(list->scroll), list->view);
    gtk_widget_set_vexpand(list->scroll, TRUE);
}

/**
 * \brief  Makes an empty list of wines. Put WineListWidget() and
 *         WineListSearch() on screen; the list is freed with them.
 * \param[in] kind  Which columns to show
 * \return  The list
 */
WineList *WineListNew(WineListKind kind)
{
    WineList *list = g_new0(WineList, 1);
    GType     types[N_COLS];

    ModelTypes(types);
    list->store  = gtk_list_store_newv(N_COLS, types);
    list->filter = gtk_tree_model_filter_new(GTK_TREE_MODEL(list->store),
                                             NULL);
    gtk_tree_model_filter_set_visible_func(
        GTK_TREE_MODEL_FILTER(list->filter), MatchesSearch, list, NULL);
    list->sorted   = gtk_tree_model_sort_new_with_model(list->filter);
    list->swatches = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
                                           g_object_unref);

    list->search = g_object_ref_sink(gtk_search_entry_new());
    gtk_entry_set_placeholder_text(GTK_ENTRY(list->search), "Search by "
                                   "wine, type, location, region, vintage, "
                                   "producer ...");
    g_signal_connect(list->search, "search-changed",
                     G_CALLBACK(OnSearchChanged), list);

    BuildView(list, kind);
    g_object_set_data_full(G_OBJECT(list->scroll), "winelist", list,
                           WineListFree);
    return(list);
}

/**
 * \brief  Gives the list's widget (a scrolled window) to put on screen.
 * \param[in] list  The list
 * \return  The widget
 */
GtkWidget *WineListWidget(WineList *list)
{
    return(list->scroll);
}

/**
 * \brief  Gives the list's search box to put on screen.
 * \param[in] list  The list
 * \return  The search box
 */
GtkWidget *WineListSearch(WineList *list)
{
    return(list->search);
}

/**
 * \brief  Gives the list's tree view, e.g. to follow its selection.
 * \param[in] list  The list
 * \return  The tree view
 */
GtkTreeView *WineListView(WineList *list)
{
    return(GTK_TREE_VIEW(list->view));
}
