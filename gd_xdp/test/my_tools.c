/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */

#include "my_tools.h"

int
tcp_send(ND_SOCKET s, void *buf, int buf_len)
{
	int err;
	err = send(s, buf, buf_len, 0);

#ifdef _WIN32
	if (err == SOCKET_ERROR) {
		DWORD ec = GetLastError();
		if (ec == WSAEWOULDBLOCK ||
			ec == WSAEINTR ||
			ec == WSAETIMEDOUT) {
			return -2;
		}
		return -1;
	}
#else
	if (err == -1) {
		if (errno == EWOULDBLOCK ||
			errno == EAGAIN ||
			errno == ETIMEDOUT ||
			errno == EINTR) {
			return -2;
		}
		return -1;
	}

#endif
	return err;
}

int
tcp_recv(ND_SOCKET s, void *buf, int buf_len)
{
	int err;
	err = recv(s, buf, buf_len, 0);

#ifdef _WIN32
	if (err == SOCKET_ERROR) {
		DWORD ec = GetLastError();
		if (ec == WSAEWOULDBLOCK ||
			ec == WSAEINTR ||
			ec == WSAETIMEDOUT) {
			return -2;
		}
		return -1;
	}
#else
	if (err == -1) {
		if (errno == EWOULDBLOCK ||
			errno == EAGAIN ||
			errno == EINTR ||
			errno == ETIMEDOUT) {
			return -2;
		}
		return -1;
	}
#endif

	return err;
}

int
socket_set_noblock(ND_SOCKET s, int b)
{
#ifdef __ND_WIN32__
	unsigned long val;
	val = b;
	if (0 != ioctlsocket(s, FIONBIO, &val))
		return -1;
	else
		return 0;
#else
	if (-1 == fcntl(s, F_SETFL, b ? O_NONBLOCK : 0))
		return -1;
	else
		return 0;
#endif
}

int
socket_set_snd_tmo(ND_SOCKET s, int ms)
{
#ifdef __ND_WIN32__
	int tmo = ms;
	setsockopt(s, SOL_SOCKET, SO_SNDTIMEO,
			(char*)&tmo, sizeof(tmo));
#else
	struct timeval tmo;
	tmo.tv_sec = ms / 1000;
	tmo.tv_usec = (ms % 1000) * 1000;
	setsockopt(s, SOL_SOCKET, SO_SNDTIMEO,
			(void*)&tmo, (socklen_t)sizeof(tmo));
#endif
	return 0;
}

int
socket_set_rcv_tmo(ND_SOCKET s, int ms)
{
#ifdef __ND_WIN32__
	int tmo = ms;
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO,
			(char*)&tmo, sizeof(tmo));
#else
	struct timeval tmo;
	tmo.tv_sec = ms / 1000;
	tmo.tv_usec = (ms % 1000) * 1000;
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO,
			(void*)&tmo, (socklen_t)sizeof(tmo));
#endif
	return 0;
}

int
addr_to_str(char* buf, struct sockaddr *addr, int socklen)
{
	buf[0] = 0;

	if (!addr) return -1;

	if (socklen == sizeof(struct sockaddr_in)) {
		nd_uint32_t ip = ((struct sockaddr_in*)addr)->sin_addr.s_addr;
		int port = ntohs(((struct sockaddr_in*)addr)->sin_port);
		nd_uint8_t* p = (nd_uint8_t*)(&ip);

		sprintf(buf, "%d.%d.%d.%d:%d",
			p[0], p[1], p[2], p[3],
			port);
		return 0;
	}

	nd_assert(0);
	return -1;
}

int __try_get_ipv4_inetaddr_info(const char *host, const char *port, struct sockaddr *so_addr)
{
	struct sockaddr_in* ai;
	ai = (struct sockaddr_in*)so_addr;

	if (port)
		ai->sin_port = htons(atoi(port));
	else
		ai->sin_port = htons(0);

	ai->sin_addr.s_addr = inet_addr(host);

	if (INADDR_NONE != ai->sin_addr.s_addr) {
		so_addr->sa_family = AF_INET;
		return 0;
	}
	else {
		struct hostent *hp = gethostbyname(host);
		if (hp) {
			((struct sockaddr_in*)so_addr)->sin_family = hp->h_addrtype;
			memcpy((char*)&ai->sin_addr, hp->h_addr, hp->h_length);
			return 0;
		}
	}

	return -1;
}

