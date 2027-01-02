// Draws the pictures of the Easter theme as PNG files with Playwright's browser. Then run pack.py.
// Usage: node draw.js <folder for the PNG files>
const { chromium } = require('playwright'), fs = require('fs'), path = require('path');
const out = process.argv[2];
const DEFS = `<defs>
<radialGradient id="fur" cx=".38" cy=".3" r=".85"><stop offset="0" stop-color="#fff"/><stop offset=".55" stop-color="#fdf3f2"/><stop offset="1" stop-color="#dcc3cf"/></radialGradient>
<linearGradient id="limb" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fffaf9"/><stop offset="1" stop-color="#e2ccd6"/></linearGradient>
<linearGradient id="inner" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffc7d6"/><stop offset="1" stop-color="#f58fb0"/></linearGradient>
<linearGradient id="dress" x1="0" y1="0" x2=".25" y2="1"><stop offset="0" stop-color="#d9b8ff"/><stop offset=".6" stop-color="#b98cf0"/><stop offset="1" stop-color="#9468d6"/></linearGradient>
<linearGradient id="iris" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#2b1b4d"/><stop offset=".55" stop-color="#5b3fa8"/><stop offset="1" stop-color="#a58bf0"/></linearGradient>
<linearGradient id="bow" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#8ff0e4"/><stop offset="1" stop-color="#35b8b4"/></linearGradient>
<linearGradient id="wicker" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#e8b878"/><stop offset="1" stop-color="#a86f38"/></linearGradient>
<radialGradient id="ground"><stop offset="0" stop-color="#2a1a40" stop-opacity=".45"/><stop offset="1" stop-color="#2a1a40" stop-opacity="0"/></radialGradient>
</defs>`;
const at = (x, y, r, s) => `<g transform="translate(${x} ${y}) rotate(${r})">${s}</g>`;
const LINE = 'stroke="#8a6480" stroke-width=".9" stroke-linejoin="round" stroke-linecap="round"';
const daisy = (r, mid = '#ffc933') => [...Array(7)].map((_, i) => `<ellipse cx="0" cy="${-r * .62}" rx="${r * .3}" ry="${r * .45}" fill="#fff" stroke="#d9c9e6" stroke-width="${r * .05}" transform="rotate(${i * 360 / 7})"/>`).join('') + `<circle r="${r * .32}" fill="${mid}"/>`;
const ear = `<path d="M-4 1 C-8 -11 -6 -25 0 -29 C6 -25 8 -11 4 1Z" fill="url(#fur)" ${LINE}/><path d="M-2 -2 C-4.4 -11 -3.4 -20 0 -24 C3.4 -20 4.4 -11 2 -2Z" fill="url(#inner)"/>`;
const leg = `<path d="M-3.2 0 L-3 11 Q-3.4 15 1 15 L6 15 Q9 14.6 8 12 Q6 10 3.2 10 L3.2 0Z" fill="url(#limb)" ${LINE}/>`;
const arm = `<path d="M-2.6 0 Q-3.2 9 -1.6 13.5 Q0 16 2 13.5 Q3.2 9 2.6 0Z" fill="url(#limb)" ${LINE}/>`;
const basket = `<path d="M-7 1 Q0 -14 7 1" fill="none" stroke="#a86f38" stroke-width="1.5"/><ellipse cx="-3.4" cy="0" rx="3" ry="4" fill="#ffd95e"/><ellipse cx="3.2" cy="0" rx="3" ry="4" fill="#7fd4f5"/><ellipse cx="0" cy="-1" rx="3" ry="4" fill="#ff9cc0"/>
<path d="M-8.5 1 H8.5 L6.5 9.5 Q0 11.5 -6.5 9.5Z" fill="url(#wicker)" stroke="#875526" stroke-width=".8"/><path d="M-7.8 4 H7.8 M-7 7 H7" stroke="#875526" stroke-width=".7" opacity=".6"/>`;
// inner: on which side the other eye is. The lid rises towards it, or she would look angry.
const eye = (x, w, shut, inner) => shut ? `<path d="M${x - w} -1 Q${x} 2.6 ${x + w} -1" fill="none" stroke="#3a2450" stroke-width="1.3" stroke-linecap="round"/>`
  : `<ellipse cx="${x}" cy="0" rx="${w}" ry="5.2" fill="url(#iris)"/><circle cx="${x + w * .3}" cy="-2.2" r="1.6" fill="#fff"/><circle cx="${x - w * .35}" cy="2" r=".8" fill="#fff"/><path d="M${x - w - (inner < 0 ? .1 : .8)} ${inner < 0 ? -4.4 : -1.6} Q${x - inner * .6} -7.6 ${x + w + (inner < 0 ? .8 : .1)} ${inner < 0 ? -1.6 : -4.4}" fill="none" stroke="#3a2450" stroke-width="1.4" stroke-linecap="round"/>`;
