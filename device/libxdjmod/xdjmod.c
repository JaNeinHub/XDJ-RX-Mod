/*
 * libxdjmod: the XDJRX-MOD 2.0 library. apl_start loads it into the XDJ-RX 2.21 main program
 * (/root/pioneer/rbp) with LD_PRELOAD.
 *
 * It adds the mod's UTILITY entries and what they switch: cue modes, master level display, master/booth mono,
 * display refresh (with the smooth scroll at 30 fps), colour waveforms, waveform scale, overview loop, slip waveform,
 * beat jump, jog light, track loading (background hot cue loading and fast load), the browser track preview and its
 * level, the mod version; and the safe start. It wraps a few libc and ALSA calls and always passes them on to the real function. Before it
 * changes code or data in rbp's memory it compares them with the bytes it expects for 2.21, and leaves them alone if
 * they differ.
 *
 * Real-time rules: the audio thread only does arithmetic, clock reads and lock-free stores. It never allocates,
 * locks, logs or touches files. One low-priority thread on core 0 formats and writes the log.
 *
 * The library is inactive (pure pass-through) in any process other than /root/pioneer/rbp, and it removes
 * LD_PRELOAD from rbp's environment so the programs rbp starts do not load it.
 *
 * Environment (set by apl_start):
 *   XDJMOD_OUT       scan:<name> = write the log into the first /media/usb<N>/<partition>/<name> folder that appears
 *   XDJMOD_SWITCH    the settings file
 *   XDJMOD_STARTING  the safe-start marker; removed after a healthy first minute
 *   XDJMOD_PASSIVE   if set: interpose but do nothing (start-up probe)
 * Start-up milestones go to /dev/shm/xdjmod-boot.txt (synchronous, at most 200 lines).
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "xdjmod_core.h"

#define EXPORT __attribute__((visibility("default")))
#define SYNC_GIG 4			/* index into sync_lead_us: SCREEN SYNC 4.5 ms earlier (fixed, no Utility entry) */
#define XDJMOD_VERSION "2.0-release"	/* Utility MOD VERSION shows it as 2.0 RELEASE */
#define RBP_PATH "/root/pioneer/rbp"

/* ---------- real functions ---------- */

static int (*real_open)(const char *, int, ...);
static int (*real_open64)(const char *, int, ...);
static int (*real_close)(int);
static ssize_t (*real_read)(int, void *, size_t);
static ssize_t (*real_write)(int, const void *, size_t);
static int (*real_ioctl)(int, unsigned long, ...);
static FILE *(*real_fopen)(const char *, const char *);
static FILE *(*real_fopen64)(const char *, const char *);

static int (*real_pcm_open)(void **, const char *, int, int);
static int (*real_pcm_close)(void *);
static int (*real_pcm_hw_params)(void *, void *);
static int (*real_pcm_prepare)(void *);
static long (*real_pcm_writei)(void *, const void *, unsigned long);
static long (*real_pcm_readi)(void *, void *, unsigned long);
static int (*get_format)(const void *, int *);
static int (*get_channels)(const void *, unsigned *);
static int (*get_rate)(const void *, unsigned *, int *);
static int (*get_period_size)(const void *, unsigned long *, int *);
static int (*get_buffer_size)(const void *, unsigned long *);

/* Exactly the versions rbp imports (objdump -T rbp). */
static void *find(const char *name, const char *version)
{
	void *p = dlvsym(RTLD_NEXT, name, version);
	return p ? p : dlsym(RTLD_NEXT, name);
}

#define RESOLVE(var, name, version) \
	do { if (!(var)) *(void **)&(var) = find(name, version); } while (0)

static void resolve_libc(void)
{
	RESOLVE(real_open, "open", "GLIBC_2.4");
	RESOLVE(real_open64, "open64", "GLIBC_2.4");
	RESOLVE(real_close, "close", "GLIBC_2.4");
	RESOLVE(real_read, "read", "GLIBC_2.4");
	RESOLVE(real_write, "write", "GLIBC_2.4");
	RESOLVE(real_ioctl, "ioctl", "GLIBC_2.4");
	RESOLVE(real_fopen, "fopen", "GLIBC_2.4");
	RESOLVE(real_fopen64, "fopen64", "GLIBC_2.4");
}

static void resolve_alsa(void)
{
	RESOLVE(real_pcm_open, "snd_pcm_open", "ALSA_0.9");
	RESOLVE(real_pcm_close, "snd_pcm_close", "ALSA_0.9");
	RESOLVE(real_pcm_hw_params, "snd_pcm_hw_params", "ALSA_0.9");
	RESOLVE(real_pcm_prepare, "snd_pcm_prepare", "ALSA_0.9");
	RESOLVE(real_pcm_writei, "snd_pcm_writei", "ALSA_0.9");
	RESOLVE(real_pcm_readi, "snd_pcm_readi", "ALSA_0.9");
	/* the current ABI of the getters is the default version ALSA_0.9.0rc4 */
	RESOLVE(get_format, "snd_pcm_hw_params_get_format", "ALSA_0.9.0rc4");
	RESOLVE(get_channels, "snd_pcm_hw_params_get_channels", "ALSA_0.9.0rc4");
	RESOLVE(get_rate, "snd_pcm_hw_params_get_rate", "ALSA_0.9.0rc4");
	RESOLVE(get_period_size, "snd_pcm_hw_params_get_period_size", "ALSA_0.9.0rc4");
	RESOLVE(get_buffer_size, "snd_pcm_hw_params_get_buffer_size", "ALSA_0.9.0rc4");
}

/* ---------- state ---------- */

static int active;			/* set once in the constructor, inside rbp only */
static char out_dir[256];
static struct ev_ring ring;
static uint64_t t0_us;

enum { FD_NONE = 0, FD_SPI, FD_I2C, FD_HID, FD_FB };
#define MAX_FD 4096
static volatile uint8_t fd_class[MAX_FD];
static const char *const class_name[] = { "-", "panel", "i2c", "hid", "fb" };

#define MAX_PCM 8
struct pcm_slot {
	void *handle;			/* snd_pcm_t *, NULL = free */
	char name[24];
	int stream;
	struct pcm_hw hw;		/* written by hw_params, read by I/O and log */
	/* audio thread only */
	struct pcm_acc acc;
	uint64_t win_start, last_entry;
	int role;			/* pcm_role(): 1 master, 2 booth, 0 other (set at open) */
	float mono_g;			/* current mono amount, 0..1 */
	/* published once per second */
	uint32_t seq;
	struct pcm_acc snap;
	uint64_t snap_t;
};
static struct pcm_slot pcm[MAX_PCM];
static volatile uint32_t master_periods;		/* master writes, for the safe-start health check */
#define MONO_MAX_FRAMES 1024		/* rbp writes 64-frame periods */
static int32_t mono_buf[MAX_PCM][2 * MONO_MAX_FRAMES];


/* ---------- helpers ---------- */

static inline uint64_t now_us(void)
{
	struct timespec ts;
	syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

static inline int32_t gettid_(void) { return (int32_t)syscall(SYS_gettid); }


static struct ev *ev_new(uint16_t type, uint64_t t)
{
	struct ev *e = ev_claim(&ring);
	if (e) {
		e->type = type;
		e->t_us = t;
		e->tid = gettid_();
	}
	return e;
}

static void ev_data(struct ev *e, const void *d, size_t n)
{
	if (n > EV_DATA) n = EV_DATA;
	if (d && n) memcpy(e->d, d, n);
	e->len = (uint16_t)n;
}

static void note(const char *fmt, ...)
{
	struct ev *e = ev_new(EV_NOTE, now_us());
	va_list ap;
	if (!e) return;
	va_start(ap, fmt);
	vsnprintf((char *)e->d, EV_DATA, fmt, ap);
	va_end(ap);
	e->len = (uint16_t)strlen((char *)e->d);
	ev_commit(e);
}

/* Start-up milestones, written synchronously to RAM so they survive a hang of everything else.
 * Never called from the audio path. */
#define BOOT_FILE "/dev/shm/xdjmod-boot.txt"
static int boot_notes;

static void boot_note(const char *fmt, ...)
{
	char line[200];
	va_list ap;
	int fd, n;
	struct timespec ts;
	if (boot_notes >= 200 || !real_open || !real_write || !real_close) return;
	boot_notes++;
	syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &ts);
	n = snprintf(line, sizeof line, "%ld.%03ld [%d] ", (long)ts.tv_sec, ts.tv_nsec / 1000000, gettid_());
	va_start(ap, fmt);
	n += vsnprintf(line + n, sizeof line - (size_t)n - 1, fmt, ap);
	va_end(ap);
	if (n > (int)sizeof line - 2) n = (int)sizeof line - 2;
	line[n++] = '\n';
	fd = real_open(BOOT_FILE, O_WRONLY | O_APPEND | O_CREAT, 0644);
	if (fd >= 0) {
		real_write(fd, line, (size_t)n);
		real_close(fd);
	}
}

static int classify(const char *path)
{
	if (!path) return FD_NONE;
	if (!strncmp(path, "/dev/subucom_spi", 16)) return FD_SPI;
	if (!strncmp(path, "/dev/i2c-", 9)) return FD_I2C;
	if (!strncmp(path, "/dev/hidg", 9)) return FD_HID;
	if (!strncmp(path, "/dev/fb", 7)) return FD_FB;
	return FD_NONE;
}

static void opened(int fd, const char *path)
{
	int cls;
	if (!active || fd < 0 || fd >= MAX_FD) return;
	cls = classify(path);
	fd_class[fd] = (uint8_t)cls;
	if (cls != FD_NONE) {
		struct ev *e;
		boot_note("open fd=%d %s", fd, path);
		e = ev_new(EV_OPEN, now_us());
		if (e) {
			e->a = (uint32_t)fd;
			e->b = (uint32_t)cls;
			ev_data(e, path, strlen(path) + 1);
			ev_commit(e);
		}
	}
}

static inline int fd_cls(int fd)
{
	return (active && fd >= 0 && fd < MAX_FD) ? fd_class[fd] : FD_NONE;
}

/* subucom_spi.h */
struct subucom_xfer { uint8_t multi_id, reserved, part_id, part_num; uint32_t bytes; uint64_t tx_buf; };
#define IOC_TYPE(c) (((c) >> 8) & 0xff)
#define IOC_NR(c) ((c) & 0xff)
#define IOC_DIR(c) (((c) >> 30) & 3)	/* 1 = write (to the driver) */

/* ---------- headphone cue mode and settings (XDJMOD_SWITCH=<settings file>) ----------
 * Utility CUE MODE: NORMAL, SPLIT (Pioneer's split cue, always on) or SPLIT STEREO (like a PX5: split only while a
 * channel is cued; with no CUE lit the master plays in stereo). The mode is kept in the settings file with the
 * other Utility settings and applied at start. Pure logic and checks: xdjmod_core.h.
 *
 * Threads: the low-priority xdjmod_ui thread finds the mixer, writes the mode word and saves the settings. The
 * audio thread is never touched: the mode word is written through /proc/self/mem, which fails cleanly instead of
 * faulting.
 * The stereo path's fixed gain stays Pioneer's exact value in every mode. */
static char mode_path[128];
static int sw_on;				/* switch configured and library active */
static volatile int hp_mode = HP_NORMAL;	/* wanted cue mode (HP_NORMAL/HP_SPLIT/HP_SPLIT_STEREO) */
static volatile int split_pref = HP_SPLIT_STEREO;	/* the last split mode used (settings key split=) */
static volatile uint32_t meter_pre = 0;		/* read by the meter sequence in rbp: 1 = before MASTER LEVEL */
static int meter_ok, menu_ok;			/* code patches installed (constructor) */
static volatile int master_mono, booth_mono;	/* MASTER MONO / BOOTH MONO, read by the audio thread */
static volatile int fps_sel;			/* DISPLAY REFRESH setting, index into gui_period_ms */
static volatile uint32_t gui_period = 50;	/* read by the frame-rate sequence in rbp: ms per frame */
static int gui_ok;				/* frame-rate sequence installed */
static volatile int scroll_sel;			/* the smooth scroll, on with 30 FPS: 0 Pioneer's position, 1 SMOOTH (gui_task) */
static volatile int sync_sel;			/* SCREEN SYNC: index into sync_lead_us, always SYNC_GIG */
static int pos_ok;				/* position hooks installed */
static volatile int mode_dirty;			/* to be saved by the UI thread */
static volatile uintptr_t hp_obj;		/* the HeadPhone object, 0 = not (yet) found */
static int mem_fd = -1, mem_writable;
static pthread_mutex_t led_lock;		/* rbp's LED frames vs the UI thread's */
static uint8_t led_rbp[128];			/* rbp's latest LED frame (multi 0, part 0) */
static struct subucom_xfer led_x;		/* its transfer header */
static int led_fd = -1, led_have;
static unsigned long led_req;
static int led_active;				/* the override is on the panel */
static uint8_t led_last;			/* byte 10 currently sent while active */
static volatile uint8_t cue_leds = 0;		/* byte 10 of rbp's own LED frame: which CUE buttons are lit */
__attribute__((unused))
static int gain_off;				/* the stereo gain literal didn't look right: leave it alone */
static volatile int out_found;			/* out_dir is complete (set by the log thread) */
static volatile int wave_mode;			/* WAVEFORM COLOR: WAVE_BLUE / WAVE_RGB / WAVE_3BAND */
#define WAVE_NAME(m) ((unsigned)(m) < 3 ? xdj_wave_name[m] : "?")


static int mem_read(uintptr_t a, void *buf, size_t n)
{
	return mem_fd >= 0 && pread64(mem_fd, buf, n, (off64_t)a) == (ssize_t)n;
}

/* Write the mode word if the object still looks like the mixer. Returns 1 if it holds the wanted value. */
static int hp_apply(void)
{
	uint8_t o[HP_OBJ_LEN];
	uint32_t want = hp_mode_word(hp_mode, cue_leds);
	uintptr_t a = hp_obj;
	if (!a) return 0;
	if (!mem_read(a, o, sizeof o) || !hp_object_plausible(o)) {
		hp_obj = 0;	/* gone or changed: stop switching, look again */
		note("switch: mixer object at %p no longer valid", (void *)a);
		return 0;
	}
	if (le32(o + HP_MODE_OFF) == want) return 1;
	if (!mem_writable || pwrite64(mem_fd, &want, 4, (off64_t)(a + HP_MODE_OFF)) != 4) {
		/* /proc/self/mem not writable here: store directly. The object was read and checked just
		 * now, and the mixer lives as long as rbp. */
		if (mem_writable) note("switch: /proc/self/mem write failed (errno %d), storing directly", errno);
		mem_writable = 0;
		__atomic_store_n((volatile uint32_t *)(a + HP_MODE_OFF), want, __ATOMIC_RELEASE);
	}
	note("switch: headphones now %s", want ? "stereo blend" : "split");
	return 1;
}

/* Write one aligned word of rbp's code page (the stereo gain literal). /proc/self/mem copies the page on
 * write like a debugger's breakpoint; if that isn't allowed, make the page writable and store directly. */
