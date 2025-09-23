#ifndef __GD_ETH_PACKET_H__
#define __GD_ETH_PACKET_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <linux/ip.h>
#include <linux/udp.h>
#include "gd_xdp_include.h"

#define GD_XDP_TX_HEAD (sizeof(struct ethhdr) + sizeof(struct iphdr) + sizeof(struct udphdr))

void*
xdp_packet_udp(struct sockaddr_in *src, int sport, struct sockaddr_in *dst, 
                      const unsigned char *smac, const unsigned char *dmac,
                      char *buff, nd_uint32_t size, int chksum);

int 
xdp_packet_udp_payload(struct sockaddr_in *src, int sport, struct sockaddr_in *dst, 
                      const unsigned char *smac, const unsigned char *dmac, 
                      char *buff, char *payload, nd_uint32_t size, int chksum);

#ifdef __cplusplus
}
#endif
#endif /// __GD_ETH_PACKET_H__