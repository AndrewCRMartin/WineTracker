/**
 * \file   form.c
 * \brief  Builds the GTK form for a FormSpec and handles its buttons.
 *
 * Every field is a combo box with a text box: the pull-down lists the
 * values already in the database, and anything new can be typed in.
 * Typing also offers matching values as you go.
 *
 * A form made with FormNew() adds rows: Submit adds the row and leaves
 * the form filled in; Clear empties it, and Reset puts back the defaults
 * set on the Config tab (which also fill it at the start).
 *
 * A form made with FormEditNew() changes a row: FormEditLoad() fills it
 * from the database, Save writes the changes back and Cancel drops
 * them, and either way the FormDone function is called.
 */

#include <string.h>
#include "form.h"
#include "db.h"
#include "message.h"

/** Icon shown in a box whose text is not in the database yet. */
#define NEW_VALUE_ICON "list-add-symbolic"

/** Widest a text box is drawn, in characters. */
#define FORM_MAX_WIDTH_CHARS 50

/** Most of the screen height the fields may take before they scroll. */
#define FORM_MAX_SCREEN_FRACTION 0.75

/** Screen height assumed if the real one cannot be found. */
#define FORM_FALLBACK_SCREEN_HEIGHT 768

/** Everything one form on screen needs to remember. */
typedef struct
{
    const FormSpec *spec;      /**< What the form holds                */
    PGconn         *conn;      /**< Database connection                */
    const Config   *config;    /**< Settings (default values)          */
    GtkWidget     **combos;    /**< One combo box per field            */
    GtkWidget      *message;   /**< Label for messages                 */
    GtkWidget      *submit;    /**< The Submit (or Save) button        */
    GtkWidget      *heading;   /**< Says which row is being edited     */
    int             key;       /**< Key of the row being edited        */
    FormDone        done;      /**< Called when editing is finished    */
    gpointer        doneData;  /**< Passed to done                     */
    gboolean        added;     /**< TRUE while the fields show the
                                    row that was just added            */
    gboolean        filling;   /**< TRUE while the program itself is
                                    changing the fields                */
} Form;

/**
 * \brief  Frees a Form when its widgets are destroyed.
 * \param[in] data  The Form
 */
static void FormFree(gpointer data)
{
    Form *form = data;

    g_free(form->combos);
    g_free(form);
}

/**
 * \brief  Gets the text box inside a field's combo box.
 * \param[in] form   The form
 * \param[in] index  Which field
 * \return  The text box
 */
static GtkEntry *FieldEntry(Form *form, int index)
{
    return(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(form->combos[index]))));
}

static void MarkNewValue(Form *form, int index);

/**
 * \brief  Fills a field's pull-down with the values in the database,
 *         keeping whatever is in its text box.
 * \param[in]  form   The form
 * \param[in]  index  Which field
 * \param[out] error  Set to the reason if the values cannot be read
 * \return  TRUE if the pull-down was filled
 */
static gboolean FillList(Form *form, int index, GString *error)
{
    GtkComboBoxText *combo = GTK_COMBO_BOX_TEXT(form->combos[index]);
    GtkEntry        *entry = FieldEntry(form, index);
    GPtrArray       *values;
    char            *text;
    guint            i;

    values = DbListValues(form->conn, form->spec,
                          &form->spec->fields[index], error);
    if(values == NULL)
        return(FALSE);

    text = g_strdup(gtk_entry_get_text(entry));
    form->filling = TRUE;
    gtk_combo_box_text_remove_all(combo);
    for(i = 0; i < values->len; i++)
        gtk_combo_box_text_append_text(combo, g_ptr_array_index(values, i));
    gtk_entry_set_text(entry, text);
    form->filling = FALSE;
    MarkNewValue(form, index);           /* A new name may now be known */

    g_free(text);
    g_ptr_array_unref(values);
    return(TRUE);
}

/**
 * \brief  Fills every pull-down from the database, e.g. after a wine
 *         has been added, so new names appear in the lists.
 * \param[in] form  The form
 * \return  TRUE if they were all filled; if not, the reason is shown
 */
static gboolean FillAllLists(Form *form)
{
    GString *error = g_string_new(NULL);
    gboolean ok    = DbCheckConnection(form->conn, error);
    int      i;

    for(i = 0; ok && (i < form->spec->nFields); i++)
        ok = FillList(form, i, error);

    if(!ok)
        MessageShow(form->message, MESSAGE_ERROR, error->str);
    g_string_free(error, TRUE);
    return(ok);
}

