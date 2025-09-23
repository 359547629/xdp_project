#ifndef __GD_XDP_RX_H__
#define __GD_XDP_RX_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_xdp_include.h"
#include "gd_xdp_api_def.h"

struct xsk_socket_info;

/// 若返回0, 则意味着 
///    1: 所有frame都恰好是 错误的udp格式包
/// 因此，应用层应忽略，并继续recv
int 
rx_recv(struct xsk_socket_info *xsk, struct gd_xdp_msg_vec *mv, int flag);

void
rx_recycle(struct xsk_socket_info *xsk, struct gd_xdp_msg_vec *mv);

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_RX_H__
