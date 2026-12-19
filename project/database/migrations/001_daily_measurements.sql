CREATE TABLE IF NOT EXISTS daily_measurements (
    patient_id INTEGER NOT NULL REFERENCES patients(id) ON DELETE CASCADE,
    measurement_type TEXT NOT NULL CHECK (
        measurement_type IN ('water', 'blood_glucose', 'blood_pressure', 'pulse', 'weight', 'sleep')
    ),
    date TEXT NOT NULL,
    value REAL NOT NULL CHECK (value >= 0),
    secondary_value REAL CHECK (secondary_value >= 0),
    CHECK ((measurement_type = 'blood_pressure') = (secondary_value IS NOT NULL)),
    PRIMARY KEY (patient_id, measurement_type, date)
);
