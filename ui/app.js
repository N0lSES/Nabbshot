// Your shots and Settings. The program (main.cpp) holds everything; these pages show it and pass on what's clicked.
'use strict';
const $ = (id) => document.getElementById(id);
const host = window.chrome?.webview;
const tell = (t, more) => host?.postMessage({ t, ...more });
const make = (tag, props, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };

let state = { shots: [], keys: [], set: {}, groups: [], buttons: [], languages: [] }, on = '', place = '', many = new Set(), kind = 'All', hearing = -1, said = 0;
const KEYS = ['Choose an area', 'This window', 'Whole screen', 'Same area again', 'Choose an area in 3 seconds', 'Pin the last shot', 'Open your shots', 'Copy the text in an area', 'Scrolling capture', 'Take a colour', 'Record an area'];
const AFTER = [['copy', 'Copy it'], ['keepCopies', 'Keep copied shots for good'], ['preview', 'Show the small preview'], ['sound', 'Play a sound']];
const CAPTURE = [['magnifier', 'Show the magnifier'], ['pointer', 'Include the mouse pointer'], ['hdr', 'Correct colours on HDR screens'], ['startup', 'Start with Windows'], ['words', 'Find shots by the words in them']];
const KINDS = [['Small', 'Exactly the same picture in about half the space.'], ['PNG', 'Opens in everything, takes about twice the space.'], ['JPG', 'Loses a little quality. Best for photos and games.']];

function go(page) { for (const p of ['shots', 'settings', 'buttons', 'versus', 'clip']) $(p).hidden = page !== p; if (page !== 'clip') leave(); hear(-1); }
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
const left = (s) => { const m = Math.max(1, Math.ceil((s.until - Date.now() / 1000) / 60)); return m > 90 ? `${Math.round(m / 60)} h left` : `${m} min left`; };
const clock = (t) => `${Math.floor(t / 60)}:${String(Math.floor(t % 60)).padStart(2, '0')}`;
const nameOf = (s) => s.title || s.app || (s.kind === 'Screen' ? 'Whole screen' : 'Shot');
function seen() {
	const words = $('find').value.trim().toLowerCase().split(/\s+/).filter(Boolean);
	return state.shots.filter((s) => (place === '' || (place === '*' ? s.star : place === '!' ? s.length > 0 : s.groups?.includes(place.slice(1)))) && (kind === 'All' || (kind === 'Temp' ? s.until : kind === 'Video' ? s.length > 0 : s.kind === kind)) && words.every((w) => found[w]?.has(s.id) || `${nameOf(s)} ${s.app} ${s.file} ${dayName(s.at)}`.toLowerCase().includes(w)));
}
const cards = new Map(); // kept from one look to the next, so the pictures don't blink
function card(s) {
	let c = cards.get(s.id);
	if (!c) {
		const b = make('button', { className: 'shot', draggable: true }, make('span', { className: 'pic' }, make('img', { alt: '', loading: 'lazy', decoding: 'async', draggable: false })), make('b'), make('span', { className: 'small' }));
		b.onclick = (e) => { choose(s.id, e.ctrlKey, e.shiftKey); show(); };
		b.ondblclick = (e) => { if (e.ctrlKey || e.shiftKey) return; if (s.length) open(s.id); else tell('edit', { id: s.id }); };
		b.ondragstart = (e) => { if (!chosen().includes(s.id)) { choose(s.id); show(); } e.dataTransfer.setData('text/plain', 'shots'); e.dataTransfer.effectAllowed = 'copy'; };
		const star = make('button', { className: 'star' }, drawing(STAR));
		star.onclick = () => { const now = state.shots.find((x) => x.id === s.id); tell('star', { ids: [s.id], on: !now?.star }); };
		c = make('div', { className: 'cell' }, b, star);
		cards.set(s.id, c);
	}
	const src = s.ready ? `shot/${encodeURIComponent(s.id)}?${s.w}x${s.h}&${s.seen || 0}` : '', img = c.querySelector('img');
	if (img.dataset.src !== src) { img.dataset.src = src; if (src) img.src = src; }
	const b = c.firstChild, star = c.lastChild; star.classList.toggle('lit', !!s.star); star.setAttribute('aria-pressed', !!s.star); star.setAttribute('aria-label', 'Favourite'); star.title = s.star ? 'Not a favourite any more' : 'Favourite';
	c.querySelector('b').textContent = nameOf(s); c.querySelector('.small').textContent = [time(s.at), s.length ? `${s.kind} ${clock(s.length)}` : '', s.until ? left(s) : s.length ? '' : s.kind].filter(Boolean).join(' · '); b.classList.toggle('temp', !!s.until);
	const yes = chosen().includes(s.id); b.classList.toggle('now', yes); b.setAttribute('aria-pressed', yes);
	return c;
}
const STAR = 'M12 3.5l2.6 5.6 6 .7-4.5 4.2 1.2 6-5.3-3-5.3 3 1.2-6L3.4 9.8l6-.7z';
function drawing(d) { const n = 'http://www.w3.org/2000/svg', v = document.createElementNS(n, 'svg'), p = document.createElementNS(n, 'path'); v.setAttribute('viewBox', '0 0 24 24'); p.setAttribute('d', d); v.append(p); return v; }

