import assert from "node:assert/strict";
import test from "node:test";
import worker, { createWorker } from "./worker.ts";
import { netslumReplayRoutes } from "./netslum.ts";
import { readFileSync } from "node:fs";
import { DatabaseSync } from "node:sqlite";
import providerWorker, { refreshNetSlum } from "./netslum-worker.ts";

test("the three GET routes return bounded, versioned fixture JSON", async () => {
  const [status, games, servers] = await Promise.all(
    ["status", "games", "servers"].map(async (route) => {
      const response = worker.fetch(new Request(`http://localhost/v1/${route}`));
      assert.equal(response.status, 200);
      assert.match(response.headers.get("Content-Type") ?? "", /^application\/json/);
      const body = await response.text();
      assert.ok(Buffer.byteLength(body) <= 32 * 1024);

      const payload = JSON.parse(body);
      assert.equal(payload.version, 1);
      assert.equal(payload.mode, "fixture");
      return payload;
    }),
  );

  assert.equal(status.status, "ok");
  assert.ok(games.games.length <= 64);
  assert.ok(servers.servers.length <= 64);
  assert.deepEqual(
    games.games.map(({ disc_id, region }) => [disc_id, region]),
    [["SLUS_999.90", "NTSC-U"], ["SLES_999.90", "PAL"]],
  );

  const activity = new Map(
    servers.servers.map((entry) => [`${entry.disc_id}:${entry.provider}`, entry]),
  );
  assert.equal(activity.size, games.games.length);
  const [northAmerica, europe] = games.games.map(({ disc_id, provider }) =>
    activity.get(`${disc_id}:${provider}`),
  );
  assert.equal(northAmerica.players, 0);
  assert.equal(europe.players, null);
  assert.equal(northAmerica.observed_at, "2026-11-28T15:00:00Z");
  assert.equal(europe.observed_at, northAmerica.observed_at);
});

test("unknown paths and unsupported methods return HTTP errors", () => {
  assert.equal(worker.fetch(new Request("http://localhost/v1/missing")).status, 404);
  const post = worker.fetch(new Request("http://localhost/v1/games", { method: "POST" }));
  assert.equal(post.status, 405);
  assert.equal(post.headers.get("Allow"), "GET");
});

test("NetSlum replay reports area occupancy and preserves measured zero", async () => {
  for (const counts of [[2, 0, 1], [0], []]) {
    const areas = counts.map((count, i) => ({ name: `Area ${i}`, currentPlayerCount: count }));
    const replay = createWorker(netslumReplayRoutes(areas));
    const response = replay.fetch(new Request("http://localhost/v1/servers"));
    const { mode, servers: [row] } = await response.json();
    assert.equal(mode, "replay");
    assert.equal(row.scope, "area_servers");
    assert.equal(row.players, counts.reduce((sum, count) => sum + count, 0));
    assert.equal(row.advertised_servers, counts.length);
    assert.equal(row.observed_at, null);
  }
});

test("NetSlum rejects incomplete and invalid snapshots before serving them", () => {
  assert.throws(() => netslumReplayRoutes({}), /list of online areas/);
  for (const count of [undefined, null, -1, 0.5, "2", 65536]) {
    assert.throws(() => netslumReplayRoutes([
      { name: "First", currentPlayerCount: 1 }, { name: "Second", currentPlayerCount: count },
    ]), /row 2/);
  }
});

test("provider reads retain the last good snapshot through failures and out-of-order completions", async t => {
  const sqlite = new DatabaseSync(":memory:");
  t.after(() => sqlite.close());
  sqlite.exec(readFileSync(new URL("../schema.sql", import.meta.url), "utf8"));
  const db = {
    batch(statements) { for (const statement of statements) statement.run(); },
    prepare(sql: string) {
      const statement = sqlite.prepare(sql);
      return {
        bind: (...args) => ({ run: () => statement.run(...args) }),
        all: () => ({ results: statement.all() }),
      };
    },
  };
  const servers = async () => {
    const req = new Request("http://localhost/v1/servers");
    const res = await providerWorker.fetch(req, { DB: db });
    const payload = await res.json();
    assert.equal(payload.mode, "provider");
    return payload.servers[0];
  };
  const sample = (count: number) => async () =>
    Response.json([{ name: "Area", currentPlayerCount: count }]);
  assert.equal((await servers()).players, null);
  await refreshNetSlum(db, 2, sample(3));
  const first = await servers();
  assert.equal(first.freshness, "fresh");
  assert.equal(first.players, 3);
  assert.equal(first.observed_at, null);
  await assert.rejects(refreshNetSlum(db, 3, async () => new Response(null, { status: 429 })));
  assert.deepEqual(await servers(), { ...first, freshness: "stale" });
  await refreshNetSlum(db, 1, sample(0));
  assert.deepEqual(await servers(), { ...first, freshness: "stale" });
  await refreshNetSlum(db, 4, sample(0));
  assert.equal((await servers()).players, 0);
  assert.equal((await servers()).freshness, "fresh");
  sqlite.exec("UPDATE netslum_refresh SET finished_ms = 0 WHERE outcome = 'success'");
  assert.equal((await servers()).freshness, "stale");
});
