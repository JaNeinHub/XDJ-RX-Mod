/*
 * libxdjmod core: the parts that need neither Linux nor rbp's process, so they can be tested off the device:
 *
 * - a seqlock and a lock-free multi-producer event ring (drops when full, never blocks) for the log
 * - the settings file
 * - the code sequences the library installs in rbp, with the instructions and addresses they rely on
 * - the logic of the cue modes, mono, the meter switch, the frame rate, SCREEN SYNC, the waveform scroll,
 *   colour waveforms, beat jump and the jog light
 */
#ifndef XDJMOD_CORE_H
#define XDJMOD_CORE_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

#define MAX_CH 8	/* channels per PCM stream (struct pcm_acc) */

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

/* ---------- panel: LED frames and the cue mode ----------
 * LED frames (SUBUCOM_IOC_MESSAGE on /dev/subucom_spi*, multi 0 part 0): CUE CH1 LED = byte 10 bit 0x20, CUE CH2 LED =
 * byte 10 bit 0x10; CRC-16/X-25 over bytes 0..19 with each 32-bit word byte-swapped, little-endian
 * in bytes 22/23 (verified on 340 recorded frames). */
#define PANEL_TX_MIN_LEN	24
#define PANEL_TX_CUE_BYTE	10
#define PANEL_TX_CUE1_BIT	0x20
#define PANEL_TX_CUE2_BIT	0x10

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
 *     fps=20|30                        screen frame rate (gui_task); 40 and 60 read as 30
 *     waveform=blue|rgb|3band          waveform colours (written only when not blue)
 *     scroll=original|smooth           big waveform position (written only when smooth)
 *     jog-light=on-air, beatjump-a=…, beatjump-b=…   (oa_settings_parse, bj_settings_parse)
 * Read for compatibility with earlier mod versions, without effect here: next=measure (a one-shot test mode) and
 * sync=… (SCREEN SYNC is fixed at 4.5 ms). The earliest files hold just "split" (= SPLIT STEREO) or "normal". */
/* Screen frame rates offered in the menu, index = setting. Index 0 = Pioneer's 20 fps, 1 = 30 fps, 2 = 60 fps.
 * UI timers (0x1655b0) are scaled by real elapsed time whenever period < 50 ms so animations/blinks stay real-time. */
#define GUI_RATES 3
static const char *const xdj_fps_name[GUI_RATES] = { "20", "30", "60" };
/* SCREEN SYNC (see sync_next): Pioneer's refresh wait, at the refresh, or that many ms before it. The library always
 * uses 4.5 (SYNC_GIG); the others are only names for the settings file. */
#define SYNC_MODES 6
static const char *const xdj_sync_name[SYNC_MODES] = { "pioneer", "refresh", "1.5", "3.0", "4.5", "6.0" };

struct xdj_settings {
	int mode, split, meter_pre, master_mono, booth_mono, fps;
	int measure_next;	/* next=measure from an earlier version's file; the library ignores it */
	int wave;		/* WAVE_BLUE / WAVE_RGB / WAVE_3BAND / WAVE_DENON */
	int wave_bright;	/* 0 = NORMAL (default), 1 = DIM (~56% club night mode) */
	int scroll;		/* 0 Pioneer's position, 1 SMOOTH (the position at draw time) */
	int sync;		/* SCREEN SYNC: 0 = OFF (default), 2..5 = 1.5 / 3.0 / 4.5 / 6.0 ms */
};
#define WAVE_BLUE 0
#define WAVE_RGB 1
#define WAVE_3BAND 2
#define WAVE_DENON 3
#define WAVE_MODES 4
static const char *const xdj_wave_name[WAVE_MODES] = { "blue", "rgb", "3band", "denon" };

static inline void xdj_settings_default(struct xdj_settings *st)
{
	st->mode = HP_SPLIT_STEREO;
	st->split = HP_SPLIT_STEREO;
	st->meter_pre = 1;
	st->master_mono = 0;
	st->booth_mono = 0;
	st->fps = 1;		/* 30 FPS default */
	st->measure_next = 0;
	st->wave = WAVE_BLUE;
	st->wave_bright = 0;	/* NORMAL default */
	st->scroll = 0;
	st->sync = 0;		/* SCREEN SYNC default OFF */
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
	if (xdj_word(p, end, "split")) {	/* the earliest files */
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
			if (xdj_word(p + 4, eol, "40")) st->fps = 1;	/* 40 from older files */
		} else if (eol - p > 5 && !strncmp(p, "next=", 5)) {
			st->measure_next = xdj_word(p + 5, eol, "measure");
		} else if (eol - p > 11 && !strncmp(p, "booth-mono=", 11)) {
			if (xdj_word(p + 11, eol, "yes")) st->booth_mono = 1;
			if (xdj_word(p + 11, eol, "no")) st->booth_mono = 0;
		} else if (eol - p > 9 && !strncmp(p, "waveform=", 9)) {
			int k;
			for (k = 0; k < WAVE_MODES; k++)
				if (xdj_word(p + 9, eol, xdj_wave_name[k])) st->wave = k;
		} else if (eol - p > 12 && !strncmp(p, "wave-bright=", 12)) {
			if (xdj_word(p + 12, eol, "dim")) st->wave_bright = 1;
			if (xdj_word(p + 12, eol, "normal")) st->wave_bright = 0;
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
	return snprintf(out, n, "mode=%s\nsplit=%s\nmeter=%s\nmaster-mono=%s\nbooth-mono=%s\nfps=%s\n%s%s%s%s%s%s%s%s%s",
			xdj_cue_name(st->mode), xdj_cue_name(st->split), st->meter_pre ? "pre" : "post",
			st->master_mono ? "yes" : "no", st->booth_mono ? "yes" : "no",
			xdj_fps_name[st->fps >= 0 && st->fps < GUI_RATES ? st->fps : 0],
			st->wave > 0 && st->wave < WAVE_MODES ? "waveform=" : "",
			st->wave > 0 && st->wave < WAVE_MODES ? xdj_wave_name[st->wave] : "",
			st->wave > 0 && st->wave < WAVE_MODES ? "\n" : "",
			st->wave_bright ? "wave-bright=dim\n" : "",
			st->scroll ? "scroll=smooth\n" : "",
			sy ? "sync=" : "", sy ? xdj_sync_name[st->sync] : "", sy ? "\n" : "",
			st->measure_next ? "next=measure\n" : "");
}

/* The stereo blend path's fixed gain: a literal pair of floats {7.4989, 7.4989} (+17.5 dB) at 0x68320,
 * loaded only by the vldr at 0x68088 (HeadPhone stereo path). The split path
 * has its own copy at 0x68070. In split mode with no cue, the master plays through the stereo path on
 * both ears, which sounds louder than the master on one ear while cued, so the library lowers this
 * gain by HP_TRIM_DEFAULT dB while SPLIT STEREO is selected and restores the exact original otherwise. */
#define HP_STEREO_GAIN_ADDR	0x68320u
#define HP_STEREO_GAIN_BITS	0x40eff755u	/* 7.4989419f */
#define HP_TRIM_DEFAULT		4		/* dB */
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
 * never-called function after the meter sequence). It calls a C function gui_frame(dt) in the library that
 * returns the sleep in ms (gui_sleep_ms), then sleeps if that's > 0 and goes on at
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

static const uint32_t gui_period_ms[GUI_RATES] = { 50, 33, 17 };	/* ms per frame, by setting (20 / 30 / 60 fps) */

/* Sleep after a frame that took dt ms. On time: the rest of the period. Late (dt >= period): at 20 fps exactly
 * Pioneer (draw the next frame at once, b3aac/b3ab0); at higher rates also at once, unless the previous frame was
 * late too: then GUI_MIN_SLEEP, so a drawing loop that can't keep up (real-time priority) still leaves core 0 to
 * the other tasks. A fixed minimum sleep (2 ms) would delay exactly the frames that are late. */
