/** Copyright (c) All rights reserved.
 * 
 * File:		nd_kvlist.h   
 * Version：	1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2018/05/25
 * Note:
 */
#ifndef __ND_KVLIST_H_20180525__
#define __ND_KVLIST_H_20180525__

#include "nd_string.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct nd_kv_pair_s		nd_kvpair_t;

struct nd_kv_pair_s
{
	nd_queue_t	queue;
	nd_string_t	k;
	nd_string_t	v;
};

typedef struct
{
	nd_queue_t		head;
	nd_atom_t		*ref;
	int				size;
	/// 分隔符
	nd_uint8_t		sep_chr;
	/// 赋值符
	nd_uint8_t		eq_chr;
	/// 注释符
	nd_uint8_t		com_chr;
}nd_kvlist_t;

nd_kvlist_t*
nd_kvlist_create(int reflock);

void
nd_kvlist_clear(nd_kvlist_t *lst);

void
nd_kvlist_destroy(nd_kvlist_t *lst);

void
nd_kvlist_addref(nd_kvlist_t *lst);

nd_kvpair_t*
nd_kvlist_find(nd_kvlist_t *lst, const char* key);

const char*
nd_kvlist_get(nd_kvlist_t *lst, const char* key, const char* def);

nd_uint32_t
nd_kvlist_get_u32(nd_kvlist_t *lst, const char* key, nd_uint32_t def);

nd_uint64_t
nd_kvlist_get_u64(nd_kvlist_t *lst, const char* key, nd_uint64_t def);

int
nd_kvlist_setdata(nd_kvlist_t *lst, const char* key, int key_len, const char* val, int val_len);

int
nd_kvlist_set(nd_kvlist_t *lst, const char* key, const char* val);

int
nd_kvlist_set_u32(nd_kvlist_t *lst, const char* key, nd_uint32_t val);

int
nd_kvlist_set_u64(nd_kvlist_t *lst, const char* key, nd_uint64_t val);

void
nd_kvlist_remove(nd_kvlist_t *lst, const char* key);

nd_kvlist_t*
nd_kvlist_clone(nd_kvlist_t *lst, int reflock);

int
nd_kvlist_build(nd_kvlist_t *lst, nd_string_t *text);

int
nd_kvlist_parser(nd_kvlist_t *kvlst, const char *text, int text_len);

#ifdef __cplusplus
}
#endif

#endif /// __ND_KVLIST_H_20180525__