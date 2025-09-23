#include "gdxq_notify.h"

static void 
__sys_signal(struct gdxq_notify_base* nf, int sig_event)
{
	struct gdxq_notify *sn = (struct gdxq_notify *)nf;

	nd_mutex_lock(&sn->mutex);

	if (!(sig_event & sn->base.reg_event) ||
		(sig_event & sn->base.sig_event) == sig_event) {
		nd_mutex_unlock(&sn->mutex);
		return;
	}
	
	sn->base.sig_event |= (sig_event & sn->base.reg_event);
	nd_cond_signal(&sn->cdt);
	nd_mutex_unlock(&sn->mutex);
}

int
gdxq_notify_init(struct gdxq_notify *sn, int reg_event)
{
	nd_mutex_init(&sn->mutex);
	nd_cond_init(&sn->cdt, &sn->mutex);
	sn->base.notify = &__sys_signal;
	sn->base.sig_event = 0;
	sn->base.reg_event = reg_event;
	return 0;
}

int
gdxq_notify_recycle(struct gdxq_notify *sn, int reg_event)
{
	sn->base.sig_event = 0;
	sn->base.reg_event = reg_event;
	return 0;
}

void
gdxq_notify_destroy(struct gdxq_notify *sn)
{
	nd_cond_destroy(&sn->cdt);
	nd_mutex_destroy(&sn->mutex);
}

int 
gdxq_notify_wait(struct gdxq_notify *sn, int msec, int *out_sig_event)
{
	int r;
	r = 0;
	int sig_event = 0;

	nd_mutex_lock(&sn->mutex);
	if (msec == 0) {
		r = -2;
	}
	else if (msec < 0) {
		while (r == 0 && sn->base.sig_event == 0) {
			r = nd_cond_time_wait(&sn->cdt, msec);
		}
	}
	else {
		nd_uint64_t begin_tm, curr_tm;
		int wt_tm;
		begin_tm = nd_get_ms();
		wt_tm = msec;
		while (sn->base.sig_event == 0) {
			r = nd_cond_time_wait(&sn->cdt, wt_tm);
			if (r != 0)
				break;

			curr_tm = nd_get_ms();
			if (curr_tm - begin_tm >= (nd_uint64_t)msec) {
				r = -2;
				break;
			}
			wt_tm = (int)((nd_uint64_t)msec - (curr_tm - begin_tm));
		}
	}

	sig_event = sn->base.sig_event;
	sn->base.sig_event = 0;
	nd_mutex_unlock(&sn->mutex);

	if (out_sig_event)
		*out_sig_event = sig_event;

	if (sig_event)
		return 0;

	return r;
}

/// pool

struct gdxq_notify*
gdxq_notify_pool_pop(struct gdxq_notify_pool *pool)
{
	struct gdxq_notify *nf = NULL;

	nd_spinlock_lock(&pool->lock);
	if (pool->lst) {
		nf = pool->lst;
		pool->lst = pool->lst->next;
	}
	nd_spinlock_unlock(&pool->lock);

	if (nf)
		return nf;

	nf = calloc(1, sizeof(*nf));
	if (nf) {
		gdxq_notify_init(nf, 0);
	}

	return nf;
}

void
gdxq_notify_pool_put(struct gdxq_notify_pool *pool, struct gdxq_notify *nf)
{
	gdxq_notify_recycle(nf, 0);

	nd_spinlock_lock(&pool->lock);
	nf->next = pool->lst;
	pool->lst = nf;
	nd_spinlock_unlock(&pool->lock);
}

int
gdxq_notify_pool_init(struct gdxq_notify_pool *pool)
{
	nd_spinlock_init(&pool->lock);
	pool->lst = NULL;
	return 0;
}

void
gdxq_notify_pool_uninit(struct gdxq_notify_pool *pool)
{
    struct gdxq_notify *next;
    struct gdxq_notify *nf = pool->lst;

    nd_spinlock_lock(&pool->lock);
    while (nf) {
        next = nf->next;
        gdxq_notify_destroy(nf);
        free(nf);
        nf = next;
    }
    nd_spinlock_unlock(&pool->lock);

    nd_spinlock_destroy(&pool->lock);
}

/// lock pool

int
gdxq_lock_pool_init(struct gdxq_lock_pool *pool)
{
	nd_spinlock_init(&pool->lock);
	pool->lst = NULL;
	return 0;
}

void
gdxq_lock_pool_uninit(struct gdxq_lock_pool *pool)
{
	gdxq_lock_t *next;
    gdxq_lock_t *k = pool->lst;

    nd_spinlock_lock(&pool->lock);
    while (k) {
        next = k->next;
        nd_mutex_destroy(&k->lock);
        free(k);
        k = next;
    }
    nd_spinlock_unlock(&pool->lock);

    nd_spinlock_destroy(&pool->lock);
}

void
gdxq_lock_pool_put(struct gdxq_lock_pool *pool, gdxq_lock_t *k)
{
	nd_spinlock_lock(&pool->lock);
	k->next = pool->lst;
	pool->lst = k;
	nd_spinlock_unlock(&pool->lock);
}

gdxq_lock_t*
gdxq_lock_pool_get(struct gdxq_lock_pool *pool)
{
	gdxq_lock_t *k = NULL;

	nd_spinlock_lock(&pool->lock);
	if (pool->lst) {
		k = pool->lst;
		pool->lst = pool->lst->next;
	}
	nd_spinlock_unlock(&pool->lock);

	if (k)
		return k;

	k = calloc(1, sizeof(*k));
	if (k) {
		nd_mutex_init(&k->lock);
	}

	return k;
}