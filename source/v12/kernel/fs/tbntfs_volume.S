/* SPDX-License-Identifier: GPL-2.0 */
.section .rodata.tbntfs,"a"
.balign 4096
.global tbntfs_volume, tbntfs_volume_end
tbntfs_volume:
.incbin TBNTFS_IMAGE
tbntfs_volume_end:
