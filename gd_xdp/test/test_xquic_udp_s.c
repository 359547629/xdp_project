/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */

#include "my_tools.h"
#include "my_protocol.h"
#include <event2/listener.h>
#include <event2/util.h>
#include <event2/event.h>
#include <getopt.h>
#include <assert.h>

#include <xquic/xquic.h>
#include <xquic/xquic_typedef.h>

#ifdef _WIN32
#include "getopt.h"
#endif

#define my_log(level, fmt, ...) \
	nd_log(&g_global->log, (level), 1, (fmt), ## __VA_ARGS__)

#define XQC_PACKET_TMP_BUF_LEN 1500

#define XQC_ALPN_TRANSPORT "transport"

typedef struct
{
	int listen_port;
	int tmo;
	int max_once_io_bytes;
}config_t;

typedef struct my_channel_s{
	struct sockaddr_in  peer_addr;
	socklen_t peer_addrlen;
	xqc_cid_t cid;
}my_channel_t;

typedef struct
{
	config_t cfg;
	int cnn_cnt;
	int old_cnn_cnt;
	nd_log_info_t log;
	nd_queue_t nowait_io_que;
	struct event *nowait_io_tm_ev;
	struct event *tick_tm_ev;

	struct event_base *base;

	struct {
		int fd;
		xqc_engine_t        *engine;
		struct event        *ev_rd;
		struct event        *ev_wr;
		struct event        *ev_engine;
		struct sockaddr_in  local_addr;
		socklen_t           local_addrlen;
		struct {
			xqc_cong_ctrl_callback_t cong_ctrl;
			nd_uint32_t cong_flags;
			int pacing_on;
			int init_cwnd;
		}cfg;
	}xquic;
	unsigned nowait_io_tm_setup : 1;
}global_data_t;

global_data_t *g_global = NULL;


typedef struct
{
	nd_queue_node_t nowait_qnode;
	packet_t *rd_pkt;
	packet_t *wr_pkt;
	char hd[HEAD_LEN];
	int hd_pos;
	int once_rd_bytes;
	int once_wr_bytes;
	unsigned int ping_cnt;

	xqc_stream_t *stream;
	nd_uint64_t sid;

	unsigned in_nowait_q : 1;
	unsigned nowait_rd : 1;
	unsigned nowait_wr : 1;
	unsigned nowait_close : 1;
	unsigned error : 1;
}conn_t;

static inline nd_uint64_t
now_ts()
{
	/* get microsecond unit time */
	struct timeval tv;
	gettimeofday(&tv, NULL);
	nd_uint64_t ul = tv.tv_sec * (uint64_t)1000000 + tv.tv_usec;
	return  ul;
}

static int
global_init_quic();

static void
__conn_do_write(conn_t *c);
static void
__conn_do_read(conn_t *c);

static void
__global_nowait_io_tmo_cb(evutil_socket_t fd, short event, void *arg);

static void
__global_tick_tmo_cb(evutil_socket_t fd, short event, void *arg);

static conn_t* 
conn_new(xqc_stream_t *stream);
static void 
conn_free(conn_t *c);
static int 
conn_add_wait_read(conn_t *c);
static int 
conn_add_wait_write(conn_t *c);
static int
conn_add_nowait_read(conn_t *c);
static int
conn_add_nowait_write(conn_t *c);
static void 
conn_process_packet(conn_t *c, packet_t *pkt);

static void
conn_do_nowait_io(conn_t *c);

static int
xqc_server_create_socket(unsigned int port);
void
xqc_server_set_event_timer(xqc_msec_t wake_after, void *user_data);
int
xqc_server_accept(xqc_engine_t *engine, xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data);

ssize_t
xqc_server_write_socket(const unsigned char *buf, size_t size,
	const struct sockaddr *peer_addr,
	socklen_t peer_addrlen, void *user_data);

void
xqc_server_conn_update_cid_notify(xqc_connection_t *conn, const xqc_cid_t *retire_cid, const xqc_cid_t *new_cid, void *user_data);
static void
xqc_server_engine_callback(int fd, short what, void *arg);
int
xqc_server_conn_create_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data);
int
xqc_server_conn_close_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data);
void
xqc_server_conn_handshake_finished(xqc_connection_t *conn, void *user_data);

