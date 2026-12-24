/**
 * \file   configtab.c
 * \brief  The Config tab: change the settings without editing files
 *         or the database by hand.
 *
 * The tab shows the duty rate, strength and VAT, the litres in each
 * bottle size, which statuses mean "at home", "in bond" and duty-paid
 * storage, and the default values filled in on the Add wine form.
 * Save writes the duty, strength, VAT and litres to the database (see
 * settings.c), where the web site's In-bond page reads them too, and
 * the rest to the settings file (keeping its comments). They are used
 * straight away; Revert puts back the saved values.
 */

#include "configtab.h"
#include "db.h"
#include "fields.h"
#include "message.h"
#include "settings.h"

/** Bottle size used in the worked example. */
#define EXAMPLE_SIZE   "Bottle"

/** Price in bond used in the worked example, in pounds. */
#define EXAMPLE_PRICE  10.0

/** One bottle size and the box holding its litres. */
typedef struct
{
    char      *name;    /**< Size name from the sizes table   */
    GtkWidget *spin;    /**< Litres                           */
} SizeRow;

/** Everything the tab needs to remember. */
typedef struct
{
    PGconn    *conn;     /**< Database connection                    */
    Config    *config;   /**< The settings being changed             */
    GtkWidget *rate;     /**< Duty, pounds per litre of alcohol      */
    GtkWidget *abv;      /**< Average strength, percent              */
    GtkWidget *vat;      /**< VAT, percent                           */
    GtkWidget *example;  /**< Worked example of the duty             */
    GPtrArray *sizes;    /**< SizeRows                               */
    GPtrArray *defaults; /**< Default value boxes, one per field of
                              gWineForm, in field order             */
    GtkWidget *home;     /**< Status meaning "at home"               */
    GtkWidget *bond;     /**< Status meaning "in bond"               */
    GtkWidget *paid;     /**< Status meaning duty-paid storage       */
    GtkWidget *where;    /**< Says where the settings are kept       */
    GtkWidget *message;  /**< Message line                           */
} ConfigTab;

/**
 * \brief  Frees a SizeRow.
 * \param[in] data  The SizeRow
 */
static void SizeRowFree(gpointer data)
{
    SizeRow *row = data;

    g_free(row->name);
    g_free(row);
}

/**
 * \brief  Frees the tab's data when its widgets are destroyed.
 * \param[in] data  The ConfigTab
 */
static void ConfigTabFree(gpointer data)
{
    ConfigTab *tab = data;

    g_ptr_array_unref(tab->sizes);
    g_ptr_array_unref(tab->defaults);
    g_free(tab);
}

/**
 * \brief  Lists the names in a lookup table, in key order.
 * \param[in]  conn   Database connection
 * \param[in]  table  Table with a name column, e.g. "sizes"
 * \param[in]  key    Its key, for the order
 * \param[out] error  Set to the reason if they cannot be read
 * \return  The names (char *, free with g_ptr_array_unref()), or NULL
 */
static GPtrArray *ListNames(PGconn *conn, const char *table,
                            const char *key, GString *error)
{
    char      *sql    = g_strdup_printf("SELECT TRIM(name) FROM %s WHERE "
                                        "TRIM(name) <> '' ORDER BY %s",
                                        table, key);
    PGresult  *result = DbRunQuery(conn, sql, 0, NULL, error);
    GPtrArray *names  = NULL;
    int        row;

    g_free(sql);
    if(result == NULL)
        return(NULL);

    names = g_ptr_array_new_with_free_func(g_free);
    for(row = 0; row < PQntuples(result); row++)
        g_ptr_array_add(names, g_strdup(PQgetvalue(result, row, 0)));
    PQclear(result);
    return(names);
}

/**
 * \brief  Makes a number box.
 * \param[in] highest  Largest value allowed
 * \param[in] step     Step for the arrows
 * \param[in] digits   Decimal places shown
 * \return  The spin button
 */
static GtkWidget *MakeSpin(double highest, double step, int digits)
{
    GtkWidget *spin = gtk_spin_button_new_with_range(0.0, highest, step);

    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(spin), digits);
    gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(spin), TRUE);
    gtk_entry_set_width_chars(GTK_ENTRY(spin), 8);
    return(spin);
}

/**
 * \brief  Adds a labelled widget as the next row of a grid.
 * \param[in] grid    The grid
 * \param[in] row     Row number
 * \param[in] text    Label text, with a mnemonic
 * \param[in] widget  The widget
 * \param[in] after   Text shown after the widget, or NULL
 */
