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
#include <event2/listener.h>
#include <event2/bufferevent.h>
#include <event2/buffer.h>
#include <event2/util.h>
#include <event2/event.h>
#include <event2/thread.h>

#include "my_tools.h"
#include "../user/nd_core/nd_core.h"
#include "../user/nd_core/nd_file.h"

struct my_thread_s;

typedef struct 
{
    int bind_port;
    int cnn_cnt;

    struct event_base *base;
    struct evconnlistener *listener;
    /// @tick_tm_ev: event loop 若没有任何事件会busy loop
    struct event *tick_tm_ev;

    /// thread
    struct my_thread_s *ths;
    int ths_cnt;
    int shutdown;
    int th_pos;
}my_config_t;

my_config_t g_config;

typedef struct my_socket_s{
    nd_queue_t qnode;
    int fd;
    int rd_pos;
    int wr_pos;
    struct my_thread_s *th;

    struct event *rd_ev;
	struct event *wr_ev;
    unsigned can_wr:1;
    unsigned error:1;
}my_socket_t;

typedef struct my_thread_s{
    pthread_t th;
    int active_sk_cnt;
    int tid;
    struct event_base *base;
    /// @tick_tm_ev: event loop 若没有任何事件会busy loop
    struct event *tick_tm_ev;
    char *snd_buf;
    char *rcv_buf;

    nd_queue_t sk_active_lst;

    nd_mutex_t sk_backlog_lock;
    nd_queue_t sk_backlog_lst;

    my_gdxq_header_t hd;
    unsigned is_get_hd : 1;
}my_thread_t;

static void
__listener_cb(struct evconnlistener *listener, evutil_socket_t fd,
                struct sockaddr *sa, int socklen, void *user_data);

static void
__global_tick_tmo_cb(evutil_socket_t fd, short event, void *arg);

static int
__global_init()
{
    struct sockaddr_in sin = { 0 };

    g_config.ths = calloc(g_config.ths_cnt, sizeof(my_thread_t));

	g_config.base = event_base_new();
	if (!g_config.base) {
		printf("event_base_new() error\n");
		return -1;
	}

	sin.sin_family = AF_INET;
	sin.sin_port = htons(g_config.bind_port);

	g_config.listener = evconnlistener_new_bind(g_config.base, __listener_cb, (void *)g_config.base,
		LEV_OPT_REUSEABLE | LEV_OPT_CLOSE_ON_FREE, -1,
		(struct sockaddr*)&sin,
		sizeof(sin));

	if (!g_config.listener) {
		printf("evconnlistener_new_bind() error\n");
		return -1;
	}

	printf("listen at %d\n", g_config.bind_port);

    ///  
    g_config.tick_tm_ev = event_new(g_config.base, -1, EV_TIMEOUT | EV_PERSIST, 
                            __global_tick_tmo_cb, g_config.base);

	if (g_config.tick_tm_ev) {
		struct timeval t = { 1, 0 };
		event_add(g_config.tick_tm_ev, &t);
	}

	return 0;
}

static void 
__conn_close(my_socket_t *sk)
{
    if (sk->fd == -1)
        return;

    evutil_closesocket(sk->fd);
    sk->fd = -1;

    if (sk->wr_ev) event_free(sk->wr_ev);
    if (sk->rd_ev) event_free(sk->rd_ev);

    sk->th->active_sk_cnt--;
    nd_queue_remove(&sk->qnode);
}

static void
__global_uninit()
{
	if (g_config.tick_tm_ev) event_free(g_config.tick_tm_ev);
	if (g_config.listener) evconnlistener_free(g_config.listener);
	if (g_config.base) event_base_free(g_config.base);
    if (g_config.ths) free(g_config.ths);
}

static int
__conn_bind_thread(int fd)
{
    my_thread_t *th;
    my_socket_t* sk;

    th = &g_config.ths[g_config.th_pos++ % g_config.ths_cnt];
    sk = calloc(1, sizeof(my_socket_t));
    sk->fd = fd;
    sk->th = th;

    nd_mutex_lock(&th->sk_backlog_lock);
    nd_queue_insert_tail(&th->sk_backlog_lst, &sk->qnode);
    nd_mutex_unlock(&th->sk_backlog_lock);

    event_base_loopexit(th->base, NULL);
    return 0;
}

