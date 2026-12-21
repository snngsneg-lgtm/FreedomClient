// Freedom Client service and site (Cloudflare Worker + D1 database bound as DB).
//
// - Site: the page at / (leaderboard, titles, accounts), see page.html.
// - Presence: every running Freedom Client tells which server it is on and under which names,
//   so clients can mark each other (scoreboard, server browser) and count Freedom players.
// - Accounts: e-mail + password + the nickname in the game. The e-mail is confirmed with a link.
//   The statistics a client sends with its heartbeat go to the account of its nickname, and so does
//   the time played with Freedom Client (counted for every nickname, also before it is registered).
//   Optionally an account makes a client key (fc_account_key in the client): from then on only the
//   client with the key counts for that nickname and wears its title.
// - Eyes presets: a shared preset ("FCEYES1:...") is stored under a short code.
//
// The page can also live elsewhere (GitHub Pages): the API answers any origin (CORS), and the
// page signs in with a token in the Authorization header, not with a cookie.
//
// Settings (wrangler.toml [vars] or dashboard -> Settings -> Variables):
//   SITE_URL        https://freedomclient.github.io   (where the page is: links in the e-mails)
//   MAIL_FROM_NAME  FreedomClient
//   GMAIL_USER      the Gmail address the mails come from, e.g. freedomclient.noreply@gmail.com
// Secrets (dashboard: type Secret, or npx wrangler secret put ...):
//   GMAIL_APP_PASSWORD  an app password of that Gmail (Google account -> Security -> App passwords)
//   (or RESEND_API_KEY + MAIL_FROM, once there is an own domain)
//   DEV_MAIL=1 (local tests only): no mail is sent, the link comes back in the answer.
//
// Endpoints (all JSON unless noted):
//   POST /v1/presence {id, server, names[], title, version, key?, stats?{saves,aleds,runs,freezes}}
//                                                     -> {ok, players[], titles {name: title}, registered[]}
//   POST /v1/leave    {id}                             -> {ok}
//   GET  /v1/servers                                   -> {players, servers: {"ip:port": [names]}}
//   POST /v1/eyes     text "FCEYES1:..."               -> {code}
//   GET  /v1/eyes/<code>                               -> text "FCEYES1:..."
//   GET  /v1/top?by=score|saves|aleds|runs|hours&page=0 -> {players: [...], total}
//   GET  /v1/player/<nick>                             -> {player}
//   GET  /v1/summary                                   -> {accounts, online}
//   POST /v1/auth/register {email, nick, password}     -> {ok}  (sends the confirmation mail)
//   POST /v1/auth/verify {token}                       -> {ok, token}  (the token from the mail)
//   POST /v1/auth/resend {email}                       -> {ok}
//   POST /v1/auth/login {login, password}              -> {ok, token}  (then Authorization: Bearer <token>)
//   POST /v1/auth/logout                               -> {ok}
//   POST /v1/auth/forgot {email}                       -> {ok}  (sends a reset mail)
//   POST /v1/auth/reset {token, password}              -> {ok}
//   GET  /v1/me                                        -> {account}
//   POST /v1/me/key                                    -> {key}  (a new client key, shown once)
//   POST /v1/me/password {old, password}               -> {ok}

import { connect } from 'cloudflare:sockets';
import PAGE from './page.html';

const PRESENCE_TTL = 200; // seconds a heartbeat counts (clients send one every 90 s)
const CODE_CHARS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789';
const ID_RE = /^[A-Za-z0-9]{16,64}$/;
const SERVER_RE = /^[0-9A-Za-z.:\[\]_-]{3,64}$/;
const EMAIL_RE = /^[^\s@]{1,64}@[^\s@]{1,190}\.[^\s@]{2,}$/;
const KEY_RE = /^fc_[A-Za-z0-9]{32}$/;
const MAX_EYES_SIZE = 256 * 1024;
const SESSION_DAYS = 30;
const VERIFY_HOURS = 48;
const RESET_HOURS = 2;
const PBKDF2_ITERATIONS = 100000; // the most Workers allow

// titles, the same as in the client (run_stats.cpp)
const TITLE_SCORES = [0, 10, 50, 150, 400, 1000, 2500];
const score = (s) => s.saves + 3 * s.aleds + Math.floor(s.runs / 5);
function titleFor(points) {
	let title = 0;
	for (let i = 0; i < TITLE_SCORES.length; ++i) if (points >= TITLE_SCORES[i]) title = i;
	return title;
}

// how fast statistics can grow between two heartbeats (per second of play), so a typed-in
// fc_stats_saves 999999 does not land on the leaderboard
const GROWTH = { saves: 0.5, aleds: 0.2, runs: 0.05, freezes: 1 };
const GROWTH_MAX_SECONDS = 6 * 3600;
// the first statistics of an account (what the client counted before) are taken up to this
const IMPORT_MAX = { saves: 3000, aleds: 1000, runs: 5000, freezes: 50000 };
const STAT_KEYS = ['saves', 'aleds', 'runs', 'freezes'];

let schemaReady = false;

