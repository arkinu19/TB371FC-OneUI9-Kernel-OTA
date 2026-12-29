/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _FUSE_TB_IO_H
#define _FUSE_TB_IO_H

#include <linux/fs.h>
#include <linux/fsnotify.h>
#include <linux/security.h>
#include <linux/uio.h>

static inline rwf_t iocb_to_rw_flags(int iflags, int iocb_mask)
{
	rwf_t rw_flags = 0;

	iflags &= iocb_mask;
	if (iflags & IOCB_APPEND)
		rw_flags |= RWF_APPEND;
	if (iflags & IOCB_DSYNC)
		rw_flags |= RWF_DSYNC;
	if (iflags & IOCB_HIPRI)
		rw_flags |= RWF_HIPRI;
	if (iflags & IOCB_NOWAIT)
		rw_flags |= RWF_NOWAIT;
	if (iflags & IOCB_SYNC)
		rw_flags |= RWF_SYNC;

	return rw_flags;
}

static inline void kiocb_clone(struct kiocb *kiocb, struct kiocb *kiocb_src,
			       struct file *filp)
{
	*kiocb = (struct kiocb) {
		.ki_filp = filp,
		.ki_flags = kiocb_src->ki_flags,
		.ki_hint = kiocb_src->ki_hint,
		.ki_ioprio = kiocb_src->ki_ioprio,
		.ki_pos = kiocb_src->ki_pos,
	};
}

static inline int fuse_rw_verify_area(int read_write, struct file *file,
				      const loff_t *ppos, size_t count)
{
	struct inode *inode;
	loff_t pos;
	int retval = -EINVAL;

	inode = file_inode(file);
	if (unlikely((ssize_t)count < 0))
		return retval;
	pos = *ppos;
	if (unlikely(pos < 0)) {
		if (!(file->f_mode & FMODE_UNSIGNED_OFFSET))
			return retval;
		if (count >= -pos) /* both values are in 0..LLONG_MAX */
			return -EOVERFLOW;
	} else if (unlikely((loff_t)(pos + count) < 0)) {
		if (!(file->f_mode & FMODE_UNSIGNED_OFFSET))
			return retval;
	}

	if (unlikely(inode->i_flctx && mandatory_lock(inode))) {
		retval = locks_mandatory_area(inode, file, pos, pos + count - 1,
					      read_write == READ ? F_RDLCK : F_WRLCK);
		if (retval < 0)
			return retval;
	}
	return security_file_permission(file,
					read_write == READ ? MAY_READ : MAY_WRITE);
}

static inline ssize_t vfs_iocb_iter_read(struct file *file, struct kiocb *iocb,
					 struct iov_iter *iter)
{
	size_t tot_len;
	ssize_t ret = 0;

	if (!file->f_op->read_iter)
		return -EINVAL;
	if (!(file->f_mode & FMODE_READ))
		return -EBADF;
	if (!(file->f_mode & FMODE_CAN_READ))
		return -EINVAL;

	tot_len = iov_iter_count(iter);
	if (!tot_len)
		goto out;
	ret = fuse_rw_verify_area(READ, file, &iocb->ki_pos, tot_len);
	if (ret < 0)
		return ret;

	ret = call_read_iter(file, iocb, iter);
out:
	if (ret >= 0)
		fsnotify_access(file);
	return ret;
}

static inline ssize_t vfs_iocb_iter_write(struct file *file, struct kiocb *iocb,
					  struct iov_iter *iter)
{
	size_t tot_len;
	ssize_t ret = 0;

	if (!file->f_op->write_iter)
		return -EINVAL;
	if (!(file->f_mode & FMODE_WRITE))
		return -EBADF;
	if (!(file->f_mode & FMODE_CAN_WRITE))
		return -EINVAL;

	tot_len = iov_iter_count(iter);
	if (!tot_len)
		return 0;
	ret = fuse_rw_verify_area(WRITE, file, &iocb->ki_pos, tot_len);
	if (ret < 0)
		return ret;

	ret = call_write_iter(file, iocb, iter);
	if (ret > 0)
		fsnotify_modify(file);
	return ret;
}

static inline ssize_t generic_copy_file_range(struct file *file_in,
					      loff_t pos_in,
					      struct file *file_out,
					      loff_t pos_out,
					      size_t len, unsigned int flags)
{
	if (flags != 0)
		return -EINVAL;

	return do_splice_direct(file_in, &pos_in, file_out, &pos_out,
				len > MAX_RW_COUNT ? MAX_RW_COUNT : len, 0);
}

static inline int file_modified(struct file *file)
{
	int err;

	err = file_remove_privs(file);
	if (err)
		return err;

	if (unlikely(file->f_mode & FMODE_NOCMTIME))
		return 0;

	return file_update_time(file);
}

static inline bool iov_iter_is_kvec(const struct iov_iter *i)
{
	return !!(i->type & ITER_KVEC);
}

#endif /* _FUSE_TB_IO_H */
