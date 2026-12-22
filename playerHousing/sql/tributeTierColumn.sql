ALTER TABLE `tribute_levels`
  ADD COLUMN `tier` TINYINT(3) UNSIGNED NOT NULL DEFAULT 0 AFTER `tribute_id`,
  DROP PRIMARY KEY,
  ADD PRIMARY KEY (`tribute_id`, `tier`, `level`);
