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

#include "my_tools.h"
#include "../user/nd_core/nd_core.h"
#include "../user/nd_core/nd_file.h"

static void*
__thread_fun(void *arg);

static int32_t
__create_local_thread();

struct my_thread_s;

typedef struct 
{
    struct sockaddr_in listen_addr;

    int listen_fd;

    /// thread
    struct my_thread_s *ths;
    nd_spinlock_t ths_lock;
    volatile int ths_cnt;
    volatile int shutdown;

    /// 
    int local_test;
    struct my_thread_s *local_th;
    int ping_data_len;
    int ack_data_len;
}my_config_t;

my_config_t g_config;

typedef struct my_socket_s{
    int fd;
    int rd_pos;
    int wr_pos;
    struct my_thread_s *th;

    unsigned can_wr:1;
    unsigned error:1;
}my_socket_t;

typedef struct my_thread_s{
    struct my_thread_s *next;
    pthread_t th;
    int tid;

    char *snd_buf;
    char *rcv_buf;
    my_socket_t *sk;

    my_gdxq_header_t hd;
    unsigned is_get_hd : 1;
}my_thread_t;


static int
__global_init()
{
    g_config.listen_fd = -1;
	g_config.listen_fd = my_socket_create(AF_INET, SOCK_STREAM, 
        (struct sockaddr*)&g_config.listen_addr, 
        sizeof(g_config.listen_addr));

    if (g_config.listen_fd == -1) {
        my_log("my_socket_create error\n");
        return -1;
    }

    listen(g_config.listen_fd, 1024);

    nd_spinlock_init(&g_config.ths_lock);

	return 0;
}

static void 
__conn_close(my_socket_t *sk)
{
    if (sk->fd == -1)
        return;

    socket_close(sk->fd);
    sk->fd = -1;
}

static void
__global_uninit()
{
	if (g_config.listen_fd != -1) socket_close(g_config.listen_fd);
    nd_spinlock_destroy(&g_config.ths_lock);
}

static int
__init_th(my_thread_t *th)
{
    th->snd_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    th->rcv_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    return 0;
}

static void
__uinit_th(my_thread_t *th)
{
    if (th->snd_buf) free(th->snd_buf);
    if (th->rcv_buf) free(th->rcv_buf);
}

static int
__create_th(int fd)
{
    my_thread_t *th = calloc(1, sizeof(my_thread_t));
    __init_th(th);

    th->next = g_config.ths;
    g_config.ths = th;

    my_socket_t *sk = calloc(1, sizeof(my_socket_t));
    sk->fd = fd;
    sk->th = th;

    th->sk = sk;

    nd_spinlock_lock(&g_config.ths_lock);
    g_config.ths_cnt++;
    nd_spinlock_unlock(&g_config.ths_lock);

    pthread_create(&th->th, 0, __thread_fun, th);

    return 0;
}

static void
__wait_th()
{
    my_thread_t *t = g_config.ths;
    while (t) {
        if (t->sk) {
            __conn_close(t->sk);
        }
        t = t->next;
    }

    while (g_config.ths_cnt > 0) {
        nd_sleep(10);
    }
}


static void
listen_loop()
{
    char addr_str[64];

    __create_local_thread();

    while (!g_config.shutdown) {

        struct sockaddr_in addr;
        socklen_t alen = sizeof(addr);

        my_log("accept begin ...\n");
        int new_fd = accept(g_config.listen_fd, (struct sockaddr*)&addr, &alen);
        my_log("accept end, fd=%d\n", new_fd);
        if (new_fd == -1) {
            continue;
        }

        addr_to_str(addr_str, (struct sockaddr*)&addr, (int)alen);
        my_log("accept a new connection: fd=%d, addr=%s\n", new_fd, addr_str);

        int val = IP_PMTUDISC_DO;
setsockopt(new_fd, IPPROTO_IP, IP_MTU_DISCOVER, &val, sizeof(val));
        __create_th(new_fd);
    }
}


