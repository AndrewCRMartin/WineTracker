/**
 * \file   csv.h
 * \brief  Reads a CSV (comma-separated values) file.
 */

#ifndef CSV_H
#define CSV_H

#include <glib.h>

/** One record (line) of a CSV file. */
typedef struct
{
    int        line;     /**< Line of the file it starts on        */
    GPtrArray *values;   /**< Its values (char *), trimmed          */
} CsvRecord;

GPtrArray *CsvRead(const char *path, GString *error);

#endif
