/*
 * xdjmod_ext.h: extended XDJRX-MOD features adapted from Djpd66/xdj-rx-tools (GPL-2.0-or-later):
 *   1. FLAC + Hi-Res WAV playback (PCM 16/24/32, IEEE float 32/64, 8-192 kHz, Vorbis comments)
 *   2. Camelot key display (KEY DISPLAY: CLASSIC / CAMELOT)
 *   3. Hot Cues A-H in rekordbox colours (detail + overview) & Hot Cues E-H via SHIFT + Pads A-D
 *   4. Show "Contents" folder in [FOLDER] browser (FOLDER CONTENTS: HIDDEN / SHOW)
 *   5. 60 FPS UI timer scaling (real elapsed ms for 0x1655b0 when fps > 20)
 *   6. Safe userspace exFAT USB auto-mounter (EXFAT USB: OFF / ON, zero rootfs edits)
 *
 * Included by device/libxdjmod/xdjmod.c after wave_install(). Every patch verifies the exact
 * expected XDJ-RX 2.21 words before modifying memory; any mismatch disables that feature cleanly.
 */
#ifndef XDJMOD_EXT_H
#define XDJMOD_EXT_H

#include <sys/mount.h>
#include <sys/stat.h>

#ifndef MNT_DETACH
#define MNT_DETACH 2
#endif
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define EXFAT_BIN   "/root/pioneer/mount.exfat-fuse"
#define NTFS_BIN    "/root/pioneer/ntfs-3g"
#define LIBCONV_BIN "/root/pioneer/xdjlibconv"
#define ARM_LDR_PC_PC_M4 0xe51ff004u
#define ARM_NOP 0xe1a00000u

/* From flac_codec.c (compiled as Thumb-2 -Oz) */
void *xdj_flac_open(void *stream, uint32_t *rate, int *channels, int *bits, uint64_t *frames);
int xdj_flac_read(void *h, uint64_t frame, float *out, int n);
void xdj_flac_close(void *h);

/* ext_set is declared in xdjmod.c */
static int fps_timers_ok, folders_ok, wav_ok, flac_ok, keys_ok, hc_ok, hc_eh_ok, exfat_ok, ntfs_ok, libconv_ok;

/* ---------- ARMv7 checked patch & detour engine (constructor only) ---------- */

#define DETOUR_STUB_WORDS 8
static uint32_t *detour_page;
static unsigned detour_used;

static uint32_t *detour_alloc(void)
{
	unsigned slots = 4096u / (DETOUR_STUB_WORDS * 4u);
	if (!detour_page || detour_used >= slots) {
		void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (p == MAP_FAILED) return NULL;
		detour_page = (uint32_t *)p;
		detour_used = 0;
	}
	return detour_page + DETOUR_STUB_WORDS * detour_used++;
}

static int is_ldr_pc_lit(uint32_t w)
{
	return (w & 0x0f7f0000u) == 0x051f0000u && ((w >> 12) & 15u) != 15u;
}

static uint32_t detour_reloc(uint32_t from, uint32_t w, uint32_t *stub, int slot)
{
	uint32_t imm, lit;
	if (!is_ldr_pc_lit(w)) return w;
	imm = w & 0xfffu;
	lit = (w & (1u << 23)) ? (from + 8u + imm) : (from + 8u - imm);
	stub[4 + slot] = rd32(lit);
	return (w & 0xf000f000u) | 0x059f0000u | 8u;
}

static int xdj_patch32(uint32_t addr, uint32_t expect, uint32_t val)
{
	uint32_t v = rd32(addr);
	if (v == val) return 1;
	if (v != expect) return 0;
	return code_write(addr, &val, 1);
}

static void *xdj_detour(uint32_t addr, uint32_t w0, uint32_t w1, void *hook)
{
	uint32_t *stub;
	uint32_t entry[2];
	if (rd32(addr) != w0 || rd32(addr + 4u) != w1) return NULL;
	if ((w0 & 0x0e000000u) == 0x0a000000u || (w1 & 0x0e000000u) == 0x0a000000u) return NULL;
	stub = detour_alloc();
	if (!stub) return NULL;
	stub[0] = detour_reloc(addr, w0, stub, 0);
	stub[1] = detour_reloc(addr + 4u, w1, stub, 1);
	stub[2] = ARM_LDR_PC_PC_M4;
	stub[3] = addr + 8u;
	__builtin___clear_cache((char *)stub, (char *)(stub + DETOUR_STUB_WORDS));
	entry[0] = ARM_LDR_PC_PC_M4;
	entry[1] = (uint32_t)(uintptr_t)hook;
	if (!code_write(addr, entry, 2)) return NULL;
	return stub;
}

/* ---------- 1. 60 FPS UI timer scaling (0x1655b0) ---------- */
#define EXT_TIMERS_FN 0x1655b0u
#define EXT_TIMERS_W0 0xe92d45f0u	/* push {r4-r8, sl, lr} */
#define EXT_TIMERS_W1 0xe1a07000u	/* mov r7, r0 */
typedef void (*ext_timers_fn)(int ms);
static ext_timers_fn ext_timers_orig;

static void ext_timers_hook(int ms)
{
	static uint64_t last_ms;
	uint64_t now = now_us() / 1000u;
	uint64_t elapsed = last_ms && now >= last_ms ? (now - last_ms) : (uint64_t)ms;
	last_ms = now;
	if (gui_period < 50u) {
		if (elapsed < 1u) elapsed = 1u;
		if (elapsed > 1000u) elapsed = 1000u;
		ms = (int)elapsed;
	}
	ext_timers_orig(ms);
}

static void fps_timers_install(void)
{
	ext_timers_orig = (ext_timers_fn)xdj_detour(EXT_TIMERS_FN, EXT_TIMERS_W0, EXT_TIMERS_W1,
						    (void *)ext_timers_hook);
	fps_timers_ok = ext_timers_orig != NULL;
	boot_note("fps timers: %s", fps_timers_ok ? "real-time scaled" : "not installed");
}

/* ---------- 2. Show "Contents" folder in [FOLDER] (0x1f2498) ---------- */
#define EXT_CONTENTS_SITE 0x1f2498u
#define EXT_CONTENTS_BNE  0x1affff2du	/* bne 0x1f2154 (stock: hide Contents) */
#define EXT_CONTENTS_B    0xeaffff2du	/* b   0x1f2154 (show Contents) */

static void folders_apply(int show)
{
	uint32_t cur, want;
	if (!folders_ok) return;
	cur = rd32(EXT_CONTENTS_SITE);
	want = show ? EXT_CONTENTS_B : EXT_CONTENTS_BNE;
	if (cur == want) return;
	if (cur != EXT_CONTENTS_BNE && cur != EXT_CONTENTS_B) return;
	code_write(EXT_CONTENTS_SITE, &want, 1);
}

static void folders_install(void)
{
	uint32_t cur = rd32(EXT_CONTENTS_SITE);
	if (cur != EXT_CONTENTS_BNE && cur != EXT_CONTENTS_B) {
		boot_note("folders: unexpected word at %x (%08x)", EXT_CONTENTS_SITE, cur);
		return;
	}
	folders_ok = 1;
	folders_apply(ext_set.folder_contents);
	boot_note("folders: Contents %s", ext_set.folder_contents ? "shown" : "hidden");
}

/* ---------- 3. FLAC + Hi-Res WAV (PCM 16/24/32, float 32/64, 8-192 kHz) ---------- */
#define WAV_VT        0x35d588u
#define WAV_SL_DTOR   (WAV_VT + 0u * 4u)
#define WAV_SL_DEL    (WAV_VT + 1u * 4u)
#define WAV_SL_PARSE  (WAV_VT + 2u * 4u)
#define WAV_SL_READ   (WAV_VT + 3u * 4u)
#define WAV_SL_RATE   (WAV_VT + 7u * 4u)
#define WAV_ST_DTOR   0x378d0u
#define WAV_ST_DEL    0x3794cu
#define WAV_ST_PARSE  0x375e0u
#define WAV_ST_READ   0x37298u
#define WAV_ST_RATE   0x2f278u
#define WAV_ERRCHECK  0x30648u
#define WAV_TAG_BNE   0x1a77f8u
#define WAV_TAG_ORIG  0x1afffff7u
#define WAV_RATE_BNE  0x1a7864u
#define WAV_RATE_ORIG 0x1affffdcu
#define WAV_BITS_BNE  0x1a78d8u
#define WAV_BITS_ORIG 0x1affffbfu

#define FLAC_SUFFIX_FN   0x401d8u
#define FLAC_SUFFIX_W0   0xe92d4070u
#define FLAC_SUFFIX_W1   0xe1a05001u
#define FLAC_SUFFIX_WAV  0x35dd04u	/* ".WAV" */
#define FLAC_CLASS_FN    0x1f1ce4u
#define FLAC_CLASS_W0    0xe92d4030u
#define FLAC_CLASS_W1    0xe1a00001u
#define FLAC_TYPE_WAV    11
#define FLAC_TAG_FN      0x1a7544u
#define FLAC_TAG_W0      0xe92d4ff0u
#define FLAC_TAG_W1      0xe1a05000u

struct rbp_stream { void **vt; };
struct rbp_owner { void **vt; };
typedef int (*rbp_st_int_fn)(struct rbp_stream *);
typedef int (*rbp_st_read_fn)(struct rbp_stream *, void *, int);
typedef void (*rbp_st_seek_fn)(struct rbp_stream *, long long);
typedef void (*rbp_owner_fn)(struct rbp_owner *, int);

static void *(*cpp_new_arr)(unsigned);
static void (*cpp_del_arr)(void *);

#define RF(obj, off, type) (*(type *)((char *)(obj) + (off)))
#define R_STREAM(o)   RF(o, 0x04, struct rbp_stream *)
#define R_FRAMES(o)   RF(o, 0x14, uint32_t)
#define R_RATE(o)     RF(o, 0x18, uint32_t)
#define R_CH(o)       RF(o, 0x1c, uint16_t)
#define R_BITS(o)     RF(o, 0x1e, uint16_t)
#define R_BITRATE(o)  RF(o, 0x20, uint32_t)
#define R_GAIN0(o)    RF(o, 0x28, float)
#define R_GAIN1(o)    RF(o, 0x2c, float)
#define R_BPS(o)      RF(o, 0x30, uint16_t)
#define R_OWNER(o)    RF(o, 0x34, struct rbp_owner *)
#define R_ERROR(o)    RF(o, 0x38, int32_t)
#define R_FIRST(o)    RF(o, 0x3c, uint8_t)
#define R_DATAOFF(o)  RF(o, 0x6e0, uint32_t)
#define R_RAWBUF(o)   RF(o, 0x6e4, void *)

static int rbp_st_read(struct rbp_stream *s, void *b, int n) { return ((rbp_st_read_fn)s->vt[0x10 / 4])(s, b, n); }
static void rbp_st_seek(struct rbp_stream *s, long long off) { ((rbp_st_seek_fn)s->vt[0x5c / 4])(s, off); }
static int rbp_st_ready(struct rbp_stream *s) { return ((rbp_st_int_fn)s->vt[0x68 / 4])(s); }
static int rbp_st_failed(struct rbp_stream *s) { return ((rbp_st_int_fn)s->vt[0x0c / 4])(s); }
static int rbp_errcheck(void *r) { return ((int (*)(void *))(uintptr_t)WAV_ERRCHECK)(r); }

static void wav_nap_ns(long ns)
{
	struct timespec ts = { 0, ns };
	nanosleep(&ts, NULL);
}

enum { W_FMT_PCM = 0, W_FMT_FLOAT = 1, W_FMT_FLAC = 2 };
struct wavinfo {
	void *obj;
	int fmt, bits, ch, decim;
	uint32_t in_frames;
	float *buf;
	uint8_t *raw;
	int cap;
	void *flac;
	long win_first;
	int win_n;
};

#define WAV_NINFO 8
static struct wavinfo wav_infos[WAV_NINFO];
static int wav_next_info;
static pthread_mutex_t wav_lock = PTHREAD_MUTEX_INITIALIZER;

static void wav_slot_clear(struct wavinfo *w)
{
	if (w->flac) {
		xdj_flac_close(w->flac);
		w->flac = NULL;
	}
	free(w->buf);
	free(w->raw);
	w->buf = NULL;
	w->raw = NULL;
	w->cap = 0;
	w->win_n = 0;
	w->obj = NULL;
}

static struct wavinfo *wav_info_of(void *obj, int create)
{
	struct wavinfo *w = NULL;
	int i;
	pthread_mutex_lock(&wav_lock);
	for (i = 0; i < WAV_NINFO; i++) {
		if (wav_infos[i].obj == obj) {
			w = &wav_infos[i];
			break;
		}
	}
	if (!w && create) {
		for (i = 0; i < WAV_NINFO && !w; i++)
			if (!wav_infos[i].obj) w = &wav_infos[i];
		if (!w) {
			w = &wav_infos[wav_next_info];
			wav_next_info = (wav_next_info + 1) % WAV_NINFO;
		}
		wav_slot_clear(w);
		w->obj = obj;
	}
	pthread_mutex_unlock(&wav_lock);
	return w;
}

