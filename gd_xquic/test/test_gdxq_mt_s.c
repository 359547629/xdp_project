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

struct my_thread_s;

typedef struct 
{
    int bind_port;
    int cnn_cnt;

    /// thread
    struct my_thread_s *ths;
    int ths_cnt;
    int shutdown;
    int th_pos;

    struct gdxq_env *env;
    struct gdxq_env_param env_param;
    int udp_lb;
}my_config_t;

my_config_t g_config;

typedef struct my_channel_s{
    struct my_thread_s *th;
    struct gdxq_channel *ch;
    nd_queue_t sk_lst;
    char *snd_buf;
    char *rcv_buf;
    nd_queue_t qnode;
}my_channel_t;

typedef struct my_socket_s{
    
    my_channel_t *my_ch;
    struct gdxq_stream *st;
    int rd_pos;
    int wr_pos;
    struct my_thread_s *th;
    nd_queue_t qnode;

    my_gdxq_header_t hd;
    char *snd_buf;
    char *rcv_buf;

    unsigned can_wr:1;
    unsigned error:1;
    unsigned is_get_hd : 1; 
}my_socket_t;

static my_socket_t*
__sk_create(my_channel_t*my_ch)
{
    my_socket_t *sk = calloc(1, sizeof(*sk));
    if (!sk) return NULL;

    sk->th = my_ch->th;
    sk->snd_buf = my_ch->snd_buf;
    sk->rcv_buf = my_ch->rcv_buf;

    nd_queue_insert_tail(&my_ch->sk_lst, &sk->qnode);

    return sk;
}

static void
__sk_destroy(my_socket_t *sk) {
    if (!sk) return;
    if (sk->st) gdxq_api_stream_close(sk->st, 0);
    free(sk);
}

my_channel_t*
__mych_create(struct my_thread_s *th)
{
    my_channel_t *my_ch = calloc(1, sizeof(*my_ch));
    if (!my_ch) return NULL;

    my_ch->th = th;
    my_ch->snd_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    my_ch->rcv_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    nd_queue_init(&my_ch->sk_lst);

    return my_ch;
}

void
__mych_destroy(my_channel_t *my_ch)
{
    if (!my_ch) return;

    if (my_ch->ch) {
        nd_queue_t *que;
        my_socket_t *sk;

        while (!nd_queue_is_empty(&my_ch->sk_lst)) {
            que = nd_queue_head(&my_ch->sk_lst);
            sk = nd_queue_data(que, my_socket_t, qnode);
            nd_queue_remove(que);

            __sk_destroy(sk);
        }

        gdxq_api_channel_close(my_ch->ch, 0);
    }

    if (my_ch->snd_buf) free(my_ch->snd_buf);
    if (my_ch->rcv_buf) free(my_ch->rcv_buf);
    free(my_ch);
}


typedef struct my_thread_s{
    pthread_t th;
    int active_sk_cnt;
    int tid;

    nd_queue_t sk_active_lst;

    nd_mutex_t sk_backlog_lock;
    nd_queue_t sk_backlog_lst;

    nd_mutex_t		cdt_mutex;
	nd_cond_t		cdt;
}my_thread_t;

static void
__wakeup_th(my_thread_t *th);

void on_accept_channe(void *cb_ctx, struct gdxq_channel *new_ch);

static void
print_arg()
{
	static const char *str = "test_gdxq_mt_s [option]:\n"
                             "     -c: config file path\n"
                             "     -b: udp bind port\n"
                             "     -B: udp bind addr, when use_udp = on\n"
                             "     -U: use_udp = on\n"
                             "     -I: ins thread cnt\n"
                             "     -p: xdp poll mode\n"

                             "     -i: thread count\n"
							 "     -h: help\n"
							 "eg: ./test_gdxq_mt_s -c ./config/test_gdxq_mt_s.cfg -b 6000 -I 4 -i 1 \n";
	my_log("%s", str);
}