int
my_get_inetaddr_info(const char *host, const char *port, struct sockaddr *so_addr, int ipv6)
{
	so_addr->sa_family = ipv6 ? AF_INET6 : AF_INET;

	if (!host || host[0] == 0) {
		if (ipv6) {
			struct in6_addr *in6 = &((struct sockaddr_in6*)so_addr)->sin6_addr;
			memset(in6, 0, sizeof(struct in6_addr));
			if (port)
				((struct sockaddr_in6*)so_addr)->sin6_port = htons(atoi(port));
			else
				((struct sockaddr_in6*)so_addr)->sin6_port = htons(0);
		}
		else {
			((struct sockaddr_in*)so_addr)->sin_addr.s_addr = htonl(0);

			if (port)
				((struct sockaddr_in*)so_addr)->sin_port = htons(atoi(port));
			else
				((struct sockaddr_in*)so_addr)->sin_port = htons(0);
		}

		return 0;
	}
	else {
		struct addrinfo hints;
		struct addrinfo *res;
		memset(&hints, 0, sizeof(struct addrinfo));
		hints.ai_family = so_addr->sa_family;
		hints.ai_socktype = SOCK_DGRAM;
#ifdef __ND_WIN32__
		hints.ai_protocol = ipv6 ? IPPROTO_IPV6 : IPPROTO_IPV4;
#else
		/// todo:
#endif
		hints.ai_flags = 0;

		res = NULL;
		if (getaddrinfo(host, port, &hints, &res) == -1 || !res) {
			if (res) freeaddrinfo(res);

			return __try_get_ipv4_inetaddr_info(host, port, so_addr);
		}

		memcpy(so_addr, res->ai_addr, res->ai_addrlen);
		freeaddrinfo(res);
		return 0;
	}
}

int
my_parser_addr_str(const char *addr, struct sockaddr *a, int ipv6)
{
	char host[128];
	char port[16];
	int i = 0, k = 0;
	int find_host = 1;

	host[0] = port[0] = 0;

	while (addr[i]) {
		if (addr[i] == ':') {
			find_host = 0;
			host[k] = 0;
			k = 0;
			i++;
			continue;
		}

		if (find_host) {
			if (k >= sizeof(host) - 1)
				return -1;
			host[k++] = addr[i];
		}
		else {
			if (k >= sizeof(port) - 1)
				return -1;
			port[k++] = addr[i];
		}
		i++;
	}

	if (find_host) return -1;

	if (k >= sizeof(port) - 1)
		return -1;

	port[k] = 0;

	return my_get_inetaddr_info(host, port, a, ipv6);
}

int
my_parser_bytes_str(const char *str)
{
	char buf[64];
	int i = 0, find = 0, r = 0;
	buf[0] = 0;

	while (str[i] && i < 32) {
		if (str[i] == 'B' || str[i] == 'b') {
			find = 1;
			buf[i] = 0;
			r = atoi(buf);
			break;
		}
		if (str[i] == 'K' || str[i] == 'k') {
			find = 1;
			buf[i] = 0;
			r = atoi(buf) * 1024;
			break;
		}
		if (str[i] == 'M' || str[i] == 'm') {
			find = 1;
			buf[i] = 0;
			r = atoi(buf) * 1024 * 1024;
			break;
		}
		buf[i] = str[i];
		i++;
	}

	if (!find) {
		buf[i] = 0;
		r = atoi(buf);
	}

	return r;
}

int
my_parser_usec_str(const char *str)
{
	char buf[64];
	int i = 0, find = 0, r = 0;
	buf[0] = 0;

	while (str[i] && i < 32) {
		if (str[i] == 'u' || str[i] == 'U') {
			find = 1;
			buf[i] = 0;
			r = atoi(buf);
			break;
		}
		if (str[i] == 'm' || str[i] == 'M') {
			find = 1;
			buf[i] = 0;
			r = atoi(buf) * 1000;
			break;
		}
		if (str[i] == 's' || str[i] == 'S') {
			find = 1;
			buf[i] = 0;
			r = atoi(buf) * 1000 * 1000;
			break;
		}
		buf[i] = str[i];
		i++;
	}

	if (!find) {
		buf[i] = 0;
		r = atoi(buf);
	}

	return r;
}

void 
my_rate_to_str(nd_uint64_t rate, char *buf)
{
	if (rate < 1000)
		sprintf(buf, "%luB", rate);
	else if (rate < 1000000)
		sprintf(buf, "%.2fKB", rate / 1024.0f);
	else
		sprintf(buf, "%.2fMB", rate / (1024 * 1024.0f));
}