/**
 * \file   webfiles.c
 * \brief  The web site's settings and logins, in files in the folder
 *         the web pages are installed in.
 *
 * The web pages read their settings from config.pm, and then from
 * .htconfig.pl, which overrides it and which 'make install' never
 * replaces; winemanager writes the database and the networks logins
 * work from to .htconfig.pl, keeping the rest of it. The logins are in
 * .htpasswd (one "username:hash" line each, the hash being a SHA-512
 * crypt()) and the secret that signs login cookies in .htsecret; both
 * are owned by the web server's user and only it may read them.
 * Files are read and written directly when the user running winemanager
 * may; otherwise (always for .htpasswd and .htsecret, which must belong
 * to the web server) with sudo (sudo.c): the new file is made in a
 * private folder and copied into place.
 */

#include <stdlib.h>
#include <string.h>
#include <crypt.h>
#include <pwd.h>
#include <unistd.h>
#include <sys/random.h>
#include <glib/gstdio.h>
#include "webfiles.h"
#include "sudo.h"

/** Characters in a crypt() salt, and in the cookie secret: 64 of them,
    so each random byte picks one with equal chances. */
#define SALT_CHARS \
    "./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"

/** Length of a new cookie secret (Auth.pm needs at least 32). */
#define SECRET_LENGTH 48

/** The rounds of SHA-512 used for a password hash. */
#define HASH_SETTING "$6$rounds=100000$"

/** The start of a new .htconfig.pl. */
#define HTCONFIG_HEADER                                                 \
    "# Settings for this computer: they override those in config.pm,\n" \
    "# which 'make install' replaces. 'make install' never touches\n"    \
    "# this file. Its name starts with .ht, so the web server never\n"   \
    "# sends it. winemanager's Setup tab writes the database and the\n"  \
    "# networks logins work from.\n\n"

/** The settings winemanager writes to .htconfig.pl, by their names
    there, and whether each is a list. */
static const struct
{
    const char *name;    /**< e.g. "dbhost"                */
    gboolean    isList;  /**< TRUE for a list (\@config::) */
} gKeys[] =
{
    { "dbname",        FALSE },
    { "dbhost",        FALSE },
    { "loginNetworks", TRUE  },
    { "loginBlocked",  TRUE  },
};

/**
 * \brief  Finds the user the web server runs as: apache (Fedora and Red
 *         Hat) or www-data (Debian and Ubuntu).
 * \return  The name, or NULL if there is neither
 */
const char *WebServerUser(void)
{
    if(getpwnam("apache") != NULL)
        return("apache");
    if(getpwnam("www-data") != NULL)
        return("www-data");
    return(NULL);
}

/**
 * \brief  Checks that a folder holds the web pages.
 * \param[in]  folder  The folder
 * \param[out] error   Set to what is wrong
 * \return  TRUE if it has the pages' config.pm
 */
gboolean WebIsFolder(const char *folder, GString *error)
{
    char    *config = g_build_filename(folder, "config.pm", NULL);
    gboolean ok     = (*folder == '/') &&
                      g_file_test(config, G_FILE_TEST_IS_REGULAR);

    if(!ok)
        g_string_printf(error, "The web pages are not in \"%s\": give the "
                        "full path of the folder they were installed in.",
                        folder);
    g_free(config);
    return(ok);
}

/**
 * \brief  Makes a private folder for files on their way to or from the
 *         web folder.
 * \param[out] error  Set to the reason if it cannot be made
 * \return  The folder (free it with g_free()), or NULL
 */
static char *PrivateFolder(GString *error)
{
    GError *gerror = NULL;
    char   *folder = g_dir_make_tmp("winemanager-XXXXXX", &gerror);

    if(folder == NULL)
    {
        g_string_printf(error, "Cannot make a folder for new files: %s",
                        gerror->message);
        g_clear_error(&gerror);
    }
    return(folder);
}

