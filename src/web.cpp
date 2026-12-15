#include "web.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "shelf.h"
#include "locate.h"
#include "books.h"

static WebServer server(80);

// Each page is sent as: PAGE_TOP + its body + COMMON_JS + its own script + PAGE_END.
static const char PAGE_TOP[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Shelf</title>
<style>
  :root { --bg: #f3eddf; --card: #fffaf0; --text: #342238; --muted: #736575; --line: #d8cbbd;
          --soft: #e8dfd0; --accent: #783e40; --ok: #405c45; --warn: #9a5b12; --bad: #a53230;
          color-scheme: light; }
  * { box-sizing: border-box; }
  body { font-family: -apple-system, "Segoe UI", Roboto, sans-serif; background: var(--bg); color: var(--text);
         margin: 0; line-height: 1.4; }
  header { background: var(--card); border-bottom: 1px solid var(--line); }
  .wrap { max-width: 1200px;margin: 0 auto; padding: 0 16px; }
  header .wrap { display: flex; align-items: center; justify-content: space-between; gap: 12px; padding: 14px 16px; }
  h1 { font-size: 1.2rem; margin: 0; letter-spacing: -.01em; }
  nav { display: flex; gap: 20px; margin: 0 auto 0 28px; }
  nav a { color: var(--muted); font-weight: 600; font-size: .9rem; text-decoration: none; padding: 4px 0;
          border-bottom: 2px solid transparent; }
  nav a.on { color: var(--text); border-bottom-color: var(--accent); }
  h2 { font-size: .95rem; margin: 0 0 12px; }
  h3 { font-size: .85rem; margin: 20px 0 8px; }
  .hint { font-size: .8rem; color: var(--muted); margin: 8px 0 0; }
  #status { font-size: .8rem; font-weight: 600; padding: 4px 12px; border-radius: 99px; background: var(--soft);
            color: var(--muted); white-space: nowrap; }
  #status::before { content: ""; display: inline-block; width: 8px; height: 8px; border-radius: 50%;
                    background: currentColor; margin-right: 7px; }
  #status.live { color: var(--ok); }
  #status.paused { color: var(--warn); }
  #status.bad { color: var(--bad); }
  main.wrap { padding-top: 16px; padding-bottom: 32px; }
  .card { background: var(--card); border: 1px solid var(--line); border-radius: 12px; padding: 16px;
          margin-bottom: 16px; }
  /* Library on the left and stats on the right, both staying in view while the middle scrolls. */
  .layout { display: grid; grid-template-columns: 270px minmax(0, 1fr) 170px; grid-template-areas: "lib main stats";
            gap: 16px; align-items: start; }
  .lib { grid-area: lib; position: sticky; top: 16px; max-height: calc(100vh - 32px); overflow-y: auto;
         border-top: 4px solid var(--accent); }
  .lib h2 { font-size: 1.35rem; }
  .middle { grid-area: main; min-width: 0; }
  .stats { grid-area: stats; position: sticky; top: 16px; display: grid; gap: 12px; }
  .stats .card { margin: 0; padding: 12px 16px; }
  .stats b { display: block; font-size: 1.8rem; color: var(--accent); font-variant-numeric: tabular-nums; }
  @media (max-width: 920px) {
    .layout { grid-template-columns: minmax(0, 1fr); grid-template-areas: "stats" "lib" "main"; gap: 0; }
    .lib, .stats { position: static; max-height: none; }
    .stats { grid-template-columns: repeat(3, 1fr); margin-bottom: 16px; }
  }
  .stats span { font-size: .78rem; color: var(--muted); }

  #shelf { display: flex; justify-content: center; align-items: flex-start; gap: 6px; padding-bottom: 8px;
           border-bottom: 8px solid var(--soft); }
  .slot { flex: 0 1 68px; min-width: 0; display: flex; flex-direction: column; gap: 6px; text-align: center; }
  .line { flex: none; width: 2px; height: 250px; margin-top: 23px; background: var(--muted); }
  .num { font-size: .75rem; font-weight: 600; color: var(--muted); min-height: 1.4em; }
  .spine { height: 250px;border-radius: 4px 4px 0 0; border: 1px dashed var(--line); display: flex;
           align-items: center; justify-content: center; overflow: hidden; }
  .spine span { writing-mode: vertical-rl; font-size: .85rem; color: var(--muted); max-height: 100%;
                white-space: nowrap; padding: 8px 0; }
  .spine.full { border: 0; box-shadow: inset 3px 0 0 #ffffff30, inset -3px 0 0 #00000030; }
  .spine.full span { color: #fff; font-weight: 600; text-shadow: 0 1px 3px #000a; }
  .spine.unsure { outline: 2px solid var(--warn); outline-offset: 1px; }
  .sig { font-size: .68rem; color: var(--muted); min-height: 2.8em; }
  .sig em { display: block; font-style: normal; font-weight: 600; color: var(--warn); }

  #library { list-style: none; margin: 0; padding: 0; }
  #library li { display: flex; align-items: center; gap: 12px; padding: 11px 0; border-bottom: 1px solid var(--line); }
  #library li:last-child { border-bottom: 0; }
  #library i { width: 14px; height: 40px; border-radius: 3px; flex: none; box-shadow: inset 3px 0 #ffffff35; }
  #library .info { flex: 1; min-width: 0; }
  #library .name { display: block; font-weight: 700; margin-bottom: 3px; overflow-wrap: anywhere; }
  .tag { font-size: .75rem; padding: 2px 9px; border-radius: 99px; background: var(--soft); color: var(--muted);
         white-space: nowrap; }
  .tag.in { color: var(--ok); font-weight: 600; }
  .tag.check { color: var(--warn); font-weight: 600; }

  .form { display: flex; flex-wrap: wrap; gap: 10px 16px; align-items: center; font-size: .85rem; }
  button, select, input[type=number] { font: inherit; background: var(--card); color: var(--text);
    border: 1px solid var(--line); border-radius: 8px; padding: 6px 10px; }
  button { cursor: pointer; font-weight: 600; }
  button:hover { border-color: var(--accent); }
  button.primary { background: var(--accent); border-color: var(--accent); color: #fff; }
  input[type=number] { width: 5.5em; }
  #writeMsg { color: var(--muted); }
  summary { cursor: pointer; font-weight: 600; font-size: .95rem; }
  .scroll { overflow-x: auto; }
  table { border-collapse: collapse; font-size: .78rem; width: 100%; }
  td, th { border-bottom: 1px solid var(--line); padding: 5px 8px; text-align: left; white-space: nowrap; }
  th { color: var(--muted); font-weight: 600; }
  td.n { text-align: right; font-variant-numeric: tabular-nums; }
  td select { padding: 2px 6px; }
  tr.busy td { background: var(--soft); }
  tr.off td { opacity: .45; }
  #events { background: var(--soft); border-radius: 8px; padding: 10px; max-height: 240px; overflow: auto;
            font-size: .75rem; margin: 0; }
  @media (max-width: 560px) { .spine, .line { height: 210px; } .spine span { font-size: .7rem; } .sig { display: none; } }
</style>
</head>
<body>
<header><div class="wrap"><h1>Smart Shelf</h1>
<nav id="nav"><a href="/">Shelf</a><a href="/diagnostics">Diagnostics</a></nav><div id="status">Connecting</div></div></header>
)rawliteral";

static const char SHELF_BODY[] PROGMEM = R"rawliteral(
<main class="wrap layout">
  <aside class="card lib">
    <h2>Library</h2>
    <ul id="library"></ul>
  </aside>

  <aside class="stats">
    <div class="card"><b id="s_books">-</b><span>Books on shelf</span></div>
    <div class="card"><b id="s_free">-</b><span>Free slots</span></div>
    <div class="card"><b id="s_readers">-</b><span>Readers active</span></div>
  </aside>

  <div class="middle">
  <section class="card">
    <h2>Shelf</h2>
    <div id="shelf"></div>
    <p class="hint">The percentage under a book is how reliably its tag is being read.</p>
  </section>

  <section class="card">
    <h2>Register a tag</h2>
    <div id="writer" class="form"></div>
    <p class="hint">Hold exactly one tag in front of the chosen reader, then stick it on the back of the book.
    This overwrites whatever the tag held.</p>
  </section>

  </div>
</main>
)rawliteral";

