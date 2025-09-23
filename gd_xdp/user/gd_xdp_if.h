#ifndef __GD_XDP_IF_H__
#define __GD_XDP_IF_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_xdp_include.h"
#include "gd_xdp_api_def.h"

struct gd_nic_find_out
{
    int qcnt;
};

struct gd_nic_info * 
xdp_nic_get(int (*find_cb)(struct ifaddrs *, void *, struct gd_nic_find_out *), 
    void *arg, nd_log_info_t *log);

void
xdp_nic_free(struct gd_nic_info *ifi);

struct gd_nic_info *
xdp_nic_find(struct gd_nic_info *nic_lst, int idx);

int 
xdp_nic_get_max_queues(const char* ifname, nd_log_info_t *log);

void
xdp_nic_lst_dump(struct gd_nic_info *nic_lst, nd_log_info_t *log);

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_IF_H__
