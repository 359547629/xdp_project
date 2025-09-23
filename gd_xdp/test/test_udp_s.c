/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */
#include "my_tools.h"
#ifdef __ND_WIN32__
#include "getopt.h"
#endif

typedef struct 
{
    struct sockaddr_in listen_addr;
}global_t;

global_t g_global;

static void
print_arg()
{
	static const char* str = "udp_s [option]:\n"
		"     -a: listen addr[ip:port]\n"
		"     -h: help\n"
		"eg: udp_s -a 0:6000\n"
		;
	printf("%s", str);
}

static int
parse_arg(int argc, char **argv)
{
	int saddr_valid = 0;
	int opt;

	while ((opt = getopt(argc, argv, "a:d:h")) != -1) {
		switch (opt) {
		case 'a':
			printf("-a, listen_addr = %s\n", optarg);
			if (0 != my_parser_addr_str(optarg, (struct sockaddr*)&g_global.listen_addr, 0)) {
				printf("-a, invalid listen_addr\n");
				return -1;
			}
            saddr_valid = 1;
			break;
		case 'h':
			print_arg();
			break;
		}
	}
	if (!saddr_valid) {
		printf("unset -a\n");
		return -1;
	}

	return 0;
}

int
main(int argc, char **argv)
{
#ifdef __ND_WIN32__
	WSADATA wd;
	WSAStartup(MAKEWORD(2, 2), &wd);
#endif
    memset(&g_global, 0, sizeof(g_global));
    if (0 != parse_arg(argc, argv))
        return -1;

    int s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s == -1) return -1;

    if (0 != bind(s, (struct sockaddr *)&g_global.listen_addr, sizeof(g_global.listen_addr))) {
		printf("bind err: %d\r\n", nd_get_socket_err_no());
		return -1;
	}

	socket_set_rcv_tmo(s, 100);

	char buf[2048]; char tmstr[128]; char srate[64];
	nd_uint64_t cnt = 0;
	nd_uint64_t begin_tm = nd_get_ms();
	nd_uint64_t bw = 0;
    struct sockaddr_in peer_addr;
    socklen_t na;

	while (1) {
		
		na = sizeof(peer_addr);
		int err = recvfrom(s, buf, sizeof(buf) - 1, 0, (struct sockaddr *)&peer_addr, &na);;
		if (err > 0) {
			cnt++;
			bw += err;
		}

		nd_uint64_t curr = nd_get_ms();
		if (curr - begin_tm >= 1000) {
			begin_tm = curr;
			nd_get_time_str(tmstr, sizeof(tmstr) - 1);
			tmstr[sizeof(tmstr) - 1] = 0;
			my_rate_to_str(bw, srate);
			srate[sizeof(srate) - 1] = 0;
			printf("%s, recv %llupps, rate=%s\r\n", tmstr, cnt, 
				srate);

			cnt = 0;
			bw = 0;
		}
	}

#ifdef __ND_WIN32__
	WSACleanup();
#endif

    return 0;
}