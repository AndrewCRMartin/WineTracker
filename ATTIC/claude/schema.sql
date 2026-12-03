-- Vine & Cellar: schema + sample data (SQLite; works with small changes on MySQL/PostgreSQL)
-- Create the database with:   sqlite3 wines.db < schema.sql

PRAGMA foreign_keys = ON;

CREATE TABLE regions     (id INTEGER PRIMARY KEY, country TEXT NOT NULL, region TEXT NOT NULL, subregion TEXT);
CREATE TABLE producers   (id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE);
CREATE TABLE wholesalers (id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE);

-- One row per wine (the same wine in different bottle sizes is ONE row here)
CREATE TABLE wines (
  id            INTEGER PRIMARY KEY,
  name          TEXT    NOT NULL,
  label_short   TEXT,                       -- text drawn on the bottle label, e.g. 'HAUT-MARAIS'
  vintage       INTEGER,                    -- NULL for non-vintage
  producer_id   INTEGER NOT NULL REFERENCES producers(id),
  region_id     INTEGER NOT NULL REFERENCES regions(id),
  wine_type     TEXT    NOT NULL CHECK (wine_type IN ('red','white','rose','sparkling','port','sweet')),
  style         TEXT    NOT NULL,           -- 'serious', 'easy-drinking', ...
  bottle_shape  TEXT    NOT NULL DEFAULT 'bordeaux'
                CHECK (bottle_shape IN ('bordeaux','burgundy','hock','sparkling')),
  drink_from    INTEGER,                    -- drinking window, as years
  drink_to      INTEGER,
  nose          TEXT,
  palate        TEXT,
  finish        TEXT,
  serve_with    TEXT,
  date_added    TEXT    NOT NULL DEFAULT (date('now'))   -- ISO date, YYYY-MM-DD
);

-- One row per sellable item: a wine in a particular bottle size.
-- Price, stock, status, shelf location and wholesaler can differ per size.
CREATE TABLE skus (
  id                   INTEGER PRIMARY KEY,
  wine_id              INTEGER NOT NULL REFERENCES wines(id) ON DELETE CASCADE,
  bottle_size_ml       INTEGER NOT NULL,
  price_pence          INTEGER NOT NULL,    -- store money as whole pence, never floats
  discount_price_pence INTEGER,             -- NULL = no discount
  stock                INTEGER NOT NULL DEFAULT 0,
  status               TEXT    NOT NULL CHECK (status IN ('retail','in_bond','arriving')),
  shop_location        TEXT,                -- e.g. 'Aisle 3, Bay 2'
  location_note        TEXT,                -- e.g. 'Bordeaux reds, shelf 4'
  wholesaler_id        INTEGER REFERENCES wholesalers(id),
  UNIQUE (wine_id, bottle_size_ml)
);

CREATE TABLE critic_scores (
  id        INTEGER PRIMARY KEY,
  wine_id   INTEGER NOT NULL REFERENCES wines(id) ON DELETE CASCADE,
  critic    TEXT    NOT NULL,
  score     REAL    NOT NULL,
  score_max INTEGER NOT NULL DEFAULT 100,   -- 100 or 20
  tasted_on TEXT                            -- 'YYYY-MM'
);

CREATE INDEX idx_wines_region  ON wines(region_id);
CREATE INDEX idx_skus_wine     ON skus(wine_id);
CREATE INDEX idx_skus_filters  ON skus(status, bottle_size_ml);
CREATE INDEX idx_scores_wine   ON critic_scores(wine_id);

-- ---------------------------------------------------------------- sample data
INSERT INTO regions (id,country,region,subregion) VALUES
 (1,'France','Bordeaux','Margaux'),
 (2,'France','Burgundy','Meursault'),
 (3,'Italy','Tuscany','Chianti Classico'),
 (4,'Italy','Piedmont','Barolo'),
 (5,'Argentina','Mendoza',NULL);

INSERT INTO producers (id,name) VALUES
 (1,'Domaine Delorme'),(2,'Domaine Verrier'),(3,'Castello Bellavista'),
 (4,'Tenuta Rossa'),(5,'Bodega Altos del Viento');