/**
 * \brief  Turns text into a form for comparing: trimmed, accents and
 *         other Unicode variants made the same, and case ignored.
 * \param[in] text  The text
 * \return  The folded text; free it with g_free()
 */
static char *FoldText(const char *text)
{
    char *copy       = g_strstrip(g_strdup(text));
    char *normalised = g_utf8_normalize(copy, -1, G_NORMALIZE_ALL);
    char *folded     = g_utf8_casefold(normalised ? normalised : "", -1);

    g_free(normalised);
    g_free(copy);
    return(folded);
}

/**
 * \brief  Tests whether two texts are the same, ignoring case and
 *         spaces at either end (as the database lookup does).
 * \param[in] a  One text
 * \param[in] b  The other
 * \return  TRUE if they are the same
 */
static gboolean SameText(const char *a, const char *b)
{
    char    *foldedA = FoldText(a);
    char    *foldedB = FoldText(b);
    gboolean same    = !strcmp(foldedA, foldedB);

    g_free(foldedA);
    g_free(foldedB);
    return(same);
}

/**
 * \brief  Decides whether a stored value is suggested for what has
 *         been typed so far. Every word typed must match the start of
 *         a word in the value, ignoring case and accents, so "riv"
 *         finds "Chateau de la Riviere" and "cuvee" finds "Cuvée". A
 *         value that is exactly what has been typed is not suggested.
 * \param[in] completion  The text box's completion
 * \param[in] key         What has been typed, case-folded
 * \param[in] iter        The stored value
 * \param[in] data        Unused
 * \return  TRUE to suggest the value
 */
static gboolean MatchValue(GtkEntryCompletion *completion, const char *key,
                           GtkTreeIter *iter, gpointer data)
{
    GtkTreeModel *model = gtk_entry_completion_get_model(completion);
    char         *plain = g_str_to_ascii(key, NULL); /* Typed accents */
    char         *value = NULL;
    gboolean      match = FALSE;

    (void)data;
    gtk_tree_model_get(model, iter, 0, &value, -1);
    if((value != NULL) && (*key != '\0'))
        match = !SameText(key, value) &&
                (g_str_match_string(key, value, TRUE) ||
                 g_str_match_string(plain, value, TRUE));

    g_free(value);
    g_free(plain);
    return(match);
}

/**
 * \brief  Tests whether a field's text is already in its pull-down.
 * \param[in] form   The form
 * \param[in] index  Which field
 * \param[in] text   The text
 * \return  TRUE if the pull-down has it, ignoring case
 */
static gboolean IsKnownValue(Form *form, int index, const char *text)
{
    GtkTreeModel *model = gtk_combo_box_get_model(
                                       GTK_COMBO_BOX(form->combos[index]));
    GtkTreeIter   iter;
    gboolean      more  = gtk_tree_model_get_iter_first(model, &iter);
    gboolean      known = FALSE;

    while(more && !known)
    {
        char *value = NULL;

        gtk_tree_model_get(model, &iter, 0, &value, -1);
        known = (value != NULL) && SameText(text, value);
        g_free(value);
        more  = gtk_tree_model_iter_next(model, &iter);
    }
    return(known);
}

/**
 * \brief  Marks a field chosen from a lookup table (e.g. Producer) when
 *         its text is not in the database yet, so a mistyped name is
 *         noticed before it is added as a new one.
 * \param[in] form   The form
 * \param[in] index  Which field
 */
static void MarkNewValue(Form *form, int index)
{
    GtkEntry   *entry = FieldEntry(form, index);
    const char *text  = gtk_entry_get_text(entry);
    char       *tip   = NULL;
    char       *name  = NULL;

    if((form->spec->fields[index].table == NULL) ||
       (form->combos[index] == NULL))
        return;

    name = g_strstrip(g_strdup(text));
    if((*name == '\0') || IsKnownValue(form, index, name))
    {
        gtk_entry_set_icon_from_icon_name(entry, GTK_ENTRY_ICON_SECONDARY,
                                          NULL);
    }
    else
    {
        tip = g_strdup_printf("New: \"%s\" is not in the database yet, "
                              "so Submit will add it.", name);
        gtk_entry_set_icon_from_icon_name(entry, GTK_ENTRY_ICON_SECONDARY,
                                          NEW_VALUE_ICON);
        gtk_entry_set_icon_tooltip_text(entry, GTK_ENTRY_ICON_SECONDARY,
                                        tip);
    }
    g_free(tip);
    g_free(name);
}