static const char DIAG_BODY[] PROGMEM = R"rawliteral(
<main class="wrap">
  <section class="card">
    <h2>Settings</h2>
    <div id="global" class="form"></div>
    <p class="hint">Changes apply on the next scan and reset when the ESP32 restarts.</p>
    <p class="hint" id="meta"></p>
  </section>
  <section class="card">
    <h2>Readers</h2>
    <div class="scroll"><table id="readers"></table></div>
  </section>
  <section class="card">
    <h2>Tags in range</h2>
    <div class="scroll"><table id="tags"></table></div>
    <p class="hint">Each cell shows smoothed signal strength and total reads since reset.</p>
  </section>
  <section class="card">
    <h2>Event log</h2>
    <pre id="events"></pre>
  </section>
</main>
)rawliteral";

// Shared by both pages. tick() polls the ESP32 and hands the data to the page's own render().
static const char COMMON_JS[] PROGMEM = R"rawliteral(
<script>
const $ = id => document.getElementById(id);
const esc = s => String(s).replace(/[&<>"]/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
let books = {};
const bookName = id => books[id] ? books[id].name : 'Book #' + id;

const GAIN_OPT = [[0, 'auto'], [1, 'sweep always'], [2, 'fixed 48 dB'], [3, 'fixed 43 dB'], [4, 'fixed 38 dB'], [5, 'fixed 33 dB'], [6, 'fixed 23 dB']];
const TX_OPT = [[0, 'low'], [1, 'default'], [2, 'high'], [3, 'max']];
const FIELD_OPT = [[0, 'pulsed'], [1, 'continuous']];
const STATS = [['passes', 'passes'], ['answered', 'answered'], ['collisions', 'collisions'], ['selectFails', 'select fails'],
  ['errors', 'bad replies'], ['reads', 'tag reads'], ['fallback', 'fallback reads'], ['scanMs', 'scan ms']];

function setv(r, k, v) {
  fetch('/api/set?' + (r === null ? '' : 'r=' + r + '&') + 'k=' + k + '&v=' + encodeURIComponent(v)).then(tick);
}
function put(el, v) {
  if (document.activeElement === el) return; // do not fight the user while they are editing
  if (el.type === 'checkbox') el.checked = !!v; else el.value = v;
}
function opts(list) { return list.map(o => '<option value="' + o[0] + '">' + esc(o[1]) + '</option>').join(''); }

let busy = false;
async function tick() {
  if (busy) return;
  busy = true;
  const st = $('status');
  try {
    const r = await fetch('/api/shelf', { cache: 'no-store' });
    const d = await r.json();
    books = {};
    d.books.forEach(b => books[b.id] = b);
    render(d);
    st.className = d.cfg.paused ? 'paused' : 'live';
    st.textContent = d.cfg.paused ? 'Paused' : 'Live';
  } catch (e) {
    st.className = 'bad';
    st.textContent = 'Reconnecting';
  }
  busy = false;
}
</script>
)rawliteral";

static const char SHELF_JS[] PROGMEM = R"rawliteral(
<script>
// Draws |x|x|x|x: a line before each book, slots numbered from 1.
function buildShelf(n) {
  if ($('shelf').querySelectorAll('.slot').length === n) return;
  $('shelf').innerHTML = '';
  for (let i = 0; i < n; i++) {
    const line = document.createElement('div');
    line.className = 'line';
    $('shelf').appendChild(line);
    const el = document.createElement('div');
    el.className = 'slot';
    el.innerHTML = '<div class="num">' + (i + 1) + '</div><div class="spine"><span></span></div><div class="sig"></div>';
    $('shelf').appendChild(el);
  }
}

function renderShelf(d) {
  buildShelf(d.slots.length);
  const slots = $('shelf').querySelectorAll('.slot');
  d.slots.forEach((s, i) => {
    const spine = slots[i].querySelector('.spine');
    const full = s.book !== null;
    spine.className = 'spine' + (full ? ' full' : '') + (s.unsure ? ' unsure' : '');
    spine.style.background = full ? (books[s.book] ? books[s.book].color : '#667') : '';
    spine.title = full ? bookName(s.book) : 'Empty';
    spine.firstChild.textContent = full ? bookName(s.book) : 'Empty';
    slots[i].querySelector('.sig').innerHTML = full ? s.signal + '%' + (s.unsure ? '<em>check</em>' : '') : '';
  });

  const used = d.slots.filter(s => s.book !== null).length;
  $('s_books').textContent = used;
  $('s_free').textContent = d.slots.length - used;
  $('s_readers').textContent = d.readers.filter(r => r.enabled).length + ' / ' + d.readers.length;
}

function renderLibrary(d) {
  $('library').innerHTML = d.books.map(b => {
    const i = d.slots.findIndex(s => s.book === b.id);
    let cls = '', text = 'Not on shelf';
    if (i >= 0) {
      cls = d.slots[i].unsure ? ' check' : ' in';
      text = 'Slot ' + (i + 1) + (d.slots[i].unsure ? ' (check)' : '');
    } else if (d.unplaced.includes(b.id)) {
      cls = ' check';
      text = 'Detected, not placed';
    }
    return '<li><i style="background:' + esc(b.color) + '"></i><div class="info"><span class="name">' + esc(b.name) +
      '</span><span class="tag' + cls + '">' + text + '</span></div></li>';
  }).join('');
}

let writerBuilt = false;
function buildWriter(d) {
  $('writer').innerHTML =
    '<label>Reader <select id="w_reader">' + opts(d.readers.map((r, i) => [i, 'Reader ' + i])) + '</select></label>' +
    '<label>Book <select id="w_book">' + opts(d.books.map(b => [b.id, b.name])) + '</select></label>' +
    '<button id="w_go" class="primary">Write tag</button><span id="writeMsg"></span>';
  $('w_go').onclick = () => {
    $('writeMsg').textContent = 'Queued...';
    fetch('/api/write?r=' + $('w_reader').value + '&id=' + $('w_book').value + '&side=B').then(tick);
  };
  writerBuilt = true;
}

function render(d) {
  if (!writerBuilt) buildWriter(d);
  $('writeMsg').textContent = d.write;
  renderShelf(d);
  renderLibrary(d);
}
</script>
)rawliteral";

