export type Pool = {
  source: string;
  provider: string;
  key: string;
  title: string;
  scope: string;
  discs: string[];
};

// Board keys match the visible row labels. A row shared by several editions
// describes a single population. Disc IDs are pinned in PROVIDERS.md.
const community: [string, string[], string?, string?][] = [
  ["Area 51", ["SLUS_205.95", "SLES_525.70"]],
  ["Blitz: The League", ["SLUS_211.28"]],
  ["Call of Duty: Finest Hour", ["SLUS_207.25", "SLES_527.83"]],
  ["Call of Duty 2: Big Red One", ["SLUS_212.28", "SLUS_213.18", "SLES_534.16"]],
  ["Call of Duty 3", ["SLUS_214.26", "SLES_541.67"]],
  ["Crash 'N' Burn", ["SLUS_210.13"]],
  ["Cold Winter", ["SLUS_208.45", "SLES_529.63"]],
  ["Colin McRae Rally 2005", ["SLES_526.36"]],
  ["Conflict: Global Terror/Storm", ["SLUS_211.72", "SLES_525.73"]],
  ["Deer Hunter", ["SLUS_206.26"]],
  ["Delta Force: Black Hawk Down", ["SLUS_211.24"]],
  ["Delta Force: Black Hawk Down (Team Sabre)", ["SLUS_214.14"]],
  ["FlatOut", ["SLUS_209.01"]],
  ["FlatOut 2", ["SLUS_212.51"]],
  ["Ford vs. Chevy", ["SLUS_212.76"]],
  ["Gauntlet: Seven Sorrows", ["SLUS_210.77"]],
  ["Gran Turismo 4 (Online Public Beta) (PSRewired)", ["SCUS_974.36"], "psrewired", "Gran Turismo 4 Online Public Beta"],
  ["Greg Hastings' Tournament Paintball Max'D", ["SLUS_215.39"]],
  ["Heroes of the Pacific", ["SLUS_209.43", "SLES_534.41"]],
  ["Hot Wheels: Stunt Track Challenge", ["SLUS_209.54"]],
  ["IndyCar Series 2005", ["SLES_522.98"]],
  ["Juiced", ["SLUS_208.72"]],
  ["Killzone (PSRewired)", ["SCUS_974.02"], "psrewired", "Killzone"],
  ["Marvel: Ultimate Alliance", ["SLUS_213.74"]],
  ["Midnight Club II", ["SLUS_202.09", "SLES_510.54"]],
  ["Mortal Kombat: Armageddon (Last Fights)", ["SLUS_214.10"], "ps2online", "Mortal Kombat: Armageddon"],
  ["Mortal Kombat: Deception", ["SLUS_208.81"]],
  ["MotoGP 4", ["SLUS_211.59"]],
  ["MTX: Mototrax", ["SLUS_203.99"]],
  ["Need for Speed Underground (Status/Lobbies)", ["SLUS_208.11"], "ps2online", "Need for Speed: Underground"],
  ["Pro Evolution Soccer 6 (Status/Lobbies)", ["SLES_542.03"], "ps2online", "Pro Evolution Soccer 6"],
  ["Pro Evolution Soccer 6 (PES.es)", ["SLES_542.03"], "pes6es", "Pro Evolution Soccer 6"],
  ["Ratchet: Deadlocked (Horizon)", ["SCUS_974.65", "SCES_532.85"], "horizon", "Ratchet: Deadlocked"],
  ["Ratchet & Clank: Up Your Arsenal (Horizon)", ["SCUS_973.53", "SCES_524.56", "SCKA_200.37"], "horizon", "Ratchet & Clank: Up Your Arsenal"],
  ["Resident Evil Outbreak (File 1 - 2)", ["SLPM_654.28", "SLPM_656.92"], "obsrv", "Resident Evil Outbreak (Files 1 and 2)"],
  ["Rogue Trooper", ["SLUS_213.20", "SLES_529.21"]],
  ["Sniper Elite", ["SLUS_212.31"]],
  ["SOCOM 3: U.S. Navy SEALs / Combined Assault (PSRewired)", ["SCUS_974.74", "SCUS_975.45"], "psrewired", "SOCOM 3 / Combined Assault"],
  ["Spy vs. Spy", ["SLES_530.78"]],
  ["TOCA Race Driver 2", ["SLUS_210.39", "SLES_526.37"]],
  ["TOCA Race Driver 3", ["SLUS_211.82"]],
  ["Tony Hawk's Pro Skater 3", ["SLUS_200.13"]],
  ["Tony Hawk's Pro Skater 4", ["SLUS_205.04"]],
  ["Tony Hawk's Underground", ["SLUS_207.31"]],
  ["Tony Hawk's Underground 2", ["SLUS_209.65"]],
  ["Tony Hawk's American Wasteland", ["SLUS_212.08"]],
  ["Tribes: Aerial Assault", ["SLUS_201.49"]],
  ["Trivial Pursuit: Unhinged [NTSC]", ["SLUS_207.91"]],
  ["Trivial Pursuit: Unhinged [PAL]", ["SLES_525.04", "SLES_525.44"]],
  ["Twisted Metal: Black Online", ["SCUS_971.96"], "tmbo"],
  ["Urban Chaos: Riot Response", ["SLUS_213.90"]],
  ["Warhammer 40,000: Fire Warrior", ["SLES_509.58"]],
  ["WWE SmackDown! vs. Raw", ["SLUS_210.60"]],
];

