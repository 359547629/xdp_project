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
#include <event2/bufferevent.h>
#include <event2/buffer.h>
#include <event2/util.h>
#include <event2/event.h>
#include <getopt.h>
#include <assert.h>

#include <xquic/xquic.h>
#include <xquic/xquic_typedef.h>

#ifdef _WIN32
#include "getopt.h"
#endif

#define XQC_PACKET_TMP_BUF_LEN 1500

#define XQC_ALPN_TRANSPORT "transport"

#define my_log(level, fmt, ...) \
	nd_log(&g_global->log, (level), 1, (fmt), ## __VA_ARGS__)

typedef struct
{
	int listen_port;
	int tmo;
	/// ping���ʱ��
	int ping_interval_tm;
	int data_len;
	int ack_len;
	int ping_cnt;
	int mode;
	int max_cnn_cnt;
	int max_once_io_bytes;
}config_t;

typedef struct my_channel_s{
	xqc_cid_t           cid;
}my_channel_t;

typedef struct
{
	config_t cfg;
	int cnn_cnt;
	int pending_cnn_cnt;
	int try_cnn_cnt;
	nd_log_info_t log;
	struct sockaddr_in serv_addr;
	socklen_t serv_addr_len;

	struct sockaddr_in local_addr;
	int get_local_addr;
	socklen_t local_addrlen;

	nd_queue_t nowait_io_que;
	struct event *nowait_io_tm_ev;
	struct event *tick_tm_ev;
	struct event_base *base;

	struct {
		int fd;
		struct event        *ev_rd;
		struct event        *ev_wr;
		xqc_engine_t        *engine;
		struct event        *ev_engine;
		/// ��@use_one_channel=1, 
		my_channel_t *ch;
		struct {
			xqc_cong_ctrl_callback_t cong_ctrl;
			nd_uint32_t cong_flags;
			int pacing_on;
			int init_cwnd;
			/// 
			int use_one_channel;
		}cfg;
	}xquic;

	struct {
		nd_uint_t min_rtt;
		nd_uint_t max_rtt;
		nd_uint_t smp_rtt;
		struct {
			nd_uint_t ave;
			nd_uint_t sum;
			nd_uint_t cnt;
		}average_rtt_info;
		int rtt_update;

		nd_uint_t qps;
		nd_uint_t ping_cnt;
		nd_uint_t ping_ack_cnt;
	}info;

	unsigned nowait_io_tm_setup : 1;
}global_data_t;

global_data_t *g_global = NULL;

typedef struct
{
	nd_queue_node_t nowait_qnode;
	struct event *ping_tm_ev;
	packet_t *rd_pkt;
	packet_t *wr_pkt;
	char hd[HEAD_LEN];
	int hd_pos;
	int once_rd_bytes;
	int once_wr_bytes;
	unsigned int ping_cnt;
	nd_uint64_t ping_start_us;

	my_channel_t *ch;
	xqc_stream_t *stream;
	nd_uint64_t sid;

	unsigned in_nowait_q : 1;
	unsigned nowait_rd : 1;
	unsigned nowait_wr : 1;
	unsigned nowait_close : 1;
	unsigned error : 1;
	unsigned chnannel_closed : 1;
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
__conn_ping_tmo_cb(evutil_socket_t fd, short event, void *arg);
static void
__conn_do_write(conn_t *c, int chk);
static void
__conn_do_read(conn_t *c);

static void
__global_nowait_io_tmo_cb(evutil_socket_t fd, short event, void *arg);

static void
__global_tick_tmo_cb(evutil_socket_t fd, short event, void *arg);

static my_channel_t*
channel_new();
static void
channel_free(my_channel_t* ch);
static void
channel_close(my_channel_t* ch);

static conn_t*
conn_new(my_channel_t *ch);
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
conn_update_info(conn_t *c, packet_t *pkt, head_t *h);

static void
conn_do_nowait_io(conn_t *c);

static int
do_connect(struct event_base *base);
static void
__on_connect(conn_t *c);

void
xqc_client_set_event_timer(xqc_msec_t wake_after, void *user_data);
static void
xqc_client_engine_callback(int fd, short what, void *arg);
ssize_t
xqc_client_write_socket(const unsigned char *buf, size_t size,
const struct sockaddr *peer_addr, socklen_t peer_addrlen, void *user);
int
xqc_client_conn_create_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data);
int
xqc_client_conn_close_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data);