static const char DIAG_JS[] PROGMEM = R"rawliteral(
<script>
let controlsBuilt = false, paused = false;
function buildControls(d) {
  const num = (id, label) => '<label>' + label + ' <input type="number" id="g_' + id + '"></label>';
  $('global').innerHTML = '<button id="g_paused"></button>' +
    '<label><input type="checkbox" id="g_fallback"> Memorised-UID fallback</label>' +
    num('timeout', 'Present timeout (ms)') + num('sweep', 'Sweep above (tags)') +
    num('settle', 'Settle (ms)') + num('off', 'Off wait (ms)') +
    '<button id="g_reset">Reset stats</button><button id="g_defaults">Default settings</button>' +
    '<button id="g_forget">Forget memorised tags</button>';
  $('g_paused').onclick = () => setv(null, 'paused', paused ? 0 : 1);
  $('g_forget').onclick = () => { if (confirm('Forget all memorised tag UIDs?')) fetch('/api/forget').then(tick); };
  $('g_fallback').onchange = e => setv(null, 'fallback', e.target.checked ? 1 : 0);
  ['timeout', 'sweep', 'settle', 'off'].forEach(k => $('g_' + k).onchange = e => setv(null, k, e.target.value));
  $('g_reset').onclick = () => fetch('/api/reset').then(tick);
  $('g_defaults').onclick = () => fetch('/api/defaults').then(tick);

  let h = '<tr><th>Reader</th><th>On</th><th>Gain</th><th>Antenna drive</th><th>Field</th><th>Tags</th><th>Mode</th>' +
    '<th>Read per gain step</th>' + STATS.map(s => '<th>' + s[1] + '</th>').join('') + '<th>Last failure</th></tr>';
  d.readers.forEach((r, i) => {
    h += '<tr id="row' + i + '"><td>' + i + '</td><td><input type="checkbox" id="r' + i + '_enabled"></td>' +
      '<td><select id="r' + i + '_gain">' + opts(GAIN_OPT) + '</select></td>' +
      '<td><select id="r' + i + '_tx">' + opts(TX_OPT) + '</select></td>' +
      '<td><select id="r' + i + '_field">' + opts(FIELD_OPT) + '</select></td>' +
      '<td class="n" id="r' + i + '_tags"></td><td id="r' + i + '_mode"></td><td id="r' + i + '_gains"></td>' +
      STATS.map(s => '<td class="n" id="r' + i + '_' + s[0] + '"></td>').join('') + '<td id="r' + i + '_lastFail"></td></tr>';
  });
  $('readers').innerHTML = h;
  d.readers.forEach((r, i) => {
    $('r' + i + '_enabled').onchange = e => setv(i, 'enabled', e.target.checked ? 1 : 0);
    $('r' + i + '_gain').onchange = e => setv(i, 'gain', e.target.value);
    $('r' + i + '_tx').onchange = e => setv(i, 'tx', e.target.value);
    $('r' + i + '_field').onchange = e => setv(i, 'field', e.target.value);
  });
  controlsBuilt = true;
}

