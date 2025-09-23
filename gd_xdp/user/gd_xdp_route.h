#ifndef __GD_XDP_ROUTE_H__
#define __GD_XDP_ROUTE_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_xdp_include.h"

struct route_record
{
    nd_rbtree_node_t rbnode_in_route;
    /// @ip: network byte order
    uint32_t ip;
    unsigned char mac[ETH_ALEN];
};

struct gd_route
{
    nd_rbtree_t	rbtree;
	nd_rbtree_node_t sentinel;
};

struct gd_route* 
gd_route_create();

void 
gd_route_destroy(struct gd_route *r);

int
gd_route_read_from_file(struct gd_route *rt, const char *route_fn);

unsigned char*
gd_route_lookup(struct gd_route *rt, uint32_t ip);

int
gd_route_add(struct gd_route *rt, uint32_t ip, unsigned char *mac);

void 
gd_route_dump(struct gd_route *rt, nd_log_info_t *log);

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_ROUTE_H__
