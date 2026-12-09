"""Audits recipe containers before they move to kind rows and exact-container rows (worklist MNU-17).

Reads a server's recipe data exported as TSV (recipes, entries, items, objects; exportQueries names the columns), the reviewed list
of container rulings (content/recipeContainerRulings.tsv) and, when given, the local EQ Traders database. Writes
recipeContainerAudit.md and one TSV per list into the output folder.

The rule under audit: a container row that is a kind number, or a general container item, means the kind; a recipe that names
only exact containers (quest containers, and the special containers of the reviewed list) stays tied to them. The audit lists what
that rule cannot settle or would get wrong: containers named alone that the list does not cover, kind rows EQ Traders does not
support, rows that name nothing, recipes of one component set that the same container would answer, and what the rule opens
without a second source.

Usage: python recipeContainerAudit.py <export folder> <output folder> [eqtraders.sqlite]
"""
import collections
import pathlib
import re
import sqlite3
import sys

exportQueries = {
  "recipes": "SELECT id, name, tradeskill, skillneeded, trivial, nofail, replace_container, must_learn, learned_by_item_id, quest, "
             "enabled, min_expansion, max_expansion, content_flags, content_flags_disabled FROM tradeskill_recipe",
  "entries": "SELECT id, recipe_id, item_id, successcount, failcount, componentcount, salvagecount, iscontainer FROM tradeskill_recipe_entries",
  "items": "SELECT id, Name, bagtype, bagslots, bagsize, itemclass, itemtype, nodrop, norent, lore, stacksize FROM items "
           "WHERE bagslots > 0 OR id IN (SELECT item_id FROM tradeskill_recipe_entries)",
  "objects": "SELECT o.id, o.zoneid, z.short_name, o.version, o.type, o.objectname, o.itemid, o.min_expansion, o.max_expansion "
             "FROM object o LEFT JOIN zone z ON z.zoneidnumber = o.zoneid AND z.version = 0",
}
tradeskillKinds = set(range(9, 51)) | {52, 54}
questKinds = {13, 30}
worldSlots = 10
highestKindNumber = 199
worldStationKinds = {"forge": 17, "loom": 16, "kiln": 22, "oven": 15, "brew barrel": 19, "pottery wheel": 21}
# EQ Traders' names for the city forges, by EQEmu's kind numbers; its Antonican Forge is Freeport's and Qeynos's.
cityForgeKinds = {"koada'dal forge": (31,), "teir'dal forge": (32,), "ogre forge": (33,), "stormguard forge": (34,),
                  "clockwork forge (formerly ak'anon forge)": (35,), "northman forge": (36,), "iksar forge": (38,),
                  "antonican forge": (39, 40), "troll forge": (47,), "feir'dal forge": (48,), "vale forge": (49,), "erud forge": (50,),
                  "guktan forge": (52,)}
rulingsFile = pathlib.Path(__file__).resolve().parent.parent / "content" / "recipeContainerRulings.tsv"


def tsvRows(path):
  with open(path, encoding="utf-8", newline="") as handle:
    for line in handle:
      yield line.rstrip("\r\n").split("\t")


def normalized(name):
  name = " ".join(name.lower().replace("`", "'").split())
  return re.sub(r" \((placeable|portable|obsolete)\)$", "", name)


