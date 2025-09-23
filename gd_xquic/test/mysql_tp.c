#include "mysql_tp.h"
#include <sys/epoll.h>

tp_global_t g_tp_global;

tp_global_t*
tp_get_global()
{
    return &g_tp_global;
}

typedef struct 
{
    nd_mutex_t mutex;
    nd_cond_t cond;
    nd_atom_t current_microtime;
    nd_atom_t next_timeout_check;
    int tick_interval;
    int shutdown;

    pthread_t timer_th;
}pool_timer_t;

pool_timer_t pool_timer;

static int 
wake_thread(thread_group_t *thread_group);

static int 
create_worker(thread_group_t *thread_group, nd_bool_t admin_connection) ;

static void *worker_main(void *param) ;

static int
__global_init(mysql_config_t *cfg)
{
    memset(&g_tp_global, 0, sizeof(g_tp_global));
    memset(&pool_timer, 0, sizeof(pool_timer));

    nd_atom_init(&g_tp_global.tp_stats.num_worker_threads, 0);
    nd_atom_init(&g_tp_global.tp_stats.active_thread_count, 0);
    nd_atom_init(&g_tp_global.tp_stats.waiting_thread_count, 0);
    nd_atom_init(&g_tp_global.tp_stats.rd_block_cnt, 0);
    nd_atom_init(&g_tp_global.tp_stats.rd_block_us, 0);
    nd_atom_init(&g_tp_global.tp_stats.wr_block_cnt, 0);
    nd_atom_init(&g_tp_global.tp_stats.wr_block_us, 0);
    nd_atom_init(&g_tp_global.thread_id_counter, 0);

    copy_config(&g_tp_global, cfg);

    return 0;
}

static void
__global_unint()
{
    nd_atom_destroy(&g_tp_global.tp_stats.num_worker_threads);
    nd_atom_destroy(&g_tp_global.tp_stats.active_thread_count);
    nd_atom_destroy(&g_tp_global.tp_stats.waiting_thread_count);
    nd_atom_destroy(&g_tp_global.tp_stats.rd_block_cnt);
    nd_atom_destroy(&g_tp_global.tp_stats.rd_block_us);
    nd_atom_destroy(&g_tp_global.tp_stats.wr_block_cnt);
    nd_atom_destroy(&g_tp_global.tp_stats.wr_block_us);
    nd_atom_destroy(&g_tp_global.thread_id_counter);
}

#ifndef EPOLLRDHUP
/* Early 2.6 kernel did not have EPOLLRDHUP */
#define EPOLLRDHUP 0
#endif

typedef struct epoll_event native_event;

static int io_poll_create() { return epoll_create(1); }

static int io_poll_associate_fd(int pollfd, int fd, void *data) {
  struct epoll_event ev;
  ev.data.u64 = 0; /* Keep valgrind happy */
  ev.data.ptr = data;
  ev.events = EPOLLIN | EPOLLET | EPOLLERR | EPOLLRDHUP | EPOLLONESHOT;
  return epoll_ctl(pollfd, EPOLL_CTL_ADD, fd, &ev);
}

static int io_poll_start_read(int pollfd, int fd, void *data) {
  struct epoll_event ev;
  ev.data.u64 = 0; /* Keep valgrind happy */
  ev.data.ptr = data;
  ev.events = EPOLLIN | EPOLLET | EPOLLERR | EPOLLRDHUP | EPOLLONESHOT;
  return epoll_ctl(pollfd, EPOLL_CTL_MOD, fd, &ev);
}

static int io_poll_disassociate_fd(int pollfd, int fd) {
  struct epoll_event ev;
  return epoll_ctl(pollfd, EPOLL_CTL_DEL, fd, &ev);
}

static int io_poll_wait(int pollfd, native_event *native_events, int maxevents,
                        int timeout_ms) {
  int ret;
  do {
    ret = epoll_wait(pollfd, native_events, maxevents, timeout_ms);
  } while (ret == -1 && errno == EINTR);
  return ret;
}