/**
 * \brief  Removes a private folder and the one file in it.
 * \param[in] folder  The folder (may be NULL)
 * \param[in] file    The file in it
 */
static void RemovePrivate(char *folder, char *file)
{
    if(file != NULL)
        g_remove(file);
    if(folder != NULL)
        g_rmdir(folder);
    g_free(file);
    g_free(folder);
}

/**
 * \brief  Writes a file in the web folder without sudo, if it may be:
 *         when anyone may own it, or it is to be owned by the user
 *         running winemanager, and the user can write to the folder.
 *         The file is written beside the old one and then takes its
 *         place, so it is never seen half written.
 * \param[in] text   What to put in it
 * \param[in] path   Where it goes
 * \param[in] owner  The user who must own it, or NULL for anyone
 * \param[in] mode   Its permissions, e.g. "600"
 * \return  TRUE if it was written
 */
static gboolean WriteDirectly(const char *text, const char *path,
                              const char *owner, const char *mode)
{
    struct passwd *user   = getpwuid(getuid());
    char          *folder = g_path_get_dirname(path);
    gboolean       ok     = ((owner == NULL) ||
                             ((user != NULL) &&
                              !strcmp(owner, user->pw_name))) &&
                            (access(folder, W_OK | X_OK) == 0) &&
                            g_file_set_contents(path, text, -1, NULL) &&
                            (g_chmod(path, strtol(mode, NULL, 8)) == 0);

    g_free(folder);
    return(ok);
}

/**
 * \brief  Writes a file in the web folder with sudo, owned by a user and
 *         with the permissions given.
 * \param[in]  text   What to put in it
 * \param[in]  path   Where it goes
 * \param[in]  owner  Its owner (and group), or NULL for root
 * \param[in]  mode   Its permissions, e.g. "600"
 * \param[out] error  Set to the reason if it cannot be written
 * \return  TRUE if it was written
 */
static gboolean WriteWithSudo(const char *text, const char *path,
                              const char *owner, const char *mode,
                              GString *error)
{
    char    *folder = PrivateFolder(error);
    char    *file   = folder ? g_build_filename(folder, "new", NULL) : NULL;
    gboolean ok     = (file != NULL) &&
                      g_file_set_contents(file, text, -1, NULL);
    const char *command[] = { "install", "-m", mode, "-o",
                              owner ? owner : "root", "-g",
                              owner ? owner : "root", file, path, NULL };

    if((file != NULL) && !ok)
        g_string_printf(error, "Cannot write %s.", file);
    ok = ok && SudoRun(NULL, command, error);
    RemovePrivate(folder, file);
    return(ok);
}

/**
 * \brief  Writes a file in the web folder, owned by a user and with the
 *         permissions given: directly if the user running winemanager
 *         may (WriteDirectly()), or else with sudo.
 * \param[in]  text   What to put in it
 * \param[in]  path   Where it goes
 * \param[in]  owner  Its owner (and group), or NULL for anyone
 * \param[in]  mode   Its permissions, e.g. "600"
 * \param[out] error  Set to the reason if it cannot be written
 * \return  TRUE if it was written
 */
static gboolean WriteWebFile(const char *text, const char *path,
                             const char *owner, const char *mode,
                             GString *error)
{
    return(WriteDirectly(text, path, owner, mode) ||
           WriteWithSudo(text, path, owner, mode, error));
}

/**
 * \brief  Reads a file that only the web server may read, with sudo, by
 *         copying it to a private folder.
 * \param[in]  path   The file
 * \param[out] error  Set to the reason if it cannot be read
 * \return  What it holds (free it with g_free()), or NULL
 */