async function ensureSchema(db) {
	if (schemaReady) return;
	await db.batch([
		db.prepare('CREATE TABLE IF NOT EXISTS presence (id TEXT PRIMARY KEY, server TEXT NOT NULL, names TEXT NOT NULL, version TEXT, updated INTEGER NOT NULL)'),
		db.prepare('CREATE INDEX IF NOT EXISTS presence_updated ON presence (updated)'),
		db.prepare('CREATE INDEX IF NOT EXISTS presence_server ON presence (server)'),
		db.prepare('CREATE TABLE IF NOT EXISTS eyes (code TEXT PRIMARY KEY, hash TEXT NOT NULL UNIQUE, data TEXT NOT NULL, created INTEGER NOT NULL)'),
		db.prepare(
			'CREATE TABLE IF NOT EXISTS users (id INTEGER PRIMARY KEY AUTOINCREMENT, email TEXT NOT NULL UNIQUE, nick TEXT NOT NULL, nick_key TEXT NOT NULL UNIQUE, ' +
				'pass TEXT NOT NULL, verified INTEGER NOT NULL DEFAULT 0, created INTEGER NOT NULL, key_hash TEXT UNIQUE, ' +
				'saves INTEGER NOT NULL DEFAULT 0, aleds INTEGER NOT NULL DEFAULT 0, runs INTEGER NOT NULL DEFAULT 0, freezes INTEGER NOT NULL DEFAULT 0, ' +
				'score INTEGER NOT NULL DEFAULT 0, last_report TEXT, stats_updated INTEGER, seen INTEGER)'
		),
		db.prepare('CREATE INDEX IF NOT EXISTS users_score ON users (verified, score DESC)'),
		db.prepare('CREATE TABLE IF NOT EXISTS sessions (hash TEXT PRIMARY KEY, user_id INTEGER NOT NULL, expires INTEGER NOT NULL)'),
		db.prepare('CREATE TABLE IF NOT EXISTS mail_tokens (hash TEXT PRIMARY KEY, user_id INTEGER NOT NULL, kind TEXT NOT NULL, expires INTEGER NOT NULL)'),
		db.prepare('CREATE TABLE IF NOT EXISTS limits (key TEXT PRIMARY KEY, count INTEGER NOT NULL, until INTEGER NOT NULL)'),
		// time in the game with Freedom Client, by nickname (also before the nickname is registered)
		db.prepare('CREATE TABLE IF NOT EXISTS playtime (nick_key TEXT PRIMARY KEY, seconds INTEGER NOT NULL, updated INTEGER NOT NULL)'),
	]);
	// columns that came later: add them to old tables
	for (const sql of ['ALTER TABLE presence ADD COLUMN title INTEGER NOT NULL DEFAULT -1', 'ALTER TABLE presence ADD COLUMN user_id INTEGER']) {
		try {
			await db.prepare(sql).run();
		} catch {
			// it is there already
		}
	}
	schemaReady = true;
}

const now = () => Math.floor(Date.now() / 1000);

// the API is open to pages on any site: nothing rides on cookies, a session is a bearer token
const CORS = {
	'access-control-allow-origin': '*',
	'access-control-allow-methods': 'GET, POST, OPTIONS',
	'access-control-allow-headers': 'content-type, authorization',
	'access-control-max-age': '86400',
};

function json(obj, status = 200, headers = {}) {
	return new Response(JSON.stringify(obj), {
		status,
		headers: { 'content-type': 'application/json; charset=utf-8', ...CORS, ...headers },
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
		const value = JSON.parse(text);
		return value && typeof value === 'object' ? value : null;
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

const hex = (buffer) => [...new Uint8Array(buffer)].map((b) => b.toString(16).padStart(2, '0')).join('');

async function sha256(text) {
	return hex(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text)));
}

function cleanNames(names) {
	if (!Array.isArray(names)) return [];
	return names.filter((n) => typeof n === 'string' && n.length > 0 && n.length <= 32).slice(0, 2);
}

// ---- passwords ------------------------------------------------------------------------------

async function pbkdf2(password, salt, iterations) {
	const material = await crypto.subtle.importKey('raw', new TextEncoder().encode(password), 'PBKDF2', false, ['deriveBits']);
	return hex(await crypto.subtle.deriveBits({ name: 'PBKDF2', hash: 'SHA-256', salt: new TextEncoder().encode(salt), iterations }, material, 256));
}

async function hashPassword(password) {
	const salt = randomCode(24);
	return `pbkdf2$${PBKDF2_ITERATIONS}$${salt}$${await pbkdf2(password, salt, PBKDF2_ITERATIONS)}`;
}

function sameText(a, b) {
	if (a.length !== b.length) return false;
	let diff = 0;
	for (let i = 0; i < a.length; ++i) diff |= a.charCodeAt(i) ^ b.charCodeAt(i);
	return diff === 0;
}

async function checkPassword(password, stored) {
	const [kind, iterations, salt, hash] = String(stored).split('$');
	if (kind !== 'pbkdf2') return false;
	return sameText(await pbkdf2(password, salt, Number(iterations)), hash);
}

// ---- nicknames ------------------------------------------------------------------------------

// a DDNet name: at most 15 bytes, no control characters, no spaces at the ends
function cleanNick(nick) {
	if (typeof nick !== 'string') return null;
	nick = nick.normalize('NFC');
	if (nick !== nick.trim() || nick.length === 0) return null;
	if (new TextEncoder().encode(nick).length > 15) return null;
	if (/[\u0000-\u001f\u007f-\u009f\u200b-\u200f\u2028-\u202e\u2060-\u206f\ufeff]/.test(nick)) return null;
	return nick;
}
const nickKey = (nick) => nick.normalize('NFC').toLowerCase();

// ---- limits (per address, against guessing and mail floods) --------------------------------

async function overLimit(db, key, max, seconds) {
	const time = now();
	const row = await db.prepare('SELECT count, until FROM limits WHERE key = ?1').bind(key).first();
	if (!row || row.until < time) {
		await db.prepare('INSERT INTO limits (key, count, until) VALUES (?1, 1, ?2) ON CONFLICT(key) DO UPDATE SET count = 1, until = ?2').bind(key, time + seconds).run();
		return false;
	}
	if (row.count >= max) return true;
	await db.prepare('UPDATE limits SET count = count + 1 WHERE key = ?1').bind(key).run();
	return false;
}

const clientIp = (request) => request.headers.get('cf-connecting-ip') || 'local';

// ---- mail -----------------------------------------------------------------------------------

function siteUrl(env, request) {
	return (env.SITE_URL || new URL(request.url).origin).replace(/\/+$/, '');
}

const escapeHtml = (text) => String(text).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);