static inline uint32_t gui_sleep_ms(uint32_t dt, uint32_t period, int *prev_late)
{
	int late = dt >= period;
	int was = *prev_late;
	*prev_late = late;
	if (!late) return period - dt;
	if (period >= 50) return 0;
	return was ? GUI_MIN_SLEEP : 0;
}

#define FBIO_WAITFORVSYNC_ 0x40044620u	/* _IOW('F', 0x20, u32) = MXCFB_WAIT_FOR_VSYNC on i.MX */

/* ---- SCREEN SYNC ----
 * rbp's DirectFB waits for the refresh interrupt in gui_task, then copies the finished picture into the single-page
 * screen (~2 ms). The copy overtakes the top-to-bottom readout at row ~93: the tear. With SCREEN SYNC on, the mod's
 * own thread does the refresh waits and keeps the refresh phase (vs_pll), and gui_task's wait becomes a sleep until
 * the next "refresh - lead" (sync_next). Started early enough, the copy runs while the readout is in the bottom rows
 * or the blanking, stays ahead of it and leaves no edge. The library always starts gui_task's copy 4.5 ms
 * before the refresh (SYNC_GIG); SYNC_MODES and the names are with the settings file. */
static const int32_t sync_lead_us[SYNC_MODES] = { 0, 0, 1500, 3000, 4500, 6000 };
#define SYNC_PERIOD_NOMINAL_Q8 (16800u * 256u)	/* the panel's refresh (measured: 16.80 ms), us * 256 */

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
	uint32_t wakes, resets, res_sum, res_max, late;	/* residuals against the model, us */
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

