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
	struct sockaddr_in svr_addr;
	struct sockaddr_in loc_addr;
	int ping_data_len;
	char bind_dev[32];
	int bind_dev_len;
	int ping_inter_tm;
	unsigned int loc_addr_set : 1;
	unsigned int bind_dev_set : 1;
} global_t;

global_t g_global;

static void
print_arg()
{
	static const char *str = "udp_c [option]:\n"
							 "     -a: server ip:port\n"
							 "     -l: local addr ip:port\n"
							 "     -d: ping data length (b: bytes, k: KB, m: MB)\n"
							 "     -D: bind NIC device\n"
							 "     -t: ping intertimer(s, ms, us)\n"
							 "     -h: help\n"
							 "eg: udp_c -a 127.0.0.1:6000 -d 128\n";
	printf("%s", str);
}

static int
parse_arg(int argc, char **argv)
{
	int saddr_valid = 0;
	int opt;

	while ((opt = getopt(argc, argv, "a:d:l:t:D:h")) != -1)
	{
		switch (opt)
		{
		case 'a':
			printf("-a, server addr = %s\n", optarg);
			if (0 != my_parser_addr_str(optarg, (struct sockaddr *)&g_global.svr_addr, 0))
			{
				printf("-a, invalid server addr\n");
				return -1;
			}
			saddr_valid = 1;
			break;
		case 'l':
			printf("-l, local addr = %s\n", optarg);
			if (0 != my_parser_addr_str(optarg, (struct sockaddr *)&g_global.loc_addr, 0))
			{
				printf("-a, invalid loc_addr addr\n");
				return -1;
			}
			g_global.loc_addr_set = 1;
			break;
		case 'D':
			printf("-D, bind NIC device = %s\n", optarg);
			g_global.bind_dev_len = strlen(optarg);
			strcpy(g_global.bind_dev, optarg);
			g_global.bind_dev_set = 1;
			break;
		case 'd':
			{
				g_global.ping_data_len = my_parser_bytes_str(optarg);
				if (g_global.ping_data_len > 2048)
					g_global.ping_data_len = 2048;
					
				printf("-d, data_len = %d\n", g_global.ping_data_len);
			}
			break;
		case 't':
			{
				g_global.ping_inter_tm = my_parser_usec_str(optarg);
				printf("-t, ping_inter_tm = %d(us)\n", g_global.ping_inter_tm);
			}
			break;
		case 'h':
			print_arg();
			break;
		}
	}
	if (!saddr_valid)
	{
		printf("unset -a\n");
		return -1;
	}
	if (g_global.ping_data_len == 0)
	{
		printf("unset -d\n");
		return -1;
	}

	return 0;
}

int main(int argc, char **argv)
{
#ifdef __ND_WIN32__
	WSADATA wd;
	WSAStartup(MAKEWORD(2, 2), &wd);
#endif

	if (0 != parse_arg(argc, argv))
		return -1;

	int s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s == -1)
		return -1;

	if (g_global.loc_addr_set){
		if (0 != bind(s, (struct sockaddr *)&g_global.loc_addr, sizeof(g_global.loc_addr))){
			printf("bind addr err: %d\r\n", nd_get_socket_err_no());
			return -1;
		}
	}

	socket_set_snd_tmo(s, 100);

#ifndef __ND_WIN32__
	if (g_global.bind_dev_set){
		struct ifreq nif = {0};
		strcpy(nif.ifr_name, g_global.bind_dev);
		if (setsockopt(s, SOL_SOCKET, SO_BINDTODEVICE, (char *)&nif, sizeof(nif)) < 0){
			printf("SO_BINDTODEVICE err: %d\r\n", nd_get_socket_err_no());
			return -1;
		}
	}
#endif

	struct timeval tv;
	tv.tv_sec = 0;
	tv.tv_usec = 1000 * 1000;
	setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char *)&tv, sizeof(struct timeval));

	char buf[2048];
	char tmstr[128];
	char srate[64];
	nd_uint64_t cnt = 0;
	nd_uint64_t begin_tm = nd_get_ms();
	nd_uint64_t bw = 0;
	int nsend = nd_min(g_global.ping_data_len, (int)sizeof(buf) - 1);

    unsigned int i;
    for (i = 0; i < 2048; i++) {
        buf[i] = i & 0xFF;
    }

	while (1)
	{
		socklen_t na;
		na = sizeof(g_global.svr_addr);
		int err = sendto(s, buf, nsend, 0, (struct sockaddr *)&g_global.svr_addr, na);
		if (err > 0)
		{
			cnt++;
			bw += err;
		}

		nd_uint64_t curr = nd_get_ms();
		if (curr - begin_tm >= 1000)
		{
			begin_tm = curr;
			nd_get_time_str(tmstr, sizeof(tmstr) - 1);
			tmstr[sizeof(tmstr) - 1] = 0;
			my_rate_to_str(bw, srate);
			srate[sizeof(srate) - 1] = 0;
			printf("%s, send %llupps, len=%d, rate=%s\r\n", tmstr, cnt,
				   nsend,
				   srate);

			cnt = 0;
			bw = 0;
		}
	
		if (g_global.ping_inter_tm) {
#ifdef __ND_WIN32__
			Sleep(g_global.ping_inter_tm / 1000);
#else
			usleep(g_global.ping_inter_tm);
#endif
		}
	
	}

#ifdef __ND_WIN32__
	WSACleanup();
#endif

	return 0;
}
