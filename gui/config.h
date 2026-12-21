/**
 * \file   config.h
 * \brief  Settings from winemanager.conf: duty and VAT rates, bottle
 *         sizes and status names.
 */

#ifndef CONFIG_H
#define CONFIG_H

#include <glib.h>

/** The settings. */
typedef struct
{
    double      dutyRate;    /**< Duty, pounds per litre of alcohol    */
    double      abv;         /**< Strength assumed, percent alcohol    */
    double      vat;         /**< VAT, percent                         */
    GKeyFile   *file;        /**< The settings file, or NULL           */
    GKeyFile   *defaults;    /**< The built-in settings                */
    char       *homeStatus;  /**< Status name for wine at home         */
    char       *bondStatus;  /**< Status name for wine in bond         */
    char       *source;      /**< Where the settings came from         */
} Config;

Config  *ConfigLoad(const char *path, GString *error);
void     ConfigFree(Config *config);
gboolean ConfigBottleDuty(const Config *config, const char *size,
                          double *duty, GString *error);
gboolean ConfigDutyPaidPrice(const Config *config, const char *size,
                             double price, double *result,
                             GString *error);

#endif