static void *native_event_get_userdata(native_event *event) {
  return event->data.ptr;
}

static ND_INLINE nd_bool_t 
too_many_active_threads(thread_group_t *thread_group) 
{
  return (thread_group->active_thread_count >= 1 + (int)g_tp_global.threadpool_oversubscribe &&
          !thread_group->stalled);
}

static ND_INLINE nd_bool_t 
too_many_busy_threads(thread_group_t *thread_group) 
{
  return (thread_group->active_thread_count + thread_group->waiting_thread_count >
          1 + (int)g_tp_global.threadpool_oversubscribe);
}

static ND_INLINE nd_bool_t 
connection_is_high_prio(connection_t *c)
{
    return 0;
}

static connection_t*
queue_get(thread_group_t *thread_group)  
{
    connection_t *c = NULL;

    thread_group->queue_event_count++;

    if (!nd_queue_is_empty(&thread_group->high_prio_queue)) {
        nd_queue_t *q = nd_queue_head(&thread_group->high_prio_queue);
        c = nd_container_of(q, connection_t, qnode);
        nd_queue_remove(q);
    }
    else if (!too_many_busy_threads(thread_group) &&
            !nd_queue_is_empty(&thread_group->queue)) {
        /*
            Don't pick events from the low priority queue if there are too many
            active + waiting threads.
        */
        nd_queue_t *q = nd_queue_head(&thread_group->queue);
        c = nd_container_of(q, connection_t, qnode);
        nd_queue_remove(q);
    }
    return c;
}

static void*
timer_thread(void *arg)
{
    pool_timer_t *timer = (pool_timer_t*)arg;

    while (!timer->shutdown) {
        nd_mutex_lock(&timer->mutex);
        nd_cond_time_wait(&timer->cond, 100);
        nd_mutex_unlock(&timer->mutex);
    }
    return NULL;
}

static void 
start_timer(pool_timer_t *timer) 
{
    nd_atom_init(&timer->current_microtime, 0);
    nd_atom_init(&timer->next_timeout_check, 0);

    nd_mutex_init(&timer->mutex);
    nd_cond_init(&timer->cond, &timer->mutex);
    timer->shutdown = 0;
    pthread_create(&timer->timer_th, 0, timer_thread, timer);
}

static void 
stop_timer(pool_timer_t *timer) 
{
    nd_mutex_lock(&timer->mutex);
    timer->shutdown = 1;
    nd_cond_signal(&timer->cond);
    nd_mutex_unlock(&timer->mutex);
}

static connection_t*
listener(thread_group_t *thread_group) 
{
    connection_t *retval = NULL;

    for (;;) {
        if (thread_group->shutdown) break;

        native_event ev[1024];
        int cnt = io_poll_wait(thread_group->pollfd, ev, 1024, -1);

        if (cnt <= 0) {
            assert(thread_group->shutdown);
            break;
        }

        nd_mutex_lock(&thread_group->mutex);

        if (thread_group->shutdown) {
            nd_mutex_unlock(&thread_group->mutex);
            break;
        }

        thread_group->io_event_count += cnt;

        int listener_picks_event =
            nd_queue_is_empty(&thread_group->high_prio_queue) &&
            nd_queue_is_empty(&thread_group->queue);

        for (int i = (listener_picks_event) ? 1 : 0; i < cnt; i++)
        {
            connection_t *c = (connection_t *)native_event_get_userdata(&ev[i]);
            if (connection_is_high_prio(c))
            {
                c->tickets--;
                nd_queue_insert_tail(&thread_group->high_prio_queue, &c->qnode);
            }
            else
            {
                c->tickets = g_tp_global.threadpool_high_prio_tickets;
                nd_queue_insert_tail(&thread_group->queue, &c->qnode);
            }
        }

        if (listener_picks_event) {
            retval = (connection_t *)native_event_get_userdata(&ev[0]);
            nd_mutex_unlock(&thread_group->mutex);
            break;
        }

        if (thread_group->active_thread_count == 0) {
            if (wake_thread(thread_group)) {
                if (thread_group->thread_count == 1) {
                    create_worker(thread_group, 0);
                }
            }
        }
        nd_mutex_unlock(&thread_group->mutex);
    }

    return retval;
}