static int
parse_arg(int argc, char **argv)
{
	int opt, i, baddr_valid = 0;
    struct gdxq_ins_group_param ins_param;

    memset(&ins_param, 0, sizeof(ins_param));
    ins_param.is_svr = 1;

	while ((opt = getopt(argc, argv, "c:b:B:I:X:i:UYph")) != -1) {
		switch (opt) {
        case 'c':
			my_log("-c, cfg_fn = %s\n", optarg);
			g_config.env_param.cfg_fn = optarg;
			break;
        case 'b':
			my_log("-b, bind_port = %s\n", optarg);
			ins_param.bind_port = atoi(optarg);
			break;
        case 'B':
			my_log("-B, bind addr = %s\n", optarg);
			if (0 != my_parser_addr_str(optarg, (struct sockaddr *)&ins_param.udp_bind_addr, 0))
			{
				printf("-B, invalid bind addr\n");
				return -1;
			}
            ins_param.bind_port = nd_ntohs(ins_param.udp_bind_addr.sin_port);
			baddr_valid = 1;
			break;
        case 'I':
			my_log("-I, ins thread cnt = %s\n", optarg);
			ins_param.cnt = atoi(optarg);
            g_config.env_param.max_group_item_cnt = atoi(optarg);
			break;
        case 'p':
			my_log("-p, xdp poll on\n");
			ins_param.busy_poll = 0;
			break;
        case 'U':
			my_log("-U, use_udp = on\n");
			g_config.env_param.use_udp = 1;
			break;
        case 'Y':
			my_log("-Y, udp_lb = on\n");
			g_config.udp_lb = 1;
			break;

        case 'i':
			my_log("-i, ths_cnt = %s\n", optarg);
			g_config.ths_cnt = atoi(optarg);
			break;
		case 'h':
			print_arg();
			break;
		}
	}

    if (g_config.ths_cnt < 1)
        g_config.ths_cnt = 1;

    if (g_config.env_param.use_udp && !baddr_valid) {
		my_log("unset -B, use_udp =o n\n");
		return -1;
	}

    if (g_config.env_param.use_udp && g_config.udp_lb) {
        ins_param.bind_port_cnt = ins_param.cnt;
    }

    g_config.env_param.ins_param_cnt = 1;

    g_config.env_param.ins_param = calloc(g_config.env_param.ins_param_cnt, sizeof(struct gdxq_ins_group_param));
    for (i = 0; i < g_config.env_param.ins_param_cnt; i++) {
        struct gdxq_ins_group_param *ip = &g_config.env_param.ins_param[i];
        memcpy(ip, &ins_param, sizeof(ins_param));
        ip->bind_port = ins_param.bind_port;

        ip->listener_cb.cb_ctx = NULL;
        ip->listener_cb.on_accept_channel = on_accept_channe;
    } 

	return 0;
}

static int
__send_ack(my_socket_t *sk)
{
    int r;
    unsigned char fin = 0;

    if (!sk->can_wr || sk->error)
        return 0;

    r = gdxq_api_stream_send(sk->st, 
            sk->snd_buf + sk->wr_pos, 
            sk->hd.ack_len - sk->wr_pos, fin);

    if (r > 0) {
        //my_log("send %d\n", r);
        sk->wr_pos += r;
        if (sk->wr_pos == sk->hd.ack_len ) {
            sk->wr_pos = 0;
            sk->can_wr = 0;
        }
    }

    if (r < 0) {
        sk->error = 1;
    }

    return r;
}

