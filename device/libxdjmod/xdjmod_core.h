/*
 * libxdjmod core: the parts that do not depend on Linux or on being inside
 * rbp, so they can be unit-tested on a computer.
 *
 * - peak metering of interleaved PCM buffers (audio thread, allocation-free)
 * - a seqlock for passing small structs between threads
 * - a lock-free multi-producer event ring (drops when full, never blocks)
 * - text formatting of events (log thread only)
 */
#ifndef XDJMOD_CORE_H
#define XDJMOD_CORE_H

#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

/* ---------- ALSA format codes (snd_pcm_format_t) ---------- */
enum {
	FMT_S16_LE = 2,
	FMT_S24_LE = 6,		/* 24 bit in the low 3 bytes of a 32-bit word */
	FMT_S32_LE = 10,
	FMT_FLOAT_LE = 14,
	FMT_S24_3LE = 32,	/* packed 3 bytes */
};

static inline const char *fmt_name(int fmt)
{
	switch (fmt) {
	case FMT_S16_LE: return "S16_LE";
	case FMT_S24_LE: return "S24_LE";
	case FMT_S32_LE: return "S32_LE";
	case FMT_FLOAT_LE: return "FLOAT_LE";
	case FMT_S24_3LE: return "S24_3LE";
	default: return "?";
	}
}

/* ---------- peak metering ---------- */

#define MAX_CH 8

/* ---------- seqlock (one writer, one reader, writer never waits) ---------- */

static inline void seq_publish(volatile uint32_t *seq, void *dst, const void *src, size_t n)
{
	uint32_t s = __atomic_load_n(seq, __ATOMIC_RELAXED);
	__atomic_store_n(seq, s + 1, __ATOMIC_RELAXED);
	__atomic_thread_fence(__ATOMIC_RELEASE);
	memcpy(dst, src, n);
	__atomic_thread_fence(__ATOMIC_RELEASE);
	__atomic_store_n(seq, s + 2, __ATOMIC_RELAXED);
}

/* Returns 1 and the sequence number on a consistent copy, 0 if the writer kept interfering. */
static inline int seq_read(volatile uint32_t *seq, void *dst, const void *src, size_t n, uint32_t *out_seq)
{
	int tries;
	for (tries = 0; tries < 8; tries++) {
		uint32_t a = __atomic_load_n(seq, __ATOMIC_ACQUIRE);
		if (a & 1)
			continue;
		memcpy(dst, src, n);
		__atomic_thread_fence(__ATOMIC_ACQUIRE);
		if (__atomic_load_n(seq, __ATOMIC_RELAXED) == a) {
			*out_seq = a;
			return 1;
		}
	}
	return 0;
}

/* ---------- event ring (many producers, one consumer) ----------
 *
 * Bounded queue with a sequence number per slot (D. Vyukov's MPMC design, used
 * here with one consumer). A slot belongs to exactly one producer from the
 * moment its claim succeeds, even if that producer is preempted before
 * committing. Producers never wait: a full ring drops the event and counts it.
 * ev_ring_init() must run before the first claim.
 */

#define EV_SLOTS 512		/* power of two */
#define EV_DATA 132

enum ev_type {
	EV_NOTE = 1,
	EV_OPEN,		/* a = fd, b = class, d = path */
	EV_PCM_OPEN,		/* a = slot, b = stream, c = result, e = mode, d = name */
	EV_PCM_HW,		/* a = slot, c = result, d = struct pcm_hw */
	EV_PCM_PREPARE,		/* a = slot, c = result */
	EV_PCM_CLOSE,		/* a = slot, c = result */
	EV_PCM_ERR,		/* a = slot, b = stream, c = result, e = frames requested */
	EV_I2C_WRITE,		/* a = fd, c = result, d = bytes written */
	EV_I2C_READ,		/* a = fd, c = result, d = bytes read */
	EV_I2C_ADDR,		/* a = fd, b = ioctl cmd, c = result, e = address */
	EV_I2C_RDWR,		/* a = fd, b = number of msgs, c = result, d = packed msgs */
	EV_I2C_SMBUS,		/* a = fd, b = rw<<8|command, c = result, e = size, d = data */
	EV_I2C_IOCTL,		/* a = fd, b = cmd, c = result, e = arg */
	EV_SPI_TX,		/* a = multi<<8|part, b = part_num, len = bytes, d = frame */
	EV_SPI_RX,		/* len = bytes, d = frame */
	EV_SPI_WRITE,		/* c = result, d = bytes */
	EV_SPI_IOCTL,		/* b = cmd, c = result, e = value */
	EV_HID_IN,		/* a = fd, d = report */
	EV_HID_OUT,		/* a = fd, d = report */
};

struct ev {
	uint32_t seq;		/* ring bookkeeping, see ev_claim/ev_take */
	uint16_t type;
	uint16_t len;		/* bytes used in d */
	uint32_t a, b, e;
	int32_t c;
	int32_t tid;
	uint64_t t_us;
	uint8_t d[EV_DATA];
};

struct ev_ring {
	struct ev slot[EV_SLOTS];
	uint32_t head;		/* next position to claim (producers) */
	uint32_t tail;		/* next position to read (consumer) */
	uint32_t dropped;
};

static inline void ev_ring_init(struct ev_ring *r)
{
	uint32_t i;
	for (i = 0; i < EV_SLOTS; i++)
		__atomic_store_n(&r->slot[i].seq, i, __ATOMIC_RELAXED);
	r->head = r->tail = r->dropped = 0;
	__atomic_thread_fence(__ATOMIC_RELEASE);
}

