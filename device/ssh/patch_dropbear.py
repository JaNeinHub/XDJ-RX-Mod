#!/usr/bin/env python3
"""Apply XDJRX-MOD root-PIN auth, shell, and embedded SFTP v3 patches to a Dropbear source tree.

Why these patches exist:
- XDJ-RX's rootfs (/etc/passwd, /etc/shadow, /etc/shells) may be read-only or reset on reboot;
  only /root/rbp is guaranteed persistent and writable.
- Authenticates 'root' strictly against /root/rbp/xdjmod-sshpass using 10,000-round salted
  SHA-256 "$xdj256$<32hex-salt>$<64hex-digest>" with constant-time compare (fail-closed, no libcrypt).
- Always permits /bin/sh as root's login shell regardless of /etc/shells.
- Embeds device/ssh/sftp-server.c directly into dropbear (zero extra ELF binary or execve).
"""
import os
import shutil
import sys


def replace_once(path, old, new):
	with open(path, 'r', encoding='utf-8') as f:
		text = f.read()
	if new in text:
		return
	if text.count(old) != 1:
		raise SystemExit('patch_dropbear: expected 1 match in %s, found %d' % (path, text.count(old)))
	with open(path, 'w', encoding='utf-8', newline='\n') as f:
		f.write(text.replace(old, new, 1))


