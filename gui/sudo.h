/**
 * \file   sudo.h
 * \brief  Running commands as root (or another user) with sudo, asking
 *         for the user's password only when sudo wants it.
 */

#ifndef SUDO_H
#define SUDO_H

#include <glib.h>

/**
 * \brief  Asks the user for their password for sudo.
 * \param[in] again  TRUE if the last password was not accepted
 * \param[in] data   Data given to SudoSetAsk()
 * \return  The password (free it with SudoFreePassword()), or NULL if
 *          the user would rather not give it
 */
typedef char *(*SudoAskFunc)(gboolean again, gpointer data);

void     SudoSetAsk(SudoAskFunc ask, gpointer data);
void     SudoFreePassword(char *password);
void     SudoForget(void);
gboolean SudoRun(const char *asUser, const char * const *command,
                 GString *error);

#endif