int
xqc_server_stream_create_notify(xqc_stream_t *stream, void *user_data);
int
xqc_server_stream_close_notify(xqc_stream_t *stream, void *user_data);
int
xqc_server_stream_write_notify(xqc_stream_t *stream, void *user_data);
int
xqc_server_stream_read_notify(xqc_stream_t *stream, void *user_data);

static void
xqc_server_socket_event_read(int fd, short what, void *arg);
static void
xqc_server_socket_event_write(int fd, short what, void *arg);
void
xqc_server_socket_write_handler();
void
xqc_server_socket_read_handler();

static global_data_t*
global_new()
{
	g_global = nd_calloc(sizeof(global_data_t));
	if (!g_global)
		return NULL;

	g_global->xquic.fd = -1;
	return g_global;
}

static int
global_init()
{
	nd_queue_init(&g_global->nowait_io_que);

	g_global->base = event_base_new();
	if (!g_global->base) {
		printf("event_base_new() error\n");
		return -1;
	}

	g_global->nowait_io_tm_ev = event_new(g_global->base, -1, 0, __global_nowait_io_tmo_cb, g_global->base);
	g_global->tick_tm_ev = event_new(g_global->base, -1, EV_PERSIST, __global_tick_tmo_cb, g_global->base);

	if (g_global->tick_tm_ev) {
		struct timeval t = { 1, 0 };
		event_add(g_global->tick_tm_ev, &t);
	}

	if (0 != global_init_quic()) {
		printf("global_init_quic() error\n");
		return -1;
	}

	return 0;
}

static int
global_init_quic()
{
	/// init xquic config
	g_global->xquic.cfg.pacing_on = 1;

	/// parse argv
	/// todo

	/// 
	xqc_engine_ssl_config_t  engine_ssl_config;
	memset(&engine_ssl_config, 0, sizeof(engine_ssl_config));
	engine_ssl_config.private_key_file = "./server.key";
	engine_ssl_config.cert_file = "./server.crt";
	engine_ssl_config.ciphers = XQC_TLS_CIPHERS;
	engine_ssl_config.groups = XQC_TLS_GROUPS;
	engine_ssl_config.session_ticket_key_data = NULL;
	engine_ssl_config.session_ticket_key_len = 0;

	xqc_engine_callback_t callback = {
		.set_event_timer = xqc_server_set_event_timer,
		.log_callbacks = {
			.xqc_log_write_err = NULL,
			.xqc_log_write_stat = NULL,
		},
		.keylog_cb = NULL,
	};

	xqc_transport_callbacks_t tcbs = {
		.server_accept = xqc_server_accept,
		.write_socket = xqc_server_write_socket,
		.conn_update_cid_notify = xqc_server_conn_update_cid_notify,
	};

	xqc_conn_settings_t conn_settings = {
		.pacing_on = g_global->xquic.cfg.pacing_on,
		.cong_ctrl_callback = g_global->xquic.cfg.cong_ctrl,
		.cc_params = { .customize_on = 1, .init_cwnd = 32, .cc_optimization_flags = g_global->xquic.cfg.cong_flags },
		.spurious_loss_detect_on = 0,
	};
	conn_settings.linger.linger_on = 1;

	xqc_server_set_conn_settings(&conn_settings);

	g_global->xquic.ev_engine = event_new(g_global->base, -1, 0, xqc_server_engine_callback, NULL);

	g_global->xquic.engine = xqc_engine_create(XQC_ENGINE_SERVER, NULL, &engine_ssl_config,
		&callback, &tcbs, NULL);
	if (g_global->xquic.engine == NULL) {
		printf("error create engine\n");
		return -1;
	}

	/* register transport callbacks */
	xqc_app_proto_callbacks_t ap_cbs = {
		.conn_cbs = {
			.conn_create_notify = xqc_server_conn_create_notify,
			.conn_close_notify = xqc_server_conn_close_notify,
			.conn_handshake_finished = xqc_server_conn_handshake_finished,
		},
		.stream_cbs = {
				.stream_write_notify = xqc_server_stream_write_notify,
				.stream_read_notify = xqc_server_stream_read_notify,
				.stream_create_notify = xqc_server_stream_create_notify,
				.stream_close_notify = xqc_server_stream_close_notify,
			}
	};

	xqc_engine_register_alpn(g_global->xquic.engine, XQC_ALPN_TRANSPORT, 9, &ap_cbs);

	g_global->xquic.fd = xqc_server_create_socket(g_global->cfg.listen_port);
	if (g_global->xquic.fd < 0) {
		printf("xqc_create_socket error\n");
		return -1;
	}

	g_global->xquic.ev_rd = event_new(g_global->base, g_global->xquic.fd, EV_READ | EV_PERSIST, xqc_server_socket_event_read, NULL);
	event_add(g_global->xquic.ev_rd, NULL);

	g_global->xquic.ev_wr = event_new(g_global->base, g_global->xquic.fd, EV_WRITE, xqc_server_socket_event_write, NULL);

	return 0;
}

