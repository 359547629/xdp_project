/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/09/16
 * Note:		
 *
 */

#include "gd_quic_clt.h"
#include "gd_quic_ch.h"
#include "gdxq_ins.h"
#include "gdxq_env.h"
#include "gd_quic_pool.h"
#include "gdxq_api_def.h"

ssize_t
xqc_client_write_socket(const unsigned char *buf, size_t size,
    const struct sockaddr *peer_addr, socklen_t peer_addrlen, void *user);

int
xqc_client_conn_create_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data, void *conn_proto_data);
int
xqc_client_conn_close_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data, void *conn_proto_data);

void
xqc_client_conn_ping_acked_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *ping_user_data, void *user_data, void *conn_proto_data);
void
xqc_client_conn_handshake_finished(xqc_connection_t *conn, void *user_data, void *conn_proto_data);

int
xqc_client_stream_create_notify(xqc_stream_t *stream, void *user_data);
int
xqc_client_stream_write_notify(xqc_stream_t *stream, void *user_data);
int
xqc_client_stream_read_notify(xqc_stream_t *stream, void *user_data);
int
xqc_client_stream_close_notify(xqc_stream_t *stream, void *user_data);

static void
save_session_cb(const char * data, size_t data_len, void *user_data);
static void
xqc_client_save_token(const unsigned char *token, unsigned token_len, void *user_data);
static void
save_tp_cb(const char * data, size_t data_len, void * user_data);
static int
xqc_client_cert_verify(const unsigned char *certs[],
    const size_t cert_len[], size_t certs_len, void *conn_user_data);
    
void
xqc_client_set_event_timer(xqc_msec_t wake_after, void *user_data);

static int
__quic_clt_init(struct gd_quic_clt *clt)
{
    nd_log_info_t *log = clt->ins->env->log;
    xqc_engine_callback_t callback;
    xqc_transport_callbacks_t tcbs;
    xqc_app_proto_callbacks_t ap_cbs;

	xqc_engine_ssl_config_t  engine_ssl_config;
	memset(&engine_ssl_config, 0, sizeof(engine_ssl_config));
	/* client does not need to fill in private_key_file & cert_file */
	engine_ssl_config.ciphers = XQC_TLS_CIPHERS;
	engine_ssl_config.groups = XQC_TLS_GROUPS;

	memset(&callback, 0, sizeof(callback));
	callback.set_event_timer = xqc_client_set_event_timer;
	callback.realtime_ts = xqc_timestamp;
	callback.monotonic_ts = xqc_timestamp;
	
	memset(&tcbs, 0, sizeof(tcbs));
	tcbs.write_socket = xqc_client_write_socket;
	tcbs.save_token = xqc_client_save_token;
	tcbs.save_session_cb = save_session_cb;
	tcbs.save_tp_cb = save_tp_cb;
	tcbs.cert_verify_cb = xqc_client_cert_verify;
	
	xqc_config_t config;
    if (xqc_engine_get_default_config(&config, XQC_ENGINE_SERVER) < 0) {
        return XQC_ERROR;
    }
	clt->engine = xqc_engine_create(XQC_ENGINE_CLIENT, &config, &engine_ssl_config,
		&callback, &tcbs, clt);

	if (clt->engine == NULL) {
		nd_log_err(log, "xqc_engine_create() failed");
		return -1;
	}

	/* register transport callbacks */
	memset(&ap_cbs, 0, sizeof(ap_cbs));
	ap_cbs.conn_cbs.conn_create_notify = xqc_client_conn_create_notify;
	ap_cbs.conn_cbs.conn_close_notify = xqc_client_conn_close_notify;
	ap_cbs.conn_cbs.conn_handshake_finished = xqc_client_conn_handshake_finished;
	ap_cbs.conn_cbs.conn_ping_acked = xqc_client_conn_ping_acked_notify;
	
	ap_cbs.stream_cbs.stream_write_notify = xqc_client_stream_write_notify;
	ap_cbs.stream_cbs.stream_read_notify = xqc_client_stream_read_notify;
	ap_cbs.stream_cbs.stream_close_notify = xqc_client_stream_close_notify;
	ap_cbs.stream_cbs.stream_create_notify = xqc_client_stream_create_notify;

	xqc_engine_register_alpn(clt->engine , XQC_ALPN_TRANSPORT, 9, &ap_cbs);

	return 0;
}

