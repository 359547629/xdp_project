/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/16
 * Note:		
 *
 */
#include "my_xdp_framework.h"
#include "test_common_inc.h"
#include "my_tools.h"

static int
__parse_kvlist(my_xdp_context_t *ctx)
{
    const char *s;

    /// xdp_cfg: commen
    ctx->xdp_cfg.udp_tx_chksum = nd_kvlist_get_u32(ctx->kv, "xdp.udp_tx_chksum", 0);
    ctx->xdp_cfg.xdp_flags = nd_kvlist_get_u32(ctx->kv, "xdp.xdp_flags", 0);

    /// xdp_cfg->umem
    ctx->xdp_cfg.umem_cfg.frame_len = nd_kvlist_get_u32(ctx->kv, "xdp.umem.frame_len", 0);
    ctx->xdp_cfg.umem_cfg.rx_num_frames = nd_kvlist_get_u32(ctx->kv, "xdp.umem.rx_num_frames", 0);
    ctx->xdp_cfg.umem_cfg.tx_num_frames = nd_kvlist_get_u32(ctx->kv, "xdp.umem.tx_num_frames", 0);
    ctx->xdp_cfg.umem_cfg.fill_size = nd_kvlist_get_u32(ctx->kv, "xdp.umem.fill_size", 0);
    ctx->xdp_cfg.umem_cfg.comp_size = nd_kvlist_get_u32(ctx->kv, "xdp.umem.comp_size", 0);
    ctx->xdp_cfg.umem_cfg.frame_headroom = nd_kvlist_get_u32(ctx->kv, "xdp.umem.frame_headroom", 0);
    ctx->xdp_cfg.umem_cfg.flags = nd_kvlist_get_u32(ctx->kv, "xdp.umem.flags", 0);

    /// xdp_cfg->xsk
    ctx->xsk_cfg.xsk_bind_flags = nd_kvlist_get_u32(ctx->kv, "xdp.xsk.xsk_bind_flags", 0);
    ctx->xsk_cfg.xsk_rx_ring_size = nd_kvlist_get_u32(ctx->kv, "xdp.xsk.xsk_rx_ring_size", 0);
    ctx->xsk_cfg.xsk_tx_ring_size = nd_kvlist_get_u32(ctx->kv, "xdp.xsk.xsk_tx_ring_size", 0);
    
    /// xdp.load_param
    ctx->load_param.bpf_fn = nd_kvlist_get(ctx->kv, "xdp.load.bpf_fn", "./gd_xdp_kern.o");
    ctx->load_param.if_name_lst = nd_kvlist_get(ctx->kv, "xdp.load.if_name_lst", NULL);
    if (!ctx->load_param.if_name_lst ||
    	ctx->load_param.if_name_lst[0] == 0) {
        my_log("invalid param: if_name_lst");
        return -1;
    }

    ctx->load_param.route_fn = nd_kvlist_get(ctx->kv, "xdp.load.route_fn", "");

    /// xdp_cfg->log
    ctx->xdp_cfg.log_cfg.fn = nd_kvlist_get(ctx->kv, "xdp.log.log_fn", NULL);
    s = nd_kvlist_get(ctx->kv, "xdp.log.log_level", "");
    ctx->xdp_cfg.log_cfg.level = nd_log_str_to_level(s);
    ctx->xdp_cfg.log_cfg.max_file_len = nd_kvlist_get_u32(ctx->kv, "xdp.log.log_file_len", 0);
    ctx->xdp_cfg.log_cfg.opt = nd_kvlist_get_u32(ctx->kv, "xdp.log.log_opt", 0);

    /// other
    ctx->busy_poll = nd_kvlist_get_u32(ctx->kv, "busy_poll", 0);
    ctx->per_nic_per_thread = nd_kvlist_get_u32(ctx->kv, "per_nic_per_thread", 1);
    ctx->udp_bind_port = nd_kvlist_get_u32(ctx->kv, "udp_bind_port", 5678);

    return 0;
}

static int
__parse_file(my_xdp_context_t *ctx, const char *fn)
{
    ND_FILE fd = ND_INVALID_FILE;
    char buf[4096];
    size_t len = sizeof(buf);

    fd = open(fn, O_RDONLY, 0640);
    if (fd == ND_INVALID_FILE)
        goto out;

    if (0 != nd_file_read(fd, buf, sizeof(buf), &len))
        goto out;

    ctx->kv = nd_kvlist_create(0);
    if (!ctx->kv)
        goto out;
    
    ctx->kv->eq_chr = '=';
    ctx->kv->sep_chr = '\r';
    ctx->kv->com_chr = '#';

    nd_kvlist_parser(ctx->kv, buf, len);

    __parse_kvlist(ctx);

    nd_file_close(fd);

    return 0;

out:
    my_log("__parse_file failed: %s\n", fn);
    if (fd != ND_INVALID_FILE)
        nd_file_close(fd);

    return -1;
}

