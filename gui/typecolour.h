/**
 * \file   typecolour.h
 * \brief  The colour of each wine type, as on the web pages' charts.
 */

#ifndef TYPECOLOUR_H
#define TYPECOLOUR_H

#include <gtk/gtk.h>

GdkPixbuf *TypeColourSwatch(GtkWidget *widget, const char *type);

#endif
