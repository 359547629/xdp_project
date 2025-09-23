/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/09/16
 * Note:		
 *
 */
#include "gdxq_ins.h"
#include "gdxq_env.h"
#include "gd_quic_pool.h"
#include "gd_quic_clt.h"
#include "gd_quic_svr.h"

static int
__socket_udp_send(ND_SOCKET s, void *buf, int buf_len, struct sockaddr_in *addr)
{
	int err;
try:
	err = sendto(s, buf, buf_len, 0, (struct sockaddr*)addr, sizeof(struct sockaddr_in));

#ifdef __ND_WIN32__
	if (err == SOCKET_ERROR) {
		DWORD ec = GetLastError();
		if (ec == WSAEWOULDBLOCK ||
            ec == WSAETIMEDOUT) {
            return -2;
		}
		//return -1;
		return -3;
	}
#else
	if (err == -1) {
		if (errno == EWOULDBLOCK || 
			errno == EAGAIN || 
			errno == ETIMEDOUT) {
			return -2;
		}
        if (errno == EINTR)
            goto try;
		/*if (errno == ENETUNREACH ||
			errno == EINTR)
			return -3;
		return -1;*/
		return -3;
	}

#endif

	if (err != buf_len) {
		nd_assert(0);
		return -1;
	}

	return err;
}

static int
__socket_udp_recv(ND_SOCKET s, void *buf, int buf_len, struct sockaddr_in *addr)
{
	int err;
    socklen_t addr_len;
    addr_len = sizeof(struct sockaddr_in);

try:
	err = recvfrom(s, buf, buf_len, 0, (struct sockaddr*)addr, &addr_len);

#ifdef __ND_WIN32__
	if (err == SOCKET_ERROR) {
		DWORD ec = GetLastError();
		if (ec == WSAEWOULDBLOCK || 
			ec == WSAENETRESET ||
			ec == WSAETIMEDOUT) {
			return -2;
		}
		return -1;
	}
#else
	if (err == -1) {
		if (errno == EWOULDBLOCK || 
			errno == EAGAIN || 
			errno == ETIMEDOUT) {
			return -2;
		}
		if (errno == EINTR)
            goto try;

		return -1;
	}
#endif

	return err;
}

static void
__destroy_ins(struct gdxq_ins *ins);

static void
__destroy_tq(struct gdxq_ins *ins)
{
    if (ins->tq) {
        nd_timer_que_destroy(ins->tq);
        ins->tq = NULL;
    }
    if (ins->tq_pool) {
        nd_mini_fix_pool_destroy(ins->tq_pool);
        ins->tq_pool = NULL;
    }
}

static int
__init_tq(struct gdxq_ins *ins)
{
    nd_timer_que_param_t tp;
    memset(&tp, 0, sizeof(nd_timer_que_param_t));
    tp.heap_size = nd_kvlist_get_u32(ins->env->kv, "ins.tq.heap_size", 1024);
    tp.has_wheel = nd_kvlist_get_u32(ins->env->kv, "ins.tq.has_wheel", 0);
    if (tp.has_wheel) {
        /// 1000 us
        tp.wheel_param.grid_width = 1000;
        /// 60 sec
        tp.wheel_param.grid_size = 1000 * 30;
    }

    ins->tq = nd_timer_que_create(&tp);
    if (!ins->tq)
        goto out;

    ins->tq_pool = nd_mini_fix_pool_create(sizeof(nd_tq_node_t));
    if (!ins->tq_pool)
        goto out;

    return 0;

out:
    __destroy_tq(ins);
    return -1;
}


static struct gdxq_ins*
__xdp_create_ins(struct gdxq_env *env, struct gdxq_ins_mgr *mgr, struct gdxq_ins_group *g, 
    struct gdxq_ins_group_param *param, int idx, int group_idx)
{
    struct gdxq_ins *ins = NULL;
    struct gd_xdp_xsk_link *xsk_lnk;

    ins = calloc(1, sizeof(*ins));
    if (!ins)
        return NULL;

    ins->env = env;
    ins->group = g;
    ins->group_idx = group_idx;
    ins->listener_cb = param->listener_cb;
    ins->efd = -1;
    ins->wakeup_fd = -1;
    ins->idx = idx;
    ins->udp_fd = -1;