static char *ReadWithSudo(const char *path, GString *error)
{
    char  *folder = PrivateFolder(error);
    char  *file   = folder ? g_build_filename(folder, "copy", NULL) : NULL;
    char  *uid    = g_strdup_printf("%u", (unsigned)getuid());
    char  *gid    = g_strdup_printf("%u", (unsigned)getgid());
    char  *text   = NULL;
    const char *command[] = { "install", "-m", "600", "-o", uid, "-g", gid,
                              path, file, NULL };

    if((file != NULL) && SudoRun(NULL, command, error) &&
       !g_file_get_contents(file, &text, NULL, NULL))
        g_string_printf(error, "Cannot read the copy of %s.", path);
    RemovePrivate(folder, file);
    g_free(uid);
    g_free(gid);
    return(text);
}

/**
 * \brief  Reads a file in the web folder: directly if the user running
 *         winemanager may, or else with sudo.
 * \param[in]  path   The file
 * \param[out] error  Set to the reason if it cannot be read
 * \return  What it holds (free it with g_free()), or NULL
 */
static char *ReadWebFile(const char *path, GString *error)
{
    char *text = NULL;

    if((access(path, R_OK) == 0) &&
       g_file_get_contents(path, &text, NULL, NULL))
        return(text);
    return(ReadWithSudo(path, error));
}

/**
 * \brief  Frees the strings in web settings.
 * \param[in,out] settings  The settings
 */
void WebClearSettings(WebSettings *settings)
{
    g_free(settings->dbname);
    g_free(settings->dbhost);
    g_free(settings->networks);
    g_free(settings->blocked);
    memset(settings, 0, sizeof(*settings));
}

/**
 * \brief  Finds a setting's place in WebSettings.
 * \param[in] settings  The settings
 * \param[in] key       Index in gKeys
 * \return  The string's address
 */
static char **SettingSlot(WebSettings *settings, guint key)
{
    char **slots[] = { &settings->dbname, &settings->dbhost,
                       &settings->networks, &settings->blocked };
    return(slots[key]);
}

/**
 * \brief  Makes a regular expression that matches the line setting one
 *         of gKeys in a Perl settings file, e.g.
 *         "@config::loginNetworks = ('192.168.0.0/24');". Its group 1 is
 *         the value: the quoted string, or the list in brackets.
 * \param[in] key  Index in gKeys
 * \return  The expression (free it with g_regex_unref())
 */
static GRegex *KeyRegex(guint key)
{
    char   *pattern = g_strdup_printf(gKeys[key].isList
                          ? "^\\s*@config::%s\\s*=\\s*\\((.*?)\\)\\s*;.*$"
                          : "^\\s*\\$config::%s\\s*=\\s*(.*?)\\s*;.*$",
                          gKeys[key].name);
    GRegex *regex   = g_regex_new(pattern, G_REGEX_MULTILINE, 0, NULL);

    g_free(pattern);
    return(regex);
}

/**
 * \brief  Takes the quoted strings out of a Perl value, e.g.
 *         "'192.168.0.0/24', '10.0.0.0/8'".
 * \param[in] value  The value
 * \return  The strings, separated by spaces (free it with g_free())
 */
static char *Unquote(const char *value)
{
    GRegex     *regex = g_regex_new("(['\"])(.*?)\\1", 0, 0, NULL);
    GMatchInfo *match = NULL;
    GString    *out   = g_string_new(NULL);

    g_regex_match(regex, value, 0, &match);
    while(g_match_info_matches(match))
    {
        char *item = g_match_info_fetch(match, 2);
        g_string_append_printf(out, "%s%s", out->len ? " " : "", item);
        g_free(item);
        g_match_info_next(match, NULL);
    }
    g_match_info_free(match);
    g_regex_unref(regex);
    return(g_string_free(out, FALSE));
}

/**
 * \brief  Reads the settings in one Perl settings file; each one set
 *         there replaces the value already in settings.
 * \param[in]     path      The file
 * \param[in,out] settings  The settings
 * \return  TRUE if the file could be read
 */
