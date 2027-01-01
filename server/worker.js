/* What KPuppy's devices share a sign-in through. It sees only what they have encrypted, and keys it can't use: see docs/development.md.
 *   GET  /r/<id>        {v, data}                     a record
 *   POST /r/<id>        {v, data} -> {v}              a newer one, in place of version v; 409 with {v, data}: there's a newer one already
 *   POST /d             {ids}                         both of somebody's records go for good; who asks for one then gets 410
 *   POST /p             {a} -> {slot}                 a device begins to let another in
 *   GET  /p/<slot>      {a, b, c, k}                  as far as the two have got
 *   POST /p/<slot>/b    {b, c}                        the other one's answer: one only, so there's one guess at the code
 *   POST /p/<slot>/k    {k}                           the key, encrypted for it; "": the code was wrong */
const MINUTES = 5, DAYS = 90;
const hex = (s, least, most) => typeof s === "string" && s.length >= least && s.length <= most && /^[0-9a-f]*$/.test(s);
const answer = (status, o = {}) => new Response(JSON.stringify(o), { status, headers: { "content-type": "application/json", "cache-control": "no-store" } });
const now = () => Math.floor(Date.now() / 1000);

async function record(db, id, post) {
  const there = () => db.prepare("SELECT v, data, seen FROM records WHERE id = ?").bind(id).first();
  if (!post) {
    const r = await there();
    if (!r) return answer(404);
    if (!r.data) return answer(410);
    if (r.seen < now() - 86400) await db.prepare("UPDATE records SET seen = ? WHERE id = ?").bind(now(), id).run();
    return answer(200, { v: r.v, data: r.data });
  }
  if (!Number.isInteger(post.v) || post.v < 0 || !hex(post.data, 2, 8000)) return answer(400);
  const q = post.v
    ? db.prepare("UPDATE records SET v = v + 1, data = ?, seen = ? WHERE id = ? AND v = ? AND data != ''").bind(post.data, now(), id, post.v)
    : db.prepare("INSERT INTO records (data, seen, id, v) VALUES (?, ?, ?, 1) ON CONFLICT DO NOTHING").bind(post.data, now(), id);
  if ((await q.run()).meta.changes) return answer(200, { v: post.v + 1 });
  const r = await there();
  return !r ? answer(404) : r.data ? answer(409, { v: r.v, data: r.data }) : answer(410);
}

/* Of a deleted record its id is left, for the other devices to learn of it, and for none of them to bring it back. */
async function remove(db, post) {
  if (!post || !Array.isArray(post.ids) || post.ids.length !== 2 || !post.ids.every((s) => hex(s, 64, 64))) return answer(400);
  await db.prepare("INSERT INTO records (id, v, data, seen) VALUES (?, 0, '', ?), (?, 0, '', ?) ON CONFLICT (id) DO UPDATE SET v = 0, data = '', seen = excluded.seen")
    .bind(post.ids[0], now(), post.ids[1], now()).run();
  return answer(200);
}

async function begin(db, post) {
  if (!post || !hex(post.a, 130, 130)) return answer(400);
  await db.prepare("DELETE FROM pairs WHERE made < ?").bind(now() - MINUTES * 60).run();
  for (let i = 0; i < 10; i++) {
    const slot = String(crypto.getRandomValues(new Uint32Array(1))[0] % 1000).padStart(3, "0");
    const q = await db.prepare("INSERT INTO pairs (slot, a, made) VALUES (?, ?, ?) ON CONFLICT DO NOTHING").bind(slot, post.a, now()).run();
    if (q.meta.changes) return answer(200, { slot });
  }
  return answer(503);
}

async function pair(db, slot, what, post) {
  const from = now() - MINUTES * 60;
  let q;
  if (!post && !what) {
    const p = await db.prepare("SELECT a, b, c, k FROM pairs WHERE slot = ? AND made >= ?").bind(slot, from).first();
    return p ? answer(200, p) : answer(404);
  }
  if (post && what === "b" && hex(post.b, 130, 130) && hex(post.c, 64, 64))
    q = db.prepare("UPDATE pairs SET b = ?, c = ? WHERE slot = ? AND made >= ? AND b IS NULL").bind(post.b, post.c, slot, from);
  else if (post && what === "k" && hex(post.k, 0, 400))
    q = db.prepare("UPDATE pairs SET k = ? WHERE slot = ? AND made >= ? AND b IS NOT NULL AND k IS NULL").bind(post.k, slot, from);
  else return answer(400);
  return answer((await q.run()).meta.changes ? 200 : 409);
}

export default {
  async fetch(request, env) {
    const path = new URL(request.url).pathname;
    if (!["GET", "POST"].includes(request.method)) return answer(405);
    if (env.LIMIT && !(await env.LIMIT.limit({ key: request.headers.get("cf-connecting-ip") || "" })).success) return answer(429);
    let post = null;
    if (request.method === "POST") {
      if (Number(request.headers.get("content-length") || 1e9) > 9000) return answer(413);
      try { post = JSON.parse(await request.text()); } catch { /* answered below */ }
      if (!post || typeof post !== "object") return answer(400);
    }
    let m;
    if ((m = /^\/r\/([0-9a-f]{64})$/.exec(path))) return record(env.DB, m[1], post);
    if (path === "/d") return remove(env.DB, post);
    if (path === "/p") return begin(env.DB, post);
    if ((m = /^\/p\/(\d{3})(?:\/([bk]))?$/.exec(path))) return pair(env.DB, m[1], m[2], post);
    return answer(404);
  },
  async scheduled(event, env) { /* what no device has asked for in so long */
    await env.DB.prepare("DELETE FROM records WHERE seen < ?").bind(now() - DAYS * 86400).run();
    await env.DB.prepare("DELETE FROM pairs WHERE made < ?").bind(now() - MINUTES * 60).run();
  },
};
