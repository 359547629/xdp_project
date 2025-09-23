/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */

#include "gd_xdp_if.h"
#include "gd_xdp_api_def.h"
#include "gd_xdp_user.h"
#include <linux/if_packet.h>


int 
xdp_nic_get_max_queues(const char* ifname, nd_log_info_t *log)
{
	struct ethtool_channels channels = { .cmd = ETHTOOL_GCHANNELS };
	struct ifreq ifr = {};
	int fd, err, ret;

	fd = socket(AF_LOCAL, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (fd < 0)
		return -1;

	ifr.ifr_data = (void *)&channels;
	nd_strlcpy(ifr.ifr_name, ifname, IFNAMSIZ);
	err = ioctl(fd, SIOCETHTOOL, &ifr);
	if (err) {
        if (log) {
            nd_log_warn(log, "failed: ifname=%s, %d, %s", 
                ifname, errno, strerror(-err));
        }

        if (errno != EOPNOTSUPP) {
		    ret = -1;
		    goto out;
        }
	}

	if (err) {
		/* If the device says it has no channels, then all traffic
		 * is sent to a single stream, so max queues = 1.
		 */
		ret = 1;
	} else {
		/* Take the max of rx, tx, combined. Drivers return
		 * the number of channels in different ways.
		 */
		ret = nd_max(channels.max_rx, channels.max_tx);
		ret = nd_max(ret, (int)channels.max_combined);
	}

out:
	close(fd);
	return ret;
}

int ifgetringsize(const char *name, int *rx, int *tx)
{
    	int fd, ret;
    	struct ifreq ifr = {};
    	struct ethtool_ringparam ring = {0};

    	fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (fd < 0)
		return -1;

    	ring.cmd = ETHTOOL_GRINGPARAM;

	strncpy(ifr.ifr_name, name, sizeof(ifr.ifr_name) - 1);

    	ifr.ifr_data = (void*)&ring;

    	ret = ioctl(fd, SIOCETHTOOL, &ifr);
    	if (ret)
		goto end;

	*rx = ring.rx_pending;
	*tx = ring.tx_pending;

    	ret = 0;

end:
    	close(fd);
	return ret;
}

static unsigned char*
__get_mac_by_ifname(struct ifaddrs *iflist, char *ifname)
{
    struct ifaddrs *cur;

    for (cur = iflist; cur; cur = cur->ifa_next) {

        if (!cur->ifa_addr)
            continue;

        if (0 != strcmp((cur)->ifa_name, ifname))
            continue;

#ifdef __linux__
        if (cur->ifa_addr->sa_family == AF_PACKET) {
            return ((struct sockaddr_ll*)(cur->ifa_addr))->sll_addr;
        }
#else
        if (cur->ifa_addr->sa_family == AF_LINK) {
            return LLADDR((struct sockaddr_dl *)cur->ifa_addr);
        }
#endif
    }

    return NULL;
}

void
xdp_nic_free(struct gd_nic_info *nic)
{
    struct gd_nic_info *next;
    while (nic) {
        next = nic->next;
        free(nic);
        nic = next;
    }
}

struct gd_nic_info* 
xdp_nic_get(int (*find_cb)(struct ifaddrs *, void *, struct gd_nic_find_out *), 
    void *arg, nd_log_info_t *log)
{
    struct ifaddrs *iflist = NULL;
    struct gd_nic_info *lst, **p;
    struct ifaddrs *cur;
    unsigned char *mac;

    lst = NULL;
    p = &lst;

    if (0 != getifaddrs(&iflist)) {
        nd_log_err(log, "getifaddrs failed");
        return NULL;
    }

    for (cur = iflist; cur; cur = cur->ifa_next) {

        struct gd_nic_find_out out = {};

        if (!cur->ifa_addr)
            continue;

        if (cur->ifa_addr->sa_family != AF_INET)
            continue;

        out.qcnt = -1;
        if (find_cb && 0 != find_cb(cur, arg, &out))
            continue;

        *p = calloc(1, sizeof(struct gd_nic_info));
        if (NULL == *p)
            goto out;

        nd_strlcpy((*p)->if_name, cur->ifa_name, IFNAMSIZ);

        mac = __get_mac_by_ifname(iflist, cur->ifa_name);
        if (NULL == mac) {
            nd_log_err(log, "__get_mac_by_ifname failed, ifname=%s", 
                (*p)->if_name);
            goto out;
        }
        memcpy((*p)->mac_addr, mac, ETH_ALEN);

        if (0 != ifgetringsize((*p)->if_name, &(*p)->rx_ring_size, &(*p)->tx_ring_size)) {
            nd_log_err(log, "ifgetringsize failed, ifname=%s", 
                (*p)->if_name);
            //goto out;
            (*p)->rx_ring_size = (*p)->tx_ring_size = 1024;
        }

        (*p)->if_flag = cur->ifa_flags;
        
        memcpy(&(*p)->if_addr, (struct sockaddr_in *)cur->ifa_addr, 
            sizeof(struct sockaddr_in));
        
        (*p)->if_idx = if_nametoindex(cur->ifa_name);

        if (out.qcnt > 0) {
            /// 用户强制指定该nic的队列数
            nd_log_warn(log, "user forces qcnt: ifname=%s, qcnt=%d", 
                (*p)->if_name, out.qcnt);
                
            (*p)->max_que_cnt = out.qcnt;
        }
        else {
            (*p)->max_que_cnt = xdp_nic_get_max_queues(cur->ifa_name, log);
        }

        if ((*p)->max_que_cnt < 1)
            goto out;

        p = &((*p)->next);
    }

    freeifaddrs(iflist);
     return lst;

out:   
    freeifaddrs(iflist);
    xdp_nic_free(lst);
    return NULL;
}

struct gd_nic_info *
xdp_nic_find(struct gd_nic_info *nic_lst, int idx)
{
    struct gd_nic_info *cur;
    for (cur = nic_lst; cur; cur = cur->next) {
        if (cur->if_idx == idx)
            return cur;
    }
    return NULL;
}

void
xdp_nic_lst_dump(struct gd_nic_info *nic_lst, nd_log_info_t *log)
{
    nd_string_t str;
    struct gd_nic_info *cur;
    int i = 1;

    if (!nd_log_enable(log, ND_LOG_LV_DUMP) ||
        !nic_lst)
        return;

    nd_string_init2(&str, 1024);

    nd_string_append(&str, "nic_lst dump: \r\n", ND_STRING_NOLEN);

    for (cur = nic_lst; cur; cur = cur->next, i++) {
        nd_string_append_fmt(&str, 
            "nic-%d: if_name=%s, if_idx=%d, qcnt=%d, "
            "tx_ring_size=%d, rx_ring_size=%d, mac=", 
            i, cur->if_name, cur->if_idx, cur->max_que_cnt,
            cur->tx_ring_size, cur->rx_ring_size);

        nd_string_append_hex(&str, cur->mac_addr, ETH_ALEN);
        nd_string_append(&str, "\r\n", ND_STRING_NOLEN);
    }

    nd_log_dump(log, "%s", str.data);
    nd_string_release(&str);
}