static int gain_write(uintptr_t a, uint32_t v)
{
	uint32_t back;
	if (mem_writable && pwrite64(mem_fd, &v, 4, (off64_t)a) == 4 && mem_read(a, &back, 4) && back == v)
		return 1;
	if (mprotect((void *)(a & ~(uintptr_t)4095), 4096, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
		note("switch: stereo gain not writable (errno %d)", errno);
		return 0;
	}
	__atomic_store_n((volatile uint32_t *)a, v, __ATOMIC_RELEASE);
	return 1;
}

/* The split path's two add instructions for the wanted mode (xdjmod_core.h: HP_CH_*): checked before every write,
 * written like the gain literal (/proc/self/mem, the kernel keeps the instruction cache right), else left alone. */
static int ch_off;
static void ch_apply(void)
{
	static const uint32_t site[2] = { HP_CH_SITE_L, HP_CH_SITE_R };
	uint32_t cur;
	int i, mode = hp_obj ? hp_mode : HP_NORMAL;
	if (ch_off) return;
	for (i = 0; i < 2; i++) {
		uint32_t want = hp_ch_word(mode, i);
		if (!mem_read(site[i], &cur, 4) || !hp_ch_plausible(cur, i)) {
			ch_off = 1;
			note("switch: split path word at %x looks wrong (%08x), per-channel split off", site[i], cur);
			return;
		}
		if (cur == want) continue;
		if (!gain_write(site[i], want)) {
			ch_off = 1;
			return;
		}
		__builtin___clear_cache((char *)(uintptr_t)site[i], (char *)(uintptr_t)(site[i] + 4));
		note("switch: split path %s %s", i ? "right ear" : "left ear",
		     want == HP_CH_ORIG ? "Pioneer's mono" : i ? "master right channel" : "cue left channel");
	}
}

/* Set the stereo path's gain: lowered by hp_trim while split is selected and the mixer is ours, else
 * Pioneer's exact value. Both floats of the pair are checked before anything is written. */
static void gain_apply(void)
{
	uint32_t cur[2], want = hp_stereo_gain_bits(hp_obj ? hp_mode : HP_NORMAL, 0);	/* no trim: per channel */
	uintptr_t a = HP_STEREO_GAIN_ADDR;
	int i, changed = 0;
	if (gain_off) return;
	if (!mem_read(a, cur, sizeof cur) || !hp_stereo_gain_plausible(cur[0]) || !hp_stereo_gain_plausible(cur[1])) {
		gain_off = 1;
		note("switch: stereo gain at %p looks wrong (%08x %08x), not touched", (void *)a, cur[0], cur[1]);
		return;
	}
	for (i = 0; i < 2; i++) {
		if (cur[i] == want) continue;
		if (!gain_write(a + 4 * (uintptr_t)i, want)) {
			gain_off = 1;
			return;
		}
		changed = 1;
	}
	if (changed)
		note("switch: stereo gain %s", want == HP_STEREO_GAIN_BITS ? "original" : "lowered for split");
}


/* Search rbp's anonymous writable memory for the HeadPhone object. heap_only: just [heap] (40 MB),
 * else every anonymous writable mapping (about 830 MB virtual; untouched pages read as the
 * zero page). Returns the number of plausible objects; sets *hit to the last one. */
static int hp_scan(int heap_only, uintptr_t *hit)
{
	static uint8_t chunk[65536];
	static char maps[65536];
	int fd, found = 0;
	ssize_t n, total = 0;
	char *line, *save;
	fd = real_open("/proc/self/maps", O_RDONLY);
	if (fd < 0) return 0;
	while (total < (ssize_t)sizeof maps - 1 && (n = real_read(fd, maps + total, sizeof maps - 1 - (size_t)total)) > 0)
		total += n;
	real_close(fd);
	maps[total] = 0;
	for (line = strtok_r(maps, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
		unsigned long lo, hi, inode = 1;
		char perms[8], path[64] = "";
		uintptr_t a;
		unsigned mb = 0;
		if (sscanf(line, "%lx-%lx %7s %*s %*s %lu %63s", &lo, &hi, perms, &inode, path) < 4) continue;
		/* this kernel maps writable memory rwxp (no NX), elsewhere rw-p */
		if (perms[0] != 'r' || perms[1] != 'w' || perms[3] != 'p' || inode != 0) continue;
		if (!strncmp(path, "[stack", 6) || (heap_only && strcmp(path, "[heap]") != 0)) continue;
		for (a = lo; a < hi; a += sizeof chunk) {
			size_t len = hi - a < sizeof chunk ? hi - a : sizeof chunk, i;
			if (!mem_read(a, chunk, len)) continue;
			for (i = 0; i + 4 <= len; i += 4) {
				uint8_t o[HP_OBJ_LEN];
				if (le32(chunk + i) != HP_VTABLE) continue;
				if (!mem_read(a + i, o, sizeof o) || !hp_object_plausible(o)) continue;
				found++;
				*hit = a + i;
			}
			if (++mb % 64 == 0) {	/* every 4 MB: leave core 0 to rbp for a moment */
				struct timespec ts = { 0, 500 * 1000 };
				nanosleep(&ts, NULL);
			}
		}
	}
	return found;
}

static void hp_find(int full)
{
	uintptr_t hit = 0;
	int found = hp_scan(!full, &hit);
	if (found == 1) {
		hp_obj = hit;
		note("switch: mixer found at %p (%s), mode %s", (void *)hit, full ? "full scan" : "heap",
		     xdj_cue_name(hp_mode));
		boot_note("switch: mixer found at %p", (void *)hit);
		hp_apply();
	} else if (found > 1) {
		note("switch: %d candidates for the mixer, switching stays off", found);
	}
}

static struct bj_settings bj_set = { BJ_A_DEFAULT, BJ_B_DEFAULT };	/* Utility BEAT JUMP A / B (rbp's UI thread) */
static volatile int jog_mode = JOG_TOUCH;	/* Utility JOG LIGHT */
#define MODE_TXT 512	/* + overview-loop=, slip-waveform= */
static volatile int cb_on;	/* defined with the hot cue loading below; mode_load sets it from the settings */

static volatile int ts_mode;		/* Utility WAVEFORM SCALE: 0 TRACK (stock), 1 TEMPO; gui_task reads it each frame */
/* Exact waveform scroll at 30 FPS with WAVEFORM SCALE TEMPO (xdjmod_core.h: wx_factor, wx_hyst4). wx_pq8: SCREEN
 * SYNC's refresh model while valid (gui_task, sync_gui_wait). */
static volatile uint32_t wx_pq8;
static struct wx_hy4 wx_hy[2][2];	/* per deck, [0] the picture's first draw, [1] a second one (SLIP's split) */
#define WX_EDGE 0.25		/* the hysteresis edge, a quarter of a column */
/* EXACT BEAT TICKS (xdjmod_core.h: tk_*), with the exact scroll only. gui_task: pos_hook sets each deck's ticks for
 * its column loop (tk_prepare), tk_hook hands rbp's routine their entries. */
#define TK_TH 0.020		/* q's threshold, in columns */
static int tk_ok;
static struct tk_q tk_qs[2][2];		/* per deck, [0] the picture's first draw, [1] a second one */
static struct tk_beat2 tk_b[2][2][TK_MAX];	/* the grid's beats around the view, with rbp's entries: [deck][tk_bs[deck]] */
static uint32_t tk_bs[2];

static uint32_t tk_nb[2], tk_n[2], tk_cur[2], tk_last[2], tk_ent[2][TK_MAX];
static int16_t tk_px[2][TK_MAX];
static int tk_act[2];			/* this deck's column loop runs with the exact ticks */
static void tk_prepare(uint32_t deck, int second, uint32_t count, float zoom, double colf);
static volatile uint32_t ovl_sel = 0;	/* Utility OVERVIEW LOOP: 0 OFF, 1 SHOW */
/* Utility SLIP WAVEFORM (xdjmod_core.h: SL_*): 0 ORIGINAL, 1 SPLIT. sl_obj: each deck's ui::tPlayerStatEx, found by
 * sl_thread (sl_find), read by Ui_CycleTask (pos_copy) and gui_task (sl_after). */
static volatile uint32_t sl_sel = 0;
static volatile uint32_t sl_obj[2];
static int sl_ok;			/* the hook is in */
/* DRAW PRIORITY: the deck decoders (PcmReader, RR 58, core 0) refill in bursts and held gui_task (RT 24)
 * off the CPU for 10-20 ms in a quarter of the frames under load: those pictures stayed 3 refreshes (the hitches).
 * So gui_task runs at RR GP_GUI, above them, and xdjmod_sync at FIFO GP_SYNC, above gui_task (below it, it misses
 * refreshes while a frame is drawn and the model drifts: a tear between the waveforms). gui_task only goes up once
 * xdjmod_sync is up, and only while SCREEN SYNC runs. */
#define GP_GUI 59
#define GP_SYNC 60
static volatile int gp_sync_now, gp_gui_now;	/* the priorities in force (0: not real-time / not known) */
/* Ui_CycleTask (RR 39) writes the position snapshot every 16 ms that SMOOTH's tracker follows; below gui_task at 59
 * it got through only once per frame (~35 ms) with more scatter, and the waveform skipped a little.
 * It needs ~1.6 % of a core: so it runs at RR GP_UI, above gui_task. Done by xdjmod_sync. */
#define GP_UI 60
static volatile int gp_ui_now;			/* Ui_CycleTask's priority in force (0: not found yet) */
static int gp_ui_tid, gp_ui_pol = -1;		/* xdjmod_sync only */
static struct sched_param gp_ui_base;

static int gp_ui_find(void)
{
	DIR *d = opendir("/proc/self/task");
	struct dirent *e;
	char path[48], name[20];
	int tid = 0;
	if (!d) return 0;
	while (!tid && (e = readdir(d))) {
		int fd;
		ssize_t n;
		if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
		snprintf(path, sizeof path, "/proc/self/task/%s/comm", e->d_name);
		if ((fd = real_open(path, O_RDONLY)) < 0) continue;
		n = real_read(fd, name, sizeof name - 1);
		real_close(fd);
		if (n > 0 && !strncmp(name, "Ui_CycleTask", 12)) tid = atoi(e->d_name);
	}
	closedir(d);
	return tid;
}

/* on: Ui_CycleTask to RR GP_UI; off: back to what rbp gave it. Looked up once (it exists from rbp's start). */
static void gp_ui_set(int on)
{
	int want;
	if (gp_ui_pol == -2) return;
	if (!gp_ui_tid) {
		if (!(gp_ui_tid = gp_ui_find())) {
			gp_ui_pol = -2;	/* not there: don't look again on every refresh */
			return;
		}
		gp_ui_pol = sched_getscheduler(gp_ui_tid);
		if (gp_ui_pol < 0 || sched_getparam(gp_ui_tid, &gp_ui_base) != 0) {
			gp_ui_pol = -2;
			return;
		}
		__atomic_store_n(&gp_ui_now, gp_ui_base.sched_priority, __ATOMIC_RELAXED);
	}
	want = on ? GP_UI : gp_ui_base.sched_priority;
	if (want != __atomic_load_n(&gp_ui_now, __ATOMIC_RELAXED)) {
		struct sched_param q = { want };
		if (sched_setscheduler(gp_ui_tid, on ? SCHED_RR : gp_ui_pol, on ? &q : &gp_ui_base) == 0)
			__atomic_store_n(&gp_ui_now, want, __ATOMIC_RELAXED);
		else
			gp_ui_pol = -2;	/* gone or refused: leave it alone from now on */
	}
}
static volatile int ts_tick;		/* TS_TICK_*: gui_task writes (pos_hook), rbp's beat tick code reads (TS_CAVE) */
static int ts_ok;			/* the tick sequence is in */

static volatile int pv_sel = PV_LEVEL_0DB;
static void mode_load(void)
{
	char b[MODE_TXT];
	struct xdj_settings st;
	int fd = real_open(mode_path, O_RDONLY);
	ssize_t n = 0;
	if (fd >= 0) {
		n = real_read(fd, b, sizeof b);
		real_close(fd);
	}
	xdj_settings_parse(&st, b, n > 0 ? (size_t)n : 0);	/* no file yet: Pioneer's behaviour (NORMAL, meter post) */
	hp_mode = st.mode;
	split_pref = st.split;
	meter_pre = (uint32_t)st.meter_pre;
	master_mono = st.master_mono;
	booth_mono = st.booth_mono;
	fps_sel = st.fps;
	gui_period = gui_period_ms[fps_sel];
	wave_mode = st.wave;
	sync_sel = SYNC_GIG;	/* SCREEN SYNC is fixed (no Utility entry) */
	bj_settings_parse(&bj_set, b, n > 0 ? (size_t)n : 0);
	jog_mode = oa_settings_parse(b, n > 0 ? (size_t)n : 0);
	__atomic_store_n(&cb_on, hc_settings_parse(b, n > 0 ? (size_t)n : 0, 0), __ATOMIC_RELAXED);
	__atomic_store_n(&ts_mode, ts_settings_parse(b, n > 0 ? (size_t)n : 0), __ATOMIC_RELAXED);
	__atomic_store_n(&pv_sel, pv_settings_parse(b, n > 0 ? (size_t)n : 0, PV_LEVEL_0DB), __ATOMIC_RELAXED);
	scroll_sel = fps_sel != 0;	/* 30 FPS includes the smooth scroll; an old scroll= key has no effect */
	__atomic_store_n(&ovl_sel, (uint32_t)ovl_settings_parse(b, n > 0 ? (size_t)n : 0, 0), __ATOMIC_RELAXED);
	__atomic_store_n(&sl_sel, (uint32_t)slw_settings_parse(b, n > 0 ? (size_t)n : 0, 0), __ATOMIC_RELAXED);
}

/* 1 = saved: the new text is written in full to a temporary file, synced and closed, and then renamed over the old
 * file, so a full partition or a power cut leaves the old settings whole. 0 = not saved (the old file stays). */
static int mode_save(void)
{
	char tmp[140], txt[MODE_TXT];
	struct xdj_settings st = { hp_mode, split_pref, meter_pre != 0, master_mono, booth_mono, fps_sel, 0,
				   wave_mode, scroll_sel, sync_sel };
	int fd, ok, n = xdj_settings_format(&st, txt, sizeof txt);
	if (n > 0 && n < (int)sizeof txt) n += bj_settings_format(&bj_set, txt + n, sizeof txt - (size_t)n);
	if (n > 0 && n < (int)sizeof txt) n += oa_settings_format(jog_mode, txt + n, sizeof txt - (size_t)n);
	if (n > 0 && n < (int)sizeof txt) n += hc_settings_format(cb_on, txt + n, sizeof txt - (size_t)n);
	if (n > 0 && n < (int)sizeof txt) n += ts_settings_format(ts_mode, txt + n, sizeof txt - (size_t)n);
	if (n > 0 && n < (int)sizeof txt) n += pv_settings_format(pv_sel, txt + n, sizeof txt - (size_t)n);
	if (n > 0 && n < (int)sizeof txt) n += ovl_settings_format((int)ovl_sel, txt + n, sizeof txt - (size_t)n);
	if (n > 0 && n < (int)sizeof txt) n += slw_settings_format((int)sl_sel, txt + n, sizeof txt - (size_t)n);
	if (n >= (int)sizeof txt) n = (int)sizeof txt - 1;
	snprintf(tmp, sizeof tmp, "%s.tmp", mode_path);
	fd = real_open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) return 0;
	ok = n > 0 && xdj_write_all(fd, txt, (size_t)n, real_write);
	ok = fsync(fd) == 0 && ok;
	ok = real_close(fd) == 0 && ok;
	if (ok && rename(tmp, mode_path) == 0) return 1;
	unlink(tmp);
	return 0;
}

/* ---- Code patches, installed once in the constructor (xdjmod_core.h: MTR_*, UT_*) ----
 * At that point rbp's main() hasn't run and no other thread exists, so nothing executes or reads the patched
 * words while they change. Every site is compared with the expected 2.21 bytes first; on any mismatch that
 * feature is left out entirely. */
static uint32_t rd32(uint32_t a) { return *(volatile const uint32_t *)(uintptr_t)a; }

static int code_write(uint32_t a, const uint32_t *w, unsigned n)
{
	uintptr_t lo = a & ~(uintptr_t)4095, hi = (a + 4 * n + 4095) & ~(uintptr_t)4095;
	if (mprotect((void *)lo, hi - lo, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) return 0;
	memcpy((void *)(uintptr_t)a, w, 4 * n);
	__builtin___clear_cache((char *)(uintptr_t)a, (char *)(uintptr_t)(a + 4 * n));
	mprotect((void *)lo, hi - lo, PROT_READ | PROT_EXEC);
	return 1;
}

static void meter_install(void)
{
	uint32_t cave[MTR_CAVE_WORDS], b;
	unsigned i;
	if (rd32(MTR_SITE) != MTR_SITE_ORIG) {
		boot_note("meter: unexpected code at 0x664a8 (%08x), not installed", rd32(MTR_SITE));
		return;
	}
	for (i = 0; i < MTR_CAVE_WORDS; i++)
		if (rd32(MTR_CAVE + 4 * i) != mtr_cave_orig[i]) {
			boot_note("meter: unexpected code at %x, not installed", MTR_CAVE + 4 * i);
			return;
		}
	mtr_cave_build(cave, (uint32_t)(uintptr_t)&meter_pre);
	b = arm_b(MTR_SITE, MTR_CAVE);
	if (!code_write(MTR_CAVE, cave, MTR_CAVE_WORDS) || !code_write(MTR_SITE, &b, 1)) {
		boot_note("meter: code not writable (errno %d)", errno);
		return;
	}
	meter_ok = 1;
	boot_note("meter: switchable, %s master level", meter_pre ? "pre" : "post");
}

/* ---- rbp's track reader (xdjmod_core.h: cd_*) ----
 * The background hot cue loading and the preview open their own common::AbstractReader (a second decoder: rbp's open
 * never shares one) through rbp's own functions. cd_check compares those functions' words with 2.21 first; without a
 * match neither feature is installed. */
typedef int (*cd_open_t)(void *ar, const void *info);
typedef void (*cd_close_t)(void *ar);
typedef void *(*cd_get_t)(void *ar);
typedef uint32_t (*cd_len_t)(void *ar);
typedef void (*cd_read_t)(void *obj, uint32_t start, float *out, uint32_t frames);
static int cd_ok;

static void cd_check(void)
{
	unsigned i;
	for (i = 0; i < CD_CODE_N; i++)
		if (rd32(cd_code[i].a) != cd_code[i].w) {
			boot_note("decoder: unexpected word at %x (%08x), no background hot cue loading, no preview", cd_code[i].a,
				  rd32(cd_code[i].a));
			return;
		}
	cd_ok = 1;
	boot_note("decoder: rbp's reader as expected");
}

/* The fix for the slot-end freeze. A reader opened with the deck's own track
 * info reads a local file (stream kind 0 or 3 at info + 0x320, 0x3037c) through a PageBufferedInputStream, and that
 * stream's 6 MB page buffer and page table are one of two static ones (0x478870 / 0x1078870 + index), picked by the
 * deck index in the info (+0x68c; constructor 0x3836c). So the worker's own reader shared the deck's page buffer: its
 * constructor cleared the deck's page table and its pages (the cue regions) overwrote pages the deck's stream still
 * counted as loaded. When the deck later decoded such a page (the first decode past a slot, cue + 97,020), the AAC
 * decoder got foreign bytes, failed without saying so (0x34898 ignores the result) and the last 1024 frames played
 * again until the next jump. Kind 2 is the same LocalInputStream (fopen of the path) behind a juce::BufferedInputStream
 * with its own 12 KB buffer, read in the caller's thread: no static buffer, nothing shared with the deck. The decoder
 * (FileReadMp4 & co.) only calls InputStream methods that kind has (its +0x64/+0x68/+0x6c are the base defaults).
 * Turns kind 0/3 into 2 in this copy of the info; returns 0 when the track isn't a local file (kind 1, remote). */
static int cd_own_stream(uint8_t *info)
{
	uint32_t k;
	memcpy(&k, info + CD_INFO_STREAM, sizeof k);
	if (k == 0 || k == 3) {
		k = CD_STREAM_OWN;
		memcpy(info + CD_INFO_STREAM, &k, sizeof k);
	}
	return k == CD_STREAM_OWN;
}


/* ---- Background hot cue loading (Utility TRACK LOADING FAST; xdjmod_core.h: cb_*) ----
 * Threads: cb_begin/cb_end/cb_report/cb_cancel run in rbp's Player thread (RR 35) through the caves, cb_req in whatever
 * thread calls the reader's reqCueCopy (in a fast pass: the Player thread), cb_pad in the UI thread. None of them does
 * file I/O or waits longer than one 32 KB copy (cb_lock, priority inheritance). The worker (core 1, nice 19) decodes,
 * copies into the slots under cb_lock, sets state 2 and sends stock's two reports. */
#define CB_WATCHDOG_US (10u * 1000000u)
typedef void (*cb_req_t)(uint32_t reader, uint32_t slot, uint32_t pos);
typedef void (*cb_reset_t)(uint32_t player, uint32_t slot);
typedef void (*cb_call3_t)(uint32_t obj, int32_t a, uint32_t b, uint32_t c);
static volatile uint32_t cb_fast[2];		/* read by the caves C2-C5 */
static volatile int cb_on;			/* Utility TRACK LOADING (0 ORIGINAL, the default; 1 FAST), set by mode_load;
					 * FAST also turns on the fast load (fl_thread) */
static int cb_ok;
static volatile uint32_t cb_player[2], cb_reader[2];
static volatile uint32_t cb_led[2];	/* D4 (xdjmod_core.h): this deck's load is the mod's: loading pads dark, not flashing */
static volatile uint64_t lp_t6[2];	/* the deck's last load command (cb_cancel), read by fl_thread */
static volatile uint32_t lp_pl[2];	/* its Player object */
#define LP_LOADED	0xe5eu	/* Player: 1 = loaded (PLAY accepted from now on) */
static volatile uint32_t cb_disp[2];	/* D2 (xdjmod_core.h): 1 = filling, 2 = the UI's loading state seen; read by the cave */
static volatile int cb_in_pass[2];
static struct cb_deck cb_dk[2];			/* under cb_lock[deck] */
static pthread_mutex_t cb_lock[2];
static pthread_mutex_t cb_qlock;
static pthread_cond_t cb_qcond;
static struct cb_queue cb_q;			/* under cb_qlock */
static uint8_t cb_info[2][CD_INFO_LEN + 1];	/* the track info per deck, under cb_lock[deck] */
static uint32_t cb_info_handle[2], cb_rate[2];
/* One token per load and deck (C1). cb_info_handle and the worker's ar_handle hold this token (the job's
 * tok) instead of the handle address, and cb_live checks it too. rbp frees the old handle and allocates the new one at
 * each load, the heap often hands out the same address, and then the copy of the track info stayed on the previous
 * track: the worker filled the new track's pads from the old file. */
static volatile uint32_t cb_load_tok[2];
#define CB_TRACK(e) ((e).tok)

static inline uint32_t cb_rd(uint32_t a) { return *(volatile const uint32_t *)(uintptr_t)a; }
static inline uint32_t cb_slot(uint32_t reader, uint32_t n) { return reader + CD_SLOT_BASE + (n - 1) * CD_SLOT_SIZE; }


/* C1, before the per-cue loop: this load is fast or stock, decided once. */
__attribute__((noinline, used)) static void cb_begin(uint32_t player)
{
	uint32_t d = cb_rd(player + CB_PL_DECK) & 1;
	int fast = cb_ok && __atomic_load_n(&cb_on, __ATOMIC_RELAXED);
	cb_player[d] = player;
	cb_reader[d] = cb_rd(player + CD_PL_READER);
	if (__atomic_add_fetch(&cb_load_tok[d], 1, __ATOMIC_ACQ_REL) == 0) __atomic_store_n(&cb_load_tok[d], 1, __ATOMIC_RELEASE);
	if (fast) {	/* only a local file (stream kind 0, 2 or 3, see cd_own_stream); anything else loads as in stock */
		uint32_t h = cb_reader[d] ? cb_rd(cb_reader[d] + CD_RD_AR + CD_AR_HANDLE) : 0;
		uint32_t k = h ? cb_rd(h + CD_INFO_STREAM) : 0;
		if (k != 0 && k != CD_STREAM_OWN && k != 3) fast = 0;
	}
	__atomic_store_n(&cb_disp[d], (uint32_t)fast, __ATOMIC_RELEASE);
	__atomic_store_n(&cb_fast[d], (uint32_t)fast, __ATOMIC_RELEASE);
	__atomic_store_n(&cb_in_pass[d], fast, __ATOMIC_RELEASE);
	__atomic_store_n(&cb_led[d], (uint32_t)fast, __ATOMIC_RELEASE);
}

/* C1, after the loop: no more fill jobs from this load. */
__attribute__((noinline, used)) static void cb_end(uint32_t player)
{
	uint32_t d = cb_rd(player + CB_PL_DECK) & 1;
	__atomic_store_n(&cb_in_pass[d], 0, __ATOMIC_RELEASE);
}

/* V1: the reader's reqCueCopy. In a fast pass: stock's slot fields (position, state 0), no reader request, a fill
 * job for the worker. Anything else goes to rbp's reqCueCopy, after cancelling a pending job for that slot. */
__attribute__((noinline, used)) static void cb_req(uint32_t reader, uint32_t slot, uint32_t pos)
{
	unsigned d;
	if (slot >= 1 && slot <= 4)
		for (d = 0; d < 2; d++) {
			uint32_t handle, s;
			struct cb_ent e;
			int ok;
			if (!__atomic_load_n(&cb_in_pass[d], __ATOMIC_ACQUIRE) || cb_reader[d] != reader) continue;
			handle = cb_rd(reader + CD_RD_AR + CD_AR_HANDLE);
			if (!handle) break;
			s = cb_slot(reader, slot);
			memset(&e, 0, sizeof e);
			e.kind = CB_FILL;
			e.deck = (uint8_t)d;
			e.slot = (uint8_t)slot;
			e.pos = pos;
			e.handle = handle;
			e.tok = __atomic_load_n(&cb_load_tok[d], __ATOMIC_ACQUIRE);	/* this load, not just the address */
			pthread_mutex_lock(&cb_lock[d]);
			if (cb_info_handle[d] != CB_TRACK(e)) {
				memcpy(cb_info[d], (const void *)(uintptr_t)handle, CD_INFO_LEN);
				cb_info[d][CD_INFO_LEN] = 0;
				cb_info_handle[d] = CB_TRACK(e);
				cb_rate[d] = cb_rd(reader + CD_RD_AR + CD_AR_RATE);
			}
			e.gen = cb_dk[d].gen[slot];
			pthread_mutex_lock(&cb_qlock);
			ok = cb_q_push(&cb_q, &e);
			if (ok) pthread_cond_signal(&cb_qcond);
			pthread_mutex_unlock(&cb_qlock);
			if (ok) {
				cb_dk[d].pending |= 1u << slot;
				*(volatile uint32_t *)(uintptr_t)(s + CD_SLOT_POS) = pos;	/* as 0x3d4c4 */
				*(volatile uint32_t *)(uintptr_t)(s + CD_SLOT_STATE) = 0;
			}
			pthread_mutex_unlock(&cb_lock[d]);
			return;	/* queue full (!ok): the slot stays empty; never stock's request (it would block the play stream) */
		}
	if (slot >= 1 && slot <= 4)
		for (d = 0; d < 2; d++) {
			if (cb_reader[d] != reader) continue;
			pthread_mutex_lock(&cb_lock[d]);
			if (cb_dk[d].pending >> slot & 1) {
				cb_dk[d].gen[slot]++;
				cb_dk[d].pending &= ~(1u << slot);
			}
			pthread_mutex_unlock(&cb_lock[d]);
		}
	((cb_req_t)(uintptr_t)CB_V1_ORIG)(reader, slot, pos);
}

static void cb_send_loaded(uint32_t player, uint32_t deck, int32_t code, uint32_t n)
{
	uint32_t o = cb_rd(player + CB_PL_OBS);
	if (o) ((cb_call3_t)(uintptr_t)cb_rd(cb_rd(o) + CB_OBS_LOADED))(o, code, deck == 1, n);
}

/* C5: rbp's loop reports a cue (-2 none, 0 already in its slot, -1 aborted) in fast mode: queued behind the fill jobs,
 * so the UI gets the reports in stock's order. */
__attribute__((noinline, used)) static void cb_report(uint32_t player, int32_t code, uint32_t n)
{
	uint32_t d = cb_rd(player + CB_PL_DECK) & 1;
	struct cb_ent e;
	int ok;
	memset(&e, 0, sizeof e);
	e.kind = CB_REPORT;
	e.deck = (uint8_t)d;
	e.slot = (uint8_t)(n <= 4 ? n : 0);
	e.code = (int8_t)code;
	pthread_mutex_lock(&cb_lock[d]);
	e.gen = cb_dk[d].gen[e.slot];
	pthread_mutex_lock(&cb_qlock);
	ok = cb_q_push(&cb_q, &e);
	if (ok) pthread_cond_signal(&cb_qcond);
	pthread_mutex_unlock(&cb_qlock);
	pthread_mutex_unlock(&cb_lock[d]);
	if (!ok) cb_send_loaded(player, d, code, n);	/* as stock, at once */
}

/* C6, before every load: the deck's jobs end, its pending slots get stock's reset (info cleared, state 0). */
__attribute__((noinline, used)) static void cb_cancel(uint32_t player)
{
	uint32_t d = cb_rd(player + CB_PL_DECK) & 1, p, i;
	lp_pl[d] = player;	/* the fast load's start (fl_thread) */
	__atomic_store_n(&lp_t6[d], now_us(), __ATOMIC_RELEASE);
	pthread_mutex_lock(&cb_lock[d]);
	p = cb_cancel_all(&cb_dk[d]);
	pthread_mutex_unlock(&cb_lock[d]);
	pthread_mutex_lock(&cb_qlock);
	cb_q_purge(&cb_q, d);
	pthread_mutex_unlock(&cb_qlock);
	__atomic_store_n(&cb_in_pass[d], 0, __ATOMIC_RELEASE);
	__atomic_store_n(&cb_fast[d], 0, __ATOMIC_RELEASE);
	__atomic_store_n(&cb_disp[d], 0, __ATOMIC_RELEASE);	/* the new load's own overlay is stock's until C1 */
	/* D4 from the load command on: the UI turns the pads to "loading" before C1 (≈0.35 s earlier) */
	__atomic_store_n(&cb_led[d], (uint32_t)(cb_ok && __atomic_load_n(&cb_on, __ATOMIC_RELAXED)), __ATOMIC_RELEASE);
	for (i = 1; i <= 4; i++)
		if (p >> i & 1) ((cb_reset_t)(uintptr_t)CB_RESET_FN)(player, i);
}

/* H1/H2: playHotCue / recHotCue for a slot the worker hasn't filled yet: 0 (as the Player during a load). */
__attribute__((noinline, used)) static int cb_pad(uint32_t self, uint32_t id, uint32_t type)
{
	(void)self;
	if (id > 1 || type < 1 || type > 4) return -1;
	return __atomic_load_n(&cb_dk[id].pending, __ATOMIC_ACQUIRE) >> type & 1 ? 0 : -1;
}

/* Still the job's slot (generation) and the job's file (the reader's handle)? Caller holds cb_lock[deck]. */
static int cb_live(const struct cb_ent *e)
{
	return !cb_stale(&cb_dk[e->deck], e) && cb_rd(cb_reader[e->deck] + CD_RD_AR + CD_AR_HANDLE) == e->handle
	       && __atomic_load_n(&cb_load_tok[e->deck], __ATOMIC_ACQUIRE) == e->tok
	       ;
}

/* Fill one slot. 1 = filled, 0 = cancelled (new load), -1 = gave up (file gone, watchdog). */
static int cb_fill(const struct cb_ent *e, void *dec, void *res, uint32_t len, float *scratch, uint32_t *frames)
{
	struct cd_win w;
	struct cd_run run[CD_RUNS];
	uint32_t step = CB_STEP_DEC, s = cb_slot(cb_reader[e->deck], e->slot), j, k, p;
	float *data = (float *)(uintptr_t)(s + CD_SLOT_DATA);
	cd_read_t rd = res ? (cd_read_t)(uintptr_t)CD_FN_RREAD
			   : (cd_read_t)(uintptr_t)((uint32_t *)(uintptr_t)*(uint32_t *)dec)[CD_DEC_READ / 4];
	void *obj = res ? res : dec;
	unsigned nr = cb_plan(e->pos, len, res != NULL, run, CD_RUNS, &step);
	uint64_t t0 = now_us();
	*frames = 0;
	cd_window(e->pos, len, &w);
	/* zero what the window doesn't cover, as 0x393d4's memset */
	for (j = 0; j < CD_FRAMES; j += k) {
		k = CD_FRAMES - j < CB_STEP_DEC ? CD_FRAMES - j : CB_STEP_DEC;
		if (j >= w.off && j < w.off + w.count) { k = w.off + w.count - j; continue; }
		if (j < w.off && j + k > w.off) k = w.off - j;
		pthread_mutex_lock(&cb_lock[e->deck]);
		if (!cb_live(e)) { pthread_mutex_unlock(&cb_lock[e->deck]); return 0; }
		memset(data + 2u * j, 0, 8u * k);
		pthread_mutex_unlock(&cb_lock[e->deck]);
	}
	while (nr) {	/* latest start first: every run starts the resampler fresh, as stock's play stream */
		unsigned m = 0, i;
		uint32_t a, b;
		for (i = 1; i < nr; i++)
			if (run[i].a > run[m].a) m = i;
		a = run[m].a;
		b = run[m].b;
		run[m] = run[--nr];
		for (p = a; p < b; p += k) {
			uint32_t lo, hi;
			k = b - p < step ? b - p : step;
			rd(obj, p, scratch, k);
			*frames += k;
			if (now_us() - t0 > CB_WATCHDOG_US) return -1;
			lo = p > w.start ? p : w.start;
			hi = p + k < w.start + w.count ? p + k : w.start + w.count;
			pthread_mutex_lock(&cb_lock[e->deck]);
			if (!cb_live(e)) {
				int gone = !cb_stale(&cb_dk[e->deck], e);	/* same slot, other file: unload / stick */
				pthread_mutex_unlock(&cb_lock[e->deck]);
				return gone ? -1 : 0;
			}
			if (lo < hi) memcpy(data + 2u * (w.off + lo - w.start), scratch + 2u * (lo - p), 8u * (hi - lo));
			pthread_mutex_unlock(&cb_lock[e->deck]);
		}
	}
	pthread_mutex_lock(&cb_lock[e->deck]);
	if (!cb_live(e)) { pthread_mutex_unlock(&cb_lock[e->deck]); return 0; }
	*(volatile uint32_t *)(uintptr_t)(s + CD_SLOT_POS) = e->pos;
	__sync_synchronize();	/* data and position before the state */
	*(volatile uint32_t *)(uintptr_t)(s + CD_SLOT_STATE) = 2;
	cb_dk[e->deck].pending &= ~(1u << e->slot);
	pthread_mutex_unlock(&cb_lock[e->deck]);
	return 1;
}

static void *cb_thread(void *unused)
{
	static float scratch[2 * CB_STEP_DEC];
	static uint8_t info[CD_INFO_LEN + 1];
	void *ar = NULL, *dec = NULL, *res = NULL;
	uint32_t ar_handle = 0, ar_deck = 9, len = 0;
	cpu_set_t cpus;
	(void)unused;
	prctl(PR_SET_NAME, "xdjmod_cuebg", 0, 0, 0);
	setpriority(PRIO_PROCESS, (id_t)gettid_(), 19);
	CPU_ZERO(&cpus);
	CPU_SET(1, &cpus);	/* core 1: a pad fills in ~0.1-0.2 s there */
	sched_setaffinity(0, sizeof cpus, &cpus);	/* this thread and the reader threads rbp's open starts from it */
	for (;;) {
		struct cb_ent e;
		uint32_t player, frames = 0, rate = 0;
		int r, live;
		pthread_mutex_lock(&cb_qlock);
		while (!cb_q.n) {
			if (ar) {	/* idle: close our reader */
				pthread_mutex_unlock(&cb_qlock);
				((cd_close_t)(uintptr_t)CD_FN_CLOSE)(ar);
				free(ar);
				ar = NULL;
				pthread_mutex_lock(&cb_qlock);
				continue;
			}
			pthread_cond_wait(&cb_qcond, &cb_qlock);
		}
		e = *cb_q_front(&cb_q);
		cb_q_pop(&cb_q);
		pthread_mutex_unlock(&cb_qlock);
		player = cb_player[e.deck];
		pthread_mutex_lock(&cb_lock[e.deck]);
		live = !cb_stale(&cb_dk[e.deck], &e);
		if (live && e.kind == CB_FILL && (!ar || ar_deck != e.deck || ar_handle != CB_TRACK(e))) {
			live = cb_info_handle[e.deck] == CB_TRACK(e);
			memcpy(info, cb_info[e.deck], sizeof info);
			rate = cb_rate[e.deck];
		}
		pthread_mutex_unlock(&cb_lock[e.deck]);
		if (!live) continue;
		if (e.kind == CB_REPORT) {
			cb_send_loaded(player, e.deck, e.code, e.slot);
			continue;
		}
		if (!ar || ar_deck != e.deck || ar_handle != CB_TRACK(e)) {
			if (ar) {
				((cd_close_t)(uintptr_t)CD_FN_CLOSE)(ar);
				free(ar);
				ar = NULL;
			}
			ar = calloc(1, CD_AR_SIZE);
			if (!ar) { note("deck %u cue %u: out of memory", e.deck + 1u, e.slot); continue; }
			((uint32_t *)ar)[0] = CD_AR_VT;
			((uint32_t *)ar)[CD_AR_RATE / 4] = rate;
			{
				uint32_t kind = le32(info + CD_INFO_STREAM);	/* info stays the deck's own after the open */
				int rc;
				if (!cd_own_stream(info)) {
					free(ar);
					ar = NULL;
					cb_send_loaded(player, e.deck, -1, e.slot);
					note("deck %u cue %u: not a local file (stream kind %u)", e.deck + 1u, e.slot, kind);
					continue;
				}
				rc = ((cd_open_t)(uintptr_t)CD_FN_OPEN)(ar, info);
				memcpy(info + CD_INFO_STREAM, &kind, sizeof kind);
				if (rc != 0) {
					free(ar);	/* a failed open keeps no handle */
					ar = NULL;
					cb_send_loaded(player, e.deck, -1, e.slot);
					note("deck %u cue %u: open failed (%.120s)", e.deck + 1u, e.slot, (const char *)info);
					continue;
				}
			}
			ar_deck = e.deck;
			ar_handle = CB_TRACK(e);
			len = ((cd_len_t)(uintptr_t)CD_FN_LEN)(ar);
			res = ((cd_get_t)(uintptr_t)CD_FN_RES)(ar);
			dec = ((cd_get_t)(uintptr_t)CD_FN_DEC)(ar);
		}
		if (!dec) {
			cb_send_loaded(player, e.deck, -1, e.slot);
			note("deck %u cue %u: no decoder", e.deck + 1u, e.slot);
			continue;
		}
		r = cb_fill(&e, dec, res, len, scratch, &frames);
		if (r > 0) {
			uint32_t reader = cb_reader[e.deck], l = cb_rd(reader + CB_RD_LISTENER);
			if (l) ((cb_call3_t)(uintptr_t)cb_rd(cb_rd(l) + CB_LIS_FILLED))(l, 1, e.slot, e.pos);	/* as 0x3cd54 */
			cb_send_loaded(player, e.deck, 0, e.slot);	/* as 0x72180 */
		} else if (r < 0)
			cb_send_loaded(player, e.deck, -1, e.slot);
	}
	return NULL;
}

static void wave_set(int mode);
static void sl_find(void);
static volatile int pv_on;
static volatile float pv_k;
static void pv_level_apply(void);


static void cb_restore(unsigned n_sites)
{
	static const uint32_t site[] = { CB_V1_WORD, CB_C2_SITE, CB_C3_SITE, CB_C4_SITE, CB_C5_SITE, CB_C1_SITE,
					 CB_C6_SITE, CB_H1_SITE, CB_H2_SITE };
	static const uint32_t orig[] = { CB_V1_ORIG, CB_C2_ORIG, CB_C3_ORIG, CB_C4_ORIG, CB_C5_ORIG, CB_C1_ORIG,
					 CB_C6_ORIG, CB_H1_ORIG, CB_H2_ORIG };
	while (n_sites--) code_write(site[n_sites], &orig[n_sites], 1);
}

/* ---- Fast load (Utility TRACK LOADING FAST) ----
 * rbp's deck decoder (PcmReader::run -> 0x3bb9c) sleeps after every 512 frames for the timespec { *0x1079484 s,
 * *0x461fbc ns } (1 ms in 2.21); that sleep, not the CPU or the stick, paces a load's fill of 2.2 s before and after
 * the start. While a deck loads with TRACK LOADING FAST (its load command, cb_cancel, until the Player's "loaded" byte,
 * FL_CAP_US at most), fl_thread sets the sleep to 0 and puts the deck's new PcmReader:N on core 1 at SCHED_RR
 * FL_DEC_PRIO (below the time-stretch workers at 58 and JuceALSA at 99), so gui_task keeps core 0 (DRAW PRIORITY).
 * Then everything goes back. fl_thread: core 1, SCHED_RR FL_CTL_PRIO (above the decoder there, so it can always
 * restore), 2 ms ticks during a load, 10 ms otherwise. Errors go to the bug-report log. */
#define FL_NS_ADDR	0x461fbcu	/* .data: tv_nsec of the decode sleep, 1000000 in 2.21 */
#define FL_SEC_ADDR	0x1079484u	/* .bss: tv_sec, 0 */
#define FL_STOCK_NS	1000000u
#define FL_CAP_US	2000000ull
#define FL_CTL_PRIO	52
#define FL_DEC_PRIO	50
#define FL_SEEN		12
#define FL_TASKS	192
struct fl_deck {
	uint64_t t6;
	uint32_t last;
	int32_t maxtid, tid, moved, other[FL_SEEN];
	unsigned n_other;
	int pol;
	struct sched_param sp;
	cpu_set_t mask;
	int on;
};
static struct fl_deck fl_dk[2];
static uint32_t fl_saved_ns;
static int fl_ns_set;

static unsigned fl_tasks(int32_t *tid, unsigned max)
{
	DIR *d = opendir("/proc/self/task");
	struct dirent *e;
	unsigned n = 0;
	if (!d) return 0;
	while ((e = readdir(d)) && n < max)
		if (e->d_name[0] >= '0' && e->d_name[0] <= '9') tid[n++] = (int32_t)atoi(e->d_name);
	closedir(d);
	return n;
}

static void fl_comm(int32_t tid, char out[16])
{
	char path[48];
	ssize_t n;
	int fd;
	snprintf(path, sizeof path, "/proc/self/task/%d/comm", (int)tid);
	out[0] = 0;
	if ((fd = real_open(path, O_RDONLY)) < 0) return;
	n = real_read(fd, out, 15);
	real_close(fd);
	if (n < 0) n = 0;
	out[n] = 0;
	if (n && out[n - 1] == '\n') out[n - 1] = 0;
}

/* The first thread named want above tid "above", skipping the named ones already seen (other). */
static int32_t fl_find(const char *want, int32_t above, int32_t *other, unsigned *n_other)
{
	int32_t tids[FL_TASKS];
	unsigned i, j, n = fl_tasks(tids, FL_TASKS);
	char name[16];
	for (i = 0; i < n; i++) {
		if (tids[i] <= above) continue;
		for (j = 0; j < *n_other; j++)
			if (other[j] == tids[i]) break;
		if (j < *n_other) continue;
		fl_comm(tids[i], name);
		if (!strcmp(name, want)) return tids[i];
		if (strcmp(name, "rbp") && *n_other < FL_SEEN) other[(*n_other)++] = tids[i];	/* named, not ours */
	}
	return 0;
}

static void fl_sleep_set(void)
{
	volatile uint32_t *ns = (volatile uint32_t *)(uintptr_t)FL_NS_ADDR;
	uint32_t cur;
	if (fl_ns_set) return;
	cur = *ns;
	if (*(volatile uint32_t *)(uintptr_t)FL_SEC_ADDR != 0 || cur > FL_STOCK_NS) {
		note("fast load: decode sleep looks wrong (%u s %u ns), not touched", *(volatile uint32_t *)(uintptr_t)FL_SEC_ADDR,
		     cur);
		return;
	}
	fl_saved_ns = cur;
	fl_ns_set = 1;
	__atomic_store_n(ns, 0, __ATOMIC_RELEASE);
}

static void fl_sleep_restore(void)
{
	if (!fl_ns_set) return;
	__atomic_store_n((volatile uint32_t *)(uintptr_t)FL_NS_ADDR, fl_saved_ns, __ATOMIC_RELEASE);
	fl_ns_set = 0;
}

static void fl_end(unsigned d)
{
	struct fl_deck *k = &fl_dk[d];
	if (k->moved) {
		int r1 = sched_setscheduler(k->moved, k->pol, &k->sp), r2 = sched_setaffinity(k->moved, sizeof k->mask, &k->mask);
		if (r1 || r2) note("fast load deck %u: decoder restore failed (%d %d)", d + 1u, r1, r2);
		k->moved = 0;
	}
	k->on = 0;
	if (!fl_dk[d ^ 1u].on) fl_sleep_restore();
}

static void *fl_thread(void *unused)
{
	struct sched_param sp = { .sched_priority = FL_CTL_PRIO };
	cpu_set_t cpus;
	(void)unused;
	prctl(PR_SET_NAME, "xdjmod_fl", 0, 0, 0);
	CPU_ZERO(&cpus);
	CPU_SET(1, &cpus);
	sched_setaffinity(0, sizeof cpus, &cpus);
	if (sched_setscheduler(0, SCHED_RR, &sp)) note("fast load: controller not real-time (errno %d)", errno);
	for (;;) {
		uint64_t now = now_us();
		int armed = 0;
		unsigned d;
		for (d = 0; d < 2; d++) {
			struct fl_deck *k = &fl_dk[d];
			uint64_t t6 = __atomic_load_n(&lp_t6[d], __ATOMIC_ACQUIRE);
			uint32_t pl = lp_pl[d], v;
			if (t6 && pl && t6 != k->t6) {	/* a new load command */
				int32_t tids[FL_TASKS];
				unsigned i, n;
				if (k->on) fl_end(d);
				memset(k, 0, sizeof *k);
				k->t6 = t6;
				k->last = 0xffffffffu;
				if (!__atomic_load_n(&cb_on, __ATOMIC_RELAXED)) continue;	/* TRACK LOADING ORIGINAL: Pioneer's load */
				n = fl_tasks(tids, FL_TASKS);
				for (i = 0; i < n; i++)
					if (tids[i] > k->maxtid) k->maxtid = tids[i];
				k->on = 1;
				fl_sleep_set();
			}
			if (!k->on) continue;
			armed = 1;
			if (!k->tid) {
				char want[16];
				snprintf(want, sizeof want, "PcmReader:%u", d);
				k->tid = fl_find(want, k->maxtid, k->other, &k->n_other);
				if (k->tid) {
					struct sched_param np = { .sched_priority = FL_DEC_PRIO };
					cpu_set_t m;
					CPU_ZERO(&m);
					CPU_SET(1, &m);
					k->pol = sched_getscheduler(k->tid);
					if (k->pol >= 0 && sched_getparam(k->tid, &k->sp) == 0 &&
					    sched_getaffinity(k->tid, sizeof k->mask, &k->mask) == 0 &&
					    sched_setaffinity(k->tid, sizeof m, &m) == 0) {
						k->moved = k->tid;
						if (sched_setscheduler(k->tid, SCHED_RR, &np))
							note("fast load deck %u: decoder priority not set (errno %d)", d + 1u, errno);
					}
				}
			}
			v = *(volatile const uint8_t *)(uintptr_t)(pl + LP_LOADED);
			if (k->last != 0xffffffffu && v && !k->last) fl_end(d);
			else if (now - k->t6 > FL_CAP_US) fl_end(d);
			k->last = v;
		}
		{
			struct timespec ts = { 0, armed ? 2000000 : 10000000 };
			nanosleep(&ts, NULL);
		}
	}
	return NULL;
}

static void cb_install(void)	/* constructor, no rbp thread yet */
{
	static uint32_t w[CB_CAVE_WORDS_D4];
	int d2 = 1, d3 = 1, d4 = 1;
	struct cb_fns f;
	pthread_mutexattr_t ma;
	pthread_attr_t ta;
	pthread_t th;
	uint32_t word[9];
	unsigned i, n = 0;
	for (i = 0; i < CB_CODE_N; i++)
		if (rd32(cb_code[i].a) != cb_code[i].w) {
			boot_note("cuebg: unexpected word at %x (%08x), background loading not installed", cb_code[i].a,
				  rd32(cb_code[i].a));
			return;
		}
	for (i = 0; i < CB_CAVE_WORDS; i++)
		if (rd32(CB_CAVE + 4 * i) != cb_cave_orig[i]) {
			boot_note("cuebg: unexpected word at %x, background loading not installed", CB_CAVE + 4 * i);
			return;
		}
	for (i = 0; i < CB_CODE_D2_N; i++)
		if (rd32(cb_code_d2[i].a) != cb_code_d2[i].w) d2 = 0;
	for (i = CB_SQ_D2; i < CB_CAVE_WORDS_D2; i++)
		if (rd32(CB_CAVE + 4 * i) != cb_cave_orig_d2[i - CB_SQ_D2]) d2 = 0;
	for (i = 0; i < CB_CODE_D3_N; i++)
		if (rd32(cb_code_d3[i].a) != cb_code_d3[i].w) d3 = 0;
	for (i = CB_SQ_D3; i < CB_CAVE_WORDS_D3; i++)
		if (rd32(CB_CAVE + 4 * i) != cb_cave_orig_d3[i - CB_SQ_D3]) d3 = 0;
	for (i = 0; i < CB_CODE_D4_N; i++)
		if (rd32(cb_code_d4[i].a) != cb_code_d4[i].w) d4 = 0;
	for (i = CB_SQ_D4; i < CB_CAVE_WORDS_D4; i++)
		if (rd32(CB_CAVE + 4 * i) != cb_cave_orig_d4[i - CB_SQ_D4]) d4 = 0;
	pthread_mutexattr_init(&ma);
	pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);	/* the Player thread (RR 35) vs the worker */
	pthread_mutex_init(&cb_lock[0], &ma);
	pthread_mutex_init(&cb_lock[1], &ma);
	pthread_mutex_init(&cb_qlock, &ma);
	pthread_mutexattr_destroy(&ma);
	pthread_cond_init(&cb_qcond, NULL);
	f.fast = (uint32_t)(uintptr_t)&cb_fast[0];
	f.begin = (uint32_t)(uintptr_t)&cb_begin;
	f.end = (uint32_t)(uintptr_t)&cb_end;
	f.report = (uint32_t)(uintptr_t)&cb_report;
	f.cancel = (uint32_t)(uintptr_t)&cb_cancel;
	f.pad = (uint32_t)(uintptr_t)&cb_pad;
	cb_cave_build(w, &f);
	if (d2) {
		cb_cave_build_d2(w, (uint32_t)(uintptr_t)&cb_disp[0]);
		if (!code_write(CB_CAVE + 4 * CB_SQ_D2, w + CB_SQ_D2, CB_CAVE_WORDS_D2 - CB_SQ_D2)) d2 = 0;
	}
	if (d3) {
		cb_cave_build_d3(w, (uint32_t)(uintptr_t)&cb_disp[0]);
		if (!code_write(CB_CAVE + 4 * CB_SQ_D3, w + CB_SQ_D3, CB_CAVE_WORDS_D3 - CB_SQ_D3)) d3 = 0;
	}
	if (d4) {
		cb_cave_build_d4(w, (uint32_t)(uintptr_t)&cb_led[0]);
		if (!code_write(CB_CAVE + 4 * CB_SQ_D4, w + CB_SQ_D4, CB_CAVE_WORDS_D4 - CB_SQ_D4)) d4 = 0;
	}
	if (!code_write(CB_CAVE, w, CB_CAVE_WORDS)) {
		boot_note("cuebg: code not writable (errno %d), not installed", errno);
		return;
	}
	word[0] = (uint32_t)(uintptr_t)&cb_req;	/* same order as cb_restore */
	word[1] = arm_b(CB_C2_SITE, CB_AT(CB_SQ_C2));
	word[2] = arm_b(CB_C3_SITE, CB_AT(CB_SQ_C3));
	word[3] = arm_b(CB_C4_SITE, CB_AT(CB_SQ_C4));
	word[4] = arm_b(CB_C5_SITE, CB_AT(CB_SQ_C5));
	word[5] = arm_b(CB_C1_SITE, CB_AT(CB_SQ_C1));
	word[6] = arm_b(CB_C6_SITE, CB_AT(CB_SQ_C6));
	word[7] = arm_b(CB_H1_SITE, CB_AT(CB_SQ_H1));
	word[8] = arm_b(CB_H2_SITE, CB_AT(CB_SQ_H2));
	{
		static const uint32_t at[9] = { CB_V1_WORD, CB_C2_SITE, CB_C3_SITE, CB_C4_SITE, CB_C5_SITE, CB_C1_SITE,
						CB_C6_SITE, CB_H1_SITE, CB_H2_SITE };
		for (n = 0; n < 9; n++)
			if (!code_write(at[n], &word[n], 1)) {
				cb_restore(n);	/* all or nothing */
				boot_note("cuebg: code not writable (errno %d), not installed", errno);
				return;
			}
	}
	pthread_attr_init(&ta);
	pthread_attr_setdetachstate(&ta, PTHREAD_CREATE_DETACHED);
	if (pthread_create(&th, &ta, cb_thread, NULL) != 0) {
		pthread_attr_destroy(&ta);
		cb_restore(9);
		boot_note("cuebg: worker thread failed, not installed");
		return;
	}
	pthread_attr_destroy(&ta);
	cb_ok = 1;
	boot_note("cuebg: background hot cue loading installed (9 hooks), %s", cb_on ? "FAST" : "ORIGINAL");
	if (d2) {	/* last and on its own: without it only the display shows the loading cue */
		uint32_t b = arm_b(CB_D2_SITE, CB_AT(CB_SQ_D2));
		d2 = code_write(CB_D2_SITE, &b, 1);
	}
	boot_note("cuebg: display hook D2 %s", d2 ? "installed" : "not installed (unexpected words or not writable)");
	if (d3) {
		uint32_t b = arm_bl(CB_D3_SITE, CB_AT(CB_SQ_D3));
		d3 = code_write(CB_D3_SITE, &b, 1);
	}
	boot_note("cuebg: length hook D3 %s", d3 ? "installed" : "not installed (unexpected words or not writable)");
	if (d4) {	/* last: one word, the cave is written */
		uint32_t b = arm_b(CB_D4_SITE, CB_AT(CB_SQ_D4));
		d4 = code_write(CB_D4_SITE, &b, 1);
	}
	boot_note("cuebg: pad LED hook D4 %s", d4 ? "installed" : "not installed (unexpected words or not writable)");
	{	/* fast load: needs the C6 hook (cb_cancel) above */
		pthread_attr_t fa;
		pthread_t ft;
		pthread_attr_init(&fa);
		pthread_attr_setdetachstate(&fa, PTHREAD_CREATE_DETACHED);
		boot_note("fastload: controller %s", pthread_create(&ft, &fa, fl_thread, NULL) == 0 ? "running" : "failed");
		pthread_attr_destroy(&fa);
	}
}


/* gui_task marks itself (gui_frame): its refresh waits are the ones SCREEN SYNC replaces. */
static __thread int t_gui __attribute__((tls_model("initial-exec")));


/* ---- SCREEN SYNC (xdjmod_core.h: sync_next, vs_pll) ----
 * DirectFB copies each finished picture into the single-page screen right after gui_task's refresh wait; the copy
 * overtakes the readout at row ~93 (the tear). With SCREEN SYNC on, xdjmod_sync (core 0) waits for the refreshes and
 * keeps their phase, and gui_task's wait becomes a sleep until "refresh - lead": started early enough, the copy runs
 * while the readout is in the bottom rows or the blanking and leaves no edge. The kernel holds the framebuffer lock
 * during a refresh wait, so gui_task and the thread never wait at the same time:
 *   SYNC_OFF  gui_task waits as Pioneer does; the thread doesn't wait.
 *   SYNC_REQ  set by the thread: gui_task does one more real wait, then switches to SYNC_ON.
 *   SYNC_ON   only the thread waits; gui_task sleeps. Back to SYNC_OFF only by the thread, between two of its waits
 *             (setting PIONEER, or the driver failing).
 * The thread sleeps until SYNC_WIN_US before each expected refresh and only then enters the driver, so the lock is
 * free most of the time (rbp makes no other framebuffer calls while running). */
enum { SYNC_OFF, SYNC_REQ, SYNC_ON };
#define SYNC_WIN_US 3000
static const char *const sync_label[SYNC_MODES] = {
	"pioneer", "at refresh", "1.5 ms earlier", "3.0 ms earlier", "4.5 ms earlier", "6.0 ms earlier",
};
#define SYNC_LABEL(s) ((unsigned)(s) < SYNC_MODES ? sync_label[s] : "?")
static volatile int sync_state;
struct sync_pub {				/* the refresh model (anchor + k * period) and the thread's counters */
	uint64_t anchor;
	uint32_t period_q8, valid;		/* period_q8 0 = no model (gui_task then uses sync_gui_real) */
	uint32_t wakes, resets, res_sum, res_max, late;
};
static volatile uint32_t sync_pub_seq;
static struct sync_pub sync_pub;		/* the thread publishes (seq), gui_task and the health thread read */
static struct vs_pll sync_pll;			/* the thread only */
static uint64_t sync_gui_real;			/* gui_task only: end of its last real wait (in SYNC_REQ) */

static void sleep_until_us(uint64_t t)
{
	struct timespec ts = { (time_t)(t / 1000000u), (long)(t % 1000000u) * 1000 };
	while (syscall(SYS_clock_nanosleep, CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0 && errno == EINTR) {}
}

static void sleep_ms(unsigned ms)
{
	struct timespec ts = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000 };
	nanosleep(&ts, NULL);
}

/* FRAME LOCK state (gui_task only): the refresh the last picture went out at, and whether each deck's waveform has
 * been placed in this frame yet (pos_hook: the first call per frame). */
#define FK_POS_BACK_US 3000	/* a frame's content time = the previous picture's refresh - this */
static uint64_t fk_last_ref, fk_frame_t;
static int fk_tc_ok[2];

/* gui_task's FBIO_WAITFORVSYNC (inside DirectFB's flip), from the ioctl wrapper. */
static int sync_gui_wait(int fd, unsigned long req, void *arg)
{
	struct sync_pub m;
	uint64_t t, target;
	uint32_t q;
	int st = __atomic_load_n(&sync_state, __ATOMIC_ACQUIRE), e;
	if (st != SYNC_ON) {	/* the thread isn't waiting: Pioneer's wait */
		int r = real_ioctl(fd, req, arg);
		if (st == SYNC_REQ && r == 0) {
			int want = SYNC_REQ;
			sync_gui_real = now_us();
			__atomic_compare_exchange_n(&sync_state, &want, SYNC_ON, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
		}
		return r;
	}
	t = now_us();
	if (!seq_read(&sync_pub_seq, &m, &sync_pub, sizeof m, &q) || !m.period_q8) {
		m.anchor = sync_gui_real;	/* the thread's first wake hasn't come yet */
		m.period_q8 = SYNC_PERIOD_NOMINAL_Q8;
	}	/* else, while the model isn't valid yet: the thread's last wake + the nominal period */
	__atomic_store_n(&wx_pq8, m.valid ? m.period_q8 : 0u, __ATOMIC_RELAXED);
	target = fk_target(t, m.anchor, m.period_q8, sync_lead(sync_sel), fk_last_ref,
			   gui_period >= 50 ? 3u : 2u);
	e = errno;
	sleep_until_us(target);
	errno = e;
	fk_tc_ok[0] = fk_tc_ok[1] = 0;	/* the next frame's first waveform calls */
	fk_last_ref = target + (uint64_t)sync_lead(sync_sel);
	return 0;
}


static void sync_publish(const struct vs_pll *p, uint64_t t)
{
	struct sync_pub m;
	if (p->period_q8) {
		m.anchor = p->anchor;
		m.period_q8 = p->period_q8;
		m.valid = p->valid;
	} else {	/* learning: the last wake and the nominal period; t = 0: no model */
		m.anchor = t;
		m.period_q8 = t ? SYNC_PERIOD_NOMINAL_Q8 : 0;
		m.valid = 0;
	}
	m.wakes = p->wakes;
	m.resets = p->resets;
	m.res_sum = p->res_sum;
	m.res_max = p->res_max;
	m.late = p->late;
	seq_publish(&sync_pub_seq, &sync_pub, &m, sizeof m);
}

/* xdjmod_sync: idle (normal priority, 100 ms sleeps) while SCREEN SYNC is PIONEER; real-time 30 on core 0 while on,
 * where it does a few us of work per refresh. Stops for good on driver errors or calls that don't wait. */
static void *sync_thread(void *unused)
{
	cpu_set_t cpus;
	struct sched_param rt = { 30 }, other = { 0 };
	uint32_t zero = 0;
	uint64_t prev = 0;
	int fd, rt_on = 0, errs = 0, err_total = 0, err_last = 0, fast = 0;
	(void)unused;
	prctl(PR_SET_NAME, "xdjmod_sync", 0, 0, 0);
	CPU_ZERO(&cpus);
	CPU_SET(0, &cpus);
	sched_setaffinity(0, sizeof cpus, &cpus);
	fd = real_open("/dev/fb0", O_RDWR);
	if (fd < 0) {
		note("sync: /dev/fb0 not opened (errno %d), Pioneer's refresh wait", errno);
		return NULL;
	}
	note("sync: thread ready, setting %s", SYNC_LABEL(sync_sel));
	for (;;) {
		int sel = sync_sel, st = __atomic_load_n(&sync_state, __ATOMIC_ACQUIRE), want;
		uint64_t t, t_in;
		if (sel <= 0 || sel >= SYNC_MODES) {	/* PIONEER */
			if (st == SYNC_ON) {
				__atomic_store_n(&sync_state, SYNC_OFF, __ATOMIC_RELEASE);
				note("sync: off, Pioneer's refresh wait");
			} else if (st == SYNC_REQ) {
				want = SYNC_REQ;
				__atomic_compare_exchange_n(&sync_state, &want, SYNC_OFF, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
				continue;	/* gui_task may have switched to SYNC_ON meanwhile: look again */
			}
			if (rt_on) {
				pthread_setschedparam(pthread_self(), SCHED_OTHER, &other);
				rt_on = 0;
				__atomic_store_n(&gp_sync_now, 0, __ATOMIC_RELEASE);
				gp_ui_set(0);	/* SCREEN SYNC off: gui_task goes back down too (gui_frame) */
			}
			prev = 0;
			sleep_ms(100);
			continue;
		}
		if (st == SYNC_OFF) {	/* learn anew */
			sync_pll.n = sync_pll.period_q8 = sync_pll.valid = 0;
			sync_publish(&sync_pll, 0);	/* no stale model from an earlier time on */
			want = SYNC_OFF;
			__atomic_compare_exchange_n(&sync_state, &want, SYNC_REQ, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
			continue;
		}
		if (st == SYNC_REQ) {	/* gui_task hands over at its next refresh wait */
			sleep_ms(5);
			continue;
		}
		if (!rt_on) {
			rt_on = pthread_setschedparam(pthread_self(), SCHED_FIFO, &rt) == 0 ? 1 : -1;
			note("sync: on, %s (%s)", SYNC_LABEL(sel), rt_on > 0 ? "real-time 30" : "real-time refused");
			__atomic_store_n(&gp_sync_now, rt_on > 0 ? rt.sched_priority : 0, __ATOMIC_RELEASE);
		}
		if (rt_on > 0) {	/* DRAW PRIORITY: above gui_task */
			if (__atomic_load_n(&gp_sync_now, __ATOMIC_RELAXED) != GP_SYNC) {
				struct sched_param q = { GP_SYNC };
				if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &q) == 0)
					__atomic_store_n(&gp_sync_now, GP_SYNC, __ATOMIC_RELEASE);
			}
			gp_ui_set(1);
		}
		if (prev) {	/* sleep until SYNC_WIN_US before the next expected refresh */
			uint64_t a = sync_pll.period_q8 ? sync_pll.anchor : prev;
			uint32_t pq = sync_pll.period_q8 ? sync_pll.period_q8 : SYNC_PERIOD_NOMINAL_Q8;
			t = now_us();
			sleep_until_us(sync_next(t + SYNC_WIN_US, a, pq, 0) - SYNC_WIN_US);
		}
		t_in = now_us();
		if (real_ioctl(fd, FBIO_WAITFORVSYNC_, &zero) != 0) {
			err_last = errno;
			err_total++;
			if (++errs >= 5 || err_total >= 50) break;
			prev = 0;
			sleep_ms(20);	/* never spin */
			continue;
		}
		t = now_us();
		errs = 0;
		if (t - t_in < 200) {
			if (++fast >= 20) break;	/* returns without waiting: stop rather than spin at real-time */
		} else {
			fast = 0;
		}
		prev = t;
		vs_pll_add2(&sync_pll, t);
		sync_publish(&sync_pll, t);
	}
	__atomic_store_n(&sync_state, SYNC_OFF, __ATOMIC_RELEASE);
	if (rt_on) pthread_setschedparam(pthread_self(), SCHED_OTHER, &other);
	note("sync: stopped (%d errors, last errno %d, %d fast returns), Pioneer's refresh wait from now on", err_total,
	     err_last, fast);
	real_close(fd);
	return NULL;
}

/* Called by gui_task (real-time, core 0) after every frame, from the sequence at GUI_CAVE: returns the sleep in ms
 * (0 = draw the next frame at once). No locks, no logging. */
static uint32_t gui_frame(uint32_t dt)
{
	static int prev_late;
	t_gui = 1;	/* for the ioctl wrapper: this thread's refresh waits are SCREEN SYNC's */
	{
		uint32_t sl = gui_sleep_ms(dt, gui_period, &prev_late);
		if (__atomic_load_n(&sync_state, __ATOMIC_ACQUIRE) == SYNC_ON) sl = 0;	/* FRAME LOCK: the wait paces */
		{	/* DRAW PRIORITY: up only while xdjmod_sync runs above, else back to what rbp gave */
			static int base_pol = -1;
			static struct sched_param base;
			int want;
			if (base_pol < 0) {
				base_pol = sched_getscheduler(0);
				if (base_pol < 0 || sched_getparam(0, &base) != 0) base_pol = -2;
				else __atomic_store_n(&gp_gui_now, base.sched_priority, __ATOMIC_RELAXED);
			}
			want = __atomic_load_n(&gp_sync_now, __ATOMIC_ACQUIRE) > GP_GUI &&
			       __atomic_load_n(&sync_state, __ATOMIC_ACQUIRE) == SYNC_ON ? GP_GUI : base.sched_priority;
			if (base_pol >= 0 && want != __atomic_load_n(&gp_gui_now, __ATOMIC_RELAXED)) {
				struct sched_param q = { want };
				if (pthread_setschedparam(pthread_self(), want == GP_GUI ? SCHED_RR : base_pol,
							  want == GP_GUI ? &q : &base) == 0)
					__atomic_store_n(&gp_gui_now, want, __ATOMIC_RELAXED);
			}
		}
		fk_frame_t = fk_last_ref > FK_POS_BACK_US ? fk_last_ref - FK_POS_BACK_US : 0;
		return sl;
	}
}

static void gui_install(void)
{
	uint32_t cave[GUI_CAVE_WORDS], b;
	unsigned i;
	if (rd32(GUI_SITE) != gui_site_orig[0] || rd32(GUI_SITE + 4) != gui_site_orig[1]) {
		boot_note("display: unexpected code at %x, not installed", GUI_SITE);
		return;
	}
	for (i = 0; i < GUI_CAVE_WORDS; i++)
		if (rd32(GUI_CAVE + 4 * i) != gui_cave_orig[i]) {
			boot_note("display: unexpected code at %x, not installed", GUI_CAVE + 4 * i);
			return;
		}
	gui_cave_build(cave, (uint32_t)(uintptr_t)gui_frame);	/* bit 0 set if Thumb: blx switches */
	b = arm_b(GUI_SITE, GUI_CAVE);
	if (!code_write(GUI_CAVE, cave, GUI_CAVE_WORDS) || !code_write(GUI_SITE, &b, 1)) {
		boot_note("display: code not writable (errno %d)", errno);
		return;
	}
	gui_ok = 1;
	boot_note("display: frame rate switchable, %s fps", xdj_fps_name[fps_sel]);
}

/* ---- Waveform position at draw time (xdjmod_core.h: POS_*, COL_*) ----
 * pos_copy runs in Ui_CycleTask, pos_hook in gui_task. The tracks run in both settings, so the minute lines compare
 * Pioneer's steps with SMOOTH's either way; only SMOOTH writes the column. */
static struct pos_ring pos_ring;
static struct pos_trk pos_trk[2];		/* gui_task only, as are the next four */
static struct pos_delay pos_delay;
static uint32_t pos_next;
static uint64_t pos_last_copy;

static struct pos_ring sl_ring;			/* the slip positions, stamped like the snapshot's */
static struct pos_trk sl_trk[2];		/* gui_task only, as are the next two */
static uint32_t sl_next;
static uint64_t sl_tau[2];			/* the display time pos_hook drew each deck's top half for */
static uint32_t sl_slip_v(int d, uint32_t snap)
{
	uint32_t o = __atomic_load_n(&sl_obj[d], __ATOMIC_ACQUIRE);
	return o ? sl_sample(rd32(o + SL_O_FLAGS), rd32(o + SL_O_SLIP), snap) : snap;
}

static void *pos_copy(void *dst, const void *src, size_t n)
{
	memcpy(dst, src, n);
	if ((uintptr_t)dst == POS_DECKS && n == POS_SNAP_LEN) {
		uint64_t t = now_us();
		pos_ring_put(&pos_ring, t, rd32(POS_DECKS + POS_MS), rd32(POS_DECKS + POS_DECK_STEP + POS_MS));
		pos_ring_put(&sl_ring, t, sl_slip_v(0, rd32(POS_DECKS + POS_MS)), sl_slip_v(1, rd32(POS_DECKS + POS_DECK_STEP + POS_MS)));
	}
	return dst;
}

/* WAVEFORM SCALE (xdjmod_core.h: TS_*), gui_task, right after rbp's COL_FN for this deck: with TEMPO, the zoom for
 * the deck's speed and both columns for it, as COL_FN would have written them for that zoom. TRACK: rbp's frame. */
static int ts_ptr(uint32_t a) { return a >= 0x01000000u && a < 0x80000000u && !(a & 3u); }
static void ts_apply(uint32_t deck)
{
	uint32_t wv = WV_BASE + WV_STEP * deck, snap = POS_DECKS + POS_DECK_STEP * deck, lvl, base, count, eng, pls, pl, t;
	float spd = 1.0f, zoom;
	if (!ts_ok || !__atomic_load_n(&ts_mode, __ATOMIC_RELAXED)) {
		ts_tick = TS_TICK_STOCK;
		return;
	}
	lvl = rd32(TS_LEVEL);
	base = ts_base100(lvl);		/* = rbp's table (ts_install checked it), 100 above level 3 */
	eng = rd32(CD_ENGINE);
	if (ts_ptr(eng) && ts_ptr(pls = rd32(eng + CD_PE_PLAYERS)) && ts_ptr(pl = rd32(pls + 4u * deck)) &&
	    ts_ptr(t = rd32(pl + TS_PL_TEMPO)))
		spd = ts_speed(*(volatile const float *)(uintptr_t)(t + TS_T_FRAC),
			       *(volatile const uint8_t *)(uintptr_t)(t + TS_T_OWN),
			       *(volatile const uint8_t *)(uintptr_t)(t + TS_T_SYNC),
			       *(volatile const float *)(uintptr_t)(t + TS_T_SYNCT),
			       0.0f);
	zoom = (float)base / 100.0f * spd;
	zoom *= wx_factor(__atomic_load_n(&wx_pq8, __ATOMIC_RELAXED));
	count = rd32(rd32(rd32(wv + 4)));
	*(volatile float *)(uintptr_t)(wv + 0x18) = zoom;
	*(volatile uint32_t *)(uintptr_t)(wv + 0xc) = pos_col(rd32(snap + POS_MS), count, zoom);
	*(volatile uint32_t *)(uintptr_t)(wv + 0x10) = pos_col(rd32(snap + TS_POS_END), count, zoom);
	ts_tick = ts_tick_for(base);
}

/* The tick sequence (constructor, after pos_install): without it TEMPO stays off (the ticks would vanish). */
static void ts_install(void)
{
	uint32_t w[TS_CAVE_WORDS], b;
	unsigned i;
	if (!pos_ok) return;
	if (rd32(TS_SITE) != TS_SITE_ORIG) {
		boot_note("tscale: unexpected code at %x, not installed", TS_SITE);
		return;
	}
	for (i = 0; i < TS_LEVELS; i++)
		if (rd32(TS_TABLE + 4 * i) != ts_table_orig[i]) {
			boot_note("tscale: unexpected zoom table at %x, not installed", TS_TABLE + 4 * i);
			return;
		}
	for (i = 0; i < TS_CAVE_WORDS; i++)
		if (rd32(TS_CAVE + 4 * i) != ts_cave_orig[i]) {
			boot_note("tscale: unexpected word at %x, not installed", TS_CAVE + 4 * i);
			return;
		}
	ts_cave_build(w, (uint32_t)(uintptr_t)&ts_tick);
	b = arm_b(TS_SITE, TS_CAVE);
	if (!code_write(TS_CAVE, w, TS_CAVE_WORDS) || !code_write(TS_SITE, &b, 1)) {
		boot_note("tscale: code not writable (errno %d)", errno);
		return;
	}
	ts_ok = 1;
	boot_note("tscale: switchable, %s", ts_mode ? "TEMPO" : "TRACK");
	boot_note("ovloop: OVERVIEW LOOP %s", ovl_sel ? "SHOW" : "OFF");
}

/* gui_task: take the new snapshot copies from the ring: the copy interval (for the delay), each deck's positions. */
static void pos_take(void)
{
	struct pos_sample s;
	uint32_t lost = 0;
	int r, k;
	while ((r = pos_ring_get(&pos_ring, &pos_next, &s, &lost))) {
		if (r == 1 && pos_last_copy && s.t > pos_last_copy)
			pos_delay_interval(&pos_delay, s.t - pos_last_copy > 0xffffffffu ? 0xffffffffu :
							(uint32_t)(s.t - pos_last_copy));
		pos_last_copy = s.t;
		for (k = 0; k < 2; k++) pos_feed(&pos_trk[k], s.t, s.ms[k]);
	}
}

static void pos_hook(uint32_t deck)
{
	uint32_t wv = WV_BASE + WV_STEP * deck, count, mine;
	uint64_t t;
	double x;
	float zoom;
	int first = 0;
	((void (*)(uint32_t))(uintptr_t)COL_FN)(deck);
	if (deck > 1) return;
	tk_act[deck] = 0;
	ts_apply(deck);
	t = now_us();
	if (fk_frame_t && fk_frame_t < t) t = fk_frame_t;	/* the frame's time for both decks */
	pos_take();
	t -= pos_delay_step(&pos_delay);	/* the display time: now - delay (slewed every waveform, as below) */
	if (!fk_tc_ok[deck]) {	/* the first call of this frame */
		fk_tc_ok[deck] = 1;
		first = 1;
	}
	sl_tau[deck] = t;
	if (!scroll_sel) return;
	count = rd32(rd32(rd32(wv + 4)));
	zoom = *(volatile const float *)(uintptr_t)(wv + 0x18);
	if (zoom > 0 && pos_at(&pos_trk[deck], t, &x)) {
		if (ts_ok && __atomic_load_n(&ts_mode, __ATOMIC_RELAXED))
			mine = wx_hyst4(&wx_hy[deck][!first], pos_colf(x, count, zoom), pos_col(1e12, count, zoom),
					WX_EDGE,
					100.0 / (double)ts_base100(rd32(TS_LEVEL)),
					(gui_period >= 50 ? 7.5 : 5.0) * 100.0 / (double)ts_base100(rd32(TS_LEVEL)));
		else
			mine = pos_col(x, count, zoom);
		if (mine != rd32(wv + 0xc)) *(volatile uint32_t *)(uintptr_t)(wv + 0xc) = mine;
		if (ts_ok && __atomic_load_n(&ts_mode, __ATOMIC_RELAXED))
			tk_prepare(deck, !first, count, zoom, pos_colf(x, count, zoom));
	}
}

static void pos_install(void)
{
	uint32_t cave[POS_CAVE_WORDS], b[3];
	unsigned i;
	if (!gui_ok) return;	/* needs the frame-rate sequence */
	if (rd32(POS_SITE) != POS_SITE_ORIG || rd32(COL_SITE0) != COL_SITE0_ORIG || rd32(COL_SITE1) != COL_SITE1_ORIG) {
		boot_note("scroll: unexpected code at %x/%x/%x, not installed", POS_SITE, COL_SITE0, COL_SITE1);
		return;
	}
	for (i = 0; i < POS_CAVE_WORDS; i++)
		if (rd32(POS_CAVE + 4 * i) != pos_cave_orig[i]) {
			boot_note("scroll: unexpected code at %x, not installed", POS_CAVE + 4 * i);
			return;
		}
	pos_cave_build(cave, (uint32_t)(uintptr_t)pos_copy, (uint32_t)(uintptr_t)pos_hook);
	b[0] = arm_bl(POS_SITE, POS_CAVE);
	b[1] = arm_bl(COL_SITE0, POS_CAVE + 8);
	b[2] = arm_bl(COL_SITE1, POS_CAVE + 8);
	if (!code_write(POS_CAVE, cave, POS_CAVE_WORDS) || !code_write(POS_SITE, &b[0], 1) ||
	    !code_write(COL_SITE0, &b[1], 1) || !code_write(COL_SITE1, &b[2], 1)) {
		boot_note("scroll: code not writable (errno %d)", errno);
		return;
	}
	pos_ok = 1;
	boot_note("scroll: switchable, %s", scroll_sel ? "smooth" : "original");
}

/* SPLIT WAVEFORM IN SLIP (xdjmod_core.h: SL_*). */
typedef void sl_tick_fn(uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom, float zoom2,
			uint16_t *state) WAVE_PCS;
typedef void sl_mark_fn(uint32_t deck, uint32_t col, uint32_t start, uint32_t end);
typedef void sl_strip_fn(uint32_t deck);

/* sl_thread, every 100 ms: keep both decks' ui::tPlayerStatEx; while they're missing, look for them on the heap
 * by their vtable (at most every 2 s, at most 32 MB; they sit ~1 MB in, made at startup): the first two, SL_PAIR
 * apart, deck 1 first (+4 is not the deck number). */
static void sl_find(void)
{
	static uint64_t last;
	static uint32_t tries;
	uint32_t a, top, first = 0;
	uint64_t t;
	if (sl_obj[0] && rd32(sl_obj[0]) == SL_VT && rd32(sl_obj[1]) == SL_VT) return;
	__atomic_store_n(&sl_obj[0], 0, __ATOMIC_RELEASE);
	__atomic_store_n(&sl_obj[1], 0, __ATOMIC_RELEASE);
	if (!sl_ok) return;
	t = now_us();
	if (last && t - last < 2000000) return;
	last = t;
	top = (uint32_t)(uintptr_t)sbrk(0);
	if (top > SL_HEAP0 + (32u << 20)) top = SL_HEAP0 + (32u << 20);
	for (a = SL_HEAP0; a + SL_O_SLIP + 4 <= top; a += 4)
		if (rd32(a) == SL_VT) {
			if (!first) {
				first = a;
				continue;
			}
			if (a == first + SL_PAIR) {
				__atomic_store_n(&sl_obj[1], a, __ATOMIC_RELEASE);
				__atomic_store_n(&sl_obj[0], first, __ATOMIC_RELEASE);
				return;
			}
			break;
		}
	if (tries++ < 3) note("slip: deck status not found (first %x, heap end %x)", first, top);
}

/* gui_task, in place of rbp's 0x1cb3c4(deck) right after the mirror: while the deck is split, the slip half on top
 * (the top keeps running, the bottom follows what you do). rbp has already drawn the play position and mirrored it
 * into the bottom half; the top rows and the top marker strip are drawn again from the slip position with rbp's own
 * column routines, the bottom marker strip is kept as rbp made it. */
static uint16_t sl_strip[SL_STRIP_ROWS * WAVE_W];
static struct sl_hist sl_h[2];			/* gui_task only, as is sl_last */
static uint64_t sl_last[2];
static void sl_after(uint32_t deck)
{
	uint32_t o, wv, count, pc, pp, ec, c0, c1, off, col, start, end, canvas, g44, k, p, slip, s_top, s_bot;
	uint16_t st = 0;
	float zoom, zoom2;
	double x;
	uint64_t tau;
	int flag;
	struct pos_sample smp;
	uint32_t lost = 0;
	while (pos_ring_get(&sl_ring, &sl_next, &smp, &lost))
		for (k = 0; k < 2; k++) {
			sl_hist_put(&sl_h[k], smp.t, (smp.ms[k] & SL_SPLIT_BIT) != 0);
			pos_feed(&sl_trk[k], smp.t, smp.ms[k] & ~SL_SPLIT_BIT);
		}
	if (deck > 1 || !__atomic_load_n(&sl_sel, __ATOMIC_RELAXED) || !(o = __atomic_load_n(&sl_obj[deck], __ATOMIC_ACQUIRE)) ||
	    rd32(o + SL_O_LEN) != rd32(POS_DECKS + POS_DECK_STEP * deck + TS_POS_END))
		goto strips;
	tau = sl_tau[deck];
	flag = sl_hist_at(&sl_h[deck], tau);
	if (flag) sl_last[deck] = tau;
	wv = WV_BASE + WV_STEP * deck;
	p = rd32(wv + 4);
	count = p ? rd32(rd32(p)) : 0;
	canvas = rd32(WAVE_CTX + 0x40);
	zoom = *(volatile const float *)(uintptr_t)(wv + 0x18);
	zoom2 = *(volatile const float *)(uintptr_t)(WV_BASE + WV_STEP * (deck ^ 1) + 0x18);
	if (!count || !canvas || !(zoom > 0.0f)) goto strips;
	slip = rd32(o + SL_O_SLIP);
	if (!pos_at(&sl_trk[deck], tau, &x)) x = slip;
	pc = pos_col(x, count, zoom);
	pp = rd32(wv + 0xc);
	if (!sl_show(flag, sl_last[deck], tau, pc, pp)) goto strips;
	ec = rd32(wv + 0x10);
	sl_range(pc, ec, &c0, &c1, &off);
	s_top = rd32(WAVE_CTX + SL_STRIP_TOP + 4 * deck);
	s_bot = rd32(WAVE_CTX + SL_STRIP_BOT + 4 * deck);
	if (s_bot) memcpy(sl_strip, (void *)(uintptr_t)s_bot, sizeof sl_strip);
	if (s_top) memset((void *)(uintptr_t)s_top, 0, sizeof sl_strip);
	memset((void *)(uintptr_t)(canvas + 2u * WAVE_W * WAVE_DECK_ROWS * deck), 0, 2u * WAVE_W * SL_ROWS);
	g44 = rd32(WAVE_CTX + SL_G44);
	for (col = c0; col < c1; col++) {
		sl_entries(col, off, zoom, &start, &end);
		((wave_col_fn *)(uintptr_t)WAVE_SITE)(deck, col, start, end, zoom);
		((sl_tick_fn *)(uintptr_t)SL_TICKS)(deck, col, start, end, zoom, zoom2, &st);
		p = rd32(WAVE_CTX + 4 + WV_STEP * deck);
		if (p && rd32(rd32(p + 4)) && start != end && col > 3 && end != rd32(WAVE_CTX + 0x14 + WV_STEP * deck))
			((sl_mark_fn *)(uintptr_t)SL_MARKS)(deck, col, start, end);
	}
	*(volatile uint32_t *)(uintptr_t)(WAVE_CTX + SL_G44) = g44;
	if (s_bot) memcpy((void *)(uintptr_t)s_bot, sl_strip, sizeof sl_strip);
strips:
	((sl_strip_fn *)(uintptr_t)SL_STRIPS)(deck);
}


/* The veneer and both bl's (constructor, after pos_install: it needs the display time and the stamped copies). */
static void sl_install(void)
{
	uint32_t cave[SL_CAVE_WORDS], b[2];
	unsigned i;
	if (!pos_ok) return;
	if (rd32(SL_SITE0) != SL_SITE0_ORIG || rd32(SL_SITE1) != SL_SITE1_ORIG || rd32(SL_STRIPS) != 0xe59f2088u) {
		boot_note("slip: unexpected code at %x/%x, not installed", SL_SITE0, SL_SITE1);
		return;
	}
	for (i = 0; i < SL_CAVE_WORDS; i++)
		if (rd32(SL_CAVE + 4 * i) != sl_cave_orig[i]) {
			boot_note("slip: unexpected word at %x, not installed", SL_CAVE + 4 * i);
			return;
		}
	sl_cave_build(cave, (uint32_t)(uintptr_t)sl_after);
	b[0] = arm_bl(SL_SITE0, SL_CAVE);
	b[1] = arm_bl(SL_SITE1, SL_CAVE);
	if (!code_write(SL_CAVE, cave, SL_CAVE_WORDS) || !code_write(SL_SITE0, &b[0], 1) || !code_write(SL_SITE1, &b[1], 1)) {
		boot_note("slip: code not writable (errno %d)", errno);
		return;
	}
	sl_ok = 1;
	boot_note("slip: SLIP WAVEFORM %s", sl_sel ? "SPLIT" : "ORIGINAL");
}

static int hx_ok;
/* ---- Browser preview (xdjmod_core.h: pdb_*, pv_*) ----
 * Hold TAG TRACK for PV_HOLD_US while the browser or TAG LIST shows: the highlighted track plays in the headphones from
 * its start; the browse knob skips PV_SKIP_S per step while held; letting go stops it. A shorter press is handed to
 * rbp at the release (it tags, just later). If the row under the cursor isn't a track of a stick (title check against
 * its export.pdb), nothing plays and the press goes to rbp at the release. Elsewhere TAG TRACK passes untouched.
 * Threads: pv_key on rbp's UI thread (never I/O, only compare-and-swap); pv_thread (core 0, nice 19): hold timer,
 * lookup, rbp's own reader (a common::AbstractReader on a path, stream kind 2, as the cue worker), ring fill; pv_audio
 * in rbp's audio thread after the headphone path (hx_mix): adds the ring at HP LEVEL (HeadPhone +0x40) to the final
 * headphone signal like a third cued deck. hw:0,1 only: master and booth never see it. */
#define PV_KEY_HOLD PV_KEY_TAG
#define PV_KEY_SLOT 0x426cd8u	/* ui::KeyManager vtable 0x426cd0, slot 2: sendKey(this, code, action, instance, a, b, c) */
#define PV_KEY_ORIG 0x2a47c0u
#define PV_CHUNK 4096u
#define PV_PREFILL 8192u
typedef uint32_t (*pv_send_t)(void *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
static int pv_ok;
static volatile int pv_on = 1;
static volatile int pv_state = PV_IDLE;
static volatile uint32_t pv_held;
static volatile int pv_skip;
static void *volatile pv_kself;			/* the KeyManager, from the first key seen */
static volatile uint32_t pv_ka, pv_kb, pv_kc;	/* the held press's arguments, for the replay */
static volatile uint64_t pv_t0;
static volatile int pv_play;
static volatile int pv_quiet = 1;
static volatile float pv_k = 1.0f;		/* calibration (pvgain=) */
static float pv_g;				/* audio thread only */
static float pv_ringbuf[2 * PV_RING];
static struct pv_ring pv_q = { pv_ringbuf, 0, 0 };
static float pv_chunk[2 * PV_CHUNK];
static pthread_mutex_t pv_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t pv_cv = PTHREAD_COND_INITIALIZER;

static uint32_t pv_send(void *self, uint32_t code, uint32_t act, uint32_t inst, uint32_t a, uint32_t b, uint32_t c)
{
	return ((pv_send_t)(uintptr_t)PV_KEY_ORIG)(self, code, act, inst, a, b, c);
}

static void pv_wake(void) { pthread_cond_signal(&pv_cv); }

/* rbp's own test in sendKey: [this+4]'s vfunc 0xc says whether this is the UI thread (then it dispatches) */
static int pv_ui_thread(void *self)
{
	void *q = *(void *volatile *)((char *)self + 4);
	if (!q) return 1;	/* rbp would take its error path: leave it alone */
	return ((int (*)(void *))(uintptr_t)(*(uint32_t **)q)[3])(q) != 0;
}

/* The panel's keys reach sendKey on the UI thread directly, so the decision is made there, where every key arrives
 * exactly once (posted ones when they're dispatched); a tap the preview thread replays carries pv_bypass. */
static volatile int pv_bypass;

/* BROWSE lit in rbp's latest LED frame = the browser shows (not TAG LIST, INFO, MENU, the deck screen) */
static int pv_browsing(void)
{
	return led_have && (__atomic_load_n(&led_rbp[PV_LED_BROWSE_BYTE], __ATOMIC_RELAXED) &
			    (PV_LED_BROWSE_BIT | PV_LED_TAGLIST_BIT)) != 0;	/* TAG LIST too */
}

static uint32_t pv_key(void *self, uint32_t code, uint32_t act, uint32_t inst, uint32_t a, uint32_t b, uint32_t c)
{
	int d;
	if (!pv_kself) pv_kself = self;
	if (code != PV_KEY_HOLD && code != PV_KEY_ROT) return pv_send(self, code, act, inst, a, b, c);
	if (!pv_ui_thread(self)) return pv_send(self, code, act, inst, a, b, c);	/* posted: decided when the UI thread dispatches it */
	if (!__atomic_load_n(&pv_on, __ATOMIC_RELAXED)) return pv_send(self, code, act, inst, a, b, c);
	if (code == PV_KEY_HOLD && __atomic_load_n(&pv_bypass, __ATOMIC_ACQUIRE) > 0) {	/* a tap the preview thread replays */
		__atomic_fetch_sub(&pv_bypass, 1, __ATOMIC_ACQ_REL);
		return pv_send(self, code, act, inst, a, b, c);
	}
	d = pv_key_decide_tag(&pv_state, &pv_held, &pv_skip, code, act, inst, (int32_t)a, pv_browsing());
	if (d == PV_SWALLOW) {
		if (code == PV_KEY_HOLD && act == PV_ACT_PRESS) {
			pv_ka = a;
			pv_kb = b;
			pv_kc = c;
			__atomic_store_n(&pv_t0, now_us(), __ATOMIC_RELEASE);
		}
		pv_wake();
		return 0;
	}
	if (d == PV_REPLAY) {	/* on the UI thread the original dispatches at once, without coming back here */
		pv_send(self, code, PV_ACT_PRESS, inst, pv_ka, pv_kb, pv_kc);
		return pv_send(self, code, act, inst, a, b, c);
	}
	return pv_send(self, code, act, inst, a, b, c);
}

/* PREVIEW CUE LEVEL. pv_ref = the gain against HP LEVEL that sounds like a track cued with TRIM at 12 o'clock; the
 * Utility step adds its dB. OFF = no preview at all. The value
 * comes from comparing both on the XDJ-RX: the same file, the same HP LEVEL, HP MIX at the centre. */
static const float pv_ref = 1.6942f;		/* +4.6 dB against HP LEVEL x HP MIX cue gain */
static void pv_level_apply(void)
{
	int sel = __atomic_load_n(&pv_sel, __ATOMIC_RELAXED);
	pv_k = pv_ref * powf(10.0f, (float)pv_level_db(sel) / 20.0f);
	__atomic_store_n(&pv_on, sel > 0, __ATOMIC_RELAXED);
}

/* audio thread, after rbp's headphone path */
static void pv_audio(void *hp, int n, float *out)
{
	int play = __atomic_load_n(&pv_play, __ATOMIC_ACQUIRE), sel, split;
	float a;
	if (!play && pv_g <= 0.0f) {
		if (!pv_quiet) __atomic_store_n(&pv_quiet, 1, __ATOMIC_RELEASE);
		return;
	}
	if (n <= 0) return;
	a = *(volatile float *)((char *)hp + 0x40);	/* HEADPHONES LEVEL, rbp's own smoothed gain (research-findings 8d) */
	if (!(a >= 0.0f && a <= 16.0f)) a = 0.0f;
	sel = (uintptr_t)hp == hp_obj ? hp_mode : HP_NORMAL;
	split = sel == HP_SPLIT || sel == HP_SPLIT_STEREO;
	{	/* like a cued channel: x the HP MIX cue gain C, and in split the left ear gets L+R (rbp's split path) */
		float c = *(volatile float *)((char *)hp + HX_C_VAL);
		if (!(c >= 0.0f && c <= 2.0f)) c = 0.0f;
		a *= c;
		if (split) a *= 2.0f;	/* pv_mix_block's split mono is (L+R)/2 */
	}
	{
		uint32_t under = 0;
		if (pv_mix_block_add(&pv_q, out, (unsigned)n, play, &pv_g, a * pv_k, split, &under))
			__atomic_store_n(&pv_quiet, 1, __ATOMIC_RELEASE);
	}
}

/* ---- the preview thread ---- */
static int pv_word(void *ctx, uint32_t a, uint32_t *v) { (void)ctx; return a >= 0x10000u && mem_read(a, v, 4); }
static int pv_pread(void *ctx, uint32_t off, void *buf, uint32_t n)
{
	return pread(*(int *)ctx, buf, n, (off_t)off) == (ssize_t)n;
}

/* the stick behind USB<inst>: the first entry of /media/usb<inst> that has PIONEER/rekordbox/export.pdb */
static int pv_root(uint32_t inst, char *root, size_t n)
{
	char base[32], p[320];
	DIR *d;
	struct dirent *e;
	struct stat st;
	int ok = 0;
	snprintf(base, sizeof base, "/media/usb%u", inst);
	d = opendir(base);
	if (!d) return 0;
	while (!ok && (e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.') continue;
		snprintf(p, sizeof p, "%s/%s/PIONEER/rekordbox/export.pdb", base, e->d_name);
		if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) {
			snprintf(root, n, "%s/%s", base, e->d_name);
			ok = 1;
		}
	}
	closedir(d);
	return ok;
}

struct pv_track { char root[160], path[700]; uint32_t id, inst; struct pv_row row; };
static uint8_t pv_page[PDB_MAX_PAGE];

/* The highlighted row of USB<inst> as a file. 1 = t filled; 0 = nothing to play (logged). */
/* TAG LIST showing: its own window (xdjmod_core.h pv_tl_row); else the browser's */
static int pv_row_get(struct pv_row *r, const char **why)
{
	uint8_t b = led_have ? __atomic_load_n(&led_rbp[PV_LED_BROWSE_BYTE], __ATOMIC_RELAXED) : 0;
	if ((b & PV_LED_TAGLIST_BIT) && !(b & PV_LED_BROWSE_BIT)) return pv_tl_row(pv_word, NULL, r, why);
	return pv_row_at_cursor(pv_word, NULL, r, why);
}
#define PV_ROW_GET(r, why) pv_row_get(r, why)

static int pv_lookup(uint32_t inst, struct pv_track *t)
{
	static struct pdb_track pt;
	uint16_t text[PDB_TITLE_MAX + 1];
	uint32_t tn, pages;
	const char *why;
	int fd, rc;
	memset(t, 0, sizeof *t);
	t->inst = inst;
	if (!PV_ROW_GET(&t->row, &why)) return 0;
	memset(text, 0, sizeof text);
	if (!mem_read(t->row.rec + PV_BR_TEXT, text, 2 * PDB_TITLE_MAX)) return 0;
	for (tn = 0; tn < PDB_TITLE_MAX && text[tn]; tn++) {}
	if (!pv_root(inst, t->root, sizeof t->root)) return 0;
	snprintf(t->path, sizeof t->path, "%s/PIONEER/rekordbox/export.pdb", t->root);
	fd = real_open(t->path, O_RDONLY);
	if (fd < 0) return 0;
	rc = pdb_find_track(pv_pread, &fd, pv_page, t->row.id, &pt, &pages);
	real_close(fd);
	if (rc != 1) return 0;
	if (!pv_title_match(text, tn, pt.title, pt.title_n)) return 0;	/* not this stick's track */
	t->id = t->row.id;
	snprintf(t->path, sizeof t->path, "%s%s", t->root, pt.path);
	return 1;
}

/* TAG TRACK names no stick: the browser's device picks the first to try, the title check decides */
static int pv_lookup_tag(struct pv_track *t)
{
	struct pv_row r;
	const char *why;
	uint32_t first;
	if (!PV_ROW_GET(&r, &why)) return pv_lookup(1, t);	/* clears t, finds no row either */
	first = pv_stick_first(r.dev);
	return pv_lookup(first, t) || pv_lookup(3u - first, t);
}

struct pv_dec { void *ar; uint8_t *info; cd_read_t rd; void *obj; uint32_t len, pos; };

static void pv_close(struct pv_dec *d)
{
	if (d->ar) {
		((cd_close_t)(uintptr_t)CD_FN_CLOSE)(d->ar);
		free(d->ar);
	}
	free(d->info);
	memset(d, 0, sizeof *d);
}

static int pv_open(struct pv_dec *d, const char *path)
{
	uint32_t kind = CD_STREAM_OWN;
	void *res, *dec;
	memset(d, 0, sizeof *d);
	if (strlen(path) > 511) return 0;
	d->info = calloc(1, CD_INFO_LEN + 16);
	d->ar = calloc(1, CD_AR_SIZE);
	if (!d->info || !d->ar) { pv_close(d); return 0; }
	strcpy((char *)d->info, path);
	memcpy(d->info + CD_INFO_STREAM, &kind, 4);
	((uint32_t *)d->ar)[0] = CD_AR_VT;
	((uint32_t *)d->ar)[CD_AR_RATE / 4] = 44100;
	if (((cd_open_t)(uintptr_t)CD_FN_OPEN)(d->ar, d->info) != 0) {
		free(d->ar);	/* a failed open keeps no handle */
		d->ar = NULL;
		pv_close(d);
		return 0;
	}
	d->len = ((cd_len_t)(uintptr_t)CD_FN_LEN)(d->ar);
	res = ((cd_get_t)(uintptr_t)CD_FN_RES)(d->ar);
	dec = ((cd_get_t)(uintptr_t)CD_FN_DEC)(d->ar);
	if (!dec || d->len == 0) { pv_close(d); return 0; }
	d->rd = res ? (cd_read_t)(uintptr_t)CD_FN_RREAD : (cd_read_t)(uintptr_t)((uint32_t *)(uintptr_t)*(uint32_t *)dec)[CD_DEC_READ / 4];
	d->obj = res ? res : dec;
	return 1;
}

/* decode until the ring has less than a chunk free or the track ends; returns the frames added */
static uint32_t pv_fill(struct pv_dec *d, uint32_t want)
{
	uint32_t added = 0;
	while (d->pos < d->len && PV_RING - pv_ring_fill(&pv_q) >= PV_CHUNK && added < want) {
		uint32_t k = d->len - d->pos < PV_CHUNK ? d->len - d->pos : PV_CHUNK, w = pv_q.w, i;
		d->rd(d->obj, d->pos, pv_chunk, k);
		for (i = 0; i < k; i++) {
			uint32_t j = (w + i) & (PV_RING - 1);
			pv_ringbuf[2 * j] = pv_chunk[2 * i];
			pv_ringbuf[2 * j + 1] = pv_chunk[2 * i + 1];
		}
		__atomic_store_n(&pv_q.w, w + k, __ATOMIC_RELEASE);
		d->pos += k;
		added += k;
	}
	return added;
}

/* fade out and wait until the audio thread has left the ring; then the ring is empty and ours */
static void pv_silence(void)
{
	int i;
	__atomic_store_n(&pv_quiet, 0, __ATOMIC_RELEASE);
	__atomic_store_n(&pv_play, 0, __ATOMIC_RELEASE);
	for (i = 0; i < 100 && !__atomic_load_n(&pv_quiet, __ATOMIC_ACQUIRE); i++) {
		struct timespec ts = { 0, 2 * 1000 * 1000 };
		nanosleep(&ts, NULL);
	}
	__atomic_store_n(&pv_q.r, __atomic_load_n(&pv_q.w, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
}

static void pv_replay_tap(uint32_t inst)
{
	void *self = pv_kself;
	if (!self) return;
	__atomic_store_n(&pv_bypass, 2, __ATOMIC_RELEASE);	/* posted: the UI thread's hook lets these two through */
	inst &= 0xffu;	/* pv_held = PV_TAG_HELD | instance */
	pv_send(self, PV_KEY_HOLD, PV_ACT_PRESS, inst, pv_ka, pv_kb, pv_kc);
	pv_send(self, PV_KEY_HOLD, PV_ACT_RELEASE, inst, pv_ka, pv_kb, pv_kc);
}

static void *pv_thread(void *unused)
{
	static struct pv_track t;
	struct pv_dec d;
	cpu_set_t cpus;
	uint64_t next_check = 0;
	uint32_t inst = 0;
	(void)unused;
	memset(&d, 0, sizeof d);
	prctl(PR_SET_NAME, "xdjmod_preview", 0, 0, 0);
	setpriority(PRIO_PROCESS, (id_t)gettid_(), 19);
	CPU_ZERO(&cpus);
	CPU_SET(0, &cpus);
	sched_setaffinity(0, sizeof cpus, &cpus);
	for (;;) {
		struct timespec ts;
		int st;
		uint64_t now;
		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_nsec += 20 * 1000 * 1000;
		if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
		pthread_mutex_lock(&pv_mx);
		pthread_cond_timedwait(&pv_cv, &pv_mx, &ts);
		pthread_mutex_unlock(&pv_mx);
		now = now_us();
		st = __atomic_load_n(&pv_state, __ATOMIC_ACQUIRE);
		if (st == PV_HELD && now - __atomic_load_n(&pv_t0, __ATOMIC_ACQUIRE) >= PV_HOLD_US) {
			int held = PV_HELD, ok;
			inst = __atomic_load_n(&pv_held, __ATOMIC_ACQUIRE);
			if (!inst || !__atomic_compare_exchange_n(&pv_state, &held, PV_STARTING, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
				continue;
			ok = pv_lookup_tag(&t) && pv_open(&d, t.path);
			if (ok) {
				__atomic_store_n(&pv_skip, 0, __ATOMIC_RELEASE);
				__atomic_store_n(&pv_q.r, __atomic_load_n(&pv_q.w, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
				pv_fill(&d, PV_PREFILL);
				__atomic_store_n(&pv_quiet, 0, __ATOMIC_RELEASE);
				__atomic_store_n(&pv_play, 1, __ATOMIC_RELEASE);
				st = PV_STARTING;
				__atomic_compare_exchange_n(&pv_state, &st, PV_PLAYING, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
			} else {
				if (t.id) note("preview: %s: the reader didn't open it", t.path);
				st = PV_STARTING;
				__atomic_compare_exchange_n(&pv_state, &st, PV_FAILED, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
				st = PV_FAILED;	/* released meanwhile (the hook swallowed it): the button's own function */
				if (__atomic_load_n(&pv_held, __ATOMIC_ACQUIRE) == 0 &&
				    __atomic_compare_exchange_n(&pv_state, &st, PV_IDLE, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
					pv_replay_tap(inst);
				continue;
			}
		}
		st = __atomic_load_n(&pv_state, __ATOMIC_ACQUIRE);
		if (st != PV_PLAYING) continue;
		if (__atomic_load_n(&pv_held, __ATOMIC_ACQUIRE) == 0 || !__atomic_load_n(&pv_on, __ATOMIC_RELAXED)) {
			pv_silence();
			pv_close(&d);
			__atomic_store_n(&pv_state, PV_IDLE, __ATOMIC_RELEASE);
			continue;
		}
		if (now >= next_check) {	/* the stick still there? (USB STOP, pulled) */
			struct stat sb;
			next_check = now + 500000u;
			if (stat(t.root, &sb) != 0) {
				pv_silence();
				pv_close(&d);
				__atomic_store_n(&pv_state, PV_FAILED, __ATOMIC_RELEASE);	/* the release resets it */
				continue;
			}
		}
		{
			int steps = __atomic_exchange_n(&pv_skip, 0, __ATOMIC_ACQ_REL);
			if (steps) {
				int64_t heard = (int64_t)d.pos - (int64_t)pv_ring_fill(&pv_q), to;
				pv_silence();
				to = heard + (int64_t)steps * PV_SKIP_S * 44100;
				if (to < 0) to = 0;
				if (to > (int64_t)d.len - 44100) to = d.len > 44100u ? d.len - 44100u : 0;
				d.pos = (uint32_t)to;
				pv_fill(&d, PV_PREFILL);
				__atomic_store_n(&pv_quiet, 0, __ATOMIC_RELEASE);
				__atomic_store_n(&pv_play, 1, __ATOMIC_RELEASE);
			}
		}
		pv_fill(&d, PV_RING);
		if (d.pos >= d.len && pv_ring_fill(&pv_q) == 0 && __atomic_load_n(&pv_play, __ATOMIC_RELAXED)) {
			__atomic_store_n(&pv_play, 0, __ATOMIC_RELEASE);	/* the end: silence until the release */
		}
	}
	return NULL;
}


static void pv_install(void)
{
	uint32_t w = (uint32_t)(uintptr_t)&pv_key;
	pthread_t th;
	pthread_attr_t attr;
	if (!hx_ok) {
		boot_note("preview: no headphone hook, off");
		return;
	}
	if (rd32(PV_KEY_SLOT) != PV_KEY_ORIG) {
		boot_note("preview: unexpected word at %x (%08x), off", PV_KEY_SLOT, rd32(PV_KEY_SLOT));
		return;
	}
	pthread_attr_init(&attr);
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	if (pthread_create(&th, &attr, pv_thread, NULL) != 0) {
		pthread_attr_destroy(&attr);
		boot_note("preview: thread failed, off");
		return;
	}
	pthread_attr_destroy(&attr);
	if (!code_write(PV_KEY_SLOT, &w, 1)) {
		boot_note("preview: vtable not writable (errno %d), off", errno);
		return;
	}
	pv_ok = 1;
	pv_level_apply();
	boot_note("preview: hold TAG TRACK %u ms in the browser or TAG LIST, added like a cued deck, 0 dB = HP LEVEL x HP MIX "
		  "cue x %.3f; PREVIEW CUE LEVEL %s%d dB", PV_HOLD_US / 1000u, (double)pv_ref, pv_sel ? "" : "OFF, ",
		  pv_level_db(pv_sel));
}

/* ---- Headphone crossfade (xdjmod_core.h: HX_*) ----
 * Both of HeadPhone::process's path calls come here (audio thread). Normally this runs the path the mode word
 * asks for; for HX_FADE frames after a switch it runs both and blends, so cueing on and off doesn't click. */
typedef void (*hx_path_fn)(void *hp, int frames, float *out);
static struct hx_state hx_st = { -1, 0, 0 };
static float hx_old[2 * HX_MAXN];
static volatile unsigned hx_fades;

/* One path. In SPLIT STEREO the stereo path is master only: the cue gain C is 0 for the call (hx_c_restore). */
static void hx_path(void *hp, int stereo, int nocue, int n, float *out)
{
	float *cv, saved[2];
	int was;
	if (!stereo) {
		((hx_path_fn)(uintptr_t)HX_PATH_SP)(hp, n, out);
		return;
	}
	if (!nocue) {
		((hx_path_fn)(uintptr_t)HX_PATH_ST)(hp, n, out);
		return;
	}
	cv = (float *)((char *)hp + HX_C_VAL);
	was = *((volatile uint8_t *)hp + HX_C_DONE) != 0;
	saved[0] = cv[0];
	saved[1] = cv[1];
	cv[0] = cv[1] = 0.0f;
	((hx_path_fn)(uintptr_t)HX_PATH_ST)(hp, n, out);
	hx_c_restore(cv, saved, was, *((volatile uint8_t *)hp + HX_C_DONE) != 0);
}

static void hx_mix_rbp(void *hp, int n, float *out)
{
	unsigned char ramps[HX_RAMPS_LEN];
	int sel = (uintptr_t)hp == hp_obj ? hp_mode : -1;
	/* the cue LEDs straight from rbp's LED frame, every block (no wait for the switch thread) */
	uint8_t leds = (uint8_t)(cue_leds | (__atomic_load_n(&pv_play, __ATOMIC_ACQUIRE) ? PANEL_TX_CUE1_BIT : 0));
	int mode = sel >= 0 ? hp_mode_word(sel, leds) != 0 : *(volatile int *)((char *)hp + HP_MODE_OFF) != 0;
	int nocue = sel == HP_SPLIT_STEREO;
	if (n <= 0 || !hx_step(&hx_st, mode, (unsigned)n)) {
		hx_path(hp, mode, nocue, n, out);
		return;
	}
	if (hx_st.left == HX_FADE) hx_fades++;
	memcpy(ramps, (char *)hp + HX_RAMPS, sizeof ramps);
	hx_path(hp, !mode, nocue, n, out);
	memcpy(hx_old, out, 2 * sizeof(float) * (unsigned)n);
	memcpy((char *)hp + HX_RAMPS, ramps, sizeof ramps);
	hx_path(hp, mode, nocue, n, out);
	hx_blend(out, hx_old, (unsigned)n, &hx_st.left);
}

static void hx_mix(void *hp, int n, float *out)
{
	hx_mix_rbp(hp, n, out);
	pv_audio(hp, n, out);	/* browser preview, after rbp's whole headphone signal */
}

static void hx_install(void)
{
	uint32_t cave[HX_CAVE_WORDS], b[2];
	unsigned i;
	if (rd32(HX_SITE_ST) != HX_SITE_ST_ORIG || rd32(HX_SITE_SP) != HX_SITE_SP_ORIG) {
		boot_note("switch: unexpected code at %x/%x, no headphone crossfade", HX_SITE_ST, HX_SITE_SP);
		return;
	}
	for (i = 0; i < HX_CAVE_WORDS; i++)
		if (rd32(HX_CAVE + 4 * i) != hx_cave_orig[i]) {
			boot_note("switch: unexpected word at %x, no headphone crossfade", HX_CAVE + 4 * i);
			return;
		}
	sl_cave_build(cave, (uint32_t)(uintptr_t)hx_mix);
	b[0] = arm_bl(HX_SITE_ST, HX_CAVE);
	b[1] = arm_bl(HX_SITE_SP, HX_CAVE);
	if (!code_write(HX_CAVE, cave, HX_CAVE_WORDS) || !code_write(HX_SITE_ST, &b[0], 1) || !code_write(HX_SITE_SP, &b[1], 1)) {
		boot_note("switch: code not writable (errno %d), no headphone crossfade", errno);
		return;
	}
	hx_ok = 1;
	boot_note("switch: headphone crossfade installed (%u frames)", HX_FADE);
}

/* ---- Colour waveforms (xdjmod_core.h: WAVE_*, OV_*) ----
 * The sequence at WAVE_CAVE sends every column of the detail waveforms to wave_col (RGB) or wave_col3 (3-band)
 * while wave_fn holds its address, else straight on to Pioneer's routine (BLUE); the one at OV_CAVE does the same for
 * the overview strips with ov_fn and ov_draw / ov_draw3. The worker thread reads each ANLZ????.EXT that rbp opens (and
 * the .DAT and .2EX beside it), keeps a few tracks' colours and puts a track on a deck once the deck's buffer holds
 * exactly its PWV3 data. */
static volatile uint32_t wave_fn;		/* read by the sequence in rbp for every column */
static volatile uint32_t ov_fn;			/* read by the sequence in rbp for every overview drawn */
static int wave_ok, ov_ok;			/* sequences installed (constructor) */
static struct wave_env wave_env;
static struct wave_cache wave_cache;		/* worker only */
static pthread_mutex_t wave_lock;		/* the path queue */
#define WAVE_QUEUE 8
static char wave_q[WAVE_QUEUE][192];
static unsigned wave_qhead, wave_qtail;

/* Called by gui_task for each column in RGB / 3-band mode, with rbp's arguments (zoom in s0). */
static WAVE_PCS void wave_col(uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom)
{
	wave_col_run(&wave_env, deck, col, start, end, zoom);
}

static WAVE_PCS void wave_col3(uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom)
{
	wave_col_run3(&wave_env, deck, col, start, end, zoom);
}

/* Called by gui_task instead of 0x1f8518 in RGB / 3-band mode. */
static void ov_draw(void)
{
	ov_run(&wave_env);
}

static void ov_draw3(void)
{
	ov_run3(&wave_env);
}

/* LOOP ON OVERVIEW: the strip as before (RGB / 3-band by the library, BLUE by Pioneer's routine), then the deck's
 * current loop marked into it (xdjmod_core.h: ovl_cols, ovl_paint). gui_task, every pass of a deck with an overview. */
static void ov_loop_draw(void)
{
	uint32_t d = rd32(OV_VIEW), x0, x1, s, pitch = 0, rec;
	uint16_t bg, line;
	void *px = NULL;
	if (wave_mode == WAVE_RGB) ov_draw();
	else if (wave_mode == WAVE_3BAND) ov_draw3();
	else wave_env.ov_orig();
	if (d > 1 || !__atomic_load_n(&ovl_sel, __ATOMIC_RELAXED)) return;
	rec = OVL_REC + OVL_STEP * d;
	{
		uint32_t w[4 * OVL_RECS], i;
		int k;
		for (i = 0; i < 4 * OVL_RECS; i++) w[i] = rd32(rec + 4 * i);
		if ((k = ovl_pick(w, OVL_RECS)) < 0) return;
		rec += 16u * (uint32_t)k;
	}
	if (!ovl_cols(rd32(rec) >> 24, rd32(rec + 4), rd32(rec + 8), rd32(POS_DECKS + POS_DECK_STEP * d + 0x60), &x0, &x1,
		      &bg, &line))
		return;
	ovl_centre(&x0, &x1);
	s = rd32(OV_VIEW + 0x10 + 4 * d);
	if (s && wave_env.ov_lock(s, &px, &pitch) == 0) {
		if (px) ovl_paint(px, pitch >> 1, x0, x1, bg, line);
		wave_env.ov_unlock(s);
	}
}

static void wave_set(int mode)
{
	wave_mode = mode;
	__atomic_store_n(&wave_fn, mode == WAVE_RGB ? (uint32_t)(uintptr_t)wave_col :
				   mode == WAVE_3BAND ? (uint32_t)(uintptr_t)wave_col3 : 0u, __ATOMIC_RELEASE);
	__atomic_store_n(&ov_fn, (uint32_t)(uintptr_t)ov_loop_draw, __ATOMIC_RELEASE);	/* every mode: it dispatches */
}

/* rbp opened a file (any thread): queue it if it is a track's analysis file with the detail waveforms. */
static void wave_opened(const char *path)
{
	const char *b;
	size_t n;
	if (!wave_ok || !path) return;
	n = strlen(path);
	if (n < 12 || n >= sizeof wave_q[0]) return;
	b = path + n - 12;	/* ANLZnnnn.EXT */
	if ((b != path && b[-1] != '/') || strncasecmp(b, "ANLZ", 4) != 0 || strcasecmp(b + 8, ".EXT") != 0) return;
	pthread_mutex_lock(&wave_lock);
	if (wave_qtail != wave_qhead && !strcmp(wave_q[(wave_qtail - 1) % WAVE_QUEUE], path))
		;	/* opened again right away */
	else if (wave_qtail - wave_qhead < WAVE_QUEUE)
		memcpy(wave_q[wave_qtail++ % WAVE_QUEUE], path, n + 1);	/* full: dropped */
	pthread_mutex_unlock(&wave_lock);
}

/* No column call holds a track (waits up to ~10 ms; a column takes microseconds). */
static int wave_quiet(struct wave_env *e)
{
	int i;
	for (i = 0; i < 50; i++) {
		struct timespec ts = { 0, 200 * 1000 };
		if (!__atomic_load_n(&e->inflight, __ATOMIC_SEQ_CST)) return 1;
		nanosleep(&ts, NULL);
	}
	return 0;
}

/* The whole of an open analysis file (28 bytes to 4 MB: tracks up to ~2 h), malloc'd; NULL if not. */
static uint8_t *wave_file(int fd, size_t *len)
{
	off_t size = lseek(fd, 0, SEEK_END);
	uint8_t *d = NULL;
	size_t got = 0;
	if (size >= 28 && size <= (4 << 20) && lseek(fd, 0, SEEK_SET) == 0) d = malloc((size_t)size);
	while (d && got < (size_t)size) {
		ssize_t r = real_read(fd, d + got, (size_t)size - got);
		if (r <= 0) break;
		got += (size_t)r;
	}
	*len = got;
	return d;
}

/* The file beside ANLZnnnn.EXT (wave_opened) with extension ext (upper case; lower case if the path's is), or NULL. */
static uint8_t *wave_beside(const char *path, const char *ext, size_t *len)
{
	char p[sizeof wave_q[0]];
	size_t n = strlen(path), k;
	uint8_t *d;
	int fd;
	memcpy(p, path, n + 1);
	for (k = 0; k < 3; k++)
		p[n - 3 + k] = path[n - 3] == 'E' ? ext[k] : (char)(ext[k] | 0x20);	/* digits stay */
	fd = real_open(p, O_RDONLY);
	if (fd < 0) return NULL;
	d = wave_file(fd, len);
	real_close(fd);
	return d;
}

/* The tracks read so far (path and entries), newest last. rbp keeps the tracks it loaded and loads one again without
 * opening its file (e.g. with the track search buttons), also after it has left our cache,
 * so a deck that holds a track no longer cached has its file read again (wave_again). Worker only. */
#define WAVE_KNOWN 32
static struct { char path[sizeof wave_q[0]]; uint32_t n; } wave_known[WAVE_KNOWN];
static unsigned wave_nknown;
static uint32_t wave_looked[2];	/* per deck: the buffer fingerprint last looked up */

static void wave_remember(const char *path, uint32_t n)
{
	unsigned i;
	for (i = 0; i < WAVE_KNOWN && strcmp(wave_known[i].path, path) != 0; i++)
		;
	if (i == WAVE_KNOWN) i = wave_nknown++ % WAVE_KNOWN;
	snprintf(wave_known[i].path, sizeof wave_known[i].path, "%s", path);
	wave_known[i].n = n;
}

/* ---- beat jump (xdjmod_core.h bj_*) ----
 * The grid: the worker parses each track's PQTZ when it reads the .DAT (bj_grid_add, a few cached by file key) and
 * copies the grid of the track on each deck into bj_ms[deck] (bj_grid_publish), under bj_lock. rbp's key thread
 * reads it there when a pad jumps; it never touches the worker's cache, whose tracks may be freed. */
#define BJ_CACHED 8
static struct { uint32_t key, n, used; uint32_t *ms; } bj_gc[BJ_CACHED];	/* worker only */
static uint32_t bj_gc_stamp, bj_tmp[BJ_MAX_BEATS];				/* worker only */
static pthread_mutex_t bj_lock;
static uint32_t bj_ms[2][BJ_MAX_BEATS], bj_n[2];	/* (bj_lock) */
static uint32_t bj_pub_key[2];				/* worker only: the file key published per deck */
static struct bj_deck bj_dk[2];				/* rbp's key thread */
static uint8_t *volatile bj_obj[2];			/* the decks' key objects, as the hooks saw them */
static int bj_ok;
static volatile uint8_t bj_press_seq[2][4];		/* rbp's key thread counts the pad presses it took */
static struct bj_lights bj_lt[2];			/* UI thread only, read before it takes led_lock */
static uint8_t bj_led_sent[2];				/* the subpage LED state in the frames now (led_lock) */

static void bj_grid_add(uint32_t key, const uint8_t *dat, size_t len)
{
	uint32_t n = anlz_pqtz(dat, len, bj_tmp, BJ_MAX_BEATS), *m;
	int k, v = -1;
	if (!n) {
		note("beatjump: no beat grid in the .DAT");
		return;
	}
	for (k = 0; k < BJ_CACHED && v < 0; k++)
		if (bj_gc[k].ms && bj_gc[k].key == key) v = k;
	for (k = 0; k < BJ_CACHED && v < 0; k++)
		if (!bj_gc[k].ms) v = k;
	if (v < 0) {	/* the least recently used one that is on no deck */
		for (k = 0; k < BJ_CACHED; k++)
			if (bj_gc[k].key != bj_pub_key[0] && bj_gc[k].key != bj_pub_key[1] && (v < 0 || bj_gc[k].used < bj_gc[v].used))
				v = k;
		if (v < 0) return;
	}
	if (!(m = malloc((size_t)n * sizeof *m))) return;
	memcpy(m, bj_tmp, (size_t)n * sizeof *m);
	free(bj_gc[v].ms);
	bj_gc[v].ms = m;
	bj_gc[v].n = n;
	bj_gc[v].key = key;
	bj_gc[v].used = ++bj_gc_stamp;
}

/* The grid of the track now on deck d (its file key, 0 = none) goes to bj_ms[d]; checked by the worker every 50 ms. */
static void bj_grid_publish(uint32_t d, uint32_t key)
{
	int k, v = -1;
	if (key == bj_pub_key[d]) return;
	for (k = 0; k < BJ_CACHED && key; k++)
		if (bj_gc[k].ms && bj_gc[k].key == key) v = k;
	if (key && v < 0) {	/* no grid for this track: none on the deck (not the previous track's); looked up again */
		if (bj_pub_key[d]) {
			pthread_mutex_lock(&bj_lock);
			bj_n[d] = 0;
			pthread_mutex_unlock(&bj_lock);
			bj_pub_key[d] = 0;
			note("beatjump: deck %u no grid", d + 1);
		}
		return;
	}
	pthread_mutex_lock(&bj_lock);
	if (v >= 0) memcpy(bj_ms[d], bj_gc[v].ms, (size_t)bj_gc[v].n * sizeof bj_ms[d][0]);
	bj_n[d] = v >= 0 ? bj_gc[v].n : 0;
	pthread_mutex_unlock(&bj_lock);
	bj_pub_key[d] = key;
	if (v >= 0) {
		bj_gc[v].used = ++bj_gc_stamp;
		note("beatjump: deck %u grid, %u beats", d + 1, bj_gc[v].n);
	} else {
		note("beatjump: deck %u no grid", d + 1);
	}
}

static int bj_deck_of(const uint8_t *obj)
{
	uint8_t id = obj[BJ_OBJ_ID];
	return id == 1 ? 0 : id == 2 ? 1 : -1;
}

static int bj_mode(const uint8_t *obj) { return *(volatile const int32_t *)(obj + BJ_OBJ_MODE); }

static int bj_pads_held(const uint8_t *obj)
{
	return *(volatile const uint32_t *)(obj + BJ_OBJ_HELD) != (uint32_t)(uintptr_t)(obj + BJ_OBJ_HELD);
}

/* UI thread (its own state, no lock): deck d's subpage LED state at t (0 = rbp's own LEDs). The key thread's flags
 * are single bytes, read as they are: at worst one 10 ms tick late. rbp's pad mode is read through /proc/self/mem and
 * only while the subpage flag is set: this thread must never fault on rbp's object, whatever rbp does with it. */
static uint8_t bj_led_now(int d, uint64_t t)
{
	uint8_t *obj = bj_obj[d];
	int32_t mode = -1;
	int showing = bj_ok && obj && *(volatile uint8_t *)&bj_dk[d].sub &&
		      mem_read((uintptr_t)obj + BJ_OBJ_MODE, &mode, 4) && bj_showing(&bj_dk[d], mode);
	return bj_lights_step(&bj_lt[d], showing, *(volatile uint8_t *)&bj_dk[d].held, bj_press_seq[d], t);
}

/* ---- On air on the jog lights (xdjmod_core.h oa_*) ----
 * The UI thread reads rbp's mixer channels every tick while JOG LIGHT is ON AIR, through /proc/self/mem (a stale
 * pointer gives a failed read, never a fault) and only plausible values count. */
static uint8_t oa_sent;				/* the jog light state in the frames now (led_lock) */
static uint32_t oa_ch[2];			/* UI thread: the channel objects of CH1 / CH2, as last found */
static int oa_readable = -1;			/* UI thread: last result, for the notes */
static uint64_t oa_retry;			/* UI thread: when to look for the channels again */

static int oa_find(void)
{
	uint32_t eng, v[2], p[OA_MAX_CH], n, i, id;
	oa_ch[0] = oa_ch[1] = 0;
	if (!mem_read(OA_ENGINE, &eng, 4) || !eng || !mem_read(eng, v, 8) || v[1] <= v[0] || (v[1] - v[0]) & 3) return 0;
	n = (v[1] - v[0]) / 4;
	if (n > OA_MAX_CH || !mem_read(v[0], p, 4 * n)) return 0;
	for (i = 0; i < n; i++)
		if (p[i] && mem_read(p[i] + OA_CH_ID, &id, 4) && id < 2 && !oa_ch[id]) oa_ch[id] = p[i];
	return oa_ch[0] && oa_ch[1];
}

static int oa_read(int d, struct oa_channel *c)
{
	uint8_t o[OA_CH_LEN];
	uint32_t id;
	if (!oa_ch[d] || !mem_read(oa_ch[d], o, sizeof o)) return 0;
	memcpy(&id, o + OA_CH_ID, 4);
	memcpy(&c->fader, o + OA_CH_FADER, 4);
	memcpy(&c->fader_gain, o + OA_CH_FADER_GAIN, 4);
	memcpy(&c->xf_gain, o + OA_CH_XF_GAIN, 4);
	memcpy(&c->assign, o + OA_CH_XF_ASSIGN, 4);
	return id == (uint32_t)d && oa_plausible(c);
}

/* UI thread (its own state, no lock): the jog light state at this tick (0 = rbp's own). */
static uint8_t oa_led_now(uint64_t t)
{
	struct oa_channel c[2];
	unsigned on = 0;
	int d, ok;
	if (jog_mode != JOG_ONAIR) return 0;
	ok = oa_read(0, &c[0]) && oa_read(1, &c[1]);
	if (!ok && t >= oa_retry) {	/* not there (yet) or changed: look again, at most once a second */
		oa_retry = t + 1000000;
		ok = oa_find() && oa_read(0, &c[0]) && oa_read(1, &c[1]);
	}
	if (ok != oa_readable) {
		oa_readable = ok;
		note(ok ? "onair: mixer channels at %x, %x" : "onair: mixer not readable (%x, %x), jog lights stay rbp's",
		     oa_ch[0], oa_ch[1]);
	}
	if (!ok) return 0;
	for (d = 0; d < 2; d++)
		if (oa_on_air(&c[d])) on |= 1u << d;
	return oa_led_state(JOG_ONAIR, 1, on);
}

/* The jump, on rbp's key thread (as a hot cue): position (or the pending target of the last jump), the grid, rbp's
 * set-position. */
static void bj_jump(int d, int beats)
{
	uint32_t eng = rd32(BJ_ENGINE), players, pl;
	int64_t to = -1;
	int pos;
	uint32_t n;
	if (!eng) return;
	players = rd32(eng + BJ_ENG_PLAYERS);
	pl = players ? rd32(players + 4 * (uint32_t)d) : 0;
	if (!pl) return;
	pos = ((int (*)(uint32_t, uint32_t))(uintptr_t)BJ_GET_POS)(eng, (uint32_t)d);
	pthread_mutex_lock(&bj_lock);
	n = bj_n[d];
	if (n >= 2) to = bj_target(bj_ms[d], n, pos, beats);
	pthread_mutex_unlock(&bj_lock);
	if (to < 0 || to > 0x7fffffff) {
		return;
	}
	((void (*)(uint32_t, int))(uintptr_t)BJ_SET_POS)(pl, (int)to);
}

/* rbp's AUTO BEAT LOOP key handler calls this first (through the sequence at BJ_CAVE). rbp's handler always runs. */
static int bj_abl_fn(uint8_t *obj, const uint8_t *ev)
{
	int d = bj_deck_of(obj), was;
	if (d < 0) return -1;
	bj_obj[d] = obj;
	was = bj_dk[d].sub;
	bj_abl(&bj_dk[d], ev[BJ_EV_TYPE] & 15, obj[BJ_OBJ_SHIFT] != 0, bj_pads_held(obj), bj_mode(obj));
	if (bj_dk[d].sub != was) note("beatjump: deck %d subpage %s", d + 1, bj_dk[d].sub ? "on" : "off");
	return -1;
}

/* rbp's pad key handler calls this first: -1 = rbp's, 1 = the mod took it (a jump on the subpage). */
static int bj_pad_fn(uint8_t *obj, const uint8_t *ev)
{
	int d = bj_deck_of(obj), beats, r, was;
	uint32_t key = (uint32_t)ev[BJ_EV_KEY] | (uint32_t)ev[BJ_EV_KEY + 1] << 8;
	if (d < 0 || key - BJ_KEY_PAD1 > 3) return -1;
	bj_obj[d] = obj;
	was = bj_dk[d].sub;
	r = bj_pad(&bj_dk[d], (int)(key - BJ_KEY_PAD1), ev[BJ_EV_TYPE] & 15, bj_mode(obj), bj_beats[bj_set.a % BJ_SIZES],
		   bj_beats[bj_set.b % BJ_SIZES], &beats);
	if (bj_dk[d].sub != was) note("beatjump: deck %d subpage off (pad mode %d)", d + 1, bj_mode(obj));
	if (beats) {
		bj_press_seq[d][key - BJ_KEY_PAD1]++;	/* the pad lights (UI thread), even if the jump can't happen */
		bj_jump(d, beats);
	}
	return r;
}

/* In the constructor (no rbp thread yet), after the waveform worker's sequence (the grid needs it): both sites and the
 * cave checked against 2.21, the cave written, then the two branches. */
static void bj_install(void)
{
	uint32_t w[BJ_CAVE_WORDS], b;
	unsigned i;
	pthread_mutexattr_t ma;
	if (!wave_ok) {
		boot_note("beatjump: no waveform worker (no grid), not installed");
		return;
	}
	if (rd32(BJ_ABL_SITE) != BJ_ABL_ORIG || rd32(BJ_PAD_SITE) != BJ_PAD_ORIG) {
		boot_note("beatjump: unexpected key handlers, not installed");
		return;
	}
	for (i = 0; i < BJ_CAVE_WORDS; i++)
		if (rd32(BJ_CAVE + 4 * i) != bj_cave_orig[i]) {
			boot_note("beatjump: unexpected word at %x, not installed", BJ_CAVE + 4 * i);
			return;
		}
	pthread_mutexattr_init(&ma);
	pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);	/* rbp's key thread vs the worker (nice 19) */
	pthread_mutex_init(&bj_lock, &ma);
	pthread_mutexattr_destroy(&ma);
	bj_cave_build(w, (uint32_t)(uintptr_t)bj_abl_fn, (uint32_t)(uintptr_t)bj_pad_fn);
	if (!code_write(BJ_CAVE, w, BJ_CAVE_WORDS)) {
		boot_note("beatjump: code not writable (errno %d), not installed", errno);
		return;
	}
	b = arm_b(BJ_ABL_SITE, BJ_CAVE);
	if (!code_write(BJ_ABL_SITE, &b, 1)) {
		boot_note("beatjump: code not writable (errno %d), not installed", errno);
		return;
	}
	b = arm_b(BJ_PAD_SITE, BJ_CAVE + 4 * BJ_SEQ_WORDS);
	if (!code_write(BJ_PAD_SITE, &b, 1)) {	/* undo the first branch: both or neither */
		b = BJ_ABL_ORIG;
		code_write(BJ_ABL_SITE, &b, 1);
		boot_note("beatjump: code not writable (errno %d), not installed", errno);
		return;
	}
	bj_ok = 1;
	boot_note("beatjump: hooks in (A %s, B %s beats), AUTO BEAT LOOP LED flash, pad LEDs %s", bj_name[bj_set.a % BJ_SIZES],
		  bj_name[bj_set.b % BJ_SIZES], bj_pad_leds_known() == 8 ? "known" : "not known yet (rbp's)");
}

/* ---- Exact beat ticks (xdjmod_core.h: tk_*) ---- */
typedef void tk_fn(uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom, float zoom2, uint16_t *state) WAVE_PCS;

/* pos_hook, the deck's exact column colf just set (gui_task): its noise-free playhead q, the grid's beats around the
 * view (when bj_lock is free; else the last picture's), their columns. Any doubt leaves this pass to rbp's ticks. */
static void tk_prepare(uint32_t deck, int second, uint32_t count, float zoom, double colf)
{
	uint32_t p, obj, lvl, miss = 0, offs[5] = { 0 };
	const uint8_t *beats;
	double z = zoom, g, q;
	int full = 0, lock;
	if (!tk_ok || !count || !(zoom > 0.0f)) return;
	if (!(p = rd32(WV_BASE + WV_STEP * deck + 4)) || !(obj = rd32(p)) || !(beats = (const uint8_t *)(uintptr_t)rd32(obj + TK_O_BEATS)))
		return;
	lvl = rd32(TS_LEVEL);
	g = 100.0 / (double)ts_base100(lvl);
	q = tk_q_step(&tk_qs[deck][second], colf, g, (gui_period >= 50 ? 7.5 : 5.0) * g,
		      TK_TH);
	if ((lock = pthread_mutex_trylock(&bj_lock)) == 0) {
		uint32_t gn = bj_n[deck];
		uint32_t fits = 0, s = tk_bs[deck];
		tk_nb[deck] = gn >= 2 ? tk_collect2(bj_ms[deck], gn, beats, count, z, q, -TK_MARGIN, TK_W + TK_MARGIN,
						    tk_b[deck][!s], TK_MAX, &miss, &full, offs, tk_b[deck][s], tk_nb[deck],
						    &fits) : 0;
		tk_bs[deck] = !s;
		pthread_mutex_unlock(&bj_lock);
		if (gn < 2) return;
		if (miss || full) {
			tk_nb[deck] = 0;
			return;
		}
	} else if (!tk_nb[deck])
		return;
	tk_n[deck] = tk_place2(tk_b[deck][tk_bs[deck]], tk_nb[deck], beats, count, z, q, tk_px[deck], tk_ent[deck]);
	tk_cur[deck] = 0;
	tk_last[deck] = 0;
	tk_act[deck] = 1;
}

/* Both bl's of rbp's column loop (via TK_CAVE): rbp's tick routine with the beat's entry or an empty range. */
static WAVE_PCS void tk_hook(uint32_t deck, uint32_t col, uint32_t start, uint32_t end, float zoom, float zoom2, uint16_t *st)
{
	if (deck <= 1 && tk_act[deck])
		tk_range(tk_px[deck], tk_ent[deck], tk_n[deck], &tk_cur[deck], &tk_last[deck], col, &start, &end);
	((tk_fn *)(uintptr_t)SL_TICKS)(deck, col, start, end, zoom, zoom2, st);
}

/* After the exact scroll and the beat grid are in: the cave and both bl's, checked against 2.21 first. */
static void tk_install(void)
{
	uint32_t w[TK_CAVE_WORDS], b[2];
	if (!ts_ok || !bj_ok) {
		boot_note("wtick: no %s, not installed", ts_ok ? "beat grid" : "tempo scale");
		return;
	}
	if (rd32(TK_SITE0) != TK_SITE0_ORIG || rd32(TK_SITE1) != TK_SITE1_ORIG || rd32(SL_TICKS) != 0xe59fc2b0u) {
		boot_note("wtick: unexpected code at %x/%x, not installed", TK_SITE0, TK_SITE1);
		return;
	}
	if (rd32(TK_CAVE) != TK_CAVE_ORIG0 || rd32(TK_CAVE + 4) != TK_CAVE_ORIG1) {
		boot_note("wtick: unexpected word at %x, not installed", TK_CAVE);
		return;
	}
	sl_cave_build(w, (uint32_t)(uintptr_t)tk_hook);
	b[0] = arm_bl(TK_SITE0, TK_CAVE);
	b[1] = arm_bl(TK_SITE1, TK_CAVE);
	if (!code_write(TK_CAVE, w, TK_CAVE_WORDS) || !code_write(TK_SITE0, &b[0], 1) || !code_write(TK_SITE1, &b[1], 1)) {
		boot_note("wtick: code not writable (errno %d)", errno);
		return;
	}
	tk_ok = 1;
	boot_note("wtick: exact beat ticks installed");
}


/* The modification time of the file beside ANLZnnnn.EXT with extension ext (as wave_beside), or 0. */
static uint32_t wave_mtime_beside(const char *path, const char *ext)
{
	char p[sizeof wave_q[0]];
	size_t n = strlen(path), k;
	struct stat st;
	memcpy(p, path, n + 1);
	for (k = 0; k < 3; k++)
		p[n - 3 + k] = path[n - 3] == 'E' ? ext[k] : (char)(ext[k] | 0x20);
	return stat(p, &st) == 0 ? (uint32_t)st.st_mtime : 0;
}

/* Read one track's .EXT, the .DAT beside it (PWAV, for the overview; PQTZ, the beat grid) and the .2EX (3-band), and
 * cache its colours. A file is read only once while cached with the same path, .EXT size and .EXT and .DAT
 * modification times; a newer export of it is read again and replaces its older copy. 1 = read and cached. */
static int wave_read(const char *path)
{
	int fd = real_open(path, O_RDONLY);
	uint32_t key = 2166136261u, file, n;
	const char *c;
	struct wave_track *t;
	struct stat st;
	uint8_t *d, *a, *x;
	size_t got = 0, alen = 0, xlen = 0;
	int dat, x2;
	if (fd < 0) return 0;
	for (c = path; *c; c++) key = (key ^ (uint8_t)*c) * 16777619u;
	file = key ? key : 1;
	key = (key ^ (uint32_t)lseek(fd, 0, SEEK_END)) * 16777619u;
	if (fstat(fd, &st) == 0) key = (key ^ (uint32_t)st.st_mtime) * 16777619u;
	key ^= wave_mtime_beside(path, "DAT");
	d = wave_find(&wave_cache, key) ? NULL : wave_file(fd, &got);
	real_close(fd);
	if (!d) return 0;
	a = wave_beside(path, "DAT", &alen);
	x = wave_beside(path, "2EX", &xlen);
	t = wave_track_new(d, got, a, alen, x, xlen, key);
	if (a && bj_ok) bj_grid_add(key, a, alen);
	dat = a != NULL;
	x2 = x != NULL;
	free(d);
	free(a);
	free(x);
	if (!t) {
		note("wave: no colour waveform in %s", path);
		return 0;
	}
	t->file = file;
	n = t->n;
	note("wave: %u entries from %s, overview %s, 3-band %s%s", n, path,
	     t->ovp ? "too" : dat ? "missing" : "missing (no .DAT)", t->bands ? "too" : x2 ? "missing" : "missing (no .2EX)",
	     t->bands && !t->ov3 ? " (overview not)" : "");
	if (!wave_add(&wave_env, &wave_cache, t, wave_quiet)) {
		free(t);
		note("wave: cache busy, %s left out", path);
		return 0;
	}
	wave_remember(path, n);
	return 1;
}

/* A deck without our colours whose buffer is new: read again the files read before with its number of entries (rbp
 * has up to WAVE_EXTRA more). Ones still cached are not read; the next wave_step matches the deck. */
static void wave_again(void)
{
	char path[sizeof wave_q[0]];
	const uint8_t *buf;
	uint32_t d, i, count, sig;
	for (d = 0; d < 2; d++) {
		if (wave_env.pub[d] || !wave_deck(&wave_env, d, &count, &buf, &sig) || sig == wave_looked[d] ||
		    !wave_settled(&wave_env, &wave_cache, wave_quiet))
			continue;	/* unsettled: looked up later, when a track can be replaced */
		wave_looked[d] = sig;
		for (i = 0; i < WAVE_KNOWN; i++)
			if (wave_known[i].n && count >= wave_known[i].n && count - wave_known[i].n <= WAVE_EXTRA) {
				memcpy(path, wave_known[i].path, sizeof path);
				if (wave_read(path))
					note("wave: deck %u: read again (rbp loaded it without opening it)", d + 1);
			}
	}
}


/* SLIP WAVEFORM's lookup, every 100 ms at the lowest priority on core 0: keeps both decks' ui::tPlayerStatEx
 * (sl_find), which can mean a heap scan. */
static void *sl_thread(void *unused)
{
	cpu_set_t cpus;
	(void)unused;
	prctl(PR_SET_NAME, "xdjmod_slip", 0, 0, 0);
	setpriority(PRIO_PROCESS, (id_t)gettid_(), 19);
	CPU_ZERO(&cpus);
	CPU_SET(0, &cpus);
	sched_setaffinity(0, sizeof cpus, &cpus);	/* never on the audio core */
	for (;;) {
		struct timespec ts = { 0, 100 * 1000 * 1000 };
		nanosleep(&ts, NULL);
		sl_find();
	}
	return NULL;
}

static void *wave_thread(void *unused)
{
	cpu_set_t cpus;
	struct wave_track *was[2] = { NULL, NULL };
	(void)unused;
	prctl(PR_SET_NAME, "xdjmod_wave", 0, 0, 0);
	setpriority(PRIO_PROCESS, (id_t)gettid_(), 19);
	CPU_ZERO(&cpus);
	CPU_SET(0, &cpus);
	sched_setaffinity(0, sizeof cpus, &cpus);
	for (;;) {
		struct timespec ts = { 0, 50 * 1000 * 1000 };
		char path[sizeof wave_q[0]];
		uint32_t d;
		nanosleep(&ts, NULL);
		for (;;) {
			int have = 0;
			pthread_mutex_lock(&wave_lock);
			if (wave_qhead != wave_qtail) {
				memcpy(path, wave_q[wave_qhead++ % WAVE_QUEUE], sizeof path);
				have = 1;
			}
			pthread_mutex_unlock(&wave_lock);
			if (!have) break;
			wave_read(path);
		}
		if (wave_step(&wave_env, &wave_cache, wave_quiet))
			for (d = 0; d < 2; d++)
				if (wave_env.pub[d] != was[d]) {
					was[d] = wave_env.pub[d];
					if (was[d]) {
						note("wave: deck %u in colour (%u entries)", d + 1, was[d]->n);
					} else {
						wave_looked[d] = 0;	/* the same track may come back */
						note("wave: deck %u in Pioneer's colours", d + 1);
					}
				}
		if (ov_ok) ov_step(&wave_env, &wave_cache);
		if (bj_ok)
			for (d = 0; d < 2; d++) bj_grid_publish(d, wave_env.pub[d] ? wave_env.pub[d]->key : 0);
		wave_again();
	}
	return NULL;
}

/* The overview sequence, after the column sequence is in (the worker and wave_env are shared). Checks that rbp's
 * routine is the one ov_draw_strip copies: its call site, literals, colours and the stub it asks. */
static void ov_install(void)
{
	uint32_t cave[OV_CAVE_WORDS], b;
	unsigned i;
	if (rd32(OV_SITE) != OV_SITE_ORIG || rd32(OV_LIT) != OV_VIEW || rd32(OV_LIT + 4) != OV_BUF ||
	    rd32(OV_LIT + 8) != OV_PAL - 0x160 || rd32(OV_STUB) != ov_stub_orig[0] || rd32(OV_STUB + 4) != ov_stub_orig[1] ||
	    memcmp((const void *)(uintptr_t)OV_PAL, ov_blue, sizeof ov_blue) != 0) {
		boot_note("overview: unexpected code at %x (%08x), not installed", OV_SITE, rd32(OV_SITE));
		return;
	}
	for (i = 0; i < OV_CAVE_WORDS; i++)
		if (rd32(OV_CAVE + 4 * i) != ov_cave_orig[i]) {
			boot_note("overview: unexpected code at %x, not installed", OV_CAVE + 4 * i);
			return;
		}
	wave_env.ov_orig = (ov_orig_fn *)(uintptr_t)OV_ORIG;
	wave_env.ov_lock = (ov_lock_fn *)(uintptr_t)OV_LOCK;
	wave_env.ov_unlock = (ov_unlock_fn *)(uintptr_t)OV_UNLOCK;
	ov_cave_build(cave, (uint32_t)(uintptr_t)&ov_fn);
	b = arm_bl(OV_SITE, OV_CAVE);
	if (!code_write(OV_CAVE, cave, OV_CAVE_WORDS) || !code_write(OV_SITE, &b, 1)) {
		boot_note("overview: code not writable (errno %d)", errno);
		return;
	}
	ov_ok = 1;
	boot_note("overview: switchable");
}

static void wave_install(void)
{
	uint32_t cave[WAVE_CAVE_WORDS], b;
	pthread_mutexattr_t ma;
	unsigned i;
	if (rd32(WAVE_SITE) != WAVE_SITE_ORIG || rd32(WAVE_LIT_CTX) != WAVE_CTX || rd32(WAVE_LIT_PAL) != WAVE_PAL) {
		boot_note("waveform: unexpected code at %x (%08x), not installed", WAVE_SITE, rd32(WAVE_SITE));
		return;
	}
	for (i = 0; i < WAVE_CAVE_WORDS; i++)
		if (rd32(WAVE_CAVE + 4 * i) != wave_cave_orig[i]) {
			boot_note("waveform: unexpected code at %x, not installed", WAVE_CAVE + 4 * i);
			return;
		}
	pthread_mutexattr_init(&ma);
	pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);	/* rbp's threads queue paths */
	pthread_mutex_init(&wave_lock, &ma);
	pthread_mutexattr_destroy(&ma);
	wave_env.base = 0;
	wave_env.ctx = WAVE_CTX;
	wave_env.orig = (wave_col_fn *)(uintptr_t)WAVE_ORIG;
	wave_set(wave_mode);
	wave_cave_build(cave, (uint32_t)(uintptr_t)&wave_fn);
	b = arm_b(WAVE_SITE, WAVE_CAVE);
	if (!code_write(WAVE_CAVE, cave, WAVE_CAVE_WORDS) || !code_write(WAVE_SITE, &b, 1)) {
		boot_note("waveform: code not writable (errno %d)", errno);
		return;
	}
	wave_ok = 1;
	boot_note("waveform: switchable, %s", WAVE_NAME(wave_mode));
	ov_install();
}

/* Utility menu items. Labels are drawn as given (rbp's Utility labels are English in every language). */
static const uint16_t L_METER[] = u"MASTER LEVEL DISPLAY";
static const uint16_t V_PRE[] = u"PRE MASTER LEVEL";	/* 20 characters at most: longer ones are cut off */
static const uint16_t V_POST[] = u"POST MASTER LEVEL";
static const uint16_t *const meter_vals[2] = { V_PRE, V_POST };
static const uint16_t L_CUE[] = u"CUE MODE";
static const uint16_t V_NORMAL[] = u"NORMAL";
static const uint16_t V_SPLIT[] = u"SPLIT CUE";
static const uint16_t V_SPLIT_ST[] = u"SPLIT STEREO";
static const uint16_t *const cue_vals[3] = { V_NORMAL, V_SPLIT, V_SPLIT_ST };
static const uint16_t L_MMONO[] = u"MASTER MONO";
static const uint16_t L_BMONO[] = u"BOOTH MONO";
static const uint16_t V_NO[] = u"NO";
static const uint16_t V_YES[] = u"YES";
static const uint16_t *const yes_no[2] = { V_NO, V_YES };
static const uint16_t L_FPS[] = u"DISPLAY REFRESH";
static const uint16_t V_FPS20[] = u"20 FPS (ORIGINAL)";
static const uint16_t V_FPS30[] = u"30 FPS";
static const uint16_t *const fps_vals[GUI_RATES] = { V_FPS20, V_FPS30 };
static const uint16_t V_ORIGINAL[] = u"ORIGINAL";
static const uint16_t L_WAVE[] = u"WAVEFORM COLOR";
static const uint16_t V_BLUE[] = u"BLUE (ORIGINAL)";
static const uint16_t V_RGB[] = u"RGB";
static const uint16_t V_3BAND[] = u"3-BAND";
static const uint16_t *const wave_vals[3] = { V_BLUE, V_RGB, V_3BAND };
static const uint16_t L_BJA[] = u"BEAT JUMP A";
static const uint16_t L_BJB[] = u"BEAT JUMP B";
static const uint16_t V_BJ1[] = u"1 BEAT";
static const uint16_t V_BJ2[] = u"2 BEATS";
static const uint16_t V_BJ4[] = u"4 BEATS";
static const uint16_t V_BJ8[] = u"8 BEATS";
static const uint16_t V_BJ16[] = u"16 BEATS";
static const uint16_t V_BJ32[] = u"32 BEATS";
static const uint16_t *const bj_vals[BJ_SIZES] = { V_BJ1, V_BJ2, V_BJ4, V_BJ8, V_BJ16, V_BJ32 };
static const uint16_t L_JOG[] = u"JOG LIGHT";
static const uint16_t V_JOG_TOUCH[] = u"TOUCH";
static const uint16_t V_JOG_ONAIR[] = u"ON AIR";
static const uint16_t *const jog_vals[JOG_MODES] = { V_JOG_TOUCH, V_JOG_ONAIR };
#define UT_LABEL_ON_AIR_DISPLAY	0x39e4c0u	/* Pioneer's "ON AIR DISPLAY" (menu item 4) */
static const uint16_t L_HCL[] = u"TRACK LOADING";
static const uint16_t V_HCL_ORIG[] = u"ORIGINAL";
static const uint16_t V_HCL_FAST[] = u"FAST";
static const uint16_t *const hcl_vals[2] = { V_HCL_ORIG, V_HCL_FAST };
static const uint16_t L_TSCALE[] = u"WAVEFORM SCALE";
static const uint16_t V_TS_TRACK[] = u"TRACK";
static const uint16_t V_TS_TEMPO[] = u"TEMPO";
static const uint16_t *const ts_vals[2] = { V_TS_TRACK, V_TS_TEMPO };
static const uint16_t L_PVL[] = u"PREVIEW CUE LEVEL";
static const uint16_t V_PV_OFF[] = u"OFF", V_PV_M12[] = u"-12 dB", V_PV_M9[] = u"-9 dB", V_PV_M6[] = u"-6 dB",
		      V_PV_M3[] = u"-3 dB", V_PV_0[] = u"0 dB", V_PV_P3[] = u"+3 dB", V_PV_P6[] = u"+6 dB", V_PV_P9[] = u"+9 dB",
		      V_PV_P12[] = u"+12 dB";
static const uint16_t L_OVL[] = u"OVERVIEW LOOP";
static const uint16_t V_OVL_OFF[] = u"OFF", V_OVL_SHOW[] = u"SHOW";
static const uint16_t *const ovl_vals[2] = { V_OVL_OFF, V_OVL_SHOW };
static const uint16_t L_SLW[] = u"SLIP WAVEFORM";
static const uint16_t V_SLW_SPLIT[] = u"SPLIT";
static const uint16_t *const slw_vals[2] = { V_ORIGINAL, V_SLW_SPLIT };
static const uint16_t L_MODV[] = u"MOD VERSION";
static uint16_t mv_buf[32];		/* the build's name, filled by menu_install */
static const uint16_t *const mv_vals[1] = { mv_buf };
#define UT_LABEL_AUTO_STANDBY	0x39e370u	/* Pioneer's "AUTO STANDBY" (item 14, right before VERSION No.) */
static const uint16_t *const pv_vals[PV_LEVELS] = { V_PV_OFF, V_PV_M12, V_PV_M9, V_PV_M6, V_PV_M3, V_PV_0, V_PV_P3,
						    V_PV_P6, V_PV_P9, V_PV_P12 };
#define UT_CAP (UT_MAX + 8)	/* room for the mod's entries */
static struct { uint32_t count; uint8_t items[UT_CAP * UT_ITEM_LEN]; } __attribute__((aligned(8))) ut_table;

/* Called by rbp's UI: like Pioneer's display functions, show the edited value while editing, else the live
 * setting. out = two text buffers: label, value. */
static int ut_show(uint8_t *it, uint8_t **out, const uint16_t *label, const uint16_t *const *vals, int count,
		   int live)
{
	int32_t v = (int32_t)le32(it + 0x10);
	if (v == -1) {
		v = live;
		put_le32(it + 0xc, (uint32_t)v);
	}
	if (v < 0 || v >= count) v = 0;
	ut_text(out[0], label);
	ut_text(out[1], vals[v]);
	return 0;
}

static int ut_meter_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_METER, meter_vals, 2, meter_pre ? 0 : 1);
}

static int ut_cue_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_CUE, cue_vals, 3, hp_mode);
}

static int ut_mmono_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_MMONO, yes_no, 2, master_mono);
}

static int ut_bmono_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_BMONO, yes_no, 2, booth_mono);
}

static int ut_fps_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_FPS, fps_vals, GUI_RATES, fps_sel);
}

static int ut_wave_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_WAVE, wave_vals, 3, wave_mode);
}