void
xqc_client_conn_ping_acked_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *ping_user_data, void *user_data);
void
xqc_client_conn_handshake_finished(xqc_connection_t *conn, void *user_data);

int
xqc_client_stream_write_notify(xqc_stream_t *stream, void *user_data);
int
xqc_client_stream_read_notify(xqc_stream_t *stream, void *user_data);
int
xqc_client_stream_close_notify(xqc_stream_t *stream, void *user_data);
static void
xqc_client_socket_event_read(int fd, short what, void *arg);
static void
xqc_client_socket_event_write(int fd, short what, void *arg);
static void
save_session_cb(const char * data, size_t data_len, void *user_data);
static void
xqc_client_save_token(const unsigned char *token, unsigned token_len, void *user_data);
static void
save_tp_cb(const char * data, size_t data_len, void * user_data);
static int
xqc_client_cert_verify(const unsigned char *certs[],
const size_t cert_len[], size_t certs_len, void *conn_user_data);


static global_data_t*
global_new()
{
	g_global = nd_calloc(sizeof(global_data_t));
	if (!g_global)
		return NULL;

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

static void
global_free()
{
	if (!g_global) return;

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

static int 
__create_socket()
{
	int size;
	int fd = -1;

	/* create fd & set socket option */
	fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (fd < 0) {
		printf("create socket failed, errno: %d\n", errno);
		return -1;
	}

	if (fcntl(fd, F_SETFL, O_NONBLOCK) == -1) {
		printf("set socket nonblock failed, errno: %d\n", errno);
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

	return fd;
err:
	close(fd);
	return -1;
}
static int
global_init_quic()
{
	g_global->xquic.fd = __create_socket();
	if (-1 == g_global->xquic.fd)
		return -1;

	memset(&g_global->local_addr, 0, sizeof(g_global->local_addr));
	g_global->local_addr.sin_family = AF_INET;
	g_global->local_addrlen = sizeof(g_global->local_addr);
	bind(g_global->xquic.fd, &g_global->local_addr, g_global->local_addrlen);

	g_global->xquic.ev_rd = event_new(g_global->base, g_global->xquic.fd, EV_READ | EV_PERSIST, xqc_client_socket_event_read, NULL);
	event_add(g_global->xquic.ev_rd, NULL);

	g_global->xquic.ev_wr = event_new(g_global->base, g_global->xquic.fd, EV_WRITE, xqc_client_socket_event_write, NULL);

	xqc_engine_ssl_config_t  engine_ssl_config;
	memset(&engine_ssl_config, 0, sizeof(engine_ssl_config));
	/* client does not need to fill in private_key_file & cert_file */
	engine_ssl_config.ciphers = XQC_TLS_CIPHERS;
	engine_ssl_config.groups = XQC_TLS_GROUPS;

	xqc_engine_callback_t callback = {
		.set_event_timer = xqc_client_set_event_timer, /* call xqc_engine_main_logic when the timer expires */
		.log_callbacks = {
			.xqc_log_write_err = NULL,
			.xqc_log_write_stat = NULL,
		},
		.keylog_cb = NULL,
	};

	xqc_transport_callbacks_t tcbs = {
		.write_socket = xqc_client_write_socket,
		.save_token = xqc_client_save_token,
		.save_session_cb = save_session_cb,
		.save_tp_cb = save_tp_cb,
		.cert_verify_cb = xqc_client_cert_verify,
	};

	g_global->xquic.ev_engine = event_new(g_global->base, -1, 0, xqc_client_engine_callback, NULL);

	g_global->xquic.engine = xqc_engine_create(XQC_ENGINE_CLIENT, NULL, &engine_ssl_config,
		&callback, &tcbs, NULL);
	if (g_global->xquic.engine == NULL) {
		printf("xqc_engine_create error\n");
		return -1;
	}

	/* register transport callbacks */
	xqc_app_proto_callbacks_t ap_cbs = {
		.conn_cbs = {
			.conn_create_notify = xqc_client_conn_create_notify,
			.conn_close_notify = xqc_client_conn_close_notify,
			.conn_handshake_finished = xqc_client_conn_handshake_finished,
			.conn_ping_acked = xqc_client_conn_ping_acked_notify,
		},
		.stream_cbs = {
				.stream_write_notify = xqc_client_stream_write_notify,
				.stream_read_notify = xqc_client_stream_read_notify,
				.stream_close_notify = xqc_client_stream_close_notify,
			}
	};

	xqc_engine_register_alpn(g_global->xquic.engine, XQC_ALPN_TRANSPORT, 9, &ap_cbs);

	return 0;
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

static my_channel_t*
channel_new()
{
	my_channel_t *ch = nd_calloc(sizeof(my_channel_t));
	if (!ch) return NULL;

	xqc_conn_settings_t conn_settings = {
		.pacing_on = g_global->xquic.cfg.pacing_on,
		.ping_on = 0,
		.cong_ctrl_callback = g_global->xquic.cfg.cong_ctrl,
		.cc_params = { .customize_on = 1, .init_cwnd = g_global->xquic.cfg.pacing_on, .cc_optimization_flags = g_global->xquic.cfg.cong_flags },
		//.so_sndbuf  =   1024*1024,
		.proto_version = XQC_VERSION_V1,
		.spurious_loss_detect_on = 0,
		.keyupdate_pkt_threshold = 0,
	};

	xqc_conn_ssl_config_t conn_ssl_config;
	memset(&conn_ssl_config, 0, sizeof(conn_ssl_config));

	const xqc_cid_t *cid;
	cid = xqc_connect(g_global->xquic.engine, &conn_settings, NULL, 0,
		"127.0.0.1", 1/*no crypt*/, &conn_ssl_config, (struct sockaddr*)&g_global->serv_addr,
		g_global->serv_addr_len, XQC_ALPN_TRANSPORT, ch);

	if (!cid){
		channel_free(ch);
		return NULL;
	}

	memcpy(&ch->cid, cid, sizeof(xqc_cid_t));
	return ch;
}

static void
channel_close(my_channel_t* ch)
{
	xqc_conn_close(g_global->xquic.engine, &ch->cid);
}

static void
channel_free(my_channel_t* ch)
{
	if (!ch) return;

	nd_free(ch);
}


static conn_t*
conn_new(my_channel_t *ch)
{
	conn_t *c;
	c = nd_calloc(sizeof(conn_t));
	if (!c)
		return NULL;

	c->ch = ch;
	c->stream = xqc_stream_create(g_global->xquic.engine, &ch->cid, c);
	if (c->stream == NULL) {
		printf("xqc_stream_create error\n");
		nd_free(c);
		return NULL;
	}

	c->ping_tm_ev = event_new(g_global->base, -1, 0, __conn_ping_tmo_cb, c);

	g_global->cnn_cnt++;

	__on_connect(c);
	return c;
}

static void
conn_free(conn_t *c)
{
	nd_assert(g_global->cnn_cnt > 0);
	g_global->cnn_cnt--;

	if (c->in_nowait_q) nd_queue_remove(&c->nowait_qnode);
	if (c->ping_tm_ev) event_free(c->ping_tm_ev);

	if (c->rd_pkt) packet_free(c->rd_pkt);
	if (c->wr_pkt) packet_free(c->wr_pkt);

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
		/// �ر�ch
		if (!g_global->xquic.cfg.use_one_channel && c->ch && !c->chnannel_closed) {
			c->chnannel_closed = 1;
			channel_close(c->ch);
		}
		return;
	}

	if (c->nowait_rd) {
		c->nowait_rd = 0;
		__conn_do_read(c);
	}
	if (c->nowait_wr) {
		c->nowait_wr = 0;
		__conn_do_write(c, 1);
	}
}

static int
conn_make_cmd_packet(conn_t *c)
{
	head_t h;
	h.cmd = (nd_uint8_t)g_global->cfg.mode;
	h.ack_len = g_global->cfg.ack_len;
	h.ts = (nd_uint32_t)nd_get_ts();
	h.len = g_global->cfg.data_len + HEAD_LEN;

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
		return -1;
	}

	hd_cdr_write(&h, c->wr_pkt->buf);
	c->wr_pkt->wr_pos = h.len;
	return 0;
}

static void
conn_send_cmd(conn_t *c)
{
	if (g_global->cfg.ping_cnt > 0 && 
		(int)c->ping_cnt >= g_global->cfg.ping_cnt) {
		conn_add_nowait_close(c);
		return;
	}
	if (0 != conn_make_cmd_packet(c)) {
		conn_add_nowait_close(c);
		return;
	}
	if (g_global->cfg.ping_interval_tm <= 0) {
		conn_add_nowait_write(c);
	}
	else {
		struct timeval t;
		t.tv_sec = g_global->cfg.ping_interval_tm / (1000*1000);
		t.tv_usec = g_global->cfg.ping_interval_tm % (1000 * 1000);
		event_add(c->ping_tm_ev, &t);
	}
}

static void
__conn_ping_tmo_cb(evutil_socket_t fd, short event, void *arg)
{
	conn_t *c = (conn_t *)arg;
	__conn_do_write(c, 1);
}

static void
__conn_do_write(conn_t *c, int chk)
{
	int r, max_write;
	head_t h;

	if (!c->wr_pkt || c->wr_pkt->rd_pos >= c->wr_pkt->wr_pos || c->wr_pkt->wr_pos == 0) {
		if (0&& chk) {
			my_log(ND_LOG_LV_ERROR, "bug: __conn_do_write");
			nd_assert(0);
			conn_add_nowait_close(c);
		}
		return;
	}

	hd_cdr_read(&h, c->wr_pkt->buf);

	if (c->wr_pkt->rd_pos == 0) {
		nd_uint64_t ts = nd_get_ts();
		hd_set_ts(c->wr_pkt->buf, (nd_uint32_t)ts);
		c->ping_start_us = ts;
	}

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
	c->ping_cnt++;
	g_global->info.ping_cnt++;

	packet_recycle(c->wr_pkt);

	switch (h.cmd) {
	case HD_CMD_ECHO:
	case HD_CMD_QUERY:
	default:
		{	
			/// ֱ�Ӷ��������ɶ�����ע����¼�
			conn_add_nowait_read(c);
		}
		break;
	case HD_CMD_SHOT:
		conn_send_cmd(c);
		break;
	}
}

static void
__conn_do_read(conn_t *c)
{
	int r;
	head_t h;
	unsigned char fin = 0;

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
			max_read = nd_min(max_read, (int)h.len - c->rd_pkt->wr_pos);
		}

		r = xqc_stream_recv(c->stream, c->rd_pkt->buf + c->rd_pkt->wr_pos, max_read, &fin);
		if (r < 0) {
			if (r == -XQC_EAGAIN) {
				conn_add_wait_read(c);
			}
			else {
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

	if (!(h.flag & HD_FLAG_ACK)) {
		my_log(ND_LOG_LV_ERROR, "invalid ack packet");
		conn_add_nowait_close(c);
		return;
	}	

	conn_update_info(c, pkt, &h);

	switch (h.cmd) {
	case HD_CMD_ECHO:
	case HD_CMD_QUERY:
	default:
	{	
		/// ֱ�Ӷ��������ɶ�����ע����¼�
		conn_send_cmd(c);
	}
	break;
	case HD_CMD_SHOT:
		my_log(ND_LOG_LV_ERROR, "recv a shot ack");
		nd_assert(0);
		conn_add_nowait_close(c);
		break;
	}
}

static void
conn_update_info(conn_t *c, packet_t *pkt, head_t *h)
{
	nd_uint32_t rtt;
	nd_uint64_t ts = nd_get_ts();
#if 0
	rtt = (nd_uint32_t)(ts - h->ts);
#else
	rtt = (nd_uint32_t)(ts - c->ping_start_us);
#endif

	if (!g_global->info.rtt_update) {
		g_global->info.rtt_update = 1;
		g_global->info.max_rtt = g_global->info.min_rtt = rtt;
	}

	if (rtt < g_global->info.min_rtt) g_global->info.min_rtt = rtt;
	if (rtt > g_global->info.max_rtt) g_global->info.max_rtt = rtt;

	g_global->info.smp_rtt = rtt;

	g_global->info.average_rtt_info.sum += rtt;
	g_global->info.average_rtt_info.cnt++;
	g_global->info.average_rtt_info.ave = g_global->info.average_rtt_info.sum / g_global->info.average_rtt_info.cnt;

	g_global->info.qps++;
	g_global->info.ping_ack_cnt++;
}

static void
__global_tick_tmo_cb(evutil_socket_t fd, short event, void *arg)
{
	int i;

	if (g_global->try_cnn_cnt > 0) {
		for (i = 0; i < g_global->try_cnn_cnt && i < 5000; i++) {
			do_connect(g_global->base);
			g_global->try_cnn_cnt--;
		}

		//printf("try to connect cnt(%d)...\n", i);
	}

#if 0
	static int xxx = 0;
	static nd_string_t str;
	if (xxx == 0) {
		xxx = 1;
		nd_string_init2(&str, 4028);
	}
	
	nd_string_append_fmt(&str, "cnn_cnt=%d, rtt_update=%d, min_rtt=%u, max_rtt=%u, ping_ack_cnt=%u\n",
		g_global->cnn_cnt,
		g_global->info.rtt_update,
		g_global->info.min_rtt,
		g_global->info.max_rtt,
		g_global->info.ping_ack_cnt);

	if (str.len > 1024) {
		printf("%s", str.data);
		nd_string_clear(&str);
	}
#else

	my_log(ND_LOG_LV_INFO, "cnn_cnt=%d, rtt: update=%d, min=%u, max=%u, smp=%u, ave=%u, qps=%u",
		g_global->cnn_cnt,
		g_global->info.rtt_update,
		g_global->info.min_rtt,
		g_global->info.max_rtt,
		g_global->info.smp_rtt,
		g_global->info.average_rtt_info.ave,
		g_global->info.qps);
#endif
	g_global->info.rtt_update = 0;
	g_global->info.min_rtt = g_global->info.max_rtt = 0;
	g_global->info.smp_rtt = 0;
	g_global->info.qps = 0;
	memset(&g_global->info.average_rtt_info, 0, sizeof(g_global->info.average_rtt_info));
}

static void
__on_connect(conn_t *c)
{
	//nd_assert(g_global->pending_cnn_cnt > 0);

	//if (g_global->pending_cnn_cnt > 0)
	//	g_global->pending_cnn_cnt--;

	conn_send_cmd(c);
}

static int
do_connect(struct event_base *base)
{
	my_channel_t *ch = NULL;
	conn_t *c = NULL;

	if (g_global->xquic.cfg.use_one_channel) {
		if (!g_global->xquic.ch) {
			g_global->xquic.ch = channel_new();
		}
		ch = g_global->xquic.ch;
	}
	else {
		ch = channel_new();
	}

	if (!ch) {
		my_log(ND_LOG_LV_ERROR, "channel_new failed\n");
		return -1;
	}

	c = conn_new(ch);
	if (!c) {
		if (!g_global->xquic.cfg.use_one_channel &&
			ch) {
			/// chһ�������ɹ�����ͳһͨ��channel_close�ر�
			channel_close(ch);
		}
		return -1;
	}

	//g_global->pending_cnn_cnt++;

	return 0;
}

ssize_t
xqc_client_write_socket(const unsigned char *buf, size_t size,
const struct sockaddr *peer_addr, socklen_t peer_addrlen, void *user)
{
	my_channel_t *ch = (my_channel_t *)user;
	ssize_t res = 0;
	int fd = g_global->xquic.fd;

	do {
		errno = 0;

		res = sendto(fd, buf, size, 0, peer_addr, peer_addrlen);
		//printf("sendto %u\n", res);
		if (res < 0) {
			if (errno == EAGAIN) {
				res = XQC_SOCKET_EAGAIN;
				event_add(g_global->xquic.ev_wr, NULL);
			}
		}
	} while ((res < 0) && (errno == EINTR));
	//printf("xqc_client_write_socket res=%d\n", res);
	return res;
}

static void
save_session_cb(const char * data, size_t data_len, void *user_data)
{

}
static void
xqc_client_save_token(const unsigned char *token, unsigned token_len, void *user_data)
{

}
static void
save_tp_cb(const char * data, size_t data_len, void * user_data)
{

}
static int
xqc_client_cert_verify(const unsigned char *certs[],
const size_t cert_len[], size_t certs_len, void *conn_user_data)
{
	/* self-signed cert used in test cases, return >= 0 means success */
	return 0;
}

int
xqc_client_conn_create_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data)
{
	my_channel_t *ch = (my_channel_t *)user_data;
	xqc_conn_set_alp_user_data(conn, ch);
	return 0;
}

int
xqc_client_conn_close_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data)
{
	my_channel_t *ch = (my_channel_t *)user_data;
	if (g_global->xquic.cfg.use_one_channel) {
		g_global->xquic.ch = NULL;
		event_base_loopbreak(g_global->base);
		my_log(ND_LOG_LV_ERROR, "main connection error");
	}
	channel_free(ch);

	return 0;
}

void
xqc_client_conn_ping_acked_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *ping_user_data, void *user_data)
{
}
void
xqc_client_conn_handshake_finished(xqc_connection_t *conn, void *user_data)
{
	my_channel_t *ch = (my_channel_t *)user_data;
}