static inline void vs_pll_add(struct vs_pll *p, uint64_t t)
{
	int32_t r;
	p->wakes++;
	if (!p->n || t < p->last || t - p->last > 500000u) {
		if (p->n) p->resets++;
		p->anchor = p->last = p->learn_t0 = t;
		p->learn[0] = 0;
		p->n = 1;
		p->period_q8 = 0;
		p->win = p->windows = p->valid = 0;
		return;
	}
	p->last = t;
	if (!p->period_q8) {
		p->learn[p->n++] = (uint32_t)(t - p->learn_t0);
		if (p->n == VS_WIN) vs_pll_learn(p);
		return;
	}
	p->n++;
	r = vs_pll_res(p, t);
	if (p->valid) {
		uint32_t a = r > 0 ? (uint32_t)r : 0;
		p->res_sum += a;
		if (a > p->res_max) p->res_max = a;
		if (a > VS_LATE_US) p->late++;
	}
	if (!p->win || r < p->win_res) {
		p->win_res = r;
		p->win_t = t;
	}
	if (++p->win < VS_WIN) return;
	{
		uint64_t span = p->win_t - p->prev_win_t;
		int64_t k = floor_div64((int64_t)span * 256 + p->period_q8 / 2, (int64_t)p->period_q8);
		if (k > 0) {
			uint32_t pn = (uint32_t)(span * 256 / (uint64_t)k);
			p->period_q8 = p->valid ? (uint32_t)(((uint64_t)p->period_q8 * 3 + pn + 2) / 4) : pn;
			p->valid = 1;
		}
	}
	p->anchor = p->prev_win_t = p->win_t;
	p->windows++;
	p->win = 0;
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

/* ---- CLUB LIMITER: master safety chain (25 Hz subsonic/DC high-pass + soft peak limiter) ----
 * Master output only, applied by the library's snd_pcm_writei hook. The high-pass is a 2nd-order
 * Butterworth at 25 Hz; the limiter holds the sample peak at or below -1 dBFS with a soft knee, a 1 ms
 * attack and a 150 ms release. It is a sample-peak safety limiter, not an oversampled true-peak one:
 * inter-sample peaks can still pass it. Real-time safe: arithmetic only, all state in the caller's slot;
 * the coefficients and the attack/release constants are computed once per PCM, outside the audio path. */
#define CLUB_HP_HZ	25.0f
#define CLUB_HP_Q	0.70710678f
#define CLUB_THRESH	0.89125094f	/* -1 dBFS */
#define CLUB_KNEE	0.08912509f	/* 10 % of the threshold */
#define CLUB_ATTACK_S	0.001f
#define CLUB_RELEASE_S	0.150f

struct club_dsp {
	float b0, b1, b2, a1, a2;	/* high-pass, a0 normalised to 1 */
	float x1l, x2l, y1l, y2l;
	float x1r, x2r, y1r, y2r;
	float env;			/* peak envelope (linear) */
	float gain;			/* limiter gain, 0..1 */
	float mix;			/* 0 = bypass, 1 = full */
	float att, rel;			/* per-sample attack/release coefficients */
	uint32_t rate;
	int ready;
};

static inline void club_dsp_reset(struct club_dsp *c)
{
	c->x1l = c->x2l = c->y1l = c->y2l = 0.0f;
	c->x1r = c->x2r = c->y1r = c->y2r = 0.0f;
	c->env = 0.0f;
	c->gain = 1.0f;
	c->mix = 0.0f;
}

static inline void club_dsp_init(struct club_dsp *c, uint32_t rate)
{
	double w0, cs, sn, alpha, a0;
	if (rate < 8000u) rate = 44100u;
	w0 = 2.0 * 3.14159265358979323846 * (double)CLUB_HP_HZ / (double)rate;
	cs = cos(w0);
	sn = sin(w0);
	alpha = sn / (2.0 * (double)CLUB_HP_Q);
	a0 = 1.0 + alpha;
	c->b0 = (float)(((1.0 + cs) / 2.0) / a0);
	c->b1 = (float)((-(1.0 + cs)) / a0);
	c->b2 = c->b0;
	c->a1 = (float)((-2.0 * cs) / a0);
	c->a2 = (float)(((1.0 - alpha) / a0));
	c->att = 1.0f - expf(-1.0f / (CLUB_ATTACK_S * (float)rate));
	c->rel = 1.0f - expf(-1.0f / (CLUB_RELEASE_S * (float)rate));
	c->rate = rate;
	c->ready = 1;
	club_dsp_reset(c);
}

/* Soft-knee static gain for a peak: 1 below T-K, T/peak above T+K, smoothstep through the knee. */
static inline float club_gain_for(float peak)
{
	const float t = CLUB_THRESH, k = CLUB_KNEE;
	float x, s, hard;
	if (peak <= t - k) return 1.0f;
	hard = t / peak;
	if (peak >= t + k) return hard;
	x = (peak - (t - k)) / (2.0f * k);
	s = x * x * (3.0f - 2.0f * x);
	return 1.0f + (hard - 1.0f) * s;
}

static inline int32_t club_to_s24(float x)
{
	float v = x * 8388608.0f;
	if (v > 8388607.0f) v = 8388607.0f;
	else if (v < -8388608.0f) v = -8388608.0f;
	return (int32_t)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

/* Process one interleaved stereo S24_LE buffer. mix_to ramps the whole chain in or out across the
 * buffer (0 = dry, 1 = full) so enabling or disabling it never clicks. */
static inline void club_process_s24(int32_t *dst, const int32_t *src, unsigned long frames,
				    struct club_dsp *c, float mix_to)
{
	const float scale = 1.0f / 8388608.0f;
	float mix = c->mix, dmix = (mix_to - mix) / (float)frames;
	unsigned long i;
	for (i = 0; i < frames; i++) {
		float l = (float)s24_sext(src[2 * i]) * scale;
		float r = (float)s24_sext(src[2 * i + 1]) * scale;
		float yl = c->b0 * l + c->b1 * c->x1l + c->b2 * c->x2l - c->a1 * c->y1l - c->a2 * c->y2l;
		float yr = c->b0 * r + c->b1 * c->x1r + c->b2 * c->x2r - c->a1 * c->y1r - c->a2 * c->y2r;
		float peak, target, g, ol, orr, ml, mr;
		c->x2l = c->x1l; c->x1l = l; c->y2l = c->y1l; c->y1l = yl;
		c->x2r = c->x1r; c->x1r = r; c->y2r = c->y1r; c->y1r = yr;
		peak = fabsf(yl) > fabsf(yr) ? fabsf(yl) : fabsf(yr);
		c->env = peak > c->env ? peak : c->env + (peak - c->env) * c->rel;
		target = club_gain_for(c->env);
		c->gain += (target - c->gain) * (target < c->gain ? c->att : c->rel);
		g = c->gain;
		ol = yl * g;
		orr = yr * g;
		if (ol > 0.999f) ol = 0.999f; else if (ol < -0.999f) ol = -0.999f;
		if (orr > 0.999f) orr = 0.999f; else if (orr < -0.999f) orr = -0.999f;
		mix += dmix;
		ml = l + (ol - l) * mix;
		mr = r + (orr - r) * mix;
		dst[2 * i] = s24_like(src[2 * i], club_to_s24(ml));
		dst[2 * i + 1] = s24_like(src[2 * i + 1], club_to_s24(mr));
	}
	c->mix = mix_to;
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
#if defined(__arm__)
#define WAVE_PCS __attribute__((pcs("aapcs-vfp")))	/* the float in s0, as rbp passes it */
#else
#define WAVE_PCS
#endif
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
static inline uint16_t be16(const uint8_t *p) { return (uint16_t)((uint32_t)p[0] << 8 | p[1]); }
static inline uint16_t xdj_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
	return (uint16_t)(((uint32_t)(r >> 3) << 11) | ((uint32_t)(g >> 2) << 5) | (uint32_t)(b >> 3));
}

struct xdj_cue {
	uint8_t hc;		/* 1..8 = Hot Cue A..H */
	uint8_t loop;		/* 1 if hot loop, 0 if cue point */
	uint16_t rgb;		/* RGB565 rekordbox colour, 0 = default green/orange */
	uint32_t ms;		/* position in ms */
	uint32_t end_ms;	/* loop end in ms (when loop != 0) */
};

/* Parse rekordbox PCO2 type 1 (hot cues A-H + colours) from an .EXT analysis file. */
static inline uint8_t anlz_pco2(const uint8_t *d, size_t len, struct xdj_cue out[8])
{
	size_t o;
	uint8_t ncue = 0;
	if (!d || len < 12 || memcmp(d, "PMAI", 4) != 0) return 0;
	o = be32(d + 4);
	if (o < 12) return 0;
	while (o <= len && len - o >= 20) {
		uint32_t lh = be32(d + o + 4), lt = be32(d + o + 8);
		if (lh < 12 || lt < lh || lt > len - o) break;
		if (memcmp(d + o, "PCO2", 4) == 0 && be32(d + o + 12) == 1) {
			unsigned n = be16(d + o + 16), i;
			size_t q = o + lh;
			for (i = 0; i < n && q + 0x1c <= o + lt && ncue < 8; i++) {
				uint32_t el = be32(d + q + 8);
				uint32_t hc;
				uint16_t rgb = 0;
				if (el < 0x1c || el > o + lt - q || memcmp(d + q, "PCP2", 4) != 0) break;
				hc = be32(d + q + 12);
				if (el >= 0x2c) {
					uint32_t lc = be32(d + q + 0x28);
					if (lc <= el && 0x2c + lc + 4 <= el) {
						const uint8_t *c = d + q + 0x2c + lc;	/* code, R, G, B */
						if (c[0] || c[1] || c[2] || c[3])
							rgb = xdj_rgb565(c[1], c[2], c[3]);
					}
				}
				if (hc >= 1 && hc <= 8) {
					out[ncue].hc = (uint8_t)hc;
					out[ncue].loop = d[q + 0x10] == 2 ? 1 : 0;
					out[ncue].rgb = rgb;
					out[ncue].ms = be32(d + q + 0x14);
					out[ncue].end_ms = be32(d + q + 0x18);
					ncue++;
				}
				q += el;
			}
		}
		o += lt;
	}
	return ncue;
}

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

/* Dim an RGB565 colour to ~56% (5/8) brightness for dark-booth club mode (zero division, zero channel bleed). */
static inline uint16_t wave_dim_rgb565(uint16_t c)
{
	return (uint16_t)(((c >> 1) & 0x7befu) + ((c >> 3) & 0x18e3u));
}

/* Remap a rekordbox RGB565 waveform colour (R=low, G=mid, B=high) into Denon Engine OS / Prime 4
 * tri-band style: low = electric blue (#006BFF), mid = vibrant Prime emerald green (#00E852),
 * high = crisp white (#FFFFFF). Used when a track has .EXT (PWV5/PWV4) without .2EX (PWV7/PWV6). */
static inline uint16_t wave_denon_rgb565(uint16_t c)
{
	uint32_t lo, mi, hi, r5, g6, b5;
	if (!c) return 0;
	lo = (c >> 11) & 31u;
	mi = (c >> 6) & 31u;
	hi = c & 31u;
	r5 = hi;
	g6 = (mi * 58u + lo * 26u + hi * 63u) >> 5;
	b5 = (lo * 31u + mi * 10u + hi * 31u) >> 5;
	if (g6 > 63u) g6 = 63u;
	if (b5 > 31u) b5 = 31u;
	return (uint16_t)((r5 << 11) | (g6 << 5) | b5);
}

/* One column as 0x1caf58 draws it. rgb = a colour per entry (n of them; 0 = none) or NULL: Pioneer's blue. With
 * colours, a column covering several entries takes the colour of its tallest one (Pioneer: the first one's). */
static inline void wave_draw_col_mode(uint16_t *canvas, uint32_t deck, uint32_t col, const uint8_t *buf, const uint8_t *flags,
				      uint32_t start, uint32_t end, float zoom, const uint16_t *rgb, uint32_t n, int denon, int dim)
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
	if (rgb && top < n) {
		c = rgb[top];
		if (denon && c) c = wave_denon_rgb565(c);
	}
	if (!c) c = wave_blue[buf[2 * start + 1] < 7 ? buf[2 * start + 1] : 7];
	if (dim) c = wave_dim_rgb565(c);
	px = canvas + (WAVE_DECK_ROWS * deck + WAVE_MID) * WAVE_W + col;
	for (y = 0; y < WAVE_HALF; y++, px -= WAVE_W)
		*px = y < h ? c : !(f & 6) ? 0 : (f & 4) ? 0x3186 : 0xb300;
}

static inline void wave_draw_col(uint16_t *canvas, uint32_t deck, uint32_t col, const uint8_t *buf, const uint8_t *flags,
				 uint32_t start, uint32_t end, float zoom, const uint16_t *rgb, uint32_t n)
{
	wave_draw_col_mode(canvas, deck, col, buf, flags, start, end, zoom, rgb, n, 0, 0);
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
/* Row colour by the bands that reach it (low 4 | mid 2 | high 1), overlaps blended as the NXS2 mod does (rekordbox
 * shows the same blend). */
static const uint16_t band_rgb[8] = { 0x0000, 0xffff, 0xfd20, 0xff9a, 0x02bc, 0xd6ff, 0xb341, 0xf75a };
/* Denon DJ Engine OS / Prime 4 tri-band palette (low 4 | mid 2 | high 1):
 * low = electric blue (#006BFF), mid = Prime emerald green (#00E852), high = crisp white (#FFFFFF). */
static const uint16_t band_denon[8] = { 0x0000, 0xffff, 0x074a, 0x97f6, 0x035f, 0x8e5f, 0x0657, 0xcfff };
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
 * per entry, n entries), coloured with pal[8]. A column that starts past the track's entries (rbp's extra ones) is Pioneer's blue one. */
static inline void wave_draw_col3_pal(uint16_t *canvas, uint32_t deck, uint32_t col, const uint8_t *buf, const uint8_t *flags,
				      uint32_t start, uint32_t end, float zoom, const uint8_t *b, uint32_t n, const uint16_t pal[8], int dim)
{
	uint32_t lo, mi, hi, i, y, last = start + 1;
	uint8_t f = flags[12 * start + 8];
	uint16_t *px;
	if (start >= n) {
		wave_draw_col_mode(canvas, deck, col, buf, flags, start, end, zoom, NULL, 0, 0, dim);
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
		*px = k ? (dim ? wave_dim_rgb565(pal[k]) : pal[k]) : !(f & 6) ? 0 : (f & 4) ? 0x3186 : BAND_LOOP;
	}
}

