-- A training dummy's armor class at each level its menu can set (Live, NPC-21): a level without a row takes the nearest below it, and
-- the last row holds for every level above.
CREATE TABLE IF NOT EXISTS `real_estate_training_dummy_levels` (
  `item_id` INT(11) UNSIGNED NOT NULL,
  `level` TINYINT(3) UNSIGNED NOT NULL,
  `armor_class` INT(11) UNSIGNED NOT NULL,
  PRIMARY KEY (`item_id`, `level`),
  CONSTRAINT `real_estate_training_dummy_level_item` FOREIGN KEY (`item_id`) REFERENCES `real_estate_npc_items` (`item_id`) ON DELETE CASCADE,
  CONSTRAINT `real_estate_training_dummy_level_range` CHECK (`level` >= 1)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
