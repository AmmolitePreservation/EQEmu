-- Lab content for the custom housing options X1 to X4 (extras.md, EQPOP-10): loaded by hand on peridothousing, never on Peridot, whose
-- zones, plots and terms are the owner's (decisions.md Q9 to Q11). X1: item 990001, a Plane of Hate house, and item
-- 990003, a Plane of Hate guild hall. X2: definition 9100, East
-- Commonlands as a neighborhood with two plots. X3: definition 9200, the root of the public East Commonlands with one plot. X4:
-- definition 9202 under that root, an apartment with a fixed one-room house behind a door. A second run is refused.
-- After it: the rules at the end take a world restart, and the item a run of shared_memory.
DELIMITER //
BEGIN NOT ATOMIC
  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;
  IF EXISTS (SELECT 1 FROM real_estate_definitions WHERE id BETWEEN 9001 AND 9299) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the custom housing lab content is already loaded';
  END IF;

  START TRANSACTION;

  -- The housing versions of the two host zones: their own geometry, housing's bind, bypass and shutdown.
  CREATE TEMPORARY TABLE lab_zone AS SELECT * FROM zone WHERE zoneidnumber IN (22, 76) AND version = 0;
  UPDATE lab_zone SET id = id + (SELECT MAX(z.id) FROM zone z), version = 100, canbind = 0, min_status = 0, min_level = 0, max_level = 255, flag_needed = '', bypass_expansion_check = 1, shutdowndelay = 1920000;
  INSERT INTO zone SELECT * FROM lab_zone;
  DROP TEMPORARY TABLE lab_zone;

  -- The neighborhood's zone lines lead where the public zone's do (decisions.md Q6).
  CREATE TEMPORARY TABLE lab_line AS SELECT * FROM zone_points WHERE zone = 'ecommons' AND version = 0;
  UPDATE lab_line SET id = id + (SELECT MAX(z.id) FROM zone_points z), version = 100;
  INSERT INTO zone_points SELECT * FROM lab_line;
  DROP TEMPORARY TABLE lab_line;

  INSERT INTO real_estate_zone_templates (dz_id, zone_id, zone_version, zone_in_x, zone_in_y, zone_in_z, zone_in_heading) VALUES
    (90022, 22, 100, -1485, 9.2, -51, 0),
    (90023, 22, 0, -1485, 9.2, -51, 0),
    (90076, 76, 100, -353.08, -374.8, 3.75, 0);

  INSERT INTO real_estate_regions (id, name, x, y, z, size_x, size_y, size_z, heading) VALUES
    (9101, '1 Merchant Road', -1459, 110, -54.5, 150, 150, 700, 0),
    (9102, '2 Merchant Road', -1459, -110, -54.5, 150, 150, 700, 0),
    (9201, '1 Tunnel Road', -1459, 110, -54.5, 150, 150, 700, 0),
    (9202, 'The Tunnel Loft', -1519, -110, -54.5, 40, 40, 60, 0);

  CREATE TEMPORARY TABLE lab_definition AS SELECT * FROM real_estate_definitions WHERE id IN (2, 21, 38, 101);
  -- X1
  UPDATE lab_definition SET id = 9001, name = 'Plane of Hate Estate', name_segment = 'Plane of Hate Estate', dz_id = 90076 WHERE id = 21;
  INSERT INTO real_estate_definitions SELECT * FROM lab_definition WHERE id = 9001;
  UPDATE lab_definition SET id = 9002, name = 'Plane of Hate Guild Hall', name_segment = 'Plane of Hate Guild Hall', dz_id = 90076 WHERE id = 38;
  INSERT INTO real_estate_definitions SELECT * FROM lab_definition WHERE id = 9002;
  -- X4's fixed house
  UPDATE lab_definition SET id = 9203, name = 'The Tunnel Loft, interior', name_segment = 'Interior', dz_id = 23003 WHERE id = 9001;
  INSERT INTO real_estate_definitions SELECT * FROM lab_definition WHERE id = 9203;
  -- X2's neighborhood and X3's zone root
  UPDATE lab_definition SET id = 9100, name = 'East Commons', dz_id = 90022 WHERE id = 2;
  INSERT INTO real_estate_definitions SELECT * FROM lab_definition WHERE id = 9100;
  UPDATE lab_definition SET id = 9200, name = 'East Commonlands', type = 1, dz_id = 90023 WHERE id = 9100;
  INSERT INTO real_estate_definitions SELECT * FROM lab_definition WHERE id = 9200;
  -- A currency of its own: its item, its names for the client (categories 17, one of it, and 18; the client's dbstr_us.txt takes the rows too), and the price
  -- and upkeep of 2 Merchant Road in coin or in it.
  CREATE TEMPORARY TABLE lab_mark AS SELECT * FROM items WHERE id = (SELECT item_id FROM alternate_currency WHERE id = 23);
  UPDATE lab_mark SET id = 990002, Name = 'Merchant Guild Mark', lore = 'Merchant Guild Mark';
  INSERT INTO items SELECT * FROM lab_mark;
  DROP TEMPORARY TABLE lab_mark;
  INSERT INTO alternate_currency (id, item_id) VALUES (100, 990002);
  INSERT INTO db_str (id, type, value) VALUES (100, 17, 'Merchant Guild Mark'), (100, 18, 'Merchant Guild Marks');
  INSERT INTO real_estate_costs (id, name) VALUES (9100, 'Plot purchase, 84pp or 20 marks'), (9101, 'Plot upkeep, 8.4pp or 1 mark a day');
  INSERT INTO real_estate_cost_options (cost_id, option_key) VALUES (9100, 0), (9100, 1), (9101, 0), (9101, 1);
  INSERT INTO real_estate_cost_items (cost_id, option_key, currency, sub_key, amount) VALUES (9100, 0, 0, 0, 84000), (9100, 1, 100, 1, 20), (9101, 0, 0, 0, 8400), (9101, 1, 100, 1, 1);

  -- The plots, priced as an ordinary Sunrise Hills plot, 2 Merchant Road in marks as well
  UPDATE lab_definition SET id = 9101, name = '1 Merchant Road', address = '1 Merchant Road', area_id = 9101, switch_x = -1459, switch_y = 110, switch_z = -54.5,
    switch_heading = 0, exit_zone_id = 22, exit_zone_version = 100, exit_x = -1560, exit_y = 110, exit_z = -51, exit_heading = 128 WHERE id = 101;
  INSERT INTO real_estate_definitions SELECT * FROM lab_definition WHERE id = 9101;
  UPDATE lab_definition SET id = 9102, name = '2 Merchant Road', address = '2 Merchant Road', area_id = 9102, switch_y = -110, exit_y = -110, cost_definition_id = 9100, upkeep_definition_id = 9101 WHERE id = 9101;
  INSERT INTO real_estate_definitions SELECT * FROM lab_definition WHERE id = 9102;
  UPDATE lab_definition d JOIN real_estate_definitions ordinary ON ordinary.id = 9101 SET d.id = 9201, d.name = '1 Tunnel Road', d.address = '1 Tunnel Road', d.area_id = 9201,
    d.switch_y = 110, d.exit_y = 110, d.exit_zone_version = 0, d.cost_definition_id = ordinary.cost_definition_id, d.upkeep_definition_id = ordinary.upkeep_definition_id WHERE d.id = 9102;
  INSERT INTO real_estate_definitions SELECT * FROM lab_definition WHERE id = 9201;
  UPDATE lab_definition SET id = 9202, name = 'The Tunnel Loft', address = 'The Tunnel Loft', area_id = 9202, max_items = 0, max_non_real_estate_items = 0, max_npc_items = 0,
    max_children = 0, switch_x = -1519, switch_y = -110, exit_x = -1535, exit_y = -110 WHERE id = 9201;
  INSERT INTO real_estate_definitions SELECT * FROM lab_definition WHERE id = 9202;
  DROP TEMPORARY TABLE lab_definition;

  INSERT INTO real_estate_definition_children (parent_id, child_id) VALUES (9100, 9101), (9100, 9102), (9200, 9201), (9200, 9202), (9202, 9203);

  -- Border stones and the apartment's plaque (160), its door and the Hate house's way out (161): the columns Sunrise Hills' first stone and a house's front door hold.
  CREATE TEMPORARY TABLE lab_door AS SELECT * FROM doors WHERE zone = 'neighborhood' AND version = 0 AND name = 'OBP_LOTSQUARE' ORDER BY doorid LIMIT 1;
  SET @doorId = (SELECT MAX(id) FROM doors);
  UPDATE lab_door SET id = @doorId + 1, doorid = 201, zone = 'ecommons', version = 100, pos_x = -1459, pos_y = 110, pos_z = -54.34, heading = 0, real_estate_door_id = 9101;
  INSERT INTO doors SELECT * FROM lab_door;
  UPDATE lab_door SET id = @doorId + 2, doorid = 202, pos_y = -110, real_estate_door_id = 9102;
  INSERT INTO doors SELECT * FROM lab_door;
  UPDATE lab_door SET id = @doorId + 3, doorid = 201, version = 0, pos_y = 110, real_estate_door_id = 9201;
  INSERT INTO doors SELECT * FROM lab_door;
  UPDATE lab_door SET id = @doorId + 6, doorid = 203, name = 'IT23418', pos_x = -1527, pos_y = -112, pos_z = -50, real_estate_door_id = 9202;
  INSERT INTO doors SELECT * FROM lab_door;
  DROP TEMPORARY TABLE lab_door;
  CREATE TEMPORARY TABLE lab_door AS SELECT * FROM doors WHERE zone = 'phinterior1a1' AND version = 0 AND name = 'OBJ_DOOR_PLHA' LIMIT 1;
  UPDATE lab_door SET id = @doorId + 4, doorid = 202, zone = 'ecommons', version = 0, pos_x = -1519, pos_y = -110, pos_z = -54.5, heading = 0, real_estate_door_id = 9202;
  INSERT INTO doors SELECT * FROM lab_door;
  UPDATE lab_door SET id = @doorId + 5, doorid = 201, zone = 'hateplane', version = 100, pos_x = -353.08, pos_y = -390, pos_z = 0, real_estate_door_id = 0;
  INSERT INTO doors SELECT * FROM lab_door;
  DROP TEMPORARY TABLE lab_door;

  CREATE TEMPORARY TABLE lab_item AS SELECT * FROM items WHERE id = 61916;
  UPDATE lab_item SET id = 990001, Name = 'Behroe Style Brick Hut, Plane of Hate Interior', real_estate_definition_id = 9001;
  INSERT INTO items SELECT * FROM lab_item;
  DROP TEMPORARY TABLE lab_item;
  CREATE TEMPORARY TABLE lab_item AS SELECT * FROM items WHERE id = 66618;
  UPDATE lab_item SET id = 990003, Name = 'Standard Guild Hall, Plane of Hate Interior', real_estate_definition_id = 9002;
  INSERT INTO items SELECT * FROM lab_item;
  DROP TEMPORARY TABLE lab_item;

  UPDATE rule_values SET rule_value = 'true' WHERE ruleset_id = 1 AND rule_name = 'Housing:EnableZoneRoots';
  UPDATE rule_values SET rule_value = '9200' WHERE ruleset_id = 1 AND rule_name = 'Housing:ZoneRootDefinitions';
  UPDATE rule_values SET rule_value = '2,9100' WHERE ruleset_id = 1 AND rule_name = 'Housing:RandomNeighborhoodDefinitions';
  COMMIT;
END //
DELIMITER ;
