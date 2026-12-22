/**
 * \file   config.c
 * \brief  Settings from winemanager.conf: duty and VAT rates, bottle
 *         sizes and status names.
 *
 * The built-in settings are winemanager.conf itself, turned into a C
 * string (defaults.h) by the Makefile, so there is only one copy of
 * them. A settings file only needs the values that differ.
 */

#include <math.h>
#include <glib/gstdio.h>
#include "config.h"
#include "defaults.h"

/** Name of the settings file in the user's configuration folder. */
#define CONFIG_FILE_NAME "winemanager.conf"

/** Comment written above the duty rate when it is saved; %s is the
    date it was saved. */
#define RATE_COMMENT                                                    \
    " UK alcohol duty on wine (still or sparkling) of 8.5%% to 22%%\n"    \
    " alcohol, in pounds per litre of pure alcohol. Rates change each\n" \
    " 1 February; see https://www.gov.uk/guidance/alcohol-duty-rates\n"  \
    " Last set with winemanager on %s."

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
 * \brief  Reads a setting that is a number and checks its range.
 * \param[in]  config  The settings
 * \param[in]  group   Group, e.g. "duty"
 * \param[in]  key     Key, e.g. "rate"
 * \param[in]  lowest  Smallest value allowed
 * \param[in]  highest Largest value allowed
 * \param[out] number  The value
 * \param[out] error   Set to the reason if it is missing or wrong
 * \return  TRUE if the value is a number in range
 */
static gboolean ConfigNumber(const Config *config, const char *group,
                             const char *key, double lowest,
                             double highest, double *number,
                             GString *error)
{
    char *value = ConfigValue(config, group, key);
    char *end   = NULL;

    if(value != NULL)
        *number = g_ascii_strtod(value, &end);

    if((value == NULL) || (*value == '\0') || (*end != '\0') ||
       (*number < lowest) || (*number > highest))
    {
        g_string_printf(error, "Setting %s in [%s] of %s must be a number "
                        "from %g to %g.", key, group, config->source,
                        lowest, highest);
        g_free(value);
        return(FALSE);
    }
    g_free(value);
    return(TRUE);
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
 * \brief  Reads the duty, VAT and status settings into the Config's
 *         fields, after loading or after a setting has been changed.
 * \param[in,out] config  The settings
 * \param[out]    error   Set to the reason if a setting is wrong
 * \return  TRUE if every setting is valid
 */
gboolean ConfigRefresh(Config *config, GString *error)
{
    double unused = 0.0;

    if(!ConfigNumber(config, "duty", "rate", 0.0, 1000.0,
                     &config->dutyRate, error) ||
       !ConfigNumber(config, "duty", "abv", 0.0, 100.0, &config->abv,
                     error) ||
       !ConfigNumber(config, "duty", "vat", 0.0, 100.0, &config->vat,
                     error) ||
       !ConfigNumber(config, "sizes", "Bottle", 0.0, 100.0, &unused, error))
        return(FALSE);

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
 * \brief  Loads the settings.
 * \param[in]  path   Settings file named with -c, or NULL for
 *                    ~/.config/winemanager.conf (if it exists)
 * \param[out] error  Set to the reason if they cannot be loaded
 * \return  The settings (free with ConfigFree()), or NULL
 */
Config *ConfigLoad(const char *path, GString *error)
{
    Config *config = g_new0(Config, 1);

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
 * \return  The litres, or 0 if the size is not set (or not valid)
 */
double ConfigSizeLitres(const Config *config, const char *size)
{
    char  *value  = ConfigValue(config, "sizes", size);
    char  *end    = NULL;
    double litres = 0.0;

    if(value != NULL)
        litres = g_ascii_strtod(value, &end);
    if((value == NULL) || (end == value) || (*end != '\0') ||
       (litres < 0.0) || (litres > 100.0))
        litres = 0.0;

    g_free(value);
    return(litres);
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
 * \brief  Changes a number setting. Call ConfigRefresh() afterwards,
 *         and ConfigSave() to keep it.
 * \param[in,out] config  The settings
 * \param[in]     group   Group, e.g. "duty"
 * \param[in]     key     Key, e.g. "rate"
 * \param[in]     value   The new value
 */
void ConfigSetNumber(Config *config, const char *group, const char *key,
                     double value)
{
    char text[G_ASCII_DTOSTR_BUF_SIZE];

    /* Up to 6 significant figures, so 30.62 is written as 30.62 */
    g_ascii_formatd(text, sizeof(text), "%.6g", value);
    ConfigSetText(config, group, key, text);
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
 * \brief  Writes the settings to the settings file (savePath),
 *         creating it and its folder if need be. The comment above the
 *         duty rate records the date.
 * \param[in,out] config  The settings; source becomes the file
 * \param[out]    error   Set to the reason if it cannot be written
 * \return  TRUE if the file was written
 */
gboolean ConfigSave(Config *config, GString *error)
{
    GDateTime *now     = g_date_time_new_now_local();
    char      *date    = g_date_time_format(now, "%-d %B %Y");
    char      *comment = g_strdup_printf(RATE_COMMENT, date);
    char      *folder  = g_path_get_dirname(config->savePath);
    GError    *gerror  = NULL;
    gboolean   ok      = FALSE;

    ConfigEnsureFile(config);
    g_key_file_set_comment(config->file, "duty", "rate", comment, NULL);

    if(g_mkdir_with_parents(folder, 0755) != 0)
        g_string_printf(error, "Cannot make the folder %s.", folder);
    else if(!g_key_file_save_to_file(config->file, config->savePath,
                                     &gerror))
        g_string_printf(error, "Cannot write %s: %s", config->savePath,
                        gerror->message);
    else
    {
        g_free(config->source);
        config->source = g_strdup(config->savePath);
        ok = TRUE;
    }

    g_clear_error(&gerror);
    g_free(folder);
    g_free(comment);
    g_free(date);
    g_date_time_unref(now);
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
        g_string_printf(error, "The duty cannot be worked out: add the "
                        "size \"%s\" to [sizes] in %s, in litres.",
                        size ? size : "", config->source);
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
