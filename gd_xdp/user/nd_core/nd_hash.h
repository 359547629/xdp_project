/** Copyright (c) All rights reserved.
 * 
 * File:		nd_hash.h   
 * Version：	1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2016/08/02
 * Note:		
 *
 */
#ifndef __ND_HASH_H_20160802__
#define __ND_HASH_H_20160802__

#include "nd_typedef.h"
#include "nd_allocator.h"
#include "nd_mutex.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int len;
    char *data;
}nd_hash_key_t;

typedef nd_val_t nd_hash_val_t;

static ND_INLINE nd_bool_t
__nd_hash_key_equal(nd_hash_key_t *k1, nd_hash_key_t *k2)
{
    if (k1->len == k2->len &&
        0 == memcmp(k1->data, k2->data, k1->len))
        return 1;
    return 0;
}

typedef struct nd_hash_node_s {
    struct nd_hash_node_s *next;
    nd_uint64_t    hash;
    nd_hash_key_t  k;
    nd_hash_val_t  v;
}nd_hash_node_t;

typedef struct {
    nd_mutex_t *lock;
    nd_hash_node_t *lst;

#define ND_HASH_BKT_LOCK_INIT(p) if((p)->lock) nd_mutex_init((p)->lock);
#define ND_HASH_BKT_LOCK_DESTROY(p) if((p)->lock) nd_mutex_destroy((p)->lock);
#define ND_HASH_BKT_LOCK(p) if((p)->lock) nd_mutex_lock((p)->lock);
#define ND_HASH_BKT_UNLOCK(p) if((p)->lock) nd_mutex_unlock((p)->lock);
}nd_hash_bucket;

typedef struct {
    nd_hash_bucket          *bkt;
    size_t                  cnt;
    nd_allocator_t         *a;
    int has_lock;
} nd_hash_table_t;


int
nd_hash_init(nd_hash_table_t *hash_tab,  nd_allocator_t *a, size_t bucket_num, int has_lock);

void
nd_hash_release(nd_hash_table_t *hash_tab);

int
nd_hash_find(nd_hash_table_t *hash_tab, nd_uint64_t hash, nd_hash_key_t *key, nd_hash_val_t *val);

int
nd_hash_add(nd_hash_table_t *hash_tab, nd_uint64_t hash, nd_hash_key_t *key, nd_hash_val_t val);

int
nd_hash_del(nd_hash_table_t *hash_tab, nd_uint64_t hash, nd_hash_key_t *key, nd_hash_val_t *val);

#ifdef __cplusplus
}
#endif

#endif /// __ND_HASH_H_20160802__