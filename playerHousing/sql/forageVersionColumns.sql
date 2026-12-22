-- Forage and fishing rows by zone version (EXT-24, Q6): -1, every row EQEmu has, serves every version of its zone; a housing copy
-- reads only its own version's rows, so it has none until its author lists them.
ALTER TABLE `forage`
  ADD COLUMN IF NOT EXISTS `version` SMALLINT(6) NOT NULL DEFAULT -1 AFTER `zoneid`;
ALTER TABLE `fishing`
  ADD COLUMN IF NOT EXISTS `version` SMALLINT(6) NOT NULL DEFAULT -1 AFTER `zoneid`;
