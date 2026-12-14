/*
 * Minimal, self-contained SFTP v3 server (draft-ietf-secsh-filexfer-02) for XDJRX-MOD.
 * Designed to pair with Dropbear on embedded Linux (ARMv7 Cortex-A9, static musl).
 * Speaks SFTP v3 over stdin/stdout (fd 0 / fd 1) with POSIX rename/fsync OpenSSH extensions.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

/* SFTP v3 packet types */
enum {
	SSH_FXP_INIT = 1,
	SSH_FXP_VERSION = 2,
	SSH_FXP_OPEN = 3,
	SSH_FXP_CLOSE = 4,
	SSH_FXP_READ = 5,
	SSH_FXP_WRITE = 6,
	SSH_FXP_LSTAT = 7,
	SSH_FXP_FSTAT = 8,
	SSH_FXP_SETSTAT = 9,
	SSH_FXP_FSETSTAT = 10,
	SSH_FXP_OPENDIR = 11,
	SSH_FXP_READDIR = 12,
	SSH_FXP_REMOVE = 13,
	SSH_FXP_MKDIR = 14,
	SSH_FXP_RMDIR = 15,
	SSH_FXP_REALPATH = 16,
	SSH_FXP_STAT = 17,
	SSH_FXP_RENAME = 18,
	SSH_FXP_READLINK = 19,
	SSH_FXP_SYMLINK = 20,
	SSH_FXP_STATUS = 101,
	SSH_FXP_HANDLE = 102,
	SSH_FXP_DATA = 103,
	SSH_FXP_NAME = 104,
	SSH_FXP_ATTRS = 105,
	SSH_FXP_EXTENDED = 200,
	SSH_FXP_EXTENDED_REPLY = 201,
};

/* Status codes */
enum {
	SSH_FX_OK = 0,
	SSH_FX_EOF = 1,
	SSH_FX_NO_SUCH_FILE = 2,
	SSH_FX_PERMISSION_DENIED = 3,
	SSH_FX_FAILURE = 4,
	SSH_FX_BAD_MESSAGE = 5,
	SSH_FX_OP_UNSUPPORTED = 8,
};

/* Open flags */
enum {
	SSH_FXF_READ = 0x00000001,
	SSH_FXF_WRITE = 0x00000002,
	SSH_FXF_APPEND = 0x00000004,
	SSH_FXF_CREAT = 0x00000008,
	SSH_FXF_TRUNC = 0x00000010,
	SSH_FXF_EXCL = 0x00000020,
};

/* Attribute flags */
enum {
	SSH_FILEXFER_ATTR_SIZE = 0x00000001,
	SSH_FILEXFER_ATTR_UIDGID = 0x00000002,
	SSH_FILEXFER_ATTR_PERMISSIONS = 0x00000004,
	SSH_FILEXFER_ATTR_ACMODTIME = 0x00000008,
	SSH_FILEXFER_ATTR_EXTENDED = 0x80000000,
};

#define MAX_PKT_LEN	(256u * 1024u)
#define MAX_READ_LEN	(64u * 1024u)
#define MAX_HANDLES	64
#define MAX_PATH_LEN	4096

/* ---------- Reliable full I/O ---------- */

static int read_full(int fd, void *buf, size_t len)
{
	uint8_t *p = buf;
	while (len > 0) {
		ssize_t r = read(fd, p, len);
		if (r < 0) {
			if (errno == EINTR) continue;
			return -1;
		}
		if (r == 0) return 0;
		p += (size_t)r;
		len -= (size_t)r;
	}
	return 1;
}

static int write_full(int fd, const void *buf, size_t len)
{
	const uint8_t *p = buf;
	while (len > 0) {
		ssize_t w = write(fd, p, len);
		if (w < 0) {
			if (errno == EINTR) continue;
			return -1;
		}
		if (w == 0) return -1;
		p += (size_t)w;
		len -= (size_t)w;
	}
	return 0;
}

/* ---------- Bounds-checked packet reader ---------- */

struct rbuf {
	const uint8_t *p;
	size_t len, pos;
};

static int rb_u8(struct rbuf *r, uint8_t *out)
{
	if (r->len - r->pos < 1) return 0;
	*out = r->p[r->pos++];
	return 1;
}