static void
__listener_cb(struct evconnlistener *listener, evutil_socket_t fd,
                struct sockaddr *sa, int socklen, void *user_data)
{
	struct event_base *base = user_data;
	char addr_str[64];

	addr_to_str(addr_str, sa, socklen);
	my_log("accept a new connection: fd=%d, addr=%s\n", fd, addr_str);

	__conn_bind_thread(fd);
}

static void
__global_tick_tmo_cb(evutil_socket_t fd, short event, void *arg)
{
	//my_log("__global_tick_tmo_cb\n");
}


static int
__send_ack(my_socket_t *sk)
{
    int r;

    if (!sk->can_wr || sk->error)
        return 0;

    r = my_tcp_send(sk->fd, 
            sk->th->snd_buf + sk->wr_pos, 
            sk->th->hd.ack_len - sk->wr_pos);

    if (r > 0) {
        sk->wr_pos += r;
        if (sk->wr_pos == sk->th->hd.ack_len ) {
            sk->wr_pos = 0;
            sk->can_wr = 0;
        }
    }

    if (r < 0) {
        if (r == -2) 
            event_add(sk->wr_ev, NULL);
        else {
            sk->error = 1;
        }
    }

    return r;
}

static void
__conn_write_cb(evutil_socket_t fd, short event, void *arg)
{
	my_socket_t *sk = (my_socket_t*)arg;
	__send_ack(sk);
}

static int 
__do_conn_read(my_socket_t *sk)
{
    int r = 0;

    for(;;) {
        r = my_tcp_recv(sk->fd, 
                sk->th->rcv_buf + sk->rd_pos, 
                MY_GDXQ_MAX_BUF_SIZE - sk->rd_pos);

        if (r <= 0)
            break;

        sk->rd_pos += r;

        if (!sk->th->is_get_hd) {
            if (sk->rd_pos >= MY_GDXQ_HEAD_SIZE) {
                sk->th->is_get_hd = 1;
                /// 多个stream 同时写 @rcv_buf 没有问题
                sk->th->hd.len = nd_ntohl(*(nd_uint32_t*)sk->th->rcv_buf);
                sk->th->hd.ack_len = nd_ntohl(*((nd_uint32_t*)sk->th->rcv_buf + 1));
                if (sk->th->hd.len > MY_GDXQ_MAX_BUF_SIZE ||
                    sk->th->hd.ack_len > MY_GDXQ_MAX_BUF_SIZE) {

                    my_log("__do_conn_read: error, invalid len or ack_len\n");
                    nd_assert(0);
                    return -1;
                }

                *(nd_uint32_t*)sk->th->snd_buf = nd_htonl(sk->th->hd.ack_len);
                *((nd_uint32_t*)sk->th->snd_buf + 1) = nd_htonl(0);
            }
        }
        if (sk->th->is_get_hd){
            if (sk->rd_pos == sk->th->hd.len) {
                sk->rd_pos = 0;
                sk->can_wr = 1;
                __send_ack(sk);
            }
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
        free(sk);
    }
}

static void
__thread_process_backlog_list(my_thread_t *th)
{
    nd_mutex_lock(&th->sk_backlog_lock);

    while (!nd_queue_is_empty(&th->sk_backlog_lst)) {
        nd_queue_t *node = nd_queue_head(&th->sk_backlog_lst);
        my_socket_t *sk = nd_container_of(node, my_socket_t, qnode);

        sk->rd_ev = event_new(th->base, sk->fd, EV_READ | EV_PERSIST, __conn_read_cb, sk);
        sk->wr_ev = event_new(th->base, sk->fd, EV_WRITE, __conn_write_cb, sk);
        evutil_make_socket_nonblocking(sk->fd);
        event_add(sk->rd_ev, NULL);

        nd_queue_remove(node);
        nd_queue_insert_tail(&th->sk_active_lst, node);

        //my_log("__thread_process_backlog_list: tid=%d\n", th->tid);
    }

    nd_mutex_unlock(&th->sk_backlog_lock); 
}

static void*
__thread_fun(void *arg)
{
    struct timeval tm;
    my_thread_t *t = (my_thread_t*)arg;

    t->tid = nd_gettid();

    my_log("enter __thread_fun: tid=%d\n", t->tid);

    tm.tv_sec = 1;
    tm.tv_usec = 0;
    event_add(t->tick_tm_ev, &tm);

    while (!g_config.shutdown) {
        event_base_dispatch(t->base);
        __thread_process_backlog_list(t);
    }
    
    my_log("leave __thread_fun: tid=%d\n", t->tid);
    return NULL;
}

static void
__thread_tick_tmo_cb(evutil_socket_t fd, short event, void *arg)
{
    my_thread_t *t = (my_thread_t*)arg;
    /// do nothing
    //my_log("__thread_tick_tmo_cb: tid=%d\n", t->tid);
}

static int
__init_th(my_thread_t *th)
{
    nd_queue_init(&th->sk_active_lst);
    nd_queue_init(&th->sk_backlog_lst);
    nd_mutex_init(&th->sk_backlog_lock);
    
    th->base = event_base_new();
	if (!th->base) {
		printf("event_base_new() error\n");
		return -1;
	}

    th->tick_tm_ev = event_new(th->base, -1, EV_TIMEOUT | EV_PERSIST, __thread_tick_tmo_cb, th);

    th->snd_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    th->rcv_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);

    return 0;
}

