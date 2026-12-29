/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * A single, read-only BPF iterator for Android's DMA buffer accounting.
 * The verifier checks the target against this Image's generated BTF ID.
 * No independent list of DMA buffers and no mutable exported structures.
 */
#include <linux/dma-buf.h>
#include <uapi/linux/dma-buf.h>
#include <linux/fs.h>
#include <linux/seq_file.h>
#include <linux/bpf.h>
#include <linux/filter.h>
#include <linux/file.h>
#include <linux/uaccess.h>

struct bpf_iter__dmabuf {
	__bpf_md_ptr(struct bpf_iter_meta *, meta);
	__bpf_md_ptr(struct dma_buf *, dmabuf);
};
DEFINE_BPF_ITER_FUNC(dmabuf, struct bpf_iter_meta *meta, struct dma_buf *dmabuf)

struct tb_dma_cursor {
	struct dma_buf *buf;
	bool started;
};

/* A single live file reference persists across short reads and retries.
 * dma_buf_file_release removes the node under db_list.lock. Never drop a
 * reference with this lock held and never resurrect a dying file.
 */
struct dma_buf *tb_dma_follow(struct dma_buf *prev);
static void *tb_dma_begin(struct seq_file *s, loff_t *pos)
{
	struct tb_dma_cursor *c = s->private;

	if (!c->started) {
		c->buf = tb_dma_follow(NULL);
		c->started = true;
	}
	return c->buf;
}
static void *tb_dma_next(struct seq_file *s, void *v, loff_t *pos)
{
	struct tb_dma_cursor *c = s->private;
	struct dma_buf *old = c->buf;

	++*pos;
	c->buf = tb_dma_follow(old);
	fput(old->file);
	return c->buf;
}
static void tb_dma_fini(void *private)
{
	struct tb_dma_cursor *c = private;

	if (c->buf)
		fput(c->buf->file);
}

struct tb_dma_run {
	struct seq_file *seq;
	struct dma_buf *buf;
	char name[DMA_BUF_NAME_LEN];
};
static DEFINE_PER_CPU(struct tb_dma_run *, tb_dma_active);

/* Only the fields used by the DMA-BUF CO-RE reader can be read. The
 * file and its inode stay alive under the cursor's file reference.
 */
BPF_CALL_3(tb_dm_read, void *, dst, u32, size, const void *, src)
{
	struct tb_dma_run *r = this_cpu_read(tb_dma_active);
	struct dma_buf *b = r ? r->buf : NULL;
	const char *name;

	if (!b || size != 8)
		goto bad;
	if (src == &b->name) {
		name = r->name[0] ? r->name : NULL;
		memcpy(dst, &name, 8);
		return 0;
	}
	if (src == &b->file || src == &b->size || src == &b->exp_name ||
	    src == &b->file->f_inode || src == &b->file->f_inode->i_ino) {
		memcpy(dst, src, 8);
		return 0;
	}
bad:
	memset(dst, 0, size);
	return -EFAULT;
}

BPF_CALL_3(tb_dm_str, void *, dst, u32, size, const void *, src)
{
	struct tb_dma_run *r = this_cpu_read(tb_dma_active);
	size_t n;

	memset(dst, 0, size);
	if (!r || !r->buf || src != r->name || !size)
		return -EFAULT;
	n = min_t(size_t, size - 1, strlen(r->name));
	memcpy(dst, r->name, n);
	return n + 1;
}

/* Accept Android's four-field ABI only. Never pass a caller controlled
 * format or arbitrary pointer to seq_printf(). Reject substitutions of
 * the active seq_file, exporter, inode, size or name. */
BPF_CALL_5(tb_dm_printf, struct seq_file *, seq, const char *, fmt, u32, len,
	   const void *, data, u32, size)
{
	static const char layout[] = "%lu\n%llu\n%s\n%s\n";
	struct tb_dma_run *r = this_cpu_read(tb_dma_active);
	struct dma_buf *b = r ? r->buf : NULL;
	u64 args[4];
	char name[32];
	unsigned int i;

	if (!b || seq != r->seq || len != sizeof(layout) ||
	    size != sizeof(args) || memcmp(fmt, layout, sizeof(layout)))
		return -EINVAL;
	memcpy(args, data, sizeof(args));
	if (args[0] != file_inode(b->file)->i_ino || args[1] != b->size ||
	    args[3] != (unsigned long)b->exp_name)
		return -EINVAL;
	strlcpy(name, r->name, sizeof(name));
	for (i = 0; name[i]; i++)
		if (name[i] == '\n')
			name[i] = ' ';
	/* The name in args[2] is a BPF stack pointer. Do not dereference it. */
	seq_printf(seq, "%lu\n%llu\n%s\n%s\n", (unsigned long)args[0], args[1],
		   name, b->exp_name ?: "");
	return seq_has_overflowed(seq) ? -EOVERFLOW : 0;
}