static int rb_u32(struct rbuf *r, uint32_t *out)
{
	const uint8_t *q;
	if (r->len - r->pos < 4) return 0;
	q = r->p + r->pos;
	*out = ((uint32_t)q[0] << 24) | ((uint32_t)q[1] << 16) | ((uint32_t)q[2] << 8) | q[3];
	r->pos += 4;
	return 1;
}

static int rb_u64(struct rbuf *r, uint64_t *out)
{
	uint32_t hi, lo;
	if (!rb_u32(r, &hi) || !rb_u32(r, &lo)) return 0;
	*out = ((uint64_t)hi << 32) | lo;
	return 1;
}

static int rb_bytes(struct rbuf *r, const uint8_t **out, uint32_t *len)
{
	uint32_t n;
	if (!rb_u32(r, &n) || n > r->len - r->pos) return 0;
	*out = r->p + r->pos;
	*len = n;
	r->pos += n;
	return 1;
}

static int rb_cstr(struct rbuf *r, char *dst, size_t cap)
{
	const uint8_t *s;
	uint32_t n;
	if (!rb_bytes(r, &s, &n) || n >= cap) return 0;
	if (memchr(s, 0, n)) return 0;	/* reject embedded NUL */
	memcpy(dst, s, n);
	dst[n] = '\0';
	return 1;
}

/* ---------- Growing packet writer ---------- */

struct wbuf {
	uint8_t *p;
	size_t len, cap;
	int err;
};

static void wb_init(struct wbuf *w)
{
	w->p = NULL;
	w->len = 0;
	w->cap = 0;
	w->err = 0;
}

static void wb_free(struct wbuf *w)
{
	free(w->p);
	w->p = NULL;
	w->len = w->cap = 0;
}

static void wb_reset(struct wbuf *w)
{
	w->len = 4;	/* reserve 4 bytes for outer packet length */
	w->err = 0;
}

static int wb_grow(struct wbuf *w, size_t need)
{
	size_t ncap;
	uint8_t *np;
	if (w->err) return 0;
	if (need > SIZE_MAX - w->len) {
		w->err = 1;
		return 0;
	}
	if (w->len + need <= w->cap) return 1;
	ncap = w->cap ? w->cap * 2 : 4096;
	while (ncap < w->len + need) ncap *= 2;
	np = realloc(w->p, ncap);
	if (!np) {
		w->err = 1;
		return 0;
	}
	w->p = np;
	w->cap = ncap;
	return 1;
}

static void wb_u8(struct wbuf *w, uint8_t v)
{
	if (!wb_grow(w, 1)) return;
	w->p[w->len++] = v;
}

static void wb_u32(struct wbuf *w, uint32_t v)
{
	if (!wb_grow(w, 4)) return;
	w->p[w->len++] = (uint8_t)(v >> 24);
	w->p[w->len++] = (uint8_t)(v >> 16);
	w->p[w->len++] = (uint8_t)(v >> 8);
	w->p[w->len++] = (uint8_t)v;
}

static void wb_u64(struct wbuf *w, uint64_t v)
{
	wb_u32(w, (uint32_t)(v >> 32));
	wb_u32(w, (uint32_t)v);
}

static void wb_bytes(struct wbuf *w, const void *d, uint32_t n)
{
	wb_u32(w, n);
	if (!wb_grow(w, n)) return;
	if (n) memcpy(w->p + w->len, d, n);
	w->len += n;
}

static void wb_str(struct wbuf *w, const char *s)
{
	wb_bytes(w, s, (uint32_t)strlen(s));
}

static int wb_send(struct wbuf *w)
{
	uint32_t body;
	if (w->err || w->len < 4) return -1;
	body = (uint32_t)(w->len - 4);
	w->p[0] = (uint8_t)(body >> 24);
	w->p[1] = (uint8_t)(body >> 16);
	w->p[2] = (uint8_t)(body >> 8);
	w->p[3] = (uint8_t)body;
	return write_full(STDOUT_FILENO, w->p, w->len);
}

/* ---------- Attributes ---------- */