struct gd_quic_clt*
gd_quic_clt_create(struct gdxq_ins *ins)
{
    struct gd_quic_clt* clt = NULL;

    clt = calloc(1, sizeof(struct gd_quic_clt));
    if (!clt)
        return NULL;

    clt->ins = ins;
	if (0 != __quic_clt_init(clt)) {
		nd_log_err(ins->env->log, "__quic_clt_init() failed");
		goto out;
	}
    return clt;

out:
	gd_quic_clt_destroy(clt);
	return NULL;
}

void
gd_quic_clt_destroy(struct gd_quic_clt* clt)
{
    if (!clt)
        return;
    
    if (clt->engine)
        xqc_engine_destroy(clt->engine);

    free(clt);

    return;
}

int
gd_quic_clt_connect(struct gd_quic_clt* clt, struct gdxq_channel *ch, struct sockaddr_in *peer_addr)
{
    //xqc_conn_settings_t conn_settings;
    xqc_conn_ssl_config_t conn_ssl_config;
    const xqc_cid_t *cid;
    const char *svr_host;
    nd_kvlist_t *kv = clt->ins->env->kv;
    const char *val;

    memset(&ch->conn_settings, 0, sizeof(ch->conn_settings));

    ch->conn_settings.proto_version = XQC_VERSION_V1;

    ch->conn_settings.pacing_on = nd_kvlist_get_u32(kv, "xquic.clt.conn_settings.pacing_on", 0);  
    ch->conn_settings.cc_params.customize_on = nd_kvlist_get_u32(kv, "xquic.clt.conn_settings.cc_params.customize_on", 1);
    ch->conn_settings.cc_params.init_cwnd = nd_kvlist_get_u32(kv, "xquic.clt.conn_settings.cc_params.init_cwnd", 32);   
    ch->conn_settings.linger.linger_on = nd_kvlist_get_u32(kv, "xquic.clt.conn_settings.linger.linger_on", 1);

    ch->conn_settings.cc_params.cc_optimization_flags = nd_kvlist_get_u32(kv, "xquic.clt.conn_settings.cc_params.cc_optimization_flags", 0);
    val = nd_kvlist_get(kv, "xquic.clt.conn_settings.cong_ctrl_callback", "cubic");
    if (0 == strcmp(val, "bbr")) {
        ch->conn_settings.cong_ctrl_callback = xqc_bbr_cb;
        ch->conn_settings.cc_params.cc_optimization_flags = XQC_BBR_FLAG_NONE;
    }
#ifdef XQC_ENABLE_BBR2
    else if (0 == strcmp(val, "bbr2")) {
        ch->conn_settings.cong_ctrl_callback = xqc_bbr2_cb;
    }
    else if (0 == strcmp(val, "bbr2+")) {
        ch->conn_settings.cong_ctrl_callback = xqc_bbr2_cb;
        ch->conn_settings.cc_params.cc_optimization_flags |= XQC_BBR2_FLAG_RTTVAR_COMPENSATION;
		ch->conn_settings.cc_params.cc_optimization_flags |= XQC_BBR2_FLAG_FAST_CONVERGENCE;
    }
#endif
    else {
        ch->conn_settings.cong_ctrl_callback = xqc_cubic_cb;
    }

    /// 	
	memset(&conn_ssl_config, 0, sizeof(conn_ssl_config));
	svr_host = nd_kvlist_get(kv, "xquic.clt.conn_settings.svr_host", "127.0.0.1");
	cid = xqc_connect(clt->engine, &ch->conn_settings, NULL, 0,
		svr_host, 1/*no crypt*/, &conn_ssl_config, (struct sockaddr*)peer_addr,
		sizeof(struct sockaddr_in), XQC_ALPN_TRANSPORT, ch);

	if (!cid){
		nd_log_err(ch->ins->env->log, "xqc_connect() failed");
		return -1;
	}

	memcpy(&ch->cid, cid, sizeof(xqc_cid_t));
 
	return 0;
}

