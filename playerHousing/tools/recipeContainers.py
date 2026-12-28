"""Turns recipe container rows into kind rows and exact-container rows (MNU-17).

A recipe's containers move out of tradeskill_recipe_entries into two tables: tradeskill_recipe_container_kinds (the recipe may be
made in any container of that kind) and tradeskill_recipe_exact_containers (the recipe may be made in that container item). The
rule: a row that is a kind number, or a general container item, becomes the kind; a quest container, a container ruled exact, and
an item that is no container stay exact; a container ruled unsettled is general beside another general container and exact
otherwise, so a recipe that names only unsettled containers keeps exactly what it has today (content/recipeContainerRulings.tsv).

This module is the rule twice: as SQL for the migration (sql/recipeContainers.sql, written by `sql`) and as Python over a
server's exported tables (`prove`), which shows what every container offers before and after and what the SQL must produce.

Usage:
  python recipeContainers.py sql
  python recipeContainers.py prove <export folder> [<kinds.tsv> <exact.tsv> exported from the migrated server]
"""
import collections
import pathlib
import sys

import recipeContainerAudit as audit

folder = pathlib.Path(__file__).resolve().parent.parent
kindsFile = folder / "content" / "recipeContainerKinds.tsv"
sqlFile = folder / "sql" / "recipeContainers.sql"
questKinds = (13, 30)
# Rows that name nothing real and cannot be carried over: (recipe, row value, what it was).
droppedRows = [(6883, 171, "a kind no station or container has, on Carved Sedgewood Compound Bow (hemp)")]


def containerKinds():
  rows = list(audit.tsvRows(kindsFile))[1:]
  return {int(kind): name for kind, name in rows}


def convert(data):
  """Every recipe's kinds and exact containers under the rule, from its container rows."""
  kinds = containerKinds()
  kindRows, exactRows = {}, {}
  for recipe, rows in data.containerRows.items():
    classified = []
    for value in rows:
      if (recipe, value) in {(r, v) for r, v, _ in droppedRows}:
        continue
      if value not in data.itemNames:
        classified.append(("kind", value, value))
        continue
      if value not in data.containers:
        classified.append(("exact", value, 0))
        continue
      kind = data.containers[value][1]
      if value in data.exact or kind in questKinds or kind not in kinds:
        classified.append(("exact", value, kind))
      elif value in data.unsettled:
        classified.append(("unsettled", value, kind))
      else:
        classified.append(("general", value, kind))
    hasGeneral = any(rowClass in ("kind", "general") for rowClass, _, _ in classified)
    recipeKinds = {kind for rowClass, _, kind in classified if rowClass in ("kind", "general") or (rowClass == "unsettled" and hasGeneral)}
    unknown = recipeKinds - set(kinds)
    if unknown:
      raise ValueError(f"recipe {recipe} names kind {sorted(unknown)}, which {kindsFile.name} does not hold")
    kindRows[recipe] = recipeKinds
    exactRows[recipe] = {value for rowClass, value, kind in classified
                         if (rowClass == "exact" or (rowClass == "unsettled" and not hasGeneral)) and kind not in recipeKinds}
  return kindRows, exactRows