struct sftp_attrs {
	uint32_t flags;
	uint64_t size;
	uint32_t uid, gid;
	uint32_t perm;
	uint32_t atime, mtime;
};

static int rb_attrs(struct rbuf *r, struct sftp_attrs *a)
{
	memset(a, 0, sizeof(*a));
	if (!rb_u32(r, &a->flags)) return 0;
	if ((a->flags & SSH_FILEXFER_ATTR_SIZE) && !rb_u64(r, &a->size)) return 0;
	if ((a->flags & SSH_FILEXFER_ATTR_UIDGID) && (!rb_u32(r, &a->uid) || !rb_u32(r, &a->gid))) return 0;
	if ((a->flags & SSH_FILEXFER_ATTR_PERMISSIONS) && !rb_u32(r, &a->perm)) return 0;
	if ((a->flags & SSH_FILEXFER_ATTR_ACMODTIME) && (!rb_u32(r, &a->atime) || !rb_u32(r, &a->mtime))) return 0;
	if (a->flags & SSH_FILEXFER_ATTR_EXTENDED) {
		uint32_t count, i;
		if (!rb_u32(r, &count) || count > 64) return 0;
		for (i = 0; i < count; i++) {
			const uint8_t *k, *v;
			uint32_t kl, vl;
			if (!rb_bytes(r, &k, &kl) || !rb_bytes(r, &v, &vl)) return 0;
		}
	}
	return 1;
}

static void wb_stat_attrs(struct wbuf *w, const struct stat *st)
{
	uint32_t flags = SSH_FILEXFER_ATTR_SIZE | SSH_FILEXFER_ATTR_UIDGID |
			 SSH_FILEXFER_ATTR_PERMISSIONS | SSH_FILEXFER_ATTR_ACMODTIME;
	wb_u32(w, flags);
	wb_u64(w, (uint64_t)st->st_size);
	wb_u32(w, (uint32_t)st->st_uid);
	wb_u32(w, (uint32_t)st->st_gid);
	wb_u32(w, (uint32_t)st->st_mode);
	wb_u32(w, (uint32_t)st->st_atime);
	wb_u32(w, (uint32_t)st->st_mtime);
}

static void format_longname(char *out, size_t cap, const char *name, const struct stat *st)
{
	static const char *const mon[12] = {
		"Jan", "Feb", "Mar", "Apr", "May", "Jun",
		"Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
	};
	char perm[11];
	struct tm tm;
	time_t mt = st->st_mtime;
	mode_t m = st->st_mode;

	perm[0] = S_ISDIR(m) ? 'd' : S_ISLNK(m) ? 'l' : S_ISCHR(m) ? 'c' :
		  S_ISBLK(m) ? 'b' : S_ISFIFO(m) ? 'p' : S_ISSOCK(m) ? 's' : '-';
	perm[1] = (m & S_IRUSR) ? 'r' : '-';
	perm[2] = (m & S_IWUSR) ? 'w' : '-';
	perm[3] = (m & S_ISUID) ? ((m & S_IXUSR) ? 's' : 'S') : ((m & S_IXUSR) ? 'x' : '-');
	perm[4] = (m & S_IRGRP) ? 'r' : '-';
	perm[5] = (m & S_IWGRP) ? 'w' : '-';
	perm[6] = (m & S_ISGID) ? ((m & S_IXGRP) ? 's' : 'S') : ((m & S_IXGRP) ? 'x' : '-');
	perm[7] = (m & S_IROTH) ? 'r' : '-';
	perm[8] = (m & S_IWOTH) ? 'w' : '-';
	perm[9] = (m & S_ISVTX) ? ((m & S_IXOTH) ? 't' : 'T') : ((m & S_IXOTH) ? 'x' : '-');
	perm[10] = '\0';

	if (!gmtime_r(&mt, &tm)) memset(&tm, 0, sizeof(tm));
	snprintf(out, cap, "%s %3lu %-8u %-8u %8llu %s %2d %02d:%02d %s",
		 perm, (unsigned long)st->st_nlink, (unsigned)st->st_uid, (unsigned)st->st_gid,
		 (unsigned long long)st->st_size, mon[tm.tm_mon % 12], tm.tm_mday,
		 tm.tm_hour, tm.tm_min, name);
}

