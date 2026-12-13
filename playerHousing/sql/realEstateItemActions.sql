-- A placed item's own menu actions (MNU-6, MNU-24): Live's b code for the entry, its label's db_str id (type 28), and what it
-- does. A spell is cast on whoever picks the entry; a destination is held as a door holds its own (doors.dest_*) and the player
-- is moved the way a door moves them. The rows of real_estate_item_spells move here, their label being their action.
CREATE TABLE IF NOT EXISTS `real_estate_item_actions` (
  `item_id` INT(11) UNSIGNED NOT NULL,
  `action_id` INT(10) UNSIGNED NOT NULL,
  `label_id` INT(10) UNSIGNED NOT NULL,
  `spell_id` INT(11) UNSIGNED NULL DEFAULT NULL,
  `dest_zone` VARCHAR(32) NULL DEFAULT NULL,
  `dest_instance` INT(10) UNSIGNED NULL DEFAULT NULL,
  `dest_x` FLOAT NULL DEFAULT NULL,
  `dest_y` FLOAT NULL DEFAULT NULL,
  `dest_z` FLOAT NULL DEFAULT NULL,
  `dest_heading` FLOAT NULL DEFAULT NULL,
  PRIMARY KEY (`item_id`, `action_id`),
  CONSTRAINT `real_estate_item_actions_effect` CHECK (
    (`spell_id` IS NOT NULL AND `dest_zone` IS NULL AND `dest_instance` IS NULL AND `dest_x` IS NULL AND `dest_y` IS NULL AND `dest_z` IS NULL AND `dest_heading` IS NULL)
    OR (`spell_id` IS NULL AND `dest_zone` IS NOT NULL AND `dest_instance` IS NOT NULL AND `dest_x` IS NOT NULL AND `dest_y` IS NOT NULL AND `dest_z` IS NOT NULL AND `dest_heading` IS NOT NULL)
  )
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
INSERT INTO `real_estate_item_actions` (`item_id`, `action_id`, `label_id`, `spell_id`)
  SELECT `item_id`, `action_id`, `action_id`, `spell_id` FROM `real_estate_item_spells`
  ON DUPLICATE KEY UPDATE `label_id` = VALUES(`label_id`), `spell_id` = VALUES(`spell_id`);
DROP TABLE `real_estate_item_spells`;
