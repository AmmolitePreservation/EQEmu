ALTER TABLE `item_instances`
  MODIFY COLUMN `retirement_state` ENUM('destroyed', 'sold', 'stacked', 'consumed', 'expired', 'decayed', 'corpseDeleted', 'characterDeleted', 'removedByGM', 'rolledBack', 'petDonated', 'botDonated', 'missingItemRow', 'unplaceable', 'evolved', 'reissued') NULL DEFAULT NULL;