void ConfigTabRow(GtkWidget *grid, int row, const char *text,
                  GtkWidget *widget, const char *after)
{
    GtkWidget *label = gtk_label_new_with_mnemonic(text);

    gtk_label_set_xalign(GTK_LABEL(label), 1.0);
    gtk_label_set_mnemonic_widget(GTK_LABEL(label), widget);
    gtk_widget_set_halign(widget, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), label, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), widget, 1, row, 1, 1);
    if(after != NULL)
    {
        GtkWidget *note = gtk_label_new(after);

        gtk_label_set_xalign(GTK_LABEL(note), 0.0);
        gtk_style_context_add_class(gtk_widget_get_style_context(note),
                                    GTK_STYLE_CLASS_DIM_LABEL);
        gtk_grid_attach(GTK_GRID(grid), note, 2, row, 1, 1);
    }
}

/**
 * \brief  Puts a grid in a titled frame.
 * \param[in] title  Frame title
 * \param[in] grid   The grid
 * \return  The frame
 */
GtkWidget *ConfigTabSection(const char *title, GtkWidget *grid)
{
    GtkWidget *frame = gtk_frame_new(title);

    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
    gtk_container_add(GTK_CONTAINER(frame), grid);
    return(frame);
}

/**
 * \brief  Shows the duty on a standard bottle, and what a bottle bought
 *         in bond costs once duty and VAT are paid, using the values
 *         now in the boxes (saved or not).
 * \param[in] widget  The box that changed (unused)
 * \param[in] data    The tab
 */
static void UpdateExample(GtkWidget *widget, gpointer data)
{
    ConfigTab *tab    = data;
    double     rate   = gtk_spin_button_get_value(GTK_SPIN_BUTTON(tab->rate));
    double     abv    = gtk_spin_button_get_value(GTK_SPIN_BUTTON(tab->abv));
    double     vat    = gtk_spin_button_get_value(GTK_SPIN_BUTTON(tab->vat));
    double     litres = 0.0;
    char      *text   = NULL;
    guint      i;

    (void)widget;
    for(i = 0; i < tab->sizes->len; i++)
    {
        SizeRow *row = g_ptr_array_index(tab->sizes, i);
        if(!g_strcmp0(row->name, EXAMPLE_SIZE))
            litres = gtk_spin_button_get_value(GTK_SPIN_BUTTON(row->spin));
    }
    if(litres <= 0.0)
        litres = ConfigSizeLitres(tab->config, EXAMPLE_SIZE);

    text = g_strdup_printf("Duty on a %g litre bottle: £%.2f. A bottle "
                           "bought in bond for £%.2f costs £%.2f once duty "
                           "and VAT are paid.", litres,
                           litres * abv / 100.0 * rate, EXAMPLE_PRICE,
                           (EXAMPLE_PRICE + litres * abv / 100.0 * rate) *
                           (1.0 + vat / 100.0));
    gtk_label_set_text(GTK_LABEL(tab->example), text);
    g_free(text);
}

/**
 * \brief  Makes the duty and VAT section.
 * \param[in] tab  The tab
 * \return  The section
 */
static GtkWidget *BuildDutySection(ConfigTab *tab)
{
    GtkWidget *grid = gtk_grid_new();

    tab->rate    = MakeSpin(1000.0, 0.01, 2);
    tab->abv     = MakeSpin(100.0, 0.5, 1);
    tab->vat     = MakeSpin(100.0, 0.5, 1);
    tab->example = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(tab->example), 0.0);
    gtk_label_set_line_wrap(GTK_LABEL(tab->example), TRUE);

    ConfigTabRow(grid, 0, "_Duty rate", tab->rate,
           "£ per litre of pure alcohol (wine of 8.5% to 22%)");
    ConfigTabRow(grid, 1, "Average _strength", tab->abv,
           "% alcohol, used for every wine");
    ConfigTabRow(grid, 2, "_VAT", tab->vat, "% of the price plus the duty");
    gtk_grid_attach(GTK_GRID(grid), tab->example, 0, 3, 3, 1);

    g_signal_connect(tab->rate, "value-changed",
                     G_CALLBACK(UpdateExample), tab);
    g_signal_connect(tab->abv, "value-changed",
                     G_CALLBACK(UpdateExample), tab);
    g_signal_connect(tab->vat, "value-changed",
                     G_CALLBACK(UpdateExample), tab);
    return(ConfigTabSection("Duty and VAT on wine leaving bond", grid));
}

/**
 * \brief  Makes the bottle sizes section: a box for the litres in each
 *         size in the sizes table.
 * \param[in] tab  The tab
 * \return  The section
 */
