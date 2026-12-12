/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Shield: pure decision logic for the recovery boot (shield_recovery.c). No
 * I/O and no libc, so boot/tests/shield-recovery-test.c builds it on the host.
 *
 * Boot decision (shield-ubuntu docs/decisions/0005, plan D-3):
 *  - recovery is wanted when the user button is held or the env flag
 *    shield_recovery_once=1 is set;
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
	SHIELD_WHY_SAVE_FAILED,	/* the flag could not be cleared */
};

struct shield_choice {
	enum shield_action action;
	int clear_flag;		/* delete the env flag and save it */
	enum shield_why why;
};

/*
 * button, flag: 0 or 1. save_ok: whether clearing the flag and
 * saving the env worked; call first with 1 to learn clear_flag, then again
 * with the real result when clear_flag was set.
 */
static inline struct shield_choice shield_boot_choice(int button, int flag,
						      int save_ok)
{
	struct shield_choice c = { SHIELD_ACT_NORMAL, 0, SHIELD_WHY_NONE };

	if (!button && !flag)
		return c;

	c.clear_flag = flag ? 1 : 0;
	if (c.clear_flag && !save_ok && !button) {
		c.why = SHIELD_WHY_SAVE_FAILED;
		return c;
	}
	c.action = SHIELD_ACT_RECOVERY;
	return c;
}

#endif /* SHIELD_RECOVERY_H */