// ---------- Choosing one or several ----------
const chosen = () => (many.size > 1 ? [...many] : on ? [on] : []);
function choose(id, add = false, reach = false) {
	const l = seen().map((s) => s.id);
	if (reach && on) { const a = l.indexOf(on), b = l.indexOf(id); if (a >= 0 && b >= 0) { many = new Set(l.slice(Math.min(a, b), Math.max(a, b) + 1)); return; } }
	if (add) { if (many.size < 2) many = new Set(on ? [on] : []); if (many.has(id)) many.delete(id); else many.add(id); if (many.size === 1) on = [...many][0]; else if (many.has(id)) on = id; return; }
	many.clear(); on = id;
}

// ---------- Collections ----------
function places() {
	const row = (key, name, n) => {
		const b = make('button', { className: key === place ? 'at' : '', onclick: () => { place = key; many.clear(); show(); } }, make('span', { textContent: name }), make('i', { textContent: n }));
		if (key[0] === '#' || key === '*') { // shots can be dropped on it
			b.ondragover = (e) => { e.preventDefault(); b.classList.add('drop'); }; b.ondragleave = () => b.classList.remove('drop');
			b.ondrop = (e) => { e.preventDefault(); b.classList.remove('drop'); if (key === '*') tell('star', { ids: chosen(), on: true }); else tell('place', { ids: chosen(), name, on: true }); bar(`Put in ${name}`, false, 2500); };
		}
		return b;
	};
	if (place[0] === '#' && !state.groups.includes(place.slice(1))) place = '';
	$('placelist').replaceChildren(row('', 'Everything', state.shots.length), row('*', 'Favourites', state.shots.filter((s) => s.star).length), row('!', 'Recordings', state.shots.filter((s) => s.length > 0).length), make('hr'), ...state.groups.map((g) => row(`#${g}`, g, state.shots.filter((s) => s.groups?.includes(g)).length)));
	$('placehead').hidden = place[0] !== '#'; if (document.activeElement !== $('placeto')) $('placeto').value = place.slice(1);
}
$('newplace').onsubmit = (e) => { e.preventDefault(); const name = $('placename').value.trim(); if (!name) return; $('placename').value = ''; tell('group', { name, ids: [] }); };
$('placeto').onkeydown = (e) => { if (e.key === 'Enter') $('placeto').blur(); else if (e.key === 'Escape') { $('placeto').value = place.slice(1); $('placeto').blur(); } };
$('placeto').onblur = () => { const to = $('placeto').value.trim(), name = place.slice(1); if (place[0] !== '#' || !to || to === name) { $('placeto').value = name; return; } if (!state.groups.some((g) => g !== name && g.toLowerCase() === to.toLowerCase())) place = `#${to}`; tell('regroup', { name, to }); };
$('placeoff').onclick = () => { const name = place.slice(1); place = ''; tell('regroup', { name, to: '' }); bar(`${name} is gone. Its shots are still here.`, false, 4000); };
function tags() {
	const ids = chosen(), list = state.shots.filter((s) => ids.includes(s.id)); $('into').hidden = !ids.length;
	$('tags').replaceChildren(...(state.groups.length ? state.groups.map((g) => { const all = list.length > 0 && list.every((s) => s.groups?.includes(g)); return make('button', { textContent: g, className: all ? 'on' : '', onclick: () => tell('place', { ids, name: g, on: !all }) }); }) : [make('p', { className: 'quiet', textContent: 'Make one on the left, then put shots in it here or by dragging.' })]));
}

