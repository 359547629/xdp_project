#ifndef __GD_QUIC_INC_H__
#define __GD_QUIC_INC_H__

#ifdef __cplusplus
extern "C" {
#endif
#define _GNU_SOURCE
#include "../xquic/include/xquic/xquic.h"
#include "../xquic/include/xquic/xquic_typedef.h"
#include "../../gd_xdp/user/gd_xdp_api.h"
#include "../../gd_xdp/user/nd_core/nd_core.h"
#include "../../gd_xdp/user/nd_core/nd_file.h"

#define XQC_ALPN_TRANSPORT "transport"

#include <sys/eventfd.h>
#include <sys/epoll.h>

#ifdef __cplusplus
}
#endif
#endif /// __GD_QUIC_INC_H__