static gboolean ReadPerlSettings(const char *path, WebSettings *settings)
{
    char  *text = NULL;
    guint  key;

    if(!g_file_get_contents(path, &text, NULL, NULL))
        return(FALSE);
    for(key = 0; key < G_N_ELEMENTS(gKeys); key++)
    {
        GRegex     *regex = KeyRegex(key);
        GMatchInfo *match = NULL;

        g_regex_match(regex, text, 0, &match);
        for(; g_match_info_matches(match); g_match_info_next(match, NULL))
        {
            char *value = g_match_info_fetch(match, 1);
            g_free(*SettingSlot(settings, key));
            *SettingSlot(settings, key) = Unquote(value);
            g_free(value);
        }
        g_match_info_free(match);
        g_regex_unref(regex);
    }
    g_free(text);
    return(TRUE);
}

/**
 * \brief  Reads the web site's settings: config.pm, then .htconfig.pl.
 * \param[in]  folder    The web folder
 * \param[out] settings  The settings (clear them with
 *                       WebClearSettings()); any not set are ""
 * \param[out] error     Set to the reason if they cannot be read
 * \return  TRUE if they were read
 */
gboolean WebReadSettings(const char *folder, WebSettings *settings,
                         GString *error)
{
    char    *config = g_build_filename(folder, "config.pm", NULL);
    char    *local  = g_build_filename(folder, ".htconfig.pl", NULL);
    gboolean ok     = WebIsFolder(folder, error);
    guint    key;

    memset(settings, 0, sizeof(*settings));
    if(ok && !(ok = ReadPerlSettings(config, settings)))
        g_string_printf(error, "Cannot read %s.", config);
    if(ok && g_file_test(local, G_FILE_TEST_EXISTS) &&
       !(ok = ReadPerlSettings(local, settings)))
        g_string_printf(error, "Cannot read %s.", local);
    for(key = 0; key < G_N_ELEMENTS(gKeys); key++)
        if(*SettingSlot(settings, key) == NULL)
            *SettingSlot(settings, key) = g_strdup("");
    g_free(config);
    g_free(local);
    return(ok);
}

/**
 * \brief  Makes the Perl line that sets one of gKeys.
 * \param[in] settings  The settings
 * \param[in] key       Index in gKeys
 * \return  The line, without a newline (free it with g_free())
 */
static char *PerlLine(WebSettings *settings, guint key)
{
    const char *value = *SettingSlot(settings, key);
    char      **items = NULL;
    GString    *line  = g_string_new(NULL);
    int         i;

    if(!gKeys[key].isList)
    {
        g_string_printf(line, "$config::%s = '%s';", gKeys[key].name, value);
        return(g_string_free(line, FALSE));
    }
    g_string_printf(line, "@config::%s = (", gKeys[key].name);
    items = g_strsplit(value, " ", -1);
    for(i = 0; items[i] != NULL; i++)
        if(*items[i] != '\0')
            g_string_append_printf(line, "%s'%s'",
                                   g_str_has_suffix(line->str, "(") ? ""
                                                                    : ", ",
                                   items[i]);
    g_string_append(line, ");");
    g_strfreev(items);
    return(g_string_free(line, FALSE));
}

/**
 * \brief  Adds the line setting one of gKeys, unless it has been added.
 * \param[in,out] out       The file being made
 * \param[in]     settings  The settings
 * \param[in]     key       Index in gKeys
 * \param[in]     done      TRUE if it has been added already
 * \return  TRUE: it has been added now
 */
static gboolean AddPerlLine(GString *out, WebSettings *settings, guint key,
                            gboolean done)
{
    char *line = NULL;

    if(done)
        return(TRUE);
    line = PerlLine(settings, key);
    g_string_append_printf(out, "%s\n", line);
    g_free(line);
    return(TRUE);
}

/**
 * \brief  Tells whether a line of a Perl settings file is its last
 *         "1;", or the empty piece after its last newline.
 * \param[in] lines  The file's lines
 * \param[in] i      The line
 * \return  TRUE if it is
 */
