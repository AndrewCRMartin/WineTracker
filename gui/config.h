/**
 * \file   config.h
 * \brief  The settings: the database connection, status names and
 *         default values from winemanager.conf, and the duty,
 *         strength, VAT and bottle litres from the database (see
 *         settings.c).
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
    GHashTable *litres;      /**< Litres (double *) in each bottle
                                  size, by size name                   */
    GKeyFile   *file;        /**< The settings file, or NULL           */
    GKeyFile   *defaults;    /**< The built-in settings                */
    char       *homeStatus;  /**< Status name for wine at home         */
    char       *bondStatus;  /**< Status name for wine in bond         */
    char       *paidStatus;  /**< Status name for wine in duty-paid
                                  storage                              */
    char       *source;      /**< Where the settings came from         */
    char       *savePath;    /**< File the settings are saved to       */
} Config;

Config  *ConfigLoad(const char *path, GString *error);
void     ConfigFree(Config *config);
gboolean ConfigRefresh(Config *config, GString *error);
double   ConfigSizeLitres(const Config *config, const char *size);
void     ConfigSetLitres(Config *config, const char *size, double litres);
char    *ConfigText(const Config *config, const char *group,
                    const char *key);
void     ConfigSetText(Config *config, const char *group, const char *key,
                       const char *text);
gboolean ConfigHasGroup(const Config *config, const char *group);
char    *ConfigMakeConnInfo(const char *name, const char *host,
                            const char *user, const char *password);
char    *ConfigConnInfo(const Config *config);
gboolean ConfigSave(Config *config, GString *error);
char    *ConfigDefault(const Config *config, const char *form,
                       const char *label);
void     ConfigSetDefault(Config *config, const char *form,
                          const char *label, const char *text);
gboolean ConfigBottleDuty(const Config *config, const char *size,
                          double *duty, GString *error);
gboolean ConfigDutyPaidPrice(const Config *config, const char *size,
                             double price, double *result,
                             GString *error);

#endif
