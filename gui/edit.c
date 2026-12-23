/**
 * \file   edit.c
 * \brief  The Edit tab: a list of every wine, and a form for changing
 *         the one clicked.
 *
 * The tab shows one of two pages. The list (winelist.c) holds every
 * wine in the database, and can be searched and sorted. Clicking a wine
 * shows the form (form.c), filled in with all its fields, those the Add
 * wine form fills in itself included (FullWineForm() in forms.c). Save
 * writes the changes and Cancel drops them; either way the list comes
 * back, with the wine chosen in it.
 */

#include "edit.h"
#include "form.h"
#include "message.h"
#include "move.h"
#include "winelist.h"

/** Name of the page holding the list. */
#define PAGE_LIST  "list"

/** Name of the page holding the form. */
#define PAGE_FORM  "form"

/** Everything the tab needs to remember. */
typedef struct
{
    PGconn       *conn;     /**< Database connection                  */
    const Config *config;   /**< Settings (status names)              */
    WineList     *list;     /**< Every wine                           */
    GtkWidget    *stack;    /**< Shows the list or the form           */
    GtkWidget    *form;     /**< The form for changing a wine         */
    GtkWidget    *message;  /**< Message line under the list          */
} Edit;

/**
 * \brief  Frees the tab's data when its widgets are destroyed.
 * \param[in] data  The Edit
 */
static void EditFree(gpointer data)
{
    g_free(data);
}

/**
 * \brief  Reads every wine into the list.
 * \param[in] edit  The tab
 * \return  TRUE if they were read; if not, the reason is shown
 */
static gboolean FillList(Edit *edit)
{
    GString   *error = g_string_new(NULL);
    GPtrArray *items = MoveListStock(edit->conn, edit->config, TRUE, error);

    if(items != NULL)
        WineListSetItems(edit->list, items);
    else
        MessageShow(edit->message, MESSAGE_ERROR, error->str);
    g_string_free(error, TRUE);
    return(items != NULL);
}

/**
 * \brief  Called when a wine in the list is clicked: shows the form,
 *         filled in with the wine.
 * \param[in] view    The list's view (unused)
 * \param[in] path    Where the wine is (unused)
 * \param[in] column  The column clicked (unused)
 * \param[in] data    The tab
 */
static void OnRowActivated(GtkTreeView *view, GtkTreePath *path,
                           GtkTreeViewColumn *column, gpointer data)
{
    Edit      *edit  = data;
    StockItem *item  = WineListSelected(edit->list);
    GString   *error = g_string_new(NULL);

    (void)view;
    (void)path;
    (void)column;
    if((item != NULL) && FormEditLoad(edit->form, item->key, error))
    {
        MessageShow(edit->message, MESSAGE_PLAIN, "");
        gtk_stack_set_visible_child_name(GTK_STACK(edit->stack), PAGE_FORM);
    }
    else if(item != NULL)
        MessageShow(edit->message, MESSAGE_ERROR, error->str);
    g_string_free(error, TRUE);
}

/**
 * \brief  Called when the form is finished with (Save or Cancel): shows
 *         the list again, up to date, with the wine chosen in it.
 * \param[in] data     The tab
 * \param[in] key      The wine that was being edited
 * \param[in] message  What was saved, or NULL if Cancel was pressed
 */
static void OnFormDone(gpointer data, int key, const char *message)
{
    Edit *edit = data;

    if(message != NULL)
    {
        FillList(edit);
        MessageShow(edit->message, MESSAGE_SUCCESS, message);
    }
    gtk_stack_set_visible_child_name(GTK_STACK(edit->stack), PAGE_LIST);
    WineListSelectKey(edit->list, key);
}

/**
 * \brief  Reloads the list whenever the tab is shown, so changes made on
 *         other tabs appear, unless a wine is being edited.
 * \param[in] widget  The tab (unused)
 * \param[in] data    The tab's data
 */
static void OnShown(GtkWidget *widget, gpointer data)
{
    Edit *edit = data;

    (void)widget;
    if(!g_strcmp0(gtk_stack_get_visible_child_name(GTK_STACK(edit->stack)),
                  PAGE_LIST))
        FillList(edit);
}

/**
 * \brief  Makes the page holding the list: what to do, the search box,
 *         the list, and the Exit button and message line.
 * \param[in] edit  The tab
 * \return  The page
 */
static GtkWidget *BuildListPage(Edit *edit)
{
    GtkWidget *box   = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *row   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *intro = gtk_label_new("Every wine in the database: click "
                                     "one to change it.");
    GtkTreeView *view;

    edit->list = WineListNew(WINELIST_ALL);
    view = WineListView(edit->list);
    gtk_tree_view_set_activate_on_single_click(view, TRUE);
    g_signal_connect(view, "row-activated", G_CALLBACK(OnRowActivated),
                     edit);

    edit->message = MessageNew();
    gtk_box_pack_start(GTK_BOX(row), ExitButtonNew(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), edit->message, TRUE, TRUE, 0);

    gtk_label_set_xalign(GTK_LABEL(intro), 0.0);
    gtk_container_set_border_width(GTK_CONTAINER(box), 18);
    gtk_box_pack_start(GTK_BOX(box), intro, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), WineListSearch(edit->list), FALSE,
                       FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), WineListWidget(edit->list), TRUE, TRUE,
                       0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    return(box);
}

/**
 * \brief  Builds the Edit tab.
 * \param[in] conn    Database connection
 * \param[in] config  Settings (status names)
 * \return  A widget holding the whole tab
 */
GtkWidget *EditNew(PGconn *conn, const Config *config)
{
    Edit *edit = g_new0(Edit, 1);

    edit->conn   = conn;
    edit->config = config;
    edit->stack  = gtk_stack_new();
    edit->form   = FormEditNew(FullWineForm(), conn, OnFormDone, edit);
    g_object_set_data_full(G_OBJECT(edit->stack), "edit", edit, EditFree);

    gtk_stack_add_named(GTK_STACK(edit->stack), BuildListPage(edit),
                        PAGE_LIST);
    gtk_stack_add_named(GTK_STACK(edit->stack), edit->form, PAGE_FORM);
    gtk_stack_set_visible_child_name(GTK_STACK(edit->stack), PAGE_LIST);
    g_signal_connect(edit->stack, "map", G_CALLBACK(OnShown), edit);
    return(edit->stack);
}
