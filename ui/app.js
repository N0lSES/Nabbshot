// Your shots and Settings. The program (main.cpp) holds everything; these pages show it and pass on what's clicked.
'use strict';
const $ = (id) => document.getElementById(id);
const host = window.chrome?.webview;
const tell = (t, more) => host?.postMessage({ t, ...more });
const make = (tag, props, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };

let state = { shots: [], keys: [], set: {} }, on = '', kind = 'All', hearing = -1, said = 0;
const KEYS = ['Choose an area', 'This window', 'Whole screen', 'Same area again', 'Choose an area in 3 seconds', 'Pin the last shot', 'Open your shots', 'Copy the text in an area'];
const AFTER = [['copy', 'Copy it'], ['keepCopies', 'Keep copied shots for good'], ['preview', 'Show the small preview'], ['sound', 'Play a sound']];
const CAPTURE = [['magnifier', 'Show the magnifier'], ['pointer', 'Include the mouse pointer'], ['hdr', 'Correct colours on HDR screens'], ['startup', 'Start with Windows'], ['words', 'Find shots by the words in them']];
const KINDS = [['Small', 'Exactly the same picture in about half the space.'], ['PNG', 'Opens in everything, takes about twice the space.'], ['JPG', 'Loses a little quality. Best for photos and games.']];

function go(page) { $('shots').hidden = page !== 'shots'; $('settings').hidden = page !== 'settings'; if (page !== 'settings') hear(-1); }
window.nabbshotGo = go; // (the build's own check uses it)

// ---------- Your shots ----------
const dayOf = (at) => new Date(at * 1000).toDateString();
function dayName(at) {
	const d = new Date(at * 1000), now = new Date(), yesterday = new Date(now.getFullYear(), now.getMonth(), now.getDate() - 1), days = (now - d) / 864e5;
	if (d.toDateString() === now.toDateString()) return 'Today';
	if (d.toDateString() === yesterday.toDateString()) return 'Yesterday';
	return d.toLocaleDateString([], days > 0 && days < 6 ? { weekday: 'long' } : { day: 'numeric', month: 'long', ...(d.getFullYear() === now.getFullYear() ? {} : { year: 'numeric' }) });
}
const time = (at) => new Date(at * 1000).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
const left = (s) => `${Math.max(1, Math.ceil((s.until - Date.now() / 1000) / 60))} min left`;
const nameOf = (s) => s.title || s.app || (s.kind === 'Screen' ? 'Whole screen' : 'Shot');
function seen() {
	const words = $('find').value.trim().toLowerCase().split(/\s+/).filter(Boolean);
	return state.shots.filter((s) => (kind === 'All' || (kind === 'Temp' ? s.until : s.kind === kind)) && words.every((w) => found[w]?.has(s.id) || `${nameOf(s)} ${s.app} ${s.file} ${dayName(s.at)}`.toLowerCase().includes(w)));
}
const cards = new Map(); // kept from one look to the next, so the pictures don't blink
function card(s) {
	let c = cards.get(s.id);
	if (!c) {
		c = make('button', { className: 'shot' }, make('span', { className: 'pic' }, make('img', { alt: '', loading: 'lazy', decoding: 'async', draggable: false })), make('b'), make('span', { className: 'small' }));
		c.onclick = () => { on = s.id; show(); };
		c.ondblclick = () => tell('edit', { id: s.id });
		cards.set(s.id, c);
	}
	const src = s.ready ? `shot/${encodeURIComponent(s.id)}?${s.w}x${s.h}&${s.seen || 0}` : '', img = c.querySelector('img');
	if (img.dataset.src !== src) { img.dataset.src = src; if (src) img.src = src; }
	c.querySelector('b').textContent = nameOf(s); c.querySelector('.small').textContent = [time(s.at), s.until ? left(s) : s.kind].filter(Boolean).join(' · '); c.classList.toggle('temp', !!s.until);
	c.classList.toggle('now', s.id === on); c.setAttribute('aria-pressed', s.id === on);
	return c;
}
let shownIds = '';
function show() {
	const list = seen(), now = list.find((s) => s.id === on) || list[0]; on = now?.id || '';
	$('kinds').replaceChildren(...['All', 'Area', 'Window', 'Screen', 'Temp'].map((k) => make('button', { textContent: k, className: k === kind ? 'on' : '', onclick: () => { kind = k; show(); } })));
	const ids = list.map((s) => s.id).join();
	for (const s of list) card(s);
	if (ids !== shownIds) {
		shownIds = ids; const days = [];
		for (const s of list) { if (days.at(-1)?.day !== dayOf(s.at)) days.push({ day: dayOf(s.at), name: dayName(s.at), shots: [] }); days.at(-1).shots.push(cards.get(s.id)); }
		$('days').replaceChildren(...days.flatMap((d) => [make('h2', { textContent: d.name }), make('div', { className: 'grid' }, ...d.shots)]));
		for (const id of cards.keys()) if (!state.shots.some((s) => s.id === id)) cards.delete(id);
	}
	$('none').hidden = !!list.length;
	$('none').textContent = state.shots.length ? kind === 'Temp' && !$('find').value ? 'No temp copies. What you copy without saving waits here for 30 minutes.' : 'Nothing matches. Try the app’s name, or another kind.' : `Nothing here yet. ${state.keys[0]?.set ? `Press ${state.keys[0].text}` : 'Click New shot'}, then drag a box or click a window.`;
	$('side').hidden = !now;
	if (!now) return;
	const src = cards.get(now.id).querySelector('img').dataset.src;
	if ($('big').dataset.src !== src) { $('big').dataset.src = src; if (src) $('big').src = src; }
	$('name').textContent = nameOf(now);
	const facts = [['Size', now.w ? `${now.w} × ${now.h}` : ''], ['From', now.app], ['Taken', `${dayName(now.at)}, ${time(now.at)}`], ['File', now.file], ['Kept', now.until ? `Temp copy, ${left(now)}` : '']].filter((f) => f[1]);
	$('facts').replaceChildren(...facts.flatMap(([k, v]) => [make('dt', { textContent: k }), make('dd', { textContent: v })]));
	$('keep').hidden = !now.until;
	for (const b of document.querySelectorAll('aside button')) b.disabled = !now.ready;
}
$('big').onload = () => { const s = state.shots.find((x) => x.id === on); if (s && !s.w) { s.w = $('big').naturalWidth; s.h = $('big').naturalHeight; $('big').dataset.src = cards.get(s.id).querySelector('img').dataset.src = `shot/${encodeURIComponent(s.id)}?${s.w}x${s.h}&${s.seen || 0}`; show(); } };
let found = {}, wait = 0; // word → the shots that say it (the program looks)
$('find').oninput = () => { show(); clearTimeout(wait); wait = setTimeout(() => { const words = $('find').value.trim().toLowerCase().split(/\s+/).filter((w) => w.length > 1).slice(0, 12); if (words.length) tell('find', { words }); }, 120); };
$('new').onclick = () => tell('new');
$('copy').onclick = () => tell('copy', { id: on });
for (const b of document.querySelectorAll('[data-do]')) b.onclick = () => tell(b.dataset.do, { id: on });
for (const b of document.querySelectorAll('[data-go]')) b.onclick = () => go(b.dataset.go);
$('undo').onclick = () => tell('undo');
function bar(text, undo = false, ms = 0) { clearTimeout(said); $('bar').hidden = !text; $('bar').firstElementChild.textContent = text; $('undo').hidden = !undo; $('bar').style.paddingRight = undo ? '' : '16px'; if (ms) said = setTimeout(() => bin(), ms); }
function bin() { const n = state.bin || 0; bar(n ? `${n === 1 ? '1 shot' : `${n} shots`} on the way to the Recycle Bin` : '', true); }