static void wav_forget(void *obj)
{
	int i;
	pthread_mutex_lock(&wav_lock);
	for (i = 0; i < WAV_NINFO; i++) {
		if (wav_infos[i].obj == obj) wav_slot_clear(&wav_infos[i]);
	}
	pthread_mutex_unlock(&wav_lock);
}

static void *wav_dtor(void *obj)
{
	wav_forget(obj);
	return ((void *(*)(void *))(uintptr_t)WAV_ST_DTOR)(obj);
}

static void *wav_delete(void *obj)
{
	wav_forget(obj);
	return ((void *(*)(void *))(uintptr_t)WAV_ST_DEL)(obj);
}

#define WAV_TAPS2 63
#define WAV_TAPS4 127
static float wav_fir2[WAV_TAPS2], wav_fir4[WAV_TAPS4];

static void wav_design_fir(float *h, int taps, int decim)
{
	double fc = 0.5 / decim * 0.92;
	double sum = 0.0;
	int m = taps - 1, i;
	for (i = 0; i < taps; i++) {
		double x = i - m / 2.0;
		double s = x == 0.0 ? 2.0 * fc : sin(2.0 * M_PI * fc * x) / (M_PI * x);
		double w = 0.42 - 0.5 * cos(2.0 * M_PI * i / m) + 0.08 * cos(4.0 * M_PI * i / m);
		h[i] = (float)(s * w);
		sum += h[i];
	}
	for (i = 0; i < taps; i++) h[i] = (float)(h[i] / sum);
}

static void wav_fill_obj(void *obj, const struct wavinfo *w, uint32_t rate, uint32_t data_off)
{
	R_RATE(obj) = rate / (uint32_t)w->decim;
	R_CH(obj) = (uint16_t)w->ch;
	R_BITS(obj) = (uint16_t)w->bits;
	R_BPS(obj) = (uint16_t)((w->bits + 7) / 8);
	R_BITRATE(obj) = (rate / (uint32_t)w->decim) * (uint32_t)w->ch * (uint32_t)w->bits;
	R_GAIN0(obj) = R_GAIN1(obj) = 1.0f / 32768.0f;
	R_FRAMES(obj) = w->in_frames / (uint32_t)w->decim ? w->in_frames / (uint32_t)w->decim : 1u;
	R_DATAOFF(obj) = data_off;
	if (R_RAWBUF(obj)) cpp_del_arr(R_RAWBUF(obj));
	R_RAWBUF(obj) = cpp_new_arr(16);
}

static int wav_decim_for(uint32_t rate)
{
	return rate >= 176400u ? 4 : rate > 48000u ? 2 : 1;
}

static uint16_t wav_le16(const uint8_t *p) { return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8)); }

static int wav_flac_parse(void *obj)
{
	struct wavinfo *w;
	uint32_t rate = 0;
	int ch = 0, bits = 0;
	uint64_t frames = 0;
	void *h;
	if (!flac_ok) return 0;
	w = wav_info_of(obj, 1);
	if (!w) return 0;
	if (w->flac) {
		xdj_flac_close(w->flac);
		w->flac = NULL;
	}
	h = xdj_flac_open(R_STREAM(obj), &rate, &ch, &bits, &frames);
	if (!h) {
		wav_forget(obj);
		return 0;
	}
	if (ch < 1 || ch > 2 || rate < 8000u || rate > 192000u || !frames || frames > 0xffffffffu) {
		xdj_flac_close(h);
		wav_forget(obj);
		return 0;
	}
	w->fmt = W_FMT_FLAC;
	w->flac = h;
	w->bits = bits;
	w->ch = ch;
	w->decim = wav_decim_for(rate);
	w->in_frames = (uint32_t)frames;
	w->win_n = 0;
	wav_fill_obj(obj, w, rate, 0);
	note("flac: %u Hz %d-bit %d ch, decim %d -> %u Hz", rate, bits, ch, w->decim, rate / (uint32_t)w->decim);
	return 1;
}

static int wav_parse(void *obj)
{
	struct rbp_stream *s;
	uint8_t h[12], f[40];
	int have_fmt = 0, tag = 0, ch = 0, bits = 0, fmt, decim, chunks = 0;
	uint32_t rate = 0, off = 12, data_bytes = 0, in_frames;
	struct wavinfo *w;

	if (!__atomic_load_n(&ext_set.flac_wav, __ATOMIC_ACQUIRE)) {
		wav_forget(obj);
		return ((int (*)(void *))(uintptr_t)WAV_ST_PARSE)(obj);
	}
	s = R_STREAM(obj);
	R_DATAOFF(obj) = 0;
	if (!s || rbp_st_read(s, h, 12) != 12) return 0;
	if (!memcmp(h, "fLaC", 4) || !memcmp(h, "ID3", 3)) return wav_flac_parse(obj);
	if (memcmp(h, "RIFF", 4) != 0 || memcmp(h + 8, "WAVE", 4) != 0) return 0;
	rbp_st_seek(s, off);
	for (; chunks < 256; chunks++) {
		uint32_t size;
		if (rbp_errcheck(obj) || rbp_st_read(s, h, 8) != 8) return 0;
		size = le32(h + 4);
		if (!memcmp(h, "fmt ", 4)) {
			int n = size < sizeof f ? (int)size : (int)sizeof f;
			if (n < 16 || rbp_st_read(s, f, n) != n) return 0;
			tag = wav_le16(f);
			ch = wav_le16(f + 2);
			rate = le32(f + 4);
			bits = wav_le16(f + 14);
			if (tag == 0xfffe) {
				if (n < 26) return 0;
				tag = wav_le16(f + 24);
			}
			have_fmt = 1;
		} else if (!memcmp(h, "data", 4)) {
			if (!have_fmt) return 0;
			data_bytes = size;
			off += 8;
			break;
		}
		if (size > 0x7ffffff0u - off) return 0;
		off += 8u + size + (size & 1u);
		rbp_st_seek(s, off);
	}
	if (!have_fmt || !data_bytes) return 0;
	if (tag == 1 && (bits == 16 || bits == 24 || bits == 32)) fmt = W_FMT_PCM;
	else if (tag == 3 && (bits == 32 || bits == 64)) fmt = W_FMT_FLOAT;
	else return 0;
	if (ch < 1 || ch > 2 || rate < 8000u || rate > 192000u) return 0;
	decim = wav_decim_for(rate);
	in_frames = data_bytes / (uint32_t)((bits / 8) * ch);
	if (!in_frames) return 0;
	w = wav_info_of(obj, 1);
	if (!w) return 0;
	if (w->flac) {
		xdj_flac_close(w->flac);
		w->flac = NULL;
	}
	w->fmt = fmt;
	w->bits = bits;
	w->ch = ch;
	w->decim = decim;
	w->in_frames = in_frames;
	w->win_n = 0;
	wav_fill_obj(obj, w, rate, off);
	note("wav: %u Hz %d-bit %s %d ch, decim %d -> %u Hz", rate, bits,
	     fmt == W_FMT_FLOAT ? "float" : "pcm", ch, decim, rate / (uint32_t)decim);
	return 1;
}

static int wav_rate_ok(void *obj, int rate)
{
	if (!__atomic_load_n(&ext_set.flac_wav, __ATOMIC_ACQUIRE))
		return ((int (*)(void *, int))(uintptr_t)WAV_ST_RATE)(obj, rate);
	return rate >= 8000 && rate <= 192000;
}