static int 
__do_read(my_socket_t *sk)
{
    int r = 0;
    unsigned char fin;

    for(;;) {
        r = gdxq_api_stream_recv(sk->st, 
                sk->rcv_buf + sk->rd_pos, 
                MY_GDXQ_MAX_BUF_SIZE - sk->rd_pos, &fin);

        //my_log("recv %d\n", r);

        if (r <= 0)
            break;
   
        sk->rd_pos += r;

        if (!sk->is_get_hd) {
            if (sk->rd_pos >= MY_GDXQ_HEAD_SIZE) {
                sk->is_get_hd = 1;
                sk->hd.len = nd_ntohl(*(nd_uint32_t*)sk->rcv_buf);
                sk->hd.ack_len = nd_ntohl(*((nd_uint32_t*)sk->rcv_buf + 1));
                if (sk->hd.len > MY_GDXQ_MAX_BUF_SIZE ||
                    sk->hd.ack_len > MY_GDXQ_MAX_BUF_SIZE) {

                    my_log("__do_conn_read: error, invalid len or ack_len\n");
                    nd_assert(0);
                    return -1;
                }

                *(nd_uint32_t*)sk->snd_buf = nd_htonl(sk->hd.ack_len);
                *((nd_uint32_t*)sk->snd_buf + 1) = nd_htonl(0);
            }
        }
        if (sk->is_get_hd){
            if (sk->rd_pos == sk->hd.len) {
                sk->rd_pos = 0;
                sk->can_wr = 1;
                __send_ack(sk);
            }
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
    //my_socket_t *sk = (my_socket_t *)cb_ctx;
    my_log("[callback] on_stream_open\n");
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

    __send_ack(sk);
    return 0;
}

void on_channel_connected(void *cb_ctx, struct gdxq_channel *ch)
{
    //my_channel_t *my_ch = (my_channel_t *)cb_ctx;
    my_log("[callback] on_channel_connected\n");
}

void on_channel_close(void *cb_ctx, struct gdxq_channel *ch)
{
    my_channel_t *my_ch = (my_channel_t *)cb_ctx;
    //my_log("[callback] on_channel_close\n");
}

void on_channel_signal(void *cb_ctx, struct gdxq_channel *ch, int user_sig_val, void *user_sig_data)
{
    //my_channel_t *my_ch = (my_channel_t *)cb_ctx;
    my_log("[callback] on_channel_signal\n");
}

void on_new_streamn(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    my_channel_t *my_ch = (my_channel_t *)cb_ctx;
    struct gdxq_stream_callback cb;
    my_socket_t *sk = __sk_create(my_ch);

    my_log("[callback] on_new_streamn\n");

    sk->st = st;

    cb.on_stream_close = on_stream_close;
    cb.on_stream_open = on_stream_open;
    cb.on_stream_read = on_stream_read;
    cb.on_stream_write = on_stream_write;

    cb.cb_ctx = sk;
    gdxq_api_stream_set_cb(st, &cb);
}

static int
__conn_bind_thread(struct gdxq_channel *ch)
{
    my_thread_t *th;
    my_channel_t* my_ch;
    struct gdxq_channel_callback cb;

    th = &g_config.ths[g_config.th_pos++ % g_config.ths_cnt];
    my_ch = __mych_create(th);
    if (!my_ch) return -1;

    my_ch->ch = ch;
    
    cb.on_channel_close = on_channel_close;
    cb.on_channel_connected = on_channel_connected;
    cb.on_channel_signal = on_channel_signal;
    cb.on_new_streamn = on_new_streamn;
    cb.cb_ctx = my_ch;

    gdxq_api_channel_set_cb(ch, &cb);

    nd_mutex_lock(&th->sk_backlog_lock);
    nd_queue_insert_tail(&th->sk_backlog_lst, &my_ch->qnode);
    nd_mutex_unlock(&th->sk_backlog_lock);

    __wakeup_th(th);
    return 0;
}

void on_accept_channe(void *cb_ctx, struct gdxq_channel *new_ch)
{
    my_log("[callback] on_accept_channe\n");
    __conn_bind_thread(new_ch);
}

static void
__thread_process_backlog_list(my_thread_t *th)
{
    nd_mutex_lock(&th->sk_backlog_lock);

    while (!nd_queue_is_empty(&th->sk_backlog_lst)) {
        nd_queue_t *node = nd_queue_head(&th->sk_backlog_lst);
        //my_socket_t *sk = nd_container_of(node, my_socket_t, qnode);

        nd_queue_remove(node);
        nd_queue_insert_tail(&th->sk_active_lst, node);

        //my_log("__thread_process_backlog_list: tid=%d\n", th->tid);
    }

    nd_mutex_unlock(&th->sk_backlog_lock); 
}

static void*
__thread_fun(void *arg)
{
    my_thread_t *t = (my_thread_t*)arg;
    t->tid = nd_gettid();

    my_log("enter __thread_fun: tid=%d\n", t->tid);

    while (!g_config.shutdown) {
        nd_mutex_lock(&t->cdt_mutex);
        nd_cond_wait(&t->cdt);
        nd_mutex_unlock(&t->cdt_mutex);

        __thread_process_backlog_list(t);
    }
    
    my_log("leave __thread_fun: tid=%d\n", t->tid);
    return NULL;
}

static int
__init_th(my_thread_t *th)
{
    nd_queue_init(&th->sk_active_lst);
    nd_queue_init(&th->sk_backlog_lst);
    nd_mutex_init(&th->sk_backlog_lock);

    nd_mutex_init(&th->cdt_mutex);
	nd_cond_init(&th->cdt, &th->cdt_mutex);

    return 0;
}

static void
__uinit_th(my_thread_t *th)
{
    /// TODO: destroy @th->sk_active_lst
    /// TODO: destroy @th->sk_backlog_lst
    if (1) {
        nd_mutex_lock(&th->sk_backlog_lock);

        while (!nd_queue_is_empty(&th->sk_backlog_lst)) {
            nd_queue_t *node = nd_queue_head(&th->sk_backlog_lst);
            my_channel_t *mych = nd_container_of(node, my_channel_t, qnode);

            nd_queue_remove(node);
            __mych_destroy(mych);
        }

        nd_mutex_unlock(&th->sk_backlog_lock); 
    }

    if (1) {
        while (!nd_queue_is_empty(&th->sk_active_lst)) {
            nd_queue_t *node = nd_queue_head(&th->sk_active_lst);
            my_channel_t *mych = nd_container_of(node, my_channel_t, qnode);

            nd_queue_remove(node);
            __mych_destroy(mych);
        }
    }

    nd_mutex_destroy(&th->sk_backlog_lock);

    nd_cond_destroy(&th->cdt);
	nd_mutex_destroy(&th->cdt_mutex);
}


static int
__create_th()
{
    int i;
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
        pthread_join(g_config.ths[i].th, NULL);
        __uinit_th(&g_config.ths[i]);
    }
}

static void
__wakeup_th(my_thread_t *th)
{
    nd_mutex_lock(&th->cdt_mutex);
    nd_cond_signal(&th->cdt);
    nd_mutex_unlock(&th->cdt_mutex);
}

void signal_cb(int signal)
{
    int i;

    g_config.shutdown = 1;

    if (!g_config.ths)
        return;

    for (i = 0; i < g_config.ths_cnt; i++) {
        my_thread_t *th = &g_config.ths[i];
        __wakeup_th(th);
    }
}

static int
__global_init()
{
    g_config.ths = calloc(g_config.ths_cnt, sizeof(my_thread_t));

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
    if (g_config.ths) free(g_config.ths);

    if (g_config.env) {
        gdxq_api_env_destroy(g_config.env);
    }

    if (g_config.env_param.ins_param)
        free(g_config.env_param.ins_param);
}

int
main(int argc, char **argv)
{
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

    __wait_th();

do_end:
    __global_uninit();
	printf("app exit\n");
	return 0;
}