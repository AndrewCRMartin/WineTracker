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
#include "config.h"
#include "defaults.h"

/** Name of the settings file in the user's configuration folder. */
#define CONFIG_FILE_NAME "winemanager.conf"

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
 * \param[in,out] config  The settings; file and source are set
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
    if((path == NULL) && !g_file_test(file, G_FILE_TEST_EXISTS))
    {
        config->source = g_strdup("the built-in settings");
        g_free(file);
        return(TRUE);
    }

    config->source = file;
    config->file   = g_key_file_new();
    if(!g_key_file_load_from_file(config->file, file, G_KEY_FILE_NONE,
                                  &gerror))
    {
        g_string_printf(error, "Cannot read the settings file %s: %s",
                        file, gerror->message);
        g_clear_error(&gerror);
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
    double  unused = 0.0;

    config->defaults = g_key_file_new();
    g_key_file_load_from_data(config->defaults, CONFIG_DEFAULTS, -1,
                              G_KEY_FILE_NONE, NULL);

    if(ConfigOpenFile(config, path, error) &&
       ConfigNumber(config, "duty", "rate", 0.0, 1000.0,
                    &config->dutyRate, error) &&
       ConfigNumber(config, "duty", "abv", 0.0, 100.0, &config->abv,
                    error) &&
       ConfigNumber(config, "duty", "vat", 0.0, 100.0, &config->vat,
                    error) &&
       ConfigNumber(config, "sizes", "Bottle", 0.0, 100.0, &unused, error))
    {
        config->homeStatus = ConfigValue(config, "status", "home");
        config->bondStatus = ConfigValue(config, "status", "bond");
        if((config->homeStatus != NULL) && (config->bondStatus != NULL))
            return(config);
        g_string_printf(error, "Settings home and bond in [status] of %s "
                        "are needed.", config->source);
    }

    ConfigFree(config);
    return(NULL);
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
    g_free(config->source);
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
    double litres = 0.0;

    if((size == NULL) || (*size == '\0') ||
       !ConfigNumber(config, "sizes", size, 0.0, 100.0, &litres, error))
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