int
xqc_client_stream_write_notify(xqc_stream_t *stream, void *user_data)
{
	conn_t *c = (conn_t *)user_data;
	__conn_do_write(c, 0);
	return 0;
}

int
xqc_client_stream_read_notify(xqc_stream_t *stream, void *user_data)
{
	conn_t *c = (conn_t *)user_data;
	__conn_do_read(c);
	return 0;
}

int
xqc_client_stream_close_notify(xqc_stream_t *stream, void *user_data)
{
	conn_t *c = (conn_t*)user_data;
	conn_free(c);
	return 0;
}


static void
xqc_client_engine_callback(int fd, short what, void *arg)
{
	xqc_engine_main_logic(g_global->xquic.engine);
}

void
xqc_client_set_event_timer(xqc_msec_t wake_after, void *user_data)
{
	struct timeval tv;
	tv.tv_sec = wake_after / 1000000;
	tv.tv_usec = wake_after % 1000000;
	event_add(g_global->xquic.ev_engine, &tv);
}

void
xqc_client_socket_read_handler()
{
	//DEBUG;
	struct sockaddr_in peer_addr;
	socklen_t peer_addrlen = sizeof(peer_addr);
	ssize_t recv_size = 0;
	ssize_t recv_sum = 0;

#ifdef __linux__
	int batch = 0;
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
					(struct sockaddr *)&g_global->local_addr, g_global->local_addrlen,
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

	unsigned char packet_buf[XQC_PACKET_TMP_BUF_LEN];

	static ssize_t rcv_sum = 0;

	do {
		peer_addrlen = sizeof(peer_addr);
		recv_size = recvfrom(g_global->xquic.fd,
			packet_buf, sizeof(packet_buf), 0,
			(struct sockaddr *)&peer_addr, &peer_addrlen);
		//printf("recvfrom %u\n", recv_size);
		if (recv_size < 0 && errno == EAGAIN) {
			break;
		}

		if (recv_size < 0) {
			printf("recvfrom: recvmsg = %zd(%s)\n", recv_size, strerror(errno));
			break;
		}

		/* if recv_size is 0, break while loop, */
		if (recv_size == 0) {
			break;
		}

		recv_sum += recv_size;
		rcv_sum += recv_size;

		uint64_t recv_time = now_ts();

		if (xqc_engine_packet_process(g_global->xquic.engine, packet_buf, recv_size,
			(struct sockaddr *)&g_global->local_addr, g_global->local_addrlen,
			(struct sockaddr *)&peer_addr, peer_addrlen,
			(xqc_msec_t)recv_time, NULL) != XQC_OK)
		{
			printf("xqc_client_read_handler: packet process err\n");
			return;
		}

	} while (recv_size > 0);

finish_recv:
	xqc_engine_finish_recv(g_global->xquic.engine);
}

