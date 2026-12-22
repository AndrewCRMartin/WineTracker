/**
 * \file   import.c
 * \brief  The Import tab: adds the wines listed in a CSV file.
 *
 * The first row of the file holds the column headings, which may come
 * in any order and in any case. A heading is the label of a field on
 * the Add wine form (gWineForm in forms.c), so a new field there can
 * be imported at once, or of one of the fields only imported
 * (gExtraFields below, e.g. Date updated, which the Add wine form fills
 * in itself). A few other names are also accepted (gAliases below),
 * including Cases (12 bottles each) for Bottles and Case price (for 12
 * bottles) for Price. The buttons at the top say where the wines are
 * held, which is their status unless the file has a Status column. For
 * wine in bond the location is the merchant, so Location and Vendor
 * are each filled in from the other.
 *
 * When a file is chosen every wine in it is checked, and anything that
 * needs putting right is listed, with its line number. Import adds all
 * the wines as one transaction: if any of them fails, none is added.
 */

#include <math.h>
#include <string.h>
#include "import.h"
#include "csv.h"
#include "db.h"
#include "fields.h"
#include "message.h"

/** Size given to a wine with no size in the file: a 75cl bottle. */
#define DEFAULT_SIZE      "Bottle"

/** Problems listed before the rest are just counted. */
#define MAX_PROBLEMS      40

/** Marks a file column whose heading is not known. */
#define COLUMN_UNKNOWN    (-1)

/** Marks a file column with no heading. */
#define COLUMN_UNNAMED    (-2)

/** A Cases value within this of a whole number of bottles is rounded
    to it (1/12 of a case written as 0.08333 is 1 bottle). */
#define BOTTLE_TOLERANCE  0.1

/** Bottles in a case, for the Cases and Case price columns. */
#define BOTTLES_PER_CASE  12

/** Another heading accepted for a field. */
typedef struct
{
    const char *heading;  /**< The heading, e.g. "Number"            */
    const char *label;    /**< The field's label, e.g. "Bottles"     */
    double      scale;    /**< Each value is multiplied by this      */
} Alias;

/** Other headings accepted, as well as each field's own label. Names
    used by db/test.csv (populate.pl) are among them. A column of cases
    becomes bottles, and a price per case becomes a price per bottle. */
static const Alias gAliases[] =
{
    { "Wine",        "Wine name",     1.0                    },
    { "Number",      "Bottles",       1.0                    },
    { "Cases",       "Bottles",       BOTTLES_PER_CASE       },
    { "Year",        "Vintage",       1.0                    },
    { "Case price",  "Price",         1.0 / BOTTLES_PER_CASE },
    { "Bottle size", "Size",          1.0                    },
    { "Merchant",    "Vendor",        1.0                    },
    { "Scores",      "Score",         1.0                    },
    { "CPrice",      "Current price", 1.0                    },
    { "Updated",     "Date updated",  1.0                    },
};

/** Fields that can be imported but are not on the Add wine form. Each
    one's column, if the form fills it in itself (see gImportForm.autos),
    is filled in that way when the file leaves it empty. */
static const Field gExtraFields[] =
{
    { "Date updated", "updated", NULL, NULL, NULL, ConvertDate, NULL, FALSE,
      "When bought or updated: 13/5/21 (day first), 2021-05-13 or "
      "May 2021; stored as 2021-05-13" },
};

/** The fields imported: those of the Add wine form, then gExtraFields
    (made by BuildImportForm()). */
static FormSpec gImportForm;

/** What a column of the file holds. */
typedef struct
{
    int         field;    /**< Index of the field, or COLUMN_...      */
    double      scale;    /**< Its values are multiplied by this      */
    const char *heading;  /**< Its heading in the file                */
} FileColumn;

/** A button saying where the wines are held. */
typedef struct
{
    const char *label;    /**< Text on the button                    */
    glong       offset;   /**< Config member holding its status name */
} StatusChoice;

/** The buttons saying where the wines are held, in order. */
static const StatusChoice gStatuses[] =
{
    { "In _bond",           G_STRUCT_OFFSET(Config, bondStatus) },
    { "_Duty-paid storage", G_STRUCT_OFFSET(Config, paidStatus) },
    { "At _home",           G_STRUCT_OFFSET(Config, homeStatus) },
};

/** How many status buttons there are. */
#define N_STATUSES ((int)G_N_ELEMENTS(gStatuses))

/** Everything the tab needs to remember. */
typedef struct
{
    PGconn        *conn;      /**< Database connection               */
    const Config  *config;    /**< Settings (the status names)       */
    GtkWidget     *none;      /**< Hidden status button: none chosen */
    GtkWidget     *status[N_STATUSES]; /**< Status buttons           */
    GtkWidget     *chooser;   /**< Chooses the file                  */
    GtkTextBuffer *report;    /**< What was found in the file        */
    GtkWidget     *message;   /**< Message line                      */
    GtkWidget     *import;    /**< The Import button                 */
    GPtrArray     *rows;      /**< Each wine's text, one per field
                                   of gImportForm (char **)          */
    GArray        *lines;     /**< Line of the file of each wine     */
    char          *name;      /**< The file's name, for messages     */
    gboolean       ready;     /**< TRUE if the file can be imported  */
} Import;

/**
 * \brief  Frees the tab's data when the tab is destroyed.
 * \param[in] data  The Import structure
 */