static int ut_wave_commit(uint8_t *it)
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	wave_set(v);	/* one aligned word: the next column uses it */
	mode_dirty = 1;
	note("menu: waveform color %s", WAVE_NAME(v));
	return 1;
}

static int ut_bja_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_BJA, bj_vals, BJ_SIZES, bj_set.a);
}

static int ut_bjb_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_BJB, bj_vals, BJ_SIZES, bj_set.b);
}

static int ut_bja_commit(uint8_t *it)
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	bj_set.a = v;	/* one aligned word: the next jump uses it */
	mode_dirty = 1;
	note("menu: beat jump A %s", bj_name[v % BJ_SIZES]);
	return 1;
}

static int ut_bjb_commit(uint8_t *it)
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	bj_set.b = v;
	mode_dirty = 1;
	note("menu: beat jump B %s", bj_name[v % BJ_SIZES]);
	return 1;
}

static int ut_jog_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_JOG, jog_vals, JOG_MODES, jog_mode);
}

static int ut_jog_commit(uint8_t *it)
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	jog_mode = v;	/* one aligned word: the UI thread's next tick uses it */
	mode_dirty = 1;
	note("menu: jog light %s", v == JOG_ONAIR ? "on air" : "touch");
	return 1;
}

static int ut_hcl_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_HCL, hcl_vals, 2, __atomic_load_n(&cb_on, __ATOMIC_RELAXED) ? 1 : 0);
}