def main():
	if len(sys.argv) != 2:
		raise SystemExit('usage: patch_dropbear.py <dropbear-src-dir>')
	root = sys.argv[1]
	src = os.path.join(root, 'src')
	here = os.path.dirname(os.path.abspath(__file__))

	# 1. common-session.c: fill_passwd() handles root via /root/rbp/xdjmod-sshpass (fail-closed)
	replace_once(
		os.path.join(src, 'common-session.c'),
		'''\tpw = getpwnam(username);
\tif (!pw) {
\t\treturn;
\t}''',
		'''\t/* XDJRX-MOD: allow root only, authenticate via persistent /root/rbp/xdjmod-sshpass */
\tif (strcmp(username, "root") != 0) {
\t\treturn;
\t}
\t{
\t\tconst char *passfile = getenv("XDJMOD_SSHPASS");
\t\tchar pbuf[256];
\t\tFILE *pf;
\t\tif (!passfile || !passfile[0]) passfile = "/root/rbp/xdjmod-sshpass";
\t\tses.authstate.pw_uid = 0;
\t\tses.authstate.pw_gid = 0;
\t\tses.authstate.pw_name = m_strdup("root");
\t\tses.authstate.pw_dir = m_strdup("/root");
\t\tses.authstate.pw_shell = m_strdup("/bin/sh");
\t\tpbuf[0] = '\\0';
\t\tpf = fopen(passfile, "r");
\t\tif (pf) {
\t\t\tif (fgets(pbuf, sizeof(pbuf), pf)) {
\t\t\t\tsize_t n = strlen(pbuf);
\t\t\t\twhile (n > 0 && (pbuf[n - 1] == '\\n' || pbuf[n - 1] == '\\r')) pbuf[--n] = '\\0';
\t\t\t}
\t\t\tfclose(pf);
\t\t}
\t\t/* Fail-closed if password file is missing or empty */
\t\tses.authstate.pw_passwd = m_strdup(pbuf[0] ? pbuf : "!!");
\t\tm_burn(pbuf, sizeof(pbuf));
\t\treturn;
\t}
\tpw = getpwnam(username);
\tif (!pw) {
\t\treturn;
\t}''',
	)

	# 2. svr-auth.c: always accept /bin/sh regardless of /etc/shells on embedded rootfs
	replace_once(
		os.path.join(src, 'svr-auth.c'),
		'''\t/* check the shell is valid. If /etc/shells doesn't exist, getusershell()''',
		'''\tif (strcmp(usershell, "/bin/sh") == 0) {
\t\tgoto goodshell;
\t}
\t/* check the shell is valid. If /etc/shells doesn't exist, getusershell()''',
	)

	# 3. svr-authpasswd.c: verify $xdj256$<32hex-salt>$<64hex-digest> only (no libcrypt dependency)
	replace_once(
		os.path.join(src, 'svr-authpasswd.c'),
		'''static int constant_time_strcmp(const char* a, const char* b) {''',
		'''static int xdj_hexval(char c) {
\tif (c >= '0' && c <= '9') return c - '0';
\tif (c >= 'a' && c <= 'f') return c - 'a' + 10;
\tif (c >= 'A' && c <= 'F') return c - 'A' + 10;
\treturn -1;
}

static int xdj_unhex(const char *s, unsigned char *out, size_t nbytes) {
\tsize_t i;
\tfor (i = 0; i < nbytes; i++) {
\t\tint hi = xdj_hexval(s[2 * i]), lo = xdj_hexval(s[2 * i + 1]);
\t\tif (hi < 0 || lo < 0) return 0;
\t\tout[i] = (unsigned char)((hi << 4) | lo);
\t}
\treturn 1;
}

/* Verify "$xdj256$<32-hex-salt>$<64-hex-digest>" using 10,000 rounds of salted SHA-256. */
static int xdj_verify_pass(const char *password, unsigned int passwordlen, const char *stored) {
\tunsigned char salt[16], want[32], digest[32];
\thash_state hs;
\tunsigned int r;
\tint eq;
\tif (!stored || strncmp(stored, "$xdj256$", 8) != 0 || strlen(stored) != 105 || stored[40] != '$')
\t\treturn 0;
\tif (!xdj_unhex(stored + 8, salt, 16) || !xdj_unhex(stored + 41, want, 32))
\t\treturn 0;
\tsha256_init(&hs);
\tsha256_process(&hs, salt, 16);
\tsha256_process(&hs, (const unsigned char *)password, passwordlen);
\tsha256_done(&hs, digest);
\tfor (r = 1; r < 10000; r++) {
\t\tsha256_init(&hs);
\t\tsha256_process(&hs, digest, 32);
\t\tsha256_process(&hs, salt, 16);
\t\tsha256_process(&hs, (const unsigned char *)password, passwordlen);
\t\tsha256_done(&hs, digest);
\t}
\teq = (constant_time_memcmp(digest, want, 32) == 0);
\tm_burn(salt, sizeof(salt));
\tm_burn(want, sizeof(want));
\tm_burn(digest, sizeof(digest));
\tm_burn(&hs, sizeof(hs));
\treturn eq;
}

static int constant_time_strcmp(const char* a, const char* b) {''',
	)

	replace_once(
		os.path.join(src, 'svr-authpasswd.c'),
		'''\tif (valid_user && passwordlen <= DROPBEAR_MAX_PASSWORD_LEN) {
\t\t/* the first bytes of passwdcrypt are the salt */
\t\tpasswdcrypt = ses.authstate.pw_passwd;
\t\ttestcrypt = crypt(password, passwdcrypt);
\t}''',
		'''\tint xdj_ok = 0;
\tif (valid_user && passwordlen <= DROPBEAR_MAX_PASSWORD_LEN) {
\t\tpasswdcrypt = ses.authstate.pw_passwd;
\t\txdj_ok = xdj_verify_pass(password, passwordlen, passwdcrypt);
\t}
\t(void)testcrypt;''',
	)

	replace_once(
		os.path.join(src, 'svr-authpasswd.c'),
		'''\t/* check for accounts without password, or crypt() errored out */
\tif (testcrypt == NULL || strnlen(passwdcrypt, 4) < 4 ) {
\t\tdropbear_log(LOG_WARNING, "User account '%s' does not accept password",
\t\t\t\tses.authstate.pw_name);
\t\tsend_msg_userauth_failure(0, 1);
\t\treturn;
\t}

\tif (constant_time_strcmp(testcrypt, passwdcrypt) == 0) {''',
		'''\tif (!passwdcrypt || strncmp(passwdcrypt, "$xdj256$", 8) != 0) {
\t\tdropbear_log(LOG_WARNING, "User account '%s' does not accept password",
\t\t\t\tses.authstate.pw_name);
\t\tsend_msg_userauth_failure(0, 1);
\t\treturn;
\t}

\tif (xdj_ok) {''',
	)

	# 4. svr-kex.c: avoid sign_key_fingerprint() dependency when pubkey auth is disabled
	replace_once(
		os.path.join(src, 'svr-kex.c'),
		'''\tif (ret == DROPBEAR_SUCCESS) {
\t\tchar *fp = NULL;
\t\tunsigned int len;
\t\tbuffer *key_buf = buf_new(MAX_PUBKEY_SIZE);
\t\tbuf_put_pub_key(key_buf, svr_opts.hostkey, type);
\t\tbuf_setpos(key_buf, 4);
\t\tlen = key_buf->len - key_buf->pos;
\t\tfp = sign_key_fingerprint(buf_getptr(key_buf, len), len);
\t\tdropbear_log(LOG_INFO, "Generated hostkey %s, fingerprint is %s",
\t\t\texpand_fn, fp);
\t\tm_free(fp);
\t\tbuf_free(key_buf);
\t}''',
		'''\tif (ret == DROPBEAR_SUCCESS) {
\t\tdropbear_log(LOG_INFO, "Generated hostkey %s", expand_fn);
\t}''',
	)

	# 5. Embed sftp-server.c directly inside dropbear (no second binary, no execve)
	shutil.copyfile(os.path.join(here, 'sftp-server.c'), os.path.join(src, 'xdj_sftp.c'))

	replace_once(
		os.path.join(src, 'svr-chansession.c'),
		'#include "runopts.h"',
		'#include "runopts.h"\nextern int xdj_sftp_main(void);',
	)
	replace_once(
		os.path.join(src, 'svr-chansession.c'),
		'''\t\t\tif ((cmdlen == 4) && strncmp(chansess->cmd, "sftp", 4) == 0) {
\t\t\t\tchar *expand_path = expand_homedir_path(SFTPSERVER_PATH);
\t\t\t\tm_free(chansess->cmd);
\t\t\t\tchansess->cmd = m_strdup(expand_path);
\t\t\t\tm_free(expand_path);''',
		'''\t\t\tif ((cmdlen == 4) && strncmp(chansess->cmd, "sftp", 4) == 0) {
\t\t\t\tm_free(chansess->cmd);
\t\t\t\tchansess->cmd = m_strdup("__xdj_sftp__");''',
	)
	replace_once(
		os.path.join(src, 'svr-chansession.c'),
		'\tusershell = m_strdup(get_user_shell());',
		'''\tif (chansess->cmd && strcmp(chansess->cmd, "__xdj_sftp__") == 0) {
\t\tunsigned int fd;
\t\tfor (fd = 3; fd <= (unsigned int)ses.maxfd; fd++) {
\t\t\tm_close(fd);
\t\t}
\t\t_exit(xdj_sftp_main());
\t}
\tusershell = m_strdup(get_user_shell());''',
	)
	replace_once(
		os.path.join(root, 'Makefile.in'),
		'svr-chansession.o',
		'svr-chansession.o xdj_sftp.o',
	)

	print('patch_dropbear: patched successfully')


if __name__ == '__main__':
	main()
