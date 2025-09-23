/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/09/16
 * Note:		
 *
 */

#include "gd_quic_svr.h"
#include "gd_quic_ch.h"
#include "gdxq_ins.h"
#include "gdxq_env.h"
#include "gd_quic_pool.h"
#include "gdxq_api_def.h"

static 
void __handle_timer_out(nd_tq_node_t *node, nd_uint64_t curr_us);

static void
xqc_server_set_event_timer(xqc_msec_t wake_after, void *user_data);
static int
xqc_server_accept(xqc_engine_t *engine, xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data);

static ssize_t
xqc_server_write_socket(const unsigned char *buf, size_t size,
	const struct sockaddr *peer_addr,
	socklen_t peer_addrlen, void *user_data);

static void
xqc_server_conn_update_cid_notify(xqc_connection_t *conn, const xqc_cid_t *retire_cid, 
    const xqc_cid_t *new_cid, void *user_data);

static int
xqc_server_conn_create_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data, void *conn_proto_data);
static int
xqc_server_conn_close_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data, void *conn_proto_data);
static void
xqc_server_conn_handshake_finished(xqc_connection_t *conn, void *user_data, void *conn_proto_data);

static int
xqc_server_stream_create_notify(xqc_stream_t *stream, void *user_data);
static int
xqc_server_stream_close_notify(xqc_stream_t *stream, void *user_data);
static int
xqc_server_stream_write_notify(xqc_stream_t *stream, void *user_data);
static int
xqc_server_stream_read_notify(xqc_stream_t *stream, void *user_data);


static int
__quic_svr_init(struct gd_quic_svr* svr)
{
    xqc_engine_ssl_config_t  engine_ssl_config;
    xqc_engine_callback_t callback;
    xqc_transport_callbacks_t tcbs;
    xqc_conn_settings_t conn_settings;
    xqc_app_proto_callbacks_t ap_cbs;
    const char *val;
    nd_kvlist_t *kv = svr->ins->env->kv;
    nd_log_info_t *log = svr->ins->env->log;

    
	memset(&engine_ssl_config, 0, sizeof(engine_ssl_config));
	engine_ssl_config.private_key_file = (char*)nd_kvlist_get(kv, "xquic.svr.engine_ssl_config.private_key_file", "./config/xquic_server.key");
	engine_ssl_config.cert_file = (char*)nd_kvlist_get(kv, "xquic.svr.engine_ssl_config.cert_file", "./config/xquic_server.crt");
	engine_ssl_config.ciphers = XQC_TLS_CIPHERS;
	engine_ssl_config.groups = XQC_TLS_GROUPS;
	engine_ssl_config.session_ticket_key_data = NULL;
	engine_ssl_config.session_ticket_key_len = 0;

    memset(&callback, 0, sizeof(callback));
    callback.set_event_timer = xqc_server_set_event_timer;
	callback.realtime_ts = xqc_timestamp;
	callback.monotonic_ts = xqc_timestamp;

    memset(&tcbs, 0, sizeof(tcbs));
    tcbs.server_accept = xqc_server_accept;
    tcbs.write_socket = xqc_server_write_socket;
    tcbs.conn_update_cid_notify = xqc_server_conn_update_cid_notify;

    memset(&conn_settings, 0, sizeof(conn_settings));
    conn_settings.pacing_on = nd_kvlist_get_u32(kv, "xquic.svr.conn_settings.pacing_on", 0);  
    conn_settings.cc_params.customize_on = nd_kvlist_get_u32(kv, "xquic.svr.conn_settings.cc_params.customize_on", 1);
    conn_settings.cc_params.init_cwnd = nd_kvlist_get_u32(kv, "xquic.svr.conn_settings.cc_params.init_cwnd", 32);   
    conn_settings.linger.linger_on = nd_kvlist_get_u32(kv, "xquic.svr.conn_settings.linger.linger_on", 1);

    conn_settings.cc_params.cc_optimization_flags = nd_kvlist_get_u32(kv, "xquic.svr.conn_settings.cc_params.cc_optimization_flags", 0);
    val = nd_kvlist_get(kv, "xquic.svr.conn_settings.cong_ctrl_callback", "cubic");
    if (0 == strcmp(val, "bbr")) {
        conn_settings.cong_ctrl_callback = xqc_bbr_cb;
        conn_settings.cc_params.cc_optimization_flags = XQC_BBR_FLAG_NONE;
    }
#ifdef XQC_ENABLE_BBR2
    else if (0 == strcmp(val, "bbr2")) {
        conn_settings.cong_ctrl_callback = xqc_bbr2_cb;
    }
    else if (0 == strcmp(val, "bbr2+")) {
        conn_settings.cong_ctrl_callback = xqc_bbr2_cb;
        conn_settings.cc_params.cc_optimization_flags |= XQC_BBR2_FLAG_RTTVAR_COMPENSATION;
		conn_settings.cc_params.cc_optimization_flags |= XQC_BBR2_FLAG_FAST_CONVERGENCE;
    }
#endif
    else {
        conn_settings.cong_ctrl_callback = xqc_cubic_cb;
    }
    
    xqc_server_set_conn_settings(&conn_settings);

    /// create xquic engine
    svr->engine = xqc_engine_create(XQC_ENGINE_SERVER, NULL, &engine_ssl_config,
		&callback, &tcbs, svr);
	if (NULL == svr->engine) {
		nd_log_err(log, "xqc_engine_create() failed");
		return -1;
	}

    /// 
    ap_cbs.conn_cbs.conn_create_notify = xqc_server_conn_create_notify;
    ap_cbs.conn_cbs.conn_close_notify = xqc_server_conn_close_notify;
    ap_cbs.conn_cbs.conn_handshake_finished = xqc_server_conn_handshake_finished;

    ap_cbs.stream_cbs.stream_write_notify = xqc_server_stream_write_notify;
    ap_cbs.stream_cbs.stream_read_notify = xqc_server_stream_read_notify;
    ap_cbs.stream_cbs.stream_create_notify = xqc_server_stream_create_notify;
    ap_cbs.stream_cbs.stream_close_notify = xqc_server_stream_close_notify;

    xqc_engine_register_alpn(svr->engine, XQC_ALPN_TRANSPORT, 9, &ap_cbs);

    return 0;
}