// p: 0 to 1 through a skip. pose: stands and waves with the paw at this angle, or blinks.
function bunny({ p = null, wave = null, blink = false }) {
  const still = p === null, c = Math.cos(2 * Math.PI * (p || 0)), air = still ? 0 : Math.abs(Math.sin(2 * Math.PI * p)), up = 8 * air, sway = still ? 0 : 1;
  const tilt = still ? -3 : 4, back = still ? -6 : -24 - 14 * air;
  const head = at(3, -47, still ? -4 : 2 * c,
    at(-7, -11, back - 8, ear) + at(2, -13, back + 12, ear) +
    `<ellipse cx="1" cy="0" rx="17.5" ry="15" fill="url(#fur)" ${LINE}/><path d="M-3 -14.4 Q1 -9 0 -7 Q4 -9 5 -14 Q9 -10 8.5 -7.5 Q12 -9 11 -12.4" fill="#fff" stroke="#d9c0cd" stroke-width=".7"/>` +
    `<g transform="translate(0 1)">${eye(1.4, 3.7, blink, 1)}${eye(12.6, 2.9, blink, -1)}</g>` + (blink ? '' : `<path d="M-2.9 -1.8 L-5.4 -3 M-2.2 -3.8 L-4.4 -5.8" stroke="#3a2450" stroke-width="1.1" stroke-linecap="round"/>`) +
    `<ellipse cx="-4.5" cy="7.4" rx="3.6" ry="2.1" fill="#ff8fae" opacity=".55"/><ellipse cx="15" cy="7" rx="2" ry="1.8" fill="#ff8fae" opacity=".55"/><path d="M6.4 5.6 h3.4 l-1.7 2Z" fill="#f0668e" stroke="#f0668e" stroke-width=".8" stroke-linejoin="round"/><path d="M4.8 9.2 Q6.6 11.2 8.1 8.6 Q9.8 11 11.2 9" fill="none" stroke="#8a5570" stroke-width=".9" stroke-linecap="round"/>` +
    at(-7, -12, -18, `<path d="M0 0 C-4 -7 -12 -7 -11 0 C-12 7 -4 6 0 0 C4 -7 12 -7 11 0 C12 7 4 6 0 0Z" fill="url(#bow)" stroke="#238a8c" stroke-width=".8"/>${daisy(3.6)}`));
  const dress = `<path d="M-5 -35 Q3 -38 9 -35 Q11 -25 17 -13 Q14 -9 10.5 -11.5 Q7 -8 3 -11 Q-1 -8 -5 -11 Q-9 -8 -13 -12.5 Q-7 -24 -5 -35Z" fill="url(#dress)" stroke="#7450b0" stroke-width=".9" stroke-linejoin="round"/>
<path d="M-12 -14 Q-9 -10.4 -5 -13 Q-1 -10 3 -13 Q7 -10 10.5 -13.4 Q13.6 -11 15.8 -14.4" fill="none" stroke="#fff" stroke-width="1.3" opacity=".85"/>` +
    [[-4, -20], [4, -18], [11, -19], [1, -26], [8, -26]].map(([x, y]) => `<circle cx="${x}" cy="${y}" r="1.1" fill="#fff3b0"/>`).join('') + `<path d="M-5.4 -34 Q2 -29.6 9.4 -34" fill="none" stroke="#fff" stroke-width="2.4" stroke-linecap="round"/>`;
  const body = at(-2, -14, 36 * c * sway, leg) + at(-2, -33, still ? 14 : 30 * c, arm) +
    `<g>${[[-15, -19, 5], [-12, -23, 4], [-17, -15, 3.6], [-12, -16, 5]].map(([x, y, r]) => `<circle cx="${x}" cy="${y}" r="${r}" fill="url(#fur)"/>`).join('')}</g>` +
    at(5, -14, -36 * c * sway, leg) + dress + head +
    (wave === null ? at(7, -32, still ? -20 : -50 - 10 * c, arm + at(0, 14, still ? 20 : 50 - 6 * c, basket)) : at(-5, -31, 24, arm + at(0, 14, -24, basket)) + at(10, -31, wave, arm));
  return `<svg xmlns="http://www.w3.org/2000/svg" width="96" height="98" viewBox="-48 -94 96 98">${DEFS}<ellipse cx="0" cy="0" rx="${20 - up * .6}" ry="3.4" fill="url(#ground)" opacity="${1 - up / 14}"/><g transform="translate(0 ${-up}) rotate(${tilt})">${body}</g></svg>`;
}
function egg(i) {
  const shape = 'M0 -40 C17 -40 30 -14 30 6 C30 26 17 40 0 40 C-17 40 -30 26 -30 6 C-30 -14 -17 -40 0 -40Z';
  const [base, deep, a, b] = [['#ffb3d1', '#e0689c', '#fff', '#fff0a8'], ['#a6dcff', '#4f9fdc', '#fff', '#ffe066'], ['#ffe98a', '#e8ac2e', '#ff8fb8', '#7fd6a0'], ['#d5b8ff', '#8f62d6', '#fff3b0', '#9fe0ff'], ['#a8ecc4', '#46b07c', '#fff', '#ff9ec4'], ['#ffc79c', '#ea8248', '#fff', '#c6a4ff']][i];
  const band = (y, w, c, o = 1) => `<path d="M-34 ${y} Q0 ${y + 9} 34 ${y}" fill="none" stroke="${c}" stroke-width="${w}" opacity="${o}"/>`;
  const zig = (y, c, w = 3) => `<path d="M-35 ${y} ${[...Array(10)].map((_, k) => `L${-31.5 + k * 7} ${y + (k % 2 ? 0 : 7) + 8 * (1 - ((-31.5 + k * 7) / 33) ** 2)}`).join(' ')}" fill="none" stroke="${c}" stroke-width="${w}" stroke-linejoin="round"/>`;
  const dots = (y, c, n, r) => [...Array(n)].map((_, k) => { const t = (k + .5) / n * 2 - 1, x = 31 * Math.sin(t * 1.35); return `<ellipse cx="${x}" cy="${y + 7 * (1 - t * t)}" rx="${r * Math.cos(t * 1.2)}" ry="${r}" fill="${c}"/>`; }).join('');
  const flowers = (y, n, r) => [...Array(n)].map((_, k) => { const t = (k + .5) / n * 2 - 1; return `<g transform="translate(${29 * Math.sin(t * 1.2)} ${y + 7 * (1 - t * t)}) scale(${Math.cos(t * 1.1)} 1)">${daisy(r, b)}</g>`; }).join('');
  const art = [band(-12, 5, b) + band(0, 9, a) + band(12, 5, b) + dots(-1, deep, 6, 2), dots(-27, a, 4, 3) + dots(-14, b, 5, 3.6) + dots(-1, a, 6, 4) + dots(13, b, 5, 3.8) + dots(25, a, 4, 3),
    zig(-16, b) + zig(-3, a, 4) + zig(10, b), band(-16, 2.5, a) + flowers(-3, 4, 8.5) + band(15, 2.5, a) + dots(20, b, 5, 2.4) + dots(-27, b, 4, 2.2), band(-16, 3, a) + band(15, 3, a) + flowers(-4, 4, 8) + dots(24, b, 4, 2.4), dots(-26, b, 4, 2.6) + band(-15, 3, a) + zig(-4, b, 4) + band(13, 3, a) + dots(20, a, 5, 2.6)][i];
  return `<svg xmlns="http://www.w3.org/2000/svg" width="68" height="88" viewBox="-34 -44 68 88"><defs><clipPath id="c"><path d="${shape}"/></clipPath>
<radialGradient id="body" cx=".36" cy=".28" r=".85"><stop offset="0" stop-color="#fff" stop-opacity=".75"/><stop offset=".3" stop-color="#fff" stop-opacity=".12"/><stop offset=".62" stop-color="${deep}" stop-opacity=".05"/><stop offset="1" stop-color="${deep}" stop-opacity=".95"/></radialGradient></defs>
<g clip-path="url(#c)"><path d="${shape}" fill="${base}"/>${art}<path d="${shape}" fill="url(#body)"/><path d="M-22 22 Q0 42 23 18 Q12 34 0 35 Q-12 34 -22 22Z" fill="#fff" opacity=".28"/></g>
<path d="${shape}" fill="none" stroke="${deep}" stroke-width="1.4"/><ellipse cx="-11" cy="-20" rx="5" ry="8.5" transform="rotate(24 -11 -20)" fill="#fff" opacity=".85"/></svg>`;
}
let seed = 7; const rnd = (a, b) => { seed = seed * 16807 % 2147483647; return a + (b - a) * seed / 2147483647; };
function blades(w, h, n, from, colors) {
  return [...Array(n)].map((_, i) => { const x = (i + rnd(.1, .9)) * w / n, top = from + rnd(0, 16), lean = rnd(-9, 9), t = rnd(2.2, 3.8); return `<path d="M${x - t} ${h + 2} Q${x - t * .6} ${(top + h) / 2} ${x + lean} ${top} Q${x + t * .9} ${(top + h) / 2} ${x + t} ${h + 2}Z" fill="${colors[i % colors.length]}"/>`; }).join('');
}
const grass = () => `<svg xmlns="http://www.w3.org/2000/svg" width="120" height="62" viewBox="0 0 120 62"><defs><linearGradient id="g1" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#b6ec86"/><stop offset="1" stop-color="#3f9a4c"/></linearGradient><linearGradient id="g2" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#8fd873"/><stop offset="1" stop-color="#2d7f44"/></linearGradient></defs>
${blades(120, 62, 22, 8, ['url(#g2)'])}<rect y="52" width="120" height="10" fill="#36894a"/>${blades(120, 62, 20, 20, ['url(#g1)', 'url(#g2)'])}<g transform="translate(18 44)">${daisy(8)}</g><g transform="translate(99 48)">${daisy(7)}</g><g transform="translate(78 53)">${daisy(5, '#ff8fb8')}</g></svg>`;
const meadow = () => `<svg xmlns="http://www.w3.org/2000/svg" width="120" height="120" viewBox="0 0 120 120"><defs><linearGradient id="s" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#9ed8fb"/><stop offset=".6" stop-color="#e3f4ff"/><stop offset="1" stop-color="#fff3df"/></linearGradient><linearGradient id="h" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#c6eda3"/><stop offset="1" stop-color="#7cc873"/></linearGradient></defs><rect width="120" height="120" fill="url(#s)"/><g fill="#fff" opacity=".9"><ellipse cx="30" cy="22" rx="16" ry="6"/><ellipse cx="36" cy="17" rx="9" ry="7"/><ellipse cx="95" cy="34" rx="13" ry="4.5"/></g><path d="M0 74 Q32 56 66 70 T120 62 V120 H0Z" fill="url(#h)"/></svg>`;
const flower = () => `<svg xmlns="http://www.w3.org/2000/svg" width="26" height="26" viewBox="-13 -13 26 26">${daisy(12)}</svg>`;
// ---- icons, 84 x 84, for the things people put on keys most. Anything else gets its usual symbol on a cream egg.
const G = (id, a, b, c) => `<linearGradient id="${id}" x1="0" y1="0" x2=".3" y2="1"><stop offset="0" stop-color="${a}"/><stop offset=".5" stop-color="${b}"/><stop offset="1" stop-color="${c}"/></linearGradient>`;
const ICON_DEFS = `<defs>${G('pink', '#ffe0ec', '#ff9fc2', '#e0648f')}${G('violet', '#eadcff', '#bf9af2', '#8c5fd0')}${G('blue', '#dff3ff', '#94d0f7', '#4a98d8')}${G('mint', '#ddf9e8', '#8fdcb0', '#429f72')}${G('sun', '#fffbd6', '#ffe07a', '#f2b02e')}${G('leaf', '#b9eb93', '#6fc069', '#3b8c4c')}${G('carrot', '#ffc48a', '#ff9440', '#e0691c')}${G('cream', '#ffffff', '#fff5e4', '#ecd2b4')}${G('wood', '#f6d9ae', '#dba46a', '#a86f3c')}<radialGradient id="glow"><stop offset="0" stop-color="#fffbe0"/><stop offset="1" stop-color="#ffe27a" stop-opacity="0"/></radialGradient></defs>`;
const E = (x, y, w, h, fill, line, more = '') => `<g transform="translate(${x} ${y}) scale(${w / 30} ${h / 40})"><path d="M0 -40 C17 -40 30 -14 30 6 C30 26 17 40 0 40 C-17 40 -30 26 -30 6 C-30 -14 -17 -40 0 -40Z" fill="${fill}" stroke="${line}" stroke-width="2" vector-effect="non-scaling-stroke"/>${more}<ellipse cx="-11" cy="-19" rx="5" ry="9" transform="rotate(24 -11 -19)" fill="#fff" opacity=".8"/></g>`;
const S = (d, fill, line, w = 1.8) => `<path d="${d}" fill="${fill}" stroke="${line}" stroke-width="${w}" stroke-linejoin="round" stroke-linecap="round"/>`;
const leafAt = (x, y, r, k = 1) => `<g transform="translate(${x} ${y}) rotate(${r}) scale(${k})">${S('M0 0 Q7 -9 18 -5 Q12 5 0 0Z', 'url(#leaf)', '#34783f', 1.4)}</g>`;
const stripe = `<path d="M-29 2 Q0 12 29 2" stroke="#fff" stroke-width="6" fill="none" opacity=".9"/><path d="M-26 17 Q0 27 26 17" stroke="#ffe27a" stroke-width="4" fill="none"/>`;
const bell = (x, y, r, k, fill, line) => `<g transform="translate(${x} ${y}) rotate(${r}) scale(${k})"><circle cx="0" cy="25" r="6" fill="url(#sun)" stroke="#d99a1e"/>${S('M0 -2 C-11 0 -11 13 -18 23 Q-12 27 -9 22 Q-5 29 0 23 Q5 29 9 22 Q12 27 18 23 C11 13 11 0 0 -2Z', fill, line)}<path d="M-5 5 Q-9 11 -11 18" stroke="#fff" stroke-width="2.4" stroke-linecap="round" fill="none" opacity=".75"/></g>`;
const house = (inside) => `${S('M8 74 V43 C8 20 24 8 42 8 C60 8 76 20 76 43 V74Z', 'url(#violet)', '#7148ae')}<path d="M14 34 C18 20 29 13 42 13 C55 13 66 20 70 34" stroke="#fff" stroke-width="3" fill="none" stroke-dasharray="1 7" stroke-linecap="round"/><path d="M19 74 V47 C19 35 30 29 42 29 C54 29 65 35 65 47 V74Z" fill="${inside ? '#6b4a86' : 'url(#cream)'}" stroke="#7148ae" stroke-width="1.8"/>`;
const ICONS = {
  lamp: E(42, 60, 13, 17, 'url(#blue)', '#3f86c0', stripe) + S('M42 47 V38', 'none', '#3f86c0', 4) + S('M42 6 C34 12 32 10 24 8 C18 20 16 30 14 41 Q28 47 42 45 Q56 47 70 41 C68 30 66 20 60 8 C52 10 50 12 42 6Z', 'url(#pink)', '#c24c78') + `<path d="M42 7 C32 18 31 32 33 44 M42 7 C52 18 53 32 51 44" stroke="#c24c78" stroke-width="1.5" fill="none" opacity=".55"/><path d="M25 15 Q21 26 20 36" stroke="#fff" stroke-width="3.4" stroke-linecap="round" fill="none" opacity=".75"/>`,
  floor: S('M42 78 V36', 'none', '#4a9a55', 4.5) + leafAt(42, 66, -12, 1.25) + `<g transform="translate(42 60) scale(-1 1)">${leafAt(0, 0, -16, 1.2)}</g><g transform="translate(42 27)">${[...Array(8)].map((_, i) => `<ellipse cx="0" cy="-15" rx="7.4" ry="11" transform="rotate(${i * 45})" fill="url(#pink)" stroke="#c24c78" stroke-width="1.3"/>`).join('')}<circle r="9.5" fill="url(#sun)" stroke="#d99a1e" stroke-width="1.4"/></g>` + S('M28 79 H56', 'none', '#3b8c4c', 4),
  desk: S('M28 76 C18 44 24 14 52 20', 'none', '#4a9a55', 4.5) + leafAt(24, 56, -28, 1.35) + bell(53, 20, -12, 1.25, 'url(#blue)', '#3f80bd') + S('M14 77 Q28 68 42 77Z', 'url(#leaf)', '#34783f'),
  sofa: [-1, 1].map(d => `<g transform="translate(${42 + d * 12} 26) rotate(${d * 12})">${S('M-6 4 C-9 -10 -6 -21 0 -22 C6 -21 9 -10 6 4Z', 'url(#pink)', '#c24c78')}<path d="M0 0 V-14" stroke="#fff" stroke-width="4" stroke-linecap="round" opacity=".75"/></g>`).join('') + S('M14 48 V34 Q14 24 24 24 H60 Q70 24 70 34 V48Z', 'url(#pink)', '#c24c78') + E(31, 42, 8, 10.5, 'url(#sun)', '#d99a1e', stripe) + E(53, 42, 8, 10.5, 'url(#blue)', '#3f86c0', stripe) + S('M6 44 Q6 37 13 37 Q20 37 20 44 V51 H64 V44 Q64 37 71 37 Q78 37 78 44 V66 Q78 69 75 69 H9 Q6 69 6 66Z', 'url(#pink)', '#c24c78') + S('M15 70 V76 M69 70 V76', 'none', '#a86f3c', 5),
  picture: S('M30 14 L42 4 L54 14', 'none', '#a86f3c', 2.4) + S('M8 14 H76 V76 H8Z', 'url(#wood)', '#8a5a2e') + `<rect x="15" y="21" width="54" height="48" fill="#cfeaff" stroke="#8a5a2e" stroke-width="1.2"/><path d="M15 56 Q34 46 50 54 T69 50 V69 H15Z" fill="url(#leaf)"/>` + E(36, 51, 10.5, 14, 'url(#violet)', '#7148ae', stripe) + E(53, 56, 8, 10.5, 'url(#pink)', '#c24c78', stripe) + `<circle cx="60" cy="30" r="5" fill="#ffd95e"/>`,
  lantern: S('M42 52 V78', 'none', '#7148ae', 5) + S('M30 79 H54', 'none', '#7148ae', 4) + `<circle cx="42" cy="34" r="26" fill="url(#glow)" opacity=".8"/>` + S('M26 20 H58 L53 53 H31Z', '#fffbe8', '#7148ae') + E(42, 37, 9, 12.5, 'url(#sun)', '#d99a1e') + S('M21 21 Q42 2 63 21Z', 'url(#violet)', '#7148ae') + S('M28 54 H56', 'none', '#7148ae', 4.5) + `<circle cx="42" cy="7" r="3.4" fill="#ff9fc2" stroke="#c24c78"/>` + leafAt(42, 70, -14, 1),
  garage: house(false) + `<path d="M19 50 H65 M19 58 H65 M19 66 H65" stroke="#d3b28e" stroke-width="2"/><circle cx="42" cy="21" r="0"/><g transform="translate(42 21)">${daisy(6)}</g>`,
  garage_open: house(true) + `<circle cx="42" cy="58" r="20" fill="url(#glow)" opacity=".75"/>` + [-1, 1].map(d => `<g transform="translate(${42 + d * 6} 58) rotate(${d * 9})">${S('M-4 2 C-6.5 -9 -4 -19 0 -20 C4 -19 6.5 -9 4 2Z', 'url(#cream)', '#8a6480', 1.3)}<path d="M0 -2 V-13" stroke="#ff9fc2" stroke-width="3" stroke-linecap="round"/></g>`).join('') + `<path d="M27 74 C27 60 33 55 42 55 C51 55 57 60 57 74Z" fill="url(#cream)" stroke="#8a6480" stroke-width="1.3"/><circle cx="37" cy="65" r="2.2" fill="#3a2450"/><circle cx="47" cy="65" r="2.2" fill="#3a2450"/><path d="M40.4 69 h3.2 l-1.6 2Z" fill="#f0668e"/><g transform="translate(42 21)">${daisy(6)}</g>`,
  power: E(42, 42, 29, 38, 'url(#pink)', '#c24c78') + `<path d="M31 35 A17 17 0 1 0 53 35 M42 25 V45" stroke="#b83a68" stroke-width="8.5" stroke-linecap="round" fill="none" opacity=".45" transform="translate(0 1.5)"/><path d="M31 35 A17 17 0 1 0 53 35 M42 25 V45" stroke="#fff" stroke-width="6.5" stroke-linecap="round" fill="none"/>`,
  carrot: `<g transform="translate(0 42)">${[-24, 0, 24].map(r => `<g transform="translate(57 0) rotate(${r})">${S('M0 0 Q9 -7 23 -2 Q12 6 0 0Z', 'url(#leaf)', '#34783f', 1.4)}</g>`).join('')}${S('M4 0 Q22 -15 48 -17 Q61 -16 61 0 Q61 16 48 17 Q22 15 4 0Z', 'url(#carrot)', '#b9520f')}<path d="M26 -11 Q29 -6 28 -2 M41 -16 Q45 -10 44 -5 M34 13 Q36 9 35 5 M50 16 Q52 11 51 7" stroke="#b9520f" stroke-width="1.8" stroke-linecap="round" fill="none"/><path d="M26 -7 Q38 -12 48 -12" stroke="#fff" stroke-width="3" stroke-linecap="round" fill="none" opacity=".6"/></g>`,
  bulb: `<circle cx="42" cy="34" r="34" fill="url(#glow)" opacity=".7"/>` + `<g transform="rotate(180 42 33)">${E(42, 33, 21, 27, 'url(#sun)', '#d99a1e')}</g><ellipse cx="34" cy="21" rx="4" ry="7" transform="rotate(24 34 21)" fill="#fff" opacity=".9"/><path d="M34 54 L37 36 L42 43 L47 36 L50 54" stroke="#e58a1a" stroke-width="2.4" fill="none" stroke-linejoin="round"/>` + S('M31 57 H53 L50 73 Q42 78 34 73Z', 'url(#violet)', '#7148ae') + `<path d="M32 62 H52 M33 68 H51" stroke="#fff" stroke-width="2"/>`,
  garland: `<path d="M3 18 Q42 46 81 18" stroke="#4a9a55" stroke-width="3" fill="none"/>` + [[14, 40, 'pink', '#c24c78', 10], [33, 50, 'sun', '#d99a1e', 4], [52, 50, 'blue', '#3f86c0', -4], [71, 40, 'violet', '#7148ae', -10]].map(([x, y, f, l, r]) => `<g transform="rotate(${r} ${x} ${y})">${E(x, y, 9, 12.5, `url(#${f})`, l, stripe)}</g>`).join('') + leafAt(23, 30, 150, .7) + leafAt(61, 30, 30, .7),
  piano: S('M8 18 H76 V68 H8Z', 'url(#violet)', '#7148ae') + `<rect x="13" y="28" width="58" height="36" fill="#fffaf2" stroke="#7148ae" stroke-width="1.3"/><path d="M24.6 28 V64 M36.2 28 V64 M47.8 28 V64 M59.4 28 V64" stroke="#c9b2e8" stroke-width="1.6"/>` + [24.6, 36.2, 59.4].map((x, i) => `<rect x="${x - 3.6}" y="28" width="7.2" height="21" rx="1.5" fill="${['#ff9fc2', '#8fdcb0', '#94d0f7'][i]}" stroke="#7148ae" stroke-width="1"/>`).join('') + `<g transform="translate(66 17)">${daisy(9)}</g>`,
  fan: [['pink', '#c24c78'], ['sun', '#d99a1e'], ['mint', '#3b8c68'], ['violet', '#7148ae']].map(([f, l], i) => `<g transform="translate(42 42) rotate(${i * 90 + 20})">${S('M0 -4 C-20 -14 -16 -38 3 -37 C18 -35 15 -16 0 -4Z', `url(#${f})`, l)}</g>`).join('') + `<circle cx="42" cy="42" r="8" fill="url(#cream)" stroke="#a86f3c" stroke-width="1.6"/>`,
  blank: E(42, 42, 30, 39, 'url(#cream)', '#d3b28e').replace(/<ellipse[^>]*>/, ''),
};
(async () => {
  const all = {};
  for (let i = 0; i < 8; i++) all['a' + i + '-skip'] = bunny({ p: i / 8 });
  all['b0-wave'] = bunny({ wave: -98 }); all['b1-wave'] = bunny({ wave: -128 }); all['b2-blink'] = bunny({ blink: true, wave: -98 });
  for (let i = 0; i < 6; i++) all['c' + i + '-egg'] = egg(i);
  all['d0-grass'] = grass(); all['d1-meadow'] = meadow(); all['d2-daisy'] = flower();
  Object.entries(ICONS).forEach(([n, s], i) => all['e' + String(i).padStart(2, '0') + '-' + n] = `<svg xmlns="http://www.w3.org/2000/svg" width="84" height="84" viewBox="0 0 84 84">${ICON_DEFS}${s}</svg>`);
  const b = await chromium.launch(), p = await b.newPage();
  fs.mkdirSync(out, { recursive: true });
  for (const [name, svg] of Object.entries(all)) {
    await p.setContent(`<style>*{margin:0}svg{display:block}</style>${svg}`);
    await p.locator('svg').screenshot({ path: path.join(out, name + '.png'), omitBackground: true });
  }
  await b.close();
})();
