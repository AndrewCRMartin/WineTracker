/**
 * \file   message.h
 * \brief  Widgets shared by every tab: the message line shown under
 *         a form or list, and the Exit button.
 */

#ifndef MESSAGE_H
#define MESSAGE_H

#include <gtk/gtk.h>

/** Kinds of message. */
typedef enum
{
    MESSAGE_PLAIN,    /**< Information                       */
    MESSAGE_SUCCESS,  /**< Something was done                */
    MESSAGE_ERROR     /**< Something needs putting right     */
} MessageKind;

GtkWidget *MessageNew(void);
void       MessageShow(GtkWidget *label, MessageKind kind, const char *text);
GtkWidget *ExitButtonNew(void);
gboolean   MessageConfirm(GtkWidget *widget, const char *text,
                          const char *button);

#endif
