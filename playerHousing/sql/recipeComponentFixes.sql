-- Recipes that shared their components with recipes making other things, given the components Live shows for their
-- own product (MNU-27). Written by tools/recipeComponentFixes.py from the Live-confirmed rows of
-- content/recipeComponentFixes.tsv; a second load gives the same rows.
DELIMITER //
BEGIN NOT ATOMIC
  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;
  START TRANSACTION;
  IF (SELECT COUNT(*) FROM items WHERE id IN (10426, 10489, 13006, 13433, 13434, 13435, 16502, 16598, 16908, 16920, 16921, 16922, 19158, 19159, 19174, 19184, 21011, 21021, 21023, 21024, 21025, 21032, 21034, 21035, 22040, 22101, 22103, 22116, 22117, 22133, 22340, 23031, 23034, 23035, 23037, 23039, 23040, 23043, 23320, 23348, 58039, 58135, 58161, 58646, 62521, 63286, 63289, 63604)) <> 48 THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'an item the recipe fixes name is missing';
  END IF;
  -- 4668: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Forge: Live recipe 8584, trivial 36, Small Fine Plate Boots 21024, Jar of Lacquer 22101, Green Dye 22103 and Jar of Acid 22133 (the candidate kept Fine Plate Boots 21012) (candidate from EQ Traders: Green Dye, not Dark Green)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4668 AND item_id = 23034 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 4668 no longer makes item 23034';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 4668 AND item_id NOT IN (21024, 22101, 22103, 22133);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4668 AND item_id = 21024;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4668, 21024, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4668 AND item_id = 21024);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4668 AND item_id = 22101;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4668, 22101, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4668 AND item_id = 22101);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4668 AND item_id = 22103;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4668, 22103, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4668 AND item_id = 22103);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4668 AND item_id = 22133;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4668, 22133, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4668 AND item_id = 22133);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 4668 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 4669: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Forge: Live recipe 8581, trivial 36, Small Fine Plate Bracer 21021, Jar of Lacquer 22101, Green Dye 22103 and Jar of Acid 22133 (the candidate kept Fine Plate Bracer 21009) (candidate from EQ Traders: Green Dye, not Dark Green)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4669 AND item_id = 23031 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 4669 no longer makes item 23031';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 4669 AND item_id NOT IN (21021, 22101, 22103, 22133);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4669 AND item_id = 21021;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4669, 21021, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4669 AND item_id = 21021);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4669 AND item_id = 22101;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4669, 22101, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4669 AND item_id = 22101);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4669 AND item_id = 22103;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4669, 22103, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4669 AND item_id = 22103);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4669 AND item_id = 22133;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4669, 22133, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4669 AND item_id = 22133);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 4669 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 4067: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Forge: Live has one Dark Green Fine Plate Breastplate recipe (8593, trivial 36: Fine Plate Breastplate 21004, Jar of Lacquer 22101, Dark Green Dye 22104 and Jar of Acid 22133), which ProjectEQ's recipe 4066 already is; 4067 is disabled, not made a second copy (candidate from EQ Traders: a Fine Plate Breastplate and Dark Green Dye, not the Pale Yellow boots' components)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4067 AND item_id = 23043 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 4067 no longer makes item 23043';
  END IF;
  UPDATE tradeskill_recipe SET enabled = 0 WHERE id = 4067;
  -- 4664: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Forge: Live recipe 8589, trivial 36, Large Fine Plate Gauntlets 21034, Jar of Lacquer 22101, Green Dye 22103 and Jar of Acid 22133 (the candidate kept Fine Plate Gauntlets 21010) (candidate from EQ Traders: Green Dye, not Dark Green)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4664 AND item_id = 23039 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 4664 no longer makes item 23039';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 4664 AND item_id NOT IN (21034, 22101, 22103, 22133);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4664 AND item_id = 21034;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4664, 21034, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4664 AND item_id = 21034);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4664 AND item_id = 22101;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4664, 22101, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4664 AND item_id = 22101);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4664 AND item_id = 22103;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4664, 22103, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4664 AND item_id = 22103);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4664 AND item_id = 22133;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4664, 22133, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4664 AND item_id = 22133);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 4664 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 4665: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Forge: Live recipe 8590, trivial 36, Large Fine Plate Greaves 21035, Jar of Lacquer 22101, Green Dye 22103 and Jar of Acid 22133 (the candidate took Fine Plate Gauntlets 21010 from EQ Traders) (candidate from EQ Traders (three pages): Fine Plate Gauntlets and Green Dye, as Green Large Fine Plate Gauntlets)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4665 AND item_id = 23040 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 4665 no longer makes item 23040';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 4665 AND item_id NOT IN (21035, 22101, 22103, 22133);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4665 AND item_id = 21035;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4665, 21035, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4665 AND item_id = 21035);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4665 AND item_id = 22101;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4665, 22101, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4665 AND item_id = 22101);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4665 AND item_id = 22103;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4665, 22103, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4665 AND item_id = 22103);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4665 AND item_id = 22133;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4665, 22133, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4665 AND item_id = 22133);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 4665 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 4666: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Forge: Live recipe 8585, trivial 36, Large Fine Plate Helm 21025, Jar of Lacquer 22101, Green Dye 22103 and Jar of Acid 22133 (the candidate kept Fine Plate Helm 21001) (candidate from EQ Traders: Green Dye, not Dark Green)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4666 AND item_id = 23035 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 4666 no longer makes item 23035';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 4666 AND item_id NOT IN (21025, 22101, 22103, 22133);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4666 AND item_id = 21025;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4666, 21025, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4666 AND item_id = 21025);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4666 AND item_id = 22101;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4666, 22101, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4666 AND item_id = 22101);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4666 AND item_id = 22103;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4666, 22103, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4666 AND item_id = 22103);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4666 AND item_id = 22133;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4666, 22133, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4666 AND item_id = 22133);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 4666 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 4667: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Forge: Live recipe 8587, trivial 36, Large Fine Plate Vambraces 21032, Jar of Lacquer 22101, Green Dye 22103 and Jar of Acid 22133 (the candidate kept Fine Plate Vambraces 21008) (candidate from EQ Traders: Green Dye, not Dark Green)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4667 AND item_id = 23037 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 4667 no longer makes item 23037';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 4667 AND item_id NOT IN (21032, 22101, 22103, 22133);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4667 AND item_id = 21032;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4667, 21032, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4667 AND item_id = 21032);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4667 AND item_id = 22101;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4667, 22101, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4667 AND item_id = 22101);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4667 AND item_id = 22103;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4667, 22103, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4667 AND item_id = 22103);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4667 AND item_id = 22133;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4667, 22133, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4667 AND item_id = 22133);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 4667 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 4678: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Forge: Live recipe 8870, trivial 36, Fine Plate Greaves 21011, Jar of Lacquer 22101, Grey Dye 22117 and Jar of Acid 22133 (candidate from EQ Traders: Fine Plate Greaves, not Gauntlets)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4678 AND item_id = 23320 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 4678 no longer makes item 23320';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 4678 AND item_id NOT IN (21011, 22101, 22117, 22133);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4678 AND item_id = 21011;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4678, 21011, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4678 AND item_id = 21011);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4678 AND item_id = 22101;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4678, 22101, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4678 AND item_id = 22101);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4678 AND item_id = 22117;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4678, 22117, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4678 AND item_id = 22117);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 4678 AND item_id = 22133;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 4678, 22133, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 4678 AND item_id = 22133);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 4678 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 6374: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Forge: Live recipe 8898, trivial 36, Small Fine Plate Greaves 21023, Jar of Lacquer 22101, Light Grey Dye 22116 and Jar of Acid 22133 (candidate from EQ Traders: Small Fine Plate Greaves, not Boots)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 6374 AND item_id = 23348 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 6374 no longer makes item 23348';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 6374 AND item_id NOT IN (21023, 22101, 22116, 22133);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 6374 AND item_id = 21023;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 6374, 21023, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 6374 AND item_id = 21023);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 6374 AND item_id = 22101;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 6374, 22101, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 6374 AND item_id = 22101);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 6374 AND item_id = 22116;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 6374, 22116, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 6374 AND item_id = 22116);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 6374 AND item_id = 22133;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 6374, 22133, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 6374 AND item_id = 22133);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 6374 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 5645: Live 2026-12-28, Pariator at the Plane of Knowledge's Forge: Live recipe 32054, trivial 142, two High Quality Metal Rings 10426, Smithy Hammer 10489, Water Flask 13006, Gold Bar 16502 and Chainmail Sleeve Pattern 22040 (candidate from EQ Traders: a Gold Bar, not Electrum)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 5645 AND item_id = 22340 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 5645 no longer makes item 22340';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 5645 AND item_id NOT IN (10426, 10489, 13006, 16502, 22040);
  UPDATE tradeskill_recipe_entries SET componentcount = 2 WHERE recipe_id = 5645 AND item_id = 10426;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 5645, 10426, 0, 0, 2, 2 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 5645 AND item_id = 10426);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 5645 AND item_id = 10489;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 5645, 10489, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 5645 AND item_id = 10489);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 5645 AND item_id = 13006;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 5645, 13006, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 5645 AND item_id = 13006);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 5645 AND item_id = 16502;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 5645, 16502, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 5645 AND item_id = 16502);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 5645 AND item_id = 22040;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 5645, 22040, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 5645 AND item_id = 22040);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 5645 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 7770: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Brewing Barrel: Live recipe 3919, trivial 31, Bottle 16598, Azure Algae 19158, Ochre Algae 19159 and White Algae 19174; the Cask a failure returns is ProjectEQ's row as it was, which EQ Traders also gives (a recipe row does not show returns) (candidate from EQ Traders: the short beer's own algae)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 7770 AND item_id = 19184 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 7770 no longer makes item 19184';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 7770 AND item_id NOT IN (16598, 19158, 19159, 19174);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 7770 AND item_id = 16598;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 7770, 16598, 0, 0, 1, 0 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 7770 AND item_id = 16598);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 7770 AND item_id = 19158;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 7770, 19158, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 7770 AND item_id = 19158);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 7770 AND item_id = 19159;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 7770, 19159, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 7770 AND item_id = 19159);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 7770 AND item_id = 19174;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 7770, 19174, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 7770 AND item_id = 19174);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 7770 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 8516: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Kiln: Live recipe 1107, trivial 17, High Quality Firing Sheet 16908 and Unfired Barbarian Cookie Cutter 16920 (candidate from EQ Traders (pottery): the Unfired Barbarian Cookie Cutter, not the Animal one)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 8516 AND item_id = 13433 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 8516 no longer makes item 13433';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 8516 AND item_id NOT IN (16908, 16920);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 8516 AND item_id = 16908;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 8516, 16908, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 8516 AND item_id = 16908);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 8516 AND item_id = 16920;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 8516, 16920, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 8516 AND item_id = 16920);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 8516 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  -- 8800: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Kiln: Live recipe 1108, trivial 17, High Quality Firing Sheet 16908 and Unfired Gnome Cookie Cutter 16921 (candidate from EQ Traders (pottery): the Unfired Gnome Cookie Cutter, not the Animal one)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 8800 AND item_id = 13434 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 8800 no longer makes item 13434';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 8800 AND item_id NOT IN (16908, 16921);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 8800 AND item_id = 16908;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 8800, 16908, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 8800 AND item_id = 16908);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 8800 AND item_id = 16921;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 8800, 16921, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 8800 AND item_id = 16921);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 8800 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  UPDATE tradeskill_recipe SET trivial = 17 WHERE id = 8800;
  -- 9359: Live 2026-12-14, Brogmaw at the Plane of Knowledge's Kiln: Live recipe 1109, trivial 17, High Quality Firing Sheet 16908 and Unfired Troll Cookie Cutter 16922 (candidate from EQ Traders (pottery): the Unfired Troll Cookie Cutter, not the Animal one)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 9359 AND item_id = 13435 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 9359 no longer makes item 13435';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 9359 AND item_id NOT IN (16908, 16922);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 9359 AND item_id = 16908;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 9359, 16908, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 9359 AND item_id = 16908);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 9359 AND item_id = 16922;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 9359, 16922, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 9359 AND item_id = 16922);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 9359 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  UPDATE tradeskill_recipe SET trivial = 17 WHERE id = 9359;
  -- 9575: Live 2026-12-28, Pariator at the Plane of Knowledge's Pottery Wheel: Live recipe 63964, trivial 46, components 58039 and 58135 (candidate from EQ Traders: the mug's own recipe, named for what it makes, trivial 46)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 9575 AND item_id = 58161 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 9575 no longer makes item 58161';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 9575 AND item_id NOT IN (58039, 58135);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 9575 AND item_id = 58039;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 9575, 58039, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 9575 AND item_id = 58039);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 9575 AND item_id = 58135;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 9575, 58135, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 9575 AND item_id = 58135);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 9575 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  UPDATE tradeskill_recipe SET name = 'Unfired Wayfarer Mug' WHERE id = 9575;
  UPDATE tradeskill_recipe SET trivial = 46 WHERE id = 9575;
  -- 10455: Live 2026-12-28, Pariator at the Plane of Knowledge's Forge: Live recipe 65345, trivial 192, Sheet of Shimmering Steel 58646, Morningstar Head Mold 62521, Platinum Small Head Kit 63286 and Shimmering Nihilite Small Head Kit 63289 (candidate from EQ Traders: the platinum inlay's components, not the plain head's)
  IF NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 10455 AND item_id = 63604 AND successcount > 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'recipe 10455 no longer makes item 63604';
  END IF;
  UPDATE tradeskill_recipe_entries SET componentcount = 0, salvagecount = 0 WHERE recipe_id = 10455 AND item_id NOT IN (58646, 62521, 63286, 63289);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 10455 AND item_id = 58646;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 10455, 58646, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 10455 AND item_id = 58646);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 10455 AND item_id = 62521;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 10455, 62521, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 10455 AND item_id = 62521);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 10455 AND item_id = 63286;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 10455, 63286, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 10455 AND item_id = 63286);
  UPDATE tradeskill_recipe_entries SET componentcount = 1 WHERE recipe_id = 10455 AND item_id = 63289;
  INSERT INTO tradeskill_recipe_entries (recipe_id, item_id, successcount, failcount, componentcount, salvagecount)
    SELECT 10455, 63289, 0, 0, 1, 1 FROM DUAL
    WHERE NOT EXISTS (SELECT 1 FROM tradeskill_recipe_entries WHERE recipe_id = 10455 AND item_id = 63289);
  DELETE FROM tradeskill_recipe_entries WHERE recipe_id = 10455 AND successcount = 0 AND failcount = 0 AND componentcount = 0 AND salvagecount = 0;
  COMMIT;
END //
DELIMITER ;
