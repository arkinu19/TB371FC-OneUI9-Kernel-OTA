// SPDX-License-Identifier: GPL-2.0
/*
 * Provide kernel BTF information for introspection and use by eBPF tools.
 */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/kobject.h>
#include <linux/init.h>
#include <linux/sysfs.h>

/* See scripts/link-vmlinux.sh, gen_btf() func for details */
extern char __weak __start_BTF[];
extern char __weak __stop_BTF[];

/* TB371FC: read the exact detached vmlinux BTF on demand without
 * retaining a second uncompressed image. 4.19 arm64 little endian.
 */
#include <linux/slab.h>
#include <linux/zlib.h>
#include <asm/unaligned.h>
#define BTF_BLOCK_SZ 16384U
static u32 btf_word(unsigned int n)
{
	return get_unaligned_le32(__start_BTF + n * sizeof(u32));
}

static ssize_t
btf_vmlinux_read(struct file *file, struct kobject *kobj,
		 struct bin_attribute *bin_attr,
		 char *buf, loff_t off, size_t len)
{
	size_t total = bin_attr->size, done = 0;
	u8 *tmp;

	if (off < 0)
		return -EINVAL;
	if (off >= total || !len)
		return 0;
	len = min_t(size_t, len, total - off);
	tmp = kmalloc(BTF_BLOCK_SZ, GFP_KERNEL);
	if (!tmp)
		return -ENOMEM;
	while (done < len) {
		unsigned int i = off / BTF_BLOCK_SZ;
		size_t start = i * BTF_BLOCK_SZ, within = off - start;
		size_t size = min_t(size_t, total - start, BTF_BLOCK_SZ);
		size_t n = min_t(size_t, size - within, len - done);
		u32 a = btf_word(1 + i), b = btf_word(2 + i);
		int r;

		if (a >= b || b > __stop_BTF - __start_BTF)
			goto invalid;
		r = zlib_inflate_blob(tmp, size, __start_BTF + a, b - a);
		if (r < 0 || (size_t)r != size)
			goto invalid;
		memcpy(buf + done, tmp + within, n);
		off += n;
		done += n;
	}
	kfree(tmp);
	return done;
invalid:
	kfree(tmp);
	return -EIO;
}

static struct bin_attribute bin_attr_btf_vmlinux __ro_after_init = {
	.attr = { .name = "vmlinux", .mode = 0444, },
	.read = btf_vmlinux_read,
};

static struct kobject *btf_kobj;

static int __init btf_vmlinux_init(void)
{
	u32 size, n;
	size_t packed;

	if (!__start_BTF || !__stop_BTF)
		return 0;
	packed = __stop_BTF - __start_BTF;
	if (packed < 12)
		return -EINVAL;
	size = btf_word(0);
	if (size < 24 || size >= (1U << 31))
		return -EINVAL;
	n = DIV_ROUND_UP(size, BTF_BLOCK_SZ);
	if (btf_word(1) != (n + 2) * 4 || btf_word(1) > packed ||
	    btf_word(n + 1) != packed)
		return -EINVAL;
	bin_attr_btf_vmlinux.size = size;

	btf_kobj = kobject_create_and_add("btf", kernel_kobj);
	if (!btf_kobj)
		return -ENOMEM;

	return sysfs_create_bin_file(btf_kobj, &bin_attr_btf_vmlinux);
}

subsys_initcall(btf_vmlinux_init);
