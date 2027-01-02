/* SPDX-License-Identifier: GPL-2.0 */
#ifndef TB371FC_NTFS_H
#define TB371FC_NTFS_H
struct path;
int tbntfs_mount_ro(const char *, const char *, const char *, const char *);
void tbntfs_first_stage(const struct path *);
int tb141_bind_ro(const char *, const char *);
#endif
