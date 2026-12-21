// Freedom Client service (Cloudflare Worker + D1 database bound as DB).
//
// - Presence: every running Freedom Client tells which server it is on and under which names,
//   so clients can mark each other (scoreboard, server browser) and count Freedom players.
//   Nothing else is stored: a random id per game session, the server address, the names.
// - Eyes presets: a shared preset ("FCEYES1:...") is stored under a short code of 8 letters
//   and digits, so friends can import it with the code instead of the long text.
//
// Endpoints (all JSON unless noted):
//   POST /v1/presence {id, server, names[], title, version}
//                                                     -> {ok, players[], titles {name: title}} of the same server
//   POST /v1/leave    {id}                             -> {ok}
//   GET  /v1/servers                                   -> {players, servers: {"ip:port": [names]}}
//   POST /v1/eyes     text "FCEYES1:..."               -> {code}
//   GET  /v1/eyes/<code>                               -> text "FCEYES1:..."

const PRESENCE_TTL = 200; // seconds a heartbeat counts (clients send one every 90 s)
const CODE_CHARS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789';
const ID_RE = /^[A-Za-z0-9]{16,64}$/;
const SERVER_RE = /^[0-9A-Za-z.:\[\]_-]{3,64}$/;
const MAX_EYES_SIZE = 256 * 1024;

let schemaReady = false;

async function ensureSchema(db) {
	if (schemaReady) return;
	await db.batch([
		db.prepare('CREATE TABLE IF NOT EXISTS presence (id TEXT PRIMARY KEY, server TEXT NOT NULL, names TEXT NOT NULL, version TEXT, updated INTEGER NOT NULL)'),
		db.prepare('CREATE INDEX IF NOT EXISTS presence_updated ON presence (updated)'),
		db.prepare('CREATE INDEX IF NOT EXISTS presence_server ON presence (server)'),
		db.prepare('CREATE TABLE IF NOT EXISTS eyes (code TEXT PRIMARY KEY, hash TEXT NOT NULL UNIQUE, data TEXT NOT NULL, created INTEGER NOT NULL)'),
	]);
	// the title (0 noob .. 6 hacker, from the run statistics) came later: add the column to old tables
	try {
		await db.prepare('ALTER TABLE presence ADD COLUMN title INTEGER NOT NULL DEFAULT -1').run();
	} catch {
		// it is there already
	}
	schemaReady = true;
}

const now = () => Math.floor(Date.now() / 1000);

function json(obj, status = 200, headers = {}) {
	return new Response(JSON.stringify(obj), {
		status,
		headers: { 'content-type': 'application/json; charset=utf-8', ...headers },
	});
}

async function readText(request, limit) {
	const length = Number(request.headers.get('content-length') || 0);
	if (length > limit) return null;
	const text = await request.text();
	return text.length > limit ? null : text;
}

async function readJson(request, limit) {
	const text = await readText(request, limit);
	if (text === null) return null;
	try {
		return JSON.parse(text);
	} catch {
		return null;
	}
}

function randomCode(length) {
	let code = '';
	while (code.length < length) {
		const bytes = new Uint8Array(32);
		crypto.getRandomValues(bytes);
		for (const b of bytes) {
			// 248 = 4 * 62: every letter and digit is equally likely
			if (b < 248 && code.length < length) code += CODE_CHARS[b % 62];
		}
	}
	return code;
}