// ---------- A recording: trimming it, and what it's saved as ----------
let clip = null, a = 0, b = 0, asGif = false, fit = 10, ownFit = false, busy = false, wantAt = -1; const FITS = [[10, '10 MB'], [50, '50 MB'], [-1, 'Your own'], [0, 'Any size']];
const film = $('film'), sounds = { pc: new Audio(), mic: new Audio() }, fine = (t) => `${clock(t)}.${Math.floor((t % 1) * 10)}`;
function open(id) { go('clip'); tell('clip', { id }); }
function leave() { if (!clip) return; stopFilm(); film.removeAttribute('src'); film.load(); for (const s of Object.values(sounds)) { s.removeAttribute('src'); s.load(); } $('gif').removeAttribute('src'); clip = null; tell('leave'); }
function playing() { return !film.paused; }
function stopFilm() { film.pause(); for (const s of Object.values(sounds)) s.pause(); }
function playFilm() { if (film.currentTime < a - .02 || film.currentTime >= b - .05) film.currentTime = a; for (const [k, s] of Object.entries(sounds)) if (clip[k]) { s.currentTime = film.currentTime; s.play().catch(() => {}); } film.play().catch(() => {}); }
function seek(t) { t = Math.min(clip.length, Math.max(0, t)); film.currentTime = t; for (const [k, s] of Object.entries(sounds)) if (clip[k]) s.currentTime = t; needle(t); }
function needle(t = film.currentTime) { if (!clip) return; $('needle').style.left = `${(t / clip.length) * 100}%`; $('now').textContent = fine(t); $('play').textContent = playing() ? 'Pause' : 'Play'; }
function beat() { if (!clip) return; if (playing() && film.currentTime >= b) { stopFilm(); seek(b); } for (const [k, s] of Object.entries(sounds)) if (clip[k] && playing() && Math.abs(s.currentTime - film.currentTime) > .12) s.currentTime = film.currentTime; needle(); if (playing()) requestAnimationFrame(beat); }
film.onplay = () => requestAnimationFrame(beat); film.onpause = film.onseeked = () => needle(); film.onended = () => { stopFilm(); needle(); };
film.onerror = () => { if (clip && film.getAttribute('src')) bar('It can’t be played here, but it can still be saved.', false, 6000); };
$('play').onclick = () => (playing() ? stopFilm() : playFilm());
function kept() {
	const pc = (t) => `${(t / clip.length) * 100}%`; $('offa').style.width = pc(a); $('offb').style.width = pc(clip.length - b); $('kepts').style.left = pc(a); $('kepts').style.right = pc(clip.length - b); $('ga').style.left = pc(a); $('gb').style.left = pc(b);
	const whole = a < .02 && b > clip.length - .02; $('kept').textContent = whole ? `of ${fine(clip.length)}` : `keeping ${fine(b - a)} of ${fine(clip.length)}`;
}
function ends(x, y, show) { a = Math.max(0, Math.min(x, clip.length - .1)); b = Math.min(clip.length, Math.max(y, a + .1)); kept(); if (show !== undefined) { stopFilm(); seek(show ? b : a); } }
for (const [id, end] of [['ga', 0], ['gb', 1]]) {
	$(id).onpointerdown = (e) => { $(id).setPointerCapture(e.pointerId); e.stopPropagation(); };
	$(id).onpointermove = (e) => { if (!(e.buttons & 1) || !clip) return; const r = $('strip').getBoundingClientRect(), t = ((e.clientX - r.left) / r.width) * clip.length; if (end) ends(a, Math.max(t, a + .1), 1); else ends(Math.min(t, b - .1), b, 0); };
	$(id).onkeydown = (e) => { const d = { ArrowLeft: -.1, ArrowRight: .1 }[e.key]; if (!d) return; e.preventDefault(); e.stopPropagation(); if (end) ends(a, b + d, 1); else ends(a + d, b, 0); };
}
$('strip').onpointerdown = $('strip').onpointermove = (e) => { if (!(e.buttons & 1) || !clip || e.target.className === 'grab') return; const r = $('strip').getBoundingClientRect(); seek(((e.clientX - r.left) / r.width) * clip.length); };
async function frames(id) { // small pictures along the strip
	const c = $('frames'), r = c.getBoundingClientRect(), k = devicePixelRatio, g = c.getContext('2d'); c.width = r.width * k; c.height = r.height * k; const h = c.height, w = Math.max(20, (h * clip.w) / clip.h), n = Math.min(24, Math.ceil(c.width / w)), v = document.createElement('video'); v.muted = true; v.preload = 'auto'; v.src = clip.url;
	try { for (let i = 0; i < n && clip?.id === id; i++) { await new Promise((ok, no) => { v.onseeked = ok; v.onerror = no; v.currentTime = (clip.length * (i + .5)) / n; setTimeout(no, 4000); }); const x = (c.width / n) * i, ww = c.width / n, s = Math.max(ww / v.videoWidth, h / v.videoHeight), sw = ww / s, sh = h / s; g.drawImage(v, (v.videoWidth - sw) / 2, (v.videoHeight - sh) / 2, sw, sh, x, 0, ww - 2 * k, h); } } catch { /* the strip stays plain */ } v.removeAttribute('src'); v.load();
}
function showClip(m) {
	stopFilm(); clip = m; a = 0; b = m.length; busy = false; asGif = m.asGif; fit = m.fit; ownFit = !FITS.some(([n]) => n === fit); if (ownFit) $('mb').value = fit;
	$('cliptitle').textContent = `${m.title || m.app || 'Recording'} · ${dayName(m.at)}, ${time(m.at)}`; $('gif').hidden = !m.gif; film.hidden = m.gif; for (const id of ['playing', 'strip', 'keyhelp', 'making2']) $(id).hidden = m.gif;
	$('cliptrim').hidden = m.gif || !state.nabbit?.here; if (m.gif) { $('gif').src = m.url; return; }
	film.src = m.url; for (const [k, s] of Object.entries(sounds)) { if (m[k]) s.src = m[k]; else s.removeAttribute('src'); } kept(); needle(0); loud(); options(); frames(m.id);
}
function loud() { const pc = $('vpc').value / 100, mic = $('vmic').value / 100; sounds.pc.volume = pc; sounds.mic.volume = mic; film.volume = pc; }
$('vpc').oninput = $('vmic').oninput = loud;
function options() {
	const pick = (name, on, onclick) => make('button', { textContent: name, className: on ? 'on' : '', onclick, disabled: busy });
	$('as').replaceChildren(pick('Video', !asGif, () => { asGif = false; options(); }), pick('GIF', asGif, () => { asGif = true; options(); }));
	$('fits').replaceChildren(...FITS.map(([n, name]) => pick(name, n < 0 ? ownFit : !ownFit && fit === n, () => { ownFit = n < 0; if (n >= 0) fit = n; else { fit = +$('mb').value || 25; $('mb').value = fit; } options(); if (n < 0) $('mb').select(); }))); $('own').hidden = !ownFit;
	const long = b - a, whole = a < .02 && b > clip.length - .02 && !$('set').checked;
	$('aboutclip').textContent = asGif ? `No sound, and bigger than a video of the same thing. Best under 10 seconds.${long > 20 ? ' This one is long for a GIF.' : ''}` : fit === 0 ? whole ? 'As recorded, exactly the same picture.' : 'As good as it was recorded.' : `Picks the best quality that stays under ${fit} MB.`;
	const saved = !clip.draft; $('sound').hidden = asGif; $('lpc').hidden = !clip.pc && !saved; $('lpc').firstChild.data = saved ? 'Loudness' : 'PC'; $('lmic').hidden = !clip.mic; $('lapart').hidden = !(clip.pc && clip.mic); if (!clip.pc && !clip.mic && !saved) $('sound').hidden = true;
	$('progress').hidden = !busy; $('clipcopy').hidden = $('cliprow').hidden = busy; $('cliptrim').hidden = !state.nabbit?.here; $('cliptrim').disabled = busy; $('clipfriend').hidden = !state.nabbit?.friend; $('clipsave').classList.toggle('wide', !state.nabbit?.friend); $('set').disabled = busy; $('draft').textContent = clip.draft ? 'The recording itself is kept for a day after this, so you can come back for more.' : '';
}
$('mb').oninput = () => { fit = Math.min(5000, Math.max(1, +$('mb').value || 25)); options(); }; $('set').onchange = options;
function produce(then) { if (!clip || busy) return; stopFilm(); busy = true; $('progress').querySelector('i').style.width = '0'; options(); tell('make', { id: clip.id, then, a, b, gif: asGif, fit, pc: $('vpc').value / 100, mic: $('vmic').value / 100, apart: $('apart').checked, set: $('set').checked }); }
$('clipcopy').onclick = () => produce('copy'); $('clipsave').onclick = () => produce('save'); $('clipfriend').onclick = () => produce('friend'); $('cliptrim').onclick = () => produce('nabbit'); $('unmake').onclick = () => tell('unmake'); $('trim').onclick = () => open(on);
function clipKeys(e) {
	if ($('clip').hidden || !clip) return false; if (e.key === 'Escape') { go('shots'); return true; } if (clip.gif || document.activeElement === $('mb')) return true;
	const step = { ArrowLeft: -1, ArrowRight: 1 }[e.key]; if (e.key === ' ' && document.activeElement?.type !== 'checkbox') { e.preventDefault(); if (!e.repeat) $('play').click(); } else if (step && document.activeElement?.type !== 'range') { e.preventDefault(); stopFilm(); seek(film.currentTime + step * (e.shiftKey ? 1 : 1 / 30)); } else if (e.key === 'i') ends(film.currentTime, b); else if (e.key === 'o') ends(a, film.currentTime); else if (e.ctrlKey && e.key === 'c') produce('copy'); else if (e.ctrlKey && e.key === 's') { e.preventDefault(); produce('save'); } return true;
}
addEventListener('keyup', (e) => { if (e.key === ' ' && !$('clip').hidden && document.activeElement?.tagName === 'BUTTON') e.preventDefault(); });

