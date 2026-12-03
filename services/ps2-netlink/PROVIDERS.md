# PS2 NetLink provider plan

December 1, 2026. The local provider profile serves real NetSlum snapshots. The fixture profile serves sample data. PS Rewired is the first provider named in the Sony plan. The following is the proposed intake list for native PS2 online services. A source page establishes what its publisher shows. Use documented public feeds directly when their published guidance covers collection and redisplay. Follow attribution, caching and rate limits. Use public sources for this phase. Keep a title catalog-only when a suitable public activity feed is unavailable.

## December 2 coverage

The combined API lists 133 distinct display titles and 173 disc/provider entries. Of those titles, 74 have an activity source and 59 have directory coverage only. The original SOCOM has a shared title observation. PS2Online reports estimates and can return unknowns. A listing alone does not establish current server availability.

| Addition | Information available to API clients |
| --- | --- |
| PS Rewired | Nineteen additional public status pages report a numeric count for their labeled edition or shared group, including My Street. NetLink checks both metadata labels before accepting a number and schedules at most two additional edition pages per minute. [My Street](https://psrewired.com/servers/10124) |
| NetSlum | The public area list supplies individual names and current area occupants for .hack//fragment. The December 2 capture contained seven named areas, all with zero occupants. [Area list](https://fragment.psrewired.com/api/areaservers) |
| MH Oldschool | Community listings identify Monster Hunter, Monster Hunter G, Monster Hunter 2 and Auto Modellista: U.S.-Tuned. The PS2 disc index identifies Monster Hunter 2 as SLPM_662.80. The community sheet repeats the original game's serial for the sequel. [Community directory](https://docs.google.com/spreadsheets/d/15pfhL36qmC-iKr8MNjNXNLwgacG4VOmkfvwVxV5vGzo/edit) |
| EA Nation | Five community-listed PS2 soccer games have partial public support in the project's PS2 matrix. The API returns `support: "partial"` for these entries. Entries marked private in the operator's matrix were excluded. [Operator matrix](https://github.com/a-blondel/ea-nation-server#supported-games) |
| Other community listings | The catalog includes TUbisoft, Quetzal, Angelware, SplinterCellOnline, additional Horizon listings and games whose operator is unspecified. All 68 directory-only edition rows return null population and timestamps. Regional Horizon counts carry the existing title-wide community scope. [Directory](https://docs.google.com/spreadsheets/d/15pfhL36qmC-iKr8MNjNXNLwgacG4VOmkfvwVxV5vGzo/edit) · [Horizon editions](https://github.com/Horizon-Private-Server/horizon-wiki/blob/main/getting-online/README.md) |

The saved community CSV has SHA-256 `fe52b4f04a75250cc328f547aa45c5c369165295ea022b71d38a793ec5aac124`. The local PCSX2 disc index has SHA-256 `1e33277ba70bc9f7cf8707a021207dd87c0da5663dd1eff5d5c83b7240dfadb0`. Public capture inputs are in `build/netlink-coverage-v04/`. Remaining leads include PlayOnline/OpenLobby's HDD-installed games, public activity for MH Oldschool and EA Nation, and directory entries with conflicting region, disc or service evidence.

## December 1 coverage history

**Catalog-only review, December 1.** One of the 12 previously catalog-only
games has a verified public activity feed. SOCOM.GG's PS2 client requests
`game=socom-1` and its public lobby stream labels the original game and the
sequel separately. Its HTTP response exposes active games, players online,
a report timestamp and a last ping. A control with an unlisted slug returned
an offline result and no ping. NetLink presents the community count across
three original SOCOM editions as one shared title-level observation. The feed
does not identify PS Rewired as the host or break the count down by region.
[Public status API](https://www.socom.gg/api/status?game=socom-1) ·
[Local readback](../../build/netlink-source-review-v02/socom-original-public-status.json)

The other 11 games were ATV Offroad Fury 2, Amplitude, Arc the Lad: End of
Darkness, Destruction Derby Arenas, Formula One 2005, FreQuency, Hardware:
Online Arena, Hot Shots Golf Fore!, Syphon Filter: The Omega Strain, WRC 4
and WRC: Rally Evolved. The operator's public index lists the editions.
The edition collector encountered HTTP 403, and the public text views did
not expose numeric counts. The PS2Online activity board did not list these
games, and The Country Club's catalog contains support metadata. Its public
room stream returned an empty reported list during the check. None of that
establishes zero players for any of the 11. [Operator index](https://psrewired.com/) ·
[Community board](https://www.ps2online.com/) · [The Country Club](https://thecountryclub.lol/)

The following eight-source snapshot predates the SOCOM.GG addition.

The December 1 combined Worker collected eight sources. Both API routes
returned 100 edition/provider rows across 99 disc IDs. The collector mapped
77 rows to activity feeds. Of these, 68 had a numeric player count in the
recorded sample and nine had an unknown count. Another 23 regional entries
have verified catalog listings only. The combined backend now refreshes
all nine sources on independent schedules while it runs. [Intervals and retry behavior](README.md#run-the-combined-provider-api)

| Reporting source | Collection method and population |
| --- | --- |
| NetSlum | Area list JSON. Counts occupants of advertised areas. [Area list](https://fragment.psrewired.com/api/areaservers) |
| PS2Online | Match named rows in the published game table. Keep concurrent players, rooms and hourly logins separate. Normalize question marks to null. Covers 53 activity pools including Horizon, PES6.es, Obsrv and TMBO listings. [Community board](https://www.ps2online.com/) |
| PS Rewired | Read the SOCOM II NTSC edition's published page description. It reports people playing and does not define lobby inclusion. Verify other catalog entries against the index. Several other edition pages returned HTTP 403. [Edition](https://psrewired.com/servers/10472) · [Catalog](https://psrewired.com/) |
| BF2MC Online | Read the title's current-player indicator and the active server table. Count listed servers, occupied slots and capacity separately from historical matches. [Board](https://bf2mc.com/) |
| OpenSpy | Read the same summary JSON as the operator's server browser. Match the PS2-specific `mclub3ps2` ID. An absent game has unknown activity. [Summary](https://openspy-website.nyc3.digitaloceanspaces.com/servers.json) |
| SaveMGO | Read numeric population from the MGO1 lobby list for the Persistence disc. The separate game-session list can overlap. [Lobby list](https://api.mgo1.savemgo.com/api/v1/lobby/list) |
| Sandstorm | The public control panel sends an anonymous POST to `/scp/status` with an empty session. Use its `ingame` field. It measures the world shared with other clients. [Panel](https://eqoa.live/scp.html) · [Frontiers disc](https://eqoa.live/webclient/) |
| SWBFSpy | Read the operator-linked summary table on port 8443. Retain the two PS2 game groups separately (`PS2` and `2PS`) and exclude PC entries. [Server list](https://stats.swbfgamers.net:8443/) |

Disc mappings were checked against the [community edition catalog](https://docs.google.com/spreadsheets/d/15pfhL36qmC-iKr8MNjNXNLwgacG4VOmkfvwVxV5vGzo/edit)
and the local PCSX2 game index. The catalog CSV SHA-256 is
`fe52b4f04a75250cc328f547aa45c5c369165295ea022b71d38a793ec5aac124`.
The game index SHA-256 is `1e33277ba70bc9f7cf8707a021207dd87c0da5663dd1eff5d5c83b7240dfadb0`.
Source material and the paginated API readback are under
`build/netlink-source-review-v02` in the Sony worktree.

## Provider research and remaining coverage

| Operator or reporting source | What the source can contribute | Proposed collection |
| --- | --- | --- |
| PS Rewired | PS2 titles and regional editions, edition-specific status pages and a network-wide online indicator. The network spans PS2, PSP and PS3. | Start with SOCOM II NTSC. Map the provider's application ID to a verified disc edition. Obtain its supported read feed and confirm what a player count includes. Keep the network aggregate at provider scope. [Catalog](https://psrewired.com/) · [SOCOM II NTSC](https://psrewired.com/servers/10472) |
| NetSlum | The Japanese .hack//fragment service lists area servers, their levels and players per area. | PS Rewired's FragmentServer documents OpenAPI at `/swagger/v1/swagger.json`. The local provider reads the [public area list](https://fragment.psrewired.com/api/areaservers). Use the area list to count active areas and their occupants. A lobby population may be outside that count. [Status board](https://fragment.dothackers.org/status) · [Server API documentation](https://github.com/PSRewired/FragmentServer#api-documentation) |
| PS2Online / Cristian | Approximate players, rooms, logins in the past hour, regional catalog and component status. Its Need for Speed Underground board also reports service and lobby activity. Some dashboard rows come from other operators. | Look for a public aggregate table export with upstream attribution and metric definitions. Use operator-owned rows directly and mirrored rows as attributed fallback. Keep hourly logins as a separate metric. [Dashboard](https://www.ps2online.com/) · [NFSU lobbies](https://ps2online.com/nfsu/) |
| OpenSpy | Supported GameSpy titles and advertised servers across platforms. | Obtain a read-only master-list export and allow-list verified PS2 game identifiers. Count advertised servers and use occupancy only where the entry supplies it. [OpenSpy](https://www.beta.openspy.net/) · [Server browser implementation](https://github.com/openspy/openspy-core) |
| BF2MC Online | Battlefield 2: Modern Combat lists servers, map, mode, population/capacity and location. Recent matches are a separate dataset. | Check for a public feed behind the current server table. Count occupied and available slots per server. Share one title-wide population across editions that use the same pool. [BF2MC tracker](https://bf2mc.com/) |
| Horizon Private Server | Ratchet: Deadlocked and Up Your Arsenal have a first-party tracker. The tracker documents real-time UYA updates and game history, with different coverage for the two titles. | Confirm the maintained production read route and field coverage for each game. Publish current sessions or counts where supplied. [Tracker](https://github.com/Horizon-Private-Server/horizon-tracker) · [Supported editions](https://github.com/Horizon-Private-Server/horizon-wiki/blob/main/getting-online/README.md) |
| SWBFSpy / SWBFGamers | Master-server listings for the original Battlefront I and II. The community links its current server list. | Obtain a snapshot with game and platform identifiers, filter to PS2 and preserve server occupancy where reported. [Operator](https://www.swbfgamers.com/index.php) · [Master server FAQ](https://info.swbfgamers.com/faq.html) |
| SaveMGO | MGO1 has a dedicated games page. The SaveMGO network also hosts other Metal Gear games. | Look for published MGO1 session totals and the definition of a connected player. Use a separate MGO1 pool ID. [MGO1 games](https://mgo1.savemgo.com/games) · [SaveMGO portal](https://mgo2pc.com/portal/) |
| Obsrv | Japanese Biohazard Outbreak File 1 and File 2. The community identifies a status board and distinguishes players in the lobby from people already playing. | Check for a public two-title aggregate, ideally with lobby and in-game counts. The status board returned HTTP 403 during research. Its live field coverage is unverified. [Operator FAQ](https://wiki.obsrv.org/index.php?n=Server.FAQ) · [Status guidance](https://obsrv.org/viewtopic.php?t=6883) |
| PES6.es | A shared PC/PS2 service publishes rooms and connected players by lobby. PS2Online also lists its own PES 6 service separately. | Look for a public lobby export and platform semantics. Label a combined count as a shared population accessible to PS2 users. Give each independently operated service its own ID. [Lobbies](https://www.pes6.es/pes6/lobbies) · [Operator forum](https://www.pes6.es/foro/index.php) |
| Sandstorm | The EverQuest Online Adventures control panel identifies service status, players connected, peak since restart and uptime. Native desktop, browser and PS2 clients share the service. | Look for a published aggregate of the public status fields. Describe the count as world population across clients. [Service](https://eqoa.live/) · [Panel](https://eqoa.live/scp.html) |

## Catalog and follow-up

| Candidate | Initial coverage and next evidence |
| --- | --- |
| MH Oldschool | Verify Monster Hunter, G and 2 (Dos) per edition against the project. Record title support first. Look for a published population export by game and realm. [Operator project](https://github.com/MH-Oldschool/mhpatcher) |
| TMBO Revival | Record Twisted Metal: Black Online support. Check for published server availability and current games or players with timestamps. [Operator FAQ](https://tmbosvr.com/tmbofaq.html) |
| Tribes: Aerial Assault community | Record the PS2 service. Identify the operator of the active master list and check for a public server-count export. [Community](https://tribesaerialassault.com/) · [Master-list implementation](https://github.com/benp32x/taaml) |
| EA Nation revival | Review the published PS2 compatibility matrix, including partial support. Establish which running instance serves each edition before onboarding a feed. [Project matrix](https://github.com/a-blondel/ea-nation-server/blob/main/README.md) |
| Phoenix Network, TUbisoft, Burnout PS2 Online Team and other title operators | Use the PS2Online community catalog to identify operators and regional IDs. Confirm ownership, availability and a source directly for each service, starting with 25 to Life, Brothers in Arms and Burnout. [Community catalog](https://docs.google.com/spreadsheets/d/15pfhL36qmC-iKr8MNjNXNLwgacG4VOmkfvwVxV5vGzo/edit) |
| XLink Kai | Optional LAN-tunnel catalog. If included later, label the connection method and any arena population explicitly. [PS2 guide](https://www.teamxlink.co.uk/wiki/PlayStation_2_XLink_Kai_Setup) |

## Collection and delivery

The local provider validates the NetSlum online-area response and stores only its aggregate counts. Upstream
defines an anonymous read route at `/areaservers` relative to the configured
API base. Its web client reads `name` and `currentPlayerCount` from each array
entry. The endpoint returns online areas and supplies no snapshot timestamp.
NetLink records `observed_at: null` and scopes the count to area servers.
The separate two-row replay example is synthetic. The combined provider profile reads the real feed automatically. Local D1 retains the latest success, failure and retry schedule for each source. The public status client uses the same [area-list route](https://github.com/PSRewired/netslum-web/blob/b20dcbec648a750c06d2527a90b37d558f1a7cbb/src/clients/ServerApiClient.js).
[Pinned server endpoint](https://github.com/PSRewired/FragmentServer/blob/ab16c84339198ad8b118273e91d1e2549bd52820/src/Fragment.NetSlum.Server/Api/Endpoints/AreaServers/GetOnlineAreaServersEndpoint.cs) ·
[Pinned response model](https://github.com/PSRewired/FragmentServer/blob/ab16c84339198ad8b118273e91d1e2549bd52820/src/Fragment.NetSlum.Server/Api/Models/AreaServerStatus.cs) ·
[Pinned status page component](https://github.com/PSRewired/netslum-web/blob/b20dcbec648a750c06d2527a90b37d558f1a7cbb/src/components/AreaServer/AreaServerList.js)

1. Register a source's operator, attribution URL, permitted feed, scope, field definitions and refresh limits. An operator can supply a small timestamped JSON export. Prefer a documented API or export. For a status page, check the site's guidance for automated collection and redisplay before scheduling reads. A catalog-only entry can ship with unknown activity.
2. A scheduled Cloudflare Worker fetches each enabled source at its configured interval within published or agreed limits. Apply a timeout, respect HTTP 429 and Retry-After, and validate the complete response before publishing a new snapshot for that source in D1. Keep its last successful snapshot on failure. Client traffic reads stored snapshots.
3. Separate the provider running a game from the source reporting its activity. Give each independently counted population a stable pool ID. Several disc editions can point to one pool. Prefer the operator's report when an aggregator mirrors it. Preserve the population scope, such as one PS2 edition, shared title pool or provider-wide. Separate rooms, advertised servers, lobby occupancy and logins in the past hour.
4. Keep the existing read-only v1 routes and response keys. Proposed additions are source, pool, scope, observation/fetch timestamps, freshness and optional metrics. Preserve `players: 0` for a measured zero and `players: null` for unavailable measurements. If the source omits its observation time, label the collection time separately. An unreachable source makes its measurements stale or unknown. Only explicit service-health evidence establishes an outage.

| NetLink route | Proposed production response |
| --- | --- |
| `GET /v1/games` | Catalog of verified PS2 disc IDs, titles, regions and providers, with a reference to the activity pool for each edition. |
| `GET /v1/servers` | Per-edition/provider activity referencing its pool, reporting source, freshness, optional players, rooms and advertised servers. Filters by provider and disc ID are proposed. Clients deduplicate by pool for totals. |
| `GET /v1/status` | NetLink service health, fixture or provider mode, and a summary of source freshness. Provider-wide aggregates belong here with explicit scope. |

Keep pages within the pilot's 32 KiB and 64-row limits. Add cursor pagination before expanding beyond either bound. Use a snapshot version or ETag so clients can reuse unchanged responses. Nexus and other consumers can read the same JSON. Only one client's cached response is needed for offline display.

**Next integration.** Verify another operator's own public aggregate before
promoting any community-reported count to direct coverage. Horizon's linked
tracker hostname failed to resolve during this check. Obsrv and TMBO's boards
returned HTTP 403. Retain their source labels and any unknown counts. EA Nation
and MH Oldschool now have the directory coverage recorded above.
