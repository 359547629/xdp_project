#ifndef __GD_QUIC_CHANNEL_H__
#define __GD_QUIC_CHANNEL_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_quic_inc.h"
#include "gdxq_api_def.h"
#include "gdxq_notify.h"

struct gdxq_ins;
struct gdxq_channel;
struct gd_quic_svr;
struct gd_quic_clt;
struct gdxq_xdp_port;
struct gdxq_xpitem;
struct gdxq_notify_base;

struct gdxq_obj
{
	nd_queue_t qnode_in_xpoll;
	nd_int8_t type;
	nd_int8_t in_xpoll;
	gdxq_lock_t *lock;
	struct qtp_notify_s* nf;
#define OBJ_LOCK(obj) if ((obj)->lock) nd_mutex_lock(&(obj)->lock->lock)
#define OBJ_UNLOCK(obj) if ((obj)->lock) nd_mutex_unlock(&(obj)->lock->lock)
};

#define OBJ_MAX_BUF_IZE	16*1024
struct obj_syn_data
{
	struct {
#define OBJ_SYN_DATA_LOCK_INIT(xx) nd_spinlock_init(&(xx).lock)
#define OBJ_SYN_DATA_LOCK_UNINIT(xx) nd_spinlock_destroy(&(xx).lock)
#define OBJ_SYN_DATA_LOCK(xx) nd_spinlock_lock(&(xx).lock)
#define OBJ_SYN_DATA_UNLOCK(xx) nd_spinlock_unlock(&(xx).lock)
		nd_mutex_t lock;
		char buf[OBJ_MAX_BUF_IZE];
		int len;
		int rd_pos;
		int wr_pos;
	}tx, rx;
};

struct gdxq_stream
{
	struct gdxq_obj base;
	xqc_stream_t *stream;
	void *udata;
	struct gdxq_channel *ch;
	nd_atom_t ref;
	nd_queue_t qnode;
	struct gdxq_stream_callback cb;

	struct obj_syn_data *syn_data;

	struct {
		unsigned accept:1;
		unsigned self_close:1;
		volatile nd_uint8_t notify_close;
		volatile nd_uint8_t closed;
		volatile nd_uint8_t user_closed;
	}bitset;
};

struct gdxq_channel{
	struct gdxq_obj base;
	xqc_cid_t cid;

	/// fix bug 2022-12-02: 新版本xquic，client conn的配置项不能使用栈上变量
	xqc_conn_settings_t conn_settings;
	
	struct sockaddr_in peer_addr;
	struct sockaddr_in local_addr;
	struct gdxq_ins *ins;
	void *udata;
	nd_atom_t ref;
	nd_queue_t qnode;

	struct gdxq_channel_callback cb;
	
	union
    {
        struct gd_quic_svr* svr;
		struct gd_quic_clt* clt;
    }eng;

	struct {
		unsigned svr:1;
		unsigned self_close:1;
		volatile nd_uint8_t notify_close;
		volatile nd_uint8_t closed;
		volatile nd_uint8_t user_closed;
		volatile nd_uint8_t has_xquic_notify;
	}bitset;
};


struct gdxq_channel*
gdxq_ch_svr_alloc(struct gd_quic_svr* svr);

struct gdxq_channel*
gdxq_ch_clt_create(struct gdxq_env* env);

nd_atom_val_type
gdxq_ch_addref(struct gdxq_channel *ch);

void
gdxq_ch_release(struct gdxq_channel *ch);

xqc_engine_t*
gdxq_ch_get_engine(struct gdxq_channel *ch);

void 
gdxq_ch_close(struct gdxq_channel *ch);

static ND_INLINE nd_bool_t
gdxq_ch_is_closed(struct gdxq_channel *ch)
{
	return (!ch || ch->bitset.closed || ch->bitset.user_closed);
}

static ND_INLINE void
gdxq_ch_set_udata(struct gdxq_channel *ch, void *udata)
{
	ch->udata = udata;
}

static ND_INLINE void*
gdxq_ch_get_udata(struct gdxq_channel *ch)
{
	return ch->udata;
}

struct gdxq_stream*
gdxq_stream_alloc(struct gdxq_env* env, struct gdxq_channel *ch);

int
gdxq_stream_open(struct gdxq_stream *st);

void
gdxq_stream_close(struct gdxq_stream *st);

nd_atom_val_type
gdxq_stream_addref(struct gdxq_stream *st);

void
gdxq_stream_release(struct gdxq_stream *st);

int 
gdxq_stream_send(struct gdxq_stream *st, void *data, int len, unsigned char fin);

int 
gdxq_stream_recv(struct gdxq_stream *st, void *data, int len, unsigned char *fin);

static ND_INLINE void
gdxq_stream_set_udata(struct gdxq_stream *st, void *udata)
{
	st->udata = udata;
}

static ND_INLINE void*
gdxq_stream_get_udata(struct gdxq_stream *st)
{
	return st->udata;
}

static ND_INLINE nd_bool_t
gdxq_stream_is_closed(struct gdxq_stream *st)
{
	if (gdxq_ch_is_closed(st->ch)) return 1;
	
	return (!st || st->bitset.closed || st->bitset.user_closed);
}

///
int
gdxq_on_stream_create_notify(xqc_stream_t *stream, void *user_data);

void
gdxq_on_stream_close_notify(struct gdxq_stream *st);

void 
gdxq_on_conn_close_notify(struct gdxq_channel *ch);

void 
gdxq_on_conn_signal(struct gdxq_channel* ch, int user_sig_val, void *user_sig_data);

#ifdef __cplusplus
}
#endif
#endif /// __GD_QUIC_CHANNEL_H__
