#ifndef __GDXQ_DEFAULT_CB__H__
#define __GDXQ_DEFAULT_CB__H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_quic_inc.h"
#include "gdxq_api_def.h"

/// gdxq_channel_callback
void def_on_channel_connected(void *cb_ctx, struct gdxq_channel *ch);
void def_on_channel_close(void *cb_ctx, struct gdxq_channel *ch);
void def_on_channel_signal(void *cb_ctx, struct gdxq_channel *ch, int user_sig_val, void *user_sig_data);
void def_on_new_streamn(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st);

/// gdxq_stream_callback
void def_on_stream_close(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st);
void def_on_stream_open(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st);

int def_on_stream_read(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st);
int def_on_stream_write(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st);

/// gdxq_listener_callback
void def_on_accept_channel(void *cb_ctx, struct gdxq_channel *new_ch);

#ifdef __cplusplus
}
#endif
#endif /// __GDXQ_DEFAULT_CB__H__