window.nabbshotTry = (id) => { open(id); setTimeout(() => { ends(1, 3); seek(2); }, 4000); }; // (the build's check: does it play here?)
window.nabbshotTried = () => ({ length: film.duration, at: film.currentTime, wide: film.videoWidth, ready: film.readyState, wrong: film.error?.message || '', sound: sounds.pc.duration });

// ---------- Comparing two ----------
let way = 'Slider', pair = [];
const WAYS = { Slider: 'Drag to compare', Fade: 'Fade between them', 'Only what changed': 'Black means the same' };
function compare() {
	pair = state.shots.filter((s) => chosen().includes(s.id)).sort((a, b) => a.at - b.at); if (pair.length !== 2) return;
	const src = (s) => `shot/${encodeURIComponent(s.id)}?${s.w}x${s.h}&${s.seen || 0}`; $('older').src = src(pair[0]); $('newer').src = src(pair[1]);
	$('slide').value = 50; go('versus'); versus();
}
function versus() {
	const at = +$('slide').value, w = Math.max(pair[0]?.w || 1, pair[1]?.w || 1), h = Math.max(pair[0]?.h || 1, pair[1]?.h || 1), room = $('stage').getBoundingClientRect(), k = Math.min(1, (room.width - 48) / w, (room.height - 32) / h);
	$('pair').style.width = `${w * k}px`; $('pair').style.height = `${h * k}px`; for (const [i, id] of ['older', 'newer'].entries()) { $(id).style.width = `${(pair[i]?.w || w) * k}px`; $(id).style.height = `${(pair[i]?.h || h) * k}px`; }
	$('ways').replaceChildren(...Object.keys(WAYS).map((n) => make('button', { textContent: n, className: n === way ? 'on' : '', onclick: () => { way = n; versus(); } })));
	const slider = way === 'Slider', n = $('newer').style; $('pair').className = slider ? 'sliding' : ''; $('edge').hidden = !slider; $('edge').style.left = `${at}%`;
	n.clipPath = slider ? `inset(0 0 0 ${(at / 100) * w * k}px)` : ''; n.opacity = way === 'Fade' ? at / 100 : 1; n.mixBlendMode = way === 'Only what changed' ? 'difference' : 'normal';
	$('slide').style.visibility = way === 'Only what changed' ? 'hidden' : ''; for (const t of document.querySelectorAll('.tag')) t.hidden = way === 'Only what changed'; $('said').textContent = WAYS[way];
}
$('older').onload = $('newer').onload = (e) => { const s = pair[e.target.id === 'older' ? 0 : 1]; if (s && !s.w) { s.w = e.target.naturalWidth; s.h = e.target.naturalHeight; } versus(); };
$('slide').oninput = versus; addEventListener('resize', () => { if (!$('versus').hidden) versus(); });
$('pair').onpointerdown = $('pair').onpointermove = (e) => { if (!(e.buttons & 1) || way === 'Only what changed') return; $('pair').setPointerCapture(e.pointerId); const r = $('pair').getBoundingClientRect(); $('slide').value = ((e.clientX - r.left) / r.width) * 100; versus(); };
$('compare').onclick = compare; $('both').onclick = $('both2').onclick = () => tell('both', { ids: chosen() });
$('binall').onclick = () => { for (const id of chosen()) tell('bin', { id }); many.clear(); };