static void wav_decode(const struct wavinfo *w, const uint8_t *raw, float *out, int n)
{
	int bps = w->bits / 8, fb = bps * w->ch, i, c;
	for (i = 0; i < n; i++, raw += fb) {
		float v[2] = { 0.0f, 0.0f };
		for (c = 0; c < w->ch; c++) {
			const uint8_t *p = raw + c * bps;
			float x;
			if (w->fmt == W_FMT_FLOAT) {
				if (w->bits == 32) {
					uint32_t u = le32(p);
					memcpy(&x, &u, 4);
				} else {
					uint64_t u = (uint64_t)le32(p) | ((uint64_t)le32(p + 4) << 32);
					double d;
					memcpy(&d, &u, 8);
					x = (float)d;
				}
				if (x > 1.0f) x = 1.0f;
				else if (x < -1.0f) x = -1.0f;
			} else if (w->bits == 16) {
				x = (float)(int16_t)wav_le16(p) * (1.0f / 32768.0f);
			} else if (w->bits == 24) {
				int32_t s = (int32_t)(((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24));
				x = (float)(s >> 8) * (1.0f / 8388608.0f);
			} else {
				x = (float)(int32_t)le32(p) * (1.0f / 2147483648.0f);
			}
			v[c] = x;
		}
		out[2 * i] = v[0];
		out[2 * i + 1] = w->ch == 2 ? v[1] : v[0];
	}
}

static int wav_flac_window(void *obj, struct wavinfo *w, long first, int n)
{
	int keep = 0;
	long lo, hi;
	if (w->win_n && first >= w->win_first && first < w->win_first + w->win_n) {
		int shift = (int)(first - w->win_first);
		keep = w->win_n - shift;
		if (keep > n) keep = n;
		memmove(w->buf, w->buf + 2 * shift, (size_t)keep * 2 * sizeof(float));
	}
	memset(w->buf + 2 * keep, 0, (size_t)(n - keep) * 2 * sizeof(float));
	w->win_first = first;
	w->win_n = 0;
	lo = first + keep;
	if (lo < 0) lo = 0;
	hi = first + n;
	if (hi > (long)w->in_frames) hi = (long)w->in_frames;
	if (hi > lo) {
		int want, got;
		if (R_FIRST(obj)) {
			while (!rbp_st_ready(R_STREAM(obj)) && !rbp_errcheck(obj)) wav_nap_ns(1000000);
			R_FIRST(obj) = 0;
		}
		want = (int)(hi - lo);
		got = xdj_flac_read(w->flac, (uint64_t)lo, w->buf + 2 * (lo - first), want);
		if (got != want) return 0;
	}
	w->win_n = n;
	return 1;
}

static int wav_read_window(void *obj, struct wavinfo *w, long first, int n)
{
	struct rbp_stream *s;
	int fb, want, got;
	long lo, hi;
	if (w->fmt == W_FMT_FLAC) return wav_flac_window(obj, w, first, n);
	s = R_STREAM(obj);
	fb = (w->bits / 8) * w->ch;
	memset(w->buf, 0, (size_t)n * 2 * sizeof(float));
	lo = first < 0 ? 0 : first;
	hi = first + n;
	if (hi > (long)w->in_frames) hi = (long)w->in_frames;
	if (hi <= lo) return 1;
	want = (int)(hi - lo) * fb;
	rbp_st_seek(s, (long long)R_DATAOFF(obj) + (long long)lo * fb);
	if (R_FIRST(obj)) {
		while (!rbp_st_ready(s) && !rbp_errcheck(obj)) wav_nap_ns(1000000);
		R_FIRST(obj) = 0;
	}
	got = rbp_st_read(s, w->raw, want);
	if (got != want && (rbp_st_failed(s) || got < 0)) return 0;
	if (got < 0) got = 0;
	wav_decode(w, w->raw, w->buf + 2 * (lo - first), got / fb);
	return 1;
}

static int wav_ensure_window(struct wavinfo *w, int frames)
{
	float *nb;
	uint8_t *nr;
	if (frames <= w->cap) return 1;
	nb = (float *)malloc((size_t)frames * 2 * sizeof(float));
	nr = w->fmt == W_FMT_FLAC ? NULL : (uint8_t *)malloc((size_t)frames * 16u);
	if (!nb || (w->fmt != W_FMT_FLAC && !nr)) {
		free(nb);
		free(nr);
		return 0;
	}
	free(w->buf);
	free(w->raw);
	w->buf = nb;
	w->raw = nr;
	w->cap = frames;
	w->win_n = 0;
	return 1;
}

static void wav_report_error(void *obj)
{
	if (R_ERROR(obj) != -6) {
		struct rbp_owner *o = R_OWNER(obj);
		R_ERROR(obj) = -6;
		if (o && o->vt) ((rbp_owner_fn)o->vt[0x0c / 4])(o, -6);
	}
}

#define WAV_CHUNK 512
static void wav_read(void *obj, int start, float *out, unsigned n)
{
	struct wavinfo *w = wav_info_of(obj, 0);
	const float *h;
	int taps, half;
	unsigned done;
	if (!w) {
		if (!__atomic_load_n(&ext_set.flac_wav, __ATOMIC_ACQUIRE)) {
			((void (*)(void *, int, float *, unsigned))(uintptr_t)WAV_ST_READ)(obj, start, out, n);
			return;
		}
		memset(out, 0, (size_t)n * 8u);
		return;
	}
	if (!R_STREAM(obj)) {
		memset(out, 0, (size_t)n * 8u);
		return;
	}
	h = w->decim == 4 ? wav_fir4 : wav_fir2;
	taps = w->decim == 4 ? WAV_TAPS4 : WAV_TAPS2;
	half = (taps - 1) / 2;
	for (done = 0; done < n;) {
		int k = n - done > WAV_CHUNK ? WAV_CHUNK : (int)(n - done);
		long ostart = (long)start + (long)done;
		wav_nap_ns(100000);
		if (w->decim == 1) {
			if (!wav_ensure_window(w, k) || !wav_read_window(obj, w, ostart, k)) {
				wav_report_error(obj);
				memset(out + 2 * done, 0, (size_t)(n - done) * 8u);
				return;
			}
			memcpy(out + 2 * done, w->buf, (size_t)k * 8u);
		} else {
			int d = w->decim, in_n = k * d + taps - 1, i, t;
			long in_first = ostart * d - half;
			if (!wav_ensure_window(w, in_n) || !wav_read_window(obj, w, in_first, in_n)) {
				wav_report_error(obj);
				memset(out + 2 * done, 0, (size_t)(n - done) * 8u);
				return;
			}
			for (i = 0; i < k; i++) {
				const float *x = w->buf + 2 * (i * d);
				float l = 0.0f, r = 0.0f;
				for (t = 0; t < taps; t++) {
					l += h[t] * x[2 * t];
					r += h[t] * x[2 * t + 1];
				}
				out[2 * (done + (unsigned)i)] = l;
				out[2 * (done + (unsigned)i) + 1] = r;
			}
		}
		done += (unsigned)k;
	}
}

/* FLAC suffix / browser classification / Vorbis comment tags */
typedef int (*flac_suffix_fn)(const char *, const char *);
typedef int (*flac_class_fn)(void *, const uint16_t *, int);
typedef int (*flac_tag_fn)(int *, uint8_t *);
static flac_suffix_fn flac_suffix_orig;
static flac_class_fn flac_class_orig;
static flac_tag_fn flac_tag_orig;

static int flac_suffix_hook(const char *path, const char *suffix)
{
	if (__atomic_load_n(&ext_set.flac_wav, __ATOMIC_ACQUIRE) &&
	    (uintptr_t)suffix == FLAC_SUFFIX_WAV && path) {
		size_t n = strlen(path);
		if (n > 5 && strcasecmp(path + n - 5, ".flac") == 0) return 1;
	}
	return flac_suffix_orig(path, suffix);
}

static int flac_class_hook(void *ctx, const uint16_t *name, int fsflag)
{
	if (__atomic_load_n(&ext_set.flac_wav, __ATOMIC_ACQUIRE) && name) {
		int n = 0;
		while (name[n]) n++;
		if (n > 5 && name[n - 5] == '.') {
			static const char fl[] = "FLAC";
			int k = 0;
			while (k < 4 && name[n - 4 + k] < 0x80 && (name[n - 4 + k] & ~0x20) == fl[k]) k++;
			if (k == 4) return FLAC_TYPE_WAV;
		}
	}
	return flac_class_orig(ctx, name, fsflag);
}

static int flac_rate_code(uint32_t r)
{
	switch (r) {
	case 96000: return 0;
	case 88200: return 1;
	case 48000: return 3;
	case 44100: return 4;
	case 32000: return 5;
	case 24000: return 6;
	case 22050: return 7;
	case 16000: return 8;
	case 12000: return 9;
	case 11025: return 10;
	case 8000:  return 11;
	default:    return 15;
	}
}

static void flac_set_text(uint8_t *info, unsigned off, unsigned max, const char *v, uint32_t n)
{
	const uint8_t *u = (const uint8_t *)v, *end = u + n;
	unsigned o = 0;
	if (info[off]) return;
	while (u < end && o < max) {
		uint32_t c = *u++;
		if (c >= 0x80) {
			int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
			c &= 0x3fu >> more;
			for (; more && u < end && (*u & 0xc0) == 0x80; more--)
				c = (c << 6) | (*u++ & 0x3fu);
			if (more || c > 0xff) c = '?';
		}
		info[off + o++] = (uint8_t)c;
	}
	info[off + o] = 0;
}

static void flac_read_vorbis(FILE *fp, uint8_t *info)
{
	long saved = ftell(fp), pos = 4;
	uint8_t h[4];
	int blocks;
	for (blocks = 0; blocks < 64 && fseek(fp, pos, SEEK_SET) == 0 && fread(h, 1, 4, fp) == 4; blocks++) {
		uint32_t len = ((uint32_t)h[1] << 16) | ((uint32_t)h[2] << 8) | h[3];
		if ((h[0] & 0x7f) == 4 && len >= 8 && len <= (256u << 10)) {
			uint8_t *b = (uint8_t *)malloc(len);
			if (b && fread(b, 1, len, fp) == len) {
				uint32_t vlen = le32(b);
				if (vlen <= len - 4) {
					uint32_t o = 4u + vlen;
					uint32_t count = o + 4u <= len ? le32(b + o) : 0;
					uint32_t i;
					o += 4u;
					for (i = 0; i < count && o + 4u <= len; i++) {
						uint32_t n = le32(b + o);
						const char *e, *eq, *val;
						size_t kl;
						uint32_t vl;
						o += 4u;
						if (n > len - o) break;
						e = (const char *)b + o;
						eq = (const char *)memchr(e, '=', n);
						o += n;
						if (!eq) continue;
						kl = (size_t)(eq - e);
						val = eq + 1;
						vl = n - (uint32_t)kl - 1u;
						if (kl == 5 && !strncasecmp(e, "TITLE", 5)) flac_set_text(info, 0x50, 127, val, vl);
						else if (kl == 6 && !strncasecmp(e, "ARTIST", 6)) flac_set_text(info, 0x250, 127, val, vl);
						else if (kl == 5 && !strncasecmp(e, "ALBUM", 5)) flac_set_text(info, 0x550, 127, val, vl);
						else if (kl == 5 && !strncasecmp(e, "GENRE", 5)) flac_set_text(info, 0x150, 127, val, vl);
						else if ((kl == 7 && !strncasecmp(e, "COMMENT", 7)) ||
							 (kl == 11 && !strncasecmp(e, "DESCRIPTION", 11)))
							flac_set_text(info, 0x350, 255, val, vl);
					}
				}
			}
			free(b);
		}
		if (h[0] & 0x80) break;
		pos += 4L + (long)len;
	}
	if (saved >= 0) fseek(fp, saved, SEEK_SET);
}

static int flac_tag_hook(int *ctx, uint8_t *info)
{
	int r = flac_tag_orig(ctx, info);
	const uint8_t *b, *si;
	uint32_t rate, *w, fsize;
	unsigned ch;
	uint64_t total, secs75, kbps;
	if (!__atomic_load_n(&ext_set.flac_wav, __ATOMIC_ACQUIRE)) return r;
	b = (const uint8_t *)(uintptr_t)ctx[7];
	if (r != -1 || !b || memcmp(b, "fLaC", 4) != 0 || (b[4] & 0x7f) != 0) return r;
	si = b + 8;
	rate = ((uint32_t)si[10] << 12) | ((uint32_t)si[11] << 4) | (si[12] >> 4);
	ch = ((si[12] >> 1) & 7u) + 1u;
	total = ((uint64_t)(si[13] & 15u) << 32) | ((uint32_t)si[14] << 24) |
		((uint32_t)si[15] << 16) | ((uint32_t)si[16] << 8) | si[17];
	if (!rate || !total) return r;
	w = (uint32_t *)info;
	fsize = w[1];
	secs75 = (total * 75u + rate - 1u) / rate;
	w[0] = fsize;
	w[2] = (uint32_t)secs75;
	w[3] = 0;
	w[4] = 0;
	info[0x4a] = 3;
	info[0x4d] = (uint8_t)((info[0x4d] & 0xc0u) | ((ch & 7u) << 3) | 5u);
	info[0x4e] = (uint8_t)((info[0x4e] & 0xf0u) | (uint8_t)flac_rate_code(rate));
	kbps = secs75 ? (uint64_t)fsize * 8u * 75u / secs75 / 1000u : 0;
	{
		uint16_t k16 = (uint16_t)(kbps > 0xffffu ? 0xffffu : kbps);
		memcpy(info + 0x46, &k16, 2);
	}
	info[0x4c] = (uint8_t)((info[0x4c] & 0xe0u) | 1u);
	if (ctx[1]) flac_read_vorbis((FILE *)(uintptr_t)ctx[1], info);
	return 0;
}

static void wav_flac_apply(int on)
{
	if (!wav_ok) return;
	xdj_patch32(WAV_TAG_BNE, on ? WAV_TAG_ORIG : ARM_NOP, on ? ARM_NOP : WAV_TAG_ORIG);
	xdj_patch32(WAV_RATE_BNE, on ? WAV_RATE_ORIG : ARM_NOP, on ? ARM_NOP : WAV_RATE_ORIG);
	xdj_patch32(WAV_BITS_BNE, on ? WAV_BITS_ORIG : ARM_NOP, on ? ARM_NOP : WAV_BITS_ORIG);
}

static void wav_flac_install(void)
{
	*(void **)&cpp_new_arr = dlsym(RTLD_DEFAULT, "_Znaj");
	if (!cpp_new_arr) *(void **)&cpp_new_arr = dlsym(RTLD_NEXT, "_Znaj");
	*(void **)&cpp_del_arr = dlsym(RTLD_DEFAULT, "_ZdaPv");
	if (!cpp_del_arr) *(void **)&cpp_del_arr = dlsym(RTLD_NEXT, "_ZdaPv");
	if (!cpp_new_arr || !cpp_del_arr) {
		boot_note("wav/flac: C++ allocator symbols missing, not installed");
		return;
	}
	if (rd32(WAV_SL_PARSE) != WAV_ST_PARSE || rd32(WAV_SL_READ) != WAV_ST_READ ||
	    rd32(WAV_SL_RATE) != WAV_ST_RATE || rd32(WAV_SL_DTOR) != WAV_ST_DTOR ||
	    rd32(WAV_SL_DEL) != WAV_ST_DEL || rd32(WAV_TAG_BNE) != WAV_TAG_ORIG ||
	    rd32(WAV_RATE_BNE) != WAV_RATE_ORIG || rd32(WAV_BITS_BNE) != WAV_BITS_ORIG) {
		boot_note("wav/flac: unexpected vtable/tag words, not installed");
		return;
	}
	wav_design_fir(wav_fir2, WAV_TAPS2, 2);
	wav_design_fir(wav_fir4, WAV_TAPS4, 4);
	if (!xdj_patch32(WAV_SL_PARSE, WAV_ST_PARSE, (uint32_t)(uintptr_t)wav_parse) ||
	    !xdj_patch32(WAV_SL_READ, WAV_ST_READ, (uint32_t)(uintptr_t)wav_read) ||
	    !xdj_patch32(WAV_SL_RATE, WAV_ST_RATE, (uint32_t)(uintptr_t)wav_rate_ok) ||
	    !xdj_patch32(WAV_SL_DTOR, WAV_ST_DTOR, (uint32_t)(uintptr_t)wav_dtor) ||
	    !xdj_patch32(WAV_SL_DEL, WAV_ST_DEL, (uint32_t)(uintptr_t)wav_delete)) {
		boot_note("wav/flac: vtable patch failed");
		return;
	}
	wav_ok = 1;
	wav_flac_apply(ext_set.flac_wav);
	if (rd32(FLAC_SUFFIX_WAV) == 0x5641572eu) {
		flac_suffix_orig = (flac_suffix_fn)xdj_detour(FLAC_SUFFIX_FN, FLAC_SUFFIX_W0, FLAC_SUFFIX_W1,
							      (void *)flac_suffix_hook);
		if (flac_suffix_orig) {
			flac_ok = 1;
			flac_class_orig = (flac_class_fn)xdj_detour(FLAC_CLASS_FN, FLAC_CLASS_W0, FLAC_CLASS_W1,
								    (void *)flac_class_hook);
			flac_tag_orig = (flac_tag_fn)xdj_detour(FLAC_TAG_FN, FLAC_TAG_W0, FLAC_TAG_W1,
								(void *)flac_tag_hook);
		}
	}
	boot_note("wav/flac: wav=%d flac=%d (%s)", wav_ok, flac_ok, ext_set.flac_wav ? "on" : "off");
}

/* ---------- 4. Camelot Key Display (KEY DISPLAY: CLASSIC / CAMELOT) ---------- */
#define KEY_TABLE      0x462dd8u
#define KEY_TABLE_0    0x003a1f70u	/* "Abm" */
#define KEY_TABLE_1    0x003a1f68u	/* "B" */
#define KEY_DB_NAME    0x139c4cu
#define KEY_DB_NAME_W0 0xe92d4ff0u
#define KEY_DB_NAME_W1 0xe24dd054u
#define KEY_CAT        10
#define KEY_TO_ASCII   0x105e84u
#define KEY_INDEX      0x106e68u
#define KEY_POOL_FREE  0x1158f8u
#define KEY_NAME_CACHE 0x1080f2cu
#define KEY_DB_OPEN    0x319b8cu
#define KEY_DB_OPEN_W0 0xe92d4ff0u
#define KEY_DB_OPEN_W1 0xe24dd04cu
#define KEY_DB_OPEN2   0x319e1cu
#define KEY_DB_OPEN2_W0 0xe92d4ff0u
#define KEY_DB_OPEN2_W1 0xe24dd04cu
#define KEY_DB_FETCH   0x31a4a0u
#define KEY_DB_FETCH_W0 0xe92d41f0u
#define KEY_DB_FETCH_W1 0xe24dd020u
#define KEY_DB_FIELD   0x31a538u
#define KEY_DB_FIELD_W0 0xe92d40f8u
#define KEY_DB_FIELD_W1 0xe1a06002u
#define KEY_DB_CLOSE   0x31a24cu
#define KEY_DB_CLOSE_W0 0xe92d40f0u
#define KEY_DB_CLOSE_W1 0xe24dd01cu
#define KEY_SORT_BLD   0x1128c8u
#define KEY_SORT_BLD_W0 0xe92d4ff0u
#define KEY_SORT_BLD_W1 0xe2535000u
#define KEY_LIST_BLD   0x1134bcu
#define KEY_LIST_BLD_W0 0xe92d4ff0u
#define KEY_LIST_BLD_W1 0xe24dd09cu
#define KEY_DB_INS     0x319488u
#define KEY_DB_INS_W0  0xe92d47f0u
#define KEY_DB_INS_W1  0xe24dd028u
#define KEY_SORT_ID    12

static uint16_t key_cam[24][4];
static uint16_t key_cam_sort[24][4];
static const uint16_t *key_classic[24];
#define KEY_NTAG 16
static pthread_mutex_t keys_lock;
static void *key_cursor[KEY_NTAG];
static struct { void *row, *cursor; } key_row[KEY_NTAG];
static unsigned key_row_next;
static pthread_t key_sort_thread;
static volatile int key_sort_active;
static int key_sort_rank;

typedef int (*key_db_name_fn)(int, int, uint16_t **, int);
typedef void *(*key_db_open_fn)(int *, const char *, const char *, int, int, int, void *, int, void *);
typedef void *(*key_db_open2_fn)(int *, const char *, int, int, int, int, int, int);
typedef void *(*key_db_fetch_fn)(void *, int *);
typedef void *(*key_db_field_fn)(void *, int, char *);
typedef int (*key_db_close_fn)(void *);
typedef int (*key_sort_bld_fn)(int, unsigned, int, short *);
typedef int (*key_list_bld_fn)(int, unsigned, int, int);
typedef int (*key_db_ins_fn)(const char *, int, void **);

static key_db_name_fn key_db_name_orig;
static key_db_open_fn key_db_open_orig;
static key_db_open2_fn key_db_open2_orig;
static key_db_fetch_fn key_db_fetch_orig;
static key_db_field_fn key_db_field_orig;
static key_db_close_fn key_db_close_orig;
static key_sort_bld_fn key_sort_bld_orig;
static key_list_bld_fn key_list_bld_orig;
static key_db_ins_fn key_db_ins_orig;

static int key_name_index(const uint16_t *name)
{
	uint8_t type = 0;
	char *a = ((char *(*)(const uint16_t *, uint8_t *))(uintptr_t)KEY_TO_ASCII)(name, &type);
	int n;
	if (!a) return 0;
	n = ((int (*)(const char *, int))(uintptr_t)KEY_INDEX)(a, type);
	((void (*)(void *))(uintptr_t)KEY_POOL_FREE)(a);
	return (n >= 1 && n <= 24) ? n : 0;
}

static int key_db_name_hook(int cat, int id, uint16_t **out, int flag)
{
	int r = key_db_name_orig(cat, id, out, flag);
	int n, len = 0;
	if (!__atomic_load_n(&ext_set.key_camelot, __ATOMIC_ACQUIRE) || cat != KEY_CAT || r <= 1 || !out || !*out)
		return r;
	n = key_name_index(*out);
	if (!n) return r;
	((void (*)(void *))(uintptr_t)KEY_POOL_FREE)(*out);
	*out = key_cam[n - 1];
	while (key_cam[n - 1][len]) len++;
	return len + 1;
}

static void key_tag_cursor(const char *table, void *cur)
{
	int i;
	if (!cur || !table || strcmp(table, "djdbKey") != 0) return;
	pthread_mutex_lock(&keys_lock);
	for (i = 0; i < KEY_NTAG; i++) {
		if (!key_cursor[i] || key_cursor[i] == cur) {
			key_cursor[i] = cur;
			break;
		}
	}
	pthread_mutex_unlock(&keys_lock);
}

static void *key_db_open_hook(int *err, const char *table, const char *idx, int a3, int a4, int a5, void *a6, int a7,
			      void *a8)
{
	void *c = key_db_open_orig(err, table, idx, a3, a4, a5, a6, a7, a8);
	key_tag_cursor(table, c);
	return c;
}

static void *key_db_open2_hook(int *err, const char *table, int a2, int a3, int a4, int a5, int a6, int a7)
{
	void *c = key_db_open2_orig(err, table, a2, a3, a4, a5, a6, a7);
	key_tag_cursor(table, c);
	return c;
}

static void *key_db_fetch_hook(void *cursor, int *err)
{
	void *row = key_db_fetch_orig(cursor, err);
	int i, tagged = 0;
	if (!row || !cursor) return row;
	pthread_mutex_lock(&keys_lock);
	for (i = 0; i < KEY_NTAG && !tagged; i++)
		if (key_cursor[i] == cursor) tagged = 1;
	if (tagged) {
		unsigned k = key_row_next++ % KEY_NTAG;
		key_row[k].cursor = cursor;
		key_row[k].row = row;
	}
	pthread_mutex_unlock(&keys_lock);
	return row;
}

static int key_db_close_hook(void *cursor)
{
	int i;
	if (cursor) {
		pthread_mutex_lock(&keys_lock);
		for (i = 0; i < KEY_NTAG; i++) {
			if (key_cursor[i] == cursor) key_cursor[i] = NULL;
			if (key_row[i].cursor == cursor) key_row[i].row = key_row[i].cursor = NULL;
		}
		pthread_mutex_unlock(&keys_lock);
	}
	return key_db_close_orig(cursor);
}

static void *key_db_field_hook(void *row, int field, char *needfree)
{
	void *v = key_db_field_orig(row, field, needfree);
	int i, tagged = 0, n, sorting;
	if (!__atomic_load_n(&ext_set.key_camelot, __ATOMIC_ACQUIRE) || field != 1 || !v || !row) return v;
	pthread_mutex_lock(&keys_lock);
	for (i = 0; i < KEY_NTAG && !tagged; i++)
		if (key_row[i].row == row) tagged = 1;
	pthread_mutex_unlock(&keys_lock);
	if (!tagged) return v;
	n = key_name_index((const uint16_t *)v);
	if (!n) return v;
	if (needfree && *needfree == 1) ((void (*)(void *))(uintptr_t)KEY_POOL_FREE)(v);
	sorting = key_sort_active && pthread_equal(pthread_self(), key_sort_thread);
	return sorting ? key_cam_sort[n - 1] : key_cam[n - 1];
}

static int key_db_ins_hook(const char *table, int nf, void **v)
{
	if (key_sort_active && nf == 7 && v && v[2] && v[3] &&
	    pthread_equal(pthread_self(), key_sort_thread) && table && strcmp(table, "djdbTrackSort") == 0) {
		int i, n = 0;
		for (i = 0; i < 24 && !n; i++)
			if (v[2] == key_cam_sort[i] || v[2] == key_cam[i]) n = i + 1;
		if (n) {
			void *name = v[2], *num = v[3];
			int r;
			key_sort_rank = n;
			v[2] = key_cam_sort[n - 1];
			v[3] = &key_sort_rank;
			r = key_db_ins_orig(table, nf, v);
			v[2] = name;
			v[3] = num;
			return r;
		}
	}
	return key_db_ins_orig(table, nf, v);
}

static int key_list_bld_hook(int a0, unsigned m, int a2, int a3)
{
	int key = __atomic_load_n(&ext_set.key_camelot, __ATOMIC_ACQUIRE) && (m & 0x3fu) == KEY_SORT_ID;
	int r;
	if (key) {
		key_sort_thread = pthread_self();
		key_sort_active = 1;
	}
	r = key_list_bld_orig(a0, m, a2, a3);
	if (key) key_sort_active = 0;
	return r;
}

static int key_sort_bld_hook(int a0, unsigned m, int a2, short *a3)
{
	int key = __atomic_load_n(&ext_set.key_camelot, __ATOMIC_ACQUIRE) && (m & 0x7fu) == KEY_SORT_ID;
	int r;
	if (key) {
		key_sort_thread = pthread_self();
		key_sort_active = 1;
	}
	r = key_sort_bld_orig(a0, m, a2, a3);
	if (key) key_sort_active = 0;
	return r;
}

static const uint16_t KEY_IMG_GRP[24] = {
	0x28e, 0x292, 0x296, 0x29a, 0x29d, 0x2a0, 0x2a3, 0x2a6, 0x2a9, 0x2ac, 0x2af, 0x2b3,
	0x2b7, 0x2ba, 0x2be, 0x2c2, 0x2c6, 0x2ca, 0x2ce, 0x2d1, 0x2d4, 0x2d7, 0x2da, 0x2dd
};

static unsigned key_img_remap(unsigned id)
{
	int g;
	if (!keys_ok || !__atomic_load_n(&ext_set.key_camelot, __ATOMIC_ACQUIRE) ||
	    id < KEY_IMG_GRP[0] || id >= 0x2e0u)
		return id;
	g = 23;
	while (id < KEY_IMG_GRP[g]) g--;
	return id >= (unsigned)KEY_IMG_GRP[g] + 2u ? (unsigned)KEY_IMG_GRP[g] : id;
}

static void keys_apply(int camelot)
{
	const uint16_t **tbl;
	int i;
	if (!keys_ok) return;
	tbl = (const uint16_t **)(uintptr_t)KEY_TABLE;
	for (i = 0; i < 24; i++) tbl[i] = camelot ? key_cam[i] : key_classic[i];
	for (i = 0; i < 16; i++) {
		uint32_t *e = (uint32_t *)(uintptr_t)(KEY_NAME_CACHE + 0x110u * (uint32_t)i);
		if (e[0] == KEY_CAT) e[0] = e[1] = 0;
	}
}

static void keys_install(void)
{
	pthread_mutexattr_t ma;
	int i;
	if (rd32(KEY_TABLE) != KEY_TABLE_0 || rd32(KEY_TABLE + 4u) != KEY_TABLE_1) {
		boot_note("keys: unexpected key table, not installed");
		return;
	}
	pthread_mutexattr_init(&ma);
	pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);
	pthread_mutex_init(&keys_lock, &ma);
	pthread_mutexattr_destroy(&ma);
	for (i = 0; i < 24; i++) {
		int n = i / 2 + 1, k = 0;
		key_classic[i] = ((const uint16_t **)(uintptr_t)KEY_TABLE)[i];
		if (n >= 10) key_cam[i][k++] = (uint16_t)('0' + n / 10);
		key_cam[i][k++] = (uint16_t)('0' + n % 10);
		key_cam[i][k++] = (uint16_t)(i % 2 ? 'B' : 'A');
		key_cam[i][k] = 0;
		key_cam_sort[i][0] = (uint16_t)('0' + n / 10);
		key_cam_sort[i][1] = (uint16_t)('0' + n % 10);
		key_cam_sort[i][2] = (uint16_t)(i % 2 ? 'B' : 'A');
		key_cam_sort[i][3] = 0;
	}
	key_db_name_orig = (key_db_name_fn)xdj_detour(KEY_DB_NAME, KEY_DB_NAME_W0, KEY_DB_NAME_W1, (void *)key_db_name_hook);
	key_db_open_orig = (key_db_open_fn)xdj_detour(KEY_DB_OPEN, KEY_DB_OPEN_W0, KEY_DB_OPEN_W1, (void *)key_db_open_hook);
	key_db_open2_orig = (key_db_open2_fn)xdj_detour(KEY_DB_OPEN2, KEY_DB_OPEN2_W0, KEY_DB_OPEN2_W1, (void *)key_db_open2_hook);
	key_db_fetch_orig = (key_db_fetch_fn)xdj_detour(KEY_DB_FETCH, KEY_DB_FETCH_W0, KEY_DB_FETCH_W1, (void *)key_db_fetch_hook);
	key_db_close_orig = (key_db_close_fn)xdj_detour(KEY_DB_CLOSE, KEY_DB_CLOSE_W0, KEY_DB_CLOSE_W1, (void *)key_db_close_hook);
	key_db_field_orig = (key_db_field_fn)xdj_detour(KEY_DB_FIELD, KEY_DB_FIELD_W0, KEY_DB_FIELD_W1, (void *)key_db_field_hook);
	key_list_bld_orig = (key_list_bld_fn)xdj_detour(KEY_LIST_BLD, KEY_LIST_BLD_W0, KEY_LIST_BLD_W1, (void *)key_list_bld_hook);
	key_db_ins_orig = (key_db_ins_fn)xdj_detour(KEY_DB_INS, KEY_DB_INS_W0, KEY_DB_INS_W1, (void *)key_db_ins_hook);
	if (key_db_ins_orig)
		key_sort_bld_orig = (key_sort_bld_fn)xdj_detour(KEY_SORT_BLD, KEY_SORT_BLD_W0, KEY_SORT_BLD_W1, (void *)key_sort_bld_hook);
	keys_ok = 1;
	keys_apply(ext_set.key_camelot);
	boot_note("keys: installed (%s)", ext_set.key_camelot ? "camelot" : "classic");
}

