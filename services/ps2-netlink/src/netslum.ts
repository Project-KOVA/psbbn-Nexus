// The pinned upstream endpoint and consumer are recorded in PROVIDERS.md.
export const areaFeed = "https://fragment.psrewired.com/api/areaservers";

export function countAreas(areas: unknown) {
  if (!Array.isArray(areas)) {
    throw new Error("Expected NetSlum's list of online areas");
  }

  let players = 0;
  for (const [index, area] of areas.entries()) {
    const count = area?.currentPlayerCount;
    if (typeof area?.name !== "string" || !area.name.trim() || area.name.length > 160 ||
        !Number.isInteger(count) || count < 0 || count > 65535) {
      throw new Error(`Invalid NetSlum area at row ${index + 1}`);
    }
    players += count;
  }

  return { players, advertised_servers: areas.length };
}

export function netslumReplayRoutes(areas: unknown) {
  return netslumRoutes("replay", countAreas(areas));
}

export function netslumRoutes(
  mode: "replay" | "provider",
  counts: { players: number | null; advertised_servers: number | null },
  snapshot?: { fetched_at: string | null; freshness: "unknown" | "fresh" | "stale" },
): Map<string, object> {
  const envelope = { version: 1, mode };
  const edition = {
    disc_id: "SLPS_255.27",
    provider: "netslum",
    pool_id: "netslum:fragment:areas",
  };
  return new Map<string, object>([
    ["/v1/status", { ...envelope, status: "ok", ...(snapshot && { sources: [{ source: "netslum", ...snapshot }] }) }],
    ["/v1/games", { ...envelope, games: [
      { ...edition, title: ".hack//fragment", region: "NTSC-J" },
    ] }],
    ["/v1/servers", { ...envelope, servers: [{
      ...edition,
      source: "netslum",
      scope: "area_servers",
      observed_at: null,
      ...counts,
      ...snapshot,
    }] }],
  ]);
}
