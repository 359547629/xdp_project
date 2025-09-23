/** Copyright (c) All rights reserved.
 * 
 * File:		nd_time.h   
 * Version：	1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2016/08/02
 * Note:		
 *
 */

#ifndef __ND_TIME_H_20160802__
#define __ND_TIME_H_20160802__

#include "nd_typedef.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 返回微秒数
nd_uint64_t nd_get_ts();

/// 返回毫秒数
nd_uint64_t nd_get_ms();

nd_uint64_t nd_get_timeofday();

char* nd_get_time_str(char *buf, int len);

void
nd_sleep(nd_milli_sec_t msec);

static ND_INLINE nd_int64_t nd_tm_u64_cmp(nd_uint64_t t1, nd_uint64_t t2){
	return (nd_int64_t)(t1 - t2);
}
static ND_INLINE nd_int64_t nd_tm_u64_diff(nd_uint64_t t1, nd_uint64_t t2){
	return (nd_int64_t)(t1 - t2);
}


#ifdef __cplusplus
}
#endif

#endif /// __ND_TIME_H_20160802__
