/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */
#include "gd_xdp_user.h"
#include "../kern/gd_xdp_kern_user_def.h"
#include "../kern/gd_xdp_proto_parse.h"
#include "gd_xdp_api_def.h"
#include "gd_xdp_if.h"
#include "gd_xdp_xsk.h"
#include "gd_xdp_tx.h"
#include "gd_xdp_rx.h"
#include "gd_xdp_route.h"
#include "gd_xdp_umem.h"

static int
__check_config(gd_xdp_t *xdp)
{
    /// umem config
    if (0 == xdp->cfg.umem_cfg.frame_len) 
        xdp->cfg.umem_cfg.frame_len = 2048;

    if (0 == xdp->cfg.umem_cfg.fill_size)
        xdp->cfg.umem_cfg.fill_size = 4096;

    if (0 == xdp->cfg.umem_cfg.comp_size)
        xdp->cfg.umem_cfg.comp_size = 4096;

    if (0 == xdp->cfg.umem_cfg.rx_num_frames)
        xdp->cfg.umem_cfg.rx_num_frames = 4096;

    if (0 == xdp->cfg.umem_cfg.tx_num_frames)
        xdp->cfg.umem_cfg.tx_num_frames = 4096;

    if (0 == xdp->cfg.total_group_item_cnt)
        xdp->cfg.total_group_item_cnt = 1;

    return 0;
}

static void
__init_log(gd_xdp_t *xdp)
{
	nd_log_info_t *log;

    if (xdp->cfg.log_cfg.level == 0 
        || xdp->cfg.log_cfg.opt == 0)
        return;

    log = calloc(1, sizeof(*log));

	log->config.level = xdp->cfg.log_cfg.level;
	log->config.opt = xdp->cfg.log_cfg.opt;
	log->config.max_len = xdp->cfg.log_cfg.max_file_len;
	
    if (log->config.max_len < 1)
        log->config.max_len = 5*1024*1024;

    if (xdp->cfg.log_cfg.fn)
    	nd_strlcpy(log->config.fn, xdp->cfg.log_cfg.fn, sizeof(log->config.fn));

    nd_log_init(log);

    xdp->log = log;

	nd_log_debug(xdp->log, "gd_xdp_log init");
}

gd_xdp_t *
gd_xdp_create(struct gd_xdp_config *cfg)
{
    gd_xdp_t *xdp;
    struct rlimit rlim = {RLIM_INFINITY, RLIM_INFINITY};

    xdp = calloc(1, sizeof(gd_xdp_t));
    if (!xdp)
        return NULL;

    nd_mutex_init(&xdp->xsksmap_lock);

    memcpy(&xdp->cfg, cfg, sizeof(xdp->cfg));

    xdp->filter_map_fd = -1;
    xdp->xsks_map_fd = -1;

    __init_log(xdp);

    if (0 != setrlimit(RLIMIT_MEMLOCK, &rlim)) {
        nd_log_err(xdp->log, "setrlimit() failed");
        goto out;
    }

    if (0 != __check_config(xdp)) {
        nd_log_err(xdp->log, "__check_config() failed");
        goto out;
    }

    return xdp;

out:
    gd_xdp_close(xdp);
    return NULL;
}

void 
gd_xdp_close(gd_xdp_t *xdp)
{
    if (xdp) {
        gd_xdp_unload_program(xdp);
            
        if (xdp->log) {
            nd_log_uninit(xdp->log);
            free(xdp->log);
        }

        nd_mutex_destroy(&xdp->xsksmap_lock);
        free(xdp);
    }
}

static void
__cleanup_map(int map_fd)
{
    /// 关闭bpf_obj时会自动销毁map， do nothing
}

static int
__find_map_fd(struct bpf_object *bpf_obj, const char* map_name)
{
    struct bpf_map *map;

    map = bpf_object__find_map_by_name(bpf_obj, map_name);
    if (!map) {
        return -1;
    }

    return bpf_map__fd(map);
}

void
gd_xdp_unload_program(gd_xdp_t *xdp)
{
    struct gd_nic_info *nic;

    for (nic = xdp->nic_lst; nic; nic = nic->next) {
        if (nic->bitset.link_attached) {
            bpf_set_link_xdp_fd(nic->if_idx, -1, xdp->cfg.xdp_flags);
            nic->bitset.link_attached = 0;
        }
        if (nic->nic_umem)
            gdxdp_umem_destroy(nic->nic_umem);
    }

    __cleanup_map(xdp->xsks_map_fd);
    __cleanup_map(xdp->filter_map_fd);

    if (xdp->route)
        gd_route_destroy(xdp->route);

    if (xdp->nic_lst)
        xdp_nic_free(xdp->nic_lst);   

    if (xdp->bpf_obj)
        bpf_object__close(xdp->bpf_obj);
}

