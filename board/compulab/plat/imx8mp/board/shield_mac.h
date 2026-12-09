/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Shield: choose the LAN (eth0, FEC) and WAN (eth1, EQOS) MAC addresses from
 * the two SoM EEPROM fields. Pure logic: no I/O, no randomness, only
 * unsigned char, so boot/tests/shield-mac-test.c builds it on the host.
 *
 * Policy (docs/decisions/0004-shield-mac-policy.md):
 *  - a port uses its own field (MAC0 = LAN, MAC1 = WAN) when it is valid;
 *  - a blank field is derived as the other port's valid field + 1 (48 bit);
 *  - both blank: the caller's random address is WAN and WAN + 1 is LAN;
 *  - a failed EEPROM read selects nothing.
 */
#ifndef SHIELD_MAC_H
#define SHIELD_MAC_H

enum shield_mac_src {
	SHIELD_MAC_NONE,
	SHIELD_MAC_EEPROM,
	SHIELD_MAC_DERIVED,
	SHIELD_MAC_RANDOM,
	SHIELD_MAC_ENV,
};

static inline const char *shield_mac_src_name(enum shield_mac_src src)
{
	switch (src) {
	case SHIELD_MAC_EEPROM:
		return "eeprom";
	case SHIELD_MAC_DERIVED:
		return "derived";
	case SHIELD_MAC_RANDOM:
		return "random";
	case SHIELD_MAC_ENV:
		return "env";
	default:
		return "none";
	}
}

/* Same test as is_valid_ethaddr(): not all zero, not multicast. */
static inline int shield_mac_valid(const unsigned char *m)
{
	if (!(m[0] | m[1] | m[2] | m[3] | m[4] | m[5]))
		return 0;
	return !(m[0] & 1);
}

static inline void shield_mac_copy(unsigned char *dst, const unsigned char *src)
{
	int i;

	for (i = 0; i < 6; i++)
		dst[i] = src[i];
}

static inline int shield_mac_equal(const unsigned char *a, const unsigned char *b)
{
	int i;

	for (i = 0; i < 6; i++)
		if (a[i] != b[i])
			return 0;
	return 1;
}

/* dst = src + 1 across all 48 bits (dst may equal src) */
static inline void shield_mac_inc(unsigned char *dst, const unsigned char *src)
{
	int i, carry = 1;

	for (i = 5; i >= 0; i--) {
		unsigned int v = src[i] + carry;

		dst[i] = v & 0xff;
		carry = v >> 8;
	}
}

/*
 * Fill lan/wan and their sources. With read_ok false both sources are
 * SHIELD_MAC_NONE and lan/wan are left untouched. rnd must be a valid
 * address; it is used only when both fields are blank.
 */
static inline void shield_mac_select(int read_ok,
				     const unsigned char *mac0,
				     const unsigned char *mac1,
				     const unsigned char *rnd,
				     unsigned char *lan, unsigned char *wan,
				     enum shield_mac_src *lan_src,
				     enum shield_mac_src *wan_src)
{
	int v0, v1;

	if (!read_ok) {
		*lan_src = SHIELD_MAC_NONE;
		*wan_src = SHIELD_MAC_NONE;
		return;
	}

	v0 = shield_mac_valid(mac0);
	v1 = shield_mac_valid(mac1);

	if (v0 && v1) {
		shield_mac_copy(lan, mac0);
		shield_mac_copy(wan, mac1);
		*lan_src = SHIELD_MAC_EEPROM;
		*wan_src = SHIELD_MAC_EEPROM;
	} else if (v1) {
		shield_mac_copy(wan, mac1);
		shield_mac_inc(lan, mac1);
		*lan_src = SHIELD_MAC_DERIVED;
		*wan_src = SHIELD_MAC_EEPROM;
	} else if (v0) {
		shield_mac_copy(lan, mac0);
		shield_mac_inc(wan, mac0);
		*lan_src = SHIELD_MAC_EEPROM;
		*wan_src = SHIELD_MAC_DERIVED;
	} else {
		shield_mac_copy(wan, rnd);
		shield_mac_inc(lan, rnd);
		*lan_src = SHIELD_MAC_RANDOM;
		*wan_src = SHIELD_MAC_RANDOM;
	}
}

/*
 * The env wins (doc/README.enetaddr). env is NULL when the variable is unset
 * or invalid. Returns 1 when the env must be set to the computed value, 0 to
 * keep it. shown/shown_src are what the console line prints: the computed
 * value and source unless the env holds a different address.
 */
static inline int shield_mac_keep_or_set(const unsigned char *computed,
					 enum shield_mac_src csrc,
					 const unsigned char *env,
					 unsigned char *shown,
					 enum shield_mac_src *shown_src)
{
	if (!env) {
		shield_mac_copy(shown, computed);
		*shown_src = csrc;
		return 1;
	}
	if (shield_mac_equal(env, computed)) {
		shield_mac_copy(shown, computed);
		*shown_src = csrc;
		return 0;
	}
	shield_mac_copy(shown, env);
	*shown_src = SHIELD_MAC_ENV;
	return 0;
}

#endif /* SHIELD_MAC_H */
