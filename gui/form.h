/**
 * \file   form.h
 * \brief  Builds the GTK form for a FormSpec and handles its buttons.
 */

#ifndef FORM_H
#define FORM_H

#include <gtk/gtk.h>
#include <libpq-fe.h>
#include "fields.h"
#include "config.h"

GtkWidget *FormNew(const FormSpec *spec, PGconn *conn,
                   const Config *config);

#endif
