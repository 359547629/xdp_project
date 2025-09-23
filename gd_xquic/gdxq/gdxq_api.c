/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/09/16
 * Note:		
 *
 */

#include "gdxq_api.h"
#include "gd_quic_inc.h"
#include "gdxq_env.h"
#include "gdxq_ins.h"
#include "gd_quic_clt.h"
#include "gd_quic_svr.h"
#include "gd_quic_ch.h"
#include "gdxq_notify.h"

struct gdxq_env* 
gdxq_api_env_create(struct gdxq_env_param *param)
{
    return gdxq_env_create(param);
}

void
gdxq_api_env_destroy(struct gdxq_env* env)
{
    gdxq_env_destroy(env);
}

int
gdxq_api_channel_get_ins_idx(struct gdxq_channel *ch)
{
    if (!ch || !ch->ins)
        return -1;
    
    return ch->ins->idx;
}

struct gdxq_channel*
gdxq_api_channel_create(struct gdxq_env* env, struct gdxq_channel_callback *cb)
{
    struct gdxq_channel *ch;

    ch = gdxq_ch_clt_create(env);
    if (!ch) {
        return NULL;
    }

    ch->cb = *cb;

    /// 参见gd_xquic\xquic\src\transport\xqc_client.c line 69: 
    /// xqc_client_connect函数 关于XQC_CONN_FLAG_UPPER_CONN_EXIST标志的设置
    /// 1. 只有进入回调conn_create_notify后，才会有conn_close_notify通知
    /// 2. gdxq应该确保只要gdxq_api_channel_create成功，就有on_channel_close通知
    gdxq_ch_addref(ch);
    return ch;
}

void
gdxq_api_channel_set_cb(struct gdxq_channel* ch, struct gdxq_channel_callback *cb)
{
    if (!ch)
        return;
        
    ch->cb = *cb;
}

int 
gdxq_api_channel_connect(struct gdxq_channel* ch, struct sockaddr_in *peer_addr)
{
    int tid, r;

    if (gdxq_ch_is_closed(ch)) {
        return -1;
    }

    tid = nd_gettid();

    if (tid && tid == ch->ins->tid) {
        r = gd_quic_clt_connect(ch->eng.clt, ch, peer_addr);
        return r ? -1 : 0;
    }
    else {
        struct gdxq_opt_data *opt;
        opt = gdxq_opt_alloc(ch->ins->env);
        if (!opt) return -1;

        opt->type = egdxq_opt_type_ch_connect;
        memcpy(&opt->opt_ch_connect.peer_addr, peer_addr, sizeof(*peer_addr));
        opt->opt_ch_connect.ch = ch;
        gdxq_ch_addref(ch);

        gdxq_ins_opt_enqueue(ch->ins, opt);
        return 0;
    }

    return -1;
}

void
gdxq_api_channel_shutdwon(struct gdxq_channel* ch, int flag)
{
    int tid;

    if (!ch || ch->bitset.user_closed) {
        return;
    }

    tid = nd_gettid();

    if (tid && tid == ch->ins->tid) {
        gdxq_ch_close(ch);
        gdxq_on_conn_close_notify(ch);
    }
    else {
        struct gdxq_opt_data *opt;
        opt = gdxq_opt_alloc(ch->ins->env);
        if (!opt) return;

        opt->type = egdxq_opt_type_ch_shutdown;
        opt->opt_ch_shutdwon.ch = ch;
        gdxq_ch_addref(ch);
        opt->opt_ch_shutdwon.flag = flag;
 
        gdxq_ins_opt_enqueue(ch->ins, opt);
    }
}

void
gdxq_api_channel_close(struct gdxq_channel* ch, int wait)
{
    int tid;

    if (!ch || ch->bitset.user_closed) {
        nd_assert(!ch->bitset.user_closed);
        return;
    }

    ch->bitset.user_closed = 1;
    ch->bitset.notify_close = 0;

    tid = nd_gettid();

    if (tid && tid == ch->ins->tid) {
        gdxq_ch_close(ch);
        gdxq_ch_release(ch);
    }
    else {
        struct gdxq_opt_data *opt;
        struct gdxq_notify *nf;
        opt = gdxq_opt_alloc(ch->ins->env);
        if (!opt) return;

        opt->type = egdxq_opt_type_ch_close;
        /// close 不对ch 加引用计数 
        opt->opt_ch_close.ch = ch;

        if (wait) {
            nf = gdxq_notify_pool_pop(ch->ins->env->notify_pool);
            gdxq_notify_recycle(nf, GDXQ_EVENT_SIG);
            opt->opt_ch_close.nf = (struct gdxq_notify_base *)nf;

            gdxq_ins_opt_enqueue(ch->ins, opt);

            gdxq_notify_wait(nf, -1, NULL);
            gdxq_notify_pool_put(ch->ins->env->notify_pool, nf);
            /// 若wait，ch则这里释放 
            gdxq_ch_release(ch);
        }
        else {
            gdxq_ins_opt_enqueue(ch->ins, opt);
            /// 不wait，由gdxq_opt_process 释放
        }
    }
}