    ins_stats_reset(&ins->stats);
    /// opt queue
    gdxq_opt_queue_init(&ins->optq);
    ///
    gdxq_lock_pool_init(&ins->lock_pool);

    /// epoll
    ins->efd = epoll_create(128);
    if (-1 == ins->efd) {
        nd_log_err(env->log, "epoll_create() error");
        goto out;
    }

    /// xdp
    ins->xsk_group = gdapi_xdp_group_create(g->group_ctx, group_idx);
    if (!ins->xsk_group) {
        nd_log_err(env->log, "gdapi_xdp_group_create() error");
        goto out;
    }

    gdapi_xdp_socket_get_local_addr(ins->xsk_group->lst->s, &ins->local_addr);
    ins->local_addr.sin_port = nd_htons(g->ins_param.bind_port);

    {
        char addrbuf[64];
        gdxq_addr_to_str(addrbuf, (struct sockaddr *)&ins->local_addr, sizeof(ins->local_addr));
        nd_log_debug(env->log, "ins(%p, idx=%d): group_cnt=%d, group_idx=%d, bind_port=%d, local_addr=%s", 
            ins, idx, g->ins_param.cnt, group_idx, g->ins_param.bind_port, addrbuf);
    }

    if (ins->xsk_group->tx) {
        struct epoll_event e;
        int r;

        ins->tx_ctx = calloc(1, sizeof(struct gdxq_ins_event_context));
        ins->tx_ctx->fd = gdapi_xdp_socket_get_fd(ins->xsk_group->tx);
        ins->tx_ctx->ins = ins;
        ins->tx_ctx->xsk = ins->xsk_group->tx;

        e.events = EPOLLOUT | EPOLLET;
        e.data.ptr = ins->tx_ctx;

        r = epoll_ctl(ins->efd, EPOLL_CTL_ADD, ins->tx_ctx->fd, &e);
        nd_log_debug(env->log, "epoll_ctl: tx: fd=%d, r=%d", ins->tx_ctx->fd, r);
    }

    for (xsk_lnk = ins->xsk_group->lst; xsk_lnk; xsk_lnk = xsk_lnk->next) {
        struct epoll_event e;
        struct gdxq_ins_event_context *c;
        int r;

        c = calloc(1, sizeof(struct gdxq_ins_event_context));
        c->fd = gdapi_xdp_socket_get_fd(xsk_lnk->s);
        c->ins = ins;
        c->xsk = xsk_lnk->s;
        xsk_lnk->udata = c;

        e.events = EPOLLIN;
        e.data.ptr = c;
        r = epoll_ctl(ins->efd, EPOLL_CTL_ADD, c->fd, &e);

        nd_log_err(env->log, "epoll_ctl rx: fd=%d, r=%d", c->fd, r);
    }

    /// eventfd
    ins->wakeup_fd = eventfd(0, EFD_CLOEXEC|EFD_NONBLOCK);
    if (-1 == ins->wakeup_fd) {
        nd_log_err(env->log, "eventfd failed");
        goto out;
    }
    else {
        struct epoll_event e;
        struct gdxq_ins_event_context *c;
        c = calloc(1, sizeof(struct gdxq_ins_event_context));
        c->fd = ins->wakeup_fd;
        c->ins = ins;
        ins->wakeup_ctx = c;

        e.events = EPOLLIN | EPOLLET;
        e.data.ptr = c;
        epoll_ctl(ins->efd, EPOLL_CTL_ADD, ins->wakeup_fd, &e);
    }

    /// xquic engine
    if (param->is_svr) {
        ins->quic_svr_eng = gd_quic_svr_create(ins);
        if (!ins->quic_svr_eng) {
            nd_log_err(env->log, "gd_quic_svr_create() error");
            goto out;
        }
    }
    else {
        ins->quic_clt_eng = gd_quic_clt_create(ins);
        if (!ins->quic_clt_eng) {
            nd_log_err(env->log, "gd_quic_clt_create() error");
            goto out;
        }
    }

    /// timer queue
    nd_tq_node_init(&ins->tq_node);
    if (0 != __init_tq(ins)) {
        nd_log_err(env->log, "__init_tq() error");
        goto out;
    }

    return ins;

out:
    __destroy_ins(ins);
    return NULL;
}

