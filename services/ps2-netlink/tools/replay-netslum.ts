import { readFile } from "node:fs/promises";
import { netslumReplayRoutes } from "../src/netslum.ts";
import { createWorker } from "../src/worker.ts";

const file = process.argv[2] ?? new URL("../fixtures/netslum-areas.synthetic.json", import.meta.url);
try {
  const areas = JSON.parse(await readFile(file, "utf8"));
  const worker = createWorker(netslumReplayRoutes(areas));
  const response = worker.fetch(new Request("http://localhost/v1/servers"));
  console.log(JSON.stringify(await response.json(), null, 2));
} catch (error) {
  console.error(error instanceof Error ? error.message : String(error));
  process.exitCode = 1;
}
