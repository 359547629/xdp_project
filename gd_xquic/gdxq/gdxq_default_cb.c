#include "gdxq_default_cb.h"
#include "gdxq_env.h"
#include "gdxq_ins.h"
#include "gd_quic_clt.h"
#include "gd_quic_svr.h"
#include "gd_quic_pool.h"

struct gdxq_channel_callback g_def_ch_cb = {
    .cb_ctx = NULL,
    .on_channel_close = def_on_channel_close,
    .on_channel_connected = def_on_channel_connected,
    .on_channel_signal = def_on_channel_signal,
    .on_new_streamn = def_on_new_streamn
};

struct gdxq_stream_callback g_def_st_cb = {
    .cb_ctx = NULL,
    .on_stream_close = def_on_stream_close,
    .on_stream_open = def_on_stream_open,
    .on_stream_read = def_on_stream_read,
    .on_stream_write = def_on_stream_write
};

struct gdxq_listener_callback g_def_lis_cb = {
    .cb_ctx = NULL,
    .on_accept_channel = def_on_accept_channel
};

/// gdxq_channel_callback
void 
def_on_channel_connected(void *cb_ctx, struct gdxq_channel *ch)
{

}

void 
def_on_channel_close(void *cb_ctx, struct gdxq_channel *ch)
{

}

void 
def_on_channel_signal(void *cb_ctx, struct gdxq_channel *ch, int user_sig_val, void *user_sig_data)
{

}

void 
def_on_new_streamn(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{

}


/// gdxq_stream_callback
void 
def_on_stream_close(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{

}

void 
def_on_stream_open(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{

}

int 
def_on_stream_read(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    return -1;
}

int 
def_on_stream_write(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st)
{
    return -1;
}

/// gdxq_listener_callback
void 
def_on_accept_channel(void *cb_ctx, struct gdxq_channel *new_ch)
{

}