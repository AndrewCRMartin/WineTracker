/**
 * \file   move.h
 * \brief  Finding wines held away from home, and moving them home.
 */

#ifndef MOVE_H
#define MOVE_H

#include <glib.h>
#include <libpq-fe.h>
#include "config.h"

/** A wine in the collection, as listed by MoveListStock(). */
typedef struct
{
    int      key;        /**< collectionid                          */
    char    *status;     /**< Where it is held, e.g. "In bond"      */
    char    *location;   /**< Location there (may be empty)         */
    char    *region;     /**< Region                                */
    char    *producer;   /**< Producer (may be empty)               */
    char    *wine;       /**< Wine name                             */
    char    *type;       /**< Type, e.g. "Red"                      */
    char    *vintage;    /**< Vintage as typed, e.g. "2016" or "NV" */
    int      year;       /**< Vintage as stored: 0 for NV, -2010 for
                              [2010]                                */
    char    *size;       /**< Bottle size name                      */
    int      bought;     /**< Bottles bought                        */
    int      bottles;    /**< Bottles left (bought less drunk)      */
    double   price;      /**< Price per bottle                      */
    gboolean inBond;     /**< TRUE if held in bond                  */
} StockItem;

GPtrArray *MoveListStock(PGconn *conn, const Config *config, gboolean all,
                         GString *error);
gboolean   MoveToHome(PGconn *conn, const Config *config, int key,
                      int nBottles, double *newPrice, int *newKey,
                      GString *error);

#endif