static int
__nic_find(struct ifaddrs *ifaddr, void *arg, struct gd_nic_find_out *out)
{
    char *find;
    char buf[IFNAMSIZ + 4];
    char qcnt[8];
    int i;
    nd_string_t *str = (nd_string_t *)arg;

    nd_snprintf(buf, sizeof(buf) - 1, "/%s/", ifaddr->ifa_name);
    buf[sizeof(buf) - 1] = 0;
    
    if (strstr(str->data, buf))
        return 0;

    if (!out)
        return -1;

    /// 用户指定了队列数：某些网卡(比如: 虚拟机的vmxnet3)不支持获取队列数,
    ///                  因此，可由用户指定该网卡队列数量
    /// 格式: /eth0/eth1:4/eth2/
    nd_snprintf(buf, sizeof(buf) - 1, "/%s:", ifaddr->ifa_name);
    buf[sizeof(buf) - 1] = 0;

    find = strstr(str->data, buf);
    if (!find)
        return -1;

    find += strlen(buf);
    for (i = 0; i < sizeof(qcnt) - 1; i++) {
        if (!find[i] || find[i] == '/' || find[i] == ':')
            break;

        qcnt[i] = find[i];
    }

    if (i == 0)
        return -1;

    qcnt[i] = 0;

    out->qcnt = atoi(qcnt);
    return 0;
}

static int
__init_route(gd_xdp_t *xdp, const char *route_fn)
{
    struct gd_nic_info *nic;

    xdp->route = gd_route_create();
    if (!xdp->route)
        return -1;
    
    /// 从配置文件读取路由表
    if (route_fn && route_fn[0]) {
        if (0 != gd_route_read_from_file(xdp->route, route_fn))
            return -1;
    } 

    /// 将本地[ip, mac]加入route表
    for (nic = xdp->nic_lst; nic; nic = nic->next) {
        gd_route_add(xdp->route, nic->if_addr.sin_addr.s_addr, 
                    nic->mac_addr);
    }

    /// route全局初始化完成后，无增删改操作，故无需加锁

    return 0;
}

static int 
__xdp_link_attach(gd_xdp_t *xdp, struct gd_nic_info *nic, int prog_fd, __u32 xdp_flags)
{
	int err;

	err = bpf_set_link_xdp_fd(nic->if_idx, prog_fd, xdp_flags);
	if (err == -EEXIST && !(xdp_flags & XDP_FLAGS_UPDATE_IF_NOEXIST)) {
		__u32 old_flags = xdp_flags;

		xdp_flags &= ~XDP_FLAGS_MODES;

		xdp_flags |= 
            (old_flags & XDP_FLAGS_SKB_MODE) ? XDP_FLAGS_DRV_MODE : XDP_FLAGS_SKB_MODE;

		err = bpf_set_link_xdp_fd(nic->if_idx, -1, xdp_flags);

		if (!err)
			err = bpf_set_link_xdp_fd(nic->if_idx, prog_fd, old_flags);
	}

	if (err < 0) {
        nd_log_err(xdp->log, 
            "failed! if_idx=%d, if_name=%s, xdp_flags=%u, err=%s",
            nic->if_idx, nic->if_name, xdp_flags, strerror(-err));

		switch (-err) {
		case EBUSY:
		case EEXIST:
			nd_log_err(xdp->log, "XDP already loaded on device, "
				"use [xdp_flags &= ~XDP_FLAGS_UPDATE_IF_NOEXIST] to replace");
			break;
		case EOPNOTSUPP:
			nd_log_err(xdp->log, "Native-XDP not supported, "
				"use [exdp_flags_auto] or [exdp_flags_skb]");
			break;
		default:
			break;
		}

		return -1;
	}

    nd_log_debug(xdp->log, "ok! if_name=%s, prog_fd=%d, xdp_flags=%u",
            nic->if_name, prog_fd, xdp_flags);

	return 0;
}

