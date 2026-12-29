/* SPDX-License-Identifier: GPL-2.0-only */
struct dma_buf *tb_dma_follow(struct dma_buf *prev);
struct dma_buf *tb_dma_follow(struct dma_buf *prev)
{
	struct list_head *n;
	struct dma_buf *buf = NULL;

	mutex_lock(&db_list.lock);
	n = prev ? prev->list_node.next : db_list.head.next;
	for (; n != &db_list.head; n = n->next) {
		struct dma_buf *b = list_entry(n, struct dma_buf, list_node);

		if (get_file_rcu(b->file)) {
			buf = b;
			break;
		}
	}
	mutex_unlock(&db_list.lock);
	return buf;
}