struct gd_quic_svr*
gd_quic_svr_create(struct gdxq_ins *ins)
{
    struct gd_quic_svr* svr = NULL;

    svr = calloc(1, sizeof(struct gd_quic_svr));
    if (!svr)
        return NULL;

    svr->ins = ins;
	if (0 != __quic_svr_init(svr)) {
		nd_log_err(ins->env->log, "__quic_svr_init() failed");
		goto out;
	}
    return svr;

out:
	gd_quic_svr_destroy(svr);
	return NULL;
}

void
gd_quic_svr_destroy(struct gd_quic_svr* svr)
{
    if (!svr)
        return;
    
    if (svr->engine)
        xqc_engine_destroy(svr->engine);

    free(svr);

    return;
}

static void
xqc_server_set_event_timer(xqc_msec_t wake_after, void *user_data)
{
    struct gd_quic_svr* svr = (struct gd_quic_svr*) user_data;
	if (!svr) {
        nd_assert(0);
        return;
    }

	//nd_log_trace(svr->ins->env->log, "wake_after=%lu us", wake_after);

	gdxq_ins_set_timer(svr->ins, wake_after, __handle_timer_out);
}

int
xqc_server_accept(xqc_engine_t *engine, xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data)
{
	xqc_int_t ret;
	socklen_t peer_addrlen, local_addrlen;
	struct gd_quic_svr* svr;
	struct gdxq_channel *ch;

	/// @user_data: 是xqc_engine_packet_process()最后一个参数传入的
	
	svr = xqc_engine_get_user_data(engine);
	if (!svr) {
		nd_assert(0);
		return -1;
	}

	if (!svr->ins->listener_cb.on_accept_channel) {
		nd_log_warn(svr->ins->env->log, "no callback:  listener_cb");
		return -1;
	}

	ch = gdxq_ch_svr_alloc(svr);
	if (!ch)
		return -1;

	memcpy(&ch->cid, cid, sizeof(*cid));
	xqc_conn_set_transport_user_data(conn, ch);

	ret = xqc_conn_get_peer_addr(conn, (struct sockaddr *)&ch->peer_addr,
				sizeof(ch->peer_addr), &peer_addrlen);
	if (ret != XQC_OK) {
		nd_log_err(svr->ins->env->log, "xqc_conn_get_peer_addr() failed");
		goto out;
	}

	ret = xqc_conn_get_local_addr(conn, (struct sockaddr *)&ch->local_addr,
				sizeof(ch->local_addr), &local_addrlen);
	if (ret != XQC_OK) {
		nd_log_err(svr->ins->env->log, "xqc_conn_get_local_addr() failed");
		goto out;
	}

	nd_log_debug(svr->ins->env->log, "accept a new conn ");

	ch->bitset.notify_close = 1;
	gdxq_ch_addref(ch);
	svr->ins->listener_cb.on_accept_channel(svr->ins->listener_cb.cb_ctx, ch);

	return 0;

out:
	/// 统一在 xqc_server_conn_close_notify内释放
	return -1;
}

