// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2013-2015,2017,2019, The Linux Foundation. All rights reserved.
 */

#define pr_fmt(fmt) "cpu-boost: " fmt

#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/cpufreq.h>
#include <linux/cpu.h>
#include <linux/cpumask.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/input.h>
#include <linux/time.h>
#include <linux/sysfs.h>

#define cpu_boost_attr_rw(_name)		\
static struct kobj_attribute _name##_attr =	\
__ATTR(_name, 0644, show_##_name, store_##_name)

#define show_one(file_name)			\
static ssize_t show_##file_name			\
(struct kobject *kobj, struct kobj_attribute *attr, char *buf)	\
{								\
	return scnprintf(buf, PAGE_SIZE, "%u\n", file_name);	\
}

#define store_one(file_name)					\
static ssize_t store_##file_name				\
(struct kobject *kobj, struct kobj_attribute *attr,		\
const char *buf, size_t count)					\
{								\
								\
	sscanf(buf, "%u", &file_name);				\
	return count;						\
}

struct cpu_sync {
	int cpu;
	unsigned int input_boost_min;
	unsigned int input_boost_freq;
};

static DEFINE_PER_CPU(struct cpu_sync, sync_info);
static struct workqueue_struct *cpu_boost_wq;

static struct work_struct input_boost_work;

static bool input_boost_enabled;

static unsigned int input_boost_ms = 40;
show_one(input_boost_ms);
store_one(input_boost_ms);
cpu_boost_attr_rw(input_boost_ms);

static unsigned int sched_boost_on_input;
show_one(sched_boost_on_input);
store_one(sched_boost_on_input);
cpu_boost_attr_rw(sched_boost_on_input);

static bool input_boost_active;
static int active_sched_boost;

static struct delayed_work input_boost_rem;
static u64 last_input_time;
#define MIN_INPUT_INTERVAL (150 * USEC_PER_MSEC)

static ssize_t store_input_boost_freq(struct kobject *kobj,
				      struct kobj_attribute *attr,
				      const char *buf, size_t count)
{
	int i, ntokens = 0;
	unsigned int val, cpu;
	const char *cp = buf;
	bool enabled = false;

	while ((cp = strpbrk(cp + 1, " :")))
		ntokens++;

	/* single number: apply to all CPUs */
	if (!ntokens) {
		if (sscanf(buf, "%u\n", &val) != 1)
			return -EINVAL;
		for_each_possible_cpu(i)
			WRITE_ONCE(per_cpu(sync_info, i).input_boost_freq, val);
		goto check_enable;
	}

	/* CPU:value pair */
	if (!(ntokens % 2))
		return -EINVAL;

	cp = buf;
	for (i = 0; i < ntokens; i += 2) {
		if (sscanf(cp, "%u:%u", &cpu, &val) != 2)
			return -EINVAL;
		if (cpu >= num_possible_cpus())
			return -EINVAL;

		WRITE_ONCE(per_cpu(sync_info, cpu).input_boost_freq, val);
		cp = strnchr(cp, PAGE_SIZE - (cp - buf), ' ');
		cp++;
	}

check_enable:
	for_each_possible_cpu(i) {
		if (per_cpu(sync_info, i).input_boost_freq) {
			enabled = true;
			break;
		}
	}
	input_boost_enabled = enabled;

	return count;
}

static ssize_t show_input_boost_freq(struct kobject *kobj,
				     struct kobj_attribute *attr, char *buf)
{
	int cnt = 0, cpu;
	struct cpu_sync *s;

	for_each_possible_cpu(cpu) {
		s = &per_cpu(sync_info, cpu);
		cnt += snprintf(buf + cnt, PAGE_SIZE - cnt,
				"%d:%u ", cpu, s->input_boost_freq);
	}
	cnt += snprintf(buf + cnt, PAGE_SIZE - cnt, "\n");
	return cnt;
}

cpu_boost_attr_rw(input_boost_freq);

/*
 * The CPUFREQ_ADJUST notifier is used to override the current policy min to
 * make sure policy min >= boost_min. The cpufreq framework then does the job
 * of enforcing the new policy.
 */
static int boost_adjust_notify(struct notifier_block *nb, unsigned long val,
				void *data)
{
	struct cpufreq_policy *policy = data;
	unsigned int cpu = policy->cpu;
	struct cpu_sync *s = &per_cpu(sync_info, cpu);
	unsigned int ib_min = READ_ONCE(s->input_boost_min);

	switch (val) {
	case CPUFREQ_ADJUST:
		if (!ib_min)
			break;

		pr_debug("CPU%u policy min before boost: %u kHz\n",
			 cpu, policy->min);
		pr_debug("CPU%u boost min: %u kHz\n", cpu, ib_min);

		cpufreq_verify_within_limits(policy, ib_min, UINT_MAX);

		pr_debug("CPU%u policy min after boost: %u kHz\n",
			 cpu, policy->min);
		break;
	}

	return NOTIFY_OK;
}

static struct notifier_block boost_adjust_nb = {
	.notifier_call = boost_adjust_notify,
};

static void update_policy_online(void)
{
	unsigned int i;
	struct cpufreq_policy *policy;
	struct cpumask updated;

	cpumask_clear(&updated);

	/* Re-evaluate policy once per active cluster */
	get_online_cpus();
	for_each_online_cpu(i) {
		if (cpumask_test_cpu(i, &updated))
			continue;

		policy = cpufreq_cpu_get(i);
		if (!policy)
			continue;

		cpumask_or(&updated, &updated, policy->related_cpus);
		cpufreq_cpu_put(policy);

		pr_debug("Updating policy for CPU%u\n", i);
		cpufreq_update_policy(i);
	}
	put_online_cpus();
}

static void do_input_boost_rem(struct work_struct *work)
{
	unsigned int i;
	int ret;
	struct cpu_sync *i_sync_info;

	/* Reset the input_boost_min for all CPUs in the system */
	pr_debug("Resetting input boost min for all CPUs\n");
	for_each_possible_cpu(i) {
		i_sync_info = &per_cpu(sync_info, i);
		WRITE_ONCE(i_sync_info->input_boost_min, 0);
	}

	/* Update policies for all active clusters */
	update_policy_online();
	input_boost_active = false;

	if (active_sched_boost > 0) {
		ret = sched_set_boost(-active_sched_boost);
		if (ret)
			pr_err("cpu-boost: sched boost (%d) disable failed (%d)\n",
			       active_sched_boost, ret);
		active_sched_boost = 0;
	}
}

/* Screen blank time includes suspend. Reuse configured input floors, never
 * force a frequency or change a thermal limit. No work while blanked. */
static atomic64_t tb_blank_ms = ATOMIC64_INIT(0);
static atomic64_t tb_draw_until = ATOMIC64_INIT(0);

void tb371fc_blank_boost(bool blank);
void tb371fc_blank_boost(bool blank)
{
	s64 now = ktime_to_ms(ktime_get_boottime());
	s64 since;

	if (blank) {
		atomic64_cmpxchg(&tb_blank_ms, 0, now);
		if (atomic64_xchg(&tb_draw_until, 0) > now && cpu_boost_wq &&
		    delayed_work_pending(&input_boost_rem))
			mod_delayed_work(cpu_boost_wq, &input_boost_rem, 0);
		return;
	}
	since = atomic64_xchg(&tb_blank_ms, 0);
	if (!since || now - since < 60000 || !READ_ONCE(input_boost_enabled) ||
	    !cpu_boost_wq || !READ_ONCE(input_boost_ms))
		return;
	atomic64_set(&tb_draw_until, now + 1450);
	queue_work(cpu_boost_wq, &input_boost_work);
	pr_info("TB371FC V10 cold wake blank_ms=%lld window_ms=1450\n",
		(long long)(now - since));
}

static unsigned int tb_input_window(void)
{
	s64 left = atomic64_read(&tb_draw_until) - ktime_to_ms(ktime_get_boottime());

	return max_t(unsigned int, READ_ONCE(input_boost_ms),
		     clamp_t(s64, left, 0, 1450));
}

static void do_input_boost(struct work_struct *work)
{
	unsigned int i, raw_sched_boost;
	int ret, target_sched_boost;
	bool freq_changed = false;
	struct cpu_sync *i_sync_info;

	cancel_delayed_work_sync(&input_boost_rem);

	raw_sched_boost = READ_ONCE(sched_boost_on_input);
	target_sched_boost = (raw_sched_boost <= INT_MAX) ?
			     (int)raw_sched_boost : 0;

	/* Set the input_boost_min for all CPUs in the system */
	for_each_possible_cpu(i) {
		unsigned int target_freq;

		i_sync_info = &per_cpu(sync_info, i);
		target_freq = READ_ONCE(i_sync_info->input_boost_freq);
		if (!input_boost_active ||
		    READ_ONCE(i_sync_info->input_boost_min) != target_freq) {
			WRITE_ONCE(i_sync_info->input_boost_min, target_freq);
			freq_changed = true;
		}
	}

	if (input_boost_active && !freq_changed &&
	    active_sched_boost == target_sched_boost)
		goto reschedule;

	if (freq_changed) {
		pr_debug("Setting input boost min for all CPUs\n");
		/* Update policies for all active clusters */
		update_policy_online();
		input_boost_active = true;
	}

	if (active_sched_boost != target_sched_boost) {
		if (active_sched_boost > 0) {
			ret = sched_set_boost(-active_sched_boost);
			if (ret)
				pr_err("cpu-boost: sched boost (%d) disable failed (%d)\n",
				       active_sched_boost, ret);
			active_sched_boost = 0;
		}

		/* Enable scheduler boost to migrate tasks to big cluster */
		if (target_sched_boost > 0) {
			ret = sched_set_boost(target_sched_boost);
			if (ret)
				pr_err("cpu-boost: sched boost enable failed (%d)\n",
				       ret);
			else
				active_sched_boost = target_sched_boost;
		}
	}

reschedule:
	queue_delayed_work(cpu_boost_wq, &input_boost_rem,
					msecs_to_jiffies(tb_input_window()));
}

static void cpuboost_input_event(struct input_handle *handle,
		unsigned int type, unsigned int code, int value)
{
	u64 now;

	if (!input_boost_enabled)
		return;

	now = ktime_to_us(ktime_get_boottime());
	if (now - last_input_time < MIN_INPUT_INTERVAL)
		return;

	if (work_pending(&input_boost_work))
		return;

	queue_work(cpu_boost_wq, &input_boost_work);
	last_input_time = ktime_to_us(ktime_get_boottime());
}

static int cpuboost_input_connect(struct input_handler *handler,
		struct input_dev *dev, const struct input_device_id *id)
{
	struct input_handle *handle;
	int error;

	handle = kzalloc(sizeof(struct input_handle), GFP_KERNEL);
	if (!handle)
		return -ENOMEM;

	handle->dev = dev;
	handle->handler = handler;
	handle->name = "cpufreq";

	error = input_register_handle(handle);
	if (error)
		goto err2;

	error = input_open_device(handle);
	if (error)
		goto err1;

	return 0;
err1:
	input_unregister_handle(handle);
err2:
	kfree(handle);
	return error;
}

static void cpuboost_input_disconnect(struct input_handle *handle)
{
	input_close_device(handle);
	input_unregister_handle(handle);
	kfree(handle);
}

static const struct input_device_id cpuboost_ids[] = {
	/* multi-touch touchscreen */
	{
		.flags = INPUT_DEVICE_ID_MATCH_EVBIT |
			INPUT_DEVICE_ID_MATCH_ABSBIT,
		.evbit = { BIT_MASK(EV_ABS) },
		.absbit = { [BIT_WORD(ABS_MT_POSITION_X)] =
			BIT_MASK(ABS_MT_POSITION_X) |
			BIT_MASK(ABS_MT_POSITION_Y) },
	},
	/* touchpad */
	{
		.flags = INPUT_DEVICE_ID_MATCH_KEYBIT |
			INPUT_DEVICE_ID_MATCH_ABSBIT,
		.keybit = { [BIT_WORD(BTN_TOUCH)] = BIT_MASK(BTN_TOUCH) },
		.absbit = { [BIT_WORD(ABS_X)] =
			BIT_MASK(ABS_X) | BIT_MASK(ABS_Y) },
	},
	/* Keypad */
	{
		.flags = INPUT_DEVICE_ID_MATCH_EVBIT,
		.evbit = { BIT_MASK(EV_KEY) },
	},
	{ },
};

static struct input_handler cpuboost_input_handler = {
	.event          = cpuboost_input_event,
	.connect        = cpuboost_input_connect,
	.disconnect     = cpuboost_input_disconnect,
	.name           = "cpu-boost",
	.id_table       = cpuboost_ids,
};

struct kobject *cpu_boost_kobj;
static int cpu_boost_init(void)
{
	int cpu, ret;
	struct cpu_sync *s;

	cpu_boost_wq = alloc_ordered_workqueue("cpuboost_wq", WQ_HIGHPRI);
	if (!cpu_boost_wq)
		return -EFAULT;

	INIT_WORK(&input_boost_work, do_input_boost);
	INIT_DELAYED_WORK(&input_boost_rem, do_input_boost_rem);

	for_each_possible_cpu(cpu) {
		s = &per_cpu(sync_info, cpu);
		s->cpu = cpu;
	}
	cpufreq_register_notifier(&boost_adjust_nb, CPUFREQ_POLICY_NOTIFIER);

	cpu_boost_kobj = kobject_create_and_add("cpu_boost",
						&cpu_subsys.dev_root->kobj);
	if (!cpu_boost_kobj)
		pr_err("Failed to initialize sysfs node for cpu_boost.\n");

	ret = sysfs_create_file(cpu_boost_kobj, &input_boost_ms_attr.attr);
	if (ret)
		pr_err("Failed to create input_boost_ms node: %d\n", ret);

	ret = sysfs_create_file(cpu_boost_kobj, &input_boost_freq_attr.attr);
	if (ret)
		pr_err("Failed to create input_boost_freq node: %d\n", ret);

	ret = sysfs_create_file(cpu_boost_kobj,
				&sched_boost_on_input_attr.attr);
	if (ret)
		pr_err("Failed to create sched_boost_on_input node: %d\n", ret);

	ret = input_register_handler(&cpuboost_input_handler);
	return 0;
}
late_initcall(cpu_boost_init);
