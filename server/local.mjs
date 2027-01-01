/* The worker on this computer, with SQLite in memory in place of D1: node server/local.mjs <port>. The app's tests use it (KPUPPY_SHARED=http://127.0.0.1:<port>). */
import { createServer } from "node:http";
import { DatabaseSync } from "node:sqlite";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import worker from "./worker.js";

const db = new DatabaseSync(":memory:");
db.exec(readFileSync(new URL("schema.sql", import.meta.url), "utf8"));
const DB = { prepare: (sql) => ({ bind: (...v) => ({
  first: async () => db.prepare(sql).get(...v) ?? null,
  run: async () => ({ meta: { changes: Number(db.prepare(sql).run(...v).changes) } }),
}) }) };

export const start = (port, heard = () => {}) => new Promise((done) => {
  const server = createServer(async (q, a) => {
    const parts = [];
    for await (const p of q) parts.push(p);
    const body = Buffer.concat(parts);
    heard(q.url + " " + body);
    const r = await worker.fetch(new Request("http://x" + q.url, { method: q.method, headers: q.headers, body: q.method === "POST" ? body : undefined }), { DB });
    const said = Buffer.from(await r.arrayBuffer());
    a.writeHead(r.status, { "content-type": "application/json", "content-length": said.length });
    a.end(said);
  }).listen(port, "127.0.0.1", () => done(server));
});

if (process.argv[1] === fileURLToPath(import.meta.url)) await start(Number(process.argv[2])), console.log("ready");
