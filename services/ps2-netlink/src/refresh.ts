import { areaFeed, countAreas } from "./netslum.ts";
import { feeds, type Measurements } from "./feeds.ts";

const minute = 60_000;
const maxBackoff = 6 * 60 * minute;
export const refreshIntervals: Record<string, number> = { netslum: 5 * minute };
for (const [source, feed] of Object.entries(feeds)) {
  refreshIntervals[source] = (feed.format === "html" ? 10 : 5) * minute;
}

export type ScheduleRow = {
  source: string; attempt_ms: number; next_ms: number; failures: number; last_error: string | null;
};

class UpstreamHttpError extends Error {
  status: number;
  retryAfter: string | null;
  constructor(response: Response) {
    super(`HTTP ${response.status}`);
    this.status = response.status;
    this.retryAfter = response.headers.get("Retry-After");
  }
}

async function readBody(response: Response, format: "json" | "html", maxBytes: number) {
  if (!response.ok) {
    await response.body?.cancel().catch(() => {});
    throw new UpstreamHttpError(response);
  }
  if (!response.body ||
      !response.headers.get("Content-Type")?.toLowerCase().includes(format === "json" ? "application/json" : "text/html")) {
    await response.body?.cancel().catch(() => {});
    throw new Error(`Unexpected provider response (HTTP ${response.status})`);
  }
  const reader = response.body.getReader();
  const decoder = new TextDecoder();
  let body = "";
  let bytes = 0;
  while (true) {
    const { value, done } = await reader.read();
    if (done) break;
    bytes += value.byteLength;
    if (bytes > maxBytes) {
      await reader.cancel();
      throw new Error("Provider response exceeded its size limit");
    }
    body += decoder.decode(value, { stream: true });
  }
  return body + decoder.decode();
}

async function collect(source: string, readFeed: typeof fetch): Promise<Measurements> {
  if (source === "netslum") {
    const response = await readFeed(areaFeed, { headers: { Accept: "application/json" },
      redirect: "manual", signal: AbortSignal.timeout(10_000) });
    const areas = JSON.parse(await readBody(response, "json", 64 * 1024));
    const totals = countAreas(areas);
    return { areas: { ...totals, instances: areas.map((area: { name: string; currentPlayerCount: number }) =>
      ({ name: area.name, players: area.currentPlayerCount })) } };
  }
  const feed = feeds[source];
  const response = await readFeed(feed.url, {
    headers: { Accept: feed.format === "json" ? "application/json" : "text/html" },
    method: feed.post ? "POST" : "GET",
    body: feed.post ? new URLSearchParams({ s: "" }) : undefined,
    redirect: "manual", signal: AbortSignal.timeout(12_000),
  });
  return feed.read(await readBody(response, feed.format, 512 * 1024));
}

function snapshotWrites(db: D1Database, source: string, started: number, finished: number,
    data: Measurements | null, claimed: boolean) {
  const guard = claimed ? " WHERE EXISTS (SELECT 1 FROM refresh_schedule WHERE source = ? AND attempt_ms = ?)" : " WHERE 1";
  const owner = claimed ? [source, started] : [];
  const outcome = data === null ? "failure" : "success";
  const writes = [];
  if (source === "netslum") {
    writes.push(db.prepare(`
      INSERT INTO netslum_refresh (outcome, started_ms, finished_ms, players, advertised_servers)
      SELECT ?, ?, ?, ?, ? ${guard}
      ON CONFLICT(outcome) DO UPDATE SET started_ms = excluded.started_ms, finished_ms = excluded.finished_ms,
        players = excluded.players, advertised_servers = excluded.advertised_servers
      WHERE excluded.started_ms > netslum_refresh.started_ms
    `).bind(outcome, started, finished, data?.areas.players ?? null, data?.areas.advertised_servers ?? null, ...owner));
  }
  writes.push(db.prepare(`
    INSERT INTO provider_refresh (source, outcome, started_ms, finished_ms, measurements)
    SELECT ?, ?, ?, ?, ? ${guard}
    ON CONFLICT(source, outcome) DO UPDATE SET started_ms = excluded.started_ms,
      finished_ms = excluded.finished_ms, measurements = excluded.measurements
    WHERE excluded.started_ms > provider_refresh.started_ms
  `).bind(source, outcome, started, finished, data === null ? null : JSON.stringify(data), ...owner));
  return writes;
}

