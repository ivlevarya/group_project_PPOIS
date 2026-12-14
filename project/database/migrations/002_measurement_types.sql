BEGIN IMMEDIATE;

CREATE TABLE measurement_types (
    id INTEGER PRIMARY KEY,
    patient_id INTEGER REFERENCES patients(id) ON DELETE CASCADE,
    builtin_code TEXT UNIQUE,
    name TEXT NOT NULL CHECK (length(trim(name)) > 0),
    unit TEXT NOT NULL CHECK (length(trim(unit)) > 0),
    requires_secondary INTEGER NOT NULL DEFAULT 0 CHECK (requires_secondary IN (0, 1)),
    CHECK ((patient_id IS NULL) = (builtin_code IS NOT NULL)),
    CHECK (patient_id IS NULL OR requires_secondary = 0)
);

INSERT INTO measurement_types (builtin_code, name, unit, requires_secondary) VALUES
    ('water', 'Water balance', 'L', 0),
    ('blood_glucose', 'Blood glucose', 'mmol/L', 0),
    ('blood_pressure', 'Blood pressure', 'mmHg', 1),
    ('pulse', 'Pulse', 'bpm', 0),
    ('weight', 'Weight', 'kg', 0),
    ('sleep', 'Sleep', 'h', 0);

CREATE TABLE daily_measurements_v2 (
    patient_id INTEGER NOT NULL REFERENCES patients(id) ON DELETE CASCADE,
    measurement_type_id INTEGER NOT NULL REFERENCES measurement_types(id) ON DELETE CASCADE,
    date TEXT NOT NULL,
    value REAL NOT NULL,
    secondary_value REAL,
    PRIMARY KEY (patient_id, measurement_type_id, date)
);

INSERT INTO daily_measurements_v2 (patient_id, measurement_type_id, date, value, secondary_value)
SELECT patient_id,
       (SELECT id FROM measurement_types WHERE builtin_code = daily_measurements.measurement_type),
       date, value, secondary_value
FROM daily_measurements;

DROP TABLE daily_measurements;
ALTER TABLE daily_measurements_v2 RENAME TO daily_measurements;

CREATE TRIGGER validate_daily_measurement_insert
BEFORE INSERT ON daily_measurements
WHEN NOT EXISTS (
    SELECT 1 FROM measurement_types
    WHERE id = NEW.measurement_type_id
      AND (patient_id IS NULL OR patient_id = NEW.patient_id)
      AND requires_secondary = (NEW.secondary_value IS NOT NULL)
      AND (builtin_code IS NULL OR (NEW.value >= 0 AND coalesce(NEW.secondary_value, 0) >= 0))
)
BEGIN
    SELECT RAISE(ABORT, 'Invalid measurement type, patient, or values');
END;

CREATE TRIGGER validate_daily_measurement_update
BEFORE UPDATE OF patient_id, measurement_type_id, value, secondary_value ON daily_measurements
WHEN NOT EXISTS (
    SELECT 1 FROM measurement_types
    WHERE id = NEW.measurement_type_id
      AND (patient_id IS NULL OR patient_id = NEW.patient_id)
      AND requires_secondary = (NEW.secondary_value IS NOT NULL)
      AND (builtin_code IS NULL OR (NEW.value >= 0 AND coalesce(NEW.secondary_value, 0) >= 0))
)
BEGIN
    SELECT RAISE(ABORT, 'Invalid measurement type, patient, or values');
END;

COMMIT;