static void
global_free()
{
	if (!g_global) return;
	/// 
	if (g_global->nowait_io_tm_ev) event_free(g_global->nowait_io_tm_ev);
	if (g_global->tick_tm_ev) event_free(g_global->tick_tm_ev);

	/// xquic uninit
	if (g_global->xquic.ev_engine) event_free(g_global->xquic.ev_engine);
	if (g_global->xquic.ev_rd) event_free(g_global->xquic.ev_rd);
	if (g_global->xquic.ev_wr) event_free(g_global->xquic.ev_wr);

	if (g_global->xquic.fd != -1) evutil_closesocket(g_global->xquic.fd);
	xqc_engine_destroy(g_global->xquic.engine);
	
	///
	if (g_global->base) event_base_free(g_global->base);
	nd_free(g_global);
}

static void
global_setup_nowait_tm()
{
	struct timeval t = { 0, 0 };

	if (g_global->nowait_io_tm_setup)
		return;

	event_add(g_global->nowait_io_tm_ev, &t);
	g_global->nowait_io_tm_setup = 1;
}

static void
global_insert_nowait_q(conn_t *c)
{
	global_setup_nowait_tm();
	if (!c->in_nowait_q) {
		nd_queue_insert_tail(&g_global->nowait_io_que, &c->nowait_qnode);
		c->in_nowait_q = 1;
	}
}

static void
__global_nowait_io_tmo_cb(evutil_socket_t fd, short event, void *arg)
{
	nd_queue_t que;
	nd_queue_t *node;
	conn_t* c;

	g_global->nowait_io_tm_setup = 0;

	if (nd_queue_is_empty(&g_global->nowait_io_que))
		return;

	/// copy, ��ֹ���������б���������
	nd_queue_init(&que);
	nd_queue_copy(&g_global->nowait_io_que, &que);
	nd_queue_clear(&g_global->nowait_io_que);

	while (!nd_queue_is_empty(&que)) {
		node = nd_queue_head(&que);
		c = nd_queue_data(node, conn_t, nowait_qnode);
		nd_queue_remove(node);
		nd_assert(c->in_nowait_q);
		c->in_nowait_q = 0;
		conn_do_nowait_io(c);
	}
}

static conn_t*
conn_new(xqc_stream_t *stream)
{
	conn_t *c;
	c = nd_calloc(sizeof(conn_t));
	if (!c)
		return NULL;

	c->sid = xqc_stream_id(stream);
	c->stream = stream;
	g_global->cnn_cnt++;
	
	my_log(ND_LOG_LV_INFO, "accept a new stream: id=%llu", c->sid);
	return c;
}

static void
conn_free(conn_t *c)
{
	nd_assert(g_global->cnn_cnt > 0);
	g_global->cnn_cnt--;

	if (c->in_nowait_q) nd_queue_remove(&c->nowait_qnode);

	if (c->rd_pkt) packet_free(c->rd_pkt);
	if (c->wr_pkt) packet_free(c->wr_pkt);

	my_log(ND_LOG_LV_INFO, "stream closed: id=%llu", c->sid);
	nd_free(c);
}

static int
conn_add_wait_read(conn_t *c)
{
	/// xquic��������¼�֪ͨ����
	return 0;
}

static int
conn_add_wait_write(conn_t *c)
{
	/// xquic��������¼�֪ͨ����
	return 0;
}

static int
conn_add_nowait_read(conn_t *c)
{
	global_insert_nowait_q(c);
	c->nowait_rd = 1;
	return 0;
}

static int
conn_add_nowait_write(conn_t *c)
{
	global_insert_nowait_q(c);
	c->nowait_wr = 1;
	return 0;
}