// ---------- Settings ----------
function hear(i) { if (hearing === i) return; const was = hearing; hearing = i; if (i >= 0) tell('hear', { on: true }); else if (was >= 0) tell('hear', { on: false }); keys(); }
function keys() {
	$('keys').replaceChildren(...KEYS.map((name, i) => {
		const k = state.keys[i] || {}, b = make('button', { textContent: hearing === i ? 'Press keys…' : k.text || '', className: hearing === i ? 'red' : !k.set ? 'off' : k.failed ? 'bad' : '', onclick: () => hear(hearing === i ? -1 : i) });
		b.setAttribute('aria-label', `${name}: ${k.text}`);
		return make('div', { className: 'line' }, make('span', {}, name, ...(k.failed && hearing < 0 ? [make('span', { className: 'note', textContent: 'Another program has these keys' })] : [])), b);
	}));
	$('busy').hidden = hearing >= 0 || !(state.keys[0]?.failed && /Print Screen$/.test(state.keys[0].text));
}
const switches = (into, rows) => $(into).replaceChildren(...rows.map(([key, name]) => make('label', { className: 'line' }, make('span', { textContent: name }), make('input', { type: 'checkbox', checked: !!state.set[key], onchange: (e) => tell('set', { key, on: e.target.checked }) }))));
let drawn = '';
function settings() {
	keys();
	const s = state.set, same = JSON.stringify(s); if (same !== drawn) { drawn = same; switches('after', AFTER); switches('capture', CAPTURE); }
	$('kind').replaceChildren(...KINDS.map(([name], i) => make('button', { textContent: name, className: s.kind === i ? 'on' : '', onclick: () => tell('set', { key: 'kind', to: i }) })));
	$('about').replaceChildren(KINDS[s.kind]?.[1] || '', make('br'), `Looks like: ${state.sample || ''}`, make('br'), 'You can use {app}, {title}, {date}, {time}, {width} and {height}.');
	$('folder').textContent = state.folder || ''; $('folder').title = 'Choose another folder';
	if (document.activeElement !== $('pattern')) $('pattern').value = s.name ?? '';
	$('version').textContent = `Nabbshot ${state.version || ''}. Everything stays on this computer.`;
}
$('pattern').oninput = () => tell('set', { key: 'name', to: $('pattern').value });
$('folder').onclick = () => tell('folder');
$('open').onclick = () => tell('open');
$('take').onclick = () => tell('printscreen');
function heard(e) {
	if (hearing < 0) return false;
	e.preventDefault(); e.stopPropagation();
	const mod = (e.altKey ? 1 : 0) | (e.ctrlKey ? 2 : 0) | (e.shiftKey ? 4 : 0) | (e.metaKey ? 8 : 0), vk = e.keyCode, up = e.type === 'keyup';
	if (up !== (vk === 44)) return true; // (Print Screen is only heard as it's let go)
	if ([16, 17, 18, 91, 92, 20, 229, 0].includes(vk)) return true;
	if (vk === 27 && !mod) { hear(-1); return true; }
	const i = hearing, alone = vk === 44 || (vk >= 112 && vk <= 135) || [19, 145, 45].includes(vk);
	if (vk === 8 && !mod) { hearing = -1; tell('keys', { i, vk: 0, mod: 0 }); keys(); return true; }
	if (!alone && !(mod & ~4)) { bar('Add Ctrl, Alt or the Windows key, so typing still works.', false, 4000); return true; }
	hearing = -1; tell('keys', { i, vk, mod }); keys();
	return true;
}
addEventListener('keyup', heard, true);
addEventListener('keydown', (e) => {
	if (heard(e) || $('shots').hidden) return;
	const typing = document.activeElement === $('find');
	if (e.key === 'Escape' && typing) { $('find').value = ''; show(); $('list').focus(); } else if (e.ctrlKey && e.key === 'f') { e.preventDefault(); $('find').focus(); } else if (typing || !on) return;
	else if (e.ctrlKey && e.key === 'c' && !String(getSelection())) tell('copy', { id: on });
	else if (e.key === 'Delete') { const l = seen(), i = l.findIndex((s) => s.id === on), id = on; on = (l[i + 1] || l[i - 1] || {}).id || ''; tell('bin', { id }); }
	else if (e.ctrlKey && e.key === 'z') tell('undo');
	else if (e.key.startsWith('Arrow')) {
		const l = seen(), i = l.findIndex((s) => s.id === on), here = cards.get(on).getBoundingClientRect(); let next = l[i + ({ ArrowLeft: -1, ArrowRight: 1 }[e.key] || 0)];
		if (e.key === 'ArrowUp' || e.key === 'ArrowDown') { const down = e.key === 'ArrowDown', far = l.map((s) => ({ s, r: cards.get(s.id).getBoundingClientRect() })).filter(({ r }) => (down ? r.top > here.top + 4 : r.top < here.top - 4)).sort((a, b) => Math.abs(a.r.top - here.top) - Math.abs(b.r.top - here.top) || Math.abs(a.r.left - here.left) - Math.abs(b.r.left - here.left)); next = far[0]?.s; }
		if (next) { e.preventDefault(); on = next.id; show(); cards.get(on).scrollIntoView({ block: 'nearest' }); cards.get(on).focus({ preventScroll: true }); }
	}
});

let copied = 0;
host?.addEventListener('message', (e) => {
	const m = e.data;
	if (m.t === 'page') go(m.page);
	else if (m.t === 'state') { const was = new Map(state.shots.map((s) => [s.id, s])); state = m; for (const s of m.shots) { const o = was.get(s.id); s.seen = (o?.seen || 0) + (o && !o.ready && s.ready ? 1 : 0); if (!s.w && o?.w) { s.w = o.w; s.h = o.h; } } show(); settings(); bin(); }
	else if (m.t === 'found') { found = Object.fromEntries(Object.entries(m.by).map(([w, ids]) => [w, new Set(ids)])); show(); }
	else if (m.t === 'copied') { clearTimeout(copied); $('copy').textContent = 'COPIED'; copied = setTimeout(() => { $('copy').textContent = 'COPY'; }, 1500); }
	else if (m.t === 'sorry') bar(m.text, false, 5000);
});
setInterval(() => { if (state.shots.some((s) => s.until)) show(); }, 30000);
tell('hello');
