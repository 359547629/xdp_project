/** Copyright (c) All rights reserved.
*
* File:		nd_timerqueue.h
* Version：	1.0
* Author:	Fan tao tao
* Email:	359547629@qq.com
* Date:		2016/08/02
* Note:
*
*/

#ifndef __ND_TIMERQUEUE_H_20160802__
#define __ND_TIMERQUEUE_H_20160802__

#include "nd_typedef.h"
#include "nd_timernode.h"
#include "nd_heap.h"
#include "nd_wheel.h"
#include "nd_time.h"


#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
	nd_min_heap_t		*heap;
	nd_queue_t			wait_list;
	nd_uint64_t			total_disp_cnt;
	nd_wheel_t			*wheel;
	nd_int8_t			dispatch;
	/// @switch_on: 如果@tq->wheel 或者 @tq->heap有大量定时器到期, 为避免
	///             其中之一长时间得不到分派机会，因此需轮换分派
	nd_int8_t			switch_on;
}nd_timer_que_t;

typedef struct
{
	nd_uint_t			heap_size;
	nd_int_t			has_wheel;
	nd_wheel_param_t	wheel_param;
}nd_timer_que_param_t;

nd_timer_que_t*
nd_timer_que_create(nd_timer_que_param_t *param);

void
nd_timer_que_destroy(nd_timer_que_t *tq);

void
nd_timer_que_dispatch(nd_timer_que_t *tq, nd_uint64_t expire_tm, nd_uint64_t limited_tm, int limited_cnt);

nd_err_t
nd_timer_que_schedule(nd_timer_que_t *tq, nd_tq_node_t *node, nd_uint64_t new_tm);

nd_err_t
nd_timer_que_update_schedule(nd_timer_que_t *tq, nd_tq_node_t *node, nd_uint64_t new_tm);

void
nd_timer_que_remove(nd_timer_que_t *tq, nd_tq_node_t *node);

nd_uint64_t
nd_timer_que_cal_next_expire_tv(nd_timer_que_t *tq, nd_uint64_t curr_us, nd_uint64_t max_us);

#ifdef __cplusplus
}
#endif

#endif /// __ND_TIMERQUEUE_H_20160802__