static GtkWidget *BuildSizesSection(ConfigTab *tab)
{
    GtkWidget *grid  = gtk_grid_new();
    GString   *error = g_string_new(NULL);
    GPtrArray *names = ListNames(tab->conn, "sizes", "sizeid", error);
    guint      i;

    for(i = 0; (names != NULL) && (i < names->len); i++)
    {
        SizeRow *row = g_new0(SizeRow, 1);

        row->name = g_strdup(names->pdata[i]);
        row->spin = MakeSpin(100.0, 0.125, 3);
        g_ptr_array_add(tab->sizes, row);
        ConfigTabRow(grid, (int)i, row->name, row->spin,
               (i == 0) ? "litres (0 if not known)" : "litres");
        g_signal_connect(row->spin, "value-changed",
                         G_CALLBACK(UpdateExample), tab);
    }

    if(names == NULL)                     /* Say why there are no sizes */
        gtk_grid_attach(GTK_GRID(grid), gtk_label_new(error->str),
                        0, 0, 1, 1);
    else
        g_ptr_array_unref(names);
    g_string_free(error, TRUE);
    return(ConfigTabSection("Bottle sizes", grid));
}

/**
 * \brief  Makes the box for a field's default value: a pull-down of the
 *         values already in the database, plus a text box.
 * \param[in] tab    The tab
 * \param[in] field  The field on the Add wine form
 * \return  The combo box
 */
static GtkWidget *DefaultBox(ConfigTab *tab, const Field *field)
{
    GtkWidget *combo  = gtk_combo_box_text_new_with_entry();
    GString   *error  = g_string_new(NULL);
    GPtrArray *values = DbListValues(tab->conn, &gWineForm, field, error);
    guint      i;

    for(i = 0; (values != NULL) && (i < values->len); i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo),
                                       values->pdata[i]);
    gtk_widget_set_tooltip_text(combo, field->hint);

    if(values != NULL)
        g_ptr_array_unref(values);
    g_string_free(error, TRUE);
    return(combo);
}

/**
 * \brief  Makes the section of default values for the Add wine form:
 *         a box for each field, empty for no default.
 * \param[in] tab  The tab
 * \return  The section
 */
static GtkWidget *BuildDefaultsSection(ConfigTab *tab)
{
    GtkWidget *grid = gtk_grid_new();
    GtkWidget *note = gtk_label_new("Filled in on the Add wine form when "
                                    "winemanager starts and when Reset is "
                                    "pressed. Leave a box empty for no "
                                    "default.");
    int        i;

    gtk_label_set_xalign(GTK_LABEL(note), 0.0);
    gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(note),
                                GTK_STYLE_CLASS_DIM_LABEL);
    gtk_grid_attach(GTK_GRID(grid), note, 0, 0, 3, 1);

    for(i = 0; i < gWineForm.nFields; i++)
    {
        GtkWidget *combo = DefaultBox(tab, &gWineForm.fields[i]);

        g_ptr_array_add(tab->defaults, combo);
        ConfigTabRow(grid, i + 1, gWineForm.fields[i].label, combo, NULL);
        gtk_widget_set_halign(combo, GTK_ALIGN_FILL);
        gtk_widget_set_hexpand(combo, TRUE);
    }
    return(ConfigTabSection("Defaults for Add wine", grid));
}

/**
 * \brief  Gets the text box inside a default value's combo box.
 * \param[in] tab    The tab
 * \param[in] index  Which field
 * \return  The text box
 */
static GtkEntry *DefaultEntry(ConfigTab *tab, int index)
{
    return(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(tab->defaults->pdata[index]))));
}

/**
 * \brief  Makes a pull-down of the names in the status table.
 * \param[in] names  The status names, or NULL if they could not be read
 * \return  The combo box
 */
static GtkWidget *StatusCombo(GPtrArray *names)
{
    GtkWidget *combo = gtk_combo_box_text_new();
    guint      i;

    for(i = 0; (names != NULL) && (i < names->len); i++)
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo),
                                  names->pdata[i], names->pdata[i]);
    return(combo);
}

/**
 * \brief  Makes the section choosing which statuses mean "at home" and
 *         "in bond".
 * \param[in] tab  The tab
 * \return  The section
 */
