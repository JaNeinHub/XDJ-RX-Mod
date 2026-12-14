/*
 * Ultra-minimal Dropbear configuration for Pioneer DJ XDJ-RX (ARMv7 Cortex-A9, glibc 2.13).
 * Single combined SSH + embedded SFTP v3 binary (~88 KB raw, ~46 KB gzipped):
 * - Curve25519 + Ed25519 + ChaCha20-Poly1305 (fast on Cortex-A9, zero AES/DH/RSA/LibTomMath tables)
 * - Root password auth only via /root/rbp/xdjmod-sshpass (4-digit PIN hashed with 10,000-round salted SHA-256)
 * - Embedded SFTP v3 server (no separate binary, no execve overhead)
 * - Tight connection and auth-retry limits for local DJ network safety
 */
#ifndef DROPBEAR_LOCALOPTIONS_H
#define DROPBEAR_LOCALOPTIONS_H

#define DROPBEAR_SMALL_CODE 1

/* Modern fast AEAD cipher only (supported by OpenSSH, FileZilla, WinSCP, PuTTY, macOS, Windows 10/11) */
#define DROPBEAR_CHACHA20POLY1305 1
#define DROPBEAR_AES128 0
#define DROPBEAR_AES256 0
#define DROPBEAR_ENABLE_CTR_MODE 0
#define DROPBEAR_ENABLE_CBC_MODE 0
#define DROPBEAR_ENABLE_GCM_MODE 0
#define DROPBEAR_3DES 0

/* ChaCha20-Poly1305 is AEAD, so standalone HMAC algorithms are unnecessary */
#define DROPBEAR_SHA2_256_HMAC 0
#define DROPBEAR_SHA1_HMAC 0
#define DROPBEAR_SHA2_512_HMAC 0
#define DROPBEAR_SHA1_96_HMAC 0

/* Host key: Ed25519 only */
#define DROPBEAR_ED25519 1
#define DROPBEAR_RSA 0
#define DROPBEAR_RSA_SHA1 0
#define DROPBEAR_ECDSA 0
#define DROPBEAR_DSS 0
#define DROPBEAR_SK_KEYS 0

/* Key exchange: Curve25519 only */
#define DROPBEAR_CURVE25519 1
#define DROPBEAR_DH_GROUP14_SHA256 0
#define DROPBEAR_DH_GROUP14_SHA1 0
#define DROPBEAR_DH_GROUP16 0
#define DROPBEAR_DH_GROUP1 0
#define DROPBEAR_ECDH 0
#define DROPBEAR_SNTRUP761 0
#define DROPBEAR_MLKEM768 0
#define DROPBEAR_KEXGUESS2 0

/* Root PIN password auth only */
#define DROPBEAR_SVR_PASSWORD_AUTH 1
#define DROPBEAR_SVR_PUBKEY_AUTH 0
#define DROPBEAR_SVR_PUBKEY_OPTIONS 0
#define DROPBEAR_SVR_PAM_AUTH 0
#define DROPBEAR_SVR_MULTIUSER 0

/* Embedded SFTP v3 subsystem (invokes xdj_sftp_main() directly inside forked child) */
#define DROPBEAR_SFTPSERVER 1
#define SFTPSERVER_PATH "__xdj_sftp__"

/* Persistent writable paths on XDJ-RX data partition (/root/rbp) & tmpfs (/tmp) */
#define ED25519_PRIV_FILENAME "/root/rbp/xdjmod_ssh_ed25519_key"
#define DROPBEAR_PIDFILE "/tmp/xdjmod-dropbear.pid"
#define DEFAULT_PATH "/root/pioneer:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
#define DEFAULT_ROOT_PATH "/root/pioneer:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"

/* Disable unneeded forwarding, client features, MOTD, DNS, inetd, plugins */
#define DROPBEAR_X11FWD 0
#define DROPBEAR_SVR_LOCALTCPFWD 0
#define DROPBEAR_SVR_REMOTETCPFWD 0
#define DROPBEAR_SVR_AGENTFWD 0
#define DROPBEAR_CLI_LOCALTCPFWD 0
#define DROPBEAR_CLI_REMOTETCPFWD 0
#define DROPBEAR_CLI_AGENTFWD 0
#define DROPBEAR_CLI_PROXYCMD 0
#define DROPBEAR_CLI_NETCAT 0
#define DO_MOTD 0
#define DO_HOST_LOOKUP 0
#define INETD_MODE 0
#define DROPBEAR_PLUGIN 0

/* Tight resource & brute-force bounds */
#define MAX_UNAUTH_PER_IP 2
#define MAX_UNAUTH_CLIENTS 4
#define DEFAULT_RECV_WINDOW 65536
#define MAX_AUTH_TRIES 3
#define AUTH_TIMEOUT 60

#endif