/* ---------- Handle table ---------- */

enum { H_UNUSED = 0, H_FILE = 1, H_DIR = 2 };

struct handle {
	int type;
	int fd;
	DIR *dir;
	char *path;
};

static struct handle handles[MAX_HANDLES];

static int handle_alloc(int type, int fd, DIR *dir, const char *path)
{
	int i;
	for (i = 0; i < MAX_HANDLES; i++) {
		if (handles[i].type == H_UNUSED) {
			handles[i].type = type;
			handles[i].fd = fd;
			handles[i].dir = dir;
			handles[i].path = strdup(path);
			return i;
		}
	}
	return -1;
}

static struct handle *handle_get(struct rbuf *r, int expected_type)
{
	const uint8_t *b;
	uint32_t n, idx;
	if (!rb_bytes(r, &b, &n) || n != 4) return NULL;
	idx = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
	if (idx >= MAX_HANDLES || handles[idx].type == H_UNUSED) return NULL;
	if (expected_type != H_UNUSED && handles[idx].type != expected_type) return NULL;
	return &handles[idx];
}

static void handle_close_slot(struct handle *h)
{
	if (h->type == H_FILE && h->fd >= 0) close(h->fd);
	if (h->type == H_DIR && h->dir) closedir(h->dir);
	free(h->path);
	h->type = H_UNUSED;
	h->fd = -1;
	h->dir = NULL;
	h->path = NULL;
}

/* ---------- Status replies ---------- */

static uint32_t errno_to_sftp(int e)
{
	switch (e) {
	case 0: return SSH_FX_OK;
	case ENOENT:
	case ENOTDIR: return SSH_FX_NO_SUCH_FILE;
	case EACCES:
	case EPERM:
	case EROFS: return SSH_FX_PERMISSION_DENIED;
	default: return SSH_FX_FAILURE;
	}
}

static void send_status(struct wbuf *w, uint32_t id, uint32_t code, const char *msg)
{
	wb_reset(w);
	wb_u8(w, SSH_FXP_STATUS);
	wb_u32(w, id);
	wb_u32(w, code);
	wb_str(w, msg ? msg : (code == SSH_FX_OK ? "Success" : "Failure"));
	wb_str(w, "");
	wb_send(w);
}

static void send_errno(struct wbuf *w, uint32_t id, int e)
{
	send_status(w, id, errno_to_sftp(e), strerror(e));
}

static void send_handle(struct wbuf *w, uint32_t id, int idx)
{
	uint8_t h[4] = {
		(uint8_t)((uint32_t)idx >> 24),
		(uint8_t)((uint32_t)idx >> 16),
		(uint8_t)((uint32_t)idx >> 8),
		(uint8_t)idx
	};
	wb_reset(w);
	wb_u8(w, SSH_FXP_HANDLE);
	wb_u32(w, id);
	wb_bytes(w, h, 4);
	wb_send(w);
}

static void send_attrs(struct wbuf *w, uint32_t id, const struct stat *st)
{
	wb_reset(w);
	wb_u8(w, SSH_FXP_ATTRS);
	wb_u32(w, id);
	wb_stat_attrs(w, st);
	wb_send(w);
}

/* ---------- Request handlers ---------- */

static void do_open(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	char path[MAX_PATH_LEN];
	uint32_t pflags;
	struct sftp_attrs a;
	int flags = 0, fd, idx;
	mode_t mode;

	if (!rb_cstr(r, path, sizeof(path)) || !rb_u32(r, &pflags) || !rb_attrs(r, &a)) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad OPEN");
		return;
	}
	if ((pflags & SSH_FXF_READ) && (pflags & SSH_FXF_WRITE)) flags = O_RDWR;
	else if (pflags & SSH_FXF_WRITE) flags = O_WRONLY;
	else flags = O_RDONLY;
	if (pflags & SSH_FXF_CREAT) flags |= O_CREAT;
	if (pflags & SSH_FXF_TRUNC) flags |= O_TRUNC;
	if (pflags & SSH_FXF_EXCL) flags |= O_EXCL;
	if (pflags & SSH_FXF_APPEND) flags |= O_APPEND;

	mode = (a.flags & SSH_FILEXFER_ATTR_PERMISSIONS) ? (mode_t)(a.perm & 07777) : 0644;
	fd = open(path, flags, mode);
	if (fd < 0) {
		send_errno(w, id, errno);
		return;
	}
	idx = handle_alloc(H_FILE, fd, NULL, path);
	if (idx < 0) {
		close(fd);
		send_status(w, id, SSH_FX_FAILURE, "Too many open handles");
		return;
	}
	send_handle(w, id, idx);
}