#define TB_DMA_READER(fn) { .func = fn, .gpl_only = true, \
	.ret_type = RET_INTEGER, .arg1_type = ARG_PTR_TO_UNINIT_MEM, \
	.arg2_type = ARG_CONST_SIZE, .arg3_type = ARG_ANYTHING }
static const struct bpf_func_proto tb_dm_read_proto = TB_DMA_READER(tb_dm_read);
static const struct bpf_func_proto tb_dm_str_proto = TB_DMA_READER(tb_dm_str);
static const struct bpf_func_proto tb_dm_printf_proto = {
	.func = tb_dm_printf, .gpl_only = true, .ret_type = RET_INTEGER,
	.arg1_type = ARG_ANYTHING, .arg2_type = ARG_PTR_TO_MEM,
	.arg3_type = ARG_CONST_SIZE, .arg4_type = ARG_PTR_TO_MEM,
	.arg5_type = ARG_CONST_SIZE,
};

static const struct bpf_func_proto *
tb_dm_proto(enum bpf_func_id id, const struct bpf_prog *prog)
{
	switch (id) {
	case BPF_FUNC_probe_read_kernel: return &tb_dm_read_proto;
	case BPF_FUNC_probe_read_kernel_str: return &tb_dm_str_proto;
	case BPF_FUNC_seq_printf: return &tb_dm_printf_proto;
	default: return NULL;
	}
}

static bool tb_dm_access(int off, int size, enum bpf_access_type type,
			 const struct bpf_prog *prog, struct bpf_insn_access_aux *info)
{
	if (type != BPF_READ || size != 8)
		return false;
	if (off == offsetof(struct bpf_iter__dmabuf, meta))
		info->reg_type = PTR_TO_RDONLY_BUF;
	else if (off == offsetof(struct bpf_iter__dmabuf, dmabuf))
		info->reg_type = SCALAR_VALUE; /* no direct pointer walks */
	else
		return false;
	return true;
}

const struct bpf_verifier_ops tb_iter_verifier_ops = {
	.get_func_proto = tb_dm_proto,
	.is_valid_access = tb_dm_access,
};
const struct bpf_prog_ops tb_iter_prog_ops = {};

static int tb_dma_emit(struct seq_file *s, struct dma_buf *b, bool stop)
{
	struct bpf_iter_meta meta = { .seq = s };
	struct bpf_iter__dmabuf ctx = { .meta = &meta, .dmabuf = b };
	struct tb_dma_run run = { .seq = s, .buf = b };
	struct bpf_prog *prog = bpf_iter_get_info(&meta, stop);
	int ret;

	if (!prog)
		return 0;
	if (b) {
		spin_lock(&b->name_lock);
		if (b->name)
			strlcpy(run.name, b->name, sizeof(run.name));
		spin_unlock(&b->name_lock);
	}
	preempt_disable();
	if (unlikely(this_cpu_read(tb_dma_active))) {
		preempt_enable();
		return -EBUSY;
	}
	this_cpu_write(tb_dma_active, &run);
	ret = bpf_iter_run_prog(prog, &ctx);
	this_cpu_write(tb_dma_active, NULL);
	preempt_enable();
	return ret;
}
static int tb_dma_iter_show(struct seq_file *s, void *v)
{
	return tb_dma_emit(s, v, false);
}
static void tb_dma_stop(struct seq_file *s, void *v)
{
	if (!v)
		tb_dma_emit(s, NULL, true);
}
static const struct seq_operations tb_dma_seq_ops = {
	.start = tb_dma_begin, .next = tb_dma_next,
	.stop = tb_dma_stop, .show = tb_dma_iter_show,
};
static const struct bpf_iter_seq_info tb_dma_seq_info = {
	.seq_ops = &tb_dma_seq_ops, .seq_priv_size = sizeof(struct tb_dma_cursor),
	.fini_seq_private = tb_dma_fini,
};
static const struct bpf_iter_reg tb_dma_reg = {
	.target = "dmabuf", .seq_info = &tb_dma_seq_info,
};
static int __init tb_dma_iter_init(void)
{
	return bpf_iter_reg_target(&tb_dma_reg);
}
late_initcall(tb_dma_iter_init);
