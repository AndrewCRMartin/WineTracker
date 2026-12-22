/**
 * \file   forms.c
 * \brief  The forms the program shows, and the fields on each one.
 *
 * This is the file to edit when the database changes.
 *
 * To add a field that is stored directly in the collection table:
 *   1. ALTER TABLE collection ADD COLUMN ... in the database (and in
 *      db/create.sql).
 *   2. Add a line to gWineFields below, naming the column and the
 *      converter that suits it (ConvertText, ConvertInteger,
 *      ConvertMoney, ...).
 *
 * To add a field that is chosen from its own lookup table:
 *   1. Create the table with an integer key and a text column, e.g.
 *      CREATE TABLE grapes (grapeid INT PRIMARY KEY, name CHAR(30));
 *      INSERT INTO grapes VALUES (0, '');
 *      and add a grapeid column to collection that refers to it.
 *   2. Add a line to gWineFields with table, key and name filled in and
 *      ConvertInteger as the converter (it stores the ID).
 *
 * To fill a column automatically when a row is added (as the date in
 * "updated" is), add it to gWineAutos with a function that makes its
 * value; see AutoToday() in convert.c.
 *
 * To add a form for another table, write a Field array and a FormSpec
 * like the ones below, and give it a tab in the gPages list in main.c.
 *
 * Table and column names here are put straight into SQL, so they must
 * be plain names; what the user types is always passed as a parameter.
 */

#include "fields.h"

/** Lookup field: label, collection column, table, key, required, hint */
#define LOOKUP(label, column, table, key, required, hint)               \
    { label, column, table, key, "name", ConvertInteger, NULL,          \
      required, hint }

/** Field stored in the collection table itself */
#define DIRECT(label, column, convert, show, required, hint)            \
    { label, column, NULL, NULL, NULL, convert, show, required, hint }

/** The fields of a wine, in the order they are shown. */
static const Field gWineFields[] =
{
    LOOKUP("Wine name", "winenameid", "winenames", "winenameid", TRUE,
           "Name of the wine"),
    LOOKUP("Type",      "typeid",     "types",     "typeid",     TRUE,
           "Red, White, Rose, Dessert, Port, Sparkling ..."),
    LOOKUP("Region",    "regionid",   "region",    "regionid",   TRUE,
           "Region the wine comes from"),
    LOOKUP("Producer",  "prodid",     "producers", "prodid",     FALSE,
           "Who made the wine (often left empty)"),
    DIRECT("Vintage",   "vintage",    ConvertVintage, SHOW_VINTAGE, FALSE,
           "Year; NV for non-vintage; [2010] for an NV wine bought in 2010"),
    DIRECT("Bottles",   "bottles",    ConvertInteger, NULL,      TRUE,
           "Number of bottles bought"),
    LOOKUP("Location",  "locid",      "locations", "locid",      FALSE,
           "Where the bottles are kept (for wine in bond, the merchant)"),
    DIRECT("Price",     "price",      ConvertMoney, NULL,        FALSE,
           "Price paid per bottle, in pounds"),
    LOOKUP("Status",    "statusid",   "status",    "statusid",   TRUE,
           "Where the wine is held: At home, In bond, Tax paid"),
    LOOKUP("Size",      "sizeid",     "sizes",     "sizeid",     TRUE,
           "Bottle, Half, Magnum ..."),
    LOOKUP("Vendor",    "vendorid",   "vendor",    "vendorid",   FALSE,
           "Who it was bought from"),
    DIRECT("Bracket",   "bracket",    ConvertText, NULL,         FALSE,
           "Quality bracket, e.g. Good or Very Good"),
    DIRECT("Drink",     "drink",      ConvertDrink, NULL,        FALSE,
           "Drinking window: 2020-2030, 2020- or -2030"),
    DIRECT("Score",     "scores",     ConvertText, NULL,         FALSE,
           "Critics' scores"),
    DIRECT("Notes",     "notes",      ConvertText, NULL,         FALSE,
           "Any notes"),
    DIRECT("Current price", "cprice", ConvertMoney, NULL,        FALSE,
           "Current value per bottle, in pounds"),
};

/** Columns filled in automatically when a wine is added. */
static const AutoColumn gWineAutos[] =
{
    { "updated", AutoToday },   /* Date updated: the day it is added */
};

/** The form for adding a wine to the collection. */
const FormSpec gWineForm =
{
    "Add wine",
    "collection",
    "collectionid",
    "wine",
    "Producer,Wine name,Vintage",
    gWineFields,
    G_N_ELEMENTS(gWineFields),
    gWineAutos,
    G_N_ELEMENTS(gWineAutos)
};