static void do_close(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	struct handle *h = handle_get(r, H_UNUSED);
	if (!h) {
		send_status(w, id, SSH_FX_FAILURE, "Invalid handle");
		return;
	}
	handle_close_slot(h);
	send_status(w, id, SSH_FX_OK, "OK");
}

static void do_read(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	static uint8_t buf[MAX_READ_LEN];
	struct handle *h = handle_get(r, H_FILE);
	uint64_t off;
	uint32_t len;
	ssize_t n;

	if (!h || !rb_u64(r, &off) || !rb_u32(r, &len)) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad READ");
		return;
	}
	if (len > MAX_READ_LEN) len = MAX_READ_LEN;
	do {
		n = pread(h->fd, buf, len, (off_t)off);
	} while (n < 0 && errno == EINTR);

	if (n < 0) {
		send_errno(w, id, errno);
	} else if (n == 0) {
		send_status(w, id, SSH_FX_EOF, "End of file");
	} else {
		wb_reset(w);
		wb_u8(w, SSH_FXP_DATA);
		wb_u32(w, id);
		wb_bytes(w, buf, (uint32_t)n);
		wb_send(w);
	}
}

static void do_write(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	struct handle *h = handle_get(r, H_FILE);
	uint64_t off;
	const uint8_t *data;
	uint32_t len, done = 0;

	if (!h || !rb_u64(r, &off) || !rb_bytes(r, &data, &len)) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad WRITE");
		return;
	}
	while (done < len) {
		ssize_t n = pwrite(h->fd, data + done, len - done, (off_t)(off + done));
		if (n < 0) {
			if (errno == EINTR) continue;
			send_errno(w, id, errno);
			return;
		}
		if (n == 0) {
			send_status(w, id, SSH_FX_FAILURE, "Short write");
			return;
		}
		done += (uint32_t)n;
	}
	send_status(w, id, SSH_FX_OK, "OK");
}

static void do_stat(struct rbuf *r, struct wbuf *w, uint32_t id, int follow)
{
	char path[MAX_PATH_LEN];
	struct stat st;
	if (!rb_cstr(r, path, sizeof(path))) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad STAT");
		return;
	}
	if ((follow ? stat(path, &st) : lstat(path, &st)) != 0) {
		send_errno(w, id, errno);
		return;
	}
	send_attrs(w, id, &st);
}

static void do_fstat(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	struct handle *h = handle_get(r, H_FILE);
	struct stat st;
	if (!h) {
		send_status(w, id, SSH_FX_FAILURE, "Invalid handle");
		return;
	}
	if (fstat(h->fd, &st) != 0) {
		send_errno(w, id, errno);
		return;
	}
	send_attrs(w, id, &st);
}

static int apply_attrs_path(const char *path, const struct sftp_attrs *a)
{
	if ((a->flags & SSH_FILEXFER_ATTR_SIZE) && truncate(path, (off_t)a->size) != 0) return -1;
	if ((a->flags & SSH_FILEXFER_ATTR_PERMISSIONS) && chmod(path, (mode_t)(a->perm & 07777)) != 0) return -1;
	if ((a->flags & SSH_FILEXFER_ATTR_UIDGID) && chown(path, (uid_t)a->uid, (gid_t)a->gid) != 0) return -1;
	if (a->flags & SSH_FILEXFER_ATTR_ACMODTIME) {
		struct timeval tv[2] = { { (time_t)a->atime, 0 }, { (time_t)a->mtime, 0 } };
		if (utimes(path, tv) != 0) return -1;
	}
	return 0;
}

