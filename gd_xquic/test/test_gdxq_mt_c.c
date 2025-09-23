/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2023/02/13
 * Note:		
 *
 */
#ifdef __ND_WIN32__
#include "getopt.h"
#endif

#include "../gdxq/gdxq_api.h"
#include "my_prot.h"
#include "my_tools.h"
#include "../user/nd_core/nd_core.h"
#include "../user/nd_core/nd_file.h"

typedef struct {
        nd_uint64_t in_pkts, in_bytes;
        nd_uint64_t out_pkts, out_bytes;
        nd_uint64_t min_rtt, max_rtt, sum_rtt, rtt_cnt;
        nd_uint64_t last_tm;
        nd_spinlock_t stats_lock;
        char *snd_buf;
        char *rcv_buf;
}my_stats_t;

static ND_INLINE void
mystats_reset(my_stats_t *t)
{
    t->in_pkts = 0;
    t->in_bytes = 0;
    t->out_pkts = 0;
    t->out_bytes = 0;

    t->min_rtt = -1;
    t->max_rtt = 0;
    t->sum_rtt = 0;
    t->rtt_cnt = 0;
    t->last_tm = 0;
}

static ND_INLINE void
mystats_init(my_stats_t *t)
{
    mystats_reset(t);
    nd_spinlock_init(&t->stats_lock);
}

static ND_INLINE void
mystats_uninit(my_stats_t *t)
{
    if (t->snd_buf) free(t->snd_buf);
    if (t->rcv_buf) free(t->rcv_buf);

    nd_spinlock_destroy(&t->stats_lock);
}

struct my_thread_s;
struct my_channel_s;

typedef struct {
    struct my_thread_s *th;
    struct my_channel_s *my_ch;
    struct gdxq_stream *st;
    int rd_pos;
    int wr_pos;
    nd_uint64_t ping_cnt, pong_cnt;
    nd_uint64_t snd_us;
    nd_queue_t qnode;

    unsigned can_wr:1;
    unsigned error:1;
}my_socket_t;

typedef struct my_channel_s{
    struct my_thread_s *th;
    struct gdxq_channel *ch;
    nd_queue_t sk_lst;
    int init_sk_cnt;
}my_channel_t;

typedef struct my_thread_s{
    pthread_t th;
    my_channel_t *ch_lst;
    int ch_size;
    int st_size;
    int active_sk_cnt;
    int tid;
    my_stats_t stats;
    
}my_thread_t;

typedef struct 
{
    int ping_data_len;
    int ack_data_len;
    nd_uint64_t ping_cnt;
    nd_uint64_t stats_inter_sec;
    struct sockaddr_in svr_addr;
    int cnn_cnt;

    //
    struct gdxq_env *env;
    struct gdxq_env_param env_param;

    /// thread
    my_thread_t *ths;
    int ths_cnt;
    int shutdown;
    int udp_lb;
    int bind_port;

    int nstream_per_ch;

    my_stats_t stats;

    my_stats_t *stats_table;
}my_config_t;

my_config_t g_config;

static int
__global_init()
{
    int i;

    mystats_init(&g_config.stats);

    g_config.stats_table = malloc(sizeof(my_stats_t) * g_config.env_param.ins_param_cnt);

    for (i = 0; i < g_config.env_param.ins_param_cnt; i++) {
        my_stats_t *ms = &g_config.stats_table[i];
        mystats_init(ms);
        ms->snd_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
        ms->rcv_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);

        *(nd_uint32_t*)ms->snd_buf = nd_htonl(g_config.ping_data_len);
        *((nd_uint32_t*)ms->snd_buf + 1) = nd_htonl(g_config.ack_data_len);
    }

    g_config.env = gdxq_api_env_create(&g_config.env_param);
    if (!g_config.env) {
        my_log("gdxq_api_env_create failed\n");
        return -1;
    }

    return 0;
}

static void
__global_uninit()
{
    int i;

    if (g_config.env) {
        gdxq_api_env_destroy(g_config.env);
    }

    mystats_uninit(&g_config.stats);
    for (i = 0; i < g_config.env_param.ins_param_cnt; i++) {
        mystats_uninit(&g_config.stats_table[i]);
    }
    free(g_config.stats_table);

    if (g_config.env_param.ins_param)
        free(g_config.env_param.ins_param);
}

