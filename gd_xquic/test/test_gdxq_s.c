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

typedef struct my_gdxq_ins_data_s
{
    my_gdxq_thread_t *t;
    char *snd_buf;
    char *rcv_buf;
    my_gdxq_header_t hd;
    unsigned is_get_hd:1;
}my_gdxq_ins_data_t;

typedef struct 
{
    struct my_gdxq_ins_data_s *ins_data;
    struct gdxq_stream *st;
    int rd_pos;
    int wr_pos;
    unsigned can_wr:1;
}my_stream_data_t;

typedef struct 
{
    int bind_port;
    int poll_mode;
    int ths_cnt;
    int cnn_cnt;
}my_gdxq_config_t;

my_gdxq_config_t g_config;
int g_shutdown = 0;

static void
__run(my_gdxq_thread_t *t)
{
    my_gdxq_ins_data_t *ins_data;
    int tmo = 10;

    ins_data = calloc(1, sizeof(my_gdxq_ins_data_t));
    ins_data->snd_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    ins_data->rcv_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    ins_data->t = t;

    gdxq_api_ins_set_udata(t->ins, ins_data);

    while (!g_shutdown && !t->shutdown) {
        gdxq_api_ins_run(t->ins, tmo);
    }

    free(ins_data->snd_buf);
    free(ins_data->rcv_buf);
    free(ins_data);
}

static void 
__exit_app(int signal)
{
	g_shutdown = 1;
}

static void
print_arg()
{
	static const char *str = "test_gdxq_s [option]:\n"
							 "     -c: config file path\n"
                             "     -i: thread count\n"
                             "     -b: udp bind port\n"
                             "     -p: poll mode\n"
							 "     -h: help\n"
							 "eg: ./test_gdxq_s -c ./config/test_gdxq_s.cfg -b 5000 -i 1 -p\n";
	my_log("%s", str);
}

static int
parse_arg(my_gdxq_context_t *ctx, int argc, char **argv)
{
	int opt;

	while ((opt = getopt(argc, argv, "c:i:b:ph")) != -1) {
		switch (opt) {
		case 'c':
			my_log("-f, cfg_fn = %s\n", optarg);
			ctx->env_param.cfg_fn = optarg;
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

    ctx->ths_cnt = g_config.ths_cnt;

    if (g_config.bind_port == 0) {
        printf("-b, invalid udp_bind_port\n");
        return -1;
    }

	return 0;
}

static int
__send_ack(my_stream_data_t *myst)
{
    int r;

    if (!myst->can_wr)
        return 0;

    r = gdxq_api_stream_send(myst->st, 
            myst->ins_data->snd_buf + myst->wr_pos, 
            myst->ins_data->hd.ack_len - myst->wr_pos, 
            0);

    if (r > 0) {
        myst->wr_pos += r;
        if (myst->wr_pos == myst->ins_data->hd.ack_len ) {
            myst->wr_pos = 0;
            myst->can_wr = 0;
        }
    }

    return r;
}

int on_stream_read(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    unsigned char fin;
    int r = 0;
    my_stream_data_t *sd;
    
    sd = (my_stream_data_t *)gdxq_api_stream_get_udata(st);

    do {
        r = gdxq_api_stream_recv(st, 
                sd->ins_data->rcv_buf + sd->rd_pos, 
                MY_GDXQ_MAX_BUF_SIZE - sd->rd_pos, 
                &fin);

        if (r > 0) {

            sd->rd_pos += r;

            if (!sd->ins_data->is_get_hd) {
                if (sd->rd_pos >= MY_GDXQ_HEAD_SIZE) {
                    sd->ins_data->is_get_hd = 1;
                    /// 多个stream 同时写 @rcv_buf 没有问题
                    sd->ins_data->hd.len = nd_ntohl(*(nd_uint32_t*)sd->ins_data->rcv_buf);
                    sd->ins_data->hd.ack_len = nd_ntohl(*((nd_uint32_t*)sd->ins_data->rcv_buf + 1));
                    if (sd->ins_data->hd.len > MY_GDXQ_MAX_BUF_SIZE ||
                        sd->ins_data->hd.ack_len > MY_GDXQ_MAX_BUF_SIZE) {
                            my_log("on_stream_read: error, invalid len or ack_len\n");
                            nd_assert(0);
                            return 0;
                    }

                    *(nd_uint32_t*)sd->ins_data->snd_buf = nd_htonl(sd->ins_data->hd.ack_len);
                    *((nd_uint32_t*)sd->ins_data->snd_buf + 1) = nd_htonl(0);
                }
            }
            
            if (sd->ins_data->is_get_hd) {
                if (sd->rd_pos == sd->ins_data->hd.len) {
                    sd->rd_pos = 0;
                    sd->can_wr = 1;
                    __send_ack(sd);
                }
            }

        }
    }while(r > 0);
    
    return 0;
}

int on_stream_write(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_stream_data_t *sd;
    
    sd = (my_stream_data_t *)gdxq_api_stream_get_udata(st);

    __send_ack(sd);

	return 0;
}
void on_stream_accept(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_stream_data_t *sd;
    sd = calloc(1, sizeof(my_stream_data_t));
    sd->st = st;
    sd->ins_data = (my_gdxq_ins_data_t*)gdxq_api_ins_get_udata(ins);

    gdxq_api_stream_set_udata(st, sd);
    my_log("on_stream_accept()\n");
}
void on_stream_close(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_stream_data_t *sd;
    
    sd = (my_stream_data_t *)gdxq_api_stream_get_udata(st);
    free(sd);

    my_log("on_stream_close()\n");
}

void on_channel_accept(struct gdxq_ins *ins, struct gdxq_channel *ch)
{
    my_log("on_channel_accept()\n");
}

void on_channel_connected(struct gdxq_ins *ins, struct gdxq_channel *ch)
{
    my_log("on_channel_connected()\n");
}

void on_channel_close(struct gdxq_ins *ins, struct gdxq_channel *ch)
{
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
