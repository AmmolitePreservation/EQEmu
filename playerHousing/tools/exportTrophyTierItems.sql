-- Exports content/peridotExports/trophyTierItems.tsv: the hidden trophy tier items Peridot's table holds.
SELECT id, Name FROM items WHERE Name LIKE 'Trophy%' AND placeable = 0 ORDER BY id;
