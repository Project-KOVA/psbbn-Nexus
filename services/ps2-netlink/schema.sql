CREATE TABLE IF NOT EXISTS netslum_refresh (
  outcome TEXT PRIMARY KEY CHECK (outcome IN ('success', 'failure')),
  started_ms INTEGER NOT NULL,
  finished_ms INTEGER NOT NULL,
  players INTEGER,
  advertised_servers INTEGER
);

CREATE TABLE IF NOT EXISTS provider_refresh (
  source TEXT NOT NULL,
  outcome TEXT NOT NULL CHECK (outcome IN ('success', 'failure')),
  started_ms INTEGER NOT NULL,
  finished_ms INTEGER NOT NULL,
  measurements TEXT,
  PRIMARY KEY (source, outcome)
);

CREATE TABLE IF NOT EXISTS refresh_schedule (
  source TEXT PRIMARY KEY,
  attempt_ms INTEGER NOT NULL,
  next_ms INTEGER NOT NULL,
  failures INTEGER NOT NULL DEFAULT 0,
  last_error TEXT
);
