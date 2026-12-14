"""Writes sql/recipeComponentFixes.sql from the Live-confirmed rows of content/recipeComponentFixes.tsv (worklist MNU-27).

A row is a candidate until its liveConfirmed column records the Live read that shows the recipe's components (Live is the
oracle, and a recipe Live changed in a patch keeps its old version beside the new one); candidates, whatever their source
(candidateFrom), are never written. With no confirmed row the file is removed.

Each row gives a recipe its components (item:count or item:count:salvage, separated by ;), and its name and trivial where
those columns are set. The SQL checks the recipe still makes the row's product; a listed item already in the recipe keeps its
row as it is but for its component count; a new item gets a row with its count and its salvage (the count unless given, as on
most rows; given where the item it replaces salvaged otherwise); every other row loses its component and salvage counts and
keeps its success and fail returns (EQ Traders keeps a failed Othmir Short Beer's returned Cask, for one); rows left with no
count go. A row whose components read 'disabled' is a duplicate of a recipe Live shows once: the SQL checks it still makes
its product and disables it. A second load gives the same rows.

Usage: python recipeComponentFixes.py
"""
import pathlib

folder = pathlib.Path(__file__).resolve().parent.parent
fixesFile = folder / "content" / "recipeComponentFixes.tsv"
sqlFile = folder / "sql" / "recipeComponentFixes.sql"


def fixes():
  lines = fixesFile.read_text(encoding="utf-8").splitlines()
  for line in lines[1:]:
    recipe, product, name, trivial, components, candidateFrom, liveConfirmed = line.split("\t")
    if not liveConfirmed:
      continue
    basis = f"{liveConfirmed} (candidate from {candidateFrom})"
    if components == "disabled":
      yield int(recipe), int(product), name, trivial, None, basis
      continue
    parsed = []
    for part in components.split(";"):
      fields = [int(value) for value in part.split(":")]
      if len(fields) not in (2, 3):
        raise ValueError(f"recipe {recipe}: '{part}' is not item:count or item:count:salvage")
      parsed.append((fields[0], fields[1], fields[2] if len(fields) == 3 else fields[1]))
    if len({item for item, _, _ in parsed}) != len(parsed):
      raise ValueError(f"recipe {recipe} lists an item twice")
    yield int(recipe), int(product), name, trivial, parsed, basis


def quote(text):
  return "'" + text.replace("'", "''") + "'"


def recipeBlock(recipe, product, name, trivial, components, basis):
  block = [f"  -- {recipe}: {basis}",
           f"  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = {recipe} AND item_id = {product} AND successcount > 0) THEN",
           f"    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe {recipe} no longer makes item {product}';",
           "  END IF;"]
  if components is None:
    return block + [f"  UPDATE tradeskill_recipe SET enabled = 0 WHERE id = {recipe};"]
  listed = ", ".join(str(item) for item, _, _ in components)
  block += [f"  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = {recipe} AND item_id NOT IN ({listed});"]
  for item, count, salvage in components:
    block += [f"  UPDATE tradeskill_recipe_entries SET componentcount = {count} WHERE recipe_id = {recipe} AND item_id = {item};",
              f"  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)",
              f"    SELECT {recipe}, {item}, 0, 0, {count}, {salvage} FROM DUAL",
              f"    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = {recipe} AND item_id = {item});"]
  block.append(f"  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = {recipe} AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;")
  if name:
    block.append(f"  UPDATE tradeskill_recipe SET name = {quote(name)} WHERE id = {recipe};")
  if trivial:
    block.append(f"  UPDATE tradeskill_recipe SET trivial = {int(trivial)} WHERE id = {recipe};")
  return block


def sqlText():
  rows = list(fixes())
  items = sorted({item for row in rows for item, _, _ in row[4] or []} | {row[1] for row in rows})
  lines = ["-- Recipes that shared their components with recipes making other things, given the components Live shows for their",
           "-- own product (MNU-27). Written by tools/recipeComponentFixes.py from the Live-confirmed rows of",
           "-- content/recipeComponentFixes.tsv; a second load gives the same rows.",
           "DELIMITER //",
           "BEGIN NOT ATOMIC",
           "  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;",
           "  START TRANSACTION;",
           f"  IF (SELECT COUNT(*) FROM items WHERE id IN ({', '.join(map(str, items))})) <> {len(items)} THEN",
           "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'an item the recipe fixes name is missing';",
           "  END IF;"]
  for row in rows:
    lines += recipeBlock(*row)
  lines += ["  COMMIT;", "END //", "DELIMITER ;", ""]
  return "\n".join(lines)


if __name__ == "__main__":
  if not list(fixes()):
    sqlFile.unlink(missing_ok=True)
    print(f"no Live-confirmed fixes; {sqlFile.name} removed")
  else:
    sqlFile.write_bytes(sqlText().encode("ascii"))
    print(f"wrote {sqlFile.name}")