let shownIds = '';
function show() {
	places(); const list = seen(); for (const id of many) if (!list.some((s) => s.id === id)) many.delete(id);
	const now = list.find((s) => s.id === on) || list[0]; on = now?.id || ''; const several = many.size > 1;
	$('kinds').replaceChildren(...['All', 'Area', 'Window', 'Screen', 'Long', 'Video', 'Temp'].map((k) => make('button', { textContent: k, className: k === kind ? 'on' : '', onclick: () => { kind = k; show(); } })));
	const ids = list.map((s) => s.id).join();
	for (const s of list) card(s);
	if (ids !== shownIds) {
		shownIds = ids; const days = [];
		for (const s of list) { if (days.at(-1)?.day !== dayOf(s.at)) days.push({ day: dayOf(s.at), name: dayName(s.at), shots: [] }); days.at(-1).shots.push(cards.get(s.id)); }
		$('days').replaceChildren(...days.flatMap((d) => [make('h2', { textContent: d.name }), make('div', { className: 'grid' }, ...d.shots)]));
		for (const id of cards.keys()) if (!state.shots.some((s) => s.id === id)) cards.delete(id);
	}
	$('none').hidden = !!list.length;
	$('none').textContent = state.shots.length ? kind === 'Temp' && !$('find').value ? 'No temp copies. What you copy without saving waits here for 30 minutes.' : place && !$('find').value && kind === 'All' ? place === '*' ? 'No favourites yet. The star on a shot puts it here.' : place === '!' ? 'No recordings yet. Press NEW SHOT, then Record.' : 'Nothing in here yet. Drag shots onto its name.' : 'Nothing matches. Try the app’s name, or another kind.' : `Nothing here yet. ${state.keys[0]?.set ? `Press ${state.keys[0].text}` : 'Click New shot'}, then drag a box or click a window.`;
	$('side').hidden = !now; $('one').hidden = several; $('several').hidden = !several; $('two').hidden = many.size !== 2 || list.some((s) => many.has(s.id) && s.length); $('count').textContent = `${many.size} shots chosen`; tags();
	if (!now) return;
	const src = cards.get(now.id).querySelector('img').dataset.src;
	if ($('big').dataset.src !== src) { $('big').dataset.src = src; if (src) $('big').src = src; }
	$('name').textContent = nameOf(now);
	const facts = [['Size', now.w ? `${now.w} × ${now.h}` : ''], ['From', now.app], ['Taken', `${dayName(now.at)}, ${time(now.at)}`], ['File', now.file], ['Length', now.length ? clock(now.length) : ''], ['Kept', now.until ? `${now.draft ? 'Not saved yet' : 'Temp copy'}, ${left(now)}` : '']].filter((f) => f[1]);
	$('facts').replaceChildren(...facts.flatMap(([k, v]) => [make('dt', { textContent: k }), make('dd', { textContent: v })]));
	$('keep').hidden = !now.until || now.draft; $('copy').hidden = !!now.draft; $('trim').hidden = !now.length || now.kind === 'GIF'; $('trim').className = now.draft ? 'red wide' : '';
	document.querySelector('[data-do=friend]').hidden = !state.nabbit?.friend; $('tonabbit').hidden = !state.nabbit?.here || now.kind === 'GIF'; $('tonabbit').textContent = now.length ? 'Trim in Nabbit' : 'Open in Nabbit';
	for (const d of ['edit', 'pin', 'text', 'png']) document.querySelector(`[data-do=${d}]`).hidden = !!now.length;
	for (const b of document.querySelectorAll('#one button')) b.disabled = !now.ready;
}
$('big').onload = () => { const s = state.shots.find((x) => x.id === on); if (s && !s.w) { s.w = $('big').naturalWidth; s.h = $('big').naturalHeight; $('big').dataset.src = cards.get(s.id).querySelector('img').dataset.src = `shot/${encodeURIComponent(s.id)}?${s.w}x${s.h}&${s.seen || 0}`; show(); } };
let found = {}, wait = 0; // word → the shots that say it (the program looks)
$('find').oninput = () => { show(); clearTimeout(wait); wait = setTimeout(() => { const words = $('find').value.trim().toLowerCase().split(/\s+/).filter((w) => w.length > 1).slice(0, 12); if (words.length) tell('find', { words }); }, 120); };
$('new').onclick = () => tell('new');
$('copy').onclick = () => tell('copy', { id: on });
for (const b of document.querySelectorAll('[data-do]')) b.onclick = () => tell(b.dataset.do, { id: on });
for (const b of document.querySelectorAll('[data-go]')) b.onclick = () => { go(b.dataset.go); if (b.dataset.go === 'buttons') buttons(); };
$('undo').onclick = () => tell('undo');
function bar(text, undo = false, ms = 0) { clearTimeout(said); $('bar').hidden = !text; $('bar').firstElementChild.textContent = text; $('undo').hidden = !undo; $('bar').style.paddingRight = undo ? '' : '16px'; if (ms) said = setTimeout(() => bin(), ms); }
function bin() { const n = state.bin || 0; bar(n ? `${n === 1 ? '1 shot' : `${n} shots`} on the way to the Recycle Bin` : '', true); }

