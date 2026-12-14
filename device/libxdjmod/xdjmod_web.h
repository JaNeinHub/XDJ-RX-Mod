/*
 * xdjmod_web.h: Play History Logger + Embedded LAN Web Console (:8080) for XDJRX-MOD 1.0
 *
 * Included by device/libxdjmod/xdjmod.c after xdjmod_ext.h.
 * Runs exclusively on Core 0 at lowest priority (nice 19). Zero impact on audio or GUI threads.
 */
#ifndef XDJMOD_WEB_H
#define XDJMOD_WEB_H

#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>

#define WEB_PORT         8080
#define HIST_MAX         500
#define HIST_CONSOLE_FN  "/root/rbp/xdjmod-history.txt"

struct hist_entry {
	uint32_t seq;
	uint32_t uptime_s;
	uint8_t deck;		/* 1 or 2 */
	uint16_t bpm100;
	char name[128];
	char path[256];		/* device path at record time; M3U8 export strips the /media/usbN/<part>/ prefix */
};

struct deck_live_info {
	char name[128];
	char path[256];
	uint32_t track_key;
	uint32_t pos_ms;
	uint16_t bpm100;
	uint8_t ncue;
	uint8_t playing;
	uint8_t on_air;
	uint8_t logged;
	uint32_t play_ms;
	uint32_t onair_ms;
	uint32_t last_pos_ms;
};

static pthread_mutex_t hist_lock = PTHREAD_MUTEX_INITIALIZER;
static struct hist_entry hist_ring[HIST_MAX];
static uint32_t hist_count;		/* total stored <= HIST_MAX */
static uint32_t hist_head;		/* next write slot */
static uint32_t hist_seq;		/* monotonic sequence */
static struct deck_live_info deck_live[2];
static volatile int hist_flush_req;

static pthread_t web_tid;
static volatile int web_running;
static volatile int web_stop_req;

/* Extract clean track display name from PPTH path (strip directories and file extension). */
static void hist_clean_name(const char *path, char *out, size_t cap)
{
	const char *base, *dot;
	size_t n;
	if (!cap) return;
	out[0] = '\0';
	if (!path || !path[0]) return;
	base = strrchr(path, '/');
	base = base ? base + 1 : path;
	dot = strrchr(base, '.');
	n = (dot && dot > base && strlen(dot) <= 5) ? (size_t)(dot - base) : strlen(base);
	if (n >= cap) n = cap - 1;
	memcpy(out, base, n);
	out[n] = '\0';
}

static unsigned hist_effective_limit(void)
{
	int idx = __atomic_load_n(&ext_set.hist_limit, __ATOMIC_ACQUIRE);
	if (idx < 0 || idx >= HIST_LIMIT_MODES) idx = HIST_LIMIT_DEFAULT;
	return hist_limit_vals[idx];
}

/* Format the last N entries as plain text (newest last, chronological order). Caller holds hist_lock. */
static size_t hist_format_txt_locked(char *out, size_t cap, unsigned limit)
{
	size_t o = 0;
	unsigned take = hist_count < limit ? hist_count : limit;
	unsigned start = (hist_head + HIST_MAX - take) % HIST_MAX;
	unsigned i;
	o += (size_t)snprintf(out + o, cap - o, "# XDJRX-MOD 1.0 Play History (last %u tracks)\n", limit);
	for (i = 0; i < take && o + 180 < cap; i++) {
		const struct hist_entry *e = &hist_ring[(start + i) % HIST_MAX];
		unsigned mm = e->uptime_s / 60u, ss = e->uptime_s % 60u;
		if (e->bpm100 > 0)
			o += (size_t)snprintf(out + o, cap - o, "%03u | %02u:%02u | DECK %u | %u.%02u BPM | %s\n",
					      i + 1, mm, ss, (unsigned)e->deck,
					      (unsigned)(e->bpm100 / 100u), (unsigned)(e->bpm100 % 100u), e->name);
		else
			o += (size_t)snprintf(out + o, cap - o, "%03u | %02u:%02u | DECK %u | --- BPM | %s\n",
					      i + 1, mm, ss, (unsigned)e->deck, e->name);
	}
	return o;
}

/* /media/usb1/sda1/Contents/Artist/Track.mp3 -> Contents/Artist/Track.mp3 (for an .m3u8 at the stick root).
 * Anything else is copied as it is, so the export still works when the mount layout changes. */
static void hist_rel_path(const char *full, char *out, size_t cap)
{
	const char *p, *slash;
	size_t n;
	if (!cap) return;
	out[0] = '\0';
	if (!full || !full[0]) return;
	if (strncmp(full, "/media/usb", 10) == 0) {
		p = strchr(full + 10, '/');	/* end of "usbN" */
		if (p) {
			slash = strchr(p + 1, '/');	/* end of the partition name */
			if (slash) p = slash + 1;
			else p = p + 1;
		} else {
			p = full;
		}
	} else {
		p = full;
	}
	n = strlen(p);
	if (n >= cap) n = cap - 1;
	memcpy(out, p, n);
	out[n] = '\0';
}