static struct gdxq_ins*
__udp_create_ins(struct gdxq_env *env, struct gdxq_ins_mgr *mgr, struct gdxq_ins_group *g, 
    struct gdxq_ins_group_param *param, int idx, int group_idx)
{
    struct gdxq_ins *ins = NULL;
    struct gd_xdp_xsk_link *xsk_lnk;
    int opt;

    ins = calloc(1, sizeof(*ins));
    if (!ins)
        return NULL;

    ins->env = env;
    ins->group = g;
    ins->group_idx = group_idx;
    ins->listener_cb = param->listener_cb;
    ins->efd = -1;
    ins->wakeup_fd = -1;
    ins->idx = idx;
    ins->udp_fd = -1;

    /// opt queue
    gdxq_opt_queue_init(&ins->optq);

    /// epoll
    ins->efd = epoll_create(128);
    if (-1 == ins->efd) {
        nd_log_err(env->log, "epoll_create() error");
        goto out;
    }

    memcpy(&ins->local_addr, &g->ins_param.udp_bind_addr, sizeof(ins->local_addr));
    if (param->bind_port_cnt)
        ins->local_addr.sin_port = nd_htons(nd_ntohs(ins->local_addr.sin_port) + group_idx % param->bind_port_cnt);

    {
        char addrbuf[64];
        gdxq_addr_to_str(addrbuf, (struct sockaddr *)&ins->local_addr, sizeof(ins->local_addr));
        nd_log_debug(env->log, "ins(%p, idx=%d): group_cnt=%d, group_idx=%d, bind_port=%d, local_addr=%s", 
            ins, idx, g->ins_param.cnt, group_idx, nd_ntohs(ins->local_addr.sin_port), addrbuf);
    }

    ins->udp_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (ins->udp_fd == -1) {
        nd_log_err(env->log, "udp_fd: socket failed");
        goto out;
    }

    opt = 1;
	setsockopt(ins->udp_fd, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));
    fcntl(ins->udp_fd, F_SETFL, O_NONBLOCK);

    opt = 1 * 1024 * 1024;
    setsockopt(ins->udp_fd, SOL_SOCKET, SO_RCVBUF, &opt, sizeof(int));
    opt = 1 * 1024 * 1024;
    setsockopt(ins->udp_fd, SOL_SOCKET, SO_SNDBUF, &opt, sizeof(int));

    if (0 != bind(ins->udp_fd, (struct sockaddr *)&ins->local_addr, sizeof(ins->local_addr))) {
		nd_log_err(env->log, "udp_fd: bind failed");
        goto out;
	}
    else {
        struct epoll_event e;
        struct gdxq_ins_event_context *c;
        c = calloc(1, sizeof(struct gdxq_ins_event_context));
        c->fd = ins->udp_fd;
        c->ins = ins;
        ins->udp_ctx = c;

        e.events = EPOLLIN | EPOLLOUT | EPOLLET;
        e.data.ptr = c;
        epoll_ctl(ins->efd, EPOLL_CTL_ADD, ins->udp_fd, &e);
    }

    /// eventfd
    ins->wakeup_fd = eventfd(0, EFD_CLOEXEC|EFD_NONBLOCK);
    if (-1 == ins->wakeup_fd) {
        nd_log_err(env->log, "eventfd failed");
        goto out;
    }
    else {
        struct epoll_event e;
        struct gdxq_ins_event_context *c;
        c = calloc(1, sizeof(struct gdxq_ins_event_context));
        c->fd = ins->wakeup_fd;
        c->ins = ins;
        ins->wakeup_ctx = c;

        e.events = EPOLLIN | EPOLLET;
        e.data.ptr = c;
        epoll_ctl(ins->efd, EPOLL_CTL_ADD, ins->wakeup_fd, &e);
    }

    /// xquic engine
    if (param->is_svr) {
        ins->quic_svr_eng = gd_quic_svr_create(ins);
        if (!ins->quic_svr_eng) {
            nd_log_err(env->log, "gd_quic_svr_create() error");
            goto out;
        }
    }
    else {
        ins->quic_clt_eng = gd_quic_clt_create(ins);
        if (!ins->quic_clt_eng) {
            nd_log_err(env->log, "gd_quic_clt_create() error");
            goto out;
        }
    }

    /// timer queue
    nd_tq_node_init(&ins->tq_node);
    if (0 != __init_tq(ins)) {
        nd_log_err(env->log, "__init_tq() error");
        goto out;
    }

    return ins;

