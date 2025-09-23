/** Copyright (c) All rights reserved.
 * 
 * File:		nd_minmax.h   
 * Version：	1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2018/11/23
 * Note:		Kathleen Nichol算法
 *
 */
#ifndef __ND_MINMAX_H_20181123__
#define __ND_MINMAX_H_20181123__

#include "nd_typedef.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef nd_uint64_t nd_minmax_val_t;
typedef nd_uint64_t nd_minmax_wndlen_t;

typedef struct {
	nd_uint64_t				u1;
}minmax_user_data_t;

typedef struct 
{
	struct {
		nd_minmax_val_t		val;
		nd_minmax_wndlen_t	len;
		minmax_user_data_t	user_data;
	}data[3];
	nd_minmax_wndlen_t		max_len;
	int(*cmp)(nd_minmax_val_t d1, nd_minmax_val_t d2);
}nd_minmax_t;

void nd_minmax_reset(nd_minmax_t *mm, nd_minmax_val_t v, 
	nd_minmax_wndlen_t w, minmax_user_data_t *ud);

void nd_minmax_update(nd_minmax_t *mm, nd_minmax_val_t v, 
	nd_minmax_wndlen_t wlen, minmax_user_data_t *ud);

int nd_minmax_cmp_max(nd_minmax_val_t d1, nd_minmax_val_t d2);
int nd_minmax_cmp_min(nd_minmax_val_t d1, nd_minmax_val_t d2);

#ifdef __cplusplus
}
#endif

#endif /// __ND_MINMAX_H_20181123__