static inline void wave_draw_col3(uint16_t *canvas, uint32_t deck, uint32_t col, const uint8_t *buf, const uint8_t *flags,
				  uint32_t start, uint32_t end, float zoom, const uint8_t *b, uint32_t n)
{
	wave_draw_col3_pal(canvas, deck, col, buf, flags, start, end, zoom, b, n, band_rgb, 0);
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
 * entry (0 = none) or NULL: Pioneer's colours. With b3 (ov_bands) the bars are the stacked bands instead using pal. */
static inline void ov_strip_pal(uint16_t *px, uint32_t pitch, const uint8_t *ov, const uint16_t *rgb, const uint8_t *b3,
				const uint16_t pal[8], int denon, int dim)
{
	uint32_t x, y, s = 0;
	uint16_t p4 = dim ? wave_dim_rgb565(pal[4]) : pal[4];
	uint16_t p2 = dim ? wave_dim_rgb565(pal[2]) : pal[2];
	uint16_t p1 = dim ? wave_dim_rgb565(pal[1]) : pal[1];
	memset(px, 0, (size_t)pitch * 2 * OV_H);
	for (x = 0; x < OV_W && ov[2 * s]; x++) {
		uint32_t bar = (uint32_t)((uint64_t)(34u * ov[2 * s]) * 0x4ec4ec4fu >> 35) & 0xff, w = ov[2 * s + 1];
		uint16_t c = rgb ? rgb[s] : 0, *p = px + pitch * (OV_H - 1) + x;
		if (denon && c) c = wave_denon_rgb565(c);
		if (!c) c = ov_blue[w < 6 ? w : 6];
		if (dim) c = wave_dim_rgb565(c);
		if (bar > OV_H) bar = OV_H;
		if (b3)
			for (y = 0; y < OV_H; y++, p -= pitch)
				*p = y < b3[3 * s] ? p4 : y < b3[3 * s + 1] ? p2 : y < b3[3 * s + 2] ? p1 : 0;
		else
			for (y = 0; y < OV_H; y++, p -= pitch) *p = y < bar ? c : 0;
		if (!(++s & 3)) s++;
	}
}

static inline void ov_strip(uint16_t *px, uint32_t pitch, const uint8_t *ov, const uint16_t *rgb, const uint8_t *b3)
{
	ov_strip_pal(px, pitch, ov, rgb, b3, band_rgb, 0, 0);
}

/* Extract UTF-8 path from PPTH tag (UTF-16BE) into dst[cap]. */
static inline void anlz_ppth_utf8(const uint8_t *d, size_t n, char *dst, size_t cap)
{
	uint32_t hl, tl, plen, i;
	const uint8_t *p = d ? anlz_tag(d, n, "PPTH", &hl, &tl) : NULL;
	size_t o = 0;
	if (!cap) return;
	dst[0] = '\0';
	if (!p || hl < 16 || tl <= hl) return;
	plen = be32(p + 12);
	if (plen > tl - hl) plen = tl - hl;
	for (i = 0; i + 1 < plen && o + 4 < cap; i += 2) {
		uint16_t u = be16(p + hl + i);
		if (u == 0) break;
		if (u < 0x80) dst[o++] = (char)u;
		else if (u < 0x800) {
			dst[o++] = (char)(0xc0 | (u >> 6));
			dst[o++] = (char)(0x80 | (u & 0x3f));
		} else {
			dst[o++] = (char)(0xe0 | (u >> 12));
			dst[o++] = (char)(0x80 | ((u >> 6) & 0x3f));
			dst[o++] = (char)(0x80 | (u & 0x3f));
		}
	}
	dst[o] = '\0';
}

/* Extract initial BPM*100 from PQTZ tag. */
static inline uint16_t anlz_pqtz_bpm100(const uint8_t *d, size_t n)
{
	uint32_t hl, tl, c;
	const uint8_t *p = d ? anlz_tag(d, n, "PQTZ", &hl, &tl) : NULL;
	if (!p || hl < 24) return 0;
	c = be32(p + 20);
	if (c == 0 || hl + 8 > tl) return 0;
	return be16(p + hl + 2);
}

/* Collect up to 16 sorted unique cue timestamps (ms) from PCO2 (hot + memory) and PCOB (memory + hot) for CUE COUNTDOWN. */
static inline uint8_t anlz_collect_cues(const uint8_t *ext, size_t len, const uint8_t *dat, size_t dlen, uint32_t out[16])
{
	uint8_t cnt = 0;
	const uint8_t *srcs[2] = { ext, dat };
	size_t slens[2] = { len, dlen };
	int s;
	for (s = 0; s < 2; s++) {
		const uint8_t *d = srcs[s];
		size_t dl = slens[s], o;
		if (!d || dl < 12 || memcmp(d, "PMAI", 4) != 0) continue;
		o = be32(d + 4);
		if (o < 12) continue;
		while (o <= dl && dl - o >= 20) {
			uint32_t lh = be32(d + o + 4), lt = be32(d + o + 8);
			if (lh < 12 || lt < lh || lt > dl - o) break;
			if (memcmp(d + o, "PCO2", 4) == 0 && lh >= 20) {
				unsigned n = be16(d + o + 16), i;
				size_t q = o + lh;
				for (i = 0; i < n && q + 0x18 <= o + lt; i++) {
					uint32_t el = be32(d + q + 8);
					if (el < 0x18 || el > o + lt - q || memcmp(d + q, "PCP2", 4) != 0) break;
					uint32_t ms = be32(d + q + 0x14);
					int dup = 0, k;
					for (k = 0; k < cnt; k++) if (out[k] == ms) { dup = 1; break; }
					if (!dup && cnt < 16) out[cnt++] = ms;
					q += el;
				}
			} else if (memcmp(d + o, "PCOB", 4) == 0 && lh >= 24) {
				unsigned n = be16(d + o + 18), i;
				size_t q = o + lh;
				for (i = 0; i < n && q + 0x28 <= o + lt; i++) {
					uint32_t el = be32(d + q + 8);
					if (el < 0x28 || el > o + lt - q || memcmp(d + q, "PCPT", 4) != 0) break;
					uint32_t ms = be32(d + q + 0x20);
					int dup = 0, k;
					for (k = 0; k < cnt; k++) if (out[k] == ms) { dup = 1; break; }
					if (!dup && cnt < 16) out[cnt++] = ms;
					q += el;
				}
			}
			o += lt;
		}
	}
	/* Simple insertion sort ascending */
	for (uint8_t i = 1; i < cnt; i++) {
		uint32_t v = out[i];
		int j = (int)i - 1;
		while (j >= 0 && out[j] > v) { out[j + 1] = out[j]; j--; }
		out[j + 1] = v;
	}
	return cnt;
}

/* A track's colours, made by the worker from its .EXT file (PWV3 kept to recognise it in a deck's buffer). Only
 * the worker changes or frees one, and only while it is on no deck and no column or overview call can still hold it. */
struct wave_track {
	uint32_t n;			/* entries, at most WAVE_MAX */
	uint32_t sig[2];		/* per deck: the buffer fingerprint it was matched with */
	uint32_t count[2];		/* per deck: the deck's entry count then (n to n + WAVE_EXTRA) */
	uint32_t key;			/* the file it came from (path and size) */
	uint32_t file;			/* its path alone (0 = unknown): a newer copy of the file replaces this one */
	uint32_t used;			/* LRU stamp */
	const uint16_t *rgb;		/* colour per entry, 0 = none */
	const uint8_t *pwv3;
	const uint8_t *ovp;		/* the overview pairs rbp makes from the .DAT (OV_N), or NULL */
	const uint16_t *ovc;		/* and a colour for each, 0 = none */
	const uint8_t *bands;		/* 3-band rows per entry (band_rows, 3 * n), or NULL */
	const uint8_t *ov3;		/* the overview's 3-band rows (ov_bands, 3 * OV_N; only with ovp), or NULL */
	struct xdj_cue cue[8];		/* hot cues A-H from PCO2 (rekordbox colours + E-H) */
	uint8_t ncue;
	uint8_t nall_cues;		/* sorted memory + hot cues for CUE COUNTDOWN */
	uint16_t bpm100;		/* BPM * 100 from PQTZ (for Web Console & Play History) */
	uint32_t all_cue_ms[16];
	char path[160];			/* track audio path from PPTH (UTF-8) */
};

/* A track from the bytes of its .EXT file: PWV3 and PWV5 with the same number of entries (one malloc). NULL if
 * either is missing or broken, or no memory. With the .DAT's PWAV (dat may be NULL) and the .EXT's PWV4 also the
 * overview, else ovp and ovc are NULL. With the .2EX (x2 may be NULL): PWV7 with PWV3's count gives bands, PWV6 (and
 * the overview) ov3; else they are NULL. Also parses PCO2 hot cues A-H, memory cues, PPTH, and PQTZ BPM. */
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
	t->ncue = anlz_pco2(ext, len, t->cue);
	t->nall_cues = anlz_collect_cues(ext, len, dat, dlen, t->all_cue_ms);
	t->bpm100 = dat ? anlz_pqtz_bpm100(dat, dlen) : 0;
	anlz_ppth_utf8(dat ? dat : ext, dat ? dlen : len, t->path, sizeof(t->path));
	if (!t->path[0]) anlz_ppth_utf8(ext, len, t->path, sizeof(t->path));
	return t;
}

