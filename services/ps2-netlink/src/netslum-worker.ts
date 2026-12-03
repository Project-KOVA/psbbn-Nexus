import { netslumRoutes } from "./netslum.ts";
import { refreshDue, refreshSource } from "./refresh.ts";
import { createWorker } from "./worker.ts";

type Env = { DB: D1Database };
type Refresh = {
  outcome: "success" | "failure";
  started_ms: number;
  finished_ms: number;
  players: number | null;
  advertised_servers: number | null;
};

export function refreshNetSlum(db: D1Database, started: number, readFeed = fetch) {
  return refreshSource(db, "netslum", started, readFeed);
}

export const freshForMs = 15 * 60 * 1000;

export default {
  async scheduled(event: ScheduledController, env: Env) {
    await refreshDue(env.DB, ["netslum"]);
  },
  async fetch(request: Request, env: Env) {
    const { results } = await env.DB.prepare("SELECT * FROM netslum_refresh").all<Refresh>();
    const saved = results.find(row => row.outcome === "success");
    const failed = results.find(row => row.outcome === "failure");
    const stale = saved && (Date.now() - saved.finished_ms >= freshForMs ||
      (failed && failed.started_ms > saved.started_ms));
    const routes = netslumRoutes("provider", {
      players: saved?.players ?? null,
      advertised_servers: saved?.advertised_servers ?? null,
    }, {
      fetched_at: saved ? new Date(saved.finished_ms).toISOString() : null,
      freshness: saved ? (stale ? "stale" : "fresh") : "unknown",
    });
    return createWorker(routes).fetch(request);
  },
};
