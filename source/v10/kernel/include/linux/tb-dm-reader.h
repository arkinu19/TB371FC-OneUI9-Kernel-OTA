/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef TB_DM_READER_H
#define TB_DM_READER_H
#include <linux/security.h>
#include <linux/cred.h>
#include <linux/tb-dma-iter.h>

/* Android already owns the read side of the pinned program. This narrow
 * additional reader needs its original UID and original SELinux domain.
 * The sysctl, existing DAC checks on the pin and security_bpf still apply.
 */
static inline bool tb_dm_android_reader(void)
{
	static const char expected[] = "u:r:system_server:s0";
	u32 sid = 0, len = 0;
	char *s = NULL;
	bool allowed;

	if (!uid_eq(current_uid(), KUIDT_INIT(1000)) ||
	    !uid_eq(current_euid(), KUIDT_INIT(1000)) ||
	    !uid_eq(current_fsuid(), KUIDT_INIT(1000)) ||
	    current_user_ns() != &init_user_ns)
		return false;
	security_task_getsecid(current, &sid);
	if (!sid || security_secid_to_secctx(sid, &s, &len))
		return false;
	allowed = s && (len == sizeof(expected) || len == sizeof(expected)-1) &&
		  !memcmp(s, expected, len);
	security_release_secctx(s, len);
	return allowed;
}
static inline bool tb_dm_prog(const struct bpf_prog *prog)
{
	return prog && prog->type == BPF_PROG_TYPE_TRACING &&
		prog->expected_attach_type == BPF_TRACE_ITER &&
		tb_dma_btf_match(prog->aux->attach_btf_id);
}
#endif