def sqlText(data=None):
  kinds = containerKinds()
  rulings = [row for number, row in enumerate(audit.tsvRows(audit.rulingsFile)) if number]
  quote = lambda text: "'" + text.replace("'", "''") + "'"
  kindValues = ",\n".join(f"  ({kind}, {quote(name)})" for kind, name in sorted(kinds.items()))
  rulingValues = ",\n".join(f"  ({row[0]}, {quote(row[2])})" for row in rulings)
  drops = "\n".join(f"-- {why}\nDELETE FROM `tradeskill_recipe_entries` WHERE `iscontainer` = 1 AND `recipe_id` = {recipe} AND `item_id` = {value};"
                    for recipe, value, why in droppedRows)
  return f"""-- A recipe's containers, out of tradeskill_recipe_entries: the kinds it may be made in, and the exact containers it is tied to.
-- Written by tools/recipeContainers.py from content/recipeContainerKinds.tsv and content/recipeContainerRulings.tsv; every
-- statement can run again while tradeskill_recipe_entries still has its iscontainer column, which the last one drops.
CREATE TABLE IF NOT EXISTS `tradeskill_container_kinds` (
  `id` TINYINT(3) UNSIGNED NOT NULL,
  `name` VARCHAR(64) NOT NULL,
  PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
INSERT INTO `tradeskill_container_kinds` (`id`, `name`) VALUES
{kindValues}
ON DUPLICATE KEY UPDATE `name` = VALUES(`name`);
CREATE TABLE IF NOT EXISTS `tradeskill_recipe_container_kinds` (
  `recipe_id` INT(11) NOT NULL,
  `container_kind` TINYINT(3) UNSIGNED NOT NULL,
  PRIMARY KEY (`recipe_id`, `container_kind`),
  KEY `container_kind` (`container_kind`, `recipe_id`),
  CONSTRAINT `tradeskill_recipe_container_kinds_recipe` FOREIGN KEY (`recipe_id`) REFERENCES `tradeskill_recipe` (`id`) ON DELETE CASCADE,
  CONSTRAINT `tradeskill_recipe_container_kinds_kind` FOREIGN KEY (`container_kind`) REFERENCES `tradeskill_container_kinds` (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
CREATE TABLE IF NOT EXISTS `tradeskill_recipe_exact_containers` (
  `recipe_id` INT(11) NOT NULL,
  `item_id` INT(11) NOT NULL,
  PRIMARY KEY (`recipe_id`, `item_id`),
  KEY `item_id` (`item_id`, `recipe_id`),
  CONSTRAINT `tradeskill_recipe_exact_containers_recipe` FOREIGN KEY (`recipe_id`) REFERENCES `tradeskill_recipe` (`id`) ON DELETE CASCADE,
  CONSTRAINT `tradeskill_recipe_exact_containers_item` FOREIGN KEY (`item_id`) REFERENCES `items` (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
DELETE k FROM `tradeskill_recipe_container_kinds` k WHERE EXISTS (SELECT 1 FROM `tradeskill_recipe_entries` WHERE `iscontainer` = 1);
DELETE k FROM `tradeskill_recipe_exact_containers` k WHERE EXISTS (SELECT 1 FROM `tradeskill_recipe_entries` WHERE `iscontainer` = 1);
{drops}
DROP TABLE IF EXISTS `tradeskill_recipe_container_rulings_scratch`;
CREATE TABLE `tradeskill_recipe_container_rulings_scratch` (
  `item_id` INT(11) NOT NULL,
  `ruling` ENUM('exact', 'unsettled') NOT NULL,
  PRIMARY KEY (`item_id`)
) ENGINE=InnoDB;
INSERT INTO `tradeskill_recipe_container_rulings_scratch` (`item_id`, `ruling`) VALUES
{rulingValues};
-- Each container row with what it is: a kind number names no item; an item that is no container, a quest container and a
-- container ruled exact stay exact; a container ruled unsettled waits for its recipe's other rows; the rest are general.
DROP TABLE IF EXISTS `tradeskill_recipe_container_rows_scratch`;
CREATE TABLE `tradeskill_recipe_container_rows_scratch` (
  `recipe_id` INT(11) NOT NULL,
  `row_value` INT(11) NOT NULL,
  `row_class` ENUM('kind', 'general', 'unsettled', 'exact') NOT NULL,
  `container_kind` INT(11) NOT NULL,
  PRIMARY KEY (`recipe_id`, `row_value`),
  KEY `row_class` (`row_class`, `recipe_id`)
) ENGINE=InnoDB;
INSERT INTO `tradeskill_recipe_container_rows_scratch` (`recipe_id`, `row_value`, `row_class`, `container_kind`)
SELECT DISTINCT e.`recipe_id`, e.`item_id`,
  CASE
    WHEN i.`id` IS NULL THEN 'kind'
    WHEN i.`bagslots` = 0 OR r.`ruling` = 'exact' OR i.`bagtype` IN ({", ".join(map(str, questKinds))}) OR k.`id` IS NULL THEN 'exact'
    WHEN r.`ruling` = 'unsettled' THEN 'unsettled'
    ELSE 'general'
  END,
  CASE WHEN i.`id` IS NULL THEN e.`item_id` WHEN i.`bagslots` = 0 THEN 0 ELSE i.`bagtype` END
FROM `tradeskill_recipe_entries` e
LEFT JOIN `items` i ON i.`id` = e.`item_id`
LEFT JOIN `tradeskill_recipe_container_rulings_scratch` r ON r.`item_id` = e.`item_id`
LEFT JOIN `tradeskill_container_kinds` k ON k.`id` = i.`bagtype`
WHERE e.`iscontainer` = 1;
DROP TABLE IF EXISTS `tradeskill_recipe_general_scratch`;
CREATE TABLE `tradeskill_recipe_general_scratch` (
  `recipe_id` INT(11) NOT NULL,
  PRIMARY KEY (`recipe_id`)
) ENGINE=InnoDB;
INSERT INTO `tradeskill_recipe_general_scratch` (`recipe_id`)
SELECT DISTINCT `recipe_id` FROM `tradeskill_recipe_container_rows_scratch` WHERE `row_class` IN ('kind', 'general');
-- A kind number that tradeskill_container_kinds does not hold stops the migration here, at the foreign key.
INSERT INTO `tradeskill_recipe_container_kinds` (`recipe_id`, `container_kind`)
SELECT DISTINCT s.`recipe_id`, s.`container_kind`
FROM `tradeskill_recipe_container_rows_scratch` s
LEFT JOIN `tradeskill_recipe_general_scratch` g ON g.`recipe_id` = s.`recipe_id`
WHERE s.`row_class` IN ('kind', 'general') OR (s.`row_class` = 'unsettled' AND g.`recipe_id` IS NOT NULL);
INSERT INTO `tradeskill_recipe_exact_containers` (`recipe_id`, `item_id`)
SELECT DISTINCT s.`recipe_id`, s.`row_value`
FROM `tradeskill_recipe_container_rows_scratch` s
LEFT JOIN `tradeskill_recipe_general_scratch` g ON g.`recipe_id` = s.`recipe_id`
LEFT JOIN `tradeskill_recipe_container_kinds` c ON c.`recipe_id` = s.`recipe_id` AND c.`container_kind` = s.`container_kind`
WHERE (s.`row_class` = 'exact' OR (s.`row_class` = 'unsettled' AND g.`recipe_id` IS NULL)) AND c.`recipe_id` IS NULL;
DROP TABLE `tradeskill_recipe_general_scratch`;
DROP TABLE `tradeskill_recipe_container_rows_scratch`;
DROP TABLE `tradeskill_recipe_container_rulings_scratch`;
DELETE FROM `tradeskill_recipe_entries` WHERE `iscontainer` = 1;
ALTER TABLE `tradeskill_recipe_entries` DROP COLUMN `iscontainer`;
"""


