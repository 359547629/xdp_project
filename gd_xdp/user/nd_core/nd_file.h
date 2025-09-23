/** Copyright (c) 2018-2019
* All rights reserved.
*
* 文件名称:
* 摘	 要:
*
* 当前版本：	1.0
* 作	 者:	范涛涛(FTT)
* 操	 作:	新建
* 完成日期:	2018年05月25日
*/
#ifndef __ND_FILE_H_20180525__
#define __ND_FILE_H_20180525__

#include "nd_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __ND_WIN32__
	typedef HANDLE		ND_FILE;
	#define ND_INVALID_FILE			INVALID_HANDLE_VALUE
	#define ND_PATH_SEPCH			('\\')
	#define ND_PATH_SEPCH_OTHER		('/')
#else
	typedef int			ND_FILE;
	#define ND_INVALID_FILE			(-1)
	#define ND_PATH_SEPCH			('/')
	#define ND_PATH_SEPCH_OTHER		('\\')
#endif

typedef struct {
	nd_uint64_t	file_size;
	nd_uint64_t	file_ctime;
	nd_uint64_t	file_mtime;
}nd_file_stat_t;

void
nd_file_close(ND_FILE fd);

nd_int_t
nd_file_read(ND_FILE fd, void *buf, size_t buf_len, size_t *rd_len);

nd_int_t
nd_file_write(ND_FILE fd, void *buf, size_t buf_len, size_t *wr_len);

nd_int_t
nd_file_seek(ND_FILE fd, nd_uint64_t npos);

nd_int_t
nd_file_seekend(ND_FILE fd, nd_uint64_t *tell);

nd_int_t
nd_file_stat(ND_FILE fd, nd_file_stat_t *s);

int
nd_file_delete(const char* fn);

int
nd_file_rename(const char* new_fn, const char* old_fn, int recover);

int
ft_file_exists(const char* path);

nd_int_t
nd_dir_create(const char* path);

#ifdef __cplusplus
}
#endif

#endif /// __ND_FILE_H_20180525__