// ---------- Settings ----------
function hear(i) { if (hearing === i) return; const was = hearing; hearing = i; if (i >= 0) tell('hear', { on: true }); else if (was >= 0) tell('hear', { on: false }); keys(); buttons(); }
function keys() {
	$('keys').replaceChildren(...KEYS.map((name, i) => {
		const k = state.keys[i] || {}, b = make('button', { textContent: hearing === i ? 'Press keys…' : k.text || '', className: hearing === i ? 'red' : !k.set ? 'off' : k.failed ? 'bad' : '', onclick: () => hear(hearing === i ? -1 : i) });
		b.setAttribute('aria-label', `${name}: ${k.text}`);
		return make('div', { className: 'line' }, make('span', {}, name, ...(k.failed && hearing < 0 ? [make('span', { className: 'note', textContent: 'Another program has these keys' })] : [])), b);
	}));
	$('busy').hidden = hearing >= 0 || !(state.keys[0]?.failed && /Print Screen$/.test(state.keys[0].text));
}
const switches = (into, rows) => $(into).replaceChildren(...rows.map(([key, name]) => make('label', { className: 'line' }, make('span', { textContent: name }), make('input', { type: 'checkbox', checked: !!state.set[key], onchange: (e) => tell('set', { key, on: e.target.checked }) }))));
// ---------- Your own buttons ----------
const TAKES = { area: 'Choose an area', window: 'This window', screen: 'Whole screen', again: 'Same area again' };
const DOES = { draw: 'Draw on it', hide: 'Hide private details', backdrop: 'Add a backdrop', text: 'Copy its text', copy: 'Copy it', save: 'Save it', pin: 'Pin it on top', friend: 'Send it to a friend', nabbit: 'Open it in Nabbit' };
const offers = (s) => (s === 'friend' ? state.nabbit?.friend : s === 'nabbit' ? state.nabbit?.here : true);
const READY = [['Ready to post', ['window', 'hide', 'backdrop', 'copy']], ['Bug report', ['area', 'draw', 'copy', 'pin']], ['Just the words', ['area', 'text']]];
const MOST = 6; let which = 0;
const stepName = (s) => TAKES[s] || DOES[s] || (s.startsWith('group:') ? `Put in ${s.slice(6)}` : s);
function put(i, b) { tell('button', { i, name: b.name, what: b.what }); }
function buttons() {
	if ($('buttons').hidden) return;
	const all = state.buttons; which = Math.min(which, Math.max(0, all.length - 1)); const b = all[which];
	$('mine').replaceChildren(...all.map((x, i) => make('button', { className: i === which ? 'at' : '', onclick: () => { which = i; hear(-1); buttons(); } }, make('span', { textContent: x.name || 'Your button' }), make('i', { textContent: x.set ? x.text : '' }))), ...(all.length < MOST ? [make('button', { className: 'new', textContent: 'New button', onclick: () => { which = all.length; put(all.length, { name: 'New button', what: ['area', 'copy'] }); } })] : []));
	if (!b) {
		$('making').replaceChildren(make('h2', { textContent: 'One press, several steps' }), make('p', { className: 'quiet', textContent: 'A button takes a shot and does the rest by itself. Each one can have its own shortcut, and they’re all in the menu by the clock. Start with one of these, and change it however you like.' }), make('div', { className: 'ready' }, ...READY.map(([name, what], i) => make('button', { onclick: () => { which = 0; put(0, { name, what }); } }, make('b', { textContent: name }), make('span', { className: 'small', textContent: what.map(stepName).join(' → ') })))));
		return;
	}
	const i = which, change = (f) => { const what = b.what.slice(); f(what); b.what = what; put(i, b); buttons(); }, h = KEYS.length + i;
	if (document.activeElement?.id === 'called' && +document.activeElement.dataset.i === i && hearing < 0) { steps(b, change); return; } // (still typing its name)
	const name = make('input', { id: 'called', value: b.name, maxLength: 40, spellcheck: false, oninput: () => { b.name = name.value; put(i, b); } }); name.dataset.i = i; name.setAttribute('aria-label', 'Name of this button');
	const key = make('button', { textContent: hearing === h ? 'Press keys…' : b.set ? b.text : 'Set a shortcut', className: hearing === h ? 'red' : b.failed ? 'bad' : '', onclick: () => hear(hearing === h ? -1 : h) });
	$('making').replaceChildren(make('div', { className: 'row top' }, name, key, make('button', { textContent: 'Try it', onclick: () => tell('try', { i }) }), make('button', { textContent: 'Remove', onclick: () => tell('unbutton', { i }) })), ...(b.failed && hearing < 0 ? [make('p', { className: 'quiet', textContent: 'Another program has these keys.' })] : []), make('div', { id: 'steps' }));
	steps(b, change);
}
function steps(b, change) {
	const add = [...Object.keys(DOES), ...state.groups.map((g) => `group:${g}`)].filter((s) => !b.what.includes(s) && offers(s)), first = b.what.find((s) => TAKES[s]) || 'area', rest = b.what.filter((s) => !TAKES[s]);
	const set = (f) => change((w) => { const r = rest.slice(); f(r); w.splice(0, w.length, first, ...r); });
	$('steps').replaceChildren(make('h2', { textContent: 'It starts with' }), make('div', { className: 'chips' }, ...Object.entries(TAKES).map(([k, n]) => make('button', { textContent: n, className: k === first ? 'on' : '', onclick: () => change((w) => w.splice(0, w.length, k, ...rest)) }))),
		make('h2', { textContent: 'Then' }), make('ol', {}, ...rest.map((s, n) => make('li', {}, make('span', { textContent: stepName(s) }), make('button', { textContent: '↑', title: 'Earlier', disabled: !n, onclick: () => set((r) => r.splice(n - 1, 2, r[n], r[n - 1])) }), make('button', { textContent: '×', title: 'Leave it out', onclick: () => set((r) => r.splice(n, 1)) })))),
		...(rest.length ? [] : [make('p', { className: 'quiet', textContent: 'Nothing yet, so it only copies the shot.' })]), ...(add.length && rest.length < 10 ? [make('h2', { textContent: 'Add a step' }), make('div', { className: 'chips' }, ...add.map((s) => make('button', { textContent: stepName(s), onclick: () => set((r) => r.push(s)) })))] : []));
}