out:
    __destroy_ins(ins);
    return NULL;
}

static void
__destroy_ins(struct gdxq_ins *ins)
{
    if (!ins)
        return;

    if (ins->wakeup_fd != -1) {
        epoll_ctl(ins->efd, EPOLL_CTL_DEL, ins->wakeup_fd, NULL);
        close(ins->wakeup_fd);
        ins->wakeup_fd = -1;
    }

    if (ins->udp_fd != -1) {
        close(ins->udp_fd);
        ins->udp_fd = -1;
    }

    if (ins->xsk_group) {
        struct gd_xdp_xsk_link *xsk_lnk;
        for (xsk_lnk = ins->xsk_group->lst; xsk_lnk; xsk_lnk = xsk_lnk->next) {
            if (xsk_lnk->udata)
                free(xsk_lnk->udata);
        }

        if (ins->tx_ctx)
            free(ins->tx_ctx);

        if (ins->group->group_ctx)
            gdapi_xdp_group_destroy(ins->group->group_ctx, ins->xsk_group);
    }

    if (ins->efd != -1) {
        close(ins->efd);
        ins->efd = -1;
    }

    __destroy_tq(ins);

    /// opt queue
    gdxq_opt_queue_uninit(&ins->optq);

    if (ins->quic_svr_eng) {
        gd_quic_svr_destroy(ins->quic_svr_eng);
    }

    if (ins->quic_clt_eng) {
        gd_quic_clt_destroy(ins->quic_clt_eng);
    }

    if (ins->udp_ctx) {
        free(ins->udp_ctx);
    }

    if (ins->wakeup_ctx) {
        free(ins->wakeup_ctx);
    }

    ///
    gdxq_lock_pool_uninit(&ins->lock_pool);

    free(ins);
}


static void
__do_optq(struct gdxq_ins *ins, struct gdxq_opt_data **plst, int cnt)
{
    int i;
    struct gdxq_opt_data *opt;

    for (i = 0; i < cnt; i++) {
        opt = plst[i];
        gdxq_opt_process(opt, 0);
    }
}

static void
__do_mv(struct gdxq_ins *ins, GD_HSOCK xsk, struct gd_xdp_msg_vec *mv)
{
    int i;
    xqc_engine_t *engine = NULL;
    nd_uint64_t ts = nd_get_ts();

    if (ins->quic_svr_eng)
        engine = ins->quic_svr_eng->engine;
    else if (ins->quic_clt_eng)
        engine = ins->quic_clt_eng->engine;

    if (!engine) {
        nd_log_err(ins->env->log, "no [engine]");
        nd_assert(0);
        goto out;
    }


#ifdef TEST_INS_CAL
    ins->stats.rcv_cnt++;
    ins->stats.rcv_pkts += mv->comp_cnt;
#endif

    for (i = 0; i < mv->comp_cnt; i++) {
        struct gd_xdp_msg *msg;

        msg = &mv->msg[i];

#ifdef TEST_INS_RTT
        if (msg->comp_len == TEST_DATA_LEN) {
            nd_uint32_t *p = (nd_uint32_t *)msg->data;
            if (nd_ntohl(*p) == TEST_MAGIC) {
                int r;
                if (ins->quic_svr_eng) {
                    r = gdapi_xdp_socket_send(ins->xsk_group->tx, msg->data, msg->comp_len, 
                        &msg->peer_addr, &msg->local_addr, 0);
                }
                else {
                    nd_uint32_t ts = (nd_uint32_t)nd_get_ts();
                    ins->stats.in_bytes += msg->comp_len;
                    ins->stats.in_pkts++;
                    ins->stats.rtt_cnt++;
                    nd_uint64_t rtt = ts - (nd_uint32_t)nd_ntohl(*(p + 1));
                    ins->stats.sum_rtt += rtt;
                    if (rtt > ins->stats.max_rtt)
                        ins->stats.max_rtt = rtt;
                    if (rtt < ins->stats.min_rtt)
                        ins->stats.min_rtt = rtt;
                }
                continue;
            }
        }
#endif
        
        if (xqc_engine_packet_process(engine, 
                (unsigned char *)msg->data, msg->comp_len,
                (struct sockaddr *) (&msg->local_addr), sizeof(struct sockaddr_in),
                (struct sockaddr *) (&msg->peer_addr), sizeof(struct sockaddr_in),  
                /// TODO: 必须与xquic的取时间方式一致        
                (xqc_usec_t)ts, 
                ins) != XQC_OK)
        {
            nd_log_warn(ins->env->log, "xqc_engine_packet_process failed");
            continue;
        }
    }

out:
    gdapi_xdp_socket_rx_recycle(xsk, mv);

    
}