function retryAt(error: unknown, finished: number, interval: number, failures: number) {
  let delay = Math.min(maxBackoff, interval * 2 ** Math.min(failures - 1, 12));
  if (error instanceof UpstreamHttpError) {
    if ([401, 403].includes(error.status)) delay = maxBackoff;
    const value = error.retryAfter?.trim();
    if (value && [429, 503].includes(error.status)) {
      const deadline = /^\d+$/.test(value) ? finished + Number(value) * 1000 : Date.parse(value);
      if (!Number.isNaN(deadline)) return Math.min(8.64e15, Math.max(finished + delay, deadline));
    }
  }
  return finished + delay;
}

async function refresh(db: D1Database, source: string, started: number, readFeed: typeof fetch,
    now: () => number, claim?: ScheduleRow) {
  let data: Measurements | null = null;
  let error: unknown;
  try {
    data = await collect(source, readFeed);
  } catch (cause) {
    error = cause;
  }
  const finished = now();
  const writes = snapshotWrites(db, source, started, finished, data, Boolean(claim));
  if (!claim) {
    await db.batch(writes);
    if (data === null) throw error;
    return;
  }
  const failures = data === null ? claim.failures + 1 : 0;
  const interval = refreshIntervals[source];
  const next = failures ? retryAt(error, finished, interval, failures) : finished + interval;
  const reason = error instanceof UpstreamHttpError ? error.message :
    error instanceof Error && ["TimeoutError", "AbortError"].includes(error.name) ? "timeout" : "fetch_or_validation";
  await db.batch([...writes, db.prepare(`
    UPDATE refresh_schedule SET next_ms = ?, failures = ?, last_error = ?
    WHERE source = ? AND attempt_ms = ?
  `).bind(next, failures, failures ? reason : null, source, started)]);
}

// Direct single-source checks also use the same snapshot validation and storage.
export function refreshSource(db: D1Database, source: string, started: number, readFeed = fetch) {
  return refresh(db, source, started, readFeed, Date.now);
}

export async function refreshDue(db: D1Database, sources?: string[],
    readFeed = fetch, now = Date.now) {
  if (!sources) {
    // Limit new edition pages per tick. Oldest due first also drains a cold start.
    const { results } = await db.prepare("SELECT source, next_ms FROM refresh_schedule").all<ScheduleRow>();
    const deadlines = new Map(results.map(row => [row.source, row.next_ms]));
    const all = Object.keys(refreshIntervals);
    const current = now();
    const due = all.filter(s => s.startsWith("psrewired-") && (deadlines.get(s) ?? 0) <= current);
    due.sort((a, b) => (deadlines.get(a) ?? 0) - (deadlines.get(b) ?? 0));
    sources = [...all.filter(s => !s.startsWith("psrewired-")), ...due.slice(0, 2)];
  }
  async function attempt(source: string) {
    const started = now();
    // A crashed collector becomes eligible again when its two-minute lease expires.
    const claim = await db.prepare(`
      INSERT INTO refresh_schedule (source, attempt_ms, next_ms) VALUES (?, ?, ?)
      ON CONFLICT(source) DO UPDATE SET attempt_ms = excluded.attempt_ms, next_ms = excluded.next_ms
      WHERE refresh_schedule.next_ms <= excluded.attempt_ms
      RETURNING *
    `).bind(source, started, started + 2 * minute).first<ScheduleRow>();
    if (claim) await refresh(db, source, started, readFeed, now, claim);
  }
  const errors = [];
  for (let i = 0; i < sources.length; i += 3) {
    const group = await Promise.allSettled(sources.slice(i, i + 3).map(attempt));
    for (const result of group) if (result.status === "rejected") errors.push(result.reason);
  }
  if (errors.length) throw new AggregateError(errors, "Could not persist one or more NetLink refreshes");
}
