// Optional offline test against a separate EnergyLink checkout. Bundle only the
// client, gateway and route handlers. No server, real settings or database.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
// Only use fixture.config, even when running inside an E3DC service environment.
for (const name of ["E3DC_USER", "E3DC_PASSWORD", "E3DC_AES_PASSWORD"]) delete process.env[name];
const root = path.resolve(process.argv[2]);
const esbuild = require(require.resolve("esbuild", { paths: [root] }));

async function loadHandlers(dir) {
  const sources = {
    "../e3dc/client": "server/e3dc/client.ts",
    "./gateway": "server/e3dc/gateway.ts",
    "../routes/e3dc-routes": "server/routes/e3dc-routes.ts",
  };
  const out = path.join(dir, "client.cjs");
  await esbuild.build({
    platform: "node", format: "cjs", bundle: true, outfile: out,
    stdin: { contents: 'export * from "../e3dc/client"; export * from "../routes/e3dc-routes";' },
    plugins: [{
      name: "offline",
      setup(build) {
        build.onResolve({ filter: /.*/ }, ({ path: key }) => {
          if (key === "child_process") return { path: key, external: true };
          if (sources[key]) return { path: path.join(root, sources[key]) };
          return { path: "fixtures", namespace: "offline" };
        });
        build.onLoad({ filter: /.*/, namespace: "offline" }, () => ({
          contents: [
            'let clock = 0;',
            'exports.getNow = () => new Date(clock += 10000);',
            'exports.log = () => {};',
            'exports.storage = { getSettings: () => ({e3dc: {enabled:true}}) };',
            'exports.getArchiveDb = () => ({ recordE3dcCommands: () => {} });',
          ].join("\n"),
        }));
      },
    }],
  });
  return require(out);
}

async function check(dir) {
  const { e3dcClient: client, registerE3dcRoutes } = await loadHandlers(dir);
  const routes = new Map();
  const add = (name, handler) => routes.set(name, handler);
  registerE3dcRoutes({ get: add, post: add });
  async function call(route, query, body) {
    const res = {
      code: 200, status(value) { this.code = value; return this; },
      json(value) { this.payload = value; },
    };
    await routes.get("/api/e3dc/" + route)({ query, body }, res);
    return res;
  }
  // The executable linked to offline_socket.cpp runs in an isolated directory.
  fs.copyFileSync(path.resolve(process.argv[3] || ".build/offline"), path.join(dir, "offline"));
  fs.chmodSync(path.join(dir, "offline"), 0o700);
  fs.copyFileSync(path.resolve("e3dcset.tags"), path.join(dir, "e3dcset.tags"));
  fs.copyFileSync(path.join(__dirname, "fixture.config"), path.join(dir, "e3dcset.config"));
  process.chdir(dir);
  process.env.TZ = "Europe/Berlin";
  client.configure({
    enabled: true, prefix: "./offline -p e3dcset.config -t e3dcset.tags",
    dischargeLockEnableCommand: "-d 0", dischargeLockDisableCommand: "-a",
    gridChargeEnableCommand: "-E 10000", gridChargeDisableCommand: "-E 4000",
    gridChargeDuringNightCharging: true,
  });

  process.env.SCENARIO = "history";
  for (const period of ["day", "week", "month", "year"]) {
    for (const date of [undefined, "2026-12-16"]) {
      const res = await call("history", { period, date });
      assert.equal(res.code, 200);
      assert.equal(res.payload.period, period);
      assert.equal(res.payload.data.grid_import_kwh, 27.09);
      assert.equal(res.payload.data.grid_export_kwh, 0.14);
    }
  }
  const csv = await call("execute-command", {}, { command: "-H day -D 2026-12-16 --raw" });
  assert.match(csv.payload.output, /\n1797375600,120\.0,/);
  process.env.SCENARIO = "history-error";
  assert.equal((await call("history", { period: "day" })).code, 503);
  console.log("EnergyLink: History (4 periods with/without date), console CSV, HTTP 503 OK");

  process.env.SCENARIO = "normal";
  await client.lockDischarge();
  await client.unlockDischarge();
  await client.enableGridCharge();
  await client.disableGridCharge();
  await client.setMaxChargePower(2000);
  await client.setAutomaticMode();
  await client.enableNightCharging(false);
  await client.enableNightCharging(true);
  await client.disableNightCharging();
  process.env.SCENARIO = "ack-late";
  await client.enableNightCharging(true);
  await client.disableNightCharging();
  process.env.SCENARIO = "no-reserve";
  await assert.rejects(client.enableNightCharging(true), /Failed to execute/);
  process.env.SCENARIO = "power-error";
  await assert.rejects(client.disableNightCharging(), /Failed to execute/);
  console.log("EnergyLink: control methods, combined start/stop and failed acknowledgements OK (offline)");
}

const cwd = process.cwd();
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "e3dc-integration-"));
check(dir).catch(err => { console.error(err); process.exitCode = 1; }).finally(() => {
  process.chdir(cwd);
  fs.rmSync(dir, { recursive: true, force: true });
});
