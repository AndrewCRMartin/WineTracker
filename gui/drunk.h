/**
 * \file   drunk.h
 * \brief  Bottles recorded as drunk (the drunk table), and resolving
 *         them against the collection.
 */

#ifndef DRUNK_H
#define DRUNK_H

#include <glib.h>
#include <libpq-fe.h>

/** A wine with bottles recorded as drunk. */
typedef struct
{
    int   key;       /**< collectionid                              */
    char *wine;      /**< Producer and name, e.g. "Sipp, Pinot Noir" */
    char *vintage;   /**< Vintage as typed, e.g. "2014" or "NV"     */
    char *region;    /**< Region                                    */
    int   bottles;   /**< Bottles in the collection table           */
    int   drunk;     /**< Bottles recorded as drunk                 */
} DrunkItem;

GPtrArray *DrunkList(PGconn *conn, const char *homeStatus,
                     GString *error);
gboolean   DrunkResolve(PGconn *conn, int nWines, const int *keys,
                        const int *counts, GString *error);
gboolean   DrunkDelete(PGconn *conn, int key, GString *error);

#endif
