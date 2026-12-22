-- A pet tires of what its menu told it after some seconds and says so in its own words (Live, NPC-20): behavior is the number
-- real_estate_npc_item_actions uses, or 13, the nap after a run; the line follows the pet's name and two spaces. A pet without a row
-- for a behavior goes on until it is told otherwise.
CREATE TABLE IF NOT EXISTS `real_estate_npc_item_behavior_ends` (
  `item_id` INT(11) UNSIGNED NOT NULL,
  `behavior` TINYINT(3) UNSIGNED NOT NULL,
  `seconds` INT(10) UNSIGNED NOT NULL,
  `line` VARCHAR(255) NOT NULL,
  PRIMARY KEY (`item_id`, `behavior`),
  CONSTRAINT `real_estate_npc_item_behavior_end_item` FOREIGN KEY (`item_id`) REFERENCES `real_estate_npc_items` (`item_id`) ON DELETE CASCADE,
  CONSTRAINT `real_estate_npc_item_behavior_end` CHECK (`behavior` IN (1, 3, 4, 5, 6, 13) AND `seconds` > 0 AND `line` <> '')
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