static void do_setstat(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	char path[MAX_PATH_LEN];
	struct sftp_attrs a;
	if (!rb_cstr(r, path, sizeof(path)) || !rb_attrs(r, &a)) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad SETSTAT");
		return;
	}
	if (apply_attrs_path(path, &a) != 0) send_errno(w, id, errno);
	else send_status(w, id, SSH_FX_OK, "OK");
}

static void do_fsetstat(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	struct handle *h = handle_get(r, H_FILE);
	struct sftp_attrs a;
	if (!h || !rb_attrs(r, &a)) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad FSETSTAT");
		return;
	}
	if ((a.flags & SSH_FILEXFER_ATTR_SIZE) && ftruncate(h->fd, (off_t)a.size) != 0) {
		send_errno(w, id, errno);
		return;
	}
	if ((a.flags & SSH_FILEXFER_ATTR_PERMISSIONS) && fchmod(h->fd, (mode_t)(a.perm & 07777)) != 0) {
		send_errno(w, id, errno);
		return;
	}
	if ((a.flags & SSH_FILEXFER_ATTR_UIDGID) && fchown(h->fd, (uid_t)a.uid, (gid_t)a.gid) != 0) {
		send_errno(w, id, errno);
		return;
	}
	if (a.flags & SSH_FILEXFER_ATTR_ACMODTIME) {
		struct timeval tv[2] = { { (time_t)a.atime, 0 }, { (time_t)a.mtime, 0 } };
		if (h->path && utimes(h->path, tv) != 0) {
			send_errno(w, id, errno);
			return;
		}
	}
	send_status(w, id, SSH_FX_OK, "OK");
}

static void do_opendir(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	char path[MAX_PATH_LEN];
	DIR *d;
	int idx;
	if (!rb_cstr(r, path, sizeof(path))) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad OPENDIR");
		return;
	}
	d = opendir(path[0] ? path : "/");
	if (!d) {
		send_errno(w, id, errno);
		return;
	}
	idx = handle_alloc(H_DIR, -1, d, path[0] ? path : "/");
	if (idx < 0) {
		closedir(d);
		send_status(w, id, SSH_FX_FAILURE, "Too many open handles");
		return;
	}
	send_handle(w, id, idx);
}

static void do_readdir(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	struct handle *h = handle_get(r, H_DIR);
	uint32_t count = 0;
	size_t count_pos;
	struct dirent *de;

	if (!h) {
		send_status(w, id, SSH_FX_FAILURE, "Invalid handle");
		return;
	}
	wb_reset(w);
	wb_u8(w, SSH_FXP_NAME);
	wb_u32(w, id);
	count_pos = w->len;
	wb_u32(w, 0);	/* placeholder for entry count */

	while (count < 64 && (de = readdir(h->dir)) != NULL) {
		char full[MAX_PATH_LEN], longname[512];
		struct stat st;
		if (h->path && strcmp(h->path, "/") == 0)
			snprintf(full, sizeof(full), "/%s", de->d_name);
		else
			snprintf(full, sizeof(full), "%s/%s", h->path ? h->path : ".", de->d_name);
		if (lstat(full, &st) != 0) memset(&st, 0, sizeof(st));
		format_longname(longname, sizeof(longname), de->d_name, &st);
		wb_str(w, de->d_name);
		wb_str(w, longname);
		wb_stat_attrs(w, &st);
		count++;
	}

	if (count == 0) {
		send_status(w, id, SSH_FX_EOF, "End of directory");
		return;
	}
	if (!w->err) {
		w->p[count_pos] = (uint8_t)(count >> 24);
		w->p[count_pos + 1] = (uint8_t)(count >> 16);
		w->p[count_pos + 2] = (uint8_t)(count >> 8);
		w->p[count_pos + 3] = (uint8_t)count;
	}
	wb_send(w);
}

static void do_remove(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	char path[MAX_PATH_LEN];
	if (!rb_cstr(r, path, sizeof(path))) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad REMOVE");
		return;
	}
	if (unlink(path) != 0) send_errno(w, id, errno);
	else send_status(w, id, SSH_FX_OK, "OK");
}

