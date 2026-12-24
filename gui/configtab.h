/**
 * \file   configtab.h
 * \brief  The Config tab: change the settings in winemanager.conf.
 */

#ifndef CONFIGTAB_H
#define CONFIGTAB_H

#include <gtk/gtk.h>
#include <libpq-fe.h>
#include "config.h"

GtkWidget *ConfigTabNew(PGconn *conn, Config *config);
void       ConfigTabRow(GtkWidget *grid, int row, const char *text,
                        GtkWidget *widget, const char *after);
GtkWidget *ConfigTabSection(const char *title, GtkWidget *grid);

#endif
