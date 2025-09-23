/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/09/16
 * Note:		
 *
 */

#include "gd_quic_ch.h"
#include "gdxq_ins.h"
#include "gdxq_env.h"
#include "gd_quic_pool.h"
#include "gdxq_api_def.h"
#include "gd_quic_clt.h"
#include "gd_quic_svr.h"

static ND_INLINE void
__obj_init(struct gdxq_ins *ins, struct gdxq_obj *obj)
{
    obj->lock = gdxq_ins_get_lock(ins);
}

struct obj_syn_data* 
obj_syn_data_create(nd_pool_t *pool)
{
    struct obj_syn_data *d = gd_quic_alloc(pool, sizeof(*d));
    if (!d) return NULL;

    d->tx.len = 0;
	d->tx.rd_pos = d->tx.wr_pos = 0;
	OBJ_SYN_DATA_LOCK_INIT(&d->tx);

	d->rx.len = 0;
	d->rx.rd_pos = d->rx.wr_pos = 0;
	OBJ_SYN_DATA_LOCK_INIT(&d->rx);

    return d;
}

void
obj_syn_data_destroy(nd_pool_t *pool, struct obj_syn_data *d)
{
    if (!d) return;

    OBJ_SYN_DATA_LOCK_UNINIT(&d->tx);
    OBJ_SYN_DATA_LOCK_UNINIT(&d->rx);
    nd_mutex_destroy(&d->rx.lock);
    gd_quic_free(pool, d);
}

int
obj_syn_data_send(struct obj_syn_data *d, void *buf, int len) 
{
    int space, n, w, r = -1;

	OBJ_SYN_DATA_LOCK_LOCK(&d->tx);

    space = OBJ_MAX_BUF_IZE - d->tx.pos;
    if (space == 0) {
        r = -2;
        goto out;
    }

    n = nd_min(len, space);
    w = nd_min(n, )

    //memcpy()

out:
    nd_mutex_unlock(&d->tx.lock);
    return r;
}

static ND_INLINE void
__ch_free(nd_pool_t *pool, struct gdxq_channel *ch)
{
    nd_queue_t *que;
    struct gdxq_stream *st;

    if (!ch) return;

    nd_atom_destroy(&ch->ref);
	gd_quic_free(pool, ch);
}

static ND_INLINE struct gdxq_channel*
__ch_alloc(nd_pool_t *pool)
{
    struct gdxq_channel* ch = gd_quic_calloc(pool, sizeof(*ch));
	if (!ch)
		return NULL;

    ch->base.type = GDXQ_OBJ_CHANNEL;
    nd_atom_init(&ch->ref, 1);
    ch->bitset.self_close = 1;
    return ch;
}

struct gdxq_channel*
gdxq_ch_svr_alloc(struct gd_quic_svr* svr)
{
	struct gdxq_channel *ch;

	ch = __ch_alloc(svr->ins->env->pool);
	if (!ch)
		return NULL;

	ch->bitset.svr = 1;
	ch->eng.svr = svr;
	ch->ins = svr->ins;
    
	return ch;
}

struct gdxq_channel*
gdxq_ch_clt_create(struct gdxq_env* env)
{
    struct gdxq_channel* ch;
    nd_pool_t *pool = env->pool;
    int r;

	ch = __ch_alloc(pool);
	if (!ch)
		return NULL;

    r = gdxq_cct_choose(env, &ch->ins, &ch->local_addr);
    if (0 != r) {
        nd_log_err(env->log, "gdxq_cct_choose error");
        __ch_free(pool, ch);
        return NULL;
    }

	ch->eng.clt = ch->ins->quic_clt_eng;
    ch->bitset.notify_close = 1;

    return ch;
}

nd_atom_val_type
gdxq_ch_addref(struct gdxq_channel *ch)
{
    return nd_atom_inc(&ch->ref);
}

void
gdxq_ch_release(struct gdxq_channel *ch)
{
    nd_atom_val_type old_val;
    old_val = nd_atom_dec(&ch->ref);
    if (1 == old_val) {
        __ch_free(ch->ins->env->pool, ch);
    }
    else if (old_val <= 0) {
        nd_assert(0);
    }
}

xqc_engine_t*
gdxq_ch_get_engine(struct gdxq_channel *ch)
{
    xqc_engine_t* engine;
    if (!ch)
        return NULL;

    if (ch->bitset.svr)
        engine = ch->eng.svr ? ch->eng.svr->engine : NULL;
    else
        engine = ch->eng.clt ? ch->eng.clt->engine : NULL;

    return engine;
}

void 
gdxq_ch_close(struct gdxq_channel *ch)
{
    xqc_engine_t *engine;

    if (ch->bitset.closed || ch->cid.cid_len == 0)
        return;

    ch->bitset.closed = 1;

    engine = gdxq_ch_get_engine(ch);

    if (engine)
        xqc_conn_close(engine, &ch->cid);
    else {
        nd_log_err(ch->ins->env->log, "[engine] = NULL");
        nd_assert(0);
    }
}

/// stream

static void
__stream_free(nd_pool_t *pool, struct gdxq_stream *st)
{
    if (!st) return;
    nd_atom_destroy(&st->ref);
    gd_quic_free(pool, st);
}

static ND_INLINE struct gdxq_stream*
__stream_alloc(nd_pool_t *pool)
{
    struct gdxq_stream* st = gd_quic_calloc(pool, sizeof(*st));
	if (!st)
		return NULL;

    st->base.type = GDXQ_OBJ_STREAM;

    nd_atom_init(&st->ref, 1);
    st->bitset.self_close = 1;
    return st;
}