function updateControls(d) {
  if (!controlsBuilt) buildControls(d);
  paused = d.cfg.paused;
  $('g_paused').textContent = paused ? 'Resume scanning' : 'Pause scanning';
  put($('g_fallback'), d.cfg.fallback);
  ['timeout', 'sweep', 'settle', 'off'].forEach(k => put($('g_' + k), d.cfg[k]));
  d.readers.forEach((r, i) => {
    $('row' + i).className = !r.enabled ? 'off' : (d.scanning === i && !paused ? 'busy' : '');
    put($('r' + i + '_enabled'), r.enabled);
    put($('r' + i + '_gain'), r.gain);
    put($('r' + i + '_tx'), r.tx);
    put($('r' + i + '_field'), r.field);
    $('r' + i + '_tags').textContent = r.tags;
    $('r' + i + '_mode').textContent = r.sweeping ? 'sweeping' : 'single gain';
    $('r' + i + '_gains').textContent =
      r.perGain.map((n, g) => n < 0 ? '' : d.gains[g] + 'dB: ' + n).filter(x => x).join(', ');
    STATS.forEach(s => $('r' + i + '_' + s[0]).textContent = r.stats[s[0]]);
    $('r' + i + '_lastFail').textContent = r.stats.lastFail;
  });
}

function render(d) {
  updateControls(d);

  $('tags').innerHTML = '<tr><th>Tag</th><th>Book</th>' + d.readers.map((r, i) => '<th>R' + i + '</th>').join('') + '</tr>' +
    d.tags.map(t => '<tr><td>' + esc(t.uid) + '</td><td>' +
      (t.book === null ? 'unregistered' : esc(bookName(t.book))) + '</td>' +
      t.strength.map((v, r) => '<td>' + (v > 0 ? Math.round(v * 100) + '%' : '-') + ' (' + t.reads[r] + ')</td>').join('') + '</tr>').join('');

  $('events').textContent = d.events.map(e => (e.ms / 1000).toFixed(1).padStart(8) + 's  ' + e.text).join('\n');
  $('meta').textContent = d.known + ' tags memorised, scan cycle ' + d.cycleMs + ' ms, uptime ' +
    Math.round(d.uptime / 1000) + ' s';
}
</script>
)rawliteral";

