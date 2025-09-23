#ifndef __GD_XDP_PROTO_PARSE_H__
#define __GD_XDP_PROTO_PARSE_H__

#include <stddef.h>
#include <linux/if_ether.h>
#include <linux/if_packet.h>
#include <linux/ip.h>
#include <linux/ipv6.h>
#include <linux/icmp.h>
#include <linux/icmpv6.h>
#include <linux/udp.h>
#include <linux/tcp.h>
#include <bpf/bpf_endian.h>

#ifdef __cplusplus
extern "C" {
#endif

struct gd_hdr_cursor {
	void *pos;
};

struct gd_vlan_hdr {
	__be16 h_vlan_TCI;
	__be16 h_vlan_encapsulated_proto;
};

struct gd_icmphdr_common {
	__u8 type;
	__u8 code;
	__sum16	cksum;
};

#ifndef VLAN_MAX_DEPTH
#define VLAN_MAX_DEPTH 2
#endif

#define VLAN_VID_MASK	0x0fff

struct gd_collect_vlans_t {
	__u16 id[VLAN_MAX_DEPTH];
};

static __always_inline int gd_proto_is_vlan(__u16 h_proto)
{
	return !!(h_proto == bpf_htons(ETH_P_8021Q) ||
		  h_proto == bpf_htons(ETH_P_8021AD));
}

static __always_inline int gd_parse_ethhdr_vlan(struct gd_hdr_cursor *nh,
					     void *data_end,
					     struct ethhdr **ethhdr,
					     struct gd_collect_vlans_t *vlans)
{
	struct ethhdr *eth = nh->pos;
	int hdrsize = sizeof(*eth);
	struct gd_vlan_hdr *vlh;
	__u16 h_proto;
	int i;

	if (nh->pos + hdrsize > data_end)
		return -1;

	nh->pos += hdrsize;
	*ethhdr = eth;
	vlh = nh->pos;
	h_proto = eth->h_proto;

	#pragma unroll
	for (i = 0; i < VLAN_MAX_DEPTH; i++) {
		if (!gd_proto_is_vlan(h_proto))
			break;

		if ((void *)(vlh + 1) > data_end)
			break;

		h_proto = vlh->h_vlan_encapsulated_proto;
		if (vlans)
			vlans->id[i] =
				(bpf_ntohs(vlh->h_vlan_TCI) & VLAN_VID_MASK);

		vlh++;
	}

	nh->pos = vlh;
	return h_proto;
}

static __always_inline int gd_parse_ethhdr(struct gd_hdr_cursor *nh,
					void *data_end,
					struct ethhdr **ethhdr)
{
	return gd_parse_ethhdr_vlan(nh, data_end, ethhdr, NULL);
}

static __always_inline int gd_parse_ip6hdr(struct gd_hdr_cursor *nh,
					void *data_end,
					struct ipv6hdr **ip6hdr)
{
	struct ipv6hdr *ip6h = nh->pos;

	if ((void *)(ip6h + 1) > data_end)
		return -1;

	nh->pos = ip6h + 1;
	*ip6hdr = ip6h;

	return ip6h->nexthdr;
}

static __always_inline int gd_parse_iphdr(struct gd_hdr_cursor *nh,
				       void *data_end,
				       struct iphdr **iphdr)
{
	struct iphdr *iph = nh->pos;
	int hdrsize;

	if ((void*)(iph + 1) > data_end)
		return -1;

	hdrsize = iph->ihl * 4;

	if (hdrsize < sizeof(*iph))
		return -1;

	if (nh->pos + hdrsize > data_end)
		return -1;

	nh->pos += hdrsize;
	*iphdr = iph;

	return iph->protocol;
}

static __always_inline int gd_parse_icmp6hdr(struct gd_hdr_cursor *nh,
					  void *data_end,
					  struct icmp6hdr **icmp6hdr)
{
	struct icmp6hdr *icmp6h = nh->pos;

	if ((void*)(icmp6h + 1) > data_end)
		return -1;

	nh->pos   = icmp6h + 1;
	*icmp6hdr = icmp6h;

	return icmp6h->icmp6_type;
}

static __always_inline int gd_parse_icmphdr(struct gd_hdr_cursor *nh,
					 void *data_end,
					 struct icmphdr **icmphdr)
{
	struct icmphdr *icmph = nh->pos;

	if ((void*)(icmph + 1) > data_end)
		return -1;

	nh->pos  = icmph + 1;
	*icmphdr = icmph;

	return icmph->type;
}

static __always_inline int gd_parse_icmphdr_common(struct gd_hdr_cursor *nh,
						void *data_end,
						struct gd_icmphdr_common **icmphdr)
{
	struct gd_icmphdr_common *h = nh->pos;

	if ((void*)(h + 1) > data_end)
		return -1;

	nh->pos  = h + 1;
	*icmphdr = h;

	return h->type;
}

static __always_inline int gd_parse_udphdr(struct gd_hdr_cursor *nh,
					void *data_end,
					struct udphdr **udphdr)
{
	int len;
	struct udphdr *h = nh->pos;

	if ((void*)(h + 1) > data_end)
		return -1;

	nh->pos  = h + 1;
	*udphdr = h;

	len = bpf_ntohs(h->len) - sizeof(struct udphdr);
	if (len < 0)
		return -1;

	return len;
}

static __always_inline int gd_parse_tcphdr(struct gd_hdr_cursor *nh,
					void *data_end,
					struct tcphdr **tcphdr)
{
	int len;
	struct tcphdr *h = nh->pos;

	if ((void*)(h + 1) > data_end)
		return -1;

	len = h->doff * 4;

	if(len < sizeof(*h))
		return -1;

	if (nh->pos + len > data_end)
		return -1;

	nh->pos += len;
	*tcphdr = h;

	return len;
}

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_PROTO_PARSE_H__
