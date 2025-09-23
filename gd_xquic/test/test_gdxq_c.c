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

#include "my_gdxq_framework.h"
#include "my_tools.h"
#include "../user/nd_core/nd_core.h"
#include "../user/nd_core/nd_file.h"

typedef struct 
{
    int ping_data_len;
    int ack_data_len;
    nd_uint64_t ping_cnt;
    nd_uint64_t stats_inter_sec;
    struct sockaddr_in svr_addr;
    int bind_port;
    int poll_mode;
    int ths_cnt;
    int cnn_cnt;
}my_gdxq_config_t;

my_gdxq_config_t g_config;
int g_shutdown = 0;

struct my_gdxq_channel_data_s;

typedef struct 
{
    struct my_gdxq_channel_data_s *ch_data;
    struct gdxq_stream *st;
    int rd_pos;
    int wr_pos;
    nd_uint64_t ping_cnt, pong_cnt;
    nd_uint64_t snd_us;
    unsigned can_wr:1;
}my_stream_data_t;

typedef struct my_gdxq_channel_data_s
{
    my_gdxq_thread_t *t;
    struct gdxq_channel *ch;
    my_stream_data_t *st_lst;
    int st_lst_size;
    int active_st_lst_size;
    int connected;
    nd_uint64_t last_snd_us;
    char *snd_buf;
    char *rcv_buf;
}my_gdxq_channel_data_t;

typedef struct my_gdxq_ins_data_s
{
    my_gdxq_thread_t *t;
    my_gdxq_channel_data_t *ch;
}my_gdxq_ins_data_t;

static void 
__exit_app(int signal)
{
	g_shutdown = 1;
}

static void
print_arg()
{
	static const char *str = "test_gdxq_c [option]:\n"
							 "     -c: config file path\n"
                             "     -a: server ip:port\n"
                             "     -n: max connecntions\n"
							 "     -d: ping data length (b: bytes, k: KB, m: MB)\n"
                             "     -C: ping count \n"
                             "     -k: ack_data_len \n"
                             "     -i: thread count\n"
                             "     -b: udp bind port\n"
                             "     -p: poll mode\n"
                             "     -S: stats_inter_sec(u, m, s) \n"
							 "     -h: help\n"
							 "eg: ./test_gdxq_c -c ./config/test_gdxq_c.cfg -a 192.168.189.128:5000 -n 10 -d 64B -k 64B -S 1s -i 1 -b 6000 -p\n";
	my_log("%s", str);
}

