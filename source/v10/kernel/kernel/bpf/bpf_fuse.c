// SPDX-License-Identifier: GPL-2.0
// Android media FUSE filter. Based on kernel/common android13-5.10 kernel/bpf/bpf_fuse.c.
// Only expose scratch copies for MediaProvider's LOOKUP context, never the request pointers.
#include <linux/filter.h>
#include <linux/fuse.h>
#include <linux/bpf.h>
#include <linux/ratelimit.h>

/* The Android prefilter asks for a debug trace containing the filename.
 * Retain the lookup diagnostic without putting paths into the trace buffer.
 * No untrusted string or format argument is dereferenced. */
BPF_CALL_4(tb_fuse_lookup_trace, const char *, fmt, u32, len, u64, node, const char *, name)
{
	if (len != sizeof("LOOKUP_PREFILTER: %lx %s"))
		return -EINVAL;
	pr_debug_ratelimited("FUSE media prefilter lookup on node %llu (name redacted)\n", node);
	return 0;
}
static const struct bpf_func_proto tb_fuse_trace_proto = {
	.func = tb_fuse_lookup_trace,
	.gpl_only = true,
	.ret_type = RET_INTEGER,
	.arg1_type = ARG_PTR_TO_MEM,
	.arg2_type = ARG_CONST_SIZE,
	.arg3_type = ARG_ANYTHING,
	.arg4_type = ARG_ANYTHING,
};
static const struct bpf_func_proto *
fuse_prog_func_proto(enum bpf_func_id id, const struct bpf_prog *prog)
{
	switch (id) {
	case BPF_FUNC_trace_printk:
		return &tb_fuse_trace_proto;
	case BPF_FUNC_get_current_uid_gid:
		return &bpf_get_current_uid_gid_proto;
	default:
		return NULL;
	}
}
static bool fuse_prog_is_valid_access(int off, int size, enum bpf_access_type type,
		const struct bpf_prog *prog, struct bpf_insn_access_aux *info)
{
	if (type != BPF_READ)
		return false;
	switch (off) {
	case offsetof(struct fuse_bpf_args, nodeid):
		return size == sizeof(u64);
	case offsetof(struct fuse_bpf_args, opcode):
	case offsetof(struct fuse_bpf_args, error_in):
		return size == sizeof(u32);
	case offsetof(struct fuse_bpf_args, in_args[0].value):
	case offsetof(struct fuse_bpf_args, out_args[0].value):
		info->reg_type = PTR_TO_RDONLY_BUF;
		return size == sizeof(u64);
	case offsetof(struct fuse_bpf_args, out_args[1].value):
		info->reg_type = PTR_TO_RDWR_BUF;
		return size == sizeof(u64);
	default:
		return false;
	}
}
const struct bpf_verifier_ops fuse_verifier_ops = {
	.get_func_proto = fuse_prog_func_proto,
	.is_valid_access = fuse_prog_is_valid_access,
};
const struct bpf_prog_ops fuse_prog_ops = { };

int tb_fuse_run_media(struct bpf_prog *prog, struct fuse_bpf_args *args);
int tb_fuse_run_media(struct bpf_prog *prog, struct fuse_bpf_args *args)
{
	struct fuse_bpf_args shadow = { .nodeid = args->nodeid,
		.opcode = args->opcode, .error_in = args->error_in };
	struct fuse_entry_out entry = {};
	struct fuse_entry_bpf_out output = {};
	struct fuse_entry_bpf_out *real = NULL;
	char name[256] = {};
	int ret;

	BUILD_BUG_ON(sizeof(entry) < 128);
	BUILD_BUG_ON(sizeof(output) != 32);
	BUILD_BUG_ON(offsetof(struct fuse_entry_bpf_out, bpf_action) != 16);
	BUILD_BUG_ON(offsetof(struct fuse_bpf_args, out_args[0].value) != 160);
	if (!prog || prog->type != BPF_PROG_TYPE_FUSE)
		return -EINVAL;
	if (args->opcode == (FUSE_LOOKUP | FUSE_PREFILTER)) {
		if (!args->in_numargs || !args->in_args[0].value ||
		    !args->in_args[0].size || args->in_args[0].size > sizeof(name))
			return -EINVAL;
		memcpy(name, args->in_args[0].value, args->in_args[0].size);
	} else if (args->opcode == (FUSE_LOOKUP | FUSE_POSTFILTER)) {
		if (args->out_numargs < 2 || !args->out_args[0].value ||
		    !args->out_args[1].value || args->out_args[0].size != sizeof(entry) ||
		    args->out_args[1].size != sizeof(output))
			return -EINVAL;
		real = args->out_args[1].value;
		memcpy(&entry, args->out_args[0].value, sizeof(entry));
		output.bpf_action = real->bpf_action;
	}
	shadow.in_args[0].value = name;
	shadow.out_args[0].value = &entry;
	shadow.out_args[1].value = &output;
	preempt_disable();
	ret = BPF_PROG_RUN(prog, &shadow);
	preempt_enable();
	if (ret < 0)
		return ret;
	if (ret & ~(FUSE_BPF_POST_FILTER | FUSE_BPF_BACKING | FUSE_BPF_USER_FILTER))
		return -EINVAL;
	if (real) {
		if (output.bpf_action != FUSE_ACTION_KEEP &&
		    output.bpf_action != FUSE_ACTION_REMOVE)
			return -EINVAL;
		real->bpf_action = output.bpf_action;
	}
	return ret;
}
