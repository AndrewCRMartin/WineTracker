/**
 * \file   form.h
 * \brief  Builds the GTK form for a FormSpec, for adding or changing a
 *         row, and handles its buttons.
 */

#ifndef FORM_H
#define FORM_H

#include <gtk/gtk.h>
#include <libpq-fe.h>
#include "fields.h"
#include "config.h"

/**
 * \brief  Called when an edit form is finished with.
 * \param[in] data     The data given to FormEditNew()
 * \param[in] key      Key of the row that was being edited
 * \param[in] message  What was saved, or NULL if Cancel was pressed
 */
typedef void (*FormDone)(gpointer data, int key, const char *message);

GtkWidget *FormNew(const FormSpec *spec, PGconn *conn,
                   const Config *config);
GtkWidget *FormEditNew(const FormSpec *spec, PGconn *conn, FormDone done,
                       gpointer data);
gboolean   FormEditLoad(GtkWidget *widget, int key, GString *error);

#endif
