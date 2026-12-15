BEGIN IMMEDIATE;

ALTER TABLE doctor_visits ADD COLUMN note TEXT NOT NULL DEFAULT '';

CREATE INDEX idx_doctor_visits_patient_date ON doctor_visits (patient_id, date);

CREATE TABLE doctors (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    patient_id INTEGER NOT NULL REFERENCES patients(id) ON DELETE CASCADE,
    full_name TEXT NOT NULL CHECK (length(trim(full_name)) > 0),
    specialty TEXT NOT NULL DEFAULT '',
    workplace TEXT NOT NULL DEFAULT '',
    contacts TEXT NOT NULL DEFAULT '',
    is_favorite INTEGER NOT NULL DEFAULT 0 CHECK (is_favorite IN (0, 1))
);

CREATE INDEX idx_doctors_patient ON doctors (patient_id, id);

COMMIT;
