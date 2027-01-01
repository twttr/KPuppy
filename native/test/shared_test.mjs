/* What shared_test.c talks to. Afterwards it looks that the server never saw a token, a key's use apart. */
import { spawn } from "node:child_process";
import { createServer } from "node:http";
import { start } from "../../server/local.mjs";

const root = new URL("..", import.meta.url).pathname, seen = [];
let n = 1, left = 0, refused = 0;
const kinopub = createServer(async (q, a) => {
  let body = "";
  for await (const p of q) body += p;
  const say = (status, o) => { a.writeHead(status, { "content-type": "application/json" }); a.end(JSON.stringify(o)); };
  if (q.url === "/v1/device/unlink") left += q.headers.authorization === "Bearer own", say(200, {});
  else if (q.url === "/oauth2/token") {
    const right = body.includes(`refresh_token=r${n}`);
    if (right) n++; else refused++;
    const now = { access_token: "a" + n, refresh_token: "r" + n, expires_in: 86400 };
    setTimeout(() => (right ? say(200, now) : say(400, { error: "invalid_refresh_token" })), right ? 700 : 0);
  } else say(q.headers.authorization === "Bearer a" + n ? 200 : 401, {});
}).listen(0, "127.0.0.1", async () => {
  const server = await start(0, (what) => seen.push(what));
  const at = (s) => "http://127.0.0.1:" + s.address().port;
  spawn(root + "build/host/shared_test", { stdio: "inherit", env: { ...process.env, KPUPPY_API: at(kinopub), KPUPPY_SHARED: at(server), ASAN_OPTIONS: "detect_leaks=0" } }).on("exit", (status) => {
    const all = seen.join("\n"), hex = (s) => Buffer.from(s).toString("hex");
    const shown = ["v0kin0-t0ken", "refresh", "an0ther"].filter((s) => all.includes(s) || all.includes(hex(s)));
    if (status || shown.length || left !== 1 || n !== 3 || !seen.length) console.error("shared sign-in: status", status, "seen by the server:", shown, "unlinked:", left, "renewals:", n - 1), process.exit(1);
    console.log("shared sign-in: ok, %d requests, %d renewals refused", seen.length, refused);
    process.exit(0);
  });
});
