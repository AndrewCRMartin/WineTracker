/**
 * \file   withdraw.h
 * \brief  The Withdraw Wine tab: find a wine held in bond or elsewhere
 *         and move it home.
 */

#ifndef WITHDRAW_H
#define WITHDRAW_H

#include <gtk/gtk.h>
#include <libpq-fe.h>
#include "config.h"

GtkWidget *WithdrawNew(PGconn *conn, const Config *config);

#endif
