/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/09/16
 * Note:		
 *
 */
#ifdef __ND_WIN32__
#include "getopt.h"
#endif

#include "my_prot.h"
#include <sys/epoll.h>

#include "my_tools.h"
#include "../user/nd_core/nd_core.h"
#include "../user/nd_core/nd_file.h"

typedef struct {
        nd_uint64_t in_pkts, in_bytes;
        nd_uint64_t out_pkts, out_bytes;
        nd_uint64_t min_rtt, max_rtt, sum_rtt, rtt_cnt;
        nd_uint64_t last_tm;
}my_stats_t;

static ND_INLINE void
mystats_reset(my_stats_t *t)
{
    memset(t, 0, sizeof(my_stats_t));
    t->min_rtt = -1;
}

struct my_thread_s;

typedef struct {
    int fd;
    int rd_pos;
    int wr_pos;
    nd_uint64_t ping_cnt, pong_cnt;
    nd_uint64_t snd_us;
    struct my_thread_s *th;

    unsigned can_wr:1;
    unsigned error:1;
    unsigned connect_ok:1;
}my_socket_t;

typedef struct my_thread_s{
    pthread_t th;
    my_socket_t *sk;
    int sk_size;
    int active_sk_cnt;
    int tid;
    int efd;
    my_stats_t stats;
    char *snd_buf;
    char *rcv_buf;
}my_thread_t;

typedef struct 
{
    int ping_data_len;
    int ack_data_len;
    nd_uint64_t ping_cnt;
    nd_uint64_t stats_inter_sec;
    struct sockaddr_in svr_addr;
    int cnn_cnt;

    /// thread
    my_thread_t *ths;
    int ths_cnt;
    int shutdown;

    nd_spinlock_t stats_lock;
    my_stats_t stats;
}my_config_t;

my_config_t g_config;

static int
__global_init()
{
#ifdef _WIN32
	WSADATA wsa_data;
	WSAStartup(0x0201, &wsa_data);
#endif

    nd_spinlock_init(&g_config.stats_lock);

    return 0;
}

static void
__global_uninit()
{
    nd_spinlock_destroy(&g_config.stats_lock);
}

static void
print_arg()
{
	static const char *str = "test_tcp_c [option]:\n"
                             "     -a: server ip:port\n"
                             "     -n: max connecntions\n"
							 "     -d: ping data length (b: bytes, k: KB, m: MB)\n"
                             "     -i: thread count\n"
                             "     -C: ping count \n"
                             "     -k: ack_data_len \n"
                             "     -S: stats_inter_sec(u, m, s) \n"
							 "     -h: help\n"
							 "eg: ./test_tcp_c -a 192.168.189.128:5000 -n 10 -i i -d 64B -k 64B -S 1s\n";
	my_log("%s", str);
}