ssize_t
xqc_server_write_socket(const unsigned char *buf, size_t size,
		const struct sockaddr *peer_addr,
		socklen_t peer_addrlen, void *user_data)
{
	int r;
	struct gdxq_channel *ch = (struct gdxq_channel*)user_data;


	r = gdxq_ins_tx(ch->ins, (void*)buf, size, 
			(struct sockaddr_in *)peer_addr, (struct sockaddr_in *)&ch->local_addr);

	if (r >= 0)
		return r;

	if (r == -2) {
		return XQC_SOCKET_EAGAIN;
	}

	return -1;
}

void
xqc_server_conn_update_cid_notify(xqc_connection_t *conn, const xqc_cid_t *retire_cid, 
	const xqc_cid_t *new_cid, void *user_data)
{
	struct gdxq_channel *ch = (struct gdxq_channel*)user_data;

	if (!ch) {
		nd_assert(0);
		return;
	}

	memcpy(&ch->cid, new_cid, sizeof(*new_cid));
}

int
xqc_server_conn_create_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data, void *conn_proto_data)
{
	/// do nothing
	return 0;
}

int
xqc_server_conn_close_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data, void *conn_proto_data)
{
	struct gdxq_channel *ch = (struct gdxq_channel*)user_data;

	gdxq_on_conn_close_notify(ch);
	return 0;
}

void
xqc_server_conn_handshake_finished(xqc_connection_t *conn, void *user_data, void *conn_proto_data)
{
	// do nothing
	struct gdxq_channel *ch = (struct gdxq_channel*)user_data;
	if (!ch) {
		nd_assert(0);
		return;
	}
}

int
xqc_server_stream_create_notify(xqc_stream_t *stream, void *user_data)
{
	return gdxq_on_stream_create_notify(stream, user_data);
}

int
xqc_server_stream_close_notify(xqc_stream_t *stream, void *user_data)
{
	struct gdxq_stream *st = (struct gdxq_stream*)user_data;

	gdxq_on_stream_close_notify(st);
	return 0;
}

int
xqc_server_stream_write_notify(xqc_stream_t *stream, void *user_data)
{
	struct gdxq_stream *st = (struct gdxq_stream*)user_data;
	int r = -1;

	if (!st) {
		nd_assert(0);
		return -1;
	}

	if (st->cb.on_stream_write) {	
		r = st->cb.on_stream_write(st->cb.cb_ctx, st->ch, st);
	}

	return r;
}

int
xqc_server_stream_read_notify(xqc_stream_t *stream, void *user_data)
{
	struct gdxq_stream *st = (struct gdxq_stream*)user_data;
	int r = -1;

	if (!st) {
		nd_assert(0);
		return -1;
	}

	if (st->cb.on_stream_read) {	
		r = st->cb.on_stream_read(st->cb.cb_ctx, st->ch, st);
	}

	return r;
}

static 
void __handle_timer_out(nd_tq_node_t *node, nd_uint64_t curr_us)
{
	struct gdxq_ins *ins = (struct gdxq_ins *)node->udata;
	struct gd_quic_svr *svr;

	svr = ins->quic_svr_eng;

	gdxq_ins_recycle_timer_node(ins, node);

	xqc_engine_main_logic(svr->engine);
}