async function sha256(text) {
	const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text));
	return [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

function cleanNames(names) {
	if (!Array.isArray(names)) return [];
	return names.filter((n) => typeof n === 'string' && n.length > 0 && n.length <= 32).slice(0, 2);
}

export default {
	async fetch(request, env, ctx) {
		const db = env.DB;
		if (!db) return json({ error: 'no_database' }, 500);
		const url = new URL(request.url);
		const path = url.pathname.replace(/\/+$/, '');
		try {
			await ensureSchema(db);

			if (request.method === 'POST' && path === '/v1/presence') {
				const body = await readJson(request, 4096);
				const names = cleanNames(body && body.names);
				if (!body || !ID_RE.test(body.id || '') || !SERVER_RE.test(body.server || '') || names.length === 0)
					return json({ error: 'invalid' }, 400);
				const time = now();
				const title = Number.isInteger(body.title) ? Math.min(Math.max(body.title, -1), 6) : -1;
				await db
					.prepare('INSERT INTO presence (id, server, names, version, updated, title) VALUES (?1, ?2, ?3, ?4, ?5, ?6) ON CONFLICT(id) DO UPDATE SET server = ?2, names = ?3, version = ?4, updated = ?5, title = ?6')
					.bind(body.id, body.server, JSON.stringify(names), String(body.version || '').slice(0, 32), time, title)
					.run();
				const { results } = await db
					.prepare('SELECT names, title FROM presence WHERE server = ?1 AND updated >= ?2')
					.bind(body.server, time - PRESENCE_TTL)
					.all();
				const players = [];
				const titles = {};
				for (const row of results) {
					const rowNames = JSON.parse(row.names);
					players.push(...rowNames);
					if (row.title >= 0) for (const name of rowNames) titles[name] = row.title;
				}
				if (Math.random() < 0.02) ctx.waitUntil(db.prepare('DELETE FROM presence WHERE updated < ?1').bind(time - 3600).run());
				return json({ ok: true, players, titles });
			}

			if (request.method === 'POST' && path === '/v1/leave') {
				const body = await readJson(request, 1024);
				if (body && ID_RE.test(body.id || '')) await db.prepare('DELETE FROM presence WHERE id = ?1').bind(body.id).run();
				return json({ ok: true });
			}

			if (request.method === 'GET' && path === '/v1/servers') {
				const { results } = await db.prepare('SELECT server, names FROM presence WHERE updated >= ?1').bind(now() - PRESENCE_TTL).all();
				const servers = {};
				let players = 0;
				for (const row of results) {
					const names = JSON.parse(row.names);
					(servers[row.server] ||= []).push(...names);
					players += names.length;
				}
				return json({ players, servers }, 200, { 'cache-control': 'public, max-age=15' });
			}

			if (request.method === 'POST' && path === '/v1/eyes') {
				const text = await readText(request, MAX_EYES_SIZE);
				if (!text || !text.startsWith('FCEYES1:')) return json({ error: 'invalid' }, 400);
				const hash = await sha256(text);
				const existing = await db.prepare('SELECT code FROM eyes WHERE hash = ?1').bind(hash).first();
				if (existing) return json({ code: existing.code });
				for (let attempt = 0; attempt < 5; ++attempt) {
					const code = randomCode(8);
					try {
						await db.prepare('INSERT INTO eyes (code, hash, data, created) VALUES (?1, ?2, ?3, ?4)').bind(code, hash, text, now()).run();
						return json({ code });
					} catch {
						// the code is taken (or the same preset was just stored): try again
						const again = await db.prepare('SELECT code FROM eyes WHERE hash = ?1').bind(hash).first();
						if (again) return json({ code: again.code });
					}
				}
				return json({ error: 'busy' }, 503);
			}

			const eyes = path.match(/^\/v1\/eyes\/([A-Za-z0-9]{8})$/);
			if (request.method === 'GET' && eyes) {
				const row = await db.prepare('SELECT data FROM eyes WHERE code = ?1').bind(eyes[1]).first();
				if (!row) return json({ error: 'not_found' }, 404);
				return new Response(row.data, { headers: { 'content-type': 'text/plain; charset=utf-8', 'cache-control': 'public, max-age=86400' } });
			}

			if (path === '') return json({ service: 'Freedom Client', ok: true });
			return json({ error: 'not_found' }, 404);
		} catch (error) {
			return json({ error: 'internal' }, 500);
		}
	},
};
