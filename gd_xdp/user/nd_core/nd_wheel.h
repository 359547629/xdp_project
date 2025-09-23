/** Copyright (c) All rights reserved.
*
* File:		nd_wheel.h
* Version：	1.0
* Author:	Fan tao tao
* Email:	359547629@qq.com
* Date:		2020/09/16
* Note:
*
*/
#ifndef __ND_WHEEL_H_20200916__
#define __ND_WHEEL_H_20200916__

#include "nd_typedef.h"
#include "nd_queue.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef nd_uint64_t nd_wheel_key_t;

typedef struct
{
	nd_queue_t		lst;
}nd_wheel_entry_t;

typedef struct
{
	nd_queue_node_t	qnode;
}nd_wheel_item_t;

typedef struct
{
	/// 单个格子的长度
	nd_uint_t		grid_width;
	/// 格子总数
	nd_uint_t		grid_size;
}nd_wheel_param_t;

typedef struct
{
	/// 单个格子的长度
	nd_uint_t		grid_width;
	/// 格子总数
	nd_uint_t		grid_size;
	/// 总长度
	nd_uint64_t		grid_length;
	nd_uint_t		curr_pos;
	
	nd_queue_t		posted_que;
	nd_wheel_entry_t *table;

	/// 基准值
	nd_wheel_key_t	base_val;
	/// 元素个数
	nd_uint_t		total_cnt;
}nd_wheel_t;

nd_wheel_t*
nd_wheel_create(nd_wheel_param_t *param);

void
nd_wheel_destroy(nd_wheel_t *tb);

int
nd_wheel_insert(nd_wheel_t *w, nd_wheel_item_t *n, nd_wheel_key_t k);

void
nd_wheel_remove(nd_wheel_t *w, nd_wheel_item_t *n);

void
nd_wheel_update_baseval(nd_wheel_t *w, nd_wheel_key_t new_base_val);

static ND_INLINE void
nd_wheel_init_baseval(nd_wheel_t *w, nd_wheel_key_t new_base_val) {
	w->base_val = new_base_val;
}

static ND_INLINE nd_wheel_item_t*
nd_wheel_next_expire(nd_wheel_t *w) {
	nd_queue_t *q;
	if (!nd_queue_is_empty(&w->posted_que)) {
		nd_assert(w->total_cnt > 0);
		q = nd_queue_head(&w->posted_que);
		return nd_container_of(q, nd_wheel_item_t, qnode);
	}
	return NULL;
}

nd_wheel_item_t*
nd_wheel_next_wait(nd_wheel_t *w, nd_wheel_key_t max_len);

#ifdef __cplusplus
}
#endif

#endif /// __ND_WHEEL_H_20200916__