/* M3U8 for the played tracks. Paths are relative to the USB stick root, so the file works when saved
 * next to the stick's PIONEER folder (the Web Console cannot know the host's drive letter). Entries
 * recorded before this build (or loaded from the console history file) have no path and are skipped. */
static size_t hist_format_m3u8_locked(char *out, size_t cap, unsigned limit)
{
	size_t o = 0;
	unsigned take = hist_count < limit ? hist_count : limit;
	unsigned start = (hist_head + HIST_MAX - take) % HIST_MAX;
	unsigned i, wrote = 0;
	o += (size_t)snprintf(out + o, cap - o, "#EXTM3U\n# XDJRX-MOD play history (paths relative to the USB root)\n");
	for (i = 0; i < take && o + 300 < cap; i++) {
		const struct hist_entry *e = &hist_ring[(start + i) % HIST_MAX];
		char rel[256];
		if (!e->path[0]) continue;
		hist_rel_path(e->path, rel, sizeof rel);
		if (!rel[0]) continue;
		o += (size_t)snprintf(out + o, cap - o, "#EXTINF:-1,DECK %u - %s\n%s\n",
				      (unsigned)e->deck, e->name, rel);
		wrote++;
	}
	if (!wrote) o += (size_t)snprintf(out + o, cap - o, "# no playable paths in this session\n");
	return o;
}

static size_t hist_format_csv_locked(char *out, size_t cap, unsigned limit)
{
	size_t o = 0;
	unsigned take = hist_count < limit ? hist_count : limit;
	unsigned start = (hist_head + HIST_MAX - take) % HIST_MAX;
	unsigned i;
	o += (size_t)snprintf(out + o, cap - o, "No,UptimeMin,Deck,BPM,Track\n");
	for (i = 0; i < take && o + 200 < cap; i++) {
		const struct hist_entry *e = &hist_ring[(start + i) % HIST_MAX];
		char esc[144];
		size_t j, k = 0;
		for (j = 0; e->name[j] && k + 2 < sizeof esc; j++) {
			if (e->name[j] == '"') esc[k++] = '"';
			esc[k++] = e->name[j];
		}
		esc[k] = '\0';
		o += (size_t)snprintf(out + o, cap - o, "%u,%u:%02u,%u,%u.%02u,\"%s\"\n",
				      i + 1, e->uptime_s / 60u, e->uptime_s % 60u, (unsigned)e->deck,
				      (unsigned)(e->bpm100 / 100u), (unsigned)(e->bpm100 % 100u), esc);
	}
	return o;
}

/* Atomic write helper for history TXT */
static int hist_write_file(const char *path, const char *buf, size_t len)
{
	char tmp[192];
	int fd;
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	fd = real_open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) return -1;
	if (len > 0 && real_write(fd, buf, len) != (ssize_t)len) {
		real_close(fd);
		unlink(tmp);
		return -1;
	}
	fsync(fd);
	real_close(fd);
	if (rename(tmp, path) != 0) {
		unlink(tmp);
		return -1;
	}
	return 0;
}