static void 
add_thread_count(thread_group_t *thread_group, int count) 
{
  thread_group->thread_count += count;
  /* worker starts out and end in "active" state */
  thread_group->active_thread_count += count;
  nd_atom_add(&g_tp_global.tp_stats.num_worker_threads, count);
  nd_atom_add(&g_tp_global.tp_stats.active_thread_count, count);
}

static int 
create_worker(thread_group_t *thread_group, nd_bool_t admin_connection) 
{
    pthread_t thread_id;
    nd_bool_t max_threads_reached = 0;
    int err = 0;

    if (!admin_connection &&
        (int)nd_atom_get(&g_tp_global.tp_stats.num_worker_threads) >= (int)g_tp_global.threadpool_max_threads &&
        thread_group->thread_count >= 2) {

        err = 1;
        max_threads_reached = 1;
        mysql_log("[WARN] create_worker: max_threads_reached!\n");
        goto end;
    }

    pthread_create(&thread_id, 0, worker_main, thread_group);
    thread_group->last_thread_creation_time = nd_get_ts();
    add_thread_count(thread_group, 1);

end:
    return (err);
}

static nd_uint64_t 
microsecond_throttling_interval(thread_group_t *thread_group)  
{
  int count = thread_group->thread_count;

  if (count < 4) return 0;
  if (count < 8) return 50 * 1000;
  if (count < 16) return 100 * 1000;
  return 200 * 1000;
}

static int 
wake_or_create_thread(thread_group_t *thread_group, nd_bool_t admin_connection) 
{
    if (thread_group->shutdown) return (0);

    if (wake_thread(thread_group) == 0) return (0);

    if (thread_group->thread_count > thread_group->connection_count)
        return (-1);

    if (thread_group->active_thread_count == 0 || admin_connection) {
        return create_worker(thread_group, admin_connection);
    }

    nd_uint64_t now = nd_get_ts();
    nd_uint64_t time_since_last_thread_created =
        (now - thread_group->last_thread_creation_time);

    /* Throttle thread creation. */
    if (time_since_last_thread_created >
        microsecond_throttling_interval(thread_group)) {
        return create_worker(thread_group, 0);
    }

    return (-1);
}

static int 
wake_thread(thread_group_t *thread_group)  
{
    nd_queue_t *q;
    worker_thread_t *thread;

    if (nd_queue_is_empty(&thread_group->waiting_threads))
        return 1;

    q = nd_queue_head(&thread_group->waiting_threads);
    thread = nd_container_of(q, worker_thread_t, qnode);
    nd_queue_remove(q);

    thread->woken = 1;
    nd_cond_signal(&thread->cond);
    return 0;
}

static void 
queue_put(thread_group_t *thread_group, connection_t *connection) 
{
    nd_mutex_lock(&thread_group->mutex);
    connection->tickets = g_tp_global.threadpool_high_prio_tickets;
    nd_queue_insert_tail(&thread_group->queue, &connection->qnode);

    if (thread_group->active_thread_count == 0)
        wake_or_create_thread(thread_group, 0);

    nd_mutex_unlock(&thread_group->mutex);
}