static void
__uinit_th(my_thread_t *th)
{
    nd_mutex_destroy(&th->sk_backlog_lock);

    if (th->snd_buf) free(th->snd_buf);
    if (th->rcv_buf) free(th->rcv_buf);
    if (th->tick_tm_ev) event_free(th->tick_tm_ev);
    if (th->base) event_base_free(th->base);

    /// TODO: destroy @th->sk_active_lst
    /// TODO: destroy @th->sk_backlog_lst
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

void signal_cb(int signal)
{
    int i;

    g_config.shutdown = 1;

    if (g_config.base)
        event_base_loopexit(g_config.base, NULL);

    if (!g_config.ths)
        return;

    for (i = 0; i < g_config.ths_cnt; i++) {
        event_base_loopexit(g_config.ths[i].base, NULL);
    }
}

static void
print_arg()
{
	static const char *str = "test_tcp_s [option]:\n"
                             "     -i: thread count\n"
                             "     -b: bind port\n"
							 "     -h: help\n"
							 "eg: ./test_tcp_s -b 5000 -i 1 \n";
	my_log("%s", str);
}

static int
parse_arg(int argc, char **argv)
{
	int opt;

	while ((opt = getopt(argc, argv, "c:i:b:ph")) != -1) {
		switch (opt) {
        case 'i':
			my_log("-i, ths_cnt = %s\n", optarg);
			g_config.ths_cnt = atoi(optarg);
			break;
        case 'b':
			my_log("-b, bind_port = %s\n", optarg);
			g_config.bind_port = atoi(optarg);
			break;
		case 'h':
			print_arg();
			break;
		}
	}

    if (g_config.ths_cnt < 1) {
        printf("-i, invalid ths_cnt\n");
        return -1;
    }

    if (g_config.bind_port == 0) {
        printf("-b, invalid bind_port\n");
        return -1;
    }

	return 0;
}

int
main(int argc, char **argv)
{

#ifdef WIN32
	evthread_use_windows_threads();
#else
    evthread_use_pthreads();
#endif

    memset(&g_config, 0, sizeof(g_config));

    if (argc < 2) {
        print_arg();
        return -1;
    }
    
    signal(SIGINT, signal_cb);
    signal(SIGTERM, signal_cb);
	signal(SIGABRT, signal_cb);

    if (0 != parse_arg(argc, argv)) {
		printf("parse_arg error\n");
		print_arg();
		return -1;
	}

    if (0 != __global_init()) {
        printf("__global_init error\n");
		return -1;
    }

	__create_th();

    event_base_dispatch(g_config.base);

    __wait_th();

do_end:
    __global_uninit();
	printf("app exit\n");
	return 0;
}