static const char PAGE_END[] PROGMEM = R"rawliteral(
<script>
document.querySelectorAll('#nav a').forEach(a => a.classList.toggle('on', a.pathname === location.pathname));
tick();
setInterval(tick, 1000);
</script>
</body>
</html>
)rawliteral";

static void sendPage(const char *body, const char *js)
{
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html", "");
  server.sendContent_P(PAGE_TOP);
  server.sendContent_P(body);
  server.sendContent_P(COMMON_JS);
  server.sendContent_P(js);
  server.sendContent_P(PAGE_END);
  server.sendContent("");
}

static void handleRoot() { sendPage(SHELF_BODY, SHELF_JS); }
static void handleDiagnostics() { sendPage(DIAG_BODY, DIAG_JS); }

static String quoted(const String &s)
{
  String out = "\"";
  for (char c : s)
  {
    if (c == '"' || c == '\\')
      out += '\\';
    out += c;
  }
  return out + "\"";
}

static String boolStr(bool b) { return b ? "true" : "false"; }

static void handleApi()
{
  const ShelfConfig &g = shelfConfig();
  String json;
  json.reserve(9000);
  json = "{\"uptime\":" + String(millis()) + ",\"cycleMs\":" + String(shelfCycleMs()) +
         ",\"scanning\":" + String(shelfScanningReader()) + ",\"known\":" + String(shelfKnownCount()) +
         ",\"write\":" + quoted(shelfWriteMessage());

  json += ",\"cfg\":{\"paused\":" + boolStr(g.paused) + ",\"timeout\":" + String(g.presentTimeoutMs) +
          ",\"sweep\":" + String(g.sweepAbove) + ",\"fallback\":" + boolStr(g.knownFallback) +
          ",\"settle\":" + String(g.settleMs) + ",\"off\":" + String(g.offMs) + "}";

  json += ",\"gains\":[";
  for (int i = 0; i < GAIN_STEPS; i++)
    json += (i ? "," : "") + String(GAIN_DB[i]);

  json += "],\"books\":[";
  bool first = true;
  for (const BookInfo &b : BOOKS)
  {
    json += String(first ? "" : ",") + "{\"id\":" + String(b.id) + ",\"name\":" + quoted(b.name) +
            ",\"color\":" + quoted(b.color) + ",\"tags\":" + String(b.tags) + "}";
    first = false;
  }

  json += "],\"slots\":[";
  for (int s = 0; s < NUM_SLOTS; s++)
  {
    int32_t book = locateBookInSlot(s);
    json += String(s ? "," : "") + "{\"book\":" + (book < 0 ? String("null") : String(book)) +
            ",\"unsure\":" + boolStr(locateUnsure(s)) +
            ",\"signal\":" + String(lroundf(locateSignal(s) * 100)) + "}";
  }

  json += "],\"unplaced\":[";
  for (int i = 0; i < locateUnplacedCount(); i++)
    json += (i ? "," : "") + String(locateUnplaced(i));

  json += "],\"readers\":[";
  for (int r = 0; r < NUM_READERS; r++)
  {
    const ReaderStatus &s = shelfReader(r);
    const ReaderConfig &c = shelfReaderConfig(r);
    const ReaderStats &st = shelfStats(r);
    json += String(r ? "," : "") + "{\"enabled\":" + boolStr(c.enabled) + ",\"gain\":" + String(c.gain) +
            ",\"tx\":" + String(c.tx) + ",\"field\":" + String(c.continuous ? 1 : 0) +
            ",\"tags\":" + String(s.tagCount) + ",\"sweeping\":" + boolStr(s.sweeping) + ",\"perGain\":[";
    for (int g = 0; g < GAIN_STEPS; g++)
      json += (g ? "," : "") + String(s.perGain[g]);
    json += "],\"stats\":{\"passes\":" + String(st.passes) + ",\"answered\":" + String(st.answered) +
            ",\"collisions\":" + String(st.collisions) + ",\"selectFails\":" + String(st.selectFails) +
            ",\"errors\":" + String(st.otherErrors) + ",\"reads\":" + String(st.tagReads) +
            ",\"fallback\":" + String(st.fallbackReads) + ",\"scanMs\":" + String(st.scanMs) +
            ",\"lastFail\":" + quoted(st.lastFail) + "}}";
  }

  json += "],\"tags\":[";
  first = true;
  for (int i = 0; i < MAX_TAGS; i++)
  {
    if (!shelfTagPresent(i))
      continue;
    const Tag &t = shelfTag(i);
    json += String(first ? "" : ",") + "{\"uid\":" + quoted(t.uid) +
            ",\"book\":" + (t.hasRecord ? String(t.book.id) : String("null")) +
            ",\"side\":" + (t.hasRecord ? quoted(String(t.book.side)) : String("null")) + ",\"strength\":[";
    for (int r = 0; r < NUM_READERS; r++)
      json += (r ? "," : "") + String(t.strength[r], 2);
    json += "],\"reads\":[";
    for (int r = 0; r < NUM_READERS; r++)
      json += (r ? "," : "") + String(t.reads[r]);
    json += "]}";
    first = false;
  }

  json += "],\"events\":[";
  for (int i = 0; i < min(shelfEventCount(), 60); i++)
  {
    unsigned long ms;
    String text;
    shelfEvent(i, ms, text);
    json += String(i ? "," : "") + "{\"ms\":" + String(ms) + ",\"text\":" + quoted(text) + "}";
  }
  json += "]}";

  server.sendHeader("Access-Control-Allow-Origin", "*"); // lets a separate frontend call this later
  server.send(200, "application/json", json);
}