static GtkWidget *BuildStatusSection(ConfigTab *tab)
{
    GtkWidget *grid  = gtk_grid_new();
    GString   *error = g_string_new(NULL);
    GPtrArray *names = ListNames(tab->conn, "status", "statusid", error);

    tab->home = StatusCombo(names);
    tab->bond = StatusCombo(names);
    tab->paid = StatusCombo(names);
    ConfigTabRow(grid, 0, "_At home", tab->home,
           "wine moved home gets this status");
    ConfigTabRow(grid, 1, "In _bond", tab->bond,
           "wine with this status pays duty and VAT when moved home");
    ConfigTabRow(grid, 2, "_Duty paid", tab->paid,
           "wine in duty-paid storage (a choice on the Import tab)");

    if(names != NULL)
        g_ptr_array_unref(names);
    g_string_free(error, TRUE);
    return(ConfigTabSection("Status names", grid));
}

/**
 * \brief  Chooses a status in a pull-down, adding it first if it is not
 *         in the status table.
 * \param[in] combo  The pull-down
 * \param[in] name   The status name
 */
static void ChooseStatus(GtkWidget *combo, const char *name)
{
    if(!gtk_combo_box_set_active_id(GTK_COMBO_BOX(combo), name))
    {
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), name, name);
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(combo), name);
    }
}

/**
 * \brief  Shows the settings in the boxes, e.g. after Revert: the duty,
 *         strength, VAT and litres as now saved in the database (which
 *         may have been changed elsewhere), and the rest as in use.
 * \param[in] tab  The tab
 */
static void ShowValues(ConfigTab *tab)
{
    Config  *c     = tab->config;
    GString *error = g_string_new(NULL);
    char    *text  = NULL;
    guint    i;

    if(!SettingsLoad(tab->conn, c, error))
        MessageShow(tab->message, MESSAGE_ERROR, error->str);
    g_string_free(error, TRUE);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(tab->rate), c->dutyRate);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(tab->abv), c->abv);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(tab->vat), c->vat);
    for(i = 0; i < tab->sizes->len; i++)
    {
        SizeRow *row = g_ptr_array_index(tab->sizes, i);
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(row->spin),
                                  ConfigSizeLitres(c, row->name));
    }
    ChooseStatus(tab->home, c->homeStatus);
    ChooseStatus(tab->bond, c->bondStatus);
    ChooseStatus(tab->paid, c->paidStatus);
    for(i = 0; i < tab->defaults->len; i++)
    {
        char *value = ConfigDefault(c, gWineForm.title,
                                    gWineForm.fields[i].label);
        gtk_entry_set_text(DefaultEntry(tab, (int)i), value ? value : "");
        g_free(value);
    }

    if(!g_strcmp0(c->source, c->savePath))
        text = g_strdup_printf("The duty, VAT and bottle sizes are kept in "
                               "the database, where the web site uses "
                               "them too. The rest are in %s.",
                               c->savePath);
    else
        text = g_strdup_printf("The duty, VAT and bottle sizes are kept in "
                               "the database, where the web site uses "
                               "them too. The rest come from %s; Save "
                               "writes them to %s.", c->source,
                               c->savePath);
    gtk_label_set_text(GTK_LABEL(tab->where), text);
    g_free(text);
    UpdateExample(NULL, tab);
}

/**
 * \brief  Copies the default values for the Add wine form from their
 *         boxes into the settings.
 * \param[in] tab  The tab
 */
static void SetDefaults(ConfigTab *tab)
{
    guint i;

    for(i = 0; i < tab->defaults->len; i++)
    {
        char *text = g_strstrip(g_strdup(gtk_entry_get_text(
                                         DefaultEntry(tab, (int)i))));
        ConfigSetDefault(tab->config, gWineForm.title,
                         gWineForm.fields[i].label, text);
        g_free(text);
    }
}

/**
 * \brief  Saves the duty, strength, VAT and litres from their boxes to
 *         the database. If that fails, the saved values are read back.
 * \param[in]  tab    The tab
 * \param[out] error  Set to the reason if they cannot be saved
 * \return  TRUE if they were saved
 */
static gboolean SaveToDatabase(ConfigTab *tab, GString *error)
{
    Config  *c       = tab->config;
    GString *ignored = g_string_new(NULL);
    guint    i;

    c->dutyRate = gtk_spin_button_get_value(GTK_SPIN_BUTTON(tab->rate));
    c->abv      = gtk_spin_button_get_value(GTK_SPIN_BUTTON(tab->abv));
    c->vat      = gtk_spin_button_get_value(GTK_SPIN_BUTTON(tab->vat));
    for(i = 0; i < tab->sizes->len; i++)
    {
        SizeRow *row = g_ptr_array_index(tab->sizes, i);
        ConfigSetLitres(c, row->name,
                    gtk_spin_button_get_value(GTK_SPIN_BUTTON(row->spin)));
    }
    if(SettingsSave(tab->conn, c, error))
    {
        g_string_free(ignored, TRUE);
        return(TRUE);
    }
    SettingsLoad(tab->conn, c, ignored);
    g_string_free(ignored, TRUE);
    return(FALSE);
}

