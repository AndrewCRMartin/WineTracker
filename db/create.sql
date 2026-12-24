CREATE TABLE producers (
   prodid INT PRIMARY KEY,
   name CHAR(30)
);

CREATE TABLE winenames (
   winenameid INT PRIMARY KEY,
   name       CHAR(80)
);

CREATE TABLE types (
   typeid   INT PRIMARY KEY,
   name     CHAR(10)
);

CREATE TABLE locations (
   locid    INT PRIMARY KEY,
   name     CHAR(30)
);

CREATE TABLE status (
   statusid INT PRIMARY KEY,
   name     CHAR(10)
);

CREATE TABLE sizes (
   sizeid INT PRIMARY KEY,
   name   CHAR(8),
   litres REAL               -- for working out duty
);

CREATE TABLE region (
   regionid INT PRIMARY KEY,
   name     CHAR(30)
);

CREATE TABLE vendor (
   vendorid INT PRIMARY KEY,
   name     CHAR(30)
);

CREATE TABLE collection (
   collectionid INT PRIMARY KEY,
   winenameid   INT,
   prodid       INT,
   typeid       INT,
   locid        INT,
   statusid     INT,
   regionid     INT,
   vendorid     INT,
   sizeid       INT,
   bottles      INT,
   vintage      INT,
   price        REAL,
   cprice       REAL,
   updated      char(20),
   bracket      char(20),
   drink        char(20),
   drink_from   INT,
   drink_to     INT,
   notes        char(80),
   scores       char(120),
   CONSTRAINT fk_collection_winenames FOREIGN KEY (winenameid)
              REFERENCES winenames (winenameid),
   CONSTRAINT fk_collection_producers FOREIGN KEY (prodid)
              REFERENCES producers (prodid),
   CONSTRAINT fk_collection_types FOREIGN KEY (typeid)
              REFERENCES types (typeid),
   CONSTRAINT fk_collection_sizes FOREIGN KEY (sizeid)
              REFERENCES sizes (sizeid),
   CONSTRAINT fk_collection_locations FOREIGN KEY (locid)
              REFERENCES locations (locid),
   CONSTRAINT fk_collection_status FOREIGN KEY (statusid)
              REFERENCES status (statusid),
   CONSTRAINT fk_collection_vendor FOREIGN KEY (vendorid)
              REFERENCES vendor (vendorid),
   CONSTRAINT fk_collection_region FOREIGN KEY (regionid)
              REFERENCES region (regionid)
);

-- Settings shared by winemanager and the web site, changed on
-- winemanager's Config tab:
--   duty_rate  UK duty on wine, pounds per litre of pure alcohol
--   abv        strength assumed for every wine, percent alcohol
--   vat        VAT, percent, charged on the price plus the duty
CREATE TABLE settings (
   name   VARCHAR(30) PRIMARY KEY,
   value  VARCHAR(80)
);

CREATE TABLE drunk (
   collectionid INT,
   bottles      INT,
   CONSTRAINT fk_drunk_collection FOREIGN KEY (collectionid)
              REFERENCES collection (collectionid)
);


-- -- Static definitions -- --

-- Put a default value into each table
INSERT INTO producers VALUES (0, '');
INSERT INTO winenames VALUES (0, '');
INSERT INTO types     VALUES (0, '');
INSERT INTO locations VALUES (0, '');
INSERT INTO status    VALUES (0, '');
INSERT INTO region    VALUES (0, '');
INSERT INTO vendor    VALUES (0, '');

-- Status
-- Note, these ID values are used directly in search.tt
INSERT INTO status VALUES (1, 'At home');
INSERT INTO status VALUES (2, 'In bond');
INSERT INTO status VALUES (3, 'Tax paid');

-- Size
INSERT INTO sizes VALUES (1, 'Bottle', 0.75);
INSERT INTO sizes VALUES (2, 'Half',   0.375);
INSERT INTO sizes VALUES (3, 'Magnum', 1.5);

-- Duty and VAT (30.62 is the duty rate from 1 February 2026; see
-- https://www.gov.uk/guidance/alcohol-duty-rates)
INSERT INTO settings VALUES ('duty_rate', '30.62');
INSERT INTO settings VALUES ('abv',       '14');
INSERT INTO settings VALUES ('vat',       '20');

-- The version of these tables: db/update.sql brings older ones up to it,
-- and winemanager offers to run it when the number here is lower than
-- its DB_SCHEMA_VERSION (gui/dbsetup.h). Change all three together.
INSERT INTO settings VALUES ('schema_version', '2');


GRANT SELECT ON producers  TO PUBLIC;
GRANT SELECT ON winenames  TO PUBLIC;
GRANT SELECT ON types      TO PUBLIC;
GRANT SELECT ON locations  TO PUBLIC;
GRANT SELECT ON status     TO PUBLIC;
GRANT SELECT ON sizes      TO PUBLIC;
GRANT SELECT ON region     TO PUBLIC;
GRANT SELECT ON vendor     TO PUBLIC;
GRANT SELECT ON collection TO PUBLIC;
GRANT SELECT ON drunk      TO PUBLIC;
GRANT SELECT ON settings   TO PUBLIC;

-- The web server records bottles being removed (remove.cgi)
GRANT INSERT, UPDATE ON drunk TO apache;
