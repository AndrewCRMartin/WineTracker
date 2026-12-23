SELECT
   c.collectionid AS id,
   w.name AS wine,
   r.name AS region,
   p.name AS producer,
   c.vintage,
   c.bracket,
   (c.bottles - COALESCE((SELECT SUM(d.bottles) FROM drunk d
                          WHERE d.collectionid = c.collectionid), 0)) AS bottles,
   x.name AS size,
   c.price,
   c.cprice AS current_price,
   c.updated,
   c.drink,
   c.notes,
   c.scores,
   t.name as type,
   l.name as location,
   s.name as status,
   v.name as vendor,
   CASE WHEN (c.bottles - COALESCE((SELECT SUM(d.bottles) FROM drunk d
                        WHERE d.collectionid = c.collectionid), 0)) <= 0
        THEN 1 ELSE 0 END AS drunk
FROM
   collection c,
   winenames w,
   producers p,
   types t,
   locations l,
   status s,
   region r,
   vendor v,
   sizes  x
WHERE
   c.winenameid = w.winenameid AND
   c.prodid     = p.prodid AND
   c.regionid   = r.regionid AND
   c.sizeid     = x.sizeid AND
   c.typeid     = t.typeid AND 
   c.locid      = l.locid AND
   c.statusid   = s.statusid AND
   c.vendorid   = v.vendorid 
ORDER BY
   r.name, t.name, c.bracket, w.name, p.name, c.vintage
   
