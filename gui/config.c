/**
 * \file   config.c
 * \brief  The settings: the database connection, status names and
 *         default values from winemanager.conf, and the duty,
 *         strength, VAT and bottle litres, which are kept in the
 *         database (see settings.c).
 *
 * The built-in settings are winemanager.conf itself, turned into a C
 * string (defaults.h) by the Makefile, so there is only one copy of
 * them. A settings file only needs the values that differ.
 */

#include <math.h>
#include <sys/stat.h>
#include <glib/gstdio.h>
#include "config.h"
#include "defaults.h"

/** Name of the settings file in the user's configuration folder. */
#define CONFIG_FILE_NAME "winemanager.conf"

/** Groups that older settings files have, whose settings are now kept
    in the database: saving the file drops them. */
static const char *gOldGroups[] = { "duty", "sizes" };

/**
 * \brief  Reads a setting, from the settings file if it has it, or
 *         else from the built-in settings.
 * \param[in] config  The settings
 * \param[in] group   Group, e.g. "duty"
 * \param[in] key     Key, e.g. "rate"
 * \return  The value (free it with g_free()), or NULL if neither has it
 */
static char *ConfigValue(const Config *config, const char *group,
                         const char *key)
{
    char *value = NULL;

    if(config->file != NULL)
        value = g_key_file_get_value(config->file, group, key, NULL);
    if(value == NULL)
        value = g_key_file_get_value(config->defaults, group, key, NULL);
    if(value != NULL)
        g_strstrip(value);
    return(value);
}

/**
 * \brief  Opens the settings file: the one named, or else the one in
 *         the user's configuration folder if there is one.
 * \param[in,out] config  The settings; file, source and savePath are
 *                        set
 * \param[in]     path    File named with -c, or NULL
 * \param[out]    error   Set to the reason if it cannot be read
 * \return  TRUE unless a file exists (or was named) and cannot be read
 */
static gboolean ConfigOpenFile(Config *config, const char *path,
                               GString *error)
{
    char   *file    = NULL;
    GError *gerror  = NULL;

    file = (path != NULL) ? g_strdup(path)
                          : g_build_filename(g_get_user_config_dir(),
                                             CONFIG_FILE_NAME, NULL);
    config->savePath = file;
    if((path == NULL) && !g_file_test(file, G_FILE_TEST_EXISTS))
    {
        config->source = g_strdup("the built-in settings");
        return(TRUE);
    }

    /* Comments are kept so that saving does not lose them */
    config->source = g_strdup(file);
    config->file   = g_key_file_new();
    if(!g_key_file_load_from_file(config->file, file,
                                  G_KEY_FILE_KEEP_COMMENTS, &gerror))
    {
        g_string_printf(error, "Cannot read the settings file %s: %s",
                        file, gerror->message);
        g_clear_error(&gerror);
        return(FALSE);
    }
    return(TRUE);
}

/**
 * \brief  Reads the status settings into the Config's fields, after
 *         loading or after a setting has been changed.
 * \param[in,out] config  The settings
 * \param[out]    error   Set to the reason if a setting is wrong
 * \return  TRUE if every setting is valid
 */
gboolean ConfigRefresh(Config *config, GString *error)
{
    g_free(config->homeStatus);
    g_free(config->bondStatus);
    g_free(config->paidStatus);
    config->homeStatus = ConfigValue(config, "status", "home");
    config->bondStatus = ConfigValue(config, "status", "bond");
    config->paidStatus = ConfigValue(config, "status", "paid");
    if((config->homeStatus == NULL) || (config->bondStatus == NULL) ||
       (config->paidStatus == NULL) || (*config->homeStatus == '\0') ||
       (*config->bondStatus == '\0') || (*config->paidStatus == '\0'))
    {
        g_string_printf(error, "Settings home, bond and paid in [status] "
                        "of %s are needed.", config->source);
        return(FALSE);
    }
    return(TRUE);
}

