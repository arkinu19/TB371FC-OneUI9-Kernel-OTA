// SPDX-License-Identifier: GPL-2.0
/*
 * TB371FC V8 - optional first-stage, read-only R13 NTFS userspace.
 * The filesystem is compiled into the signed kernel. No user-supplied
 * path or module is involved. R25 may consume one fixed ABI request.
 */
#include <linux/blkdev.h>
#include <linux/bio.h>
#include <linux/fs.h>
#include <linux/highmem.h>
#include <linux/magic.h>
#include <linux/mount.h>
#include <linux/namei.h>
#include <linux/security.h>
#include <linux/slab.h>
#include <crypto/hash.h>
#include <crypto/sha.h>
#include "tbntfs.h"

#define SLOT "/dev/tb371fc_ntfs"
#define NODE "/dev/tb371fc_ntfs_ro"
#define SYSBIN "/system/system/bin"
#define DISK "tbntfs"
#define VOLUME_LEN (6U << 20)
extern const u8 tbntfs_volume[], tbntfs_volume_end[];

static blk_qc_t tbntfs_read(struct request_queue *q, struct bio *bio)
{
	struct bvec_iter it;
	struct bio_vec seg;
	sector_t start = bio->bi_iter.bi_sector;
	size_t offset;
	void *ptr;

	if (bio_op(bio) != REQ_OP_READ || start >= VOLUME_LEN / 512)
		goto reject;
	offset = (size_t)start << 9;
	if (bio->bi_iter.bi_size > VOLUME_LEN - offset)
		goto reject;
	bio_for_each_segment(seg, bio, it) {
		if (seg.bv_len > VOLUME_LEN - offset)
			goto reject;
		ptr = kmap_atomic(seg.bv_page);
		memcpy(ptr + seg.bv_offset, tbntfs_volume + offset, seg.bv_len);
		kunmap_atomic(ptr);
		flush_dcache_page(seg.bv_page);
		offset += seg.bv_len;
	}
	bio_endio(bio);
	return BLK_QC_T_NONE;
reject:
	bio_io_error(bio);
	return BLK_QC_T_NONE;
}

static const struct block_device_operations tbntfs_ops = {
	.owner = THIS_MODULE,
};

/* Node and mountpoint exist only in Android's first-stage tmpfs. */
static int tbntfs_create(const char *name, umode_t mode, dev_t dev)
{
	struct path parent;
	struct dentry *d;
	int err = -EXDEV;

	d = kern_path_create(AT_FDCWD, name, &parent,
			     S_ISDIR(mode) ? LOOKUP_DIRECTORY : 0);
	if (IS_ERR(d))
		return PTR_ERR(d);
	if (parent.mnt->mnt_sb->s_magic != TMPFS_MAGIC)
		goto out;
	if (S_ISDIR(mode)) {
		err = security_path_mkdir(&parent, d, mode & 0777);
		if (!err)
			err = vfs_mkdir(d_inode(parent.dentry), d, mode & 0777);
	} else {
		err = security_path_mknod(&parent, d, mode, new_encode_dev(dev));
		if (!err)
			err = vfs_mknod(d_inode(parent.dentry), d, mode, dev);
	}
out:
	done_path_create(&parent, d);
	return err;
}

static int tbntfs_disk(void)
{
	struct request_queue *q;
	struct gendisk *gd;
	int major, err = -ENOMEM;

	if (tbntfs_volume_end - tbntfs_volume != VOLUME_LEN)
		return -EINVAL;
	major = register_blkdev(0, DISK);
	if (major < 0)
		return major;
	q = blk_alloc_queue(GFP_KERNEL);
	if (!q)
		goto unreg;
	blk_queue_make_request(q, tbntfs_read);
	blk_queue_flag_set(QUEUE_FLAG_NONROT, q);
	blk_queue_flag_clear(QUEUE_FLAG_ADD_RANDOM, q);
	gd = alloc_disk(1);
	if (!gd)
		goto cleanup;
	gd->major = major;
	gd->fops = &tbntfs_ops;
	gd->queue = q;
	gd->flags |= GENHD_FL_NO_PART_SCAN;
	strscpy(gd->disk_name, DISK, DISK_NAME_LEN);
	set_capacity(gd, VOLUME_LEN / 512);
	set_disk_ro(gd, 1);
	err = tbntfs_create(NODE, S_IFBLK | 0400, MKDEV(major, 0));
	if (!err) {
		add_disk(gd);
		return 0;
	}
	put_disk(gd);
cleanup:
	blk_cleanup_queue(q);
unreg:
	unregister_blkdev(major, DISK);
	return err;
}

