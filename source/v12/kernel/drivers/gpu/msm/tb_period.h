/* SPDX-License-Identifier: GPL-2.0-only */
/* The a650 19.2 MHz always-on counter can restart after power collapse.
 * Convert only deltas from the same command submission. */
struct tb_window {
	u32 uid;
	u64 end;
};

static inline bool tb_period(struct tb_window *w, u32 uid, u64 sync_ns,
	u64 submit, u64 start, u64 end, u64 now, u64 *lo, u64 *hi)
{
	u64 a, b;

	if (!sync_ns || sync_ns > now || !submit || start < submit ||
	    end <= start || end - submit > 19200000ULL ||
	    now - sync_ns > 3000000000ULL)
		return false;
	a = sync_ns + div_u64((start - submit) * 1000000000ULL, 19200000);
	b = sync_ns + div_u64((end - submit) * 1000000000ULL, 19200000);
	if (b < sync_ns || a < sync_ns)
		return false;
	if (b > now)
		b = now;
	if (w->uid == uid && a < w->end)
		a = w->end;
	if (a >= b || now - b > 2000000000ULL)
		return false;
	w->uid = uid;
	w->end = b;
	*lo = a;
	*hi = b;
	return true;
}
