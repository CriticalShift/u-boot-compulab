/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Shield: pure decision logic for the recovery boot and the eMMC write
 * protection range (shield_recovery.c). No I/O and no libc, so
 * boot/tests/shield-recovery-test.c builds it on the host.
 *
 * Boot decision (shield-ubuntu docs/decisions/0005, plan D-3):
 *  - recovery is wanted when the user button is held or the env flag
 *    shield_recovery_once=1 is set;
 *  - if write protection survived a reset (it should not: every reset clears
 *    it), recovery is not entered, the flag is dropped, and the boot is
 *    normal. This stops a reset loop;
 *  - the flag is dropped before the recovery boot; a failed save with only the
 *    flag (no button) boots normally, so a flag that cannot be cleared cannot
 *    loop either.
 */
#ifndef SHIELD_RECOVERY_H
#define SHIELD_RECOVERY_H

enum shield_action {
	SHIELD_ACT_NORMAL,
	SHIELD_ACT_RECOVERY,
};

enum shield_why {
	SHIELD_WHY_NONE,
	SHIELD_WHY_WP_ACTIVE,	/* protection still active after a reset */
	SHIELD_WHY_SAVE_FAILED,	/* the flag could not be cleared */
};

struct shield_choice {
	enum shield_action action;
	int clear_flag;		/* delete the env flag and save it */
	enum shield_why why;
};

/*
 * button, flag, wp_active: 0 or 1. save_ok: whether clearing the flag and
 * saving the env worked; call first with 1 to learn clear_flag, then again
 * with the real result when clear_flag was set.
 */
static inline struct shield_choice shield_boot_choice(int button, int flag,
						      int wp_active, int save_ok)
{
	struct shield_choice c = { SHIELD_ACT_NORMAL, 0, SHIELD_WHY_NONE };

	if (!button && !flag)
		return c;

	c.clear_flag = flag ? 1 : 0;
	if (wp_active) {
		c.why = SHIELD_WHY_WP_ACTIVE;
		return c;
	}
	if (c.clear_flag && !save_ok && !button) {
		c.why = SHIELD_WHY_SAVE_FAILED;
		return c;
	}
	c.action = SHIELD_ACT_RECOVERY;
	return c;
}

/* ---- write protection range ---- */

struct shield_part {
	const char *name;
	unsigned long long start;	/* first LBA */
	unsigned long long size;	/* sectors */
};

enum shield_range_rc {
	SHIELD_RANGE_OK = 0,
	SHIELD_RANGE_NO_NAME = -1,	/* a listed partition does not exist */
	SHIELD_RANGE_OVERLAP = -2,	/* an unlisted partition starts inside the last group */
	SHIELD_RANGE_BAD = -3,		/* bad arguments (group size 0, empty list) */
};

static inline int shield_name_eq(const char *a, unsigned int alen, const char *b)
{
	unsigned int i;

	for (i = 0; i < alen; i++)
		if (!b[i] || a[i] != b[i])
			return 0;
	return b[alen] == '\0';
}

static inline int shield_name_listed(const char *names, const char *name)
{
	const char *p = names;

	while (*p) {
		const char *s;
		unsigned int n = 0;

		while (*p == ' ')
			p++;
		if (!*p)
			break;
		s = p;
		while (*p && *p != ' ') {
			p++;
			n++;
		}
		if (shield_name_eq(s, n, name))
			return 1;
	}
	return 0;
}

/*
 * The protected range is LBA 0 up to the end of the last partition named in
 * `names` (space separated), rounded up to the write-protect group size g (in
 * sectors, the group size is both the erase unit for the CMD28 address and
 * the protection granule). *end is the exclusive end LBA.
 *
 * Refused (nonzero return):
 *  - a name is not in the table: *end = 0;
 *  - a partition that is not listed starts inside the rounded-up last group
 *    (protecting it would protect part of an unprotected partition):
 *    *end is the end rounded down to a group boundary, which the caller may
 *    use with a warning; that range leaves the tail of the listed partitions
 *    unprotected, never an unlisted one protected.
 */
static inline int shield_wp_range(const struct shield_part *parts, int nparts,
				  const char *names, unsigned long long g,
				  unsigned long long *end)
{
	unsigned long long last = 0, up, down;
	const char *p = names;
	int i, listed = 0;

	*end = 0;
	if (!g || !names)
		return SHIELD_RANGE_BAD;

	while (*p) {
		const char *s;
		unsigned int n = 0;
		int found = 0;

		while (*p == ' ')
			p++;
		if (!*p)
			break;
		s = p;
		while (*p && *p != ' ') {
			p++;
			n++;
		}
		for (i = 0; i < nparts; i++) {
			if (shield_name_eq(s, n, parts[i].name)) {
				unsigned long long e = parts[i].start + parts[i].size;

				if (e > last)
					last = e;
				found = 1;
				break;
			}
		}
		if (!found)
			return SHIELD_RANGE_NO_NAME;
		listed++;
	}
	if (!listed)
		return SHIELD_RANGE_BAD;

	up = ((last + g - 1) / g) * g;
	down = (last / g) * g;
	*end = up;

	for (i = 0; i < nparts; i++) {
		if (shield_name_listed(names, parts[i].name))
			continue;
		/* An unlisted partition that overlaps [last, up) */
		if (parts[i].start < up && parts[i].start + parts[i].size > last) {
			*end = down;
			return SHIELD_RANGE_OVERLAP;
		}
	}
	return SHIELD_RANGE_OK;
}

#endif /* SHIELD_RECOVERY_H */
