#ifndef __MY_TOOLS_H__
#define __MY_TOOLS_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <nd_core/nd_core.h>

#define my_log(fmt, ...) \
		fprintf(stderr, (fmt), ## __VA_ARGS__)


/// @af: AF_INET, AF_INET6
/// @type: SOCK_DGRAM, SOCK_STREAM
ND_SOCKET
my_socket_create(int af, int type, struct sockaddr *local_addr, int addr_len);

int 
my_tcp_send(ND_SOCKET s, void *buf, int buf_len);

int 
my_tcp_recv(ND_SOCKET s, void *buf, int buf_len);

void
socket_close(ND_SOCKET s);

/// @b: 1:nonblock   0:block
int
socket_set_noblock(ND_SOCKET s, int b);

int
socket_set_snd_tmo(ND_SOCKET s, int ms);

int
socket_set_rcv_tmo(ND_SOCKET s, int ms);

int
addr_to_str(char* buf, struct sockaddr *addr, int socklen);

int
my_get_inetaddr_info(const char *host, const char *port, struct sockaddr *so_addr, int ipv6);


/// @addr: ip:port
int
my_parser_addr_str(const char *addr, struct sockaddr *a, int ipv6);

int
my_parser_bytes_str(const char *str);

int
my_parser_usec_str(const char *str);

void 
my_rate_to_str(nd_uint64_t rate, char *buf);

#ifdef __cplusplus
}
#endif
#endif /// __MY_TOOLS_H__
