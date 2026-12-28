-- A recipe's containers, out of tradeskill_recipe_entries: the kinds it may be made in, and the exact containers it is tied to.
-- Written by tools/recipeContainers.py from content/recipeContainerKinds.tsv and content/recipeContainerRulings.tsv; every
-- statement can run again while tradeskill_recipe_entries still has its iscontainer column, which the last one drops.
CREATE TABLE IF NOT EXISTS `tradeskill_container_kinds` (
  `id` TINYINT(3) UNSIGNED NOT NULL,
  `name` VARCHAR(64) NOT NULL,
  PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
INSERT INTO `tradeskill_container_kinds` (`id`, `name`) VALUES
  (9, 'Medicine bag'),
  (10, 'Toolbox'),
  (11, 'Research kit'),
  (12, 'Mortar'),
  (13, 'Quest container that empties itself'),
  (14, 'Mixing bowl'),
  (15, 'Oven'),
  (16, 'Sewing kit'),
  (17, 'Forge'),
  (18, 'Fletching kit'),
  (19, 'Brew barrel'),
  (20, 'Jeweler''s kit'),
  (21, 'Pottery wheel'),
  (22, 'Kiln'),
  (24, 'Wizard''s lexicon'),
  (25, 'Mage''s lexicon'),
  (26, 'Necromancer''s lexicon'),
  (27, 'Enchanter''s lexicon'),
  (29, 'Concordance of Research'),
  (30, 'Quest container that always works'),
  (31, 'Koada''Dal forge'),
  (32, 'Teir''Dal forge'),
  (33, 'Oggok forge'),
  (34, 'Stormguard forge'),
  (35, 'Ak''Anon forge'),
  (36, 'Northman forge'),
  (37, 'Shar Vahl forge'),
  (38, 'Cabilis forge'),
  (39, 'Freeport forge'),
  (40, 'Royal Qeynos forge'),
  (41, 'Halfling tailoring kit'),
  (42, 'Erud tailoring kit'),
  (43, 'Fier''Dal tailoring kit'),
  (44, 'Fier''Dal fletching kit'),
  (45, 'Iksar pottery wheel'),
  (46, 'Tackle box'),
  (47, 'Troll forge'),
  (48, 'Fier''Dal forge'),
  (49, 'Vale forge'),
  (50, 'Erud forge'),
  (52, 'Gukta forge'),
  (54, 'Ice cream churn')
ON DUPLICATE KEY UPDATE `name` = VALUES(`name`);
CREATE TABLE IF NOT EXISTS `tradeskill_recipe_container_kinds` (
  `recipe_id` INT(11) NOT NULL,
  `container_kind` TINYINT(3) UNSIGNED NOT NULL,
  PRIMARY KEY (`recipe_id`, `container_kind`),
  KEY `container_kind` (`container_kind`, `recipe_id`),
  CONSTRAINT `tradeskill_recipe_container_kinds_recipe` FOREIGN KEY (`recipe_id`) REFERENCES `tradeskill_recipe` (`id`) ON DELETE CASCADE,
  CONSTRAINT `tradeskill_recipe_container_kinds_kind` FOREIGN KEY (`container_kind`) REFERENCES `tradeskill_container_kinds` (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
CREATE TABLE IF NOT EXISTS `tradeskill_recipe_exact_containers` (
  `recipe_id` INT(11) NOT NULL,
  `item_id` INT(11) NOT NULL,
  PRIMARY KEY (`recipe_id`, `item_id`),
  KEY `item_id` (`item_id`, `recipe_id`),
  CONSTRAINT `tradeskill_recipe_exact_containers_recipe` FOREIGN KEY (`recipe_id`) REFERENCES `tradeskill_recipe` (`id`) ON DELETE CASCADE,
  CONSTRAINT `tradeskill_recipe_exact_containers_item` FOREIGN KEY (`item_id`) REFERENCES `items` (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
DELETE k FROM `tradeskill_recipe_container_kinds` k WHERE EXISTS (SELECT 1 FROM `tradeskill_recipe_entries` WHERE `iscontainer` = 1);
DELETE k FROM `tradeskill_recipe_exact_containers` k WHERE EXISTS (SELECT 1 FROM `tradeskill_recipe_entries` WHERE `iscontainer` = 1);
-- a kind no station or container has, on Carved Sedgewood Compound Bow (hemp)
DELETE FROM `tradeskill_recipe_entries` WHERE `iscontainer` = 1 AND `recipe_id` = 6883 AND `item_id` = 171;
DROP TABLE IF EXISTS `tradeskill_recipe_container_rulings_scratch`;
CREATE TABLE `tradeskill_recipe_container_rulings_scratch` (
  `item_id` INT(11) NOT NULL,
  `ruling` ENUM('exact', 'unsettled') NOT NULL,
  PRIMARY KEY (`item_id`)
) ENGINE=InnoDB;
INSERT INTO `tradeskill_recipe_container_rulings_scratch` (`item_id`, `ruling`) VALUES
  (57704, 'exact'),
  (33234, 'exact'),
  (17149, 'exact'),
  (17128, 'exact'),
  (66163, 'exact'),
  (92871, 'exact'),
  (92877, 'exact'),
  (92878, 'exact'),
  (92873, 'exact'),
  (92874, 'exact'),
  (92868, 'exact'),
  (92870, 'exact'),
  (92879, 'exact'),
  (92875, 'exact'),
  (92872, 'exact'),
  (92880, 'exact'),
  (92869, 'exact'),
  (92876, 'exact'),
  (92881, 'exact'),
  (92882, 'exact'),
  (17806, 'exact'),
  (17813, 'exact'),
  (17812, 'exact'),
  (98307, 'exact'),
  (62480, 'unsettled'),
  (17863, 'unsettled'),
  (17762, 'unsettled'),
  (17880, 'unsettled'),
  (17139, 'unsettled'),
  (17237, 'unsettled'),
  (17165, 'unsettled'),
  (17179, 'unsettled'),
  (17811, 'unsettled'),
  (17771, 'unsettled');
-- Each container row with what it is: a kind number names no item; an item that is no container, a quest container and a
-- container ruled exact stay exact; a container ruled unsettled waits for its recipe's other rows; the rest are general.
DROP TABLE IF EXISTS `tradeskill_recipe_container_rows_scratch`;
CREATE TABLE `tradeskill_recipe_container_rows_scratch` (
  `recipe_id` INT(11) NOT NULL,
  `row_value` INT(11) NOT NULL,
  `row_class` ENUM('kind', 'general', 'unsettled', 'exact') NOT NULL,
  `container_kind` INT(11) NOT NULL,
  PRIMARY KEY (`recipe_id`, `row_value`),
  KEY `row_class` (`row_class`, `recipe_id`)
) ENGINE=InnoDB;
INSERT INTO `tradeskill_recipe_container_rows_scratch` (`recipe_id`, `row_value`, `row_class`, `container_kind`)
SELECT DISTINCT e.`recipe_id`, e.`item_id`,
  CASE
    WHEN i.`id` IS NULL THEN 'kind'
    WHEN i.`bagslots` = 0 OR r.`ruling` = 'exact' OR i.`bagtype` IN (13, 30) OR k.`id` IS NULL THEN 'exact'
    WHEN r.`ruling` = 'unsettled' THEN 'unsettled'
    ELSE 'general'
  END,
  CASE WHEN i.`id` IS NULL THEN e.`item_id` WHEN i.`bagslots` = 0 THEN 0 ELSE i.`bagtype` END
FROM `tradeskill_recipe_entries` e
LEFT JOIN `items` i ON i.`id` = e.`item_id`
LEFT JOIN `tradeskill_recipe_container_rulings_scratch` r ON r.`item_id` = e.`item_id`
LEFT JOIN `tradeskill_container_kinds` k ON k.`id` = i.`bagtype`
WHERE e.`iscontainer` = 1;
DROP TABLE IF EXISTS `tradeskill_recipe_general_scratch`;
CREATE TABLE `tradeskill_recipe_general_scratch` (
  `recipe_id` INT(11) NOT NULL,
  PRIMARY KEY (`recipe_id`)
) ENGINE=InnoDB;
INSERT INTO `tradeskill_recipe_general_scratch` (`recipe_id`)
SELECT DISTINCT `recipe_id` FROM `tradeskill_recipe_container_rows_scratch` WHERE `row_class` IN ('kind', 'general');
-- A kind number that tradeskill_container_kinds does not hold stops the migration here, at the foreign key.
INSERT INTO `tradeskill_recipe_container_kinds` (`recipe_id`, `container_kind`)
SELECT DISTINCT s.`recipe_id`, s.`container_kind`
FROM `tradeskill_recipe_container_rows_scratch` s
LEFT JOIN `tradeskill_recipe_general_scratch` g ON g.`recipe_id` = s.`recipe_id`
WHERE s.`row_class` IN ('kind', 'general') OR (s.`row_class` = 'unsettled' AND g.`recipe_id` IS NOT NULL);
INSERT INTO `tradeskill_recipe_exact_containers` (`recipe_id`, `item_id`)
SELECT DISTINCT s.`recipe_id`, s.`row_value`
FROM `tradeskill_recipe_container_rows_scratch` s
LEFT JOIN `tradeskill_recipe_general_scratch` g ON g.`recipe_id` = s.`recipe_id`
LEFT JOIN `tradeskill_recipe_container_kinds` c ON c.`recipe_id` = s.`recipe_id` AND c.`container_kind` = s.`container_kind`
WHERE (s.`row_class` = 'exact' OR (s.`row_class` = 'unsettled' AND g.`recipe_id` IS NULL)) AND c.`recipe_id` IS NULL;
DROP TABLE `tradeskill_recipe_general_scratch`;
DROP TABLE `tradeskill_recipe_container_rows_scratch`;
DROP TABLE `tradeskill_recipe_container_rulings_scratch`;
DELETE FROM `tradeskill_recipe_entries` WHERE `iscontainer` = 1;
ALTER TABLE `tradeskill_recipe_entries` DROP COLUMN `iscontainer`;