static int ut_hcl_commit(uint8_t *it)	/* takes effect from the next track load (cb_begin reads cb_on) */
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	__atomic_store_n(&cb_on, v ? 1 : 0, __ATOMIC_RELAXED);
	mode_dirty = 1;
	note("menu: track loading %s (background hot cues and fast load %s)", v ? "fast" : "original", v ? "on" : "off");
	return 1;
}

static int ut_ts_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_TSCALE, ts_vals, 2, __atomic_load_n(&ts_mode, __ATOMIC_RELAXED) ? 1 : 0);
}

static int ut_ts_commit(uint8_t *it)	/* one aligned word: the next waveform uses it */
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	__atomic_store_n(&ts_mode, v ? 1 : 0, __ATOMIC_RELAXED);
	mode_dirty = 1;
	note("menu: waveform scale %s", v ? "tempo" : "track");
	return 1;
}
static int ut_pvl_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_PVL, pv_vals, PV_LEVELS, __atomic_load_n(&pv_sel, __ATOMIC_RELAXED));
}

static int ut_pvl_commit(uint8_t *it)	/* at once: the audio thread reads pv_k each period; OFF stops a preview */
{
	int32_t v;
	if (!ut_commit(it, &v) || v < 0 || v >= PV_LEVELS) return 0;
	__atomic_store_n(&pv_sel, v, __ATOMIC_RELAXED);
	if (pv_ok) pv_level_apply();
	mode_dirty = 1;
	note("menu: preview cue level %d (%+d dB)", v, pv_level_db(v));
	return 1;
}
static int ut_ovl_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_OVL, ovl_vals, 2, (int)__atomic_load_n(&ovl_sel, __ATOMIC_RELAXED));
}
static int ut_ovl_commit(uint8_t *it)	/* at once: the next overview pass reads it */
{
	int32_t v;
	if (!ut_commit(it, &v) || v < 0 || v > 1) return 0;
	__atomic_store_n(&ovl_sel, (uint32_t)v, __ATOMIC_RELAXED);
	mode_dirty = 1;
	note("menu: overview loop %s", v ? "show" : "off");
	return 1;
}
static int ut_slw_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_SLW, slw_vals, 2, (int)__atomic_load_n(&sl_sel, __ATOMIC_RELAXED));
}
static int ut_slw_commit(uint8_t *it)	/* at once: gui_task reads it per picture */
{
	int32_t v;
	if (!ut_commit(it, &v) || v < 0 || v > 1) return 0;
	__atomic_store_n(&sl_sel, (uint32_t)v, __ATOMIC_RELAXED);
	mode_dirty = 1;
	note("menu: slip waveform %s", v ? "split" : "original");
	return 1;
}
static int ut_mv_display(uint8_t *it, uint8_t **out)
{
	return ut_show(it, out, L_MODV, mv_vals, 1, 0);
}
static int ut_mv_commit(uint8_t *it)	/* read-only: one value, nothing to change */
{
	(void)it;
	return 0;
}