static connection_t*
get_event(worker_thread_t *current_thread, thread_group_t *thread_group, nd_uint64_t msec) 
{
    connection_t *connection = NULL;
    int err = 0;

    nd_mutex_lock(&thread_group->mutex);
    nd_assert(thread_group->active_thread_count >= 0);

    for (;;) {
        int oversubscribed = too_many_active_threads(thread_group);
        if (thread_group->shutdown) break;

        if (!oversubscribed) {
            connection = queue_get(thread_group);
            if (connection) break;
        }

        if (!thread_group->listener) {
            thread_group->listener = current_thread;
            thread_group->active_thread_count--;
            nd_atom_dec(&g_tp_global.tp_stats.active_thread_count);

            nd_mutex_unlock(&thread_group->mutex);
            connection = listener(thread_group);
            nd_mutex_lock(&thread_group->mutex);

            nd_atom_inc(&g_tp_global.tp_stats.active_thread_count);
            thread_group->active_thread_count++;
            thread_group->listener = NULL;
            break;
        }

        if (!oversubscribed) {
            native_event nev;
            if (io_poll_wait(thread_group->pollfd, &nev, 1, 0) == 1) {
                thread_group->io_event_count++;
                connection = (connection_t *)native_event_get_userdata(&nev);

                if (connection_is_high_prio(connection))
                    connection->tickets--;
                else if (too_many_busy_threads(thread_group)) {
                    connection->tickets = g_tp_global.threadpool_high_prio_tickets;
                    nd_queue_insert_tail(&thread_group->queue, &connection->qnode);
                    connection = NULL;
                }

                if (connection) {
                    thread_group->queue_event_count++;
                    break;
                }
            }
        }


        current_thread->woken = 0; /* wake() sets this to true */
        nd_queue_insert_head(&thread_group->waiting_threads, &current_thread->qnode);

        nd_atom_dec(&g_tp_global.tp_stats.active_thread_count);
        thread_group->active_thread_count--;
        current_thread->cond.mutex = &thread_group->mutex;
        err = nd_cond_time_wait(&current_thread->cond, msec);
        thread_group->active_thread_count++;
        nd_atom_inc(&g_tp_global.tp_stats.active_thread_count);

        if (!current_thread->woken) {
            nd_queue_remove(&current_thread->qnode);
        }

        /// 若超时 
        if (err) break;
    }

    thread_group->stalled = 0;
    nd_mutex_unlock(&thread_group->mutex);

    return (connection);
}

static nd_bool_t 
queues_are_empty(thread_group_t *tg) 
{
    return nd_queue_is_empty(&tg->high_prio_queue) &&
            (nd_queue_is_empty(&tg->queue) || too_many_busy_threads(tg));
}

static void 
wait_begin(thread_group_t *thread_group) 
{
  nd_mutex_lock(&thread_group->mutex);
  nd_atom_dec(&g_tp_global.tp_stats.active_thread_count);
  thread_group->active_thread_count--;
  thread_group->waiting_thread_count++;
  nd_atom_inc(&g_tp_global.tp_stats.waiting_thread_count);

  nd_assert(thread_group->active_thread_count >= 0);
  nd_assert(thread_group->connection_count > 0);

#define THREADPOOL_CREATE_THREADS_ON_WAIT
#ifdef THREADPOOL_CREATE_THREADS_ON_WAIT
  if ((thread_group->active_thread_count == 0) &&
      (!queues_are_empty(thread_group) || !thread_group->listener)) {
    wake_or_create_thread(thread_group, 0);
  }
#endif

  nd_mutex_unlock(&thread_group->mutex);
}

static void 
wait_end(thread_group_t *thread_group) 
{
  nd_mutex_lock(&thread_group->mutex);
  nd_atom_inc(&g_tp_global.tp_stats.active_thread_count);
  thread_group->active_thread_count++;
  thread_group->waiting_thread_count--;
  nd_atom_dec(&g_tp_global.tp_stats.waiting_thread_count);
  nd_mutex_unlock(&thread_group->mutex);
}

static connection_t*
alloc_connection(int fd) 
{
    connection_t *c = (connection_t *)calloc(1, sizeof(connection_t));
    if (!c)
        return NULL;
    
    c->fd = fd;
    c->abs_wait_timeout = -1;
    c->snd_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    c->rcv_buf = malloc(MY_GDXQ_MAX_BUF_SIZE);
    
    return c;
}

int 
tp_add_connection(int fd) 
{
    connection_t *connection = alloc_connection(fd);

    if (!connection)
        return -1;

    connection->thread_id = nd_atom_inc(&g_tp_global.thread_id_counter);
    /* Assign connection to a group. */
    thread_group_t *group = &g_tp_global.all_groups[connection->thread_id % g_tp_global.group_count];

    connection->thread_group = group;

    nd_mutex_lock(&group->mutex);
    group->connection_count++;
    nd_mutex_unlock(&group->mutex);

    queue_put(group, connection);
    return 0;
}