static gboolean IsLastLine(char **lines, int i)
{
    char    *line = g_strstrip(g_strdup(lines[i]));
    gboolean last = !strcmp(line, "1;") ||
                    ((lines[i + 1] == NULL) && (*line == '\0'));

    g_free(line);
    return(last);
}

/**
 * \brief  Makes a new .htconfig.pl from the old one (or none): the line
 *         for each of gKeys replaces the first that sets it, and any
 *         later ones are dropped; the rest of the file is kept.
 * \param[in] old       The old file ("" for none)
 * \param[in] settings  The settings
 * \return  The new file (free it with g_free())
 */
static char *NewHtconfig(const char *old, WebSettings *settings)
{
    char   **lines = g_strsplit(*old ? old : HTCONFIG_HEADER, "\n", -1);
    GString *out   = g_string_new(NULL);
    gboolean done[G_N_ELEMENTS(gKeys)] = { FALSE };
    guint    key;
    int      i;

    for(i = 0; lines[i] != NULL; i++)
    {
        gboolean keep = TRUE;
        if(IsLastLine(lines, i))
            continue;                  /* "1;" is put back at the end */
        for(key = 0; keep && (key < G_N_ELEMENTS(gKeys)); key++)
        {
            GRegex *regex = KeyRegex(key);
            if((keep = !g_regex_match(regex, lines[i], 0, NULL)) == FALSE)
                done[key] = AddPerlLine(out, settings, key, done[key]);
            g_regex_unref(regex);
        }
        if(keep)
            g_string_append_printf(out, "%s\n", lines[i]);
    }
    for(key = 0; key < G_N_ELEMENTS(gKeys); key++)
        AddPerlLine(out, settings, key, done[key]);
    g_string_append(out, "1;\n");
    g_strfreev(lines);
    return(g_string_free(out, FALSE));
}

/**
 * \brief  Writes the web site's database and login networks to its
 *         .htconfig.pl (with sudo), keeping everything else in it. It
 *         is only written if they have changed.
 * \param[in]  folder    The web folder
 * \param[in]  settings  The settings, already checked
 * \param[out] changed   TRUE if the file was written
 * \param[out] error     Set to the reason if it cannot be written
 * \return  TRUE if it was written, or did not need to be
 */
gboolean WebSaveSettings(const char *folder, const WebSettings *settings,
                         gboolean *changed, GString *error)
{
    char       *path = g_build_filename(folder, ".htconfig.pl", NULL);
    char       *old  = NULL;
    char       *text = NULL;
    WebSettings copy = *settings;
    gboolean    ok   = WebIsFolder(folder, error);

    *changed = FALSE;
    if(ok)
    {
        if(!g_file_get_contents(path, &old, NULL, NULL))
            old = g_strdup("");
        text     = NewHtconfig(old, &copy);
        *changed = (strcmp(text, old) != 0);
        if(*changed)
            ok = WriteWebFile(text, path, NULL, "644", error);
    }
    g_free(text);
    g_free(old);
    g_free(path);
    return(ok);
}

/**
 * \brief  Checks one IPv4 address, or network as address/prefix length.
 * \param[in] text  e.g. "192.168.0.0/24" or "192.168.0.200"
 * \return  TRUE if it is one
 */
static gboolean IsAddress(const char *text)
{
    char   **parts = g_strsplit(text, "/", 2);
    char   **bytes = g_strsplit(parts[0], ".", -1);
    gboolean ok    = (g_strv_length(bytes) == 4);
    guint64  value = 0;
    int      i;

    for(i = 0; ok && (i < 4); i++)
        ok = g_ascii_string_to_unsigned(bytes[i], 10, 0, 255, &value, NULL)
             && (strlen(bytes[i]) <= 3);
    if(ok && (parts[1] != NULL))
        ok = g_ascii_string_to_unsigned(parts[1], 10, 0, 32, &value, NULL)
             && (strlen(parts[1]) <= 2);
    g_strfreev(bytes);
    g_strfreev(parts);
    return(ok);
}

