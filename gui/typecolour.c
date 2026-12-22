/**
 * \file   typecolour.c
 * \brief  The colour of each wine type, as on the web pages' charts.
 *
 * These are the --w-... colours in web/wine.css, with the names matched
 * as TypeColour() in web/stats.cgi matches them: case and spaces are
 * ignored, Rosé is Rose and Champagne is Sparkling. A type with no
 * colour of its own is shown in the charts' colour for "other". The
 * light or dark steps are used to suit the GTK theme. To change a
 * colour, change it in wine.css and here.
 */

#include <string.h>
#include "typecolour.h"

/** Size of a swatch in pixels (the web pages' .sw is 12px). */
#define SWATCH_SIZE    12

/** Radius of a swatch's corners. */
#define SWATCH_RADIUS  3

/** A wine type's colour. */
typedef struct
{
    const char *name;   /**< Type, lower case without spaces       */
    const char *light;  /**< Colour on a light background          */
    const char *dark;   /**< Colour on a dark background           */
} TypeColour;

/** The colours of the wine types, from web/wine.css. */
static const TypeColour gColours[] =
{
    { "red",       "#7b1e3a", "#a02a4c" },
    { "white",     "#f1ecd8", "#e6dfc6" },
    { "dessert",   "#b08a2e", "#a8862c" },
    { "rose",      "#e4b5bd", "#d6a2ac" },
    { "rosé",      "#e4b5bd", "#d6a2ac" },
    { "port",      "#7c4178", "#a2649c" },
    { "sparkling", "#e6d07a", "#d6be68" },
    { "champagne", "#e6d07a", "#d6be68" },
};

/** Colour of any other type (--s-other in web/wine.css). */
static const TypeColour gOther = { "", "#b5a9ae", "#6e5d66" };

/**
 * \brief  Says whether the GTK theme has dark backgrounds.
 * \param[in] widget  A widget on screen, for its settings
 * \return  TRUE if it does
 */
static gboolean IsDarkTheme(GtkWidget *widget)
{
    GtkSettings *settings = gtk_widget_get_settings(widget);
    gboolean     prefer   = FALSE;
    char        *theme    = NULL;
    gboolean     dark;

    g_object_get(settings, "gtk-application-prefer-dark-theme", &prefer,
                 "gtk-theme-name", &theme, NULL);
    dark = prefer || ((theme != NULL) &&
                      (g_str_has_suffix(theme, "-dark") ||
                       g_str_has_suffix(theme, "-Dark") ||
                       g_str_has_suffix(theme, ":dark")));
    g_free(theme);
    return(dark);
}

/**
 * \brief  Finds a wine type's colours.
 * \param[in] type  The type, e.g. "Red" or "Rosé"
 * \return  Its colours
 */
static const TypeColour *FindColour(const char *type)
{
    char    *folded = g_utf8_casefold(type, -1);
    GString *name   = g_string_new(NULL);
    guint    i;
    const TypeColour *found = &gOther;

    for(i = 0; folded[i] != '\0'; i++)
        if(!g_ascii_isspace(folded[i]))
            g_string_append_c(name, folded[i]);
    for(i = 0; i < G_N_ELEMENTS(gColours); i++)
        if(!strcmp(name->str, gColours[i].name))
            found = &gColours[i];

    g_string_free(name, TRUE);
    g_free(folded);
    return(found);
}

/**
 * \brief  Draws a swatch: a small rounded square of a colour, with a
 *         faint edge so that pale colours show (as .sw on the web).
 * \param[in] colour  The colour, e.g. "#7b1e3a"
 * \return  The swatch
 */
static GdkPixbuf *DrawSwatch(const char *colour)
{
    cairo_surface_t *surface = cairo_image_surface_create(
                                   CAIRO_FORMAT_ARGB32, SWATCH_SIZE,
                                   SWATCH_SIZE);
    cairo_t         *cr      = cairo_create(surface);
    const double     r = SWATCH_RADIUS, s = SWATCH_SIZE;
    GdkRGBA          rgba;
    GdkPixbuf       *pixbuf;

    gdk_rgba_parse(&rgba, colour);
    cairo_new_sub_path(cr);
    cairo_arc(cr, s - r, r, r, -G_PI / 2, 0);
    cairo_arc(cr, s - r, s - r, r, 0, G_PI / 2);
    cairo_arc(cr, r, s - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, r, r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
    gdk_cairo_set_source_rgba(cr, &rgba);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.12);
    cairo_set_line_width(cr, 2);       /* half of it is inside: 1px */
    cairo_clip_preserve(cr);
    cairo_stroke(cr);

    cairo_destroy(cr);
    pixbuf = gdk_pixbuf_get_from_surface(surface, 0, 0, SWATCH_SIZE,
                                         SWATCH_SIZE);
    cairo_surface_destroy(surface);
    return(pixbuf);
}

/**
 * \brief  Gives the swatch showing a wine type's colour.
 * \param[in] widget  The widget it is shown in (for the theme)
 * \param[in] type    The type, e.g. "Red"
 * \return  The swatch (free it with g_object_unref())
 */
GdkPixbuf *TypeColourSwatch(GtkWidget *widget, const char *type)
{
    const TypeColour *colour = FindColour(type);

    return(DrawSwatch(IsDarkTheme(widget) ? colour->dark : colour->light));
}
