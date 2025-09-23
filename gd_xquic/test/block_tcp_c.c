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
    int tid;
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
    nd_uint64_t ping_inter_msec;
    struct sockaddr_in svr_addr;
    struct sockaddr_in bind_addr;
    int bindaddr_valid;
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
                             "     -b: bind addr, ip:port\n"
                             "     -n: max connecntions\n"
							 "     -d: ping data length (b: bytes, k: KB, m: MB)\n"
                             "     -i: thread count\n"
                             "     -C: ping count \n"
                             "     -k: ack_data_len \n"
                             "     -P: stats_inter_sec(u, m, s) \n"
                             "     -P: ping_inter_msec(u, m, s) \n"
							 "     -h: help\n"
							 "eg: ./test_tcp_c -a 192.168.189.128:5000 -n 10 -i i -d 64B -k 64B -P 1s -S 1s\n";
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

	while ((opt = getopt(argc, argv, "a:d:b:n:k:S:C:P:h")) != -1) {
		switch (opt) {
        case 'C':
			my_log("-C, ping_cnt = %s\n", optarg);
			g_config.ping_cnt = atoi(optarg);
			break;
        case 'n':
			my_log("-n, cnn_cnt = %s\n", optarg);
			g_config.ths_cnt = g_config.cnn_cnt = atoi(optarg);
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
        case 'b':
			my_log("-b, bind addr = %s\n", optarg);
			if (0 != my_parser_addr_str(optarg, (struct sockaddr *)&g_config.bind_addr, 0))
			{
				printf("-b, invalid bind addr\n");
				return -1;
			}
            g_config.bindaddr_valid = 1;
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
        case 'P':
			my_log("-P, ping_inter_msec = %s\n", optarg);
			g_config.ping_inter_msec = my_parser_usec_str(optarg) / 1000;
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

    while (!g_config.shutdown) {

        my_log("my_tcp_send begin...\n");
        r = my_tcp_send(sk->fd, 
                sk->th->snd_buf + sk->wr_pos, 
                g_config.ping_data_len - sk->wr_pos);

        my_log("my_tcp_send end, r=%d\n", r);

        if (r > 0) {
            sk->th->stats.out_bytes += r;
            sk->wr_pos += r;
            if (sk->wr_pos == g_config.ping_data_len) {
                sk->wr_pos = 0;
                sk->can_wr = 0;
                sk->ping_cnt++;
                sk->th->stats.out_pkts++;
                break;
            }
        }
        if (r < 0) {
            if (r == -2) {
                continue;
            }
            else {
                sk->error = 1;
                break;
            }
        }
    }

    return r;
}

static void 
__conn_close(my_socket_t *sk)
{
    if (sk->fd == -1)
        return;

    socket_close(sk->fd);
    sk->fd = -1;
}


static int
__do_conn_read(my_socket_t *sk)
{
    int r = 0;

	while (!g_config.shutdown) {

        my_log("my_tcp_recv begin...\n");
        r = my_tcp_recv(sk->fd, 
                sk->th->rcv_buf + sk->rd_pos, 
                g_config.ack_data_len - sk->rd_pos);

        my_log("my_tcp_recv end, r=%d\n", r);

        if (r == -2) 
            continue;

        if (r <= 0) {
            sk->error = 1;
            break;
        }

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
                sk->error = 1;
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
                sk->error = 1;
                return -5;
            }

            break;
        }
    }
    
    return r;
}

static int
__connect(my_thread_t *t)
{
	int r;
    my_socket_t *sk = t->sk;

	sk->fd = my_socket_create(AF_INET, SOCK_STREAM, 
        (struct sockaddr*)&g_config.svr_addr, 
        sizeof(g_config.svr_addr));

	if (-1 == sk->fd ) {
		my_log("__connect_i: my_socket_create failed\n");
		return -1;
	}

    if (g_config.bindaddr_valid) {
        int r = bind(s, (struct sockaddr *)&g_config.bind_addr, sizeof(g_config.bind_addr));
        if (r != 0) {
            my_log("bind error");
        }
    }

    my_log("__connect begin...\n");

    r = connect(sk->fd, (struct sockaddr*)&g_config.svr_addr, sizeof(g_config.svr_addr));
    my_log("__connect end, r=%d\n", r);
    if (r == -1) {
        my_log("__connect_i: connect failed, err=%d\n", errno);
        return -1;
    }

    sk->can_wr = 1;

	return 0;
}

static void*
__thread_fun(void *arg)
{
    my_thread_t *t = (my_thread_t*)arg;
    t->tid = nd_gettid();
    my_socket_t *sk = t->sk;

    my_log("enter __thread_fun: tid=%d\n", t->tid);

    if (0 != __connect(t))
        goto end;

    while (!g_config.shutdown && !sk->error) {
        if (g_config.ping_inter_msec)
            nd_sleep(g_config.ping_inter_msec);
            
        __send_ping(sk);
        if (sk->error) break;
        __do_conn_read(sk);
    }

end:  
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
__init_th(my_thread_t *th)
{
    th->snd_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    th->rcv_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);

    *(nd_uint32_t*)th->snd_buf = nd_htonl(g_config.ping_data_len);
    *((nd_uint32_t*)th->snd_buf + 1) = nd_htonl(g_config.ack_data_len);

    th->sk = calloc(1, sizeof(my_socket_t));
    th->sk->fd = -1;
    th->sk->th = th;

    return 0;
}

static void
__uinit_th(my_thread_t *th)
{
    int i;

    if (th->sk) {
        free(th->sk);
    }

    if (th->snd_buf) free(th->snd_buf);
    if (th->rcv_buf) free(th->rcv_buf);
}

static int
__create_th()
{
    g_config.ths = calloc(g_config.ths_cnt, sizeof(my_thread_t));

    for (i = 0; i < g_config.ths_cnt; i++) {
        __init_th(&g_config.ths[i]);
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
        if (g_config.ths[i].sk && g_config.ths[i].sk->fd != -1) {
            my_socket_close(g_config.ths[i].sk->fd);
            g_config.ths[i].sk->fd = -1;
        }
    }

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