let drawn = '';
function settings() {
	keys();
	const s = state.set, same = JSON.stringify(s); if (same !== drawn) { drawn = same; switches('after', AFTER); switches('capture', CAPTURE); switches('online', [['translate', 'Translate words in a shot']]); }
	$('tongue').hidden = !s.translate; if ($('language').length !== state.languages.length) $('language').replaceChildren(...state.languages.map(([value, textContent]) => make('option', { value, textContent }))); $('language').value = s.language;
	$('kind').replaceChildren(...KINDS.map(([name], i) => make('button', { textContent: name, className: s.kind === i ? 'on' : '', onclick: () => tell('set', { key: 'kind', to: i }) })));
	$('about').replaceChildren(KINDS[s.kind]?.[1] || '', make('br'), `Looks like: ${state.sample || ''}`, make('br'), 'You can use {app}, {title}, {date}, {time}, {width} and {height}.');
	$('films').textContent = state.films ? `Recordings go in ${state.films}.` : ''; $('folder').textContent = state.folder || ''; $('folder').title = 'Choose another folder';
	if (document.activeElement !== $('pattern')) $('pattern').value = s.name ?? '';
	$('version').textContent = `Nabbshot ${state.version || ''}. ${s.translate ? 'Everything but the words you translate stays on this computer.' : 'Everything stays on this computer.'}`;
}
$('pattern').oninput = () => tell('set', { key: 'name', to: $('pattern').value });
$('language').onchange = () => tell('set', { key: 'language', to: $('language').value });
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
	if (vk === 8 && !mod) { hearing = -1; tell('keys', { i, vk: 0, mod: 0 }); keys(); buttons(); return true; }
	if (!alone && !(mod & ~4)) { bar('Add Ctrl, Alt or the Windows key, so typing still works.', false, 4000); return true; }
	hearing = -1; tell('keys', { i, vk, mod }); keys(); buttons();
	return true;
}
addEventListener('keyup', heard, true);
addEventListener('keydown', (e) => {
	if (heard(e)) return;
	if (clipKeys(e)) return;
	if (!$('versus').hidden && e.key === 'Escape') { go('shots'); return; }
	if ($('shots').hidden || ['placename', 'placeto'].includes(document.activeElement?.id)) return;
	const typing = document.activeElement === $('find');
	if (e.key === 'Escape' && typing) { $('find').value = ''; show(); $('list').focus(); } else if (e.ctrlKey && e.key === 'f') { e.preventDefault(); $('find').focus(); } else if (typing || !on) return;
	else if (e.key === 'Escape' && many.size) { many.clear(); show(); }
	else if (e.ctrlKey && e.key === 'a') { e.preventDefault(); many = new Set(seen().map((s) => s.id)); show(); }
	else if (many.size > 1 && (e.key === 'Delete' || (e.ctrlKey && e.key === 'c'))) { if (e.key === 'Delete') $('binall').click(); }
	else if (e.ctrlKey && e.key === 'c' && !String(getSelection())) tell('copy', { id: on });
	else if (e.key === 'Delete') { const l = seen(), i = l.findIndex((s) => s.id === on), id = on; on = (l[i + 1] || l[i - 1] || {}).id || ''; tell('bin', { id }); }
	else if (e.ctrlKey && e.key === 'z') tell('undo');
	else if (e.key.startsWith('Arrow')) {
		const l = seen(), i = l.findIndex((s) => s.id === on), here = cards.get(on).getBoundingClientRect(); let next = l[i + ({ ArrowLeft: -1, ArrowRight: 1 }[e.key] || 0)];
		if (e.key === 'ArrowUp' || e.key === 'ArrowDown') { const down = e.key === 'ArrowDown', far = l.map((s) => ({ s, r: cards.get(s.id).getBoundingClientRect() })).filter(({ r }) => (down ? r.top > here.top + 4 : r.top < here.top - 4)).sort((a, b) => Math.abs(a.r.top - here.top) - Math.abs(b.r.top - here.top) || Math.abs(a.r.left - here.left) - Math.abs(b.r.left - here.left)); next = far[0]?.s; }
		if (next) { e.preventDefault(); many.clear(); on = next.id; show(); cards.get(on).scrollIntoView({ block: 'nearest' }); cards.get(on).firstChild.focus({ preventScroll: true }); }
	}
});

