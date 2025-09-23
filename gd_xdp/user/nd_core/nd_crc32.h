#ifndef __ND_CRC32_H_20160802__
#define __ND_CRC32_H_20160802__

#include "nd_typedef.h"

#ifdef __cplusplus
extern "C" {
#endif

nd_uint32_t
nd_crc32_short(nd_uint8_t *p, size_t len);

nd_uint32_t
nd_crc32_long(nd_uint8_t *p, size_t len);

void
nd_crc32_update(nd_uint32_t *crc, nd_uint8_t *p, size_t len);

static ND_INLINE void nd_crc32_init(nd_uint32_t crc)  {
	crc = 0xffffffff;
}

static ND_INLINE void nd_crc32_final(nd_uint32_t crc) {
	crc ^= 0xffffffff;
}

#ifdef __cplusplus
}
#endif

#endif /* __ND_CRC32_H_20160802__ */