static int
__send_ack(my_socket_t *sk)
{
    int r = 0;

    if (!sk->can_wr || sk->error)
        return 0;

    while (!g_config.shutdown) {
        my_log("my_tcp_send begin ...\n");
        r = my_tcp_send(sk->fd, 
                sk->th->snd_buf + sk->wr_pos, 
                sk->th->hd.ack_len - sk->wr_pos);
        my_log("my_tcp_send end, r=%d\n", r);

        if (r > 0) {
            sk->wr_pos += r;
            if (sk->wr_pos == sk->th->hd.ack_len ) {
                sk->wr_pos = 0;
                sk->can_wr = 0;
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
__conn_write_cb(my_socket_t *sk)
{
	__send_ack(sk);
}

static int 
__do_conn_read(my_socket_t *sk)
{
    int r = 0;

    while (!g_config.shutdown) {
        my_log("my_tcp_recv begin ...\n");
        r = my_tcp_recv(sk->fd, 
                sk->th->rcv_buf + sk->rd_pos, 
                MY_GDXQ_MAX_BUF_SIZE - sk->rd_pos);
        my_log("my_tcp_recv end, r=%d\n", r);

        if (r == -2)
            continue;

        if (r <= 0) {
            sk->error = 1;
            break;
        }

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
                    sk->error = 1;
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
                break;
            }
        }
    }
    
    return r;
}


static void*
__thread_fun(void *arg)
{
    my_thread_t *t = (my_thread_t*)arg;
    my_socket_t *sk = t->sk;

    t->tid = nd_gettid();

    my_log("enter __thread_fun: tid=%d\n", t->tid);

    while (!g_config.shutdown && !sk->error) {
        __do_conn_read(sk);
    }
    
    my_log("leave __thread_fun: tid=%d\n", t->tid);

    nd_spinlock_lock(&g_config.ths_lock);
    g_config.ths_cnt--;
    nd_spinlock_unlock(&g_config.ths_lock);

    return NULL;
}

void signal_cb(int signal)
{
    g_config.shutdown = 1;
    if (g_config.listen_fd != -1) {
        socket_close(g_config.listen_fd);
        g_config.listen_fd = -1;
    }

    if (g_config.local_th && g_config.local_th->sk && g_config.local_th->sk->fd != -1) {
        socket_close(g_config.local_th->sk->fd);
        g_config.local_th->sk->fd = -1;
    }
}

static void
print_arg()
{
	static const char *str = "test_tcp_s [option]:\n"
                             "     -b: bind addr, ip:port\n"
                             "     -l: local test\n"
							 "     -h: help\n"
							 "eg: ./test_tcp_s -b 5000 \n";
	my_log("%s", str);
}

static int
parse_arg(int argc, char **argv)
{
	int opt, baddr_valid = 1;

	while ((opt = getopt(argc, argv, "c:b:d:k:phl")) != -1) {
		switch (opt) {
        case 'b':
			my_log("-b, bind addr = %s\n", optarg);
			if (0 != my_parser_addr_str(optarg, (struct sockaddr *)&g_config.listen_addr, 0))
			{
				printf("-b, invalid bind addr\n");
				return -1;
			}
			baddr_valid = 1;
            break;
        case 'l':
			my_log("-l, local test = %s\n", optarg);
            g_config.local_test = 1;
			break;
		case 'h':
			print_arg();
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
				g_config.ack_data_len = my_parser_bytes_str(optarg);

                if (g_config.ack_data_len < MY_GDXQ_HEAD_SIZE)
                    g_config.ack_data_len = MY_GDXQ_HEAD_SIZE;
                if (g_config.ack_data_len > MY_GDXQ_MAX_BUF_SIZE)
                    g_config.ack_data_len = MY_GDXQ_MAX_BUF_SIZE;

				my_log("-k, ack_data_len = %d\n", g_config.ack_data_len);
			}
			break;
		}
	}

    if (!baddr_valid) {
        printf("-b, invalid bind addr\n");
        return -1;
    }

    if (g_config.local_test) {
        if (g_config.ping_data_len == 0 ||
            g_config.ack_data_len == 0) {
            printf("local_test=on ,but unset -d, -k\n");
            return -1;
        }
    }

	return 0;
}



int
main(int argc, char **argv)
{
    memset(&g_config, 0, sizeof(g_config));

    if (argc < 1) {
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

    listen_loop();

    __wait_th();

do_end:
    __global_uninit();
	printf("app exit\n");
	return 0;
}

static int
__client_send_ping(my_socket_t *sk)
{
    int r;

    if (!sk->can_wr || sk->error)
        return 0;


    while (!g_config.shutdown) {

        my_log("__client_send_ping: my_tcp_send begin...\n");
        r = my_tcp_send(sk->fd, 
                sk->th->snd_buf + sk->wr_pos, 
                g_config.ping_data_len - sk->wr_pos);

        my_log("__client_send_ping: my_tcp_send end, r=%d\n", r);

        if (r > 0) {
            sk->wr_pos += r;
            if (sk->wr_pos == g_config.ping_data_len) {
                sk->wr_pos = 0;
                sk->can_wr = 0;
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

static int
__client_read(my_socket_t *sk)
{
    int r = 0;

	while (!g_config.shutdown) {

        my_log("__client_read: my_tcp_recv begin...\n");
        r = my_tcp_recv(sk->fd, 
                sk->th->rcv_buf + sk->rd_pos, 
                g_config.ack_data_len - sk->rd_pos);

        my_log("__client_read: my_tcp_recv end, r=%d\n", r);

        if (r == -2) 
            continue;

        if (r <= 0) {
            sk->error = 1;
            break;
        }

        sk->rd_pos += r;

        if (r >= MY_GDXQ_HEAD_SIZE) {
            /// check packet
            my_gdxq_header_t hd;
            hd.len = nd_ntohl(*(nd_uint32_t*)sk->th->rcv_buf);
            hd.ack_len = nd_ntohl(*((nd_uint32_t*)sk->th->rcv_buf + 1));

            if (hd.len != g_config.ack_data_len || hd.ack_len != 0) {
                my_log("__client_read: error, invalid len or ack_len\n");
                nd_assert(0);
                sk->error = 1;
                return -1;
            }
        }

        if (sk->rd_pos == g_config.ack_data_len) {
            nd_uint64_t rtt;
            sk->rd_pos = 0;
            sk->can_wr = 1;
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
        NULL, 
        0);

	if (-1 == sk->fd ) {
		my_log("__connect_i: my_socket_create failed\n");
		return -1;
	}

    if (0) {
        struct sockaddr_in ba;
        memcpy(&ba, &g_config.listen_addr, sizeof(ba));
        ba.sin_port = 0;

        int r = bind(sk->fd, (struct sockaddr *)&ba, sizeof(ba));
        if (r != 0) {
            my_log("bind error");
        }
    }

    my_log("__connect begin...\n");

    r = connect(sk->fd, (struct sockaddr*)&g_config.listen_addr, sizeof(g_config.listen_addr));
    my_log("__connect end, r=%d\n", r);
    if (r == -1) {
        my_log("__connect_i: connect failed, err=%d\n", errno);
        return -1;
    }

    sk->can_wr = 1;

	return 0;
}

static void*
__local_thread_fun(void *arg)
{
    my_thread_t *t = (my_thread_t*)arg;
    t->tid = nd_gettid();
    my_socket_t *sk = t->sk;

    my_log("enter __local_thread_fun: tid=%d\n", t->tid);

    if (0 != __connect(t))
        goto end;

    while (!g_config.shutdown && !sk->error) {
        nd_sleep(1000);
            
        __client_send_ping(sk);
        if (sk->error) break;
        __client_read(sk);
    }

end:  
    my_log("leave __local_thread_fun: tid=%d\n", t->tid);

    nd_spinlock_lock(&g_config.ths_lock);
    g_config.ths_cnt--;
    nd_spinlock_unlock(&g_config.ths_lock);

    return NULL;
}

static int32_t
__create_local_thread()
{
    if (!g_config.local_test) return 0;

    my_thread_t *th = calloc(1, sizeof(*th));

    th->snd_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    th->rcv_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);

    *(nd_uint32_t*)th->snd_buf = nd_htonl(g_config.ping_data_len);
    *((nd_uint32_t*)th->snd_buf + 1) = nd_htonl(g_config.ack_data_len);

    th->sk = calloc(1, sizeof(my_socket_t));
    th->sk->fd = -1;
    th->sk->th = th;

    g_config.local_th = th;

    nd_spinlock_lock(&g_config.ths_lock);
    g_config.ths_cnt++;
    nd_spinlock_unlock(&g_config.ths_lock);

    pthread_create(&th->th, 0, __local_thread_fun, th);

    return 0;
}