/**
 * \brief  Loads the settings from the file. The duty, strength, VAT
 *         and bottle litres are read from the database afterwards, by
 *         SettingsLoad().
 * \param[in]  path   Settings file named with -c, or NULL for
 *                    ~/.config/winemanager.conf (if it exists)
 * \param[out] error  Set to the reason if they cannot be loaded
 * \return  The settings (free with ConfigFree()), or NULL
 */
Config *ConfigLoad(const char *path, GString *error)
{
    Config *config = g_new0(Config, 1);

    config->litres = g_hash_table_new_full(g_str_hash, g_str_equal,
                                           g_free, g_free);

    config->defaults = g_key_file_new();
    g_key_file_load_from_data(config->defaults, CONFIG_DEFAULTS, -1,
                              G_KEY_FILE_KEEP_COMMENTS, NULL);

    if(ConfigOpenFile(config, path, error) && ConfigRefresh(config, error))
        return(config);

    ConfigFree(config);
    return(NULL);
}

/**
 * \brief  Finds the litres in a bottle size.
 * \param[in] config  The settings
 * \param[in] size    Size name, e.g. "Magnum"
 * \return  The litres, or 0 if the size is not known (or has none)
 */
double ConfigSizeLitres(const Config *config, const char *size)
{
    const double *litres = (size != NULL) ?
                           g_hash_table_lookup(config->litres, size) : NULL;

    return((litres != NULL) ? *litres : 0.0);
}

/**
 * \brief  Sets the litres in a bottle size. SettingsSave() keeps it.
 * \param[in,out] config  The settings
 * \param[in]     size    Size name, e.g. "Magnum"
 * \param[in]     litres  Its litres (0 if not known)
 */
void ConfigSetLitres(Config *config, const char *size, double litres)
{
    double *value = g_new(double, 1);

    *value = litres;
    g_hash_table_insert(config->litres, g_strdup(size), value);
}

/**
 * \brief  Makes sure there is a settings file to change: if the
 *         built-in settings are in use, starts from a copy of them,
 *         with their comments.
 * \param[in,out] config  The settings
 */
static void ConfigEnsureFile(Config *config)
{
    if(config->file != NULL)
        return;

    config->file = g_key_file_new();
    g_key_file_load_from_data(config->file, CONFIG_DEFAULTS, -1,
                              G_KEY_FILE_KEEP_COMMENTS, NULL);
}

/**
 * \brief  Reads a text setting, from the settings file if it has it,
 *         or else from the built-in settings.
 * \param[in] config  The settings
 * \param[in] group   Group, e.g. "database"
 * \param[in] key     Key, e.g. "host"
 * \return  The value, without spaces at either end (free it with
 *          g_free()), or NULL if neither has it
 */
char *ConfigText(const Config *config, const char *group, const char *key)
{
    return(ConfigValue(config, group, key));
}

/**
 * \brief  Tells whether the settings file (not the built-in settings)
 *         has a group, e.g. whether a database has been set up.
 * \param[in] config  The settings
 * \param[in] group   Group, e.g. "database"
 * \return  TRUE if it has
 */
gboolean ConfigHasGroup(const Config *config, const char *group)
{
    return((config->file != NULL) &&
           g_key_file_has_group(config->file, group));
}

/**
 * \brief  Adds a keyword and value to a libpq connection string, in
 *         quotes, unless the value is empty.
 * \param[in,out] conninfo  The connection string
 * \param[in]     keyword   e.g. "dbname"
 * \param[in]     value     Its value (may be NULL)
 */
static void AddConnValue(GString *conninfo, const char *keyword,
                         const char *value)
{
    const char *c;

    if((value == NULL) || (*value == '\0'))
        return;
    if(conninfo->len > 0)
        g_string_append_c(conninfo, ' ');
    g_string_append_printf(conninfo, "%s='", keyword);
    for(c = value; *c != '\0'; c++)
    {
        if((*c == '\'') || (*c == '\\'))
            g_string_append_c(conninfo, '\\');
        g_string_append_c(conninfo, *c);
    }
    g_string_append_c(conninfo, '\'');
}

