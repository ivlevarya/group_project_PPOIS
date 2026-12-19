BEGIN IMMEDIATE;

-- Historical analyses retain their original date and text result.
ALTER TABLE analyses ADD COLUMN status TEXT NOT NULL DEFAULT 'completed'
    CHECK (status IN ('planned', 'completed'));
ALTER TABLE analyses ADD COLUMN due_date TEXT
    CHECK (status <> 'planned' OR due_date IS NOT NULL);

CREATE INDEX idx_analyses_patient_status ON analyses (patient_id, status);

CREATE TABLE analysis_attachments (
    analysis_id INTEGER PRIMARY KEY REFERENCES analyses(id) ON DELETE CASCADE,
    file_name TEXT NOT NULL CHECK (length(file_name) > 0),
    content BLOB NOT NULL CHECK (typeof(content) = 'blob' AND length(content) > 5)
);

COMMIT;
