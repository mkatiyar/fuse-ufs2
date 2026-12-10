/**
 * Copyright (c) 2013 Manish Katiyar <mkatiyar@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program (in the main directory of the fuse-ufs
 * distribution in the file COPYING); if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#include "fuse-ufs.h"
#include <sys/param.h>

void * op_init (struct fuse_conn_info *conn)
{
	int rc;
	struct fuse_context *cntx=fuse_get_context();
	struct ufs_data *ufsdata=cntx->private_data;
	struct fs *fs;
	char *buf;
	int i;

	debugf("enter %s", ufsdata->device);

	rc = ufs_disk_fillout(&ufsdata->ufs, ufsdata->device);
	if (rc) {
		debugf("Error while trying to open %s", ufsdata->device);
		exit(1);
	}

	fs = &ufsdata->ufs.d_fs;

	buf = malloc(fs->fs_bsize);
	if (!buf) {
		exit(1);
	}

	int size = fs->fs_cssize;
	int blks = howmany(size, fs->fs_fsize);
	int *lp;
	if (fs->fs_contigsumsize > 0)
		size += fs->fs_ncg * sizeof(int32_t);
	size += fs->fs_ncg * sizeof(u_int8_t);
	void *space = malloc(size);
	fs->fs_csp = space;

	for (i = 0; i < blks; i += fs->fs_frag) {
		size = fs->fs_bsize;
		if (i + fs->fs_frag > blks)
			size = (blks - i) * fs->fs_fsize;
		if (bread(&ufsdata->ufs, fsbtodb(fs, fs->fs_csaddr + i), (void *)buf, size) == -1) {
			free(fs->fs_csp);
			exit(1);
		}
		bcopy(buf, space, (u_int)size);
		space = (char *)space + size;
	}
	free(buf);
	if (fs->fs_contigsumsize > 0) {
		fs->fs_maxcluster = lp = space;
		for (i = 0; i < fs->fs_ncg; i++)
			*lp++ = fs->fs_contigsumsize;
		space = lp;
	}
	size = fs->fs_ncg * sizeof(u_int8_t);
	fs->fs_contigdirs = (u_int8_t *)space;
	bzero(fs->fs_contigdirs, size);
	fs->fs_active = NULL;

	/*
	 * Pre-mount safety gate for read-write mounts:
	 * Refuse R/W (downgrade to read-only unless force is set) when the
	 * filesystem uses Soft Updates Journaling (FS_SUJ) or is dirty/unclean.
	 */
	if (ufsdata->readonly == 0 && !ufsdata->force) {
		if (fs->fs_flags & FS_SUJ) {
			fprintf(stderr,
			    "fuse-ufs: WARNING: %s has Soft Updates Journaling (FS_SUJ) enabled, "
			    "which fuse-ufs cannot maintain; mounting read-only to prevent corruption\n",
			    ufsdata->device);
			ufsdata->readonly = 1;
		} else if (fs->fs_clean == 0 || fs->fs_fmod != 0 ||
		    (fs->fs_flags & (FS_UNCLEAN | FS_NEEDSFSCK))) {
			fprintf(stderr,
			    "fuse-ufs: WARNING: %s is not clean (fs_clean=%d, fs_fmod=%d, fs_flags=0x%x); "
			    "run fsck_ufs first; mounting read-only\n",
			    ufsdata->device, fs->fs_clean, fs->fs_fmod, fs->fs_flags);
			ufsdata->readonly = 1;
		}
	}

	/* honour readonly mount option: copy into temporary superblock field */
	fs->fs_ronly = ufsdata->readonly;

	if (fs->fs_ronly == 0) {
		/* Mark filesystem dirty while mounted R/W so abrupt crashes trigger fsck */
		fs->fs_clean = 0;
		fs->fs_time = time(NULL);
		if (sbwrite(&ufsdata->ufs, 0) == -1) {
			fprintf(stderr,
			    "fuse-ufs: WARNING: unable to write superblock on %s; falling back to read-only\n",
			    ufsdata->device);
			fs->fs_ronly = 1;
			ufsdata->readonly = 1;
		}
	}

	debugf("FileSystem %s", (ufsdata->ufs.d_fs.fs_ronly == 0) ? "Read&Write" : "ReadOnly");
	debugf("leave");

	return ufsdata;
}
