/**
 * \file   message.c
 * \brief  Widgets shared by every tab: the message line shown under
 *         a form or list (plain, a green tick for success, or a red
 *         cross for an error), and the Exit button.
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

/**
 * \brief  Called when Exit is pressed: closes the window, which ends
 *         the program.
 * \param[in] button  The Exit button
 * \param[in] data    Unused
 */
static void OnExit(GtkButton *button, gpointer data)
{
    GtkWidget *window = gtk_widget_get_toplevel(GTK_WIDGET(button));

    (void)data;
    if(gtk_widget_is_toplevel(window))
        gtk_widget_destroy(window);
}

/**
 * \brief  Makes an Exit button, for the bottom left of a tab.
 * \return  The button
 */
GtkWidget *ExitButtonNew(void)
{
    GtkWidget *button = gtk_button_new_with_mnemonic("_Exit");

    gtk_widget_set_tooltip_text(button, "Close winemanager");
    g_signal_connect(button, "clicked", G_CALLBACK(OnExit), NULL);
    return(button);
}