static int
__udp_process(struct gdxq_ins *ins)
{
    char buf[2048];
    int r, i = 0;
    struct sockaddr_in peer_addr; 

    xqc_engine_t *engine = NULL;

    if (ins->quic_svr_eng)
        engine = ins->quic_svr_eng->engine;
    else if (ins->quic_clt_eng)
        engine = ins->quic_clt_eng->engine;

    if (!engine) {
        nd_log_err(ins->env->log, "no [engine]");
        nd_assert(0);
        return 0;
    }

    while (1)  {   
        
        r = __socket_udp_recv(ins->udp_fd, buf, sizeof(buf), &peer_addr);    

        if (r == -3)
            continue;
        if (r <= 0)
            return 0;

        if (xqc_engine_packet_process(engine, 
                (unsigned char *)buf, r,
                (struct sockaddr *) (&ins->local_addr), sizeof(struct sockaddr_in),
                (struct sockaddr *) (&peer_addr), sizeof(struct sockaddr_in),  
                /// TODO: 必须与xquic的取时间方式一致        
                (xqc_usec_t)nd_get_ts(), 
                ins) != XQC_OK)
        {
            nd_log_warn(ins->env->log, "xqc_engine_packet_process failed");
            continue;
        }
    }

    return 1;
}

static void
__do_rx_and_opt(struct gdxq_ins *ins, GD_HSOCK xsk)
{
    GD_DEF_MSG_VEC(mv, 64);
    struct gdxq_opt_data *opt_lst[64];
    int has_pkt = 1, has_opt = 1, b = 0;
    int cnt;
    

    if (!ins->env->use_udp && !xsk) has_pkt = 0;

    while (has_pkt || has_opt) {
        if (has_pkt) {
            b = 1;
            if (ins->env->use_udp) {    
                has_pkt = __udp_process(ins);
            }
            else {
                mv.comp_cnt = 0;
                cnt = gdapi_xdp_socket_recv(xsk, &mv, exdp_txrx_flag_zero_copy);
                if (mv.comp_cnt == 0)
                    has_pkt = 0;
                else
                    __do_mv(ins, xsk, &mv);
            }
        }
        /// xdp recv可能长时间执行，ins->optq需反复检测
        if (ins->optq.size)
            has_opt = 1;

        if (has_opt) {
            cnt = gdxq_opt_queue_pop_list(&ins->optq, opt_lst, nd_vsizeof(opt_lst));
            if (0 == cnt)
                has_opt = 0;
            else
                __do_optq(ins, opt_lst, cnt);
        } 
    }

    if (b) {
        if (ins->quic_svr_eng)
            xqc_engine_finish_recv(ins->quic_svr_eng->engine);
        if (ins->quic_clt_eng)
            xqc_engine_finish_recv(ins->quic_clt_eng->engine);
    }
}

static void
__handle_rx(struct gdxq_ins *ins, struct gdxq_ins_event_context *ctx)
{
    //nd_log_trace(ins->env->log, "__handle_rx");
    __do_rx_and_opt(ins, ctx->xsk);
}


static void
__handle_tx(struct gdxq_ins *ins, struct gdxq_ins_event_context *ctx)
{
    if (ins->quic_svr_eng)
        xqc_engine_main_logic(ins->quic_svr_eng->engine);
    if (ins->quic_clt_eng)
        xqc_engine_main_logic(ins->quic_clt_eng->engine);
}

static void
__handle_event(struct gdxq_ins *ins, struct gdxq_ins_event_context *ctx, int ev)
{
    if (ctx->fd == ins->wakeup_fd) {
        nd_uint64_t buf;
        read(ins->wakeup_fd, &buf, sizeof(nd_uint64_t));
        __do_rx_and_opt(ins, NULL);
        return;
    }

    if (ev & EPOLLIN)
        __handle_rx(ins, ctx);
    if (ev & EPOLLOUT)
        __handle_tx(ins, ctx);
}

