-- Exports content/peridotExports/trophyItems.tsv: Peridot's placeable items that name a trophy benefit.
SELECT id, Name, trophy_benefit_id, placeable FROM items WHERE trophy_benefit_id >= 0 AND placeable <> 0 ORDER BY id;