static int ut_fps_commit(uint8_t *it)
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	fps_sel = v;
	gui_period = gui_period_ms[v];	/* one aligned word: the next frame uses it */
	scroll_sel = v != 0;		/* 30 FPS includes the smooth scroll */
	mode_dirty = 1;
	note("menu: display refresh %s fps", xdj_fps_name[v]);
	return 1;
}

static int ut_mmono_commit(uint8_t *it)
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	master_mono = v;	/* the audio thread fades to it over the next period */
	mode_dirty = 1;
	note("menu: master mono %s", v ? "yes" : "no");
	return 1;
}

static int ut_bmono_commit(uint8_t *it)
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	booth_mono = v;
	mode_dirty = 1;
	note("menu: booth mono %s", v ? "yes" : "no");
	return 1;
}

static int ut_meter_commit(uint8_t *it)
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	meter_pre = v == 0;	/* one aligned word: the meter sequence picks it up on the next sample */
	mode_dirty = 1;
	note("menu: master level display %s", meter_pre ? "pre" : "post");
	return 1;
}

static int ut_cue_commit(uint8_t *it)
{
	int32_t v;
	if (!ut_commit(it, &v)) return 0;
	hp_mode = v;
	if (v != HP_NORMAL) split_pref = v;
	mode_dirty = 1;
	note("menu: cue mode %s", xdj_cue_name(v));
	return 1;
}