function mailBody(nick, lines, link, button) {
	const text = `${nick},\n\n${lines.join('\n')}\n\n${link}\n\nFreedomClient`;
	const html =
		`<div style="font-family:Arial,sans-serif;font-size:15px;color:#222;max-width:480px">` +
		`<p>${escapeHtml(nick)},</p>${lines.map((l) => `<p>${escapeHtml(l)}</p>`).join('')}` +
		`<p><a href="${escapeHtml(link)}" style="display:inline-block;padding:10px 18px;background:#222;color:#fff;text-decoration:none;border-radius:4px">${escapeHtml(button)}</a></p>` +
		`<p style="color:#888;font-size:13px">${escapeHtml(link)}</p><p style="color:#888;font-size:13px">FreedomClient</p></div>`;
	return { text, html };
}

function base64(text) {
	const bytes = new TextEncoder().encode(text);
	let binary = '';
	for (let i = 0; i < bytes.length; i += 0x8000) binary += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
	return btoa(binary);
}
const wrap76 = (text) => text.replace(/.{1,76}/g, '$&\r\n');
const mimeWord = (text) => `=?UTF-8?B?${base64(text)}?=`;

// a mail through SMTP over TLS (Gmail: smtp.gmail.com:465, the login is the address and an app password)
async function smtpSend({ host, port, tls, user, pass, fromName, to, subject, body }) {
	const socket = connect({ hostname: host, port }, { secureTransport: tls ? 'on' : 'off' });
	const writer = socket.writable.getWriter();
	const reader = socket.readable.getReader();
	const encoder = new TextEncoder();
	const decoder = new TextDecoder();
	let buffer = '';
	async function reply() {
		for (;;) {
			const lines = buffer.split('\r\n');
			for (let i = 0; i < lines.length - 1; ++i) {
				if (/^\d{3}( |$)/.test(lines[i])) {
					buffer = lines.slice(i + 1).join('\r\n');
					return { code: Number(lines[i].slice(0, 3)), text: lines.slice(0, i + 1).join(' | ') };
				}
			}
			const { value, done } = await reader.read();
			if (done) throw new Error('smtp: connection closed');
			buffer += decoder.decode(value, { stream: true });
		}
	}
	async function expect(codes, what) {
		const r = await reply();
		if (!codes.includes(r.code)) throw new Error(`smtp ${what}: ${r.text}`);
	}
	async function send(line, codes, what) {
		await writer.write(encoder.encode(`${line}\r\n`));
		await expect(codes, what);
	}
	const boundary = `fc${randomCode(24)}`;
	const domain = user.split('@')[1] || 'localhost';
	const message = [
		`From: ${mimeWord(fromName)} <${user}>`,
		`To: <${to}>`,
		`Subject: ${mimeWord(subject)}`,
		`Date: ${new Date().toUTCString().replace('GMT', '+0000')}`,
		`Message-ID: <${randomCode(24)}@${domain}>`,
		'MIME-Version: 1.0',
		`Content-Type: multipart/alternative; boundary="${boundary}"`,
		'',
		`--${boundary}`,
		'Content-Type: text/plain; charset=utf-8',
		'Content-Transfer-Encoding: base64',
		'',
		wrap76(base64(body.text)),
		`--${boundary}`,
		'Content-Type: text/html; charset=utf-8',
		'Content-Transfer-Encoding: base64',
		'',
		wrap76(base64(body.html)),
		`--${boundary}--`,
		'',
	].join('\r\n');
	try {
		await expect([220], 'greeting');
		await send('EHLO freedomclient', [250], 'EHLO');
		await send('AUTH LOGIN', [334], 'AUTH');
		await send(base64(user), [334], 'AUTH user');
		await send(base64(pass), [235], 'AUTH password');
		await send(`MAIL FROM:<${user}>`, [250], 'MAIL FROM');
		await send(`RCPT TO:<${to}>`, [250, 251], 'RCPT TO');
		await send('DATA', [354], 'DATA');
		await send(`${message}\r\n.`, [250], 'message');
		await writer.write(encoder.encode('QUIT\r\n'));
	} finally {
		try {
			await socket.close();
		} catch {
			// closed already
		}
	}
}

