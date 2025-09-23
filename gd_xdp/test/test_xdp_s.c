/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */

#ifdef __ND_WIN32__
#include "getopt.h"
#endif

#include "my_xdp_framework.h"
#include "my_tools.h"
#include "../user/nd_core/nd_core.h"
#include "../user/nd_core/nd_file.h"

int g_shutdown = 0;

static void
__handle_event(my_thread_t *t, my_socket_t *sk)
{
    GD_DEF_MSG_VEC(mv, 64);

    gdapi_xdp_socket_recv(sk->s, &mv, exdp_txrx_flag_zero_copy);
    gdapi_xdp_socket_rx_recycle(sk->s, &mv);

    t->stats.pkts += mv.comp_cnt;
}

static void
__busy_run(my_thread_t *t)
{
    nd_uint64_t last_tms, cur_tms, last_pkts, loop_cnt;
    my_socket_t *sk;

    loop_cnt = 0;
    last_pkts = t->stats.pkts;
    last_tms = nd_get_ts();

    while(!g_shutdown) {
        if (loop_cnt >= 100000) {
            loop_cnt = 0;
            cur_tms = nd_get_ts();
            if (cur_tms - last_tms >= 1000*1000) {
                float dt = (cur_tms - last_tms) / (1000.0 * 1000.0);
                float pps = t->stats.pkts - last_pkts;
                pps = pps / dt;
                my_log("busy mode: tid=%d, if_name=%s, qid=%d, pps=%.2f\n", 
                    t->tid, t->nic->if_name, t->qid, pps);
                last_pkts = t->stats.pkts;
                last_tms = cur_tms;
            }
        }

        for (sk = t->sks; sk; sk = sk->next) {
            __handle_event(t, sk);
            loop_cnt++;
        }
    }
}

static void
__poll_run(my_thread_t *t)
{
    my_socket_t *sk;
    int efd, i, n;
    nd_uint64_t last_tms, cur_tms, last_pkts;
    struct epoll_event ee[1024];

    efd = epoll_create(1024);

    for (sk = t->sks; sk; sk = sk->next) {
        struct epoll_event e;
        int fd;
        e.events = EPOLLIN;
        e.data.ptr = sk;
	    fd = gdapi_xdp_socket_get_fd(sk->s);
	    epoll_ctl(efd, EPOLL_CTL_ADD, fd, &e);
	    my_log("epoll add: fd=%d\n", fd);
    }

    last_pkts = t->stats.pkts;
    last_tms = nd_get_ts();

    while(!g_shutdown) {
        cur_tms = nd_get_ts();
        if (cur_tms - last_tms >= 1000*1000) {
            float dt = (cur_tms - last_tms) / (1000.0 * 1000.0);
            float pps = t->stats.pkts - last_pkts;
            pps = pps / dt;
            my_log("poll mode: tid=%d, if_name=%s, qid=%d, pps=%.2f\n", 
                    t->tid, t->nic->if_name, t->qid, pps);
            last_pkts = t->stats.pkts;
            last_tms = cur_tms;
        }

        n = epoll_wait(efd, ee, sizeof(ee)/sizeof(ee[0]), 100);
        if (n == 0)
            continue;
        if (n < 0) {
            my_log("epoll wait error: %s\n", strerror(errno));
            continue;
        }
        for (i = 0; i < n; ++i) {
			sk = ee[i].data.ptr;
			__handle_event(t, sk);
		}
    }

    close(efd);
}

static void
__run(my_thread_t *t)
{
    if (t->ctx->busy_poll)
        __busy_run(t);
    else 
        __poll_run(t);
}

static void 
__exit_app(int signal)
{
	g_shutdown = 1;
}

static void
print_arg()
{
	static const char *str = "test_xdp_s [option]:\n"
							 "     -c: config file path\n"
							 "     -h: help\n"
							 "eg: ./test_xdp_s -c ./config/test_xdp_s.cfg\n";
	my_log("%s", str);
}

static int
parse_arg(my_xdp_context_t *ctx, int argc, char **argv)
{
	int opt;

	while ((opt = getopt(argc, argv, "c:h")) != -1) {
		switch (opt) {
		case 'c':
			my_log("-c, cfg_fn = %s\n", optarg);
			ctx->cfg_fn = optarg;
			break;
		case 'h':
			print_arg();
			break;
		}
	}

	if (!ctx->cfg_fn || !ctx->cfg_fn[0]) {
		my_log("unset -c [cfg_fn]\n");
		return -1;
	}

	return 0;
}

int
main(int argc, char **argv)
{
    my_xdp_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));

    ctx.is_svr = 1;

    if (argc < 2) {
        print_arg();
        return -1;
    }

    if (0 != parse_arg(&ctx, argc, argv)) {
        my_log("parse_arg failed\n");
        print_arg();
        return -1;
    }

    ctx.signal_cb = __exit_app;
    ctx.thread_fun_cb = __run;

    my_main(&ctx, argc, argv);

    return 0;
}