static int
conn_add_nowait_close(conn_t *c)
{
	/// ���ô����־
	c->error = 1;

	global_insert_nowait_q(c);
	c->nowait_close = 1;
	return 0;
}

static void
conn_do_nowait_io(conn_t *c)
{
	c->in_nowait_q = 0;

	if (c->nowait_close) {
		c->nowait_close = 0;
		/// ͨ��xqc_stream_close������
		xqc_stream_close(c->stream);
		return;
	}

	if (c->nowait_rd) {
		c->nowait_rd = 0;
		__conn_do_read(c);
	}
	if (c->nowait_wr) {
		c->nowait_wr = 0;
		__conn_do_write(c);
	}
}

static void
__conn_do_write(conn_t *c)
{
	int r, max_write;
	head_t h;

	if (c->error) return;

	if (!c->wr_pkt || 
		c->wr_pkt->rd_pos >= c->wr_pkt->wr_pos ||
		c->wr_pkt->wr_pos == 0) {
		return;
	}

	hd_cdr_read(&h, c->wr_pkt->buf);

	max_write = c->wr_pkt->wr_pos - c->wr_pkt->rd_pos;
	if (g_global->cfg.max_once_io_bytes > 0) {
		max_write = nd_min(max_write, g_global->cfg.max_once_io_bytes);
	}

	r = xqc_stream_send(c->stream, c->wr_pkt->buf + c->wr_pkt->rd_pos, max_write, 0);
	if (r < 0) {
		if (r == -XQC_EAGAIN) {
			conn_add_wait_write(c);
		}
		else {
			conn_add_nowait_close(c);
		}
		return;
	}

	c->wr_pkt->rd_pos += r;
	if (c->wr_pkt->rd_pos < c->wr_pkt->wr_pos) {
		conn_add_nowait_write(c);
		return;
	}

	/// send finished
	switch (h.cmd) {
	case HD_CMD_ECHO:
	case HD_CMD_QUERY:
	case HD_CMD_SHOT:
	default:
	{
		packet_recycle(c->wr_pkt);
		/// ֱ�Ӷ��������ɶ�����ע����¼�
		conn_add_nowait_read(c);
	}
	break;
	}
}

static void
__conn_do_read(conn_t *c)
{
	int r;
	head_t h;
	unsigned char fin = 0;

	if (c->error) return;

	/// 1. read header
	if (c->hd_pos < HEAD_LEN) {
		r = xqc_stream_recv(c->stream, c->hd + c->hd_pos, HEAD_LEN - c->hd_pos, &fin);
		if (r < 0) {
			if (r == -XQC_EAGAIN) {
				conn_add_wait_read(c);
			}
			else {
				conn_add_nowait_close(c);
			}
			return;
		}

		c->hd_pos += r;
		if (c->hd_pos < HEAD_LEN) {
			conn_add_nowait_read(c);
			return;
		}

		hd_cdr_read(&h, c->hd);
		if (h.len > PKT_MAX_SIZE || h.ack_len + HEAD_LEN > PKT_MAX_SIZE) {
			my_log(ND_LOG_LV_ERROR, "read a invalid packet: len=%u, ack_len=%u", h.len, h.ack_len);
			conn_add_nowait_close(c);
			return;
		}

		if (c->rd_pkt) {
			packet_recycle(c->rd_pkt);
			if (0 != packet_resize(c->rd_pkt, h.len)) {
				packet_free(c->rd_pkt);
				c->rd_pkt = NULL;
			}
		}
		else {
			c->rd_pkt = packet_new(h.len);
		}
	
		if (!c->rd_pkt) {
			my_log(ND_LOG_LV_ERROR, "out of memory");
			conn_add_nowait_close(c);
			return;
		}
		memcpy(c->rd_pkt->buf, c->hd, HEAD_LEN);
		c->rd_pkt->wr_pos = HEAD_LEN;
	}
	else {
		hd_cdr_read(&h, c->rd_pkt->buf);
	}

	/// 2. read body
	if (c->rd_pkt->wr_pos < (int)h.len) {
		int max_read = h.len - c->rd_pkt->wr_pos;
		if (g_global->cfg.max_once_io_bytes > 0) {
			max_read = nd_min(max_read, g_global->cfg.max_once_io_bytes);
		}

		r = xqc_stream_recv(c->stream, c->rd_pkt->buf + c->rd_pkt->wr_pos, max_read, &fin);
		if (r < 0) {
			if (r == -XQC_EAGAIN) {
				conn_add_wait_read(c);
			}
			else {
				c->error = 1;
				conn_add_nowait_close(c);
			}
			return;
		}

		c->once_rd_bytes += r;
		c->rd_pkt->wr_pos += r;
		if (c->rd_pkt->wr_pos < (int)h.len) {
			conn_add_nowait_read(c);
			return;
		}
	}

	/// reset 
	c->hd_pos = 0;

	/// 3. read finished
	conn_process_packet(c, c->rd_pkt);
	packet_recycle(c->rd_pkt);
}

