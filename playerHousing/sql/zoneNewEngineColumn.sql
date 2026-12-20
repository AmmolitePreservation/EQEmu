ALTER TABLE `zone`
  ADD COLUMN `new_engine_zone` TINYINT(3) UNSIGNED NOT NULL DEFAULT 0 AFTER `disallow_mana_stone`;
