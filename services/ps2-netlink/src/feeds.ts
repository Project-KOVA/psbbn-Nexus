import { pools, rewiredEditions } from "./provider-catalog.ts";

export type Activity = {
  instances?: { name: string; players: number | null; capacity?: number }[];
  players: number | null;
  rooms?: number | null;
  advertised_servers?: number | null;
  logins_last_hour?: number | null;
  occupied_slots?: number;
  capacity?: number;
  active_games?: number;
  observed_at?: string | null;
  last_ping_at?: string;
};
export type Measurements = Record<string, Activity>;
type Feed = { url: string; format: "html" | "json"; read: (body: string) => Measurements; post?: boolean };

function count(value: unknown): number {
  if (typeof value !== "number" || !Number.isSafeInteger(value) || value < 0) {
    throw new Error("Invalid provider count");
  }
  return value;
}

function boardCount(text: string) {
  if (text === "?") return null;
  if (!/^\d+$/.test(text)) throw new Error("Invalid status-board count");
  return count(Number(text));
}

function cells(row: string) {
  return Array.from(row.matchAll(/<t[dh]\b[^>]*>([\s\S]*?)<\/t[dh]>/gi), ([, cell]) =>
    cell.replace(/<br\s*\/?\s*>/gi, " ").replace(/<[^>]+>/g, "")
      .replace(/&amp;/gi, "&").replace(/&#39;|&apos;/gi, "'").replace(/\s+/g, " ").trim());
}

function tableRows(html: string) {
  return Array.from(html.matchAll(/<tr\b[^>]*>([\s\S]*?)<\/tr>/gi), match => cells(match[1]));
}

function communityBoard(html: string): Measurements {
  const tables = html.match(/<table\b[^>]*>[\s\S]*?<\/table>/gi) ?? [];
  const rows = tables.map(tableRows).find(rows => rows[0]?.join("|") === "Game|Online|Rooms|Total Logins (Last Hour)");
  if (!rows || rows.at(-1)?.[0] !== "Total" || rows.length < 3) throw new Error("Incomplete PS2Online table");
  const expected = new Set(pools.filter(pool => pool.source === "ps2online").map(pool => pool.key));
  const result: Measurements = {};
  for (const [title, players, rooms, logins] of rows.slice(1, -1)) {
    if (!expected.has(title)) continue;
    if (Object.hasOwn(result, title)) throw new Error("Duplicate PS2Online row");
    result[title] = { players: boardCount(players), rooms: boardCount(rooms), logins_last_hour: boardCount(logins) };
  }
  if (!Object.keys(result).length) throw new Error("No recognized PS2Online titles");
  return result;
}

function editionPage(app: string, label: string) {
  return (html: string): Measurements => {
    if (!html.includes(`<meta property="og:title" content="Server status for ${label}"`)) {
      throw new Error("Wrong PS Rewired edition");
    }
    const report = html.match(/<meta property="og:description" content="There (?:are|is) currently (\d+) (?:people|person) playing ([^"]+)"/);
    if (!report || report[2] !== label) throw new Error("Missing edition count");
    return { [app]: { players: boardCount(report[1]) } };
  };
}

function battlefield(html: string): Measurements {
  const online = html.match(/<span>(\d+)<\/span>\s*Players Online/i);
  const section = html.match(/<section id="servers">([\s\S]*?)<\/section>/i)?.[1];
  if (!online || !section?.includes("id='server_list'")) throw new Error("Incomplete BF2MC board");
  const cards = section.split("class='server'>").slice(1);
  if (cards.length !== (section.match(/class='server'/g)?.length ?? 0)) throw new Error("Incomplete BF2MC card");
  const instances = cards.map(card => {
    const name = card.match(/class='server_name'>([^<]+)</)?.[1].trim();
    const slots = card.match(/class='players'>\s*(\d+)\/(\d+)\s*</);
    if (!name || name.length > 160 || !slots) throw new Error("Incomplete BF2MC server");
    const players = count(Number(slots[1]));
    const capacity = count(Number(slots[2]));
    if (players > capacity) throw new Error("Invalid BF2MC occupancy");
    return { name, players, capacity };
  });
  let capacity = 0;
  let occupied = 0;
  for (const server of instances) {
    occupied += server.players;
    capacity += server.capacity;
  }
  return { bf2mc: { players: boardCount(online[1]), advertised_servers: instances.length, occupied_slots: occupied, capacity, instances } };
}

function openspy(body: string): Measurements {
  const data = JSON.parse(body);
  if (!Array.isArray(data) || !data.every(row => typeof row?.gamename === "string")) throw new Error("Invalid OpenSpy summary");
  const matches = data.filter(row => row.gamename === "mclub3ps2");
  if (matches.length > 1) throw new Error("Duplicate OpenSpy game ID");
  if (!matches.length) return {};
  return { mclub3ps2: { players: count(matches[0].players), advertised_servers: count(matches[0].servers) } };
}

function metalGear(body: string): Measurements {
  const { success, data } = JSON.parse(body);
  if (success !== true || !Array.isArray(data) || data.some(row => row?.id == null) ||
      new Set(data.map(row => row.id)).size !== data.length) {
    throw new Error("Invalid SaveMGO lobby list");
  }
  let players = 0;
  for (const row of data) players += count(row.players);
  return { mgo1: { players: count(players) } };
}

function battlefront(html: string): Measurements {
  const table = html.match(/<table\b[^>]*>[\s\S]*?<\/table>/i);
  const total = html.match(/<h1>\s*(\d+) SERVERS AVAILABLE\s*<\/h1>/i);
  const [header, ...rows] = tableRows(table?.[0] ?? "");
  if (!total || header?.join("|") !== "Server Name|Number of Players|Platform" || rows.length !== Number(total[1])) {
    throw new Error("Incomplete SWBFSpy server table");
  }
  if (rows.some(row => row.length !== 3 || !row[2])) throw new Error("Invalid SWBFSpy row");
  const result: Measurements = {};
  for (const platform of ["PS2", "2PS"]) {
    const matching = rows.filter(row => row[2] === platform);
    if (matching.some(([name]) => !name || name.length > 160)) throw new Error("Invalid SWBFSpy server name");
    const counts = matching.map(row => boardCount(row[1]));
    result[platform] = {
      players: counts.includes(null) ? null : counts.reduce<number>((sum, n) => sum + (n ?? 0), 0),
      advertised_servers: matching.length,
      instances: matching.map(([name], index) => ({ name, players: counts[index] })),
    };
  }
  return result;
}

function socomCommunity(body: string): Measurements {
  const { serverOnline, playersOnline, activeGames, lastPing, timestamp } = JSON.parse(body);
  if (typeof serverOnline !== "boolean") throw new Error("Missing SOCOM.GG tracker status");
  if (!serverOnline) return {};
  for (const time of [lastPing, timestamp]) {
    if (typeof time !== "string" || !time.endsWith("Z") || !Number.isFinite(Date.parse(time))) {
      throw new Error("Invalid SOCOM.GG timestamp");
    }
  }
  return { "socom-1": {
    players: count(playersOnline), active_games: count(activeGames),
    observed_at: new Date(timestamp).toISOString(), last_ping_at: new Date(lastPing).toISOString(),
  } };
}

export const feeds: Record<string, Feed> = {
  socomgg: { url: "https://www.socom.gg/api/status?game=socom-1", format: "json", read: socomCommunity },
  ps2online: { url: "https://www.ps2online.com/", format: "html", read: communityBoard },
  psrewired: { url: "https://psrewired.com/servers/10472", format: "html", read: editionPage("10472", "SOCOM II NTSC") },
  bf2mc: { url: "https://bf2mc.com/", format: "html", read: battlefield },
  openspy: { url: "https://openspy-website.nyc3.digitaloceanspaces.com/servers.json", format: "json", read: openspy },
  savemgo: { url: "https://api.mgo1.savemgo.com/api/v1/lobby/list", format: "json", read: metalGear },
  sandstorm: { url: "https://eqoa.live/scp/status", post: true, format: "json",
    read: body => ({ frontiers: { players: count(JSON.parse(body).ingame) } }) },
  swbfspy: { url: "https://stats.swbfgamers.net:8443/", format: "html", read: battlefront },
};

for (const [app, label] of rewiredEditions) {
  feeds["psrewired-" + app] = { url: "https://psrewired.com/servers/" + app, format: "html", read: editionPage(app, label) };
}
