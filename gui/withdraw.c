/**
 * \file   withdraw.c
 * \brief  The Withdraw Wine tab: find a wine held in bond or elsewhere
 *         and move it home.
 *
 * The list (winelist.c) shows every wine with bottles left that is not
 * at home; it can be searched, and sorted by clicking a heading.
 * Choosing a wine shows what its price will be at home; Move moves the
 * number of bottles chosen (see move.c).
 */

#include <string.h>
#include "withdraw.h"
#include "move.h"
#include "message.h"
#include "winelist.h"
#include "settings.h"

/** Everything the tab needs to remember. */
typedef struct
{
    PGconn       *conn;     /**< Database connection                  */
    Config       *config;   /**< Settings (rates, reloaded when shown,
                                 and status names)                   */
    WineList     *list;     /**< The wines                            */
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
    g_free(data);
}

/**
 * \brief  Reads the wines that are not at home into the list.
 * \param[in] w  The tab
 * \return  TRUE if they were read; if not, the reason is shown
 */
static gboolean FillStore(Withdraw *w)
{
    GString   *error = g_string_new(NULL);
    GPtrArray *items = MoveListStock(w->conn, w->config, FALSE, error);

    if(items == NULL)
    {
        MessageShow(w->message, MESSAGE_ERROR, error->str);
        g_string_free(error, TRUE);
        return(FALSE);
    }

    WineListSetItems(w->list, items);

    g_string_free(error, TRUE);
    return(TRUE);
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
    StockItem *item    = WineListSelected(w->list);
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
 * \brief  Reloads the list whenever the tab is shown, so wines added on
 *         the other tab appear, and the duty, strength, VAT and litres,
 *         which may have been changed (e.g. by winemanager elsewhere).
 * \param[in] widget  The tab (unused)
 * \param[in] data    The tab's data
 */
static void OnShown(GtkWidget *widget, gpointer data)
{
    Withdraw *w     = data;
    GString  *error = g_string_new(NULL);

    (void)widget;
    if(FillStore(w) && !SettingsLoad(w->conn, w->config, error))
        MessageShow(w->message, MESSAGE_ERROR, error->str);
    g_string_free(error, TRUE);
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
    StockItem *item   = WineListSelected(w->list);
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
        char *what = WineListDescribe(item);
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
 * \param[in] config  Settings (status names, and rates reloaded from
 *                    the database when the tab is shown)
 * \return  A widget holding the whole tab
 */
GtkWidget *WithdrawNew(PGconn *conn, Config *config)
{
    Withdraw  *w    = g_new0(Withdraw, 1);
    GtkWidget *box  = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    char      *hint = g_strdup_printf("Find a wine that is not %s, choose "
                                      "it, and move it home.",
                                      config->homeStatus);
    GtkWidget *intro = gtk_label_new(hint);

    w->conn   = conn;
    w->config = config;
    w->list   = WineListNew(WINELIST_STOCK);
    g_object_set_data_full(G_OBJECT(box), "withdraw", w, WithdrawFree);
    g_signal_connect(gtk_tree_view_get_selection(WineListView(w->list)),
                     "changed", G_CALLBACK(OnSelectionChanged), w);
    gtk_label_set_xalign(GTK_LABEL(intro), 0.0);
    g_free(hint);

    gtk_container_set_border_width(GTK_CONTAINER(box), 18);
    gtk_box_pack_start(GTK_BOX(box), intro, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), WineListSearch(w->list), FALSE, FALSE,
                       0);
    gtk_box_pack_start(GTK_BOX(box), WineListWidget(w->list), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), BuildDetails(w), FALSE, FALSE, 0);
    g_signal_connect(box, "map", G_CALLBACK(OnShown), w);

    OnSelectionChanged(NULL, w);
    return(box);
}
