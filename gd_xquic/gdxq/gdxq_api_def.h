
#ifndef __GDXQ_API_DEF_H__
#define __GDXQ_API_DEF_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>

struct gdxq_ins;
struct gdxq_env;
struct gdxq_channel;
struct gdxq_stream;

#define GDXQ_FLAG_SHUTDWON_SIG   (0)

#define GDXQ_OBJ_CHANNEL     1
#define GDXQ_OBJ_STREAM      2


struct gdxq_channel_callback
{
    void *cb_ctx;
    void (*on_channel_connected)(void *cb_ctx, struct gdxq_channel *ch);
    void (*on_channel_close)(void *cb_ctx, struct gdxq_channel *ch);
    void (*on_channel_signal)(void *cb_ctx, struct gdxq_channel *ch, int user_sig_val, void *user_sig_data);
    void (*on_new_streamn)(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st);
};

struct gdxq_stream_callback
{
    void *cb_ctx;
    void (*on_stream_close)(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st);
    void (*on_stream_open)(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st);
    /// 0: ok   -1: error
    int (*on_stream_read)(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st);
    int (*on_stream_write)(void *cb_ctx, struct gdxq_channel *ch, struct gdxq_stream *st);
};

struct gdxq_listener_callback
{
    void *cb_ctx;
    void (*on_accept_channel)(void *cb_ctx, struct gdxq_channel *new_ch);
};

/// @gdxq_ins_param: 描述一个组
struct gdxq_ins_group_param
{
    int bind_port;
    int bind_port_cnt;
    /// @cnt: 该分组有多少个实例
    int cnt;
    int is_svr;
    int busy_poll;
    struct gdxq_listener_callback listener_cb;
    /// @use_udp == 1时有效  
    struct sockaddr_in udp_bind_addr;
};

struct gdxq_env_param
{
    const char *cfg_fn;
    struct gdxq_ins_group_param *ins_param;
    int ins_param_cnt;
    int max_group_item_cnt;
    int use_udp;
};

struct gdxq_xpoll_event
{
	void *obj;
	int sig_event;
	void *udata;
};


#ifdef __cplusplus
}
#endif
#endif /// __GDXQ_API_DEF_H__