class Data:
  def __init__(self, folder):
    self.itemNames = {}
    self.containers = {}
    for row in tsvRows(folder / "items.tsv"):
      self.itemNames[int(row[0])] = row[1]
      if int(row[3]) > 0:
        self.containers[int(row[0])] = (row[1], int(row[2]), int(row[3]))
    self.recipes = {}
    for row in tsvRows(folder / "recipes.tsv"):
      self.recipes[int(row[0])] = {"name": row[1], "tradeskill": int(row[2]), "trivial": int(row[4]), "enabled": row[10] == "1"}
    self.containerRows = collections.defaultdict(list)
    self.components = collections.defaultdict(list)
    self.products = collections.defaultdict(list)
    for row in tsvRows(folder / "entries.tsv"):
      recipe, item, success, component, isContainer = int(row[1]), int(row[2]), int(row[3]), int(row[5]), row[7] == "1"
      if recipe not in self.recipes:
        raise ValueError(f"entry {row[0]} belongs to recipe {recipe}, which does not exist")
      if isContainer:
        self.containerRows[recipe].append(item)
      else:
        if component:
          self.components[recipe].append((item, component))
        if success:
          self.products[recipe].append((item, success))
    self.worldKinds = collections.Counter(int(row[4]) for row in tsvRows(folder / "objects.tsv"))
    self.kindByName = {}
    for item, (name, kind, _) in self.containers.items():
      self.kindByName.setdefault(normalized(name), kind)
    for name, kind in worldStationKinds.items():
      self.kindByName[name] = kind
      self.kindByName["tanaan " + name] = kind
    self.exact = set()
    self.unsettled = set()
    for number, row in enumerate(tsvRows(rulingsFile)):
      if number == 0:
        continue
      item, name, ruling = int(row[0]), row[1], row[2]
      if item not in self.containers or self.containers[item][0] != name:
        raise ValueError(f"{rulingsFile.name}: item {item} is not the container '{name}' on this server")
      if ruling not in ("exact", "unsettled"):
        raise ValueError(f"{rulingsFile.name}: item {item} has the ruling '{ruling}'")
      (self.exact if ruling == "exact" else self.unsettled).add(item)

  def slotsUsed(self, recipe):
    return sum(count for _, count in self.components[recipe])

  def itemName(self, item):
    return self.itemNames.get(item, f"item {item}")

  def isExact(self, item):
    kind = self.containers[item][1]
    return item in self.exact or kind in questKinds or kind not in tradeskillKinds

  def target(self, recipe):
    """The kinds and exact containers a recipe's rows mean under the rule, and the rows that name nothing."""
    kinds, exact, nothing = set(), set(), []
    for row in self.containerRows[recipe]:
      if row in self.containers:
        if self.isExact(row):
          exact.add(row)
        else:
          kinds.add(self.containers[row][1])
      elif row <= highestKindNumber:
        kinds.add(row)
      else:
        nothing.append(row)
    return kinds, {item for item in exact if self.containers[item][1] not in kinds}, nothing

  def describe(self, recipe):
    row = self.recipes[recipe]
    containers = ", ".join(self.containers[c][0] if c in self.containers else f"kind {c}" for c in self.containerRows[recipe])
    return [recipe, row["name"], row["tradeskill"], row["trivial"], self.slotsUsed(recipe), containers]


recipeHeader = ["recipe", "name", "tradeskill", "trivial", "componentSlots", "containers"]


class EQTraders:
  def __init__(self, path, data):
    self.data = data
    database = sqlite3.connect(path)
    containers = collections.defaultdict(list)
    for recipe, name in database.execute("SELECT recipe, name FROM recipeContainers ORDER BY recipe, position"):
      containers[recipe].append(normalized(name))
    components = collections.defaultdict(list)
    for recipe, name, count in database.execute("SELECT recipe, name, count FROM recipeComponents"):
      components[recipe].append((normalized(name), count))
    self.lists = collections.defaultdict(list)
    for recipe, product in database.execute("SELECT recipe, product FROM recipeList"):
      self.lists[(normalized(product), tuple(sorted(components[recipe])))].append(containers[recipe])

  def containersFor(self, recipe):
    """Every container name EQ Traders gives for the recipe of this product and these components; None when it has none."""
    data = self.data
    components = tuple(sorted((normalized(data.itemName(item)), count) for item, count in data.components[recipe]))
    found = []
    for item, _ in data.products[recipe]:
      found += self.lists.get((normalized(data.itemName(item)), components), [])
    return set().union(*map(set, found)) if found else None

  def verdict(self, recipe):
    """Whether EQ Traders names the same containers as the server (or fewer), or more."""
    names = self.containersFor(recipe)
    if names is None:
      return "not in EQ Traders"
    here = {normalized(self.data.containers[row][0]) for row in self.data.containerRows[recipe] if row in self.data.containers}
    return "same or fewer" if names <= here else "more"


