/*
 * xdjlibconv — Ultra-lightweight Read-Only USB Library Converter for XDJRX-MOD 1.0
 *
 * Converts non-native DJ USB libraries on the fly into /tmp virtual Pioneer
 * rekordbox export.pdb (+ ANLZ0000.DAT/.EXT) without writing a single byte
 * to the user's USB drive.
 *
 * Modes:
 *   xdjlibconv vdj    <usb_mount_root> <out_tmp_dir>
 *   xdjlibconv engine <usb_mount_root> <out_tmp_dir>
 *   xdjlibconv rbplus <usb_mount_root> <out_tmp_dir>
 *
 * Self-contained C99, zero external dependencies (libc only, GLIBC <= 2.13).
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ============================================================================
 * 1. Endian & Buffer Helpers
 * ========================================================================== */

static inline uint16_t rd_be16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] << 8 | p[1]); }
static inline uint32_t rd_be32(const uint8_t *p) {
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline uint64_t rd_be64(const uint8_t *p) {
	return ((uint64_t)rd_be32(p) << 32) | rd_be32(p + 4);
}
static inline uint16_t rd_le16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }
static inline uint32_t rd_le32(const uint8_t *p) {
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint64_t rd_le64(const uint8_t *p) {
	return (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
}
static inline double rd_be_f64(const uint8_t *p) {
	uint64_t u = rd_be64(p);
	double d;
	memcpy(&d, &u, 8);
	return d;
}
static inline double rd_le_f64(const uint8_t *p) {
	uint64_t u = rd_le64(p);
	double d;
	memcpy(&d, &u, 8);
	return d;
}
static inline void wr_le16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void wr_le32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline void wr_be16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static inline void wr_be32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static void mkdir_p(const char *path)
{
	char tmp[512];
	size_t n = strlen(path);
	if (n == 0 || n >= sizeof(tmp)) return;
	memcpy(tmp, path, n + 1);
	for (size_t i = 1; i < n; i++) {
		if (tmp[i] == '/') {
			tmp[i] = 0;
			mkdir(tmp, 0755);
			tmp[i] = '/';
		}
	}
	mkdir(tmp, 0755);
}

static char *xstrdup(const char *s)
{
	if (!s) s = "";
	size_t n = strlen(s) + 1;
	char *r = (char *)malloc(n);
	if (r) memcpy(r, s, n);
	return r;
}

/* ============================================================================
 * 2. SHA-512, HMAC-SHA512, PBKDF2-HMAC-SHA512 & AES-256-CBC (for SQLCipher 4)
 * ========================================================================== */

static const uint64_t SHA512_K[80] = {
	0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,
	0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
	0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,
	0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
	0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,
	0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
	0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,
	0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
	0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,
	0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
	0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,
	0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
	0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,
	0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
	0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,
	0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
	0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,
	0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
	0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,
	0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL
};

struct sha512_ctx {
	uint64_t h[8];
	uint64_t total;
	uint8_t buf[128];
	size_t buflen;
};

static inline uint64_t ror64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

static void sha512_compress(struct sha512_ctx *c, const uint8_t *blk)
{
	uint64_t w[80], a, b, cc, d, e, f, g, hh;
	for (int i = 0; i < 16; i++) w[i] = rd_be64(blk + i * 8);
	for (int i = 16; i < 80; i++) {
		uint64_t s0 = ror64(w[i-15], 1) ^ ror64(w[i-15], 8) ^ (w[i-15] >> 7);
		uint64_t s1 = ror64(w[i-2], 19) ^ ror64(w[i-2], 61) ^ (w[i-2] >> 6);
		w[i] = w[i-16] + s0 + w[i-7] + s1;
	}
	a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3];
	e = c->h[4]; f = c->h[5]; g = c->h[6]; hh = c->h[7];
	for (int i = 0; i < 80; i++) {
		uint64_t S1 = ror64(e, 14) ^ ror64(e, 18) ^ ror64(e, 41);
		uint64_t ch = (e & f) ^ ((~e) & g);
		uint64_t t1 = hh + S1 + ch + SHA512_K[i] + w[i];
		uint64_t S0 = ror64(a, 28) ^ ror64(a, 34) ^ ror64(a, 39);
		uint64_t maj = (a & b) ^ (a & cc) ^ (b & cc);
		uint64_t t2 = S0 + maj;
		hh = g; g = f; f = e; e = d + t1;
		d = cc; cc = b; b = a; a = t1 + t2;
	}
	c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
	c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += hh;
}

static void sha512_init(struct sha512_ctx *c)
{
	static const uint64_t iv[8] = {
		0x6a09e667f3bcc908ULL,0xbb67ae8584caa73bULL,0x3c6ef372fe94f82bULL,0xa54ff53a5f1d36f1ULL,
		0x510e527fade682d1ULL,0x9b05688c2b3e6c1fULL,0x1f83d9abfb41bd6bULL,0x5be0cd19137e2179ULL
	};
	memcpy(c->h, iv, sizeof(iv));
	c->total = 0;
	c->buflen = 0;
}

static void sha512_update(struct sha512_ctx *c, const uint8_t *data, size_t len)
{
	c->total += len;
	if (c->buflen) {
		size_t take = 128 - c->buflen;
		if (take > len) take = len;
		memcpy(c->buf + c->buflen, data, take);
		c->buflen += take;
		data += take;
		len -= take;
		if (c->buflen == 128) { sha512_compress(c, c->buf); c->buflen = 0; }
	}
	while (len >= 128) { sha512_compress(c, data); data += 128; len -= 128; }
	if (len) { memcpy(c->buf, data, len); c->buflen = len; }
}

static void sha512_final(struct sha512_ctx *c, uint8_t out[64])
{
	uint64_t bits = c->total * 8;
	uint8_t pad = 0x80;
	sha512_update(c, &pad, 1);
	uint8_t z = 0;
	while (c->buflen != 112) sha512_update(c, &z, 1);
	uint8_t lenb[16];
	memset(lenb, 0, 8);
	for (int i = 0; i < 8; i++) lenb[8 + i] = (uint8_t)(bits >> (56 - i * 8));
	sha512_update(c, lenb, 16);
	for (int i = 0; i < 8; i++) {
		wr_be32(out + i * 8, (uint32_t)(c->h[i] >> 32));
		wr_be32(out + i * 8 + 4, (uint32_t)c->h[i]);
	}
}

static void hmac_sha512_pre(const uint8_t *key, size_t klen, struct sha512_ctx *ictx, struct sha512_ctx *octx)
{
	uint8_t kb[128], pad[128];
	memset(kb, 0, 128);
	if (klen > 128) {
		struct sha512_ctx t;
		sha512_init(&t);
		sha512_update(&t, key, klen);
		sha512_final(&t, kb);
	} else {
		memcpy(kb, key, klen);
	}
	for (int i = 0; i < 128; i++) pad[i] = kb[i] ^ 0x36;
	sha512_init(ictx);
	sha512_update(ictx, pad, 128);
	for (int i = 0; i < 128; i++) pad[i] = kb[i] ^ 0x5c;
	sha512_init(octx);
	sha512_update(octx, pad, 128);
}

static void pbkdf2_hmac_sha512(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen,
			       uint32_t iters, uint8_t *out, size_t outlen)
{
	struct sha512_ctx ictx, octx, c1, c2;
	hmac_sha512_pre(pw, pwlen, &ictx, &octx);
	uint32_t blk = 1;
	size_t off = 0;
	while (off < outlen) {
		uint8_t u[64], t[64], be[4];
		wr_be32(be, blk++);
		c1 = ictx;
		sha512_update(&c1, salt, slen);
		sha512_update(&c1, be, 4);
		sha512_final(&c1, u);
		c2 = octx;
		sha512_update(&c2, u, 64);
		sha512_final(&c2, u);
		memcpy(t, u, 64);
		for (uint32_t i = 1; i < iters; i++) {
			c1 = ictx;
			sha512_update(&c1, u, 64);
			sha512_final(&c1, u);
			c2 = octx;
			sha512_update(&c2, u, 64);
			sha512_final(&c2, u);
			for (int j = 0; j < 64; j++) t[j] ^= u[j];
		}
		size_t take = outlen - off;
		if (take > 64) take = 64;
		memcpy(out + off, t, take);
		off += take;
	}
}

/* Compact AES-256 Decrypt (FIPS 197) */
static uint8_t aes_sbox[256], aes_rsbox[256];
static int aes_inited = 0;

static uint8_t gf_mul(uint8_t a, uint8_t b)
{
	uint8_t p = 0;
	for (int i = 0; i < 8; i++) {
		if (b & 1) p ^= a;
		uint8_t hi = a & 0x80;
		a <<= 1;
		if (hi) a ^= 0x1b;
		b >>= 1;
	}
	return p;
}

static void aes_init_tables(void)
{
	if (aes_inited) return;
	uint8_t p = 1, q = 1;
	do {
		p = (uint8_t)(p ^ (p << 1) ^ ((p & 0x80) ? 0x1b : 0));
		q ^= (uint8_t)(q << 1);
		q ^= (uint8_t)(q << 2);
		q ^= (uint8_t)(q << 4);
		q ^= (uint8_t)((q & 0x80) ? 0x09 : 0);
		uint8_t xf = (uint8_t)(q ^ ((q << 1) | (q >> 7)) ^ ((q << 2) | (q >> 6)) ^
				       ((q << 3) | (q >> 5)) ^ ((q << 4) | (q >> 4)) ^ 0x63);
		aes_sbox[p] = xf;
		aes_rsbox[xf] = p;
	} while (p != 1);
	aes_sbox[0] = 0x63;
	aes_rsbox[0x63] = 0;
	aes_inited = 1;
}

static void aes256_expand_key(const uint8_t key[32], uint8_t rk[240])
{
	static const uint8_t rcon[8] = { 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80 };
	aes_init_tables();
	memcpy(rk, key, 32);
	int rc = 0;
	for (int i = 8; i < 60; i++) {
		uint8_t t[4];
		memcpy(t, rk + (i - 1) * 4, 4);
		if (i % 8 == 0) {
			uint8_t tmp = t[0];
			t[0] = aes_sbox[t[1]] ^ rcon[rc++];
			t[1] = aes_sbox[t[2]];
			t[2] = aes_sbox[t[3]];
			t[3] = aes_sbox[tmp];
		} else if (i % 8 == 4) {
			for (int j = 0; j < 4; j++) t[j] = aes_sbox[t[j]];
		}
		for (int j = 0; j < 4; j++) rk[i * 4 + j] = rk[(i - 8) * 4 + j] ^ t[j];
	}
}

static void aes256_decrypt_block(const uint8_t rk[240], const uint8_t in[16], uint8_t out[16])
{
	uint8_t s[16];
	for (int i = 0; i < 16; i++) s[i] = in[i] ^ rk[14 * 16 + i];
	for (int r = 13; r >= 0; r--) {
		/* InvShiftRows */
		uint8_t t = s[13]; s[13] = s[9]; s[9] = s[5]; s[5] = s[1]; s[1] = t;
		t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
		t = s[3]; s[3] = s[7]; s[7] = s[11]; s[11] = s[15]; s[15] = t;
		/* InvSubBytes + AddRoundKey */
		for (int i = 0; i < 16; i++) s[i] = aes_rsbox[s[i]] ^ rk[r * 16 + i];
		if (r > 0) {
			for (int c = 0; c < 4; c++) {
				uint8_t *col = s + c * 4;
				uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
				col[0] = gf_mul(a0, 14) ^ gf_mul(a1, 11) ^ gf_mul(a2, 13) ^ gf_mul(a3, 9);
				col[1] = gf_mul(a0, 9)  ^ gf_mul(a1, 14) ^ gf_mul(a2, 11) ^ gf_mul(a3, 13);
				col[2] = gf_mul(a0, 13) ^ gf_mul(a1, 9)  ^ gf_mul(a2, 14) ^ gf_mul(a3, 11);
				col[3] = gf_mul(a0, 11) ^ gf_mul(a1, 13) ^ gf_mul(a2, 9)  ^ gf_mul(a3, 14);
			}
		}
	}
	memcpy(out, s, 16);
}

static void aes256_cbc_decrypt(const uint8_t rk[240], const uint8_t iv[16], const uint8_t *in, uint8_t *out, size_t len)
{
	uint8_t prev[16], blk[16];
	memcpy(prev, iv, 16);
	for (size_t off = 0; off + 16 <= len; off += 16) {
		aes256_decrypt_block(rk, in + off, blk);
		for (int i = 0; i < 16; i++) out[off + i] = blk[i] ^ prev[i];
		memcpy(prev, in + off, 16);
	}
}

/* ============================================================================
 * 3. Compact RFC 1950 / 1951 Zlib Inflater (for Engine DJ Qt blobs)
 * ========================================================================== */

struct inf_bs {
	const uint8_t *src;
	size_t len, pos;
	uint32_t bitbuf;
	int bitcnt;
};

static inline uint32_t bs_bits(struct inf_bs *b, int n)
{
	while (b->bitcnt < n) {
		if (b->pos >= b->len) return 0;
		b->bitbuf |= (uint32_t)b->src[b->pos++] << b->bitcnt;
		b->bitcnt += 8;
	}
	uint32_t v = b->bitbuf & ((1u << n) - 1u);
	b->bitbuf >>= n;
	b->bitcnt -= n;
	return v;
}

struct huff {
	uint16_t count[16];
	uint16_t sym[288];
};

static int huff_build(struct huff *h, const uint8_t *lens, int n)
{
	uint16_t offs[16];
	memset(h->count, 0, sizeof(h->count));
	for (int i = 0; i < n; i++) if (lens[i] < 16) h->count[lens[i]]++;
	if (h->count[0] == n) return 0;
	int left = 1;
	for (int i = 1; i <= 15; i++) {
		left <<= 1;
		left -= h->count[i];
		if (left < 0) return -1;
	}
	offs[1] = 0;
	for (int i = 1; i < 15; i++) offs[i + 1] = (uint16_t)(offs[i] + h->count[i]);
	for (int i = 0; i < n; i++) {
		if (lens[i]) h->sym[offs[lens[i]]++] = (uint16_t)i;
	}
	return 0;
}

static int huff_dec(struct inf_bs *b, const struct huff *h)
{
	int code = 0, first = 0, idx = 0;
	for (int len = 1; len <= 15; len++) {
		code |= (int)bs_bits(b, 1);
		int cnt = h->count[len];
		if (code - cnt < first) return h->sym[idx + (code - first)];
		idx += cnt;
		first = (first + cnt) << 1;
		code <<= 1;
	}
	return -1;
}

static int inflate_raw(const uint8_t *src, size_t srclen, uint8_t **out_ptr, size_t *out_len)
{
	static const uint16_t lbase[29] = {
		3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
	};
	static const uint8_t lext[29] = {
		0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
	};
	static const uint16_t dbase[30] = {
		1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
	};
	static const uint8_t dext[30] = {
		0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
	};
	static const uint8_t ord[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };

	struct inf_bs b = { src, srclen, 0, 0, 0 };
	size_t cap = srclen * 4 + 256, sz = 0;
	if (cap > 4 * 1024 * 1024) cap = 4 * 1024 * 1024;
	uint8_t *out = (uint8_t *)malloc(cap);
	if (!out) return -1;

	int final_blk = 0;
	while (!final_blk) {
		final_blk = (int)bs_bits(&b, 1);
		int btype = (int)bs_bits(&b, 2);
		if (btype == 0) {
			b.bitbuf = 0; b.bitcnt = 0;
			if (b.pos + 4 > b.len) goto fail;
			uint16_t len = rd_le16(b.src + b.pos);
			uint16_t nlen = rd_le16(b.src + b.pos + 2);
			b.pos += 4;
			if ((uint16_t)~len != nlen || b.pos + len > b.len) goto fail;
			if (sz + len > cap) {
				while (sz + len > cap) cap *= 2;
				if (cap > 8 * 1024 * 1024) goto fail;
				uint8_t *no = (uint8_t *)realloc(out, cap);
				if (!no) goto fail;
				out = no;
			}
			memcpy(out + sz, b.src + b.pos, len);
			sz += len; b.pos += len;
		} else if (btype == 1 || btype == 2) {
			struct huff hl, hd;
			if (btype == 1) {
				uint8_t ll[288], dl[32];
				for (int i = 0; i < 144; i++) ll[i] = 8;
				for (int i = 144; i < 256; i++) ll[i] = 9;
				for (int i = 256; i < 280; i++) ll[i] = 7;
				for (int i = 280; i < 288; i++) ll[i] = 8;
				for (int i = 0; i < 32; i++) dl[i] = 5;
				huff_build(&hl, ll, 288);
				huff_build(&hd, dl, 32);
			} else {
				int hlit = (int)bs_bits(&b, 5) + 257;
				int hdist = (int)bs_bits(&b, 5) + 1;
				int hclen = (int)bs_bits(&b, 4) + 4;
				if (hlit > 286 || hdist > 30) goto fail;
				uint8_t cl[19];
				memset(cl, 0, sizeof(cl));
				for (int i = 0; i < hclen; i++) cl[ord[i]] = (uint8_t)bs_bits(&b, 3);
				struct huff hc;
				if (huff_build(&hc, cl, 19) < 0) goto fail;
				uint8_t lens[320];
				int idx = 0, tot = hlit + hdist;
				while (idx < tot) {
					int s = huff_dec(&b, &hc);
					if (s < 0) goto fail;
					if (s < 16) {
						lens[idx++] = (uint8_t)s;
					} else {
						uint8_t val = 0;
						int rep = 0;
						if (s == 16) {
							if (idx == 0) goto fail;
							val = lens[idx - 1];
							rep = 3 + (int)bs_bits(&b, 2);
						} else if (s == 17) {
							rep = 3 + (int)bs_bits(&b, 3);
						} else {
							rep = 11 + (int)bs_bits(&b, 7);
						}
						if (idx + rep > tot) goto fail;
						while (rep--) lens[idx++] = val;
					}
				}
				if (huff_build(&hl, lens, hlit) < 0) goto fail;
				if (huff_build(&hd, lens + hlit, hdist) < 0) goto fail;
			}
			for (;;) {
				int s = huff_dec(&b, &hl);
				if (s < 0) goto fail;
				if (s < 256) {
					if (sz + 1 > cap) {
						cap *= 2;
						if (cap > 8 * 1024 * 1024) goto fail;
						uint8_t *no = (uint8_t *)realloc(out, cap);
						if (!no) goto fail;
						out = no;
					}
					out[sz++] = (uint8_t)s;
				} else if (s == 256) {
					break;
				} else {
					s -= 257;
					if (s >= 29) goto fail;
					int len = lbase[s] + (int)bs_bits(&b, lext[s]);
					int ds = huff_dec(&b, &hd);
					if (ds < 0 || ds >= 30) goto fail;
					int dist = dbase[ds] + (int)bs_bits(&b, dext[ds]);
					if ((size_t)dist > sz) goto fail;
					if (sz + (size_t)len > cap) {
						while (sz + (size_t)len > cap) cap *= 2;
						if (cap > 8 * 1024 * 1024) goto fail;
						uint8_t *no = (uint8_t *)realloc(out, cap);
						if (!no) goto fail;
						out = no;
					}
					for (int k = 0; k < len; k++) out[sz + k] = out[sz + k - dist];
					sz += (size_t)len;
				}
			}
		} else {
			goto fail;
		}
	}
	*out_ptr = out;
	*out_len = sz;
	return 0;
fail:
	free(out);
	return -1;
}

/* Qt qUncompress: 4-byte BE expected size + RFC 1950 zlib stream */
static int qt_zlib_uncompress(const uint8_t *blob, size_t len, uint8_t **out_ptr, size_t *out_len)
{
	if (len < 6) return -1;
	const uint8_t *z = blob + 4;
	size_t zlen = len - 4;
	if ((z[0] & 0x0f) != 8 || (((uint16_t)z[0] << 8 | z[1]) % 31) != 0) return -1;
	size_t hdr = (z[1] & 0x20) ? 6 : 2;
	if (hdr >= zlen) return -1;
	return inflate_raw(z + hdr, zlen - hdr, out_ptr, out_len);
}

/* ============================================================================
 * 4. Pure-C Read-Only SQLite3 (+ SQLCipher 4) B-Tree Reader
 * ========================================================================== */

#define SQ_CACHE_N 16
#define SQ_MAX_COLS 96

struct sq_db {
	int fd;
	uint64_t fsize;
	uint32_t page_size;
	uint32_t usable_size;
	uint32_t num_pages;
	int encrypted;
	uint8_t aes_rk[240];
	uint32_t cache_pg[SQ_CACHE_N];
	uint8_t *cache_buf[SQ_CACHE_N];
	uint32_t cache_rr;
};

struct sq_val {
	int type;		/* 0=NULL, 1=INT, 2=FLOAT, 3=TEXT, 4=BLOB */
	int64_t i;
	double f;
	const uint8_t *p;
	uint32_t len;
};

struct sq_table_info {
	uint32_t root_page;
	int ncols;
	char col_names[SQ_MAX_COLS][48];
};

static int sq_read_varint(const uint8_t *p, const uint8_t *end, uint64_t *out)
{
	uint64_t v = 0;
	for (int i = 0; i < 8; i++) {
		if (p + i >= end) return 0;
		v = (v << 7) | (p[i] & 0x7fu);
		if (!(p[i] & 0x80u)) { *out = v; return i + 1; }
	}
	if (p + 8 >= end) return 0;
	v = (v << 8) | p[8];
	*out = v;
	return 9;
}

static int sq_open(struct sq_db *db, const char *path, const uint8_t *sqlcipher_pw, size_t pw_len)
{
	memset(db, 0, sizeof(*db));
	db->fd = open(path, O_RDONLY);
	if (db->fd < 0) return -1;
	struct stat st;
	if (fstat(db->fd, &st) != 0 || st.st_size < 512) { close(db->fd); db->fd = -1; return -1; }
	db->fsize = (uint64_t)st.st_size;

	uint8_t p1[4096];
	ssize_t n = pread(db->fd, p1, sizeof(p1), 0);
	if (n < 512) { close(db->fd); db->fd = -1; return -1; }

	if (memcmp(p1, "SQLite format 3\0", 16) == 0) {
		db->encrypted = 0;
		uint32_t ps = rd_be16(p1 + 16);
		if (ps == 1) ps = 65536;
		if (ps < 512 || ps > 65536) { close(db->fd); db->fd = -1; return -1; }
		db->page_size = ps;
		db->usable_size = ps - p1[20];
	} else if (sqlcipher_pw && pw_len > 0 && n == 4096) {
		/* SQLCipher 4 defaults: page_size=4096, PBKDF2-HMAC-SHA512 256000 iters, reserve=80 (16 IV + 64 HMAC) */
		uint8_t key[32], dec[4096];
		pbkdf2_hmac_sha512(sqlcipher_pw, pw_len, p1, 16, 256000, key, 32);
		aes256_expand_key(key, db->aes_rk);
		memcpy(dec, "SQLite format 3\0", 16);
		aes256_cbc_decrypt(db->aes_rk, p1 + 4016, p1 + 16, dec + 16, 4000);
		uint32_t ps = rd_be16(dec + 16);
		if (ps != 4096 || (dec[18] != 1 && dec[18] != 2) || (dec[19] != 1 && dec[19] != 2) || dec[20] != 80) {
			close(db->fd); db->fd = -1; return -1;
		}
		db->encrypted = 1;
		db->page_size = 4096;
		db->usable_size = 4096 - 80;
	} else {
		close(db->fd); db->fd = -1; return -1;
	}
	db->num_pages = (uint32_t)(db->fsize / db->page_size);
	return 0;
}

static void sq_close(struct sq_db *db)
{
	if (db->fd >= 0) close(db->fd);
	for (int i = 0; i < SQ_CACHE_N; i++) free(db->cache_buf[i]);
	memset(db, 0, sizeof(*db));
	db->fd = -1;
}

static const uint8_t *sq_get_page(struct sq_db *db, uint32_t pgno)
{
	if (pgno == 0 || pgno > db->num_pages) return NULL;
	for (int i = 0; i < SQ_CACHE_N; i++) {
		if (db->cache_pg[i] == pgno && db->cache_buf[i]) return db->cache_buf[i];
	}
	uint32_t slot = db->cache_rr++ % SQ_CACHE_N;
	if (!db->cache_buf[slot]) {
		db->cache_buf[slot] = (uint8_t *)malloc(db->page_size);
		if (!db->cache_buf[slot]) return NULL;
	}
	uint8_t *buf = db->cache_buf[slot];
	off_t off = (off_t)(pgno - 1) * (off_t)db->page_size;
	if (!db->encrypted) {
		if (pread(db->fd, buf, db->page_size, off) != (ssize_t)db->page_size) return NULL;
	} else {
		uint8_t raw[4096];
		if (pread(db->fd, raw, 4096, off) != 4096) return NULL;
		if (pgno == 1) {
			memcpy(buf, "SQLite format 3\0", 16);
			aes256_cbc_decrypt(db->aes_rk, raw + 4016, raw + 16, buf + 16, 4000);
		} else {
			aes256_cbc_decrypt(db->aes_rk, raw + 4016, raw, buf, 4016);
		}
	}
	db->cache_pg[slot] = pgno;
	return buf;
}

static int64_t sq_read_be_int(const uint8_t *p, int n)
{
	int64_t v = (p[0] & 0x80) ? -1 : 0;
	for (int i = 0; i < n; i++) v = (v << 8) | p[i];
	return v;
}

typedef void (*sq_row_cb)(int64_t rowid, const struct sq_val *cols, int ncols, void *ctx);

static void sq_parse_record(const uint8_t *rec, size_t reclen, int64_t rowid, sq_row_cb cb, void *ctx)
{
	const uint8_t *end = rec + reclen;
	uint64_t hdr_len = 0;
	int n = sq_read_varint(rec, end, &hdr_len);
	if (!n || hdr_len > reclen) return;
	const uint8_t *hp = rec + n;
	const uint8_t *hend = rec + hdr_len;
	const uint8_t *dp = hend;
	struct sq_val cols[SQ_MAX_COLS];
	int ncols = 0;

	while (hp < hend && ncols < SQ_MAX_COLS) {
		uint64_t st = 0;
		int k = sq_read_varint(hp, hend, &st);
		if (!k) break;
		hp += k;
		struct sq_val *v = &cols[ncols++];
		memset(v, 0, sizeof(*v));
		if (st == 0) {
			v->type = 0;
		} else if (st >= 1 && st <= 6) {
			static const int sz[7] = { 0, 1, 2, 3, 4, 6, 8 };
			int b = sz[st];
			if (dp + b > end) return;
			v->type = 1;
			v->i = sq_read_be_int(dp, b);
			dp += b;
		} else if (st == 7) {
			if (dp + 8 > end) return;
			v->type = 2;
			v->f = rd_be_f64(dp);
			dp += 8;
		} else if (st == 8 || st == 9) {
			v->type = 1;
			v->i = (st == 9) ? 1 : 0;
		} else if (st >= 12) {
			uint32_t blen = (uint32_t)((st - 12) / 2);
			if (dp + blen > end) return;
			v->type = (st & 1) ? 3 : 4;
			v->p = dp;
			v->len = blen;
			dp += blen;
		}
	}
	cb(rowid, cols, ncols, ctx);
}

static void sq_scan_btree_rec(struct sq_db *db, uint32_t pgno, int depth, sq_row_cb cb, void *ctx)
{
	if (depth > 20 || pgno == 0 || pgno > db->num_pages) return;
	const uint8_t *pg = sq_get_page(db, pgno);
	if (!pg) return;
	uint32_t base = (pgno == 1) ? 100u : 0u;
	uint8_t ptype = pg[base];
	uint16_t ncells = rd_be16(pg + base + 3);
	uint32_t ptr_off = base + ((ptype == 0x05) ? 12u : 8u);

	if (ptype == 0x05) {
		/* Interior table b-tree page: copy child list before recursing (cache eviction!) */
		uint32_t *kids = (uint32_t *)malloc(((size_t)ncells + 1) * sizeof(uint32_t));
		if (!kids) return;
		for (uint16_t i = 0; i < ncells; i++) {
			uint16_t cell = rd_be16(pg + ptr_off + i * 2);
			kids[i] = (cell + 4 <= db->usable_size) ? rd_be32(pg + cell) : 0;
		}
		kids[ncells] = rd_be32(pg + base + 8);
		for (uint16_t i = 0; i <= ncells; i++) {
			if (kids[i]) sq_scan_btree_rec(db, kids[i], depth + 1, cb, ctx);
		}
		free(kids);
	} else if (ptype == 0x0d) {
		/* Leaf table b-tree page: copy page locally so overflow fetches don't evict it */
		uint8_t *local_pg = (uint8_t *)malloc(db->page_size);
		if (!local_pg) return;
		memcpy(local_pg, pg, db->page_size);
		uint32_t U = db->usable_size;
		uint32_t X = U - 35;
		uint32_t M = ((U - 12) * 32 / 255) - 23;
		const uint8_t *pend = local_pg + U;

		for (uint16_t i = 0; i < ncells; i++) {
			if (ptr_off + i * 2 + 2 > U) break;
			uint16_t cell = rd_be16(local_pg + ptr_off + i * 2);
			if (cell >= U) continue;
			const uint8_t *p = local_pg + cell;
			uint64_t plen = 0, rowid = 0;
			int n1 = sq_read_varint(p, pend, &plen);
			if (!n1) continue;
			p += n1;
			int n2 = sq_read_varint(p, pend, &rowid);
			if (!n2) continue;
			p += n2;
			if (plen > 8 * 1024 * 1024) continue;

			if (plen <= X) {
				if (p + plen <= pend)
					sq_parse_record(p, (size_t)plen, (int64_t)rowid, cb, ctx);
			} else {
				uint32_t K = M + (uint32_t)((plen - M) % (U - 4));
				uint32_t on_pg = (K <= X) ? K : M;
				if (p + on_pg + 4 > pend) continue;
				uint8_t *full = (uint8_t *)malloc((size_t)plen);
				if (!full) continue;
				memcpy(full, p, on_pg);
				uint32_t got = on_pg;
				uint32_t ov = rd_be32(p + on_pg);
				int guard = 0;
				while (got < plen && ov != 0 && guard++ < 4096) {
					const uint8_t *op = sq_get_page(db, ov);
					if (!op) break;
					ov = rd_be32(op);
					uint32_t take = (uint32_t)(plen - got);
					if (take > U - 4) take = U - 4;
					memcpy(full + got, op + 4, take);
					got += take;
				}
				if (got == plen) sq_parse_record(full, (size_t)plen, (int64_t)rowid, cb, ctx);
				free(full);
			}
		}
		free(local_pg);
	}
}

/* Parse CREATE TABLE (...) DDL into ordered column names */
static void sq_parse_ddl_cols(const char *sql, size_t sqllen, struct sq_table_info *ti)
{
	ti->ncols = 0;
	const char *p = (const char *)memchr(sql, '(', sqllen);
	if (!p) return;
	p++;
	const char *end = sql + sqllen;
	int depth = 1;
	while (p < end && depth > 0 && ti->ncols < SQ_MAX_COLS) {
		while (p < end && (isspace((unsigned char)*p) || *p == ',')) p++;
		if (p >= end || *p == ')') break;
		/* Grab first identifier (may be quoted with ", `, [ ]) */
		char name[48];
		int nl = 0;
		char q = 0;
		if (*p == '"' || *p == '`' || *p == '[' || *p == '\'') {
			q = (*p == '[') ? ']' : *p;
			p++;
			while (p < end && *p != q) {
				if (nl < 47) name[nl++] = *p;
				p++;
			}
			if (p < end) p++;
		} else {
			while (p < end && (isalnum((unsigned char)*p) || *p == '_')) {
				if (nl < 47) name[nl++] = *p;
				p++;
			}
		}
		name[nl] = 0;
		/* Skip table-level constraints */
		if (nl > 0 && strcasecmp(name, "PRIMARY") != 0 && strcasecmp(name, "FOREIGN") != 0 &&
		    strcasecmp(name, "UNIQUE") != 0 && strcasecmp(name, "CHECK") != 0 &&
		    strcasecmp(name, "CONSTRAINT") != 0) {
			strcpy(ti->col_names[ti->ncols++], name);
		}
		/* Advance to next top-level comma or closing paren */
		int in_q = 0;
		char qc = 0;
		while (p < end && depth > 0) {
			if (in_q) {
				if (*p == qc) in_q = 0;
			} else {
				if (*p == '\'' || *p == '"') { in_q = 1; qc = *p; }
				else if (*p == '(') depth++;
				else if (*p == ')') { depth--; if (depth == 0) break; }
				else if (*p == ',' && depth == 1) { p++; break; }
			}
			p++;
		}
	}
}

static int sq_col_idx(const struct sq_table_info *ti, const char *name)
{
	for (int i = 0; i < ti->ncols; i++) {
		if (strcasecmp(ti->col_names[i], name) == 0) return i;
	}
	return -1;
}

struct sq_find_ctx {
	const char *target;
	struct sq_table_info *out;
	int found;
};

static void sq_master_cb(int64_t rowid, const struct sq_val *c, int nc, void *vctx)
{
	(void)rowid;
	struct sq_find_ctx *ctx = (struct sq_find_ctx *)vctx;
	if (ctx->found || nc < 5) return;
	if (c[0].type != 3 || c[0].len != 5 || memcmp(c[0].p, "table", 5) != 0) return;
	if (c[1].type != 3) return;
	if (c[1].len == strlen(ctx->target) && strncasecmp((const char *)c[1].p, ctx->target, c[1].len) == 0) {
		ctx->out->root_page = (c[3].type == 1) ? (uint32_t)c[3].i : 0;
		if (c[4].type == 3) sq_parse_ddl_cols((const char *)c[4].p, c[4].len, ctx->out);
		ctx->found = 1;
	}
}

static int sq_find_table(struct sq_db *db, const char *name, struct sq_table_info *out)
{
	memset(out, 0, sizeof(*out));
	struct sq_find_ctx ctx = { name, out, 0 };
	sq_scan_btree_rec(db, 1, 0, sq_master_cb, &ctx);
	return ctx.found && out->root_page > 0 ? 0 : -1;
}

static int64_t sq_get_i64(const struct sq_val *c, int nc, int idx, int64_t def)
{
	if (idx < 0 || idx >= nc) return def;
	if (c[idx].type == 1) return c[idx].i;
	if (c[idx].type == 2) return (int64_t)c[idx].f;
	return def;
}

static double sq_get_f64(const struct sq_val *c, int nc, int idx, double def)
{
	if (idx < 0 || idx >= nc) return def;
	if (c[idx].type == 2) return c[idx].f;
	if (c[idx].type == 1) return (double)c[idx].i;
	return def;
}

static void sq_get_str(const struct sq_val *c, int nc, int idx, char *buf, size_t bsz)
{
	buf[0] = 0;
	if (idx < 0 || idx >= nc || c[idx].type != 3 || !c[idx].p) return;
	size_t n = c[idx].len;
	if (n >= bsz) n = bsz - 1;
	memcpy(buf, c[idx].p, n);
	buf[n] = 0;
}

/* ============================================================================
 * 5. In-Memory Canonical Library Representation
 * ========================================================================== */

#define MAX_TRACKS     8192
#define MAX_STR_TBL    4096
#define MAX_PLAYLISTS  512
#define MAX_PL_ENTRIES 32768
#define MAX_CUES_TRK   16

struct cue_pt {
	uint8_t is_hot;		/* 0 = memory cue, 1..8 = hot cue A..H */
	uint8_t is_loop;	/* 0 = cue, 1 = loop */
	uint32_t ms;
	uint32_t end_ms;
	uint8_t r, g, b;
};

struct lib_track {
	uint32_t id;
	int64_t src_id;
	char *title;
	char *file_path;	/* relative to USB root, starting with '/' */
	char *filename;
	char *analyze_path;	/* e.g. /PIONEER/USBANLZ/P000/00000001/ANLZ0000.DAT */
	char *comment;
	uint32_t artist_id, album_id, genre_id, key_id, label_id, artwork_id;
	uint8_t color_id, rating;
	uint32_t bpm100;
	uint32_t duration_s;
	uint32_t sample_rate;
	uint32_t bitrate;
	uint32_t file_size;
	uint16_t year, track_no, disc_no, bit_depth;
};

struct str_tbl {
	char **items;
	uint32_t *src_ids;
	uint32_t count, cap;
};

struct lib_playlist {
	uint32_t id;
	int64_t src_id;
	uint32_t parent_id;
	int64_t src_parent_id;
	uint32_t is_folder;
	uint32_t sort_order;
	char *name;
};

struct lib_pl_entry {
	uint32_t playlist_id;
	uint32_t track_id;
	uint32_t entry_index;
};

struct library {
	struct lib_track *tracks;
	uint32_t ntracks, cap_tracks;
	struct str_tbl artists, albums, genres, keys, labels, artworks;
	struct lib_playlist *playlists;
	uint32_t nplaylists, cap_playlists;
	struct lib_pl_entry *entries;
	uint32_t nentries, cap_entries;
};

static uint32_t str_tbl_add(struct str_tbl *t, const char *s, uint32_t src_id)
{
	if (!s || !s[0]) return 0;
	for (uint32_t i = 0; i < t->count; i++) {
		if (src_id && t->src_ids[i] == src_id) return i + 1;
		if (!src_id && strcmp(t->items[i], s) == 0) return i + 1;
	}
	if (t->count >= MAX_STR_TBL) return 0;
	if (t->count == t->cap) {
		uint32_t nc = t->cap ? t->cap * 2 : 64;
		if (nc > MAX_STR_TBL) nc = MAX_STR_TBL;
		t->items = (char **)realloc(t->items, nc * sizeof(char *));
		t->src_ids = (uint32_t *)realloc(t->src_ids, nc * sizeof(uint32_t));
		t->cap = nc;
	}
	t->items[t->count] = xstrdup(s);
	t->src_ids[t->count] = src_id;
	return ++t->count;
}

static uint32_t str_tbl_find_src(const struct str_tbl *t, uint32_t src_id)
{
	if (!src_id) return 0;
	for (uint32_t i = 0; i < t->count; i++) {
		if (t->src_ids[i] == src_id) return i + 1;
	}
	return 0;
}

static struct lib_track *lib_add_track(struct library *lib)
{
	if (lib->ntracks >= MAX_TRACKS) return NULL;
	if (lib->ntracks == lib->cap_tracks) {
		uint32_t nc = lib->cap_tracks ? lib->cap_tracks * 2 : 128;
		if (nc > MAX_TRACKS) nc = MAX_TRACKS;
		lib->tracks = (struct lib_track *)realloc(lib->tracks, nc * sizeof(struct lib_track));
		lib->cap_tracks = nc;
	}
	struct lib_track *t = &lib->tracks[lib->ntracks++];
	memset(t, 0, sizeof(*t));
	t->id = lib->ntracks;
	t->sample_rate = 44100;
	t->bit_depth = 16;
	t->bitrate = 320;
	return t;
}

static uint32_t lib_add_playlist(struct library *lib, int64_t src_id, int64_t src_parent, uint32_t is_folder, const char *name)
{
	if (lib->nplaylists >= MAX_PLAYLISTS) return 0;
	if (lib->nplaylists == lib->cap_playlists) {
		uint32_t nc = lib->cap_playlists ? lib->cap_playlists * 2 : 32;
		if (nc > MAX_PLAYLISTS) nc = MAX_PLAYLISTS;
		lib->playlists = (struct lib_playlist *)realloc(lib->playlists, nc * sizeof(struct lib_playlist));
		lib->cap_playlists = nc;
	}
	struct lib_playlist *p = &lib->playlists[lib->nplaylists++];
	memset(p, 0, sizeof(*p));
	p->id = lib->nplaylists;
	p->src_id = src_id;
	p->src_parent_id = src_parent;
	p->is_folder = is_folder;
	p->sort_order = lib->nplaylists;
	p->name = xstrdup(name && name[0] ? name : "Playlist");
	return p->id;
}

static void lib_add_pl_entry(struct library *lib, uint32_t pl_id, uint32_t trk_id, uint32_t idx)
{
	if (!pl_id || !trk_id || lib->nentries >= MAX_PL_ENTRIES) return;
	if (lib->nentries == lib->cap_entries) {
		uint32_t nc = lib->cap_entries ? lib->cap_entries * 2 : 256;
		if (nc > MAX_PL_ENTRIES) nc = MAX_PL_ENTRIES;
		lib->entries = (struct lib_pl_entry *)realloc(lib->entries, nc * sizeof(struct lib_pl_entry));
		lib->cap_entries = nc;
	}
	struct lib_pl_entry *e = &lib->entries[lib->nentries++];
	e->playlist_id = pl_id;
	e->track_id = trk_id;
	e->entry_index = idx;
}

static uint32_t lib_find_track_by_src(const struct library *lib, int64_t src_id)
{
	for (uint32_t i = 0; i < lib->ntracks; i++) {
		if (lib->tracks[i].src_id == src_id) return lib->tracks[i].id;
	}
	return 0;
}

static uint32_t lib_find_track_by_path(const struct library *lib, const char *path)
{
	for (uint32_t i = 0; i < lib->ntracks; i++) {
		if (lib->tracks[i].file_path && strcasecmp(lib->tracks[i].file_path, path) == 0)
			return lib->tracks[i].id;
	}
	return 0;
}

/* Normalize USB path: replace '\' with '/', ensure leading '/', strip leading drive letter */
static void normalize_usb_path(const char *in, char *out, size_t osz)
{
	if (!in || !in[0]) { out[0] = 0; return; }
	/* Strip Windows drive prefix like "E:\" or "E:/" */
	if (isalpha((unsigned char)in[0]) && in[1] == ':' && (in[2] == '\\' || in[2] == '/'))
		in += 2;
	/* Strip leading "../" relative to Engine Library/Database2 */
	while (in[0] == '.' && in[1] == '.' && (in[2] == '/' || in[2] == '\\')) in += 3;
	size_t o = 0;
	if (in[0] != '/' && in[0] != '\\' && o + 1 < osz) out[o++] = '/';
	for (; *in && o + 1 < osz; in++) {
		char c = (*in == '\\') ? '/' : *in;
		if (c == '/' && o > 0 && out[o - 1] == '/') continue;
		out[o++] = c;
	}
	out[o] = 0;
}

static const char *path_basename(const char *p)
{
	const char *s = strrchr(p, '/');
	return s ? s + 1 : p;
}

/* ============================================================================
 * 6. Pioneer ANLZ0000.DAT & ANLZ0000.EXT Writer
 * ========================================================================== */

struct anlz_buf {
	uint8_t *d;
	size_t len, cap;
};

static void ab_put(struct anlz_buf *b, const void *src, size_t n)
{
	if (b->len + n > b->cap) {
		size_t nc = b->cap ? b->cap * 2 : 1024;
		while (nc < b->len + n) nc *= 2;
		b->d = (uint8_t *)realloc(b->d, nc);
		b->cap = nc;
	}
	memcpy(b->d + b->len, src, n);
	b->len += n;
}

static void ab_be16(struct anlz_buf *b, uint16_t v) { uint8_t t[2]; wr_be16(t, v); ab_put(b, t, 2); }
static void ab_be32(struct anlz_buf *b, uint32_t v) { uint8_t t[4]; wr_be32(t, v); ab_put(b, t, 4); }
static void ab_u8(struct anlz_buf *b, uint8_t v) { ab_put(b, &v, 1); }
static void ab_zero(struct anlz_buf *b, size_t n) { uint8_t z[64] = {0}; while (n) { size_t k = n > 64 ? 64 : n; ab_put(b, z, k); n -= k; } }

static void ab_add_ppth(struct anlz_buf *b, const char *path)
{
	/* UTF-16BE with trailing NUL */
	uint8_t u16[512];
	size_t n = 0;
	for (const uint8_t *p = (const uint8_t *)path; *p && n + 4 < sizeof(u16); ) {
		uint32_t cp = *p++;
		if ((cp & 0xe0) == 0xc0 && p[0]) { cp = ((cp & 0x1f) << 6) | (*p++ & 0x3f); }
		else if ((cp & 0xf0) == 0xe0 && p[0] && p[1]) {
			cp = ((cp & 0x0f) << 12) | ((p[0] & 0x3f) << 6) | (p[1] & 0x3f);
			p += 2;
		} else if ((cp & 0xf8) == 0xf0 && p[0] && p[1] && p[2]) {
			cp = 0x3f; p += 3;
		}
		wr_be16(u16 + n, (uint16_t)cp);
		n += 2;
	}
	u16[n++] = 0; u16[n++] = 0;
	uint32_t tag_len = 16 + (uint32_t)n;
	ab_put(b, "PPTH", 4);
	ab_be32(b, 16);
	ab_be32(b, tag_len);
	ab_be32(b, (uint32_t)n);
	ab_put(b, u16, n);
}

struct beat_entry {
	uint16_t beat_num;	/* 1..4 */
	uint16_t bpm100;
	uint32_t time_ms;
};

static void ab_add_pqtz(struct anlz_buf *b, const struct beat_entry *beats, uint32_t nbeats)
{
	if (!nbeats) return;
	uint32_t hdr_len = 24;
	uint32_t tag_len = hdr_len + nbeats * 8;
	ab_put(b, "PQTZ", 4);
	ab_be32(b, hdr_len);
	ab_be32(b, tag_len);
	ab_be32(b, 0);
	ab_be32(b, 0x00080000u);
	ab_be32(b, nbeats);
	for (uint32_t i = 0; i < nbeats; i++) {
		ab_be16(b, beats[i].beat_num);
		ab_be16(b, beats[i].bpm100);
		ab_be32(b, beats[i].time_ms);
	}
}

static void ab_add_pcob(struct anlz_buf *b, uint32_t list_type, const struct cue_pt *cues, int ncues)
{
	/* list_type: 0 = memory cues, 1 = hot cues */
	int cnt = 0;
	for (int i = 0; i < ncues; i++) {
		if ((list_type == 0 && cues[i].is_hot == 0) || (list_type == 1 && cues[i].is_hot >= 1 && cues[i].is_hot <= 8))
			cnt++;
	}
	uint32_t hdr_len = 24;
	uint32_t entry_len = 56;
	ab_put(b, "PCOB", 4);
	ab_be32(b, hdr_len);
	ab_be32(b, hdr_len + (uint32_t)cnt * entry_len);
	ab_be32(b, list_type);
	ab_be16(b, 0);
	ab_be16(b, (uint16_t)cnt);
	ab_be32(b, (uint32_t)(list_type == 0 ? cnt : 0xffffffffu));
	int idx = 0;
	for (int i = 0; i < ncues; i++) {
		if (!((list_type == 0 && cues[i].is_hot == 0) || (list_type == 1 && cues[i].is_hot >= 1 && cues[i].is_hot <= 8)))
			continue;
		ab_put(b, "PCPT", 4);
		ab_be32(b, 28);
		ab_be32(b, entry_len);
		ab_be32(b, cues[i].is_hot);
		ab_be32(b, cues[i].is_loop ? 4u : 0u);
		ab_be32(b, 0x00010000u);
		ab_be16(b, (uint16_t)(idx == 0 ? 0xffffu : idx - 1));
		ab_be16(b, (uint16_t)(idx + 1 < cnt ? idx + 1 : 0xffffu));
		ab_u8(b, cues[i].is_loop ? 2u : 1u);
		ab_u8(b, 0); ab_be16(b, 1000);
		ab_be32(b, cues[i].ms);
		ab_be32(b, cues[i].is_loop ? cues[i].end_ms : 0xffffffffu);
		ab_zero(b, 16);
		idx++;
	}
}

static void ab_add_pco2(struct anlz_buf *b, uint32_t list_type, const struct cue_pt *cues, int ncues)
{
	int cnt = 0;
	for (int i = 0; i < ncues; i++) {
		if ((list_type == 0 && cues[i].is_hot == 0) || (list_type == 1 && cues[i].is_hot >= 1 && cues[i].is_hot <= 8))
			cnt++;
	}
	uint32_t hdr_len = 20;
	uint32_t entry_len = 48;
	ab_put(b, "PCO2", 4);
	ab_be32(b, hdr_len);
	ab_be32(b, hdr_len + (uint32_t)cnt * entry_len);
	ab_be32(b, list_type);
	ab_be16(b, (uint16_t)cnt);
	ab_be16(b, 0);
	for (int i = 0; i < ncues; i++) {
		if (!((list_type == 0 && cues[i].is_hot == 0) || (list_type == 1 && cues[i].is_hot >= 1 && cues[i].is_hot <= 8)))
			continue;
		ab_put(b, "PCP2", 4);
		ab_be32(b, 16);
		ab_be32(b, entry_len);
		ab_be32(b, cues[i].is_hot);
		ab_u8(b, cues[i].is_loop ? 2u : 1u);
		ab_u8(b, 0); ab_be16(b, 1000);
		ab_be32(b, cues[i].ms);
		ab_be32(b, cues[i].is_loop ? cues[i].end_ms : 0xffffffffu);
		ab_u8(b, 0);		/* color_id */
		ab_zero(b, 7);
		ab_be16(b, 0); ab_be16(b, 0);	/* loop num/den */
		ab_be32(b, 0);		/* len_comment = 0 */
		ab_u8(b, 0);		/* color_code */
		ab_u8(b, cues[i].r);
		ab_u8(b, cues[i].g);
		ab_u8(b, cues[i].b);
	}
}

static void ab_add_pwav(struct anlz_buf *b, const uint8_t pwav[400])
{
	ab_put(b, "PWAV", 4);
	ab_be32(b, 20);
	ab_be32(b, 20 + 400);
	ab_be32(b, 400);
	ab_be32(b, 0x00010000u);
	ab_put(b, pwav, 400);
}

static void ab_add_pwv4(struct anlz_buf *b, const uint8_t *pwv4, uint32_t nentries)
{
	if (!pwv4 || !nentries) return;
	uint32_t hdr_len = 24;
	ab_put(b, "PWV4", 4);
	ab_be32(b, hdr_len);
	ab_be32(b, hdr_len + nentries * 6);
	ab_be32(b, 6);
	ab_be32(b, nentries);
	ab_be32(b, 0);
	ab_put(b, pwv4, nentries * 6);
}

static void ab_write_pmai(const char *filepath, struct anlz_buf *body)
{
	uint8_t hdr[28];
	memset(hdr, 0, sizeof(hdr));
	memcpy(hdr, "PMAI", 4);
	wr_be32(hdr + 4, 28);
	wr_be32(hdr + 8, 28 + (uint32_t)body->len);
	int fd = open(filepath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) return;
	(void)write(fd, hdr, sizeof(hdr));
	if (body->len) (void)write(fd, body->d, body->len);
	close(fd);
}

static void write_track_anlz(const char *out_dir, uint32_t trk_id, const char *file_path,
			     const struct beat_entry *beats, uint32_t nbeats,
			     const struct cue_pt *cues, int ncues,
			     const uint8_t *pwav400, const uint8_t *pwv4, uint32_t pwv4_n,
			     char *out_rel_path, size_t rsz)
{
	char dir[512], datp[560], extp[560];
	snprintf(dir, sizeof(dir), "%s/PIONEER/USBANLZ/P000/%08X", out_dir, trk_id);
	mkdir_p(dir);
	snprintf(out_rel_path, rsz, "/PIONEER/USBANLZ/P000/%08X/ANLZ0000.DAT", trk_id);
	snprintf(datp, sizeof(datp), "%s/ANLZ0000.DAT", dir);
	snprintf(extp, sizeof(extp), "%s/ANLZ0000.EXT", dir);

	struct anlz_buf dat = {0}, ext = {0};
	ab_add_ppth(&dat, file_path);
	if (nbeats) ab_add_pqtz(&dat, beats, nbeats);
	ab_add_pcob(&dat, 0, cues, ncues);
	ab_add_pcob(&dat, 1, cues, ncues);
	if (pwav400) ab_add_pwav(&dat, pwav400);
	ab_write_pmai(datp, &dat);
	free(dat.d);

	ab_add_ppth(&ext, file_path);
	ab_add_pco2(&ext, 0, cues, ncues);
	ab_add_pco2(&ext, 1, cues, ncues);
	if (pwv4 && pwv4_n) ab_add_pwv4(&ext, pwv4, pwv4_n);
	ab_write_pmai(extp, &ext);
	free(ext.d);
}

/* ============================================================================
 * 7. Pioneer DeviceSQL export.pdb Binary Writer (Spec-Compliant)
 * ========================================================================== */

#define PDB_PAGE_SIZE 4096u
#define PDB_HDR_SIZE  40u
#define PDB_NUM_TABLES 20u

/* Encode DeviceSQL string (short ASCII when pure ASCII len <= 126, else long UTF-16LE) */
static size_t dsql_encode_str(uint8_t *dst, size_t cap, const char *s)
{
	if (!s) s = "";
	size_t slen = strlen(s);
	int ascii = 1;
	for (size_t i = 0; i < slen; i++) {
		if ((uint8_t)s[i] >= 0x80 || (uint8_t)s[i] < 0x20) { ascii = 0; break; }
	}
	if (ascii && slen <= 126) {
		if (slen + 1 > cap) return 0;
		dst[0] = (uint8_t)(((slen + 1) << 1) | 1u);
		memcpy(dst + 1, s, slen);
		return slen + 1;
	}
	/* Long UTF-16LE (0x90, u16 total_len, 0x00, utf16le bytes) */
	uint8_t u16[512];
	size_t un = 0;
	for (const uint8_t *p = (const uint8_t *)s; *p && un + 2 <= sizeof(u16); ) {
		uint32_t cp = *p++;
		if ((cp & 0xe0) == 0xc0 && p[0]) { cp = ((cp & 0x1f) << 6) | (*p++ & 0x3f); }
		else if ((cp & 0xf0) == 0xe0 && p[0] && p[1]) {
			cp = ((cp & 0x0f) << 12) | ((p[0] & 0x3f) << 6) | (p[1] & 0x3f);
			p += 2;
		} else if ((cp & 0xf8) == 0xf0 && p[0] && p[1] && p[2]) {
			cp = 0x3f; p += 3;
		}
		wr_le16(u16 + un, (uint16_t)cp);
		un += 2;
	}
	if (4 + un > cap) return 0;
	dst[0] = 0x90;
	wr_le16(dst + 1, (uint16_t)(4 + un));
	dst[3] = 0x00;
	memcpy(dst + 4, u16, un);
	return 4 + un;
}

struct pdb_writer {
	uint8_t *pages;
	uint32_t npages, cap_pages;
	uint32_t tbl_first[PDB_NUM_TABLES];
	uint32_t tbl_last[PDB_NUM_TABLES];
	uint32_t seq;
};

static uint32_t pdb_alloc_page(struct pdb_writer *w)
{
	if (w->npages == w->cap_pages) {
		uint32_t nc = w->cap_pages ? w->cap_pages * 2 : 64;
		w->pages = (uint8_t *)realloc(w->pages, (size_t)nc * PDB_PAGE_SIZE);
		w->cap_pages = nc;
	}
	uint32_t idx = w->npages++;
	memset(w->pages + (size_t)idx * PDB_PAGE_SIZE, 0, PDB_PAGE_SIZE);
	return idx;
}

static void pdb_init_page(struct pdb_writer *w, uint32_t pgno, uint32_t type, uint8_t flags, uint32_t next_pg)
{
	uint8_t *p = w->pages + (size_t)pgno * PDB_PAGE_SIZE;
	wr_le32(p + 0, 0);
	wr_le32(p + 4, pgno);
	wr_le32(p + 8, type);
	wr_le32(p + 12, next_pg);
	wr_le32(p + 16, ++w->seq);
	wr_le32(p + 20, 0);
	p[27] = flags;
	wr_le16(p + 28, (uint16_t)(PDB_PAGE_SIZE - PDB_HDR_SIZE));
	wr_le16(p + 30, 0);
	wr_le16(p + 32, 0);
	wr_le16(p + 34, 0x1fff);
	wr_le16(p + 36, (flags & 0x40) ? 1004 : 0);
	wr_le16(p + 38, 0);
}

static void pdb_begin(struct pdb_writer *w)
{
	memset(w, 0, sizeof(*w));
	pdb_alloc_page(w);	/* page 0: database header */
	for (uint32_t t = 0; t < PDB_NUM_TABLES; t++) {
		uint32_t idx_pg = pdb_alloc_page(w);
		w->tbl_first[t] = idx_pg;
		w->tbl_last[t] = idx_pg;
		pdb_init_page(w, idx_pg, t, 0x64, 0);
	}
}

static void pdb_append_row(struct pdb_writer *w, uint32_t type, const uint8_t *row, uint32_t rlen)
{
	uint32_t aligned = (rlen + 3u) & ~3u;
	uint32_t cur = w->tbl_last[type];
	uint8_t *pg = w->pages + (size_t)cur * PDB_PAGE_SIZE;
	uint32_t num_rows = 0, used = 0;
	int need_new = (pg[27] & 0x40) != 0;	/* index page holds no data rows */

	if (!need_new) {
		uint32_t bf = (uint32_t)pg[24] | ((uint32_t)pg[25] << 8) | ((uint32_t)pg[26] << 16);
		num_rows = bf & 0x1fffu;
		used = rd_le16(pg + 30);
		uint32_t ngroups = (num_rows + 1 + 15) / 16;
		uint32_t idx_bytes = ngroups * 0x24u;
		if (PDB_HDR_SIZE + used + aligned + idx_bytes > PDB_PAGE_SIZE || num_rows >= 256)
			need_new = 1;
	}
	if (need_new) {
		uint32_t np = pdb_alloc_page(w);
		/* Re-fetch pointer after possible realloc */
		pg = w->pages + (size_t)cur * PDB_PAGE_SIZE;
		wr_le32(pg + 12, np);
		w->tbl_last[type] = np;
		cur = np;
		pdb_init_page(w, cur, type, 0x34, 0);
		pg = w->pages + (size_t)cur * PDB_PAGE_SIZE;
		num_rows = 0;
		used = 0;
	}

	uint32_t row_off = used;
	memcpy(pg + PDB_HDR_SIZE + row_off, row, rlen);
	used += aligned;

	uint32_t g = num_rows / 16;
	uint32_t slot = num_rows % 16;
	uint32_t base = PDB_PAGE_SIZE - g * 0x24u;
	wr_le16(pg + base - (6 + 2 * slot), (uint16_t)row_off);
	uint16_t mask = (uint16_t)(rd_le16(pg + base - 4) | (1u << slot));
	wr_le16(pg + base - 4, mask);
	wr_le16(pg + base - 2, mask);

	num_rows++;
	uint32_t bf = (num_rows & 0x1fffu) | ((num_rows & 0x7ffu) << 13);
	pg[24] = (uint8_t)bf;
	pg[25] = (uint8_t)(bf >> 8);
	pg[26] = (uint8_t)(bf >> 16);
	uint32_t ngroups = (num_rows + 15) / 16;
	uint32_t free_sz = PDB_PAGE_SIZE - PDB_HDR_SIZE - used - ngroups * 0x24u;
	wr_le16(pg + 28, (uint16_t)free_sz);
	wr_le16(pg + 30, (uint16_t)used);
	wr_le16(pg + 32, (uint16_t)num_rows);
	wr_le16(pg + 34, 0);
}

static int pdb_finish_write(struct pdb_writer *w, const char *final_path)
{
	/* Fix next_page on each table's last page to point past EOF (next_unused_page) */
	uint32_t eof_pg = w->npages;
	for (uint32_t t = 0; t < PDB_NUM_TABLES; t++) {
		uint8_t *lp = w->pages + (size_t)w->tbl_last[t] * PDB_PAGE_SIZE;
		wr_le32(lp + 12, eof_pg);
	}
	/* Write Page 0 header */
	uint8_t *p0 = w->pages;
	wr_le32(p0 + 0, 0);
	wr_le32(p0 + 4, PDB_PAGE_SIZE);
	wr_le32(p0 + 8, PDB_NUM_TABLES);
	wr_le32(p0 + 12, eof_pg);
	wr_le32(p0 + 16, 1);
	wr_le32(p0 + 20, ++w->seq);
	wr_le32(p0 + 24, 0);
	for (uint32_t t = 0; t < PDB_NUM_TABLES; t++) {
		uint8_t *te = p0 + 28 + t * 16;
		wr_le32(te + 0, t);
		wr_le32(te + 4, eof_pg);
		wr_le32(te + 8, w->tbl_first[t]);
		wr_le32(te + 12, w->tbl_last[t]);
	}

	char tmpp[560];
	snprintf(tmpp, sizeof(tmpp), "%s.tmp", final_path);
	int fd = open(tmpp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) return -1;
	size_t total = (size_t)w->npages * PDB_PAGE_SIZE;
	size_t off = 0;
	while (off < total) {
		ssize_t r = write(fd, w->pages + off, total - off);
		if (r <= 0) { close(fd); unlink(tmpp); return -1; }
		off += (size_t)r;
	}
	close(fd);
	if (rename(tmpp, final_path) != 0) { unlink(tmpp); return -1; }
	return 0;
}

static int write_library_pdb(const struct library *lib, const char *out_dir)
{
	char dir[512], pdbp[560];
	snprintf(dir, sizeof(dir), "%s/PIONEER/rekordbox", out_dir);
	mkdir_p(dir);
	snprintf(pdbp, sizeof(pdbp), "%s/export.pdb", dir);

	struct pdb_writer w;
	pdb_begin(&w);
	uint8_t row[2048];

	/* Table 1: Genres */
	for (uint32_t i = 0; i < lib->genres.count; i++) {
		wr_le32(row, i + 1);
		size_t sn = dsql_encode_str(row + 4, sizeof(row) - 4, lib->genres.items[i]);
		pdb_append_row(&w, 1, row, (uint32_t)(4 + sn));
	}
	/* Table 2: Artists */
	for (uint32_t i = 0; i < lib->artists.count; i++) {
		wr_le16(row + 0, 0x0060);
		wr_le16(row + 2, (uint16_t)(i * 0x20));
		wr_le32(row + 4, i + 1);
		row[8] = 0x03;
		row[9] = 0x0a;
		size_t sn = dsql_encode_str(row + 10, sizeof(row) - 10, lib->artists.items[i]);
		pdb_append_row(&w, 2, row, (uint32_t)(10 + sn));
	}
	/* Table 3: Albums */
	for (uint32_t i = 0; i < lib->albums.count; i++) {
		memset(row, 0, 22);
		wr_le16(row + 0, 0x0080);
		wr_le16(row + 2, (uint16_t)(i * 0x20));
		wr_le32(row + 12, i + 1);
		row[20] = 0x03;
		row[21] = 0x16;
		size_t sn = dsql_encode_str(row + 22, sizeof(row) - 22, lib->albums.items[i]);
		pdb_append_row(&w, 3, row, (uint32_t)(22 + sn));
	}
	/* Table 4: Labels */
	for (uint32_t i = 0; i < lib->labels.count; i++) {
		wr_le32(row, i + 1);
		size_t sn = dsql_encode_str(row + 4, sizeof(row) - 4, lib->labels.items[i]);
		pdb_append_row(&w, 4, row, (uint32_t)(4 + sn));
	}
	/* Table 5: Keys */
	for (uint32_t i = 0; i < lib->keys.count; i++) {
		wr_le32(row + 0, i + 1);
		wr_le32(row + 4, i + 1);
		size_t sn = dsql_encode_str(row + 8, sizeof(row) - 8, lib->keys.items[i]);
		pdb_append_row(&w, 5, row, (uint32_t)(8 + sn));
	}
	/* Table 6: Colors (standard 8 Pioneer colors) */
	static const char *const pcol[8] = { "Pink", "Red", "Orange", "Yellow", "Green", "Aqua", "Blue", "Purple" };
	for (uint32_t i = 0; i < 8; i++) {
		memset(row, 0, 8);
		wr_le16(row + 5, (uint16_t)(i + 1));
		size_t sn = dsql_encode_str(row + 8, sizeof(row) - 8, pcol[i]);
		pdb_append_row(&w, 6, row, (uint32_t)(8 + sn));
	}
	/* Table 13: Artworks */
	for (uint32_t i = 0; i < lib->artworks.count; i++) {
		wr_le32(row, i + 1);
		size_t sn = dsql_encode_str(row + 4, sizeof(row) - 4, lib->artworks.items[i]);
		pdb_append_row(&w, 13, row, (uint32_t)(4 + sn));
	}
	/* Table 7: Playlist Tree */
	for (uint32_t i = 0; i < lib->nplaylists; i++) {
		const struct lib_playlist *p = &lib->playlists[i];
		wr_le32(row + 0, p->parent_id);
		wr_le32(row + 4, 0);
		wr_le32(row + 8, p->sort_order);
		wr_le32(row + 12, p->id);
		wr_le32(row + 16, p->is_folder ? 1u : 0u);
		size_t sn = dsql_encode_str(row + 20, sizeof(row) - 20, p->name);
		pdb_append_row(&w, 7, row, (uint32_t)(20 + sn));
	}
	/* Table 8: Playlist Entries */
	for (uint32_t i = 0; i < lib->nentries; i++) {
		const struct lib_pl_entry *e = &lib->entries[i];
		wr_le32(row + 0, e->entry_index);
		wr_le32(row + 4, e->track_id);
		wr_le32(row + 8, e->playlist_id);
		pdb_append_row(&w, 8, row, 12);
	}
	/* Table 0: Tracks */
	for (uint32_t i = 0; i < lib->ntracks; i++) {
		const struct lib_track *t = &lib->tracks[i];
		memset(row, 0, 136);
		wr_le16(row + 0, 0x0024);		/* subtype (16-bit offsets) */
		wr_le16(row + 2, (uint16_t)(i * 0x20));
		wr_le32(row + 4, 0x000c0700u);		/* bitmask */
		wr_le32(row + 8, t->sample_rate ? t->sample_rate : 44100);
		wr_le32(row + 12, 0);			/* composer_id */
		wr_le32(row + 16, t->file_size);
		wr_le32(row + 20, t->id);
		wr_le16(row + 24, 19048);
		wr_le16(row + 26, 30967);
		wr_le32(row + 28, t->artwork_id);
		wr_le32(row + 32, t->key_id);
		wr_le32(row + 36, 0);			/* original_artist_id */
		wr_le32(row + 40, t->label_id);
		wr_le32(row + 44, 0);			/* remixer_id */
		wr_le32(row + 48, t->bitrate ? t->bitrate : 320);
		wr_le32(row + 52, t->track_no);
		wr_le32(row + 56, t->bpm100);
		wr_le32(row + 60, t->genre_id);
		wr_le32(row + 64, t->album_id);
		wr_le32(row + 68, t->artist_id);
		wr_le32(row + 72, t->id);
		wr_le16(row + 76, t->disc_no);
		wr_le16(row + 78, 0);			/* play_count */
		wr_le16(row + 80, t->year);
		wr_le16(row + 82, t->bit_depth ? t->bit_depth : 16);
		wr_le16(row + 84, (uint16_t)(t->duration_s > 65535 ? 65535 : t->duration_s));
		wr_le16(row + 86, 41);
		row[88] = t->color_id;
		row[89] = t->rating > 5 ? 5 : t->rating;
		wr_le16(row + 90, 1);
		wr_le16(row + 92, (uint16_t)((i & 1) ? 3 : 2));

		/* 21 string offsets at row + 94..135; string heap starts at 136 */
		const char *strs[21];
		memset(strs, 0, sizeof(strs));
		strs[7]  = "ON";				/* autoload_hot_cues */
		strs[14] = t->analyze_path ? t->analyze_path : "";
		strs[16] = t->comment ? t->comment : "";
		strs[17] = t->title ? t->title : "";
		strs[19] = t->filename ? t->filename : "";
		strs[20] = t->file_path ? t->file_path : "";

		size_t pos = 136;
		/* Share one empty string at offset 136 to keep track rows compact */
		uint16_t empty_off = (uint16_t)pos;
		pos += dsql_encode_str(row + pos, sizeof(row) - pos, "");
		for (int k = 0; k < 21; k++) {
			if (!strs[k] || !strs[k][0]) {
				wr_le16(row + 94 + k * 2, empty_off);
			} else {
				wr_le16(row + 94 + k * 2, (uint16_t)pos);
				pos += dsql_encode_str(row + pos, sizeof(row) - pos, strs[k]);
			}
		}
		pdb_append_row(&w, 0, row, (uint32_t)pos);
	}

	int rc = pdb_finish_write(&w, pdbp);
	free(w.pages);
	return rc;
}

/* ============================================================================
 * 8. Mode 1: Virtual DJ (VirtualDJ/database.xml + Playlists)
 * ========================================================================== */

static void xml_unescape(const char *src, size_t n, char *dst, size_t dsz)
{
	size_t o = 0;
	for (size_t i = 0; i < n && o + 1 < dsz; ) {
		if (src[i] == '&') {
			if (i + 5 <= n && !strncmp(src + i, "&amp;", 5)) { dst[o++] = '&'; i += 5; continue; }
			if (i + 6 <= n && !strncmp(src + i, "&quot;", 6)) { dst[o++] = '"'; i += 6; continue; }
			if (i + 6 <= n && !strncmp(src + i, "&apos;", 6)) { dst[o++] = '\''; i += 6; continue; }
			if (i + 4 <= n && !strncmp(src + i, "&lt;", 4)) { dst[o++] = '<'; i += 4; continue; }
			if (i + 4 <= n && !strncmp(src + i, "&gt;", 4)) { dst[o++] = '>'; i += 4; continue; }
			if (i + 3 < n && src[i + 1] == '#') {
				unsigned long code = 0;
				size_t j = i + 2;
				int hex = (src[j] == 'x' || src[j] == 'X');
				if (hex) j++;
				while (j < n && src[j] != ';') {
					char c = src[j++];
					if (hex) code = code * 16 + (isdigit((unsigned char)c) ? c - '0' : (tolower((unsigned char)c) - 'a' + 10));
					else if (isdigit((unsigned char)c)) code = code * 10 + (c - '0');
				}
				if (j < n && src[j] == ';') {
					if (code < 0x80) dst[o++] = (char)code;
					else if (code < 0x800 && o + 2 < dsz) {
						dst[o++] = (char)(0xc0 | (code >> 6));
						dst[o++] = (char)(0x80 | (code & 0x3f));
					} else if (code < 0x10000 && o + 3 < dsz) {
						dst[o++] = (char)(0xe0 | (code >> 12));
						dst[o++] = (char)(0x80 | ((code >> 6) & 0x3f));
						dst[o++] = (char)(0x80 | (code & 0x3f));
					}
					i = j + 1;
					continue;
				}
			}
		}
		dst[o++] = src[i++];
	}
	dst[o] = 0;
}

static int xml_get_attr(const char *tag, const char *attr, char *out, size_t osz)
{
	size_t alen = strlen(attr);
	const char *p = tag;
	while ((p = strstr(p, attr)) != NULL) {
		if (p > tag && !isspace((unsigned char)p[-1])) { p += alen; continue; }
		if (p[alen] == '=' && (p[alen + 1] == '"' || p[alen + 1] == '\'')) {
			char q = p[alen + 1];
			const char *v = p + alen + 2;
			const char *e = strchr(v, q);
			if (!e) return 0;
			xml_unescape(v, (size_t)(e - v), out, osz);
			return 1;
		}
		p += alen;
	}
	out[0] = 0;
	return 0;
}

static int build_beats_from_grid(double first_ms, double bpm, uint32_t dur_s, struct beat_entry *out, uint32_t max_b)
{
	if (bpm < 40.0 || bpm > 240.0) return 0;
	double step_ms = 60000.0 / bpm;
	double end_ms = (dur_s > 0 ? (double)dur_s * 1000.0 : 300000.0);
	if (end_ms > 3600000.0) end_ms = 3600000.0;
	while (first_ms >= step_ms) first_ms -= step_ms;
	while (first_ms < 0.0) first_ms += step_ms;
	uint32_t n = 0;
	uint16_t bpm100 = (uint16_t)(bpm * 100.0 + 0.5);
	for (double t = first_ms; t < end_ms && n < max_b; t += step_ms, n++) {
		out[n].beat_num = (uint16_t)((n % 4) + 1);
		out[n].bpm100 = bpm100;
		out[n].time_ms = (uint32_t)(t + 0.5);
	}
	return (int)n;
}

static int convert_vdj(const char *usb_root, const char *out_dir, struct library *lib)
{
	char xmlp[560];
	snprintf(xmlp, sizeof(xmlp), "%s/VirtualDJ/database.xml", usb_root);
	FILE *f = fopen(xmlp, "rb");
	if (!f) {
		snprintf(xmlp, sizeof(xmlp), "%s/database.xml", usb_root);
		f = fopen(xmlp, "rb");
	}
	if (!f) return -1;

	char line[2048], val[512];
	struct lib_track *cur = NULL;
	struct cue_pt cues[MAX_CUES_TRK];
	int ncues = 0;
	double grid_ms = 0.0, grid_bpm = 0.0;
	int has_grid = 0;
	struct beat_entry *beats = (struct beat_entry *)malloc(4096 * sizeof(struct beat_entry));

	while (fgets(line, sizeof(line), f)) {
		char *s = line;
		while (isspace((unsigned char)*s)) s++;
		if (!strncmp(s, "<Song ", 6)) {
			cur = NULL; ncues = 0; has_grid = 0; grid_ms = 0.0; grid_bpm = 0.0;
			if (!xml_get_attr(s, "FilePath", val, sizeof(val))) continue;
			char norm[512];
			normalize_usb_path(val, norm, sizeof(norm));
			if (!norm[0]) continue;
			/* Check if file actually exists on this USB stick */
			char full[640];
			snprintf(full, sizeof(full), "%s%s", usb_root, norm);
			struct stat st;
			if (stat(full, &st) != 0) continue;
			cur = lib_add_track(lib);
			if (!cur) break;
			cur->file_path = xstrdup(norm);
			cur->filename = xstrdup(path_basename(norm));
			cur->title = xstrdup(cur->filename);
			cur->file_size = (uint32_t)st.st_size;
		} else if (!cur) {
			continue;
		} else if (!strncmp(s, "<Tags ", 6)) {
			if (xml_get_attr(s, "Title", val, sizeof(val)) && val[0]) { free(cur->title); cur->title = xstrdup(val); }
			if (xml_get_attr(s, "Author", val, sizeof(val)) && val[0]) cur->artist_id = str_tbl_add(&lib->artists, val, 0);
			if (xml_get_attr(s, "Album", val, sizeof(val)) && val[0]) cur->album_id = str_tbl_add(&lib->albums, val, 0);
			if (xml_get_attr(s, "Genre", val, sizeof(val)) && val[0]) cur->genre_id = str_tbl_add(&lib->genres, val, 0);
			if (xml_get_attr(s, "Key", val, sizeof(val)) && val[0]) cur->key_id = str_tbl_add(&lib->keys, val, 0);
			if (xml_get_attr(s, "Comment", val, sizeof(val)) && val[0]) cur->comment = xstrdup(val);
			if (xml_get_attr(s, "Year", val, sizeof(val))) cur->year = (uint16_t)atoi(val);
			if (xml_get_attr(s, "Stars", val, sizeof(val))) cur->rating = (uint8_t)atoi(val);
			if (xml_get_attr(s, "TrackNumber", val, sizeof(val))) cur->track_no = (uint16_t)atoi(val);
		} else if (!strncmp(s, "<Infos ", 7)) {
			if (xml_get_attr(s, "SongLength", val, sizeof(val))) cur->duration_s = (uint32_t)(atof(val) + 0.5);
			if (xml_get_attr(s, "Bitrate", val, sizeof(val))) cur->bitrate = (uint32_t)atoi(val);
		} else if (!strncmp(s, "<Scan ", 6)) {
			if (xml_get_attr(s, "Bpm", val, sizeof(val))) {
				double bv = atof(val);
				double bpm = (bv > 0.05 && bv < 10.0) ? (60.0 / bv) : bv;
				if (bpm >= 40.0 && bpm <= 240.0) {
					cur->bpm100 = (uint32_t)(bpm * 100.0 + 0.5);
					if (!has_grid) grid_bpm = bpm;
				}
			}
			if (!cur->key_id && xml_get_attr(s, "Key", val, sizeof(val)) && val[0])
				cur->key_id = str_tbl_add(&lib->keys, val, 0);
		} else if (!strncmp(s, "<Poi ", 5)) {
			char ptype[32] = {0};
			xml_get_attr(s, "Type", ptype, sizeof(ptype));
			double pos_s = xml_get_attr(s, "Pos", val, sizeof(val)) ? atof(val) : -1.0;
			if (strcmp(ptype, "beatgrid") == 0 && pos_s >= 0.0) {
				grid_ms = pos_s * 1000.0;
				has_grid = 1;
				if (xml_get_attr(s, "Bpm", val, sizeof(val))) {
					double bv = atof(val);
					double bpm = (bv > 0.05 && bv < 10.0) ? (60.0 / bv) : bv;
					if (bpm >= 40.0 && bpm <= 240.0) {
						grid_bpm = bpm;
						cur->bpm100 = (uint32_t)(bpm * 100.0 + 0.5);
					}
				}
			} else if ((strcmp(ptype, "cue") == 0 || strcmp(ptype, "loop") == 0) && pos_s >= 0.0 && ncues < MAX_CUES_TRK) {
				struct cue_pt *cp = &cues[ncues++];
				memset(cp, 0, sizeof(*cp));
				int num = xml_get_attr(s, "Num", val, sizeof(val)) ? atoi(val) : 0;
				cp->is_hot = (num >= 1 && num <= 8) ? (uint8_t)num : 0;
				cp->ms = (uint32_t)(pos_s * 1000.0 + 0.5);
				double sz_b = xml_get_attr(s, "Size", val, sizeof(val)) ? atof(val) : 0.0;
				if ((strcmp(ptype, "loop") == 0 || sz_b > 0.0) && grid_bpm > 40.0) {
					cp->is_loop = 1;
					cp->end_ms = cp->ms + (uint32_t)(sz_b * (60000.0 / grid_bpm) + 0.5);
				}
				cp->r = 0x28; cp->g = 0xe2; cp->b = 0x14;
				if (xml_get_attr(s, "Color", val, sizeof(val)) && val[0] == '#' && strlen(val) >= 7) {
					unsigned rgb = (unsigned)strtoul(val + 1, NULL, 16);
					cp->r = (uint8_t)((rgb >> 16) & 0xff);
					cp->g = (uint8_t)((rgb >> 8) & 0xff);
					cp->b = (uint8_t)(rgb & 0xff);
				}
			}
		} else if (!strncmp(s, "</Song>", 7)) {
			if (cur && (grid_bpm > 40.0 || ncues > 0)) {
				int nb = (beats && grid_bpm > 40.0) ? build_beats_from_grid(grid_ms, grid_bpm, cur->duration_s, beats, 4096) : 0;
				char rel[128];
				write_track_anlz(out_dir, cur->id, cur->file_path, beats, (uint32_t)nb, cues, ncues, NULL, NULL, 0, rel, sizeof(rel));
				cur->analyze_path = xstrdup(rel);
			}
			cur = NULL;
		}
	}
	fclose(f);
	free(beats);

	/* Also import VirtualDJ/Playlists (.m3u / .m3u8) */
	char pdir[560];
	snprintf(pdir, sizeof(pdir), "%s/VirtualDJ/Playlists", usb_root);
	DIR *d = opendir(pdir);
	if (d) {
		struct dirent *de;
		while ((de = readdir(d)) != NULL) {
			size_t nl = strlen(de->d_name);
			if (nl < 5) continue;
			if (strcasecmp(de->d_name + nl - 4, ".m3u") != 0 &&
			    (nl < 6 || strcasecmp(de->d_name + nl - 5, ".m3u8") != 0))
				continue;
			char plname[128];
			snprintf(plname, sizeof(plname), "%.*s", (int)(nl - (de->d_name[nl - 1] == '8' ? 5 : 4)), de->d_name);
			uint32_t pl_id = lib_add_playlist(lib, 0, 0, 0, plname);
			char mp[640];
			snprintf(mp, sizeof(mp), "%s/%s", pdir, de->d_name);
			FILE *mf = fopen(mp, "rb");
			if (!mf) continue;
			uint32_t idx = 1;
			while (fgets(line, sizeof(line), mf)) {
				char *p = line;
				while (isspace((unsigned char)*p)) p++;
				if (!*p || *p == '#') continue;
				size_t ll = strlen(p);
				while (ll > 0 && (p[ll-1] == '\r' || p[ll-1] == '\n')) p[--ll] = 0;
				char norm[512];
				normalize_usb_path(p, norm, sizeof(norm));
				uint32_t tid = lib_find_track_by_path(lib, norm);
				if (tid) lib_add_pl_entry(lib, pl_id, tid, idx++);
			}
			fclose(mf);
		}
		closedir(d);
	}
	return lib->ntracks > 0 ? 0 : -1;
}

/* ============================================================================
 * 9. Mode 2: Denon Engine DJ (Engine Library/Database2/m.db)
 * ========================================================================== */

static const char *const ENGINE_KEYS[24] = {
	"C", "Am", "G", "Em", "D", "Bm", "A", "F#m",
	"E", "C#m", "B", "G#m", "F#", "D#m", "Db", "Bbm",
	"Ab", "Fm", "Eb", "Cm", "Bb", "Gm", "F", "Dm"
};

struct eng_trk_ctx {
	struct library *lib;
	const char *usb_root;
	const char *out_dir;
	struct sq_table_info ti;
	int c_id, c_title, c_artist, c_album, c_genre, c_comment, c_key, c_year;
	int c_len, c_bpm, c_bpm_anlz, c_bitrate, c_path, c_fname, c_fbytes;
	int c_beat, c_cues, c_loops, c_ov, c_rating;
	struct beat_entry *beats_tmp;
};

static int parse_eng_beatdata(const uint8_t *blob, size_t blen, struct beat_entry *out, uint32_t max_b, uint32_t *out_sr)
{
	uint8_t *raw = NULL;
	size_t rlen = 0;
	if (qt_zlib_uncompress(blob, blen, &raw, &rlen) != 0 || rlen < 33) { free(raw); return 0; }
	double sr = rd_be_f64(raw + 0);
	if (sr < 8000.0 || sr > 192000.0) sr = 44100.0;
	if (out_sr) *out_sr = (uint32_t)(sr + 0.5);

	const uint8_t *p = raw + 17;
	const uint8_t *end = raw + rlen;
	/* Two grids: default_beat_grid, then adjusted_beat_grid (prefer adjusted if non-empty) */
	const uint8_t *best_ptr = NULL;
	int64_t best_cnt = 0;
	for (int g = 0; g < 2; g++) {
		if (p + 8 > end) break;
		int64_t cnt = (int64_t)rd_be64(p);
		p += 8;
		if (cnt < 0 || cnt > 10000 || p + (size_t)cnt * 24 > end) break;
		if (cnt >= 2) { best_ptr = p; best_cnt = cnt; }
		p += (size_t)cnt * 24;
	}
	uint32_t nb = 0;
	if (best_ptr && best_cnt >= 2) {
		for (int64_t i = 0; i + 1 < best_cnt && nb < max_b; i++) {
			const uint8_t *m0 = best_ptr + i * 24;
			const uint8_t *m1 = best_ptr + (i + 1) * 24;
			double s0 = rd_le_f64(m0 + 0);
			int64_t b0 = (int64_t)rd_le64(m0 + 8);
			int32_t nbeats = (int32_t)rd_le32(m0 + 16);
			double s1 = rd_le_f64(m1 + 0);
			if (nbeats <= 0 || s1 <= s0) continue;
			double spb = (s1 - s0) / (double)nbeats;
			double bpm = (sr * 60.0) / spb;
			if (bpm < 30.0 || bpm > 260.0) continue;
			uint16_t bpm100 = (uint16_t)(bpm * 100.0 + 0.5);
			for (int32_t k = 0; k < nbeats && nb < max_b; k++) {
				double ms = (s0 + (double)k * spb) * 1000.0 / sr;
				if (ms < 0.0) continue;
				int64_t bn = b0 + k;
				int m4 = (int)(((bn % 4) + 4) % 4) + 1;
				out[nb].beat_num = (uint16_t)m4;
				out[nb].bpm100 = bpm100;
				out[nb].time_ms = (uint32_t)(ms + 0.5);
				nb++;
			}
		}
	}
	free(raw);
	return (int)nb;
}

static int parse_eng_cues_loops(const uint8_t *qblob, size_t qlen, const uint8_t *lblob, size_t llen,
				double sr, struct cue_pt *cues, int max_c)
{
	int nc = 0;
	if (sr < 8000.0) sr = 44100.0;
	if (qblob && qlen >= 6) {
		uint8_t *raw = NULL;
		size_t rlen = 0;
		if (qt_zlib_uncompress(qblob, qlen, &raw, &rlen) == 0 && rlen >= 25) {
			const uint8_t *p = raw;
			const uint8_t *end = raw + rlen;
			int64_t nhot = (int64_t)rd_be64(p);
			p += 8;
			for (int64_t i = 0; i < nhot && i < 8 && p < end; i++) {
				uint8_t llen_s = *p++;
				if (p + llen_s + 12 > end) break;
				p += llen_s;
				double samp = rd_be_f64(p); p += 8;
				uint8_t r = p[1], g = p[2], b = p[3]; p += 4;
				if (samp >= 0.0 && nc < max_c) {
					struct cue_pt *cp = &cues[nc++];
					cp->is_hot = (uint8_t)(i + 1);
					cp->is_loop = 0;
					cp->ms = (uint32_t)(samp * 1000.0 / sr + 0.5);
					cp->end_ms = 0xffffffffu;
					cp->r = r; cp->g = g; cp->b = b;
				}
			}
			/* Main cue -> memory cue 0 */
			if (p + 17 <= end && nc < max_c) {
				double adj = rd_be_f64(p);
				uint8_t is_adj = p[8];
				double defc = rd_be_f64(p + 9);
				double mc = is_adj ? adj : defc;
				if (mc >= 0.0) {
					struct cue_pt *cp = &cues[nc++];
					cp->is_hot = 0; cp->is_loop = 0;
					cp->ms = (uint32_t)(mc * 1000.0 / sr + 0.5);
					cp->end_ms = 0xffffffffu;
					cp->r = 0xe6; cp->g = 0x20; cp->b = 0x20;
				}
			}
		}
		free(raw);
	}
	if (lblob && llen >= 8) {
		const uint8_t *p = lblob;
		const uint8_t *end = lblob + llen;
		int64_t nl = (int64_t)rd_le64(p);
		p += 8;
		for (int64_t i = 0; i < nl && i < 8 && p < end; i++) {
			uint8_t llen_s = *p++;
			if (p + llen_s + 22 > end) break;
			p += llen_s;
			double s0 = rd_le_f64(p); p += 8;
			double s1 = rd_le_f64(p); p += 8;
			uint8_t sset = p[0], eset = p[1];
			uint8_t r = p[3], g = p[4], b = p[5];
			p += 6;
			if (sset && eset && s1 > s0 && nc < max_c) {
				struct cue_pt *cp = &cues[nc++];
				cp->is_hot = 0; cp->is_loop = 1;
				cp->ms = (uint32_t)(s0 * 1000.0 / sr + 0.5);
				cp->end_ms = (uint32_t)(s1 * 1000.0 / sr + 0.5);
				cp->r = r; cp->g = g; cp->b = b;
			}
		}
	}
	return nc;
}

static int parse_eng_overview(const uint8_t *blob, size_t blen, uint8_t pwav[400], uint8_t *pwv4_1200)
{
	uint8_t *raw = NULL;
	size_t rlen = 0;
	if (qt_zlib_uncompress(blob, blen, &raw, &rlen) != 0 || rlen < 27) { free(raw); return 0; }
	int64_t n1 = (int64_t)rd_be64(raw);
	int64_t n2 = (int64_t)rd_be64(raw + 8);
	if (n1 <= 0 || n1 != n2 || (size_t)(24 + n1 * 3) > rlen) { free(raw); return 0; }
	const uint8_t *pts = raw + 24;
	for (int x = 0; x < 400; x++) {
		int64_t idx = (int64_t)x * n1 / 400;
		uint8_t lo = pts[idx * 3 + 0], mid = pts[idx * 3 + 1], hi = pts[idx * 3 + 2];
		uint8_t mx = lo > mid ? (lo > hi ? lo : hi) : (mid > hi ? mid : hi);
		uint8_t h5 = (uint8_t)(mx * 31u / 255u);
		uint8_t w3 = (uint8_t)(hi * 7u / 255u);
		pwav[x] = (uint8_t)((w3 << 5) | h5);
	}
	for (int x = 0; x < 1200; x++) {
		int64_t idx = (int64_t)x * n1 / 1200;
		uint8_t lo = pts[idx * 3 + 0], mid = pts[idx * 3 + 1], hi = pts[idx * 3 + 2];
		uint8_t *d = pwv4_1200 + x * 6;
		d[0] = (uint8_t)(lo >> 1);
		d[1] = (uint8_t)(mid >> 1);
		d[2] = (uint8_t)(hi >> 1);
		d[3] = (uint8_t)(lo >> 3);
		d[4] = (uint8_t)(mid >> 3);
		d[5] = (uint8_t)(hi >> 3);
	}
	free(raw);
	return 1;
}

static void eng_track_cb(int64_t rowid, const struct sq_val *c, int nc, void *vctx)
{
	struct eng_trk_ctx *x = (struct eng_trk_ctx *)vctx;
	char raw_path[512], norm[512], buf[256];
	sq_get_str(c, nc, x->c_path, raw_path, sizeof(raw_path));
	if (!raw_path[0]) return;
	normalize_usb_path(raw_path, norm, sizeof(norm));
	if (!norm[0]) return;

	struct lib_track *t = lib_add_track(x->lib);
	if (!t) return;
	int64_t tid = sq_get_i64(c, nc, x->c_id, rowid);
	t->src_id = tid;
	t->file_path = xstrdup(norm);
	sq_get_str(c, nc, x->c_fname, buf, sizeof(buf));
	t->filename = xstrdup(buf[0] ? buf : path_basename(norm));
	sq_get_str(c, nc, x->c_title, buf, sizeof(buf));
	t->title = xstrdup(buf[0] ? buf : t->filename);
	sq_get_str(c, nc, x->c_artist, buf, sizeof(buf));
	if (buf[0]) t->artist_id = str_tbl_add(&x->lib->artists, buf, 0);
	sq_get_str(c, nc, x->c_album, buf, sizeof(buf));
	if (buf[0]) t->album_id = str_tbl_add(&x->lib->albums, buf, 0);
	sq_get_str(c, nc, x->c_genre, buf, sizeof(buf));
	if (buf[0]) t->genre_id = str_tbl_add(&x->lib->genres, buf, 0);
	sq_get_str(c, nc, x->c_comment, buf, sizeof(buf));
	if (buf[0]) t->comment = xstrdup(buf);

	int64_t k = sq_get_i64(c, nc, x->c_key, -1);
	if (k >= 0 && k < 24) t->key_id = str_tbl_add(&x->lib->keys, ENGINE_KEYS[k], 0);
	t->year = (uint16_t)sq_get_i64(c, nc, x->c_year, 0);
	t->duration_s = (uint32_t)sq_get_i64(c, nc, x->c_len, 0);
	t->bitrate = (uint32_t)sq_get_i64(c, nc, x->c_bitrate, 320);
	t->file_size = (uint32_t)sq_get_i64(c, nc, x->c_fbytes, 0);
	int64_t rat = sq_get_i64(c, nc, x->c_rating, 0);
	t->rating = (uint8_t)(rat > 5 ? rat / 20 : rat);

	double bpm = sq_get_f64(c, nc, x->c_bpm_anlz, 0.0);
	if (bpm < 30.0) bpm = sq_get_f64(c, nc, x->c_bpm, 0.0);
	if (bpm >= 30.0 && bpm <= 260.0) t->bpm100 = (uint32_t)(bpm * 100.0 + 0.5);

	/* Decode Engine DJ binary analysis blobs */
	uint32_t sr = 44100;
	int nb = 0;
	if (x->c_beat >= 0 && x->c_beat < nc && c[x->c_beat].type == 4 && x->beats_tmp) {
		nb = parse_eng_beatdata(c[x->c_beat].p, c[x->c_beat].len, x->beats_tmp, 4096, &sr);
		t->sample_rate = sr;
	}
	if (nb == 0 && bpm >= 40.0 && x->beats_tmp) {
		nb = build_beats_from_grid(0.0, bpm, t->duration_s, x->beats_tmp, 4096);
	}
	struct cue_pt cues[MAX_CUES_TRK];
	const uint8_t *qb = (x->c_cues >= 0 && x->c_cues < nc && c[x->c_cues].type == 4) ? c[x->c_cues].p : NULL;
	size_t ql = qb ? c[x->c_cues].len : 0;
	const uint8_t *lb = (x->c_loops >= 0 && x->c_loops < nc && c[x->c_loops].type == 4) ? c[x->c_loops].p : NULL;
	size_t ll = lb ? c[x->c_loops].len : 0;
	int ncues = parse_eng_cues_loops(qb, ql, lb, ll, (double)sr, cues, MAX_CUES_TRK);

	uint8_t pwav[400], pwv4[1200 * 6];
	int has_ov = 0;
	if (x->c_ov >= 0 && x->c_ov < nc && c[x->c_ov].type == 4) {
		has_ov = parse_eng_overview(c[x->c_ov].p, c[x->c_ov].len, pwav, pwv4);
	}
	if (nb > 0 || ncues > 0 || has_ov) {
		char rel[128];
		write_track_anlz(x->out_dir, t->id, t->file_path, x->beats_tmp, (uint32_t)nb,
				 cues, ncues, has_ov ? pwav : NULL, has_ov ? pwv4 : NULL, has_ov ? 1200 : 0,
				 rel, sizeof(rel));
		t->analyze_path = xstrdup(rel);
	}
}

struct eng_pl_ctx {
	struct library *lib;
	int c_id, c_title, c_parent, c_persist;
};

static void eng_pl_cb(int64_t rowid, const struct sq_val *c, int nc, void *vctx)
{
	struct eng_pl_ctx *x = (struct eng_pl_ctx *)vctx;
	if (x->c_persist >= 0 && sq_get_i64(c, nc, x->c_persist, 1) == 0) return;
	char name[128];
	sq_get_str(c, nc, x->c_title, name, sizeof(name));
	int64_t pid = sq_get_i64(c, nc, x->c_id, rowid);
	int64_t par = sq_get_i64(c, nc, x->c_parent, 0);
	lib_add_playlist(x->lib, pid, par, 0, name);
}

struct eng_pe_ctx {
	struct library *lib;
	int c_list, c_track;
	uint32_t counts[MAX_PLAYLISTS + 1];
};

static void eng_pe_cb(int64_t rowid, const struct sq_val *c, int nc, void *vctx)
{
	(void)rowid;
	struct eng_pe_ctx *x = (struct eng_pe_ctx *)vctx;
	int64_t list_src = sq_get_i64(c, nc, x->c_list, 0);
	int64_t trk_src = sq_get_i64(c, nc, x->c_track, 0);
	uint32_t pl_id = 0;
	for (uint32_t i = 0; i < x->lib->nplaylists; i++) {
		if (x->lib->playlists[i].src_id == list_src) { pl_id = x->lib->playlists[i].id; break; }
	}
	uint32_t trk_id = lib_find_track_by_src(x->lib, trk_src);
	if (pl_id && trk_id && pl_id <= MAX_PLAYLISTS) {
		lib_add_pl_entry(x->lib, pl_id, trk_id, ++x->counts[pl_id]);
	}
}

static int convert_engine(const char *usb_root, const char *out_dir, struct library *lib)
{
	char dbp[560];
	snprintf(dbp, sizeof(dbp), "%s/Engine Library/Database2/m.db", usb_root);
	struct sq_db db;
	if (sq_open(&db, dbp, NULL, 0) != 0) return -1;

	struct eng_trk_ctx tc;
	memset(&tc, 0, sizeof(tc));
	tc.lib = lib; tc.usb_root = usb_root; tc.out_dir = out_dir;
	if (sq_find_table(&db, "Track", &tc.ti) != 0) { sq_close(&db); return -1; }
	tc.c_id       = sq_col_idx(&tc.ti, "id");
	tc.c_title    = sq_col_idx(&tc.ti, "title");
	tc.c_artist   = sq_col_idx(&tc.ti, "artist");
	tc.c_album    = sq_col_idx(&tc.ti, "album");
	tc.c_genre    = sq_col_idx(&tc.ti, "genre");
	tc.c_comment  = sq_col_idx(&tc.ti, "comment");
	tc.c_key      = sq_col_idx(&tc.ti, "key");
	tc.c_year     = sq_col_idx(&tc.ti, "year");
	tc.c_len      = sq_col_idx(&tc.ti, "length");
	tc.c_bpm      = sq_col_idx(&tc.ti, "bpm");
	tc.c_bpm_anlz = sq_col_idx(&tc.ti, "bpmAnalyzed");
	tc.c_bitrate  = sq_col_idx(&tc.ti, "bitrate");
	tc.c_path     = sq_col_idx(&tc.ti, "path");
	tc.c_fname    = sq_col_idx(&tc.ti, "filename");
	tc.c_fbytes   = sq_col_idx(&tc.ti, "fileBytes");
	tc.c_beat     = sq_col_idx(&tc.ti, "beatData");
	tc.c_cues     = sq_col_idx(&tc.ti, "quickCues");
	tc.c_loops    = sq_col_idx(&tc.ti, "loops");
	tc.c_ov       = sq_col_idx(&tc.ti, "overviewWaveFormData");
	tc.c_rating   = sq_col_idx(&tc.ti, "rating");
	tc.beats_tmp  = (struct beat_entry *)malloc(4096 * sizeof(struct beat_entry));

	sq_scan_btree_rec(&db, tc.ti.root_page, 0, eng_track_cb, &tc);
	free(tc.beats_tmp);

	struct sq_table_info pti;
	if (sq_find_table(&db, "Playlist", &pti) == 0) {
		struct eng_pl_ctx pc = {
			lib, sq_col_idx(&pti, "id"), sq_col_idx(&pti, "title"),
			sq_col_idx(&pti, "parentListId"), sq_col_idx(&pti, "isPersisted")
		};
		sq_scan_btree_rec(&db, pti.root_page, 0, eng_pl_cb, &pc);
		/* Resolve parent IDs & mark folders */
		for (uint32_t i = 0; i < lib->nplaylists; i++) {
			if (lib->playlists[i].src_parent_id > 0) {
				for (uint32_t j = 0; j < lib->nplaylists; j++) {
					if (lib->playlists[j].src_id == lib->playlists[i].src_parent_id) {
						lib->playlists[i].parent_id = lib->playlists[j].id;
						lib->playlists[j].is_folder = 1;
						break;
					}
				}
			}
		}
	}
	if (sq_find_table(&db, "PlaylistEntity", &pti) == 0) {
		struct eng_pe_ctx *pec = (struct eng_pe_ctx *)calloc(1, sizeof(*pec));
		if (pec) {
			pec->lib = lib;
			pec->c_list = sq_col_idx(&pti, "listId");
			pec->c_track = sq_col_idx(&pti, "trackId");
			sq_scan_btree_rec(&db, pti.root_page, 0, eng_pe_cb, pec);
			free(pec);
		}
	}
	sq_close(&db);
	return lib->ntracks > 0 ? 0 : -1;
}

/* ============================================================================
 * 10. Mode 3: rekordbox Device Library Plus / OneLibrary (exportLibrary.db)
 * ========================================================================== */

/* OneLibrary public SQLCipher key (XOR 0x5A, matching pyrekordbox/open-source spec) */
static const uint8_t OL_KEY_OBF[64] = {
	40,98,61,62,62,52,40,110,49,98,110,109,98,105,106,59,
	40,108,57,43,32,56,49,49,106,63,54,108,43,35,46,55,
	56,105,46,40,56,56,34,98,106,111,48,55,109,110,44,63,
	32,108,110,51,111,53,98,60,52,40,43,40,35,43,54,41
};

struct ol_str_ctx {
	struct str_tbl *tbl;
	int c_id, c_val;
};

static void ol_str_cb(int64_t rowid, const struct sq_val *c, int nc, void *vctx)
{
	struct ol_str_ctx *x = (struct ol_str_ctx *)vctx;
	char buf[256];
	sq_get_str(c, nc, x->c_val, buf, sizeof(buf));
	if (!buf[0]) return;
	uint32_t sid = (uint32_t)sq_get_i64(c, nc, x->c_id, rowid);
	str_tbl_add(x->tbl, buf, sid);
}

struct ol_content_ctx {
	struct library *lib;
	int c_id, c_title, c_bpm, c_len, c_trkno, c_discno;
	int c_artist, c_album, c_genre, c_label, c_key, c_color, c_img;
	int c_comment, c_rating, c_year, c_path, c_fname, c_fsize, c_bitrate, c_depth, c_sr, c_anlz;
};

static void ol_content_cb(int64_t rowid, const struct sq_val *c, int nc, void *vctx)
{
	struct ol_content_ctx *x = (struct ol_content_ctx *)vctx;
	char raw_path[512], norm[512], buf[256];
	sq_get_str(c, nc, x->c_path, raw_path, sizeof(raw_path));
	if (!raw_path[0]) return;
	normalize_usb_path(raw_path, norm, sizeof(norm));
	if (!norm[0]) return;

	struct lib_track *t = lib_add_track(x->lib);
	if (!t) return;
	t->src_id = sq_get_i64(c, nc, x->c_id, rowid);
	t->file_path = xstrdup(norm);
	sq_get_str(c, nc, x->c_fname, buf, sizeof(buf));
	t->filename = xstrdup(buf[0] ? buf : path_basename(norm));
	sq_get_str(c, nc, x->c_title, buf, sizeof(buf));
	t->title = xstrdup(buf[0] ? buf : t->filename);
	sq_get_str(c, nc, x->c_comment, buf, sizeof(buf));
	if (buf[0]) t->comment = xstrdup(buf);
	sq_get_str(c, nc, x->c_anlz, buf, sizeof(buf));
	if (buf[0]) {
		char anorm[256];
		normalize_usb_path(buf, anorm, sizeof(anorm));
		t->analyze_path = xstrdup(anorm);
	}

	t->bpm100 = (uint32_t)sq_get_i64(c, nc, x->c_bpm, 0);
	int64_t len_val = sq_get_i64(c, nc, x->c_len, 0);
	t->duration_s = (uint32_t)(len_val > 10000 ? len_val / 1000 : len_val);
	t->track_no = (uint16_t)sq_get_i64(c, nc, x->c_trkno, 0);
	t->disc_no = (uint16_t)sq_get_i64(c, nc, x->c_discno, 0);
	t->rating = (uint8_t)sq_get_i64(c, nc, x->c_rating, 0);
	t->year = (uint16_t)sq_get_i64(c, nc, x->c_year, 0);
	t->file_size = (uint32_t)sq_get_i64(c, nc, x->c_fsize, 0);
	t->bitrate = (uint32_t)sq_get_i64(c, nc, x->c_bitrate, 320);
	t->bit_depth = (uint16_t)sq_get_i64(c, nc, x->c_depth, 16);
	t->sample_rate = (uint32_t)sq_get_i64(c, nc, x->c_sr, 44100);
	t->color_id = (uint8_t)sq_get_i64(c, nc, x->c_color, 0);

	t->artist_id  = str_tbl_find_src(&x->lib->artists,  (uint32_t)sq_get_i64(c, nc, x->c_artist, 0));
	t->album_id   = str_tbl_find_src(&x->lib->albums,   (uint32_t)sq_get_i64(c, nc, x->c_album, 0));
	t->genre_id   = str_tbl_find_src(&x->lib->genres,   (uint32_t)sq_get_i64(c, nc, x->c_genre, 0));
	t->label_id   = str_tbl_find_src(&x->lib->labels,   (uint32_t)sq_get_i64(c, nc, x->c_label, 0));
	t->key_id     = str_tbl_find_src(&x->lib->keys,     (uint32_t)sq_get_i64(c, nc, x->c_key, 0));
	t->artwork_id = str_tbl_find_src(&x->lib->artworks, (uint32_t)sq_get_i64(c, nc, x->c_img, 0));
}

struct ol_pl_ctx {
	struct library *lib;
	int c_id, c_name, c_parent, c_attr, c_seq;
};

static void ol_pl_cb(int64_t rowid, const struct sq_val *c, int nc, void *vctx)
{
	struct ol_pl_ctx *x = (struct ol_pl_ctx *)vctx;
	char name[128];
	sq_get_str(c, nc, x->c_name, name, sizeof(name));
	int64_t pid = sq_get_i64(c, nc, x->c_id, rowid);
	int64_t par = sq_get_i64(c, nc, x->c_parent, 0);
	int64_t attr = sq_get_i64(c, nc, x->c_attr, 0);
	uint32_t id = lib_add_playlist(x->lib, pid, par, attr == 1 ? 1u : 0u, name);
	if (id && x->c_seq >= 0) x->lib->playlists[id - 1].sort_order = (uint32_t)sq_get_i64(c, nc, x->c_seq, id);
}

struct ol_pc_ctx {
	struct library *lib;
	int c_pl, c_cnt, c_seq;
};

static void ol_pc_cb(int64_t rowid, const struct sq_val *c, int nc, void *vctx)
{
	(void)rowid;
	struct ol_pc_ctx *x = (struct ol_pc_ctx *)vctx;
	int64_t pl_src = sq_get_i64(c, nc, x->c_pl, 0);
	int64_t cnt_src = sq_get_i64(c, nc, x->c_cnt, 0);
	uint32_t seq = (uint32_t)sq_get_i64(c, nc, x->c_seq, 1);
	uint32_t pl_id = 0;
	for (uint32_t i = 0; i < x->lib->nplaylists; i++) {
		if (x->lib->playlists[i].src_id == pl_src) { pl_id = x->lib->playlists[i].id; break; }
	}
	uint32_t trk_id = lib_find_track_by_src(x->lib, cnt_src);
	if (pl_id && trk_id) lib_add_pl_entry(x->lib, pl_id, trk_id, seq ? seq : 1);
}

static void ol_load_lookup(struct sq_db *db, const char *tname, const char *id_col, const char *val_col, struct str_tbl *tbl)
{
	struct sq_table_info ti;
	if (sq_find_table(db, tname, &ti) != 0) return;
	struct ol_str_ctx ctx = { tbl, sq_col_idx(&ti, id_col), sq_col_idx(&ti, val_col) };
	sq_scan_btree_rec(db, ti.root_page, 0, ol_str_cb, &ctx);
}

static int convert_rbplus(const char *usb_root, struct library *lib)
{
	char dbp[560];
	snprintf(dbp, sizeof(dbp), "%s/PIONEER/rekordbox/exportLibrary.db", usb_root);
	uint8_t pw[64];
	for (int i = 0; i < 64; i++) pw[i] = OL_KEY_OBF[i] ^ 0x5Au;

	struct sq_db db;
	if (sq_open(&db, dbp, pw, sizeof(pw)) != 0) return -1;

	ol_load_lookup(&db, "artist", "artist_id", "name", &lib->artists);
	ol_load_lookup(&db, "album",  "album_id",  "name", &lib->albums);
	ol_load_lookup(&db, "genre",  "genre_id",  "name", &lib->genres);
	ol_load_lookup(&db, "label",  "label_id",  "name", &lib->labels);
	ol_load_lookup(&db, "key",    "key_id",    "name", &lib->keys);
	ol_load_lookup(&db, "image",  "image_id",  "path", &lib->artworks);

	struct sq_table_info ti;
	if (sq_find_table(&db, "content", &ti) != 0) { sq_close(&db); return -1; }
	struct ol_content_ctx cc = {
		lib,
		sq_col_idx(&ti, "content_id"), sq_col_idx(&ti, "title"),
		sq_col_idx(&ti, "bpmx100"), sq_col_idx(&ti, "length"),
		sq_col_idx(&ti, "trackNo"), sq_col_idx(&ti, "discNo"),
		sq_col_idx(&ti, "artist_id_artist"), sq_col_idx(&ti, "album_id"),
		sq_col_idx(&ti, "genre_id"), sq_col_idx(&ti, "label_id"),
		sq_col_idx(&ti, "key_id"), sq_col_idx(&ti, "color_id"),
		sq_col_idx(&ti, "image_id"), sq_col_idx(&ti, "djComment"),
		sq_col_idx(&ti, "rating"), sq_col_idx(&ti, "releaseYear"),
		sq_col_idx(&ti, "path"), sq_col_idx(&ti, "fileName"),
		sq_col_idx(&ti, "fileSize"), sq_col_idx(&ti, "bitrate"),
		sq_col_idx(&ti, "bitDepth"), sq_col_idx(&ti, "samplingRate"),
		sq_col_idx(&ti, "analysisDataFilePath")
	};
	sq_scan_btree_rec(&db, ti.root_page, 0, ol_content_cb, &cc);

	if (sq_find_table(&db, "playlist", &ti) == 0) {
		struct ol_pl_ctx pc = {
			lib, sq_col_idx(&ti, "playlist_id"), sq_col_idx(&ti, "name"),
			sq_col_idx(&ti, "playlist_id_parent"), sq_col_idx(&ti, "attribute"),
			sq_col_idx(&ti, "sequenceNo")
		};
		sq_scan_btree_rec(&db, ti.root_page, 0, ol_pl_cb, &pc);
		for (uint32_t i = 0; i < lib->nplaylists; i++) {
			if (lib->playlists[i].src_parent_id > 0) {
				for (uint32_t j = 0; j < lib->nplaylists; j++) {
					if (lib->playlists[j].src_id == lib->playlists[i].src_parent_id) {
						lib->playlists[i].parent_id = lib->playlists[j].id;
						lib->playlists[j].is_folder = 1;
						break;
					}
				}
			}
		}
	}
	if (sq_find_table(&db, "playlist_content", &ti) == 0) {
		struct ol_pc_ctx pcc = {
			lib, sq_col_idx(&ti, "playlist_id"), sq_col_idx(&ti, "content_id"),
			sq_col_idx(&ti, "sequenceNo")
		};
		sq_scan_btree_rec(&db, ti.root_page, 0, ol_pc_cb, &pcc);
	}
	sq_close(&db);
	return lib->ntracks > 0 ? 0 : -1;
}

/* ============================================================================
 * 11. Main Entry Point
 * ========================================================================== */

int main(int argc, char **argv)
{
	if (argc < 4) {
		fprintf(stderr, "usage: xdjlibconv <vdj|engine|rbplus> <usb_root> <out_dir>\n");
		return 2;
	}
	const char *mode = argv[1];
	const char *usb_root = argv[2];
	const char *out_dir = argv[3];

	struct library lib;
	memset(&lib, 0, sizeof(lib));
	mkdir_p(out_dir);

	int rc = -1;
	if (strcmp(mode, "vdj") == 0) rc = convert_vdj(usb_root, out_dir, &lib);
	else if (strcmp(mode, "engine") == 0) rc = convert_engine(usb_root, out_dir, &lib);
	else if (strcmp(mode, "rbplus") == 0) rc = convert_rbplus(usb_root, &lib);
	else return 2;

	if (rc != 0 || lib.ntracks == 0) return 1;
	if (write_library_pdb(&lib, out_dir) != 0) return 1;

	/* Write ready marker with summary for libxdjmod & Web Console */
	char rdy[560];
	snprintf(rdy, sizeof(rdy), "%s/.ready", out_dir);
	FILE *rf = fopen(rdy, "wb");
	if (rf) {
		fprintf(rf, "%s %u %u\n", mode, lib.ntracks, lib.nplaylists);
		fclose(rf);
	}
	return 0;
}