static void
conn_process_packet(conn_t *c, packet_t *pkt)
{
	head_t h;
	hd_cdr_read(&h, pkt->buf);

	switch (h.cmd) {
	case HD_CMD_ECHO:
		{
			if (c->wr_pkt) {
				packet_recycle(c->wr_pkt);
				if (0 != packet_resize(c->wr_pkt, h.len)) {
					packet_free(c->wr_pkt);
					c->wr_pkt = NULL;
				}
			}
			else {
				c->wr_pkt = packet_new(h.len);
			}
			
			if (!c->wr_pkt) {
				my_log(ND_LOG_LV_ERROR, "out of memoryd");
				conn_add_nowait_close(c);
				return;
			}

			h.flag |= HD_FLAG_ACK;
			hd_cdr_write(&h, c->wr_pkt->buf);
			memcpy(c->wr_pkt->buf + HEAD_LEN, pkt->buf + HEAD_LEN, h.len - HEAD_LEN);
			c->wr_pkt->wr_pos = h.len;
			/// ֱ��д��������д����ע��д�¼�
			conn_add_nowait_write(c);
		}
		break;
	case HD_CMD_QUERY:
		{
			h.len = h.ack_len + HEAD_LEN;
			h.ack_len = 0;
			h.flag |= HD_FLAG_ACK;

			if (c->wr_pkt) {
				packet_recycle(c->wr_pkt);
				if (0 != packet_resize(c->wr_pkt, h.len)) {
					packet_free(c->wr_pkt);
					c->wr_pkt = NULL;
				}
			}
			else {
				c->wr_pkt = packet_new(h.len);
			}

			if (!c->wr_pkt) {
				my_log(ND_LOG_LV_ERROR, "out of memory");
				conn_add_nowait_close(c);
				return;
			}

			hd_cdr_write(&h, c->wr_pkt->buf);
			/// �����������ݼ���
			c->wr_pkt->wr_pos = h.len;

			/// ֱ��д��������д����ע��д�¼�
			conn_add_nowait_write(c);
		}
		break;
	case HD_CMD_SHOT:
		{
			/// shot ģʽֻ����д
			/// ֱ�Ӷ��������ɶ�����ע����¼�
			conn_add_nowait_read(c);
		}
		break;
	default:
		{
			my_log(ND_LOG_LV_ERROR, "read a invalid packet: cmd=%d", h.cmd);
			conn_add_nowait_close(c);
		}
		break;
	}
}

static void
__global_tick_tmo_cb(evutil_socket_t fd, short event, void *arg)
{
	if (g_global->old_cnn_cnt != g_global->cnn_cnt) {
		g_global->old_cnn_cnt = g_global->cnn_cnt;
		my_log(ND_LOG_LV_INFO, "cnn_cnt=%u", g_global->cnn_cnt);
	}
}

static int
xqc_server_create_socket(unsigned int port)
{
	int fd;
	int type = AF_INET;
	g_global->xquic.local_addrlen = sizeof(struct sockaddr_in);
	int size;
	int optval;

	memset(&g_global->xquic.local_addr, 0, sizeof(g_global->xquic.local_addr));
	g_global->xquic.local_addr.sin_family = AF_INET;
	g_global->xquic.local_addr.sin_port = htons(port);
	g_global->xquic.local_addr.sin_addr.s_addr = htonl(INADDR_ANY);

	fd = socket(type, SOCK_DGRAM, 0);
	if (fd < 0) {
		printf("create socket failed, errno: %d\n", errno);
		return -1;
	}

	if (fcntl(fd, F_SETFL, O_NONBLOCK) == -1) {
		printf("set socket nonblock failed, errno: %d\n", errno);
		goto err;
	}

	optval = 1;
	if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) < 0) {
		printf("setsockopt failed, errno: %d\n", errno);
		goto err;
	}

	size = 1 * 1024 * 1024;
	if (setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &size, sizeof(int)) < 0) {
		printf("setsockopt failed, errno: %d\n", errno);
		goto err;
	}

	if (setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &size, sizeof(int)) < 0) {
		printf("setsockopt failed, errno: %d\n", errno);
		goto err;
	}

	if (bind(fd, (struct sockaddr*)&g_global->xquic.local_addr, g_global->xquic.local_addrlen) < 0) {
		printf("bind socket failed, errno: %d\n", errno);
		goto err;
	}

	return fd;

