# PS2 NetLink local prototype

The combined provider profile serves PS2 activity from 28 scheduled public feeds
through three read-only v1 routes. It shares the existing NetSlum snapshot
with the original single-source profile. The default fixture profile remains
available for repeatable client tests.

## Run the combined provider API

`GET /v1/servers?view=instances` returns named servers advertised by NetSlum, BF2MC
and SWBFSpy. Each row includes its game, compatible disc IDs, reported
player count, source and snapshot time. BF2MC also supplies slot capacity.
Use the same provider, disc ID and cursor filters as the edition view.
Pages hold up to 24 servers. Older snapshots acquire names on their next
successful provider refresh.

From this directory, run `npm.cmd ci` if dependencies are missing, then
`npm.cmd run dev:providers`. From a second terminal:

```powershell
curl.exe http://127.0.0.1:8787/v1/status
curl.exe "http://127.0.0.1:8787/v1/servers?disc_id=SCUS_972.75"
curl.exe "http://127.0.0.1:8787/v1/games?provider=psrewired"
```

While the local backend runs, it checks for due sources on startup and then
every minute. NetSlum, SOCOM.GG, OpenSpy, SaveMGO and Sandstorm use a
five-minute interval. PS2Online, PS Rewired, BF2MC and SWBFSpy use ten
minutes. The scheduler admits up to two additional PS Rewired edition pages per minute, oldest due first. Client requests read saved aggregates from D1. Restarting the
backend resumes its saved schedule. Each games or servers
page has at most 64 rows. Pass its `next_cursor` as `cursor` with the same
filters until the response returns null.

On failure, the API marks the last successful snapshot stale and preserves
its count and timestamp. A source with no successful snapshot reports
unknown. Successful snapshots also age to stale after 15 minutes.
Retries start at the source interval, doubling on consecutive failures up
to six hours. HTTP 401 and 403 start a six-hour cooldown. For HTTP 429 or
503, a later `Retry-After` deadline takes precedence. A successful refresh
clears the error and resumes the usual interval.

`/v1/status` reports each source's `freshness`, `fetched_at`,
`interval_seconds`, `last_attempt_at`, `next_attempt_at`,
`consecutive_failures` and `last_error`. Times are UTC. During a fetch,
`next_attempt_at` is the time another worker can take over if the first
stops. The combined Wrangler profile includes a one-minute cron trigger
for a future hosted Worker. Its D1 binding currently targets local development.

Join games and servers on `disc_id` and `provider`. Several discs can share
one `pool_id`. A PS2Online row uses the community's approximate counts and
identifies PS2Online as its reporting source. Where the underlying operator
is unspecified, `provider: "ps2online"` identifies that directory listing.
Hourly logins are a separate field. A catalog-only entry identifies its
source page and leaves its population and timestamps unknown.
The original SOCOM's three edition rows use `coverage: "title_activity_only"`.
Their optional `title_activity` object reports SOCOM.GG's shared game and
player counts, source timestamp, and last ping. Use its own `pool_id` when
combining editions. The parent row's count remains unknown for PS Rewired.
[Source coverage and limits](PROVIDERS.md)

## Monitor private Cloudflare staging

In Cloudflare, open **Workers & Pages → ps2-netlink-staging → Metrics**
for Worker activity and execution errors. The minute trigger runs even when
nobody is using the API. Open **D1 → ps2-netlink-staging → Console** and run
the following query to see when each feed last succeeded and when it is due
again. Times are UTC. A blank last success means the feed has yet to return
a validated snapshot in staging.

```sql
WITH successes AS (
  SELECT source, finished_ms FROM provider_refresh WHERE outcome = 'success' AND source <> 'netslum'
  UNION ALL
  SELECT 'netslum', finished_ms FROM netslum_refresh WHERE outcome = 'success'
)
SELECT source,
       datetime(finished_ms / 1000, 'unixepoch') AS last_success_utc,
       datetime(attempt_ms / 1000, 'unixepoch') AS last_attempt_utc,
       datetime(next_ms / 1000, 'unixepoch') AS next_attempt_utc,
       failures, last_error
FROM refresh_schedule LEFT JOIN successes USING (source)
ORDER BY source;
```

The staging configuration disables the public URL, version preview URLs and
Worker observability logs. To deploy a backend update to this Worker, use
`wrangler deploy --config wrangler.staging.jsonc` with the project-local Wrangler.

## Read a real NetSlum snapshot locally

Run `npm.cmd ci` if dependencies are missing, then `npm.cmd run dev:netslum`.
This starts Wrangler on loopback and initializes its on-disk local database.
In a second terminal, trigger one refresh and read the cached result:

```powershell
curl.exe http://127.0.0.1:8787/__scheduled
curl.exe http://127.0.0.1:8787/v1/servers
```

The local development trigger fetches the public NetSlum area list when due.
The three client routes read the saved snapshot. The first response before
a successful refresh has unknown counts. A failed refresh or a snapshot
at least 15 minutes old marks saved data stale. This freshness threshold
controls the label only. This single-source profile uses a manual trigger
and shares NetSlum's saved schedule with the combined profile.
`fetched_at` is NetLink's UTC collection time. The upstream list supplies
no snapshot timestamp, so `observed_at` is null. The player count covers
area-server occupants. [Upstream feed](https://fragment.psrewired.com/api/areaservers)

## Bundled fixture

| Route | Response |
| --- | --- |
| `GET /v1/status` | Service status and fixture mode |
| `GET /v1/games` | Two sample regional editions with disc IDs and provider |
| `GET /v1/servers` | Last observation in UTC and a player count per disc ID and provider |

Match records using both `disc_id` and `provider`. The NTSC-U fixture has
`players: 0`. The PAL fixture has `players: null`, which means unknown.
Nexus and LUNA are intended to use this same contract. The official Sony
Network Adapter requirement applies to the Nexus console client.

## Run on Windows

For a local NetSlum backend check, run `npm.cmd run replay:netslum` in this
directory. This passes a synthetic saved area list through the Worker's
`GET /v1/servers` handler and prints JSON. To replay a supplied area-list
export, run `npm.cmd run replay:netslum -- "C:\path\to\areas.json"`.
Replay mode reports occupancy within area servers. The ordinary Worker
continues to serve the original sample catalog. [Provider sources](PROVIDERS.md)

Use Node.js 22.18 or newer. Open PowerShell in this directory and run:

```powershell
npm.cmd ci
npm.cmd test
npm.cmd run dev
```

Wrangler listens on `127.0.0.1:8787`. From another terminal:

```powershell
curl.exe http://127.0.0.1:8787/v1/status
curl.exe http://127.0.0.1:8787/v1/games
curl.exe http://127.0.0.1:8787/v1/servers
```

## Serve the fixture for the Sony LAN test

For the console transport milestone, run the following from this directory.
Set `$fixtureAddress` to the Windows host's IPv4 address on the PS2's test
LAN. The address below is an example. Keep this terminal open during the test.

```powershell
$fixtureAddress = '192.168.1.20'
npm.cmd exec --offline -- wrangler dev --ip $fixtureAddress --port 8787
```

From a second device on the same LAN, open
`http://192.168.1.20:8787/v1/status` using the chosen host address.
Expect HTTP 200 with `version: 1`, `mode: "fixture"`, and `status: "ok"`.
That checks peer reachability. After the cable-free Sony baseline passes,
use the same URL from the PS2 Linux helper and record the response against
the tested kernel and adapter. Stop the host listener with Ctrl+C.
