#ifndef __GD_XDP_USER_H__
#define __GD_XDP_USER_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_xdp_include.h"
#include "gd_xdp_api_def.h"

struct xsk_socket_info;
struct gd_route;
struct gdxdp_umem;

typedef struct gd_xdp_s
{
	struct bpf_object *bpf_obj;

    struct gd_xdp_config cfg;
    struct gd_nic_info *nic_lst;

    int xsks_map_fd;
    int filter_map_fd;

    nd_log_info_t *log;
    struct gd_route *route;

    nd_mutex_t xsksmap_lock;
    int xsksmap_key;
    int tx_idx;
}gd_xdp_t;

gd_xdp_t*
gd_xdp_create(struct gd_xdp_config *cfg);

void 
gd_xdp_close(gd_xdp_t *xdp);

int 
gd_xdp_load_program(gd_xdp_t *xdp, struct gd_xdp_load_param *bp);

static inline struct gd_nic_info*
gd_xdp_get_nics(gd_xdp_t *xdp) {
    if (xdp) return xdp->nic_lst;
    return NULL;
}

void
gd_xdp_unload_program(gd_xdp_t *xdp);

struct xsk_socket_info *
gd_xdp_socket_create(gd_xdp_t *xdp, struct gd_xdp_xsk_create_param *param, 
    struct gd_xdp_xsk_config *gd_xsk_cfg);

void
gd_xdp_socket_destroy(struct xsk_socket_info *xsk);

int
gd_xdp_socket_get_local_addr(struct xsk_socket_info *xsk, struct sockaddr_in *addr);

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_USER_H__