static int
__ins_run(struct gdxq_ins *ins, int msec)
{
    int i, n;
    nd_uint64_t curr_ts, tmo;
    struct epoll_event ee[64];

    curr_ts = nd_get_ts();

    if (msec < 0)
        tmo = (nd_uint64_t)-1;
    else
        tmo = msec * 1000;

    nd_timer_que_dispatch(ins->tq, curr_ts, 0, 0);
    tmo = nd_timer_que_cal_next_expire_tv(ins->tq, nd_get_ts(), tmo);

    /// @epoll_wait return 0:  timer out
    n = epoll_wait(ins->efd, ee, sizeof(ee)/sizeof(ee[0]), 
                    tmo == (nd_uint64_t)-1 ? -1 : (int)(tmo/1000));

    if (n < 0) {
        nd_log_err(ins->env->log, "epoll wait error: %s", strerror(errno));
        return n;
    }

    for (i = 0; i < n; ++i) {
        __handle_event(ins, (struct gdxq_ins_event_context*)ee[i].data.ptr, ee[i].events);
    }

    return n;
}

void 
__rate_to_str(nd_uint64_t rate, char *buf)
{
	if (rate < 1000)
		sprintf(buf, "%lluB", rate);
	else if (rate < 1000000)
		sprintf(buf, "%.2fKB", rate / 1024.0f);
	else
		sprintf(buf, "%.2fMB", rate / (1024 * 1024.0f));
}

static void
__printf_stats(struct gdxq_ins *ins, nd_uint64_t tm_us)
{
    ins_stats_t *st = &ins->stats;
    char snd_rate[64], rcv_rate[64];
    double tm = tm_us / 1000000.0;

    __rate_to_str(st->out_bytes / tm, snd_rate);
    __rate_to_str(st->in_bytes / tm, rcv_rate);

    printf( "ins stats: qps=%lu, bw(%s, %s), ave=%lu, min=%lu, max=%lu, rcv(%lu, %lu), tx(%lu, %lu)\n", 
            (nd_uint64_t)(st->rtt_cnt / tm),
            snd_rate,
            rcv_rate,
            st->rtt_cnt ? st->sum_rtt / st->rtt_cnt : 0,
            st->min_rtt == -1 ? 0 : st->min_rtt,
            st->max_rtt,
            st->rcv_cnt,
            st->rcv_pkts,
            st->tx_cnt,
            st->tx_pkts
            );

    ins_stats_reset(st);
}

static void*
__ins_thread_fun(void *arg)
{
    struct gdxq_ins *ins = (struct gdxq_ins *)arg;
    ins->tid = nd_gettid();

    nd_log_trace(ins->env->log, "enter: ins(%p, idx=%d), group_cnt=%d, group_idx=%d, bind_port=%d", 
        ins, ins->idx, ins->group->ins_param.cnt, ins->group_idx, ins->group->ins_param.bind_port);

    //env_set_cpu(ins->env);
    nd_uint64_t last, curr;

    last = nd_get_ts();

    while (!ins->shutdown) {
        __ins_run(ins, 10);
#if defined (TEST_INS) || defined (TEST_INS_CAL)
        if (ins->quic_clt_eng) {
            curr = nd_get_ts();
            if (curr - last >= 1000*1000) {               
                __printf_stats(ins, curr - last);
                last = curr;
            }
        }
#endif
    }

    gdxq_opt_queue_cleanup(&ins->optq);

    nd_log_trace(ins->env->log, "leave: ins(%p, idx=%d), group_cnt=%d, group_idx=%d, bind_port=%d", 
        ins, ins->idx, ins->group->ins_param.cnt, ins->group_idx, ins->group->ins_param.bind_port);

    return NULL;
}

int
gdxq_ins_tx(struct gdxq_ins *ins, void *buf, int buf_len,
    struct sockaddr_in *peer_addr, struct sockaddr_in *local_addr)
{
    int r;

