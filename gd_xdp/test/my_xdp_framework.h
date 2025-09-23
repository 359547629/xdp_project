#ifndef __MY_XDP_FRAMEWORK_H__
#define __MY_XDP_FRAMEWORK_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "test_common_inc.h"
#include "../user/gd_xdp_api.h"
#include "../user/nd_core/nd_core.h"
#include "../user/nd_core/nd_file.h"

#define MY_UDP_PORT_SIZE    256

typedef struct my_nic_s{
    char if_name[IFNAMSIZ];
    int qcnt;
    struct my_nic_s *next;
}my_nic_t;

typedef struct my_socket_s{
    GD_HSOCK s;
    struct my_socket_s *next;
    struct sockaddr_in local_addr;
}my_socket_t;

struct my_xdp_context_s;

typedef struct my_thread_s{
    pthread_t th;
	int tid;
    /// 
    int qid;
    struct my_xdp_context_s *ctx;
    my_nic_t *nic;
    my_socket_t *sks;
    int sks_cnt;

    void *udata;
    struct my_thread_s *next;

    struct {
        nd_uint64_t pkts;
    }stats;
}my_thread_t;

typedef struct my_xdp_context_s{
    GD_HXDP xdp;
    /// config
    struct gd_xdp_config xdp_cfg;
    struct gd_xdp_load_param load_param;
    struct gd_xdp_xsk_config xsk_cfg;

    /// nic
    my_nic_t *nics;
    int nics_cnt;

    /// thread
    my_thread_t *ths;
    int ins_cnt;

    /// config
    int busy_poll;
    int udp_bind_port;
    /// 1: 每张网卡一个线程  0: 每个队列一个线程
    int per_nic_per_thread;
    

    nd_kvlist_t *kv;
    /// 
    const char *cfg_fn;

    /// 
    void (*signal_cb)(int signal);
    void (*thread_fun_cb)(my_thread_t *t);

    unsigned is_svr:1;
}my_xdp_context_t;

int
my_main(my_xdp_context_t *ctx, int argc, char **argv);

#ifdef __cplusplus
}
#endif
#endif /// __MY_XDP_FRAMEWORK_H__