/* Claim a slot or return NULL (ring full). Never blocks. */
static inline struct ev *ev_claim(struct ev_ring *r)
{
	uint32_t pos = __atomic_load_n(&r->head, __ATOMIC_RELAXED);
	for (;;) {
		struct ev *e = &r->slot[pos % EV_SLOTS];
		uint32_t seq = __atomic_load_n(&e->seq, __ATOMIC_ACQUIRE);
		int32_t dif = (int32_t)(seq - pos);
		if (dif == 0) {
			/* free for this lap: take it if nobody else advanced head */
			if (__atomic_compare_exchange_n(&r->head, &pos, pos + 1, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
				e->len = 0;
				e->a = e->b = e->e = 0;
				e->c = 0;
				return e;
			}
			/* pos was reloaded by the failed CAS */
		} else if (dif < 0) {
			/* still holds an event from the previous lap: full */
			__atomic_fetch_add(&r->dropped, 1, __ATOMIC_RELAXED);
			return NULL;
		} else {
			pos = __atomic_load_n(&r->head, __ATOMIC_RELAXED);
		}
	}
}

static inline void ev_commit(struct ev *e)
{
	/* the claim position is seq; publish it as readable (seq + 1) */
	__atomic_store_n(&e->seq, __atomic_load_n(&e->seq, __ATOMIC_RELAXED) + 1, __ATOMIC_RELEASE);
}

/* Copy the next committed event into *out. Returns 0 when nothing is ready. */
static inline int ev_take(struct ev_ring *r, struct ev *out)
{
	uint32_t pos = r->tail;
	struct ev *e = &r->slot[pos % EV_SLOTS];
	if (__atomic_load_n(&e->seq, __ATOMIC_ACQUIRE) != pos + 1)
		return 0;
	memcpy(out, e, sizeof(*out));
	/* free it for the producer one lap ahead */
	__atomic_store_n(&e->seq, pos + EV_SLOTS, __ATOMIC_RELEASE);
	r->tail = pos + 1;
	return 1;
}

/* ---------- per-stream statistics ---------- */

struct pcm_acc {
	uint32_t calls;
	uint32_t frames;
	uint32_t xruns;		/* -EPIPE */
	uint32_t errors;	/* other negative results */
	uint32_t short_io;	/* fewer frames than requested */
	uint32_t int_min, int_max;	/* µs between call entries */
	uint64_t int_sum;
	uint32_t int_n;
	uint32_t in_max;	/* µs spent inside the ALSA call */
	uint64_t in_sum;
	uint32_t peak[MAX_CH];
};


struct pcm_hw {
	int32_t format;
	uint32_t channels, rate;
	uint32_t period, buffer;
};

/* ---------- text formatting (log thread) ---------- */

static inline int hex_bytes(char *out, size_t n, const uint8_t *d, unsigned len)
{
	size_t o = 0;
	unsigned i;
	for (i = 0; i < len && o + 3 < n; i++)
		o += (size_t)snprintf(out + o, n - o, "%02x", d[i]);
	if (o < n) out[o] = 0;
	return (int)o;
}

/*
 * Changed bytes of a panel frame relative to the previous logged one:
 * "off:old>new off:old>new". Returns the number of changed bytes.
 */
static inline unsigned frame_diff(char *out, size_t n, const uint8_t *prev, const uint8_t *cur, unsigned len)
{
	size_t o = 0;
	unsigned i, changed = 0;
	out[0] = 0;
	for (i = 0; i < len; i++) {
		if (prev[i] == cur[i])
			continue;
		changed++;
		if (o + 16 < n)
			o += (size_t)snprintf(out + o, n - o, "%s%u:%02x>%02x", o ? " " : "", i, prev[i], cur[i]);
	}
	return changed;
}


/* ---------- panel: headphone cue mode switch ----------
 * Input frames (read() on /dev/subucom_spi1.0, 100 bytes): SHIFT deck 1 = byte 18 bit 0x01,
 * CUE CH1 = byte 91 bit 0x02, CUE CH2 = byte 91 bit 0x01. rbp checks a CRC in bytes 98/99, so input
 * frames are never edited: a hidden press is replaced by the last frame passed on unchanged.
 * LED frames (SUBUCOM_IOC_MESSAGE, multi 0 part 0): CUE CH1 LED = byte 10 bit 0x20, CUE CH2 LED =
 * byte 10 bit 0x10; CRC-16/X-25 over bytes 0..19 with each 32-bit word byte-swapped, little-endian
 * in bytes 22/23. */
#define PANEL_TX_MIN_LEN	24
#define PANEL_TX_CUE_BYTE	10
#define PANEL_TX_CUE1_BIT	0x20
#define PANEL_TX_CUE2_BIT	0x10
#define HP_BLINK_US		333333u	/* 3 blinks per second */

/* Cue modes, also the Utility menu's value order: NORMAL = Pioneer's blend, SPLIT = Pioneer's built-in split
 * (always split), SPLIT STEREO = PX5/A&H style (split only while a channel is cued, else master in stereo). */
enum { HP_NORMAL = 0, HP_SPLIT = 1, HP_SPLIT_STEREO = 2 };

static inline uint16_t panel_tx_crc(const uint8_t *f)
{
	uint16_t c = 0xffff;
	int i, k;
	for (i = 0; i < 20; i++) {
		c ^= f[(i & ~3) + 3 - (i & 3)];	/* bytes of each 32-bit word in reverse order */
		for (k = 0; k < 8; k++)
			c = (c & 1) ? (uint16_t)((c >> 1) ^ 0x8408) : (uint16_t)(c >> 1);
	}
	return (uint16_t)~c;
}

static inline void panel_tx_seal(uint8_t *f)
{
	uint16_t c = panel_tx_crc(f);
	f[22] = (uint8_t)c;
	f[23] = (uint8_t)(c >> 8);
}

/* LED byte 10 while SHIFT is held: the active mode's CUE LED blinks, the other one is off. */
static inline uint8_t hp_led_byte(uint8_t orig, int mode, uint64_t t_us)
{
	uint8_t on = mode != HP_NORMAL ? PANEL_TX_CUE2_BIT : PANEL_TX_CUE1_BIT;
	int lit = (t_us % HP_BLINK_US) < HP_BLINK_US / 2;
	return (uint8_t)((orig & ~(PANEL_TX_CUE1_BIT | PANEL_TX_CUE2_BIT)) | (lit ? on : 0));
}


/* The mode word for HeadPhone+0x2c (1 = stereo blend, 0 = split). SPLIT always splits (Pioneer); SPLIT STEREO
 * splits only while a channel is cued, like the PX5. cue_leds = byte 10 of rbp's own LED frame. */
static inline uint32_t hp_mode_word(int mode, uint8_t cue_leds)
{
	int cued = (cue_leds & (PANEL_TX_CUE1_BIT | PANEL_TX_CUE2_BIT)) != 0;
	if (mode == HP_SPLIT) return 0u;
	return (mode == HP_SPLIT_STEREO && cued) ? 0u : 1u;
}

/* Settings file (/root/rbp/xdjmod-hpmode), one key per line:
 *     mode=normal|split|split-stereo   the cue mode
 *     split=split|split-stereo         the last split mode chosen
 *     meter=pre|post                   master level display before/after MASTER LEVEL
 *     master-mono=yes|no, booth-mono=yes|no
 *     fps=20|30                        screen frame rate (gui_task), 30 with the smooth scroll; 40 and 60 read as 30
 *     waveform=blue|rgb|3band          waveform colours (written only when not blue)
 *     jog-light=, beatjump-a=, beatjump-b=, hotcue-load=, waveform-scale=, preview-cue=, overview-loop=,
 *     slip-waveform=                   the other Utility entries (their own *_settings_parse below)
 * Read for compatibility with earlier mod versions, without effect here: next=measure,
 * scroll=… (30 FPS includes the smooth scroll) and sync=… (SCREEN SYNC is fixed at 4.5 ms). The earliest files hold
 * just "split" (= SPLIT STEREO) or "normal". */
/* Screen frame rates offered in the menu, index = setting. Index 0 = Pioneer's 20 fps. The screen never
 * gets above 30 (each frame costs ~17 ms of drawing, then waits for the next 60 Hz refresh). */
#define GUI_RATES 2
static const char *const xdj_fps_name[GUI_RATES] = { "20", "30" };
/* SCREEN SYNC (see sync_next): Pioneer's refresh wait, at the refresh, or that many ms before it. The library always
 * uses 4.5 (SYNC_GIG); the others are only names for the settings file. */
#define SYNC_MODES 6
static const char *const xdj_sync_name[SYNC_MODES] = { "pioneer", "refresh", "1.5", "3.0", "4.5", "6.0" };

struct xdj_settings {
	int mode, split, meter_pre, master_mono, booth_mono, fps;
	int measure_next;	/* next=measure from an earlier version's file; the library ignores it */
	int wave;		/* WAVE_BLUE / WAVE_RGB / WAVE_3BAND */
	int scroll;		/* 0 Pioneer's position, 1 SMOOTH (the position at draw time) */
	int sync;		/* SCREEN SYNC: index into xdj_sync_name (0 = Pioneer's refresh wait) */
};
#define WAVE_BLUE 0
#define WAVE_RGB 1
#define WAVE_3BAND 2
static const char *const xdj_wave_name[3] = { "blue", "rgb", "3band" };

static inline void xdj_settings_default(struct xdj_settings *st)
{
	st->mode = HP_NORMAL;
	st->split = HP_SPLIT_STEREO;
	st->meter_pre = 0;
	st->master_mono = 0;
	st->booth_mono = 0;
	st->fps = 0;
	st->measure_next = 0;
	st->wave = WAVE_BLUE;
	st->scroll = 0;
	st->sync = 0;
}

static inline int xdj_word(const char *p, const char *end, const char *w)
{
	size_t n = strlen(w);
	return (size_t)(end - p) >= n && !strncmp(p, w, n) &&
	       ((size_t)(end - p) == n || p[n] == '\n' || p[n] == '\r' || p[n] == ' ');
}

static inline int xdj_parse_cue(const char *p, const char *end)
{
	if (xdj_word(p, end, "normal")) return HP_NORMAL;
	if (xdj_word(p, end, "split-stereo")) return HP_SPLIT_STEREO;
	if (xdj_word(p, end, "split")) return HP_SPLIT;
	return -1;
}

/* Fills *st from the file content; unknown or missing keys keep their defaults. */
static inline void xdj_settings_parse(struct xdj_settings *st, const char *txt, size_t n)
{
	const char *p = txt, *end = txt + n;
	xdj_settings_default(st);
	if (xdj_word(p, end, "split")) {	/* 0.1-0.3 */
		st->mode = HP_SPLIT_STEREO;
		return;
	}
	if (xdj_word(p, end, "normal")) {
		st->mode = HP_NORMAL;
		return;
	}
	while (p < end) {
		const char *eol = memchr(p, '\n', (size_t)(end - p));
		int v;
		if (!eol) eol = end;
		if (eol - p > 5 && !strncmp(p, "mode=", 5) && (v = xdj_parse_cue(p + 5, eol)) >= 0)
			st->mode = v;
		else if (eol - p > 6 && !strncmp(p, "split=", 6) && (v = xdj_parse_cue(p + 6, eol)) > 0)
			st->split = v;
		else if (eol - p > 6 && !strncmp(p, "meter=", 6)) {
			if (xdj_word(p + 6, eol, "pre")) st->meter_pre = 1;
			if (xdj_word(p + 6, eol, "post")) st->meter_pre = 0;
		} else if (eol - p > 12 && !strncmp(p, "master-mono=", 12)) {
			if (xdj_word(p + 12, eol, "yes")) st->master_mono = 1;
			if (xdj_word(p + 12, eol, "no")) st->master_mono = 0;
		} else if (eol - p > 4 && !strncmp(p, "fps=", 4)) {
			int k;
			for (k = 0; k < GUI_RATES; k++)
				if (xdj_word(p + 4, eol, xdj_fps_name[k])) st->fps = k;
			if (xdj_word(p + 4, eol, "40") || xdj_word(p + 4, eol, "60")) st->fps = 1;	/* 0.7 */
		} else if (eol - p > 5 && !strncmp(p, "next=", 5)) {
			st->measure_next = xdj_word(p + 5, eol, "measure");
		} else if (eol - p > 11 && !strncmp(p, "booth-mono=", 11)) {
			if (xdj_word(p + 11, eol, "yes")) st->booth_mono = 1;
			if (xdj_word(p + 11, eol, "no")) st->booth_mono = 0;
		} else if (eol - p > 9 && !strncmp(p, "waveform=", 9)) {
			int k;
			for (k = 0; k < 3; k++)
				if (xdj_word(p + 9, eol, xdj_wave_name[k])) st->wave = k;
		} else if (eol - p > 7 && !strncmp(p, "scroll=", 7)) {
			if (xdj_word(p + 7, eol, "smooth")) st->scroll = 1;
			if (xdj_word(p + 7, eol, "original")) st->scroll = 0;
		} else if (eol - p > 5 && !strncmp(p, "sync=", 5)) {
			int k;
			for (k = 0; k < SYNC_MODES; k++)
				if (xdj_word(p + 5, eol, xdj_sync_name[k])) st->sync = k;
		}
		p = eol + 1;
	}
}

static inline const char *xdj_cue_name(int mode)
{
	return mode == HP_SPLIT_STEREO ? "split-stereo" : mode == HP_SPLIT ? "split" : "normal";
}

static inline int xdj_settings_format(const struct xdj_settings *st, char *out, size_t n)
{
	int sy = st->sync > 0 && st->sync < SYNC_MODES;
	return snprintf(out, n, "mode=%s\nsplit=%s\nmeter=%s\nmaster-mono=%s\nbooth-mono=%s\nfps=%s\n%s%s%s%s%s%s%s%s",
			xdj_cue_name(st->mode), xdj_cue_name(st->split), st->meter_pre ? "pre" : "post",
			st->master_mono ? "yes" : "no", st->booth_mono ? "yes" : "no",
			xdj_fps_name[st->fps >= 0 && st->fps < GUI_RATES ? st->fps : 0],
			st->wave > 0 && st->wave < 3 ? "waveform=" : "", st->wave > 0 && st->wave < 3 ? xdj_wave_name[st->wave] : "",
			st->wave > 0 && st->wave < 3 ? "\n" : "", st->scroll ? "scroll=smooth\n" : "",
			sy ? "sync=" : "", sy ? xdj_sync_name[st->sync] : "", sy ? "\n" : "",
			st->measure_next ? "next=measure\n" : "");
}

/* Write all n bytes, going on after short writes and EINTR. 1 = all written; 0 = an error or nothing more taken (a
 * full disk). wr is write(), or a test's fault injection. The settings file is renamed into place only after this,
 * fsync and close all succeeded. */
static inline int xdj_write_all(int fd, const void *b, size_t n, ssize_t (*wr)(int, const void *, size_t))
{
	const char *p = b;
	while (n) {
		ssize_t w = wr(fd, p, n);
		if (w < 0 && errno == EINTR) continue;
		if (w <= 0) return 0;
		if ((size_t)w > n) return 0;
		p += w;
		n -= (size_t)w;
	}
	return 1;
}

/* The log buffer after a write of w of its len bytes: the part not written moves to the front and stays for the next
 * try (a full or pulled stick loses nothing that still fits in the buffer). Returns the new length. */
static inline size_t out_keep(char *buf, size_t len, ssize_t w)
{
	if (w <= 0) return len;
	if ((size_t)w >= len) return 0;
	memmove(buf, buf + w, len - (size_t)w);
	return len - (size_t)w;
}

/* The stereo blend path's fixed gain: a literal pair of floats {7.4989, 7.4989} (+17.5 dB) at 0x68320,
 * loaded only by the vldr at 0x68088 (HeadPhone stereo path). The split path
 * has its own copy at 0x68070. In split mode with no cue, the master plays through the stereo path on
 * both ears. The per-channel split below plays at the same gain, so the library asks for a trim of 0 dB: the
 * exact original. */
#define HP_STEREO_GAIN_ADDR	0x68320u
#define HP_STEREO_GAIN_BITS	0x40eff755u	/* 7.4989419f */
#define HP_TRIM_MAX		12

static inline uint32_t le32_(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static inline uint32_t f32_bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static inline float bits_f32(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

/* The value for the literal: original bits in normal mode or with trim 0, else lowered by trim_db. */
static inline uint32_t hp_stereo_gain_bits(int mode, int trim_db)
{
	float g = bits_f32(HP_STEREO_GAIN_BITS);
	int i;
	if (mode != HP_SPLIT_STEREO || trim_db <= 0) return HP_STEREO_GAIN_BITS;
	if (trim_db > HP_TRIM_MAX) trim_db = HP_TRIM_MAX;
	for (i = 0; i < trim_db; i++) g *= 0.89125094f;	/* -1 dB */
	return f32_bits(g);
}

/* SPLIT STEREO as left ear = the cue's left channel, right ear = the master's right
 * channel, while cued (no cue: the master in stereo as before). Pioneer's split path (0x67d58) puts each pair on the
 * stack and adds its halves, then multiplies by a {0.5, 0.5} pair (0x107a470): L = (cueL + cueR) / 2, R = (mL + mR) / 2.
 * Adding a channel to itself instead gives L = cueL, R = masterR at exactly the stereo path's gain chain, so no
 * stereo trim is needed and switching the cue on or off doesn't change the level on the right ear.
 * Only while SPLIT STEREO is selected; NORMAL and Pioneer's SPLIT get the original words. */
#define HP_CH_SITE_L	0x67e70u	/* vadd.f32 s15, s14, s15  (cue L + R) */
#define HP_CH_SITE_R	0x67e84u	/* vadd.f32 s15, s14, s15  (master L + R) */
#define HP_CH_ORIG	0xee777a27u
#define HP_CH_L		0xee777a07u	/* vadd.f32 s15, s14, s14  = 2 cue L */
#define HP_CH_R		0xee777aa7u	/* vadd.f32 s15, s15, s15  = 2 master R */
static inline uint32_t hp_ch_word(int mode, int right)
{
	return mode == HP_SPLIT_STEREO ? (right ? HP_CH_R : HP_CH_L) : HP_CH_ORIG;
}
static inline int hp_ch_plausible(uint32_t w, int right)
{
	return w == HP_CH_ORIG || w == (right ? HP_CH_R : HP_CH_L);
}

/* A short crossfade when the headphones switch between the stereo blend and the split path.
 * HeadPhone::process (0x68328) runs one path per block, path(this, frames, out), out = interleaved stereo float
 * (this+0x14). Both paths only read the cue and master buffers, write out and step the three level ramps at
 * this+0x30..0xbc, so for a switch both run on the same block (ramps restored in between) and are blended. */
#define HX_SITE_ST	0x6834cu	/* bl 0x6807c, the stereo blend path */
#define HX_SITE_SP	0x6837cu	/* bl 0x67d58, the split path */
#define HX_SITE_ST_ORIG	0xebffff4au
#define HX_SITE_SP_ORIG	0xebfffe75u
#define HX_PATH_ST	0x6807cu
#define HX_PATH_SP	0x67d58u
#define HX_CAVE		0x57f48u	/* SL_CAVE + 2 words, in the never-called function */
#define HX_CAVE_WORDS	2
static const uint32_t hx_cave_orig[HX_CAVE_WORDS] = { 0xe5ca3000u, 0xe5c23000u };
#define HX_RAMPS	0x30u		/* the A, B, C ramps (value/step/target/counter/done) */
#define HX_RAMPS_LEN	0x8cu
#define HX_FADE		512u		/* frames, about 11 ms */
#define HX_MAXN		2048u		/* longer blocks switch without a fade */

struct hx_state { int last; int from; unsigned left; };

/* mode = the path for this block (1 stereo, 0 split). Returns 1 while the block needs both paths (s->from = the
 * old one). A switch back during a fade turns the fade around where it stands, so the output never jumps. */
static inline int hx_step(struct hx_state *s, int mode, unsigned n)
{
	if (s->last < 0) { s->last = mode; s->left = 0; }
	if (mode != s->last) {
		s->left = s->left ? HX_FADE - s->left : HX_FADE;
		s->from = s->last;
		s->last = mode;
	}
	if (n > HX_MAXN) s->left = 0;
	return s->left != 0;
}

/* b = the new path's block, a = the old path's: b runs from a to b over the frames left in the fade. */
static inline void hx_blend(float *b, const float *a, unsigned n, unsigned *left)
{
	unsigned i;
	for (i = 0; i < n && *left; i++, (*left)--) {
		float g = 1.0f - (float)*left / (float)HX_FADE;
		b[2 * i] = a[2 * i] + (b[2 * i] - a[2 * i]) * g;
		b[2 * i + 1] = a[2 * i + 1] + (b[2 * i + 1] - a[2 * i + 1]) * g;
	}
}

/* In SPLIT STEREO the stereo path runs with the cue gain C at 0 (master only), so the cue never doubles
 * the master before the split takes over. C = ramp at this+0x90: step +0x90, target +0x98, value +0xa0 (L, R),
 * counter +0xa8, end +0xac, done byte +0xb8; a path steps value only while done is 0. */
#define HX_C_VAL	0xa0u
#define HX_C_DONE	0xb8u
/* After the call with value set to 0: put the ramp back where it would be had it run with its real value. */
static inline void hx_c_restore(float *val, const float *saved, int was_done, int now_done)
{
	if (was_done) { val[0] = saved[0]; val[1] = saved[1]; }	/* untouched */
	else if (!now_done) { val[0] += saved[0]; val[1] += saved[1]; }	/* stepped from 0: add the steps */
	/* else it reached the target during the call: value = target already */
}

/* Only ever overwrite what is the original or one of our own values. */
static inline int hp_stereo_gain_plausible(uint32_t bits)
{
	float g = bits_f32(bits);
	return bits == HP_STEREO_GAIN_BITS ||
	       (g == g && g >= bits_f32(hp_stereo_gain_bits(HP_SPLIT_STEREO, HP_TRIM_MAX)) * 0.999f &&
	        g < bits_f32(HP_STEREO_GAIN_BITS));
}


/* ---- Master level display, switchable ----
 * MasterOutChannel::process measures the meter peak at 0x664a8 with vabs d17,d16 (after MASTER LEVEL); the
 * A&H variant is vabs d17,d17 (the bus before it). Rewriting that instruction while the audio thread runs isn't
 * safe on ARMv7 (only B/BL/NOP/... may be changed under a running core). So once, in the constructor before rbp
 * has any thread, 0x664a8 becomes a branch to a short sequence in the never-called
 * DjEngineIF::setOutputHeadphoneCueStereoType (0x59e84) that picks the variant from a flag word; switching
 * later only writes that flag. r0 and the flags are dead at 0x664a8 (r0 reloaded at 0x664b4, flags set at 0x664b8). */
#define MTR_SITE	0x664a8u
#define MTR_SITE_ORIG	0xf3f91720u	/* vabs.f32 d17, d16 */
#define MTR_SITE_PRE	0xf3f91721u	/* vabs.f32 d17, d17 */
#define MTR_CAVE	0x59e84u
#define MTR_CAVE_WORDS	9
static const uint32_t mtr_cave_orig[MTR_CAVE_WORDS] = {
	0xe92d40f8, 0xe1a05001, 0xe59f4098, 0xe59f0098, 0xebffa0e6, 0xe5940000, 0xe3500000, 0x0a000002, 0xe1a01005
};

/* ARM B (always) from 'from' to 'to'. */
static inline uint32_t arm_b(uint32_t from, uint32_t to)
{
	return 0xea000000u | (((to - (from + 8)) >> 2) & 0x00ffffffu);
}

/* The sequence at MTR_CAVE: flag != 0 -> pre (A&H), 0 -> post (Pioneer). */
static inline void mtr_cave_build(uint32_t *w, uint32_t flag_addr)
{
	w[0] = 0xe59f0018;	/* ldr r0, [pc, #24]  -> w[8] */
	w[1] = 0xe5900000;	/* ldr r0, [r0] */
	w[2] = 0xe3500000;	/* cmp r0, #0 */
	w[3] = 0x1a000001;	/* bne w[6] */
	w[4] = MTR_SITE_ORIG;	/* vabs.f32 d17, d16 */
	w[5] = arm_b(MTR_CAVE + 20, MTR_SITE + 4);
	w[6] = MTR_SITE_PRE;	/* vabs.f32 d17, d17 */
	w[7] = arm_b(MTR_CAVE + 28, MTR_SITE + 4);
	w[8] = flag_addr;
}

/* ---- Screen frame rate ----
 * gui_task (0xb3a68) draws a frame, measures how long it took (dt, ms) and sleeps 50 - dt: 20 fps.
 *     b3aac: cmp r4, #49      b3ab0: bls b3ad8      b3ad8: rsb r0, r4, #50      b3adc: bl dly_tsk (0x125a50)
 * Installed once in the constructor (no thread runs yet): b3aac becomes a branch to a sequence at 0x59ea8 (the
 * never-called function after the meter sequence). It calls a C function gui_frame(dt) in the library
 * that returns the sleep in ms (gui_sleep_ms), then sleeps if that's > 0 and goes on at
 * b3ab4. b3ab4 is a bl, and Pioneer's own path reaches it after bl dly_tsk, so nothing after it relies on r0-r3,
 * r12 or lr; sp is 8-byte aligned there (push {r4, lr}; sub sp, #8). */
#define GUI_SITE	0xb3aacu
#define GUI_RESUME	0xb3ab4u
#define GUI_DLY_TSK	0x125a50u
#define GUI_CAVE	0x59ea8u
#define GUI_CAVE_WORDS	8
#define GUI_MIN_SLEEP	2
static const uint32_t gui_site_orig[2] = { 0xe3540031, 0x9a000008 };	/* cmp r4, #49; bls b3ad8 */
static const uint32_t gui_cave_orig[GUI_CAVE_WORDS] = {
	0xe8bd40f8, 0xea0028a8, 0xe59f007c, 0xeb0a8f7e, 0xe5943000, 0xe3530000, 0x0a000003, 0xe59f0068
};

static inline uint32_t arm_bl(uint32_t from, uint32_t to)
{
	return 0xeb000000u | (((to - (from + 8)) >> 2) & 0x00ffffffu);
}

static inline void gui_cave_build(uint32_t *w, uint32_t fn_addr)
{
	w[0] = 0xe1a00004;			/* mov r0, r4         dt, ms */
	w[1] = 0xe59f300c;			/* ldr r3, [pc, #12]  -> w[6] */
	w[2] = 0xe12fff33;			/* blx r3             r0 = gui_frame(dt) */
	w[3] = 0xe3500000;			/* cmp r0, #0 */
	w[4] = 0x1b000000u | (arm_bl(GUI_CAVE + 16, GUI_DLY_TSK) & 0x00ffffffu);	/* blne dly_tsk */
	w[5] = arm_b(GUI_CAVE + 20, GUI_RESUME);
	w[6] = fn_addr;
	w[7] = 0xe1a00000;			/* nop (never reached) */
}

static const uint32_t gui_period_ms[GUI_RATES] = { 50, 33 };	/* ms per frame, by setting */

/* Sleep after a frame that took dt ms. On time: the rest of the period. Late (dt >= period): at 20 fps exactly
 * Pioneer (draw the next frame at once, b3aac/b3ab0); at higher rates also at once, unless the previous frame was
 * late too: then GUI_MIN_SLEEP, so a drawing loop that can't keep up (real-time priority) still leaves core 0 to
 * the other tasks. */
static inline uint32_t gui_sleep_ms(uint32_t dt, uint32_t period, int *prev_late)
{
	int late = dt >= period;
	int was = *prev_late;
	*prev_late = late;
	if (!late) return period - dt;
	if (period >= 50) return 0;
	return was ? GUI_MIN_SLEEP : 0;
}

/* Display refresh (vsync, 0.11): where in the refresh cycle a frame finishes. t and vs are the low 32 bits of
 * CLOCK_MONOTONIC in us (differences wrap correctly), period in us. -1 = no usable vsync (none yet, or the last one
 * is older than 3 periods, i.e. the vsync thread stalled). */
#define FBIO_WAITFORVSYNC_ 0x40044620u	/* _IOW('F', 0x20, u32) = MXCFB_WAIT_FOR_VSYNC on i.MX */

/* ---- SCREEN SYNC ----
 * rbp's DirectFB waits for the refresh interrupt in gui_task, then copies the finished picture into the single-page
 * screen (~2 ms). The copy overtakes the top-to-bottom readout at row ~93: the tear. With SCREEN SYNC on, the mod's
 * own thread does the refresh waits and keeps the refresh phase (vs_pll), and gui_task's wait becomes a sleep until
 * the next "refresh - lead" (sync_next). Started early enough, the copy runs while the readout is in the bottom rows
 * or the blanking, stays ahead of it and leaves no edge. Index 0 = Pioneer's own wait; 1 = at the refresh (looks
 * like Pioneer's). SYNC_MODES and the names are with the settings file. */
static const int32_t sync_lead_us[SYNC_MODES] = { 0, 0, 1500, 3000, 4500, 6000 };
#define SYNC_PERIOD_NOMINAL_Q8 (16800u * 256u)	/* the panel's refresh (16.80 ms), us * 256 */

static inline int32_t sync_lead(int sel)
{
	return sel > 0 && sel < SYNC_MODES ? sync_lead_us[sel] : 0;
}

static inline int64_t floor_div64(int64_t a, int64_t b)
{
	int64_t q = a / b;
	return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
}

/* The first planned moment at or after t: anchor + offset + k * period (k any integer), all in us; period_q8 =
 * us * 256. Always within [t, t + period), so a sleep until it can never hang. Returns t if the period is implausible. */
static inline uint64_t sync_next(uint64_t t, uint64_t anchor, uint32_t period_q8, int32_t offset_us)
{
	int64_t base = (int64_t)anchor + offset_us, k, s;
	if (period_q8 < 5000u * 256u || period_q8 > 50000u * 256u) return t;
	k = floor_div64(((int64_t)t - base) * 256, (int64_t)period_q8);
	s = base + floor_div64(k * (int64_t)period_q8, 256);
	while (s < (int64_t)t) {
		k++;
		s = base + floor_div64(k * (int64_t)period_q8, 256);
	}
	return (uint64_t)s;
}

/* Refresh phase from the wake times of a thread that waits for every refresh. A wake comes some time after the
 * interrupt (other threads run first), never before, so the model follows the earliest wakes: the refreshes are at
 * anchor + k * period. After a start, the first VS_WIN wakes are kept: the period is the median of their intervals
 * (late wakes make one interval longer and the next shorter, missed ones are left out) and the anchor is the one
 * with the earliest phase. From then on, the anchor is the earliest-phase wake of each window of VS_WIN wakes, and
 * the period comes from the distance between two such anchors. valid once that has happened once (~2 s after a
 * start). A gap of more than 0.5 s starts over. */
#define VS_WIN 64
#define VS_LATE_US 1000
struct vs_pll {
	uint64_t anchor, last, win_t, prev_win_t, learn_t0;
	uint32_t period_q8;		/* us * 256; 0 = still collecting the first wakes */
	int32_t win_res;
	uint32_t n, win, windows, valid;
	uint32_t learn[VS_WIN];		/* the first wakes after a start, us after learn_t0 */
	uint32_t wakes, resets, res_sum, res_max, late;	/* for the log: residuals against the model, us */
};

static inline int32_t vs_pll_res(const struct vs_pll *p, uint64_t t)
{
	int64_t d = (int64_t)(t - p->anchor), k;
	if (!p->period_q8) return 0;
	k = floor_div64(d * 256 + p->period_q8 / 2, (int64_t)p->period_q8);	/* the nearest refresh */
	return (int32_t)(d - floor_div64(k * (int64_t)p->period_q8, 256));
}

static inline void vs_pll_learn(struct vs_pll *p)
{
	uint32_t iv[VS_WIN];
	unsigned i, j, m = 0, best = 0;
	int32_t rb = 0;
	for (i = 1; i < VS_WIN; i++) {
		uint32_t d = p->learn[i] - p->learn[i - 1];
		if (d < 10000 || d > 25000) continue;
		for (j = m++; j > 0 && iv[j - 1] > d; j--) iv[j] = iv[j - 1];
		iv[j] = d;
	}
	if (m < VS_WIN / 2) {	/* mostly gaps: start over with the next wake */
		p->n = 0;
		return;
	}
	p->period_q8 = m & 1 ? iv[m / 2] * 256u : (iv[m / 2 - 1] + iv[m / 2]) * 128u;
	p->anchor = p->learn_t0 + p->learn[VS_WIN - 1];
	for (i = 0; i < VS_WIN; i++) {
		int32_t r = vs_pll_res(p, p->learn_t0 + p->learn[i]);
		if (i == 0 || r < rb) {
			rb = r;
			best = i;
		}
	}
	p->anchor = p->prev_win_t = p->learn_t0 + p->learn[best];
	p->win = 0;
}

/* vs_pll_add trusts the earliest-phase wake of a window, measured
 * against the nearest refresh. Under load a wake can come more than half a refresh late (8.3 ms); it would
 * then read as early, win the window and pull the period short, and the copies would crawl against the real refresh
 * (a rolling tear). vs_pll_add2 keeps the struct and the
 * start, but:
 *  - after the first VS_WIN wakes (vs_pll_learn still restarts when most are gaps) the period is the nominal 16.80 ms,
 *    not their median, which late wakes bend; the windows refine it;
 *  - a window's refresh is the wake right after the widest empty stretch of the cycle (vs_win_pick): wakes are never
 *    early, so the moments just before a refresh stay empty however late the others come. When late wakes are strewn
 *    all over the cycle it is the earliest wake of the densest VS_CLUSTER_US instead; no cluster: window skipped;
 *  - a period is taken only within VS_P_MIN..VS_P_MAX (the panel's 16.80 ms +-0.6 %); the first one (valid from then
 *    on) only when two windows in a row agree on it within VS_AGREE_Q8, later ones within 4 * VS_AGREE_Q8 of the
 *    model, blended in by 1/8;
 *  - a window whose refresh lies more than VS_MOVE_US off a valid model leaves the model as it is; VS_REJECT_MAX such
 *    windows in a row and the next one moves the anchor anyway (not the period).
 * Storage: learn[] holds the wakes of the current window (us after win_t = its first wake), win_res counts rejected
 * windows in a row, learn_t0 (after the start) the last window's period. Returns VS_R_*, for the log. */
#define VS_P_MIN_Q8 (16700u * 256u)
#define VS_P_MAX_Q8 (16900u * 256u)
#define VS_GAP_MIN_US 2000
#define VS_MOVE_US 500
#define VS_CLUSTER_US 1000
#define VS_CLUSTER_MIN 8
#define VS_AGREE_Q8 (4u * 256u)
#define VS_REJECT_MAX 8
enum { VS_R_WAKE, VS_R_START, VS_R_LEARNED, VS_R_TAKEN, VS_R_KEPT, VS_R_NOGAP, VS_R_FAR };

/* phase of t in the model's cycle, [0, period) in us */
static inline uint32_t vs_pll_phase(const struct vs_pll *p, uint64_t t)
{
	int64_t d = (int64_t)t - (int64_t)p->anchor, k = floor_div64(d * 256, (int64_t)p->period_q8);
	int64_t ph = d - floor_div64(k * (int64_t)p->period_q8, 256);
	uint32_t per = (p->period_q8 + 255) / 256;
	return ph < 0 ? 0 : ph >= per ? per - 1 : (uint32_t)ph;
}

/* The refresh among the phases ph[] (n in 2..VS_WIN): normally the wake right after the widest empty stretch of the
 * cycle. That one only counts if a cluster starts there (at least a quarter of the wakes of the densest VS_CLUSTER_US):
 * when late wakes are strewn all over the cycle, the widest stretch lies anywhere, and the earliest wake of the densest
 * VS_CLUSTER_US is taken instead. Returns its index into ph[], or -1 if that cluster has fewer than VS_CLUSTER_MIN. */
static inline int vs_win_pick(const uint32_t *ph, unsigned n, uint32_t period_us)
{
	uint8_t o[VS_WIN], cnt[VS_WIN];
	unsigned i, j, a = 0, b = 0;
	uint32_t g, gb;
	for (i = 0; i < n; i++) {	/* o = indices sorted by phase */
		for (j = i; j > 0 && ph[o[j - 1]] > ph[i]; j--) o[j] = o[j - 1];
		o[j] = (uint8_t)i;
	}
	gb = ph[o[0]] + period_us - ph[o[n - 1]];	/* wrapping around: before the earliest phase */
	for (i = 1; i < n; i++) {
		g = ph[o[i]] - ph[o[i - 1]];
		if (g > gb) {
			gb = g;
			a = i;
		}
	}
	for (i = 0, j = 0; i < n; i++) {	/* cnt[i] = wakes in [ph(o[i]), + VS_CLUSTER_US), around the cycle */
		if (j < i) j = i;
		while (j + 1 < i + n && ph[o[(j + 1) % n]] + (j + 1 >= n ? period_us : 0) - ph[o[i]] < VS_CLUSTER_US) j++;
		cnt[i] = (uint8_t)(j - i + 1);
		if (cnt[i] > cnt[b]) b = i;
	}
	if (gb >= VS_GAP_MIN_US && cnt[a] * 4u >= cnt[b]) b = a;
	return cnt[b] >= VS_CLUSTER_MIN ? (int)o[b] : -1;
}

static inline int vs_pll_add2(struct vs_pll *p, uint64_t t)
{
	uint32_t ph[VS_WIN], per;
	unsigned i;
	int c;
	int32_t r;
	p->wakes++;
	if (!p->n || t < p->last || t - p->last > 500000u) {
		if (p->n) p->resets++;
		p->anchor = p->last = p->learn_t0 = t;
		p->learn[0] = 0;
		p->n = 1;
		p->period_q8 = 0;
		p->win = p->windows = p->valid = 0;
		return VS_R_START;
	}
	p->last = t;
	if (!p->period_q8) {
		p->learn[p->n++] = (uint32_t)(t - p->learn_t0);
		if (p->n < VS_WIN) return VS_R_WAKE;
		vs_pll_learn(p);	/* mostly gaps: n = 0, start over */
		if (!p->period_q8) return VS_R_WAKE;
		p->period_q8 = SYNC_PERIOD_NOMINAL_Q8;	/* not the median: late wakes can bend it, and windows refine */
		per = (p->period_q8 + 255) / 256;
		p->anchor = p->learn_t0;
		for (i = 0; i < VS_WIN; i++) ph[i] = vs_pll_phase(p, p->learn_t0 + p->learn[i]);
		c = vs_win_pick(ph, VS_WIN, per);
		p->anchor = p->prev_win_t = p->learn_t0 + p->learn[c < 0 ? VS_WIN - 1 : c];
		p->win = 0;
		p->win_res = 0;
		p->learn_t0 = 0;	/* from here on: the last window's period, for VS_AGREE_Q8 */
		return VS_R_LEARNED;
	}
	p->n++;
	r = vs_pll_res(p, t);
	if (p->valid) {
		uint32_t a = r > 0 ? (uint32_t)r : 0;
		p->res_sum += a;
		if (a > p->res_max) p->res_max = a;
		if (a > VS_LATE_US) p->late++;
	}
	if (!p->win) p->win_t = t;
	p->learn[p->win] = (uint32_t)(t - p->win_t);
	if (++p->win < VS_WIN) return VS_R_WAKE;
	p->win = 0;
	per = (p->period_q8 + 255) / 256;
	for (i = 0; i < VS_WIN; i++) ph[i] = vs_pll_phase(p, p->win_t + p->learn[i]);
	c = vs_win_pick(ph, VS_WIN, per);
	if (c < 0) return VS_R_NOGAP;	/* no cluster of wakes: nothing to learn from this window */
	{
		uint64_t tc = p->win_t + p->learn[c], span = tc - p->prev_win_t;
		int32_t off = (int32_t)(ph[c] > per / 2 ? ph[c] - per : ph[c]);	/* the refresh found vs the model's */
		int64_t k;
		int far = off > VS_MOVE_US || off < -VS_MOVE_US;
		if (far && p->valid && ++p->win_res <= VS_REJECT_MAX) return VS_R_FAR;
		p->win_res = 0;
		k = floor_div64((int64_t)span * 256 + p->period_q8 / 2, (int64_t)p->period_q8);
		p->anchor = p->prev_win_t = tc;
		p->windows++;
		if (far && p->valid) return VS_R_KEPT;	/* taken after VS_REJECT_MAX: anchor only */
		if (k > 0) {
			uint32_t pn = (uint32_t)(span * 256 / (uint64_t)k);
			uint32_t last = (uint32_t)p->learn_t0;
			p->learn_t0 = pn;
			if (pn >= VS_P_MIN_Q8 && pn <= VS_P_MAX_Q8) {
				if (p->valid) {
					if (pn - p->period_q8 + 4 * VS_AGREE_Q8 > 8 * VS_AGREE_Q8) return VS_R_KEPT;
					p->period_q8 = (uint32_t)(((uint64_t)p->period_q8 * 7 + pn + 4) / 8);
					return VS_R_TAKEN;
				}
				if (pn - last + VS_AGREE_Q8 <= 2 * VS_AGREE_Q8) {	/* |pn - last| <= VS_AGREE_Q8 */
					p->period_q8 = pn;
					p->valid = 1;
					return VS_R_TAKEN;
				}
			}
		}
		return VS_R_KEPT;	/* anchor moved, period as it was */
	}
}

/* FRAME LOCK. rbp's gui_task paces itself with its own timer: t0; draw (the
 * refresh wait and the copy included); sleep(33 - dt) ms. That's 33.0 ms a frame, but a picture can only change at a
 * refresh, and two take 33.6 ms; the two clocks slip 0.6 ms a frame, so now and then a frame is shown for one refresh
 * (16.8 ms) and, when one takes longer, for three (50 ms), while the waveform inside moves on evenly: a hitch. With
 * FRAME LOCK, gui_task draws the next frame at once after a copy and its replaced refresh wait ends n refreshes after
 * the previous frame's (n = 2 at 30 fps, 3 at 20), never earlier; a frame that misses it takes the next refresh.
 * fk_target: the end of that wait. t now, last_ref the refresh the previous frame was planned for (0: none), lead us
 * before the refresh. Falls back to the next refresh - lead (sync_next) when there is no usable previous frame. */
static inline uint64_t fk_target(uint64_t t, uint64_t anchor, uint32_t period_q8, int32_t lead_us, uint64_t last_ref,
				 unsigned n)
{
	uint64_t next = sync_next(t, anchor, period_q8, -lead_us), want;
	if (!last_ref || !n || n > 4 || period_q8 < 5000u * 256u || period_q8 > 50000u * 256u) return next;
	want = sync_next(last_ref + (uint64_t)n * period_q8 / 256 - period_q8 / 512, anchor, period_q8, 0);
	if (want < (uint64_t)lead_us) return next;
	want -= (uint64_t)lead_us;
	if (want <= next || want > next + (uint64_t)n * period_q8 / 256) return next;	/* late, or a stale last_ref */
	return want;
}


/* ---- Waveform position at draw time ----
 * Ui_CycleTask (0x17814c) wakes every >= 16 ms (dly_tsk) and copies rbp's deck state into a snapshot (0xe49ac: memcpy
 * of 388 bytes to POS_DECKS, under rbp's lock). gui_task draws each big waveform from that snapshot: 0x1cb58c(deck)
 * turns the position (ms, +0x5c) into the playhead column (wv +0xc) that the column loop starts from. The snapshot
 * is 0-16+ ms old when a frame reads it, and that age changes from frame to frame, so the waveform moves in uneven
 * steps (at 30 fps: worth 16, 32 or 48 ms of track instead of 33).
 * SMOOTH: the bl memcpy at POS_SITE goes to pos_copy, which also stamps each copy's positions with the time; the two
 * calls of 0x1cb58c go to pos_hook, which runs Pioneer's function and then, from the stamped copies, replaces the
 * playhead column by the position at (now - delay). The delay is just over the longest copy interval, so the
 * position is interpolated between copies that are already there: never past a pause, cue or loop jump that the
 * next copy would show. A start (play after pause or cue) runs at the speed the deck last played at, from where
 * that speed puts it between the two copies. Cue and loop shading come per entry from that column, so they move with
 * it. */
#define POS_SITE	0xe4abcu	/* 0xe49ac: bl memcpy (the snapshot) */
#define POS_SITE_ORIG	0xebfca757u
#define POS_DECKS	0x01824000u	/* the snapshot: + 160 * deck */
#define POS_DECK_STEP	160u
#define POS_MS		0x5cu		/* u32 position, ms */
#define POS_SNAP_LEN	388u
#define COL_FN		0x1cb58cu	/* rbp: position -> columns, (deck) */
#define COL_SITE0	0x1ce788u	/* bl COL_FN, deck 0 */
#define COL_SITE0_ORIG	0xebfff37fu
#define COL_SITE1	0x1ce77cu	/* bl COL_FN, deck 1 */
#define COL_SITE1_ORIG	0xebfff382u
#define WV_BASE		0x010f0208u	/* the waveform view, + 0x20 * deck: +4 -> -> entry count, +0xc playhead column,
					 * +0x18 zoom (float, entries per column) */
#define WV_STEP		0x20u
#define POS_CAVE	0x59f00u	/* after OV_CAVE, in the never-called function */
#define POS_CAVE_WORDS	4
static const uint32_t pos_cave_orig[POS_CAVE_WORDS] = { 0xeb002d12, 0xe3a03000, 0xe5847000, 0xe5c63000 };

/* Two veneers: ldr pc, [pc, #-4] loads the word after it (and switches to Thumb if bit 0 is set). */
static inline void pos_cave_build(uint32_t *w, uint32_t copy_fn, uint32_t hook_fn)
{
	w[0] = 0xe51ff004u;
	w[1] = copy_fn;
	w[2] = 0xe51ff004u;
	w[3] = hook_fn;
}

/* rbp's playhead column (0x1cb58c): entries of 20/3 ms, clamped to the track, divided by the zoom, truncated. */
static inline uint32_t pos_col(double ms, uint32_t count, float zoom)
{
	double e = ms / (20.0 / 3.0);
	if (e < 0) e = 0;
	if (e > count) e = count;
	return (uint32_t)(e / (double)zoom);
}

/* Copies, stamped: written by Ui_CycleTask only, read by gui_task. Slot seq % POS_RING is written before seq moves
 * on, so the reader never reads a slot that's being written unless it falls POS_RING copies behind (checked). */
#define POS_RING 16
struct pos_sample { uint64_t t; uint32_t ms[2]; };
struct pos_ring { struct pos_sample s[POS_RING]; uint32_t seq; };

static inline void pos_ring_put(struct pos_ring *r, uint64_t t, uint32_t ms0, uint32_t ms1)
{
	uint32_t q = r->seq;
	r->s[q % POS_RING] = (struct pos_sample){ t, { ms0, ms1 } };
	__atomic_store_n(&r->seq, q + 1, __ATOMIC_RELEASE);
}

/* The next copy after *next into *out: 1, or 2 if older copies were skipped first (the reader fell behind, e.g. while
 * no deck had a track and nothing was drawn), or 0 if there's none. *lost counts copies overwritten while read. */
static inline int pos_ring_get(struct pos_ring *r, uint32_t *next, struct pos_sample *out, uint32_t *lost)
{
	uint32_t q = __atomic_load_n(&r->seq, __ATOMIC_ACQUIRE);
	int skipped = 0;
	if (q - *next > POS_RING - 2) {
		*next = q - (POS_RING - 2);
		skipped = 1;
	}
	while (*next != q) {
		*out = r->s[*next % POS_RING];
		__atomic_thread_fence(__ATOMIC_ACQUIRE);
		if (__atomic_load_n(&r->seq, __ATOMIC_RELAXED) - *next <= POS_RING - 1) {
			(*next)++;
			return 1 + skipped;
		}
		(*lost)++;
		(*next)++;
		skipped = 1;
	}
	return 0;
}

/* One deck's position track, fed with the copies in order (times in us, positions in ms, speed v in ms per ms).
 * While playing smoothly an alpha-beta filter follows the copies (gains of a least-squares line over the first
 * samples, then fixed). A copy it doesn't explain starts a new segment; the segment before stays in use for display
 * times before the cut. */
#define POS_ALPHA	0.15	/* steady gains: beta = alpha^2 / (2 - alpha), critically damped */
#define POS_TOL_MS	3.0	/* a copy within POS_TOL_MS + POS_TOL_REL * the motion since the last one: smooth */
#define POS_TOL_REL	0.35
#define POS_V_MAX	4.0	/* faster than 4x between two copies: a jump (cue, hot cue, loop, search, new track) */
#define POS_DT_MAX	250000u	/* us; copies further apart start a new segment */
#define POS_EXTRA	8000u	/* us: a display time past the newest copy goes on at most this far */
enum { POS_CONT, POS_START, POS_STOP, POS_TURN, POS_JUMP, POS_FIRST };

struct pos_seg { uint64_t t0; double p0, v; };
struct pos_trk {
	int state;			/* 0 no copy yet, 1 standing, 2 moving */
	uint32_t n;			/* copies on the current line */
	uint64_t t_last;
	double ms_last;
	struct pos_seg cur, prev;	/* prev: for display times before cut */
	uint64_t cut;
	int has_prev;
	double v_play;			/* the speed it last played at (1.0 before the first play) */
	double res;			/* the last smooth copy's residual, ms (stats) */
};

static inline double pos_seg_at(const struct pos_seg *s, uint64_t t)
{
	return s->p0 + s->v * ((double)t - (double)s->t0) / 1000.0;
}

static inline int pos_feed(struct pos_trk *k, uint64_t t, uint32_t msu)
{
	double ms = msu, dt, d;
	int kind;
	if (!k->state || t <= k->t_last) {
		k->state = 1;
		k->n = 1;
		k->cur = (struct pos_seg){ t, ms, 0 };
		k->has_prev = 0;
		k->v_play = 1.0;
		k->t_last = t;
		k->ms_last = ms;
		return POS_FIRST;
	}
	dt = (double)(t - k->t_last) / 1000.0;
	d = ms - k->ms_last;
	if (t - k->t_last <= POS_DT_MAX) {
		if (k->state == 2) {
			double pred = pos_seg_at(&k->cur, t), r = ms - pred;
			if (fabs(r) <= POS_TOL_MS + POS_TOL_REL * fabs(k->cur.v) * dt) {
				double n = ++k->n, a = 2 * (2 * n - 1) / (n * (n + 1)), b = 6 / (n * (n + 1));
				double amin = POS_ALPHA, bmin = POS_ALPHA * POS_ALPHA / (2 - POS_ALPHA);
				if (a < amin) a = amin;
				if (b < bmin) b = bmin;
				k->cur.p0 = pred + a * r;
				k->cur.v += b * r / dt;
				k->cur.t0 = t;
				k->res = r;
				k->t_last = t;
				k->ms_last = ms;
				return POS_CONT;
			}
		} else if (d == 0) {
			k->cur = (struct pos_seg){ t, ms, 0 };
			k->t_last = t;
			k->ms_last = ms;
			return POS_CONT;
		}
	}
	k->prev = k->cur;
	k->has_prev = 1;
	if (k->state == 2) k->v_play = k->cur.v;
	if (k->state == 1 && d * k->v_play > 0 && fabs(k->v_play) >= 0.1 && fabs(d) <= 1.25 * fabs(k->v_play) * dt &&
	    t - k->t_last <= POS_DT_MAX) {
		/* started (play, pause off): at the speed it played at before, so it started d / v before this copy */
		uint64_t lead = (uint64_t)(d / k->v_play * 1000);
		kind = POS_START;
		k->cut = t - lead > k->t_last ? t - lead : k->t_last;
		k->cur = (struct pos_seg){ t, ms, k->v_play };
		k->state = 2;
		k->n = 8;
	} else if (fabs(d) <= POS_V_MAX * dt && t - k->t_last <= POS_DT_MAX) {
		/* moved at a playable speed: a new line through the last two copies */
		kind = d == 0 ? POS_STOP : k->state == 2 ? POS_TURN : POS_START;
		k->cut = k->t_last;
		k->cur = (struct pos_seg){ t, ms, d / dt };
		k->state = d == 0 ? 1 : 2;
		k->n = 2;
	} else {
		/* a jump: on from the new place at the same speed (a loop or hot cue keeps playing) */
		kind = POS_JUMP;
		k->cut = t;
		k->cur = (struct pos_seg){ t, ms, k->state == 2 ? k->cur.v : 0 };
	}
	k->t_last = t;
	k->ms_last = ms;
	return kind;
}

/* The position to show for display time tau (= now - delay); 0 before the first copy. */
static inline int pos_at(const struct pos_trk *k, uint64_t tau, double *x)
{
	if (!k->state) return 0;
	if (k->has_prev && tau < k->cut) {
		*x = pos_seg_at(&k->prev, tau);
		return 1;
	}
	if (tau > k->t_last + POS_EXTRA) tau = k->t_last + POS_EXTRA;
	*x = k->state == 2 ? pos_seg_at(&k->cur, tau) : k->cur.p0;
	return 1;
}

/* The delay follows the longest copy interval of the last 32-64 copies, plus 2 ms, slewed by at most 0.25 ms per
 * waveform drawn so the waveform never jumps when it changes. */
#define POS_DELAY_MIN	12000u
#define POS_DELAY_MAX	40000u
#define POS_DELAY_SLEW	250u
struct pos_delay { uint32_t d, blk_max, prev_max, blk_n; };

static inline void pos_delay_interval(struct pos_delay *p, uint32_t us)
{
	if (us > p->blk_max) p->blk_max = us;
	if (++p->blk_n == 32) {
		p->prev_max = p->blk_max;
		p->blk_max = 0;
		p->blk_n = 0;
	}
}

static inline uint32_t pos_delay_step(struct pos_delay *p)
{
	uint32_t m = (p->blk_max > p->prev_max ? p->blk_max : p->prev_max) + 2000u;
	if (m < POS_DELAY_MIN) m = POS_DELAY_MIN;
	if (m > POS_DELAY_MAX) m = POS_DELAY_MAX;
	if (!p->d) p->d = m;
	else if (m > p->d) p->d = m - p->d > POS_DELAY_SLEW ? p->d + POS_DELAY_SLEW : m;
	else p->d = p->d - m > POS_DELAY_SLEW ? p->d - POS_DELAY_SLEW : m;
	return p->d;
}


/* ---- Utility menu ----
 * {u32 count; item[count]} at 0x4621a4 in rbp's .data, items of 52 bytes. The code reaches it only through
 * literal words: UT_TABLE at six places, UT_TABLE + 4 at one. */
#define UT_TABLE	0x4621a4u
#define UT_COUNT	16
#define UT_ITEM_LEN	52
#define UT_MAX		24
static const uint32_t ut_lit_table[6] = { 0xe9014, 0xe91c0, 0xe92fc, 0xe949c, 0xe9500, 0xe9c5c };
#define UT_LIT_ITEMS	0xe9c54u
#define UT_LABEL_MASTER_ATT	0x39e250u	/* "MASTER ATT." */
#define UT_LABEL_MIXER_MODE	0x39e238u	/* "MIXER MODE" */
#define UT_LABEL_LCD_BRIGHTNESS	0x39e350u	/* "LCD BRIGHTNESS" */
/* Pioneer's generic item functions: init (bx lr), start edit, change, slot 6 (returns 0), cancel */
#define UT_FN_NOP	0xe7f3cu
#define UT_FN_EDIT	0xe7f40u
#define UT_FN_CHANGE	0xe7f68u
#define UT_FN_ZERO	0xe7fa0u
#define UT_FN_CANCEL	0xe7fb0u

static inline void put_le32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* One menu item: label, values, count, current = edit = -1, enabled, then the 7 functions. */
static inline void ut_item(uint8_t *it, uint32_t label, uint32_t values, uint32_t count, uint32_t fn_display,
			   uint32_t fn_commit)
{
	const uint32_t w[13] = { label, values, count, 0xffffffffu, 0xffffffffu, 1, UT_FN_NOP, fn_display,
				 UT_FN_EDIT, UT_FN_CHANGE, fn_commit, UT_FN_ZERO, UT_FN_CANCEL };
	int i;
	for (i = 0; i < 13; i++) put_le32(it + 4 * i, w[i]);
}

/* An item to insert after the item whose label pointer is 'after' (Pioneer's or one inserted before it). */
struct ut_ins {
	const uint8_t *item;
	uint32_t after;
	int done;
};

static inline void ut_emit(uint8_t *out, uint32_t *n, const uint8_t *it, struct ut_ins *ins, unsigned n_ins)
{
	uint32_t label = le32_(it);
	unsigned k;
	memcpy(out + (*n)++ * UT_ITEM_LEN, it, UT_ITEM_LEN);
	for (k = 0; k < n_ins; k++)
		if (!ins[k].done && ins[k].after == label) {
			ins[k].done = 1;
			ut_emit(out, n, ins[k].item, ins, n_ins);
		}
}

/* Build the new table: Pioneer's items in order with the insertions placed after their anchors; insertions whose
 * anchor isn't found go to the end. Returns the new count, 0 if it doesn't fit. */
static inline uint32_t ut_build(uint8_t *out, uint32_t max, const uint8_t *orig, uint32_t count, struct ut_ins *ins,
				unsigned n_ins)
{
	uint32_t i, n = 0;
	unsigned k;
	if (count + n_ins > max) return 0;
	for (k = 0; k < n_ins; k++) ins[k].done = 0;
	for (i = 0; i < count; i++) ut_emit(out, &n, orig + i * UT_ITEM_LEN, ins, n_ins);
	for (k = 0; k < n_ins; k++)
		if (!ins[k].done) {
			ins[k].done = 1;
			ut_emit(out, &n, ins[k].item, ins, n_ins);
		}
	return n;
}

/* The text buffers a display function fills (as Pioneer's 0xe8128 does): 512 bytes of UTF-16 at +34 cleared,
 * length in characters at +32. */
static inline void ut_text(uint8_t *buf, const uint16_t *s)
{
	uint16_t n = 0;
	while (s[n] && n < 255) n++;
	memset(buf + 34, 0, 512);
	memcpy(buf + 32, &n, 2);
	memcpy(buf + 34, s, (size_t)n * 2);
}

/* Pioneer's commit logic (0xe8bc4): adopt the edited value if valid and different. Returns 1 if it changed. */
static inline int ut_commit(uint8_t *it, int32_t *newval)
{
	uint32_t edit = le32_(it + 0x10), cur = le32_(it + 0xc);
	uint16_t count;
	memcpy(&count, it + 8, 2);
	if (count <= (uint16_t)edit || edit == cur) return 0;
	put_le32(it + 0xc, edit);
	*newval = (int32_t)edit;
	return 1;
}

/* ---- Master / booth mono (library's snd_pcm_writei hook) ----
 * rbp writes interleaved stereo S24_LE (24 bits in a 32-bit word) to hw:…,0 (master) and hw:…,2 (booth).
 * Mono = (L + R) / 2 on both channels: centred material keeps its level, nothing can clip. g0 -> g1 is the
 * mono amount across this buffer (0 = stereo, 1 = mono), so switching fades over one period (1.45 ms) instead
 * of jumping. The top byte is written the way the source has it (sign-extended or zero). */
static inline int32_t s24_sext(int32_t raw) { return (int32_t)((uint32_t)raw << 8) >> 8; }

static inline int32_t s24_like(int32_t raw, int32_t v)
{
	int ext = ((uint32_t)raw >> 24) == ((raw & 0x800000) ? 0xffu : 0u);
	return ext ? v : (int32_t)((uint32_t)v & 0xffffffu);
}

static inline void mono_mix_s24(int32_t *dst, const int32_t *src, unsigned long frames, float g0, float g1)
{
	unsigned long i;
	for (i = 0; i < frames; i++) {
		int32_t l = s24_sext(src[2 * i]), r = s24_sext(src[2 * i + 1]), m = (l + r) >> 1, ol, or_;
		if (g0 == 1.0f && g1 == 1.0f) {
			ol = or_ = m;
		} else {
			float g = g0 + (g1 - g0) * (float)(i + 1) / (float)frames;
			float dl = g * (float)(m - l), dr = g * (float)(m - r);
			ol = l + (int32_t)(dl + (dl >= 0 ? 0.5f : -0.5f));
			or_ = r + (int32_t)(dr + (dr >= 0 ? 0.5f : -0.5f));
		}
		dst[2 * i] = s24_like(src[2 * i], ol);
		dst[2 * i + 1] = s24_like(src[2 * i + 1], or_);
	}
}

/* Which output a PCM is: 1 master, 2 booth, 0 anything else (headphones, capture). */
static inline int pcm_role(const char *name, int stream)
{
	size_t n = name ? strlen(name) : 0;
	if (stream != 0 || n < 3 || strncmp(name, "hw:", 3) != 0) return 0;
	if (name[n - 2] == ',' && name[n - 1] == '0') return 1;
	if (name[n - 2] == ',' && name[n - 1] == '2') return 2;
	return 0;
}


/* The headphone mixer object in rbp 2.21 (mixerengine::HeadPhone):
 * word 0 = vtable 0x37a3f8, +0x2c mode word (1 = stereo blend = normal, 0 = split; read by the audio
 * thread on every period), +0x28 byte "master routed", smoothers with the same step count at
 * +0x4c/+0x7c/+0xac and current gains at +0x40/+0x70/+0xa0. A candidate must match all of it. */
#define HP_VTABLE	0x37a3f8u
#define HP_OBJ_LEN	0xc0
#define HP_MODE_OFF	0x2c

static inline uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static inline int hp_gain_ok(const uint8_t *p)
{
	float g;
	uint32_t u = le32(p);
	memcpy(&g, &u, 4);
	return g == g && g >= -0.001f && g <= 16.0f;	/* finite, plausible */
}

static inline int hp_object_plausible(const uint8_t *o)
{
	uint32_t steps = le32(o + 0x4c);
	return le32(o) == HP_VTABLE && le32(o + HP_MODE_OFF) <= 1 && o[0x28] <= 1 &&
	       steps > 0 && steps < 100000 && le32(o + 0x7c) == steps && le32(o + 0xac) == steps &&
	       hp_gain_ok(o + 0x40) && hp_gain_ok(o + 0x70) && hp_gain_ok(o + 0xa0);
}

/* ---- Colour waveforms ----
 * Pioneer draws each column of a deck's detail waveform with 0x1caf58(deck, col, start, end, zoom): r0-r3, zoom in s0
 * (GCC's local calling convention), called only from the per-deck column loops at 0x1cdebc / 0x1cdff0 in gui_task.
 *   ctx = 0x10f0208 (the routine's first instruction loads it into r12); obj = **(ctx + 32*deck + 4) = the deck object
 *   at 0x28d78a0 + deck*0x2ee1c: +0 entry count, +0x2ee18 buffer of {height 0..46, whiteness 0..7} per entry,
 *   +0x2ee10 12 bytes per entry (byte 8: cue/loop shading). gui_task fills the buffer from PWV3 once per loaded track
 *   (0x12a040): height = (b & 31) * 46 / 31, whiteness = b >> 5, at most 540000 entries, index = PWV3 index.
 *   rbp's count is 20 more than the file's (the tag length minus 4); its last 20 entries come from the bytes
 *   after rbp's copy of PWV3, so they are random.
 *   h = height of start (1 < zoom <= 32: the maximum over [start, end)), 0 -> 1, >= 45 -> 45; colour = blue palette
 *   0x419d20[min(whiteness of start, 7)]. Rows y = 0..44 at canvas row 126*deck + 61 - y (canvas = *(ctx + 0x40),
 *   536 px per row): y < h colour, else the shading of start: none 0, bit 1 0xb300, bit 2 0x3186 (wins). The caller
 *   mirrors rows 0..61 into 62..123 afterwards.
 * Installed once in the constructor (no thread runs yet): the first instruction becomes a branch to a sequence at
 * 0x59ec8 (after the meter and frame-rate sequences, in the never-called function). If the word wave_fn is non-zero it
 * jumps there with every argument untouched, else it does the original instruction and goes on at 0x1caf5c. From +16
 * the same sequence is Pioneer's routine as a function the library can call. Switching only writes wave_fn. */
#define WAVE_PCS __attribute__((pcs("aapcs-vfp")))	/* the float in s0, as rbp passes it */
typedef void wave_col_fn(uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom) WAVE_PCS;

#define WAVE_SITE	0x1caf58u
#define WAVE_SITE_ORIG	0xe59fc19cu	/* ldr r12, [pc, #0x19c]   r12 = ctx */
#define WAVE_RESUME	0x1caf5cu
#define WAVE_LIT_CTX	0x1cb0fcu	/* the routine's literals: ctx, palette */
#define WAVE_LIT_PAL	0x1cb100u
#define WAVE_CTX	0x010f0208u
#define WAVE_PAL	0x419d20u
#define WAVE_CAVE	0x59ec8u
#define WAVE_CAVE_WORDS	8
#define WAVE_ORIG	(WAVE_CAVE + 16)
static const uint32_t wave_cave_orig[WAVE_CAVE_WORDS] = {
	0xeb0a8f7f, 0xe5940000, 0xeafffff3, 0xe59f605c, 0xe5d63000, 0xe3530000, 0x1afffff7, 0xe59f2050
};
#define WAVE_OBJ0	0x28d78a0u	/* deck objects, deck 1 right after deck 0 */
#define WAVE_OBJ_STEP	0x2ee1cu
#define WAVE_BUF0	0x2500618u	/* {height, whiteness} buffers */
#define WAVE_BUF_STEP	1080000u
#define WAVE_FLAGS0	0x18a4518u	/* 12 bytes per entry */
#define WAVE_FLAGS_STEP	6480000u
#define WAVE_OFF_FLAGS	0x2ee10u
#define WAVE_OFF_BUF	0x2ee18u
#define WAVE_MAX	540000u		/* entries per deck: 1 h at 150 per second */
#define WAVE_EXTRA	32u		/* a deck may have this many entries more than the file (20 measured) */
#define WAVE_W		536		/* canvas px per row */
#define WAVE_DECK_ROWS	126
#define WAVE_MID	61		/* a deck's centre row */
#define WAVE_HALF	45		/* rows drawn upwards from it */
static const uint16_t wave_blue[8] = { 0x09f1, 0x0af7, 0x037f, 0x0d5e, 0x55be, 0x757f, 0x757f, 0xcf3f };	/* 0x419d20 */

static inline void wave_cave_build(uint32_t *w, uint32_t fn_word_addr)
{
	w[0] = 0xe59fc010;	/* ldr r12, [pc, #16]  -> w[6] */
	w[1] = 0xe59cc000;	/* ldr r12, [r12]      wave_fn */
	w[2] = 0xe35c0000;	/* cmp r12, #0 */
	w[3] = 0x112fff1c;	/* bxne r12            the library's column function, arguments untouched */
	w[4] = 0xe59fc004;	/* ldr r12, [pc, #4]   -> w[7]: Pioneer's first instruction */
	w[5] = arm_b(WAVE_CAVE + 20, WAVE_RESUME);
	w[6] = fn_word_addr;
	w[7] = WAVE_CTX;
}

static inline uint8_t pwv3_height(uint8_t b) { return (uint8_t)((b & 31) * 46 / 31); }

/* PWV5 entry (big-endian u16: red 15-13, green 12-10, blue 9-7, height 6-2) -> RGB565. 0 = black = no colour. */
static inline uint16_t pwv5_rgb565(uint16_t v)
{
	static const uint8_t c5[8] = { 0, 4, 9, 13, 18, 22, 27, 31 };	/* (x * 31 + 3) / 7 */
	static const uint8_t c6[8] = { 0, 9, 18, 27, 36, 45, 54, 63 };
	return (uint16_t)(c5[v >> 13] << 11 | c6[(v >> 10) & 7] << 5 | c5[(v >> 7) & 7]);
}

static inline uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* rekordbox analysis file (.DAT/.EXT/.2EX): "PMAI", u32 header length, u32 file length, then tags of 4 chars, u32
 * header length, u32 tag length (big-endian). Returns the tag's start with *hl and *tl, or NULL if it is missing or
 * the file is inconsistent before it (sizes outside the file). */
static inline const uint8_t *anlz_tag(const uint8_t *d, size_t n, const char *tag, uint32_t *hl, uint32_t *tl)
{
	size_t o;
	if (n < 12 || memcmp(d, "PMAI", 4) != 0) return NULL;
	o = be32(d + 4);
	if (o < 12) return NULL;
	for (; o <= n && n - o >= 12; o += *tl) {
		*hl = be32(d + o + 4);
		*tl = be32(d + o + 8);
		if (*hl < 12 || *tl < *hl || *tl > n - o) return NULL;
		if (memcmp(d + o, tag, 4) == 0) return d + o;
	}
	return NULL;
}

/* A waveform tag's header has the entry size and count at +12/+16; the entries start at its header length. Returns
 * them and *count, or NULL if the tag is missing or anything is inconsistent (other entry size, more entries than
 * bytes). */
static inline const uint8_t *anlz_entries(const uint8_t *d, size_t n, const char *tag, uint32_t size, uint32_t *count)
{
	uint32_t hl, tl, c;
	const uint8_t *p = anlz_tag(d, n, tag, &hl, &tl);
	if (!p || hl < 20 || be32(p + 12) != size) return NULL;
	c = be32(p + 16);
	if (c == 0 || c > (tl - hl) / size) return NULL;
	*count = c;
	return p + hl;
}

/* Does a deck buffer of count entries hold exactly this PWV3 data (n entries, at most WAVE_MAX), followed by at most
 * WAVE_EXTRA entries of anything (rbp reads 20 bytes past PWV3)? */
static inline int wave_matches(const uint8_t *pwv3, uint32_t n, const uint8_t *buf, uint32_t count)
{
	uint32_t i;
	if (n == 0 || count < n || count - n > WAVE_EXTRA || count > WAVE_MAX) return 0;
	for (i = 0; i < n; i++)
		if (buf[2 * i] != pwv3_height(pwv3[i]) || buf[2 * i + 1] != pwv3[i] >> 5) return 0;
	return 1;
}

/* Fingerprint of a deck buffer: its count and 16 entries spread over it (no division: the RX's core has none). */
static inline uint32_t wave_sig(uint32_t count, const uint8_t *buf)
{
	uint32_t h = 2166136261u ^ count, k;
	if (count == 0 || count > WAVE_MAX) return h;
	for (k = 1; k <= 16; k++) {
		uint32_t i = (uint32_t)(((uint64_t)count * (k * 3855u)) >> 16);	/* ≈ count * k / 17, < count */
		h = (h ^ buf[2 * i]) * 16777619u;
		h = (h ^ buf[2 * i + 1]) * 16777619u;
	}
	return h;
}

/* One column as 0x1caf58 draws it. rgb = a colour per entry (n of them; 0 = none) or NULL: Pioneer's blue. With
 * colours, a column covering several entries takes the colour of its tallest one (Pioneer: the first one's). */
static inline void wave_draw_col(uint16_t *canvas, uint32_t deck, uint32_t col, const uint8_t *buf, const uint8_t *flags,
				 uint32_t start, uint32_t end, float zoom, const uint16_t *rgb, uint32_t n)
{
	uint32_t h = buf[2 * start], top = start, i, y;
	uint16_t c = 0, *px;
	uint8_t f = flags[12 * start + 8];
	if (zoom > 1.0f && zoom <= 32.0f)	/* false for NaN, as Pioneer's vcmpe/ble/bls */
		for (i = start + 1; i < end; i++)
			if (buf[2 * i] > h) {
				h = buf[2 * i];
				top = i;
			}
	if (h == 0)
		h = 1;
	else if (h > WAVE_HALF)
		h = WAVE_HALF;
	if (rgb && top < n) c = rgb[top];
	if (!c) c = wave_blue[buf[2 * start + 1] < 7 ? buf[2 * start + 1] : 7];
	px = canvas + (WAVE_DECK_ROWS * deck + WAVE_MID) * WAVE_W + col;
	for (y = 0; y < WAVE_HALF; y++, px -= WAVE_W)
		*px = y < h ? c : !(f & 6) ? 0 : (f & 4) ? 0x3186 : 0xb300;
}

/* ---- 3-band detail waveform ----
 * PWV7 in the .2EX beside the .EXT: 3 bytes per entry, low, mid, high (measured against the audio), as many as
 * PWV3. Drawn the way the CDJ-2000NXS2 three_band mod draws it: each byte clamped to 0..128 and made a step of 1..31
 * (low and mid linear, high on a raised cosine), 1.5 rows per step (1..45 rows up from the centre; rbp mirrors them
 * as always). Every row gets the colour of the bands that reach it: low blue, mid amber, high white, overlaps
 * blended. The worker turns each entry into its three row counts once (band_rows); a column takes each band's
 * maximum over the entries Pioneer's rule gives it. */
static const uint8_t band_hi31[129] = {	/* ceil(31 * (0.5 - 0.5 * cos(pi * v / 128))) */
	0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2,
	2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5,
	5, 5, 6, 6, 6, 6, 7, 7, 7, 8, 8, 8, 9, 9, 9, 10,
	10, 10, 11, 11, 12, 12, 12, 13, 13, 13, 14, 14, 14, 15, 15, 16,
	16, 16, 17, 17, 18, 18, 18, 19, 19, 19, 20, 20, 20, 21, 21, 22,
	22, 22, 23, 23, 23, 24, 24, 24, 25, 25, 25, 26, 26, 26, 26, 27,
	27, 27, 27, 28, 28, 28, 28, 29, 29, 29, 29, 29, 30, 30, 30, 30,
	30, 30, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31,
	31,
};
/* Row colour by the bands that reach it (low 4 | mid 2 | high 1), overlaps blended as the NXS2 mod does.
 * rekordbox looks the same. */
static const uint16_t band_rgb[8] = { 0x0000, 0xffff, 0xfd20, 0xff9a, 0x02bc, 0xd6ff, 0xb341, 0xf75a };
/* The cue/loop shading in 3-band: dark red-brown, as Pioneer's 0xb300 is the low + mid blend's colour. */
#define BAND_LOOP 0x50c0

/* Rows per half for one PWV7 entry: out[0..2] = low, mid, high, each 1..WAVE_HALF. */
static inline void band_rows(const uint8_t *e, uint8_t *out)
{
	uint32_t k;
	for (k = 0; k < 3; k++) {
		uint32_t v = e[k] < 128 ? e[k] : 128;
		uint32_t step = k < 2 ? (31 * v + 127) >> 7 : band_hi31[v], r;
		if (step < 1) step = 1;
		r = 3 * step >> 1;
		out[k] = (uint8_t)(r > WAVE_HALF ? WAVE_HALF : r);
	}
}

/* One column in 3-band: Pioneer's entry range (wave_draw_col), canvas and shading (bit 1 BAND_LOOP); the rows of each band from b (3
 * per entry, n entries). A column that starts past the track's entries (rbp's extra ones) is Pioneer's blue one. */
static inline void wave_draw_col3(uint16_t *canvas, uint32_t deck, uint32_t col, const uint8_t *buf, const uint8_t *flags,
				  uint32_t start, uint32_t end, float zoom, const uint8_t *b, uint32_t n)
{
	uint32_t lo, mi, hi, i, y, last = start + 1;
	uint8_t f = flags[12 * start + 8];
	uint16_t *px;
	if (start >= n) {
		wave_draw_col(canvas, deck, col, buf, flags, start, end, zoom, NULL, 0);
		return;
	}
	if (zoom > 1.0f && zoom <= 32.0f && end > last)
		last = end < n ? end : n;
	lo = b[3 * start];
	mi = b[3 * start + 1];
	hi = b[3 * start + 2];
	for (i = start + 1; i < last; i++) {
		if (b[3 * i] > lo) lo = b[3 * i];
		if (b[3 * i + 1] > mi) mi = b[3 * i + 1];
		if (b[3 * i + 2] > hi) hi = b[3 * i + 2];
	}
	px = canvas + (WAVE_DECK_ROWS * deck + WAVE_MID) * WAVE_W + col;
	for (y = 0; y < WAVE_HALF; y++, px -= WAVE_W) {
		uint32_t k = (y < lo) << 2 | (y < mi) << 1 | (y < hi);
		*px = k ? band_rgb[k] : !(f & 6) ? 0 : (f & 4) ? 0x3186 : BAND_LOOP;
	}
}

/* ---- Colour overview ----
 * The overview strip is a 300 x 34 RGB565 surface per deck, drawn by 0x1f8518 (no arguments). Its only caller is the
 * bl at 0x1fb3e8 in the view handler 0x1f98d8 (gui_task), on every pass while the deck has an overview (flag at
 * 0x10829d8 + 4 * deck, cleared when the track goes):
 *   deck = *0x123cd50, surface = *(0x123cd50 + 0x10 + 4 * deck); lock it (0x13ca98: pixels, pitch in bytes; non-zero
 *   = failed), clear 34 rows, then for x = 0..299 the entry s = 0, 1, 2, 3, 5, 6, 7, 9, ... (every multiple of 4 but 0
 *   skipped: 400 -> 300), stopping at the first height 0: a bar of h * 34 / 26 rows (at most 34) up from the bottom
 *   row, colour 0x41cf20[min(whiteness, 6)] (+6 if 0x121da8() != 0: it returns 0); unlock (0x13cb00). The played
 *   part is another surface over it (0x1f86e0).
 *   The entries are {height, whiteness} pairs at 0x18a2ee4 + 900 * deck: gui_task copies them there when a track is
 *   loaded (0x12a620): PWAV from the .DAT (400 bytes: height = b & 31, whiteness = b >> 5), then normalises the
 *   heights (0x127ec4): f = max ? min(2500 / max, 252) : 252, h = h * f / 100.
 * Installed with the column sequence: the bl at 0x1fb3e8 goes to a sequence at 0x59ee8 that jumps to the function in
 * ov_fn if it is non-zero (lr untouched: it returns to 0x1fb3ec), else on to 0x1f8518. In RGB mode the library draws
 * the strip exactly so, with a colour per entry from PWV4 (the .EXT's colour overview: 1200 entries, three per PWAV
 * entry), when a published track's overview is byte for byte what rbp holds; anything else is Pioneer's routine. */
#define OV_SITE		0x1fb3e8u
#define OV_SITE_ORIG	0xebfff44au	/* bl 0x1f8518 */
#define OV_ORIG		0x1f8518u
#define OV_LIT		0x1f86d4u	/* the routine's literals: OV_VIEW, OV_BUF, OV_PAL - 0x160 */
#define OV_VIEW		0x0123cd50u	/* the deck being drawn; + 0x10 + 4 * deck: its surface */
#define OV_BUF		0x018a2ee4u
#define OV_DECK_BYTES	900u		/* per deck: 400 pairs, then 100 PWV2 bytes */
#define OV_PAL		0x41cf20u
#define OV_LOCK		0x13ca98u
#define OV_UNLOCK	0x13cb00u
#define OV_STUB		0x121da8u
#define OV_CAVE		0x59ee8u	/* right after the column sequence */
#define OV_CAVE_WORDS	6
#define OV_N		400		/* PWAV entries */
#define OV_P4		1200		/* PWV4 entries */
#define OV_W		300
#define OV_H		34
static const uint32_t ov_stub_orig[2] = { 0xe3a00000, 0xe12fff1e };	/* mov r0, #0; bx lr */
static const uint32_t ov_cave_orig[OV_CAVE_WORDS] = { 0xe3a03001, 0xe3a00054, 0xe5c63000, 0xe5c23000, 0xebfecea3, 0xe1a07000 };
static const uint16_t ov_blue[7] = { 0x42d3, 0x42d3, 0x42d3, 0x42d3, 0x6d1e, 0x6d1e, 0x00cc };	/* 0x41cf20 */

typedef void ov_orig_fn(void);
typedef int ov_lock_fn(uint32_t surface, void **px, uint32_t *pitch);
typedef void ov_unlock_fn(uint32_t surface);

static inline void ov_cave_build(uint32_t *w, uint32_t fn_word_addr)
{
	w[0] = 0xe59fc00c;	/* ldr r12, [pc, #12]  -> w[5] */
	w[1] = 0xe59cc000;	/* ldr r12, [r12]      ov_fn */
	w[2] = 0xe35c0000;	/* cmp r12, #0 */
	w[3] = 0x112fff1c;	/* bxne r12            the library's routine */
	w[4] = arm_b(OV_CAVE + 16, OV_ORIG);
	w[5] = fn_word_addr;
}

/* PWAV (in the .DAT): header +12 the entry count, +16 0x00010000; one byte per entry. NULL unless it has OV_N. */
static inline const uint8_t *anlz_pwav(const uint8_t *d, size_t n)
{
	uint32_t hl, tl;
	const uint8_t *p = anlz_tag(d, n, "PWAV", &hl, &tl);
	return p && hl >= 16 && be32(p + 12) == OV_N && tl - hl >= OV_N ? p + hl : NULL;
}

/* The overview entries rbp makes from a PWAV (0x12a620, 0x127ec4): OV_N {height, whiteness} pairs. */
static inline void ov_expect(const uint8_t *pwav, uint8_t *ov)
{
	uint32_t i, m = 0, f;
	for (i = 0; i < OV_N; i++)
		if ((pwav[i] & 31u) > m) m = pwav[i] & 31u;
	f = m ? 2500 / m : 252;
	if (f > 252) f = 252;
	for (i = 0; i < OV_N; i++) {
		ov[2 * i] = (uint8_t)((pwav[i] & 31u) * f / 100);
		ov[2 * i + 1] = pwav[i] >> 5;
	}
}

/* A colour per PWAV entry from PWV4 (OV_P4 entries of 6 bytes; bytes 3, 4, 5 red, green, blue as beat-link reads
 * them): the sum over its three entries, scaled so the strongest channel is full, RGB565. 0 = none (all three 0). */
static inline void ov_colours(const uint8_t *p4, uint16_t *ovc)
{
	uint32_t i, j;
	for (i = 0; i < OV_N; i++) {
		uint32_t r = 0, g = 0, b = 0, m;
		for (j = 3 * i; j < 3 * i + 3; j++) {
			r += p4[6 * j + 3];
			g += p4[6 * j + 4];
			b += p4[6 * j + 5];
		}
		m = r > g ? r : g;
		if (b > m) m = b;
		ovc[i] = m ? (uint16_t)((r * 255 / m) >> 3 << 11 | (g * 255 / m) >> 2 << 5 | (b * 255 / m) >> 3) : 0;
	}
}

/* 3-band overview from PWV6 (the .2EX: OV_P4 entries of 3 bytes, low, mid, high). Per PWAV entry the rows of low,
 * of low + mid and of all three (each 1..OV_H), stacked up from the bottom, as the CDJ-2000NXS2 three_band mod
 * computes them: weighted 1.2 low, 0.6 mid and 1.2 * 128 * C(high) (C the raised cosine), over the track's largest
 * unweighted stack (clamped to 1..128); of the 3 PWV6 entries of a PWAV entry the one with the tallest stack. */
static const uint8_t band_c8[129] = {	/* round(128 * (0.5 - 0.5 * cos(pi * h / 128))) */
	0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 4, 4,
	5, 5, 6, 7, 8, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18,
	19, 20, 21, 22, 23, 25, 26, 27, 28, 30, 31, 32, 34, 35, 37, 38,
	40, 41, 42, 44, 45, 47, 48, 50, 52, 53, 55, 56, 58, 59, 61, 62,
	64, 66, 67, 69, 70, 72, 73, 75, 76, 78, 80, 81, 83, 84, 86, 87,
	88, 90, 91, 93, 94, 96, 97, 98, 100, 101, 102, 103, 105, 106, 107, 108,
	109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 120, 121, 122, 123,
	123, 124, 124, 125, 125, 126, 126, 126, 127, 127, 127, 128, 128, 128, 128, 128,
	128,
};

static inline void ov_bands(const uint8_t *p6, uint8_t *b3)
{
	uint32_t i, j, k, d = 1;
#define OV_CLAMP(v) ((v) < 128 ? (uint32_t)(v) : 128u)
	for (j = 0; j < OV_P4; j++) {
		uint32_t u = OV_CLAMP(p6[3 * j]) + OV_CLAMP(p6[3 * j + 1]) + band_c8[OV_CLAMP(p6[3 * j + 2])];
		if (u > d) d = u;
	}
	if (d > 128) d = 128;
	for (i = 0; i < OV_N; i++) {
		uint32_t st[3] = { 0, 0, 0 };
		for (j = 3 * i; j < 3 * i + 3; j++) {
			uint32_t l = 6 * OV_CLAMP(p6[3 * j]), m = l + 3 * OV_CLAMP(p6[3 * j + 1]);
			uint32_t f = m + 6 * band_c8[OV_CLAMP(p6[3 * j + 2])];
			if (j == 3 * i || f > st[2]) {
				st[0] = l;
				st[1] = m;
				st[2] = f;
			}
		}
		for (k = 0; k < 3; k++) {
			uint32_t r = (OV_H * st[k] + 5 * d - 1) / (5 * d);	/* ceil(OV_H * stack / D), stacks * 5 */
			b3[3 * i + k] = (uint8_t)(r < 1 ? 1 : r > OV_H ? OV_H : r);
		}
	}
#undef OV_CLAMP
}

/* The strip as 0x1f8518 draws it into the locked surface (pitch px per row). ov = the deck's pairs; rgb = a colour per
 * entry (0 = none) or NULL: Pioneer's colours. With b3 (ov_bands) the bars are the stacked bands instead. */
static inline void ov_strip(uint16_t *px, uint32_t pitch, const uint8_t *ov, const uint16_t *rgb, const uint8_t *b3)
{
	uint32_t x, y, s = 0;
	memset(px, 0, (size_t)pitch * 2 * OV_H);
	for (x = 0; x < OV_W && ov[2 * s]; x++) {
		uint32_t bar = (uint32_t)((uint64_t)(34u * ov[2 * s]) * 0x4ec4ec4fu >> 35) & 0xff, w = ov[2 * s + 1];
		uint16_t c = rgb ? rgb[s] : 0, *p = px + pitch * (OV_H - 1) + x;
		if (!c) c = ov_blue[w < 6 ? w : 6];
		if (bar > OV_H) bar = OV_H;
		if (b3)
			for (y = 0; y < OV_H; y++, p -= pitch)
				*p = y < b3[3 * s] ? band_rgb[4] : y < b3[3 * s + 1] ? band_rgb[2] : y < b3[3 * s + 2] ? band_rgb[1] : 0;
		else
			for (y = 0; y < OV_H; y++, p -= pitch) *p = y < bar ? c : 0;
		if (!(++s & 3)) s++;
	}
}

/* LOOP ON OVERVIEW. rbp's UI keeps per deck a block of 20 16-byte records
 * at OVL_REC + OVL_STEP * deck (hot cues and memory points follow); the first is the deck's current cue or loop:
 * byte 3 the type, +4 in (ms), +8 out (ms, -1 for a cue). Type bits seen: 0x02 set, 0x04 a loop, 0x10 active,
 * 0x20 stored (exited); 02 = only a cue, 16 = loop playing, 26 = loop exited. The big waveform
 * shades the same loop orange-brown (active) or grey (stored), from its per-entry flags. On the overview the loop's
 * columns (in / end .. out / end of the 300) get the same shade behind the bars, and a 2-row line on top so a loud
 * passage or a 4-beat loop (1-2 columns) still shows; at least OVL_MIN_W columns, clamped to the strip, so a loop
 * running past the track's end runs to the strip's end. */
#define OVL_REC		0x018a35f0u
#define OVL_STEP	0x140u
#define OVL_T_LOOP	0x04u
#define OVL_T_ACTIVE	0x10u
#define OVL_T_STORED	0x20u
#define OVL_RECS	15u		/* the current record, 4 hot cues, 10 memory points; an all-zero type ends the list */
#define OVL_MIN_W	2u
#define OVL_LINE	2u
#define OVL_BG_ACTIVE	0xb300u		/* the big waveform's loop shade (0x1caf58) */
#define OVL_BG_STORED	0x3186u		/* its stored-loop grey */
#define OVL_LN_ACTIVE	0xfc60u		/* orange */
#define OVL_LN_STORED	0x8410u		/* mid grey */

/* A loop played from a hot cue (or a memory point) gets the active bit in its own record,
 * and the current record drops to 06. Which record to mark, from the deck's block (w = 4 words per record, the first
 * OVL_RECS): the first active loop (0x04 and 0x10) of any record, else the current record if it is a stored loop
 * (0x04 and 0x20), else none (-1). */
static inline int ovl_pick(const uint32_t *w, uint32_t n)
{
	uint32_t i;
	for (i = 0; i < n; i++) {
		uint32_t t = w[4 * i] >> 24;
		if (!t) break;
		if ((t & (OVL_T_LOOP | OVL_T_ACTIVE)) == (OVL_T_LOOP | OVL_T_ACTIVE)) return (int)i;
	}
	return n && ((w[0] >> 24) & (OVL_T_LOOP | OVL_T_STORED)) == (OVL_T_LOOP | OVL_T_STORED) ? 0 : -1;
}

/* The columns [*x0, *x1] (inclusive) and the colours for a deck's current record; 0 if there is nothing to mark. */
static inline int ovl_cols(uint32_t type, uint32_t in_ms, uint32_t out_ms, uint32_t end_ms, uint32_t *x0, uint32_t *x1,
			   uint16_t *bg, uint16_t *line)
{
	uint64_t a, b;
	if (!(type & OVL_T_LOOP) || out_ms == 0xffffffffu || out_ms <= in_ms || !end_ms || in_ms >= end_ms) return 0;
	a = (uint64_t)in_ms * OV_W / end_ms;
	b = ((uint64_t)out_ms * OV_W + end_ms - 1) / end_ms;	/* exclusive, rounded up */
	if (b > OV_W) b = OV_W;
	if (b < a + OVL_MIN_W) b = a + OVL_MIN_W;
	if (b > OV_W) {
		b = OV_W;
		a = OV_W - OVL_MIN_W;
	}
	*x0 = (uint32_t)a;
	*x1 = (uint32_t)b - 1;
	*bg = type & OVL_T_ACTIVE ? OVL_BG_ACTIVE : OVL_BG_STORED;
	*line = type & OVL_T_ACTIVE ? OVL_LN_ACTIVE : OVL_LN_STORED;
	return 1;
}

/* A 4-beat loop is 2-3 columns, and while it plays rbp's 2-column playhead stands on it, so
 * almost nothing of the mark showed. Columns [*x0, *x1] narrower than OVL_WIDE grow to OVL_WIDE around their middle,
 * clamped to the strip, so the mark shows on both sides of the playhead. */
#define OVL_WIDE	6u
static inline void ovl_centre(uint32_t *x0, uint32_t *x1)
{
	uint32_t a = *x0, b = *x1 + 1, m;
	if (b - a >= OVL_WIDE) return;
	m = (a + b) / 2;
	a = m >= OVL_WIDE / 2 ? m - OVL_WIDE / 2 : 0;
	b = a + OVL_WIDE;
	if (b > OV_W) {
		b = OV_W;
		a = OV_W - OVL_WIDE;
	}
	*x0 = a;
	*x1 = b - 1;
}

/* Into a drawn strip (pitch px per row): background pixels (0) of columns x0..x1 in bg, their top OVL_LINE rows in
 * line. The bars keep their colours. */
static inline void ovl_paint(uint16_t *px, uint32_t pitch, uint32_t x0, uint32_t x1, uint16_t bg, uint16_t line)
{
	uint32_t x, y;
	for (y = 0; y < OV_H; y++) {
		uint16_t *r = px + pitch * y;
		for (x = x0; x <= x1 && x < OV_W; x++)
			if (y < OVL_LINE) r[x] = line;
			else if (!r[x]) r[x] = bg;
	}
}

/* ---- SPLIT WAVEFORM IN SLIP ----
 * rbp draws each deck's big waveform as its top half only (the column loop: bar 0x1caf58, beat ticks 0x1cb104, marker
 * icons 0x1cb6a0, rows 0..61 of the deck), copies rows 61..0 into rows 62..123 (the mirror) and then pastes the two
 * 5-row marker strips (0x1cb3c4(deck), the bl at SL_SITE0 / SL_SITE1). While SLIP has the deck playing somewhere else
 * than the slip position (ui::tPlayerStatEx +0x34 has SL_F_ON and SL_F_SPLIT), the library runs the same column loop
 * a second time: the bottom half keeps the mirror of what you hear, and the top half is drawn again from the slip
 * position, where the track will be when you let go.
 * The slip position: ui::tPlayerStatEx (vtable SL_VT, one per deck on the heap, deck 2's SL_PAIR after deck 1's),
 * +0x12c ms, equal to the play position (+0x0c) until they part. */
#define SL_SITE0	0x1cdf80u	/* bl 0x1cb3c4, r0 = 0 */
#define SL_SITE1	0x1ce0a8u	/* bl 0x1cb3c4, r0 = 1 */
#define SL_SITE0_ORIG	0xebfff50fu
#define SL_SITE1_ORIG	0xebfff4c5u
#define SL_STRIPS	0x1cb3c4u	/* rbp: paste the marker strips, (deck) */
#define SL_TICKS	0x1cb104u	/* rbp: beat ticks, (deck, col, start, end, zoom s0, other deck's zoom s1, u16 *state) */
#define SL_MARKS	0x1cb6a0u	/* rbp: marker icons, (deck, col, start, end) */
#define SL_CAVE		0x57f40u	/* TS_CAVE + 9 words, in the never-called function (free up to 0x57f98) */
#define SL_CAVE_WORDS	2
static const uint32_t sl_cave_orig[SL_CAVE_WORDS] = { 0xe3a03001u, 0xe3a00054u };
#define SL_VT		0x421098u	/* ui::tPlayerStatEx */
#define SL_HEAP0	0x0298c000u	/* the end of rbp's .bss (0x298bd38), page up: the heap starts here */
#define SL_PAIR		0x7a0u		/* deck 2's object after deck 1's */
#define SL_O_LEN	0x08u
#define SL_O_FLAGS	0x34u
#define SL_O_SLIP	0x12cu
#define SL_F_ON		0x080000u
#define SL_F_SPLIT	0x100000u
#define SL_G44		0x44u		/* ctx + 0x44: written by the tick routine, kept around the second pass */
#define SL_ROWS		62u		/* a deck's top half, rows 0..61 */
#define SL_STRIP_TOP	0x48u		/* ctx + this + 4 * deck: the top marker strip (rows 0..4), filled by the column loop */
#define SL_STRIP_BOT	0x50u		/* the bottom one (rows 119..123) */
#define SL_STRIP_ROWS	5u		/* 0x14f0 bytes each */

/* The veneer: ldr pc, [pc, #-4] and the function's address (r0 = deck, lr = back into rbp's draw). */
static inline void sl_cave_build(uint32_t *w, uint32_t fn)
{
	w[0] = 0xe51ff004u;
	w[1] = fn;
}

/* rbp's column range for a playhead column pc and the end column ec (wv +0x0c / +0x10, 0x1ce714): columns
 * [*c0, *c1), entry offset pc - 268 (as a u32, added to the column). */
static inline void sl_range(uint32_t pc, uint32_t ec, uint32_t *c0, uint32_t *c1, uint32_t *off)
{
	uint32_t r = ec - pc;
	*c0 = pc <= 268u ? 268u - pc : 0u;
	*off = pc - 268u;
	*c1 = r < 268u ? r + 267u : (uint32_t)WAVE_W;
}

/* One column's entries as rbp computes them: start = 0.5 + zoom * (col + off), end = start + zoom, truncated. */
static inline void sl_entries(uint32_t col, uint32_t off, float zoom, uint32_t *start, uint32_t *end)
{
	float a = 0.5f + zoom * (float)(uint32_t)(col + off);
	float b = zoom + a;
	*start = (uint32_t)a;
	*end = (uint32_t)b;
}

/* Split: SLIP on and the positions apart. */
static inline int sl_split(uint32_t flags)
{
	return (flags & (SL_F_ON | SL_F_SPLIT)) == (SL_F_ON | SL_F_SPLIT);
}

/* Both positions are drawn for a display time about a frame in the
 * past (SMOOTH). With the split flag read at draw time, one frame after the release could show both halves at the old
 * place before the jump. So each stamped copy carries the slip track's value and the flag (bit 31), and the
 * split is decided for the display time. While not split the slip track gets the snapshot's play position (when the
 * status agrees with it within SL_AGREE_MS), so the two drawn positions are the same when they meet: no twitch. */
#define SL_SPLIT_BIT	0x80000000u
#define SL_AGREE_MS	50u
#define SL_HOLD_US	200000u		/* after the last split display time: stay split while the drawn positions differ */
#define SL_HIST		16u
static inline uint32_t sl_sample(uint32_t flags, uint32_t slip, uint32_t snap)
{
	if (sl_split(flags)) return (slip & ~SL_SPLIT_BIT) | SL_SPLIT_BIT;
	return (slip > snap ? slip - snap : snap - slip) < SL_AGREE_MS ? snap : slip & ~SL_SPLIT_BIT;
}

/* The flag of the copies, by time (filled in order, read for a display time). */
struct sl_hist { uint64_t t[SL_HIST]; uint8_t f[SL_HIST]; uint32_t n; };
static inline void sl_hist_put(struct sl_hist *h, uint64_t t, int f)
{
	h->t[h->n % SL_HIST] = t;
	h->f[h->n % SL_HIST] = (uint8_t)(f != 0);
	h->n++;
}
/* The flag of the newest copy at or before tau; 0 if none is kept. */
static inline int sl_hist_at(const struct sl_hist *h, uint64_t tau)
{
	uint32_t i, k = h->n < SL_HIST ? h->n : SL_HIST;
	for (i = 1; i <= k; i++) {
		uint32_t j = (h->n - i) % SL_HIST;
		if (h->t[j] <= tau) return h->f[j];
	}
	return 0;
}
/* Draw the split for this display time: the flag, or shortly after it while the drawn columns still differ by 2+. */
static inline int sl_show(int flag, uint64_t last_split, uint64_t tau, uint32_t pc_slip, uint32_t pc_play)
{
	uint32_t d = pc_slip > pc_play ? pc_slip - pc_play : pc_play - pc_slip;
	if (flag) return 1;
	return last_split && tau >= last_split && tau - last_split <= SL_HOLD_US && d >= 2;
}

/* A track's colours, made by the worker from its .EXT file (PWV3 kept to recognise it in a deck's buffer). Only
 * the worker changes or frees one, and only while it is on no deck and no column or overview call can still hold it. */
struct wave_track {
	uint32_t n;			/* entries, at most WAVE_MAX */
	uint32_t sig[2];		/* per deck: the buffer fingerprint it was matched with */
	uint32_t count[2];		/* per deck: the deck's entry count then (n to n + WAVE_EXTRA) */
	uint32_t key;			/* the file it came from (path, size and modification times) */
	uint32_t file;			/* its path alone (0 = unknown): a newer copy of the file replaces this one */
	uint32_t used;			/* LRU stamp */
	uint32_t added;			/* when it was cached (wave_cache.gen): the newest of equal copies wins */
	const uint16_t *rgb;		/* colour per entry, 0 = none */
	const uint8_t *pwv3;
	const uint8_t *ovp;		/* the overview pairs rbp makes from the .DAT (OV_N), or NULL */
	const uint16_t *ovc;		/* and a colour for each, 0 = none */
	const uint8_t *bands;		/* 3-band rows per entry (band_rows, 3 * n), or NULL */
	const uint8_t *ov3;		/* the overview's 3-band rows (ov_bands, 3 * OV_N; only with ovp), or NULL */
};

/* A track from the bytes of its .EXT file: PWV3 and PWV5 with the same number of entries (one malloc). NULL if
 * either is missing or broken, or no memory. With the .DAT's PWAV (dat may be NULL) and the .EXT's PWV4 also the
 * overview, else ovp and ovc are NULL. With the .2EX (x2 may be NULL): PWV7 with PWV3's count gives bands, PWV6 (and
 * the overview) ov3; else they are NULL. */
static inline struct wave_track *wave_track_new(const uint8_t *ext, size_t len, const uint8_t *dat, size_t dlen,
						const uint8_t *x2, size_t x2len, uint32_t key)
{
	uint32_t n3, n5, n4 = 0, n7 = 0, n6 = 0, n, i;
	const uint8_t *p3 = anlz_entries(ext, len, "PWV3", 1, &n3);
	const uint8_t *p5 = anlz_entries(ext, len, "PWV5", 2, &n5);
	const uint8_t *p4 = anlz_entries(ext, len, "PWV4", 6, &n4);
	const uint8_t *pa = dat ? anlz_pwav(dat, dlen) : NULL;
	const uint8_t *p7 = x2 ? anlz_entries(x2, x2len, "PWV7", 3, &n7) : NULL;
	const uint8_t *p6 = x2 ? anlz_entries(x2, x2len, "PWV6", 3, &n6) : NULL;
	size_t ovb;
	struct wave_track *t;
	uint16_t *rgb, *ovc;
	uint8_t *pw, *b7, *b6;
	if (!p3 || !p5 || n3 != n5) return NULL;
	if (!p4 || n4 != OV_P4) pa = NULL;
	if (n7 != n3) p7 = NULL;
	if (!pa || n6 != OV_P4) p6 = NULL;
	n = n3 < WAVE_MAX ? n3 : WAVE_MAX;
	ovb = (pa ? 4 * OV_N : 0) + (p7 ? 3 * (size_t)n : 0) + (p6 ? 3 * OV_N : 0);
	t = malloc(sizeof *t + (size_t)n * 3 + ovb);
	if (!t) return NULL;
	rgb = (uint16_t *)(t + 1);
	ovc = rgb + n;
	pw = (uint8_t *)(ovc + (pa ? OV_N : 0));
	b7 = pw + n + (pa ? 2 * OV_N : 0);
	b6 = b7 + (p7 ? 3 * (size_t)n : 0);
	for (i = 0; i < n; i++) {
		rgb[i] = pwv5_rgb565((uint16_t)(p5[2 * i] << 8 | p5[2 * i + 1]));
		pw[i] = p3[i];
		if (p7) band_rows(p7 + 3 * i, b7 + 3 * i);
	}
	memset(t, 0, sizeof *t);
	if (pa) {
		ov_colours(p4, ovc);
		ov_expect(pa, pw + n);
		t->ovc = ovc;
		t->ovp = pw + n;
	}
	if (p7) t->bands = b7;
	if (p6) {
		ov_bands(p6, b6);
		t->ov3 = b6;
	}
	t->n = n;
	t->key = key;
	t->rgb = rgb;
	t->pwv3 = pw;
	return t;
}

struct wave_env {
	uintptr_t base;			/* 0 in rbp; the tests put rbp's addresses into a buffer */
	uint32_t ctx;			/* WAVE_CTX */
	wave_col_fn *orig;		/* Pioneer's routine (WAVE_ORIG) */
	struct wave_track *pub[2];	/* set by the worker: the track on each deck, NULL = Pioneer's colours */
	uint32_t inflight;		/* column calls that may hold a track: the worker frees one only at 0 */
	uint32_t ours, stock;		/* columns drawn, read by the log */
	ov_orig_fn *ov_orig;		/* Pioneer's overview routine (OV_ORIG) */
	ov_lock_fn *ov_lock;		/* OV_LOCK */
	ov_unlock_fn *ov_unlock;	/* OV_UNLOCK */
	uint32_t ov_ours, ov_stock;	/* overviews drawn, read by the log */
	struct wave_track *ovpub[2];	/* set by the worker (ov_step): the cached track whose overview is rbp's for the deck */
};

/* The column function in RGB (bands 0) or 3-band mode. Draws with the deck's track only if every address is the
 * expected one, Pioneer's buffer still holds what the track was matched with (count and fingerprint, on every column:
 * ~0.3 ms per frame, and no frame can mix two tracks) and, in 3-band, the track has bands; anything else is
 * Pioneer's own routine. */
static inline void wave_col_any(struct wave_env *e, int bands, uint32_t deck, uint32_t col, uint32_t start, uint32_t end,
				float zoom)
{
	if (deck < 2 && col < WAVE_W && start < WAVE_MAX && end <= WAVE_MAX) {
#define WAVE_U32(a) (*(const uint32_t *)(e->base + (a)))
		uint32_t p = WAVE_U32(e->ctx + 32 * deck + 4);
		uint32_t obj = p ? WAVE_U32(p) : 0;
		if (obj == WAVE_OBJ0 + deck * WAVE_OBJ_STEP) {
			uint32_t count = WAVE_U32(obj);
			uint32_t buf = WAVE_U32(obj + WAVE_OFF_BUF);
			uint32_t flags = WAVE_U32(obj + WAVE_OFF_FLAGS);
			uint32_t canvas = WAVE_U32(e->ctx + 0x40);
#undef WAVE_U32
			if (buf == WAVE_BUF0 + deck * WAVE_BUF_STEP && flags == WAVE_FLAGS0 + deck * WAVE_FLAGS_STEP && canvas &&
			    count <= WAVE_MAX) {
				const uint8_t *b = (const uint8_t *)(e->base + buf);
				struct wave_track *t;
				__atomic_add_fetch(&e->inflight, 1, __ATOMIC_SEQ_CST);
				t = __atomic_load_n(&e->pub[deck], __ATOMIC_SEQ_CST);
				if (t && t->count[deck] == count && t->sig[deck] == wave_sig(count, b) && (!bands || t->bands)) {
					if (bands)
						wave_draw_col3((uint16_t *)(e->base + canvas), deck, col, b,
							       (const uint8_t *)(e->base + flags), start, end, zoom, t->bands, t->n);
					else
						wave_draw_col((uint16_t *)(e->base + canvas), deck, col, b,
							      (const uint8_t *)(e->base + flags), start, end, zoom, t->rgb, t->n);
					__atomic_sub_fetch(&e->inflight, 1, __ATOMIC_RELEASE);
					__atomic_add_fetch(&e->ours, 1, __ATOMIC_RELAXED);
					return;
				}
				__atomic_sub_fetch(&e->inflight, 1, __ATOMIC_RELEASE);
			}
		}
	}
	__atomic_add_fetch(&e->stock, 1, __ATOMIC_RELAXED);
	e->orig(deck, col, start, end, zoom);
}

static inline void wave_col_run(struct wave_env *e, uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom)
{
	wave_col_any(e, 0, deck, col, start, end, zoom);
}

static inline void wave_col_run3(struct wave_env *e, uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom)
{
	wave_col_any(e, 1, deck, col, start, end, zoom);
}

/* The overview routine in RGB (bands 0) or 3-band mode. Draws with a published track (the deck's, else the other
 * deck's: the same track may be on both) only if its overview is exactly what rbp holds for the deck now (800 bytes,
 * on every call) and, in 3-band, it has the 3-band overview; then with the same lock, clearing and columns as
 * Pioneer, from the track's copy. Anything else is Pioneer's routine. */
static inline void ov_any(struct wave_env *e, int bands)
{
	uint32_t d = *(const uint32_t *)(e->base + OV_VIEW);
	if (d < 2) {
		const uint8_t *buf = (const uint8_t *)(e->base + OV_BUF + OV_DECK_BYTES * d);
		struct wave_track *t = NULL;
		uint32_t k;
		__atomic_add_fetch(&e->inflight, 1, __ATOMIC_SEQ_CST);
		/* the deck's and the other deck's detail tracks, then the deck's overview track (published as soon as rbp's
		 * overview buffer matches a cached track: in colour from its first frame, not only once the detail matched) */
		for (k = 0; k < 3; k++) {
			t = __atomic_load_n(k < 2 ? &e->pub[d ^ k] : &e->ovpub[d], __ATOMIC_SEQ_CST);
			if (t && t->ovp && (!bands || t->ov3) && memcmp(buf, t->ovp, 2 * OV_N) == 0) break;
		}
		if (k < 3) {
			uint32_t s = *(const uint32_t *)(e->base + OV_VIEW + 0x10 + 4 * d), pitch = 0;
			void *px = NULL;
			if (s && e->ov_lock(s, &px, &pitch) == 0) {
				if (px) ov_strip(px, pitch >> 1, t->ovp, bands ? NULL : t->ovc, bands ? t->ov3 : NULL);
				e->ov_unlock(s);
			}
			__atomic_sub_fetch(&e->inflight, 1, __ATOMIC_RELEASE);
			__atomic_add_fetch(&e->ov_ours, 1, __ATOMIC_RELAXED);
			return;
		}
		__atomic_sub_fetch(&e->inflight, 1, __ATOMIC_RELEASE);
	}
	__atomic_add_fetch(&e->ov_stock, 1, __ATOMIC_RELAXED);
	e->ov_orig();
}

static inline void ov_run(struct wave_env *e)
{
	ov_any(e, 0);
}

static inline void ov_run3(struct wave_env *e)
{
	ov_any(e, 1);
}

/* ---- The worker's side: a few tracks cached, matched to the decks' buffers, published. ---- */
#define WAVE_SLOTS 4
struct wave_cache {
	struct wave_track *slot[WAVE_SLOTS];
	uint32_t stamp, gen;		/* LRU clock; tracks added so far (each track keeps its number in added) */
	uint32_t seen[2], tried[2];	/* per deck: the fingerprint and gen of the last match attempt */
	int dirty;			/* a track was taken off a deck and no quiet moment has been seen since */
	uint32_t matched, dropped;	/* counters for the log */
};

/* What deck d's buffer holds (read from rbp's memory), or 0 if it holds nothing usable. */
static inline int wave_deck(const struct wave_env *e, uint32_t d, uint32_t *count, const uint8_t **buf, uint32_t *sig)
{
	uintptr_t obj = e->base + WAVE_OBJ0 + d * WAVE_OBJ_STEP;
	uint32_t c = *(const uint32_t *)obj, b = *(const uint32_t *)(obj + WAVE_OFF_BUF);
	if (b != WAVE_BUF0 + d * WAVE_BUF_STEP || c == 0 || c > WAVE_MAX) return 0;
	*count = c;
	*buf = (const uint8_t *)(e->base + b);
	*sig = wave_sig(c, *buf);
	return 1;
}

/* May the worker change or free tracks that are on no deck? Only once a quiet moment (no column call running) has
 * been seen after the last one came off a deck. quiet(e) waits a little for one. */
static inline int wave_settled(struct wave_env *e, struct wave_cache *c, int (*quiet)(struct wave_env *))
{
	if (c->dirty && quiet(e)) c->dirty = 0;
	return !c->dirty;
}

static inline struct wave_track *wave_find(struct wave_cache *c, uint32_t key)
{
	int k;
	for (k = 0; k < WAVE_SLOTS; k++)
		if (c->slot[k] && c->slot[k]->key == key) {
			c->slot[k]->used = ++c->stamp;
			return c->slot[k];
		}
	return NULL;
}

/* Cache a new track: in place of an older copy of its file on no deck (rbp writes cues into the files), else
 * in a free slot, else in place of the least recently used one on no deck. 0 = not taken (caller frees it). */
static inline int wave_add(struct wave_env *e, struct wave_cache *c, struct wave_track *t, int (*quiet)(struct wave_env *))
{
	int k, v = -1;
	if (t->file && wave_settled(e, c, quiet))
		for (k = 0; k < WAVE_SLOTS && v < 0; k++)
			if (c->slot[k] && c->slot[k]->file == t->file && c->slot[k] != e->pub[0] && c->slot[k] != e->pub[1]
			    && c->slot[k] != e->ovpub[0] && c->slot[k] != e->ovpub[1]
			    ) {
				free(c->slot[k]);
				c->slot[k] = NULL;
				v = k;
			}
	for (k = 0; k < WAVE_SLOTS && v < 0; k++)
		if (!c->slot[k]) v = k;
	if (v < 0) {
		if (!wave_settled(e, c, quiet)) {
			c->dropped++;
			return 0;
		}
		for (k = 0; k < WAVE_SLOTS; k++)
			if (c->slot[k] != e->pub[0] && c->slot[k] != e->pub[1]
			    && c->slot[k] != e->ovpub[0] && c->slot[k] != e->ovpub[1]
			    && (v < 0 || c->slot[k]->used < c->slot[v]->used))
				v = k;
		if (v < 0) {
			c->dropped++;
			return 0;
		}
		free(c->slot[v]);
	}
	t->used = ++c->stamp;
	c->slot[v] = t;
	t->added = ++c->gen;
	return 1;
}

/* One look at both decks (every 50 ms). A deck's track comes off at once when its buffer changed (count or
 * fingerprint); a cached track goes on when it holds exactly the deck's PWV3 data, checked again after the
 * comparison (gui_task may refill the buffer meanwhile). Returns the decks whose track changed (bit 0/1). */
static inline int wave_step(struct wave_env *e, struct wave_cache *c, int (*quiet)(struct wave_env *))
{
	uint32_t d;
	int k, changed = 0;
	for (d = 0; d < 2; d++) {
		uint32_t count = 0, sig = 0;
		const uint8_t *buf = NULL;
		struct wave_track *t = e->pub[d];
		int ok = wave_deck(e, d, &count, &buf, &sig);
		if (t && (!ok || t->count[d] != count || t->sig[d] != sig)) {
			__atomic_store_n(&e->pub[d], (struct wave_track *)NULL, __ATOMIC_SEQ_CST);
			c->dirty = 1;
			c->seen[d] = 0;	/* the same track may come back on this deck: look it up again then */
			changed |= 1 << d;
			t = NULL;
		}
		if (t || !ok || (sig == c->seen[d] && c->gen == c->tried[d]) || !wave_settled(e, c, quiet)) continue;
		c->seen[d] = sig;
		c->tried[d] = c->gen;
		/* of several matching copies (a file read again after a new export, same waveform), the newest */
		for (k = 0, t = NULL; k < WAVE_SLOTS; k++)
			if (c->slot[k] && (!t || c->slot[k]->added > t->added) && wave_matches(c->slot[k]->pwv3, c->slot[k]->n, buf, count))
				t = c->slot[k];
		if (t && wave_sig(count, buf) == sig) {
			t->sig[d] = sig;
			t->count[d] = count;
			t->used = ++c->stamp;
			__atomic_store_n(&e->pub[d], t, __ATOMIC_SEQ_CST);
			c->matched++;
			changed |= 1 << d;
		}
	}
	return changed;
}

/* The overviews (every 50 ms, after wave_step): a deck's overview track comes off as soon as rbp's overview buffer
 * no longer holds its overview (a new track loaded: c->dirty as in wave_step, so it isn't freed while a draw may use
 * it); a deck without one gets the newest cached track whose overview is exactly rbp's 800 bytes. ov_any compares
 * the bytes again on every draw. Returns the decks whose overview track changed (bit 0/1). */
static inline int ov_step(struct wave_env *e, struct wave_cache *c)
{
	uint32_t d;
	int k, changed = 0;
	for (d = 0; d < 2; d++) {
		const uint8_t *buf = (const uint8_t *)(e->base + OV_BUF + OV_DECK_BYTES * d);
		struct wave_track *t = e->ovpub[d], *n = NULL;
		if (t && t->ovp && memcmp(buf, t->ovp, 2 * OV_N) == 0) continue;
		for (k = 0; k < WAVE_SLOTS; k++)
			if (c->slot[k] && c->slot[k]->ovp && (!n || c->slot[k]->added > n->added) &&
			    memcmp(buf, c->slot[k]->ovp, 2 * OV_N) == 0)
				n = c->slot[k];
		if (n == t) continue;
		__atomic_store_n(&e->ovpub[d], n, __ATOMIC_SEQ_CST);
		if (t) c->dirty = 1;
		if (n) n->used = ++c->stamp;
		changed |= 1 << d;
	}
	return changed;
}


/* ---------- rbp's LED frames ---------- */
#define LED_BYTES		20


/* ---------- beat jump ----------
 * SHIFT + AUTO BEAT LOOP opens a subpage of the AUTO BEAT LOOP pad mode: pad 1 = back A, pad 2 = forward A, pad 3 =
 * back B, pad 4 = forward B beats (Utility BEAT JUMP A / B: 1, 2, 4, 8, 16, 32). The jump keeps the position within
 * the beat, along the track's rekordbox beat grid (PQTZ in the .DAT), and goes through rbp's own set-position
 * (0x6b274, as hot cues do). Two hooks in rbp's key handlers, each a branch at the handler's first instruction to a
 * sequence in the never-called DjEngineIF::setEqualizerRange (0x57ebc, 55 words free): it calls the library with the
 * handler's arguments (key object, event); -1 = go on with rbp's handler (the first instruction, then the rest),
 * else that value is the handler's result and rbp never sees the event. */
#define BJ_SIZES	6
static const uint8_t bj_beats[BJ_SIZES] = { 1, 2, 4, 8, 16, 32 };
static const char *const bj_name[BJ_SIZES] = { "1", "2", "4", "8", "16", "32" };
#define BJ_A_DEFAULT	0		/* 1 beat */
#define BJ_B_DEFAULT	2		/* 4 beats */
#define BJ_MAX_BEATS	16384u		/* 2 h at 136 BPM */
#define BJ_RATE		44.1		/* rbp's positions are samples at 44.1 kHz (console jump: ms * 44.1) */

/* rbp: the key objects (ui::Player, one per deck), the engine and its players */
#define BJ_OBJ_ID	0x26		/* u8: 1 = deck 1, 2 = deck 2 */
#define BJ_OBJ_SHIFT	0x34		/* u8: SHIFT held (key 0x4103) */
#define BJ_OBJ_MODE	0x7c		/* i32 pad mode: 0 HOT CUE, 1 hot cue delete, 2 AUTO BEAT LOOP, 3 LOOP SPLIT */
#define BJ_OBJ_HELD	0x80		/* list head of held pads: empty when it points to itself */
#define BJ_EV_KEY	8		/* u16 key code */
#define BJ_EV_TYPE	0xb		/* low nibble: the event type */
/* Event types as rbp's pad handler (0x235450) treats them: 0 press (adds the pad to the held list +0x80), 2 release
 * (removes it), 1 ignored (returns 0). rbp must see
 * the release of every press it saw: its pad mode buttons act only with no pad in the held list. */
#define BJ_EV_PRESS	0
#define BJ_EV_RELEASE	2
#define BJ_KEY_PAD1	0x4117u
#define BJ_MODE_ABL	2
#define BJ_ENGINE	0x1079cb0u	/* PlayEngine* (0 until rbp made it) */
#define BJ_ENG_PLAYERS	0xc		/* Player *[2] */
#define BJ_GET_POS	0x4410cu	/* int (engine, player): position, or the pending seek target */
#define BJ_SET_POS	0x6b274u	/* void (Player *, int samples): clamped to [-88200, length - 1] */

/* The .DAT's beat grid: PQTZ header (24 bytes: tag, header length, tag length, 0, 0x80000, count), then per beat
 * u16 beat in bar, u16 tempo * 100, u32 time in ms (big-endian). Copies up to max times into ms; returns the count,
 * or 0 if the tag is missing, broken, shorter than 2 beats or not strictly ascending. */
static inline uint32_t anlz_pqtz(const uint8_t *d, size_t n, uint32_t *ms, uint32_t max)
{
	uint32_t hl, tl, c, i;
	const uint8_t *p = anlz_tag(d, n, "PQTZ", &hl, &tl);
	if (!p || hl < 24) return 0;
	c = be32(p + 20);
	if (c < 2 || c > (tl - hl) / 8) return 0;
	if (c > max) c = max;
	for (i = 0; i < c; i++) {
		ms[i] = be32(p + hl + 8 * i + 4);
		if (i && ms[i] <= ms[i - 1]) return 0;
	}
	return c;
}

/* Where a jump of 'beats' (signed) from position pos (samples) lands on the grid ms[0..n): the same fraction of the
 * beat, beats grid beats away (before the first beat and after the last, the grid goes on at the first/last beat's
 * length). A target before the track start goes to 0; one past the last beat is refused. Returns samples or -1. */
static inline int64_t bj_target(const uint32_t *ms, uint32_t n, int64_t pos, int beats)
{
	double t = (double)pos / BJ_RATE, x, f, tt;
	uint32_t lo = 0, hi = n - 1, i;
	if (n < 2) return -1;
	if (t < ms[0])
		x = (t - ms[0]) / (double)(ms[1] - ms[0]);
	else if (t >= ms[n - 1])
		x = (n - 1) + (t - ms[n - 1]) / (double)(ms[n - 1] - ms[n - 2]);
	else {
		while (hi - lo > 1) {	/* ms[lo] <= t < ms[hi] */
			uint32_t mid = lo + (hi - lo) / 2;
			if (ms[mid] <= t) lo = mid; else hi = mid;
		}
		x = lo + (t - ms[lo]) / (double)(ms[hi] - ms[lo]);
	}
	x += beats;
	if (x > (double)(n - 1) + 1e-3) return -1;	/* a position on a beat, rounded to samples, may be a hair past it */
	if (x > (double)(n - 1)) x = n - 1;
	if (x < 0)
		tt = ms[0] + x * (double)(ms[1] - ms[0]);
	else {
		i = (uint32_t)x;
		f = x - i;
		tt = i == n - 1 ? ms[n - 1] : ms[i] + f * (double)(ms[i + 1] - ms[i]);
	}
	if (tt <= 0) return 0;
	return (int64_t)(tt * BJ_RATE + 0.5);
}

/* Per deck: the subpage and which pads the mod took the press of (their releases are the mod's too). */
struct bj_deck {
	uint8_t sub;
	uint8_t held;
};

/* AUTO BEAT LOOP key. rbp's handler always runs (it acts on a press with no pad held: sets AUTO BEAT LOOP mode, or
 * nothing if it is already on). With SHIFT the subpage toggles (on if it wasn't showing), without SHIFT it closes. */
static inline int bj_abl(struct bj_deck *d, int type, int shift, int pads_held, int mode)
{
	if (type != BJ_EV_PRESS || pads_held) return -1;
	d->sub = shift ? !(d->sub && mode == BJ_MODE_ABL) : 0;
	return -1;
}

/* A pad (0..3). On the subpage in AUTO BEAT LOOP mode a press is the mod's (*beats = the jump), and so is every
 * later event of that pad up to and including its release, even if the subpage closes meanwhile (rbp never saw the
 * press, so it must not see the release). Anything else is rbp's; a press in another mode closes the subpage (HOT CUE
 * or LOOP SPLIT was chosen meanwhile). A press of a pad the mod still counts as held (a lost release) clears it first,
 * so a stale bit can never swallow rbp's release. Returns -1 = rbp's, 1 = taken. */
static inline int bj_pad(struct bj_deck *d, int pad, int type, int mode, int a, int b, int *beats)
{
	uint8_t bit;
	*beats = 0;
	if (pad < 0 || pad > 3) return -1;
	bit = (uint8_t)(1u << pad);
	if (type == BJ_EV_PRESS) {
		d->held = (uint8_t)(d->held & ~bit);
		if (d->sub && mode == BJ_MODE_ABL) {
			d->held |= bit;
			*beats = (pad & 1 ? 1 : -1) * (pad < 2 ? a : b);
			return 1;
		}
		if (mode != BJ_MODE_ABL) d->sub = 0;
		return -1;
	}
	if (d->held & bit) {
		if (type == BJ_EV_RELEASE) d->held = (uint8_t)(d->held & ~bit);
		return 1;
	}
	return -1;
}

/* Does deck d show the subpage (the LED flashes)? */
static inline int bj_showing(const struct bj_deck *d, int mode)
{
	return d->sub && mode == BJ_MODE_ABL;
}

/* The subpage's LEDs. While deck d shows the subpage, the mod owns these bits in rbp's LED frame;
 * otherwise rbp's own frame goes through. A 0 bit is the panel's own dim level, not dark.
 *  - AUTO BEAT LOOP: 0.5 s bright, 0.5 s dim, starting bright (the CUE blink is 3 per second).
 *  - pads: dim, the pressed pad bright while held and at least BJ_PAD_LIT_US (a quick tap shows).
 * bj_pad_led: {byte, mask}; mask 0 would leave that pad to rbp. Byte 2 / byte 6
 * are the deck's pad-mode byte: pads 1-4 0x80 0x40 0x20 0x10, (0x08 ?), HOT CUE 0x04, AUTO BEAT LOOP 0x02, LOOP SPLIT 0x01. */
#define BJ_FLASH_US	500000u
#define BJ_PAD_LIT_US	150000u
static const uint8_t bj_abl_led[2][2] = { { 2, 0x02 }, { 6, 0x02 } };
static const uint8_t bj_pad_led[2][4][2] = {
	{ { 2, 0x80 }, { 2, 0x40 }, { 2, 0x20 }, { 2, 0x10 } },	/* deck 1 pads 1-4 */
	{ { 6, 0x80 }, { 6, 0x40 }, { 6, 0x20 }, { 6, 0x10 } },	/* deck 2 pads 1-4 */
};

#define BJ_LED_ON	0x01	/* the subpage shows: the mod owns the bits */
#define BJ_LED_BRIGHT	0x02	/* AUTO BEAT LOOP bright now */
#define BJ_LED_PADS	4	/* pads lit: bits 4..7 */

/* The UI thread's view of one deck. seq: the key thread counts each taken pad press (one byte per pad). */
struct bj_lights {
	uint64_t t_on;		/* when the subpage started showing (the flash phase) */
	uint64_t until[4];	/* a tapped pad stays lit until then */
	uint8_t seq[4];		/* the press counts seen so far */
	uint8_t showing;
};

/* One UI tick at t: the state byte for bj_led_apply (0 = rbp's own LEDs). */
static inline uint8_t bj_lights_step(struct bj_lights *L, int showing, uint8_t held, const volatile uint8_t *seq,
				     uint64_t t)
{
	uint8_t st, lit = 0;
	int p;
	for (p = 0; p < 4; p++) {
		uint8_t s = seq[p];
		if (s != L->seq[p]) {
			L->seq[p] = s;
			L->until[p] = t + BJ_PAD_LIT_US;
		}
		if ((held >> p & 1) || t < L->until[p]) lit |= (uint8_t)(1u << p);
	}
	if (!showing) {
		L->showing = 0;
		return 0;
	}
	if (!L->showing) {
		L->showing = 1;
		L->t_on = t;
	}
	st = BJ_LED_ON | (uint8_t)(lit << BJ_LED_PADS);
	if ((t - L->t_on) % (2ull * BJ_FLASH_US) < BJ_FLASH_US) st |= BJ_LED_BRIGHT;
	return st;
}

/* Deck d's subpage bits into a frame (bytes 0..19; the caller seals it). Returns 1 if a byte changed. */
static inline int bj_led_apply(uint8_t *f, int d, uint8_t st)
{
	int p, changed = 0;
	if (!(st & BJ_LED_ON) || d < 0 || d > 1) return 0;
	{
		uint8_t b = bj_abl_led[d][0], m = bj_abl_led[d][1], v;
		v = st & BJ_LED_BRIGHT ? (uint8_t)(f[b] | m) : (uint8_t)(f[b] & ~m);
		changed |= v != f[b];
		f[b] = v;
	}
	for (p = 0; p < 4; p++) {
		uint8_t b = bj_pad_led[d][p][0], m = bj_pad_led[d][p][1], v;
		if (!m) continue;
		v = st >> (BJ_LED_PADS + p) & 1 ? (uint8_t)(f[b] | m) : (uint8_t)(f[b] & ~m);
		changed |= v != f[b];
		f[b] = v;
	}
	return changed;
}

/* Are the pad LEDs known? */
static inline int bj_pad_leds_known(void)
{
	int d, p, n = 0;
	for (d = 0; d < 2; d++)
		for (p = 0; p < 4; p++) n += bj_pad_led[d][p][1] != 0;
	return n;
}

/* ---- On air on the jog lights ----
 * rbp's mixer engine at [OA_ENGINE] holds a vector [eng+0 .. eng+4) of channel objects (DjEngineIF::setChannelFader
 * 0x5744c, setCrossFader 0x578c8): channel id +0x14 (0 = CH1, 1 = CH2), fader +0x144 (0..1), fader gain after the CH
 * FADER CURVE +0x118, crossfader assign +0x178 (0 THRU = gain 1), crossfader value +0x180, crossfader gain after the
 * curve +0x150 (all floats but the id and assign). A channel is on air when both gains are above 0: the numbers the
 * audio uses. The jog light: deck 1 byte 1 0x01, deck 2 byte 5 0x01, lit while the jog is touched.
 * Utility JOG LIGHT: TOUCH = Pioneer's touch light, ON AIR = lit while that channel is on air, no touch feedback. */
#define OA_ENGINE	0x107a1b0u
#define OA_MAX_CH	8
#define OA_CH_ID	0x14
#define OA_CH_FADER_GAIN 0x118
#define OA_CH_XF_GAIN	0x150
#define OA_CH_FADER	0x144
#define OA_CH_XF_ASSIGN	0x178
#define OA_CH_LEN	0x184
static const uint8_t oa_jog_led[2][2] = { { 1, 0x01 }, { 5, 0x01 } };
enum { JOG_TOUCH, JOG_ONAIR, JOG_MODES };

struct oa_channel {
	float fader, fader_gain, xf_gain;
	uint32_t assign;
};

/* Plausible values (a stale or wrong pointer must never light anything)? */
static inline int oa_plausible(const struct oa_channel *c)
{
	return c->fader >= 0.0f && c->fader <= 1.0001f && c->fader_gain >= 0.0f && c->fader_gain <= 4.0f &&
	       c->xf_gain >= 0.0f && c->xf_gain <= 4.0f && c->assign <= 2;
}

static inline int oa_on_air(const struct oa_channel *c)
{
	return c->fader_gain > 0.0f && c->xf_gain > 0.0f;
}

/* The jog light state for the frame: 0 = rbp's own (TOUCH, or the mixer not readable), else OA_LED_ON | the decks
 * on air (bit 0 deck 1, bit 1 deck 2). */
#define OA_LED_ON	0x80
static inline uint8_t oa_led_state(int mode, int readable, unsigned on_air)
{
	if (mode != JOG_ONAIR || !readable) return 0;
	return (uint8_t)(OA_LED_ON | (on_air & 3));
}

/* The jog light bits into a frame (bytes 0..19; the caller seals it). Returns 1 if a byte changed. */
static inline int oa_led_apply(uint8_t *f, uint8_t st)
{
	int d, changed = 0;
	if (!(st & OA_LED_ON)) return 0;
	for (d = 0; d < 2; d++) {
		uint8_t b = oa_jog_led[d][0], m = oa_jog_led[d][1];
		uint8_t v = st >> d & 1 ? (uint8_t)(f[b] | m) : (uint8_t)(f[b] & ~m);
		changed |= v != f[b];
		f[b] = v;
	}
	return changed;
}

/* Settings file key jog-light=on-air, written only when not the default (TOUCH). */
static inline int oa_settings_parse(const char *txt, size_t n)
{
	const char *p = txt, *end = txt + n;
	int mode = JOG_TOUCH;
	while (p < end) {
		const char *eol = memchr(p, '\n', (size_t)(end - p));
		if (!eol) eol = end;
		if (eol - p > 10 && !strncmp(p, "jog-light=", 10)) mode = xdj_word(p + 10, eol, "on-air") ? JOG_ONAIR : JOG_TOUCH;
		p = eol + 1;
	}
	return mode;
}

static inline int oa_settings_format(int mode, char *out, size_t n)
{
	return snprintf(out, n, "%s", mode == JOG_ONAIR ? "jog-light=on-air\n" : "");
}

/* Settings file key hotcue-load=fast|original (Utility TRACK LOADING): background hot cue loading and fast
 * load on or off. Written always, so a later default change does not flip a saved choice; no key = ORIGINAL. */
static inline int hc_settings_parse(const char *txt, size_t n, int def)
{
	const char *p = txt, *end = txt + n;
	int on = def;
	while (p < end) {
		const char *eol = memchr(p, '\n', (size_t)(end - p));
		if (!eol) eol = end;
		if (eol - p > 12 && !strncmp(p, "hotcue-load=", 12)) {
			if (xdj_word(p + 12, eol, "fast")) on = 1;
			else if (xdj_word(p + 12, eol, "original")) on = 0;
		}
		p = eol + 1;
	}
	return on;
}

static inline int hc_settings_format(int on, char *out, size_t n)
{
	return snprintf(out, n, "%s", on ? "hotcue-load=fast\n" : "hotcue-load=original\n");
}

/* Settings file keys overview-loop=off|show (OVERVIEW LOOP) and
 * slip-waveform=original|split (SLIP WAVEFORM). Written always; no key = OFF / ORIGINAL. */
static inline int xdj_onoff_parse(const char *txt, size_t n, const char *key, const char *on_word, const char *off_word,
				  int def)
{
	const char *p = txt, *end = txt + n;
	size_t kl = strlen(key);
	int on = def;
	while (p < end) {
		const char *eol = memchr(p, '\n', (size_t)(end - p));
		if (!eol) eol = end;
		if ((size_t)(eol - p) > kl && !strncmp(p, key, kl)) {
			if (xdj_word(p + kl, eol, on_word)) on = 1;
			else if (xdj_word(p + kl, eol, off_word)) on = 0;
		}
		p = eol + 1;
	}
	return on;
}
static inline int ovl_settings_parse(const char *txt, size_t n, int def)
{
	return xdj_onoff_parse(txt, n, "overview-loop=", "show", "off", def);
}
static inline int ovl_settings_format(int on, char *out, size_t n)
{
	return snprintf(out, n, "%s", on ? "overview-loop=show\n" : "overview-loop=off\n");
}
static inline int slw_settings_parse(const char *txt, size_t n, int def)
{
	return xdj_onoff_parse(txt, n, "slip-waveform=", "split", "original", def);
}
static inline int slw_settings_format(int on, char *out, size_t n)
{
	return snprintf(out, n, "%s", on ? "slip-waveform=split\n" : "slip-waveform=original\n");
}
/* MOD VERSION's value from XDJMOD_VERSION: upper case, the last '-' a space ("2.0-release" -> "2.0 RELEASE"). */
static inline void mv_text(const char *ver, uint16_t *out, size_t n)
{
	size_t i, last = (size_t)-1;
	if (!n) return;
	for (i = 0; ver[i]; i++)
		if (ver[i] == '-') last = i;
	for (i = 0; ver[i] && i + 1 < n; i++) {
		char c = ver[i];
		out[i] = (uint16_t)(i == last ? ' ' : (c >= 'a' && c <= 'z') ? c - 'a' + 'A' : c);
	}
	out[i] = 0;
}

/* Settings file keys beatjump-a=1|2|4|8|16|32 and beatjump-b=…, written only when not the default (older builds
 * skip unknown keys, and drop them when they save). */
struct bj_settings {
	int a, b;	/* index into bj_beats */
};

static inline void bj_settings_parse(struct bj_settings *st, const char *txt, size_t n)
{
	const char *p = txt, *end = txt + n;
	st->a = BJ_A_DEFAULT;
	st->b = BJ_B_DEFAULT;
	while (p < end) {
		const char *eol = memchr(p, '\n', (size_t)(end - p));
		int k, *v = NULL;
		if (!eol) eol = end;
		if (eol - p > 11 && !strncmp(p, "beatjump-a=", 11)) v = &st->a;
		if (eol - p > 11 && !strncmp(p, "beatjump-b=", 11)) v = &st->b;
		if (v)
			for (k = 0; k < BJ_SIZES; k++)
				if (xdj_word(p + 11, eol, bj_name[k])) *v = k;
		p = eol + 1;
	}
}

static inline int bj_settings_format(const struct bj_settings *st, char *out, size_t n)
{
	int a = st->a >= 0 && st->a < BJ_SIZES && st->a != BJ_A_DEFAULT;
	int b = st->b >= 0 && st->b < BJ_SIZES && st->b != BJ_B_DEFAULT;
	return snprintf(out, n, "%s%s%s%s%s%s", a ? "beatjump-a=" : "", a ? bj_name[st->a] : "", a ? "\n" : "",
			b ? "beatjump-b=" : "", b ? bj_name[st->b] : "", b ? "\n" : "");
}

/* The two hooks: sites (rbp's handlers), their first instructions, and the sequences at BJ_CAVE. */
#define BJ_ABL_SITE	0x234b74u
#define BJ_ABL_ORIG	0xe92d4070u	/* push {r4, r5, r6, lr} */
#define BJ_PAD_SITE	0x235450u
#define BJ_PAD_ORIG	0xe1d130b8u	/* ldrh r3, [r1, #8] */
#define BJ_CAVE		0x57ebcu	/* DjEngineIF::setEqualizerRange: nothing calls it or points to it */
#define BJ_SEQ_WORDS	12
#define BJ_CAVE_WORDS	(2 * BJ_SEQ_WORDS)
static const uint32_t bj_cave_orig[BJ_CAVE_WORDS] = {
	0xe92d47f0, 0xe1a05003, 0xe59d4020, 0xe1a08002, 0xe59f60b0, 0xe1a02003, 0xe59f00ac, 0xe1a07001,
	0xe1a03004, 0xebffa8d3, 0xe5960000, 0xe3500000, 0x0a000005, 0xe1a01007, 0xe1a02008, 0xe1a03005,
	0xe58d4020, 0xe8bd47f0, 0xea002ee9, 0xe59f007c, 0xeb0a9768, 0xe5963000, 0xe3530000, 0x0a000003,
};

/* One sequence at 'at' for the handler at 'site' whose first instruction is 'orig'; fn = the library's
 * int fn(void *obj, void *ev). The handler's caller gets fn's result directly when it isn't -1. */
static inline void bj_seq_build(uint32_t *w, uint32_t at, uint32_t site, uint32_t orig, uint32_t fn)
{
	w[0] = 0xe92d500f;	/* push {r0-r3, r12, lr} */
	w[1] = 0xe59fc020;	/* ldr r12, [pc, #32]  -> w[11] */
	w[2] = 0xe12fff3c;	/* blx r12             r0 = fn(obj, ev) */
	w[3] = 0xe3700001;	/* cmn r0, #1 */
	w[4] = 0x0a000002;	/* beq w[8]            -1: rbp's handler */
	w[5] = 0xe28dd004;	/* add sp, sp, #4      drop the saved r0, keep the result */
	w[6] = 0xe8bd500e;	/* pop {r1-r3, r12, lr} */
	w[7] = 0xe12fff1e;	/* bx lr               back to the handler's caller */
	w[8] = 0xe8bd500f;	/* pop {r0-r3, r12, lr} */
	w[9] = orig;		/* the handler's first instruction */
	w[10] = arm_b(at + 40, site + 4);
	w[11] = fn;
}

static inline void bj_cave_build(uint32_t *w, uint32_t abl_fn, uint32_t pad_fn)
{
	bj_seq_build(w, BJ_CAVE, BJ_ABL_SITE, BJ_ABL_ORIG, abl_fn);
	bj_seq_build(w + BJ_SEQ_WORDS, BJ_CAVE + 4 * BJ_SEQ_WORDS, BJ_PAD_SITE, BJ_PAD_ORIG, pad_fn);
}


static inline uint32_t arm_bcond(uint32_t cond, uint32_t from, uint32_t to)
{
	return cond << 28 | 0x0a000000u | (((to - (from + 8)) >> 2) & 0x00ffffffu);
}


/* ---- rbp's track reader ----
 * The library opens its own common::AbstractReader on a track (hot cues, preview). rbp 2.21 addresses; the library
 * checks cd_code[] before it uses any of them. */
#define CD_ENGINE	0x1079cb0u	/* PlayEngine * (DjEngineIF's engine pointer, .bss; literal of 0x54294) */
#define CD_PE_PLAYERS	0xcu		/* PlayEngine: Player *players[] (0x45308) */
#define CD_PL_READER	0xbcu		/* Player: PcmReader * (0x6c40c) */
#define CD_RD_AR	0x3cu		/* PcmReader: its common::AbstractReader base (0x20 bytes) */
#define CD_AR_VT	0x35da08u	/* common::AbstractReader's own vtable address point */
#define CD_AR_SIZE	0x20u
#define CD_AR_HANDLE	0x4u		/* the open file: a 1,712-byte handle */
#define CD_AR_RATE	0xcu		/* output rate asked for (0 = 44.1 kHz) */
#define CD_INFO_LEN	1680u		/* the track info at the start of a handle (0x3dac8 copies it there); path first */
#define CD_INFO_STREAM	0x320u		/* track info: input stream kind for 0x3037c (see cd_own_stream in xdjmod.c) */
#define CD_STREAM_OWN	2u		/* ... kind 2: LocalInputStream behind a juce::BufferedInputStream (own 12 KB) */
#define CD_SLOT_BASE	0x42c180u	/* hot cue slot n (1..4): reader + CD_SLOT_BASE + (n - 1) * CD_SLOT_SIZE (0x3d530) */
#define CD_SLOT_SIZE	0x17afc8u
#define CD_SLOT_STATE	0x0u		/* 2 = filled */
#define CD_SLOT_POS	0x4u		/* cue position, frames */
#define CD_SLOT_DATA	0x8u		/* CD_FRAMES stereo float frames */
#define CD_FRAMES	194040u		/* 4.4 s */
#define CD_PRE		97020u		/* frames before the cue */
#define CD_FN_OPEN	0x3e820u	/* int AbstractReader::open(ar, info): 0 = ok */
#define CD_FN_CLOSE	0x3ebb0u	/* void close(ar): unhook, delete the handle when unused */
#define CD_FN_DEC	0x3ea5cu	/* decoder of ar (handle + 0x690); its vtable + 0x0c = read(dec, start, float *out, frames) */
#define CD_FN_RES	0x3ea6cu	/* resampler of ar (handle + 0x698), 0 when the file is 44.1 kHz */
#define CD_FN_LEN	0x3eaacu	/* length of ar in frames (what the reader's own length thunk 0x3d4b8 calls) */
#define CD_FN_RREAD	0x3f190u	/* read through the resampler: (res, start, float *out, frames) (0x3bc10) */
#define CD_DEC_READ	0xcu

struct cd_code { uint32_t a, w; };
static const struct cd_code cd_code[] = {
	{ 0x3e820u, 0xe59f31a4u }, { 0x3e824u, 0xe280c010u }, { 0x3e828u, 0xe92d41f0u },	/* open */
	{ 0x3ebb0u, 0xe92d4070u }, { 0x3ebb4u, 0xe5906004u },				/* close */
	{ 0x3ea5cu, 0xe5900004u }, { 0x3ea64u, 0x15900690u },				/* decoder */
	{ 0x3ea6cu, 0xe5900004u }, { 0x3ea74u, 0x15900698u },				/* resampler */
	{ 0x3eaacu, 0xe5903004u }, { 0x3eab0u, 0xe3530000u }, { 0x3d4b8u, 0xea00057bu },	/* length */
	{ 0x3f190u, 0xe92d4ff0u }, { 0x3f194u, 0xe1a04000u },				/* resampler read */
	{ 0x2f3d0u, 0xe92d47f0u }, { 0x2f3d4u, 0xed2d8b02u },				/* AbstractFileReadDec read */
	{ 0x3d534u, 0xe30acfc8u }, { 0x3d538u, 0xe340c017u },				/* slot size */
	{ 0x3d53cu, 0xe30c3180u }, { 0x3d540u, 0xe3403042u },				/* slot base */
	{ 0x54294u, 0xe59f50b4u }, { 0x54350u, CD_ENGINE },				/* engine pointer */
	{ 0x45308u, 0xe597300cu }, { 0x4530cu, 0xe7930105u },				/* players[] */
	{ 0x6c40cu, 0xe59000bcu },							/* Player -> reader */
	{ 0x35db20u, 0x0003975cu }, { 0x35db84u, 0x00039754u }, { 0x35da08u, 0x0003d3d0u },	/* vtables */
};
#define CD_CODE_N (sizeof cd_code / sizeof cd_code[0])

/* The window stock reads for a cue at pos in a track of len frames (0x393d4): start frame in the file, offset in the
 * slot (cues closer than CD_PRE to the start), frames to read. The same unsigned arithmetic as rbp. */
struct cd_win { uint32_t start, off, count; };
static inline void cd_window(uint32_t pos, uint32_t len, struct cd_win *w)
{
	uint32_t avail;
	if (pos > CD_PRE) { w->start = pos - CD_PRE; w->off = 0; }
	else { w->start = 0; w->off = CD_PRE - pos; }
	w->count = CD_FRAMES - w->off;
	avail = len - w->start;
	if (w->count >= avail) w->count = avail;
}


/* Stock's way of reading a cue window: after the Player seeks the play stream to a cue (0x39d64: read start
 * = cue - 30, so seek = -30), the reader fills its ring forward from that point Q in 10,240-frame blocks (0x3c180 mode
 * 0) and backward in 40,960-frame blocks ending at Q (mode 1, the block nearest the file start shorter), every block
 * through the resampler in 512-frame calls (0x3bb9c), and the resampler restarts whenever a call doesn't continue the
 * last one (0x3f190 -> 0x3f05c). cd_plan lists the reads that cover the window: forward either as one run or as
 * 10,240-frame blocks (fblk), backward blocks until the window's start is covered; each run [a, b) is read in
 * CD_STOCK_CHUNK calls from a. Executed latest start first, every run starts fresh. */
#define CD_STOCK_CHUNK	512u
#define CD_FWD_BLOCK	10240u
#define CD_BACK_BLOCK	40960u
#define CD_RUNS		64u
struct cd_run { uint32_t a, b; };
static inline unsigned cd_plan(uint32_t pos, uint32_t len, int32_t seek, int fblk, struct cd_run *r, unsigned max)
{
	struct cd_win w;
	int64_t q = (int64_t)pos + seek;
	uint32_t Q, w1, end, e;
	unsigned n = 0;
	cd_window(pos, len, &w);
	if (!w.count || len == 0) return 0;
	Q = q < 0 ? 0 : q >= (int64_t)len ? len - 1 : (uint32_t)q;
	w1 = w.start + w.count;
	if (w1 > Q) {	/* forward: whole calls from Q past the window's end, never past the track's end */
		end = Q + (w1 - Q + CD_STOCK_CHUNK - 1) / CD_STOCK_CHUNK * CD_STOCK_CHUNK;
		if (end > len) end = len;
		if (!fblk) { if (n < max) { r[n].a = Q; r[n].b = end; n++; } }
		else
			for (e = Q; e < end && n < max; e += CD_FWD_BLOCK) {
				r[n].a = e;
				r[n].b = end - e > CD_FWD_BLOCK ? e + CD_FWD_BLOCK : end;
				n++;
			}
	}
	for (e = Q; e > w.start && n < max; ) {	/* backward blocks ending at Q */
		uint32_t a = e >= CD_BACK_BLOCK ? e - CD_BACK_BLOCK : 0;
		r[n].a = a;
		r[n].b = e;
		n++;
		e = a;
	}
	return n;
}


/* ---------- Background hot cue loading ----------
 * rbp's per-cue loop 0x71d10 (run by the Player thread's load handler 0x76fe4 at 0x77500) keeps all its stock
 * bookkeeping, but in fast mode it skips the seek of the play stream (C2), the poll (C3) and the 1 ms wait for the
 * slot (C4), and its reports to the UI go into the library's queue (C5). Its reqCueCopy (reader vtable +0x48) lands in
 * the library (V1), which queues a fill job instead of asking the reader. A library worker fills the slots with its own
 * decoder, strictly in queue order, and then sends stock's two reports. C1 decides fast or stock once per load, C6
 * cancels a deck's jobs before every load, H1/H2 drop playHotCue/recHotCue for a slot that is still pending.
 * cb_fast[deck] == 0: every sequence does exactly the original instruction. */
#define CB_CAVE		0x52c9cu	/* three DjEngineIF wrappers 0x52c9c..0x52eab: no caller, no branch in, no pointer */
#define CB_C1_SITE	0x77500u	/* bl 0x71d10 (the per-cue loop) in the load handler */
#define CB_C1_ORIG	0xebffea02u
#define CB_LOOP_FN	0x71d10u
#define CB_C2_SITE	0x71ee4u	/* blx r3: reader +0x14, seek the play stream to the cue */
#define CB_C2_ORIG	0xe12fff33u
#define CB_C3_SITE	0x71ef4u	/* bl 0x3a558: is the cue's region in the play buffer? */
#define CB_C3_ORIG	0xebff2197u
#define CB_POLL_FN	0x3a558u
#define CB_C4_SITE	0x71fe8u	/* ldr r3, [r0]: first instruction of the 1 ms wait for slot state 2 */
#define CB_C4_ORIG	0xe5903000u
#define CB_NEXT_CUE	0x71d74u	/* cmp r5, #4: the loop's "next cue" (after a report) */
#define CB_C5_SITE	0x71d70u	/* blx r12: the report to the UI (observer +0x20: code, deck == 1, cue) */
#define CB_C5_ORIG	0xe12fff3cu
#define CB_C6_SITE	0x77b00u	/* bl 0x76fe4 (the load handler) in the Player thread loop */
#define CB_C6_ORIG	0xebfffd37u
#define CB_LOAD_FN	0x76fe4u
#define CB_H1_SITE	0x544f0u	/* DjEngineIF::playHotCue(id, type, ...) */
#define CB_H1_ORIG	0xe92d47f0u	/* push {r4, r5, r6, r7, r8, r9, r10, lr} */
#define CB_H2_SITE	0x5441cu	/* DjEngineIF::recHotCue(id, type) */
#define CB_H2_ORIG	0xe92d41f0u	/* push {r4, r5, r6, r7, r8, lr} */
#define CB_V1_WORD	0x35db68u	/* PcmReader vtable 0x35db20 + 0x48 */
#define CB_V1_ORIG	0x3d4c4u	/* PcmReader::reqCueCopy(slot, position) */
#define CB_RESET_FN	0x71c1cu	/* Player: clear slot n's cue info and set its state to 0 (stock's own reset) */
#define CB_PL_DECK	0x14u		/* Player: deck 0/1 */
#define CB_PL_OBS	0x130u		/* Player: observer (ui::Reception), method +0x20 = hot cue loaded (code, deck == 1, n) */
#define CB_OBS_LOADED	0x20u
#define CB_RD_LISTENER	0xe21a98u	/* PcmReader: listener, method +0xc = slot filled (ok, slot, position) */
#define CB_LIS_FILLED	0xcu

/* Words checked before anything is written: each site with its neighbours (so it is the 2.21 function), the vtable
 * word, the functions the caves and the library call. */
struct cb_word { uint32_t a, w; };
static const struct cb_word cb_code[] = {
	{ 0x774fc, 0xe1a00004 }, { CB_C1_SITE, CB_C1_ORIG }, { 0x77504, 0xe59400bc },
	{ 0x71ee0, 0xe59d1328 }, { CB_C2_SITE, CB_C2_ORIG }, { 0x71ee8, 0xe1a02005 },
	{ 0x71ef0, 0xe59400bc }, { CB_C3_SITE, CB_C3_ORIG }, { 0x71ef8, 0xe3500000 },
	{ 0x71fe4, 0x0a000065 }, { CB_C4_SITE, CB_C4_ORIG }, { 0x71fec, 0xe59d1328 },
	{ 0x71d6c, 0xe0a2200e }, { CB_C5_SITE, CB_C5_ORIG }, { CB_NEXT_CUE, 0xe3550004 },
	{ 0x77afc, 0xe5942020 }, { CB_C6_SITE, CB_C6_ORIG }, { 0x77b04, 0xe5980328 },
	{ CB_H1_SITE, CB_H1_ORIG }, { 0x544f4, 0xe1a04002 }, { CB_H2_SITE, CB_H2_ORIG }, { 0x54420, 0xe1a05001 },
	{ CB_V1_WORD, CB_V1_ORIG },
	{ CB_LOOP_FN, 0xe92d4ff0 }, { CB_POLL_FN, 0xe92d4070 }, { CB_LOAD_FN, 0xe92d4ff0 }, { CB_RESET_FN, 0xe92d4070 },
	{ CB_V1_ORIG, 0xe3510004 },
	{ 0x3cd78, 0xe590c000 }, { 0x3cd80, 0xe59cc00c },	/* the reader's own "slot filled" report: method +0xc */
};
#define CB_CODE_N (sizeof cb_code / sizeof cb_code[0])

/* The cave's sequences (word offsets) and the 2.21 words there. */
#define CB_SQ_C1	0
#define CB_SQ_C2	13
#define CB_SQ_C3	21
#define CB_SQ_C4	30
#define CB_SQ_C5	39
#define CB_SQ_C6	56
#define CB_SQ_H1	63
#define CB_SQ_H2	75
#define CB_CAVE_WORDS	87
static const uint32_t cb_cave_orig[CB_CAVE_WORDS] = {
	0xe92d40f8, 0xe1a05001, 0xe59f4090, 0xe5940000, 0xe3500000, 0x0a000002, 0xe1a01005, 0xe8bd40f8,
	0xeaffc736, 0xe59f0078, 0xeb0aabfa, 0xe5943000, 0xe3530000, 0x0a000003, 0xe59f0064, 0xeb0aabfb,
	0xe5940000, 0xeafffff3, 0xe59f6058, 0xe5d63000, 0xe3530000, 0x1afffff7, 0xe59f204c, 0xe3a03001,
	0xe3a00058, 0xe5c63000, 0xe5c23000, 0xebfeeb1f, 0xe1a07000, 0xebffd019, 0xe3a03000, 0xe5847000,
	0xe5c63000, 0xeaffffeb, 0xe59f0014, 0xeb0aabe7, 0xebfeedce, 0xe1a00007, 0xebfeed63, 0xeafffff9,
	0x01079cb0, 0x01079d20, 0x004787dc, 0x004787dd, 0xe92d40f8, 0xe1a05001, 0xe59f4090, 0xe5940000,
	0xe3500000, 0x0a000002, 0xe1a01005, 0xe8bd40f8, 0xeaffc716, 0xe59f0078, 0xeb0aabce, 0xe5943000,
	0xe3530000, 0x0a000003, 0xe59f0064, 0xeb0aabcf, 0xe5940000, 0xeafffff3, 0xe59f6058, 0xe5d63000,
	0xe3530000, 0x1afffff7, 0xe59f204c, 0xe3a03001, 0xe3a00058, 0xe5c63000, 0xe5c23000, 0xebfeeaf3,
	0xe1a07000, 0xebffcfed, 0xe3a03000, 0xe5847000, 0xe5c63000, 0xeaffffeb, 0xe59f0014, 0xeb0aabbb,
	0xebfeeda2, 0xe1a00007, 0xebfeed37, 0xeafffff9, 0x01079cb0, 0x01079d20, 0x004787dc,
};

#define CB_AT(sq)	(CB_CAVE + 4u * (sq))

/* Flag test used by C2-C4: r12 = cb_fast[[r4 + 0x14] & 1], flags = r12 != 0. lit = word offset of &cb_fast. */
static inline void cb_flag_test(uint32_t *w, unsigned at, unsigned lit)
{
	w[at + 0] = 0xe59fc000u | (4u * (lit - at) - 8u);	/* ldr r12, [pc, #..]  &cb_fast */
	w[at + 1] = 0xe594e014u;				/* ldr lr, [r4, #0x14]  deck */
	w[at + 2] = 0xe20ee001u;				/* and lr, lr, #1 */
	w[at + 3] = 0xe79cc10eu;				/* ldr r12, [r12, lr, lsl #2] */
	w[at + 4] = 0xe35c0000u;				/* cmp r12, #0 */
}

/* A function-entry hook (H1, H2): r0 = fn(r0, r1, r2); -1 runs rbp's function, anything else is returned at once. */
static inline void cb_entry_build(uint32_t *w, unsigned sq, uint32_t site, uint32_t orig, uint32_t fn)
{
	uint32_t a = CB_AT(sq);
	w[sq + 0] = 0xe92d503fu;	/* push {r0-r5, r12, lr}   8 words: sp stays 8-byte aligned */
	w[sq + 1] = 0xe59fc020u;	/* ldr r12, [pc, #32]       -> w[11] */
	w[sq + 2] = 0xe12fff3cu;	/* blx r12 */
	w[sq + 3] = 0xe3700001u;	/* cmn r0, #1 */
	w[sq + 4] = 0x0a000002u;	/* beq w[8] */
	w[sq + 5] = 0xe28dd004u;	/* add sp, sp, #4           drop the saved r0, keep the result */
	w[sq + 6] = 0xe8bd503eu;	/* pop {r1-r5, r12, lr} */
	w[sq + 7] = 0xe12fff1eu;	/* bx lr */
	w[sq + 8] = 0xe8bd503fu;	/* pop {r0-r5, r12, lr} */
	w[sq + 9] = orig;
	w[sq + 10] = arm_b(a + 40, site + 4);
	w[sq + 11] = fn;
}

struct cb_fns { uint32_t fast, begin, end, report, cancel, pad; };	/* &cb_fast[0] and the library's functions */

static inline void cb_cave_build(uint32_t *w, const struct cb_fns *f)
{
	unsigned q;
	/* C1 at the load handler's call of the per-cue loop (r4 = Player): cb_begin(P); 0x71d10(P); cb_end(P). */
	q = CB_SQ_C1;
	w[q + 0] = 0xe92d4010u;					/* push {r4, lr} */
	w[q + 1] = 0xe1a00004u;					/* mov r0, r4 */
	w[q + 2] = 0xe59fc01cu;					/* ldr r12, [pc, #28]  -> w[11] cb_begin */
	w[q + 3] = 0xe12fff3cu;					/* blx r12 */
	w[q + 4] = 0xe1a00004u;					/* mov r0, r4 */
	w[q + 5] = arm_bl(CB_AT(q + 5), CB_LOOP_FN);		/* bl 0x71d10 */
	w[q + 6] = 0xe1a00004u;					/* mov r0, r4 */
	w[q + 7] = 0xe59fc00cu;					/* ldr r12, [pc, #12]  -> w[12] cb_end */
	w[q + 8] = 0xe12fff3cu;					/* blx r12 */
	w[q + 9] = 0xe8bd4010u;					/* pop {r4, lr} */
	w[q + 10] = arm_b(CB_AT(q + 10), CB_C1_SITE + 4);
	w[q + 11] = f->begin;
	w[q + 12] = f->end;
	/* C2: the seek (blx r3) only in stock mode. */
	q = CB_SQ_C2;
	cb_flag_test(w, q, q + 7);
	w[q + 5] = 0x012fff33u;					/* blxeq r3 */
	w[q + 6] = arm_b(CB_AT(q + 6), CB_C2_SITE + 4);
	w[q + 7] = f->fast;
	/* C3: the poll; fast mode says "buffered" (r0 = 1). */
	q = CB_SQ_C3;
	cb_flag_test(w, q, q + 8);
	w[q + 5] = 0x13a00001u;					/* movne r0, #1 */
	w[q + 6] = 0x0b000000u | (arm_bl(CB_AT(q + 6), CB_POLL_FN) & 0x00ffffffu);	/* bleq 0x3a558 */
	w[q + 7] = arm_b(CB_AT(q + 7), CB_C3_SITE + 4);
	w[q + 8] = f->fast;
	/* C4: fast mode doesn't wait for the slot: next cue, without a report. */
	q = CB_SQ_C4;
	cb_flag_test(w, q, q + 8);
	w[q + 5] = arm_bcond(0x1, CB_AT(q + 5), CB_NEXT_CUE);	/* bne 0x71d74 */
	w[q + 6] = CB_C4_ORIG;					/* ldr r3, [r0] */
	w[q + 7] = arm_b(CB_AT(q + 7), CB_C4_SITE + 4);
	w[q + 8] = f->fast;
	/* C5: the report (r0 observer, r1 code, r2 deck == 1, r3 cue, r12 method). r12 holds the method, so the flag test
	 * borrows r0/r1 on the stack. Fast mode: cb_report(P, code, cue) instead, then on with the loop. */
	q = CB_SQ_C5;
	w[q + 0] = 0xe92d0003u;					/* push {r0, r1} */
	w[q + 1] = 0xe59f0030u;					/* ldr r0, [pc, #48]  -> w[15] &cb_fast */
	w[q + 2] = 0xe5941014u;					/* ldr r1, [r4, #0x14] */
	w[q + 3] = 0xe2011001u;					/* and r1, r1, #1 */
	w[q + 4] = 0xe7900101u;					/* ldr r0, [r0, r1, lsl #2] */
	w[q + 5] = 0xe3500000u;					/* cmp r0, #0 */
	w[q + 6] = 0xe8bd0003u;					/* pop {r0, r1}       (flags stay) */
	w[q + 7] = 0x1a000001u;					/* bne w[10] */
	w[q + 8] = CB_C5_ORIG;					/* blx r12            stock: report now */
	w[q + 9] = arm_b(CB_AT(q + 9), CB_C5_SITE + 4);
	w[q + 10] = 0xe1a00004u;				/* mov r0, r4 */
	w[q + 11] = 0xe1a02003u;				/* mov r2, r3 */
	w[q + 12] = 0xe59fc008u;				/* ldr r12, [pc, #8]  -> w[16] cb_report */
	w[q + 13] = 0xe12fff3cu;				/* blx r12 */
	w[q + 14] = arm_b(CB_AT(q + 14), CB_C5_SITE + 4);
	w[q + 15] = f->fast;
	w[q + 16] = f->report;
	/* C6: cb_cancel(P) before the load handler, with its arguments kept. */
	q = CB_SQ_C6;
	w[q + 0] = 0xe92d503fu;					/* push {r0-r5, r12, lr} */
	w[q + 1] = 0xe59fc00cu;					/* ldr r12, [pc, #12]  -> w[6] cb_cancel */
	w[q + 2] = 0xe12fff3cu;					/* blx r12            r0 = P (rbp's own argument) */
	w[q + 3] = 0xe8bd503fu;					/* pop {r0-r5, r12, lr} */
	w[q + 4] = arm_bl(CB_AT(q + 4), CB_LOAD_FN);		/* bl 0x76fe4 */
	w[q + 5] = arm_b(CB_AT(q + 5), CB_C6_SITE + 4);
	w[q + 6] = f->cancel;
	cb_entry_build(w, CB_SQ_H1, CB_H1_SITE, CB_H1_ORIG, f->pad);
	cb_entry_build(w, CB_SQ_H2, CB_H2_SITE, CB_H2_ORIG, f->pad);
}

/* D2, the deck display's load overlay. Every UI cycle
 * 0x177cfc(deck) (from 0x1783ec/0x1783f4) asks "auto-load running (ui::Player +0x2cc bit 4) or any pad loading
 * (+0x2cc 0x40/0x80, +0x2cd 0x01/0x02)?" (r3/r0 at 0x177d80). If so it turns the overlay on (state 0x294f020 + 76*deck:
 * +4 = 1, +8 = 2, +0xc = 4) and writes the loading pad's cue time, loop and the database length into 0x294dfa8 +
 * 180*deck (+0x94 position, +0x98 length, +0x9c/+0xa0/+0xb0 loop); while +8 = 2 the display draws those words
 * (0x175a10 → 0x175b64) instead of the deck's position. D2 replaces 0x177d80 (orrs r2, r0, r3) with a jump here:
 * while the mod fills that deck (cb_disp[deck] != 0, set by cb_begin, cleared by cb_cancel) it skips that branch and
 * switches off an overlay this function turned on (+0xc 3 or 4, the same test as rbp's own clear at 0x177ec4), so
 * the display shows the deck. The pad bits stay (pads blink, Innards +0x36 still guards delete/store). cb_disp: 1 =
 * filling, 2 = the cave saw the UI's loading state; when that state is gone the cave sets 0 (from then on stock).
 * At the site: r4 = deck 0/1, flags from the orrs; r1, r2, r12 are free (both targets set them before reading). */
#define CB_D2_SITE	0x177d80u	/* orrs r2, r0, r3 */
#define CB_D2_ORIG	0xe1902003u
#define CB_D2_BRANCH	0x177d88u	/* the overlay branch (cmp r3, #0) */
#define CB_D2_NORMAL	0x177e60u	/* no loading: rbp's other cases (beq at 0x177d84) */
#define CB_D2_EXIT	0x177e28u	/* the function's common exit (unlock, return) */
#define CB_D2_STATE	0x294f020u	/* overlay state, 76 bytes per deck */
#define CB_SQ_D2	87
#define CB_CAVE_WORDS_D2 112
__attribute__((unused)) static const struct cb_word cb_code_d2[] = {
	{ 0x177d4c, 0xebfd7343 }, { 0x177d64, 0xebfd7349 },	/* bl 0xd4a60 (bit 4), bl 0xd4a90 (any pad) */
	{ 0x177d7c, 0xe0a00002 }, { CB_D2_SITE, CB_D2_ORIG }, { 0x177d84, 0x0a000035 }, { CB_D2_BRANCH, 0xe3530000 },
	{ CB_D2_EXIT, 0xe1a00006 }, { CB_D2_NORMAL, 0xe59d3004 }, { 0x178140, CB_D2_STATE },
	{ 0x177d14, 0xe0030493 }, { 0x177d18, 0xe0859003 },	/* mul r3, r3, r4: r4 = deck */
};
#define CB_CODE_D2_N (sizeof cb_code_d2 / sizeof cb_code_d2[0])
__attribute__((unused)) static const uint32_t cb_cave_orig_d2[CB_CAVE_WORDS_D2 - CB_SQ_D2] = {
	0x004787dd, 0xe92d40f8, 0xe1a05001, 0xe59f4090, 0xe5940000, 0xe3500000, 0x0a000002, 0xe1a01005, 0xe8bd40f8,
	0xeaffc700, 0xe59f0078, 0xeb0aaba2, 0xe5943000, 0xe3530000, 0x0a000003, 0xe59f0064, 0xeb0aaba3, 0xe5940000,
	0xeafffff3, 0xe59f6058, 0xe5d63000, 0xe3530000, 0x1afffff7, 0xe59f204c, 0xe3a03001,
};

static inline void cb_cave_build_d2(uint32_t *w, uint32_t disp0)	/* disp0 = &cb_disp[0] */
{
	unsigned q = CB_SQ_D2;
	w[q + 0] = CB_D2_ORIG;					/* orrs r2, r0, r3        rbp's own test */
	w[q + 1] = 0xe59fc050u;					/* ldr r12, [pc, #80] -> w[23] &cb_disp[0] */
	w[q + 2] = 0xe79c1104u;					/* ldr r1, [r12, r4, lsl #2] */
	w[q + 3] = arm_bcond(0x0, CB_AT(q + 3), CB_AT(q + 19));	/* beq idle               no loading state */
	w[q + 4] = 0xe3510000u;					/* cmp r1, #0 */
	w[q + 5] = arm_bcond(0x0, CB_AT(q + 5), CB_D2_BRANCH);	/* beq 0x177d88           not filling: stock */
	w[q + 6] = 0xe3a01002u;					/* mov r1, #2 */
	w[q + 7] = 0xe78c1104u;					/* str r1, [r12, r4, lsl #2]  seen */
	w[q + 8] = 0xe59fc038u;					/* ldr r12, [pc, #56] -> w[24] 0x294f020 */
	w[q + 9] = 0xe3a0104cu;					/* mov r1, #76 */
	w[q + 10] = 0xe02cc491u;				/* mla r12, r1, r4, r12 */
	w[q + 11] = 0xe59c100cu;				/* ldr r1, [r12, #0xc] */
	w[q + 12] = 0xe2411003u;				/* sub r1, r1, #3 */
	w[q + 13] = 0xe3510001u;				/* cmp r1, #1 */
	w[q + 14] = 0x93a01000u;				/* movls r1, #0           3 or 4: overlay off */
	w[q + 15] = 0x958c1004u;				/* strls r1, [r12, #4] */
	w[q + 16] = 0x958c1008u;				/* strls r1, [r12, #8] */
	w[q + 17] = 0x958c100cu;				/* strls r1, [r12, #0xc] */
	w[q + 18] = arm_b(CB_AT(q + 18), CB_D2_EXIT);		/* b 0x177e28 */
	w[q + 19] = 0xe3510002u;				/* idle: cmp r1, #2 */
	w[q + 20] = 0x03a01000u;				/* moveq r1, #0           loading over: stock again */
	w[q + 21] = 0x078c1104u;				/* streq r1, [r12, r4, lsl #2] */
	w[q + 22] = arm_b(CB_AT(q + 22), CB_D2_NORMAL);		/* b 0x177e60 */
	w[q + 23] = disp0;
	w[q + 24] = CB_D2_STATE;
}

/* D3, the deck's length while the pads fill. The length
 * getter 0xbd5a4 returns the database length (whole seconds × 1000) instead of the decoded one while 0x11d430(deck)
 * (= 0xd4a60: ui::Player +0x2cc bit 4, "hot cue auto-load running") is 1: REMAIN is up to a second short until
 * the last pad lights. D3 replaces that one call (0xbd670, r0 = deck) with a call here: while the mod fills the deck
 * (cb_disp[deck] != 0, as D2) it answers 0, otherwise it goes on to 0xd4a60 (lr untouched, so it returns to
 * 0xbd674). The other readers of the bit (0x135960 refuses a command, 0xc1874 load code, 0xe2bfc load states,
 * 0x177d4c D2's own gate) keep rbp's answer. r12 is free at a call. */
#define CB_D3_SITE	0xbd670u	/* bl 0x11d430 */
#define CB_D3_ORIG	0xeb017f6eu
#define CB_D3_FN	0xd4a60u
#define CB_SQ_D3	112
#define CB_CAVE_WORDS_D3 119
__attribute__((unused)) static const struct cb_word cb_code_d3[] = {
	{ 0xbd66c, 0xe1a00004 }, { CB_D3_SITE, CB_D3_ORIG }, { 0xbd674, 0xe3500001 },	/* mov r0, r4 / cmp r0, #1 */
	{ 0x11d430, 0xeafedd8a },				/* b 0xd4a60 */
	{ CB_D3_FN, 0xe92d4008 },				/* push {r3, lr} */
};
#define CB_CODE_D3_N (sizeof cb_code_d3 / sizeof cb_code_d3[0])
__attribute__((unused)) static const uint32_t cb_cave_orig_d3[CB_CAVE_WORDS_D3 - CB_SQ_D3] = {
	0xe3a00058, 0xe5c63000, 0xe5c23000, 0xebfeeac7, 0xe1a07000, 0xebffcfc1, 0xe3a03000,
};

static inline void cb_cave_build_d3(uint32_t *w, uint32_t disp0)	/* disp0 = &cb_disp[0] */
{
	unsigned q = CB_SQ_D3;
	w[q + 0] = 0xe59fc010u;					/* ldr r12, [pc, #16] -> w[6] &cb_disp[0] */
	w[q + 1] = 0xe79cc100u;					/* ldr r12, [r12, r0, lsl #2] */
	w[q + 2] = 0xe35c0000u;					/* cmp r12, #0 */
	w[q + 3] = arm_bcond(0x0, CB_AT(q + 3), CB_D3_FN);	/* beq 0xd4a60            not filling: rbp's answer */
	w[q + 4] = 0xe3a00000u;					/* mov r0, #0             filling: not running */
	w[q + 5] = 0xe12fff1eu;					/* bx lr */
	w[q + 6] = disp0;
}

/* D4, the hot cue pad LEDs while the mod fills. The pad
 * LED routine 0x22a76c(ui::Player, ledctx, id 17..20) takes, for a pad without the 0x2cc bit 0x20 path and with
 * HotCueLed +0x10 <= 0 (the case during a load), its state +0x20: 1 (loading) -> flash 600 ms
 * (0x230e8c mode 2), 2 (loaded) -> on (mode 1), else off (mode 0). The fill is faster than the flash cycle, so the
 * flashing told nothing. D4 replaces the "cmp r2, #1" at 0x22a964 with a jump here: state 1 on a deck the mod fills
 * (cb_led[deck], deck = ui::Player +0x26 - 1, set at C6 from the switch and at C1 from the fast decision) continues
 * as "not 1, not 2" = off, like a pad without a hot cue; anything else exactly as rbp. r2 stays the state, r0/r1 are
 * saved, r12 (rbp's 0 for the off arguments) is not touched. */
#define CB_D4_SITE	0x22a964u	/* cmp r2, #1 */
#define CB_D4_ORIG	0xe3520001u
#define CB_D4_BACK	0x22a968u	/* beq 0x22a990 (flash) */
#define CB_SQ_D4	119
#define CB_CAVE_WORDS_D4 131
__attribute__((unused)) static const struct cb_word cb_code_d4[] = {
	{ 0x22a7fc, 0xda000057 },				/* ble 0x22a960: the only way in */
	{ 0x22a960, 0xe5942020 }, { CB_D4_SITE, CB_D4_ORIG },	/* ldr r2, [r4, #0x20] / cmp r2, #1 */
	{ CB_D4_BACK, 0x0a000008 }, { 0x22a96c, 0xe3520002 },	/* beq 0x22a990 / cmp r2, #2 */
	{ 0x22a990, 0xe1a02004 }, { 0x22a994, 0xe3a0c002 },	/* flash: mov r2, r4 / mov r12, #2 */
};
#define CB_CODE_D4_N (sizeof cb_code_d4 / sizeof cb_code_d4[0])
__attribute__((unused)) static const uint32_t cb_cave_orig_d4[CB_CAVE_WORDS_D4 - CB_SQ_D4] = {
	0xe5847000, 0xe5c63000, 0xeaffffeb, 0xe59f0014, 0xeb0aab8f, 0xebfeed76, 0xe1a00007, 0xebfeed0b, 0xeafffff9,
	0x01079cb0, 0x01079d20, 0x004787dc,
};

static inline void cb_cave_build_d4(uint32_t *w, uint32_t led0)	/* led0 = &cb_led[0] */
{
	unsigned q = CB_SQ_D4;
	w[q + 0] = 0xe3520001u;					/* cmp r2, #1             rbp's test */
	w[q + 1] = arm_bcond(0x1, CB_AT(q + 1), CB_D4_BACK);	/* bne 0x22a968           not loading: rbp */
	w[q + 2] = 0xe92d0003u;					/* push {r0, r1} */
	w[q + 3] = 0xe5d01026u;					/* ldrb r1, [r0, #0x26]   deck 1/2 */
	w[q + 4] = 0xe59f0014u;					/* ldr r0, [pc, #20] -> w[11] &cb_led[0] */
	w[q + 5] = 0xe2411001u;					/* sub r1, r1, #1 */
	w[q + 6] = 0xe2011001u;					/* and r1, r1, #1 */
	w[q + 7] = 0xe7900101u;					/* ldr r0, [r0, r1, lsl #2] */
	w[q + 8] = 0xe3500000u;					/* cmp r0, #0             EQ: flash as rbp; NE: off */
	w[q + 9] = 0xe8bd0003u;					/* pop {r0, r1} */
	w[q + 10] = arm_b(CB_AT(q + 10), CB_D4_BACK);		/* b 0x22a968 (beq flash; else r2 = 1: off) */
	w[q + 11] = led0;
}

/* The worker's queue: fill jobs and deferred reports in the order the fast pass produced them. The caller holds the
 * queue lock. A full queue refuses (the caller then leaves that load to stock's own cancel-free path: see cb_req). */
#define CB_Q 64
enum { CB_FILL = 1, CB_REPORT = 2 };
struct cb_ent {
	uint8_t kind, deck, slot;	/* slot = cue number 1..4 */
	int8_t code;			/* CB_REPORT: 0 / -1 / -2 as rbp's loop reports */
	uint32_t pos;			/* CB_FILL: cue position (frames, as the slot gets it) */
	uint32_t gen;			/* the slot's generation when queued; stale entries are dropped */
	uint32_t handle;		/* CB_FILL: the reader's file handle when queued (track check) */
	uint32_t tok;			/* CB_FILL: the load (cb_load_tok): the handle address can repeat across loads */
};
struct cb_queue { struct cb_ent e[CB_Q]; unsigned head, n; };

static inline int cb_q_push(struct cb_queue *q, const struct cb_ent *e)
{
	if (q->n >= CB_Q) return 0;
	q->e[(q->head + q->n) % CB_Q] = *e;
	q->n++;
	return 1;
}
static inline const struct cb_ent *cb_q_front(const struct cb_queue *q) { return q->n ? &q->e[q->head] : NULL; }
static inline void cb_q_pop(struct cb_queue *q)
{
	if (!q->n) return;
	q->head = (q->head + 1) % CB_Q;
	q->n--;
}

/* Drop every queued entry of one deck (cancel), keeping the others in order. */
static inline void cb_q_purge(struct cb_queue *q, unsigned deck)
{
	unsigned i, k = 0, n = q->n;
	struct cb_ent t[CB_Q];
	for (i = 0; i < n; i++) {
		const struct cb_ent *e = &q->e[(q->head + i) % CB_Q];
		if (e->deck != deck) t[k++] = *e;
	}
	for (i = 0; i < k; i++) q->e[i] = t[i];
	q->head = 0;
	q->n = k;
}

/* Per deck: which slots wait for the worker (bit n = cue n), and each slot's generation. */
struct cb_deck { uint32_t pending; uint32_t gen[5]; };
static inline int cb_stale(const struct cb_deck *d, const struct cb_ent *e) { return e->slot > 4 || d->gen[e->slot] != e->gen; }
static inline uint32_t cb_cancel_all(struct cb_deck *d)	/* returns the slots that were pending */
{
	uint32_t p = d->pending;
	unsigned i;
	for (i = 0; i < 5; i++) d->gen[i]++;
	d->pending = 0;
	return p;
}

/* How the worker reads one cue: runs of [a, b) in calls of 'step' frames, latest start first, frames outside the slot's
 * window dropped. 44.1 kHz (no resampler): the window itself in 4096-frame calls (bit-identical to stock's). With the
 * resampler: stock's play stream pattern (cd_plan); a window that touches frame 0 is one run from 0, as the
 * play stream already reads from there at load. */
#define CB_STEP_DEC	4096u
static inline unsigned cb_plan(uint32_t pos, uint32_t len, int has_res, struct cd_run *r, unsigned max, uint32_t *step)
{
	struct cd_win w;
	uint32_t end;
	cd_window(pos, len, &w);
	if (!w.count || !max) return 0;
	if (!has_res) {
		*step = CB_STEP_DEC;
		r[0].a = w.start;
		r[0].b = w.start + w.count;
		return 1;
	}
	*step = CD_STOCK_CHUNK;
	if (w.start == 0) {
		end = (w.count + CD_STOCK_CHUNK - 1) / CD_STOCK_CHUNK * CD_STOCK_CHUNK;
		if (end > len) end = len;
		r[0].a = 0;
		r[0].b = end;
		return 1;
	}
	return cd_plan(pos, len, -30, 0, r, max);
}

/* ---- WAVEFORM SCALE: the detail waveform follows each deck's tempo ----
 * rbp draws each big waveform from scratch every frame: COL_FN (0x1cb58c) turns the snapshot's zoom (zoom x 100,
 * +0x98) into the view's float zoom (wv +0x18, entries per column) and the playhead and track-end columns (wv +0xc,
 * +0x10). The zoom comes from one global level (TS_LEVEL: 0..3) and the table TS_TABLE (1600 800 400 200); with Sync
 * on, rbp multiplies the synced deck's by the ratio of the two tracks' original BPMs (0xe2150), once. With TEMPO,
 * pos_hook writes zoom = table[level] / 100 x the deck's speed every frame (Sync's ratio replaced) and both columns
 * for that zoom (pos_col, the formula COL_FN uses). Speed = 1 + the tempo the deck's Player plays at (0x6f5d4:
 * Tempo +0x10, or Sync's +0x24 + +0x28 while Sync drives it), clamped to Sync's own 0.5 .. 2. Grid lines, cue and
 * loop shading are per entry, so they follow. Beats 2-4 are drawn only while 0.5 <= zoom <= 4 (or < 8 if the other
 * deck is <= 4); the sequence at TS_CAVE decides by the unscaled zoom instead while TEMPO is on (ts_tick). */
#define TS_LEVEL	0x0107cf78u	/* rbp: waveform zoom level, 0 (widest) .. 4 (closest; any level above 3 = 100) */
#define TS_TABLE	0x0039eb48u	/* rbp: zoom x 100 per level */
#define TS_LEVELS	4u
static const uint32_t ts_table_orig[TS_LEVELS] = { 1600, 800, 400, 200 };
#define TS_PL_TEMPO	0xe8cu		/* Player: its Tempo object */
#define TS_T_FRAC	0x10u		/* Tempo: float, the fader's tempo as a fraction (-0.0665 = -6.65 %) */
#define TS_T_OWN	0x1du		/* Tempo: byte; != 0: the fraction above counts */
#define TS_T_SYNC	0x2cu		/* Tempo: byte; != 0 (and OWN == 0): Sync's tempo, +0x24 + +0x28 */
#define TS_T_SYNCT	0x24u
#define TS_POS_END	0x60u		/* snapshot: the second position COL_FN turns into wv +0x10 (the track end) */
#define TS_SPD_MIN		0.5f
#define TS_SPD_MAX		2.0f
#define TS_SITE		0x1cb234u	/* rbp 0x1cb104 (beat ticks): vmov.f32 s15, #0.5, first of the zoom test */
#define TS_SITE_ORIG	0xeef67a00u
#define TS_BACK		0x1cb238u	/* the next instruction (rbp's own test) */
#define TS_DRAW		0x1cb254u	/* draw beats 2-4 */
#define TS_SKIP		0x1cb198u	/* return without them */
#define TS_CAVE		0x57f1cu	/* BJ_CAVE + 24 words: the free end of the never-called function */
#define TS_CAVE_WORDS	9
static const uint32_t ts_cave_orig[TS_CAVE_WORDS] = { 0xe59f0068u, 0xeb0a9769u, 0xe5960000u, 0xeafffff0u,
						      0xe59fa05cu, 0xe5da3000u, 0xe3530000u, 0x1afffff7u, 0xe59f2050u };
enum { TS_TICK_STOCK = 0, TS_TICK_DRAW = 1, TS_TICK_SKIP = 2 };

/* r3 = *flag: 1 -> TS_DRAW, 2 -> TS_SKIP, else rbp's own instruction and on (r3 and the flags are free there). */
static inline void ts_cave_build(uint32_t *w, uint32_t flag_addr)
{
	uint32_t a = TS_CAVE;
	w[0] = 0xe59f3018u;				/* ldr r3, [pc, #24] -> w[8] */
	w[1] = 0xe5933000u;				/* ldr r3, [r3] */
	w[2] = 0xe3530001u;				/* cmp r3, #1 */
	w[3] = arm_bcond(0x0, a + 12, TS_DRAW);		/* beq TS_DRAW */
	w[4] = 0xe3530002u;				/* cmp r3, #2 */
	w[5] = arm_bcond(0x0, a + 20, TS_SKIP);		/* beq TS_SKIP */
	w[6] = TS_SITE_ORIG;				/* vmov.f32 s15, #0.5 */
	w[7] = arm_b(a + 28, TS_BACK);			/* b TS_BACK */
	w[8] = flag_addr;
}

/* The speed a deck's waveform is drawn for, from its Tempo object's words (as 0x6f5d4 picks them). */
static inline float ts_speed(float frac, uint8_t own, uint8_t sync, float sync_t, float sync_o)
{
	float t = (!own && sync) ? sync_t + sync_o : frac, v = 1.0f + t;
	if (!(v >= TS_SPD_MIN)) v = v > TS_SPD_MAX ? TS_SPD_MAX : TS_SPD_MIN;	/* also NaN -> TS_SPD_MIN */
	if (v > TS_SPD_MAX) v = TS_SPD_MAX;
	return v;
}

/* zoom x 100 for a level, as 0xe2150 picks it: the table for 0..3, 100 above (level 4 = the closest zoom, 1.0). */
static inline uint32_t ts_base100(uint32_t level)
{
	return level < TS_LEVELS ? ts_table_orig[level] : 100u;
}

/* Exact waveform scroll. The playhead column is whole entries / zoom, and a
 * picture lasts 2 refreshes (3 at 20 fps): at full zoom 150 entries/s x 33.6 ms = 5.04 columns per picture, drawn as
 * 5 with a 6 every 25th picture (the "push and pull", 0.84 s per deck). With TEMPO every deck scrolls 150 / zoom base
 * columns per second whatever its tempo, so zoom x refresh (ms) x 0.06 makes it exactly 5 (7.5 at 20 fps) at level 4
 * and 2.5 / 1.25 / 0.625 / 0.3125 at the others. period_q8 = SCREEN SYNC's refresh model (us x 256), 0 = none yet:
 * the nominal 16.80 ms. A model outside 16.6..17.0 ms: 1 (no change). */
static inline float wx_factor(uint32_t period_q8)
{
	double ms = (double)(period_q8 ? period_q8 : SYNC_PERIOD_NOMINAL_Q8) / 256000.0;
	if (ms < 16.6 || ms > 17.0) return 1.0f;
	return (float)(ms * 0.06);
}

/* The column with hysteresis. With the rate exact, a deck's position can sit on a column
 * boundary for half a minute, and tiny position noise then flips the column back and forth (steps of 4 and 6). Drawn = floor(col + phi), phi per deck: when the boundary comes within WX_EDGE of the
 * position, phi moves it to the middle (same column this picture); phi stays within +-0.5, so a slow drift gives one
 * clean catch-up column when it wraps, and noise smaller than WX_EDGE never shows. Starts as rbp's truncation. */
struct wx_hy { double phi; int ok; };
static inline double pos_colf(double ms, uint32_t count, float zoom)
{
	double e = ms / (20.0 / 3.0);
	if (e < 0) e = 0;
	if (e > count) e = count;
	return e / (double)zoom;
}

/* The drawn column kept as a count. 49 looks at where the position sits inside a column, so noise that
 * goes past its edge wraps around and reads as a move the other way (host test). Here the drawn column moves by the
 * position's change rounded to whole columns (5 every picture at full zoom; a loop jump by the nearest whole number,
 * so the waveform shifts by at most half a column there), and it is corrected by one column only when it has drifted
 * more than 1 + m columns behind or m ahead of the position. Noise never accumulates (its changes cancel), so a deck
 * shows no 4 or 6 unless the noise swings by more than 1 + 2m - 1 = 2m between two pictures, and a drift gives one
 * catch-up column per column of drift. m = WX_EDGE (0.25). moves = corrections, wraps = resyncs (> 4
 * columns off, e.g. the first picture after a load). */

/* The hysteresis for every zoom level. A picture's step isn't always whole columns (2.5 at level 3); rounded to
 * whole columns, noise would pick 2 or 3 at random instead of 2,3,2,3. So the steps are rounded to the
 * level's own grid g = 100 / zoom base (1 at level 4, 0.5, 0.25, 0.125, 0.0625): p is the noise-free position on that
 * grid and drawn = floor(p + phi0), phi0 putting p's grid halfway between column boundaries, so the step pattern is
 * the exact one (5 / 2,3 / 1,1,1,2 / ...). nom = the expected step (5 g at 30 fps, 7.5 g at 20 fps). Kept within g/2 + m of the position by one grid step at a time between
 * jumps; at a jump (step < -0.5 or > 8) put back on the position when off by more than g/2. A level change starts
 * over. The window is centred on the position. */
struct wx_hy4 { double p, phi0, last, g; int ok; uint32_t moves, wraps; };
static inline void wx_hy4_start(struct wx_hy4 *h, double col, double g)
{
	h->p = col;
	h->phi0 = g / 2.0 - fmod(col, g);
	h->last = col;
	h->g = g;
	h->ok = 1;
}
static inline uint32_t wx_hyst4(struct wx_hy4 *h, double col, uint32_t max, double m, double g, double nom)
{
	double st, e, c, tol = 2.5 * g < 0.5 ? 2.5 * g : 0.5;
	if (col < 0) col = 0;
	if (!h->ok || h->g != g) {
		wx_hy4_start(h, col, g);
	} else {
		st = col - h->last;
		h->last = col;
		/* playing at the exact rate: the expected step itself (at levels 0-1 a step is only 0.31-0.63 columns,
		 * so noise would pass through the rounding); otherwise (jump, pause, bend) rounded to the grid */
		h->p += fabs(st - nom) < tol ? nom : floor(st / g + 0.5) * g;
		e = col - h->p;
		if (st < -0.5 || st > 8.0) {
			if (e > g / 2.0 || e < -g / 2.0) {
				wx_hy4_start(h, col, g);
				h->wraps++;
			}
		} else if (e > g / 2.0 + m) {
			h->p += g;
			h->moves++;
		} else if (e < -(g / 2.0 + m)) {
			h->p -= g;
			h->moves++;
		}
	}
	c = floor(h->p + h->phi0);
	return c < 0 ? 0 : c > (double)max ? max : (uint32_t)c;
}


/* ---- EXACT BEAT TICKS ----
 * rbp draws a beat tick in the column whose entry range holds the beat's entry (0x1cb104, a beat number per 1/150 s
 * entry): at full zoom an entry is about a column, so a tick sits up to a column off the beat, and two decks whose
 * entries the tempo stretches differently are off by different amounts. Here a beat's column comes from its time in the grid (PQTZ ms, bj_ms) and the
 * playhead's exact column q: column = floor(ms * 0.15 / z - q + 268.5) (bar column x shows entries round(x z) ..
 * round((x + 1) z), so on average y = x .. x + 1, as the playhead's column col = trunc(y)). Both bl's of the column loop
 * go to tk_hook, which hands rbp's routine the one entry holding the beat in the beat's column and an empty range in
 * every other: rbp still draws (red downbeat two columns wide, beats 2-4 light, its zoom rule, the state slot). */
#define TK_SITE0	0x1cdee0u	/* bl 0x1cb104 in the column loop, deck 0 */
#define TK_SITE1	0x1ce010u	/* the same, deck 1 */
#define TK_SITE0_ORIG	0xebfff487u
#define TK_SITE1_ORIG	0xebfff43bu
#define TK_CAVE		0x57f50u	/* after HX_CAVE, in the never-called function (free up to 0x57f98) */
#define TK_CAVE_WORDS	2
#define TK_CAVE_ORIG0	0xebfed68du
#define TK_CAVE_ORIG1	0xe1a09000u
#define TK_O_BEATS	0x2ee14u	/* deck object + this: the beat number per entry (u8 array), [obj] the entry count */
#define TK_MAX		512u		/* beats kept per deck (level 0 at 2x zoom and 200 BPM: ~380 in view) */
#define TK_MARGIN	64		/* columns kept beyond each side, for a picture whose grid lock was busy */
#define TK_W		536		/* WAVE_W */

/* The playhead's exact column, noise-free: moves as wx_hyst4's p (the expected step, or the step rounded to the
 * level's grid g), plus the offset to the measured column low-passed over ~32 pictures and taken over only once it
 * is more than th g (so q doesn't dither a tick across a column boundary; the noise in columns shrinks with g, so the
 * threshold does too: two decks' q apart by e put that share of their ticks a column apart); a jump or a level change starts over, an
 * offset beyond g/2 + 1/4 (bend, jog) is taken at once. */
struct tk_q { double q, off, last, g; int ok; uint32_t fixes, snaps, starts; };
static inline void tk_q_start(struct tk_q *h, double col, double g)
{
	h->q = h->last = col;
	h->off = 0;
	h->g = g;
	h->ok = 1;
}
static inline double tk_q_step(struct tk_q *h, double col, double g, double nom, double th)
{
	double st, e, tol = 2.5 * g < 0.5 ? 2.5 * g : 0.5;
	if (col < 0) col = 0;
	if (!h->ok || h->g != g) {
		tk_q_start(h, col, g);
		return h->q;
	}
	st = col - h->last;
	if (st < -0.5 || st > 8.0) {
		tk_q_start(h, col, g);
		h->starts++;
		return h->q;
	}
	h->last = col;
	h->q += fabs(st - nom) < tol ? nom : floor(st / g + 0.5) * g;
	e = col - h->q;
	if (e > g / 2.0 + 0.25 || e < -(g / 2.0 + 0.25)) {
		h->q = col;
		h->off = 0;
		h->snaps++;
	} else {
		h->off += (e - h->off) / 32.0;
		if (h->off > th * g || h->off < -th * g) {
			h->q += h->off;
			h->off = 0;
			h->fixes++;
		}
	}
	return h->q;
}

/* floor for |x| < 2^31 with the VFP's conversion only. The library's floor() is compiler-rt's, built for soft float
 * (4-5 software double operations, ~1 us on the RX), called two or three times a beat: the tick code took ~400 us a
 * deck and picture at level 0 with it. The tick code uses this instead (TK_FLOOR). */
static inline double tk_ifloor(double x)
{
	int32_t i = (int32_t)x;
	return (double)(i - (x < (double)i));
}
#define TK_FLOOR(x) tk_ifloor(x)
#define TK_E0(x) ((int64_t)(int32_t)tk_ifloor(x))

/* A beat's screen column for its time t (ms), zoom z and playhead column q (may be off screen). */
static inline int32_t tk_col(double t, double z, double q)
{
	double c = t * 0.15 / z - q + 268.5;
	return c < -1e6 ? -1000000 : c > 1e6 ? 1000000 : (int32_t)TK_FLOOR(c);
}

/* The entry rbp marked for a beat at ms: the nonzero one nearest floor(ms * 0.15) within 2 (order 0, +1, -1, +2, -2),
 * or -1. *off gets its distance. */
static inline int64_t tk_entry(const uint8_t *beats, uint32_t count, uint32_t ms, int *off)
{
	int64_t e0 = TK_E0((double)ms * 0.15), k;
	int d, o;
	for (d = 0; d < 5; d++) {
		o = d & 1 ? (d + 1) / 2 : -(d / 2);
		k = e0 + o;
		if (k >= 0 && k < (int64_t)count && beats[k]) {
			*off = o;
			return k;
		}
	}
	return -1;
}

/* Beat i's time to a fraction of a ms: the grid holds whole ms (+-0.5 ms = +-0.075 column at full zoom, enough to
 * put two decks' ticks a column apart for 5-10 % of the beats), but is mostly one tempo, rounded. The line through the
 * beats i - w .. i + w (least squares; at the middle of a symmetric window that's their mean) gives the time back,
 * if every one of them is within 0.75 ms of it; else a narrower window, at last the grid's own ms (tempo changes). */
#define TK_FIT_W 16
static inline double tk_time(const uint32_t *ms, uint32_t n, uint32_t i)
{
	uint32_t w = TK_FIT_W;
	int32_t d;
	if (i < w) w = i;
	if (n - 1 - i < w) w = n - 1 - i;
	for (; w >= 2; w /= 2) {
		double m = 0, sl = 0, dd = 0;
		int ok = 1;
		for (d = -(int32_t)w; d <= (int32_t)w; d++) {
			m += (double)ms[i + d];
			sl += (double)d * ((double)ms[i + d] - (double)ms[i]);
			dd += (double)d * d;
		}
		m /= 2.0 * w + 1.0;
		sl /= dd;
		for (d = -(int32_t)w; d <= (int32_t)w && ok; d++) {
			double r = (double)ms[i + d] - m - sl * d;
			ok = r <= 0.75 && r >= -0.75;
		}
		if (ok) return m;
	}
	return (double)ms[i];
}


/* rbp's routine at column col gets [e, e + 1) for the beat placed there, else an empty range (start, start): with
 * rbp's downbeat flag set that still draws the downbeat's second column. The loop's columns ascend; a lower one than
 * the last starts the walk over. */
static inline int tk_range(const int16_t *px, const uint32_t *ent, uint32_t n, uint32_t *cur, uint32_t *last,
			   uint32_t col, uint32_t *start, uint32_t *end)
{
	uint32_t i = *cur;
	if (col < *last) i = 0;
	*last = col;
	while (i < n && (uint32_t)px[i] < col) i++;
	*cur = i;
	if (i < n && (uint32_t)px[i] == col) {
		*start = ent[i];
		*end = ent[i] + 1;
		return 1;
	}
	*end = *start;
	return 0;
}

/* tk_collect with the fitted times kept from the last picture (tk_time costs ~70 additions a beat: at
 * level 0 ~120 beats in view per deck, ~1.5 points of gui_task without this). A beat reuses prev's time when prev
 * has the same grid index with the same ms (prev ascending by index, as written here); else tk_time. *fits counts
 * the fits made. */
struct tk_beat2 { double t; uint32_t e, i, ms; };
static inline uint32_t tk_collect2(const uint32_t *ms, uint32_t n, const uint8_t *beats, uint32_t count, double z,
				   double q, int32_t lo, int32_t hi, struct tk_beat2 *out, uint32_t max, uint32_t *miss,
				   int *full, uint32_t *offs, const struct tk_beat2 *prev, uint32_t nprev, uint32_t *fits)
{
	double a = ((double)lo - 268.5 + q) * z / 0.15, b = ((double)hi - 268.5 + q) * z / 0.15;
	uint32_t l = 0, h = n, k = 0, i, j = 0;
	int o;
	int64_t e;
	*full = 0;
	while (l < h) {		/* first ms >= a */
		uint32_t m = l + (h - l) / 2;
		if ((double)ms[m] < a) l = m + 1; else h = m;
	}
	for (i = l; i < n && (double)ms[i] < b; i++) {
		if (tk_col((double)ms[i], z, q) < lo - 1) continue;
		if ((double)ms[i] * 0.15 + 2.0 >= (double)count) break;
		if ((e = tk_entry(beats, count, ms[i], &o)) < 0) {
			(*miss)++;
			continue;
		}
		if (k == max) {
			*full = 1;
			break;
		}
		if (offs) offs[o + 2]++;
		while (j < nprev && prev[j].i < i) j++;
		if (j < nprev && prev[j].i == i && prev[j].ms == ms[i]) {
			out[k].t = prev[j].t;
		} else {
			out[k].t = tk_time(ms, n, i);
			(*fits)++;
		}
		out[k].i = i;
		out[k].ms = ms[i];
		out[k++].e = (uint32_t)e;
	}
	return k;
}

/* tk_place for tk_beat2. */
static inline uint32_t tk_place2(const struct tk_beat2 *b, uint32_t n, const uint8_t *beats, uint32_t count, double z,
				 double q, int16_t *px, uint32_t *ent)
{
	uint32_t i, k = 0;
	for (i = 0; i < n; i++) {
		int32_t c = tk_col(b[i].t, z, q);
		if (c < 0 || c >= TK_W || b[i].e >= count || !beats[b[i].e]) continue;
		px[k] = (int16_t)c;
		ent[k++] = b[i].e;
	}
	return k;
}

/* The tick rule by the unscaled zoom (zoom x 100 from the table): rbp's own for an unscaled deck. */
static inline int ts_tick_for(uint32_t base100)
{
	return base100 >= 50 && base100 <= 400 ? TS_TICK_DRAW : TS_TICK_SKIP;
}


/* Settings file key waveform-scale=tempo|track, written only for TEMPO (older builds skip unknown keys). */
static inline int ts_settings_parse(const char *txt, size_t n)
{
	const char *p = txt, *end = txt + n;
	int on = 0;
	while (p < end) {
		const char *eol = memchr(p, '\n', (size_t)(end - p));
		if (!eol) eol = end;
		if (eol - p > 15 && !strncmp(p, "waveform-scale=", 15)) {
			if (xdj_word(p + 15, eol, "tempo")) on = 1;
			else if (xdj_word(p + 15, eol, "track")) on = 0;
		}
		p = eol + 1;
	}
	return on;
}

static inline int ts_settings_format(int on, char *out, size_t n)
{
	return on ? snprintf(out, n, "waveform-scale=tempo\n") : (n ? (out[0] = 0, 0) : 0);
}


/* ---- Browser preview (xdjmod.c pv_*) ----
 * Holding TAG TRACK in the browser or TAG LIST plays the highlighted track in the headphones; the browse knob skips
 * while held. The pure parts live here: the export.pdb track lookup, the browse object's
 * row under the cursor, the key state machine and the headphone mix. */

/* rekordbox export.pdb (DeviceSQL, the layout crate-digger documents; tools/pdb_tracks.py is the prototype). The
 * reader callback reads n bytes at off and returns 1, else 0. Only the track table (type 0) is walked. */
typedef int (*pdb_read_fn)(void *ctx, uint32_t off, void *buf, uint32_t n);
#define PDB_TITLE_MAX 256u
#define PDB_PATH_MAX 512u
struct pdb_track {
	uint32_t id;
	uint32_t title_n;		/* UTF-16 units in title */
	uint16_t title[PDB_TITLE_MAX];
	char path[PDB_PATH_MAX];	/* UTF-8, from the stick's root ("/Contents/...") */
};

static inline uint16_t pdb_u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static inline uint32_t pdb_u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* A DeviceSQL string at page offset o as UTF-16 units (to out, at most max); returns the count, -1 if malformed. */
static inline int pdb_str16(const uint8_t *pg, uint32_t psz, uint32_t o, uint16_t *out, uint32_t max)
{
	uint32_t b, n, i, k = 0;
	if (o >= psz) return -1;
	b = pg[o];
	if (b & 1) {			/* short ASCII: length in the kind byte */
		n = (b >> 1);
		if (n < 1 || o + n > psz) return -1;
		for (i = 1; i < n && k < max; i++) out[k++] = pg[o + i];
		return (int)k;
	}
	if (o + 4 > psz) return -1;
	n = pdb_u16(pg + o + 1);	/* total length with the 4-byte header */
	if (n < 4 || o + n > psz) return -1;
	if (b == 0x40) {
		for (i = 4; i < n && k < max; i++) out[k++] = pg[o + i];
		while (k && out[k - 1] == 0) k--;
		return (int)k;
	}
	if (b == 0x90) {
		for (i = 4; i + 1 < n && k < max; i += 2) out[k++] = pdb_u16(pg + o + i);
		while (k && out[k - 1] == 0) k--;
		return (int)k;
	}
	return -1;
}

/* UTF-16 units to UTF-8 (surrogate pairs joined, lone ones dropped); returns the length, 0 if it doesn't fit. */
static inline size_t pdb_utf8(const uint16_t *u, uint32_t n, char *out, size_t max)
{
	size_t o = 0;
	uint32_t i;
	for (i = 0; i < n; i++) {
		uint32_t c = u[i];
		if (c >= 0xd800 && c < 0xdc00 && i + 1 < n && u[i + 1] >= 0xdc00 && u[i + 1] < 0xe000) {
			c = 0x10000 + ((c - 0xd800) << 10) + (u[i + 1] - 0xdc00);
			i++;
		} else if (c >= 0xd800 && c < 0xe000) continue;
		if (c == 0) return 0;
		if (c < 0x80) { if (o + 1 >= max) return 0; out[o++] = (char)c; }
		else if (c < 0x800) { if (o + 2 >= max) return 0; out[o++] = (char)(0xc0 | c >> 6); out[o++] = (char)(0x80 | (c & 0x3f)); }
		else if (c < 0x10000) {
			if (o + 3 >= max) return 0;
			out[o++] = (char)(0xe0 | c >> 12);
			out[o++] = (char)(0x80 | ((c >> 6) & 0x3f));
			out[o++] = (char)(0x80 | (c & 0x3f));
		} else {
			if (o + 4 >= max) return 0;
			out[o++] = (char)(0xf0 | c >> 18);
			out[o++] = (char)(0x80 | ((c >> 12) & 0x3f));
			out[o++] = (char)(0x80 | ((c >> 6) & 0x3f));
			out[o++] = (char)(0x80 | (c & 0x3f));
		}
	}
	if (o >= max) return 0;
	out[o] = 0;
	return o;
}

/* Finds track id in the track table; page = a buffer of PDB_MAX_PAGE bytes. 1 = found (t filled), 0 = not there,
 * -1 = not a readable export.pdb. *pages counts the pages read. */
#define PDB_MAX_PAGE 65536u
static inline int pdb_find_track(pdb_read_fn rd, void *ctx, uint8_t *page, uint32_t id, struct pdb_track *t,
				 uint32_t *pages)
{
	uint8_t h[0x1c + 16 * 64];
	uint32_t psz, ntab, i, first = 0, last = 0, pg, guard;
	int have = 0;
	*pages = 0;
	if (!rd(ctx, 0, h, 0x1c)) return -1;
	psz = pdb_u32(h + 4);
	ntab = pdb_u32(h + 8);
	if (psz < 512 || psz > PDB_MAX_PAGE || (psz & (psz - 1)) || ntab == 0 || ntab > 64) return -1;
	if (!rd(ctx, 0x1c, h + 0x1c, 16 * ntab)) return -1;
	for (i = 0; i < ntab; i++)
		if (pdb_u32(h + 0x1c + 16 * i) == 0) {
			first = pdb_u32(h + 0x1c + 16 * i + 8);
			last = pdb_u32(h + 0x1c + 16 * i + 12);
			have = 1;
			break;
		}
	if (!have) return -1;
	for (pg = first, guard = 0; guard < (1u << 20); guard++) {
		uint32_t ptype, nxt, nrows, nrs, nrl, r;
		if (!rd(ctx, pg * psz, page, psz)) return -1;
		(*pages)++;
		ptype = pdb_u32(page + 8);
		nxt = pdb_u32(page + 12);
		nrs = page[24];
		nrl = pdb_u16(page + 34);
		nrows = nrl > nrs && nrl != 0x1fff ? nrl : nrs;
		if (ptype == 0 && !(page[27] & 0x40))
			for (r = 0; r < nrows; r++) {
				uint32_t g = r / 16, k = r % 16, gend, ro;
				if (g * 0x24 + 6 + 2 * k + 0x28 > psz) break;
				gend = psz - g * 0x24;
				if (!((pdb_u16(page + gend - 4) >> k) & 1)) continue;
				ro = 0x28 + pdb_u16(page + gend - 6 - 2 * k);
				if (ro + 94 + 42 > psz) continue;
				if (pdb_u32(page + ro + 72) == id) {
					uint16_t pu[PDB_PATH_MAX];
					int tn = pdb_str16(page, psz, ro + pdb_u16(page + ro + 94 + 34), t->title, PDB_TITLE_MAX);
					int pn = pdb_str16(page, psz, ro + pdb_u16(page + ro + 94 + 40), pu, PDB_PATH_MAX);
					if (tn < 0 || pn <= 0 || !pdb_utf8(pu, (uint32_t)pn, t->path, sizeof t->path)) return 0;
					t->id = id;
					t->title_n = (uint32_t)tn;
					return 1;
				}
			}
		if (pg == last || nxt == 0) break;
		pg = nxt;
	}
	return 0;
}

/* rbp's browse object (rbp 2.21): a pointer at 0x10e4e48 to
 * 0x2f988 bytes (allocated at 0x1542e0). +4 = the device being browsed; per device a stack of 12 levels (0x41c each,
 * from +0x19b28 + 0x3150 * dev, current level at +0x5904 + 4 * dev): level entry +4 = index of the window's first row,
 * +8 = the cursor inside the window (0x1d3118 adds them for the load request). The window's rows: count at
 * +0xc2e4 + 0x14cc * dev, then up to 10 records of 532 bytes: +0 track ID, +0x14 the shown text (UTF-16LE) (0x1e4f6c
 * reads them this way for the load). */
#define PV_BR_PTR	0x10e4e48u
#define PV_BR_SIZE	0x2f988u
#define PV_BR_DEV	0x4u
#define PV_BR_DEVS	7u
#define PV_BR_LEVEL	0x5904u
#define PV_BR_STACK	0x19b28u	/* 0x19800 + 0x328 (0x1d3118, 0x1e4f9c) */
#define PV_BR_DEVSZ	0x3150u
#define PV_BR_LVSZ	0x41cu
#define PV_BR_LEVELS	12u
#define PV_BR_ROWS	0xc2e4u
#define PV_BR_ROWSZ	0x14ccu
#define PV_BR_REC	532u
#define PV_BR_RECS	10u
#define PV_BR_TEXT	0x14u
typedef int (*pv_word_fn)(void *ctx, uint32_t a, uint32_t *v);
struct pv_row { uint32_t obj, dev, level, top, cursor, count, rec, id; };
/* The record under the cursor: 1 = r filled, 0 = nothing sensible there (reason in *why). */
static inline int pv_row_at_cursor(pv_word_fn w, void *ctx, struct pv_row *r, const char **why)
{
	uint32_t e;
	memset(r, 0, sizeof *r);
	*why = "browse object";
	if (!w(ctx, PV_BR_PTR, &r->obj) || r->obj < 0x10000u || r->obj > 0xffffffffu - PV_BR_SIZE) return 0;
	*why = "device";
	if (!w(ctx, r->obj + PV_BR_DEV, &r->dev) || r->dev >= PV_BR_DEVS) return 0;
	*why = "level";
	if (!w(ctx, r->obj + PV_BR_LEVEL + 4 * r->dev, &r->level) || r->level >= PV_BR_LEVELS) return 0;
	e = r->obj + PV_BR_STACK + PV_BR_DEVSZ * r->dev + PV_BR_LVSZ * r->level;
	*why = "cursor";
	if (!w(ctx, e + 4, &r->top) || !w(ctx, e + 8, &r->cursor)) return 0;
	*why = "rows";
	if (!w(ctx, r->obj + PV_BR_ROWS + PV_BR_ROWSZ * r->dev, &r->count) || r->count > PV_BR_RECS) return 0;
	*why = "cursor outside the rows";
	if (r->cursor >= r->count) return 0;
	r->rec = r->obj + PV_BR_ROWS + PV_BR_ROWSZ * r->dev + 4 + PV_BR_REC * r->cursor;
	*why = "track ID";
	if (!w(ctx, r->rec, &r->id) || r->id == 0) return 0;
	*why = "";
	return 1;
}

/* TAG LIST: its own window in the same object, same record format. Level entry
 * at +0x2cb40: +0 total tracks, +4 window top, +8 cursor in the window;
 * visible rows: count at +0x17190, records from +0x17194. dev = PV_TL_DEV (the stick isn't known: both are tried). */
#define PV_TL_ENTRY	0x2cb40u
#define PV_TL_ROWS	0x17190u
#define PV_TL_DEV	0xffu
static inline int pv_tl_row(pv_word_fn w, void *ctx, struct pv_row *r, const char **why)
{
	memset(r, 0, sizeof *r);
	r->dev = PV_TL_DEV;
	*why = "browse object";
	if (!w(ctx, PV_BR_PTR, &r->obj) || r->obj < 0x10000u || r->obj > 0xffffffffu - PV_BR_SIZE) return 0;
	*why = "tag list cursor";
	if (!w(ctx, r->obj + PV_TL_ENTRY + 4, &r->top) || !w(ctx, r->obj + PV_TL_ENTRY + 8, &r->cursor)) return 0;
	*why = "tag list rows";
	if (!w(ctx, r->obj + PV_TL_ROWS, &r->count) || r->count > PV_BR_RECS) return 0;
	*why = "cursor outside the rows";
	if (r->cursor >= r->count) return 0;
	r->rec = r->obj + PV_TL_ROWS + 4 + PV_BR_REC * r->cursor;
	*why = "track ID";
	if (!w(ctx, r->rec, &r->id) || r->id == 0) return 0;
	*why = "";
	return 1;
}

/* The row's text against the pdb title: equal, or (rbp cuts long titles) the shorter one a prefix of at least 32 units. */
static inline int pv_title_match(const uint16_t *row, uint32_t rn, const uint16_t *title, uint32_t tn)
{
	uint32_t i, n = rn < tn ? rn : tn;
	if (n == 0) return 0;
	for (i = 0; i < n; i++)
		if (row[i] != title[i]) return 0;
	return rn == tn || n >= 32;
}

/* Key state machine. The key hook (rbp's posting thread) and the preview thread change it with compare-and-swap. */
enum { PV_IDLE = 0, PV_HELD, PV_STARTING, PV_PLAYING, PV_FAILED };
#define PV_HOLD_US	200000u	/* a press this long is a hold (0.2 s) */
#define PV_SKIP_S	4u	/* one rotary step */
#define PV_KEY_ROT	0x4205u	/* the browse rotary: act 3 = turn (a = steps), 0/2 = push/release */
enum { PV_ACT_PRESS = 0, PV_ACT_RELEASE = 2, PV_ACT_TURN = 3 };
/* What the hook does with one key event (posting thread only). */
enum { PV_PASS = 0, PV_SWALLOW, PV_REPLAY };	/* REPLAY: post the held press, then this release */


/* TAG TRACK is the preview button (next to the browse knob: preview and skip with one
 * hand), and only while the browser shows: rbp's LED frame byte 11 bit 0x80 = BROWSE lit (0x40 = TAG
 * LIST). pv_held holds PV_TAG_HELD | instance (never 0).
 * Elsewhere TAG TRACK passes untouched; in the browser a tap is replayed at the release (it tags, a little later). */
#define PV_KEY_TAG	0x420bu	/* TAG TRACK/REMOVE (console "tagtrack") */
#define PV_TAG_HELD	0x100u
#define PV_LED_BROWSE_BYTE	11
#define PV_LED_BROWSE_BIT	0x80u
#define PV_LED_TAGLIST_BIT	0x40u	/* TAG LIST lit (previews there too) */
static inline int pv_key_decide_tag(volatile int *state, volatile uint32_t *held_inst, volatile int *skip, uint32_t code,
				    uint32_t act, uint32_t inst, int32_t a, int browsing)
{
	uint32_t me = PV_TAG_HELD | (inst & 0xffu);
	if (code == PV_KEY_TAG) {
		if (act == PV_ACT_PRESS) {
			int idle = PV_IDLE;
			if (browsing && __atomic_load_n(held_inst, __ATOMIC_ACQUIRE) == 0 &&
			    __atomic_compare_exchange_n(state, &idle, PV_HELD, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
				__atomic_store_n(held_inst, me, __ATOMIC_RELEASE);
				return PV_SWALLOW;
			}
			return PV_PASS;
		}
		if (act == PV_ACT_RELEASE && __atomic_load_n(held_inst, __ATOMIC_ACQUIRE) == me) {
			int st = PV_HELD;
			__atomic_store_n(held_inst, 0u, __ATOMIC_RELEASE);
			if (__atomic_compare_exchange_n(state, &st, PV_IDLE, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
				return PV_REPLAY;	/* a tap: it tags after all */
			st = PV_FAILED;
			if (__atomic_compare_exchange_n(state, &st, PV_IDLE, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
				return PV_REPLAY;	/* held, nothing to preview: TAG TRACK's own function */
			return PV_SWALLOW;		/* STARTING / PLAYING: the preview thread stops and goes IDLE */
		}
		return __atomic_load_n(held_inst, __ATOMIC_ACQUIRE) == me ? PV_SWALLOW : PV_PASS;
	}
	if (code == PV_KEY_ROT && __atomic_load_n(held_inst, __ATOMIC_ACQUIRE) != 0) {
		int st = __atomic_load_n(state, __ATOMIC_ACQUIRE);
		if (st == PV_STARTING || st == PV_PLAYING) {
			if (act == PV_ACT_TURN) __atomic_fetch_add(skip, a, __ATOMIC_ACQ_REL);
			return PV_SWALLOW;
		}
	}
	return PV_PASS;
}
/* the stick to look in first: the browse object's device 1 is USB2; anything else tries USB1 first */
static inline uint32_t pv_stick_first(uint32_t dev) { return dev == 1 ? 2u : 1u; }

/* Utility PREVIEW CUE LEVEL: OFF or -12..+12 dB in 3 dB steps; 0 dB = a track cued with
 * its TRIM at 12 o'clock. Settings key "preview-cue=off|-12|-9|...|0|...|+12". */
#define PV_LEVELS	10
#define PV_LEVEL_0DB	5
static inline int pv_level_db(int sel) { return sel >= 1 && sel < PV_LEVELS ? -12 + 3 * (sel - 1) : 0; }
static inline int pv_settings_parse(const char *txt, size_t n, int def)
{
	const char *p = txt, *end = txt + n;
	int sel = def;
	while (p < end) {
		const char *eol = memchr(p, '\n', (size_t)(end - p));
		if (!eol) eol = end;
		if (eol - p > 12 && !strncmp(p, "preview-cue=", 12)) {
			const char *v = p + 12;
			if (xdj_word(v, eol, "off")) sel = 0;
			else {
				char b[8];
				size_t l = (size_t)(eol - v);
				int db, k;
				char *e;
				while (l && (v[l - 1] == ' ' || v[l - 1] == '\r')) l--;
				if (l > 0 && l < sizeof b) {
					memcpy(b, v, l);
					b[l] = 0;
					db = (int)strtol(b, &e, 10);
					if (*e == 0 && db >= -12 && db <= 12 && db % 3 == 0)
						for (k = 1; k < PV_LEVELS; k++)
							if (pv_level_db(k) == db) sel = k;
				}
			}
		}
		p = eol + 1;
	}
	return sel;
}
static inline int pv_settings_format(int sel, char *out, size_t n)
{
	if (sel <= 0 || sel >= PV_LEVELS) return snprintf(out, n, "preview-cue=off\n");
	return pv_level_db(sel) ? snprintf(out, n, "preview-cue=%+d\n", pv_level_db(sel)) : snprintf(out, n, "preview-cue=0\n");
}

/* The audio side: a single-producer single-consumer ring of stereo float frames (preview thread writes, rbp's audio
 * thread reads) and the mix into the headphone buffer. */
#define PV_RING		65536u		/* frames, 1.49 s */
#define PV_FADE		441u		/* frames: 10 ms fade in / out */
struct pv_ring { float *buf; volatile uint32_t w, r; };
static inline uint32_t pv_ring_fill(const struct pv_ring *q)
{
	return __atomic_load_n(&q->w, __ATOMIC_ACQUIRE) - __atomic_load_n(&q->r, __ATOMIC_ACQUIRE);
}

/* The preview like a third cued deck: added to the headphone signal instead of replacing it
 * (rbp adds cued channels the same way). split: mono (L+R)/2 on the left (cue) side only. Clamped to +-1. */
static inline int pv_mix_block_add(struct pv_ring *q, float *out, unsigned n, int play, float *g, float gain, int split,
				   uint32_t *under)
{
	uint32_t have, used = 0, r;
	unsigned i;
	float step = 1.0f / (float)PV_FADE;
	if (!play && *g <= 0.0f) return 1;
	have = pv_ring_fill(q);
	r = __atomic_load_n(&q->r, __ATOMIC_RELAXED);
	for (i = 0; i < n; i++) {
		float pl = 0.0f, pr = 0.0f, gg;
		if (play) { *g += step; if (*g > 1.0f) *g = 1.0f; }
		else { *g -= step; if (*g < 0.0f) *g = 0.0f; }
		if (used < have) {
			uint32_t k = (r + used) & (PV_RING - 1);
			pl = q->buf[2 * k] * gain;
			pr = q->buf[2 * k + 1] * gain;
			used++;
		} else if (play) (*under)++;
		gg = *g;
		if (split) {
			float v = out[2 * i] + 0.5f * (pl + pr) * gg;
			out[2 * i] = v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v;
		} else {
			float vl = out[2 * i] + pl * gg, vr = out[2 * i + 1] + pr * gg;
			out[2 * i] = vl > 1.0f ? 1.0f : vl < -1.0f ? -1.0f : vl;
			out[2 * i + 1] = vr > 1.0f ? 1.0f : vr < -1.0f ? -1.0f : vr;
		}
	}
	__atomic_store_n(&q->r, r + used, __ATOMIC_RELEASE);
	return 0;
}

#endif
