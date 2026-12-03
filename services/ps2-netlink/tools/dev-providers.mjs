import { fork } from "node:child_process";
import { createRequire } from "node:module";

// Wrangler exposes the local scheduled-event route. Drive it while the dev
// server is running, using the address of the child that actually bound it.
const require = createRequire(import.meta.url);
const child = fork(require.resolve("wrangler"), [
  "dev", "--config", "wrangler.providers.jsonc", "--local",
  "--ip", "127.0.0.1", "--test-scheduled", ...process.argv.slice(2),
], { stdio: ["inherit", "inherit", "inherit", "ipc"] });

let timer;
let running = false;
child.on("message", message => {
  const ready = typeof message === "string" ? JSON.parse(message) : message;
  if (ready?.event !== "DEV_SERVER_READY" || timer) return;
  const host = ready.ip === "0.0.0.0" ? "127.0.0.1" : ready.ip;
  const url = new URL(`http://${host}:${ready.port}/__scheduled`);
  async function tick() {
    if (running) return;
    running = true;
    try {
      const response = await fetch(url, { signal: AbortSignal.timeout(55_000) });
      await response.text();
      if (!response.ok) throw new Error(`HTTP ${response.status}`);
    } catch (error) {
      console.error("NetLink local schedule tick failed:", error.message);
    } finally {
      running = false;
    }
  }
  timer = setInterval(tick, 60_000);
  void tick();
});
for (const signal of ["SIGINT", "SIGTERM"]) {
  process.once(signal, () => { clearInterval(timer); child.kill(signal); });
}
child.on("exit", (code, signal) => {
  clearInterval(timer);
  process.exitCode = code ?? (signal === "SIGINT" ? 130 : 1);
});