static void
print_arg()
{
	static const char *str = "test_gdxq_mt_c [option]:\n"
                             "     -c: config file path\n"
                             "     -b: udp bind port\n"
                             "     -B: udp bind addr, when use_udp = on\n"
                             "     -U: use_udp = on\n"
                             "     -I: ins thread cnt\n"
                             "     -p: xdp poll mode\n"
                             "     -a: server ip:port\n"
                             "     -n: max connecntions\n"
                             "     -N: num streams per connecntion\n"
							 "     -d: ping data length (b: bytes, k: KB, m: MB)\n"
                             "     -i: thread count\n"
                             "     -C: ping count \n"
                             "     -k: ack_data_len \n"
                             "     -S: stats_inter_sec(u, m, s) \n"
							 "     -h: help\n"
							 "eg: ./test_gdxq_mt_c -c ./config/test_gdxq_mt_c.cfg -b 6000 -I 4 -a 192.168.189.128:5000 -n 10 -i 1 -d 64B -k 64B -S 1s\n";
	my_log("%s", str);
}

static int
parse_arg(int argc, char **argv)
{
    int saddr_valid = 0, baddr_valid = 0;
    int has_ack_data_len = 0;
	int opt, i;
    struct gdxq_ins_group_param ins_param;

    memset(&ins_param, 0, sizeof(ins_param));
    ins_param.cnt = 1;
    ins_param.is_svr = 0;

    g_config.stats_inter_sec = 1;
    g_config.ping_cnt = -1;

	while ((opt = getopt(argc, argv, "c:b:B:I:a:d:i:n:k:S:C:N:UYph")) != -1) {
		switch (opt) {
        case 'c':
			my_log("-c, cfg_fn = %s\n", optarg);
			g_config.env_param.cfg_fn = optarg;
			break;
        case 'b':
			my_log("-b, bind_port = %s\n", optarg);
			ins_param.bind_port = atoi(optarg);
            g_config.bind_port = atoi(optarg);
			break;
        case 'B':
			my_log("-B, bind addr = %s\n", optarg);
			if (0 != my_parser_addr_str(optarg, (struct sockaddr *)&ins_param.udp_bind_addr, 0))
			{
				printf("-B, invalid bind addr\n");
				return -1;
			}
            ins_param.bind_port = nd_ntohs(ins_param.udp_bind_addr.sin_port);
            g_config.bind_port = ins_param.bind_port;
			baddr_valid = 1;
			break;
        case 'I':
			my_log("-I, ins thread cnt = %s\n", optarg);
			g_config.env_param.ins_param_cnt = atoi(optarg);
            g_config.env_param.max_group_item_cnt = atoi(optarg);
			break;
        case 'U':
			my_log("-U, use_udp = on\n");
			g_config.env_param.use_udp = 1;
			break;
        case 'Y':
			my_log("-Y, udp_lb = on\n");
			g_config.udp_lb = 1;
			break;
        case 'N':
			my_log("-N, num streams per connecntion = %s\n", optarg);
			g_config.nstream_per_ch = atoi(optarg);
			break;
        case 'p':
			my_log("-p, xdp poll on\n");
			ins_param.busy_poll = 0;
			break;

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

    if(ins_param.bind_port < 1) {
        printf("-b, invalid bind_port\n");
        return -1;
    }

    if (!saddr_valid) {
		my_log("unset -a\n");
		return -1;
	}

    if (g_config.env_param.use_udp && !baddr_valid) {
		my_log("unset -B, use_udp =o n\n");
		return -1;
	}

	if (g_config.ping_data_len == 0) {
		my_log("unset -d\n");
		return -1;
	}

    if (g_config.nstream_per_ch == 0)
        g_config.nstream_per_ch = 1;

    if (g_config.env_param.ins_param_cnt < 1)
        g_config.env_param.ins_param_cnt = 1;

    g_config.env_param.ins_param = calloc(g_config.env_param.ins_param_cnt, sizeof(struct gdxq_ins_group_param));
    for (i = 0; i < g_config.env_param.ins_param_cnt; i++) {
        struct gdxq_ins_group_param *ip = &g_config.env_param.ins_param[i];
        memcpy(ip, &ins_param, sizeof(ins_param));
        ip->bind_port = ins_param.bind_port + i;
        ip->udp_bind_addr.sin_port = nd_htons(ip->bind_port);
    } 

    if (g_config.ths_cnt < 1)
        g_config.ths_cnt = 1;

    if(g_config.ths_cnt > g_config.cnn_cnt) {
        g_config.ths_cnt = g_config.cnn_cnt;
        my_log("-i, ths_cnt = %d\n", g_config.ths_cnt);
    } 

    if (!has_ack_data_len) {
        g_config.ack_data_len = g_config.ping_data_len;
        my_log("-k, ack_data_len = %d\n", g_config.ack_data_len);
    }

	return 0;
}

static void
__cal_stats()
{
    int i;
    my_stats_t *dst = &g_config.stats;

    for (i = 0; i < g_config.env_param.ins_param_cnt; i++) {
        my_stats_t *src = &g_config.stats_table[i];

        //if (src->rtt_cnt == 0)
         //   continue;

        nd_spinlock_lock(&src->stats_lock);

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

        mystats_reset(src);
        nd_spinlock_unlock(&src->stats_lock);
    }
}

static void
__printf_stats(nd_uint64_t tm_us)
{
    my_stats_t *st;
    char snd_rate[64], rcv_rate[64];
    double tm = tm_us / 1000000.0;

    __cal_stats();
    st = &g_config.stats;

    my_rate_to_str(st->out_bytes / tm, snd_rate);
    my_rate_to_str(st->in_bytes / tm, rcv_rate);

    my_log("qps=%lu, bw(send)=%s, bw(recv)=%s, ave_rtt=%lu, min_rtt=%lu, max_rtt=%lu\n", 
            (nd_uint64_t)(st->rtt_cnt / tm),
            snd_rate,
            rcv_rate,
            st->rtt_cnt ? st->sum_rtt / st->rtt_cnt : 0,
            st->min_rtt == -1 ? 0 : st->min_rtt,
            st->max_rtt
            );

    mystats_reset(&g_config.stats);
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

    my_stats_t *stats;
    int idx = gdxq_api_channel_get_ins_idx(sk->my_ch->ch);
    if (idx < 0) {
        my_log("gdxq_api_channel_get_ins_idx: error\n");
        nd_assert(0);
        return -1;
    }

    stats = &g_config.stats_table[idx];
    char *snd_buf = stats->snd_buf;

    r = gdxq_api_stream_send(sk->st, 
            snd_buf + sk->wr_pos, 
            g_config.ping_data_len - sk->wr_pos, 0);

    //my_log("send %d\n", r);
    if (r > 0) {

        //nd_spinlock_lock(&stats->stats_lock);
        //stats->out_bytes += r;
        //nd_spinlock_unlock(&stats->stats_lock);
        
        sk->wr_pos += r;
        if (sk->wr_pos == g_config.ping_data_len) {
            sk->wr_pos = 0;
            sk->can_wr = 0;
            sk->ping_cnt++;
            //nd_spinlock_lock(&stats->stats_lock);
            //stats->out_pkts++;
            //nd_spinlock_unlock(&stats->stats_lock);
        }
    }

    return r;
}

static int
__do_read(my_socket_t *sk)
{
    int r = 0;
    unsigned char fin = 0;
    my_stats_t *stats;
    int idx = gdxq_api_channel_get_ins_idx(sk->my_ch->ch);
    if (idx < 0) {
        my_log("gdxq_api_channel_get_ins_idx: error\n");
        nd_assert(0);
        return -1;
    }

    stats = &g_config.stats_table[idx];
    char *rcv_buf = stats->rcv_buf;

	for(;;) {
        r = gdxq_api_stream_recv(sk->st, 
                rcv_buf + sk->rd_pos, 
                g_config.ack_data_len - sk->rd_pos, &fin);

        if (r <= 0)
            break;

        sk->rd_pos += r;
        //my_log("recv %d\n", r);

        if (sk->rd_pos >= MY_GDXQ_HEAD_SIZE) {
            /// check packet
            my_gdxq_header_t hd;
            hd.len = nd_ntohl(*(nd_uint32_t*)rcv_buf);
            hd.ack_len = nd_ntohl(*((nd_uint32_t*)rcv_buf + 1));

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
            
            sk->pong_cnt++;

            if (1) {
                rtt = nd_get_ts() - sk->snd_us;

                nd_spinlock_lock(&stats->stats_lock);
                stats->in_bytes += g_config.ack_data_len;
                stats->in_pkts++;
                stats->rtt_cnt++;
                stats->sum_rtt += rtt;
                if (rtt < stats->min_rtt)
                    stats->min_rtt = rtt;

                if (rtt > stats->max_rtt)
                    stats->max_rtt = rtt;

                /// 為減少鎖次數
                stats->out_bytes += g_config.ping_data_len;
                stats->out_pkts++;

                nd_spinlock_unlock(&stats->stats_lock);
            }

            if (sk->pong_cnt == g_config.ping_cnt){
                my_log("ping completed ...\n");
                return -5;
            }

            __send_ping(sk);
        }
    }
    
    return r;
}

void on_stream_close(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_socket_t *sk = (my_socket_t *)cb_ctx;
    sk->error = 1;

    my_log("[callback] on_stream_close\n");
}

void on_stream_open(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_socket_t *sk = (my_socket_t *)cb_ctx;
    //my_log("[callback] on_stream_open\n");
    //__send_ping(sk);
}
    /// 0: ok   -1: error
int on_stream_read(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_socket_t *sk = (my_socket_t *)cb_ctx;
    //my_log("[callback] on_stream_read\n");
    __do_read(sk);
    return 0;
}

int on_stream_write(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_socket_t *sk = (my_socket_t *)cb_ctx;
    //my_log("[callback] on_stream_write\n");

    __send_ping(sk);
    return 0;
}

void on_channel_connected(void *cb_ctx, struct gdxq_channel *ch)
{
    my_channel_t *my_ch = (my_channel_t *)cb_ctx;
    struct gdxq_stream_callback cb;
    int i;

    //my_log("[callback] on_channel_connected\n");

    nd_assert(ch == my_ch->ch);

    cb.on_stream_close = on_stream_close;
    cb.on_stream_open = on_stream_open;
    cb.on_stream_read = on_stream_read;
    cb.on_stream_write = on_stream_write;

    //my_log("stream cnt=%d, tid=%d\n", my_ch->init_sk_cnt, nd_gettid());
    
    for (i = 0; i < my_ch->init_sk_cnt; i++) {
        my_socket_t *sk = calloc(1, sizeof(my_socket_t));
        sk->my_ch = my_ch;
        sk->th = my_ch->th;

        cb.cb_ctx = sk;

        sk->st = gdxq_api_stream_create(ch, &cb);
        if (!sk->st) {
            my_log("gdxq_api_stream_create failed\n");
            free(sk);
            continue;;
        }

        nd_queue_insert_tail(&my_ch->sk_lst, &sk->qnode);

        sk->can_wr = 1;  
        gdxq_api_stream_open(sk->st);
    }
}

void on_channel_close(void *cb_ctx, struct gdxq_channel *ch)
{
    my_channel_t *my_ch = (my_channel_t *)cb_ctx;
    my_log("[callback] on_channel_close\n");
}

void on_channel_signal(void *cb_ctx, struct gdxq_channel *ch, int user_sig_val, void *user_sig_data)
{
    my_channel_t *my_ch = (my_channel_t *)cb_ctx;
    my_log("[callback] on_channel_signal\n");
}

void on_new_streamn(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_channel_t *my_ch = (my_channel_t *)cb_ctx;
    //my_log("[callback] on_new_streamn\n");
}

static int 
__connect_i(my_channel_t *my_ch)
{
    int r;
    struct gdxq_channel_callback cb;
    cb.on_channel_close = on_channel_close;
    cb.on_channel_connected = on_channel_connected;
    cb.on_channel_signal = on_channel_signal;
    cb.on_new_streamn = on_new_streamn;

    cb.cb_ctx = my_ch;

    my_ch->ch = gdxq_api_channel_create(g_config.env, &cb);
    if (!my_ch->ch) {
        my_log("gdxq_api_channel_create failed\n");
        return -1;
    }

    struct sockaddr_in svr_addr;
    memcpy(&svr_addr, &g_config.svr_addr, sizeof(struct sockaddr_in));
    int ins_id = gdxq_api_channel_get_ins_idx(my_ch->ch);
    if (g_config.udp_lb) {
        int port = nd_ntohs(g_config.svr_addr.sin_port) + ins_id;
        svr_addr.sin_port = nd_htons(port);
    }
    r = gdxq_api_channel_connect(my_ch->ch, &svr_addr);
    if (0 != r) {
        my_log("gdxq_api_channel_connect failed\n");
        return -1;
    }
    return 0;
}

static int
__connect(my_thread_t *th)
{
    int i;

    //my_log("channel cnt=%d, tid=%d\n", th->ch_size, nd_gettid());

    for (i = 0; i < th->ch_size; i++) {
        my_channel_t *ch = &th->ch_lst[i];
        __connect_i(ch);
    }
}

static void*
__thread_fun(void *arg)
{
    nd_uint64_t last_tm, curr_tm;
    my_thread_t *t = (my_thread_t*)arg;
    t->tid = nd_gettid();

    my_log("enter __thread_fun: tid=%d\n", t->tid);

    __connect(t);

    curr_tm = last_tm = nd_get_ts();

    while (!g_config.shutdown) {
        nd_sleep(10);

        curr_tm = nd_get_ts();
        if (curr_tm - last_tm >= g_config.stats_inter_sec * 1000*1000) {
            last_tm = curr_tm;     
        }
    }
    
    my_log("leave __thread_fun: tid=%d\n", t->tid);
    return NULL;
}

static int
__init_th(my_thread_t *th, int st_size)
{
    int i, j, ave_st_cnt, end_st_cnt = 0;

    th->st_size = st_size;

    if (g_config.nstream_per_ch == -1) {
        th->ch_size = g_config.env_param.ins_param_cnt;
        if (th->ch_size > st_size)
            th->ch_size = st_size;

        ave_st_cnt = st_size / th->ch_size;
        if (st_size % th->ch_size)
            end_st_cnt = (st_size % th->ch_size);
    }
    else {
        ave_st_cnt = g_config.nstream_per_ch;
        th->ch_size = st_size / ave_st_cnt;
        if (st_size % ave_st_cnt) {
            th->ch_size++;
            end_st_cnt = (st_size % ave_st_cnt);
        } 
    }
 

    th->ch_lst = calloc(th->ch_size, sizeof(my_channel_t));
    for (i = 0; i < th->ch_size; i++) {
        my_channel_t *my_ch = &th->ch_lst[i];
        my_ch->th = th;
        my_ch->init_sk_cnt = ave_st_cnt;
        if (end_st_cnt && (i == th->ch_size - 1))
            my_ch->init_sk_cnt = end_st_cnt;

        nd_queue_init(&my_ch->sk_lst);
    }

    return 0;
}

static void
__uinit_th(my_thread_t *th)
{
    int i;

    if (th->ch_lst) {
        for (i = 0; i < th->ch_lst; i++) {
            my_channel_t *my_ch = &th->ch_lst[i];
            if (my_ch) {
                nd_queue_t *que;
                my_socket_t *sk;

                while (!nd_queue_is_empty(&my_ch->sk_lst)) {
                    que = nd_queue_head(&my_ch->sk_lst);
                    sk = nd_queue_data(que, my_socket_t, qnode);
                    nd_queue_remove(que);

                    if (sk->st)
                        gdxq_api_stream_close(sk->st, 0);

                    free(sk);
                }

                if (my_ch->ch)
                    gdxq_api_channel_close(my_ch->ch, 0);
            }
        }

        free(th->ch_lst);
    }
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

    if (!g_config.ths)
        return;

    for (i = 0; i < g_config.ths_cnt; i++) {
        ;
    }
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