static void menu_install(void)
{
	uint8_t a[UT_ITEM_LEN], b[UT_ITEM_LEN], c[UT_ITEM_LEN], d[UT_ITEM_LEN], e[UT_ITEM_LEN];
	uint8_t g[UT_ITEM_LEN];
	uint8_t ja[UT_ITEM_LEN], jb[UT_ITEM_LEN], jl[UT_ITEM_LEN];
	uint8_t hl[UT_ITEM_LEN], tsi[UT_ITEM_LEN], pvi[UT_ITEM_LEN], ovi[UT_ITEM_LEN], sli[UT_ITEM_LEN], mvi[UT_ITEM_LEN];
	struct ut_ins ins[18];
	uint32_t after_fps = (uint32_t)(uintptr_t)L_FPS;
	uint32_t n, w;
	unsigned i, k = 0;
	if (rd32(UT_TABLE) != UT_COUNT || rd32(UT_LIT_ITEMS) != UT_TABLE + 4) {
		boot_note("menu: unexpected Utility table, not installed");
		return;
	}
	for (i = 0; i < 6; i++)
		if (rd32(ut_lit_table[i]) != UT_TABLE) {
			boot_note("menu: unexpected literal at %x, not installed", ut_lit_table[i]);
			return;
		}
	ut_item(a, (uint32_t)(uintptr_t)L_METER, (uint32_t)(uintptr_t)meter_vals, 2,
		(uint32_t)(uintptr_t)ut_meter_display, (uint32_t)(uintptr_t)ut_meter_commit);
	ut_item(b, (uint32_t)(uintptr_t)L_CUE, (uint32_t)(uintptr_t)cue_vals, 3,
		(uint32_t)(uintptr_t)ut_cue_display, (uint32_t)(uintptr_t)ut_cue_commit);
	ut_item(c, (uint32_t)(uintptr_t)L_MMONO, (uint32_t)(uintptr_t)yes_no, 2,
		(uint32_t)(uintptr_t)ut_mmono_display, (uint32_t)(uintptr_t)ut_mmono_commit);
	ut_item(d, (uint32_t)(uintptr_t)L_BMONO, (uint32_t)(uintptr_t)yes_no, 2,
		(uint32_t)(uintptr_t)ut_bmono_display, (uint32_t)(uintptr_t)ut_bmono_commit);
	/* MASTER ATT., MASTER LEVEL DISPLAY, MASTER MONO, BOOTH MONO, MIXER MODE, CUE MODE */
	if (meter_ok) ins[k++] = (struct ut_ins){ a, UT_LABEL_MASTER_ATT, 0 };
	ins[k++] = (struct ut_ins){ c, meter_ok ? (uint32_t)(uintptr_t)L_METER : UT_LABEL_MASTER_ATT, 0 };
	ins[k++] = (struct ut_ins){ d, (uint32_t)(uintptr_t)L_MMONO, 0 };
	ins[k++] = (struct ut_ins){ b, UT_LABEL_MIXER_MODE, 0 };
	if (hx_ok && rd32(PV_KEY_SLOT) == PV_KEY_ORIG) {	/* PREVIEW CUE LEVEL after the headphones' CUE MODE (before BEAT JUMP A); pv_install runs later with the same checks */
		ut_item(pvi, (uint32_t)(uintptr_t)L_PVL, (uint32_t)(uintptr_t)pv_vals, PV_LEVELS,
			(uint32_t)(uintptr_t)ut_pvl_display, (uint32_t)(uintptr_t)ut_pvl_commit);
		ins[k++] = (struct ut_ins){ pvi, (uint32_t)(uintptr_t)L_CUE, 0 };
	}
	if (gui_ok) {
		ut_item(e, (uint32_t)(uintptr_t)L_FPS, (uint32_t)(uintptr_t)fps_vals, GUI_RATES,
			(uint32_t)(uintptr_t)ut_fps_display, (uint32_t)(uintptr_t)ut_fps_commit);
		ins[k++] = (struct ut_ins){ e, UT_LABEL_LCD_BRIGHTNESS, 0 };
	}
	if (wave_ok) {	/* after DISPLAY REFRESH, or after LCD BRIGHTNESS without it */
		ut_item(g, (uint32_t)(uintptr_t)L_WAVE, (uint32_t)(uintptr_t)wave_vals, 3,
			(uint32_t)(uintptr_t)ut_wave_display, (uint32_t)(uintptr_t)ut_wave_commit);
		ins[k++] = (struct ut_ins){ g, gui_ok ? (uint32_t)(uintptr_t)L_FPS : UT_LABEL_LCD_BRIGHTNESS, 0 };
		after_fps = (uint32_t)(uintptr_t)L_WAVE;
	}
	if (pos_ok && ts_ok) {	/* WAVEFORM SCALE after WAVEFORM COLOR */
		ut_item(tsi, (uint32_t)(uintptr_t)L_TSCALE, (uint32_t)(uintptr_t)ts_vals, 2,
			(uint32_t)(uintptr_t)ut_ts_display, (uint32_t)(uintptr_t)ut_ts_commit);
		ins[k++] = (struct ut_ins){ tsi, after_fps, 0 };	/* after WAVEFORM COLOR */
		after_fps = (uint32_t)(uintptr_t)L_TSCALE;
	}
	if (wave_ok) {
		ut_item(ovi, (uint32_t)(uintptr_t)L_OVL, (uint32_t)(uintptr_t)ovl_vals, 2,
			(uint32_t)(uintptr_t)ut_ovl_display, (uint32_t)(uintptr_t)ut_ovl_commit);
		ins[k++] = (struct ut_ins){ ovi, after_fps, 0 };
		after_fps = (uint32_t)(uintptr_t)L_OVL;
	}
	if (sl_ok) {
		ut_item(sli, (uint32_t)(uintptr_t)L_SLW, (uint32_t)(uintptr_t)slw_vals, 2,
			(uint32_t)(uintptr_t)ut_slw_display, (uint32_t)(uintptr_t)ut_slw_commit);
		ins[k++] = (struct ut_ins){ sli, after_fps, 0 };
	}
	mv_text(XDJMOD_VERSION, mv_buf, sizeof mv_buf / sizeof mv_buf[0]);
	ut_item(mvi, (uint32_t)(uintptr_t)L_MODV, (uint32_t)(uintptr_t)mv_vals, 1,
		(uint32_t)(uintptr_t)ut_mv_display, (uint32_t)(uintptr_t)ut_mv_commit);
	ins[k++] = (struct ut_ins){ mvi, UT_LABEL_AUTO_STANDBY, 0 };
	if (bj_ok) {	/* after CUE MODE: BEAT JUMP A, BEAT JUMP B */
		ut_item(ja, (uint32_t)(uintptr_t)L_BJA, (uint32_t)(uintptr_t)bj_vals, BJ_SIZES,
			(uint32_t)(uintptr_t)ut_bja_display, (uint32_t)(uintptr_t)ut_bja_commit);
		ut_item(jb, (uint32_t)(uintptr_t)L_BJB, (uint32_t)(uintptr_t)bj_vals, BJ_SIZES,
			(uint32_t)(uintptr_t)ut_bjb_display, (uint32_t)(uintptr_t)ut_bjb_commit);
		ins[k++] = (struct ut_ins){ ja, (uint32_t)(uintptr_t)L_CUE, 0 };
		ins[k++] = (struct ut_ins){ jb, (uint32_t)(uintptr_t)L_BJA, 0 };
	}
	/* JOG LIGHT right after Pioneer's ON AIR DISPLAY (reads rbp's mixer: no hook needed) */
	ut_item(jl, (uint32_t)(uintptr_t)L_JOG, (uint32_t)(uintptr_t)jog_vals, JOG_MODES,
		(uint32_t)(uintptr_t)ut_jog_display, (uint32_t)(uintptr_t)ut_jog_commit);
	ins[k++] = (struct ut_ins){ jl, UT_LABEL_ON_AIR_DISPLAY, 0 };
	ut_item(hl, (uint32_t)(uintptr_t)L_HCL, (uint32_t)(uintptr_t)hcl_vals, 2,
		(uint32_t)(uintptr_t)ut_hcl_display, (uint32_t)(uintptr_t)ut_hcl_commit);
	ins[k++] = (struct ut_ins){ hl, (uint32_t)(uintptr_t)L_JOG, 0 };
	n = ut_build(ut_table.items, UT_CAP, (const uint8_t *)(uintptr_t)(UT_TABLE + 4), UT_COUNT, ins, k);
	if (!n) return;
	ut_table.count = n;
	w = (uint32_t)(uintptr_t)&ut_table;
	for (i = 0; i < 6; i++)
		if (!code_write(ut_lit_table[i], &w, 1)) break;
	if (i == 6) {
		w += 4;
		if (code_write(UT_LIT_ITEMS, &w, 1)) {
			menu_ok = 1;
			boot_note("menu: Utility has %u items", n);
			return;
		}
	}
	/* partly written: point everything back at Pioneer's table */
	w = UT_TABLE;
	for (i = 0; i < 6; i++) code_write(ut_lit_table[i], &w, 1);
	w = UT_TABLE + 4;
	code_write(UT_LIT_ITEMS, &w, 1);
	boot_note("menu: code not writable (errno %d), not installed", errno);
}