def writeTSV(path, header, rows):
  with open(path, "w", encoding="utf-8", newline="\n") as handle:
    handle.write("\t".join(header) + "\n")
    for row in rows:
      handle.write("\t".join(str(value) for value in row) + "\n")
  return len(rows)


def audit(exportFolder, outputFolder, eqTradersPath):
  data = Data(exportFolder)
  eqTraders = EQTraders(eqTradersPath, data) if eqTradersPath else None
  outputFolder.mkdir(parents=True, exist_ok=True)
  enabled = [recipe for recipe, row in data.recipes.items() if row["enabled"]]
  targets = {recipe: data.target(recipe) for recipe in enabled}
  report = ["# Recipe container audit", "",
            f"{len(data.recipes)} recipes, {len(enabled)} enabled; {sum(len(rows) for rows in data.containerRows.values())} container rows; "
            f"{len(data.exact)} containers ruled exact, {len(data.unsettled)} unsettled.", ""]

  shapes = collections.Counter()
  kindSets = collections.Counter()
  for recipe in enabled:
    kinds, exact, nothing = targets[recipe]
    if not kinds and not exact:
      shapes["nothing"] += 1
    elif kinds and exact:
      shapes["kinds and exact containers"] += 1
    elif exact:
      shapes["one exact container" if len(exact) == 1 else "several exact containers"] += 1
    else:
      shapes["one kind" if len(kinds) == 1 else "several kinds"] += 1
      if len(kinds) > 1:
        kindSets[tuple(sorted(kinds))] += 1
  report += ["## What each enabled recipe becomes", ""] + [f"- {shape}: {count}" for shape, count in shapes.most_common()] + [""]

  # Containers of a tradeskill kind that some recipe names alone, or only beside exact containers, and no one has ruled on.
  undecided = collections.defaultdict(list)
  for recipe in enabled:
    rows = data.containerRows[recipe]
    general = [row for row in rows if row in data.containers and not data.isExact(row)]
    if len(general) == 1 and all(row in data.containers for row in rows):
      undecided[general[0]].append(recipe)
  undecidedRows = []
  for item, recipes in sorted(undecided.items(), key=lambda entry: (data.containers[entry[0]][1], -len(entry[1]))):
    name, kind, slots = data.containers[item]
    verdicts = collections.Counter(eqTraders.verdict(recipe) for recipe in recipes) if eqTraders else {}
    need = collections.Counter(data.slotsUsed(recipe) for recipe in recipes)
    fitsOnlyHere = sum(1 for recipe in recipes if all(other == item or data.containers[other][1] != kind or data.containers[other][2] < data.slotsUsed(recipe)
                                                     for other in data.containers if not data.isExact(other) and other in familyOf(data, kind)))
    undecidedRows.append([item, name, kind, slots, len(recipes), verdicts.get("same or fewer", 0), verdicts.get("more", 0),
                          verdicts.get("not in EQ Traders", 0), fitsOnlyHere, " ".join(f"{slots}:{count}" for slots, count in sorted(need.items()))])
  header = ["item", "name", "kind", "slots", "recipesNamingItAlone", "eqTradersSameOrFewer", "eqTradersMore", "notInEQTraders", "tooBigForItsSiblings", "componentSlots:recipes"]
  writeTSV(outputFolder / "namedAlone.tsv", header, undecidedRows)
  report += ["## General containers named alone", "",
             "A recipe naming one of these alone becomes its kind unless the container goes on the exact list (namedAlone.tsv):", "",
             "| item | name | kind | slots | recipes | EQ Traders: same | more | absent | too big for siblings |", "|---|---|---|---|---|---|---|---|---|"]
  report += [f"| {row[0]} | {row[1]} | {row[2]} | {row[3]} | {row[4]} | {row[5]} | {row[6]} | {row[7]} | {row[8]} |" for row in undecidedRows] + [""]

  # Kind rows EQ Traders does not support: the recipe names several kinds, EQ Traders names containers of fewer.
  unsupported = collections.Counter()
  unsupportedRows = []
  for recipe in enabled:
    kinds, exact, nothing = targets[recipe]
    if len(kinds) < 2 or eqTraders is None:
      continue
    names = eqTraders.containersFor(recipe)
    if names is None:
      unsupported[(tuple(sorted(kinds)), "not in EQ Traders")] += 1
      continue
    theirKinds = {data.kindByName[name] for name in names if name in data.kindByName}
    theirKinds |= {kind for name in names for kind in cityForgeKinds.get(name, ())}
    extra = sorted(kinds - theirKinds)
    unsupported[(tuple(sorted(kinds)), " ".join(str(kind) for kind in extra) if extra and theirKinds else "supported")] += 1
    if extra and theirKinds:
      unsupportedRows.append(data.describe(recipe) + [" ".join(str(kind) for kind in extra), ", ".join(sorted(names))])
  writeTSV(outputFolder / "kindsEQTradersLacks.tsv", recipeHeader + ["kindsEQTradersLacks", "eqTraders"], unsupportedRows)
  report += ["## Recipes of several kinds", "", "| kinds | recipes | of them: EQ Traders lacks kind | supported | not in EQ Traders |", "|---|---|---|---|---|"]
  for kinds, count in kindSets.most_common():
    lacking = {key[1]: value for key, value in unsupported.items() if key[0] == kinds}
    lacks = ", ".join(f"{kind} in {value}" for kind, value in lacking.items() if kind not in ("supported", "not in EQ Traders")) or "0"
    report.append(f"| {' '.join(str(kind) for kind in kinds)} | {count} | {lacks} | {lacking.get('supported', 0)} | {lacking.get('not in EQ Traders', 0)} |")
  report += ["", "(kindsEQTradersLacks.tsv lists the recipes.)", ""]

  kindHasStation = lambda kind: data.worldKinds.get(kind, 0) > 0 or any(k == kind for _, k, _ in data.containers.values())
  nothingRows = [data.describe(recipe) + [row, data.itemName(row)] for recipe in enabled for row in targets[recipe][2]]
  noStation = [data.describe(recipe) + [row] for recipe in enabled for row in data.containerRows[recipe]
               if row not in data.containers and row <= highestKindNumber and not kindHasStation(row)]
  selfMade = [data.describe(recipe) + [data.itemName(item)] for recipe in enabled for item, _ in data.products[recipe] if item in data.containerRows[recipe]]
  tooBig, sizeSettles = [], []
  for recipe in enabled:
    used = data.slotsUsed(recipe)
    slots = [data.containers[row][2] if row in data.containers else worldSlots for row in data.containerRows[recipe]]
    if used > max(slots):
      tooBig.append(data.describe(recipe))
    elif used > min(slots):
      sizeSettles.append(data.describe(recipe))
  report += ["## Rows that are wrong today", "",
             f"- container rows that name neither a container nor a kind: {writeTSV(outputFolder / 'rowsNamingNothing.tsv', recipeHeader + ['row', 'rowName'], nothingRows)} (rowsNamingNothing.tsv)",
             f"- kind rows whose kind has no station and no container item on this server: {writeTSV(outputFolder / 'kindsWithoutStation.tsv', recipeHeader + ['kind'], noStation)} (kindsWithoutStation.tsv)",
             f"- recipes that name their own product as a container: {writeTSV(outputFolder / 'ownProductAsContainer.tsv', recipeHeader + ['product'], selfMade)} (ownProductAsContainer.tsv)",
             f"- recipes with more components than any container they name holds: {writeTSV(outputFolder / 'tooBig.tsv', recipeHeader, tooBig)} (tooBig.tsv)",
             f"- recipes that name a container too small for them beside one that fits, which the size rule settles: {writeTSV(outputFolder / 'sizeSettles.tsv', recipeHeader, sizeSettles)} (sizeSettles.tsv)",
             f"- disabled recipes with no container row: {sum(1 for recipe, row in data.recipes.items() if not row['enabled'] and not data.containerRows.get(recipe))}", ""]

  # Recipes of one component set and different products: which of them one container would bring up together.
  groups = collections.defaultdict(list)
  for recipe in enabled:
    groups[tuple(sorted(data.components[recipe]))].append(recipe)
  usedItems = {row for recipe in enabled for row in data.containerRows[recipe] if row in data.containers}
  candidates = [(item, data.containers[item][1], data.containers[item][2]) for item in usedItems] + [(None, kind, worldSlots) for kind in data.worldKinds]
  differing = lambda found: len({tuple(sorted(data.products[recipe])) for recipe in found}) > 1
  ambiguous = {}
  for key, members in groups.items():
    if len(members) < 2 or not differing(members):
      continue
    used = sum(count for _, count in key)
    for item, kind, slots in candidates:
      today = [recipe for recipe in members if kind in data.containerRows[recipe] or item in data.containerRows[recipe]]
      byExact = [recipe for recipe in members if item is not None and item in targets[recipe][1]]
      after = byExact or [recipe for recipe in members if kind in targets[recipe][0] and used <= slots]
      if len(after) > 1 and differing(after):
        entry = ambiguous.setdefault(tuple(sorted(after)), {"today": False, "containers": []})
        entry["today"] = entry["today"] or (len(today) > 1 and differing(today))
        entry["containers"].append(data.containers[item][0] if item is not None else f"station of kind {kind}")
  ambiguousRows = [["already today" if entry["today"] else "only after the change",
                    "; ".join(f"{recipe} {data.recipes[recipe]['name']} -> {', '.join(data.itemName(item) for item, _ in data.products[recipe])}" for recipe in recipes),
                    ", ".join(f"{count}x {data.itemName(item)}" for item, count in data.components[recipes[0]]),
                    "; ".join(data.describe(recipe)[5] for recipe in recipes), ", ".join(sorted(set(entry["containers"]))[:6])]
                   for recipes, entry in sorted(ambiguous.items(), key=lambda pair: (pair[1]["today"], pair[0]))]
  writeTSV(outputFolder / "sameComponents.tsv", ["when", "recipes", "components", "containersToday", "containersThatBringUpAll"], ambiguousRows)
  byWhen = collections.Counter(row[0] for row in ambiguousRows)
  report += ["## One component set, different products, one container", "",
             f"Sets of recipes that share their components, make different things and would all come up in one container: {byWhen['already today']} already today, "
             f"{byWhen['only after the change']} only after the change (sameComponents.tsv).", ""]

  if eqTraders is not None:
    opened = collections.Counter()
    openedRows = []
    for recipe in enabled:
      kinds, exact, nothing = targets[recipe]
      rows = data.containerRows[recipe]
      if exact or len(kinds) != 1 or any(row not in data.containers for row in rows):
        continue
      verdict = eqTraders.verdict(recipe)
      if verdict == "more":
        continue
      kind = next(iter(kinds))
      used = data.slotsUsed(recipe)
      left = [other for other in familyOf(data, kind) if other not in rows and data.containers[other][2] >= used]
      if left:
        opened[(", ".join(sorted(data.containers[row][0] for row in rows)), verdict)] += 1
        openedRows.append(data.describe(recipe) + [verdict])
    writeTSV(outputFolder / "openedWithoutSecondSource.tsv", recipeHeader + ["eqTraders"], openedRows)
    report += ["## Opened to the whole kind without a second source", "",
               f"{len(openedRows)} recipes name only some of their kind's general containers although others would hold them, and EQ Traders names no more or has no such recipe (openedWithoutSecondSource.tsv):", "",
               "| containers named | EQ Traders | recipes |", "|---|---|---|"]
    report += [f"| {names} | {verdict} | {count} |" for (names, verdict), count in opened.most_common(30)] + [""]

  (outputFolder / "recipeContainerAudit.md").write_text("\n".join(report), encoding="utf-8", newline="\n")
  print("\n".join(report))


familyCache = {}


def familyOf(data, kind):
  """The general containers of a kind that enabled recipes name."""
  if kind not in familyCache:
    named = {row for recipe, rows in data.containerRows.items() if data.recipes[recipe]["enabled"] for row in rows if row in data.containers}
    familyCache[kind] = [item for item in named if data.containers[item][1] == kind and not data.isExact(item)]
  return familyCache[kind]


if __name__ == "__main__":
  if len(sys.argv) not in (3, 4):
    sys.exit(__doc__)
  audit(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3] if len(sys.argv) == 4 else None)