static int
parse_arg(int argc, char **argv)
{
    int saddr_valid = 0;
    int has_ack_data_len = 0;
	int opt;

    g_config.stats_inter_sec = 1;
    g_config.ping_cnt = -1;

	while ((opt = getopt(argc, argv, "a:d:i:n:k:S:C:h")) != -1) {
		switch (opt) {
        case 'C':
			my_log("-C, ping_cnt = %s\n", optarg);
			g_config.ping_cnt = atoi(optarg);
			break;
        case 'n':
			my_log("-n, cnn_cnt = %s\n", optarg);
			g_config.cnn_cnt = atoi(optarg);
			break;
        case 'i':
			my_log("-i, ths_cnt = %s\n", optarg);
			g_config.ths_cnt = atoi(optarg);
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

                if (g_config.ping_data_len < MY_GDXQ_HEAD_SIZE)
                    g_config.ping_data_len = MY_GDXQ_HEAD_SIZE;
                if (g_config.ping_data_len > MY_GDXQ_MAX_BUF_SIZE)
                    g_config.ping_data_len = MY_GDXQ_MAX_BUF_SIZE;

				my_log("-d, ping_data_len = %d\n", g_config.ping_data_len);
			}
			break;
        case 'k':
			{
                has_ack_data_len = 1;
				g_config.ack_data_len = my_parser_bytes_str(optarg);

                if (g_config.ack_data_len < MY_GDXQ_HEAD_SIZE)
                    g_config.ack_data_len = MY_GDXQ_HEAD_SIZE;
                if (g_config.ack_data_len > MY_GDXQ_MAX_BUF_SIZE)
                    g_config.ack_data_len = MY_GDXQ_MAX_BUF_SIZE;

				my_log("-k, ack_data_len = %d\n", g_config.ack_data_len);
			}
			break;
        case 'S':
			my_log("-S, stats_inter_sec = %s\n", optarg);
			g_config.stats_inter_sec = my_parser_usec_str(optarg) / 1000000;
            if (g_config.stats_inter_sec < 1)
                g_config.stats_inter_sec = 1;

			break;
		case 'h':
			print_arg();
			break;
		}
	}

    if(g_config.cnn_cnt < 1) {
        printf("-n, invalid cnn_cnt\n");
        return -1;
    }

    if (g_config.ths_cnt < 1)
        g_config.ths_cnt = 1;

    if(g_config.ths_cnt > g_config.cnn_cnt) {
        g_config.ths_cnt = g_config.cnn_cnt;
        my_log("-i, ths_cnt = %d\n", g_config.ths_cnt);
    }

    if (!saddr_valid) {
		my_log("unset -a\n");
		return -1;
	}

	if (g_config.ping_data_len == 0) {
		my_log("unset -d\n");
		return -1;
	}

    if (!has_ack_data_len) {
        g_config.ack_data_len = g_config.ping_data_len;
        my_log("-k, ack_data_len = %d\n", g_config.ack_data_len);
    }

	return 0;
}

static void
__printf_stats(nd_uint64_t tm_us)
{
    my_stats_t st;
    char snd_rate[64], rcv_rate[64];
    double tm = tm_us / 1000000.0;

    nd_spinlock_lock(&g_config.stats_lock);
    memcpy(&st, &g_config.stats, sizeof(my_stats_t));
    mystats_reset(&g_config.stats);
    nd_spinlock_unlock(&g_config.stats_lock);

    //if (st.rtt_cnt == 0) return;

    my_rate_to_str(st.out_bytes / tm, snd_rate);
    my_rate_to_str(st.in_bytes / tm, rcv_rate);

    my_log("qps=%lu, bw(send)=%s, bw(recv)=%s, ave_rtt=%lu, min_rtt=%lu, max_rtt=%lu\n", 
            (nd_uint64_t)(st.rtt_cnt / tm),
            snd_rate,
            rcv_rate,
            st.rtt_cnt ? st.sum_rtt / st.rtt_cnt : 0,
            st.min_rtt == -1 ? 0 : st.min_rtt,
            st.max_rtt
            );
}

static int
__send_ping(my_socket_t *sk)
{
    int r;

    if (!sk->can_wr || sk->error)
        return 0;

    if (sk->wr_pos == 0) {
        if (sk->ping_cnt == g_config.ping_cnt){
            return 0;
        }

        sk->snd_us = nd_get_ts();
    }

    r = my_tcp_send(sk->fd, 
            sk->th->snd_buf + sk->wr_pos, 
            g_config.ping_data_len - sk->wr_pos);

    if (r > 0) {
        sk->th->stats.out_bytes += r;
        sk->wr_pos += r;
        if (sk->wr_pos == g_config.ping_data_len) {
            sk->wr_pos = 0;
            sk->can_wr = 0;
            sk->ping_cnt++;
            sk->th->stats.out_pkts++;
        }
    }
    if (r < 0) {
        if (r == -2) {
        }
        else {
            sk->error = 1;
        }
    }

    return r;
}

static void 
__conn_close(my_socket_t *sk)
{
    if (sk->fd == -1)
        return;

    epoll_ctl(sk->th->efd, EPOLL_CTL_DEL, sk->fd, NULL);
    socket_close(sk->fd);
    sk->fd = -1;

    sk->th->active_sk_cnt--;
}

static void
__conn_write_cb(evutil_socket_t fd, short event, void *arg)
{
	my_socket_t *sk = (my_socket_t*)arg;

	__send_ping(sk);
}