    if (ins->env->use_udp) {
        r = __socket_udp_send(ins->udp_fd, buf, buf_len, peer_addr);
        if (r == -3) r = -1;
        return r;
    }
    else {
        r = gdapi_xdp_socket_send(ins->xsk_group->tx, buf, buf_len, peer_addr, local_addr, 0);

        if (r < 0) {
            if (r == -2 || r == -4) {
                return -2;
            }
            /// route error
            if (r == -3)
                return buf_len;

            return -1;
        }
#ifdef TEST_INS_CAL
        if (r > 0) {
            ins->stats.tx_cnt++;
            ins->stats.tx_pkts++;
        }
#endif

#ifdef TEST_INS_RTT
        ins->stats.seed++;

        if (ins->quic_clt_eng && (ins->stats.seed % 100 == 0)) {
            int rr;
            char test_buf[TEST_DATA_LEN + 32];
            nd_uint32_t ts;
            nd_uint32_t *p = (nd_uint32_t *)test_buf;
            *p = nd_htonl(TEST_MAGIC);
            ts = (nd_uint32_t)nd_get_ts();
            *(p + 1) = nd_htonl(ts);
            rr = gdapi_xdp_socket_send(ins->xsk_group->tx, test_buf, TEST_DATA_LEN, peer_addr, local_addr, 0);
            if (rr > 0) {
                ins->stats.out_bytes += rr;
                ins->stats.out_pkts ++;
            }
        }
#endif
        gdapi_xdp_socket_tx_kick(ins->xsk_group->tx);
        return r;
    }
}

struct gdxq_ins_mgr*
__xdp_ins_mgr_create(struct gdxq_env *env, struct gdxq_ins_group_param *ins_param, int param_cnt)
{
    struct gdxq_ins_mgr *mgr;
    int i, gi, ii, total_ins_cnt = 0;


    mgr = calloc(1, sizeof(*mgr));
    if (!mgr)
        return NULL;

    mgr->env = env;

    for (i = 0; i < param_cnt; i++) {
        total_ins_cnt += ins_param[i].cnt;
    }

    mgr->ins_lst = calloc(total_ins_cnt, sizeof(struct gdxq_ins*));
    mgr->group = calloc(param_cnt, sizeof(struct gdxq_ins_group));

    ii = 0;
    for (gi = 0; gi < param_cnt; gi++) {
        struct gdxq_ins_group *g;
        struct gdxq_ins_group_param *ip;
        struct gd_xdp_xsk_group_create_param gp;
        int j;
        g = &mgr->group[gi];
        ip = &ins_param[gi];

        memcpy(&g->ins_param, ip, sizeof(struct gdxq_ins_group_param));
        gp.group_num = ip->cnt;
        /// TODO：暂只支持一个nic网卡
        gp.if_name = env->nic->if_name;
        gp.udp_bind_port = ip->bind_port;

        g->group_ctx = gdapi_xdp_group_ctx_create(env->xdp, &gp, &env->xsk_cfg);
        if (!g->group_ctx) {
            nd_log_err(env->log, "gdapi_xdp_group_ctx_create error");
            goto out;
        }

        for (j = 0; j < ip->cnt; j++) {
            mgr->ins_lst[ii] = __xdp_create_ins(env, mgr, g, ip, ii, j);
            if (!mgr->ins_lst[ii]) {
                goto out;
            }

            mgr->ins_lst_cnt++;
            ii++;
        }
        
    }

    return mgr;

out:
    gdxq_ins_mgr_destroy(mgr);
    return NULL;
}


struct gdxq_ins_mgr*
__udp_ins_mgr_create(struct gdxq_env *env, struct gdxq_ins_group_param *ins_param, int param_cnt)
{
    struct gdxq_ins_mgr *mgr;
    int i, gi, ii, total_ins_cnt = 0;


    mgr = calloc(1, sizeof(*mgr));
    if (!mgr)
        return NULL;

    mgr->env = env;

    for (i = 0; i < param_cnt; i++) {
        total_ins_cnt += ins_param[i].cnt;
    }

    mgr->ins_lst = calloc(total_ins_cnt, sizeof(struct gdxq_ins*));
    mgr->group = calloc(param_cnt, sizeof(struct gdxq_ins_group));

    ii = 0;
    for (gi = 0; gi < param_cnt; gi++) {
        struct gdxq_ins_group *g;
        struct gdxq_ins_group_param *ip;
        int j;
        g = &mgr->group[gi];
        ip = &ins_param[gi];

        memcpy(&g->ins_param, ip, sizeof(struct gdxq_ins_group_param));

        for (j = 0; j < ip->cnt; j++) {
            mgr->ins_lst[ii] = __udp_create_ins(env, mgr, g, ip, ii, j);

            if (!mgr->ins_lst[ii]) {
                goto out;
            }

            mgr->ins_lst_cnt++;
            ii++;
        }
        
    }

    return mgr;

out:
    gdxq_ins_mgr_destroy(mgr);
    return NULL;
}