err:
	close(fd);
	return -1;
}

void
xqc_server_set_event_timer(xqc_msec_t wake_after, void *user_data)
{
	struct timeval tv;
	tv.tv_sec = wake_after / 1000000;
	tv.tv_usec = wake_after % 1000000;
	event_add(g_global->xquic.ev_engine, &tv);
}

int
xqc_server_accept(xqc_engine_t *engine, xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data)
{
	my_channel_t *ch = nd_calloc(sizeof(my_channel_t));
	xqc_conn_set_transport_user_data(conn, ch);

	xqc_int_t ret = xqc_conn_get_peer_addr(conn, (struct sockaddr *)&ch->peer_addr,
		sizeof(ch->peer_addr), &ch->peer_addrlen);
	if (ret != XQC_OK) {
		return -1;
	}

	memcpy(&ch->cid, cid, sizeof(*cid));
	return 0;
}

ssize_t
xqc_server_write_socket(const unsigned char *buf, size_t size,
		const struct sockaddr *peer_addr,
		socklen_t peer_addrlen, void *user_data)
{
	int res = -1;
	int fd = g_global->xquic.fd;

	while(1) {
		errno = 0;
		res = sendto(fd, buf, size, 0, peer_addr, peer_addrlen);
		//printf("sendto %u\n", res);
		if (res >= 0)
			break;

		if (errno == EAGAIN) {
			event_add(g_global->xquic.ev_wr, NULL);
			return XQC_SOCKET_EAGAIN;
		}
		else if (errno == EINTR)
			continue;
		else break;
	}
	return res;
}

void
xqc_server_conn_update_cid_notify(xqc_connection_t *conn, const xqc_cid_t *retire_cid, const xqc_cid_t *new_cid, void *user_data)
{
	my_channel_t *ch = (my_channel_t *)user_data;
	memcpy(&ch->cid, new_cid, sizeof(*new_cid));

	//printf("====>RETIRE SCID:%s\n", xqc_scid_str(retire_cid));
	//printf("====>SCID:%s\n", xqc_scid_str(new_cid));
	//printf("====>DCID:%s\n", xqc_dcid_str_by_scid(g_global->xquic.engine, new_cid));
}

static void
xqc_server_engine_callback(int fd, short what, void *arg)
{
	xqc_engine_main_logic(g_global->xquic.engine);
}

int
xqc_server_conn_create_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data)
{
	/// do nothing
	return 0;
}

int
xqc_server_conn_close_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data)
{
	my_channel_t *ch = (my_channel_t*)user_data;
	xqc_conn_stats_t stats = xqc_conn_get_stats(g_global->xquic.engine, cid);

	nd_free(ch);
	return 0;
}

void
xqc_server_conn_handshake_finished(xqc_connection_t *conn, void *user_data)
{
	// do nothing
	my_channel_t *ch = (my_channel_t*)user_data;
}

int
xqc_server_stream_create_notify(xqc_stream_t *stream, void *user_data)
{
	conn_t *c = conn_new(stream);
	xqc_stream_set_user_data(stream, c);
	return 0;
}

int
xqc_server_stream_close_notify(xqc_stream_t *stream, void *user_data)
{
	conn_t *c = (conn_t*)user_data;
	conn_free(c);
	return 0;
}

int
xqc_server_stream_write_notify(xqc_stream_t *stream, void *user_data)
{
	conn_t *c = (conn_t*)user_data;
	__conn_do_write(c);
	return 0;
}

int
xqc_server_stream_read_notify(xqc_stream_t *stream, void *user_data)
{
	conn_t *c = (conn_t*)user_data;
	__conn_do_read(c);
	return 0;
}

void
xqc_server_socket_write_handler()
{
	xqc_engine_main_logic(g_global->xquic.engine);
}

