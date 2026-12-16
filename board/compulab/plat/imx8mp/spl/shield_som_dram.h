/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Shield: check the SoM's CompuLab ordering code against the DRAM variant
 * this SPL was built for (d2, d4, d1d8). Pure logic: no I/O, no U-Boot
 * headers, so boot/tests/shield-som-dram-test.c builds it on the host.
 *
 * The ordering code (for example "C1800QM-D4-N32-E") is in the SoM EEPROM,
 * chip 0x50, as five 16 byte option fields at offset 144. It spans fields,
 * and U-Boot proper joins them the same way (cl_eeprom_read_options), so
 * the string the SPL prints equals the DT root property product-options.
 *
 * CompuLab's DRAM option codes are D1, D2, D4, D8 (1, 2, 4, 8 GB). D1 and
 * D8 are both in the d1d8 tables.
 */
#ifndef SHIELD_SOM_DRAM_H
#define SHIELD_SOM_DRAM_H

#define SHIELD_SOM_OPT_NUM	5
#define SHIELD_SOM_OPT_SIZE	16
/* Joined string: five fields of at most 15 characters, and the NUL. */
/* Room for a DRAM token ("D4"); a longer one is not a valid code. */
#define SHIELD_SOM_CODE_MAX	8
#define SHIELD_SOM_OPTS_MAX	(SHIELD_SOM_OPT_NUM * (SHIELD_SOM_OPT_SIZE - 1) + 1)

enum shield_dram {
	SHIELD_DRAM_UNKNOWN,
	SHIELD_DRAM_D2,
	SHIELD_DRAM_D4,
	SHIELD_DRAM_D1D8,
};

enum shield_som_verdict {
	SHIELD_SOM_MATCH,
	SHIELD_SOM_MISMATCH_HALT,	/* SDP load: halt before DRAM init */
	SHIELD_SOM_MISMATCH_CONTINUE,	/* eMMC boot: warn, boot */
	SHIELD_SOM_NO_CODE,		/* no or unusable DRAM code */
};

static inline const char *shield_dram_name(enum shield_dram d)
{
	switch (d) {
	case SHIELD_DRAM_D2:
		return "d2";
	case SHIELD_DRAM_D4:
		return "d4";
	case SHIELD_DRAM_D1D8:
		return "d1d8";
	default:
		return "unknown";
	}
}

/*
 * Join the option fields as cl_eeprom_read_options does: skip a field whose
 * first byte is 0xFF (unwritten) or 0x00, cut each at its first NUL or after
 * 15 characters, concatenate. out needs SHIELD_SOM_OPTS_MAX bytes.
 * Returns the length.
 */
static inline int shield_som_join(char *out,
				  const unsigned char fields[][SHIELD_SOM_OPT_SIZE])
{
	int len = 0;
	int i, j;

	for (i = 0; i < SHIELD_SOM_OPT_NUM; i++) {
		if (fields[i][0] == 0xff || fields[i][0] == 0x00)
			continue;
		for (j = 0; j < SHIELD_SOM_OPT_SIZE - 1 && fields[i][j]; j++)
			out[len++] = (char)fields[i][j];
	}
	out[len] = '\0';
	return len;
}

/*
 * The DRAM variant a joined ordering code names. Tokens are split on '-'; the
 * DRAM token is one that is 'D' and digits only. No such token, two different
 * ones, or a number other than 1, 2, 4, 8: SHIELD_DRAM_UNKNOWN. code (not NULL)
 * gets the DRAM token's text ("D4"), or "" when the result is UNKNOWN.
 */
static inline enum shield_dram shield_som_dram_scan(const char *opts,
						    char code[SHIELD_SOM_CODE_MAX])
{
	enum shield_dram found = SHIELD_DRAM_UNKNOWN;
	const char *p = opts;

	code[0] = '\0';
	while (*p) {
		const char *tok = p;
		int n = 0, digits = 0;
		enum shield_dram d;

		while (*p && *p != '-')
			p++;
		if (*tok == 'D' && p - tok > 1) {
			const char *q;

			for (q = tok + 1; q < p && *q >= '0' && *q <= '9'; q++) {
				if (digits < 6)
					n = n * 10 + (*q - '0');
				digits++;
			}
			if (q == p) {
				if (digits > 6)
					return SHIELD_DRAM_UNKNOWN;
				switch (n) {
				case 1:
				case 8:
					d = SHIELD_DRAM_D1D8;
					break;
				case 2:
					d = SHIELD_DRAM_D2;
					break;
				case 4:
					d = SHIELD_DRAM_D4;
					break;
				default:
					return SHIELD_DRAM_UNKNOWN;
				}
				if (found != SHIELD_DRAM_UNKNOWN && found != d)
					return SHIELD_DRAM_UNKNOWN;
				if (found == SHIELD_DRAM_UNKNOWN) {
					int k;

					for (k = 0; k < p - tok; k++)
						code[k] = tok[k];
					code[k] = '\0';
				}
				found = d;
			}
		}
		if (*p == '-')
			p++;
	}
	return found;
}

static inline enum shield_dram shield_som_dram_of(const char *opts,
						  char code[SHIELD_SOM_CODE_MAX])
{
	enum shield_dram d = shield_som_dram_scan(opts, code);

	if (d == SHIELD_DRAM_UNKNOWN)
		code[0] = '\0';
	return d;
}

static inline enum shield_som_verdict shield_som_decide(enum shield_dram mine,
							enum shield_dram code,
							int sdp_load)
{
	if (code == SHIELD_DRAM_UNKNOWN)
		return SHIELD_SOM_NO_CODE;
	if (code == mine)
		return SHIELD_SOM_MATCH;
	return sdp_load ? SHIELD_SOM_MISMATCH_HALT : SHIELD_SOM_MISMATCH_CONTINUE;
}

#endif /* SHIELD_SOM_DRAM_H */
