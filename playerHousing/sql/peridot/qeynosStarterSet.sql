-- Peridot's own, outside the housing migration and deployHousingContent.py: the Qeynos starter set (qeynosStarterSet/README.md, decisions.md
-- Q9 and Q11): plots, apartments and apartments with yards in four public zones. Applied by hand after deployHousingContent.py; refuses a
-- second run. World makes the zones' roots and their properties at its next start.
-- Definitions: the zones' roots 7100 to 7400, the places after them; each place's region has its id, its costs are the 7101s here or
-- those of the Sunrise Hills plot it is like.
DELIMITER //
BEGIN NOT ATOMIC
  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;
  IF EXISTS (SELECT 1 FROM real_estate_definitions WHERE id BETWEEN 7100 AND 7499) OR EXISTS (SELECT 1 FROM real_estate_regions WHERE id BETWEEN 7100 AND 7499)
      OR EXISTS (SELECT 1 FROM real_estate_costs WHERE id BETWEEN 7100 AND 7499) OR EXISTS (SELECT 1 FROM doors WHERE zone IN ('qeynos', 'qeynos2', 'qeytoqrg', 'qey2hh1') AND version = 0 AND doorid BETWEEN 201 AND 220) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the Qeynos starter set, or something with its ids, is already loaded';
  END IF;
  IF (SELECT COUNT(*) FROM real_estate_definitions WHERE (id IN (101, 117, 167, 171) AND type = 4) OR (id IN (12, 13, 24, 25, 26) AND type = 3) OR (id = 2 AND type = 5)) <> 10 THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the housing catalog is not in: run deployHousingContent.py first';
  END IF;

  START TRANSACTION;

  CREATE TEMPORARY TABLE starter_zone (root_id INT PRIMARY KEY, zone VARCHAR(32) NOT NULL);
  INSERT INTO starter_zone VALUES (7100, 'qeynos2'), (7200, 'qeynos'), (7300, 'qeytoqrg'), (7400, 'qey2hh1');

  -- x, y, z: the middle of the ground (an apartment's: of its door's and sign's ground); across: along x; along: along y. alike: the Sunrise
  -- Hills plot whose caps, icon and, on a plot, terms it takes. house: the home behind it, Live's Residence, one room (24 to 26) or three (12, 13).
  CREATE TEMPORARY TABLE starter_place (id INT PRIMARY KEY, root_id INT NOT NULL, address VARCHAR(64) NOT NULL, kind ENUM('plot', 'apartment', 'yard') NOT NULL, alike INT NOT NULL, house INT NULL,
    x FLOAT NOT NULL, y FLOAT NOT NULL, z FLOAT NOT NULL, across FLOAT NOT NULL, along FLOAT NOT NULL, high FLOAT NOT NULL, exit_x FLOAT NOT NULL, exit_y FLOAT NOT NULL, exit_z FLOAT NOT NULL, exit_heading FLOAT NOT NULL);
  INSERT INTO starter_place VALUES
    (7101, 7100, '1 Ivy Row', 'apartment', 167, 25, -80, -34.5, 0, 34, 17, 40, -84.6, -36, 3, 256),
    (7102, 7100, '2 Ivy Row', 'apartment', 167, 24, -65, 9, 0, 16, 22, 40, -63, 9.4, 3, 128),
    (7103, 7100, '3 Ivy Row', 'apartment', 167, 26, -63.5, 25.5, 0, 19, 11, 40, -62.6, 23.5, 3, 256),
    (7104, 7100, '1 Outwall Road', 'plot', 101, NULL, -298, 264, 0, 140, 140, 700, -298, 345, 3, 0),
    (7105, 7100, '2 Outwall Road', 'plot', 171, NULL, 498, 282, 0, 120, 120, 700, 498, 352, 3, 0),
    (7201, 7200, '1 Dockside Lane', 'apartment', 167, 24, -384, -194, 0, 20, 26, 40, -385, -189.3, 3, 384),
    (7301, 7300, '1 Hillside Road', 'yard', 171, 26, 208, 180, -7.8, 120, 120, 700, 230, 112, -4.5, 256),
    (7302, 7300, '2 Hillside Road', 'yard', 171, 26, 328, 180, -7.8, 120, 120, 700, 328, 112, -4.5, 256),
    (7303, 7300, '3 Hillside Road', 'yard', 171, 24, 468, 176, -7.8, 120, 120, 700, 468, 108, -4.5, 256),
    (7304, 7300, '4 Hillside Road', 'plot', 101, NULL, -148, 0, -7.8, 160, 160, 700, -148, -90, -4.5, 256),
    (7305, 7300, '5 Hillside Road', 'plot', 117, NULL, 488, 434, -7.3, 172, 172, 700, 488, 340, -4.5, 256),
    (7401, 7400, '1 Farmstead Road', 'yard', 101, 13, -6862, -2900, 5.9, 172, 172, 700, -6862, -2806, 9, 0),
    (7402, 7400, '2 Farmstead Road', 'yard', 101, 12, -8972, -1961, -2.2, 172, 172, 700, -8972, -1867, 3, 0);

  -- An apartment costs the least plot's price and the house that comes with it, and a day's upkeep of both; in copper.
  INSERT INTO real_estate_costs (id, name) VALUES (7101, 'Apartment, one room'), (7102, 'Apartment upkeep, one room'), (7103, 'Apartment with a yard, one room'),
    (7104, 'Apartment with a yard upkeep, one room'), (7105, 'Apartment with a yard, three rooms'), (7106, 'Apartment with a yard upkeep, three rooms');
  INSERT INTO real_estate_cost_options (cost_id, option_key) SELECT id, 0 FROM real_estate_costs WHERE id BETWEEN 7101 AND 7106;
  INSERT INTO real_estate_cost_items (cost_id, option_key, currency, sub_key, amount) VALUES (7101, 0, 0, 0, 5021000), (7102, 0, 0, 0, 4725), (7103, 0, 0, 0, 5042000),
    (7104, 0, 0, 0, 6825), (7105, 0, 0, 0, 10084000), (7106, 0, 0, 0, 13650);

  INSERT INTO real_estate_zone_templates (dz_id, zone_id, zone_version, zone_in_x, zone_in_y, zone_in_z, zone_in_heading)
    SELECT 91000 + z.zoneidnumber, z.zoneidnumber, 0, z.safe_x, z.safe_y, z.safe_z, z.safe_heading FROM starter_zone s JOIN zone z ON z.short_name = s.zone AND z.version = 0;
  INSERT INTO real_estate_regions (id, name, x, y, z, size_x, size_y, size_z, heading) SELECT id, address, x, y, z, across, along, high, 0 FROM starter_place;

  CREATE TEMPORARY TABLE starter_definition AS SELECT * FROM real_estate_definitions WHERE id = 2;
  FOR root IN (SELECT s.root_id, z.long_name, z.zoneidnumber FROM starter_zone s JOIN zone z ON z.short_name = s.zone AND z.version = 0) DO
    UPDATE starter_definition SET id = root.root_id, name = root.long_name, type = 1, dz_id = 91000 + root.zoneidnumber;
    INSERT INTO real_estate_definitions SELECT * FROM starter_definition;
  END FOR;
  FOR place IN (SELECT p.*, z.zoneidnumber FROM starter_place p JOIN starter_zone s USING (root_id) JOIN zone z ON z.short_name = s.zone AND z.version = 0) DO
    DELETE FROM starter_definition;
    INSERT INTO starter_definition SELECT * FROM real_estate_definitions WHERE id = place.alike;
    UPDATE starter_definition SET id = place.id, name = place.address, address = place.address, area_id = place.id, switch_x = place.x, switch_y = place.y, switch_z = place.z, switch_heading = 0,
      exit_zone_id = place.zoneidnumber, exit_zone_version = 0, exit_x = place.exit_x, exit_y = place.exit_y, exit_z = place.exit_z, exit_heading = place.exit_heading;
    -- The home is the only house an apartment has; one without a yard holds nothing outside it.
    IF place.kind <> 'plot' THEN
      UPDATE starter_definition SET max_children = 0, cost_definition_id = CASE WHEN place.kind = 'apartment' THEN 7101 WHEN place.house < 15 THEN 7105 ELSE 7103 END,
        upkeep_definition_id = CASE WHEN place.kind = 'apartment' THEN 7102 WHEN place.house < 15 THEN 7106 ELSE 7104 END;
    END IF;
    IF place.kind = 'apartment' THEN
      UPDATE starter_definition SET max_items = 0, max_non_real_estate_items = 0, max_npc_items = 0;
    END IF;
    INSERT INTO real_estate_definitions SELECT * FROM starter_definition;
  END FOR;
  INSERT INTO real_estate_definition_children (parent_id, child_id) SELECT root_id, id FROM starter_place UNION ALL SELECT id, house FROM starter_place WHERE house IS NOT NULL;

  -- The doors that stand there already and become an apartment's entrance.
  CREATE TEMPORARY TABLE starter_entrance (zone VARCHAR(32) NOT NULL, doorid INT NOT NULL, x FLOAT NOT NULL, y FLOAT NOT NULL, place_id INT NOT NULL);
  INSERT INTO starter_entrance VALUES ('qeynos2', 16, -80, -27.6, 7101), ('qeynos2', 17, -70.6, 14, 7102), ('qeynos2', 18, -58, 28.5, 7103), ('qeynos', 7, -377.3, -193.9, 7201), ('qey2hh1', 15, -8976.6, -1933.8, 7402);
  UPDATE doors d JOIN starter_entrance e ON e.zone = d.zone AND e.doorid = d.doorid AND ABS(d.pos_x - e.x) < 1 AND ABS(d.pos_y - e.y) < 1
    SET d.opentype = 161, d.real_estate_door_id = e.place_id WHERE d.version = 0 AND d.name = 'DOOR1';
  IF ROW_COUNT() <> 5 THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the five doors that become entrances are not where they were on 2026-12-27';
  END IF;

  -- What is new: border stones and signs (160), which sell the place, and the entrances without a door of their own (161).
  CREATE TEMPORARY TABLE starter_door (zone VARCHAR(32) NOT NULL, doorid INT NOT NULL, name VARCHAR(32) NOT NULL, opentype INT NOT NULL, x FLOAT NOT NULL, y FLOAT NOT NULL, z FLOAT NOT NULL, heading FLOAT NOT NULL, size INT NOT NULL, place_id INT NOT NULL);
  INSERT INTO starter_door VALUES
    ('qeynos2', 201, 'IT23418', 160, -72.5, -30, 5.5, 256, 100, 7101),
    ('qeynos2', 202, 'IT23418', 160, -68, 0.5, 5.5, 128, 100, 7102),
    ('qeynos2', 203, 'IT23418', 160, -69.2, 26.5, 5.5, 256, 100, 7103),
    ('qeynos2', 204, 'OBP_LOTSQUARE', 160, -298, 264, 0.13, 0, 81, 7104),
    ('qeynos2', 205, 'OBP_LOTSQUARE', 160, 498, 282, 0.13, 0, 70, 7105),
    ('qeynos', 201, 'IT23418', 160, -379.8, -197.5, 5.5, 384, 100, 7201),
    ('qeytoqrg', 201, 'OBP_LOTSQUARE', 160, 208, 180, -7.67, 0, 70, 7301),
    ('qeytoqrg', 202, 'OBP_LOTSQUARE', 160, 328, 180, -7.67, 0, 70, 7302),
    ('qeytoqrg', 203, 'OBP_LOTSQUARE', 160, 468, 176, -7.67, 0, 70, 7303),
    ('qeytoqrg', 204, 'OBP_LOTSQUARE', 160, -148, 0, -7.67, 0, 93, 7304),
    ('qeytoqrg', 205, 'OBP_LOTSQUARE', 160, 488, 434, -7.17, 0, 100, 7305),
    ('qeytoqrg', 206, 'IT20018', 161, 208, 180, -7.8, 384, 100, 7301),
    ('qeytoqrg', 207, 'IT20026', 161, 328, 180, -7.8, 384, 100, 7302),
    ('qeytoqrg', 208, 'IT20017', 161, 468, 176, -7.8, 384, 100, 7303),
    ('qey2hh1', 201, 'OBP_LOTSQUARE', 160, -6862, -2900, 2, 0, 100, 7401),
    ('qey2hh1', 202, 'OBP_LOTSQUARE', 160, -8972, -1961, -2, 0, 100, 7402),
    ('qey2hh1', 203, 'DOOR1', 161, -6866.3, -2872, 11.5, 256, 100, 7401),
    -- The slope buries both borders' stones there, so the places sell at a sign by the door.
    ('qey2hh1', 204, 'IT23418', 160, -6853.5, -2870, 15.5, 0, 100, 7401),
    ('qey2hh1', 205, 'IT23418', 160, -8963.5, -1931.8, 5, 0, 100, 7402);
  CREATE TEMPORARY TABLE starter_row AS SELECT * FROM doors WHERE zone = 'neighborhood' AND version = 0 AND name = 'OBP_LOTSQUARE' ORDER BY doorid LIMIT 1;
  SET @doorId = (SELECT MAX(id) FROM doors);
  FOR new_door IN (SELECT * FROM starter_door) DO
    SET @doorId = @doorId + 1;
    UPDATE starter_row SET id = @doorId, doorid = new_door.doorid, zone = new_door.zone, version = 0, name = new_door.name, opentype = new_door.opentype, pos_x = new_door.x, pos_y = new_door.y, pos_z = new_door.z,
      heading = new_door.heading, size = new_door.size, real_estate_door_id = new_door.place_id, min_expansion = -1, max_expansion = -1;
    INSERT INTO doors SELECT * FROM starter_row;
  END FOR;

  INSERT INTO rule_values (ruleset_id, rule_name, rule_value) VALUES (1, 'Housing:EnableZoneRoots', 'true') ON DUPLICATE KEY UPDATE rule_value = 'true';
  INSERT INTO rule_values (ruleset_id, rule_name, rule_value) VALUES (1, 'Housing:ZoneRootDefinitions', '7100,7200,7300,7400')
    ON DUPLICATE KEY UPDATE rule_value = CONCAT_WS(',', NULLIF(rule_value, ''), '7100,7200,7300,7400');
  COMMIT;
  DROP TEMPORARY TABLE starter_zone, starter_place, starter_definition, starter_entrance, starter_door, starter_row;
END //
DELIMITER ;
SELECT p.id, p.address, p.cost_definition_id, p.upkeep_definition_id, p.max_items, p.max_npc_items, p.max_children FROM real_estate_definitions p WHERE p.id BETWEEN 7100 AND 7499 ORDER BY p.id;
