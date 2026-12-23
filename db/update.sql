-- Brings a database made with an older create.sql up to date, keeping
-- every wine. It can be run more than once: anything already done is
-- left alone. install.sh runs it on an existing database; by hand:
--    psql -d winetracker -f db/update.sql
--
-- December 2026: duty, strength and VAT move from winemanager.conf and the
-- web site's config.pm into the database (the settings table), and the
-- litres in each bottle size into the sizes table, so that winemanager's
-- Config tab changes them for both.

CREATE TABLE IF NOT EXISTS settings (
   name   VARCHAR(30) PRIMARY KEY,
   value  VARCHAR(80)
);
GRANT SELECT ON settings TO PUBLIC;

INSERT INTO settings SELECT 'duty_rate', '30.62'
   WHERE NOT EXISTS (SELECT 1 FROM settings WHERE name = 'duty_rate');
INSERT INTO settings SELECT 'abv', '14'
   WHERE NOT EXISTS (SELECT 1 FROM settings WHERE name = 'abv');
INSERT INTO settings SELECT 'vat', '20'
   WHERE NOT EXISTS (SELECT 1 FROM settings WHERE name = 'vat');

DO $$
BEGIN
   IF NOT EXISTS (SELECT 1 FROM information_schema.columns
                  WHERE table_schema = current_schema()
                    AND table_name   = 'sizes'
                    AND column_name  = 'litres') THEN
      ALTER TABLE sizes ADD COLUMN litres REAL;
   END IF;
END
$$;

UPDATE sizes SET litres = 0.75  WHERE TRIM(name) = 'Bottle' AND litres IS NULL;
UPDATE sizes SET litres = 0.375 WHERE TRIM(name) = 'Half'   AND litres IS NULL;
UPDATE sizes SET litres = 1.5   WHERE TRIM(name) = 'Magnum' AND litres IS NULL;
