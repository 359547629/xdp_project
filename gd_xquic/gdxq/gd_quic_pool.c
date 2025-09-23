/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/09/16
 * Note:		
 *
 */

#include "gd_quic_pool.h"

nd_pool_t*
gd_quic_pool_create()
{
    return NULL;
}

void
gd_quic_pool_destroy(nd_pool_t *pool)
{
    if (pool)
        nd_destroy_pool(pool);
}

void*
gd_quic_alloc(nd_pool_t *pool, int size)
{
    if (pool)       
        return nd_pool_alloc(pool, size);
    else
        return malloc(size);
}

void*
gd_quic_calloc(nd_pool_t *pool, int size)
{
    if (pool)       
        return nd_pool_calloc(pool, size);
    else
        return calloc(1, size);
}

void
gd_quic_free(nd_pool_t *pool, void *p)
{
    if (!p)
        return;
        
    if (pool)
        nd_pool_free(pool, p);
    else
        free(p);
}