// sends a mail; with DEV_MAIL=1 nothing is sent and the link is given back to the caller
async function sendMail(env, to, subject, body, link) {
	if (env.DEV_MAIL === '1') {
		console.log(`[mail to ${to}] ${subject}: ${link}`);
		return { ok: true, dev_link: link };
	}
	const fromName = env.MAIL_FROM_NAME || 'FreedomClient';
	if (env.GMAIL_USER && env.GMAIL_APP_PASSWORD) {
		try {
			await smtpSend({
				host: env.SMTP_HOST || 'smtp.gmail.com',
				port: Number(env.SMTP_PORT || 465),
				tls: env.SMTP_TLS !== 'off',
				user: env.GMAIL_USER,
				pass: env.GMAIL_APP_PASSWORD.replace(/\s+/g, ''), // Google shows it in groups of four
				fromName,
				to,
				subject,
				body,
			});
			return { ok: true };
		} catch (error) {
			console.log(`mail failed: ${error.message}`);
			return { ok: false };
		}
	}
	const from = env.MAIL_FROM;
	let response;
	if (env.RESEND_API_KEY) {
		response = await fetch('https://api.resend.com/emails', {
			method: 'POST',
			headers: { authorization: `Bearer ${env.RESEND_API_KEY}`, 'content-type': 'application/json' },
			body: JSON.stringify({ from: `${fromName} <${from}>`, to: [to], subject, html: body.html, text: body.text }),
		});
	} else {
		console.log('no mail service set up (GMAIL_USER + GMAIL_APP_PASSWORD, or RESEND_API_KEY)');
		return { ok: false };
	}
	if (!response.ok) console.log(`mail failed: ${response.status} ${await response.text()}`);
	return { ok: response.ok };
}

async function newMailToken(db, userId, kind, hours) {
	const token = randomCode(40);
	await db.prepare('DELETE FROM mail_tokens WHERE user_id = ?1 AND kind = ?2').bind(userId, kind).run();
	await db.prepare('INSERT INTO mail_tokens (hash, user_id, kind, expires) VALUES (?1, ?2, ?3, ?4)').bind(await sha256(token), userId, kind, now() + hours * 3600).run();
	return token;
}

async function takeMailToken(db, token, kind) {
	if (typeof token !== 'string' || !/^[A-Za-z0-9]{40}$/.test(token)) return null;
	const hash = await sha256(token);
	const row = await db.prepare('SELECT user_id, expires FROM mail_tokens WHERE hash = ?1 AND kind = ?2').bind(hash, kind).first();
	if (!row) return null;
	await db.prepare('DELETE FROM mail_tokens WHERE hash = ?1').bind(hash).run();
	return row.expires >= now() ? row.user_id : null;
}

async function sendVerifyMail(db, env, request, user) {
	const token = await newMailToken(db, user.id, 'verify', VERIFY_HOURS);
	const link = `${siteUrl(env, request)}/#/verify?t=${token}`;
	const body = mailBody(user.nick, [`Подтверди почту для аккаунта FreedomClient с ником «${user.nick}».`, 'Если ты не регистрировался, просто удали это письмо.'], link, 'Подтвердить почту');
	return sendMail(env, user.email, 'FreedomClient: подтверждение почты', body, link);
}

// ---- sessions -------------------------------------------------------------------------------

function bearer(request) {
	const match = (request.headers.get('authorization') || '').match(/^Bearer ([A-Za-z0-9]{40})$/);
	return match ? match[1] : null;
}

async function newSession(db, userId) {
	const token = randomCode(40);
	await db.prepare('INSERT INTO sessions (hash, user_id, expires) VALUES (?1, ?2, ?3)').bind(await sha256(token), userId, now() + SESSION_DAYS * 86400).run();
	return token;
}

async function currentUser(db, request) {
	const token = bearer(request);
	if (!token) return null;
	const row = await db
		.prepare('SELECT users.* FROM sessions JOIN users ON users.id = sessions.user_id WHERE sessions.hash = ?1 AND sessions.expires >= ?2')
		.bind(await sha256(token), now())
		.first();
	return row || null;
}

// ---- public views ---------------------------------------------------------------------------