/* ---------- 5. Hot Cues A-H in colours + Hot Cues E-H on SHIFT + pads ---------- */
#define HC_IMG_LOOKUP   0x1694bcu
#define HC_IMG_LOOKUP_W0 0xe30033f5u
#define HC_IMG_LOOKUP_W1 0xe1500003u
#define HC_IMG_BLIT     0x129024u
#define HC_IMG_BLIT_W0  0xe92d47f0u
#define HC_IMG_BLIT_W1  0xe1a04000u
#define HC_CUE_LAYER    0x1f8a50u
#define HC_CUE_LAYER_W0 0xe92d4ff0u
#define HC_CUE_LAYER_W1 0xe24dd0bcu
#define HC_CUE_BUILD    0x12792cu
#define HC_CUE_BUILD_W0 0xe92d4ff8u
#define HC_CUE_BUILD_W1 0xe1a08001u
#define HC_ICONS_FN     0x1cb3c4u
#define HC_ICONS_W0     0xe59f2088u
#define HC_ICONS_W1     0xe3a03efau
#define HC_CUE_SURFS    0x123cd78u
#define HC_TRACK_MS     0x18a4510u
#define HC_CANVAS_PTR   0x10f0248u
#define HC_IMG_TRI_TOP  0x285u
#define HC_IMG_TRI_BOT  0x272u
#define HC_IMG_KEY      0xf81fu
#define HC_IMG_OURS     0x400u
#define HC_CUE_GREEN    0x07e0u
#define HC_CUE_ORANGE   0xfaa0u
#define HC_DET_DECK_PX  (0x20fa0u / 2u)
#define HC_DET_PITCH    (0x430u / 2u)
#define HC_DET_PH_X     268

