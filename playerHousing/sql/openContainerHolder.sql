-- What a character has in the housing container they hold open stays theirs: rows of the open_container holder, the holder id
-- the character's id and the slot the container's (AUD-64).
ALTER TABLE `item_instances`
  MODIFY COLUMN `holder_type` ENUM('inventory', 'cursor', 'bank', 'shared_bank', 'corpse', 'parcel', 'pet', 'suspended_pet', 'bot', 'guild_bank_deposit', 'guild_bank_main', 'ground', 'trade', 'world_container', 'real_estate', 'open_container') NULL DEFAULT NULL;
