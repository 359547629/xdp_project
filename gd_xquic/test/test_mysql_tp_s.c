/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/12/12
 * Note:		
 *
 */
#ifdef __ND_WIN32__
#include "getopt.h"
#endif

#include "my_prot.h"
#include "my_tools.h"
#include "../user/nd_core/nd_core.h"
#include "../user/nd_core/nd_file.h"
#include "mysql_tp.h"
#include <event2/listener.h>
#include <event2/bufferevent.h>
#include <event2/buffer.h>
#include <event2/util.h>
#include <event2/event.h>
#include <event2/thread.h>
#include <poll.h>

typedef struct 
{
    mysql_config_t mysql_cfg;
    
    int bind_port;
    int io_block_mode;
    int is_wait;

    struct event_base *base;
    struct evconnlistener *listener;
    /// @tick_tm_ev: event loop 若没有任何事件会busy loop
    struct event *tick_tm_ev;
}my_config_t;

my_config_t g_config;


static void
__listener_cb(struct evconnlistener *listener, evutil_socket_t fd,
                struct sockaddr *sa, int socklen, void *user_data);

static void
__global_tick_tmo_cb(evutil_socket_t fd, short event, void *arg);

static int
__global_init()
{
    struct sockaddr_in sin = { 0 };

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
__global_uninit()
{
	if (g_config.tick_tm_ev) event_free(g_config.tick_tm_ev);
	if (g_config.listener) evconnlistener_free(g_config.listener);
	if (g_config.base) event_base_free(g_config.base);
}

static void
__listener_cb(struct evconnlistener *listener, evutil_socket_t fd,
                struct sockaddr *sa, int socklen, void *user_data)
{
	struct event_base *base = user_data;
	char addr_str[64];

	addr_to_str(addr_str, sa, socklen);
	my_log("accept a new connection: fd=%d, addr=%s\n", fd, addr_str);

    if (g_config.io_block_mode) {
        socket_set_snd_tmo(fd, 500);
        socket_set_rcv_tmo(fd, 500);
    }
    else {
        evutil_make_socket_nonblocking(fd);
    }

	tp_add_connection(fd);
}

static void
__global_tick_tmo_cb(evutil_socket_t fd, short event, void *arg)
{
    tp_global_t *g = tp_get_global();
    nd_uint64_t num_worker_threads = g->tp_stats.num_worker_threads.val;
    nd_uint64_t active_thread_count = g->tp_stats.active_thread_count.val;
    nd_uint64_t waiting_thread_count = g->tp_stats.waiting_thread_count.val;
    nd_uint64_t listen_thread_count = num_worker_threads - active_thread_count - waiting_thread_count;

	my_log("tp thread: worker=%lu, active=%lu, waiting=%lu, listen(epoll_wait)=%lu, "
            "io read block: cnt=%lu, us=%lu, "
            "io write block: cnt=%lu, us=%lu\n",
            num_worker_threads,
            active_thread_count,
            waiting_thread_count,
            listen_thread_count,
            g->tp_stats.rd_block_cnt.val,
            g->tp_stats.rd_block_us.val,
            g->tp_stats.wr_block_cnt.val,
            g->tp_stats.wr_block_us.val
            );
}

static int
__send_ack(connection_t *c)
{
    int r, block = 0;
    tp_global_t *g = tp_get_global();
    nd_uint64_t last_block_us = 0;

    if (!c->can_wr || c->error)
        return 0;

    for (;;) {
        r = tcp_send(c->fd, 
            c->snd_buf + c->wr_pos, 
            c->hd.ack_len - c->wr_pos);

        if (r > 0) {
            block = 0;
            if (last_block_us) {
                nd_atom_add(&g->tp_stats.wr_block_us, nd_get_ts() - last_block_us);
                last_block_us = 0;
            }
            c->wr_pos += r;
            if (c->wr_pos == c->hd.ack_len ) {
                c->wr_pos = 0;
                c->can_wr = 0;
                return 0;
            }
        }

        if (r < 0) {
            if (r == -2) {
                if (!block) {
                    nd_atom_inc(&g->tp_stats.wr_block_cnt);
                    block = 1;
                }
                if (last_block_us == 0) {
                    last_block_us = nd_get_ts();
                }

                if (!g_config.io_block_mode) {
                    struct pollfd fds[1];
                    fds[0].fd = c->fd;
                    fds[0].events = POLLOUT;
                    poll(fds, 1, 1000);
                }
                continue;
            }
            
            return -1;
        }
    }
    
    return -1;
}

static int 
__do_conn_read(connection_t *c)
{
    int r, block = 0;
    tp_global_t *g = tp_get_global();
    nd_uint64_t last_block_us = 0;

    for(;;) {
        r = tcp_recv(c->fd, 
                c->rcv_buf + c->rd_pos, 
                MY_GDXQ_MAX_BUF_SIZE - c->rd_pos);

        if (r <= 0) {
            if (r == -2) {
                if (!block) {
                    nd_atom_inc(&g->tp_stats.rd_block_cnt);
                    block = 1;
                }
                if (last_block_us == 0) {
                    last_block_us = nd_get_ts();
                }

                if (!g_config.io_block_mode) {
                    struct pollfd fds[1];
                    fds[0].fd = c->fd;
                    fds[0].events = POLLIN;
                    poll(fds, 1, 1000);
                }
                continue;
            }
            return -1;
        }

        block = 0;
        if (last_block_us) {
            nd_atom_add(&g->tp_stats.rd_block_us, nd_get_ts() - last_block_us);
            last_block_us = 0;
        }

        c->rd_pos += r;

        if (!c->is_get_hd) {
            if (c->rd_pos >= MY_GDXQ_HEAD_SIZE) {
                c->is_get_hd = 1;
                /// 多个stream 同时写 @rcv_buf 没有问题
                c->hd.len = nd_ntohl(*(nd_uint32_t*)c->rcv_buf);
                c->hd.ack_len = nd_ntohl(*((nd_uint32_t*)c->rcv_buf + 1));
                if (c->hd.len > MY_GDXQ_MAX_BUF_SIZE ||
                    c->hd.ack_len > MY_GDXQ_MAX_BUF_SIZE) {

                    my_log("__do_conn_read: error, invalid len or ack_len\n");
                    nd_assert(0);
                    return -1;
                }

                *(nd_uint32_t*)c->snd_buf = nd_htonl(c->hd.ack_len);
                *((nd_uint32_t*)c->snd_buf + 1) = nd_htonl(0);
            }
        }
        if (c->is_get_hd){
            if (c->rd_pos == c->hd.len) {
                c->rd_pos = 0;
                c->can_wr = 1;
                return 0;
            }
        }
    }
    
    return -1;
}

/// 随机延迟时间列表
typedef struct 
{
    /// 等待时间(微秒)
    int us;
    /// 1：busy wait
    /// 0: sleep, 让出cpu
    int busy_wait;
}my_wait_t;

static my_wait_t g_wait_lst[] = 
{
    {21805, 1}, {29807, 1}, {26523, 1}, {17250, 1}, {8449, 0},
    {23234, 1}, {28033, 1}, {12127, 1}, {19722, 1}, {19009, 1},
    {26493, 1}, {7657, 1}, {11278, 1}, {16602, 1}, {32750, 1},
    {12632, 1}, {16423, 1}, {1648, 1}, {6855, 1}, {12856, 0},
    {832, 1}, {14680, 1}, {17935, 1}, {969, 0}, {32668, 1},
    {10973, 1}, {31329, 1}, {26752, 1}, {14415, 0}, {3005, 1},
    {11117, 1}, {5764, 1}, {25027, 1}, {26794, 1}, {10358, 0},
    {7217, 1}, {27188, 1}, {30410, 1}, {19666, 1}, {5272, 1},
    {21044, 1}, {12343, 1}, {110, 0}, {11261, 1}, {21800, 1},
    {16511, 1}, {2119, 1}, {29783, 1}, {25034, 1}, {16677, 1},
    {9969, 1}, {2516, 1}, {25253, 1}, {17951, 1}, {3348, 1},
    {1875, 1}, {22172, 1}, {14934, 1}, {6634, 0}, {19176, 1},
    {14691, 0}, {3113, 1}, {27586, 1}, {2651, 1}, {15363, 1},
    {10730, 1}, {16513, 0}, {14249, 1}, {19803, 1}, {20063, 1},
    {9755, 1}, {13698, 0}, {29338, 1}, {7490, 1}, {31518, 1},
    {23498, 0}, {28614, 1}, {4034, 1}, {16168, 1}, {19480, 1},
    {16440, 1}, {12544, 1}, {13164, 1}, {5689, 0}, {24349, 1},
    {10898, 1}, {19249, 1}, {11438, 0}, {24567, 0}, {8452, 1},
    {27730, 1}, {10537, 1}, {22298, 0}, {24658, 0}, {32703, 1},
    {24853, 1}, {4655, 1}, {22639, 1}, {20986, 1}, {18955, 0}
};

static void
__do_wait(my_wait_t *w)
{
    if (w->busy_wait) {
        nd_uint64_t ts = nd_get_ts();
        do {
            __asm__ ("nop");
        }while (nd_get_ts() - ts < w->us);
    }
    else {
        usleep(w->us);
    }
}


int do_cmd(connection_t *c)
{
    int r;
    r = __do_conn_read(c);
    if (0 != r)
        return -1;

    /// 返回应答前, 随机空转一段时间
    if (g_config.is_wait) {
        static int idx = 0;
        int pos = (idx++ % (sizeof(g_wait_lst) / sizeof(g_wait_lst[0])));
        __do_wait(&g_wait_lst[pos]);
    }

    r = __send_ack(c);
    return r;
}

static void
print_arg()
{
	static const char *str = "test_mysql_tp_s [option]:\n"
                             "     -b: bind port\n"
                             "     -g: threadpool_size(threadpool group size), default 2\n"
                             "     -m: threadpool_max_threads default 100\n"
                             "     -o: threadpool_oversubscribe, default 3\n"
                             "     -H: threadpool_high_prio_tickets, default 1000\n"
                             "     -i: threadpool_idle_timeout, default 100ms\n"
                             "     -s: threadpool_stall_limit, default 60s --- noused\n"
                             "     -B: block io mode, default: nonblock\n"
                             "     -w: wait\n"
							 "     -h: help\n"
							 "eg: ./test_mysql_tp_s -b 5000 -g 1 -o 3 -i 100ms -m 100 \n";
	my_log("%s", str);
}

static int
parse_arg(int argc, char **argv)
{
	int opt;

    g_config.mysql_cfg.threadpool_size = 2;
    g_config.mysql_cfg.threadpool_oversubscribe = 3;
    g_config.mysql_cfg.threadpool_high_prio_tickets = 1000;
    g_config.mysql_cfg.threadpool_stall_limit = 60*1000*1000;
    g_config.mysql_cfg.threadpool_max_threads = 100;
    g_config.mysql_cfg.threadpool_idle_timeout = 100*1000;

	while ((opt = getopt(argc, argv, "b:g:m:o:H:i:s:wBh")) != -1) {
		switch (opt) {
        case 'b':
			my_log("-b, bind_port = %s\n", optarg);
			g_config.bind_port = atoi(optarg);
			break;
        case 'g':
			my_log("-g, threadpool_size = %s\n", optarg);
			g_config.mysql_cfg.threadpool_size = atoi(optarg);
			break;
        case 'm':
			my_log("-g, threadpool_max_threads = %s\n", optarg);
			g_config.mysql_cfg.threadpool_max_threads = atoi(optarg);
			break;
        case 'o':
			my_log("-o, threadpool_oversubscribe = %s\n", optarg);
			g_config.mysql_cfg.threadpool_oversubscribe = atoi(optarg);
			break;
        case 'H':
			my_log("-H, threadpool_high_prio_tickets = %s\n", optarg);
			g_config.mysql_cfg.threadpool_high_prio_tickets = atoi(optarg);
			break;
        case 's':
			my_log("-s, threadpool_stall_limit = %s\n", optarg);
			g_config.mysql_cfg.threadpool_stall_limit = my_parser_usec_str(optarg);
			break;
        case 'i':
			my_log("-i, threadpool_idle_timeout = %s\n", optarg);
			g_config.mysql_cfg.threadpool_idle_timeout = my_parser_usec_str(optarg);
			break;
        case 'B':
			my_log("-B, block io mode = ON\n");
			g_config.io_block_mode = 1;
			break;
        case 'w':
			my_log("-w, is_wait = ON\n");
			g_config.is_wait = 1;
			break;
		case 'h':
			print_arg();
			break;
		}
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

    if (0 != parse_arg(argc, argv)) {
		printf("parse_arg error\n");
		print_arg();
		return -1;
	}

    if (0 != __global_init()) {
        printf("__global_init error\n");
		return -1;
    }

    g_config.mysql_cfg.do_cmd = do_cmd;

    tp_init(&g_config.mysql_cfg);

    event_base_dispatch(g_config.base);

do_end:
    tp_end();
    __global_uninit();
	printf("app exit\n");
	return 0;
}