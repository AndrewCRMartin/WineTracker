/**
 * \file   csv.c
 * \brief  Reads a CSV (comma-separated values) file.
 *
 * Values are separated by commas and records by new lines (Unix,
 * Windows or old Mac). A value may be in double quotes, and must be if
 * it holds a comma, a quote or a new line; a quote inside quotes is
 * written twice (""). Spaces around each value are removed, and empty
 * lines are skipped. Files in UTF-8 (with or without a byte order mark)
 * or in Windows-1252, as older versions of Excel write, are read.
 */

#include <string.h>
#include "csv.h"

/** UTF-8 byte order mark, which some programs put at the start. */
#define BYTE_ORDER_MARK "\xEF\xBB\xBF"

/**
 * \brief  Frees a CsvRecord.
 * \param[in] data  The record
 */
static void CsvRecordFree(gpointer data)
{
    CsvRecord *record = data;

    g_ptr_array_unref(record->values);
    g_free(record);
}

/**
 * \brief  Reads the quoted part of a value, from just after its opening
 *         quote to just after its closing quote.
 * \param[in,out] pos    Where to read from; left after the closing quote
 * \param[in,out] line   Line number, counted on past new lines
 * \param[out]    value  The text is appended here
 * \return  FALSE if the file ends before the closing quote
 */
static gboolean ReadQuoted(const char **pos, int *line, GString *value)
{
    const char *p = *pos;

    for(; *p != '\0'; p++)
    {
        if(*p == '"')
        {
            if(p[1] != '"')
            {
                *pos = p + 1;
                return(TRUE);
            }
            p++;                  /* "" is one quote */
        }
        else if(*p == '\n')
        {
            (*line)++;
        }
        g_string_append_c(value, *p);
    }
    *pos = p;
    return(FALSE);
}

/**
 * \brief  Reads one value, and the comma or new line after it.
 * \param[in,out] pos    Where to read from; left at the next value
 * \param[in,out] line   Line number, counted on past new lines
 * \param[out]    last   TRUE if the value ends its record
 * \param[out]    error  Set if a quote is not closed
 * \return  The value, trimmed (free it with g_free()), or NULL on error
 */
static char *ReadValue(const char **pos, int *line, gboolean *last,
                       GString *error)
{
    GString    *value = g_string_new(NULL);
    const char *p;
    int         start = *line;

    while((**pos == ' ') || (**pos == '\t'))
        (*pos)++;
    if(**pos == '"')
    {
        (*pos)++;               /* past the opening quote */
        if(!ReadQuoted(pos, line, value))
        {
            g_string_printf(error, "Line %d: a quote (\") is not closed.",
                            start);
            g_string_free(value, TRUE);
            return(NULL);
        }
    }

    /* Anything unquoted, up to the comma or end of the line */
    for(p = *pos; (*p != '\0') && !strchr(",\r\n", *p); p++)
        g_string_append_c(value, *p);

    *last = (*p != ',');
    if(*p == ',')
        p++;
    else if(*p != '\0')
    {
        p += ((p[0] == '\r') && (p[1] == '\n')) ? 2 : 1;
        (*line)++;
    }
    *pos = p;
    return(g_strstrip(g_string_free(value, FALSE)));
}

/**
 * \brief  Splits the text of a CSV file into records.
 * \param[in]  text   The text, in UTF-8
 * \param[out] error  Set to the reason if the text is not valid CSV
 * \return  CsvRecords (free with g_ptr_array_unref()), or NULL
 */
static GPtrArray *CsvParse(const char *text, GString *error)
{
    GPtrArray *records = g_ptr_array_new_with_free_func(CsvRecordFree);
    int        line    = 1;

    if(g_str_has_prefix(text, BYTE_ORDER_MARK))
        text += strlen(BYTE_ORDER_MARK);

    while(*text != '\0')
    {
        CsvRecord *record = g_new0(CsvRecord, 1);
        gboolean   last   = FALSE;

        record->line   = line;
        record->values = g_ptr_array_new_with_free_func(g_free);
        while(!last)
        {
            char *value = ReadValue(&text, &line, &last, error);

            if(value == NULL)
            {
                CsvRecordFree(record);
                g_ptr_array_unref(records);
                return(NULL);
            }
            g_ptr_array_add(record->values, value);
        }

        /* An empty line is one empty value: skip it */
        if((record->values->len == 1) &&
           (*(char *)g_ptr_array_index(record->values, 0) == '\0'))
            CsvRecordFree(record);
        else
            g_ptr_array_add(records, record);
    }
    return(records);
}

/**
 * \brief  Reads a CSV file.
 * \param[in]  path   The file
 * \param[out] error  Set to the reason if it cannot be read
 * \return  CsvRecords, one per record in the file, the headings first
 *          (free with g_ptr_array_unref()), or NULL
 */
GPtrArray *CsvRead(const char *path, GString *error)
{
    GError    *gerror  = NULL;
    char      *text    = NULL;
    gsize      length  = 0;
    GPtrArray *records = NULL;

    if(!g_file_get_contents(path, &text, &length, &gerror))
    {
        g_string_printf(error, "%s", gerror->message);
        g_error_free(gerror);
        return(NULL);
    }

    /* Not UTF-8: read it as Windows-1252, as Excel writes */
    if((memchr(text, '\0', length) != NULL) ||
       !g_utf8_validate(text, (gssize)length, NULL))
    {
        char *utf8 = g_convert(text, (gssize)length, "UTF-8",
                               "WINDOWS-1252", NULL, NULL, NULL);
        g_free(text);
        text = utf8;
    }

    if(text == NULL)
        g_string_printf(error, "%s is not a text file.", path);
    else
        records = CsvParse(text, error);
    g_free(text);
    return(records);
}