let copied = 0;
host?.addEventListener('message', (e) => {
	const m = e.data;
	if (m.t === 'page') go(m.page);
	else if (m.t === 'state') { const was = new Map(state.shots.map((s) => [s.id, s])); state = m; for (const s of m.shots) { const o = was.get(s.id); s.seen = (o?.seen || 0) + (o && !o.ready && s.ready ? 1 : 0); if (!s.w && o?.w) { s.w = o.w; s.h = o.h; } } show(); settings(); buttons(); bin(); }
	else if (m.t === 'clip') { go('clip'); showClip(m); }
	else if (m.t === 'making') $('progress').querySelector('i').style.width = `${m.part * 100}%`;
	else if (m.t === 'made') { busy = false; if (clip) options(); if (m.text) bar(m.text, false, 5000); }
	else if (m.t === 'found') { found = Object.fromEntries(Object.entries(m.by).map(([w, ids]) => [w, new Set(ids)])); show(); }
	else if (m.t === 'copied') { clearTimeout(copied); $('copy').textContent = 'COPIED'; copied = setTimeout(() => { $('copy').textContent = 'COPY'; }, 1500); }
	else if (m.t === 'sorry') bar(m.text, false, 5000);
});
setInterval(() => { if (state.shots.some((s) => s.until)) show(); }, 30000);
tell('hello');
