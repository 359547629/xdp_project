#ifndef __GD_QUIC_POOL_H__
#define __GD_QUIC_POOL_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_quic_inc.h"

nd_pool_t*
gd_quic_pool_create();

void
gd_quic_pool_destroy(nd_pool_t *pool);

void*
gd_quic_alloc(nd_pool_t *pool, int size);

void*
gd_quic_calloc(nd_pool_t *pool, int size);

void
gd_quic_free(nd_pool_t *pool, void *p);

#ifdef __cplusplus
}
#endif
#endif /// __GD_QUIC_POOL_H__
