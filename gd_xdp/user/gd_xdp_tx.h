#ifndef __GD_XDP_TX_H__
#define __GD_XDP_TX_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_xdp_include.h"
#include "gd_xdp_umem.h"
#include "gd_xdp_api_def.h"

struct xsk_socket_info;

int
tx_send(struct xsk_socket_info *xsk, char *buf, int size, 
			struct sockaddr_in *to_addr, struct sockaddr_in *lo_addr, int flags);

int
tx_send_v(struct xsk_socket_info *xsk, struct gd_xdp_msg_vec *msg_vec, int flags);

void 
tx_kick(struct xsk_socket_info *xsk);

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_TX_H__
