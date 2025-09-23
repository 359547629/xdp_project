#include "my_tools.h"
#include "../user/nd_core/nd_core.h"
#include <sys/epoll.h>

typedef struct my_thread_s
{
    int fd;
    int epoll_fd;
    pthread_t th;
    int tid;
    struct my_thread_s *next;
}my_thread_t;

typedef struct 
{
    struct sockaddr_in listen_addr;
    struct my_thread_s *ths;
    int shutdown;
    int listen_fd;
    int epoll_fd;
}my_config_t;

my_config_t g_config;

int init_global()
{
    int fd;
    fd = my_socket_create(AF_INET, SOCK_STREAM, 
        (struct sockaddr*)&g_config.listen_addr, 
        sizeof(g_config.listen_addr));

    g_config.listen_fd = fd;

    if (fd == -1) {
        my_log("my_socket_create error");
        return -1;
    }

    socket_set_noblock(fd, 1);

    g_config.epoll_fd = epoll_create(1024);
    if (g_config.epoll_fd == -1) {
        my_log("epoll_create error");
        return -1;
    }

    struct epoll_event e;
    e.events = EPOLLIN | EPOLLET;
    e.data.fd = g_config.listen_fd;
    epoll_ctl(g_config.epoll_fd, EPOLL_CTL_ADD, g_config.listen_fd, &e);

    return 0;
}

void unint_global()
{
    if (g_config.listen_fd != -1) {
        socket_close(g_config.listen_fd);
    }
    if (g_config.epoll_fd != -1) {
        close(g_config.epoll_fd);
    }
}

static void
print_arg()
{
	static const char *str = "test_tcp_s [option]:\n"
                             "     -b: bind addr, ip:port\n"
							 "     -h: help\n"
							 "eg: ./test_tcp_s -b 5000 -i 1 \n";
	my_log("%s", str);
}

static int
parse_arg(int argc, char **argv)
{
	int opt, baddr_valid = 0;

	while ((opt = getopt(argc, argv, "b:h")) != -1) {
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

static void*
__thread_fun(void *arg)
{
    my_thread_t *t = (my_thread_t*)arg;

    t->epoll_fd = epoll_create(32);
    if (t->epoll_fd == -1) {
        my_log("epoll_create error");
        goto do_end;
    }

    struct epoll_event e;
    e.events = EPOLLIN | EPOLLET;
    e.data.ptr = t;
    
    epoll_ctl(t->epoll_fd, EPOLL_CTL_ADD, t->fd, &e);

do_end:
    return 0;
}

void
do_new_client(int fd)
{
    my_thread_t *t = calloc(1, sizeof(*t));

    socket_set_noblock(fd, 1);
    t->fd = fd;

    t->next = g_config.ths;
    g_config.ths = t;

    pthread_create(&t->th, 0, __thread_fun, t);
    
    
}

void
main_loop()
{
    struct epoll_event ee[1];
    int n;

    while (!g_config.shutdown) {
        n = epoll_wait(g_config.epoll_fd, ee, sizeof(ee)/sizeof(ee[0]), 10);
        if (n < 1)
            continue;

        struct sockaddr_in addr;
		int alen = sizeof(addr);
        int new_fd = accept(g_config.listen_fd, &addr, &alen);
        if (new_fd == -1)
            continue;
    }
}

int
main(int argc, char **argv)
{
    memset(&g_config, 0, sizeof(g_config));

    if (argc < 2) {
        print_arg();
        return -1;
    }
}