/**
 * \brief  Makes a libpq connection string, leaving out anything empty.
 * \param[in] name      Database name
 * \param[in] host      Computer it is on ("" for this one, through the
 *                      local socket)
 * \param[in] user      PostgreSQL username ("" for the login name)
 * \param[in] password  Password ("" for none, or ~/.pgpass)
 * \return  The connection string (free it with g_free())
 */
char *ConfigMakeConnInfo(const char *name, const char *host,
                         const char *user, const char *password)
{
    GString *conninfo = g_string_new(NULL);

    AddConnValue(conninfo, "dbname", name);
    AddConnValue(conninfo, "host", host);
    AddConnValue(conninfo, "user", user);
    AddConnValue(conninfo, "password", password);
    return(g_string_free(conninfo, FALSE));
}

/**
 * \brief  Makes the libpq connection string for the database in the
 *         [database] settings: name, host, user and password.
 * \param[in] config  The settings
 * \return  The connection string (free it with g_free())
 */
char *ConfigConnInfo(const Config *config)
{
    char *name     = ConfigValue(config, "database", "name");
    char *host     = ConfigValue(config, "database", "host");
    char *user     = ConfigValue(config, "database", "user");
    char *password = ConfigValue(config, "database", "password");
    char *conninfo = ConfigMakeConnInfo(name, host, user, password);

    g_free(name);
    g_free(host);
    g_free(user);
    g_free(password);
    return(conninfo);
}

/**
 * \brief  Changes a text setting. Call ConfigRefresh() afterwards, and
 *         ConfigSave() to keep it.
 * \param[in,out] config  The settings
 * \param[in]     group   Group, e.g. "status"
 * \param[in]     key     Key, e.g. "home"
 * \param[in]     text    The new value
 */
void ConfigSetText(Config *config, const char *group, const char *key,
                   const char *text)
{
    ConfigEnsureFile(config);
    g_key_file_set_value(config->file, group, key, text);
}

/** Comment written above a form's group of default values; %s is the
    form's title. */
#define DEFAULTS_COMMENT                                                \
    " Values filled in on the %s form when winemanager starts and when\n" \
    " Reset is pressed, by field name, e.g. Status=In bond. They can be\n" \
    " set on the Config tab."

/**
 * \brief  Finds the default value of a field on a form.
 * \param[in] config  The settings
 * \param[in] form    The form's title, e.g. "Add wine" (its group)
 * \param[in] label   The field's label, e.g. "Status"
 * \return  The value (free it with g_free()), or NULL if there is none
 */
char *ConfigDefault(const Config *config, const char *form,
                    const char *label)
{
    char *value = ConfigValue(config, form, label);

    if((value != NULL) && (*value == '\0'))
    {
        g_free(value);
        value = NULL;
    }
    return(value);
}

/**
 * \brief  Sets or (if text is empty) removes the default value of a
 *         field on a form. Call ConfigSave() to keep it.
 * \param[in,out] config  The settings
 * \param[in]     form    The form's title, e.g. "Add wine" (its group)
 * \param[in]     label   The field's label, e.g. "Status"
 * \param[in]     text    The default value, or "" for none
 */
void ConfigSetDefault(Config *config, const char *form, const char *label,
                      const char *text)
{
    ConfigEnsureFile(config);
    if(!g_key_file_has_group(config->file, form))
    {
        char *comment = g_strdup_printf(DEFAULTS_COMMENT, form);

        g_key_file_set_value(config->file, form, label, "");
        g_key_file_set_comment(config->file, form, NULL, comment, NULL);
        g_free(comment);
    }

    if(*text == '\0')
        g_key_file_remove_key(config->file, form, label, NULL);
    else
        g_key_file_set_value(config->file, form, label, text);
}

/**
 * \brief  Writes a key file that only its owner may read, from the
 *         moment it is made.
 * \param[in]  file    The key file
 * \param[in]  path    Where to write it
 * \param[out] gerror  Set to the reason if it cannot be written
 * \return  TRUE if it was written
 */