static void ImportFree(gpointer data)
{
    Import *imp = data;

    g_object_unref(imp->none);
    if(imp->rows != NULL)
        g_ptr_array_unref(imp->rows);
    if(imp->lines != NULL)
        g_array_unref(imp->lines);
    g_free(imp->name);
    g_free(imp);
}

/**
 * \brief  Puts a heading in a form that can be compared: lower case,
 *         with spaces, underscores, hyphens and the like removed.
 * \param[in] heading  The heading
 * \return  The result (free it with g_free())
 */
static char *Normalise(const char *heading)
{
    char    *folded = g_utf8_casefold(heading, -1);
    GString *result = g_string_new(NULL);
    char    *p;

    for(p = folded; *p != '\0'; p = g_utf8_next_char(p))
    {
        gunichar c = g_utf8_get_char(p);

        if(g_unichar_isalnum(c))
            g_string_append_unichar(result, c);
    }
    g_free(folded);
    return(g_string_free(result, FALSE));
}

/**
 * \brief  Says whether two headings are the same, ignoring case,
 *         spaces and punctuation.
 * \param[in] a  One heading
 * \param[in] b  The other
 * \return  TRUE if they are the same
 */
static gboolean SameHeading(const char *a, const char *b)
{
    char    *na   = Normalise(a);
    char    *nb   = Normalise(b);
    gboolean same = !strcmp(na, nb);

    g_free(na);
    g_free(nb);
    return(same);
}

/**
 * \brief  Makes gImportForm, once: the Add wine form's fields followed
 *         by gExtraFields, and the form's automatic columns that are not
 *         among them.
 */
static void BuildImportForm(void)
{
    const int   nExtra = (int)G_N_ELEMENTS(gExtraFields);
    Field      *fields = NULL;
    AutoColumn *autos  = NULL;
    int         i, j, nAutos = 0;

    if(gImportForm.fields != NULL)
        return;
    fields = g_new0(Field, gWineForm.nFields + nExtra);
    autos  = g_new0(AutoColumn, gWineForm.nAutos + 1);
    memcpy(fields, gWineForm.fields, gWineForm.nFields * sizeof(Field));
    memcpy(fields + gWineForm.nFields, gExtraFields, sizeof(gExtraFields));

    for(i = 0; i < gWineForm.nAutos; i++)
    {
        gboolean imported = FALSE;

        for(j = 0; j < nExtra; j++)
            imported |= !strcmp(gExtraFields[j].column,
                                gWineForm.autos[i].column);
        if(!imported)
            autos[nAutos++] = gWineForm.autos[i];
    }

    gImportForm         = gWineForm;
    gImportForm.fields  = fields;
    gImportForm.nFields = gWineForm.nFields + nExtra;
    gImportForm.autos   = autos;
    gImportForm.nAutos  = nAutos;
}

/**
 * \brief  Finds the automatic value of a column the Add wine form fills
 *         in itself (e.g. today's date for Date updated).
 * \param[in] field  The field
 * \return  The function making its value, or NULL if it has none
 */
static AutoValue AutoFor(const Field *field)
{
    int i;

    for(i = 0; i < gWineForm.nAutos; i++)
        if(!strcmp(gWineForm.autos[i].column, field->column))
            return(gWineForm.autos[i].value);
    return(NULL);
}

/**
 * \brief  Finds an imported field by its label.
 * \param[in] label  The label
 * \return  Its index, or COLUMN_UNKNOWN
 */
static int FieldByLabel(const char *label)
{
    int i;

    for(i = 0; i < gImportForm.nFields; i++)
        if(!strcmp(gImportForm.fields[i].label, label))
            return(i);
    return(COLUMN_UNKNOWN);
}

/**
 * \brief  Works out what a column of the file holds from its heading.
 * \param[in]  heading  The heading
 * \param[out] column   What it holds: the field's index (or
 *                      COLUMN_UNNAMED or COLUMN_UNKNOWN),
 *                      and what its values are multiplied by
 */
static void FindField(const char *heading, FileColumn *column)
{
    guint i;

    column->heading = heading;
    column->scale   = 1.0;
    column->field   = (*heading == '\0') ? COLUMN_UNNAMED : COLUMN_UNKNOWN;
    for(i = 0; (column->field == COLUMN_UNKNOWN) &&
               (i < (guint)gImportForm.nFields); i++)
        if(SameHeading(heading, gImportForm.fields[i].label))
            column->field = (int)i;
    for(i = 0; (column->field == COLUMN_UNKNOWN) &&
               (i < G_N_ELEMENTS(gAliases)); i++)
        if(SameHeading(heading, gAliases[i].heading))
        {
            column->field = FieldByLabel(gAliases[i].label);
            column->scale = gAliases[i].scale;
        }
}

/**
 * \brief  Describes how a heading's values are scaled, e.g. "x 12".
 * \param[in] scale  What the values are multiplied by
 * \return  The description (free with g_free()), or "" if not scaled
 */
static char *DescribeScale(double scale)
{
    if(scale > 1.0)
        return(g_strdup_printf(" \u00d7 %g", scale));
    if(scale < 1.0)
        return(g_strdup_printf(" \u00f7 %g", 1.0 / scale));
    return(g_strdup(""));
}

/**
 * \brief  Gives the other headings accepted for a field, with how their
 *         values are scaled.
 * \param[in] field  The field
 * \return  They, separated by commas (free with g_free())
 */
