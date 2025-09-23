#ifndef __GD_XDP_GROUP_H__
#define __GD_XDP_GROUP_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_xdp_include.h"
#include "gd_xdp_api_def.h"

struct gd_xdp_s;
struct xsk_socket_info;
struct gdxdp_umem;

struct gd_xdp_xsk_group_ctx
{
    struct gd_xdp_s *xdp;
    struct gd_nic_info *nic;
    int xsk_key_offset;
    int udp_bind_port;
	int group_num;
    int group_create_num;
    struct gd_xdp_xsk_config xsk_cfg;
};

struct gd_xdp_xsk_group_ctx*
gd_xdp_group_ctx_create(struct gd_xdp_s *xdp, struct gd_xdp_xsk_group_create_param *param, 
    struct gd_xdp_xsk_config *gd_xsk_cfg);

void
gd_xdp_group_ctx_destroy(struct gd_xdp_xsk_group_ctx *ctx);

struct gd_xdp_xsk_group*
gd_xdp_group_create(struct gd_xdp_xsk_group_ctx *ctx, int idx);

void
gd_xdp_group_destroy(struct gd_xdp_xsk_group_ctx *ctx, struct gd_xdp_xsk_group *g);

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_GROUP_H__