/**
 * \file   edit.h
 * \brief  The Edit tab: a list of every wine, and a form for changing
 *         the one clicked.
 */

#ifndef EDIT_H
#define EDIT_H

#include <gtk/gtk.h>
#include <libpq-fe.h>
#include "config.h"

GtkWidget *EditNew(PGconn *conn, const Config *config);

#endif