void
xqc_server_socket_read_handler()
{
	//DEBUG;
	ssize_t recv_sum = 0;
	struct sockaddr_in peer_addr;
	socklen_t peer_addrlen = sizeof(struct sockaddr_in);
	ssize_t recv_size = 0;
	unsigned char packet_buf[XQC_PACKET_TMP_BUF_LEN];
	uint64_t recv_time;

#ifdef __linux__
	int batch = 0; /* packets are not necessarily on the same connection */
	if (batch) {
#define VLEN 100
#define BUFSIZE XQC_PACKET_TMP_BUF_LEN
#define TIMEOUT 10
		struct sockaddr_in pa[VLEN];
		struct mmsghdr msgs[VLEN];
		struct iovec iovecs[VLEN];
		char bufs[VLEN][BUFSIZE + 1];
		struct timespec timeout;
		int retval;

		do {
			memset(msgs, 0, sizeof(msgs));
			for (int i = 0; i < VLEN; i++) {
				iovecs[i].iov_base = bufs[i];
				iovecs[i].iov_len = BUFSIZE;
				msgs[i].msg_hdr.msg_iov = &iovecs[i];
				msgs[i].msg_hdr.msg_iovlen = 1;
				msgs[i].msg_hdr.msg_name = &pa[i];
				msgs[i].msg_hdr.msg_namelen = peer_addrlen;
			}

			timeout.tv_sec = TIMEOUT;
			timeout.tv_nsec = 0;

			retval = recvmmsg(g_global->xquic.fd, msgs, VLEN, 0, &timeout);
			if (retval == -1) {
				break;
			}

			uint64_t recv_time = now_ts();
			for (int i = 0; i < retval; i++) {
				recv_sum += msgs[i].msg_len;

				if (xqc_engine_packet_process(g_global->xquic.engine, iovecs[i].iov_base, msgs[i].msg_len,
					(struct sockaddr *) (&g_global->xquic.local_addr), g_global->xquic.local_addrlen,
					(struct sockaddr *) (&pa[i]), peer_addrlen,
					(xqc_msec_t)recv_time, NULL) != XQC_OK)
				{
					printf("xqc_server_read_handler: packet process err\n");
					return;
				}
			}
		} while (retval > 0);
		goto finish_recv;
	}
#endif

	do {
		recv_size = recvfrom(g_global->xquic.fd, packet_buf, sizeof(packet_buf), 0, (struct sockaddr *) &peer_addr,
			&peer_addrlen);
		//printf("recvfrom %u\n", recv_size);
		if (recv_size < 0 && errno == EAGAIN) {
			break;
		}

		if (recv_size < 0) {
			printf("!!!!!!!!!recvfrom: recvmsg = %zd err=%s\n", recv_size, strerror(errno));
			break;
		}

		recv_sum += recv_size;

		recv_time = now_ts();
		if (xqc_engine_packet_process(g_global->xquic.engine, packet_buf, recv_size,
			(struct sockaddr *) (&g_global->xquic.local_addr), g_global->xquic.local_addrlen,
			(struct sockaddr *) (&peer_addr), peer_addrlen,
			(xqc_msec_t)recv_time, NULL) != XQC_OK)
		{
			printf("xqc_server_read_handler: packet process err\n");
			return;
		}
	} while (recv_size > 0);

finish_recv:
	xqc_engine_finish_recv(g_global->xquic.engine);
}


static void
xqc_server_socket_event_read(int fd, short what, void *arg)
{
	xqc_server_socket_read_handler();
}

static void
xqc_server_socket_event_write(int fd, short what, void *arg)
{
	xqc_server_socket_write_handler();
}

static void
print_arg()
{
	static const char* str = "tcp_s [option]:\n"
		"     -p: listen port\n"
		"     -o: time out(u: us, m: ms, s: sec)\n"
		"     -L: max_once_io_bytes(b: bytes, k: KB, m: MB)\n"
		"     -C: XUQIC cc mode. (r:reno b:bbr c:cubic B:bbr2 bbr+ bbr2+, default bbr)\n"
		"     -P: XUQIC pacing on\n"
		"     -W: XUQIC init_cwnd, default 32\n"
		"     -l: enable log\n"
		"     -h: help\n"
		;
	printf("%s", str);
}