static void connection_abort(connection_t *connection) 
{
    thread_group_t *group = connection->thread_group;

    nd_mutex_lock(&group->mutex);
    group->connection_count--;
    nd_mutex_unlock(&group->mutex);

    socket_close(connection->fd);

    if (connection->snd_buf)
        free(connection->snd_buf);

    if (connection->rcv_buf)
        free(connection->rcv_buf);

    free(connection);
}

void tp_wait_begin(connection_t *connection) 
{
    if (connection) 
    {
        assert(!connection->waiting);
        connection->waiting = 1;
        wait_begin(connection->thread_group);
    }
}

void tp_wait_end(connection_t *connection) 
{
  if (connection) {
    assert(connection->waiting);
    connection->waiting = 0;
    wait_end(connection->thread_group);
  }
}

static int 
change_group(connection_t *c, thread_group_t *old_group, thread_group_t *new_group) 
{
    nd_assert(c->thread_group == old_group);

    /* Remove connection from the old group. */
    if (c->bound_to_poll_descriptor) {
        nd_mutex_lock(&old_group->mutex);
        io_poll_disassociate_fd(old_group->pollfd, c->fd);
        c->bound_to_poll_descriptor = 0;
    } else {
        nd_mutex_lock(&old_group->mutex);
    }
    c->thread_group->connection_count--;
    nd_mutex_unlock(&old_group->mutex);

    /* Add connection to the new group. */
    nd_mutex_lock(&new_group->mutex);
    c->thread_group = new_group;
    new_group->connection_count++;
    /* Ensure that there is a listener in the new group. */
    int ret = 0;
    if (!new_group->thread_count) 
        ret = create_worker(new_group, 0);

    nd_mutex_unlock(&new_group->mutex);
    return ret;
}

static int start_io(connection_t *connection) 
{
    thread_group_t *group =
        &g_tp_global.all_groups[connection->thread_id % g_tp_global.group_count];

    if (group != connection->thread_group) {
        if (change_group(connection, connection->thread_group, group)) 
            return -1;
    }

    if (!connection->bound_to_poll_descriptor) {
        connection->bound_to_poll_descriptor = 1;
        return io_poll_associate_fd(group->pollfd, connection->fd, connection);
    }

    return io_poll_start_read(group->pollfd, connection->fd, connection);
}

static void handle_event(connection_t *connection) 
{
    int err;

    err = g_tp_global.do_cmd(connection);

    if (err) goto end;

    err = start_io(connection);

end:
    if (err) 
        connection_abort(connection);
}


static void *worker_main(void *param) 
{
    thread_group_t *thread_group = (thread_group_t *)param;
    worker_thread_t this_thread;
    int tid;

    tid = nd_gettid();

    mysql_log("enter __thread_fun: tid=%d\n", tid);

    nd_cond_init(&this_thread.cond, NULL);
    this_thread.thread_group = thread_group;
    this_thread.event_count = 0;


    for (;;) {
        connection_t *connection;
        connection = get_event(&this_thread, thread_group, g_tp_global.threadpool_idle_timeout);
        if (!connection) break;
        this_thread.event_count++;
        handle_event(connection);
    }

    /* Thread shutdown: cleanup per-worker-thread structure. */
    nd_cond_destroy(&this_thread.cond);

    nd_mutex_lock(&thread_group->mutex);
    add_thread_count(thread_group, -1);
    nd_mutex_unlock(&thread_group->mutex);

    mysql_log("leave __thread_fun: tid=%d\n", tid);

    return NULL;
}

static int 
thread_group_init(thread_group_t *thread_group,
                             pthread_attr_t *thread_attr) 
{

    thread_group->pthread_attr = thread_attr;
    nd_mutex_init(&thread_group->mutex);
    nd_queue_init(&thread_group->queue);
    nd_queue_init(&thread_group->high_prio_queue);
    nd_queue_init(&thread_group->waiting_threads);
    thread_group->pollfd = -1;
    thread_group->shutdown_pipe[0] = -1;
    thread_group->shutdown_pipe[1] = -1;
    return 0;
}

