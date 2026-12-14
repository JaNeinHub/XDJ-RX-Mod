/*
 * flac_codec.c: minimal FLAC decoder wrapper around dr_flac (public domain / MIT-0)
 * for XDJRX-MOD. Compiled as Thumb-2 (-mthumb -Oz) to minimize flash footprint while
 * keeping ARM/Thumb interworking with libxdjmod.so.
 *
 * Adapted from Djpd66/xdj-rx-tools (tools/fw/mods/flac/flac.c, GPL-2.0-or-later).
 */
#include <stdint.h>
#include <stdlib.h>

#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DR_FLAC_NO_CRC
#define DR_FLAC_NO_SIMD
#include "dr_flac.h"

struct xdj_stream {
	void **vt;
};
typedef int (*xdj_st_read_fn)(struct xdj_stream *, void *, int);
typedef void (*xdj_st_seek_fn)(struct xdj_stream *, long long);
typedef long long (*xdj_st_ll_fn)(struct xdj_stream *);

struct xdj_flac {
	struct xdj_stream *s;
	long long pos;
	drflac *d;
};

static size_t on_read(void *u, void *buf, size_t n)
{
	struct xdj_flac *f = (struct xdj_flac *)u;
	int got;
	if (!f || !f->s || !f->s->vt) return 0;
	got = ((xdj_st_read_fn)f->s->vt[0x10 / 4])(f->s, buf, (int)n);
	if (got <= 0) return 0;
	f->pos += got;
	return (size_t)got;
}

static drflac_bool32 on_seek(void *u, int offset, drflac_seek_origin origin)
{
	struct xdj_flac *f = (struct xdj_flac *)u;
	long long to = offset;
	if (!f || !f->s || !f->s->vt) return DRFLAC_FALSE;
	if (origin == DRFLAC_SEEK_CUR)
		to += f->pos;
	else if (origin == DRFLAC_SEEK_END)
		to += ((xdj_st_ll_fn)f->s->vt[0x08 / 4])(f->s);
	if (to < 0) return DRFLAC_FALSE;
	((xdj_st_seek_fn)f->s->vt[0x5c / 4])(f->s, to);
	f->pos = to;
	return DRFLAC_TRUE;
}

static drflac_bool32 on_tell(void *u, drflac_int64 *cursor)
{
	struct xdj_flac *f = (struct xdj_flac *)u;
	if (!f || !cursor) return DRFLAC_FALSE;
	*cursor = f->pos;
	return DRFLAC_TRUE;
}

void *xdj_flac_open(void *stream, uint32_t *rate, int *channels, int *bits, uint64_t *frames)
{
	struct xdj_flac *f;
	if (!stream) return NULL;
	f = (struct xdj_flac *)calloc(1, sizeof(*f));
	if (!f) return NULL;
	f->s = (struct xdj_stream *)stream;
	((xdj_st_seek_fn)f->s->vt[0x5c / 4])(f->s, 0);
	f->d = drflac_open(on_read, on_seek, on_tell, f, NULL);
	if (!f->d) {
		free(f);
		return NULL;
	}
	*rate = f->d->sampleRate;
	*channels = (int)f->d->channels;
	*bits = (int)f->d->bitsPerSample;
	*frames = f->d->totalPCMFrameCount;
	return f;
}

int xdj_flac_read(void *h, uint64_t frame, float *out, int n)
{
	struct xdj_flac *f = (struct xdj_flac *)h;
	int ch, got, i;
	if (!f || !f->d || !out || n <= 0) return 0;
	if (f->d->currentPCMFrame != frame && !drflac_seek_to_pcm_frame(f->d, frame))
		return 0;
	ch = (int)f->d->channels;
	if (ch == 2)
		return (int)drflac_read_pcm_frames_f32(f->d, (drflac_uint64)n, out);
	if (ch != 1) return 0;
	got = (int)drflac_read_pcm_frames_f32(f->d, (drflac_uint64)n, out);
	for (i = got - 1; i >= 0; i--)
		out[2 * i] = out[2 * i + 1] = out[i];
	return got;
}

void xdj_flac_close(void *h)
{
	struct xdj_flac *f = (struct xdj_flac *)h;
	if (f) {
		if (f->d) drflac_close(f->d);
		free(f);
	}
}
