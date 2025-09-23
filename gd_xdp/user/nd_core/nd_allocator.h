/** Copyright (c) All rights reserved.
 * 
 * File:		allocator.h   
 * Version：	1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2016/08/02
 * Note:		
 *
 */
#ifndef __ND_ALLOCATOR_H_20160802__
#define __ND_ALLOCATOR_H_20160802__

#include "nd_typedef.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    void* (*alloc)(void *arg, size_t size);
    void* (*calloc)(void *arg, size_t size);
    void (*free)(void *arg, void *p);
    void *arg;
}nd_allocator_t;

nd_allocator_t*
nd_get_default_allocator();

#ifdef __cplusplus
}
#endif

#endif /// __ND_ALLOCATOR_H_20160802__