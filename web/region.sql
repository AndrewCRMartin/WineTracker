SELECT
   c.collectionid AS id,
   w.name AS wine,
   c.vintage,
   p.name AS producer,   
   (c.bottles - COALESCE((SELECT SUM(d.bottles) FROM drunk d
                          WHERE d.collectionid = c.collectionid), 0)) AS bottles,
   c.price,
   c.drink,
   t.name as type
FROM
   collection c,
   winenames w,
   producers p,
   types t,
   region r
WHERE
   c.winenameid = w.winenameid AND
   c.prodid     = p.prodid AND
   c.regionid   = r.regionid AND
   c.typeid     = t.typeid AND
   (c.bottles - COALESCE((SELECT SUM(d.bottles) FROM drunk d
                          WHERE d.collectionid = c.collectionid), 0)) > 0 AND
   r.name       = ?
ORDER BY
   t.name, w.name, p.name, c.vintage, c.bracket
   
