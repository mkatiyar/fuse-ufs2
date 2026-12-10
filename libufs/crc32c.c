/*
 * Castagnoli CRC32C (polynomial 0x82F63B78) and FreeBSD UFS2 metadata
 * check-hash helpers (CK_SUPERBLOCK, CK_CYLGRP, CK_INODE).
 *
 * Compatible with FreeBSD sys/libkern/crc32.c calculate_crc32c(~0U, buf, len)
 * (initial state 0xFFFFFFFF, no final XOR) and sys/ufs/ffs/ffs_subr.c.
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/disklabel.h>
#include <sys/stat.h>

#include <ufsmount.h>
#include <dinode.h>
#include <fs.h>

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include <libufs.h>

static uint32_t crc32c_table[256];
static int crc32c_initialized = 0;

static void
crc32c_init_table(void)
{
	uint32_t i, j, crc;

	for (i = 0; i < 256; i++) {
		crc = i;
		for (j = 0; j < 8; j++) {
			if (crc & 1)
				crc = (crc >> 1) ^ 0x82F63B78U;
			else
				crc >>= 1;
		}
		crc32c_table[i] = crc;
	}
	crc32c_initialized = 1;
}

uint32_t
ufs_crc32c(uint32_t crc, const void *buf, size_t len)
{
	const uint8_t *p = (const uint8_t *)buf;

	if (!crc32c_initialized)
		crc32c_init_table();

	while (len--)
		crc = (crc >> 8) ^ crc32c_table[(crc ^ *p++) & 0xFFU];

	return (crc);
}

uint32_t
ffs_calc_sbhash(struct fs *fs)
{
	uint32_t ckhash, saved;
	size_t len;

	len = (fs->fs_sbsize > 0 && fs->fs_sbsize <= SBLOCKSIZE) ?
	    (size_t)fs->fs_sbsize : (size_t)SBLOCKSIZE;
	saved = fs->fs_ckhash;
	fs->fs_ckhash = 0;
	ckhash = ufs_crc32c(~0U, fs, len);
	fs->fs_ckhash = saved;
	return (ckhash);
}

void
ffs_update_cghash(const struct fs *fs, struct cg *cgp)
{
	if ((fs->fs_metackhash & CK_CYLGRP) == 0)
		return;
	cgp->cg_ckhash = 0;
	cgp->cg_ckhash = ufs_crc32c(~0U, cgp, (size_t)fs->fs_cgsize);
}

void
ffs_update_dinode_ckhash(const struct fs *fs, struct ufs2_dinode *dp)
{
	if (fs->fs_magic != FS_UFS2_MAGIC ||
	    (fs->fs_metackhash & CK_INODE) == 0)
		return;
	dp->di_ckhash = 0;
	dp->di_ckhash = ufs_crc32c(~0U, dp, sizeof(*dp));
}
