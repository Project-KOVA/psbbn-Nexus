import assert from "node:assert/strict";
import test, { type TestContext } from "node:test";
import { DatabaseSync } from "node:sqlite";
import { readFileSync } from "node:fs";
import worker, { refreshSource } from "./providers-worker.ts";
import { feeds } from "./feeds.ts";
import { refreshDue, refreshIntervals } from "./refresh.ts";

test("board adapters keep unknown, zero, hourly logins and platform counts distinct", () => {
  const table = (rows: string[][]) => "<table>" + rows.map(row =>
    "<tr>" + row.map(c => "<td>" + c + "</td>").join("") + "</tr>").join("") + "</table>";
  const board = table([["Game", "Online", "Rooms", "Total<br>Logins<br>(Last Hour)"],
    ["Area 51", "?", "0", "11"], ["Total", "0", "0", "11"]]);
  assert.deepEqual(feeds.ps2online.read(board)["Area 51"], { players: null, rooms: 0, logins_last_hour: 11 });
  assert.throws(() => feeds.ps2online.read(board.replace("<td>Total</td>", "<td>broken</td>")));
  const swbf = table([["Server Name", "Number of Players", "Platform"],
    ["One", "0", "PS2"], ["Two", "2", "2PS"], ["Three", "9", "PC"]]);
  const result = feeds.swbfspy.read(swbf + "<h1>3 SERVERS AVAILABLE</h1>");
  assert.deepEqual(result.PS2, { players: 0, advertised_servers: 1, instances: [{name: "One", players: 0}] });
  assert.deepEqual(result["2PS"], { players: 2, advertised_servers: 1, instances: [{name: "Two", players: 2}] });
  assert.deepEqual(feeds.openspy.read('[{"gamename":"mclub3pc","players":20,"servers":5}]'), {});
});

function testDatabase(t: TestContext) {
  const sqlite = new DatabaseSync(":memory:");
  t.after(() => sqlite.close());
  sqlite.exec(readFileSync(new URL("../schema.sql", import.meta.url), "utf8"));
  return { prepare(sql: string) {
    const statement = sqlite.prepare(sql);
    return { all: () => ({ results: statement.all() }), bind: (...args) => ({
      run: () => statement.run(...args), first: () => statement.get(...args) ?? null,
    }) };
  }, batch(statements) {
    sqlite.exec("BEGIN");
    try {
      for (const statement of statements) statement.run();
      sqlite.exec("COMMIT");
    } catch (error) {
      sqlite.exec("ROLLBACK");
      throw error;
    }
  } };
}

test("provider snapshots survive individual failures and filtered pages stay bounded", async t => {
  const db = testDatabase(t);
  const get = (path: string) => worker.fetch(new Request("http://localhost/v1/" + path), { DB: db });
  const sample = async () => Response.json({ success: true, data: [{ id: 1, players: 4 }] });
  await refreshSource(db, "savemgo", 1, sample);
  await assert.rejects(refreshSource(db, "savemgo", 2, async () => Response.json({ success: false })));
  await refreshSource(db, "sandstorm", 3, async () => Response.json({ ingame: 0 }));
  const { servers } = await (await get("servers?provider=savemgo")).json();
  assert.equal(servers.length, 2);
  assert.equal(servers[0].pool_id, servers[1].pool_id);
  assert.equal(servers[0].players, 4);
  assert.equal(servers[0].freshness, "stale");
  const { servers: [world] } = await (await get("servers?disc_id=SLUS_207.44")).json();
  assert.equal(world.players, 0);
  assert.equal(world.freshness, "fresh");
  const native = await get("servers?provider=sandstorm&disc_id=SLUS_207.44&format=ps2");
  assert.equal(await native.text(), `N1 sandstorm SLUS_207.44 0 ${world.fetched_at}\n`);
  assert.equal((await get("servers?provider=sandstorm&format=ps2")).status, 400);
  const areas = async () => Response.json([{ name: "Area One", currentPlayerCount: 0 }]);
  await refreshSource(db, "netslum", 1, areas);
  await assert.rejects(refreshSource(db, "netslum", 2, async () => Response.json([{}])));
  const named = await (await get("servers?view=instances&provider=netslum")).json();
  assert.deepEqual(named.servers.map(row => [row.name, row.players, row.freshness]), [["Area One", 0, "stale"]]);
  const fifa = await (await get("servers?disc_id=SLUS_212.80")).json();
  assert.equal(fifa.servers[0].support, "partial");
  assert.equal(fifa.servers[0].players, null);
  const edition = feeds["psrewired-10124"];
  const html = '<meta property="og:title" content="Server status for My Street Online NTSC">' +
    '<meta property="og:description" content="There is currently 1 person playing My Street Online NTSC">';
  assert.equal(edition.read(html)["10124"].players, 1);
  assert.throws(() => edition.read(html.replace("NTSC", "PAL")));
  const now = new Date().toISOString();
  const socom = { playersOnline: 2, activeGames: 1, serverOnline: true, timestamp: now, lastPing: now };
  await refreshSource(db, "socomgg", 1, async () => Response.json(socom));
  const socomEdition = async () => (await (await get("servers?disc_id=SCUS_971.34")).json()).servers[0];
  const original = await socomEdition();
  assert.equal(original.coverage, "title_activity_only");
  assert.equal(original.players, null);
  assert.equal(original.title_activity.players, 2);
  assert.equal(original.title_activity.freshness, "fresh");
  assert.equal(original.title_activity.observed_at, now);
  await refreshSource(db, "socomgg", 2, async () => Response.json({ ...socom, lastPing: "2000-01-01T00:00:00Z" }));
  assert.equal((await socomEdition()).title_activity.freshness, "stale");
  await refreshSource(db, "socomgg", 3, async () => Response.json({ serverOnline: false, playersOnline: 0 }));
  assert.equal((await socomEdition()).title_activity.players, null);
  const sequel = await (await get("servers?disc_id=SCUS_972.75")).json();
  assert.equal(sequel.servers[0].title_activity, undefined);
  for (const route of ["games", "servers"]) {
    const keys = new Set<string>();
    let cursor = "0";
    do {
      const response = await get(route + "?cursor=" + cursor);
      const body = await response.text();
      assert.ok(Buffer.byteLength(body) <= 32768);
      const page = JSON.parse(body);
      assert.ok(page[route].length <= 64);
      for (const row of page[route]) {
        const key = row.provider + ":" + row.disc_id;
        assert.ok(!keys.has(key), key);
        keys.add(key);
      }
      cursor = page.next_cursor;
    } while (cursor);
    assert.ok(keys.size > 64);
  }
  assert.equal((await get("games?cursor=-1")).status, 400);
});

