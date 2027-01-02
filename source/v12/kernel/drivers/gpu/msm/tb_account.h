/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/cred.h>
#include <linux/pid.h>
#include <linux/rcupdate.h>
#include <linux/hash.h>
#include <linux/sched/clock.h>
#include "kgsl_trace_power.h"
#include "tb_period.h"

/*
 * Single a650. No structure exported by KGSL is extended. Profile slots
 * are owned by the dispatcher, as are the associated timestamps below.
 * Keep same-UID periods ordered across processes/ringbuffers.
 */
static struct {
	u64 sync_ns;
	u64 ticks;
	u32 uid;
} tb_stamps[ADRENO_DRAWOBJ_PROFILE_COUNT];
static struct tb_window tb_windows[256][4];

static void tb_gpu_stamp(struct kgsl_drawobj_cmd *cmd, u64 ticks, u64 clock)
{
	struct kgsl_drawobj *obj = DRAWOBJ(cmd);
	struct kgsl_context *ctx = obj->context;
	struct task_struct *task;
	unsigned int i = cmd->profile_index;
	u64 delta, now;
	unsigned long flags;

	if (!test_bit(CMDOBJ_PROFILE, &cmd->priv) || i >= ARRAY_SIZE(tb_stamps))
		return;
	tb_stamps[i].sync_ns = 0;
	if (!trace_gpu_work_period_enabled() || !ticks ||
	    !(obj->type & CMDOBJ_TYPE) || !ctx || !ctx->proc_priv ||
	    !ctx->proc_priv->pid || (ctx->flags & KGSL_CONTEXT_SECURE) ||
	    test_bit(CMDOBJ_SKIP, &cmd->priv) || cmd->fault_recovery)
		return;

	/* Pair the local-clock sample made while reading the GPU counter
	 * with CLOCK_MONOTONIC_RAW. Reject anomalous migration or stale input.
	 */
	local_irq_save(flags);
	now = ktime_get_raw_ns();
	delta = local_clock() - clock;
	local_irq_restore(flags);
	if (delta > 100000000ULL || now <= delta)
		return;
	rcu_read_lock();
	task = pid_task(ctx->proc_priv->pid, PIDTYPE_PID);
	if (task) {
		tb_stamps[i].uid = __kuid_val(task_uid(task));
		tb_stamps[i].ticks = ticks;
		tb_stamps[i].sync_ns = now - delta;
	}
	rcu_read_unlock();
}

static void tb_gpu_retire(struct kgsl_drawobj_cmd *cmd, u64 start, u64 end)
{
	unsigned int i = cmd->profile_index, j;
	u64 sync, lo, hi, now;
	u32 uid;
	struct tb_window *row, *slot = NULL;

	if (!trace_gpu_work_period_enabled() ||
	    !test_bit(CMDOBJ_PROFILE, &cmd->priv) || i >= ARRAY_SIZE(tb_stamps) ||
	    cmd->fault_recovery || !start || end <= start)
		return;
	sync = tb_stamps[i].sync_ns;
	if (!sync || tb_stamps[i].ticks != cmd->submit_ticks)
		return;
	tb_stamps[i].sync_ns = 0;
	uid = tb_stamps[i].uid;
	row = tb_windows[hash_32(uid, 8)];
	now = ktime_get_raw_ns();
	for (j = 0; j < ARRAY_SIZE(tb_windows[0]); ++j) {
		if (row[j].uid == uid && row[j].end) {
			slot = row + j;
			break;
		}
		if (!row[j].end || now - row[j].end > 3000000000ULL)
			slot = row + j;
	}
	/* Never evict another live interval to make room for a new UID. */
	if (slot && tb_period(slot, uid, sync, cmd->submit_ticks,
			     start, end, now, &lo, &hi))
		trace_gpu_work_period(0, uid, lo, hi, hi - lo);
}
