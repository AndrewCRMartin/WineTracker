/**
 * \file   webfiles.h
 * \brief  The web site's settings and logins, in files in the folder
 *         the web pages are installed in.
 */

#ifndef WEBFILES_H
#define WEBFILES_H

#include <glib.h>

/** Shortest password allowed. */
#define WEB_MIN_PASSWORD 8

/** The web site's settings that winemanager sets. */
typedef struct
{
    char *dbname;    /**< Database name                              */
    char *dbhost;    /**< Computer it is on ("" for this one)         */
    char *networks;  /**< Networks logins work from, space-separated */
    char *blocked;   /**< Addresses that never may, space-separated  */
} WebSettings;

const char *WebServerUser(void);
gboolean    WebIsFolder(const char *folder, GString *error);
gboolean    WebReadSettings(const char *folder, WebSettings *settings,
                            GString *error);
gboolean    WebSaveSettings(const char *folder,
                            const WebSettings *settings,
                            gboolean *changed, GString *error);
void        WebClearSettings(WebSettings *settings);
gboolean    WebCheckAddresses(const char *text, const char *what,
                              gboolean needOne, char **tidy,
                              GString *error);
gboolean    WebCheckName(const char *text, const char *what,
                         GString *error);
GPtrArray  *WebReadUsers(const char *folder, GString *error);
gboolean    WebSetPassword(const char *folder, const char *user,
                           const char *password, gboolean *added,
                           GString *error);
gboolean    WebRemoveUser(const char *folder, const char *user,
                          GString *error);

#endif