/**
 * \brief  Called whenever a field's text changes. Marks a new name, and
 *         once the form has been submitted, a change means the fields
 *         no longer show the wine just added, so Submit is allowed
 *         again.
 * \param[in] editable  The text box that changed
 * \param[in] data      The form
 */
static void OnFieldChanged(GtkEditable *editable, gpointer data)
{
    Form *form = data;

    MarkNewValue(form, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(editable),
                                                         "field-index")));
    if(form->filling || !form->added)
        return;

    form->added = FALSE;
    gtk_widget_set_sensitive(form->submit, TRUE);
    MessageShow(form->message, MESSAGE_PLAIN,
                "Changed since it was added: Submit adds it as "
                "another wine.");
}

/**
 * \brief  Makes the combo box for one field: a pull-down of earlier
 *         values plus a text box for a new one, which suggests
 *         matching values while typing.
 * \param[in] form   The form
 * \param[in] index  Which field
 * \return  The combo box
 */
static GtkWidget *MakeFieldWidget(Form *form, int index)
{
    const Field        *field = &form->spec->fields[index];
    GtkWidget          *combo = gtk_combo_box_text_new_with_entry();
    GtkEntry           *entry = GTK_ENTRY(gtk_bin_get_child(GTK_BIN(combo)));
    GtkEntryCompletion *completion = gtk_entry_completion_new();
    int                 length;

    /* Suggest matching values from the pull-down while typing, even
       when only one matches */
    gtk_entry_completion_set_model(completion,
                        gtk_combo_box_get_model(GTK_COMBO_BOX(combo)));
    gtk_entry_completion_set_text_column(completion, 0);
    gtk_entry_completion_set_match_func(completion, MatchValue, NULL, NULL);
    gtk_entry_completion_set_popup_single_match(completion, TRUE);
    gtk_entry_set_completion(entry, completion);
    g_object_unref(completion);

    /* Do not allow more text than the column holds */
    length = DbTextLength(form->conn, form->spec, field);
    if(length > 0)
        gtk_entry_set_max_length(entry, length);
    gtk_entry_set_width_chars(entry, (length > 0) ?
                              MIN(length, FORM_MAX_WIDTH_CHARS) : 12);

    gtk_widget_set_tooltip_text(combo, field->hint);
    gtk_widget_set_hexpand(combo, TRUE);
    g_object_set_data(G_OBJECT(entry), "field-index",
                      GINT_TO_POINTER(index));
    g_signal_connect(entry, "changed", G_CALLBACK(OnFieldChanged), form);
    return(combo);
}

/**
 * \brief  Lays out a label and a combo box for every field.
 * \param[in] form  The form
 * \return  The grid holding them
 */
static GtkWidget *BuildFieldGrid(Form *form)
{
    GtkWidget *grid = gtk_grid_new();
    int        i;

    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);

    for(i = 0; i < form->spec->nFields; i++)
    {
        const Field *field = &form->spec->fields[i];
        char        *text  = g_strdup_printf("%s%s", field->label,
                                             field->required ? " *" : "");
        GtkWidget   *label = gtk_label_new(text);

        form->combos[i] = MakeFieldWidget(form, i);
        gtk_label_set_xalign(GTK_LABEL(label), 1.0);
        gtk_label_set_mnemonic_widget(GTK_LABEL(label), form->combos[i]);
        gtk_grid_attach(GTK_GRID(grid), label, 0, i, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), form->combos[i], 1, i, 1, 1);
        g_free(text);
    }
    return(grid);
}

/**
 * \brief  Makes the text describing a row that was added, from the
 *         fields named in the FormSpec's describe string.
 * \param[in] form   The form
 * \param[in] texts  The text of each field
 * \return  The description, e.g. "Sipp, Pinot Noir, 2014"; free it
 *          with g_free()
 */
static char *DescribeRow(Form *form, char **texts)
{
    char   **labels = g_strsplit(form->spec->describe, ",", -1);
    GString *result = g_string_new(NULL);
    int      i, j;

    for(i = 0; labels[i] != NULL; i++)
    {
        for(j = 0; j < form->spec->nFields; j++)
        {
            if(strcmp(labels[i], form->spec->fields[j].label) ||
               (*texts[j] == '\0'))
                continue;
            g_string_append_printf(result, "%s%s",
                                   result->len ? ", " : "", texts[j]);
        }
    }

    g_strfreev(labels);
    return(g_string_free(result, FALSE));
}