#define HC_DECK_STATE(d) (0x17ec92cu + 0x5cu * (uint32_t)(d))
#define HC_STATE_LOADED  0x12
#define HC_PI_DJ         0x30
#define HC_P_PCM         0xbc
#define HC_PLAY_HOT_CUE  0x544f0u
#define HC_SLIP_ON       0x55d48u
#define HC_SLIP_HOT      0x55df8u
#define HC_EXIT_SLIP     0x55ea8u
#define HC_GETCUE_SLOT   0x35db78u
#define HC_GETCUE_STOCK  0x0003d384u

static const unsigned hc_letter_img[4] = { 0x274u, 0x27eu, 0x280u, 0x282u };
static const char *const hc_glyph_eh[4][9] = {
	{ ".######.", ".#......", ".#......", ".#......", ".#####..", ".#......", ".#......", ".#......", ".######." },
	{ ".######.", ".#......", ".#......", ".#......", ".#####..", ".#......", ".#......", ".#......", ".#......" },
	{ "..###...", ".#...#..", "#.....#.", "#.......", "#...###.", "#.....#.", "#.....#.", ".#...##.", "..###.#." },
	{ ".#....#.", ".#....#.", ".#....#.", ".#....#.", ".######.", ".#....#.", ".#....#.", ".#....#.", ".#....#." },
};

struct hc_img { uint8_t rec[0x2c]; uint16_t px[16 * 9]; };
static struct hc_img hc_imgs[2][8][3];
static uint32_t hc_imgs_key[2];
static uint8_t hc_imgs_ok[2][8];
static struct { uint32_t key, count; } hc_shown[2];

typedef void *(*hc_img_lookup_fn)(unsigned);
typedef int (*hc_blit_fn)(void *, int, int, unsigned);
typedef void (*hc_cue_layer_fn)(void);
typedef int (*hc_cue_build_fn)(int, short *);
typedef void (*hc_icons_fn)(int);

static hc_img_lookup_fn hc_img_lookup_orig;
static hc_blit_fn hc_blit_orig;
static hc_cue_layer_fn hc_cue_layer_orig;
static hc_cue_build_fn hc_cue_build_orig;
static hc_icons_fn hc_icons_orig;
static volatile int hc_in_cue_layer;

/* Lock-free snapshot of a deck's parsed PCO2 hot cues (safe against worker cache eviction). */
static unsigned hc_copy_cues(int d, struct xdj_cue out[8], uint32_t *out_key)
{
	struct wave_track *t;
	unsigned n = 0;
	uint32_t k = 0;
	if (!wave_ok || d < 0 || d > 1) return 0;
	__atomic_add_fetch(&wave_env.inflight, 1, __ATOMIC_SEQ_CST);
	t = __atomic_load_n(&wave_env.pub[d], __ATOMIC_SEQ_CST);
	if (t && t->ncue) {
		n = t->ncue > 8 ? 8u : (unsigned)t->ncue;
		memcpy(out, t->cue, n * sizeof(struct xdj_cue));
		k = t->key;
	}
	__atomic_sub_fetch(&wave_env.inflight, 1, __ATOMIC_RELEASE);
	if (out_key) *out_key = k;
	return n;
}

static void *hc_img_lookup_hook(unsigned id)
{
	id = key_img_remap(id);
	if (id < HC_IMG_OURS || id >= HC_IMG_OURS + 48u)
		return hc_img_lookup_orig(id);
	{
		unsigned k = id - HC_IMG_OURS, d = k / 24u, c = (k % 24u) / 3u, v = k % 3u;
		return hc_imgs_ok[d][c] ? hc_imgs[d][c][v].rec : NULL;
	}
}

static int hc_make_img(struct hc_img *m, unsigned src, int eh, uint16_t c)
{
	const uint8_t *r = hc_img_lookup_orig(src ? src : hc_letter_img[0]);
	unsigned w, h, i;
	const uint16_t *p;
	if (!r) return 0;
	w = ((const uint16_t *)(const void *)r)[2];
	h = ((const uint16_t *)(const void *)r)[3];
	memcpy(&p, r + 0xc, sizeof p);
	if (w * h > sizeof m->px / 2u || !p || (!src && (w != 8 || h != 9))) return 0;
	memcpy(m->rec, r, 0x2c);
	for (i = 0; i < w * h; i++) {
		if (src) m->px[i] = p[i] == HC_IMG_KEY ? HC_IMG_KEY : c;
		else m->px[i] = hc_glyph_eh[eh][i / 8u][i % 8u] == '#' ? c : HC_IMG_KEY;
	}
	{
		uint16_t *pxp = m->px;
		memcpy(m->rec + 0xc, &pxp, sizeof pxp);
	}
	return 1;
}

static uint16_t hc_cue_color(const struct xdj_cue *q)
{
	return q->rgb ? q->rgb : (q->loop ? HC_CUE_ORANGE : HC_CUE_GREEN);
}

static void hc_make_imgs(unsigned d, uint32_t key, const struct xdj_cue *cues, unsigned ncue)
{
	unsigned i;
	hc_imgs_key[d] = key;
	for (i = 0; i < 8u; i++) {
		hc_imgs_ok[d][i] = 0;
		if (i >= ncue) continue;
		{
			const struct xdj_cue *q = &cues[i];
			uint16_t c = hc_cue_color(q);
			unsigned hc = q->hc;
			if (hc < 1u || hc > 8u) continue;
			hc_imgs_ok[d][i] = (uint8_t)(
				hc_make_img(&hc_imgs[d][i][0], q->loop ? 0x284u : HC_IMG_TRI_TOP, 0, c) &&
				hc_make_img(&hc_imgs[d][i][1], q->loop ? 0x273u : HC_IMG_TRI_BOT, 0, c) &&
				hc_make_img(&hc_imgs[d][i][2], hc <= 4u ? hc_letter_img[hc - 1u] : 0u, (int)hc - 5, c));
		}
	}
}

static void hc_cues_apply(int d)
{
	struct xdj_cue cues[8];
	uint32_t key = 0, obj, count, flags_a, i;
	unsigned n;
	uint8_t *mk;
	if (d < 0 || d > 1) return;
	if (!__atomic_load_n(&ext_set.hc_colors, __ATOMIC_ACQUIRE) &&
	    !__atomic_load_n(&ext_set.hc_eh, __ATOMIC_ACQUIRE))
		return;
	n = hc_copy_cues(d, cues, &key);
	if (!n) return;
	obj = WAVE_OBJ0 + (uint32_t)d * WAVE_OBJ_STEP;
	count = rd32(obj);
	flags_a = rd32(obj + WAVE_OFF_FLAGS);
	if (flags_a != WAVE_FLAGS0 + (uint32_t)d * WAVE_FLAGS_STEP || count == 0 || count > WAVE_MAX) return;
	mk = (uint8_t *)(uintptr_t)flags_a;
	for (i = 0; i < n; i++) {
		uint32_t e;
		if (cues[i].hc < 5u) continue;
		e = (uint32_t)(((uint64_t)cues[i].ms * 150u) / 1000u);
		if (e < count && e < WAVE_MAX)
			mk[12u * e + 2u] |= (uint8_t)(cues[i].loop ? (2u | 8u) : (1u | 4u));
	}
}

static void hc_cues_check(int d)
{
	struct xdj_cue cues[8];
	uint32_t key = 0, count;
	if (d < 0 || d > 1) return;
	hc_copy_cues(d, cues, &key);
	count = rd32(WAVE_OBJ0 + (uint32_t)d * WAVE_OBJ_STEP);
	if (key == hc_shown[d].key && count == hc_shown[d].count) return;
	hc_shown[d].key = key;
	hc_shown[d].count = count;
	hc_cues_apply(d);
}

static void hc_detail_icons(int d)
{
	struct xdj_cue cues[8];
	unsigned n, i;
	uint32_t canvas_a;
	uint16_t *canvas, *base;
	float zoom;
	int pos;
	if (d < 0 || d > 1 || !__atomic_load_n(&ext_set.hc_colors, __ATOMIC_ACQUIRE)) return;
	hc_cues_check(d);
	n = hc_copy_cues(d, cues, NULL);
	canvas_a = rd32(HC_CANVAS_PTR);
	if (!n || !canvas_a) return;
	canvas = (uint16_t *)(uintptr_t)canvas_a;
	zoom = *(volatile const float *)(uintptr_t)(WV_BASE + (uint32_t)d * WV_STEP + 0x18u);
	pos = (int)rd32(WV_BASE + (uint32_t)d * WV_STEP + 0x0cu);
	if (!(zoom > 0.1f)) return;
	base = canvas + HC_DET_DECK_PX * (unsigned)d;
	for (i = 0; i < n; i++) {
		int col, x, r, dx;
		if (!cues[i].rgb) continue;
		col = (int)((float)(((uint64_t)cues[i].ms * 150u) / 1000u) / zoom);
		x = HC_DET_PH_X + col - pos;
		for (r = 0; r < 124; r++) {
			uint16_t *row;
			if (r == 5) r = 119;
			row = base + HC_DET_PITCH * (unsigned)r;
			for (dx = -5; dx <= 5; dx++) {
				int xx = x + dx;
				uint16_t v;
				if (xx < 0 || xx >= 536) continue;
				v = row[xx];
				if (v == 0x0700u || v == HC_CUE_GREEN || v == HC_CUE_ORANGE) row[xx] = cues[i].rgb;
			}
		}
	}
}

