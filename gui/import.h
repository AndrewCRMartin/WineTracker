/**
 * \file   import.h
 * \brief  The Import tab: adds the wines listed in a CSV file.
 */

#ifndef IMPORT_H
#define IMPORT_H

#include <gtk/gtk.h>
#include <libpq-fe.h>
#include "config.h"

GtkWidget *ImportNew(PGconn *conn, const Config *config);

#endif