static void do_mkdir(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	char path[MAX_PATH_LEN];
	struct sftp_attrs a;
	mode_t mode;
	if (!rb_cstr(r, path, sizeof(path)) || !rb_attrs(r, &a)) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad MKDIR");
		return;
	}
	mode = (a.flags & SSH_FILEXFER_ATTR_PERMISSIONS) ? (mode_t)(a.perm & 07777) : 0755;
	if (mkdir(path, mode) != 0) send_errno(w, id, errno);
	else send_status(w, id, SSH_FX_OK, "OK");
}

static void do_rmdir(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	char path[MAX_PATH_LEN];
	if (!rb_cstr(r, path, sizeof(path))) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad RMDIR");
		return;
	}
	if (rmdir(path) != 0) send_errno(w, id, errno);
	else send_status(w, id, SSH_FX_OK, "OK");
}

static void do_realpath(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	char path[MAX_PATH_LEN], resolved[PATH_MAX];
	struct stat st;
	const char *res;
	if (!rb_cstr(r, path, sizeof(path))) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad REALPATH");
		return;
	}
	if (!path[0] || strcmp(path, ".") == 0) {
		if (!getcwd(resolved, sizeof(resolved))) strcpy(resolved, "/");
		res = resolved;
	} else if (realpath(path, resolved)) {
		res = resolved;
	} else {
		send_errno(w, id, errno);
		return;
	}
	if (lstat(res, &st) != 0) memset(&st, 0, sizeof(st));
	wb_reset(w);
	wb_u8(w, SSH_FXP_NAME);
	wb_u32(w, id);
	wb_u32(w, 1);
	wb_str(w, res);
	wb_str(w, res);
	wb_stat_attrs(w, &st);
	wb_send(w);
}

static void do_rename(struct rbuf *r, struct wbuf *w, uint32_t id, int posix)
{
	char oldp[MAX_PATH_LEN], newp[MAX_PATH_LEN];
	struct stat st;
	if (!rb_cstr(r, oldp, sizeof(oldp)) || !rb_cstr(r, newp, sizeof(newp))) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad RENAME");
		return;
	}
	if (!posix && lstat(newp, &st) == 0) {
		send_status(w, id, SSH_FX_FAILURE, "Destination exists");
		return;
	}
	if (rename(oldp, newp) != 0) send_errno(w, id, errno);
	else send_status(w, id, SSH_FX_OK, "OK");
}

static void do_readlink(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	char path[MAX_PATH_LEN], linkbuf[PATH_MAX];
	ssize_t n;
	struct stat st;
	if (!rb_cstr(r, path, sizeof(path))) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad READLINK");
		return;
	}
	n = readlink(path, linkbuf, sizeof(linkbuf) - 1);
	if (n < 0) {
		send_errno(w, id, errno);
		return;
	}
	linkbuf[n] = '\0';
	memset(&st, 0, sizeof(st));
	wb_reset(w);
	wb_u8(w, SSH_FXP_NAME);
	wb_u32(w, id);
	wb_u32(w, 1);
	wb_str(w, linkbuf);
	wb_str(w, linkbuf);
	wb_stat_attrs(w, &st);
	wb_send(w);
}

static void do_symlink(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	char target[MAX_PATH_LEN], linkp[MAX_PATH_LEN];
	/* Follow OpenSSH sftp-server wire order: target first, linkpath second */
	if (!rb_cstr(r, target, sizeof(target)) || !rb_cstr(r, linkp, sizeof(linkp))) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad SYMLINK");
		return;
	}
	if (symlink(target, linkp) != 0) send_errno(w, id, errno);
	else send_status(w, id, SSH_FX_OK, "OK");
}

static void do_extended(struct rbuf *r, struct wbuf *w, uint32_t id)
{
	char req[128];
	if (!rb_cstr(r, req, sizeof(req))) {
		send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad EXTENDED");
		return;
	}
	if (strcmp(req, "posix-rename@openssh.com") == 0) {
		do_rename(r, w, id, 1);
	} else if (strcmp(req, "fsync@openssh.com") == 0) {
		struct handle *h = handle_get(r, H_FILE);
		if (!h) send_status(w, id, SSH_FX_FAILURE, "Invalid handle");
		else if (fsync(h->fd) != 0) send_errno(w, id, errno);
		else send_status(w, id, SSH_FX_OK, "OK");
	} else if (strcmp(req, "hardlink@openssh.com") == 0) {
		char oldp[MAX_PATH_LEN], newp[MAX_PATH_LEN];
		if (!rb_cstr(r, oldp, sizeof(oldp)) || !rb_cstr(r, newp, sizeof(newp)))
			send_status(w, id, SSH_FX_BAD_MESSAGE, "Bad HARDLINK");
		else if (link(oldp, newp) != 0)
			send_errno(w, id, errno);
		else
			send_status(w, id, SSH_FX_OK, "OK");
	} else {
		send_status(w, id, SSH_FX_OP_UNSUPPORTED, "Unsupported extension");
	}
}

