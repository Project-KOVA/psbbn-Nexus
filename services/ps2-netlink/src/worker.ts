const fixture = {
  version: 1,
  mode: "fixture",
};

const editions = [
  { disc_id: "SLUS_999.90", region: "NTSC-U", players: 0 },
  { disc_id: "SLES_999.90", region: "PAL", players: null },
];

const provider = "sample-provider";
const observedAt = "2026-11-28T15:00:00Z";

const routes = new Map<string, object>([
  ["/v1/status", { ...fixture, status: "ok" }],
  ["/v1/games", {
    ...fixture,
    games: editions.map(({ disc_id, region }) => ({
      disc_id,
      region,
      title: "Sample Game",
      provider,
    })),
  }],
  ["/v1/servers", {
    ...fixture,
    servers: editions.map(({ disc_id, players }) => ({
      disc_id,
      provider,
      observed_at: observedAt,
      players,
    })),
  }],
]);

export function createWorker(routes: ReadonlyMap<string, object>) {
  return {
    fetch(request: Request): Response {
      const payload = routes.get(new URL(request.url).pathname);
      if (!payload) {
        return Response.json({ error: "not_found" }, { status: 404 });
      }
      if (request.method !== "GET") {
        return Response.json({ error: "method_not_allowed" }, {
          status: 405,
          headers: { Allow: "GET" },
        });
      }

      return Response.json(payload, { headers: { "Cache-Control": "no-store" } });
    },
  };
}

export default createWorker(routes);