static void 
thread_group_destroy(thread_group_t *thread_group)  
{
    nd_mutex_destroy(&thread_group->mutex);
    if (thread_group->pollfd != -1) {
        close(thread_group->pollfd);
        thread_group->pollfd = -1;
    }
    for (int i = 0; i < 2; i++) {
        if (thread_group->shutdown_pipe[i] != -1) {
            close(thread_group->shutdown_pipe[i]);
            thread_group->shutdown_pipe[i] = -1;
        }
    }
}

static void 
thread_group_close(thread_group_t *thread_group) 
{
    nd_mutex_lock(&thread_group->mutex);
    if (thread_group->thread_count == 0) {
        nd_mutex_unlock(&thread_group->mutex);
        thread_group_destroy(thread_group);
        return;
    }

    thread_group->shutdown = 1;
    thread_group->listener = NULL;

    if (pipe(thread_group->shutdown_pipe)) {
        nd_mutex_unlock(&thread_group->mutex);
        return;
    }

    /* Wake listener */
    if (io_poll_associate_fd(thread_group->pollfd, thread_group->shutdown_pipe[0],
                            NULL)) {
        nd_mutex_unlock(&thread_group->mutex);
        return;
    }
    char c = 0;
    if (write(thread_group->shutdown_pipe[1], &c, 1) < 0) {
        nd_mutex_unlock(&thread_group->mutex);
        return;
    }

    /* Wake all workers. */
    while (wake_thread(thread_group) == 0) {
    }

    nd_mutex_unlock(&thread_group->mutex);

    nd_mutex_lock(&thread_group->mutex);
    while (thread_group->thread_count > 0) {
        nd_mutex_unlock(&thread_group->mutex);
        nd_sleep(10);
        nd_mutex_lock(&thread_group->mutex);
    }
    nd_mutex_unlock(&thread_group->mutex);

    thread_group_destroy(thread_group);
}

void tp_set_threadpool_size(nd_uint_t size) 
{
    nd_uint_t i, success = 1;

    if (!g_tp_global.threadpool_started) 
        return;

    for (i = 0; i < size; i++) {
        thread_group_t *group = &g_tp_global.all_groups[i];
        nd_mutex_lock(&group->mutex);
        if (group->pollfd == -1) {
            group->pollfd = io_poll_create();
            success = (group->pollfd >= 0);
            if (!success) {
                mysql_log("io_poll_create() failed, errno=%d\n", errno);
                nd_mutex_unlock(&group->mutex);
                break;
            }
        }
        nd_mutex_unlock(&group->mutex);

        if (!success) {
            g_tp_global.group_count = i;
            return;
        }
    }
    g_tp_global.group_count = size;
}

int tp_init(mysql_config_t *cfg) 
{
    nd_uint_t i;

    if (0 != __global_init(cfg))
        return -1;

    g_tp_global.threadpool_started = 1;

    for (i = 0; i < nd_vsizeof(g_tp_global.all_groups); i++) {
        thread_group_init(&g_tp_global.all_groups[i], &g_tp_global.thread_attr);
    }

    tp_set_threadpool_size(g_tp_global.threadpool_size);

    if (g_tp_global.group_count == 0) {
        mysql_log("Can't set threadpool size to %d", g_tp_global.threadpool_size);
        return -1;
    }

    pool_timer.tick_interval = g_tp_global.threadpool_stall_limit;
    start_timer(&pool_timer);
    return 0;
}

void tp_end() 
{
    nd_uint_t i;

    if (!g_tp_global.threadpool_started) 
        return;

    stop_timer(&pool_timer);

    for (i = 0; i < nd_vsizeof(g_tp_global.all_groups); i++) {
        thread_group_close(&g_tp_global.all_groups[i]);
    }

    g_tp_global.threadpool_started = 0;
}