#ifdef XDJ_EMBEDDED_SFTP
int xdj_sftp_main(void)
#else
int main(void)
#endif
{
	uint8_t *pkt = malloc(MAX_PKT_LEN);
	struct wbuf w;
	int i;

	signal(SIGPIPE, SIG_IGN);
	if (!pkt) return 1;
	wb_init(&w);

	for (;;) {
		uint8_t hdr[4];
		uint32_t plen, id;
		uint8_t type;
		struct rbuf r;
		int rr = read_full(STDIN_FILENO, hdr, 4);
		if (rr <= 0) break;
		plen = ((uint32_t)hdr[0] << 24) | ((uint32_t)hdr[1] << 16) | ((uint32_t)hdr[2] << 8) | hdr[3];
		if (plen < 1 || plen > MAX_PKT_LEN) break;
		if (read_full(STDIN_FILENO, pkt, plen) <= 0) break;

		r.p = pkt;
		r.len = plen;
		r.pos = 0;
		if (!rb_u8(&r, &type)) break;

		if (type == SSH_FXP_INIT) {
			uint32_t ver = 0;
			rb_u32(&r, &ver);
			wb_reset(&w);
			wb_u8(&w, SSH_FXP_VERSION);
			wb_u32(&w, 3);
			wb_str(&w, "posix-rename@openssh.com");
			wb_str(&w, "1");
			wb_str(&w, "fsync@openssh.com");
			wb_str(&w, "1");
			wb_str(&w, "hardlink@openssh.com");
			wb_str(&w, "1");
			wb_send(&w);
			continue;
		}
		if (!rb_u32(&r, &id)) break;

		switch (type) {
		case SSH_FXP_OPEN: do_open(&r, &w, id); break;
		case SSH_FXP_CLOSE: do_close(&r, &w, id); break;
		case SSH_FXP_READ: do_read(&r, &w, id); break;
		case SSH_FXP_WRITE: do_write(&r, &w, id); break;
		case SSH_FXP_LSTAT: do_stat(&r, &w, id, 0); break;
		case SSH_FXP_FSTAT: do_fstat(&r, &w, id); break;
		case SSH_FXP_SETSTAT: do_setstat(&r, &w, id); break;
		case SSH_FXP_FSETSTAT: do_fsetstat(&r, &w, id); break;
		case SSH_FXP_OPENDIR: do_opendir(&r, &w, id); break;
		case SSH_FXP_READDIR: do_readdir(&r, &w, id); break;
		case SSH_FXP_REMOVE: do_remove(&r, &w, id); break;
		case SSH_FXP_MKDIR: do_mkdir(&r, &w, id); break;
		case SSH_FXP_RMDIR: do_rmdir(&r, &w, id); break;
		case SSH_FXP_REALPATH: do_realpath(&r, &w, id); break;
		case SSH_FXP_STAT: do_stat(&r, &w, id, 1); break;
		case SSH_FXP_RENAME: do_rename(&r, &w, id, 0); break;
		case SSH_FXP_READLINK: do_readlink(&r, &w, id); break;
		case SSH_FXP_SYMLINK: do_symlink(&r, &w, id); break;
		case SSH_FXP_EXTENDED: do_extended(&r, &w, id); break;
		default: send_status(&w, id, SSH_FX_OP_UNSUPPORTED, "Unsupported"); break;
		}
	}

	for (i = 0; i < MAX_HANDLES; i++)
		if (handles[i].type != H_UNUSED) handle_close_slot(&handles[i]);
	wb_free(&w);
	free(pkt);
	return 0;
}
