/**
 * \file   resolve.h
 * \brief  The Resolve tab: take bottles recorded as drunk off the
 *         collection.
 */

#ifndef RESOLVE_H
#define RESOLVE_H

#include <gtk/gtk.h>
#include <libpq-fe.h>
#include "config.h"

GtkWidget *ResolveNew(PGconn *conn, const Config *config);

#endif