/* Compact 3x5 pixel font for CUE COUNTDOWN HUD ('0'-'9', '.', '>', 'B', ' ') */
static const uint8_t hud_f3x5[14][5] = {
	{ 7, 5, 5, 5, 7 }, /* 0 */
	{ 2, 6, 2, 2, 7 }, /* 1 */
	{ 7, 1, 7, 4, 7 }, /* 2 */
	{ 7, 1, 7, 1, 7 }, /* 3 */
	{ 5, 5, 7, 1, 1 }, /* 4 */
	{ 7, 4, 7, 1, 7 }, /* 5 */
	{ 7, 4, 7, 5, 7 }, /* 6 */
	{ 7, 1, 2, 2, 2 }, /* 7 */
	{ 7, 5, 7, 5, 7 }, /* 8 */
	{ 7, 5, 7, 1, 7 }, /* 9 */
	{ 0, 0, 0, 0, 2 }, /* 10: . */
	{ 4, 2, 1, 2, 4 }, /* 11: > */
	{ 6, 5, 6, 5, 6 }, /* 12: B */
	{ 0, 0, 0, 0, 0 }, /* 13: space */
};

static int hud_glyph(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c == '.') return 10;
	if (c == '>') return 11;
	if (c == 'B') return 12;
	return 13;
}

static void hc_cue_countdown(int d)
{
	uint32_t cues[16], pos_ms, next_ms = 0, canvas_a;
	uint8_t nall = 0, i;
	uint16_t bpm100 = 0, fg, *canvas, *base;
	struct wave_track *t;
	double rem_beats = 0.0;
	int bars, beat, x0, y0;
	char txt[12];
	if (d < 0 || d > 1 || !__atomic_load_n(&ext_set.cue_countdown, __ATOMIC_ACQUIRE)) return;

	__atomic_add_fetch(&wave_env.inflight, 1, __ATOMIC_SEQ_CST);
	t = __atomic_load_n(&wave_env.pub[d], __ATOMIC_SEQ_CST);
	if (t && t->nall_cues > 0) {
		nall = t->nall_cues > 16 ? 16 : t->nall_cues;
		memcpy(cues, t->all_cue_ms, (size_t)nall * sizeof(uint32_t));
		bpm100 = t->bpm100;
	}
	__atomic_sub_fetch(&wave_env.inflight, 1, __ATOMIC_RELEASE);
	if (!nall) return;

	pos_ms = rd32(POS_DECKS + (uint32_t)d * POS_DECK_STEP + POS_MS);
	for (i = 0; i < nall; i++) {
		if (cues[i] > pos_ms + 80u) { next_ms = cues[i]; break; }
	}
	if (!next_ms) return;

	/* Prefer exact PQTZ beatgrid if available, else fall back to BPM */
	if (bpm100 >= 3000u && bpm100 <= 26000u) {
		rem_beats = ((double)(next_ms - pos_ms) * (double)bpm100) / 6000000.0;
	} else {
		rem_beats = (double)(next_ms - pos_ms) / 500.0;
	}
	if (rem_beats < 0.0 || rem_beats > 399.9) return;
	bars = (int)(rem_beats / 4.0);
	beat = (int)rem_beats % 4;
	if (bars > 99) bars = 99;
	snprintf(txt, sizeof txt, ">%2d.%dB", bars, beat);

	canvas_a = rd32(HC_CANVAS_PTR);
	if (!canvas_a) return;
	canvas = (uint16_t *)(uintptr_t)canvas_a;
	base = canvas + HC_DET_DECK_PX * (unsigned)d;

	/* Colour urgency: red <= 1 bar, amber <= 4 bars, bright cyan > 4 bars */
	fg = (bars <= 1) ? 0xf986u : (bars <= 4) ? 0xfdc0u : 0x57ffu;
	if (__atomic_load_n(&wave_env.dim, __ATOMIC_RELAXED)) fg = wave_dim_rgb565(fg);

	/* Dark badge background in top-right of detail waveform (x=478..532, y=2..14) */
	x0 = 478; y0 = 2;
	for (int r = y0; r < y0 + 12; r++) {
		uint16_t *row = base + HC_DET_PITCH * (unsigned)r;
		for (int c = x0; c < 534; c++)
			row[c] = (r == y0 || r == y0 + 11 || c == x0 || c == 533) ? 0x2945u : 0x0841u;
	}
	/* 2x-scaled 3x5 glyphs (6x10 px, 8 px advance) */
	for (int k = 0; txt[k] && k < 6; k++) {
		const uint8_t *g = hud_f3x5[hud_glyph(txt[k])];
		int gx = x0 + 4 + k * 8;
		for (int gy = 0; gy < 5; gy++) {
			for (int bx = 0; bx < 3; bx++) {
				if ((g[gy] >> (2 - bx)) & 1) {
					uint16_t *r0 = base + HC_DET_PITCH * (unsigned)(y0 + 1 + gy * 2);
					uint16_t *r1 = r0 + HC_DET_PITCH;
					int px = gx + bx * 2;
					r0[px] = fg; r0[px + 1] = fg;
					r1[px] = fg; r1[px + 1] = fg;
				}
			}
		}
	}
}

static void hc_icons_hook(int d)
{
	hc_icons_orig(d);
	hc_detail_icons(d);
	hc_cue_countdown(d);
}

static int hc_cue_build_hook(int deck, short *n)
{
	int r = hc_cue_build_orig(deck, n);
	if (deck >= 0 && deck <= 1) hc_cues_apply(deck);
	return r;
}

static int hc_blit_hook(void *surf, int x, int y, unsigned id)
{
	if (hc_in_cue_layer && (id == 0x274u || id == 0x275u || (id >= 0x27eu && id <= 0x283u)))
		return 0;
	return hc_blit_orig(surf, x, y, id);
}

static void hc_cue_layer_hook(void)
{
	uint32_t deck = rd32(OV_VIEW);
	struct xdj_cue cues[8];
	uint32_t key = 0, len = 0;
	void *surf = NULL;
	unsigned ncue = 0, order[8], n = 0, i, a, b, k;
	int lx[8], next = 0, ours = 0;

	if (__atomic_load_n(&ext_set.hc_colors, __ATOMIC_ACQUIRE) && deck < 2u) {
		ncue = hc_copy_cues((int)deck, cues, &key);
		len = rd32(HC_TRACK_MS + 4u * deck);
		surf = (void *)(uintptr_t)rd32(HC_CUE_SURFS + 4u * deck);
		ours = ncue > 0 && len > 0 && surf != NULL;
	}
	if (ours && hc_imgs_key[deck] != key) hc_make_imgs(deck, key, cues, ncue);
	hc_in_cue_layer = ours;
	hc_cue_layer_orig();
	hc_in_cue_layer = 0;
	if (!ours) return;

	for (i = 0; i < ncue; i++)
		if (hc_imgs_ok[deck][i] && cues[i].ms <= len) order[n++] = i;
	for (a = 1; a < n; a++)
		for (b = a; b > 0 && cues[order[b]].ms < cues[order[b - 1]].ms; b--) {
			unsigned tmp = order[b];
			order[b] = order[b - 1];
			order[b - 1] = tmp;
		}
	for (k = 0; k < n; k++) {
		int x = (int)((uint64_t)cues[order[k]].ms * OV_W / len);
		lx[k] = x + 9 > next ? x + 9 : next;
		next = lx[k] + 8;
	}
	if (n && lx[n - 1] > OV_W - 8) {
		int edge = OV_W - 8, j;
		for (j = (int)n - 1; j >= 0 && lx[j] > edge; j--, edge -= 8) lx[j] = edge;
	}
	for (k = 0; k < n; k++) {
		unsigned idx = order[k];
		int x = (int)((uint64_t)cues[idx].ms * OV_W / len);
		unsigned id = HC_IMG_OURS + deck * 24u + idx * 3u;
		hc_blit_orig(surf, x + 1, 4, id);
		hc_blit_orig(surf, x + 1, 0x33, id + 1u);
	}
	for (k = 0; k < n; k++) {
		unsigned id = HC_IMG_OURS + deck * 24u + order[k] * 3u + 2u;
		hc_blit_orig(surf, lx[k], 1, id);
		hc_blit_orig(surf, lx[k], 0x31, id);
	}
}

/* Hot Cues E-H on SHIFT + Pads A-D (integrated into bj_pad_fn) */
static struct {
	volatile int active;
	pthread_t thread;
	void *pcm;
	int k;
	uint8_t rec[64];
} hc_ovr;
static uint8_t hc_eh_down[2][4];

static void *hc_getcue_hook(void *pcm, int id)
{
	if (hc_ovr.active && pcm == hc_ovr.pcm && id == hc_ovr.k &&
	    pthread_equal(pthread_self(), hc_ovr.thread))
		return hc_ovr.rec;
	return *(uint8_t **)((uint8_t *)pcm + 0xb4) + id * 64;
}

static int hc_find_eh(int d, unsigned hc, uint32_t *ms, uint32_t *end_ms)
{
	struct xdj_cue cues[8];
	unsigned n = hc_copy_cues(d, cues, NULL), i;
	for (i = 0; i < n; i++) {
		if (cues[i].hc == hc) {
			*ms = cues[i].ms;
			*end_ms = cues[i].end_ms;
			return cues[i].loop ? 2 : 1;
		}
	}
	return 0;
}

static uint8_t *hc_player(int d)
{
	uint32_t eng = rd32(BJ_ENGINE), players;
	if (!eng) return NULL;
	players = rd32(eng + BJ_ENG_PLAYERS);
	return players ? (uint8_t *)(uintptr_t)rd32(players + 4u * (uint32_t)d) : NULL;
}

static int hc_trigger_override(uint8_t *pi, int d, int pad, unsigned hc_num, int loops_only)
{
	uint32_t ms = 0, end = 0, start_s, end_s;
	int kind, k, r, allow_loop;
	uint8_t *p, *pcm, *recs;
	void *dj;
	if (!hc_eh_ok) return 0;
	kind = hc_find_eh(d, hc_num, &ms, &end);
	if (!kind || (int)rd32(HC_DECK_STATE(d)) != HC_STATE_LOADED) return 0;
	if (loops_only && !(kind == 2 && end > ms)) return 0;
	p = hc_player(d);
	pcm = p ? *(uint8_t **)(p + HC_P_PCM) : NULL;
	recs = pcm ? *(uint8_t **)(pcm + 0xb4) : NULL;
	if (!recs) return 0;
	k = pad + 1;
	memcpy(hc_ovr.rec, recs + k * 64, 64);
	start_s = (uint32_t)((double)ms * 44.1);
	allow_loop = __atomic_load_n(&ext_set.hc_loops, __ATOMIC_ACQUIRE);
	end_s = (kind == 2 && end > ms && allow_loop) ? (uint32_t)((double)end * 44.1) : 0xffffffffu;
	memcpy(hc_ovr.rec + 0x20, &start_s, 4);
	memcpy(hc_ovr.rec + 0x24, &end_s, 4);
	hc_ovr.rec[0x3e] = 1;
	hc_ovr.pcm = pcm;
	hc_ovr.k = k;
	hc_ovr.thread = pthread_self();
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	hc_ovr.active = 1;
	dj = *(void **)(pi + HC_PI_DJ);
	r = ((int (*)(void *, int, int, int, int))(uintptr_t)HC_PLAY_HOT_CUE)(dj, d, k, 1, 0);
	hc_ovr.active = 0;
	note("hotcue: deck %d cue %c (%s) @ %u ms -> %d", d + 1, (int)('A' + hc_num - 1u),
	     end_s != 0xffffffffu ? "loop" : "cue", ms, r);
	return 1;
}

static void hc_eh_release(uint8_t *pi, int d, int pad)
{
	void *dj = *(void **)(pi + HC_PI_DJ);
	if (((int (*)(void *, int))(uintptr_t)HC_SLIP_ON)(dj, d) &&
	    ((int (*)(void *, int))(uintptr_t)HC_SLIP_HOT)(dj, d)) {
		uint8_t *p = hc_player(d);
		hc_ovr.pcm = p ? *(uint8_t **)(p + HC_P_PCM) : NULL;
		hc_ovr.k = pad + 1;
		hc_ovr.thread = pthread_self();
		__atomic_thread_fence(__ATOMIC_SEQ_CST);
		hc_ovr.active = 1;
		((void (*)(void *, int))(uintptr_t)HC_EXIT_SLIP)(dj, d);
		hc_ovr.active = 0;
	}
}

/* Called from bj_pad_fn when deck d is not in beat jump subpage. Handles Hot Cues E-H (SHIFT+A-D)
 * and Hot Cue Loops on A-D when HOT CUE LOOPS is enabled. Returns 1 if consumed, -1 for rbp. */