static bool tbntfs_pin(const char *name, struct vfsmount *mnt, const char *hex)
{
	struct file *file;
	u8 digest[SHA256_DIGEST_SIZE], expected[SHA256_DIGEST_SIZE];
	struct crypto_shash *tfm;
	struct shash_desc *desc;
	loff_t pos = 0;
	ssize_t n;
	bool ok = false;
	void *buf;

	if (hex2bin(expected, hex, sizeof(expected)))
		return false;
	file = filp_open(name, O_RDONLY | O_NOFOLLOW, 0);
	if (IS_ERR(file))
		return false;
	if (file->f_path.mnt != mnt || !S_ISREG(file_inode(file)->i_mode) ||
	    i_size_read(file_inode(file)) > (4U << 20))
		goto close;
	tfm = crypto_alloc_shash("sha256", 0, 0);
	if (IS_ERR(tfm))
		goto close;
	desc = kzalloc(sizeof(*desc) + crypto_shash_descsize(tfm), GFP_KERNEL);
	buf = kmalloc(PAGE_SIZE, GFP_KERNEL);
	if (!desc || !buf)
		goto free;
	desc->tfm = tfm;
	if (crypto_shash_init(desc))
		goto free;
	while ((n = kernel_read(file, buf, PAGE_SIZE, &pos)) > 0)
		if (crypto_shash_update(desc, buf, n))
			goto free;
	ok = !n && pos == i_size_read(file_inode(file)) &&
	     !crypto_shash_final(desc, digest) &&
	     !memcmp(digest, expected, sizeof(digest));
free:
	kfree(buf);
	kfree(desc);
	crypto_free_shash(tfm);
close:
	filp_close(file, NULL);
	return ok;
}

static bool tbntfs_absent(const char *path)
{
	struct path p;
	int ret = kern_path(path, 0, &p);

	if (!ret)
		path_put(&p);
	return ret == -ENOENT;
}

/* SPDX-License-Identifier: GPL-2.0 */
/* Included in R22 tbntfs.c. PID 1, before switch_root and property import.
 * No path or mount source is supplied by the marker. Consume before mounting:
 * a power loss or failed boot defaults to stock ARM64 on the next attempt.
 * Also aligns ro.product.*_for_attestation and vendor security_patch via
 * pinned read-only single-file bind mounts independent of NTFS overlay status. */
#include "tb141_pins.h"
#define TB141_ARM "/metadata/ota/tb371fc-abi1.arm"
#define SROOT "/system/system"
#define TB141_OTA SROOT "/etc/init/xgsi-ota.rc"
#define VROOT "/vendor"

static int tbntfs_ensure_slot(void)
{
	static int slot_state; /* 0=not tried, 1=mounted, <0=failed */
	int ret;

	if (slot_state > 0)
		return 0;
	if (slot_state < 0)
		return slot_state;
	ret = tbntfs_create(SLOT, S_IFDIR | 0700, 0);
	if (!ret)
		ret = tbntfs_disk();
	if (!ret)
		ret = tbntfs_mount_ro(NODE, SLOT, "ext4", "noload");
	slot_state = ret ? ret : 1;
	return ret;
}