/**
 * \brief  Checks a list of addresses and networks, separated by spaces
 *         or commas, and tidies it to one space between each.
 * \param[in]  text     The list as typed
 * \param[in]  what     What it is, for messages, e.g. "Networks"
 * \param[in]  needOne  TRUE if it may not be empty
 * \param[out] tidy     The tidied list (free it with g_free()), or NULL
 * \param[out] error    Set to what is wrong
 * \return  TRUE if every item is an address or address/prefix length
 */
gboolean WebCheckAddresses(const char *text, const char *what,
                           gboolean needOne, char **tidy, GString *error)
{
    char   **items = g_strsplit_set(text, " ,;\t\n", -1);
    GString *out   = g_string_new(NULL);
    gboolean ok    = TRUE;
    int      i;

    for(i = 0; ok && (items[i] != NULL); i++)
    {
        if(*items[i] == '\0')
            continue;
        if(!(ok = IsAddress(items[i])))
            g_string_printf(error, "%s: \"%s\" is not an address such as "
                            "192.168.0.200, or a network such as "
                            "192.168.0.0/24.", what, items[i]);
        g_string_append_printf(out, "%s%s", out->len ? " " : "", items[i]);
    }
    if(ok && needOne && (out->len == 0))
    {
        g_string_printf(error, "%s: give at least one network, such as "
                        "192.168.0.0/24, or nobody can log in.", what);
        ok = FALSE;
    }
    g_strfreev(items);
    *tidy = g_string_free(out, !ok);
    return(ok);
}

/**
 * \brief  Checks a name that goes into a settings file or SQL: a
 *         username, a database name or a computer's name.
 * \param[in]  text   The name
 * \param[in]  what   What it is, for messages, e.g. "Username"
 * \param[out] error  Set to what is wrong
 * \return  TRUE if it is 1 to 63 letters, digits or . _ @ : / -
 */
gboolean WebCheckName(const char *text, const char *what, GString *error)
{
    const char *c;

    for(c = text; *c != '\0'; c++)
        if(!g_ascii_isalnum(*c) && (strchr("._@:/-", *c) == NULL))
            break;
    if((*text != '\0') && (*c == '\0') && (strlen(text) <= 63))
        return(TRUE);
    g_string_printf(error, "%s: use 1 to 63 letters, digits or . _ @ : / -",
                    what);
    return(FALSE);
}

/**
 * \brief  Makes a random string from the system's random number source,
 *         which is good enough for secrets.
 * \param[in]  length  Characters wanted
 * \param[out] error   Set to the reason if there is no random source
 * \return  The string, of SALT_CHARS (free it with g_free()), or NULL
 */
static char *RandomText(int length, GString *error)
{
    guchar *bytes = g_malloc(length);
    char   *text  = g_malloc(length + 1);
    int     i;

    if(getrandom(bytes, length, 0) != length)
    {
        g_string_printf(error, "Cannot read the system's random numbers.");
        g_free(bytes);
        g_free(text);
        return(NULL);
    }
    for(i = 0; i < length; i++)                  /* 64 divides 256 */
        text[i] = SALT_CHARS[bytes[i] % 64];
    text[length] = '\0';
    g_free(bytes);
    return(text);
}

/**
 * \brief  Hashes a password as the web site checks it: SHA-512 crypt()
 *         with a random salt.
 * \param[in]  password  The password
 * \param[out] error     Set to the reason if it cannot be hashed
 * \return  The hash (free it with g_free()), or NULL
 */