/* Find first writable mounted USB stick under /media/usb1 or /media/usb2 (skips RO NTFS safely). */
static int hist_find_writable_usb(char out[128])
{
	int slot;
	for (slot = 1; slot <= 2; slot++) {
		char base[32];
		DIR *d;
		struct dirent *de;
		snprintf(base, sizeof base, "/media/usb%d", slot);
		d = real_opendir ? real_opendir(base) : opendir(base);
		if (!d) continue;
		while ((de = readdir(d)) != NULL) {
			char cand[96], probe[128];
			if (de->d_name[0] == '.') continue;
			snprintf(cand, sizeof cand, "%s/%s", base, de->d_name);
			if (!exf_is_mounted(cand)) continue;
			snprintf(probe, sizeof probe, "%s/.xdjmod_wtest", cand);
			int fd = real_open(probe, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			if (fd >= 0) {
				real_close(fd);
				unlink(probe);
				snprintf(out, 128, "%s/xdjmod-playlist.txt", cand);
				closedir(d);
				return 1;
			}
		}
		closedir(d);
	}
	return 0;
}

static void hist_flush_now(void)
{
	int mode = __atomic_load_n(&ext_set.save_playlist, __ATOMIC_ACQUIRE);
	unsigned limit = hist_effective_limit();
	char *buf;
	size_t n;
	if (mode == SAVE_PL_OFF) return;
	buf = (char *)malloc(80 * 1024);
	if (!buf) return;
	pthread_mutex_lock(&hist_lock);
	n = hist_format_txt_locked(buf, 80 * 1024, limit);
	pthread_mutex_unlock(&hist_lock);
	if (mode == SAVE_PL_CONSOLE) {
		hist_write_file(HIST_CONSOLE_FN, buf, n);
	} else if (mode == SAVE_PL_PENDRIVE) {
		char usb_path[128];
		if (hist_find_writable_usb(usb_path))
			hist_write_file(usb_path, buf, n);
	}
	free(buf);
}

static void hist_load_console(void)
{
	int fd = real_open(HIST_CONSOLE_FN, O_RDONLY);
	char *buf, *p;
	ssize_t n;
	if (fd < 0) return;
	buf = (char *)malloc(80 * 1024);
	if (!buf) { real_close(fd); return; }
	n = real_read(fd, buf, 80 * 1024 - 1);
	real_close(fd);
	if (n <= 0) { free(buf); return; }
	buf[n] = '\0';
	pthread_mutex_lock(&hist_lock);
	p = buf;
	while (*p) {
		char *eol = strchr(p, '\n');
		if (eol) *eol = '\0';
		if (p[0] >= '0' && p[0] <= '9') {
			unsigned num = 0, mm = 0, ss = 0, dk = 1, bi = 0, bf = 0;
			const char *bar = strrchr(p, '|');
			if (bar && bar[1] == ' ') {
				struct hist_entry *e = &hist_ring[hist_head];
				memset(e, 0, sizeof *e);
				sscanf(p, "%u | %u:%u | DECK %u | %u.%u", &num, &mm, &ss, &dk, &bi, &bf);
				e->seq = ++hist_seq;
				e->uptime_s = mm * 60u + ss;
				e->deck = (uint8_t)(dk == 2 ? 2 : 1);
				e->bpm100 = (uint16_t)(bi * 100u + bf);
				snprintf(e->name, sizeof e->name, "%s", bar + 2);
				hist_head = (hist_head + 1) % HIST_MAX;
				if (hist_count < HIST_MAX) hist_count++;
			}
		}
		if (!eol) break;
		p = eol + 1;
	}
	pthread_mutex_unlock(&hist_lock);
	free(buf);
}

static void hist_record(int deck, const char *name, uint16_t bpm100, const char *path)
{
	if (!name || !name[0]) return;
	pthread_mutex_lock(&hist_lock);
	if (hist_count > 0) {
		const struct hist_entry *prev = &hist_ring[(hist_head + HIST_MAX - 1) % HIST_MAX];
		if (prev->deck == (uint8_t)deck && strcmp(prev->name, name) == 0) {
			pthread_mutex_unlock(&hist_lock);
			return;
		}
	}
	{
		struct hist_entry *e = &hist_ring[hist_head];
		e->seq = ++hist_seq;
		e->uptime_s = (uint32_t)((now_us() - t0_us) / 1000000ull);
		e->deck = (uint8_t)deck;
		e->bpm100 = bpm100;
		snprintf(e->name, sizeof e->name, "%s", name);
		snprintf(e->path, sizeof e->path, "%s", path ? path : "");
		hist_head = (hist_head + 1) % HIST_MAX;
		if (hist_count < HIST_MAX) hist_count++;
	}
	pthread_mutex_unlock(&hist_lock);
	hist_flush_req = 1;
}

/* Called ~once per second from ui_thread (Core 0) to track Deck 1 & 2 state and record played tracks. */
static void hist_tick(uint64_t t_us)
{
	static uint64_t last_tick;
	uint32_t dt_ms;
	int d;
	struct oa_channel ch[2];
	int oa_ok;
	if (!last_tick) { last_tick = t_us; return; }
	if (t_us - last_tick < 1000000ull) return;
	dt_ms = (uint32_t)((t_us - last_tick) / 1000ull);
	if (dt_ms > 5000u) dt_ms = 1000u;
	last_tick = t_us;

	oa_ok = oa_read(0, &ch[0]) && oa_read(1, &ch[1]);

	for (d = 0; d < 2; d++) {
		struct wave_track *wt;
		uint32_t pos = 0;
		char name[128] = "";
		char path[256] = "";
		uint32_t key = 0;
		uint16_t bpm100 = 0;
		uint8_t ncue = 0;

		__atomic_add_fetch(&wave_env.inflight, 1, __ATOMIC_SEQ_CST);
		wt = __atomic_load_n(&wave_env.pub[d], __ATOMIC_SEQ_CST);
		if (wt) {
			key = wt->key;
			bpm100 = wt->bpm100;
			ncue = wt->ncue;
			hist_clean_name(wt->path, name, sizeof name);
			snprintf(path, sizeof path, "%s", wt->path[0] ? wt->path : "");
		}
		__atomic_sub_fetch(&wave_env.inflight, 1, __ATOMIC_RELEASE);

		pos = rd32(POS_DECKS + (uint32_t)d * POS_DECK_STEP + POS_MS);

		pthread_mutex_lock(&hist_lock);
		if (key != deck_live[d].track_key) {
			memset(&deck_live[d], 0, sizeof deck_live[d]);
			deck_live[d].track_key = key;
			snprintf(deck_live[d].name, sizeof deck_live[d].name, "%s", name);
			snprintf(deck_live[d].path, sizeof deck_live[d].path, "%s", path);
			deck_live[d].bpm100 = bpm100;
			deck_live[d].ncue = ncue;
			deck_live[d].last_pos_ms = pos;
		} else {
			if (!deck_live[d].name[0] && name[0]) snprintf(deck_live[d].name, sizeof deck_live[d].name, "%s", name);
			if (!deck_live[d].path[0] && path[0]) snprintf(deck_live[d].path, sizeof deck_live[d].path, "%s", path);
			if (bpm100) deck_live[d].bpm100 = bpm100;
			deck_live[d].ncue = ncue;
		}
		deck_live[d].playing = (key != 0 && pos != deck_live[d].last_pos_ms && pos > 0) ? 1 : 0;
		deck_live[d].on_air = (oa_ok && oa_on_air(&ch[d])) ? 1 : 0;
		deck_live[d].pos_ms = pos;
		deck_live[d].last_pos_ms = pos;
		if (deck_live[d].playing) {
			deck_live[d].play_ms += dt_ms;
			if (deck_live[d].on_air) deck_live[d].onair_ms += dt_ms;
		}
		{
			int should_log = (!deck_live[d].logged && deck_live[d].name[0] &&
					  (deck_live[d].play_ms >= 20000u || deck_live[d].onair_ms >= 10000u));
			char lname[128], lpath[256];
			uint16_t lbpm = deck_live[d].bpm100;
			if (should_log) {
				deck_live[d].logged = 1;
				snprintf(lname, sizeof lname, "%s", deck_live[d].name);
				snprintf(lpath, sizeof lpath, "%s", deck_live[d].path);
			}
			pthread_mutex_unlock(&hist_lock);
			if (should_log) hist_record(d + 1, lname, lbpm, lpath);
		}
	}

	if (hist_flush_req) {
		hist_flush_req = 0;
		hist_flush_now();
	}
}

/* ---------- Embedded HTTP/1.1 Web Console (:8080) ---------- */

static void json_esc(const char *s, char *out, size_t cap)
{
	size_t o = 0;
	for (; s && *s && o + 2 < cap; s++) {
		unsigned char c = (unsigned char)*s;
		if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
		else if (c < 0x20) out[o++] = ' ';
		else out[o++] = (char)c;
	}
	out[o] = '\0';
}

static unsigned web_free_ram_kb(void)
{
	char b[1024], *p;
	int fd = real_open("/proc/meminfo", O_RDONLY);
	ssize_t n;
	unsigned kb = 0;
	if (fd < 0) return 0;
	n = real_read(fd, b, sizeof b - 1);
	real_close(fd);
	if (n <= 0) return 0;
	b[n] = '\0';
	p = strstr(b, "MemFree:");
	if (p) sscanf(p + 8, "%u", &kb);
	p = strstr(b, "Cached:");
	if (p) { unsigned c = 0; sscanf(p + 7, "%u", &c); kb += c; }
	return kb;
}

static void web_send_all(int fd, const char *buf, size_t len)
{
	size_t off = 0;
	while (off < len) {
		ssize_t r = send(fd, buf + off, len - off, MSG_NOSIGNAL);
		if (r <= 0) break;
		off += (size_t)r;
	}
}

static void web_send_resp(int fd, const char *status, const char *ctype, const char *extra_hdr,
			  const char *body, size_t blen)
{
	char hdr[512];
	int hl = snprintf(hdr, sizeof hdr,
			  "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
			  "Cache-Control: no-store\r\nConnection: close\r\n%s\r\n",
			  status, ctype, blen, extra_hdr ? extra_hdr : "");
	web_send_all(fd, hdr, (size_t)hl);
	if (body && blen) web_send_all(fd, body, blen);
}

static const char WEB_HTML[] =
"<!doctype html><html lang='en'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>XDJRX-MOD 1.0 — Web Console</title><style>"
"body{margin:0;background:#0c0e13;color:#e8edf5;font:14px/1.5 system-ui,sans-serif;padding:16px}"
".w{max-width:960px;margin:0 auto}.hd{display:flex;justify-content:space-between;align-items:center;border-bottom:1px solid #242a36;padding-bottom:12px;margin-bottom:16px}"
"h1{margin:0;font-size:20px;letter-spacing:.5px}.sub{color:#8b95a7;font-size:12px}"
".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:12px;margin-bottom:16px}"
".card{background:#151922;border:1px solid #242a36;border-radius:8px;padding:14px}"
".dk{font-size:11px;color:#8b95a7;text-transform:uppercase;letter-spacing:1px;display:flex;justify-content:space-between}"
".onair{background:#d92b3a;color:#fff;padding:1px 7px;border-radius:4px;font-weight:700}"
".trk{font-size:17px;font-weight:600;margin:8px 0 4px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}"
".meta{color:#9ca7ba;font-size:13px}.bar{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin:10px 0}"
"select,button,a.btn{background:#1f2633;color:#e8edf5;border:1px solid #323c4f;border-radius:6px;padding:6px 10px;font:inherit;cursor:pointer;text-decoration:none}"
"button:hover,a.btn:hover{background:#2a3447}.pri{background:#0d7a43;border-color:#139e58}.pri:hover{background:#119653}"
"table{width:100%;border-collapse:collapse;font-size:13px}th,td{padding:7px 8px;border-bottom:1px solid #202633;text-align:left}"
"th{color:#8b95a7;font-weight:600}.st{font-size:12px;color:#34d399;margin-left:6px}"
"</style></head><body><div class='w'>"
"<div class='hd'><div><h1>XDJRX-MOD 1.0</h1><div class='sub'>Pioneer DJ XDJ-RX LAN Booth Console</div></div>"
"<div class='sub' id='sys'>Loading...</div></div>"
"<div class='grid'><div class='card' id='d1'></div><div class='card' id='d2'></div></div>"
"<div class='card' style='margin-bottom:16px'><div class='dk'><span>PLAY HISTORY &amp; EXPORT</span><span id='hcnt'></span></div>"
"<div class='bar'>"
"<label>Limit: <select id='lim' onchange='setLim(this.value)'>"
"<option value='10'>10</option><option value='50'>50</option><option value='100'>100</option><option value='200'>200</option><option value='500'>500</option>"
"</select></label>"
"<label>Save TXT: <select id='sm' onchange='setMode(this.value)'>"
"<option value='0'>OFF</option><option value='1'>ON PENDRIVE</option><option value='2'>ON CONSOLE WEBGUI</option>"
"</select></label>"
"<a class='btn pri' href='/api/history.txt'>Download .TXT</a>"
"<a class='btn' href='/api/history.csv'>Download .CSV</a>"
"<a class='btn' href='/api/history.m3u8'>Download .M3U8</a>"
"<a class='btn' href='/api/nowplaying.txt' target='_blank'>OBS Now Playing</a>"
"<button onclick='clrHist()'>Clear</button><span class='st' id='msg'></span></div>"
"<div style='max-height:360px;overflow:auto'><table><thead><tr><th>#</th><th>Time</th><th>Deck</th><th>BPM</th><th>Track</th></tr></thead><tbody id='htb'></tbody></table></div></div>"
"<div class='card'><div class='dk'><span>SETTINGS BACKUP &amp; USB VIRTUAL LIBRARIES</span></div>"
"<div class='bar'><a class='btn' href='/api/settings'>Backup Settings (.txt)</a>"
"<input type='file' id='sf' style='display:none' onchange='upSet(this)'><button onclick=\"document.getElementById('sf').click()\">Restore Settings</button>"
"<span class='sub' id='usb'></span></div></div>"
"</div><script>"
"function fmt(ms){let s=Math.floor(ms/1000);return Math.floor(s/60)+':'+String(s%60).padStart(2,'0');}"
"function esc(s){return (s||'').replace(/[&<>]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]));}"
"function note(m){const e=document.getElementById('msg');e.textContent=m;setTimeout(()=>{if(e.textContent===m)e.textContent='';},2500);}"
"async function setLim(v){await fetch('/api/history-limit',{method:'POST',body:'limit='+v});note('Limit saved ('+v+')');poll();}"
"async function setMode(v){await fetch('/api/save-mode',{method:'POST',body:'mode='+v});note('Save mode synced with UTILITY');poll();}"
"async function clrHist(){await fetch('/api/history-clear',{method:'POST'});note('History cleared');poll();}"
"async function upSet(el){if(!el.files[0])return;const t=await el.files[0].text();const r=await fetch('/api/settings',{method:'POST',body:t});note(r.ok?'Settings restored':'Invalid file');poll();}"
"function dkHtml(n,d){return `<div class='dk'><span>DECK ${n}</span>${d.on_air?\"<span class='onair'>ON AIR</span>\":(d.playing?'<span>PLAYING</span>':'<span>CUE / IDLE</span>')}</div>`+"
"`<div class='trk'>${esc(d.name||'No track loaded')}</div>`+"
"`<div class='meta'>BPM: <b>${d.bpm||'--'}</b> &nbsp;|&nbsp; Time: <b>${fmt(d.pos_ms||0)}</b> &nbsp;|&nbsp; Hot Cues: <b>${d.cues||0}</b></div>`;}"
"async function poll(){try{const s=await(await fetch('/api/status')).json();"
"document.getElementById('sys').textContent=`Up ${Math.floor(s.uptime_s/60)}m | Free RAM ${Math.round(s.free_ram_kb/1024)} MB`;"
"document.getElementById('d1').innerHTML=dkHtml(1,s.decks[0]);document.getElementById('d2').innerHTML=dkHtml(2,s.decks[1]);"
"document.getElementById('lim').value=String(s.hist_limit);document.getElementById('sm').value=String(s.save_mode);"
"document.getElementById('usb').textContent=`USB1: ${s.usb1} | USB2: ${s.usb2}`;"
"const h=await(await fetch('/api/history')).json();document.getElementById('hcnt').textContent=`${h.length} / ${s.hist_limit}`;"
"document.getElementById('htb').innerHTML=h.slice().reverse().map((r,i)=>`<tr><td>${h.length-i}</td><td>${r.time}</td><td>D${r.deck}</td><td>${r.bpm}</td><td>${esc(r.name)}</td></tr>`).join('');"
"}catch(e){}}poll();setInterval(poll,2000);"
"</script></body></html>";

static void web_handle_client(int cfd)
{
	char req[2048];
	ssize_t n;
	struct timeval tv = { 2, 0 };
	char method[8] = "", path[128] = "";
	const char *body = "";

	setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
	n = recv(cfd, req, sizeof req - 1, 0);
	if (n <= 0) return;
	req[n] = '\0';
	if (sscanf(req, "%7s %127s", method, path) != 2) return;
	body = strstr(req, "\r\n\r\n");
	body = body ? body + 4 : "";

	if (strcmp(method, "GET") == 0 && (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)) {
		web_send_resp(cfd, "200 OK", "text/html; charset=utf-8", NULL, WEB_HTML, sizeof(WEB_HTML) - 1);
		return;
	}
	if (strcmp(method, "GET") == 0 && strcmp(path, "/api/status") == 0) {
		char json[2048], n0[160], n1[160], u1[64], u2[64];
		struct deck_live_info dl[2];
		pthread_mutex_lock(&hist_lock);
		dl[0] = deck_live[0];
		dl[1] = deck_live[1];
		pthread_mutex_unlock(&hist_lock);
		json_esc(dl[0].name, n0, sizeof n0);
		json_esc(dl[1].name, n1, sizeof n1);
		vlib_status_str(0, u1, sizeof u1);
		vlib_status_str(1, u2, sizeof u2);
		int l = snprintf(json, sizeof json,
			"{\"uptime_s\":%u,\"free_ram_kb\":%u,\"hist_limit\":%u,\"save_mode\":%d,"
			"\"usb1\":\"%s\",\"usb2\":\"%s\",\"decks\":["
			"{\"name\":\"%s\",\"bpm\":\"%u.%02u\",\"pos_ms\":%u,\"cues\":%u,\"playing\":%u,\"on_air\":%u},"
			"{\"name\":\"%s\",\"bpm\":\"%u.%02u\",\"pos_ms\":%u,\"cues\":%u,\"playing\":%u,\"on_air\":%u}]}",
			(unsigned)((now_us() - t0_us) / 1000000ull), web_free_ram_kb(),
			hist_effective_limit(), __atomic_load_n(&ext_set.save_playlist, __ATOMIC_ACQUIRE),
			u1, u2,
			n0, dl[0].bpm100 / 100u, dl[0].bpm100 % 100u, dl[0].pos_ms, dl[0].ncue, dl[0].playing, dl[0].on_air,
			n1, dl[1].bpm100 / 100u, dl[1].bpm100 % 100u, dl[1].pos_ms, dl[1].ncue, dl[1].playing, dl[1].on_air);
		web_send_resp(cfd, "200 OK", "application/json", NULL, json, (size_t)l);
		return;
	}
	if (strcmp(method, "GET") == 0 && strcmp(path, "/api/nowplaying.txt") == 0) {
		char txt[256] = "";
		struct deck_live_info dl[2];
		int pick = -1;
		pthread_mutex_lock(&hist_lock);
		dl[0] = deck_live[0];
		dl[1] = deck_live[1];
		pthread_mutex_unlock(&hist_lock);
		if (dl[0].on_air && dl[0].playing && dl[0].name[0]) pick = 0;
		else if (dl[1].on_air && dl[1].playing && dl[1].name[0]) pick = 1;
		else if (dl[0].playing && dl[0].name[0]) pick = 0;
		else if (dl[1].playing && dl[1].name[0]) pick = 1;
		else if (dl[0].name[0]) pick = 0;
		else if (dl[1].name[0]) pick = 1;
		if (pick >= 0) {
			if (dl[pick].bpm100)
				snprintf(txt, sizeof txt, "%s (%u.%02u BPM)\n", dl[pick].name,
					 dl[pick].bpm100 / 100u, dl[pick].bpm100 % 100u);
			else
				snprintf(txt, sizeof txt, "%s\n", dl[pick].name);
		}
		web_send_resp(cfd, "200 OK", "text/plain; charset=utf-8", NULL, txt, strlen(txt));
		return;
	}
	if (strcmp(method, "GET") == 0 && strcmp(path, "/api/history") == 0) {
		unsigned limit = hist_effective_limit();
		char *buf = (char *)malloc(96 * 1024);
		if (!buf) return;
		size_t o = 0;
		buf[o++] = '[';
		pthread_mutex_lock(&hist_lock);
		unsigned take = hist_count < limit ? hist_count : limit;
		unsigned start = (hist_head + HIST_MAX - take) % HIST_MAX;
		for (unsigned i = 0; i < take && o + 240 < 96 * 1024; i++) {
			const struct hist_entry *e = &hist_ring[(start + i) % HIST_MAX];
			char en[160];
			json_esc(e->name, en, sizeof en);
			o += (size_t)snprintf(buf + o, 96 * 1024 - o,
					      "%s{\"time\":\"%02u:%02u\",\"deck\":%u,\"bpm\":\"%u.%02u\",\"name\":\"%s\"}",
					      i ? "," : "", e->uptime_s / 60u, e->uptime_s % 60u, (unsigned)e->deck,
					      (unsigned)(e->bpm100 / 100u), (unsigned)(e->bpm100 % 100u), en);
		}
		pthread_mutex_unlock(&hist_lock);
		buf[o++] = ']';
		web_send_resp(cfd, "200 OK", "application/json", NULL, buf, o);
		free(buf);
		return;
	}
	if (strcmp(method, "GET") == 0 && strcmp(path, "/api/history.txt") == 0) {
		unsigned limit = hist_effective_limit();
		char *buf = (char *)malloc(80 * 1024);
		if (!buf) return;
		pthread_mutex_lock(&hist_lock);
		size_t len = hist_format_txt_locked(buf, 80 * 1024, limit);
		pthread_mutex_unlock(&hist_lock);
		web_send_resp(cfd, "200 OK", "text/plain; charset=utf-8",
			      "Content-Disposition: attachment; filename=\"xdjrx-playlist.txt\"\r\n", buf, len);
		free(buf);
		return;
	}
	if (strcmp(method, "GET") == 0 && strcmp(path, "/api/history.csv") == 0) {
		unsigned limit = hist_effective_limit();
		char *buf = (char *)malloc(80 * 1024);
		if (!buf) return;
		pthread_mutex_lock(&hist_lock);
		size_t len = hist_format_csv_locked(buf, 80 * 1024, limit);
		pthread_mutex_unlock(&hist_lock);
		web_send_resp(cfd, "200 OK", "text/csv; charset=utf-8",
			      "Content-Disposition: attachment; filename=\"xdjrx-playlist.csv\"\r\n", buf, len);
		free(buf);
		return;
	}
	if (strcmp(method, "GET") == 0 && strcmp(path, "/api/history.m3u8") == 0) {
		unsigned limit = hist_effective_limit();
		char *buf = (char *)malloc(120 * 1024);
		if (!buf) return;
		pthread_mutex_lock(&hist_lock);
		size_t len = hist_format_m3u8_locked(buf, 120 * 1024, limit);
		pthread_mutex_unlock(&hist_lock);
		web_send_resp(cfd, "200 OK", "audio/x-mpegurl; charset=utf-8",
			      "Content-Disposition: attachment; filename=\"xdjrx-playlist.m3u8\"\r\n", buf, len);
		free(buf);
		return;
	}
	if (strcmp(method, "POST") == 0 && strcmp(path, "/api/history-limit") == 0) {
		int val = 0;
		const char *p = strstr(body, "limit=");
		if (p) val = atoi(p + 6);
		for (int k = 0; k < HIST_LIMIT_MODES; k++) {
			if ((int)hist_limit_vals[k] == val) {
				__atomic_store_n(&ext_set.hist_limit, k, __ATOMIC_RELEASE);
				mode_dirty = 1;
				hist_flush_req = 1;
				web_send_resp(cfd, "200 OK", "application/json", NULL, "{\"ok\":true}", 11);
				return;
			}
		}
		web_send_resp(cfd, "400 Bad Request", "text/plain", NULL, "invalid limit", 13);
		return;
	}
	if (strcmp(method, "POST") == 0 && strcmp(path, "/api/save-mode") == 0) {
		int m = -1;
		const char *p = strstr(body, "mode=");
		if (p) m = atoi(p + 5);
		if (m >= 0 && m <= 2) {
			__atomic_store_n(&ext_set.save_playlist, m, __ATOMIC_RELEASE);
			mode_dirty = 1;
			if (m != SAVE_PL_OFF) hist_flush_req = 1;
			web_send_resp(cfd, "200 OK", "application/json", NULL, "{\"ok\":true}", 11);
			return;
		}
		web_send_resp(cfd, "400 Bad Request", "text/plain", NULL, "invalid mode", 12);
		return;
	}
	if (strcmp(method, "POST") == 0 && strcmp(path, "/api/history-clear") == 0) {
		pthread_mutex_lock(&hist_lock);
		hist_count = 0;
		hist_head = 0;
		pthread_mutex_unlock(&hist_lock);
		unlink(HIST_CONSOLE_FN);
		web_send_resp(cfd, "200 OK", "application/json", NULL, "{\"ok\":true}", 11);
		return;
	}
	if (strcmp(method, "GET") == 0 && strcmp(path, "/api/settings") == 0) {
		char txt[MODE_TXT];
		int fd = real_open(mode_path, O_RDONLY);
		ssize_t rn = 0;
		if (fd >= 0) { rn = real_read(fd, txt, sizeof txt); real_close(fd); }
		if (rn < 0) rn = 0;
		web_send_resp(cfd, "200 OK", "text/plain; charset=utf-8",
			      "Content-Disposition: attachment; filename=\"xdjmod-settings.txt\"\r\n", txt, (size_t)rn);
		return;
	}
	if (strcmp(method, "POST") == 0 && strcmp(path, "/api/settings") == 0) {
		size_t bl = strlen(body);
		if (bl > 0 && bl < MODE_TXT && strstr(body, "mode=")) {
			if (hist_write_file(mode_path, body, bl) == 0) {
				mode_load();
				wave_set(wave_mode);
				folders_apply(ext_set.folder_contents);
				web_send_resp(cfd, "200 OK", "application/json", NULL, "{\"ok\":true}", 11);
				return;
			}
		}
		web_send_resp(cfd, "400 Bad Request", "text/plain", NULL, "invalid settings", 16);
		return;
	}
	web_send_resp(cfd, "404 Not Found", "text/plain", NULL, "Not Found", 9);
}

static void *web_console_thread(void *unused)
{
	cpu_set_t cpus;
	int srv, one = 1;
	struct sockaddr_in sa;
	(void)unused;
	prctl(PR_SET_NAME, "xdjmod_web", 0, 0, 0);
	setpriority(PRIO_PROCESS, (id_t)gettid_(), 19);
	CPU_ZERO(&cpus);
	CPU_SET(0, &cpus);
	sched_setaffinity(0, sizeof cpus, &cpus);

	srv = socket(AF_INET, SOCK_STREAM, 0);
	if (srv < 0) { web_running = 0; return NULL; }
	setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	memset(&sa, 0, sizeof sa);
	sa.sin_family = AF_INET;
	sa.sin_addr.s_addr = htonl(INADDR_ANY);
	sa.sin_port = htons(WEB_PORT);
	if (bind(srv, (struct sockaddr *)&sa, sizeof sa) != 0 || listen(srv, 8) != 0) {
		real_close(srv);
		web_running = 0;
		return NULL;
	}
	note("web: console listening on port %d", WEB_PORT);
	while (!__atomic_load_n(&web_stop_req, __ATOMIC_ACQUIRE)) {
		struct pollfd pfd = { srv, POLLIN, 0 };
		int pr = poll(&pfd, 1, 300);
		if (pr > 0 && (pfd.revents & POLLIN)) {
			int cfd = accept(srv, NULL, NULL);
			if (cfd >= 0) {
				web_handle_client(cfd);
				real_close(cfd);
			}
		}
	}
	real_close(srv);
	note("web: console stopped");
	web_running = 0;
	return NULL;
}

static void web_console_tick(void)
{
	int want = __atomic_load_n(&ext_set.web_console, __ATOMIC_ACQUIRE);
	if (want && !web_running) {
		web_stop_req = 0;
		web_running = 1;
		if (pthread_create(&web_tid, NULL, web_console_thread, NULL) == 0)
			pthread_detach(web_tid);
		else
			web_running = 0;
	} else if (!want && web_running) {
		__atomic_store_n(&web_stop_req, 1, __ATOMIC_RELEASE);
	}
}

#endif
