#ifndef CTN730_H
#define CTN730_H

struct ctn730_dev;
struct notifier_block;
int is_stylus_attached(void);
int ctn730_notifier_register(struct notifier_block *nb);
int ctn730_notifier_unregister(struct notifier_block *nb);
#ifdef CONFIG_NFC_NXP_CTN730
int check_tp_state(int state);
#else
static inline int check_tp_state(int state)
{
	return 0;
}
#endif
#endif
