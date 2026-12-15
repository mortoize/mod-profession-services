-- Additive, module-owned state. Apply once to each enabled realm character database.
CREATE TABLE IF NOT EXISTS `profession_service_schema` (
 `id` tinyint unsigned NOT NULL PRIMARY KEY,
 `version` int unsigned NOT NULL
) ENGINE=InnoDB;
INSERT INTO `profession_service_schema` (`id`,`version`) VALUES (1,1) ON DUPLICATE KEY UPDATE `version`=`version`;

CREATE TABLE IF NOT EXISTS `profession_service_jobs` (
 `id` bigint unsigned NOT NULL AUTO_INCREMENT,
 `realm_id` int unsigned NOT NULL,
 `actor` varchar(96) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `actor_account` int unsigned NOT NULL,
 `request_id` varchar(96) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `payload` text NOT NULL,
 `command_text` text NOT NULL,
 `guid` int unsigned NOT NULL,
 `account_id` int unsigned NOT NULL,
 `birth` bigint unsigned NOT NULL,
 `skill` smallint unsigned NOT NULL,
 `catalog_hash` char(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `plan_hash` char(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `state` varchar(24) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `active_target` int unsigned DEFAULT NULL,
 `receipt` mediumtext NOT NULL,
 `created_at` timestamp NOT NULL DEFAULT CURRENT_TIMESTAMP,
 `updated_at` timestamp NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
 PRIMARY KEY (`id`),
 UNIQUE KEY `request_identity` (`realm_id`,`actor`,`request_id`),
 UNIQUE KEY `active_character` (`realm_id`,`active_target`),
 KEY `character_history` (`realm_id`,`guid`,`birth`,`id`)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS `profession_service_events` (
 `id` bigint unsigned NOT NULL AUTO_INCREMENT PRIMARY KEY,
 `job_id` bigint unsigned NOT NULL,
 `state` varchar(24) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `details` mediumtext NOT NULL,
 `occurred_at` timestamp NOT NULL DEFAULT CURRENT_TIMESTAMP,
 KEY `job_history` (`job_id`,`id`)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS `profession_service_achievement_exclusions` (
 `realm_id` int unsigned NOT NULL,
 `guid` int unsigned NOT NULL,
 `birth` bigint unsigned NOT NULL,
 `achievement` int unsigned NOT NULL,
 `job_id` bigint unsigned NOT NULL,
 PRIMARY KEY (`realm_id`,`guid`,`birth`,`achievement`)
) ENGINE=InnoDB;