static int
__thread_create_socket(my_thread_t *t)
{
    int i;

    /// 每张网卡一个线程
    if (t->ctx->per_nic_per_thread) {
        /// 为每个队列创建socket
        for (i = 0; i < t->nic->qcnt; i++) {         
            my_socket_t *sk = calloc(1, sizeof(*sk));
            struct gd_xdp_xsk_create_param param;
            param.if_name = t->nic->if_name;
            param.qid = i;
            param.type = exdp_socket_type_tx | exdp_socket_type_rx;
            param.udp_bind_port = t->ctx->udp_bind_port;

            sk->s = gdapi_xdp_socket_create(t->ctx->xdp, &param, &t->ctx->xsk_cfg);

            if (NULL == sk->s) {
                my_log("gdapi_xdp_socket_create failed, if_name=%s, qid=%d\n",
                    t->nic->if_name, i);
                free(sk);
                goto out;
            }

            sk->next = t->sks;
            t->sks = sk;
            t->sks_cnt++;
        }
    }
    else {
            /// 每个队列一个线程， 为指定队列@t->qid创建socket
            my_socket_t *sk = calloc(1, sizeof(*sk));
            struct gd_xdp_xsk_create_param param;
            param.if_name = t->nic->if_name;
            param.qid = t->qid;
            param.type = exdp_socket_type_tx | exdp_socket_type_rx;
            param.udp_bind_port = t->ctx->udp_bind_port;

            sk->s = gdapi_xdp_socket_create(t->ctx->xdp, &param, &t->ctx->xsk_cfg);

            if (NULL == sk->s) {
                my_log("gdapi_xdp_socket_create failed, if_name=%s, qid=%d\n",
                    t->nic->if_name, t->qid);
                free(sk);
                goto out;
            }

            gdapi_xdp_socket_get_local_addr(sk->s, &sk->local_addr);
            sk->local_addr.sin_port = t->ctx->udp_bind_port;

            sk->next = t->sks;
            t->sks = sk;
            t->sks_cnt++;
    }

    return 0;

out:
    return -1;
}

static void*
__thread_fun(void *arg)
{
    my_thread_t *t = (my_thread_t *)arg;

    t->tid = nd_gettid();

    my_log("**enter __thread_fun: tid=%d, if_name=%s, qid=%d\n",
        t->tid, 
        t->nic->if_name,
        t->qid);

    t->ctx->thread_fun_cb(t);

out:
    my_log("leave __thread_fun: if_name=%s, qid=%d\n", 
        t->nic->if_name,
        t->qid);

    return NULL;
}

static int 
__create_thread_i(my_xdp_context_t *ctx, my_nic_t *nic)
{
    int i, r;

    /// 每张网卡一个线程
    if (ctx->per_nic_per_thread) {
        my_thread_t *t = calloc(1, sizeof(*t));
        t->ctx = ctx;
        t->nic = nic;
        t->qid = -1;

        t->next = ctx->ths;
        ctx->ths = t;
        
        ctx->ins_cnt++;

        r = __thread_create_socket(t);
        if (0 != r) {
            return -1;
        }

        pthread_create(&t->th, 0, __thread_fun, t);
    }
    else {
        /// 每个队列一个线程
        for (i = 0; i < nic->qcnt; i++) {
            my_thread_t *t = calloc(1, sizeof(*t));
            t->ctx = ctx;
            t->nic = nic;
            t->qid = i;

            t->next = ctx->ths;
            ctx->ths = t;
        
            ctx->ins_cnt++;

            r = __thread_create_socket(t);
            if (0 != r) {
                return -1;
            }

            pthread_create(&t->th, 0, __thread_fun, t);
        }
    }

    return 0;  
}

static int
__create_thread(my_xdp_context_t *ctx, struct gd_nic_info *the_nic)
{
    my_nic_t *nic;

    nic = calloc(1, sizeof(*nic));
    nd_strlcpy(nic->if_name, the_nic->if_name, sizeof(nic->if_name));
    nic->qcnt = the_nic->max_que_cnt;

    nic->next = ctx->nics;
    ctx->nics = nic;
    ctx->nics_cnt++;

    __create_thread_i(ctx, nic);
    return 0;
}

static int 
create_thread(my_xdp_context_t *ctx, struct gd_nic_info *nic_lst)
{
    struct gd_nic_info *nic;

    for (nic = nic_lst; nic; nic = nic->next) {
        __create_thread(ctx, nic);
    }

    my_log("create_thread cnt=%d\n", ctx->ins_cnt);

    return 0;
}

static void 
thread_wait(my_xdp_context_t *ctx)
{
    my_thread_t *t;
	for (t = ctx->ths; t; t = t->next) {
		pthread_join(t->th, NULL);
    }
}

int
my_main(my_xdp_context_t *ctx, int argc, char **argv)
{
    int r = 0;
    struct gd_nic_info *nic_lst;

    if (ctx->signal_cb) {
        signal(SIGINT, ctx->signal_cb);
        signal(SIGTERM, ctx->signal_cb);
	    signal(SIGABRT, ctx->signal_cb);
    }

    if (!ctx->thread_fun_cb) {
        my_log("thread_fun_cb unset\n");
        goto out;
    }

    if (0 != __parse_file(ctx, ctx->cfg_fn)) {
        my_log("parse_arg failed\n");
        goto out;
    }

    ctx->xdp = gdapi_xdp_create(&ctx->xdp_cfg);
    if (NULL == ctx->xdp) {
        my_log("gdapi_xdp_create failed\n");
        goto out;
    }

    r = gdapi_xdp_load_program(ctx->xdp, &ctx->load_param);
    if (0 != r) {
        my_log("gdapi_xdp_load_program failed\n");
        goto out;
    }

    nic_lst = gdapi_xdp_get_nics(ctx->xdp);
    if (!nic_lst) {
        my_log("gdapi_xdp_get_nics failed\n");
        goto out;
    }

    create_thread(ctx, nic_lst);
    thread_wait(ctx);

out:
    if (ctx) {
        if (ctx->xdp)
            gdapi_xdp_close(ctx->xdp);
    }
    
    my_log("app exit\n");
    return 0;
}
