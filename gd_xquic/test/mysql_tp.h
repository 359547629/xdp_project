#ifndef __MY_SQL_TP_H__
#define __MY_SQL_TP_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <nd_core/nd_core.h>
#include "my_tools.h"
#include "my_prot.h"

#define mysql_log(fmt, ...) \
		fprintf(stderr, (fmt), ## __VA_ARGS__)

typedef nd_uint64_t my_thread_id;

struct thread_group_s;

typedef struct worker_thread_s {
    nd_uint64_t event_count; /* number of request handled by this thread */
    struct thread_group_s *thread_group;
    nd_queue_t qnode;

    nd_cond_t cond;
    nd_uint8_t woken;
}worker_thread_t;

typedef struct connection_s {
    struct thread_group_s *thread_group;
    nd_queue_t qnode;
    nd_uint64_t abs_wait_timeout;
    nd_uint8_t bound_to_poll_descriptor;
    nd_uint8_t waiting;
    nd_uint8_t logged_in;
    nd_uint_t tickets;
    int fd;
    my_thread_id thread_id;

    /// user data
    char *rcv_buf;
    char *snd_buf;
    int rd_pos;
    int wr_pos;
    my_gdxq_header_t hd;
    unsigned is_get_hd : 1;
    unsigned can_wr:1;
    unsigned error:1;
}connection_t;

typedef struct thread_group_s {
    nd_mutex_t mutex;

    nd_queue_t queue;
    nd_queue_t high_prio_queue;

    nd_queue_t waiting_threads;
    worker_thread_t *listener;
    pthread_attr_t *pthread_attr;
    int pollfd;
    int thread_count;
    int active_thread_count;
    int connection_count;
    int waiting_thread_count;
    /* Stats for the deadlock detection timer routine.*/
    int io_event_count;
    int queue_event_count;
    nd_uint64_t last_thread_creation_time;
    int shutdown_pipe[2];
    nd_bool_t shutdown;
    nd_bool_t stalled;
    char padding[328];
}thread_group_t;

typedef struct 
{
    nd_uint_t threadpool_size;
    nd_uint_t threadpool_stall_limit;
    nd_uint_t threadpool_oversubscribe;
    nd_uint_t threadpool_high_prio_tickets;
    nd_uint_t threadpool_max_threads;
    nd_uint_t threadpool_idle_timeout;
    int (*do_cmd)(connection_t *c);
}mysql_config_t;

typedef struct
{
    nd_uint8_t threadpool_started;
    pthread_attr_t thread_attr;

    nd_uint_t group_count;

#define MAX_THREAD_GROUPS 128
    thread_group_t all_groups[MAX_THREAD_GROUPS];

    struct {
            nd_atom_t num_worker_threads;
            /// 
            nd_atom_t active_thread_count;
            nd_atom_t waiting_thread_count;
            nd_atom_t rd_block_cnt, rd_block_us;
            nd_atom_t wr_block_cnt, wr_block_us;
    }tp_stats;

    nd_atom_t thread_id_counter;

    /// config
    nd_uint_t threadpool_size;
    nd_uint_t threadpool_stall_limit;
    nd_uint_t threadpool_oversubscribe;
    nd_uint_t threadpool_high_prio_tickets;
    nd_uint_t threadpool_max_threads;
    nd_uint_t threadpool_idle_timeout;
    int (*do_cmd)(connection_t *c);
}tp_global_t;

static ND_INLINE void
copy_config(tp_global_t *g, mysql_config_t *cfg)
{
    g->threadpool_size = cfg->threadpool_size;
    if (g->threadpool_size > MAX_THREAD_GROUPS)
        g->threadpool_size = MAX_THREAD_GROUPS;

    g->threadpool_stall_limit = cfg->threadpool_stall_limit;
    g->threadpool_oversubscribe = cfg->threadpool_oversubscribe;
    g->threadpool_high_prio_tickets = cfg->threadpool_high_prio_tickets;
    g->threadpool_max_threads = cfg->threadpool_max_threads;
    g->threadpool_idle_timeout = cfg->threadpool_idle_timeout;
    g->do_cmd = cfg->do_cmd;
}

tp_global_t*
tp_get_global();

int 
tp_init(mysql_config_t *cfg);

void 
tp_end();

void 
tp_wait_begin(connection_t *connection);

void 
tp_wait_end(connection_t *connection);

int 
tp_add_connection(int fd) ;

#ifdef __cplusplus
}
#endif
#endif /// __MY_SQL_TP_H__