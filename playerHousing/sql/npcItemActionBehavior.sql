-- A pet's menu actions name their label (db_str, type 28) and what they do apart from Live's b code: the Decorative Bears' labels are
-- their own, their codes are not the label ids, and items whose code nobody has read are offered under their label's id (EQPOP-134).
ALTER TABLE `real_estate_npc_item_actions`
  DROP CONSTRAINT `real_estate_npc_item_action_id`,
  ADD COLUMN `label_id` INT(10) UNSIGNED NOT NULL DEFAULT 0 AFTER `action_id`,
  ADD COLUMN `behavior` TINYINT(3) UNSIGNED NOT NULL DEFAULT 0 AFTER `label_id`;
UPDATE `real_estate_npc_item_actions` SET `label_id` = `action_id`, `behavior` = CASE `action_id`
  WHEN 16175 THEN 1 WHEN 16176 THEN 2 WHEN 16177 THEN 3 WHEN 16178 THEN 4 WHEN 16179 THEN 5 WHEN 16492 THEN 6 WHEN 16394 THEN 10 END;
ALTER TABLE `real_estate_npc_item_actions`
  ADD CONSTRAINT `real_estate_npc_item_action_behavior` CHECK (`label_id` > 0 AND `behavior` BETWEEN 1 AND 12);
