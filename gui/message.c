/**
 * \file   message.c
 * \brief  The message line shown under a form or list: plain, a green
 *         tick for success, or a red cross for an error.
 */

#include "message.h"

/**
 * \brief  Makes an empty message line.
 * \return  The label
 */
GtkWidget *MessageNew(void)
{
    GtkWidget *label = gtk_label_new(NULL);

    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_selectable(GTK_LABEL(label), TRUE);
    gtk_widget_set_can_focus(label, FALSE);
    return(label);
}

/**
 * \brief  Shows a message.
 * \param[in] label  The message line from MessageNew()
 * \param[in] kind   What sort of message it is
 * \param[in] text   The message (plain text), or "" to clear it
 */
void MessageShow(GtkWidget *label, MessageKind kind, const char *text)
{
    static const char *colours[] = { NULL, "#2e7d32", "#c62828" };
    static const char *marks[]   = { "", "\u2714 ", "\u2716 " };
    char *markup = NULL;

    if((kind == MESSAGE_PLAIN) || (*text == '\0'))
        markup = g_markup_printf_escaped("%s", text);
    else
        markup = g_markup_printf_escaped("<span foreground=\"%s\" "
                                         "weight=\"bold\">%s%s</span>",
                                         colours[kind], marks[kind], text);

    gtk_label_set_markup(GTK_LABEL(label), markup);
    g_free(markup);
}