static char *OtherHeadings(const Field *field)
{
    GString *text = g_string_new(NULL);
    guint    i;

    for(i = 0; i < G_N_ELEMENTS(gAliases); i++)
        if(!strcmp(gAliases[i].label, field->label))
        {
            char *scale = DescribeScale(gAliases[i].scale);

            g_string_append_printf(text, "%s%s%s", text->len ? ", " : "",
                                   gAliases[i].heading, scale);
            g_free(scale);
        }
    return(g_string_free(text, FALSE));
}

/**
 * \brief  Gives the status name of the status button chosen.
 * \param[in] imp  The tab
 * \return  The status name, or NULL if no button is chosen
 */
static const char *ChosenStatus(const Import *imp)
{
    int i;

    for(i = 0; i < N_STATUSES; i++)
        if(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(imp->status[i])))
            return(G_STRUCT_MEMBER(const char *, imp->config,
                                   gStatuses[i].offset));
    return(NULL);
}

/**
 * \brief  Says whether the page fills in a field that is empty in the
 *         file: the status from the buttons, the size, and the columns
 *         the Add wine form fills in itself.
 * \param[in] field  The field
 * \return  TRUE if it does
 */
static gboolean HasDefault(const Field *field)
{
    return(!strcmp(field->label, "Status") ||
           !strcmp(field->label, "Size") || (AutoFor(field) != NULL));
}

/**
 * \brief  Gives what the page fills in for a field that is empty in the
 *         file.
 * \param[in] imp    The tab
 * \param[in] field  The field
 * \return  The value (free it with g_free()), or NULL if there is none
 */
static char *DefaultFor(const Import *imp, const Field *field)
{
    AutoValue value = AutoFor(field);

    if(!strcmp(field->label, "Status"))
        return(g_strdup(ChosenStatus(imp)));
    if(!strcmp(field->label, "Size"))
        return(g_strdup(DEFAULT_SIZE));
    return((value != NULL) ? value() : NULL);
}

/**
 * \brief  Says what the help shows under "Needed?" for a field.
 * \param[in] field  The field
 * \return  The text
 */
static const char *NeededText(const Field *field)
{
    if(!strcmp(field->label, "Status"))
        return("No: the button above");
    if(!strcmp(field->label, "Size"))
        return("No: " DEFAULT_SIZE " (75cl)");
    if(AutoFor(field) != NULL)
        return("No: the day it is imported");
    return(field->required ? "Yes" : "No");
}

/**
 * \brief  Adds a problem with the file to the list of them, or (after
 *         MAX_PROBLEMS) just counts it.
 * \param[in,out] problems  The list
 * \param[in,out] count     How many problems there are
 * \param[in]     format    printf() format of the problem
 * \param[in]     ...       Its values
 */
static void AddProblem(GString *problems, int *count, const char *format,
                       ...)
{
    va_list args;

    if(++(*count) > MAX_PROBLEMS)
        return;
    va_start(args, format);
    g_string_append(problems, "  \u2022 ");
    g_string_append_vprintf(problems, format, args);
    g_string_append_c(problems, '\n');
    va_end(args);
}

/**
 * \brief  Works out which field each column of the file holds, from
 *         the headings, and checks that every needed field is there.
 * \param[in]     headings  The first record of the file
 * \param[out]    map       What each column holds
 * \param[in,out] problems  Problems found are added here
 * \param[in,out] count     How many problems there are
 */
static void MapHeadings(const CsvRecord *headings, FileColumn *map,
                        GString *problems, int *count)
{
    int  *seen = g_new0(int, gImportForm.nFields);
    guint i;

    for(i = 0; i < headings->values->len; i++)
    {
        int f;

        FindField(g_ptr_array_index(headings->values, i), &map[i]);
        f = map[i].field;

        if(f == COLUMN_UNKNOWN)
            AddProblem(problems, count, "Column %u: \"%s\" is not a "
                       "heading this page knows (see the list below).",
                       i + 1, map[i].heading);
        else if((f >= 0) && seen[f])
            AddProblem(problems, count, "Columns %d (%s) and %u (%s) both "
                       "give %s: keep only one.", seen[f],
                       map[seen[f] - 1].heading, i + 1, map[i].heading,
                       gImportForm.fields[f].label);
        else if(f >= 0)
            seen[f] = (int)i + 1;
    }

    for(i = 0; i < (guint)gImportForm.nFields; i++)
    {
        const Field *field  = &gImportForm.fields[i];
        char        *others = OtherHeadings(field);

        if(field->required && !seen[i] && !HasDefault(field))
            AddProblem(problems, count, "There is no %s column%s%s%s, and "
                       "it is needed.", field->label, *others ? " (or " : "",
                       others, *others ? ")" : "");
        g_free(others);
    }
    g_free(seen);
}

/**
 * \brief  Scales a value from a column such as Cases or Case price.
 * \param[in]     value     The value in the file
 * \param[in]     column    The column it is in
 * \param[in]     line      Line of the file it came from
 * \param[in,out] problems  Problems found are added here
 * \param[in,out] count     How many problems there are
 * \return  The scaled value (free with g_free()): a whole number for a
 *          whole-number field, otherwise to the penny; or NULL, with a
 *          problem added, if the value is not a number.
 */
