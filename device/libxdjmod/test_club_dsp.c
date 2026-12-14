/*
 * Host-side test for the CLUB LIMITER DSP in xdjmod_core.h. It needs no device and no rbp: the core
 * header is deliberately independent of Linux and of the player. Run with device/libxdjmod/test_club_dsp.sh.
 */
#include "xdjmod_core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHUNK 1024
#define FS 44100u
#define FULL 8388608.0f

static int32_t s24_from_float(float x)
{
	float v = x * FULL;
	if (v > 8388607.0f) v = 8388607.0f;
	else if (v < -8388608.0f) v = -8388608.0f;
	return (int32_t)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

static float s24_to_float(int32_t raw)
{
	return (float)s24_sext(raw) / FULL;
}

static float buffer_peak(const int32_t *buf, unsigned long frames)
{
	float p = 0.0f;
	unsigned long i;
	for (i = 0; i < 2 * frames; i++) {
		float v = fabsf(s24_to_float(buf[i]));
		if (v > p) p = v;
	}
	return p;
}

/* Fill a buffer with a sine, phase carried across chunks. */
static void fill_sine(int32_t *buf, unsigned long frames, float amp, double hz, double *phase)
{
	unsigned long i;
	for (i = 0; i < frames; i++) {
		float v = amp * (float)sin(*phase);
		buf[2 * i] = s24_from_float(v);
		buf[2 * i + 1] = s24_from_float(v);
		*phase += 2.0 * 3.14159265358979323846 * hz / (double)FS;
		if (*phase >= 2.0 * 3.14159265358979323846) *phase -= 2.0 * 3.14159265358979323846;
	}
}

static int test_bypass_state(void)
{
	struct club_dsp c;
	club_dsp_init(&c, FS);
	if (c.mix != 0.0f || c.gain != 1.0f || c.env != 0.0f) {
		printf("FAIL bypass: init state mix=%g gain=%g env=%g\n", c.mix, c.gain, c.env);
		return 0;
	}
	return 1;
}

static int test_dc_block(void)
{
	struct club_dsp c;
	int32_t in[2 * CHUNK], out[2 * CHUNK];
	unsigned n, i;
	float peak;
	club_dsp_init(&c, FS);
	for (i = 0; i < 2 * CHUNK; i++) in[i] = s24_from_float(0.5f);
	for (n = 0; n < 100; n++)
		club_process_s24(out, in, CHUNK, &c, 1.0f);
	peak = buffer_peak(out, CHUNK);
	printf("dc block: peak after 2.3 s %.6f\n", peak);
	if (peak > 0.001f) {
		printf("FAIL dc block: DC is still %.6f\n", peak);
		return 0;
	}
	return 1;
}

static int test_limiter(void)
{
	struct club_dsp c;
	int32_t in[2 * CHUNK], out[2 * CHUNK];
	unsigned n;
	double phase = 0.0;
	float peak = 0.0f;
	club_dsp_init(&c, FS);
	for (n = 0; n < 120; n++) {
		fill_sine(in, CHUNK, 0.999f, 1000.0, &phase);
		club_process_s24(out, in, CHUNK, &c, 1.0f);
		if (n >= 100) {
			float p = buffer_peak(out, CHUNK);
			if (p > peak) peak = p;
		}
	}
	printf("limiter: 0 dBFS input -> steady peak %.6f (threshold %.6f)\n", peak, CLUB_THRESH);
	if (peak > 0.900f || peak < 0.85f) {
		printf("FAIL limiter: steady peak %.6f is outside 0.85..0.90\n", peak);
		return 0;
	}
	return 1;
}

static int test_transparency(void)
{
	struct club_dsp c;
	int32_t in[2 * CHUNK], out[2 * CHUNK];
	unsigned n;
	double phase = 0.0;
	float peak = 0.0f;
	club_dsp_init(&c, FS);
	for (n = 0; n < 200; n++) {
		fill_sine(in, CHUNK, 0.25f, 1000.0, &phase);
		club_process_s24(out, in, CHUNK, &c, 1.0f);
		if (n >= 150) {
			float p = buffer_peak(out, CHUNK);
			if (p > peak) peak = p;
		}
	}
	printf("transparency: -12 dBFS input -> peak %.6f\n", peak);
	if (peak < 0.245f || peak > 0.255f) {
		printf("FAIL transparency: peak %.6f is not the input level\n", peak);
		return 0;
	}
	return 1;
}

static int test_mix_ramp(void)
{
	struct club_dsp c;
	int32_t in[2 * CHUNK], out[2 * CHUNK];
	unsigned i;
	club_dsp_init(&c, FS);
	for (i = 0; i < 2 * CHUNK; i++) in[i] = s24_from_float(0.25f);
	club_process_s24(out, in, CHUNK, &c, 1.0f);
	if (c.mix != 1.0f) {
		printf("FAIL ramp: mix is %g after one buffer\n", c.mix);
		return 0;
	}
	club_process_s24(out, in, CHUNK, &c, 0.0f);
	if (c.mix != 0.0f) {
		printf("FAIL ramp: mix is %g after the off buffer\n", c.mix);
		return 0;
	}
	return 1;
}

int main(void)
{
	int ok = 1;
	ok &= test_bypass_state();
	ok &= test_dc_block();
	ok &= test_limiter();
	ok &= test_transparency();
	ok &= test_mix_ramp();
	if (ok) printf("club dsp: all tests passed\n");
	return ok ? 0 : 1;
}