test("provider schedules isolate failures, honor retry deadlines and recover cached counts", async t => {
  const db = testDatabase(t);
  const start = Math.floor(Date.now() / 1000) * 1000;
  let time = start;
  const minute = 60_000;
  const seen = new Map<string, number>();
  const deadline = new Date(start + 45 * minute).toUTCString();
  async function upstream(url: string) {
    seen.set(url, (seen.get(url) ?? 0) + 1);
    if (url === feeds.sandstorm.url) {
      if (time === start) return Response.json({ ingame: 3 });
      if (time < start + 35 * minute) return new Response(null, { status: 429, headers: { "Retry-After": "1800" } });
      return Response.json({ ingame: 0 });
    }
    if (url === feeds.bf2mc.url) return new Response(null, { status: 503, headers: { "Retry-After": deadline } });
    if (url === feeds.psrewired.url) return new Response(null, { status: 403 });
    if (url === feeds.savemgo.url) throw new DOMException("timed out", "TimeoutError");
    if (url === feeds.socomgg.url) return Response.json({ serverOnline: false });
    return Response.json({ invalid: true });
  }
  const tick = () => refreshDue(db, undefined, upstream, () => time);
  const get = async (route: string) => (await worker.fetch(new Request("http://localhost/v1/" + route), { DB: db })).json();
  const status = async () => Object.fromEntries((await get("status")).sources.map(row => [row.source, row]));
  const world = async () => (await get("servers?provider=sandstorm")).servers[0];
  await Promise.all([tick(), tick()]);
  assert.equal(seen.size, 11);
  assert.deepEqual([...seen.values()], Array(seen.size).fill(1));
  const first = await status();
  assert.equal(Object.keys(first).length, Object.keys(refreshIntervals).length);
  for (const [source, row] of Object.entries(first)) {
    if (row.last_attempt_at !== null) assert.equal(Date.parse(row.last_attempt_at), start);
    assert.equal(row.interval_seconds * 1000, refreshIntervals[source]);
  }
  assert.equal(first.netslum.freshness, "unknown");
  assert.equal(first.savemgo.last_error, "timeout");
  assert.equal(Date.parse(first.bf2mc.next_attempt_at), Date.parse(deadline));
  assert.equal(Date.parse(first.psrewired.next_attempt_at), start + 360 * minute);
  time += 5 * minute;
  await tick();
  const second = await status();
  assert.equal(second.sandstorm.last_error, "HTTP 429");
  assert.equal(Date.parse(second.sandstorm.next_attempt_at), start + 35 * minute);
  assert.equal(second.socomgg.consecutive_failures, 0);
  assert.equal(second.netslum.consecutive_failures, 2);
  assert.equal(Date.parse(second.netslum.next_attempt_at), time + 10 * minute);
  assert.equal(seen.get(feeds.ps2online.url), 1);
  const stale = await world();
  assert.equal(stale.players, 3);
  assert.equal(stale.freshness, "stale");
  assert.equal(Date.parse(stale.fetched_at), start);
  time = start + 34 * minute;
  await tick();
  assert.equal(seen.get(feeds.sandstorm.url), 2);
  time += minute;
  await tick();
  const recovered = (await status()).sandstorm;
  assert.equal(recovered.consecutive_failures, 0);
  assert.equal(recovered.last_error, null);
  assert.equal(Date.parse(recovered.next_attempt_at), time + 5 * minute);
  assert.equal((await world()).players, 0);
  assert.equal((await world()).freshness, "fresh");
});

test("expired refresh owners cannot overwrite a newer result or retry schedule", async t => {
  const db = testDatabase(t);
  let time = Date.now();
  const inflight = Promise.withResolvers<void>();
  const late = Promise.withResolvers<Response>();
  const pending = refreshDue(db, ["netslum"], () => {
    inflight.resolve();
    return late.promise;
  }, () => time);
  await inflight.promise;
  time += 120_001;
  await refreshDue(db, ["netslum"], async () => Response.json([]), () => time);
  late.resolve(new Response(null, { status: 403 }));
  await pending;
  const snapshots = db.prepare("SELECT * FROM netslum_refresh").all().results;
  assert.deepEqual(snapshots.map(row => [row.outcome, row.players]), [["success", 0]]);
  const [schedule] = db.prepare("SELECT * FROM refresh_schedule").all().results;
  assert.equal(schedule.failures, 0);
  assert.equal(schedule.next_ms, time + 300_000);
});