static int
__do_conn_read(my_socket_t *sk)
{
    int r = 0;

	for(;;) {
        r = my_tcp_recv(sk->fd, 
                sk->th->rcv_buf + sk->rd_pos, 
                g_config.ack_data_len - sk->rd_pos);

        if (r <= 0)
            break;

        sk->th->stats.in_bytes += r;
        sk->rd_pos += r;

        if (r >= MY_GDXQ_HEAD_SIZE) {
            /// check packet
            my_gdxq_header_t hd;
            hd.len = nd_ntohl(*(nd_uint32_t*)sk->th->rcv_buf);
            hd.ack_len = nd_ntohl(*((nd_uint32_t*)sk->th->rcv_buf + 1));

            if (hd.len != g_config.ack_data_len || hd.ack_len != 0) {
                my_log("__conn_read_cb: error, invalid len or ack_len\n");
                nd_assert(0);
                return -1;
            }
        }

        if (sk->rd_pos == g_config.ack_data_len) {
            nd_uint64_t rtt;
            sk->rd_pos = 0;
            sk->can_wr = 1;
            sk->th->stats.in_pkts++;
            sk->pong_cnt++;

            rtt = nd_get_ts() - sk->snd_us;

            sk->th->stats.rtt_cnt++;
            sk->th->stats.sum_rtt += rtt;

            if (rtt < sk->th->stats.min_rtt)
                sk->th->stats.min_rtt = rtt;

            if (rtt > sk->th->stats.max_rtt)
                sk->th->stats.max_rtt = rtt;

            if (sk->pong_cnt == g_config.ping_cnt){
                my_log("ping completed ...\n");
                return -5;
            }

            __send_ping(sk);
        }
    }
    
    return r;
}

static void
__conn_read_cb(evutil_socket_t fd, short event, void *arg)
{
    int r;
	my_socket_t *sk = (my_socket_t*)arg;

    /// read event is EV_PERSIST

    r = __do_conn_read(sk);

    if (r <= 0 && r != -2) {
        sk->error = 1;
        __conn_close(sk);
    }
}

static void
__connect_cb(my_socket_t *sk)
{
    sk->th->active_sk_cnt++;
    
    struct epoll_event e;
    e.events = EPOLLIN | EPOLLOUT | EPOLLET;
    e.data.ptr = sk;
    epoll_ctl(sk->th->efd, EPOLL_CTL_MOD, sk->fd, &e);

    sk->can_wr = 1;
    __send_ping(sk);
}

static int
__connect_i(my_socket_t *sk)
{
	int r;

	sk->fd = my_socket_create(AF_INET, SOCK_STREAM, 
        (struct sockaddr*)&g_config.svr_addr, 
        sizeof(g_config.svr_addr));

	if (-1 == sk->fd ) {
		my_log("__connect_i: my_socket_create failed\n");
		return -1;
	}

    socket_set_noblock(sk->fd, 1);

    struct epoll_event e;
    e.events = EPOLLOUT | EPOLLET;
    e.data.ptr = sk;
    epoll_ctl(sk->th->efd, EPOLL_CTL_ADD, sk->fd, &e);

    r = connect(sk->fd, (struct sockaddr*)&g_config.svr_addr, sizeof(g_config.svr_addr));
    if (r == -1) {
        if (errno == EINPROGRESS ||
			errno == EAGAIN) {
			return 0;
		}

        my_log("__connect_i: connect failed\n");
        return -1;
    }

	return 0;
}

static int
__connect(my_thread_t *t)
{
    int i;
    for (i = 0; i < t->sk_size; i++) {
        __connect_i(&t->sk[i]);
    }
}

static void*
__thread_fun(void *arg)
{
    struct epoll_event ee[128];
    my_thread_t *t = (my_thread_t*)arg;
    t->tid = nd_gettid();

    my_log("enter __thread_fun: tid=%d\n", t->tid);

    __connect(t);

    while (!g_config.shutdown) {
        int n = epoll_wait(ins->efd, ee, sizeof(ee)/sizeof(ee[0]), 5);
        if (n < 1) continue;

        for (i = 0; i < n; i++) {
            my_socket_t *sk = ee[i].data.ptr;

            if (!sk->connect_ok) {
                sk->connect_ok = 1;
                __connect_cb(sk);
                continue;
            }

            if (ee[i].events & EPOLLIN)
                __conn_read_cb(sk);

            if (ee[i].events & EPOLLOUT) {
                __conn_write_cb(sk);
            }
        }
    }
    
    my_log("leave __thread_fun: tid=%d\n", t->tid);
    return NULL;
}