static char *ScaleValue(const char *value, const FileColumn *column,
                        int line, GString *problems, int *count)
{
    const Field *field  = &gImportForm.fields[column->field];
    gboolean     whole  = (field->convert == ConvertInteger);
    GString     *digits = g_string_new(NULL);
    char        *end    = NULL;
    double       result;
    char         buffer[G_ASCII_DTOSTR_BUF_SIZE];

    /* Drop a pound sign, thousands separators and spaces */
    if(g_str_has_prefix(value, "\u00a3"))
        value += strlen("\u00a3");
    for(; *value != '\0'; value++)
        if((*value != ',') && (*value != ' '))
            g_string_append_c(digits, *value);
    result = g_ascii_strtod(digits->str, &end) * column->scale;

    if((digits->len == 0) || (*end != '\0') ||
       (whole && (fabs(result - round(result)) > BOTTLE_TOLERANCE)))
    {
        AddProblem(problems, count, "Line %d: %s must be a number%s.",
                   line, column->heading, whole ? " giving whole bottles"
                   : "");
        g_string_free(digits, TRUE);
        return(NULL);
    }
    g_ascii_formatd(buffer, sizeof(buffer), whole ? "%.0f" : "%.2f",
                    result);
    g_string_free(digits, TRUE);
    return(g_strdup(buffer));
}

/**
 * \brief  Sorts the values of one record of the file into the fields
 *         of the Add wine form.
 * \param[in]     record    The record
 * \param[in]     map       What each column holds
 * \param[in]     nColumns  How many columns have headings
 * \param[in,out] problems  Problems found are added here
 * \param[in,out] count     How many problems there are
 * \return  The text of each field, "" if the file has none (free it
 *          with g_strfreev())
 */
static char **SortValues(const CsvRecord *record, const FileColumn *map,
                         guint nColumns, GString *problems, int *count)
{
    char **texts = g_new0(char *, gImportForm.nFields + 1);
    guint  i;
    int    f;

    for(i = 0; i < record->values->len; i++)
    {
        const char *value = g_ptr_array_index(record->values, i);

        char       *scaled = NULL;

        if((i < nColumns) && (map[i].field >= 0) &&
           (map[i].scale != 1.0) && (*value != '\0'))
            scaled = ScaleValue(value, &map[i], record->line, problems,
                                count);

        if((i < nColumns) && (map[i].field >= 0))
            texts[map[i].field] = scaled ? scaled : g_strdup(value);
        else if((*value != '\0') && ((i >= nColumns) ||
                                     (map[i].field == COLUMN_UNNAMED)))
            AddProblem(problems, count, "Line %d: \"%s\" is in column %u, "
                       "which has no heading.", record->line, value, i + 1);
    }

    for(f = 0; f < gImportForm.nFields; f++)
        if(texts[f] == NULL)
            texts[f] = g_strdup("");
    return(texts);
}

/**
 * \brief  Checks the values of one wine: that needed ones are there,
 *         that none is too long for the database, and that numbers,
 *         money, vintages and so on make sense.
 * \param[in]     texts     The text of each field
 * \param[in]     present   Which fields have a column in the file (a
 *                          missing column is reported only once)
 * \param[in]     lengths   Longest text each field can hold, or 0
 * \param[in]     line      Line of the file it came from
 * \param[in,out] problems  Problems found are added here
 * \param[in,out] count     How many problems there are
 */
static void CheckWine(char **texts, const gboolean *present,
                      const int *lengths, int line, GString *problems,
                      int *count)
{
    GString *error = g_string_new(NULL);
    int      i;

    for(i = 0; i < gImportForm.nFields; i++)
    {
        const Field *field   = &gImportForm.fields[i];
        ColumnList  *columns = ColumnListNew();

        if(*texts[i] == '\0')
        {
            if(field->required && !HasDefault(field) && present[i])
                AddProblem(problems, count, "Line %d: %s is empty, and it "
                           "is needed.", line, field->label);
        }
        else if((lengths[i] > 0) &&
                (g_utf8_strlen(texts[i], -1) > lengths[i]))
        {
            AddProblem(problems, count, "Line %d: %s is longer than %d "
                       "characters.", line, field->label, lengths[i]);
        }
        else if((field->table == NULL) &&
                !field->convert(field, texts[i], columns, error))
        {
            AddProblem(problems, count, "Line %d: %s", line, error->str);
        }
        ColumnListFree(columns);
    }
    g_string_free(error, TRUE);
}

/**
 * \brief  Lists, for one lookup field, the names in the file that are
 *         not in the database yet (they are added when importing).
 * \param[in]     imp     The tab
 * \param[in]     index   Which field
 * \param[in,out] report  The list is added here
 */
static void ListNewNames(Import *imp, int index, GString *report)
{
    const Field *field = &gImportForm.fields[index];
    GString     *error = g_string_new(NULL);
    GPtrArray   *known = DbListValues(imp->conn, &gImportForm, field, error);
    GHashTable  *names = g_hash_table_new_full(g_str_hash, g_str_equal,
                                               g_free, NULL);
    GString     *found = g_string_new(NULL);
    guint        i;

    for(i = 0; (known != NULL) && (i < known->len); i++)
        g_hash_table_add(names, g_utf8_casefold(known->pdata[i], -1));

    for(i = 0; (known != NULL) && (i < imp->rows->len); i++)
    {
        const char *text   = ((char **)imp->rows->pdata[i])[index];
        char       *folded = g_utf8_casefold(text, -1);

        if((*text != '\0') && !g_hash_table_contains(names, folded))
        {
            g_string_append_printf(found, "%s%s", found->len ? ", " : "",
                                   text);
            g_hash_table_add(names, folded);  /* list it only once */
        }
        else
            g_free(folded);
    }

    if(found->len > 0)
        g_string_append_printf(report, "  \u2022 %s: %s\n", field->label,
                               found->str);
    if(known != NULL)
        g_ptr_array_unref(known);
    g_hash_table_unref(names);
    g_string_free(found, TRUE);
    g_string_free(error, TRUE);
}