int 
gd_xdp_load_program(gd_xdp_t *xdp, struct gd_xdp_load_param *bp)
{
    struct gd_nic_info *nic;
    struct bpf_prog_load_attr prog_load_attr = {
        .prog_type = BPF_PROG_TYPE_XDP,
    };
    int prog_fd, r;
    nd_string_t str;

    nd_string_init2(&str, 256);

    if (!bp->if_name_lst || !bp->bpf_fn) {
        nd_log_err(xdp->log, "invalid gd_xdp_load_param: "
            "[if_name_lst] or [bpf_fn]");
        goto out;
    }

    /// 先获取nic信息，以便可将本地[ip, mac]加入route表
    if (bp->if_name_lst[0] != '/')
        nd_string_append_chr(&str, '/');
    
    nd_string_append(&str, bp->if_name_lst, ND_STRING_NOLEN);

    if (str.data[str.len - 1] != '/')
        nd_string_append_chr(&str, '/');

    xdp->nic_lst = xdp_nic_get(__nic_find, (void *)&str, xdp->log);
    if (!xdp->nic_lst) {
        nd_log_err(xdp->log, "xdp_nic_get() failed");
        goto out;
    }

    xdp_nic_lst_dump(xdp->nic_lst, xdp->log);

    /// 创建umem
    for (nic = xdp->nic_lst; nic; nic = nic->next) {
        nic->nic_umem = gdxdp_umem_create(xdp, nic, &xdp->cfg.umem_cfg);
        if (!nic->nic_umem) {
            nd_log_err(xdp->log, "gdxdp_umem_create() failed");
            goto out;
        }
    }

    /// 获取route表
    if (0 != __init_route(xdp, bp->route_fn)) {
        nd_log_err(xdp->log, "__init_route() failed");
        goto out;
    }

    gd_route_dump(xdp->route, xdp->log);

    /// 加载bpf
    prog_load_attr.file = bp->bpf_fn;

    if (bpf_prog_load_xattr(&prog_load_attr, &xdp->bpf_obj, &prog_fd)) {
        nd_log_err(xdp->log, "bpf_prog_load_xattr() failed");
        goto out;
    }

    nd_log_debug(xdp->log, "bpf_prog_load_xattr() ok");

    if (prog_fd < 0) {
        nd_log_err(xdp->log, "bpf_prog_load_xattr() failed, prog_fd < 0");
        goto out;
    }

    /// 将bpf attach到指定网卡
    for (nic = xdp->nic_lst; nic; nic = nic->next) {
        r = __xdp_link_attach(xdp, nic, prog_fd, xdp->cfg.xdp_flags);
        /// 目前，只要有一张网卡绑定出错，则返回失败
        /// TODO: 或许可以考虑忽略？
        if (r < 0) {
            nd_log_err(xdp->log, "__xdp_link_attach() failed");
            goto out;
        }

        nic->bitset.link_attached = 1;

        /// TODO: 获取xdp实际attch模式(skb or native or offload)
    }

    /// 查找相关map
    xdp->xsks_map_fd = __find_map_fd(xdp->bpf_obj, "xsks_map");
    if (xdp->xsks_map_fd < 0) {
        nd_log_err(xdp->log, "__find_map_fd(xsks_map) failed");
        goto out;
    }

    xdp->filter_map_fd = __find_map_fd(xdp->bpf_obj, "xdp_filter_map");
    if (xdp->filter_map_fd < 0) {
        nd_log_err(xdp->log, "__find_map_fd(xdp_filter_map) failed");
        goto out;
    }

    nd_string_release(&str);
    return 0;

out:
    nd_string_release(&str);

    return -1;
}

static int 
__xsks_map_add(gd_xdp_t *xdp, struct xsk_socket_info *xsk)
{
    struct gd_xdp_filter_key fi;
    struct gd_xdp_filter_val fv;
    int fd = xsk_socket__fd(xsk->xsk);
    int key;

    nd_mutex_lock(&xdp->xsksmap_lock);

    key = xdp->xsksmap_key++;

    /// 添加过滤规则
    fi.bind_port = xsk->udp_bind_port;
    fi.__pad = xsk->qid;

    fv.xsk_key_offset = key;
    fv.group_num = 0;
    fv.group_size = 0;
    fv.__pad = 0;

    if (bpf_map_update_elem(xdp->filter_map_fd, &fi, &fv, 0)) {
        nd_log_err(xdp->log, "bpf_map_update_elem(filter_map_fd) failed, "
            "xsk=%p, if_idx=%d, qid=%d, key=%d, udp_bind_port=%d",
            xsk, xsk->nic->if_idx, xsk->qid, key, 
            xsk->udp_bind_port);
        goto out;
    }

    xsk->in_filter_map = 1;
    
    nd_log_debug(xdp->log, "bpf_map_update_elem(filter_map_fd=%d) ok, "
            "xsk=%p, if_idx=%d, qid=%d, key=%d, udp_bind_port=%d",
            xdp->filter_map_fd,
            xsk, xsk->nic->if_idx, xsk->qid, key, 
            xsk->udp_bind_port);

    /// 添加xsk socket
    if (bpf_map_update_elem(xdp->xsks_map_fd, &key, &fd, 0)) {
        nd_log_err(xdp->log, "bpf_map_update_elem(xsks_map) failed, "
            "xsk=%p, if_idx=%d, qid=%d, key=%d, udp_bind_port=%d",
            xsk, xsk->nic->if_idx, xsk->qid, key, 
            xsk->udp_bind_port);
        goto out;
    }
    
    nd_log_debug(xdp->log, "bpf_map_update_elem(xsks_map_fd=%d) ok, "
            "xsk=%p, if_idx=%d, qid=%d, key=%d, udp_bind_port=%d",
            xdp->xsks_map_fd,
            xsk, xsk->nic->if_idx, xsk->qid, key, 
            xsk->udp_bind_port);

    xsk->in_xsks_map = 1;
    xsk->xsksmap_key = key;
    nd_mutex_unlock(&xdp->xsksmap_lock);

    return 0;

out:
    nd_mutex_unlock(&xdp->xsksmap_lock);
    return -1;
}

