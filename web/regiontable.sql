SELECT
   w.name AS wine,
   c.vintage,
   p.name AS producer,   
   c.bracket,
   c.bottles,
   x.name AS size,
   c.price,
   c.drink,
   t.name as type
FROM
   collection c,
   winenames w,
   producers p,
   types t,
   region r,
   sizes  x
WHERE
   c.winenameid = w.winenameid AND
   c.prodid     = p.prodid AND
   c.regionid   = r.regionid AND
   c.sizeid     = x.sizeid AND
   c.typeid     = t.typeid AND 
   r.name       = ?
ORDER BY
   t.name, w.name, p.name, c.vintage, c.bracket, 
   
