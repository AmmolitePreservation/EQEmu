-- A placed item whose menu offers an action that casts a spell on whoever picks it (MNU-6: a bed's Take a Nap). action_id is
-- Live's b code for the entry and the db_str id (type 28) of its label; Live's item data marks no such item, so the rows do.
CREATE TABLE IF NOT EXISTS `real_estate_item_spells` (
  `item_id` INT(11) UNSIGNED NOT NULL,
  `action_id` INT(10) UNSIGNED NOT NULL,
  `spell_id` INT(11) UNSIGNED NOT NULL,
  PRIMARY KEY (`item_id`, `action_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