struct wave_env {
	uintptr_t base;			/* 0 in rbp; an off-device test can point the addresses into a buffer */
	uint32_t ctx;			/* WAVE_CTX */
	wave_col_fn *orig;		/* Pioneer's routine (WAVE_ORIG) */
	struct wave_track *pub[2];	/* set by the worker: the track on each deck, NULL = Pioneer's colours */
	uint32_t inflight;		/* column calls that may hold a track: the worker frees one only at 0 */
	uint32_t ours, stock;		/* columns drawn (counted; this build doesn't report them) */
	ov_orig_fn *ov_orig;		/* Pioneer's overview routine (OV_ORIG) */
	ov_lock_fn *ov_lock;		/* OV_LOCK */
	ov_unlock_fn *ov_unlock;	/* OV_UNLOCK */
	uint32_t ov_ours, ov_stock;	/* overviews drawn (counted, not reported) */
	int dim;			/* WAVEFORM BRIGHT: 0 = NORMAL, 1 = DIM */
};

/* The column function in BLUE-DIM (mode -1), RGB (mode 0), 3-band (mode 1), or Denon Prime 4 style (mode 2).
 * Draws with the deck's track only if every address is the expected one and Pioneer's buffer still holds what
 * the track was matched with. In BLUE-DIM mode (or fallback when dim=1), dims Pioneer's blue waveform too. */
static inline void wave_col_any(struct wave_env *e, int mode, uint32_t deck, uint32_t col, uint32_t start, uint32_t end,
				float zoom)
{
	int dim = __atomic_load_n(&e->dim, __ATOMIC_RELAXED);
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
				if (mode < 0) {
					wave_draw_col_mode((uint16_t *)(e->base + canvas), deck, col, b,
							   (const uint8_t *)(e->base + flags), start, end, zoom,
							   NULL, 0, 0, dim);
					__atomic_add_fetch(&e->ours, 1, __ATOMIC_RELAXED);
					return;
				}
				struct wave_track *t;
				__atomic_add_fetch(&e->inflight, 1, __ATOMIC_SEQ_CST);
				t = __atomic_load_n(&e->pub[deck], __ATOMIC_SEQ_CST);
				if (t && t->count[deck] == count && t->sig[deck] == wave_sig(count, b) && (mode != 1 || t->bands)) {
					if (mode == 1)
						wave_draw_col3_pal((uint16_t *)(e->base + canvas), deck, col, b,
								   (const uint8_t *)(e->base + flags), start, end, zoom,
								   t->bands, t->n, band_rgb, dim);
					else if (mode == 2 && t->bands)
						wave_draw_col3_pal((uint16_t *)(e->base + canvas), deck, col, b,
								   (const uint8_t *)(e->base + flags), start, end, zoom,
								   t->bands, t->n, band_denon, dim);
					else
						wave_draw_col_mode((uint16_t *)(e->base + canvas), deck, col, b,
								   (const uint8_t *)(e->base + flags), start, end, zoom,
								   t->rgb, t->n, mode == 2, dim);
					__atomic_sub_fetch(&e->inflight, 1, __ATOMIC_RELEASE);
					__atomic_add_fetch(&e->ours, 1, __ATOMIC_RELAXED);
					return;
				}
				__atomic_sub_fetch(&e->inflight, 1, __ATOMIC_RELEASE);
				if (dim) {
					wave_draw_col_mode((uint16_t *)(e->base + canvas), deck, col, b,
							   (const uint8_t *)(e->base + flags), start, end, zoom,
							   NULL, 0, 0, 1);
					__atomic_add_fetch(&e->ours, 1, __ATOMIC_RELAXED);
					return;
				}
			}
		}
	}
	__atomic_add_fetch(&e->stock, 1, __ATOMIC_RELAXED);
	e->orig(deck, col, start, end, zoom);
}

static inline void wave_col_run_blue(struct wave_env *e, uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom)
{
	wave_col_any(e, -1, deck, col, start, end, zoom);
}

static inline void wave_col_run(struct wave_env *e, uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom)
{
	wave_col_any(e, 0, deck, col, start, end, zoom);
}

static inline void wave_col_run3(struct wave_env *e, uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom)
{
	wave_col_any(e, 1, deck, col, start, end, zoom);
}

static inline void wave_col_run_denon(struct wave_env *e, uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom)
{
	wave_col_any(e, 2, deck, col, start, end, zoom);
}

/* The overview routine in BLUE-DIM (mode -1), RGB (mode 0), 3-band (mode 1), or Denon Prime 4 style (mode 2).
 * Draws with a published track only if its overview is exactly what rbp holds for the deck now. */
static inline void ov_any(struct wave_env *e, int mode)
{
	int dim = __atomic_load_n(&e->dim, __ATOMIC_RELAXED);
	uint32_t d = *(const uint32_t *)(e->base + OV_VIEW);
	if (d < 2) {
		const uint8_t *buf = (const uint8_t *)(e->base + OV_BUF + OV_DECK_BYTES * d);
		if (mode < 0) {
			uint32_t s = *(const uint32_t *)(e->base + OV_VIEW + 0x10 + 4 * d), pitch = 0;
			void *px = NULL;
			if (s && e->ov_lock(s, &px, &pitch) == 0) {
				if (px) ov_strip_pal(px, pitch >> 1, buf, NULL, NULL, band_rgb, 0, dim);
				e->ov_unlock(s);
			}
			__atomic_add_fetch(&e->ov_ours, 1, __ATOMIC_RELAXED);
			return;
		}
		struct wave_track *t = NULL;
		uint32_t k;
		__atomic_add_fetch(&e->inflight, 1, __ATOMIC_SEQ_CST);
		for (k = 0; k < 2; k++) {
			t = __atomic_load_n(&e->pub[d ^ k], __ATOMIC_SEQ_CST);
			if (t && t->ovp && (mode != 1 || t->ov3) && memcmp(buf, t->ovp, 2 * OV_N) == 0) break;
		}
		if (k < 2) {
			uint32_t s = *(const uint32_t *)(e->base + OV_VIEW + 0x10 + 4 * d), pitch = 0;
			void *px = NULL;
			if (s && e->ov_lock(s, &px, &pitch) == 0) {
				if (px) {
					if (mode == 1)
						ov_strip_pal(px, pitch >> 1, t->ovp, NULL, t->ov3, band_rgb, 0, dim);
					else if (mode == 2 && t->ov3)
						ov_strip_pal(px, pitch >> 1, t->ovp, NULL, t->ov3, band_denon, 0, dim);
					else
						ov_strip_pal(px, pitch >> 1, t->ovp, t->ovc, NULL, band_rgb, mode == 2, dim);
				}
				e->ov_unlock(s);
			}
			__atomic_sub_fetch(&e->inflight, 1, __ATOMIC_RELEASE);
			__atomic_add_fetch(&e->ov_ours, 1, __ATOMIC_RELAXED);
			return;
		}
		__atomic_sub_fetch(&e->inflight, 1, __ATOMIC_RELEASE);
		if (dim) {
			uint32_t s = *(const uint32_t *)(e->base + OV_VIEW + 0x10 + 4 * d), pitch = 0;
			void *px = NULL;
			if (s && e->ov_lock(s, &px, &pitch) == 0) {
				if (px) ov_strip_pal(px, pitch >> 1, buf, NULL, NULL, band_rgb, 0, 1);
				e->ov_unlock(s);
			}
			__atomic_add_fetch(&e->ov_ours, 1, __ATOMIC_RELAXED);
			return;
		}
	}
	__atomic_add_fetch(&e->ov_stock, 1, __ATOMIC_RELAXED);
	e->ov_orig();
}

