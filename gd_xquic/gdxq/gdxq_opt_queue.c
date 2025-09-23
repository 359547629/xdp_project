#include "gdxq_opt_queue.h"
#include "gdxq_env.h"
#include "gdxq_ins.h"
#include "gd_quic_pool.h"
#include "gd_quic_ch.h"
#include "gd_quic_clt.h"
#include "gd_quic_svr.h"
#include "gdxq_notify.h"

/// opt data

struct gdxq_opt_data*
gdxq_opt_alloc(struct gdxq_env *env)
{
    struct gdxq_opt_data *opt;
    opt = gd_quic_calloc(env->pool, sizeof(*opt));
    if (!opt)
        return NULL;

    opt->env = env;
    return opt;
}

void
gdxq_opt_destroy(struct gdxq_opt_data *opt)
{
    if (!opt) return;

    gd_quic_free(opt->env->pool, opt);
}

static ND_INLINE void
__ch_notify_close(struct gdxq_channel *ch)
{
    //if (!ch->bitset.has_xquic_notify)
       gdxq_on_conn_close_notify(ch);
}

int
gdxq_opt_process(struct gdxq_opt_data *opt, int cleanup)
{
    int r;

    switch (opt->type)
    {
    case egdxq_opt_type_ch_connect:
        {
            struct gdxq_channel *ch = opt->opt_ch_connect.ch;
            if (cleanup) {
                __ch_notify_close(ch);
            }
            else {
                r = gd_quic_clt_connect(ch->ins->quic_clt_eng, ch, &opt->opt_ch_connect.peer_addr);
                if (0 != r) {
                    __ch_notify_close(ch);
                }
            }
            /// opt 增加了引用计数
            gdxq_ch_release(ch);
        }
        break;
    case egdxq_opt_type_ch_shutdown:
        {
            struct gdxq_channel *ch = opt->opt_ch_shutdwon.ch;
            gdxq_ch_close(ch);
            __ch_notify_close(ch);
            /// opt 增加了引用计数
            gdxq_ch_release(ch);
        }
        break; 
    case egdxq_opt_type_ch_close: 
        {
            struct gdxq_channel *ch = opt->opt_ch_close.ch;
            gdxq_ch_close(ch);
            if (opt->opt_ch_close.nf) {
                opt->opt_ch_close.nf->notify(opt->opt_ch_close.nf, GDXQ_EVENT_SIG);
            }
            else {
                gdxq_ch_release(ch);
            }
        }
        break;
    case egdxq_opt_type_ch_signal:
        {
            struct gdxq_channel *ch = opt->opt_ch_signal.ch;
            gdxq_on_conn_signal(ch, opt->opt_ch_signal.user_sig_val, opt->opt_ch_signal.user_sig_data);
            /// opt 增加了引用计数
            gdxq_ch_release(ch);
        }
        break;

    case egdxq_opt_type_stream_open:
        {
            struct gdxq_stream *st = opt->opt_stream_open.st;
            if (cleanup) {
                gdxq_on_stream_close_notify(st);
            }
            else {
                r = gdxq_stream_open(st);
                if (0 != r) {
                    gdxq_on_stream_close_notify(st);
                }
            }

            /// opt 增加了引用计数
            gdxq_stream_release(st);
        }
        break;
    case egdxq_opt_type_stream_shutdown:
        {
            struct gdxq_stream *st = opt->opt_stream_shutdwon.st;
            gdxq_stream_close(st);
            gdxq_on_stream_close_notify(st);
            /// opt 增加了引用计数
            gdxq_stream_release(st); 
        }
        break; 
    case egdxq_opt_type_stream_close:
        {
            struct gdxq_stream *st = opt->opt_stream_close.st;
            gdxq_stream_close(st);
            if (opt->opt_stream_close.nf) {
                opt->opt_stream_close.nf->notify(opt->opt_stream_close.nf, GDXQ_EVENT_SIG);
            }
            else {
                gdxq_stream_release(st); 
            }
        }
        break;
    default:
        break;
    }

    gdxq_opt_destroy(opt);
    return 0;
}


/// queue

int
gdxq_opt_queue_init(struct gdxq_opt_queue *q)
{
    nd_queue_init(&q->lst);
    GDXQ_OPT_QUEUE_LOCK_INIT(q);

    return 0;
}

void
gdxq_opt_queue_cleanup(struct gdxq_opt_queue *q)
{
    nd_queue_t *que;
    struct gdxq_opt_data *opt;

    GDXQ_OPT_QUEUE_LOCK(q);

    while (!nd_queue_is_empty(&q->lst)) {
        que = nd_queue_head(&q->lst);
        opt = nd_queue_data(que, struct gdxq_opt_data, qnode);
        nd_queue_remove(que);

        gdxq_opt_process(opt, 1);
    }
    q->size = 0;

    GDXQ_OPT_QUEUE_UNLOCK(q);
}

void
gdxq_opt_queue_uninit(struct gdxq_opt_queue *q)
{
    gdxq_opt_queue_cleanup(q);
    GDXQ_OPT_QUEUE_LOCK_DESTROY(q);
}

int
gdxq_opt_queue_put(struct gdxq_opt_queue *q, struct gdxq_opt_data *opt, int *is_empty)
{
    GDXQ_OPT_QUEUE_LOCK(q);

    if (is_empty) {
        *is_empty = nd_queue_is_empty(&q->lst);
    }
    nd_queue_insert_tail(&q->lst, &opt->qnode);
    q->size++;

    GDXQ_OPT_QUEUE_UNLOCK(q);

    return 0;
}

int
gdxq_opt_queue_pop_list(struct gdxq_opt_queue *q, struct gdxq_opt_data **lst, int lst_size)
{
    int i = 0;
    struct gdxq_opt_data *opt = NULL;
    nd_queue_t *que;

    GDXQ_OPT_QUEUE_LOCK(q);

    for (; i < lst_size; i++) {

        if (nd_queue_is_empty(&q->lst))
            break;

        que = nd_queue_head(&q->lst);
        opt = nd_queue_data(que, struct gdxq_opt_data, qnode);
        nd_queue_remove(que);
        if (q->size > 0)
            q->size--;
        else {
            nd_assert(0);
        }

        lst[i] = opt;
    }

    GDXQ_OPT_QUEUE_UNLOCK(q);

    return i;
}