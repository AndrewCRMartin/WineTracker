SELECT
   c.collectionid AS id,
   w.name AS wine,
   c.vintage,
   c.price,
   p.name AS producer,   
   r.name AS region,
   t.name as type,
   s.name as status
FROM
   collection c,
   winenames w,
   producers p,
   types t,
   status s,
   region r
WHERE
   c.winenameid = w.winenameid AND
   c.prodid     = p.prodid AND
   c.regionid   = r.regionid AND
   c.typeid     = t.typeid AND 
   c.statusid   = s.statusid AND
   c.price     >= ? AND
   c.price     <= ? AND
   c.vintage   >= ? AND
   c.vintage   <= ?
ORDER BY
   c.price, w.name, c.vintage, p.name, r.name, t.name