static inline void ov_run_blue(struct wave_env *e)
{
	ov_any(e, -1);
}

static inline void ov_run(struct wave_env *e)
{
	ov_any(e, 0);
}

static inline void ov_run3(struct wave_env *e)
{
	ov_any(e, 1);
}

static inline void ov_run_denon(struct wave_env *e)
{
	ov_any(e, 2);
}

/* ---- The worker's side: a few tracks cached, matched to the decks' buffers, published. ---- */
#define WAVE_SLOTS 4
struct wave_cache {
	struct wave_track *slot[WAVE_SLOTS];
	uint32_t stamp, gen;		/* LRU clock; tracks added so far */
	uint32_t seen[2], tried[2];	/* per deck: the fingerprint and gen of the last match attempt */
	int dirty;			/* a track was taken off a deck and no quiet moment has been seen since */
	uint32_t matched, dropped;	/* counted, not reported */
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
			if (c->slot[k] && c->slot[k]->file == t->file && c->slot[k] != e->pub[0] && c->slot[k] != e->pub[1]) {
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
			if (c->slot[k] != e->pub[0] && c->slot[k] != e->pub[1] && (v < 0 || c->slot[k]->used < c->slot[v]->used))
				v = k;
		if (v < 0) {
			c->dropped++;
			return 0;
		}
		free(c->slot[v]);
	}
	t->used = ++c->stamp;
	c->slot[v] = t;
	c->gen++;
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
			changed |= 1 << d;
			t = NULL;
		}
		if (t || !ok || (sig == c->seen[d] && c->gen == c->tried[d]) || !wave_settled(e, c, quiet)) continue;
		c->seen[d] = sig;
		c->tried[d] = c->gen;
		for (k = 0; k < WAVE_SLOTS; k++) {
			t = c->slot[k];
			if (t && wave_matches(t->pwv3, t->n, buf, count) && wave_sig(count, buf) == sig) {
				t->sig[d] = sig;
				t->count[d] = count;
				t->used = ++c->stamp;
				__atomic_store_n(&e->pub[d], t, __ATOMIC_SEQ_CST);
				c->matched++;
				changed |= 1 << d;
				break;
			}
		}
	}
	return changed;
}

#define LED_BYTES		20	/* the LED bits of a frame: bytes 0..19 (then the CRC, panel_tx_seal) */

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
 * (removes it), 1 ignored (returns 0). Treating 1 as the release would
 * leave a pad lit and, once the subpage was closed, swallow that pad's release: rbp's held list would never empty
 * and the deck's pad mode buttons would stop working (rbp acts on them only with no pad held). */
#define BJ_EV_PRESS	0
#define BJ_EV_OTHER	1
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
 *  - AUTO BEAT LOOP: 0.5 s bright, 0.5 s dim, starting bright (slower is hard to see at a glance).
 *  - pads: dim, the pressed pad bright while held and at least BJ_PAD_LIT_US (a quick tap shows).
 * bj_pad_led, measured on the panel: {byte, mask}; mask 0 would leave that pad to rbp. Byte 2 / byte 6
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

/* Are the pad LEDs known (bj_pad_led filled in)? */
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

/* ---------- SSH / SFTP server settings and 4-digit PIN hashing ----------
 * Runs combined Dropbear (SSH + embedded SFTP v3) on Core 0 at lowest priority when enabled in Utility.
 * Off by default. The 4-digit root PIN hash is stored in /root/rbp/xdjmod-sshpass (0600) as:
 *     $xdj256$<32-hex-salt>$<64-hex-digest>
 * computed via 10,000 rounds of salted SHA-256 (matching device/ssh/patch_dropbear.py).
 */
#define SSH_PIN_LEN		4
#define SSH_HASH_ROUNDS		10000u
#define SSH_HASH_STR_LEN	105	/* "$xdj256$" (8) + salt (32) + "$" (1) + digest (64) */

struct ssh_settings {
	int enabled;		/* 0 = OFF (default), 1 = ON */
	char pin[5];		/* 4-digit PIN + NUL, or empty if not set yet */
};

static inline void ssh_settings_default(struct ssh_settings *st)
{
	st->enabled = 0;
	st->pin[0] = '\0';
}

static inline int ssh_pin_valid(const char *p, size_t n)
{
	size_t i;
	if (n != SSH_PIN_LEN) return 0;
	for (i = 0; i < SSH_PIN_LEN; i++)
		if (p[i] < '0' || p[i] > '9') return 0;
	return 1;
}

static inline void ssh_settings_parse(struct ssh_settings *st, const char *txt, size_t n)
{
	const char *p = txt, *end = txt + n;
	ssh_settings_default(st);
	while (p < end) {
		const char *eol = memchr(p, '\n', (size_t)(end - p));
		size_t len;
		if (!eol) eol = end;
		len = (size_t)(eol - p);
		while (len > 0 && (p[len - 1] == '\r' || p[len - 1] == ' ')) len--;
		if (len > 4 && !strncmp(p, "ssh=", 4)) {
			st->enabled = (len == 6 && !strncmp(p + 4, "on", 2)) ? 1 : 0;
		} else if (len == 13 + SSH_PIN_LEN && !strncmp(p, "ssh-pass=pin:", 13) &&
			   ssh_pin_valid(p + 13, SSH_PIN_LEN)) {
			memcpy(st->pin, p + 13, SSH_PIN_LEN);
			st->pin[SSH_PIN_LEN] = '\0';
		}
		p = eol + 1;
	}
}

static inline int ssh_settings_format(const struct ssh_settings *st, char *out, size_t n)
{
	int o = 0;
	if (st->enabled)
		o += snprintf(out + o, n - (size_t)o, "ssh=on\n");
	if (ssh_pin_valid(st->pin, strlen(st->pin)) && o < (int)n)
		o += snprintf(out + o, n - (size_t)o, "ssh-pass=pin:%s\n", st->pin);
	return o;
}

static inline void ssh_ascii_to_utf16(uint16_t *dst, size_t cap, const char *s)
{
	size_t i = 0;
	if (!cap) return;
	for (; s && s[i] && i + 1 < cap; i++)
		dst[i] = (uint16_t)(unsigned char)s[i];
	dst[i] = 0;
}

/* Self-contained SHA-256 (FIPS 180-4) for salted root password hashing (zero external dependencies). */
struct xdj_sha256_ctx {
	uint32_t st[8];
	uint64_t bits;
	uint8_t buf[64];
	size_t used;
};

