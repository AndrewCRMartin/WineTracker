/**
 * \file   message.h
 * \brief  The message line shown under a form or list.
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

#endif