static int
parse_cc_mode(const char *s)
{
	xqc_cong_ctrl_callback_t cong_ctrl;
	char c_cong_ctl;
	int c_cong_plus = 0;
	nd_uint32_t cong_flags = 0;

	c_cong_ctl = s[0];
	if (strncmp("bbr2", s, 4) == 0) {
		c_cong_ctl = 'B';
	}
	if (strncmp("bbr2+", s, 5) == 0
		|| strncmp("bbr+", s, 4) == 0)
	{
		c_cong_plus = 1;
	}
	
	if (c_cong_ctl == 'b') {
		cong_ctrl = xqc_bbr_cb;
		cong_flags = XQC_BBR_FLAG_NONE;
#if XQC_BBR_RTTVAR_COMPENSATION_ENABLED
		if (c_cong_plus) {
			cong_flags |= XQC_BBR_FLAG_RTTVAR_COMPENSATION;
		}
#endif
	}
#ifndef XQC_DISABLE_RENO
	else if (c_cong_ctl == 'r') {
		cong_ctrl = xqc_reno_cb;
	}
#endif
	else if (c_cong_ctl == 'c') {
		cong_ctrl = xqc_cubic_cb;
	}
#ifdef XQC_ENABLE_BBR2
	else if (c_cong_ctl == 'B') {
		cong_ctrl = xqc_bbr2_cb;
#if XQC_BBR2_PLUS_ENABLED
		if (c_cong_plus) {
			cong_flags |= XQC_BBR2_FLAG_RTTVAR_COMPENSATION;
			cong_flags |= XQC_BBR2_FLAG_FAST_CONVERGENCE;
		}
#endif
	}
#endif
	else {
		printf("unknown cong_ctrl, option is b, r, c\n");
		return -1;
	}

	g_global->xquic.cfg.cong_ctrl = cong_ctrl;
	g_global->xquic.cfg.cong_flags = cong_flags;
	return 0;
}

static int
parse_arg(config_t *cfg, int argc, char **argv)
{
	int opt = 0;

	cfg->tmo = 30*1000;
	cfg->listen_port = 0;

	/// Ĭ��bbr
	g_global->xquic.cfg.cong_ctrl = xqc_bbr_cb;
	g_global->xquic.cfg.cong_flags = 0;
	g_global->xquic.cfg.init_cwnd = 32;

	while ((opt = getopt(argc, argv, "p:o:L:C:W:Phl")) != -1) {
		switch (opt) {
		case 'p':
			cfg->listen_port = atoi(optarg);
			printf("-p, listen_port = %d\n", cfg->listen_port);
			break;
		case 'o':
			cfg->tmo = my_parser_usec_str(optarg);
			cfg->tmo /= 1000 * 1000;
			printf("-o, tmo = %d sec\n", cfg->tmo);
			break;
		case 'L':
			{
				cfg->max_once_io_bytes = my_parser_bytes_str(optarg);
				printf("-L, max_once_io_bytes = %d\n", cfg->max_once_io_bytes);
			}
			break;
		case 'C':
			if (0 != parse_cc_mode(optarg)) {
				return -1;
			}
			break;
		case 'P':
			g_global->xquic.cfg.pacing_on = 1;
			printf("XQUIC pacing on\n");
			break;
		case 'W':
			g_global->xquic.cfg.init_cwnd = atoi(optarg);
			printf("-p, XQUIC init_cwnd = %d\n", g_global->xquic.cfg.init_cwnd);
			break;
		case 'h':
			print_arg();
			break;
		case 'l':
			printf("-l, log on\n");
			g_global->log.config.level = 0xffff;
			g_global->log.config.opt = ND_LOG_OPT_CONSOLE;
			break;
		}
	}

	if (cfg->listen_port == 0) {
		printf("invalid listen_port\n");
		return -1;
	}
	return 0;
}

int
main(int argc, char **argv)
{
#ifdef _WIN32
	WSADATA wsa_data;
	WSAStartup(0x0201, &wsa_data);
#endif

	if (!global_new()) {
		return -1;
	}

	if (0 != parse_arg(&g_global->cfg, argc, argv)) {
		printf("parse_arg error\n");
		print_arg();
		goto do_end;
	}

	if (0 != global_init()) {
		printf("global_init() error\n");
		goto do_end;
	}

	event_base_dispatch(g_global->base);

do_end:	
	global_free();
	printf("app exit\n");
	return 0;
}