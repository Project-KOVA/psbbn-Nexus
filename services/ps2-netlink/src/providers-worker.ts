import { areaFeed } from "./netslum.ts";
import { directory, directoryUrl } from "./directory.ts";
import netslum, { freshForMs } from "./netslum-worker.ts";
import { feeds, type Measurements } from "./feeds.ts";
import { refreshDue, refreshIntervals, type ScheduleRow } from "./refresh.ts";
export { refreshSource } from "./refresh.ts";
import { pools, poolId, region, rewiredEditions } from "./provider-catalog.ts";

type Env = { DB: D1Database };
type Snapshot = {
  source: string; outcome: "success" | "failure"; started_ms: number;
  finished_ms: number; measurements: string | null;
};

export default {
  async scheduled(event: ScheduledController, env: Env) {
    await refreshDue(env.DB);
  },

  async fetch(request: Request, env: Env) {
    const base = await netslum.fetch(request, env);
    if (!base.ok) return base;
    const output = await base.json();
    const url = new URL(request.url);
    const status = url.pathname === "/v1/status";
    const games = url.pathname === "/v1/games";
    const instances = url.pathname === "/v1/servers" && url.searchParams.get("view") === "instances";
    const rows = status ? output.sources : games ? output.games : output.servers;

    const { results } = await env.DB.prepare("SELECT * FROM provider_refresh").all<Snapshot>();
    if (instances) {
      const [areaPool] = rows.splice(0);
      const areas = results.find(row => row.source === "netslum" && row.outcome === "success");
      if (areas?.measurements && new Date(areas.finished_ms).toISOString() === areaPool.fetched_at) {
        const data: Measurements = JSON.parse(areas.measurements);
        for (const area of data.areas.instances ?? []) {
          rows.push({ source: "netslum", provider: "netslum", title: ".hack//fragment", pool_id: areaPool.pool_id,
            source_url: areaFeed, disc_ids: [areaPool.disc_id], freshness: areaPool.freshness,
            fetched_at: areaPool.fetched_at, ...area });
        }
      }
    }
    let socomActivity;
    for (const [source, feed] of Object.entries(feeds)) {
      const saved = results.find(row => row.source === source && row.outcome === "success");
      const failed = results.find(row => row.source === source && row.outcome === "failure");
      const stale = saved && (Date.now() - saved.finished_ms >= freshForMs || (failed && failed.started_ms > saved.started_ms));
      const stamp = {
        source, source_url: feed.url, freshness: saved ? (stale ? "stale" : "fresh") : "unknown",
        fetched_at: saved ? new Date(saved.finished_ms).toISOString() : null,
      };
      if (status) {
        const edition = rewiredEditions.find(([app]) => source === "psrewired-" + app);
        rows.push(edition ? { ...stamp, title: edition[1] } : stamp);
        continue;
      }
      const data: Measurements = saved?.measurements ? JSON.parse(saved.measurements) : {};
      if (source === "socomgg") {
        const report = data["socom-1"];
        const oldPing = report?.last_ping_at && Date.now() - Date.parse(report.last_ping_at) >= freshForMs;
        socomActivity = {
          ...stamp, pool_id: "socomgg:socom-1", scope: "community_title",
          players: null, active_games: null, observed_at: null, ...report,
          freshness: !report ? "unknown" : oldPing ? "stale" : stamp.freshness,
        };
      }
      for (const pool of pools.filter(pool => pool.source === source)) {
        const { instances: names, ...metrics } = data[pool.key] ?? { players: null, freshness: "unknown" };
        if (instances) {
          for (const server of names ?? []) {
            rows.push({ ...stamp, provider: pool.provider, pool_id: poolId(pool), title: pool.title,
              disc_ids: pool.discs, ...server });
          }
          continue;
        }
        for (const disc_id of pool.discs) {
          const key = { disc_id, provider: pool.provider, pool_id: poolId(pool) };
          if (games) {
            rows.push({ ...key, title: pool.title, region: region(disc_id) });
          } else {
            rows.push({ ...key, ...stamp, scope: pool.scope, observed_at: null,
              ...metrics });
          }
        }
      }
    }
    if (status) {
      const schedules = await env.DB.prepare("SELECT * FROM refresh_schedule").all<ScheduleRow>();
      for (const row of rows) {
        const state = schedules.results.find(s => s.source === row.source);
        row.interval_seconds = refreshIntervals[row.source] / 1000;
        row.last_attempt_at = state ? new Date(state.attempt_ms).toISOString() : null;
        row.next_attempt_at = state ? new Date(state.next_ms).toISOString() : null;
        row.consecutive_failures = state?.failures ?? 0;
        row.last_error = state?.last_error ?? null;
      }
    }
    if (!status) {
      if (!instances) {
        for (const [provider, title, discs] of directory) {
          for (const disc_id of discs) {
            const key = { provider, disc_id, pool_id: provider + ":" + disc_id, coverage: "catalog_only",
              ...(provider === "eanation" && { support: "partial" }) };
            rows.push(games ? { ...key, title, region: region(disc_id) } : {
              ...key, source: "ps2online", source_url: directoryUrl, scope: "directory_listing",
              players: null, observed_at: null, fetched_at: null, freshness: "unknown",
            });
          }
        }
        for (const disc_id of ["SCUS_971.34", "SCES_516.18", "SCPS_150.44"]) {
          const key = { provider: "psrewired", disc_id, pool_id: "psrewired:97134", coverage: "title_activity_only" };
          rows.push(games ? { ...key, title: "SOCOM: U.S. Navy SEALs", region: region(disc_id) } : {
            ...key, source: "psrewired", source_url: "https://psrewired.com/servers/97134",
            scope: "edition_reported_online", players: null, fetched_at: null, observed_at: null,
            freshness: "unknown", title_activity: socomActivity,
          });
        }
      }
      const provider = url.searchParams.get("provider");
      const disc = url.searchParams.get("disc_id");
      const selected = rows.filter(row => (!provider || row.provider === provider) &&
        (!disc || (instances ? row.disc_ids.includes(disc) : row.disc_id === disc)));
      if (url.pathname === "/v1/servers" && url.searchParams.get("format") === "ps2") {
        if (instances || !provider || !disc || selected.length !== 1)
          return new Response(null, { status: 400 });
        const row = selected[0].title_activity ?? selected[0];
        const date = row.observed_at ?? row.fetched_at;
        if (!Number.isSafeInteger(row.players) || row.players < 0 || !date)
          return new Response(null, { status: 204 });
        const body = `N1 ${provider} ${disc} ${row.players} ${new Date(date).toISOString()}\n`;
        return new Response(body, { headers: { "Content-Type": "text/plain", "Cache-Control": "no-store" } });
      }
      const cursor = url.searchParams.get("cursor") ?? "0";
      const start = Number(cursor);
      if (!/^(0|[1-9]\d*)$/.test(cursor) || !Number.isSafeInteger(start) || start > selected.length) {
        return Response.json({ error: "invalid_cursor" }, { status: 400 });
      }
      const end = start + (instances ? 24 : 64);
      output[games ? "games" : "servers"] = selected.slice(start, end);
      output.next_cursor = end < selected.length ? String(end) : null;
    }
    return Response.json(output, { headers: { "Cache-Control": "no-store" } });
  },
};
