/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/16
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

typedef struct 
{
    int ping_data_len;
    int ping_inter_tm;
    struct sockaddr_in svr_addr;
}my_xdpc_config_t;

my_xdpc_config_t g_config;
int g_shutdown = 0;

static void
__handle_event(my_thread_t *t, my_socket_t *sk, unsigned char *buf)
{
    int r, i = 64;
    struct sockaddr_in la;
    memcpy(&la, &sk->local_addr, sizeof(la));

    for (i = 0; i < 64; i++) {
        la.sin_port = htons(t->ctx->udp_bind_port + i);
        r = gdapi_xdp_socket_send(sk->s, 
                buf, 
                g_config.ping_data_len, 
                &g_config.svr_addr,
                &la,
                0);

        if (r > 0)
            t->stats.pkts++;

        if (r < 0)
            break;
    }
}

static void
__busy_run(my_thread_t *t, unsigned char *buf)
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
            __handle_event(t, sk, buf);
            loop_cnt++;
        }
    }
}

static void
__poll_run(my_thread_t *t, unsigned char *buf)
{
    my_socket_t *sk;
    int efd, i, n;
    nd_uint64_t last_tms, cur_tms, last_pkts, last_snd_tm;
    struct epoll_event ee[1024];

    efd = epoll_create(1024);

    for (sk = t->sks; sk; sk = sk->next) {
        struct epoll_event e;
        int fd;
        e.events = EPOLLOUT;
        e.data.ptr = sk;
	    fd = gdapi_xdp_socket_get_fd(sk->s);
	    epoll_ctl(efd, EPOLL_CTL_ADD, fd, &e);
	    my_log("epoll add: fd=%d\n", fd);
    }

    last_pkts = t->stats.pkts;
    last_tms = nd_get_ts();
    last_snd_tm = last_tms;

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

        if (g_config.ping_inter_tm && cur_tms - last_snd_tm < g_config.ping_inter_tm) {
            nd_uint64_t tm =  g_config.ping_inter_tm - (cur_tms - last_snd_tm);
            nd_sleep(tm / 1000);
        }

        n = epoll_wait(efd, ee, sizeof(ee)/sizeof(ee[0]), 0);
        if (n == 0)
            continue;
        if (n < 0) {
            my_log("epoll wait error: %s\n", strerror(errno));
            continue;
        }
        for (i = 0; i < n; ++i) {
			sk = ee[i].data.ptr;
			__handle_event(t, sk, buf);
		}

        last_snd_tm = nd_get_ts();
    }

    close(efd);
}

static void
__run(my_thread_t *t)
{
    unsigned char buf[2048];
    unsigned int i;
    for (i = 0; i < 2048; i++) {
        buf[i] = i & 0xFF;
    }

    if (t->ctx->busy_poll)
        __busy_run(t, buf);
    else 
        __poll_run(t, buf);
}

static void 
__exit_app(int signal)
{
	g_shutdown = 1;
}

static void
print_arg()
{
	static const char *str = "test_xdp_c [option]:\n"
							 "     -c: config file path\n"
                             "     -a: server ip:port\n"
							 "     -d: ping data length (b: bytes, k: KB, m: MB)\n"
							 "     -t: ping intertimer(s, ms, us)\n"
							 "     -h: help\n"
							 "eg: ./test_xdp_c -c ./config/test_xdp_s.cfg a 192.168.134.128:5678 -d 64B -t 1s\n";
	my_log("%s", str);
}

static int
parse_arg(my_xdp_context_t *ctx, int argc, char **argv)
{
    int saddr_valid = 0;
	int opt;

	while ((opt = getopt(argc, argv, "c:a:d:t:h")) != -1) {
		switch (opt) {
		case 'c':
			my_log("-f, cfg_fn = %s\n", optarg);
			ctx->cfg_fn = optarg;
			break;
        case 'a':
			my_log("-a, server addr = %s\n", optarg);
			if (0 != my_parser_addr_str(optarg, (struct sockaddr *)&g_config.svr_addr, 0))
			{
				printf("-a, invalid server addr\n");
				return -1;
			}
			saddr_valid = 1;
			break;
		case 'd':
			{
				g_config.ping_data_len = my_parser_bytes_str(optarg);
				if (g_config.ping_data_len > 1460)
					g_config.ping_data_len = 1460;
					
				my_log("-d, data_len = %d\n", g_config.ping_data_len);
			}
			break;
		case 't':
			{
				g_config.ping_inter_tm = my_parser_usec_str(optarg);
				my_log("-t, ping_inter_tm = %d(us)\n", g_config.ping_inter_tm);
			}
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

    if (!saddr_valid)
	{
		my_log("unset -a\n");
		return -1;
	}
	if (g_config.ping_data_len == 0)
	{
		my_log("unset -d\n");
		return -1;
	}

	return 0;
}

int
main(int argc, char **argv)
{
    my_xdp_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));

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
