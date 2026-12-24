/**
 * \file   setuptab.h
 * \brief  The Setup tab: the database, the web site's settings and its
 *         logins.
 */

#ifndef SETUPTAB_H
#define SETUPTAB_H

#include <gtk/gtk.h>
#include <libpq-fe.h>
#include "config.h"

void       SetupTabStart(char **argv, const char *override,
                         const char *problem, gboolean welcome);
GtkWidget *SetupTabNew(PGconn *conn, Config *config);

#endif
