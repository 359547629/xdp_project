/** Copyright (c) All rights reserved.
 * 
 * File:		nd_err.h   
 * Version：	1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2016/08/02
 * Note:
 */
#ifndef __ND_ERR_H_20160802__
#define __ND_ERR_H_20160802__

#ifdef __cplusplus
extern "C" {
#endif

enum
{
	ND_RET_OK = 0,
	ND_RET_ERROR = -1,
	ND_RET_AGAIN = -2,
	ND_RET_IGNORE = -3
};


#ifdef __cplusplus
}
#endif
#endif /// __ND_ERR_H_20160802__