/**
 * \brief  Gets the trimmed text of every field.
 * \param[in] form  The form
 * \return  The texts in field order, NULL-terminated; free them with
 *          g_strfreev()
 */
static char **GetTexts(Form *form)
{
    char **texts = g_new0(char *, form->spec->nFields + 1);
    int    i;

    for(i = 0; i < form->spec->nFields; i++)
    {
        texts[i] = g_strdup(gtk_entry_get_text(FieldEntry(form, i)));
        g_strstrip(texts[i]);
    }
    return(texts);
}

/**
 * \brief  Called when Submit is pressed: adds the row to the database
 *         and says so, leaving the fields filled in.
 * \param[in] button  The Submit button
 * \param[in] data    The form
 */
static void OnSubmit(GtkButton *button, gpointer data)
{
    Form    *form     = data;
    char   **texts    = GetTexts(form);
    GString *error    = g_string_new(NULL);
    int      newKey   = 0;
    int      badField = -1;

    (void)button;
    if(DbAddRow(form->conn, form->spec, (const char * const *)texts,
                &newKey, &badField, error))
    {
        char *what = DescribeRow(form, texts);
        char *text = g_strdup_printf("Added %s %d to the database: %s.",
                                     form->spec->noun, newKey, what);

        FillAllLists(form);
        form->added = TRUE;
        gtk_widget_set_sensitive(form->submit, FALSE);
        MessageShow(form->message, MESSAGE_SUCCESS, text);
        g_free(text);
        g_free(what);
    }
    else
    {
        MessageShow(form->message, MESSAGE_ERROR, error->str);
        if(badField >= 0)
            gtk_widget_grab_focus(GTK_WIDGET(FieldEntry(form, badField)));
    }

    g_string_free(error, TRUE);
    g_strfreev(texts);
}

/**
 * \brief  Empties every field, or (if useDefaults is TRUE) puts each
 *         field's default value (set on the Config tab) in its box and
 *         empties the boxes that have none.
 * \param[in] form         The form
 * \param[in] useDefaults  TRUE to fill in the default values
 */
static void FillFields(Form *form, gboolean useDefaults)
{
    int i;

    form->filling = TRUE;
    for(i = 0; i < form->spec->nFields; i++)
    {
        char *value = useDefaults ?
                      ConfigDefault(form->config, form->spec->title,
                                    form->spec->fields[i].label) : NULL;

        gtk_entry_set_text(FieldEntry(form, i), value ? value : "");
        g_free(value);
    }
    form->filling = FALSE;
}

/**
 * \brief  Starts a new wine: empties the fields or puts back the
 *         defaults, and allows Submit again.
 * \param[in] form         The form
 * \param[in] useDefaults  TRUE to fill in the default values
 */
static void StartAgain(Form *form, gboolean useDefaults)
{
    FillFields(form, useDefaults);
    form->added = FALSE;
    gtk_widget_set_sensitive(form->submit, TRUE);
    MessageShow(form->message, MESSAGE_PLAIN, "");
    gtk_widget_grab_focus(GTK_WIDGET(FieldEntry(form, 0)));
}

/**
 * \brief  Called when Clear is pressed: empties every field, ready for
 *         the next wine.
 * \param[in] button  The Clear button (unused)
 * \param[in] data    The form
 */
static void OnClear(GtkButton *button, gpointer data)
{
    (void)button;
    StartAgain(data, FALSE);
}

/**
 * \brief  Called when Reset is pressed: puts back the default values
 *         set on the Config tab (and empties the other fields), ready
 *         for the next wine.
 * \param[in] button  The Reset button (unused)
 * \param[in] data    The form
 */
static void OnReset(GtkButton *button, gpointer data)
{
    (void)button;
    StartAgain(data, TRUE);
}

/**
 * \brief  Makes the Exit button, the message line, and the Reset, Clear
 *         and Submit buttons.
 * \param[in] form  The form
 * \return  A box holding them
 */
