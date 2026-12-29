/* SPDX-License-Identifier: GPL-2.0 */
/* Private include for dma-buf.c. Copy metadata, not dma_buf references.
 * All kernfs operations are serialized away from the allocator. */
#include <linux/hashtable.h>
#include <linux/kobject.h>
#include <linux/workqueue.h>

struct tb_dma_stat {
	struct kobject kobj;
	struct hlist_node node;
	struct work_struct publish;
	struct work_struct remove;
	unsigned long ino;
	size_t bytes;
	bool registered;
	char exporter[];
};
static DEFINE_HASHTABLE(tb_stats, 9);
static DEFINE_SPINLOCK(tb_stats_lock);
static struct kobject *tb_dma_parent, *tb_buffers;
static struct workqueue_struct *tb_stats_wq;

static ssize_t tb_dma_show(struct kobject *k, struct attribute *a, char *buf)
{
	struct tb_dma_stat *s = container_of(k, struct tb_dma_stat, kobj);

	if (!strcmp(a->name, "size"))
		return scnprintf(buf, PAGE_SIZE, "%zu\n", s->bytes);
	return scnprintf(buf, PAGE_SIZE, "%s\n", s->exporter);
}
static struct attribute tb_dma_size = { .name = "size", .mode = 0444 };
static struct attribute tb_dma_exporter = { .name = "exporter_name", .mode = 0444 };
static struct attribute *tb_dma_attrs[] = {
	&tb_dma_size, &tb_dma_exporter, NULL,
};
static const struct sysfs_ops tb_dma_sysops = { .show = tb_dma_show };

static void tb_dma_free(struct kobject *k)
{
	kfree(container_of(k, struct tb_dma_stat, kobj));
}
static struct kobj_type tb_dma_ktype = {
	.sysfs_ops = &tb_dma_sysops,
	.default_attrs = tb_dma_attrs,
	.release = tb_dma_free,
};

static void tb_dma_publish(struct work_struct *w)
{
	struct tb_dma_stat *s = container_of(w, struct tb_dma_stat, publish);
	int err;

	kobject_init(&s->kobj, &tb_dma_ktype);
	s->kobj.uevent_suppress = 1;
	err = kobject_add(&s->kobj, tb_buffers, "%lu", s->ino);
	if (!err)
		s->registered = true;
	else
		pr_warn_ratelimited("dma-buf: stats publish error %d\n", err);
}

static void tb_dma_remove(struct work_struct *w)
{
	struct tb_dma_stat *s = container_of(w, struct tb_dma_stat, remove);

	if (s->registered)
		kobject_del(&s->kobj);
	kobject_put(&s->kobj);
}

static void tb_dma_add(struct dma_buf *b)
{
	const char *name = b->exp_name;
	struct tb_dma_stat *s;
	size_t len;

	if (!tb_stats_wq || !name || !*name)
		return;
	len = strnlen(name, PAGE_SIZE - 2);
	s = kzalloc(sizeof(*s) + len + 1, GFP_KERNEL);
	if (!s) {
		pr_warn_ratelimited("dma-buf: stats allocation failed\n");
		return;
	}
	memcpy(s->exporter, name, len);
	s->ino = file_inode(b->file)->i_ino;
	s->bytes = b->size;
	INIT_WORK(&s->publish, tb_dma_publish);
	INIT_WORK(&s->remove, tb_dma_remove);
	spin_lock(&tb_stats_lock);
	hash_add(tb_stats, &s->node, s->ino);
	queue_work(tb_stats_wq, &s->publish);
	spin_unlock(&tb_stats_lock);
}

static void tb_dma_del(struct inode *inode)
{
	struct tb_dma_stat *s;
	unsigned long ino = inode->i_ino;

	if (!tb_stats_wq)
		return;
	spin_lock(&tb_stats_lock);
	hash_for_each_possible(tb_stats, s, node, ino) {
		if (s->ino != ino)
			continue;
		hash_del(&s->node);
		queue_work(tb_stats_wq, &s->remove);
		break;
	}
	spin_unlock(&tb_stats_lock);
}

static void __init tb_dma_init(void)
{
	tb_dma_parent = kobject_create_and_add("dmabuf", kernel_kobj);
	if (tb_dma_parent)
		tb_buffers = kobject_create_and_add("buffers", tb_dma_parent);
	if (tb_buffers)
		tb_stats_wq = alloc_ordered_workqueue("dma_buf_stats", WQ_MEM_RECLAIM);
	if (!tb_stats_wq) {
		kobject_put(tb_buffers);
		kobject_put(tb_dma_parent);
		tb_dma_parent = tb_buffers = NULL;
		pr_warn("dma-buf: stats unavailable\n");
	}
}
static void __exit tb_dma_exit(void)
{
	if (tb_stats_wq)
		destroy_workqueue(tb_stats_wq);
	kobject_put(tb_buffers);
	kobject_put(tb_dma_parent);
}