static char *HashPassword(const char *password, GString *error)
{
    char              *salt    = RandomText(16, error);
    char              *setting = NULL;
    char              *hash    = NULL;
    struct crypt_data *data    = NULL;
    const char        *result  = NULL;

    if(salt == NULL)
        return(NULL);
    setting = g_strconcat(HASH_SETTING, salt, "$", NULL);
    data    = g_new0(struct crypt_data, 1);
    result  = crypt_r(password, setting, data);
    if((result != NULL) && g_str_has_prefix(result, "$6$"))
        hash = g_strdup(result);
    else
        g_string_printf(error, "This computer cannot make SHA-512 "
                        "password hashes.");
    explicit_bzero(data, sizeof(*data));
    g_free(data);
    g_free(setting);
    g_free(salt);
    return(hash);
}

/**
 * \brief  Reads the lines of .htpasswd (with sudo).
 * \param[in]  folder  The web folder
 * \param[out] error   Set to the reason if it cannot be read
 * \return  Its lines, without empty ones (char *, free with
 *          g_ptr_array_unref()); empty if there is no file; or NULL
 */
static GPtrArray *ReadPasswordLines(const char *folder, GString *error)
{
    char      *path  = g_build_filename(folder, ".htpasswd", NULL);
    char      *text  = NULL;
    char     **split = NULL;
    GPtrArray *lines = NULL;
    int        i;

    if(!WebIsFolder(folder, error))
        ;
    else if(!g_file_test(path, G_FILE_TEST_EXISTS))
        lines = g_ptr_array_new_with_free_func(g_free);
    else if((text = ReadWebFile(path, error)) != NULL)
    {
        lines = g_ptr_array_new_with_free_func(g_free);
        split = g_strsplit(text, "\n", -1);
        for(i = 0; split[i] != NULL; i++)
            if(*g_strstrip(split[i]) != '\0')
                g_ptr_array_add(lines, g_strdup(split[i]));
        g_strfreev(split);
        explicit_bzero(text, strlen(text));
    }
    g_free(text);
    g_free(path);
    return(lines);
}

/**
 * \brief  Lists the users who can log in to the web site (reading
 *         .htpasswd with sudo).
 * \param[in]  folder  The web folder
 * \param[out] error   Set to the reason if they cannot be read
 * \return  The usernames in order (char *, free with
 *          g_ptr_array_unref()), or NULL
 */
GPtrArray *WebReadUsers(const char *folder, GString *error)
{
    GPtrArray *lines = ReadPasswordLines(folder, error);
    GPtrArray *users = NULL;
    guint      i;

    if(lines == NULL)
        return(NULL);
    users = g_ptr_array_new_with_free_func(g_free);
    for(i = 0; i < lines->len; i++)
    {
        const char *line  = lines->pdata[i];
        const char *colon = strchr(line, ':');
        if((*line != '#') && (colon != NULL))
            g_ptr_array_add(users, g_strndup(line, colon - line));
    }
    g_ptr_array_sort(users, (GCompareFunc)g_strcmp0);
    g_ptr_array_unref(lines);
    return(users);
}

/**
 * \brief  Writes .htpasswd (with sudo), owned by the web server's user
 *         and readable only by it, and makes .htsecret, the secret that
 *         signs login cookies, if there is none.
 * \param[in]  folder  The web folder
 * \param[in]  lines   The lines of .htpasswd
 * \param[out] error   Set to the reason if they cannot be written
 * \return  TRUE if they were written
 */