/* Is a beat jump subpage showing its LEDs? Caller holds led_lock. */
static int led_bj_on(void)
{
	return bj_led_sent[0] || bj_led_sent[1] || oa_sent;
}

/* Send rbp's latest LED frame, with byte 10 replaced if the CUE override is on and the beat jump subpage bits if a
 * subpage shows. Caller holds led_lock. */
static int led_send(int fd, unsigned long req, const struct subucom_xfer *x, const uint8_t *frame)
{
	uint8_t f[128];
	struct subucom_xfer y = *x;
	unsigned len = x->bytes < sizeof f ? x->bytes : sizeof f;
	memcpy(f, frame, len);
	if (led_active || led_bj_on()) {
		if (led_active) f[PANEL_TX_CUE_BYTE] = led_last;
		if (len >= LED_BYTES) {
			bj_led_apply(f, 0, bj_led_sent[0]);
			bj_led_apply(f, 1, bj_led_sent[1]);
			oa_led_apply(f, oa_sent);
		}
		panel_tx_seal(f);
	}
	y.tx_buf = (uint64_t)(uintptr_t)f;
	return real_ioctl(fd, req, &y);	/* the driver copies the frame during the call */
}

static int is_led_msg(unsigned long req, const void *arg)
{
	const struct subucom_xfer *x = arg;
	return IOC_TYPE(req) == 'p' && IOC_NR(req) == 0 && IOC_DIR(req) == 1 && x && x->tx_buf &&
	       x->multi_id == 0 && x->part_id == 0 && x->bytes >= PANEL_TX_MIN_LEN && x->bytes <= sizeof led_rbp;
}

/* rbp sends an LED frame: remember it, and keep the override on it while SHIFT is held. */
static int led_ioctl(int fd, unsigned long req, void *arg)
{
	const struct subucom_xfer *x = arg;
	int r;
	pthread_mutex_lock(&led_lock);
	memcpy(led_rbp, (const void *)(uintptr_t)x->tx_buf, x->bytes);
	led_x = *x;
	led_fd = fd;
	led_req = req;
	led_have = 1;
	cue_leds = led_rbp[PANEL_TX_CUE_BYTE];
	r = led_active || led_bj_on() ? led_send(fd, req, x, led_rbp) : real_ioctl(fd, req, arg);
	pthread_mutex_unlock(&led_lock);
	return r;
}

static void led_update(uint64_t t)
{
	uint8_t bj_now[2] = { bj_led_now(0, t), bj_led_now(1, t) }, oa = oa_led_now(t);
	enum { want = 0 };	/* the CUE LEDs are always rbp's */
	pthread_mutex_lock(&led_lock);
	if (led_have) {
		int send = 0, d;
		for (d = 0; d < 2; d++)
			if (bj_now[d] != bj_led_sent[d]) {
				bj_led_sent[d] = bj_now[d];	/* 0: that deck's bits back to rbp's own */
				send = 1;
			}
		if (oa != oa_sent) {
			oa_sent = oa;			/* 0: the jog lights back to rbp's touch light */
			send = 1;
		}
		if (want) {
			uint8_t b = hp_led_byte(led_rbp[PANEL_TX_CUE_BYTE], hp_mode, t);
			if (!led_active || b != led_last) {
				led_active = 1;
				led_last = b;
				send = 1;
			}
		} else if (led_active) {
			led_active = 0;	/* back to rbp's own frame */
			send = 1;
		}
		if (send) led_send(led_fd, led_req, &led_x, led_rbp);
	}
	pthread_mutex_unlock(&led_lock);
}


static void *ui_thread(void *unused)
{
	cpu_set_t cpus;
	uint64_t next_scan = 0, next_check = 0, save_retry = 0;
	unsigned save_fails = 0;
	uint32_t last_word = 2, last_gain = HP_STEREO_GAIN_BITS;
	unsigned scans = 0;
	(void)unused;
	prctl(PR_SET_NAME, "xdjmod_ui", 0, 0, 0);
	CPU_ZERO(&cpus);
	CPU_SET(0, &cpus);
	sched_setaffinity(0, sizeof cpus, &cpus);	/* never on the audio core */
	boot_note("ui thread running, mode %s", xdj_cue_name(hp_mode));
	for (;;) {
		struct timespec ts = { 0, 10 * 1000 * 1000 };
		uint64_t t;
		nanosleep(&ts, NULL);
		t = now_us();
		/* first the heap every 2 s (10x), then full scans every 5 s (10x) */
		if (!hp_obj && t - t0_us > 5000000 && t >= next_scan && scans < 20) {
			scans++;
			hp_find(scans > 10);
			next_scan = t + (scans > 10 ? 5000000 : 2000000);
			if (!hp_obj && scans == 20) note("switch: mixer not found, switching stays off");
		}
		/* the split path's two words before the mode word: per channel while SPLIT STEREO is selected */
		ch_apply();
		{
			static unsigned hx_seen;
			unsigned f = hx_fades;
			if (f != hx_seen) {
				hx_seen = f;
				note("switch: headphone crossfades %u", f);
			}
		}
		/* the stereo gain first, so the master never comes back at full level when the last cue goes off */
		{
			uint32_t g = hp_stereo_gain_bits(hp_obj ? hp_mode : HP_NORMAL, 0);
			if (g != last_gain || (hp_obj && t >= next_check)) {
				gain_apply();
				last_gain = g;
			}
		}
		/* apply at once when the mode or the cue state changes (split only while cued), and
		 * re-assert once a second in case anything reset it */
		if (hp_obj) {
			uint32_t w = hp_mode_word(hp_mode, cue_leds);
			if (t >= next_check || mode_dirty || w != last_word) {
				hp_apply();
				last_word = w;
				next_check = t + 1000000;
			}
		}
		if (mode_dirty && t >= save_retry) {
			mode_dirty = 0;
			if (!mode_save()) {	/* kept dirty: tried again in 5 s */
				mode_dirty = 1;
				save_retry = t + 5000000;
				if (!save_fails++) note("settings: not saved (errno %d), trying again every 5 s", errno);
			} else if (save_fails) {
				note("settings: saved after %u tries", save_fails + 1);
				save_fails = 0;
			}
		}
		led_update(t);
	}
	return NULL;
}