static int hc_eh_pad(uint8_t *obj, const uint8_t *ev, int d, int pad, int type, int mode)
{
	int shift = (obj[BJ_OBJ_SHIFT] != 0) || ((ev[BJ_EV_TYPE] & 0x10) != 0);
	if (pad < 0 || pad > 3 || d < 0 || d > 1) return -1;
	if (type != BJ_EV_PRESS && hc_eh_down[d][pad]) {
		if (type == BJ_EV_RELEASE) {
			hc_eh_down[d][pad] = 0;
			hc_eh_release(obj, d, pad);
		}
		return 1;
	}
	if (type == BJ_EV_PRESS && shift && (mode == 0 || mode == 1) &&
	    __atomic_load_n(&ext_set.hc_eh, __ATOMIC_ACQUIRE) &&
	    hc_trigger_override(obj, d, pad, 5u + (unsigned)pad, 0)) {
		hc_eh_down[d][pad] = 1;
		return 1;
	}
	if (type == BJ_EV_PRESS && !shift && mode == 0 &&
	    __atomic_load_n(&ext_set.hc_loops, __ATOMIC_ACQUIRE) &&
	    hc_trigger_override(obj, d, pad, 1u + (unsigned)pad, 1)) {
		hc_eh_down[d][pad] = 1;
		return 1;
	}
	return -1;
}

static void hc_install(void)
{
	hc_img_lookup_orig = (hc_img_lookup_fn)xdj_detour(HC_IMG_LOOKUP, HC_IMG_LOOKUP_W0, HC_IMG_LOOKUP_W1,
							  (void *)hc_img_lookup_hook);
	if (wave_ok) {
		hc_cue_build_orig = (hc_cue_build_fn)xdj_detour(HC_CUE_BUILD, HC_CUE_BUILD_W0, HC_CUE_BUILD_W1,
								(void *)hc_cue_build_hook);
		hc_icons_orig = (hc_icons_fn)xdj_detour(HC_ICONS_FN, HC_ICONS_W0, HC_ICONS_W1, (void *)hc_icons_hook);
		if (hc_img_lookup_orig)
			hc_blit_orig = (hc_blit_fn)xdj_detour(HC_IMG_BLIT, HC_IMG_BLIT_W0, HC_IMG_BLIT_W1,
							      (void *)hc_blit_hook);
		if (hc_blit_orig)
			hc_cue_layer_orig = (hc_cue_layer_fn)xdj_detour(HC_CUE_LAYER, HC_CUE_LAYER_W0, HC_CUE_LAYER_W1,
									(void *)hc_cue_layer_hook);
		hc_ok = hc_icons_orig != NULL || hc_cue_layer_orig != NULL;
	}
	if (bj_ok && wave_ok && xdj_patch32(HC_GETCUE_SLOT, HC_GETCUE_STOCK, (uint32_t)(uintptr_t)hc_getcue_hook))
		hc_eh_ok = 1;
	boot_note("hotcue: img=%d detail=%d ov=%d eh=%d", hc_img_lookup_orig != NULL,
		  hc_icons_orig != NULL, hc_cue_layer_orig != NULL, hc_eh_ok);
}

/* ---------- 6. Safe userspace exFAT USB auto-mount watcher (zero rootfs edits) ---------- */
enum { EXF_IDLE = 0, EXF_WAIT = 1, EXF_DONE = 2, EXF_MOUNTED = 3 };
struct exfat_slot {
	char disk[16];
	char part[16];
	char mp[64];
	uint64_t seen_us;
	int state;
};
static struct exfat_slot exf_slots[2];

static int exf_is_mounted(const char *needle)
{
	char buf[8192], pat[96];
	int fd = real_open("/proc/mounts", O_RDONLY);
	ssize_t n;
	if (fd < 0) return 0;
	n = real_read(fd, buf, sizeof buf - 1);
	real_close(fd);
	if (n <= 0) return 0;
	buf[n] = '\0';
	snprintf(pat, sizeof pat, "%s ", needle);
	return strstr(buf, pat) != NULL;
}

enum { EXF_FS_NONE = 0, EXF_FS_EXFAT = 1, EXF_FS_NTFS = 2 };

static int exf_probe_fs(const char *devpath)
{
	uint8_t sec[512];
	int fd = real_open(devpath, O_RDONLY);
	ssize_t n;
	if (fd < 0) return EXF_FS_NONE;
	n = real_read(fd, sec, sizeof sec);
	real_close(fd);
	if (n != (ssize_t)sizeof sec) return EXF_FS_NONE;
	if (memcmp(sec + 3, "EXFAT   ", 8) == 0) return EXF_FS_EXFAT;
	if (memcmp(sec + 3, "NTFS    ", 8) == 0) return EXF_FS_NTFS;
	return EXF_FS_NONE;
}

/* Fork + exec with strict bounded timeout (Core 0, nice 19, closes all inherited FDs). */
static int exf_run_cmd(const char *bin, char *const argv[], unsigned timeout_ms)
{
	pid_t p = fork();
	unsigned waited = 0;
	if (p < 0) return -1;
	if (p == 0) {
		cpu_set_t cpus;
		int fd, devnull;
		CPU_ZERO(&cpus);
		CPU_SET(0, &cpus);
		sched_setaffinity(0, sizeof cpus, &cpus);
		setpriority(PRIO_PROCESS, 0, 19);
		devnull = real_open("/dev/null", O_RDWR);
		if (devnull >= 0) {
			dup2(devnull, 0);
			dup2(devnull, 1);
			dup2(devnull, 2);
		}
		char *const envp[] = {
			"PATH=/sbin:/usr/sbin:/bin:/usr/bin",
			NULL
		};
		for (fd = 3; fd < 1024; fd++) real_close(fd);
		execve(bin, argv, envp);
		_exit(127);
	}
	while (waited < timeout_ms) {
		int st = 0;
		pid_t r = waitpid(p, &st, WNOHANG);
		if (r == p) return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
		if (r < 0) return -1;
		sleep_ms(50);
		waited += 50;
	}
	kill(p, SIGKILL);
	waitpid(p, NULL, 0);
	return -1;
}

/* Notify rbp's UsbMountManager via /proc/udev_usb<slot> in a 5-second bounded child. */
static void exf_notify_rbp(int slot_num, const char *mp)
{
	char ppath[32], msg[96];
	pid_t p;
	snprintf(ppath, sizeof ppath, "/proc/udev_usb%d", slot_num);
	snprintf(msg, sizeof msg, "mount %s", mp);
	p = fork();
	if (p == 0) {
		int fd;
		alarm(5);
		fd = real_open(ppath, O_WRONLY);
		if (fd >= 0) {
			real_write(fd, msg, strlen(msg));
			real_close(fd);
		}
		_exit(0);
	}
	if (p > 0) {
		unsigned w = 0;
		while (w < 6000) {
			if (waitpid(p, NULL, WNOHANG) != 0) return;
			sleep_ms(50);
			w += 50;
		}
		kill(p, SIGKILL);
		waitpid(p, NULL, 0);
	}
}

/* Identify which front USB slot (1 = usb1/2-1.2, 2 = usb2/2-1.1) owns /sys/block/<disk>. */
static int exf_disk_slot(const char *disk)
{
	char sysp[64], linkb[256];
	ssize_t n;
	snprintf(sysp, sizeof sysp, "/sys/block/%s/device", disk);
	n = readlink(sysp, linkb, sizeof linkb - 1);
	if (n <= 0) {
		snprintf(sysp, sizeof sysp, "/sys/block/%s", disk);
		n = readlink(sysp, linkb, sizeof linkb - 1);
	}
	if (n <= 0) return 0;
	linkb[n] = '\0';
	if (strstr(linkb, "2-1.2")) return 1;
	if (strstr(linkb, "2-1.1")) return 2;
	return 0;
}

static void exf_pick_part(const char *disk, char out[16])
{
	int p;
	for (p = 1; p <= 4; p++) {
		char sp[64];
		snprintf(sp, sizeof sp, "/sys/block/%s/%s%d", disk, disk, p);
		if (access(sp, F_OK) == 0) {
			snprintf(out, 16, "%s%d", disk, p);
			return;
		}
	}
	snprintf(out, 16, "%s", disk);
}

static void exf_try_mount(int idx, int want_exfat, int want_ntfs)
{
	struct exfat_slot *s = &exf_slots[idx];
	int slot_num = idx + 1;
	int fs;
	char devp[32], usbdir[32];
	char *argv_mod[] = { "/sbin/modprobe", "fuse", NULL };
	char *argv_mnt[6];

	snprintf(devp, sizeof devp, "/dev/%s", s->part);
	snprintf(usbdir, sizeof usbdir, "/media/usb%d", slot_num);
	snprintf(s->mp, sizeof s->mp, "/media/usb%d/%s", slot_num, s->part);

	/* If stock udev already mounted this device (FAT32/HFS+), leave it completely alone. */
	if (exf_is_mounted(devp) || exf_is_mounted(s->mp)) {
		s->state = EXF_DONE;
		return;
	}
	fs = exf_probe_fs(devp);
	if (fs == EXF_FS_EXFAT && want_exfat) {
		if (access(EXFAT_BIN, X_OK) != 0) {
			note("exfat: %s missing", EXFAT_BIN);
			s->state = EXF_DONE;
			return;
		}
		if (access("/dev/fuse", F_OK) != 0) exf_run_cmd("/sbin/modprobe", argv_mod, 3000);
		mkdir(usbdir, 0755);
		mkdir(s->mp, 0755);
		argv_mnt[0] = EXFAT_BIN;
		argv_mnt[1] = "-o";
		argv_mnt[2] = "umask=0,noatime";
		argv_mnt[3] = devp;
		argv_mnt[4] = s->mp;
		argv_mnt[5] = NULL;
		if (exf_run_cmd(EXFAT_BIN, argv_mnt, 8000) == 0 && exf_is_mounted(s->mp)) {
			s->state = EXF_MOUNTED;
			note("exfat: mounted %s at %s", devp, s->mp);
			exf_notify_rbp(slot_num, s->mp);
		} else {
			note("exfat: failed to mount %s", devp);
			s->state = EXF_DONE;
		}
		return;
	}
	if (fs == EXF_FS_NTFS && want_ntfs > 0) {
		int mounted = 0;
		const char *mode_used = want_ntfs == 2 ? "rw" : "ro";
		if (access(NTFS_BIN, X_OK) != 0) {
			note("ntfs: %s missing", NTFS_BIN);
			s->state = EXF_DONE;
			return;
		}
		if (access("/dev/fuse", F_OK) != 0) exf_run_cmd("/sbin/modprobe", argv_mod, 3000);
		mkdir(usbdir, 0755);
		mkdir(s->mp, 0755);
		argv_mnt[0] = NTFS_BIN;
		argv_mnt[1] = "-o";
		argv_mnt[2] = want_ntfs == 2 ? "rw,noatime,umask=0" : "ro,noatime,umask=0";
		argv_mnt[3] = devp;
		argv_mnt[4] = s->mp;
		argv_mnt[5] = NULL;
		if (exf_run_cmd(NTFS_BIN, argv_mnt, 10000) == 0 && exf_is_mounted(s->mp)) {
			mounted = 1;
		} else if (want_ntfs == 2) {
			/* Safe club fallback: if RW fails (dirty/hibernated Windows volume), mount Read-Only so tracks still play. */
			argv_mnt[2] = "ro,noatime,umask=0";
			if (exf_run_cmd(NTFS_BIN, argv_mnt, 10000) == 0 && exf_is_mounted(s->mp)) {
				mounted = 1;
				mode_used = "ro (fallback)";
			}
		}
		if (mounted) {
			s->state = EXF_MOUNTED;
			note("ntfs: mounted %s at %s (%s)", devp, s->mp, mode_used);
			exf_notify_rbp(slot_num, s->mp);
		} else {
			note("ntfs: failed to mount %s", devp);
			s->state = EXF_DONE;
		}
		return;
	}
	s->state = EXF_DONE;
}

/* ---------- 7. Virtual USB Library Auto-Converter (VDJ / Engine DJ / RB Plus) ---------- */
struct vlib_slot {
	int state;		/* 0=idle, 1=native, 2=virtual active, 3=failed/none */
	char mp[64];
	char vdir[48];
	char desc[48];
	int cfg_sig;
};
static struct vlib_slot vlib_slots[2];
static pthread_mutex_t vlib_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile int vlib_any_active;

/* Transparent path remap: redirects ONLY PIONEER/rekordbox/export.pdb and PIONEER/USBANLZ/...
 * for USB slots with an active /tmp virtual library. Zero overhead when inactive; never touches audio files. */
