BEGIN IMMEDIATE;

ALTER TABLE users ADD COLUMN middle_name TEXT;
ALTER TABLE patients ADD COLUMN age INTEGER CHECK (age IS NULL OR (typeof(age) = 'integer' AND age BETWEEN 0 AND 120));
ALTER TABLE patients ADD COLUMN first_name TEXT;
ALTER TABLE patients ADD COLUMN last_name TEXT;
ALTER TABLE patients ADD COLUMN middle_name TEXT;

COMMIT;