/**
 * \brief  Called when Save is pressed: checks the values, saves them
 *         (to the database and the settings file) and starts using
 *         them.
 * \param[in] button  The Save button (unused)
 * \param[in] data    The tab
 */
static void OnSave(GtkButton *button, gpointer data)
{
    ConfigTab  *tab   = data;
    Config     *c     = tab->config;
    GString    *error = g_string_new(NULL);
    const char *home  = gtk_combo_box_get_active_id(GTK_COMBO_BOX(tab->home));
    const char *bond  = gtk_combo_box_get_active_id(GTK_COMBO_BOX(tab->bond));
    const char *paid  = gtk_combo_box_get_active_id(GTK_COMBO_BOX(tab->paid));

    (void)button;
    if((home == NULL) || (bond == NULL) || (paid == NULL) ||
       !g_strcmp0(home, bond) || !g_strcmp0(home, paid) ||
       !g_strcmp0(bond, paid))
    {
        MessageShow(tab->message, MESSAGE_ERROR, "At home, In bond and "
                    "Duty paid must be three different statuses.");
        g_string_free(error, TRUE);
        return;
    }

    ConfigSetText(c, "status", "home", home);
    ConfigSetText(c, "status", "bond", bond);
    ConfigSetText(c, "status", "paid", paid);
    SetDefaults(tab);

    if(SaveToDatabase(tab, error) && ConfigRefresh(c, error) &&
       ConfigSave(c, error))
    {
        char *text = g_strdup_printf("Saved, and in use now: the duty, VAT "
                                     "and sizes in the database (for the "
                                     "web site too), the rest in %s (the "
                                     "Add wine defaults from the next "
                                     "Reset).", c->savePath);
        ShowValues(tab);
        MessageShow(tab->message, MESSAGE_SUCCESS, text);
        g_free(text);
    }
    else
    {
        MessageShow(tab->message, MESSAGE_ERROR, error->str);
    }
    g_string_free(error, TRUE);
}

/**
 * \brief  Called when Revert is pressed: puts back the settings in use.
 * \param[in] button  The Revert button (unused)
 * \param[in] data    The tab
 */
static void OnRevert(GtkButton *button, gpointer data)
{
    ConfigTab *tab = data;

    (void)button;
    ShowValues(tab);
    MessageShow(tab->message, MESSAGE_PLAIN, "Changes undone.");
}

/**
 * \brief  Makes the Exit button, the message line, and the Revert and
 *         Save buttons.
 * \param[in] tab  The tab
 * \return  A box holding them
 */
static GtkWidget *BuildButtonRow(ConfigTab *tab)
{
    GtkWidget *box    = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *revert = gtk_button_new_with_mnemonic("_Revert");
    GtkWidget *save   = gtk_button_new_with_mnemonic("_Save");

    tab->message = MessageNew();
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
 * \brief  Builds the Config tab.
 * \param[in] conn    Database connection (for the size and status names)
 * \param[in] config  The settings, changed in place when saved
 * \return  A widget holding the whole tab
 */
GtkWidget *ConfigTabNew(PGconn *conn, Config *config)
{
    ConfigTab *tab    = g_new0(ConfigTab, 1);
    GtkWidget *box    = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *inner  = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);

    tab->conn   = conn;
    tab->config = config;
    tab->sizes    = g_ptr_array_new_with_free_func(SizeRowFree);
    tab->defaults = g_ptr_array_new();
    g_object_set_data_full(G_OBJECT(box), "configtab", tab, ConfigTabFree);

    tab->where = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(tab->where), 0.0);
    gtk_label_set_line_wrap(GTK_LABEL(tab->where), TRUE);
    gtk_label_set_selectable(GTK_LABEL(tab->where), TRUE);

    gtk_box_pack_start(GTK_BOX(inner), BuildDutySection(tab),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), BuildSizesSection(tab),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), BuildStatusSection(tab),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), BuildDefaultsSection(tab),
                       FALSE, FALSE, 0);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), inner);
    gtk_widget_set_vexpand(scroll, TRUE);

    gtk_container_set_border_width(GTK_CONTAINER(box), 18);
    gtk_box_pack_start(GTK_BOX(box), tab->where, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), BuildButtonRow(tab), FALSE, FALSE, 0);

    ShowValues(tab);
    return(box);
}
