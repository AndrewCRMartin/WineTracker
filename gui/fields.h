/**
 * \file   fields.h
 * \brief  Describes the fields on a form and how each one is stored.
 *
 * Everything the program knows about the database layout lives in a
 * table of Field structures (see forms.c). The form, the pull-down
 * lists, the checks and the INSERT statement are all built from that
 * table, so adding a field or a lookup table means adding one line
 * there rather than writing new code.
 */

#ifndef FIELDS_H
#define FIELDS_H

#include <glib.h>

/** The column names and values that will go into one new row. */
typedef struct
{
    GPtrArray *names;   /**< Column names (const char *, not owned)    */
    GPtrArray *values;  /**< Column values as text (char *, owned)     */
} ColumnList;

/** One field on a form (described below). */
typedef struct Field Field;

/**
 * \brief  Turns the text typed into a field into one or more columns.
 *
 * \param[in]  field    The field being stored
 * \param[in]  text     The text, already trimmed (for a lookup field,
 *                      the ID found in the lookup table)
 * \param[out] columns  Column names and values are appended here
 * \param[out] error    Set to a message for the user if the text is
 *                      not valid
 * \return     TRUE if the text was valid
 */
typedef gboolean (*FieldConverter)(const Field *field, const char *text,
                                   ColumnList *columns, GString *error);

/** One field on a form. */
struct Field
{
    const char     *label;    /**< Text shown beside the field          */
    const char     *column;   /**< Column in the form's main table      */
    const char     *table;    /**< Lookup table holding the text, or
                                   NULL if the text is stored in column */
    const char     *key;      /**< Primary key of the lookup table      */
    const char     *name;     /**< Text column of the lookup table      */
    FieldConverter  convert;  /**< Checks the text and makes columns    */
    const char     *show;     /**< SQL showing a stored value as text
                                   in the pull-down, or NULL for the
                                   trimmed column itself                */
    gboolean        required; /**< TRUE if the field may not be empty   */
    const char     *hint;     /**< Tooltip explaining what to type      */
};

/**
 * \brief  Makes the value of a column that is filled in automatically.
 * \return The value as text; free it with g_free()
 */
typedef char *(*AutoValue)(void);

/** A column filled in automatically, not shown on the form. */
typedef struct
{
    const char *column;   /**< Column in the form's main table   */
    AutoValue   value;    /**< Makes its value                   */
} AutoColumn;

/** A form: a set of fields that together make one row of a table. */
typedef struct
{
    const char       *title;    /**< Title of the form's tab           */
    const char       *table;    /**< Table a new row is added to       */
    const char       *key;      /**< Its integer primary key           */
    const char       *noun;     /**< What one row is, e.g. "wine"      */
    const char       *describe; /**< Fields named in the "added"
                                     message, as labels separated by
                                     commas                            */
    const Field      *fields;   /**< The fields, in the order shown    */
    int               nFields;  /**< How many fields there are         */
    const AutoColumn *autos;    /**< Columns filled in automatically   */
    int               nAutos;   /**< How many there are                */
} FormSpec;

/** SQL showing a stored vintage as it is typed: 0 is NV, and -2010 is
    [2010], an NV wine bought in 2010. */
#define SHOW_VINTAGE                                                    \
    "CASE WHEN vintage = 0 THEN 'NV' "                                  \
    "WHEN vintage < 0 THEN '[' || CAST(-vintage AS TEXT) || ']' "       \
    "ELSE CAST(vintage AS TEXT) END"

/* The form for adding a wine, and every field of a wine (forms.c) */
extern const FormSpec gWineForm;
const FormSpec *FullWineForm(void);

/* Column lists (convert.c) */
ColumnList *ColumnListNew(void);
void        ColumnListFree(ColumnList *columns);
void        ColumnListAdd(ColumnList *columns, const char *name,
                          const char *value);

/* Converters (convert.c) */
gboolean ConvertText(const Field *field, const char *text,
                     ColumnList *columns, GString *error);
gboolean ConvertInteger(const Field *field, const char *text,
                        ColumnList *columns, GString *error);
gboolean ConvertMoney(const Field *field, const char *text,
                      ColumnList *columns, GString *error);
gboolean ConvertVintage(const Field *field, const char *text,
                        ColumnList *columns, GString *error);
gboolean ConvertDrink(const Field *field, const char *text,
                      ColumnList *columns, GString *error);
gboolean ConvertDate(const Field *field, const char *text,
                     ColumnList *columns, GString *error);

/* Automatic values (convert.c) */
char    *AutoToday(void);

#endif