static bool tb141_consume(void)
{
	struct file *f;
	struct inode *ino;
	struct path meta;
	char buf[sizeof(TB141_TOKEN)];
	loff_t pos = 0;
	bool ok = false;

	if (kern_path("/metadata", LOOKUP_DIRECTORY, &meta))
		return false;
	if (meta.dentry != meta.mnt->mnt_root ||
	    meta.mnt->mnt_sb->s_magic != EXT4_SUPER_MAGIC ||
	    !meta.mnt->mnt_sb->s_bdev || (meta.mnt->mnt_flags & MNT_READONLY))
		goto out;
	f = filp_open(TB141_ARM, O_RDWR | O_NOFOLLOW | O_NONBLOCK, 0);
	if (IS_ERR(f))
		goto out;
	ino = file_inode(f);
	if (f->f_path.mnt != meta.mnt || ino->i_mode != (S_IFREG | 0600) ||
	    !uid_eq(ino->i_uid, GLOBAL_ROOT_UID) || !gid_eq(ino->i_gid, GLOBAL_ROOT_GID) ||
	    ino->i_nlink != 1 || i_size_read(ino) != sizeof(buf) - 1 ||
	    kernel_read(f, buf, sizeof(buf), &pos) != sizeof(buf) - 1 ||
	    memcmp(buf, TB141_TOKEN, sizeof(buf) - 1))
		goto close;
	pos = 0;
	if (kernel_write(f, "-", 1, &pos) != 1 || vfs_fsync(f, 0))
		goto close;
	pos = 0;
	ok = kernel_read(f, buf, 1, &pos) == 1 && buf[0] == '-';
close:
	filp_close(f, NULL);
out:
	path_put(&meta);
	return ok;
}

static void tb141_first_stage(struct vfsmount *mnt)
{
	int ret;

	if (!tbntfs_pin(SROOT "/build.prop", mnt, TB141_PROP)) {
		pr_info("TB371FC V11: system build.prop differs, keeping original\n");
		return;
	}
	/* Both native Zygote files on this port define the same 64-bit primary.
	 * The early xgsi-ota.rc supplies the secondary and a synchronous guard. */
	if (tbntfs_pin(TB141_OTA, mnt, TB141_RC) &&
	    tbntfs_pin(SROOT "/etc/init/hw/init.rc", mnt, TB141_INIT) &&
	    tbntfs_pin(SROOT "/etc/init/hw/init.zygote64.rc", mnt, TB141_PRIMARY) &&
	    tbntfs_pin(SROOT "/etc/init/hw/init.zygote64_32.rc", mnt, TB141_PRIMARY) &&
	    tb141_consume()) {
		ret = tbntfs_ensure_slot();
		/* The property file is the commit point. No change to the native system
		 * partition, its AVB chain, or any existing vendor mount. */
		if (!ret)
			ret = tb141_bind_ro(SLOT "/ota.rc", TB141_OTA);
		/* Only the exact pinned main init supports the synchronous
		 * mount and proof before derive_classpath. The OTA service
		 * always checks again before Zygote, also on a partial bind.
		 * The ABI request is already consumed on every failure. */
		if (!ret)
			ret = tb141_bind_ro(SLOT "/init.rc",
					     SROOT "/etc/init/hw/init.rc");
		if (!ret)
			ret = tb141_bind_ro(SLOT "/build.prop", SROOT "/build.prop");
		if (ret)
			pr_warn("TB371FC V11: ABI configuration unavailable (%d)\n", ret);
		else
			pr_info("TB371FC V11: mixed ABI requested, awaiting OTA verification\n");
		return;
	}
	pr_info("TB371FC V11: no matching one-boot request, retaining ARM64\n");
	ret = tbntfs_ensure_slot();
	if (!ret)
		ret = tb141_bind_ro(SLOT "/build-arm64.prop", SROOT "/build.prop");
	if (ret)
		pr_warn("TB371FC V11: attestation property bind failed (%d)\n", ret);
	else
		pr_info("TB371FC V11: ARM64 attestation properties aligned\n");
}

