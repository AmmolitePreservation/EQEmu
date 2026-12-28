-- The 13 house interiors RoF2 ships and Live never sold, made houses (serverWork.md S13, decisions.md Q14): a deed, a definition and
-- a zone template each. Ids are the interior's zone id plus 970000 (deed), 8000 (definition) and 90000 (dz). A house is worth, holds
-- and costs a day what Live's Domicile of its size does, whose deed and definition it is copied from. Its exterior is the archive
-- named as the interior's (plhogrexteriors1a1 for plhogrinteriors1a1); the dragon house's is phexterior1d1, by its doors. The client
-- loads them through content/onDemandPeridotModels.txt. Load after housingZoneSettings.sql, whose safe points are where a house is entered.
DELIMITER //
BEGIN NOT ATOMIC
  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;

  CREATE TEMPORARY TABLE unsold_house (interior VARCHAR(32) PRIMARY KEY, exterior VARCHAR(16) NOT NULL, name VARCHAR(64) NOT NULL, rooms INT NOT NULL);
  INSERT INTO unsold_house VALUES
    ('phinterior1b1', 'IT20161', 'Draconic Style Marble Domicile, 1 room', 1),
    ('plhogrinteriors1a1', 'IT23377', 'Oggok Style Pale Stone Domicile, 1 room', 1),
    ('plhogrinteriors1a2', 'IT23378', 'Oggok Style Dark Stone Domicile, 1 room', 1),
    ('plhogrinteriors3a1', 'IT23379', 'Oggok Style Pale Stone Domicile, 3 rooms', 3),
    ('plhogrinteriors3a2', 'IT23380', 'Oggok Style Dark Stone Domicile, 3 rooms', 3),
    ('plhogrinteriors3b1', 'IT23381', 'Feerrott Style Pale Stone Domicile, 3 rooms', 3),
    ('plhogrinteriors3b2', 'IT23382', 'Feerrott Style Dark Stone Domicile, 3 rooms', 3),
    ('plhdkeinteriors1a1', 'IT23383', 'Teir`Dal Style Stone Domicile, 1 room', 1),
    ('plhdkeinteriors1a2', 'IT23384', 'Teir`Dal Style Wood Domicile, 1 room', 1),
    ('plhdkeinteriors1a3', 'IT23385', 'Teir`Dal Style Metal Domicile, 1 room', 1),
    ('plhdkeinteriors3a1', 'IT23386', 'Teir`Dal Style Stone Domicile, 3 rooms', 3),
    ('plhdkeinteriors3a2', 'IT23387', 'Teir`Dal Style Wood Domicile, 3 rooms', 3),
    ('plhdkeinteriors3a3', 'IT23388', 'Teir`Dal Style Metal Domicile, 3 rooms', 3);
  -- The Domiciles copied, by their stucco definitions: 27 has one room, 15 three.
  CREATE TEMPORARY TABLE domicile AS SELECT IF(d.id = 27, 1, 3) AS rooms, d.id AS definition_id, MIN(i.id) AS item_id
    FROM real_estate_definitions d JOIN items i ON i.real_estate_definition_id = d.id AND i.price > 0 WHERE d.id IN (27, 15) GROUP BY d.id;
  IF (SELECT COUNT(*) FROM domicile) <> 2 THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the housing catalog or the Domiciles\' deeds are not in';
  END IF;
  CREATE TEMPORARY TABLE unsold AS SELECT h.*, z.zoneidnumber AS zone_id, z.version, z.safe_x, z.safe_y, z.safe_z, z.safe_heading, m.definition_id AS like_definition, m.item_id AS like_item
    FROM unsold_house h JOIN zone z ON z.short_name = h.interior AND z.version = 0 JOIN domicile m ON m.rooms = h.rooms;
  IF (SELECT COUNT(*) FROM unsold) <> (SELECT COUNT(*) FROM unsold_house) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'an interior has no zone row: load housingZones.sql first';
  END IF;
  IF EXISTS (SELECT 1 FROM unsold h JOIN items i ON i.id = 970000 + h.zone_id) OR EXISTS (SELECT 1 FROM unsold h JOIN real_estate_definitions d ON d.id = 8000 + h.zone_id)
    OR EXISTS (SELECT 1 FROM unsold h JOIN real_estate_zone_templates t ON t.dz_id = 90000 + h.zone_id) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the unsold houses are already loaded';
  END IF;

  START TRANSACTION;
  FOR house IN (SELECT * FROM unsold ORDER BY zone_id) DO
    CREATE OR REPLACE TEMPORARY TABLE house_deed AS SELECT * FROM items WHERE id = house.like_item;
    UPDATE house_deed SET id = 970000 + house.zone_id, Name = house.name, lore = CONCAT('A ', REPLACE(SUBSTRING_INDEX(house.name, ', ', -1), 'rooms', 'room'), ' ', SUBSTRING_INDEX(house.name, ', ', 1)),
      idfile = house.exterior, real_estate_definition_id = 8000 + house.zone_id;
    INSERT INTO items SELECT * FROM house_deed;
    CREATE OR REPLACE TEMPORARY TABLE house_definition AS SELECT * FROM real_estate_definitions WHERE id = house.like_definition;
    UPDATE house_definition SET id = 8000 + house.zone_id, name = house.name, dz_id = 90000 + house.zone_id;
    INSERT INTO real_estate_definitions SELECT * FROM house_definition;
    INSERT INTO real_estate_zone_templates (dz_id, zone_id, zone_version, zone_in_x, zone_in_y, zone_in_z, zone_in_heading)
      VALUES (90000 + house.zone_id, house.zone_id, house.version, house.safe_x, house.safe_y, house.safe_z, house.safe_heading);
  END FOR;
  COMMIT;
  DROP TEMPORARY TABLE unsold_house, domicile, unsold, house_deed, house_definition;
END //
DELIMITER ;