/**
 * \brief  Writes the report on a file that is ready to import: the
 *         number of wines, the columns found and any new names.
 * \param[in]     imp       The tab
 * \param[in]     headings  The first record of the file
 * \param[in]     map       What each column holds
 * \param[in,out] report    The report is added here
 */
static void ReportReady(Import *imp, const CsvRecord *headings,
                        const FileColumn *map, GString *report)
{
    GString *names = g_string_new(NULL);
    gboolean first = TRUE;
    guint    i;

    g_string_append_printf(report, "%s holds %u wine%s, ready to import."
                           "\n\nColumns used:", imp->name, imp->rows->len,
                           (imp->rows->len == 1) ? "" : "s");
    for(i = 0; i < headings->values->len; i++)
        if(map[i].field >= 0)
        {
            char *scale = DescribeScale(map[i].scale);

            g_string_append_printf(report, "%s %s", first ? "" : ",",
                                   gImportForm.fields[map[i].field].label);
            if(map[i].scale != 1.0)
                g_string_append_printf(report, " (%s%s)", map[i].heading,
                                       scale);
            g_free(scale);
            first = FALSE;
        }
    g_string_append(report, ".\nWines with no Status in the file get the "
                    "one chosen above; wines with no Size are put in a "
                    DEFAULT_SIZE " (75cl). For wines in bond, the "
                    "merchant goes in both Location and Vendor, so a new "
                    "one is added to both.\n");

    for(i = 0; i < (guint)gImportForm.nFields; i++)
        if(gImportForm.fields[i].table != NULL)
            ListNewNames(imp, (int)i, names);
    if(names->len > 0)
        g_string_append_printf(report, "\nNew names, which will be added "
                               "(check them for mistakes):\n%s",
                               names->str);
    g_string_free(names, TRUE);
}

/**
 * \brief  Sorts every wine in the file into fields and checks it,
 *         keeping them in imp->rows and imp->lines.
 * \param[in]     imp       The tab
 * \param[in]     records   The records of the file, the headings first
 * \param[in]     map       What each column holds
 * \param[in,out] problems  Problems found are added here
 * \param[in,out] count     How many problems there are
 */
static void ReadWines(Import *imp, GPtrArray *records, const FileColumn *map,
                      GString *problems, int *count)
{
    const CsvRecord *headings = g_ptr_array_index(records, 0);
    gboolean        *present  = g_new0(gboolean, gImportForm.nFields);
    int             *lengths  = g_new0(int, gImportForm.nFields);
    guint            i;

    for(i = 0; i < headings->values->len; i++)
        if(map[i].field >= 0)
            present[map[i].field] = TRUE;
    for(i = 0; i < (guint)gImportForm.nFields; i++)
        lengths[i] = DbTextLength(imp->conn, &gImportForm,
                                  &gImportForm.fields[i]);

    imp->rows  = g_ptr_array_new_with_free_func((GDestroyNotify)g_strfreev);
    imp->lines = g_array_new(FALSE, FALSE, sizeof(int));
    for(i = 1; i < records->len; i++)
    {
        const CsvRecord *record = g_ptr_array_index(records, i);
        char           **texts  = SortValues(record, map,
                                              headings->values->len,
                                              problems, count);

        CheckWine(texts, present, lengths, record->line, problems, count);
        g_ptr_array_add(imp->rows, texts);
        g_array_append_val(imp->lines, record->line);
    }
    if(imp->rows->len == 0)
        AddProblem(problems, count, "There are no wines under the "
                   "headings.");
    g_free(present);
    g_free(lengths);
}

/**
 * \brief  Forgets the file read last, so that nothing can be imported
 *         until a file is chosen again.
 * \param[in] imp  The tab
 */
static void ForgetFile(Import *imp)
{
    if(imp->rows != NULL)
        g_ptr_array_unref(imp->rows);
    if(imp->lines != NULL)
        g_array_unref(imp->lines);
    imp->rows  = NULL;
    imp->lines = NULL;
    imp->ready = FALSE;
}

/**
 * \brief  Reads and checks a CSV file, and reports on it.
 * \param[in]  imp     The tab
 * \param[in]  path    The file
 * \param[out] report  What was found is written here
 * \return  TRUE if it can be imported
 */
static gboolean CheckFile(Import *imp, const char *path, GString *report)
{
    GString    *problems = g_string_new(NULL);
    GPtrArray  *records  = CsvRead(path, problems);
    int         count    = 0;
    FileColumn *map      = NULL;

    if((records != NULL) && (records->len > 0))
    {
        const CsvRecord *headings = g_ptr_array_index(records, 0);

        map = g_new0(FileColumn, headings->values->len);
        MapHeadings(headings, map, problems, &count);
        ReadWines(imp, records, map, problems, &count);
        if(count == 0)
            ReportReady(imp, headings, map, report);
    }
    else if(records != NULL)
        AddProblem(problems, &count, "The file is empty.");
    else
    {
        g_string_prepend(problems, "  \u2022 ");  /* why it can't be read */
        g_string_append_c(problems, '\n');
        count = 1;
    }

    if(count > 0)
    {
        g_string_append_printf(report, "%s cannot be imported until "
                               "this is put right:\n%s", imp->name,
                               problems->str);
        if(count > MAX_PROBLEMS)
            g_string_append_printf(report, "  ... and %d more.\n",
                                   count - MAX_PROBLEMS);
    }
    if(records != NULL)
        g_ptr_array_unref(records);
    g_free(map);
    g_string_free(problems, TRUE);
    return(count == 0);
}

