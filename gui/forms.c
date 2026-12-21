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
 * To add a form for another table, write a Field array and a FormSpec
 * like the ones below and add it to gForms: each form gets its own tab.
 *
 * Table and column names here are put straight into SQL, so they must
 * be plain names; what the user types is always passed as a parameter.
 */

#include "fields.h"

/** Shows a vintage as it was typed: 0 is NV, and -2010 is [2010],
    an NV wine bought in 2010. */
#define SHOW_VINTAGE                                                    \
    "CASE WHEN vintage = 0 THEN 'NV' "                                  \
    "WHEN vintage < 0 THEN '[' || CAST(-vintage AS TEXT) || ']' "       \
    "ELSE CAST(vintage AS TEXT) END"

/** Lookup field: label, collection column, table, key, required, hint */
#define LOOKUP(label, column, table, key, required, hint)               \
    { label, column, table, key, "name", ConvertInteger, NULL,          \
      required, hint }

/** Field stored in the collection table itself */
#define DIRECT(label, column, convert, show, required, hint)            \
    { label, column, NULL, NULL, NULL, convert, show, required, hint }

/** The fields of a wine, in the order of the columns in db/test.csv. */
static const Field gWineFields[] =
{
    LOOKUP("Status",    "statusid",   "status",    "statusid",   TRUE,
           "Where the wine is held: At home, In bond, Tax paid"),
    LOOKUP("Size",      "sizeid",     "sizes",     "sizeid",     TRUE,
           "Bottle, Half, Magnum ..."),
    LOOKUP("Region",    "regionid",   "region",    "regionid",   TRUE,
           "Region the wine comes from"),
    DIRECT("Bracket",   "bracket",    ConvertText, NULL,         FALSE,
           "Quality bracket, e.g. Good or Very Good"),
    LOOKUP("Type",      "typeid",     "types",     "typeid",     TRUE,
           "Red, White, Rose, Dessert, Port, Sparkling ..."),
    LOOKUP("Producer",  "prodid",     "producers", "prodid",     FALSE,
           "Who made the wine (often left empty)"),
    LOOKUP("Wine name", "winenameid", "winenames", "winenameid", TRUE,
           "Name of the wine"),
    DIRECT("Vintage",   "vintage",    ConvertVintage, SHOW_VINTAGE, FALSE,
           "Year; NV for non-vintage; [2010] for an NV wine bought in 2010"),
    DIRECT("Drink",     "drink",      ConvertDrink, NULL,        FALSE,
           "Drinking window: 2020-2030, 2020- or -2030"),
    DIRECT("Bottles",   "bottles",    ConvertInteger, NULL,      TRUE,
           "Number of bottles bought"),
    DIRECT("Price",     "price",      ConvertMoney, NULL,        FALSE,
           "Price paid per bottle, in pounds"),
    LOOKUP("Vendor",    "vendorid",   "vendor",    "vendorid",   FALSE,
           "Who it was bought from"),
    DIRECT("Score",     "scores",     ConvertText, NULL,         FALSE,
           "Critics' scores"),
    DIRECT("Notes",     "notes",      ConvertText, NULL,         FALSE,
           "Any notes"),
    DIRECT("Current price", "cprice", ConvertMoney, NULL,        FALSE,
           "Current value per bottle, in pounds"),
    DIRECT("Date updated",  "updated", ConvertText, NULL,        FALSE,
           "When the current price was checked"),
    LOOKUP("Location",  "locid",      "locations", "locid",      FALSE,
           "Where the bottles are kept"),
};

/** The form for adding a wine to the collection. */
static const FormSpec gWineForm =
{
    "Add a wine",
    "collection",
    "collectionid",
    "wine",
    "Producer,Wine name,Vintage",
    gWineFields,
    G_N_ELEMENTS(gWineFields)
};

/** Every form, one tab each. */
const FormSpec *gForms[] = { &gWineForm };

/** The number of forms in gForms. */
const int gNForms = G_N_ELEMENTS(gForms);
