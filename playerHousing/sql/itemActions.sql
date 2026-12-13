-- The placed items' own menu actions. Take a Nap (MNU-6): action 25754, labelled by db_str 25754, casts spell 32954 on whoever
-- picks it. Live offered it on every bed and bunk bed read (61718, 61719, 61723, 61814) and on neither cot (61714, 61803); the rows
-- are the fifteen beds and bunk beds of each of the five furniture sets (Wood Crafted, Wood Hewn, Wood Carved, Stone Carved, Stone
-- Chiseled), whose two cots hold the two ids before each range. The Shabby Lobby Door (MNU-24): action 5016, labelled by db_str
-- 6665900 ('Open the Door to the Lobby'), moves the player to the Guild Lobby at 0, 588 facing north, where Live's door put two
-- characters (2026-12-06, 2026-12-13), the place the regular guild hall's door to the lobby sends them. The table is this file's
-- alone, so a second load replaces its rows.
DELIMITER //
BEGIN NOT ATOMIC
  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;
  START TRANSACTION;
  IF NOT EXISTS (SELECT 1 FROM spells_new WHERE id = 32954) OR NOT EXISTS (SELECT 1 FROM db_str WHERE id = 25754 AND type = 28) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'spell 32954 or the menu label 25754 is missing';
  END IF;
  IF NOT EXISTS (SELECT 1 FROM db_str WHERE id = 6665900 AND type = 28) OR NOT EXISTS (SELECT 1 FROM zone WHERE short_name = 'guildlobby')
    OR NOT EXISTS (SELECT 1 FROM items WHERE id = 66659 AND placeable <> 0) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the lobby door''s label 6665900, the guildlobby zone or the placeable item 66659 is missing';
  END IF;
  DELETE FROM real_estate_item_actions;
  INSERT INTO real_estate_item_actions (item_id, action_id, label_id, spell_id)
    SELECT id, 25754, 25754, 32954 FROM items
    WHERE placeable <> 0 AND (id BETWEEN 61445 AND 61459 OR id BETWEEN 61535 AND 61549 OR id BETWEEN 61625 AND 61639
      OR id BETWEEN 61715 AND 61729 OR id BETWEEN 61805 AND 61819)
    ORDER BY id;
  IF (SELECT COUNT(*) FROM real_estate_item_actions) <> 75 THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the items table does not hold the 75 placeable beds of the five furniture sets';
  END IF;
  INSERT INTO real_estate_item_actions (item_id, action_id, label_id, dest_zone, dest_instance, dest_x, dest_y, dest_z, dest_heading)
    VALUES (66659, 5016, 6665900, 'guildlobby', 0, 0, 588, 1.75, 0);
  COMMIT;
END //
DELIMITER ;
