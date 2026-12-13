-- A house, hall or crate off its place keeps the name of where it last stood, as Live's records do ('Dysan Circle Village, 200
-- Brimming Way, Palatial Guild Hall, Crate of Eviction'; AUD-45), which outgrows a neighborhood's generated name.
ALTER TABLE `real_estate_properties` MODIFY COLUMN `name` VARCHAR(255) NOT NULL DEFAULT '';