static inline uint32_t sha_rotr_(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

static inline void xdj_sha256_block_(struct xdj_sha256_ctx *c, const uint8_t b[64])
{
	static const uint32_t k[64] = {
		0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
		0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
		0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
		0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
		0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
		0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
		0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
		0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
	};
	uint32_t w[64], a, bb, cc, d, e, f, g, h;
	int i;
	for (i = 0; i < 16; i++) w[i] = be32(b + 4 * i);
	for (i = 16; i < 64; i++) {
		uint32_t s0 = sha_rotr_(w[i - 15], 7) ^ sha_rotr_(w[i - 15], 18) ^ (w[i - 15] >> 3);
		uint32_t s1 = sha_rotr_(w[i - 2], 17) ^ sha_rotr_(w[i - 2], 19) ^ (w[i - 2] >> 10);
		w[i] = w[i - 16] + s0 + w[i - 7] + s1;
	}
	a = c->st[0]; bb = c->st[1]; cc = c->st[2]; d = c->st[3];
	e = c->st[4]; f = c->st[5]; g = c->st[6]; h = c->st[7];
	for (i = 0; i < 64; i++) {
		uint32_t s1 = sha_rotr_(e, 6) ^ sha_rotr_(e, 11) ^ sha_rotr_(e, 25);
		uint32_t ch = (e & f) ^ ((~e) & g);
		uint32_t t1 = h + s1 + ch + k[i] + w[i];
		uint32_t s0 = sha_rotr_(a, 2) ^ sha_rotr_(a, 13) ^ sha_rotr_(a, 22);
		uint32_t maj = (a & bb) ^ (a & cc) ^ (bb & cc);
		uint32_t t2 = s0 + maj;
		h = g; g = f; f = e; e = d + t1;
		d = cc; cc = bb; bb = a; a = t1 + t2;
	}
	c->st[0] += a; c->st[1] += bb; c->st[2] += cc; c->st[3] += d;
	c->st[4] += e; c->st[5] += f; c->st[6] += g; c->st[7] += h;
}

static inline void xdj_sha256_init(struct xdj_sha256_ctx *c)
{
	c->st[0] = 0x6a09e667u; c->st[1] = 0xbb67ae85u; c->st[2] = 0x3c6ef372u; c->st[3] = 0xa54ff53au;
	c->st[4] = 0x510e527fu; c->st[5] = 0x9b05688cu; c->st[6] = 0x1f83d9abu; c->st[7] = 0x5be0cd19u;
	c->bits = 0;
	c->used = 0;
}

static inline void xdj_sha256_update(struct xdj_sha256_ctx *c, const void *data, size_t len)
{
	const uint8_t *p = (const uint8_t *)data;
	c->bits += (uint64_t)len * 8u;
	while (len > 0) {
		size_t take = 64 - c->used;
		if (take > len) take = len;
		memcpy(c->buf + c->used, p, take);
		c->used += take;
		p += take;
		len -= take;
		if (c->used == 64) {
			xdj_sha256_block_(c, c->buf);
			c->used = 0;
		}
	}
}

static inline void xdj_sha256_final(struct xdj_sha256_ctx *c, uint8_t out[32])
{
	uint64_t bits = c->bits;
	int i;
	c->buf[c->used++] = 0x80;
	if (c->used > 56) {
		memset(c->buf + c->used, 0, 64 - c->used);
		xdj_sha256_block_(c, c->buf);
		c->used = 0;
	}
	memset(c->buf + c->used, 0, 56 - c->used);
	for (i = 0; i < 8; i++) c->buf[56 + i] = (uint8_t)(bits >> (56 - 8 * i));
	xdj_sha256_block_(c, c->buf);
	for (i = 0; i < 8; i++) {
		out[4 * i] = (uint8_t)(c->st[i] >> 24);
		out[4 * i + 1] = (uint8_t)(c->st[i] >> 16);
		out[4 * i + 2] = (uint8_t)(c->st[i] >> 8);
		out[4 * i + 3] = (uint8_t)c->st[i];
	}
}

/* Format "$xdj256$<32hex-salt>$<64hex-digest>\n" (needs out cap >= 108). */
static inline int xdj_ssh_hash_format(const uint8_t salt[16], const char *pass, size_t pass_len, char *out, size_t cap)
{
	static const char hex[] = "0123456789abcdef";
	struct xdj_sha256_ctx ctx;
	uint8_t d[32];
	uint32_t r;
	int i;
	if (cap < SSH_HASH_STR_LEN + 2) return 0;
	xdj_sha256_init(&ctx);
	xdj_sha256_update(&ctx, salt, 16);
	xdj_sha256_update(&ctx, pass, pass_len);
	xdj_sha256_final(&ctx, d);
	for (r = 1; r < SSH_HASH_ROUNDS; r++) {
		xdj_sha256_init(&ctx);
		xdj_sha256_update(&ctx, d, 32);
		xdj_sha256_update(&ctx, salt, 16);
		xdj_sha256_update(&ctx, pass, pass_len);
		xdj_sha256_final(&ctx, d);
	}
	memcpy(out, "$xdj256$", 8);
	for (i = 0; i < 16; i++) {
		out[8 + 2 * i] = hex[salt[i] >> 4];
		out[8 + 2 * i + 1] = hex[salt[i] & 15];
	}
	out[40] = '$';
	for (i = 0; i < 32; i++) {
		out[41 + 2 * i] = hex[d[i] >> 4];
		out[41 + 2 * i + 1] = hex[d[i] & 15];
	}
	out[105] = '\n';
	out[106] = '\0';
	memset(d, 0, sizeof d);
	memset(&ctx, 0, sizeof ctx);
	return 106;
}

/* ---------- Extended feature settings ---------- */
#define HIST_LIMIT_MODES 5
static const uint16_t hist_limit_vals[HIST_LIMIT_MODES] = { 10, 50, 100, 200, 500 };
static const char *const hist_limit_names[HIST_LIMIT_MODES] = { "10", "50", "100", "200", "500" };
#define HIST_LIMIT_DEFAULT 2	/* 100 tracks */

enum { SAVE_PL_OFF = 0, SAVE_PL_PENDRIVE = 1, SAVE_PL_CONSOLE = 2 };

struct ext_settings {
	int flac_wav;		/* 1 = ON (default), 0 = OFF */
	int key_camelot;	/* 0 = CLASSIC (default), 1 = CAMELOT */
	int hc_colors;		/* 1 = ON (default), 0 = OFF */
	int hc_eh;		/* 0 = OFF (default), 1 = ON */
	int hc_loops;		/* 0 = OFF (default), 1 = ON (Hot Cue Loops on A-H) */
	int cue_countdown;	/* 0 = OFF (default), 1 = ON (Bars/Beats to next Cue HUD) */
	int folder_contents;	/* 1 = SHOW (default), 0 = HIDDEN */
	int exfat_usb;		/* 0 = OFF (default), 1 = ON */
	int ntfs_usb;		/* 0 = OFF (default), 1 = ON (RO), 2 = ON (RW) */
	int vdj_usb;		/* 0 = OFF (default), 1 = ON (Virtual DJ XML USB) */
	int enginedj_usb;	/* 0 = OFF (default), 1 = ON (Engine DJ m.db USB) */
	int rbplus_usb;		/* 0 = OFF (default), 1 = ON (rekordbox Device Library Plus) */
	int save_playlist;	/* 0 = OFF (default), 1 = ON PENDRIVE, 2 = ON CONSOLE WEBGUI */
	int hist_limit;		/* 0..4 -> 10, 50, 100 (default), 200, 500 */
	int web_console;	/* 0 = OFF (default), 1 = ON (LAN HTTP :8080) */
	int club_limiter;	/* 0 = OFF (default), 1 = SAFE (master subsonic + soft limiter) */
};

static inline void ext_settings_default(struct ext_settings *st)
{
	st->flac_wav = 1;
	st->key_camelot = 0;
	st->hc_colors = 1;
	st->hc_eh = 0;
	st->hc_loops = 0;
	st->cue_countdown = 0;
	st->folder_contents = 1;
	st->exfat_usb = 0;
	st->ntfs_usb = 0;
	st->vdj_usb = 0;
	st->enginedj_usb = 0;
	st->rbplus_usb = 0;
	st->save_playlist = SAVE_PL_OFF;
	st->hist_limit = HIST_LIMIT_DEFAULT;
	st->web_console = 0;
	st->club_limiter = 0;
}

static inline void ext_settings_parse(struct ext_settings *st, const char *txt, size_t n)
{
	const char *p = txt, *end = txt + n;
	ext_settings_default(st);
	while (p < end) {
		const char *eol = memchr(p, '\n', (size_t)(end - p));
		if (!eol) eol = end;
		if (eol - p > 9 && !strncmp(p, "flac-wav=", 9)) {
			if (xdj_word(p + 9, eol, "off")) st->flac_wav = 0;
			else if (xdj_word(p + 9, eol, "on")) st->flac_wav = 1;
		} else if (eol - p > 12 && !strncmp(p, "key-display=", 12)) {
			if (xdj_word(p + 12, eol, "camelot")) st->key_camelot = 1;
			else if (xdj_word(p + 12, eol, "classic")) st->key_camelot = 0;
		} else if (eol - p > 14 && !strncmp(p, "hotcue-colors=", 14)) {
			if (xdj_word(p + 14, eol, "off")) st->hc_colors = 0;
			else if (xdj_word(p + 14, eol, "on")) st->hc_colors = 1;
		} else if (eol - p > 10 && !strncmp(p, "hotcue-eh=", 10)) {
			if (xdj_word(p + 10, eol, "on")) st->hc_eh = 1;
			else if (xdj_word(p + 10, eol, "off")) st->hc_eh = 0;
		} else if (eol - p > 13 && !strncmp(p, "hotcue-loops=", 13)) {
			if (xdj_word(p + 13, eol, "on")) st->hc_loops = 1;
			else if (xdj_word(p + 13, eol, "off")) st->hc_loops = 0;
		} else if (eol - p > 14 && !strncmp(p, "cue-countdown=", 14)) {
			if (xdj_word(p + 14, eol, "on")) st->cue_countdown = 1;
			else if (xdj_word(p + 14, eol, "off")) st->cue_countdown = 0;
		} else if (eol - p > 16 && !strncmp(p, "folder-contents=", 16)) {
			if (xdj_word(p + 16, eol, "hidden")) st->folder_contents = 0;
			else if (xdj_word(p + 16, eol, "show")) st->folder_contents = 1;
		} else if (eol - p > 10 && !strncmp(p, "exfat-usb=", 10)) {
			if (xdj_word(p + 10, eol, "on")) st->exfat_usb = 1;
			else if (xdj_word(p + 10, eol, "off")) st->exfat_usb = 0;
		} else if (eol - p > 9 && !strncmp(p, "ntfs-usb=", 9)) {
			if (xdj_word(p + 9, eol, "ro")) st->ntfs_usb = 1;
			else if (xdj_word(p + 9, eol, "rw")) st->ntfs_usb = 2;
			else if (xdj_word(p + 9, eol, "off")) st->ntfs_usb = 0;
		} else if (eol - p > 8 && !strncmp(p, "vdj-usb=", 8)) {
			if (xdj_word(p + 8, eol, "on")) st->vdj_usb = 1;
			else if (xdj_word(p + 8, eol, "off")) st->vdj_usb = 0;
		} else if (eol - p > 13 && !strncmp(p, "enginedj-usb=", 13)) {
			if (xdj_word(p + 13, eol, "on")) st->enginedj_usb = 1;
			else if (xdj_word(p + 13, eol, "off")) st->enginedj_usb = 0;
		} else if (eol - p > 11 && !strncmp(p, "rbplus-usb=", 11)) {
			if (xdj_word(p + 11, eol, "on")) st->rbplus_usb = 1;
			else if (xdj_word(p + 11, eol, "off")) st->rbplus_usb = 0;
		} else if (eol - p > 14 && !strncmp(p, "save-playlist=", 14)) {
			if (xdj_word(p + 14, eol, "pendrive")) st->save_playlist = SAVE_PL_PENDRIVE;
			else if (xdj_word(p + 14, eol, "console")) st->save_playlist = SAVE_PL_CONSOLE;
			else if (xdj_word(p + 14, eol, "off")) st->save_playlist = SAVE_PL_OFF;
		} else if (eol - p > 17 && !strncmp(p, "playlist-history=", 17)) {
			int k;
			for (k = 0; k < HIST_LIMIT_MODES; k++)
				if (xdj_word(p + 17, eol, hist_limit_names[k])) st->hist_limit = k;
		} else if (eol - p > 12 && !strncmp(p, "web-console=", 12)) {
			if (xdj_word(p + 12, eol, "on")) st->web_console = 1;
			else if (xdj_word(p + 12, eol, "off")) st->web_console = 0;
		} else if (eol - p > 13 && !strncmp(p, "club-limiter=", 13)) {
			if (xdj_word(p + 13, eol, "safe")) st->club_limiter = 1;
			else if (xdj_word(p + 13, eol, "off")) st->club_limiter = 0;
		}
		p = eol + 1;
	}
}

static inline int ext_settings_format(const struct ext_settings *st, char *out, size_t n)
{
	int o = 0;
	if (!st->flac_wav && o < (int)n) o += snprintf(out + o, n - (size_t)o, "flac-wav=off\n");
	if (st->key_camelot && o < (int)n) o += snprintf(out + o, n - (size_t)o, "key-display=camelot\n");
	if (!st->hc_colors && o < (int)n) o += snprintf(out + o, n - (size_t)o, "hotcue-colors=off\n");
	if (st->hc_eh && o < (int)n) o += snprintf(out + o, n - (size_t)o, "hotcue-eh=on\n");
	if (st->hc_loops && o < (int)n) o += snprintf(out + o, n - (size_t)o, "hotcue-loops=on\n");
	if (st->cue_countdown && o < (int)n) o += snprintf(out + o, n - (size_t)o, "cue-countdown=on\n");
	if (!st->folder_contents && o < (int)n) o += snprintf(out + o, n - (size_t)o, "folder-contents=hidden\n");
	if (st->exfat_usb && o < (int)n) o += snprintf(out + o, n - (size_t)o, "exfat-usb=on\n");
	if (st->ntfs_usb == 1 && o < (int)n) o += snprintf(out + o, n - (size_t)o, "ntfs-usb=ro\n");
	else if (st->ntfs_usb == 2 && o < (int)n) o += snprintf(out + o, n - (size_t)o, "ntfs-usb=rw\n");
	if (st->vdj_usb && o < (int)n) o += snprintf(out + o, n - (size_t)o, "vdj-usb=on\n");
	if (st->enginedj_usb && o < (int)n) o += snprintf(out + o, n - (size_t)o, "enginedj-usb=on\n");
	if (st->rbplus_usb && o < (int)n) o += snprintf(out + o, n - (size_t)o, "rbplus-usb=on\n");
	if (st->save_playlist == SAVE_PL_PENDRIVE && o < (int)n) o += snprintf(out + o, n - (size_t)o, "save-playlist=pendrive\n");
	else if (st->save_playlist == SAVE_PL_CONSOLE && o < (int)n) o += snprintf(out + o, n - (size_t)o, "save-playlist=console\n");
	if (st->hist_limit >= 0 && st->hist_limit < HIST_LIMIT_MODES && st->hist_limit != HIST_LIMIT_DEFAULT && o < (int)n)
		o += snprintf(out + o, n - (size_t)o, "playlist-history=%s\n", hist_limit_names[st->hist_limit]);
	if (st->web_console && o < (int)n) o += snprintf(out + o, n - (size_t)o, "web-console=on\n");
	if (st->club_limiter && o < (int)n) o += snprintf(out + o, n - (size_t)o, "club-limiter=safe\n");
	return o;
}

#endif