// accounts with their time played; on the leaderboard once there are statistics or time
const USERS_WITH_PLAY = 'users LEFT JOIN playtime ON playtime.nick_key = users.nick_key';
const PLAY = 'COALESCE(playtime.seconds, 0)';
const USER_COLUMNS = `users.*, ${PLAY} AS play`;
const LISTED = 'verified = 1 AND (stats_updated IS NOT NULL OR playtime.seconds > 0)';

function publicPlayer(row, rank) {
	const player = {
		nick: row.nick,
		title: titleFor(row.score),
		score: row.score,
		saves: row.saves,
		aleds: row.aleds,
		runs: row.runs,
		freezes: row.freezes,
		hours: Math.floor((row.play || 0) / 360) / 10,
		since: row.created,
		seen: row.seen || null,
	};
	if (rank !== undefined) player.rank = rank;
	return player;
}

// ---- statistics from the client -------------------------------------------------------------

function cleanStats(stats) {
	if (!stats || typeof stats !== 'object') return null;
	const out = {};
	for (const k of STAT_KEYS) {
		const v = stats[k];
		if (!Number.isInteger(v) || v < 0 || v > 2000000000) return null;
		out[k] = v;
	}
	return out;
}

// adds what the client counted since its last report, no faster than GROWTH allows
function applyStats(user, reported, time) {
	const last = user.last_report ? JSON.parse(user.last_report) : null;
	const elapsed = Math.min(Math.max(time - (user.stats_updated || time), 0), GROWTH_MAX_SECONDS);
	const totals = {};
	for (const k of STAT_KEYS) {
		let delta;
		if (!last) delta = Math.min(reported[k], IMPORT_MAX[k]);
		else if (reported[k] >= last[k]) delta = Math.min(reported[k] - last[k], Math.ceil(elapsed * GROWTH[k]) + 2);
		else delta = Math.min(reported[k], Math.ceil(elapsed * GROWTH[k]) + 2); // the client was reset
		totals[k] = user[k] + delta;
	}
	return totals;
}

// ---- the routes -----------------------------------------------------------------------------