int
gdxq_api_channel_signal(struct gdxq_channel* ch, int user_sig_val, void *user_sig_data)
{
    int tid;

    if (!ch || ch->bitset.user_closed) {
        return -1;
    }

    tid = nd_gettid();

    if (tid && tid == ch->ins->tid) {
        gdxq_on_conn_signal(ch, user_sig_val, user_sig_data);
        return 0;
    }
    else {
        struct gdxq_opt_data *opt;
        opt = gdxq_opt_alloc(ch->ins->env);
        if (!opt) return -1;

        opt->type = egdxq_opt_type_ch_signal;
        opt->opt_ch_signal.ch = ch;
        opt->opt_ch_signal.user_sig_val = user_sig_val;
        opt->opt_ch_signal.user_sig_data = user_sig_data;
        gdxq_ch_addref(ch);
 
        gdxq_ins_opt_enqueue(ch->ins, opt);
        return 0;
    }

    return -1;
}

void
gdxq_api_channel_set_udata(struct gdxq_channel *ch, void *udata)
{
	gdxq_ch_set_udata(ch, udata);
}

void*
gdxq_api_channel_get_udata(struct gdxq_channel *ch)
{
	return gdxq_ch_get_udata(ch);
}

/// 

struct gdxq_stream*
gdxq_api_stream_create(struct gdxq_channel *ch, struct gdxq_stream_callback *cb)
{
    struct gdxq_stream *st;

    if (gdxq_ch_is_closed(ch)) {
        return NULL;
    }

    st = gdxq_stream_alloc(ch->ins->env, ch);
    if (!st)
        return NULL;

    st->cb =*cb;


    //gdxq_ch_add_unbind_stream(ch, st);

    st->bitset.notify_close = 1;
    gdxq_stream_addref(st);

    return st;
}

void
gdxq_api_stream_set_cb(struct gdxq_stream *st, struct gdxq_stream_callback *cb)
{
     if (!st) return;

    st->cb =*cb;
}

int
gdxq_api_stream_open(struct gdxq_stream *st)
{
    struct gdxq_channel *ch;
    int tid, r;

    if (gdxq_stream_is_closed(st))
        return -1;

    ch = st->ch;
    tid = nd_gettid(); 

    if (tid && tid == ch->ins->tid) {
        r = gdxq_stream_open(st);
        if (0 != r) {
            nd_log_err(ch->ins->env->log, "error: gdxq_stream_open");
            return -1;
        }
        return 0;
    }
    else {
        struct gdxq_opt_data *opt;
        opt = gdxq_opt_alloc(ch->ins->env);
        if (!opt) return -1;

        opt->type = egdxq_opt_type_stream_open;
        opt->opt_stream_open.st = st;
        gdxq_stream_addref(st);
 
        gdxq_ins_opt_enqueue(ch->ins, opt);

        return 0;
    }

    return -1;
}

void
gdxq_api_stream_shutdwon(struct gdxq_stream *st, int flag)
{
    struct gdxq_channel *ch;
    int tid;

    if (!st || st->bitset.user_closed) {
        return;
    }

    ch = st->ch;
    if (!ch) {
        return;
    }

    tid = nd_gettid();

    if (tid && tid == ch->ins->tid) {
        gdxq_stream_close(st);
        gdxq_on_stream_close_notify(st);
    }
    else {
        struct gdxq_opt_data *opt;
        opt = gdxq_opt_alloc(ch->ins->env);
        if (!opt) return;

        opt->type = egdxq_opt_type_stream_shutdown;
        opt->opt_stream_shutdwon.st = st;
        gdxq_stream_addref(st);
        opt->opt_stream_shutdwon.flag = flag;
 
        gdxq_ins_opt_enqueue(ch->ins, opt);
    }
}

