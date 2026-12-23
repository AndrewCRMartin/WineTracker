/**
 * \file   winelist.h
 * \brief  A list of wines that can be searched and sorted, as shown on
 *         the Withdraw Wine and Edit tabs.
 */

#ifndef WINELIST_H
#define WINELIST_H

#include <gtk/gtk.h>
#include "move.h"

/** Which columns a list shows. */
typedef enum
{
    WINELIST_STOCK,   /**< Bottles left only (Withdraw Wine)         */
    WINELIST_ALL      /**< Bottles bought and left (Edit)            */
} WineListKind;

/** A list of wines (the structure is private to winelist.c). */
typedef struct WineList WineList;

WineList    *WineListNew(WineListKind kind);
GtkWidget   *WineListWidget(WineList *list);
GtkWidget   *WineListSearch(WineList *list);
GtkTreeView *WineListView(WineList *list);
void         WineListSetItems(WineList *list, GPtrArray *items);
StockItem   *WineListSelected(WineList *list);
void         WineListSelectKey(WineList *list, int key);
char        *WineListDescribe(const StockItem *item);

#endif
