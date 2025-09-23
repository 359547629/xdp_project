#ifndef __GDXQ_API_H__
#define __GDXQ_API_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gdxq_api_def.h"

struct gdxq_env* 
gdxq_api_env_create(struct gdxq_env_param *param);

void
gdxq_api_env_destroy(struct gdxq_env* env);


///

int
gdxq_api_channel_get_ins_idx(struct gdxq_channel *ch);

struct gdxq_channel*
gdxq_api_channel_create(struct gdxq_env* env, struct gdxq_channel_callback *cb);

void
gdxq_api_channel_set_cb(struct gdxq_channel* ch, struct gdxq_channel_callback *cb);

int 
gdxq_api_channel_connect(struct gdxq_channel* ch, struct sockaddr_in *peer_addr);

/// @flag GDXQ_FLAG_SHUTDWON_SIG
void
gdxq_api_channel_shutdwon(struct gdxq_channel* ch, int flag);

void
gdxq_api_channel_close(struct gdxq_channel* ch, int wait);

int
gdxq_api_channel_signal(struct gdxq_channel* ch, int user_sig_val, void *user_sig_data);

void
gdxq_api_channel_set_udata(struct gdxq_channel *ch, void *udata);

void*
gdxq_api_channel_get_udata(struct gdxq_channel *ch);

/// 
struct gdxq_stream*
gdxq_api_stream_create(struct gdxq_channel *ch, struct gdxq_stream_callback *cb);

void
gdxq_api_stream_set_cb(struct gdxq_stream *st, struct gdxq_stream_callback *cb);

int
gdxq_api_stream_open(struct gdxq_stream *st);

/// @flag GDXQ_FLAG_SHUTDWON_SIG
void
gdxq_api_stream_shutdwon(struct gdxq_stream *st, int flag);

void
gdxq_api_stream_close(struct gdxq_stream *st, int wait);

int 
gdxq_api_stream_send(struct gdxq_stream *st, void *data, int len, unsigned char fin);

int 
gdxq_api_stream_recv(struct gdxq_stream *st, void *data, int len, unsigned char *fin);

void
gdxq_api_stream_set_udata(struct gdxq_stream *st, void *udata);

void*
gdxq_api_stream_get_udata(struct gdxq_stream *st);

#ifdef __cplusplus
}
#endif
#endif /// __GDXQ_API_H__
