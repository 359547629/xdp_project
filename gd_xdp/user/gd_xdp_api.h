#ifndef __GD_XDP_API_H__
#define __GD_XDP_API_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_xdp_api_def.h"

GD_HXDP
gdapi_xdp_create(struct gd_xdp_config *cfg);

void 
gdapi_xdp_close(GD_HXDP xdp);

int 
gdapi_xdp_load_program(GD_HXDP xdp, struct gd_xdp_load_param *bp);

struct gd_nic_info*
gdapi_xdp_get_nics(GD_HXDP xdp);

/// @type: enum exdp_socket_type
/// @udp_bind_port: 
GD_HSOCK
gdapi_xdp_socket_create(GD_HXDP xdp, struct gd_xdp_xsk_create_param *param, 
    struct gd_xdp_xsk_config *gd_xsk_cfg);

int 
gdapi_xdp_socket_get_fd(GD_HSOCK xsk);

void
gdapi_xdp_socket_destroy(GD_HSOCK xsk);

/// @addr : 返回的地址不包含port, 只有ip
int
gdapi_xdp_socket_get_local_addr(GD_HSOCK xsk, struct sockaddr_in *addr);

/// gdapi_xdp_socket_send:
/// retrun: 
///        >0: sent bytes 
///        =0: @size == 0
///        -2: again
///        other: error
int
gdapi_xdp_socket_send(GD_HSOCK xsk, char *buf, int size, 
    struct sockaddr_in *to_addr, struct sockaddr_in *lo_addr, int flags);

int
gdapi_xdp_socket_send_v(GD_HSOCK xsk, struct gd_xdp_msg_vec *msg_vec, int flags);

void
gdapi_xdp_socket_tx_kick(GD_HSOCK xsk);

int 
gdapi_xdp_socket_recv(GD_HSOCK xsk, struct gd_xdp_msg_vec *mv, int flag);

void
gdapi_xdp_socket_rx_recycle(GD_HSOCK xsk, struct gd_xdp_msg_vec *mv);

/// group

struct gd_xdp_xsk_group_ctx*
gdapi_xdp_group_ctx_create(GD_HXDP xdp, struct gd_xdp_xsk_group_create_param *param, 
    struct gd_xdp_xsk_config *gd_xsk_cfg);

void
gdapi_xdp_group_ctx_destroy(struct gd_xdp_xsk_group_ctx *ctx);

struct gd_xdp_xsk_group*
gdapi_xdp_group_create(struct gd_xdp_xsk_group_ctx *ctx, int idx);

void
gdapi_xdp_group_destroy(struct gd_xdp_xsk_group_ctx *ctx, struct gd_xdp_xsk_group *g);

/// tools
int 
gdapi_xdp_nic_get_max_qcnt(const char* ifname);

int 
gdapi_log_str_to_level(const char *s);

int
gdapi_make_xdp_flags(exdp_flags how, uint32_t *xdp_flags, 
    uint32_t *xdp_bind_flags);

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_API_H__