const direct: [string, string, string, string, string[]][] = [
  ["psrewired", "10472", "SOCOM II: U.S. Navy SEALs", "edition_reported_online", ["SCUS_972.75"]],
  ["bf2mc", "bf2mc", "Battlefield 2: Modern Combat", "title_reported_online", ["SLUS_210.26", "SLES_537.29", "SLES_537.30"]],
  ["openspy", "mclub3ps2", "Midnight Club 3: DUB Edition", "advertised_ps2_servers", ["SLUS_210.29"]],
  ["savemgo", "mgo1", "Metal Gear Online (Subsistence Disc 2)", "reported_lobby_population", ["SLUS_212.43", "SLES_820.43"]],
  ["sandstorm", "frontiers", "EverQuest Online Adventures: Frontiers", "shared_world", ["SLUS_207.44"]],
  ["swbfspy", "PS2", "Star Wars: Battlefront", "advertised_ps2_servers", ["SLUS_208.98"]],
  ["swbfspy", "2PS", "Star Wars: Battlefront II", "advertised_ps2_servers", ["SLUS_212.40"]],
];

export const rewiredEditions: [string, string, string, string[]][] = [
  ["10284", "ATV Offroad Fury 2 Retail / NFR", "ATV Offroad Fury 2", ["SCUS_972.11"]],
  ["10164", "Amplitude NTSC", "Amplitude", ["SCUS_972.58"]],
  ["10314", "Amplitude PAL", "Amplitude", ["SCES_517.06"]],
  ["10984", "Arc the Lad: End of Darkness NTSC", "Arc the Lad: End of Darkness", ["SLUS_211.65"]],
  ["10538", "Destruction Derby Arena NTSC / PAL", "Destruction Derby Arenas", ["SLUS_208.55"]],
  ["10954", "F1 2005 PAL", "Formula One 2005", ["SCES_530.33"]],
  ["10010", "FreQuency (Demo Disk)", "FreQuency (Network Adaptor Start-Up Disc)", ["PBPX_955.17"]],
  ["10130", "Hardware Online Arena PAL/AUS/KOR", "Hardware: Online Arena", ["SCES_515.93", "SCKA_140.01"]],
  ["10584", "Hotshots Golf Fore! NTSC", "Hot Shots Golf Fore!", ["SCUS_974.01"]],
  ["10442", "Killzone PAL BETA", "Killzone (PAL beta)", ["TCES_520.04"]],
  ["10501", "SOCOM II Japan", "SOCOM II: U.S. Navy SEALs", ["SCPS_150.65"]],
  ["10511", "SOCOM II KOR", "SOCOM II: U.S. Navy SEALs", ["SCKA_200.20"]],
  ["10481", "SOCOM II PAL/AUS", "SOCOM II: U.S. Navy SEALs", ["SCES_519.04", "SCES_523.06"]],
  ["10794", "Syphon Filter: Omega Strain KOR", "Syphon Filter: The Omega Strain", ["SCKA_200.32"]],
  ["10411", "Syphon Filter: Omega Strain NTSC", "Syphon Filter: The Omega Strain", ["SCUS_972.64"]],
  ["10414", "Syphon Filter: Omega Strain PAL", "Syphon Filter: The Omega Strain", ["SCES_520.33"]],
  ["10394", "WRC 4 PAL", "WRC 4", ["SCES_523.89"]],
  ["10934", "WRC Rally Evolved PAL", "WRC: Rally Evolved", ["SCES_532.47"]],
  ["10124", "My Street Online NTSC", "My Street", ["SCUS_972.12"]],
];

export const pools: Pool[] = [
  ...rewiredEditions.map(([key, , title, discs]) => ({ source: "psrewired-" + key, provider: "psrewired",
    key, title, scope: "edition_reported_online", discs })),
  ...direct.map(([source, key, title, scope, discs]) => ({ source, provider: source, key, title, scope, discs })),
  ...community.map(([key, discs, provider = "ps2online", title = key]) => ({
    source: "ps2online", provider, key, title, scope: "community_title_estimate", discs,
  })),
];

export function poolId(pool: Pool) {
  return pool.provider + ":" + pool.key.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/-$/, "");
}

export function region(disc: string) {
  if (/^(SCES|SLES|TCES|TLES)_/.test(disc)) return "PAL";
  if (/^(SCPS|SLPM|SLPS)_/.test(disc)) return "NTSC-J";
  if (/^(SCKA|SLKA)_/.test(disc)) return "NTSC-K";
  return "NTSC-U";
}