static gboolean SavePrivately(GKeyFile *file, const char *path,
                              GError **gerror)
{
    mode_t   old = umask(077);
    gboolean ok  = g_key_file_save_to_file(file, path, gerror);

    umask(old);
    return(ok);
}

/**
 * \brief  Writes the settings to the settings file (savePath),
 *         creating it and its folder if need be. Groups whose settings
 *         are now in the database (gOldGroups) are dropped. Only its
 *         owner may read it, as it may hold the database password.
 * \param[in,out] config  The settings; source becomes the file
 * \param[out]    error   Set to the reason if it cannot be written
 * \return  TRUE if the file was written
 */
gboolean ConfigSave(Config *config, GString *error)
{
    char     *folder = g_path_get_dirname(config->savePath);
    GError   *gerror = NULL;
    gboolean  ok     = FALSE;
    guint     i;

    ConfigEnsureFile(config);
    for(i = 0; i < G_N_ELEMENTS(gOldGroups); i++)
        g_key_file_remove_group(config->file, gOldGroups[i], NULL);

    if(g_mkdir_with_parents(folder, 0755) != 0)
        g_string_printf(error, "Cannot make the folder %s.", folder);
    else if(!SavePrivately(config->file, config->savePath, &gerror))
        g_string_printf(error, "Cannot write %s: %s", config->savePath,
                        gerror->message);
    else if(g_chmod(config->savePath, 0600) != 0)
        g_string_printf(error, "Cannot make %s private.", config->savePath);
    else
    {
        g_free(config->source);
        config->source = g_strdup(config->savePath);
        ok = TRUE;
    }

    g_clear_error(&gerror);
    g_free(folder);
    return(ok);
}

/**
 * \brief  Frees the settings.
 * \param[in] config  The settings (may be NULL)
 */
void ConfigFree(Config *config)
{
    if(config == NULL)
        return;

    if(config->file != NULL)
        g_key_file_free(config->file);
    g_key_file_free(config->defaults);
    g_hash_table_destroy(config->litres);
    g_free(config->homeStatus);
    g_free(config->bondStatus);
    g_free(config->paidStatus);
    g_free(config->source);
    g_free(config->savePath);
    g_free(config);
}

/**
 * \brief  Works out the duty on one bottle, from its size, the strength
 *         assumed for every wine, and the duty rate.
 * \param[in]  config  The settings
 * \param[in]  size    Bottle size name, e.g. "Bottle" or "Magnum"
 * \param[out] duty    Duty in pounds
 * \param[out] error   Set to the reason if the size is not known
 * \return  TRUE if the duty could be worked out
 */
gboolean ConfigBottleDuty(const Config *config, const char *size,
                          double *duty, GString *error)
{
    double litres = ((size != NULL) && (*size != '\0')) ?
                    ConfigSizeLitres(config, size) : 0.0;

    if(litres <= 0.0)
    {
        g_string_printf(error, "The duty cannot be worked out: set the "
                        "litres in a \"%s\" on the Config tab.",
                        size ? size : "");
        return(FALSE);
    }

    *duty = litres * (config->abv / 100.0) * config->dutyRate;
    return(TRUE);
}

/**
 * \brief  Works out the price of a bottle taken out of bond: the price
 *         in bond plus duty, plus VAT on both, rounded to the penny.
 * \param[in]  config  The settings
 * \param[in]  size    Bottle size name
 * \param[in]  price   Price per bottle in bond, in pounds
 * \param[out] result  Price per bottle with duty and VAT paid
 * \param[out] error   Set to the reason if it cannot be worked out
 * \return  TRUE if the price could be worked out
 */
gboolean ConfigDutyPaidPrice(const Config *config, const char *size,
                             double price, double *result,
                             GString *error)
{
    double duty = 0.0;

    if(!ConfigBottleDuty(config, size, &duty, error))
        return(FALSE);

    *result = round((price + duty) * (1.0 + config->vat / 100.0) * 100.0)
              / 100.0;
    return(TRUE);
}