/**
 * \brief  Lets Import be pressed only when a checked file and a status
 *         have been chosen, and says what is still needed.
 * \param[in] imp  The tab
 */
static void UpdateImport(Import *imp)
{
    gboolean status = (ChosenStatus(imp) != NULL);

    gtk_widget_set_sensitive(imp->import, imp->ready && status);
    if(imp->ready && !status)
        MessageShow(imp->message, MESSAGE_PLAIN, "Choose where the wines "
                    "are held, at the top.");
    else if(imp->ready)
        MessageShow(imp->message, MESSAGE_PLAIN, "");
}

/**
 * \brief  Called when a file is chosen: reads and checks it.
 * \param[in] button  The file chooser
 * \param[in] data    The tab
 */
static void OnFileSet(GtkFileChooserButton *button, gpointer data)
{
    Import  *imp    = data;
    char    *path   = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(button));
    GString *report = g_string_new(NULL);

    ForgetFile(imp);
    g_free(imp->name);
    imp->name = (path != NULL) ? g_path_get_basename(path) : g_strdup("");
    MessageShow(imp->message, MESSAGE_PLAIN, "");
    if(path != NULL)
        imp->ready = CheckFile(imp, path, report);
    if((path != NULL) && !imp->ready)
        MessageShow(imp->message, MESSAGE_ERROR, "The file has problems: "
                    "see the list above.");

    gtk_text_buffer_set_text(imp->report, report->str, -1);
    UpdateImport(imp);
    g_string_free(report, TRUE);
    g_free(path);
}

/**
 * \brief  Called when a status button is pressed.
 * \param[in] button  The button
 * \param[in] data    The tab
 */
static void OnStatusToggled(GtkToggleButton *button, gpointer data)
{
    if(gtk_toggle_button_get_active(button))
        UpdateImport(data);
}

/**
 * \brief  For a wine in bond, where the location is the merchant, fills
 *         in Location from Vendor or Vendor from Location if one of them
 *         is empty.
 * \param[in]     imp    The tab
 * \param[in,out] texts  The text of each field, its status filled in
 */
static void ShareMerchant(const Import *imp, char **texts)
{
    const int status   = FieldByLabel("Status");
    const int location = FieldByLabel("Location");
    const int vendor   = FieldByLabel("Vendor");

    if((status < 0) || (location < 0) || (vendor < 0) ||
       g_ascii_strcasecmp(texts[status], imp->config->bondStatus))
        return;

    if((*texts[location] == '\0') && (*texts[vendor] != '\0'))
    {
        g_free(texts[location]);
        texts[location] = g_strdup(texts[vendor]);
    }
    else if((*texts[vendor] == '\0') && (*texts[location] != '\0'))
    {
        g_free(texts[vendor]);
        texts[vendor] = g_strdup(texts[location]);
    }
}

/**
 * \brief  Adds every wine read from the file to the database, filling
 *         in the status, size and date where the file has none, and the
 *         merchant of a wine in bond.
 * \param[in]  imp       The tab
 * \param[out] firstKey  The first new wine's number
 * \param[out] error     Set to what went wrong, with the line
 * \return  TRUE if every wine was added
 */
static gboolean AddWines(Import *imp, int *firstKey, GString *error)
{
    guint     n     = imp->rows->len;
    char   ***rows  = g_new0(char **, n);
    int       badRow, badField;
    gboolean  ok;
    guint     i;
    int       f;

    for(i = 0; i < n; i++)
    {
        rows[i] = g_strdupv(imp->rows->pdata[i]);
        for(f = 0; f < gImportForm.nFields; f++)
        {
            char *fill = (*rows[i][f] == '\0') ?
                         DefaultFor(imp, &gImportForm.fields[f]) : NULL;

            if(fill != NULL)
            {
                g_free(rows[i][f]);
                rows[i][f] = fill;
            }
        }
        ShareMerchant(imp, rows[i]);
    }

    ok = DbAddRows(imp->conn, &gImportForm, (int)n,
                   (const char * const * const *)rows, firstKey, &badRow,
                   &badField, error);
    if(!ok && (badRow >= 0))
    {
        char *where = g_strdup_printf("Line %d: ",
                                      g_array_index(imp->lines, int, badRow));
        g_string_prepend(error, where);
        g_free(where);
    }

    for(i = 0; i < n; i++)
        g_strfreev(rows[i]);
    g_free(rows);
    return(ok);
}

/**
 * \brief  Gives the label of the status button chosen, without its
 *         mnemonic underscore.
 * \param[in] imp  The tab
 * \return  The label (free it with g_free()), or NULL if none is chosen
 */
static char *ChosenLabel(const Import *imp)
{
    int i;

    for(i = 0; i < N_STATUSES; i++)
        if(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(imp->status[i])))
        {
            char **parts = g_strsplit(gStatuses[i].label, "_", -1);
            char  *label = g_strjoinv("", parts);

            g_strfreev(parts);
            return(label);
        }
    return(NULL);
}