static bool tb141_vendor_first_stage(void)
{
	struct path vnd;
	int ret;

	if (kern_path(VROOT, LOOKUP_DIRECTORY, &vnd))
		return false;
	if (vnd.dentry != vnd.mnt->mnt_root || !vnd.mnt->mnt_sb->s_bdev ||
	    vnd.mnt->mnt_sb->s_magic != EXT4_SUPER_MAGIC ||
	    !(vnd.mnt->mnt_flags & MNT_READONLY) ||
	    !sb_rdonly(vnd.mnt->mnt_sb)) {
		path_put(&vnd);
		return false;
	}
	if (!tbntfs_pin(VROOT "/build.prop", vnd.mnt, TB141_VENDOR_PROP)) {
		pr_info("TB371FC V11: vendor build.prop differs, keeping original\n");
		goto out;
	}
	ret = tbntfs_ensure_slot();
	if (!ret)
		ret = tb141_bind_ro(SLOT "/vendor.prop", VROOT "/build.prop");
	if (ret)
		pr_warn("TB371FC V11: vendor security_patch bind failed (%d)\n", ret);
	else
		pr_info("TB371FC V11: vendor security_patch aligned to 2026-11-05\n");
out:
	path_put(&vnd);
	return true;
}

/* Only global PID 1 can enter, on the original, successful /system mount.
 * Keep the underlying Android fs_mgr mount and AVB checks untouched.
 * Only the last mount publishes the three overlaid files together. */
void tbntfs_first_stage(const struct path *target)
{
	static bool sys_done, vendor_done;
	const char *name;
	struct path sys;
	int ret;

	if (!is_global_init(current) || !current->mm ||
	    target->dentry->d_parent != target->mnt->mnt_root)
		return;
	name = target->dentry->d_name.name;
	if (!vendor_done && !strcmp(name, "vendor")) {
		vendor_done = tb141_vendor_first_stage();
		return;
	}
	if (sys_done || strcmp(name, "system"))
		return;
	if (kern_path("/system", LOOKUP_DIRECTORY, &sys))
		return;
	if (sys.dentry != sys.mnt->mnt_root || !sys.mnt->mnt_sb->s_bdev ||
	    sys.mnt->mnt_sb->s_magic != EXT4_SUPER_MAGIC ||
	    !(sys.mnt->mnt_flags & MNT_READONLY) ||
	    (sys.mnt->mnt_flags & (MNT_NOSUID | MNT_NOEXEC)) ||
	    !sb_rdonly(sys.mnt->mnt_sb))
		goto out;
	sys_done = true;
	if (!tbntfs_pin("/system/system/etc/xgsi/base_version.json", sys.mnt,
			"c568fde4079b6080d28bc607ed7b81cd670bf641815ca22f38e31bcd0c6ae7a3") ||
	    !tbntfs_pin("/system/system/etc/init/vold.rc", sys.mnt,
			"6cad6ced7bb5357b5eaab320206f186f7b54c3471ae7fc18ac77b0c2dfbb34e4") ||
	    !tbntfs_pin(SYSBIN "/vold", sys.mnt,
			"e3717682874fbf196c62ff063f91f312312c42b2c0d3ab6fbccd85a73dde2743") ||
	    !tbntfs_absent(SYSBIN "/ntfs-3g") ||
	    !tbntfs_absent(SYSBIN "/ntfs-3g-compart")) {
		pr_info("TB371FC NTFS: source differs, using original system\n");
	} else {
		ret = tbntfs_ensure_slot();
		if (!ret)
			ret = tbntfs_mount_ro("overlay", SYSBIN, "overlay",
				"lowerdir=" SLOT "/bin:" SYSBIN ",override_creds=off");
		if (ret)
			pr_warn("TB371FC NTFS: mount failed %d, using original system\n", ret);
		else
			pr_info("TB371FC NTFS: R13 v3 read-only layer mounted\n");
	}
	tb141_first_stage(sys.mnt);
out:
	path_put(&sys);
}
