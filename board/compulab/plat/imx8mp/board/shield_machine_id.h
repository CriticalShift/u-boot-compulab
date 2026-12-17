/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Shield Ubuntu: derive a per-unit systemd machine-id. Pure logic: no I/O,
 * only unsigned char and unsigned int, so boot/tests/shield-machine-id-test.c
 * builds it on the host (`task boot:machine-id-test`).
 *
 * Inputs (shield-ubuntu docs/work/machine-id-unique/plan.md, D-3):
 *  - uid: the SoC's 128-bit unique id, the same 16 bytes as Linux's
 *    /sys/devices/soc0/serial_number (32 hex), from the OCOTP words at
 *    bank/word 40/1, 40/0, 0/3, 0/2, big endian, in that order;
 *  - serial: the optional manufacturer serial from the cidata partition.
 *
 *  with a serial:  d = SHA-256("shield-machine-id-v2" || uid || serial)
 *  without:        d = SHA-256("shield-machine-id-v1" || uid)
 *  id = d[0..15] with byte 6 = (b6 & 0x0f) | 0x40, byte 8 = (b8 & 0x3f) | 0x80,
 *  printed as 32 lowercase hex.
 */
#ifndef SHIELD_MACHINE_ID_H
#define SHIELD_MACHINE_ID_H

#define SHIELD_MID_LABEL_V1	"shield-machine-id-v1"
#define SHIELD_MID_LABEL_V2	"shield-machine-id-v2"
#define SHIELD_MID_LABEL_LEN	20
#define SHIELD_MID_UID_LEN	16
#define SHIELD_MID_SERIAL_MAX	64
/* serial + "\r\n" */
#define SHIELD_MID_FILE_MAX	(SHIELD_MID_SERIAL_MAX + 2)
/* label + uid + serial */
#define SHIELD_MID_INPUT_MAX	(SHIELD_MID_LABEL_LEN + SHIELD_MID_UID_LEN + \
				 SHIELD_MID_SERIAL_MAX)

/*
 * Is the file content a valid serial? Valid: at most 66 bytes, S, S\n or
 * S\r\n with S 1-64 bytes in 0x21-0x7e. On 1, *slen is the length of S (S
 * starts at buf).
 */
static inline int shield_mid_serial_valid(const unsigned char *buf,
					  unsigned int n, unsigned int *slen)
{
	unsigned int i;

	if (n > SHIELD_MID_FILE_MAX)
		return 0;
	if (n && buf[n - 1] == '\n') {
		n--;
		if (n && buf[n - 1] == '\r')
			n--;
	}
	if (n < 1 || n > SHIELD_MID_SERIAL_MAX)
		return 0;
	for (i = 0; i < n; i++)
		if (buf[i] < 0x21 || buf[i] > 0x7e)
			return 0;
	*slen = n;
	return 1;
}

/* words: the OCOTP words in serial_number order; 1 when all four are zero. */
static inline int shield_mid_uid_zero(const unsigned int words[4])
{
	return !(words[0] | words[1] | words[2] | words[3]);
}

/* Four words to 16 bytes, each big endian, in order. */
static inline void shield_mid_uid_bytes(const unsigned int words[4],
					unsigned char uid[SHIELD_MID_UID_LEN])
{
	int i;

	for (i = 0; i < 4; i++) {
		uid[4 * i] = words[i] >> 24;
		uid[4 * i + 1] = words[i] >> 16;
		uid[4 * i + 2] = words[i] >> 8;
		uid[4 * i + 3] = words[i];
	}
}

/*
 * Build the hash input. serial NULL selects v1. out holds
 * SHIELD_MID_INPUT_MAX bytes; returns the length.
 */
static inline unsigned int shield_mid_input(const unsigned char *uid,
					    const unsigned char *serial,
					    unsigned int slen,
					    unsigned char *out)
{
	const char *label = serial ? SHIELD_MID_LABEL_V2 : SHIELD_MID_LABEL_V1;
	unsigned int n = 0, i;

	for (i = 0; i < SHIELD_MID_LABEL_LEN; i++)
		out[n++] = label[i];
	for (i = 0; i < SHIELD_MID_UID_LEN; i++)
		out[n++] = uid[i];
	if (serial)
		for (i = 0; i < slen; i++)
			out[n++] = serial[i];
	return n;
}

/* 32-byte digest to 32 lowercase hex plus NUL, with the UUID v4 bits. */
static inline void shield_mid_hex(const unsigned char digest[32], char out[33])
{
	static const char hex[] = "0123456789abcdef";
	unsigned char b[16];
	int i;

	for (i = 0; i < 16; i++)
		b[i] = digest[i];
	b[6] = (b[6] & 0x0f) | 0x40;
	b[8] = (b[8] & 0x3f) | 0x80;
	for (i = 0; i < 16; i++) {
		out[2 * i] = hex[b[i] >> 4];
		out[2 * i + 1] = hex[b[i] & 15];
	}
	out[32] = 0;
}

#define SHIELD_MID_ARG_PREFIX	"systemd.machine_id="
/* prefix + 32 hex + NUL */
#define SHIELD_MID_ARG_SIZE	(sizeof(SHIELD_MID_ARG_PREFIX) + 32)

/*
 * "systemd.machine_id=<32 hex>" into out (size n). Returns the length, or -1
 * when it does not fit whole: the caller then leaves the id to the OS, never a
 * cut value (a cut id is rejected by systemd).
 */
static inline int shield_mid_arg(const char hex[33], char *out, unsigned int n)
{
	unsigned int i, p = 0;

	if (n < SHIELD_MID_ARG_SIZE)
		return -1;
	for (i = 0; i < sizeof(SHIELD_MID_ARG_PREFIX) - 1; i++)
		out[p++] = SHIELD_MID_ARG_PREFIX[i];
	for (i = 0; i < 32; i++) {
		if (!hex[i])
			return -1;
		out[p++] = hex[i];
	}
	out[p] = 0;
	return p;
}

#endif /* SHIELD_MACHINE_ID_H */
