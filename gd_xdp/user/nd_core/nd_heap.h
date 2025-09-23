/** Copyright (c) All rights reserved.
 * 
 * File:		nd_heap.h   
 * Version：	1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2016/08/02
 * Note:
 */
#ifndef __ND_HEAP_H_20160802__
#define __ND_HEAP_H_20160802__

#include "nd_typedef.h"
#include "nd_mutex.h"
#include "nd_pool.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef nd_uint64_t						nd_heap_key_t;
typedef struct nd_heap_node_s			nd_heap_node_t;
struct nd_heap_node_s
{
	nd_heap_key_t		key;
	void				*data;
	nd_int_t			id;
};

typedef struct nd_minheap_ids_item_s {
	struct nd_minheap_ids_item_s	*next;
	nd_int_t	id;
}nd_minheap_ids_item_t;

typedef struct
{
	nd_uint_t			max_size;
	nd_uint_t			cur_size;
	nd_uint_t			ids_curr;
	nd_uint_t			ids_min_free;
	nd_int_t			*ids;
	nd_heap_node_t		**heap;
	nd_minheap_ids_item_t	*free_ids_item;
	nd_mini_fix_pool_t		*item_pool;
}nd_min_heap_t;

nd_min_heap_t*
nd_min_heap_create(nd_uint_t max_size);

void
nd_min_heap_destroy(nd_min_heap_t *q);

nd_err_t
nd_min_heap_insert(nd_min_heap_t *q, nd_heap_node_t *node);

nd_err_t 
nd_min_heap_remove(nd_min_heap_t *q, nd_heap_node_t *node);

nd_heap_node_t*
nd_min_heap_remove2(nd_min_heap_t *q, nd_int_t id);

static ND_INLINE nd_heap_node_t* 
nd_min_heap_first(nd_min_heap_t *q)
{
	if (q->cur_size)
		return q->heap[0];
	else
		return NULL;
}

nd_heap_node_t*
nd_min_heap_remove_first(nd_min_heap_t *q);

#ifdef __cplusplus
}
#endif

#endif /// __ND_HEAP_H_20160802__