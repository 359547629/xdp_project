/** Copyright (c) All rights reserved.
*
* File:		nd_timernode.h
* Version��	1.0
* Author:	Fan tao tao
* Email:	359547629@qq.com
* Date:		2016/08/02
* Note:
*
*/

#ifndef __ND_TIMERNODE_H_20160802__
#define __ND_TIMERNODE_H_20160802__

#ifdef __cplusplus
extern "C" {
#endif

#include "nd_typedef.h"
#include "nd_heap.h"
#include "nd_wheel.h"

typedef struct nd_tq_node_s		nd_tq_node_t;

struct nd_tq_node_s
{
	nd_heap_node_t		node;
	nd_queue_node_t		qnode_in_wait;
	nd_wheel_item_t		wnode;
	void(*handle_timer_out)(nd_tq_node_t *node, nd_uint64_t tm);
	nd_uint8_t			in_wait_lst;
	nd_uint8_t			in_wheel;
	void 				*udata;
};

static ND_INLINE void
nd_tq_node_init(nd_tq_node_t *n){
	memset(n, 0, sizeof(nd_tq_node_t));
	n->node.id = -1;
}

#ifdef __cplusplus
}
#endif

#endif /// __ND_TIMERNODE_H_20160802__