async function handle(request, env, ctx) {
	const db = env.DB;
	const url = new URL(request.url);
	const path = url.pathname.replace(/\/+$/, '');
	const method = request.method;

	if (method === 'OPTIONS') return new Response(null, { status: 204, headers: CORS });
	if (method === 'GET' && (path === '' || path === '/index.html'))
		return new Response(PAGE, { headers: { 'content-type': 'text/html; charset=utf-8', 'cache-control': 'public, max-age=300' } });
	if (!db) return json({ error: 'no_database' }, 500);
	await ensureSchema(db);

	if (method === 'POST' && path === '/v1/presence') {
		const body = await readJson(request, 4096);
		const names = cleanNames(body && body.names);
		if (!body || !ID_RE.test(body.id || '') || !SERVER_RE.test(body.server || '') || names.length === 0) return json({ error: 'invalid' }, 400);
		const time = now();
		let title = Number.isInteger(body.title) ? Math.min(Math.max(body.title, -1), 6) : -1;

		// the account this client speaks for: the one of its key, or else the one of its nickname
		// (only accounts without a key: a key means only that client counts)
		let user = null;
		if (typeof body.key === 'string' && KEY_RE.test(body.key))
			user = await db.prepare('SELECT * FROM users WHERE key_hash = ?1 AND verified = 1').bind(await sha256(body.key)).first();
		if (!user) user = await db.prepare('SELECT * FROM users WHERE nick_key = ?1 AND verified = 1 AND key_hash IS NULL').bind(nickKey(names[0])).first();
		if (user) {
			const reported = cleanStats(body.stats);
			if (reported) {
				const totals = applyStats(user, reported, time);
				const points = score(totals);
				await db
					.prepare('UPDATE users SET saves = ?1, aleds = ?2, runs = ?3, freezes = ?4, score = ?5, last_report = ?6, stats_updated = ?7, seen = ?7 WHERE id = ?8')
					.bind(totals.saves, totals.aleds, totals.runs, totals.freezes, points, JSON.stringify(reported), time, user.id)
					.run();
				user.score = points;
				user.stats_updated = time;
			} else await db.prepare('UPDATE users SET seen = ?1 WHERE id = ?2').bind(time, user.id).run();
			// the account's title once it has statistics (an older client sends none: keep its own)
			if (user.stats_updated) title = titleFor(user.score);
		}

		// protected nicknames (accounts with a key) among the ones here and in this heartbeat
		const protectedOwner = async (keys) => {
			const owners = new Map();
			if (keys.length === 0) return owners;
			const { results: rows } = await db
				.prepare(`SELECT id, nick_key FROM users WHERE verified = 1 AND key_hash IS NOT NULL AND nick_key IN (${keys.map((_, i) => `?${i + 1}`).join(',')})`)
				.bind(...keys)
				.all();
			for (const row of rows) owners.set(row.nick_key, row.id);
			return owners;
		};

		// time played: from the last heartbeat of this game session, for the names it had then and now
		const previous = await db.prepare('SELECT updated, names FROM presence WHERE id = ?1').bind(body.id).first();
		if (previous) {
			const gap = time - previous.updated;
			const before = JSON.parse(previous.names).map(nickKey);
			const keys = [...new Set(names.map(nickKey).filter((k) => before.includes(k)))];
			if (gap > 0 && gap <= PRESENCE_TTL && keys.length > 0) {
				const owners = await protectedOwner(keys);
				const counted = keys.filter((k) => !owners.has(k) || (user && owners.get(k) === user.id));
				// at most the real time since the last count of the nickname, even from several clients
				if (counted.length > 0)
					await db.batch(
						counted.map((k) =>
							db
								.prepare('INSERT INTO playtime (nick_key, seconds, updated) VALUES (?1, ?2, ?3) ON CONFLICT(nick_key) DO UPDATE SET seconds = seconds + MAX(0, MIN(?2, ?3 - updated)), updated = ?3')
								.bind(k, gap, time)
						)
					);
			}
		}

		await db
			.prepare(
				'INSERT INTO presence (id, server, names, version, updated, title, user_id) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7) ' +
					'ON CONFLICT(id) DO UPDATE SET server = ?2, names = ?3, version = ?4, updated = ?5, title = ?6, user_id = ?7'
			)
			.bind(body.id, body.server, JSON.stringify(names), String(body.version || '').slice(0, 32), time, title, user ? user.id : null)
			.run();
		const { results } = await db.prepare('SELECT names, title, user_id FROM presence WHERE server = ?1 AND updated >= ?2').bind(body.server, time - PRESENCE_TTL).all();

		// protected nicknames on this server: their title only comes from the client with the key
		const owners = await protectedOwner([...new Set(results.flatMap((r) => JSON.parse(r.names)).map(nickKey))]);
		const players = [];
		const titles = {};
		const registered = [];
		for (const row of results) {
			for (const name of JSON.parse(row.names)) {
				players.push(name);
				const owner = owners.get(nickKey(name));
				if (owner !== undefined) {
					if (row.user_id !== owner) continue; // someone else under a protected nickname
					registered.push(name);
				}
				if (row.title >= 0) titles[name] = row.title;
			}
		}
		if (Math.random() < 0.02)
			ctx.waitUntil(
				db.batch([
					db.prepare('DELETE FROM presence WHERE updated < ?1').bind(time - 3600),
					db.prepare('DELETE FROM sessions WHERE expires < ?1').bind(time),
					db.prepare('DELETE FROM mail_tokens WHERE expires < ?1').bind(time),
					db.prepare('DELETE FROM limits WHERE until < ?1').bind(time),
				])
			);
		return json({ ok: true, players, titles, registered, account: user ? user.nick : null });
	}

	if (method === 'POST' && path === '/v1/leave') {
		const body = await readJson(request, 1024);
		if (body && ID_RE.test(body.id || '')) await db.prepare('DELETE FROM presence WHERE id = ?1').bind(body.id).run();
		return json({ ok: true });
	}

	if (method === 'GET' && path === '/v1/servers') {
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

	if (method === 'POST' && path === '/v1/eyes') {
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
	if (method === 'GET' && eyes) {
		const row = await db.prepare('SELECT data FROM eyes WHERE code = ?1').bind(eyes[1]).first();
		if (!row) return json({ error: 'not_found' }, 404);
		return new Response(row.data, { headers: { 'content-type': 'text/plain; charset=utf-8', 'cache-control': 'public, max-age=86400' } });
	}

	// ---- leaderboard ----

	if (method === 'GET' && path === '/v1/top') {
		const by = ['score', 'saves', 'aleds', 'runs', 'hours'].includes(url.searchParams.get('by')) ? url.searchParams.get('by') : 'score';
		const order = by === 'hours' ? 'play' : by;
		const page = Math.min(Math.max(parseInt(url.searchParams.get('page') || '0', 10) || 0, 0), 1000);
		const size = 50;
		const { results } = await db
			.prepare(`SELECT ${USER_COLUMNS} FROM ${USERS_WITH_PLAY} WHERE ${LISTED} ORDER BY ${order} DESC, score DESC, play DESC, users.id ASC LIMIT ?1 OFFSET ?2`)
			.bind(size, page * size)
			.all();
		const total = await db.prepare(`SELECT COUNT(*) AS n FROM ${USERS_WITH_PLAY} WHERE ${LISTED}`).first();
		return json({ by, page, size, total: total.n, players: results.map((r, i) => publicPlayer(r, page * size + i + 1)) }, 200, { 'cache-control': 'public, max-age=30' });
	}

	const playerMatch = path.match(/^\/v1\/player\/(.+)$/);
	if (method === 'GET' && playerMatch) {
		let nick;
		try {
			nick = decodeURIComponent(playerMatch[1]);
		} catch {
			return json({ error: 'not_found' }, 404);
		}
		const row = await db.prepare(`SELECT ${USER_COLUMNS} FROM ${USERS_WITH_PLAY} WHERE users.nick_key = ?1 AND verified = 1`).bind(nickKey(nick)).first();
		if (!row) return json({ error: 'not_found' }, 404);
		let rank = null;
		if (row.stats_updated || row.play > 0) {
			const higher = await db
				.prepare(`SELECT COUNT(*) AS n FROM ${USERS_WITH_PLAY} WHERE ${LISTED} AND (score > ?1 OR (score = ?1 AND ${PLAY} > ?2) OR (score = ?1 AND ${PLAY} = ?2 AND users.id < ?3))`)
				.bind(row.score, row.play, row.id)
				.first();
			rank = higher.n + 1;
		}
		const online = await db.prepare('SELECT server FROM presence WHERE user_id = ?1 AND updated >= ?2 LIMIT 1').bind(row.id, now() - PRESENCE_TTL).first();
		return json({ player: { ...publicPlayer(row, rank ?? undefined), linked: !!row.stats_updated, protected: !!row.key_hash, online: !!online } });
	}

	if (method === 'GET' && path === '/v1/summary') {
		const accounts = await db.prepare('SELECT COUNT(*) AS n FROM users WHERE verified = 1').first();
		const online = await db.prepare('SELECT names FROM presence WHERE updated >= ?1').bind(now() - PRESENCE_TTL).all();
		const players = online.results.reduce((n, r) => n + JSON.parse(r.names).length, 0);
		return json({ accounts: accounts.n, online: players }, 200, { 'cache-control': 'public, max-age=15' });
	}

	// ---- accounts ----

	if (path.startsWith('/v1/auth/') || path.startsWith('/v1/me')) {
		const ip = clientIp(request);

		if (method === 'GET' && path === '/v1/me') {
			let user = await currentUser(db, request);
			if (!user) return json({ error: 'signed_out' }, 401);
			const play = await db.prepare('SELECT seconds FROM playtime WHERE nick_key = ?1').bind(user.nick_key).first();
			user = { ...user, play: play ? play.seconds : 0 };
			return json({ account: { ...publicPlayer(user), email: user.email, verified: !!user.verified, has_key: !!user.key_hash, linked: !!user.stats_updated } }, 200, { 'cache-control': 'no-store' });
		}

		if (method !== 'POST') return json({ error: 'not_found' }, 404);
		// sessions are bearer tokens (no cookies), so other sites cannot act for a signed-in user
		if (!(request.headers.get('content-type') || '').startsWith('application/json')) return json({ error: 'invalid' }, 400);
		const body = (await readJson(request, 4096)) || {};

		if (path === '/v1/auth/verify') {
			if (await overLimit(db, `verify:${ip}`, 30, 3600)) return json({ error: 'too_many' }, 429);
			const userId = await takeMailToken(db, body.token, 'verify');
			if (!userId) return json({ error: 'bad_token' }, 400);
			const user = await db.prepare('SELECT * FROM users WHERE id = ?1').bind(userId).first();
			if (!user) return json({ error: 'bad_token' }, 400);
			// the nickname could have been taken meanwhile by an account that was confirmed first
			const taken = await db.prepare('SELECT id FROM users WHERE nick_key = ?1 AND verified = 1 AND id != ?2').bind(user.nick_key, user.id).first();
			if (taken) return json({ error: 'nick_taken' }, 409);
			await db.prepare('UPDATE users SET verified = 1 WHERE id = ?1').bind(userId).run();
			await db.prepare('DELETE FROM users WHERE nick_key = ?1 AND verified = 0 AND id != ?2').bind(user.nick_key, user.id).run();
			return json({ ok: true, nick: user.nick, token: await newSession(db, userId) });
		}

		if (path === '/v1/auth/register') {
			const email = typeof body.email === 'string' ? body.email.trim().toLowerCase() : '';
			const nick = cleanNick(body.nick);
			const password = typeof body.password === 'string' ? body.password : '';
			if (!EMAIL_RE.test(email) || email.length > 254) return json({ error: 'bad_email' }, 400);
			if (!nick) return json({ error: 'bad_nick' }, 400);
			if (password.length < 8 || password.length > 200) return json({ error: 'bad_password' }, 400);
			if (await overLimit(db, `register:${ip}`, 5, 3600)) return json({ error: 'too_many' }, 429);

			const takenNick = await db.prepare('SELECT id FROM users WHERE nick_key = ?1 AND verified = 1').bind(nickKey(nick)).first();
			if (takenNick) return json({ error: 'nick_taken' }, 409);
			const existing = await db.prepare('SELECT * FROM users WHERE email = ?1').bind(email).first();
			if (existing && existing.verified) return json({ error: 'email_taken' }, 409);
			// an unconfirmed registration with the same nickname or e-mail is replaced by the new one
			await db.prepare('DELETE FROM users WHERE verified = 0 AND (email = ?1 OR nick_key = ?2)').bind(email, nickKey(nick)).run();
			const user = await db
				.prepare('INSERT INTO users (email, nick, nick_key, pass, created) VALUES (?1, ?2, ?3, ?4, ?5) RETURNING *')
				.bind(email, nick, nickKey(nick), await hashPassword(password), now())
				.first();
			const mail = await sendVerifyMail(db, env, request, user);
			if (!mail.ok) return json({ error: 'mail_failed' }, 502);
			return json({ ok: true, ...(mail.dev_link ? { dev_link: mail.dev_link } : {}) });
		}

		if (path === '/v1/auth/resend') {
			const email = typeof body.email === 'string' ? body.email.trim().toLowerCase() : '';
			if (await overLimit(db, `mail:${ip}`, 5, 3600)) return json({ error: 'too_many' }, 429);
			const user = await db.prepare('SELECT * FROM users WHERE email = ?1 AND verified = 0').bind(email).first();
			// the same answer whether the address is known or not
			if (!user) return json({ ok: true });
			const mail = await sendVerifyMail(db, env, request, user);
			return json({ ok: true, ...(mail.dev_link ? { dev_link: mail.dev_link } : {}) });
		}

		if (path === '/v1/auth/login') {
			const login = typeof body.login === 'string' ? body.login.trim() : '';
			const password = typeof body.password === 'string' ? body.password : '';
			if (await overLimit(db, `login:${ip}`, 20, 900)) return json({ error: 'too_many' }, 429);
			const user = login.includes('@')
				? await db.prepare('SELECT * FROM users WHERE email = ?1').bind(login.toLowerCase()).first()
				: await db.prepare('SELECT * FROM users WHERE nick_key = ?1 ORDER BY verified DESC LIMIT 1').bind(nickKey(login)).first();
			if (!user || !(await checkPassword(password, user.pass))) return json({ error: 'wrong_login' }, 401);
			if (!user.verified) return json({ error: 'not_verified', email: user.email }, 403);
			return json({ ok: true, token: await newSession(db, user.id) });
		}

		if (path === '/v1/auth/logout') {
			const token = bearer(request);
			if (token) await db.prepare('DELETE FROM sessions WHERE hash = ?1').bind(await sha256(token)).run();
			return json({ ok: true });
		}

		if (path === '/v1/auth/forgot') {
			const email = typeof body.email === 'string' ? body.email.trim().toLowerCase() : '';
			if (await overLimit(db, `mail:${ip}`, 5, 3600)) return json({ error: 'too_many' }, 429);
			const user = await db.prepare('SELECT * FROM users WHERE email = ?1 AND verified = 1').bind(email).first();
			if (!user) return json({ ok: true });
			const token = await newMailToken(db, user.id, 'reset', RESET_HOURS);
			const link = `${siteUrl(env, request)}/#/reset?t=${token}`;
			const mail = await sendMail(env, user.email, 'FreedomClient: новый пароль', mailBody(user.nick, ['Кто-то (надеемся, ты) попросил сменить пароль. Ссылка работает 2 часа.', 'Если это не ты, просто удали письмо.'], link, 'Сменить пароль'), link);
			return json({ ok: true, ...(mail.dev_link ? { dev_link: mail.dev_link } : {}) });
		}

		if (path === '/v1/auth/reset') {
			const password = typeof body.password === 'string' ? body.password : '';
			if (password.length < 8 || password.length > 200) return json({ error: 'bad_password' }, 400);
			if (await overLimit(db, `reset:${ip}`, 10, 3600)) return json({ error: 'too_many' }, 429);
			const userId = await takeMailToken(db, body.token, 'reset');
			if (!userId) return json({ error: 'bad_token' }, 400);
			await db.batch([db.prepare('UPDATE users SET pass = ?1 WHERE id = ?2').bind(await hashPassword(password), userId), db.prepare('DELETE FROM sessions WHERE user_id = ?1').bind(userId)]);
			return json({ ok: true });
		}

		const user = await currentUser(db, request);
		if (!user) return json({ error: 'signed_out' }, 401);

		if (path === '/v1/me/key') {
			const key = `fc_${randomCode(32)}`;
			// a new key: the client starts counting from what it reports next
			await db.prepare('UPDATE users SET key_hash = ?1, last_report = CASE WHEN stats_updated IS NULL THEN NULL ELSE last_report END WHERE id = ?2').bind(await sha256(key), user.id).run();
			return json({ key });
		}

		if (path === '/v1/me/password') {
			const password = typeof body.password === 'string' ? body.password : '';
			if (password.length < 8 || password.length > 200) return json({ error: 'bad_password' }, 400);
			if (!(await checkPassword(String(body.old || ''), user.pass))) return json({ error: 'wrong_login' }, 401);
			await db.prepare('UPDATE users SET pass = ?1 WHERE id = ?2').bind(await hashPassword(password), user.id).run();
			return json({ ok: true });
		}
	}

	if (path === '') return json({ service: 'Freedom Client', ok: true });
	return json({ error: 'not_found' }, 404);
}

export default {
	async fetch(request, env, ctx) {
		try {
			return await handle(request, env, ctx);
		} catch (error) {
			console.log(String(error && error.stack ? error.stack : error));
			return json({ error: 'internal' }, 500);
		}
	},
};
