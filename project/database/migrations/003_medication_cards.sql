BEGIN IMMEDIATE;

-- Existing courses keep their dates. An empty end_date represents ongoing intake.
ALTER TABLE medications ADD COLUMN meal_relation TEXT NOT NULL DEFAULT 'independent'
    CHECK (meal_relation IN ('fasting', 'before_meal', 'with_meal', 'after_meal', 'independent'));

-- These are daily times. The legacy weekday schedules keep their existing meaning.
CREATE TABLE medication_intake_times (
    medication_id INTEGER NOT NULL REFERENCES medications(id) ON DELETE CASCADE,
    intake_time TEXT NOT NULL CHECK (
        intake_time GLOB '[0-2][0-9]:[0-5][0-9]' AND intake_time <= '23:59'
    ),
    PRIMARY KEY (medication_id, intake_time)
);

COMMIT;