struct gdxq_stream*
gdxq_stream_alloc(struct gdxq_env* env, struct gdxq_channel *ch)
{
    struct gdxq_stream *st;

    st = __stream_alloc(env->pool);
    if (!st) return NULL;
    
    st->ch = ch;
	return st;
}

int
gdxq_stream_open(struct gdxq_stream *st)
{
    struct gdxq_channel *ch = st->ch;
    xqc_engine_t *engine;

    if (!ch) {
        nd_assert(0);
        return -1;
    }

    engine = gdxq_ch_get_engine(ch);
    if (!engine) {
        nd_log_err(ch->ins->env->log, "[engine] = NULL");
        nd_assert(0);
        return -1;
    }

	st->stream = xqc_stream_create(engine, &ch->cid, st);
	if (st->stream == NULL) {
		nd_log_err(ch->ins->env->log, "xqc_stream_create");
		return -1;
	}

	return 0;
}

void
gdxq_stream_close(struct gdxq_stream *st)
{
    if (st->bitset.closed || !st->stream)
        return;

    xqc_stream_close(st->stream);
    st->stream = NULL;
}

nd_atom_val_type
gdxq_stream_addref(struct gdxq_stream *st)
{
    return nd_atom_inc(&st->ref);
}

void
gdxq_stream_release(struct gdxq_stream *st)
{
    nd_atom_val_type old_val;
    old_val = nd_atom_dec(&st->ref);
    if (1 == old_val) {
        __stream_free(st->ch->ins->env->pool, st);
    }
    else if (old_val <= 0) {
        nd_assert(0);
    }
}

int 
gdxq_stream_send(struct gdxq_stream *st, void *data, int len, unsigned char fin)
{
    int r;

    if (st->bitset.closed || !st->stream)
        return -1;

    r = xqc_stream_send(st->stream, data, len, fin);
    if (r == -XQC_EAGAIN)
        return -2;
    
    return r >= 0 ? r : -1;
}

int 
gdxq_stream_recv(struct gdxq_stream *st, void *data, int len, unsigned char *fin)
{
    int r;

    if (st->bitset.closed || !st->stream)
        return -1;

    r = xqc_stream_recv(st->stream, data, len, fin);
    if (r == -XQC_EAGAIN)
        return -2;
    
    return r >= 0 ? r : -1;
}

///

int
gdxq_on_stream_create_notify(xqc_stream_t *stream, void *user_data)
{
	struct gdxq_stream *st;
	struct gdxq_channel *ch;

    /// 被动创建stream时, user_data为NULL
	if (user_data == NULL) {
        ch = xqc_get_conn_user_data_by_stream(stream);
        if (!ch) {
            nd_assert(0);
            return -1;
        }

        if (!ch->cb.on_new_streamn) {
            nd_log_warn(ch->ins->env->log, "no callback: on_new_streamn");
            return -1;
        }

		st = gdxq_stream_alloc(ch->ins->env, ch);
		if (!st)
			return -1;

		st->stream = stream;
		st->ch = ch;
        st->bitset.accept = 1;
        st->bitset.notify_close = 1;
		xqc_stream_set_user_data(stream, st);

        gdxq_stream_addref(st);
        ch->cb.on_new_streamn(ch->cb.cb_ctx, ch, st);

        nd_log_debug(ch->ins->env->log, "accepted a new stream");
	}
	else {
        /// 主动创建 
        st = (struct gdxq_stream *)user_data;
        ch = st->ch;
        if (!ch) {
            nd_assert(0);
            return -1;
        }

        if (!st->cb.on_stream_open) {
            nd_log_warn(ch->ins->env->log, "no callback: on_stream_open");
            return -1;
        }

        st->cb.on_stream_open(st->cb.cb_ctx, ch, st);

        nd_log_debug(ch->ins->env->log, "user open a new stream");
	}

	return 0;
}

void
gdxq_on_stream_close_notify(struct gdxq_stream *st)
{
    if (!st) {
		nd_assert(0);
		return;
	}

	if (!st->bitset.closed)
		st->bitset.closed = 1;

    if (st->cb.on_stream_close) {
        if (st->bitset.notify_close) {
            st->bitset.notify_close = 0;
            st->cb.on_stream_close(st->cb.cb_ctx, st->ch, st);
        }
    }

    if (st->bitset.self_close) {
        st->bitset.self_close = 0;
        gdxq_stream_release(st);
    }
}

void 
gdxq_on_conn_close_notify(struct gdxq_channel *ch)
{
    if (!ch) {
		nd_assert(0);
		return;
	}
  
	if (!ch->bitset.closed)
		ch->bitset.closed = 1;

    if (ch->cb.on_channel_close) {
        if (ch->bitset.notify_close) {
            ch->bitset.notify_close = 0;
            ch->cb.on_channel_close(ch->cb.cb_ctx, ch);
        }
    }

    if (ch->bitset.self_close) {
        ch->bitset.self_close = 0;
        gdxq_ch_release(ch);
    }
}

void 
gdxq_on_conn_signal(struct gdxq_channel* ch, int user_sig_val, void *user_sig_data)
{
    if (ch->cb.on_channel_signal) {
        ch->cb.on_channel_signal(ch->cb.cb_ctx, ch, user_sig_val, user_sig_data);
    }
}