/**
 * \file   convert.c
 * \brief  Checks what was typed into each field and turns it into the
 *         column values stored in the database.
 *
 * Each converter follows the rules db/populate.pl uses for the same
 * column, so rows added here look like rows loaded from a CSV file.
 * To store a new kind of value, write a converter with the
 * FieldConverter signature and name it in forms.c.
 */

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "fields.h"

/** Latest drinking year stored when no end year is given. */
#define DRINK_NO_END "9999"

/**
 * \brief  Makes an empty column list.
 * \return The new list; free it with ColumnListFree()
 */
ColumnList *ColumnListNew(void)
{
    ColumnList *columns = g_new0(ColumnList, 1);

    columns->names  = g_ptr_array_new();
    columns->values = g_ptr_array_new_with_free_func(g_free);
    return(columns);
}

/**
 * \brief  Frees a column list and the values it holds.
 * \param[in] columns  The list (may be NULL)
 */
void ColumnListFree(ColumnList *columns)
{
    if(columns == NULL)
        return;

    g_ptr_array_free(columns->names, TRUE);
    g_ptr_array_free(columns->values, TRUE);
    g_free(columns);
}

/**
 * \brief  Adds a column and its value to a column list.
 * \param[in,out] columns  The list
 * \param[in]     name     Column name (must outlive the list)
 * \param[in]     value    Value as text; it is copied
 */
void ColumnListAdd(ColumnList *columns, const char *name, const char *value)
{
    g_ptr_array_add(columns->names, (gpointer)name);
    g_ptr_array_add(columns->values, g_strdup(value));
}

/**
 * \brief  Tests whether a string is a whole number, optionally signed.
 * \param[in] text  The string
 * \return  TRUE if it is a whole number that fits in an int
 */
static gboolean IsInteger(const char *text)
{
    char *end   = NULL;
    long  value = 0;

    if(*text == '\0')
        return(FALSE);

    value = strtol(text, &end, 10);
    return((*end == '\0') && (value >= -2147483647L) &&
           (value <= 2147483647L));
}

/**
 * \brief  Tests whether the first len characters of a string are a
 *         four-digit year, and that nothing follows if len is the
 *         whole string.
 * \param[in] text  The string
 * \param[in] len   How many characters to look at
 * \return  TRUE if they are four digits
 */
static gboolean IsYear(const char *text, size_t len)
{
    size_t i;

    if((len != 4) || (strlen(text) < len))
        return(FALSE);

    for(i = 0; i < len; i++)
    {
        if(!isdigit((unsigned char)text[i]))
            return(FALSE);
    }
    return(TRUE);
}

/**
 * \brief  Stores text as it was typed.
 *
 * See FieldConverter for the parameters. Text is always valid; its
 * length is limited by the text box.
 */
gboolean ConvertText(const Field *field, const char *text,
                     ColumnList *columns, GString *error)
{
    (void)error;
    ColumnListAdd(columns, field->column, text);
    return(TRUE);
}

/**
 * \brief  Stores a whole number. An empty field is stored as 0.
 *
 * See FieldConverter for the parameters.
 */
gboolean ConvertInteger(const Field *field, const char *text,
                        ColumnList *columns, GString *error)
{
    if(*text == '\0')
        text = "0";

    if(!IsInteger(text))
    {
        g_string_printf(error, "%s must be a whole number.", field->label);
        return(FALSE);
    }

    ColumnListAdd(columns, field->column, text);
    return(TRUE);
}

/**
 * \brief  Stores an amount of money. A leading pound sign and commas
 *         are allowed; an empty field is stored as 0.
 *
 * See FieldConverter for the parameters.
 */
