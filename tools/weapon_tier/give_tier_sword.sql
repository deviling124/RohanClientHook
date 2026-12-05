-- Weapon tier test: sends a Tier 1 Glacial Split Sword (2621598) to a character's Event Inventory.
-- The tier is item option 69 (0x45), value 1. attr = 14 slots of 3 bytes: option number, int16 value (little endian).
-- Use a TEST character. Set @name first. For a Tier 2 copy change 0x450100... to 0x450200...
USE RohanGame;
DECLARE @name nvarchar(32) = N'Seijuro';
DECLARE @char_id int = (SELECT char_id FROM dbo.TCharacter WHERE name = @name);
IF @char_id IS NULL THROW 51000, 'Character not found. Set @name.', 1;

-- Option 69 is not proven free: this must return no rows before the test.
SELECT i.id, i.char_id, i.type, i.attr
FROM dbo.TItem AS i
WHERE EXISTS (SELECT 1 FROM (VALUES (0),(1),(2),(3),(4),(5),(6),(7),(8),(9),(10),(11),(12),(13)) AS s(n)
              WHERE SUBSTRING(i.attr, 1 + 3 * s.n, 1) = 0x45);

INSERT INTO dbo.TEventItem (type, attr, stack, rank, equip_level, equip_dexterity, equip_intelligence, equip_strength, char_id)
VALUES (2621598, 0x450100000000000000000000000000000000000000000000000000000000000000000000000000000000,
        1, 0, 100, 0, 0, 0, @char_id);
SELECT SCOPE_IDENTITY() AS EventItemId, @char_id AS CharId;
