-- Database objects for sml2mariadb. Replace @PI_IP@, @DB_IP@, @PW@, @TEST_PW@ and @CHECK_PW@.
--
-- Production writer on the reader (for example a Raspberry Pi).
-- UPDATE and SELECT (value) are necessary for "ON DUPLICATE KEY UPDATE value = VALUES(value)".
CREATE USER IF NOT EXISTS 'sml2mariadb'@'@PI_IP@' IDENTIFIED BY '@PW@';
GRANT SELECT (`value`), INSERT, UPDATE ON volkszaehler.data TO 'sml2mariadb'@'@PI_IP@';

-- Integration test (make check-db) on the database host.
-- sml2mariadb_test has the same grants as the production writer, but on data_sml_test.
-- sml2mariadb_check reads and deletes the test rows.
CREATE TABLE IF NOT EXISTS volkszaehler.data_sml_test LIKE volkszaehler.data;
CREATE USER IF NOT EXISTS 'sml2mariadb_test'@'@DB_IP@' IDENTIFIED BY '@TEST_PW@';
GRANT SELECT (`value`), INSERT, UPDATE ON volkszaehler.data_sml_test TO 'sml2mariadb_test'@'@DB_IP@';
CREATE USER IF NOT EXISTS 'sml2mariadb_check'@'@DB_IP@' IDENTIFIED BY '@CHECK_PW@';
GRANT SELECT, DELETE ON volkszaehler.data_sml_test TO 'sml2mariadb_check'@'@DB_IP@';