gboolean ConvertMoney(const Field *field, const char *text,
                      ColumnList *columns, GString *error)
{
    GString *digits = g_string_new(NULL);
    char    *end    = NULL;
    double   value  = 0.0;
    char     buffer[G_ASCII_DTOSTR_BUF_SIZE];

    /* Drop the pound sign and thousands separators */
    if(g_str_has_prefix(text, "£"))
        text += strlen("£");
    for(; *text != '\0'; text++)
    {
        if(*text != ',')
            g_string_append_c(digits, *text);
    }

    if(digits->len != 0)
        value = g_ascii_strtod(digits->str, &end);

    if(((digits->len != 0) && (*end != '\0')) || (value < 0.0))
    {
        g_string_printf(error, "%s must be an amount in pounds, "
                        "e.g. 12.50.", field->label);
        g_string_free(digits, TRUE);
        return(FALSE);
    }

    g_ascii_formatd(buffer, sizeof(buffer), "%.2f", value);
    ColumnListAdd(columns, field->column, buffer);
    g_string_free(digits, TRUE);
    return(TRUE);
}

/**
 * \brief  Stores a vintage as populate.pl does: a year as itself, NV
 *         (or ? or nothing) as 0, and a non-vintage wine bought in a
 *         known year, written [2010] or (2010), as -2010.
 *
 * See FieldConverter for the parameters.
 */
gboolean ConvertVintage(const Field *field, const char *text,
                        ColumnList *columns, GString *error)
{
    size_t len = strlen(text);
    char   year[8];

    if((len == 0) || !g_ascii_strcasecmp(text, "NV") || !strcmp(text, "?"))
    {
        ColumnListAdd(columns, field->column, "0");
        return(TRUE);
    }

    if(IsYear(text, len))
    {
        ColumnListAdd(columns, field->column, text);
        return(TRUE);
    }

    if((len == 6) && IsYear(text + 1, 4) &&
       (((text[0] == '[') && (text[5] == ']')) ||
        ((text[0] == '(') && (text[5] == ')'))))
    {
        g_snprintf(year, sizeof(year), "-%.4s", text + 1);
        ColumnListAdd(columns, field->column, year);
        return(TRUE);
    }

    g_string_printf(error, "%s must be a year (2016), NV, or [2016] "
                    "for an NV wine bought in 2016.", field->label);
    return(FALSE);
}

/**
 * \brief  Stores a drinking window as populate.pl does. The text goes
 *         in the field's column with spaces removed, and the years go
 *         in drink_from and drink_to: 2020-2030 is 2020 to 2030,
 *         2020- is 2020 onwards and -2030 (or 2030) is until 2030.
 *         Anything else (e.g. "Now") is kept as text, with no limits.
 *
 * See FieldConverter for the parameters.
 */
gboolean ConvertDrink(const Field *field, const char *text,
                      ColumnList *columns, GString *error)
{
    GString *drink = g_string_new(NULL);
    char     from[8] = "0";
    char     to[8]   = DRINK_NO_END;
    const char *s;
    size_t   len;

    (void)error;
    for(; *text != '\0'; text++)          /* Remove white space */
    {
        if(!isspace((unsigned char)*text))
            g_string_append_c(drink, *text);
    }
    s   = drink->str;
    len = drink->len;

    if((len == 9) && IsYear(s, 4) && (s[4] == '-') && IsYear(s + 5, 4))
    {
        g_snprintf(from, sizeof(from), "%.4s", s);
        g_snprintf(to,   sizeof(to),   "%.4s", s + 5);
    }
    else if((len == 5) && IsYear(s, 4) && (s[4] == '-'))
    {
        g_snprintf(from, sizeof(from), "%.4s", s);
    }
    else if(((len == 5) && (s[0] == '-') && IsYear(s + 1, 4)) ||
            ((len == 4) && IsYear(s, 4)))
    {
        g_snprintf(to, sizeof(to), "%.4s", s + len - 4);
    }

    ColumnListAdd(columns, field->column, s);
    ColumnListAdd(columns, "drink_from", from);
    ColumnListAdd(columns, "drink_to", to);
    g_string_free(drink, TRUE);
    return(TRUE);
}

/**
 * \brief  Gives today's date, e.g. 2026-12-21, for a column filled in
 *         automatically when a row is added.
 * \return The date; free it with g_free()
 */
char *AutoToday(void)
{
    GDateTime *now  = g_date_time_new_now_local();
    char      *date = g_date_time_format(now, "%Y-%m-%d");

    g_date_time_unref(now);
    return(date);
}