static gboolean WritePasswordLines(const char *folder, GPtrArray *lines,
                                   GString *error)
{
    const char *owner  = WebServerUser();
    char       *path   = g_build_filename(folder, ".htpasswd", NULL);
    char       *secret = g_build_filename(folder, ".htsecret", NULL);
    GString    *text   = g_string_new(NULL);
    char       *random = NULL;
    gboolean    ok     = (owner != NULL);
    guint       i;

    if(!ok)
        g_string_printf(error, "There is no web server user (apache or "
                        "www-data) to own the logins.");
    for(i = 0; i < lines->len; i++)
        g_string_append_printf(text, "%s\n", (char *)lines->pdata[i]);
    ok = ok && WriteWebFile(text->str, path, owner, "600", error);
    if(ok && !g_file_test(secret, G_FILE_TEST_EXISTS) &&
       (ok = ((random = RandomText(SECRET_LENGTH, error)) != NULL)))
    {
        g_string_printf(text, "%s\n", random);
        ok = WriteWebFile(text->str, secret, owner, "600", error);
    }
    explicit_bzero(text->str, text->len);
    g_string_free(text, TRUE);
    g_free(random);
    g_free(secret);
    g_free(path);
    return(ok);
}

/**
 * \brief  Finds a user's line in .htpasswd.
 * \param[in] lines  The lines
 * \param[in] user   The username
 * \return  Its index, or -1
 */
static int FindUser(GPtrArray *lines, const char *user)
{
    size_t length = strlen(user);
    guint  i;

    for(i = 0; i < lines->len; i++)
        if(!strncmp(lines->pdata[i], user, length) &&
           (((char *)lines->pdata[i])[length] == ':'))
            return((int)i);
    return(-1);
}

/**
 * \brief  Adds a user who can log in to the web site, or gives them a
 *         new password (with sudo).
 * \param[in]  folder    The web folder
 * \param[in]  user      Username: 1 to 32 letters, digits or . _ @ -
 * \param[in]  password  Password: at least WEB_MIN_PASSWORD characters
 * \param[out] added     TRUE if the user is new
 * \param[out] error     Set to the reason if it cannot be done
 * \return  TRUE if it was done
 */
gboolean WebSetPassword(const char *folder, const char *user,
                        const char *password, gboolean *added,
                        GString *error)
{
    GPtrArray *lines = NULL;
    char      *hash  = NULL;
    gboolean   ok    = FALSE;
    int        at;

    if((strlen(user) > 32) || strpbrk(user, ":/") ||
       !WebCheckName(user, "Username", error))
    {
        g_string_printf(error, "A username must be 1 to 32 letters, digits "
                        "or . _ @ -");
        return(FALSE);
    }
    if(g_utf8_strlen(password, -1) < WEB_MIN_PASSWORD)
    {
        g_string_printf(error, "A password must be at least %d characters.",
                        WEB_MIN_PASSWORD);
        return(FALSE);
    }
    if(((hash = HashPassword(password, error)) != NULL) &&
       ((lines = ReadPasswordLines(folder, error)) != NULL))
    {
        at     = FindUser(lines, user);
        *added = (at < 0);
        if(*added)
            g_ptr_array_add(lines, g_strconcat(user, ":", hash, NULL));
        else
        {
            g_free(lines->pdata[at]);
            lines->pdata[at] = g_strconcat(user, ":", hash, NULL);
        }
        ok = WritePasswordLines(folder, lines, error);
        g_ptr_array_unref(lines);
    }
    g_free(hash);
    return(ok);
}

/**
 * \brief  Removes a user, so they can no longer log in to the web site
 *         (they are logged out straight away).
 * \param[in]  folder  The web folder
 * \param[in]  user    The username
 * \param[out] error   Set to the reason if they cannot be removed
 * \return  TRUE if they were removed
 */
gboolean WebRemoveUser(const char *folder, const char *user, GString *error)
{
    GPtrArray *lines = ReadPasswordLines(folder, error);
    gboolean   ok    = (lines != NULL);
    int        at    = ok ? FindUser(lines, user) : -1;

    if(ok && (at < 0))
    {
        g_string_printf(error, "There is no user %s.", user);
        ok = FALSE;
    }
    if(ok)
    {
        g_ptr_array_remove_index(lines, at);
        ok = WritePasswordLines(folder, lines, error);
    }
    if(lines != NULL)
        g_ptr_array_unref(lines);
    return(ok);
}
