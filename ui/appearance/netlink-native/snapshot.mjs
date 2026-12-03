// Read the same paginated routes used by clients, from a saved local D1 database.
import { DatabaseSync } from "node:sqlite";
import worker from "../../../services/ps2-netlink/src/providers-worker.ts";
const db = new DatabaseSync(process.argv[2], {readOnly: true});
const env = { DB: { prepare(sql) { return { all: () => ({results: db.prepare(sql).all()}) }; } } };
async function read(route) {
  const response = await worker.fetch(new Request("http://localhost/v1/" + route), env);
  if (!response.ok) throw Error(route + " returned " + response.status);
  return response.json();
}
async function pages(route, filter = "") {
  let cursor = "0";
  const rows = [];
  do {
    const page = await read(route + "?cursor=" + cursor + filter);
    rows.push(...page[route]);
    cursor = page.next_cursor;
  } while (cursor !== null);
  return rows;
}
db.exec("BEGIN");
console.log(JSON.stringify({games: await pages("games"), servers: await pages("servers"),
  instances: await pages("servers", "&view=instances"), sources: (await read("status")).sources}));
db.close();