ssize_t
xqc_client_write_socket(const unsigned char *buf, size_t size,
    const struct sockaddr *peer_addr, socklen_t peer_addrlen, void *user)
{
	int r;
	struct gdxq_channel *ch = (struct gdxq_channel*)user;

	if (!ch) {
		nd_assert(0);
		return -1;
	}

	r = gdxq_ins_tx(ch->ins, (void*)buf, size, 
			(struct sockaddr_in *)peer_addr, (struct sockaddr_in *)&ch->local_addr);

	if (r >= 0)
		return r;

	if (r == -2) {
		return XQC_SOCKET_EAGAIN;
	}

	return -1;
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
xqc_client_conn_create_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data, void *conn_proto_data)
{
	struct gdxq_channel *ch = (struct gdxq_channel*)user_data;

	if (!ch) {
		nd_assert(0);
		return -1;
	}

	ch->bitset.has_xquic_notify = 1;

    /// TODO: need this code ??
	xqc_conn_set_alp_user_data(conn, ch);
	return 0;
}

int
xqc_client_conn_close_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *user_data, void *conn_proto_data)
{
	struct gdxq_channel *ch = (struct gdxq_channel*)user_data;

	if (!ch) {
		nd_assert(0);
		return -1;
	}

	gdxq_on_conn_close_notify(ch);
	return 0;
}

void
xqc_client_conn_ping_acked_notify(xqc_connection_t *conn, const xqc_cid_t *cid, void *ping_user_data, void *user_data, void *conn_proto_data)
{
}

void
xqc_client_conn_handshake_finished(xqc_connection_t *conn, void *user_data, void *conn_proto_data)
{
	struct gdxq_channel *ch = (struct gdxq_channel*)user_data;

	if (!ch) {
		nd_assert(0);
		return;
	}

    if (ch->cb.on_channel_connected) {
		ch->cb.on_channel_connected(ch->cb.cb_ctx, ch);
	}
}

int
xqc_client_stream_create_notify(xqc_stream_t *stream, void *user_data)
{
	return gdxq_on_stream_create_notify(stream, user_data);
}

int
xqc_client_stream_write_notify(xqc_stream_t *stream, void *user_data)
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
xqc_client_stream_read_notify(xqc_stream_t *stream, void *user_data)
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

int
xqc_client_stream_close_notify(xqc_stream_t *stream, void *user_data)
{
	struct gdxq_stream *st = (struct gdxq_stream*)user_data;

	gdxq_on_stream_close_notify(st);
	return 0;
}

static 
void __handle_timer_out(nd_tq_node_t *node, nd_uint64_t curr_us)
{
	struct gdxq_ins *ins = (struct gdxq_ins *)node->udata;
	struct gd_quic_clt* clt;

	clt = ins->quic_clt_eng;

	gdxq_ins_recycle_timer_node(ins, node);

	xqc_engine_main_logic(clt->engine);
}

void
xqc_client_set_event_timer(xqc_msec_t wake_after, void *user_data)
{
    struct gd_quic_clt* clt = (struct gd_quic_clt*) user_data;
    if (!clt) {
        nd_assert(0);
        return;
    }

	//nd_log_trace(clt->ins->env->log, "wake_after=%lu us", wake_after);
	gdxq_ins_set_timer(clt->ins, wake_after, __handle_timer_out);
}
