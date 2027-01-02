/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef _KSMBD_TB419_H
#define _KSMBD_TB419_H
#include <linux/radix-tree.h>
#include <linux/err.h>
#include <linux/lockdep.h>

/* Only ksmbd pointer entries. Channel keys are full-width addresses.
 * The driver retains its own lifetime and session locking. Never keep a
 * radix slot across callbacks: logoff can erase the current entry. */
struct tb_map {
	struct radix_tree_root root;
	spinlock_t lock;
};

static inline void tb_init(struct tb_map *m)
{
	INIT_RADIX_TREE(&m->root, GFP_ATOMIC);
	spin_lock_init(&m->lock);
}

static inline void *tb_store(struct tb_map *m, unsigned long key, void *p, gfp_t flags)
{
	void __rcu **slot;
	void *old = NULL;
	int rc;

	if (WARN_ON_ONCE(!p || IS_ERR(p) || (unsigned long)p & 3))
		return ERR_PTR(-EINVAL);
	spin_lock(&m->lock);
	slot = radix_tree_lookup_slot(&m->root, key);
	if (slot) {
		old = rcu_dereference_protected(*slot, lockdep_is_held(&m->lock));
		radix_tree_replace_slot(&m->root, slot, p);
	} else {
		rc = radix_tree_insert(&m->root, key, p);
		if (rc)
			old = ERR_PTR(rc);
	}
	spin_unlock(&m->lock);
	return old;
}

static inline void *tb_load(struct tb_map *m, unsigned long key)
{
	void *p;

	spin_lock(&m->lock);
	p = radix_tree_lookup(&m->root, key);
	spin_unlock(&m->lock);
	return p;
}

static inline void *tb_erase(struct tb_map *m, unsigned long key)
{
	void *p;

	spin_lock(&m->lock);
	p = radix_tree_delete(&m->root, key);
	spin_unlock(&m->lock);
	return p;
}

static inline bool tb_empty(struct tb_map *m)
{
	bool empty;

	spin_lock(&m->lock);
	empty = radix_tree_empty(&m->root);
	spin_unlock(&m->lock);
	return empty;
}

static inline void *tb_find(struct tb_map *m, unsigned long *key)
{
	struct radix_tree_iter iter;
	void __rcu **slot;
	void *p = NULL;

	spin_lock(&m->lock);
	radix_tree_for_each_slot(slot, &m->root, &iter, *key) {
		*key = iter.index;
		p = rcu_dereference_protected(*slot, lockdep_is_held(&m->lock));
		break;
	}
	spin_unlock(&m->lock);
	return p;
}

#define tb_for_each(m, i, val) \
	for ((i) = 0, (val) = tb_find((m), &(i)); (val); \
	     (val) = (i) == ULONG_MAX ? NULL : (++(i), tb_find((m), &(i))))

static inline void tb_destroy(struct tb_map *m)
{
	unsigned long key = 0;

	while (tb_find(m, &key))
		tb_erase(m, key);
}

#define tb_is_err(p) IS_ERR(p)
#define tb_err(p) PTR_ERR_OR_ZERO(p)
#ifndef lockdep_assert_not_held
#ifdef CONFIG_LOCKDEP
#define lockdep_assert_not_held(l) WARN_ON_ONCE(debug_locks && lockdep_is_held(l))
#else
#define lockdep_assert_not_held(l) do { } while (0)
#endif
#endif
#endif
