/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _TB_DMA_ITER_ID_H
#define _TB_DMA_ITER_ID_H
#if defined(CONFIG_TB371FC_BTF_EXPORT) && defined(CONFIG_DMA_SHARED_BUFFER) && defined(CONFIG_BPF_EVENTS)
#include <asm/unaligned.h>
/* Bound to the same final link as __start_BTF. Absent during DWARF link. */
extern const u8 __weak __tb_dma_btf_id[];
static inline bool tb_dma_btf_match(u32 id)
{
	return id && __tb_dma_btf_id && id == get_unaligned_le32(__tb_dma_btf_id);
}
#else
static inline bool tb_dma_btf_match(u32 id) { return false; }
#endif
#endif