struct gdxq_ins_mgr*
gdxq_ins_mgr_create(struct gdxq_env *env, struct gdxq_ins_group_param *ins_param, int param_cnt)
{
    if (env->use_udp)
        return __udp_ins_mgr_create(env, ins_param, param_cnt);
    else
        return __xdp_ins_mgr_create(env, ins_param, param_cnt);
}

void
gdxq_ins_mgr_destroy(struct gdxq_ins_mgr *mgr)
{
    int i;
    if (!mgr) return;

    if (mgr->ins_lst) {
        for (i = 0; i < mgr->ins_lst_cnt; i++) {
            __destroy_ins(mgr->ins_lst[i]);
        }
        free(mgr->ins_lst);
    }

    if (mgr->group) {
        for (i = 0; i < mgr->group_cnt; i++) {
            gdapi_xdp_group_ctx_destroy(mgr->group[i].group_ctx);
        }
        free(mgr->group);
    }
    
    free(mgr);
}

int
gdxq_ins_mgr_start(struct gdxq_ins_mgr *mgr)
{
    int i;
    
    for (i = 0; i < mgr->ins_lst_cnt; i++) {
        struct gdxq_ins *ins = mgr->ins_lst[i];
        pthread_create(&ins->th, 0, __ins_thread_fun, ins);
    }

    return 0;
}

void
gdxq_ins_mgr_stop_and_wait(struct gdxq_ins_mgr *mgr)
{
    int i;
    for (i = 0; i < mgr->ins_lst_cnt; i++) {
        struct gdxq_ins *ins = mgr->ins_lst[i];
        ins->shutdown = 1;
    }
    for (i = 0; i < mgr->ins_lst_cnt; i++) {
        struct gdxq_ins *ins = mgr->ins_lst[i];
        pthread_join(ins->th, NULL);
    }
}


//////////////////////////

int
gdxq_ins_opt_enqueue(struct gdxq_ins *ins, struct gdxq_opt_data *opt)
{
    nd_uint64_t v = 1;
    int is_empty = 1;

    /*if (ins->shutdown) {
        nd_log_err(ins->env->log, "error: ins has been shutdwon, opt->type=%d", 
            opt->type);
        return -1;
    }*/
    
    if (0 != gdxq_opt_queue_put(&ins->optq, opt, &is_empty))
        return -1;

    if (is_empty)
        write(ins->wakeup_fd, &v, sizeof(nd_uint64_t));

    return 0;
}

nd_tq_node_t*
gdxq_ins_set_timer(struct gdxq_ins *ins, nd_uint64_t usec, 
    void(*handle_timer_out)(nd_tq_node_t *node, nd_uint64_t curr_us))
{
#if 0
    nd_tq_node_t *n = (nd_tq_node_t*)nd_mini_fix_pool_alloc(ins->tq_pool);
    if (!n)
        return NULL;

    nd_tq_node_init(n);
    n->udata = ins;
    n->handle_timer_out = handle_timer_out;
    nd_timer_que_schedule(ins->tq, n, nd_get_ts() + usec);
#else
    /// fix bug 2022-12-2: xquic只有一个定时器 
    ins->tq_node.udata = ins;
    ins->tq_node.handle_timer_out = handle_timer_out;
    nd_timer_que_update_schedule(ins->tq, &ins->tq_node, nd_get_ts() + usec);
#endif
    return &ins->tq_node;
}

void
gdxq_ins_recycle_timer_node(struct gdxq_ins *ins, nd_tq_node_t* n)
{
    //nd_mini_fix_pool_free(ins->tq_pool, n);
}

/// 

gdxq_lock_t*
gdxq_ins_get_lock(struct gdxq_ins *ins)
{
    return gdxq_lock_pool_get(&ins->lock_pool);
}

void
gdxq_ins_put_lock(struct gdxq_ins *ins, gdxq_lock_t *k)
{
    gdxq_lock_pool_put(&ins->lock_pool, k);
}