static void
xqc_client_socket_event_read(int fd, short what, void *arg)
{
	//printf("enter xqc_client_socket_event_read\n");
	xqc_client_socket_read_handler();
	//printf("leave xqc_client_socket_event_read\n");
}

void
xqc_client_socket_write_handler()
{
	xqc_engine_main_logic(g_global->xquic.engine);
}

static void
xqc_client_socket_event_write(int fd, short what, void *arg)
{
	xqc_client_socket_write_handler();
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
	//#pragma message("\n--- XQC_ENABLE_BBR2 ---\n")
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

static void
print_arg()
{
	static const char* str = "tcp_s [option]:\n"
		"     -a: server ip:port\n"
		"     -c: number of connections\n"
		"     -d: ping data length (b: bytes, k: KB, m: MB)\n"
		"     -t: ping interval time(u: us, m: ms, s: sec)\n"
		"     -n: ping times\n"
		"     -m: ping mode: [echo] or [query] or [shot]\n"
		"     -r: valid in [query] mode, ack data length(b: bytes, k: KB, m: MB)\n"
		"     -o: time out(u: us, m: ms, s: sec)\n"
		"     -C: XQUIC cc mode. `(r:reno b:bbr c:cubic B:bbr2 bbr+ bbr2+, default bbr)\n"
		"     -P: XQUIC pacing on, (1: on, 0: off, default 1)\n"
		"     -W: XQUIC init_cwnd, default 32\n"
		"     -U: XQUIC use_one_channel\n"
		"     -L: max_once_io_bytes(b: bytes, k: KB, m: MB)\n"
		"     -l: enable log\n"
		"     -h: help\n"
		;
	printf("%s", str);
}

static int
parse_arg(config_t *cfg, int argc, char **argv)
{
	int opt = 0;
	int saddr_valid = 0;
	cfg->tmo = 30 * 1000;
	cfg->listen_port = 0;
	g_global->xquic.cfg.use_one_channel = 1;
	g_global->serv_addr_len = sizeof(struct sockaddr_in);

	while ((opt = getopt(argc, argv, "a:c:d:t:n:m:r:o:L:C:W:UPhl")) != -1) {
		switch (opt) {
		case 'a':
			printf("-a, server addr = %s\n", optarg);
			if (0 != my_parser_addr_str(optarg, (struct sockaddr*)&g_global->serv_addr, 0)) {
				printf("-a, invalid server addr\n");
				return -1;
			}
			saddr_valid = 1;
			break;
		case 'c':
			cfg->max_cnn_cnt = atoi(optarg);
			printf("-c, max_cnn_cnt = %d\n", cfg->max_cnn_cnt);
			break;
		case 'd':
			{
				cfg->data_len = my_parser_bytes_str(optarg);

				if (cfg->data_len > PKT_MAX_SIZE - HEAD_LEN)
					cfg->data_len = PKT_MAX_SIZE - HEAD_LEN;
				if (cfg->data_len < 0)
					cfg->data_len = 0;
				printf("-d, data_len = %d\n", cfg->data_len);
			}
			break;
		case 'r':
			{
				cfg->ack_len = my_parser_bytes_str(optarg);

				if (cfg->ack_len > PKT_MAX_SIZE - HEAD_LEN)
					cfg->ack_len = PKT_MAX_SIZE - HEAD_LEN;
				printf("-r, ack_len = %d\n", cfg->ack_len);
			}
			break;
		case 'm':
			if (0 == strcmp("query", optarg))
				cfg->mode = HD_CMD_QUERY;
			else if (0 == strcmp("shot", optarg))
				cfg->mode = HD_CMD_SHOT;
			else
				cfg->mode = HD_CMD_ECHO;
			printf("-m, mode = %d [1: echo, 2: query, 3: shot]\n", cfg->mode);
			break;
		case 't':
			cfg->ping_interval_tm = my_parser_usec_str(optarg);
			printf("-t, ping_interval_tm = %d(us)\n", cfg->ping_interval_tm);
			break;
		case 'n':
			cfg->ping_cnt = atoi(optarg);
			printf("-n, ping_cnt = %d\n", cfg->ping_cnt);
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
			printf("-P, XQUIC pacing on\n");
			break;
		case 'W':
			g_global->xquic.cfg.init_cwnd = atoi(optarg);
			printf("-W, XQUIC init_cwnd = %d\n", g_global->xquic.cfg.init_cwnd);
			break;
		case 'U':
			g_global->xquic.cfg.use_one_channel = 1;
			printf("-U, XQUIC use_one_channel\n");
			break;
		case 'h':
			print_arg();
			break;
		case 'l':
			printf("-l, log = on\n");
			g_global->log.config.level = 0xffff;
			g_global->log.config.opt = ND_LOG_OPT_CONSOLE;
			break;
		}
	}
	if (!saddr_valid) {
		printf("unset -a\n");
		return -1;
	}
	if (cfg->max_cnn_cnt == 0) {
		printf("unset -c\n");
		return -1;
	}
	if (cfg->mode == 0) {
		printf("unset -m\n");
		return -1;
	}
	if (cfg->mode == HD_CMD_QUERY && cfg->ack_len == 0) {
		printf("unset -r in [query] mode\n");
		return -1;
	}
	if (cfg->data_len == 0) {
		printf("unset -d\n");
		return -1;
	}

	g_global->try_cnn_cnt = cfg->max_cnn_cnt;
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