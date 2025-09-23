#ifndef __GDXQ_OPT_QUEUE__H__
#define __GDXQ_OPT_QUEUE__H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_quic_inc.h"

struct gdxq_env;
struct gdxq_ins;
struct gdxq_stream;
struct gdxq_channel;
struct gdxq_notify;
struct gdxq_notify_base;

enum egdxq_opt_type
{
    egdxq_opt_type_ch_connect = 1,
    egdxq_opt_type_ch_shutdown,
    egdxq_opt_type_ch_close,
    egdxq_opt_type_ch_signal,

    __egdxq_opt_type_stream_begin__ = 32,
    egdxq_opt_type_stream_open,
    egdxq_opt_type_stream_shutdown,
    egdxq_opt_type_stream_close,
    egdxq_opt_type_stream_send,
    egdxq_opt_type_stream_recv,
};

struct gdxq_opt_data
{
    int type;
    union {
        struct {
            struct sockaddr_in peer_addr;
            struct gdxq_channel *ch;
        }opt_ch_connect;
        struct {
            struct gdxq_channel *ch;
            int flag;
        }opt_ch_shutdwon;
        struct {
            struct gdxq_channel *ch;
            struct gdxq_notify_base *nf;
        }opt_ch_close;
        struct {
            struct gdxq_channel *ch;
            int user_sig_val;
            void *user_sig_data;
        }opt_ch_signal;

        struct {
            struct gdxq_stream *st;
        }opt_stream_open;
        struct {
            struct gdxq_stream *st;
            int flag;
        }opt_stream_shutdwon;
        struct {
            struct gdxq_stream *st;
            struct gdxq_notify_base *nf;
        }opt_stream_close;
        struct {
            struct gdxq_stream *st;
            struct gdxq_notify_base *nf;
            void *buf;
            int buf_len;
            int comp_len;
            nd_uint8_t fin;
        }opt_stream_send;
        struct {
            struct gdxq_stream *st;
            struct gdxq_notify_base *nf;
            void *buf;
            int buf_len;
            int comp_len;
            nd_uint8_t fin;
        }opt_stream_recv;
    };
    nd_queue_t qnode;
    struct gdxq_env *env;
};

struct gdxq_opt_data*
gdxq_opt_alloc(struct gdxq_env *env);

void
gdxq_opt_destroy(struct gdxq_opt_data *opt);

int
gdxq_opt_process(struct gdxq_opt_data *opt, int cleanup);

///

struct gdxq_opt_queue
{
    nd_queue_t lst;
    nd_spinlock_t lock;
    int size;
#define GDXQ_OPT_QUEUE_LOCK_INIT(p) nd_spinlock_init(&(p)->lock);
#define GDXQ_OPT_QUEUE_LOCK_DESTROY(p) nd_spinlock_destroy(&(p)->lock);
#define GDXQ_OPT_QUEUE_LOCK(p) nd_spinlock_lock(&(p)->lock);
#define GDXQ_OPT_QUEUE_UNLOCK(p) nd_spinlock_unlock(&(p)->lock);
};

int
gdxq_opt_queue_init(struct gdxq_opt_queue *q);

void
gdxq_opt_queue_uninit(struct gdxq_opt_queue *q);

void
gdxq_opt_queue_cleanup(struct gdxq_opt_queue *q);

int
gdxq_opt_queue_put(struct gdxq_opt_queue *q, struct gdxq_opt_data *opt, int *is_empty);

int
gdxq_opt_queue_pop_list(struct gdxq_opt_queue *q, struct gdxq_opt_data **lst, int lst_size);

#ifdef __cplusplus
}
#endif
#endif /// __GDXQ_PACKET_H__