INSERT INTO wholesalers (id,name) VALUES
 (1,'Harcourt & Lane'),(2,'Marlowe & Finch'),(3,'Castellani Imports'),(4,'Andes Direct');

INSERT INTO wines (id,name,label_short,vintage,producer_id,region_id,wine_type,style,bottle_shape,
                   drink_from,drink_to,nose,palate,finish,serve_with,date_added) VALUES
 (1,'Château Haut-Marais','HAUT-MARAIS',2016,1,1,'red','serious','bordeaux',2026,2038,
  'Blackcurrant, cedar and violets, with a hint of pencil shavings and warm earth.',
  'Full and polished. Dense cassis fruit, fine-grained tannins and a savoury, graphite edge.',
  'Long and structured, with a lingering note of dark chocolate and sweet tobacco.',
  'Roast lamb, aged hard cheeses or a mushroom wellington. Decant for an hour first.','2026-10-14'),
 (2,'Domaine Verrier Meursault','VERRIER',2019,2,2,'white','serious','burgundy',2024,2032,
  'Ripe pear, toasted hazelnut and white blossom, with a touch of struck flint.',
  'Round and textured. Lemon curd and baked apple, lifted by fresh, mouth-watering acidity.',
  'Long and mineral, with a nutty, buttery echo that lingers.',
  'Roast chicken, lobster or creamy sauces. Serve lightly chilled at 10–12°C.','2026-11-02'),
 (3,'Castello Bellavista Chianti Classico','BELLAVISTA',2020,3,3,'red','easy-drinking','bordeaux',2023,2028,
  'Sour cherry, dried herbs and orange peel.','Juicy and bright with supple tannins.',
  'Fresh and savoury.','Pizza, pasta with tomato sauce, grilled sausages.','2026-09-03'),
 (4,'Tenuta Rossa Barolo','ROSSA',2018,4,4,'red','serious','burgundy',2030,2045,
  'Rose petal, tar and red cherry.','Powerful, with firm tannins and savoury depth.',
  'Very long.','Braised beef, truffle dishes, aged cheese.','2026-11-20'),
 (5,'Altos del Viento Malbec','ALTOS',2022,5,5,'red','easy-drinking','bordeaux',2023,2027,
  'Plum, violet and a hint of vanilla.','Soft, ripe and generous.',
  'Smooth and fruity.','Barbecue, burgers, empanadas.','2026-08-11');

INSERT INTO skus (wine_id,bottle_size_ml,price_pence,discount_price_pence,stock,status,shop_location,location_note,wholesaler_id) VALUES
 (1, 375,  3900, NULL,   0,'retail','Aisle 3, Bay 2','Bordeaux reds, shelf 2',1),
 (1, 750,  7200, 6480,   6,'retail','Aisle 3, Bay 2','Bordeaux reds, shelf 4',1),
 (1,1500, 15500, NULL,   2,'retail','Aisle 3, Bay 2','Bordeaux reds, bottom shelf',1),
 (2, 750,  6800, 6120,   3,'retail','Aisle 5, Bay 1','Burgundy whites, chilled cabinet',2),
 (3, 750,  1900, NULL,  24,'retail','Aisle 6, Bay 3','Italian reds, shelf 1',3),
 (4, 750,  5400, NULL,  12,'in_bond','Bonded store','Ask staff to arrange collection',3),
 (5, 750,  1200, 1080,  40,'retail','Aisle 7, Bay 1','South American reds, shelf 3',4),
 (5,3000,  7500, NULL,   0,'arriving',NULL,NULL,4);

INSERT INTO critic_scores (wine_id,critic,score,score_max,tasted_on) VALUES
 (1,'Wine Quarterly',95,100,'2024-03'),
 (1,'Vinous Journal',93,100,'2023-06'),
 (1,'The Harvest Guide',18,20,'2025-01'),
 (2,'Wine Quarterly',94,100,'2024-05'),
 (2,'Vinous Journal',92,100,'2023-09'),
 (2,'The Harvest Guide',17.5,20,'2025-02');