static void
__thread_tick_tmo_cb(evutil_socket_t fd, short event, void *arg)
{
    my_thread_t *th = (my_thread_t*)arg;
    my_stats_t *dst = &g_config.stats;
    my_stats_t *src = &th->stats;

    if (src->rtt_cnt == 0)
        return;

    nd_spinlock_lock(&g_config.stats_lock);

    dst->in_pkts += src->in_pkts;
    dst->out_pkts += src->out_pkts;
    dst->in_bytes += src->in_bytes;
    dst->out_bytes += src->out_bytes;

    dst->sum_rtt += src->sum_rtt;
    dst->rtt_cnt += src->rtt_cnt;

    if (dst->max_rtt < src->max_rtt)
        dst->max_rtt = src->max_rtt;

    if (dst->min_rtt > src->min_rtt)
        dst->min_rtt = src->min_rtt;

    nd_spinlock_unlock(&g_config.stats_lock);

    mystats_reset(src);
}

static int
__init_th(my_thread_t *th, int sk_size)
{
    int i;
    th->sk_size = sk_size;

    th->efd = epoll_create(1024);
    if (th->efd == -1) {
        my_log("epoll_create error");
        return -1;
    }

    th->snd_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    th->rcv_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);

    *(nd_uint32_t*)th->snd_buf = nd_htonl(g_config.ping_data_len);
    *((nd_uint32_t*)th->snd_buf + 1) = nd_htonl(g_config.ack_data_len);

    th->sk = calloc(th->sk_size, sizeof(my_socket_t));
    for (i = 0; i < th->sk_size; i++) {
        my_socket_t *sk = &th->sk[i];
        sk->fd = -1;
        sk->th = th;
    }

    return 0;
}

static void
__uinit_th(my_thread_t *th)
{
    int i;

    if (th->sk) {
        for (i = 0; i < th->sk_size; i++) {
            if (th->sk[i].fd != -1) {
                socket_close(th->sk[i].fd);
            }
        }

        free(th->sk);
    }

    if (th->snd_buf) free(th->snd_buf);
    if (th->rcv_buf) free(th->rcv_buf);

    if (th->efd) close(th->efd);
}

static int
__create_th()
{
    int ave, end, i;
    ave = g_config.cnn_cnt / g_config.ths_cnt;
    end = ave + g_config.cnn_cnt % g_config.ths_cnt;

    g_config.ths = calloc(g_config.ths_cnt, sizeof(my_thread_t));

    for (i = 0; i < g_config.ths_cnt; i++) {
        __init_th(&g_config.ths[i], i == g_config.ths_cnt - 1 ? end : ave);
        pthread_create(&g_config.ths[i].th, 0, __thread_fun, &g_config.ths[i]);
    }

    return 0;
}

static void
__wait_th()
{
    int i;

    if (!g_config.ths)
        return;

    for (i = 0; i < g_config.ths_cnt; i++) {
        pthread_join(g_config.ths[i].th, NULL);
        __uinit_th(&g_config.ths[i]);
    }
}

void signal_cb(int signal)
{
    int i;

    g_config.shutdown = 1;
}

int
main(int argc, char **argv)
{
    nd_uint64_t last_tm, curr_tm;

    memset(&g_config, 0, sizeof(g_config));

    if (argc < 2) {
        print_arg();
        return -1;
    }

    if (0 != parse_arg(argc, argv)) {
		printf("parse_arg error\n");
		print_arg();
		return -1;
	}

    signal(SIGINT, signal_cb);
    signal(SIGTERM, signal_cb);
	signal(SIGABRT, signal_cb);

    if (0 != __global_init()) {
        printf("__global_init error\n");
		return -1;
    }

	__create_th();

    curr_tm = last_tm = nd_get_ts();

    while (!g_config.shutdown) {
        nd_sleep(10);

        curr_tm = nd_get_ts();
        if (curr_tm - last_tm >= g_config.stats_inter_sec * 1000*1000) {
            __printf_stats(curr_tm - last_tm);
            last_tm = curr_tm;     
        }
    }

    __wait_th();

do_end:
    __global_uninit();
	printf("app exit\n");
	return 0;
}