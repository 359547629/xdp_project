/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */

#include "gd_xdp_api.h"
#include "gd_xdp_include.h"
#include "gd_xdp_user.h"
#include "gd_xdp_xsk.h"
#include "gd_xdp_if.h"
#include "gd_xdp_tx.h"
#include "gd_xdp_rx.h"
#include "gd_xdp_umem.h"
#include "nd_core/nd_core.h"
#include "gd_xdp_group.h"

GD_HXDP
gdapi_xdp_create(struct gd_xdp_config *cfg)
{
    return gd_xdp_create(cfg);
}
 
void 
gdapi_xdp_close(GD_HXDP xdp)
{
    gd_xdp_close(xdp);
}

int 
gdapi_xdp_load_program(GD_HXDP xdp, struct gd_xdp_load_param *bp)
{
    return gd_xdp_load_program(xdp, bp);
}

struct gd_nic_info*
gdapi_xdp_get_nics(GD_HXDP xdp)
{
    return gd_xdp_get_nics(xdp);
}

GD_HSOCK
gdapi_xdp_socket_create(GD_HXDP xdp, struct gd_xdp_xsk_create_param *param,
    struct gd_xdp_xsk_config *gd_xsk_cfg)
{
    return gd_xdp_socket_create(xdp, param, gd_xsk_cfg);
}

void
gdapi_xdp_socket_destroy(GD_HSOCK xsk)
{
    gd_xdp_socket_destroy(xsk);
}

int
gdapi_xdp_socket_send(GD_HSOCK xsk, char *buf, int size, 
    struct sockaddr_in *to_addr, struct sockaddr_in *lo_addr, int flags)
{
    return tx_send(xsk, buf, size, to_addr, lo_addr, flags);
}

int
gdapi_xdp_socket_send_v(GD_HSOCK xsk, struct gd_xdp_msg_vec *msg_vec, int flags)
{
    return tx_send_v(xsk, msg_vec, flags);
}

void
gdapi_xdp_socket_tx_kick(GD_HSOCK xsk)
{
    return tx_kick(xsk);
}

int 
gdapi_xdp_socket_recv(GD_HSOCK xsk, struct gd_xdp_msg_vec *mv, int flag)
{
    return rx_recv(xsk, mv, flag);
}

void
gdapi_xdp_socket_rx_recycle(GD_HSOCK xsk, struct gd_xdp_msg_vec *mv)
{
    rx_recycle(xsk, mv);
}

///  
int 
gdapi_xdp_socket_get_fd(GD_HSOCK xsk)
{
    return xdp_xsk_get_fd(xsk);
}

int
gdapi_xdp_socket_get_local_addr(GD_HSOCK xsk, struct sockaddr_in *addr)
{
    return gd_xdp_socket_get_local_addr(xsk, addr);
}

/// group

struct gd_xdp_xsk_group_ctx*
gdapi_xdp_group_ctx_create(GD_HXDP xdp, struct gd_xdp_xsk_group_create_param *param, 
    struct gd_xdp_xsk_config *gd_xsk_cfg)
{
    return gd_xdp_group_ctx_create(xdp, param, gd_xsk_cfg);
}

void
gdapi_xdp_group_ctx_destroy(struct gd_xdp_xsk_group_ctx *ctx)
{
    gd_xdp_group_ctx_destroy(ctx);
}

struct gd_xdp_xsk_group*
gdapi_xdp_group_create(struct gd_xdp_xsk_group_ctx *ctx, int idx)
{
    return gd_xdp_group_create(ctx, idx);
}

void
gdapi_xdp_group_destroy(struct gd_xdp_xsk_group_ctx *ctx, struct gd_xdp_xsk_group *g)
{
    gd_xdp_group_destroy(ctx, g);
}

/// tools

int 
gdapi_xdp_nic_get_max_qcnt(const char* ifname)
{
    return xdp_nic_get_max_queues(ifname, NULL);
}

int 
gdapi_log_str_to_level(const char *s)
{
    return nd_log_str_to_level(s);
}

int
gdapi_make_xdp_flags(exdp_flags how, uint32_t *xdp_flags, 
    uint32_t *xdp_bind_flags)
{
    if (0) {
        *xdp_bind_flags |= XDP_ZEROCOPY;
        *xdp_bind_flags |= XDP_COPY;
    }

    switch (how) {
        case exdp_flags_auto:
            *xdp_flags &= ~XDP_FLAGS_MODES;
            return 0;
        case exdp_flags_skb:
            *xdp_flags &= ~XDP_FLAGS_MODES;
            *xdp_flags |= XDP_FLAGS_SKB_MODE;
            *xdp_bind_flags &= XDP_ZEROCOPY;
            *xdp_bind_flags |= XDP_COPY;
            return 0;
        case exdp_flags_native:
            *xdp_flags &= ~XDP_FLAGS_MODES;
            *xdp_flags |= XDP_FLAGS_DRV_MODE;
            return 0;
        case exdp_flags_offload:
            *xdp_flags &= ~XDP_FLAGS_MODES;
            *xdp_flags |= XDP_FLAGS_HW_MODE;
            return 0;
    }

    return -1;
}