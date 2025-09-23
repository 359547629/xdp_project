#include <linux/bpf.h>
#include <linux/in.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>
#include "gd_xdp_proto_parse.h"
#include "gd_xdp_kern_user_def.h"


#ifdef GD_LOG_ON
	#pragma message("--- GD_LOG_ON ---")
	#define gd_bpf_printk bpf_printk
#else
	#define gd_bpf_printk(fmt, ...)
#endif

struct bpf_map_def SEC("maps") xsks_map = {
	.type = BPF_MAP_TYPE_XSKMAP,
	.key_size = sizeof(int),
	.value_size = sizeof(int),
	.max_entries = 1024,
};

struct bpf_map_def SEC("maps") xdp_filter_map = {
	.type = BPF_MAP_TYPE_HASH,
	.key_size = sizeof(struct gd_xdp_filter_key),
	.value_size = sizeof(struct gd_xdp_filter_val),
	.max_entries = 1024,
};

static int 
__hash(__u32 ip, __u16 port)
{
	return (ip >> 16) + (ip & 0xffff) + port;
}

SEC("gd_xdp_sock")
int gd_xdp_sock_prog(struct xdp_md *ctx)
{
    int eth_type, ip_type, xsk_key;
	int hash;
	__u16 udp_dest_port;
	__u32 src_ip, src_port;
	struct ethhdr *eth;
	struct iphdr *iphdr;
	struct udphdr *udphdr;
    void *data = (void *)(long)ctx->data;
	void *data_end = (void *)(long)ctx->data_end;	
	struct gd_hdr_cursor nh = { .pos = data };
	struct gd_xdp_filter_key fk;
	struct gd_xdp_filter_val *fv;

	/// 1. 校验frame合法性
    eth_type = gd_parse_ethhdr(&nh, data_end, &eth);

	if (eth_type != bpf_htons(ETH_P_IP))
        return XDP_PASS;

    ip_type = gd_parse_iphdr(&nh, data_end, &iphdr);

	/// 只处理udp协议
    if (ip_type != IPPROTO_UDP)
        return XDP_PASS;

    if (gd_parse_udphdr(&nh, data_end, &udphdr) < 0)
		return XDP_PASS;


    udp_dest_port = bpf_ntohs(udphdr->dest);
    
	/// bpf_printk 最多不超过三个参数
    gd_bpf_printk("[GD_BPF_DEBUG] xdp_filter_map key: "
		"if_idx=%d, qid=%d, udp_dest_port=%u", 
		ctx->ingress_ifindex,
        ctx->rx_queue_index,
	    udp_dest_port);
    
	/// 查找过滤规则
	fk.bind_port = udp_dest_port;
	fk.__pad = -1;
    fv = (struct gd_xdp_filter_val *)bpf_map_lookup_elem(&xdp_filter_map, &fk);
    if (!fv) {
		fk.__pad = (__u16)ctx->rx_queue_index;
		fv = (struct gd_xdp_filter_val *)bpf_map_lookup_elem(&xdp_filter_map, &fk);
		if (!fv)
        	return XDP_PASS;

		xsk_key = fv->xsk_key_offset;
		gd_bpf_printk("[GD_BPF_DEBUG] , fv->group_num=0, xsk_key=%d", xsk_key);
		return bpf_redirect_map(&xsks_map, xsk_key, XDP_PASS);
    }
    

	if (fv->group_num) {
		src_ip = bpf_ntohl(iphdr->saddr);
		src_port = bpf_ntohs(udphdr->source);
		hash = __hash(src_ip, src_port);
		/// 需转成unsigned int， 否则编译失败
		xsk_key = (unsigned int)hash % fv->group_num;
		xsk_key = fv->xsk_key_offset + xsk_key * fv->group_size + ctx->rx_queue_index;

		gd_bpf_printk("[GD_BPF_DEBUG] , fv->group_num=%d, source=%d, xsk_key=%d", fv->group_num, src_port, xsk_key);
	}
	else {
		return XDP_PASS;	
	}
	

	/// 重定向到指定xdp socket
    return bpf_redirect_map(&xsks_map, xsk_key, XDP_PASS);
}

char _license[] SEC("license") = "GPL";