static const char *vlib_remap(const char *path, char *buf, size_t cap)
{
	int i;
	if (!__atomic_load_n(&vlib_any_active, __ATOMIC_ACQUIRE) || !path || strncmp(path, "/media/usb", 10) != 0)
		return path;
	for (i = 0; i < 2; i++) {
		char mp[64], vdir[48];
		size_t mpl;
		const char *sub;
		if (vlib_slots[i].state != 2) continue;
		pthread_mutex_lock(&vlib_lock);
		if (vlib_slots[i].state != 2) { pthread_mutex_unlock(&vlib_lock); continue; }
		snprintf(mp, sizeof mp, "%s", vlib_slots[i].mp);
		snprintf(vdir, sizeof vdir, "%s", vlib_slots[i].vdir);
		pthread_mutex_unlock(&vlib_lock);
		mpl = strlen(mp);
		if (!mpl || strncmp(path, mp, mpl) != 0 || path[mpl] != '/') continue;
		sub = path + mpl;
		if (strncasecmp(sub, "/PIONEER/rekordbox/export.pdb", 29) == 0 ||
		    strncasecmp(sub, "/PIONEER/rekordbox", 18) == 0 ||
		    strncasecmp(sub, "/PIONEER/USBANLZ", 16) == 0 ||
		    strcasecmp(sub, "/PIONEER") == 0) {
			snprintf(buf, cap, "%s%s", vdir, sub);
			if (real_access ? (real_access(buf, F_OK) == 0) : (access(buf, F_OK) == 0))
				return buf;
		}
	}
	return path;
}

static void vlib_status_str(int idx, char *out, size_t cap)
{
	if (idx < 0 || idx > 1) { snprintf(out, cap, "None"); return; }
	pthread_mutex_lock(&vlib_lock);
	if (vlib_slots[idx].desc[0]) snprintf(out, cap, "%s", vlib_slots[idx].desc);
	else snprintf(out, cap, "Empty");
	pthread_mutex_unlock(&vlib_lock);
}

static void vlib_rm_tree(const char *dir)
{
	char *argv[] = { "/bin/rm", "-rf", (char *)dir, NULL };
	exf_run_cmd("/bin/rm", argv, 4000);
}

static int vlib_find_mount(int slot_num, char out[64])
{
	char base[32];
	DIR *d;
	struct dirent *de;
	snprintf(base, sizeof base, "/media/usb%d", slot_num);
	d = real_opendir ? real_opendir(base) : opendir(base);
	if (!d) return 0;
	while ((de = readdir(d)) != NULL) {
		char cand[64];
		if (de->d_name[0] == '.') continue;
		snprintf(cand, sizeof cand, "%s/%s", base, de->d_name);
		if (exf_is_mounted(cand)) {
			snprintf(out, 64, "%s", cand);
			closedir(d);
			return 1;
		}
	}
	closedir(d);
	return 0;
}

static void vlib_poll(void)
{
	int want_vdj = __atomic_load_n(&ext_set.vdj_usb, __ATOMIC_ACQUIRE);
	int want_eng = __atomic_load_n(&ext_set.enginedj_usb, __ATOMIC_ACQUIRE);
	int want_rbp = __atomic_load_n(&ext_set.rbplus_usb, __ATOMIC_ACQUIRE);
	int cfg_sig = (want_vdj ? 1 : 0) | (want_eng ? 2 : 0) | (want_rbp ? 4 : 0);
	int idx;

	for (idx = 0; idx < 2; idx++) {
		char mp[64] = "";
		int has_mp = vlib_find_mount(idx + 1, mp);
		struct vlib_slot *vs = &vlib_slots[idx];

		if (!has_mp) {
			if (vs->state != 0) {
				char old_vdir[48] = "";
				pthread_mutex_lock(&vlib_lock);
				snprintf(old_vdir, sizeof old_vdir, "%s", vs->vdir);
				memset(vs, 0, sizeof *vs);
				__atomic_store_n(&vlib_any_active, (vlib_slots[0].state == 2 || vlib_slots[1].state == 2) ? 1 : 0, __ATOMIC_RELEASE);
				pthread_mutex_unlock(&vlib_lock);
				if (old_vdir[0]) vlib_rm_tree(old_vdir);
			}
			continue;
		}
		if (vs->state != 0 && strcmp(vs->mp, mp) == 0 && vs->cfg_sig == cfg_sig)
			continue;

		/* New stick or settings toggled: inspect native rekordbox first */
		{
			char pcheck[128], vdir[48];
			const char *mode = NULL;
			snprintf(pcheck, sizeof pcheck, "%s/PIONEER/rekordbox/export.pdb", mp);
			if ((real_access ? real_access(pcheck, R_OK) : access(pcheck, R_OK)) == 0) {
				pthread_mutex_lock(&vlib_lock);
				snprintf(vs->mp, sizeof vs->mp, "%s", mp);
				vs->state = 1;
				vs->cfg_sig = cfg_sig;
				snprintf(vs->desc, sizeof vs->desc, "Native rekordbox");
				__atomic_store_n(&vlib_any_active, (vlib_slots[0].state == 2 || vlib_slots[1].state == 2) ? 1 : 0, __ATOMIC_RELEASE);
				pthread_mutex_unlock(&vlib_lock);
				continue;
			}
			if (want_rbp) {
				snprintf(pcheck, sizeof pcheck, "%s/PIONEER/rekordbox/exportLibrary.db", mp);
				if ((real_access ? real_access(pcheck, R_OK) : access(pcheck, R_OK)) == 0) mode = "rbplus";
			}
			if (!mode && want_eng) {
				snprintf(pcheck, sizeof pcheck, "%s/Engine Library/Database2/m.db", mp);
				if ((real_access ? real_access(pcheck, R_OK) : access(pcheck, R_OK)) == 0) mode = "engine";
			}
			if (!mode && want_vdj) {
				snprintf(pcheck, sizeof pcheck, "%s/VirtualDJ/database.xml", mp);
				if ((real_access ? real_access(pcheck, R_OK) : access(pcheck, R_OK)) == 0) mode = "vdj";
				else {
					snprintf(pcheck, sizeof pcheck, "%s/database.xml", mp);
					if ((real_access ? real_access(pcheck, R_OK) : access(pcheck, R_OK)) == 0) mode = "vdj";
				}
			}
			if (!mode || !libconv_ok) {
				pthread_mutex_lock(&vlib_lock);
				snprintf(vs->mp, sizeof vs->mp, "%s", mp);
				vs->state = 3;
				vs->cfg_sig = cfg_sig;
				snprintf(vs->desc, sizeof vs->desc, "Mounted (folder mode)");
				__atomic_store_n(&vlib_any_active, (vlib_slots[0].state == 2 || vlib_slots[1].state == 2) ? 1 : 0, __ATOMIC_RELEASE);
				pthread_mutex_unlock(&vlib_lock);
				continue;
			}

			snprintf(vdir, sizeof vdir, "/tmp/xdjlib/usb%d", idx + 1);
			vlib_rm_tree(vdir);
			mkdir("/tmp/xdjlib", 0755);
			mkdir(vdir, 0755);
			char *argv_c[] = { LIBCONV_BIN, (char *)mode, mp, vdir, NULL };
			if (exf_run_cmd(LIBCONV_BIN, argv_c, 25000) == 0) {
				char rdy[64], mname[16] = "";
				unsigned ntrk = 0, npl = 0;
				snprintf(rdy, sizeof rdy, "%s/.ready", vdir);
				int fd = real_open(rdy, O_RDONLY);
				if (fd >= 0) {
					char rb[64] = "";
					ssize_t rn = real_read(fd, rb, sizeof rb - 1);
					real_close(fd);
					if (rn > 0) sscanf(rb, "%15s %u %u", mname, &ntrk, &npl);
				}
				pthread_mutex_lock(&vlib_lock);
				snprintf(vs->mp, sizeof vs->mp, "%s", mp);
				snprintf(vs->vdir, sizeof vs->vdir, "%s", vdir);
				vs->state = 2;
				vs->cfg_sig = cfg_sig;
				snprintf(vs->desc, sizeof vs->desc, "%s (%u trk, %u pl)",
					 strcmp(mode, "rbplus") == 0 ? "RB Plus" :
					 strcmp(mode, "engine") == 0 ? "Engine DJ" : "Virtual DJ", ntrk, npl);
				__atomic_store_n(&vlib_any_active, 1, __ATOMIC_RELEASE);
				pthread_mutex_unlock(&vlib_lock);
				note("vlib: usb%d converted %s (%u tracks, %u playlists)", idx + 1, mode, ntrk, npl);
				exf_notify_rbp(idx + 1, mp);
			} else {
				vlib_rm_tree(vdir);
				pthread_mutex_lock(&vlib_lock);
				snprintf(vs->mp, sizeof vs->mp, "%s", mp);
				vs->state = 3;
				vs->cfg_sig = cfg_sig;
				snprintf(vs->desc, sizeof vs->desc, "Convert failed (%s)", mode);
				pthread_mutex_unlock(&vlib_lock);
				note("vlib: usb%d convert %s failed", idx + 1, mode);
			}
		}
	}
}

static void *exfat_thread(void *unused)
{
	cpu_set_t cpus;
	int last_cfg = -1;
	(void)unused;
	prctl(PR_SET_NAME, "xdjmod_usbfs", 0, 0, 0);
	setpriority(PRIO_PROCESS, (id_t)gettid_(), 19);
	CPU_ZERO(&cpus);
	CPU_SET(0, &cpus);
	sched_setaffinity(0, sizeof cpus, &cpus);
	for (;;) {
		char found_disk[2][16] = { "", "" };
		DIR *d;
		struct dirent *de;
		int idx, want_exfat, want_ntfs, cfg;
		uint64_t t;

		sleep_ms(500);
		t = now_us();
		if (t - t0_us >= 8000000u) vlib_poll();

		want_exfat = __atomic_load_n(&ext_set.exfat_usb, __ATOMIC_ACQUIRE);
		want_ntfs = __atomic_load_n(&ext_set.ntfs_usb, __ATOMIC_ACQUIRE);
		cfg = (want_exfat ? 1 : 0) | ((want_ntfs & 3) << 1);
		if (cfg != last_cfg) {
			for (idx = 0; idx < 2; idx++)
				if (exf_slots[idx].state == EXF_DONE) exf_slots[idx].state = EXF_IDLE;
			last_cfg = cfg;
		}
		if (!want_exfat && !want_ntfs) {
			for (idx = 0; idx < 2; idx++) {
				struct exfat_slot *s = &exf_slots[idx];
				if (s->state == EXF_MOUNTED && s->disk[0]) {
					char sp[48];
					snprintf(sp, sizeof sp, "/sys/block/%s", s->disk);
					if (access(sp, F_OK) != 0) {
						if (s->mp[0] && exf_is_mounted(s->mp)) umount2(s->mp, MNT_DETACH);
						memset(s, 0, sizeof *s);
					}
				}
			}
			continue;
		}
		if (t - t0_us < 8000000u) continue;

		d = real_opendir ? real_opendir("/sys/block") : opendir("/sys/block");
		if (d) {
			while ((de = readdir(d))) {
				int sl;
				if (strncmp(de->d_name, "sd", 2) != 0) continue;
				sl = exf_disk_slot(de->d_name);
				if (sl == 1 || sl == 2) snprintf(found_disk[sl - 1], 16, "%s", de->d_name);
			}
			closedir(d);
		}

		for (idx = 0; idx < 2; idx++) {
			struct exfat_slot *s = &exf_slots[idx];
			if (!found_disk[idx][0]) {
				if (s->state == EXF_MOUNTED && s->mp[0] && exf_is_mounted(s->mp)) {
					umount2(s->mp, MNT_DETACH);
					note("usbfs: detached hot-pulled %s", s->mp);
				}
				memset(s, 0, sizeof *s);
				continue;
			}
			if (s->state == EXF_IDLE || strcmp(s->disk, found_disk[idx]) != 0) {
				if (s->state == EXF_MOUNTED && s->mp[0] && exf_is_mounted(s->mp))
					umount2(s->mp, MNT_DETACH);
				memset(s, 0, sizeof *s);
				snprintf(s->disk, sizeof s->disk, "%s", found_disk[idx]);
				s->seen_us = t;
				s->state = EXF_WAIT;
				continue;
			}
			if (s->state == EXF_WAIT && t - s->seen_us >= 400000u) {
				exf_pick_part(s->disk, s->part);
				exf_try_mount(idx, want_exfat, want_ntfs);
			}
		}
	}
	return NULL;
}

static void ext_install_all(void)
{
	fps_timers_install();
	folders_install();
	wav_flac_install();
	keys_install();
	hc_install();
	exfat_ok = access(EXFAT_BIN, X_OK) == 0;
	ntfs_ok = access(NTFS_BIN, X_OK) == 0;
	libconv_ok = access(LIBCONV_BIN, X_OK) == 0;
	boot_note("usbfs: exfat=%d(%s) ntfs=%d(%s) libconv=%d; club limiter=%s", exfat_ok, ext_set.exfat_usb ? "on" : "off",
		  ntfs_ok, ext_set.ntfs_usb == 2 ? "rw" : ext_set.ntfs_usb == 1 ? "ro" : "off", libconv_ok,
		  ext_set.club_limiter ? "safe" : "off");
}

#endif