/**
 * \brief  Called when Import is pressed: asks the user to confirm, then
 *         adds the wines.
 * \param[in] button  The Import button
 * \param[in] data    The tab
 */
static void OnImport(GtkButton *button, gpointer data)
{
    Import  *imp      = data;
    GString *error    = g_string_new(NULL);
    char    *where    = ChosenLabel(imp);
    char    *ask      = g_strdup_printf("Import the %u wine%s in %s?\n\n"
                                        "Wines with no Status in the file "
                                        "are put %s (status \"%s\").",
                                        imp->rows->len,
                                        (imp->rows->len == 1) ? "" : "s",
                                        imp->name, where,
                                        ChosenStatus(imp));
    int      firstKey = 0;

    if(MessageConfirm(GTK_WIDGET(button), ask, "_Import"))
    {
        if(AddWines(imp, &firstKey, error))
        {
            char *done = g_strdup_printf("Imported %u wine%s from %s "
                                         "(numbers %d to %d).",
                                         imp->rows->len,
                                         (imp->rows->len == 1) ? "" : "s",
                                         imp->name, firstKey,
                                         firstKey + imp->rows->len - 1);

            MessageShow(imp->message, MESSAGE_SUCCESS, done);
            gtk_text_buffer_set_text(imp->report, done, -1);
            gtk_file_chooser_unselect_all(GTK_FILE_CHOOSER(imp->chooser));
            ForgetFile(imp);
            UpdateImport(imp);
            g_free(done);
        }
        else
        {
            g_string_prepend(error, "Nothing was imported. ");
            MessageShow(imp->message, MESSAGE_ERROR, error->str);
        }
    }
    g_free(ask);
    g_free(where);
    g_string_free(error, TRUE);
}

/**
 * \brief  Makes the row of buttons at the top saying where the wines
 *         are held. None is chosen at first, so that the user must
 *         choose.
 * \param[in] imp  The tab
 * \return  The row
 */
static GtkWidget *BuildStatusRow(Import *imp)
{
    GtkWidget *row    = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *linked = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *label  = gtk_label_new("Where the wines are held:");
    int        i;

    imp->none = g_object_ref_sink(gtk_radio_button_new(NULL));
    for(i = 0; i < N_STATUSES; i++)
    {
        const char *status = G_STRUCT_MEMBER(const char *, imp->config,
                                             gStatuses[i].offset);
        char       *tip    = g_strdup_printf("Wines with no Status in the "
                                             "file get the status \"%s\"",
                                             status);

        imp->status[i] = gtk_radio_button_new_with_mnemonic_from_widget(
                             GTK_RADIO_BUTTON(imp->none), gStatuses[i].label);
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(imp->status[i]), FALSE);
        gtk_widget_set_tooltip_text(imp->status[i], tip);
        g_signal_connect(imp->status[i], "toggled",
                         G_CALLBACK(OnStatusToggled), imp);
        gtk_box_pack_start(GTK_BOX(linked), imp->status[i], FALSE, FALSE, 0);
        g_free(tip);
    }
    gtk_style_context_add_class(gtk_widget_get_style_context(linked),
                                GTK_STYLE_CLASS_LINKED);

    gtk_box_pack_start(GTK_BOX(row), label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), linked, FALSE, FALSE, 0);
    return(row);
}

/**
 * \brief  Makes the row for choosing the file.
 * \param[in] imp  The tab
 * \return  The row
 */
static GtkWidget *BuildFileRow(Import *imp)
{
    GtkWidget     *row   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget     *label = gtk_label_new_with_mnemonic("CSV _file:");
    GtkFileFilter *csv   = gtk_file_filter_new();
    GtkFileFilter *all   = gtk_file_filter_new();

    imp->chooser = gtk_file_chooser_button_new("Choose a CSV file to "
                                               "import",
                                               GTK_FILE_CHOOSER_ACTION_OPEN);
    gtk_file_filter_set_name(csv, "CSV files");
    gtk_file_filter_add_pattern(csv, "*.[cC][sS][vV]");
    gtk_file_filter_set_name(all, "All files");
    gtk_file_filter_add_pattern(all, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(imp->chooser), csv);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(imp->chooser), all);
    g_signal_connect(imp->chooser, "file-set", G_CALLBACK(OnFileSet), imp);
    gtk_label_set_mnemonic_widget(GTK_LABEL(label), imp->chooser);

    gtk_box_pack_start(GTK_BOX(row), label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), imp->chooser, TRUE, TRUE, 0);
    return(row);
}

/**
 * \brief  Makes the box that reports on the file chosen.
 * \param[in] imp  The tab
 * \return  The box, in a scrolled window
 */
static GtkWidget *BuildReport(Import *imp)
{
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *view   = gtk_text_view_new();

    gtk_text_view_set_editable(GTK_TEXT_VIEW(view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(view), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view), 6);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(view), 6);
    imp->report = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
    gtk_text_buffer_set_text(imp->report, "Choose a CSV file, and it will "
                             "be checked before anything is imported.", -1);

    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll),
                                        GTK_SHADOW_IN);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll),
                                               140);
    gtk_container_add(GTK_CONTAINER(scroll), view);
    return(scroll);
}

/**
 * \brief  Adds a label to the grid of headings.
 * \param[in] grid    The grid
 * \param[in] text    The label's text (Pango markup)
 * \param[in] column  Its column
 * \param[in] row     Its row
 * \param[in] dim     TRUE to show it dimmed
 */