void
gdxq_api_stream_close(struct gdxq_stream *st, int wait)
{
    struct gdxq_channel *ch;
    int tid;

    if (!st)
        return;

    if (!st || st->bitset.user_closed) {
        return;
    }

    st->bitset.user_closed = 1;
    st->bitset.notify_close = 0;

    ch = st->ch;
    if (!ch) {
        return;
    }
    
    tid = nd_gettid(); 

    if (tid && tid == ch->ins->tid) {
        gdxq_stream_close(st);
        gdxq_stream_release(st); 
    }
    else {
        struct gdxq_opt_data *opt;
        struct gdxq_notify *nf;
        opt = gdxq_opt_alloc(ch->ins->env);
        if (!opt) return;

        opt->type = egdxq_opt_type_stream_close;
        /// close 不对st 加引用计数 
        opt->opt_stream_close.st = st;

        if (wait) {
            nf = gdxq_notify_pool_pop(ch->ins->env->notify_pool);
            gdxq_notify_recycle(nf, GDXQ_EVENT_SIG);
       
            opt->opt_stream_close.nf = (struct gdxq_notify_base *)nf;
    
            gdxq_ins_opt_enqueue(ch->ins, opt);

            gdxq_notify_wait(nf, -1, NULL);
            gdxq_notify_pool_put(ch->ins->env->notify_pool, nf);
            /// 若wait，则这里释放 
            gdxq_stream_release(st);
        }
        else {
            gdxq_ins_opt_enqueue(ch->ins, opt);
            /// 不wait，由gdxq_opt_process 释放
        }   
    }
}

int 
gdxq_api_stream_send(struct gdxq_stream *st, void *data, int len, unsigned char fin)
{
    struct gdxq_channel *ch;
    int tid, r;

    if (gdxq_stream_is_closed(st))
        return -1;

    ch = st->ch;
    tid = nd_gettid(); 

    if (tid && tid == ch->ins->tid) {
        return gdxq_stream_send(st, data, len, fin);
    }
    else {
        struct gdxq_opt_data *opt;
        opt = gdxq_opt_alloc(ch->ins->env);
        if (!opt) return -1;

        opt->type = egdxq_opt_type_stream_send;
        opt->opt_stream_send.st = st;
        opt->opt_stream_send.buf = data;
        opt->opt_stream_send.buf_len = len;
        opt->opt_stream_send.fin = fin;
        opt->opt_stream_send.nf = (struct gdxq_notify_base *)gdxq_notify_pool_pop(ch->ins->env->notify_pool);
        gdxq_notify_recycle(nf, GDXQ_EVENT_SIG);
        gdxq_stream_addref(st);
        gdxq_ins_opt_enqueue(ch->ins, opt);

        gdxq_notify_wait(nf, -1, NULL);
        gdxq_notify_pool_put(ch->ins->env->notify_pool, opt->opt_stream_send.nf);
        /// 若wait，则这里释放 
        gdxq_stream_release(st);

        r = opt->opt_stream_send.comp_len;
        gdxq_opt_destroy(opt);
        
        return r;
    }

    return -1;
}

int 
gdxq_api_stream_recv(struct gdxq_stream *st, void *data, int len, unsigned char *fin)
{
    struct gdxq_channel *ch;
    int tid, r;

    if (gdxq_stream_is_closed(st))
        return -1;

    ch = st->ch;
    tid = nd_gettid(); 

    if (tid && tid == ch->ins->tid) {
        return gdxq_stream_recv(st, data, len, fin);
    }
    else {
        struct gdxq_opt_data *opt;
        opt = gdxq_opt_alloc(ch->ins->env);
        if (!opt) return -1;

        opt->type = egdxq_opt_type_stream_recv;
        opt->opt_stream_recv.st = st;
        opt->opt_stream_recv.buf = data;
        opt->opt_stream_recv.buf_len = len;
        opt->opt_stream_recv.nf = (struct gdxq_notify_base *)gdxq_notify_pool_pop(ch->ins->env->notify_pool);
        gdxq_notify_recycle(nf, GDXQ_EVENT_SIG);
        gdxq_stream_addref(st);
        gdxq_ins_opt_enqueue(ch->ins, opt);

        gdxq_notify_wait(nf, -1, NULL);
        gdxq_notify_pool_put(ch->ins->env->notify_pool, opt->opt_stream_send.nf);
        /// 若wait，则这里释放 
        gdxq_stream_release(st);

        r = opt->opt_stream_recv.comp_len;
        if (fin) *fin = opt->opt_stream_recv.fin;
        gdxq_opt_destroy(opt);
        
        return r;
    }

    return -1;
}

void
gdxq_api_stream_set_udata(struct gdxq_stream *st, void *udata)
{
	gdxq_stream_set_udata(st, udata);
}

void*
gdxq_api_stream_get_udata(struct gdxq_stream *st)
{
	return gdxq_stream_get_udata(st);
}