/* ---------- libc wrappers ---------- */

EXPORT int open(const char *path, int flags, ...)
{
	mode_t mode = 0;
	int fd;
	if (flags & O_CREAT) {
		va_list ap;
		va_start(ap, flags);
		mode = (mode_t)va_arg(ap, int);	/* mode_t is promoted to int */
		va_end(ap);
	}
	resolve_libc();
	fd = real_open(path, flags, mode);
	opened(fd, path);
	if (fd >= 0) wave_opened(path);
	return fd;
}

EXPORT int open64(const char *path, int flags, ...)
{
	mode_t mode = 0;
	int fd;
	if (flags & O_CREAT) {
		va_list ap;
		va_start(ap, flags);
		mode = (mode_t)va_arg(ap, int);	/* mode_t is promoted to int */
		va_end(ap);
	}
	resolve_libc();
	fd = real_open64(path, flags, mode);
	opened(fd, path);
	if (fd >= 0) wave_opened(path);
	return fd;
}

EXPORT FILE *fopen(const char *path, const char *mode)
{
	FILE *f;
	resolve_libc();
	f = real_fopen(path, mode);
	if (f) wave_opened(path);
	return f;
}

EXPORT FILE *fopen64(const char *path, const char *mode)
{
	FILE *f;
	resolve_libc();
	f = real_fopen64(path, mode);
	if (f) wave_opened(path);
	return f;
}

EXPORT int close(int fd)
{
	resolve_libc();
	if (fd >= 0 && fd < MAX_FD)
		fd_class[fd] = FD_NONE;	/* before the fd number can be reused */
	return real_close(fd);
}


/* i2c-dev ioctls (linux/i2c-dev.h) */


EXPORT int ioctl(int fd, unsigned long req, ...)
{
	va_list ap;
	void *arg;
	int cls;
	va_start(ap, req);
	arg = va_arg(ap, void *);
	va_end(ap);
	resolve_libc();
	cls = fd_cls(fd);
	if (cls == FD_FB && t_gui && req == FBIO_WAITFORVSYNC_) return sync_gui_wait(fd, req, arg);
	if (cls == FD_SPI && sw_on && is_led_msg(req, arg)) return led_ioctl(fd, req, arg);
	return real_ioctl(fd, req, arg);
}

/* ---------- ALSA wrappers ---------- */

static struct pcm_slot *slot_of(const void *h)
{
	int i;
	if (!h) return NULL;
	for (i = 0; i < MAX_PCM; i++)
		if (pcm[i].handle == h)
			return &pcm[i];
	return NULL;
}

EXPORT int snd_pcm_open(void **pcmp, const char *name, int stream, int mode)
{
	int r, i, idx = MAX_PCM;	/* MAX_PCM = not tracked */
	resolve_alsa();
	r = real_pcm_open(pcmp, name, stream, mode);
	if (!active) return r;
	boot_note("snd_pcm_open %s stream=%d -> %d", name ? name : "?", stream, r);
	for (i = 0; r == 0 && pcmp && *pcmp && i < MAX_PCM; i++) {
		void *expected = NULL;
		struct pcm_slot *s = &pcm[i];
		/* claim first; no I/O can reach the slot before this call returns */
		if (!__atomic_compare_exchange_n(&s->handle, &expected, *pcmp, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
			continue;
		memset(&s->acc, 0, sizeof s->acc);
		memset(&s->hw, 0, sizeof s->hw);
		s->win_start = s->last_entry = 0;
		snprintf(s->name, sizeof s->name, "%s", name ? name : "?");
		s->stream = stream;
		s->role = pcm_role(name, stream);
		s->mono_g = 0;
		idx = i;
		break;
	}
	{
		struct ev *e = ev_new(EV_PCM_OPEN, now_us());
		if (e) {
			e->a = (uint32_t)idx;
			e->b = (uint32_t)stream;
			e->c = r;
			e->e = (uint32_t)mode;
			ev_data(e, name ? name : "?", strlen(name ? name : "?") + 1);
			ev_commit(e);
		}
	}
	return r;
}

EXPORT int snd_pcm_close(void *h)
{
	struct pcm_slot *s;
	int r;
	resolve_alsa();
	s = active ? slot_of(h) : NULL;
	r = real_pcm_close(h);
	if (s) {
		struct ev *e = ev_new(EV_PCM_CLOSE, now_us());
		if (e) {
			e->a = (uint32_t)(s - pcm);
			e->c = r;
			ev_commit(e);
		}
		__atomic_store_n(&s->handle, NULL, __ATOMIC_RELEASE);
	}
	return r;
}

EXPORT int snd_pcm_hw_params(void *h, void *params)
{
	struct pcm_slot *s;
	int r;
	resolve_alsa();
	r = real_pcm_hw_params(h, params);
	s = active ? slot_of(h) : NULL;
	if (s) {
		struct pcm_hw hw = { -1, 0, 0, 0, 0 };
		struct ev *e;
		if (r == 0) {
			int fmt = -1, dir = 0;
			unsigned ch = 0, rate = 0;
			unsigned long period = 0, buffer = 0;
			if (get_format) get_format(params, &fmt);
			if (get_channels) get_channels(params, &ch);
			if (get_rate) get_rate(params, &rate, &dir);
			if (get_period_size) get_period_size(params, &period, &dir);
			if (get_buffer_size) get_buffer_size(params, &buffer);
			hw.format = fmt;
			hw.channels = ch;
			hw.rate = rate;
			hw.period = (uint32_t)period;
			hw.buffer = (uint32_t)buffer;
			s->hw = hw;
			boot_note("hw_params pcm%d fmt=%d ch=%u rate=%u period=%lu", (int)(s - pcm), fmt, ch, rate, period);
		}
		if ((e = ev_new(EV_PCM_HW, now_us()))) {
			e->a = (uint32_t)(s - pcm);
			e->c = r;
			ev_data(e, &hw, sizeof hw);
			ev_commit(e);
		}
	}
	return r;
}

EXPORT int snd_pcm_prepare(void *h)
{
	struct pcm_slot *s;
	int r;
	resolve_alsa();
	r = real_pcm_prepare(h);
	s = active ? slot_of(h) : NULL;
	if (s) {
		struct ev *e = ev_new(EV_PCM_PREPARE, now_us());
		if (e) {
			e->a = (uint32_t)(s - pcm);
			e->c = r;
			ev_commit(e);
		}
	}
	return r;
}

/* An xrun or a real error (rare): one line in the capture folder's log. */
static void pcm_err(struct pcm_slot *s, long r, unsigned long frames)
{
	struct ev *e;
	if (r == -EAGAIN || !(e = ev_new(EV_PCM_ERR, now_us()))) return;
	e->a = (uint32_t)(s - pcm);
	e->b = (uint32_t)s->stream;
	e->c = (int32_t)r;
	e->e = (uint32_t)frames;
	ev_commit(e);
}

/* The audio path: MASTER/BOOTH MONO where on (or fading off), the master's periods for the safe start;
 * nothing measured, no clock read. */
EXPORT long snd_pcm_writei(void *h, const void *buf, unsigned long frames)
{
	struct pcm_slot *s;
	const void *out = buf;
	long r;
	resolve_alsa();
	s = active ? slot_of(h) : NULL;
	if (!s)
		return real_pcm_writei(h, buf, frames);
	if (s->role && s->hw.format == FMT_S24_LE && s->hw.channels == 2 && frames <= MONO_MAX_FRAMES && buf) {
		float want = (s->role == 1 ? master_mono : booth_mono) ? 1.0f : 0.0f;
		if (want != 0.0f || s->mono_g != 0.0f) {
			int32_t *m = mono_buf[s - pcm];
			mono_mix_s24(m, buf, frames, s->mono_g, want);
			s->mono_g = want;
			out = m;
		}
	}
	r = real_pcm_writei(h, out, frames);
	if (r > 0 && s->role == 1) master_periods++;	/* only writes that went through count */
	if (r < 0) {
		pcm_err(s, r, frames);
	}
	return r;
}

EXPORT long snd_pcm_readi(void *h, void *buf, unsigned long frames)
{
	struct pcm_slot *s;
	long r;
	resolve_alsa();
	r = real_pcm_readi(h, buf, frames);
	if (r < 0 && active && (s = slot_of(h))) pcm_err(s, r, frames);
	return r;
}

/* ---------- log thread ---------- */

#define OUT_BUF 65536
static char outbuf[OUT_BUF];
static size_t outlen;
static uint64_t written_total;
#define WRITE_CAP (32u << 20)	/* stop writing to the stick after 32 MB */
static int cap_noted;
static uint8_t log_tx_prev[16][128];
static uint8_t log_tx_seen[16];
static uint8_t log_rx_prev[128];
static int log_rx_seen;

static unsigned out_lost;	/* lines that didn't fit while the stick took nothing */
static uint64_t out_retry;	/* after a failed write: no new try before this time (now_us) */

static void out_append(const char *s)
{
	size_t n = strlen(s);
	if (outlen + n >= OUT_BUF) {	/* only while the stick takes nothing */
		out_lost++;
		return;
	}
	memcpy(outbuf + outlen, s, n);
	outlen += n;
}

/* XDJMOD_OUT=scan:<name>: log into the first folder /media/usb<N>/<partition>/<name> that exists.
 * Used when the library is started by apl_start at power-on, before any stick is mounted. */
static char scan_name[64];

static int find_out_dir(void)
{
	char port[32], cand[256];
	int u;
	for (u = 1; u <= 4; u++) {
		DIR *d;
		struct dirent *de;
		snprintf(port, sizeof port, "/media/usb%d", u);
		if (!(d = opendir(port))) continue;
		while ((de = readdir(d))) {
			DIR *t;
			if (de->d_name[0] == '.') continue;
			snprintf(cand, sizeof cand, "%s/%s/%s", port, de->d_name, scan_name);
			if ((t = opendir(cand))) {
				closedir(t);
				closedir(d);
				if (strcmp(out_dir, cand) != 0) snprintf(out_dir, sizeof out_dir, "%s", cand);
				__atomic_store_n(&out_found, 1, __ATOMIC_RELEASE);
				return 1;
			}
		}
		closedir(d);
	}
	return 0;
}

/* Write the buffer to hook.log. What can't be written (no folder, a pulled or full stick) stays in the buffer for the
 * next try, 5 s later; new lines that don't fit any more are counted (out_lost) and the count is logged once the
 * stick takes the buffer again. */
static void out_flush(void)
{
	char path[300];
	ssize_t w;
	int fd;
	if (!outlen) return;
	if (written_total >= WRITE_CAP) {
		outlen = 0;
		return;
	}
	if (!__atomic_load_n(&out_found, __ATOMIC_ACQUIRE))
		return;	/* scan mode, no folder yet: keep the buffer (start-up notes) until one appears */
	if (out_retry && now_us() < out_retry) return;
	snprintf(path, sizeof path, "%s/hook.log", out_dir);
	fd = real_open(path, O_WRONLY | O_APPEND | O_CREAT, 0644);
	if (fd < 0) {
		if (scan_name[0])	/* stick pulled: diagnostics off, look again */
			__atomic_store_n(&out_found, 0, __ATOMIC_RELEASE);
		out_retry = now_us() + 5000000;
		return;
	}
	w = real_write(fd, outbuf, outlen);
	real_close(fd);
	if (w > 0) written_total += (uint64_t)w;
	outlen = out_keep(outbuf, outlen, w);
	out_retry = outlen ? now_us() + 5000000 : 0;
	if (!outlen && out_lost) {
		char line[96];
		snprintf(line, sizeof line, "%9.3f note log: %u lines left out (the stick was full or missing)\n",
			 (double)(now_us() - t0_us) / 1e6, out_lost);
		out_lost = 0;
		out_append(line);
	}
	if (written_total >= WRITE_CAP && !cap_noted) {
		cap_noted = 1;	/* the state file says so; the log is full */
	}
}

static double tsec(uint64_t t) { return (double)(t - t0_us) / 1e6; }

static void format_event(const struct ev *e)
{
	char line[1024], hex[600], diff[600];
	double t = tsec(e->t_us);
	switch (e->type) {
	case EV_NOTE:
		snprintf(line, sizeof line, "%9.3f note %.*s\n", t, (int)e->len, (const char *)e->d);
		break;
	case EV_OPEN:
		snprintf(line, sizeof line, "%9.3f open fd=%u %s %.*s\n", t, e->a,
			 e->b < 5 ? class_name[e->b] : "?", (int)e->len, (const char *)e->d);
		break;
	case EV_PCM_OPEN:
		snprintf(line, sizeof line, "%9.3f pcm%u open name=%.*s stream=%s mode=0x%x -> %d tid=%d\n", t,
			 e->a, (int)e->len, (const char *)e->d, e->b ? "capture" : "playback", e->e, e->c, e->tid);
		break;
	case EV_PCM_HW: {
		struct pcm_hw hw;
		memcpy(&hw, e->d, sizeof hw);
		snprintf(line, sizeof line,
			 "%9.3f pcm%u hw_params format=%s(%d) channels=%u rate=%u period=%u buffer=%u -> %d\n", t,
			 e->a, fmt_name(hw.format), hw.format, hw.channels, hw.rate, hw.period, hw.buffer, e->c);
		break;
	}
	case EV_PCM_PREPARE:
		snprintf(line, sizeof line, "%9.3f pcm%u prepare -> %d tid=%d\n", t, e->a, e->c, e->tid);
		break;
	case EV_PCM_CLOSE:
		snprintf(line, sizeof line, "%9.3f pcm%u close -> %d\n", t, e->a, e->c);
		break;
	case EV_PCM_ERR:
		snprintf(line, sizeof line, "%9.3f pcm%u %s error %d (%s) frames=%u tid=%d\n", t, e->a,
			 e->b ? "read" : "write", e->c, e->c == -EPIPE ? "xrun" : "other", e->e, e->tid);
		break;
	case EV_I2C_WRITE:
		hex_bytes(hex, sizeof hex, e->d, e->len);
		snprintf(line, sizeof line, "%9.3f i2c fd=%u write %s -> %d tid=%d\n", t, e->a, hex, e->c, e->tid);
		break;
	case EV_I2C_READ:
		hex_bytes(hex, sizeof hex, e->d, e->len);
		snprintf(line, sizeof line, "%9.3f i2c fd=%u read %s tid=%d\n", t, e->a, hex, e->tid);
		break;
	case EV_I2C_ADDR:
		snprintf(line, sizeof line, "%9.3f i2c fd=%u slave 0x%02x -> %d tid=%d\n", t, e->a, e->e, e->c, e->tid);
		break;
	case EV_I2C_RDWR: {
		size_t o = 0, lo;
		lo = (size_t)snprintf(line, sizeof line, "%9.3f i2c fd=%u rdwr msgs=%u -> %d tid=%d:", t, e->a, e->b,
				      e->c, e->tid);
		while (o + 6 <= e->len && lo < sizeof line - 64) {
			uint16_t addr, flags, len;
			unsigned nb;
			memcpy(&addr, e->d + o, 2);
			memcpy(&flags, e->d + o + 2, 2);
			memcpy(&len, e->d + o + 4, 2);
			nb = len < 16 ? len : 16;
			if (o + 6 + nb > e->len) nb = (unsigned)(e->len - o - 6);
			hex_bytes(hex, sizeof hex, e->d + o + 6, nb);
			lo += (size_t)snprintf(line + lo, sizeof line - lo, " [0x%02x %s len=%u %s]", addr,
					       (flags & 1) ? "rd" : "wr", len, hex);
			o += 6 + nb;
		}
		snprintf(line + lo, sizeof line - lo, "\n");
		break;
	}
	case EV_I2C_SMBUS:
		hex_bytes(hex, sizeof hex, e->d, e->len < 4 ? e->len : 4);
		snprintf(line, sizeof line, "%9.3f i2c fd=%u smbus %s cmd=0x%02x size=%u data=%s -> %d tid=%d\n", t,
			 e->a, (e->b >> 8) ? "read" : "write", e->b & 0xff, e->e, hex, e->c, e->tid);
		break;
	case EV_I2C_IOCTL:
		snprintf(line, sizeof line, "%9.3f i2c fd=%u ioctl 0x%x arg=0x%x -> %d\n", t, e->a, e->b, e->e, e->c);
		break;
	case EV_SPI_TX: {
		unsigned key = (((e->a >> 8) & 3u) << 2) | (e->a & 3u);
		if (!log_tx_seen[key]) {
			hex_bytes(hex, sizeof hex, e->d, e->len);
			snprintf(line, sizeof line, "%9.3f panel tx m%u p%u/%u len=%u full %s\n", t, e->a >> 8,
				 e->a & 0xff, e->b, e->len, hex);
			log_tx_seen[key] = 1;
		} else {
			frame_diff(diff, sizeof diff, log_tx_prev[key], e->d, e->len);
			snprintf(line, sizeof line, "%9.3f panel tx m%u p%u %s\n", t, e->a >> 8, e->a & 0xff, diff);
		}
		memcpy(log_tx_prev[key], e->d, e->len);
		break;
	}
	case EV_SPI_RX:
		if (!log_rx_seen) {
			hex_bytes(hex, sizeof hex, e->d, e->len);
			snprintf(line, sizeof line, "%9.3f panel rx len=%u full %s\n", t, e->len, hex);
			log_rx_seen = 1;
		} else {
			frame_diff(diff, sizeof diff, log_rx_prev, e->d, e->len);
			snprintf(line, sizeof line, "%9.3f panel rx %s\n", t, diff);
		}
		memcpy(log_rx_prev, e->d, e->len);
		break;
	case EV_SPI_WRITE:
		hex_bytes(hex, sizeof hex, e->d, e->len);
		snprintf(line, sizeof line, "%9.3f panel write %s -> %d\n", t, hex, e->c);
		break;
	case EV_SPI_IOCTL:
		snprintf(line, sizeof line, "%9.3f panel ioctl 0x%08x val=%u -> %d tid=%d\n", t, e->b, e->e, e->c,
			 e->tid);
		break;
	case EV_HID_IN:
	case EV_HID_OUT:
		hex_bytes(hex, sizeof hex, e->d, e->len);
		snprintf(line, sizeof line, "%9.3f hid %s fd=%u len=%u %s\n", t, e->type == EV_HID_IN ? "in" : "out",
			 e->a, e->len, hex);
		break;
	default:
		snprintf(line, sizeof line, "%9.3f event %u\n", t, e->type);
		break;
	}
	out_append(line);
}


/* ---- Log and safe start ----
 * The log (start-up, settings changes, errors) is written only while the xdjmod-capture folder is on a stick; the
 * safe start always runs.
 * Safe start: apl_start writes the marker XDJMOD_STARTING before starting rbp with the library and starts rbp
 * without it if the marker is still there. The library removes it once rbp has run 60 s with the master
 * running. So a start that hangs, or one switched off within the first minute, makes the next start pure
 * Pioneer (and that one clears the marker again). */
static char starting_path[128];

/* The log thread (lowest priority, core 0): once a second the notes go to the capture folder (kept in memory until
 * there is one, up to OUT_BUF); every 5 s it looks for the folder; and it runs the safe start (see starting_path):
 * healthy if the master wrote over 100 periods in the 2 s after minute 1. */
static void *gig_log_thread(void *unused)
{
	cpu_set_t cpus;
	unsigned tick = 0;
	int safe = starting_path[0] ? 0 : 2;	/* 0 before minute 1, 1 counting, 2 done */
	uint32_t mp = 0;
	uint64_t t_mp = 0;
	struct ev e;
	(void)unused;
	prctl(PR_SET_NAME, "xdjmod_log", 0, 0, 0);
	setpriority(PRIO_PROCESS, (id_t)gettid_(), 19);
	CPU_ZERO(&cpus);
	CPU_SET(0, &cpus);
	sched_setaffinity(0, sizeof cpus, &cpus);	/* never on the audio core */
	boot_note("log thread running");
	for (;;) {
		struct timespec ts = { 1, 0 };
		uint64_t t;
		nanosleep(&ts, NULL);
		t = now_us();
		while (ev_take(&ring, &e)) {
			format_event(&e);
			if (outlen > OUT_BUF - 4096) out_flush();
		}
		out_flush();
		if (++tick % 5 == 0) {
			if (scan_name[0] && !__atomic_load_n(&out_found, __ATOMIC_ACQUIRE) && find_out_dir())
				note("log: folder %s", out_dir);
		}
		if (safe == 0 && t - t0_us >= 60000000u) {
			mp = master_periods;
			t_mp = t;
			safe = 1;
		} else if (safe == 1 && t - t_mp >= 2000000u) {
			safe = 2;
			if (master_periods - mp > 100) {
				int r = unlink(starting_path);
				sync();
				note("safe start: start was healthy, marker %s (%d)", r == 0 ? "cleared" : "not cleared", errno);
			} else {
				note("safe start: master not running after 60 s, marker kept: next start without library");
			}
		}
	}
	return NULL;
}

/* ---------- start ---------- */

__attribute__((constructor)) static void xdjmod_init(void)
{
	char exe[64];
	ssize_t n;
	const char *s;
	pthread_attr_t attr;
	pthread_t th;

	resolve_libc();
	resolve_alsa();

	n = readlink("/proc/self/exe", exe, sizeof exe - 1);
	if (n <= 0) return;
	exe[n] = 0;
	if (strcmp(exe, RBP_PATH) != 0)
		return;	/* some other program: stay a pass-through */
	boot_note("constructor in %s pid=%d, v%s", exe, (int)getpid(), XDJMOD_VERSION);
	if (getenv("XDJMOD_PASSIVE")) {	/* probe: interpose only, do nothing else */
		unsetenv("LD_PRELOAD");
		unsetenv("XDJMOD_PASSIVE");
		boot_note("passive mode: pure pass-through");
		return;
	}

	if ((s = getenv("XDJMOD_OUT"))) {
		if (!strncmp(s, "scan:", 5))
			snprintf(scan_name, sizeof scan_name, "%s", s + 5);
		else {
			snprintf(out_dir, sizeof out_dir, "%s", s);
			out_found = 1;
		}
	}
	if ((s = getenv("XDJMOD_SWITCH"))) snprintf(mode_path, sizeof mode_path, "%s", s);
	if ((s = getenv("XDJMOD_STARTING"))) snprintf(starting_path, sizeof starting_path, "%s", s);
	/* programs that rbp starts must not load us */
	unsetenv("LD_PRELOAD");
	unsetenv("XDJMOD_OUT");
	unsetenv("XDJMOD_STATE");
	unsetenv("XDJMOD_SWITCH");
	unsetenv("XDJMOD_STARTING");
	unsetenv("XDJMOD_FRAMES");

	if (!real_open || !real_close || !real_read || !real_write || !real_ioctl || !real_pcm_writei ||
	    !real_pcm_readi || !real_pcm_open || !real_pcm_close || !real_pcm_hw_params || !real_pcm_prepare)
	{
		boot_note("a symbol is missing (open=%p pcm_open=%p writei=%p): pass-through", (void *)real_open,
			  (void *)real_pcm_open, (void *)real_pcm_writei);
		return;	/* a symbol is missing: never pretend to observe */
	}

	t0_us = now_us();
	ev_ring_init(&ring);
	active = 1;
	note("libxdjmod %s active in rbp pid=%d", XDJMOD_VERSION, (int)getpid());

	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, 128 * 1024);
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	if (pthread_create(&th, &attr, gig_log_thread, NULL) != 0) {
		active = 0;	/* nobody would drain the ring; stay out of the way */
		boot_note("pthread_create failed: inactive");
	}
	if (active && mode_path[0]) {
		pthread_mutexattr_t ma;
		pthread_mutexattr_init(&ma);
		pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);	/* rbp's panel thread may be real-time */
		pthread_mutex_init(&led_lock, &ma);
		pthread_mutexattr_destroy(&ma);
		mode_load();
		meter_install();
		gui_install();
		pos_install();
		ts_install();
		wave_install();
		sl_install();
		hx_install();
		bj_install();
		tk_install();
		menu_install();
		mem_fd = real_open("/proc/self/mem", O_RDWR);
		mem_writable = mem_fd >= 0;
		if (mem_fd < 0) mem_fd = real_open("/proc/self/mem", O_RDONLY);
		cd_check();
		if (cd_ok) pv_install();
		if (cd_ok) cb_install();
		if (sl_ok && pthread_create(&th, &attr, sl_thread, NULL) != 0)
			note("slip: thread failed, no split slip waveform");
		if (pthread_create(&th, &attr, ui_thread, NULL) == 0)
			sw_on = 1;
		if (wave_ok && pthread_create(&th, &attr, wave_thread, NULL) != 0)
			note("wave: thread failed (Pioneer's colours only)");
		note("waveform: sequence %d, overview %d, %s", wave_ok, ov_ok, WAVE_NAME(wave_mode));
		if (gui_ok) {	/* SCREEN SYNC */
			pthread_attr_t sa;
			pthread_attr_init(&sa);
			pthread_attr_setstacksize(&sa, 64 * 1024);
			pthread_attr_setdetachstate(&sa, PTHREAD_CREATE_DETACHED);
			if (pthread_create(&th, &sa, sync_thread, NULL) != 0)
				note("sync: thread failed, Pioneer's refresh wait");
			pthread_attr_destroy(&sa);
		}
		note("switch: %s (mode file %s, mode %s, split %s, meter %s, mem %d)", sw_on ? "on" : "thread failed",
		     mode_path, xdj_cue_name(hp_mode), xdj_cue_name(split_pref), meter_pre ? "pre" : "post", mem_fd >= 0);
		note("patches: meter %d, display %d, scroll %d, menu %d; master mono %d, booth mono %d, %s fps", meter_ok,
		     gui_ok, pos_ok, menu_ok, master_mono, booth_mono, xdj_fps_name[fps_sel]);
	}
	pthread_attr_destroy(&attr);
	boot_note("constructor done, active=%d switch=%d", active, sw_on);
}