static void 
__xsks_map_del(gd_xdp_t *xdp, struct xsk_socket_info *xsk)
{
    struct gd_xdp_filter_key fi;

    fi.bind_port = xsk->udp_bind_port;
    fi.__pad = 0;

    nd_mutex_lock(&xdp->xsksmap_lock);
    if (xsk->in_filter_map) {
        bpf_map_delete_elem(xdp->filter_map_fd, &fi);
        xsk->in_filter_map = 0;
    }

    if (xsk->in_xsks_map) {
        bpf_map_delete_elem(xdp->xsks_map_fd, &xsk->xsksmap_key);
        xsk->in_xsks_map = 0;
    }
    nd_mutex_unlock(&xdp->xsksmap_lock);
}

struct xsk_socket_info *
gd_xdp_socket_create(gd_xdp_t *xdp, struct gd_xdp_xsk_create_param *param, 
    struct gd_xdp_xsk_config *gd_xsk_cfg)
{
    struct xsk_socket_info *xsk;
    struct gd_nic_info *nic;
    int if_idx;
    bool rx, tx;

    tx = (param->type & exdp_socket_type_tx);
    rx = (param->type & exdp_socket_type_rx);

    /// rx必须指定udp绑定端口
    /// tx也需指定，因要填写udp dest_port
    if ((nd_uint16_t)param->udp_bind_port  == 0) {
        nd_log_err(xdp->log, "invalid param: udp_bind_port=0, "
            "if_name=%s, qid=%d",
            param->if_name, param->qid);
        return NULL;
    }

    if_idx = if_nametoindex(param->if_name);
    if (if_idx < 0) {
        nd_log_err(xdp->log, "if_nametoindex() failed, if_name=%s, qid=%d",
            param->if_name, param->qid);
        return NULL;
    }

    /// 获取对应的nic信息
    nic = xdp_nic_find(xdp->nic_lst, if_idx);
    if (!nic) {
        nd_log_err(xdp->log, 
            "xdp_nic_find() failed, if_name=%s, if_idx=%d, qid=%d",
            param->if_name, if_idx, param->qid);
        return NULL;
    }

    /// 在指定nic，指定qid上创建xdp socket
    xsk = xdp_xsk_create(xdp, nic, param->qid, rx, tx, gd_xsk_cfg);
    if (!xsk) {
        nd_log_err(xdp->log, 
            "xdp_xsk_create() failed, if_name=%s, qid=%d",
            param->if_name, param->qid);
        return NULL;
    }

    xsk->udp_bind_port = param->udp_bind_port;

    if (rx) {
        /// 若开启rx， 则将该socket 添加到xsk map，并添加过滤规则
        if ( 0 != __xsks_map_add(xdp, xsk)) {
            nd_log_err(xdp->log, 
                "__xsks_map_add() failed, if_name=%s, qid=%d, xsk=%p",
                param->if_name, param->qid, xsk);
            goto out;
        }
    }

    nd_log_debug(xdp->log, "ok! fd=%d, udp_bind_port=%d, "
            "if_name=%s, qid=%d",
            xsk_socket__fd(xsk->xsk),
            param->udp_bind_port, 
            param->if_name, 
            param->qid);
    
    return xsk;
out:
    gd_xdp_socket_destroy(xsk);
    return NULL;
}

void
gd_xdp_socket_destroy(struct xsk_socket_info *xsk)
{
    __xsks_map_del(xsk->xdp, xsk);
    xdp_xsk_destroy(xsk);
}

int
gd_xdp_socket_get_local_addr(struct xsk_socket_info *xsk, struct sockaddr_in *addr)
{
    memcpy(addr, &xsk->nic->if_addr, sizeof(struct sockaddr_in));
    addr->sin_port = nd_htons(0);
    return 0;
}