static int
parse_arg(my_gdxq_context_t *ctx, int argc, char **argv)
{
    int saddr_valid = 0;
    int has_ack_data_len = 0;
	int opt;

    g_config.stats_inter_sec = 1;
    g_config.ping_cnt = -1;

	while ((opt = getopt(argc, argv, "c:a:d:i:k:b:n:S:C:ph")) != -1) {
		switch (opt) {
		case 'c':
			my_log("-c, cfg_fn = %s\n", optarg);
			ctx->env_param.cfg_fn = optarg;
			break;
        case 'C':
			my_log("-C, ping_cnt = %s\n", optarg);
			g_config.ping_cnt = atoi(optarg);
			break;
        case 'n':
			my_log("-n, cnn_cnt = %s\n", optarg);
			g_config.cnn_cnt = atoi(optarg);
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
        case 'i':
			my_log("-i, ths_cnt = %s\n", optarg);
			g_config.ths_cnt = atoi(optarg);
			break;
        case 'b':
			my_log("-b, bind_port = %s\n", optarg);
			g_config.bind_port = atoi(optarg);
			break;
        case 'p':
			my_log("-p, poll_mode on\n");
			g_config.poll_mode = 1;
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

	if (!ctx->env_param.cfg_fn || !ctx->env_param.cfg_fn[0]) {
		my_log("unset -c [cfg_fn]\n");
		return -1;
	}

    if (g_config.ths_cnt < 1) {
        printf("-i, invalid ths_cnt\n");
        return -1;
    }

    if(g_config.cnn_cnt < 1) {
        printf("-n, invalid cnn_cnt\n");
        return -1;
    } 

    ctx->ths_cnt = g_config.ths_cnt;

    if (g_config.bind_port == 0) {
        printf("-b, invalid udp_bind_port\n");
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
__printf_stats(my_gdxq_thread_t *t, nd_uint64_t tm_us)
{
    char snd_rate[64], rcv_rate[64];
    double tm = tm_us / 1000000.0;

    my_rate_to_str(t->stats.out_bytes / tm, snd_rate);
    my_rate_to_str(t->stats.in_bytes / tm, rcv_rate);

    my_log("qps=%lu, bw(send)=%s, bw(recv)=%s, ave_rtt=%lu, min_rtt=%lu, max_rtt=%lu\n", 
        (nd_uint64_t)(t->stats.rtt_cnt / tm),
        snd_rate,
        rcv_rate,
        t->stats.rtt_cnt ? t->stats.sum_rtt / t->stats.rtt_cnt : 0,
        t->stats.min_rtt,
        t->stats.max_rtt
        );

    my_gdxq_thread_reset_stats(t);
}

static void
__run(my_gdxq_thread_t *t)
{
    nd_uint64_t curr_tm, last_tm;
    my_gdxq_ins_data_t *id = NULL;
    int tmo;

    id = calloc(1, sizeof(*id));
    gdxq_api_ins_set_udata(t->ins, id);

    id->t = t;
    id->ch = calloc(1, sizeof(*id->ch));
    id->ch->t = t;
    id->ch->snd_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    *(nd_uint32_t*)id->ch->snd_buf = nd_htonl(g_config.ping_data_len);
    *((nd_uint32_t*)id->ch->snd_buf + 1) = nd_htonl(g_config.ack_data_len);

    id->ch->rcv_buf = malloc(g_config.ping_data_len);
    id->ch->ch = gdxq_api_channel_create(t->ins, &g_config.svr_addr);
    if (!id->ch->ch) {
        my_log("gdxq_api_channel_create failed\n");
        goto out;
    }

    my_log("connect to ...\n");

    gdxq_api_channel_set_udata(id->ch->ch, id->ch);

    tmo = 10;
    curr_tm = last_tm = nd_get_ts();

    while (!g_shutdown && !t->shutdown) {
        gdxq_api_ins_run(t->ins, tmo);
        curr_tm = nd_get_ts();
        if (curr_tm - last_tm >= g_config.stats_inter_sec * 1000*1000) {
            __printf_stats(t, curr_tm - last_tm);
            last_tm = curr_tm;      
        }
    }

out:
    if (id) {
        free(id);
    }
}

static int
__send_ping(my_stream_data_t *myst)
{
    int r;

    if (!myst->can_wr)
        return 0;

    if (myst->wr_pos == 0) {
        if (myst->ping_cnt == g_config.ping_cnt){
            return 0;
        }

        myst->snd_us = nd_get_ts();
    }

    r = gdxq_api_stream_send(myst->st, 
            myst->ch_data->snd_buf + myst->wr_pos, 
            g_config.ping_data_len - myst->wr_pos, 
            0);

    if (r > 0) {
        myst->ch_data->t->stats.out_bytes += r;
        myst->wr_pos += r;
        if (myst->wr_pos == g_config.ping_data_len) {
            myst->wr_pos = 0;
            myst->can_wr = 0;
            myst->ping_cnt++;
            myst->ch_data->t->stats.out_pkts++;
        }
    }

    return r;
}

int on_stream_read(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    unsigned char fin;
    my_stream_data_t *myst;
    my_gdxq_thread_t *t;
    nd_uint64_t rtt;
    int r;

    myst = (my_stream_data_t*)gdxq_api_stream_get_udata(st);
    t = myst->ch_data->t;

    do {
        r = gdxq_api_stream_recv(st, 
                myst->ch_data->rcv_buf + myst->rd_pos, 
                g_config.ack_data_len - myst->rd_pos, 
                &fin);

        if (r > 0) {
            t->stats.in_bytes += r;
            myst->rd_pos += r;

            if (r >= MY_GDXQ_HEAD_SIZE) {
                /// check packet
                my_gdxq_header_t hd;
                hd.len = nd_ntohl(*(nd_uint32_t*)myst->ch_data->rcv_buf);
                hd.ack_len = nd_ntohl(*((nd_uint32_t*)myst->ch_data->rcv_buf + 1));

                if (hd.len != g_config.ack_data_len ||
                    hd.ack_len != 0) {

                    my_log("on_stream_read: error, invalid len or ack_len\n");
                    nd_assert(0);
                    return 0;
                }
            }

            if (myst->rd_pos == g_config.ack_data_len) {
                myst->rd_pos = 0;
                myst->can_wr = 1;
                t->stats.in_pkts++;
                myst->pong_cnt++;

                rtt = nd_get_ts() - myst->snd_us;

                t->stats.rtt_cnt++;
                t->stats.sum_rtt += rtt;

                if (rtt < t->stats.min_rtt)
                    t->stats.min_rtt = rtt;

                if (rtt > t->stats.max_rtt)
                    t->stats.max_rtt = rtt;

                if (myst->pong_cnt == g_config.ping_cnt){
                    gdxq_api_stream_close(st, 0);
                    my_log("app done ...\n");
                    return 0;
                }

                __send_ping(myst);
            }
        }

        if (myst->can_wr) {
            my_log("on_stream_read: error, myst->can_wr = 1\n");
            nd_assert(0);
        }
    }while(r > 0);
    
    return 0;
}

int on_stream_write(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_stream_data_t *myst;
    myst = (my_stream_data_t*)gdxq_api_stream_get_udata(st);

    __send_ping(myst);

	return 0;
}
void on_stream_accept(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    //my_log("on_stream_accept()\n");
}
void on_stream_close(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_stream_data_t *myst;
    myst = (my_stream_data_t*)gdxq_api_stream_get_udata(st);

    //my_log("on_stream_close()\n");

    if (--myst->ch_data->active_st_lst_size == 0)
        myst->ch_data->t->shutdown = 1;
}

void on_channel_accept(struct gdxq_ins *ins, struct gdxq_channel *ch)
{
    my_log("on_channel_accept()\n");
}

void on_channel_connected(struct gdxq_ins *ins, struct gdxq_channel *ch)
{
    my_gdxq_channel_data_t *ch_data = (my_gdxq_channel_data_t*)gdxq_api_channel_get_udata(ch);
    ch_data->st_lst_size = g_config.cnn_cnt;
    ch_data->st_lst = calloc(ch_data->st_lst_size, sizeof(my_stream_data_t));
    int i;

    my_log("connect ok\n");

    ch_data->connected = 1;

    for (i = 0; i < ch_data->st_lst_size; i++) {
        ch_data->st_lst[i].st = gdxq_api_stream_create(ch_data->ch);
        if (!ch_data->st_lst[i].st) {
            my_log("gdxq_api_stream_create failed\n");
            ch_data->t->shutdown = 1;
            break;
        }
        ch_data->st_lst[i].ch_data = ch_data;
        ch_data->st_lst[i].can_wr = 1;
        gdxq_api_stream_set_udata(ch_data->st_lst[i].st, &ch_data->st_lst[i]);

        ch_data->active_st_lst_size++;
    }

    for (i = 0; i < ch_data->st_lst_size; i++) {
        __send_ping(&ch_data->st_lst[i]);
    }
}

void on_channel_close(struct gdxq_ins *ins, struct gdxq_channel *ch)
{
    my_gdxq_channel_data_t *ch_data = (my_gdxq_channel_data_t*)gdxq_api_channel_get_udata(ch);
    if (ch_data) {
        if (!ch_data->connected) {
            my_log("connect failed\n");
        }
        if (ch_data->st_lst) {
            free(ch_data->st_lst);
        }
        free(ch_data->snd_buf);
        free(ch_data->rcv_buf);
        free(ch_data);
    }

    my_log("on_channel_close()\n");
}

int
main(int argc, char **argv)
{
    my_gdxq_context_t ctx;
    int i, bind_port;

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

    ctx.quic_cb.on_channel_accept = on_channel_accept;
    ctx.quic_cb.on_channel_connected = on_channel_connected;
    ctx.quic_cb.on_channel_close = on_channel_close;

    ctx.quic_cb.on_stream_read = on_stream_read;
    ctx.quic_cb.on_stream_write = on_stream_write;
    ctx.quic_cb.on_stream_accept = on_stream_accept;
    ctx.quic_cb.on_stream_close = on_stream_close;

    bind_port = g_config.bind_port;
    ctx.ins_param = calloc(ctx.ths_cnt, sizeof(struct gdxq_ins_group_param));
    for (i = 0; i < ctx.ths_cnt; i++) {
        ctx.ins_param[i].port = bind_port++;
        ctx.ins_param[i].busy_poll = !g_config.poll_mode;
        ctx.ins_param[i].quic_cb = &ctx.quic_cb;
    }

    ctx.signal_cb = __exit_app;
    ctx.thread_fun_cb = __run;

    my_gdxq_main(&ctx, argc, argv);

    free(ctx.ins_param);

    return 0;
}