// /api/set?k=paused&v=1            global setting
// /api/set?r=2&k=gain&v=3          setting of reader 2
static void handleSet()
{
  if (!server.hasArg("k") || !server.hasArg("v"))
  {
    server.send(400, "text/plain", "need k and v");
    return;
  }
  int v = server.arg("v").toInt();
  String k = server.arg("k");
  bool ok;
  if (server.hasArg("r"))
    ok = shelfSetReader(server.arg("r").toInt(), k, v);
  else
    ok = shelfSetGlobal(k, v);
  server.send(ok ? 200 : 400, "text/plain", ok ? "ok" : "unknown setting");
}

// /api/write?r=3&id=7&side=B
static void handleWrite()
{
  String side = server.arg("side");
  bool ok = server.hasArg("r") && server.hasArg("id") && side.length() == 1 &&
            shelfQueueWrite(server.arg("r").toInt(), (uint32_t)server.arg("id").toInt(), side[0]);
  server.send(ok ? 200 : 400, "text/plain", ok ? "queued" : "bad request, or a write is already queued");
}

void webBegin()
{
  server.on("/", handleRoot);
  server.on("/diagnostics", handleDiagnostics);
  server.on("/api/shelf", handleApi);
  server.on("/api/set", handleSet);
  server.on("/api/write", handleWrite);
  server.on("/api/forget", []() { shelfForgetKnown(); server.send(200, "text/plain", "ok"); });
  server.on("/api/reset", []() { shelfResetStats(); server.send(200, "text/plain", "ok"); });
  server.on("/api/defaults", []() { shelfDefaults(); server.send(200, "text/plain", "ok"); });
  server.begin();
  Serial.println("Web server started");
}

void webHandle()
{
  server.handleClient();
}
