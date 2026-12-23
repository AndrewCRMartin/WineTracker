/**
 * \file   settings.h
 * \brief  Duty, strength, VAT and the litres in each bottle size: kept
 *         in the database, so that the web site uses them too.
 */

#ifndef SETTINGS_H
#define SETTINGS_H

#include <glib.h>
#include <libpq-fe.h>
#include "config.h"

gboolean SettingsLoad(PGconn *conn, Config *config, GString *error);
gboolean SettingsSave(PGconn *conn, Config *config, GString *error);

#endif
