#ifndef __MY_PROT_H__
#define __MY_PROT_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <nd_core/nd_core.h>

#define MY_GDXQ_HEAD_SIZE   8
#define MY_GDXQ_MAX_BUF_SIZE (1024*64)

typedef struct {
    nd_uint32_t len;
    nd_uint32_t ack_len;
}my_gdxq_header_t;

#ifdef __cplusplus
}
#endif
#endif /// __MY_PROT_H__