static GtkWidget *BuildButtonRow(Form *form)
{
    GtkWidget *box   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *clear = gtk_button_new_with_mnemonic("_Clear");
    GtkWidget *reset = gtk_button_new_with_mnemonic("_Reset");

    form->message = MessageNew();

    form->submit = gtk_button_new_with_mnemonic("_Submit");
    gtk_style_context_add_class(gtk_widget_get_style_context(form->submit),
                                GTK_STYLE_CLASS_SUGGESTED_ACTION);
    g_signal_connect(form->submit, "clicked", G_CALLBACK(OnSubmit), form);
    g_signal_connect(clear, "clicked", G_CALLBACK(OnClear), form);
    g_signal_connect(reset, "clicked", G_CALLBACK(OnReset), form);
    gtk_widget_set_tooltip_text(clear, "Empty every field");
    gtk_widget_set_tooltip_text(reset, "Put back the defaults set on the "
                                "Config tab");

    gtk_box_pack_start(GTK_BOX(box), ExitButtonNew(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), form->message, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(box), form->submit, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(box), clear, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(box), reset, FALSE, FALSE, 0);
    return(box);
}

/**
 * \brief  Called when Save is pressed on an edit form: writes the
 *         changes to the database, then calls the FormDone function.
 * \param[in] button  The Save button (unused)
 * \param[in] data    The form
 */
static void OnSave(GtkButton *button, gpointer data)
{
    Form    *form     = data;
    char   **texts    = GetTexts(form);
    GString *error    = g_string_new(NULL);
    int      badField = -1;

    (void)button;
    if(DbUpdateRow(form->conn, form->spec, form->key,
                   (const char * const *)texts, &badField, error))
    {
        char *what = DescribeRow(form, texts);
        char *text = g_strdup_printf("Saved the changes to %s %d: %s.",
                                     form->spec->noun, form->key, what);

        form->done(form->doneData, form->key, text);
        g_free(text);
        g_free(what);
    }
    else
    {
        MessageShow(form->message, MESSAGE_ERROR, error->str);
        if(badField >= 0)
            gtk_widget_grab_focus(GTK_WIDGET(FieldEntry(form, badField)));
    }
    g_string_free(error, TRUE);
    g_strfreev(texts);
}

/**
 * \brief  Called when Cancel is pressed on an edit form: drops any
 *         changes and calls the FormDone function.
 * \param[in] button  The Cancel button (unused)
 * \param[in] data    The form
 */
static void OnCancel(GtkButton *button, gpointer data)
{
    Form *form = data;

    (void)button;
    form->done(form->doneData, form->key, NULL);
}

/**
 * \brief  Makes the Exit button, the message line, and the Cancel and
 *         Save buttons of an edit form.
 * \param[in] form  The form
 * \return  A box holding them
 */
static GtkWidget *BuildEditButtonRow(Form *form)
{
    GtkWidget *box    = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *cancel = gtk_button_new_with_mnemonic("_Cancel");

    form->message = MessageNew();
    form->submit  = gtk_button_new_with_mnemonic("_Save");
    gtk_style_context_add_class(gtk_widget_get_style_context(form->submit),
                                GTK_STYLE_CLASS_SUGGESTED_ACTION);
    g_signal_connect(form->submit, "clicked", G_CALLBACK(OnSave), form);
    g_signal_connect(cancel, "clicked", G_CALLBACK(OnCancel), form);
    gtk_widget_set_tooltip_text(cancel, "Go back to the list without "
                                "saving");
    gtk_widget_set_tooltip_text(form->submit, "Save the changes and go "
                                "back to the list");

    gtk_box_pack_start(GTK_BOX(box), ExitButtonNew(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), form->message, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(box), form->submit, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(box), cancel, FALSE, FALSE, 0);
    return(box);
}

/**
 * \brief  Makes the area holding the fields tall enough to show them
 *         all, unless that would not fit on the screen, in which case
 *         they scroll.
 * \param[in] scroll  The scrolled window holding the fields
 * \param[in] grid    The fields
 */
static void SizeFieldArea(GtkWidget *scroll, GtkWidget *grid)
{
    GdkDisplay  *display = gdk_display_get_default();
    GdkMonitor  *monitor = NULL;
    GdkRectangle area    = { 0, 0, 0, FORM_FALLBACK_SCREEN_HEIGHT };
    int          natural = 0;
    int          limit;

    if(display != NULL)
        monitor = gdk_display_get_primary_monitor(display);
    if((monitor == NULL) && (display != NULL))
        monitor = gdk_display_get_monitor(display, 0);
    if(monitor != NULL)
        gdk_monitor_get_workarea(monitor, &area);
    if(area.height <= 0)                  /* Monitor size not known */
        area.height = FORM_FALLBACK_SCREEN_HEIGHT;

    gtk_widget_show_all(grid);           /* Hidden widgets have no size */
    gtk_widget_get_preferred_height(grid, NULL, &natural);
    limit = (int)(area.height * FORM_MAX_SCREEN_FRACTION);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll),
                                               MIN(natural, limit));
}

