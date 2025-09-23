#include "gd_eth_packet.h"
#include "common/checksum.h"

#define IP_XDP_TTL 64
#define IP_DF 0x4000
#define IP_VIT ((4 << 12) | (5 << 8) | (0 & 0xff))

typedef unsigned char u8;

static void 
xdp_checksum_half(struct iphdr *iph)
{
#define IP_HALF_SUM (ntohs(IP_VIT) +                           \
		     ntohs((IP_XDP_TTL << 8) + IPPROTO_UDP) + \
		     ntohs(IP_DF));
	nd_uint32_t sum;
	nd_uint16_t *p;

	sum = IP_HALF_SUM;

	sum += iph->tot_len;

	p = (nd_uint16_t *)&iph->saddr;

	sum += *p++;
	sum += *p++;
	sum += *p++;
	sum += *p;

	sum = (sum & 0xFFFF) + (sum >> 16);
	sum += sum >> 16;

	iph->check = (nd_uint16_t)~sum;
}

static void 
iph_build(struct iphdr *iph, nd_uint32_t size, nd_uint32_t saddr, nd_uint32_t daddr)
{
	/* ip */
	// version, ihl, tos
	*((nd_uint16_t *)iph) = htons(IP_VIT);

	iph->tot_len  = htons(sizeof(*iph) + size);
	iph->id       = 0;
	iph->frag_off = htons(IP_DF);
	iph->ttl      = IP_XDP_TTL;
	iph->protocol = IPPROTO_UDP;
	iph->saddr    = saddr;
	iph->daddr    = daddr;

	xdp_checksum_half(iph);
}

static void 
udp_build(struct udphdr *udp, nd_uint32_t size, nd_uint16_t sport, nd_uint16_t dport,
	nd_uint32_t saddr, nd_uint32_t daddr, int chksum)
{
	nd_uint16_t udp_len;

	udp_len = sizeof(*udp) + size;

	udp->source = sport;
	udp->dest = dport;
	udp->len = htons(udp_len);

	udp->check = 0;

	/// 开启了发送端校验和计算
	if (chksum)
		udp->check = udp_checksum(udp, saddr, daddr, udp_len);
}

static void 
copy_eth(unsigned char *dst, unsigned char *src)
{
	nd_uint32_t *d1 = (nd_uint32_t *)dst;
	nd_uint32_t *s1 = (nd_uint32_t *)src;
	nd_uint16_t *d2 = (nd_uint16_t *)(dst + sizeof(nd_uint32_t));
	nd_uint16_t *s2 = (nd_uint16_t *)(src + sizeof(nd_uint32_t));

	*d1 = *s1;
	*d2 = *s2;
}

static void 
eth_build(struct ethhdr *eth,
		      unsigned char *smac, unsigned char *dmac)
{
	/* eth */
	copy_eth(eth->h_source, smac);
	copy_eth(eth->h_dest, dmac);

	eth->h_proto = htons(ETH_P_IP);
}

void*
xdp_packet_udp(struct sockaddr_in *src, int sport, struct sockaddr_in *dst, 
                      const unsigned char *smac, const unsigned char *dmac,
                      char *buff, nd_uint32_t size, int chksum)
{
	struct ethhdr *eth;
	struct iphdr  *iph;
    struct udphdr *udp;


	eth = (void *)buff;
	iph = (void *)(eth + 1);
	udp = (void *)(iph + 1);

	eth_build(eth, (unsigned char*)smac, (unsigned char*)dmac);
	iph_build(iph, sizeof(*udp) + size, src->sin_addr.s_addr,
		  dst->sin_addr.s_addr);
	udp_build(udp, size, sport, dst->sin_port, src->sin_addr.s_addr, 
		dst->sin_addr.s_addr, chksum);

	return udp + 1;
}

int 
xdp_packet_udp_payload(struct sockaddr_in *src, int sport, struct sockaddr_in *dst, 
                      const unsigned char *smac, const unsigned char *dmac, 
                      char *buff, char *payload, nd_uint32_t size, int chksum)
{
	char *p;

	p = xdp_packet_udp(src, sport, dst, smac, dmac, buff, size, chksum);
	memcpy(p, payload, size);
	return size + GD_XDP_TX_HEAD;
}