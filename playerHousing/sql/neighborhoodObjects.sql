-- The meeting hall's tradeskill objects as Live has them (NBH-11, NBH-12): fourteen world containers at Live's places, heights
-- and headings, each with the container kind and name of what it is. PEQ holds ten of them, with the Pottery Wheel, the Loom
-- and the Brewing Barrel in one another's places, all at z 3.74 and its six tables with no kind (255). The Tinkering Table, the
-- Fishing Table, the Mixing Bowl and the Ice Cream Churn are Live's and in RoF2's tradeskill_objects.eqg. A row's z is 3.08
-- above the height the client then reports (PEQ's 3.74 is Live's 0.66), so Live's heights are stored with that added.
DELIMITER //
BEGIN NOT ATOMIC
  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;
  START TRANSACTION;
  CREATE TEMPORARY TABLE meetingHallObjects (
    objectname VARCHAR(32) NOT NULL PRIMARY KEY, xpos FLOAT NOT NULL, ypos FLOAT NOT NULL, zpos FLOAT NOT NULL, heading FLOAT NOT NULL,
    type INT NOT NULL, icon INT NOT NULL, display_name VARCHAR(64) NOT NULL
  );
  INSERT INTO meetingHallObjects VALUES
    ('IT10800_ACTORDEF', 2078, -2744, 3.74, 142, 21, 1112, 'Pottery Wheel'),
    ('IT10801_ACTORDEF', 2059.77, -2740.52, 3.74, 28, 22, 1113, 'Kiln'),
    ('IT10802_ACTORDEF', 2006, -2769, 3.74, 363, 16, 892, 'Loom'),
    ('IT10803_ACTORDEF', 2113, -2787.52, 3.74, 350, 15, 1114, 'Oven'),
    ('IT10804_ACTORDEF', 2043.88, -2738.01, 3.74, 231, 17, 1115, 'Forge'),
    ('IT11340_ACTORDEF', 2115, -2805, 3.74, 491, 19, 2677, 'Brewing Barrel'),
    ('IT11539_ACTORDEF', 2111, -2827, 3.74, 172, 9, 6840, 'Alchemy Table'),
    ('IT11541_ACTORDEF', 2116.19, -2819.83, 3.74, 170, 12, 857, 'Poisoncrafting Table'),
    ('IT11542_ACTORDEF', 2025.68, -2743.23, 3.74, 485, 18, 883, 'Fletching Table'),
    ('IT11543_ACTORDEF', 2013, -2753, 3.74, 40, 20, 6840, 'Jewelry Table'),
    ('IT11544_ACTORDEF', 2000, -2766, 3.142, 44, 10, 3114, 'Tinkering Table'),
    ('IT11545_ACTORDEF', 2107, -2835, 3.74, 45, 46, 730, 'Fishing Table'),
    ('IT11546_ACTORDEF', 2112, -2780, 3.74, 110, 14, 858, 'Mixing Bowl'),
    ('IT11547_ACTORDEF', 2112, -2776, 3.74, 322, 54, 1239, 'Ice Cream Churn');
  IF (SELECT COUNT(*) FROM object WHERE zoneid = 712 AND version = 0) NOT IN (10, 14)
     OR EXISTS (SELECT 1 FROM object WHERE zoneid = 712 AND version = 0 AND objectname NOT IN (SELECT objectname FROM meetingHallObjects)) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the neighborhood holds neither PEQ''s ten meeting hall objects nor Live''s fourteen';
  END IF;
  -- A station's contents hang on its row's id, which the new rows do not keep.
  IF EXISTS (SELECT 1 FROM item_instances i JOIN object o ON o.id = i.holder_id WHERE i.holder_type = 'world_container' AND i.retirement_state IS NULL AND o.zoneid = 712) THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a meeting hall station holds a player''s items';
  END IF;
  DELETE FROM object WHERE zoneid = 712 AND version = 0;
  INSERT INTO object (zoneid, version, xpos, ypos, zpos, heading, itemid, charges, objectname, type, icon, size, display_name)
    SELECT 712, 0, xpos, ypos, zpos, heading, 0, 0, objectname, type, icon, 100, display_name FROM meetingHallObjects ORDER BY objectname;
  DROP TEMPORARY TABLE meetingHallObjects;
  COMMIT;
END //
DELIMITER ;