def offersToday(data, recipe, item, kind):
  rows = data.containerRows[recipe]
  return kind in rows or (item is not None and item in rows)


def prove(exportFolder, migrated):
  data = audit.Data(exportFolder)
  kindRows, exactRows = convert(data)
  print(f"{sum(map(len, kindRows.values()))} kind rows and {sum(map(len, exactRows.values()))} exact rows for {len(data.containerRows)} recipes, "
        f"from {sum(map(len, data.containerRows.values()))} container rows")
  if migrated:
    theirKinds, theirExact = collections.defaultdict(set), collections.defaultdict(set)
    for row in audit.tsvRows(pathlib.Path(migrated[0])):
      theirKinds[int(row[0])].add(int(row[1]))
    for row in audit.tsvRows(pathlib.Path(migrated[1])):
      theirExact[int(row[0])].add(int(row[1]))
    differing = [recipe for recipe in data.containerRows if kindRows[recipe] != theirKinds[recipe] or exactRows[recipe] != theirExact[recipe]]
    extra = [recipe for recipe in set(theirKinds) | set(theirExact) if recipe not in data.containerRows]
    print(f"the migrated server's rows: {len(differing)} recipes differ from the rule, {len(extra)} recipes have rows without having had a container row")
    for recipe in differing[:10]:
      print(f"  {recipe} {data.recipes[recipe]['name']}: rule {sorted(kindRows[recipe])} {sorted(exactRows[recipe])}, server {sorted(theirKinds[recipe])} {sorted(theirExact[recipe])}")
    if differing or extra:
      raise SystemExit("the migration did not produce the rule's rows")
  enabled = [recipe for recipe, row in data.recipes.items() if row["enabled"]]
  kinds = containerKinds()
  containers = [(item, kind, slots) for item, (_, kind, slots) in data.containers.items() if kind in kinds]
  stations = [(None, kind, audit.worldSlots) for kind in data.worldKinds if kind in kinds]
  gained, lost = collections.Counter(), collections.Counter()
  unchanged = 0
  lostExamples = []
  for item, kind, slots in containers + stations:
    name = data.containers[item][0] if item is not None else f"station of kind {kind} ({kinds[kind]})"
    for recipe in enabled:
      if data.slotsUsed(recipe) > slots:
        continue
      before = offersToday(data, recipe, item, kind)
      after = kind in kindRows[recipe] or item in exactRows[recipe]
      if before and not after:
        lost[name] += 1
        lostExamples.append((name, recipe, data.recipes[recipe]["name"]))
      elif after and not before:
        gained[name] += 1
      elif before:
        unchanged += 1
  print(f"container and recipe pairs offered today and after: {unchanged}; offered only after: {sum(gained.values())}; offered only today: {sum(lost.values())}")
  for name, recipe, recipeName in lostExamples[:20]:
    print(f"  no longer in {name}: {recipe} {recipeName}")
  print("containers that gain recipes, most first:")
  for name, count in gained.most_common(60):
    print(f"  {count:6d}  {name}")
  untouched = [recipe for recipe in enabled if not kindRows[recipe] and exactRows[recipe] == set(data.containerRows[recipe])]
  print(f"recipes that keep exactly the containers they name: {len(untouched)}")


if __name__ == "__main__":
  if len(sys.argv) == 2 and sys.argv[1] == "sql":
    sqlFile.write_bytes(sqlText().replace("\n", "\r\n").encode("utf-8"))
    print(f"wrote {sqlFile.name}")
  elif len(sys.argv) in (3, 5) and sys.argv[1] == "prove":
    prove(pathlib.Path(sys.argv[2]), sys.argv[3:])
  else:
    sys.exit(__doc__)