static void AddCell(GtkWidget *grid, const char *text, int column, int row,
                    gboolean dim)
{
    GtkWidget *label = gtk_label_new(NULL);

    gtk_label_set_markup(GTK_LABEL(label), text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    if(dim)
        gtk_style_context_add_class(gtk_widget_get_style_context(label),
                                    GTK_STYLE_CLASS_DIM_LABEL);
    gtk_grid_attach(GTK_GRID(grid), label, column, row, 1, 1);
}

/**
 * \brief  Adds a heading's row to the grid of headings.
 * \param[in] grid     The grid
 * \param[in] row      Its row
 * \param[in] heading  The heading
 * \param[in] others   Other headings accepted
 * \param[in] needed   Whether it is needed, or what is used without it
 * \param[in] hint     What to put in it
 */
static void AddHeadingRow(GtkWidget *grid, int row, const char *heading,
                          const char *others, const char *needed,
                          const char *hint)
{
    char *bold = g_markup_printf_escaped("<b>%s</b>", heading);
    char *also = g_markup_escape_text(others, -1);
    char *need = g_markup_escape_text(needed, -1);
    char *what = g_markup_escape_text(hint, -1);

    AddCell(grid, bold, 0, row, FALSE);
    AddCell(grid, also, 1, row, FALSE);
    AddCell(grid, need, 2, row, FALSE);
    AddCell(grid, what, 3, row, TRUE);
    g_free(bold);
    g_free(also);
    g_free(need);
    g_free(what);
}

/**
 * \brief  Makes the list of the column headings that can be used, with
 *         what goes in each.
 * \return  The list, in a scrolled window
 */
static GtkWidget *BuildHeadingsHelp(void)
{
    GtkWidget *grid   = gtk_grid_new();
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    int        i;

    AddCell(grid, "<b>Heading</b>", 0, 0, TRUE);
    AddCell(grid, "<b>Also accepted</b>", 1, 0, TRUE);
    AddCell(grid, "<b>Needed?</b>", 2, 0, TRUE);
    AddCell(grid, "<b>What to put</b>", 3, 0, TRUE);
    for(i = 0; i < gImportForm.nFields; i++)
    {
        const Field *field  = &gImportForm.fields[i];
        char        *others = OtherHeadings(field);

        AddHeadingRow(grid, i + 1, field->label, others, NeededText(field),
                      field->hint);
        g_free(others);
    }

    gtk_grid_set_row_spacing(GTK_GRID(grid), 4);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 18);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll),
                                               120);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_container_add(GTK_CONTAINER(scroll), grid);
    return(scroll);
}

/**
 * \brief  Makes the section explaining the file: the rules, and the
 *         list of headings.
 * \return  The section
 */
static GtkWidget *BuildHelp(void)
{
    GtkWidget *frame = gtk_frame_new("Column headings");
    GtkWidget *box   = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *rules = gtk_label_new(
        "The first row of the file holds the headings, in any order and "
        "in upper, lower or mixed case (spaces, underscores and hyphens in "
        "them don't matter). Values holding commas go in double quotes. "
        "Names not in the database yet (a new producer, say) are added. "
        "Every wine is checked first, and they are imported all "
        "together or not at all.");

    gtk_label_set_line_wrap(GTK_LABEL(rules), TRUE);
    gtk_label_set_xalign(GTK_LABEL(rules), 0.0);
    gtk_widget_set_margin_start(rules, 12);
    gtk_widget_set_margin_end(rules, 12);
    gtk_widget_set_margin_top(rules, 6);
    gtk_box_pack_start(GTK_BOX(box), rules, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), BuildHeadingsHelp(), TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(frame), box);
    return(frame);
}

/**
 * \brief  Makes the Exit button, the message line and the Import
 *         button.
 * \param[in] imp  The tab
 * \return  A box holding them
 */
static GtkWidget *BuildButtonRow(Import *imp)
{
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);

    imp->message = MessageNew();
    imp->import  = gtk_button_new_with_mnemonic("_Import");
    gtk_style_context_add_class(gtk_widget_get_style_context(imp->import),
                                GTK_STYLE_CLASS_SUGGESTED_ACTION);
    gtk_widget_set_sensitive(imp->import, FALSE);
    g_signal_connect(imp->import, "clicked", G_CALLBACK(OnImport), imp);

    gtk_box_pack_start(GTK_BOX(row), ExitButtonNew(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), imp->message, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(row), imp->import, FALSE, FALSE, 0);
    return(row);
}

/**
 * \brief  Builds the Import tab.
 * \param[in] conn    Database connection
 * \param[in] config  Settings (the status names)
 * \return  The tab's contents
 */
GtkWidget *ImportNew(PGconn *conn, const Config *config)
{
    Import    *imp = g_new0(Import, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);

    BuildImportForm();
    imp->conn   = conn;
    imp->config = config;
    imp->name   = g_strdup("");
    g_object_set_data_full(G_OBJECT(box), "import", imp, ImportFree);

    gtk_container_set_border_width(GTK_CONTAINER(box), 18);
    gtk_box_pack_start(GTK_BOX(box), BuildStatusRow(imp), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), BuildFileRow(imp), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), BuildReport(imp), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), BuildHelp(), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), BuildButtonRow(imp), FALSE, FALSE, 0);
    return(box);
}