/**
 * \brief  Builds a form: a row for each field, and the message line and
 *         buttons.
 * \param[in] form     The form, with spec and conn set
 * \param[in] editing  TRUE for an edit form, FALSE for one adding rows
 * \return  A widget holding the whole form
 */
static GtkWidget *FormBuild(Form *form, gboolean editing)
{
    GtkWidget *box     = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *scroll  = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *grid    = NULL;

    form->combos = g_new0(GtkWidget *, form->spec->nFields);
    g_object_set_data_full(G_OBJECT(box), "form", form, FormFree);

    /* Scroll the fields only if the window is too short for them */
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    grid = BuildFieldGrid(form);
    gtk_container_add(GTK_CONTAINER(scroll), grid);
    gtk_widget_set_vexpand(scroll, TRUE);

    gtk_container_set_border_width(GTK_CONTAINER(box), 18);
    if(editing)
    {
        form->heading = gtk_label_new(NULL);
        gtk_label_set_xalign(GTK_LABEL(form->heading), 0.0);
        gtk_label_set_ellipsize(GTK_LABEL(form->heading),
                                PANGO_ELLIPSIZE_END);
        gtk_box_pack_start(GTK_BOX(box), form->heading, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), editing ? BuildEditButtonRow(form) :
                       BuildButtonRow(form), FALSE, FALSE, 0);

    FillAllLists(form);
    SizeFieldArea(scroll, grid);
    return(box);
}

/**
 * \brief  Builds a form for adding rows: a row for each field, filled
 *         in with any default values, and the message line and Reset,
 *         Clear and Submit buttons.
 * \param[in] spec    What the form holds
 * \param[in] conn    Database connection
 * \param[in] config  Settings (default values)
 * \return  A widget holding the whole form
 */
GtkWidget *FormNew(const FormSpec *spec, PGconn *conn,
                   const Config *config)
{
    Form      *form = g_new0(Form, 1);
    GtkWidget *box  = NULL;

    form->spec   = spec;
    form->conn   = conn;
    form->config = config;
    box = FormBuild(form, FALSE);
    FillFields(form, TRUE);
    return(box);
}

/**
 * \brief  Builds a form for changing a row: a row for each field, and
 *         the message line and Cancel and Save buttons. Fill it with
 *         FormEditLoad().
 * \param[in] spec  What the form holds
 * \param[in] conn  Database connection
 * \param[in] done  Called when Save has saved the changes, or Cancel is
 *                  pressed
 * \param[in] data  Passed to done
 * \return  A widget holding the whole form
 */
GtkWidget *FormEditNew(const FormSpec *spec, PGconn *conn, FormDone done,
                       gpointer data)
{
    Form *form = g_new0(Form, 1);

    form->spec     = spec;
    form->conn     = conn;
    form->done     = done;
    form->doneData = data;
    return(FormBuild(form, TRUE));
}

/**
 * \brief  Fills an edit form with a row from the database, ready to be
 *         changed.
 * \param[in]  widget  The form (from FormEditNew())
 * \param[in]  key     The row's key
 * \param[out] error   Set to the reason if it cannot be read
 * \return  TRUE if the row was read
 */
gboolean FormEditLoad(GtkWidget *widget, int key, GString *error)
{
    Form  *form  = g_object_get_data(G_OBJECT(widget), "form");
    char **texts = DbReadRow(form->conn, form->spec, key, error);
    char  *what  = NULL;
    char  *title = NULL;
    int    i;

    if(texts == NULL)
        return(FALSE);

    FillAllLists(form);                 /* names added since are known */
    form->key     = key;
    form->filling = TRUE;
    for(i = 0; i < form->spec->nFields; i++)
        gtk_entry_set_text(FieldEntry(form, i), texts[i]);
    form->filling = FALSE;

    what  = DescribeRow(form, texts);
    title = g_markup_printf_escaped("<b>Editing %s %d:</b> %s",
                                    form->spec->noun, key, what);
    gtk_label_set_markup(GTK_LABEL(form->heading), title);
    MessageShow(form->message, MESSAGE_PLAIN, "");
    gtk_widget_grab_focus(GTK_WIDGET(FieldEntry(form, 0)));

    g_free(title);
    g_free(what);
    g_strfreev(texts);
    return(TRUE);
}
