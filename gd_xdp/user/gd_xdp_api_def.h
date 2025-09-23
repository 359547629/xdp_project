#ifndef __GD_XDP_API_DEF_H__
#define __GD_XDP_API_DEF_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <sys/types.h>
#include <stdbool.h>
#include <sys/socket.h>
#include <netinet/in.h>

struct xsk_socket_info;
struct gd_xdp_s;
struct gd_xdp_xsk_group_ctx;

typedef struct gd_xdp_s* GD_HXDP;
typedef struct xsk_socket_info* GD_HSOCK;
struct gdxdp_umem;

typedef enum {
	exdp_flags_auto = 0,
	exdp_flags_skb,
	exdp_flags_native,
	exdp_flags_offload
}exdp_flags;

typedef enum {
	exdp_socket_type_tx = 0x0001,
	exdp_socket_type_rx = 0x0002,
}exdp_socket_type;

typedef enum {
	exdp_tx_flags_kick = 0x0001,
	exdp_txrx_flag_zero_copy = 0x0001 << 1,
}exdp_txrx_flag;

struct gd_xdp_log_config{
	/// @level 日志等级 0: 不写日志
	int	level;
	/// @opt: 日志写入方式 0: 不写日志  1: 控制台  2:文件 3: 控制台和文件
	int	opt;
	/// @fn： 日志文件名, 目录必须已存在
	const char *fn;
	/// @max_file_len: 指定日志文件最大大小(字节), 超出后将清空文件
	int	max_file_len;
};

struct gd_xdp_umem_config{
	/// 为2的N次幂，且为8的倍数
	int frame_len;
	int tx_num_frames;
	int rx_num_frames;
	int fill_size;
	int comp_size;
	int frame_headroom;
	int flags;
};

struct gd_xdp_xsk_config
{
	/// tx(umem cq): 均需为2的N次幂，且为8的倍数
	int xsk_tx_ring_size;
	/// rx(umem fq): 均需为2的N次幂，且为8的倍数
	int xsk_rx_ring_size;
	/* @xsk_bind_flags: 
	   参见<linux/if_xdp.h>: line 16
	   XDP_COPY		(1 << 1)
	   XDP_ZEROCOPY	(1 << 2)
	   XDP_USE_NEED_WAKEUP (1 << 3)
	*/
	uint16_t xsk_bind_flags;
};

struct gd_xdp_config{
	/// 
	/* @xdp_flags: 
	   参见<linux/if_xdp.h>: line 1186
	   XDP_FLAGS_UPDATE_IF_NOEXIST	(1U << 0)
	   XDP_FLAGS_SKB_MODE		(1U << 1)
	   XDP_FLAGS_DRV_MODE		(1U << 2)
	   XDP_FLAGS_HW_MODE		(1U << 3)
	   XDP_FLAGS_REPLACE		(1U << 4)
	*/
	uint32_t xdp_flags;
	
	struct gd_xdp_log_config log_cfg;
	struct gd_xdp_umem_config umem_cfg;
	
	/// 发送时是否计算udp校验和
	int udp_tx_chksum;
	int total_group_item_cnt;
};

struct gd_xdp_load_param
{
	/// eg: /eth0/eth1/.../ethN/
	const char *if_name_lst;
	const char *bpf_fn;
	const char *route_fn;
};

struct gd_xdp_xsk_create_param
{
	const char *if_name;
	int qid;
	exdp_socket_type type;
	int udp_bind_port;
};

struct gd_xdp_xsk_group_create_param
{
	const char *if_name;
	int udp_bind_port;
	int group_num;
};

struct gd_xdp_xsk_link
{
	GD_HSOCK s;
	struct gd_xdp_xsk_link *next;
	void *udata;
};

struct gd_xdp_xsk_group
{
	struct gd_xdp_xsk_link *lst;
	int idx;
	GD_HSOCK tx;
};


struct gd_xdp_addr
{
    struct sockaddr_in *src;
	struct sockaddr_in *dst;
	unsigned char *smac;
	unsigned char *dmac;
};

struct gd_xdp_msg
{
	uint64_t frame;
	/// 若copy模式，则用户需为@data分配内存
	void *data;
	/// @size: tx: 数据长度  rx: 缓冲区大小
	int size;
	/// @comp_len: tx: 未使用  rx: 接受数据长度
	int comp_len;
	struct sockaddr_in peer_addr;
	struct sockaddr_in local_addr;
};

struct gd_xdp_msg_vec
{
	struct gd_xdp_msg *msg;
	int cnt;
	int comp_cnt;
};

#define GD_DEF_MSG_VEC(def_name, n)	\
		struct gd_xdp_msg __xdp_msg__[n];\
		struct gd_xdp_msg_vec def_name = {.msg = __xdp_msg__, .cnt = n, .comp_cnt = 0}


#include <net/if.h>
#include <netinet/if_ether.h>

struct gdxdp_nic_umem;
struct gd_nic_info
{
    int rxq_cnt;
    int txq_cnt;
	int tx_ring_size;
	int rx_ring_size;
    int if_idx;
    int max_que_cnt;
    int if_flag;
    char if_name[IFNAMSIZ];
    unsigned char mac_addr[ETH_ALEN];
    struct sockaddr_in if_addr;
    struct gd_nic_info *next;

	struct gdxdp_nic_umem *nic_umem;
	
    struct {
        unsigned link_attached:1;
    }bitset;
};

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_API_DEF_H__
