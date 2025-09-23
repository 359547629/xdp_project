#include "gdxq_xpoll.h"
#include "gdxq_env.h"
#include "gdxq_ins.h"
#include "gd_quic_clt.h"
#include "gd_quic_svr.h"
#include "gd_quic_pool.h"

static ND_INLINE struct gdxq_xpitem*
__alloc_xpitem(struct gdxq_xpoll *xpoll)
{
	struct gdxq_env *env = xpoll->env;
	struct gdxq_xpitem *xi = gd_quic_calloc(env->pool, sizeof(*p));
	if (!xi) return NULL;

	xi->xpoll = xpoll;
	xi->notify = gdxq_notify_pool_pop(env->notify_pool);
	xi->notify->data = xpoll;
	return xi;
}

static ND_INLINE void
__free_xpitem(struct gdxq_xpoll *xpoll, struct gdxq_xpitem *xi)
{
	if (!xi) return;
	if (xi->notify) {
		gdxq_notify_pool_put(xpoll->env->notify_pool, xi->notify);
		xi->notify = NULL;
	}

	gd_quic_free(xpoll->env->pool, xi);
}

static void
__xpoll_reg_close(struct gdxq_xpoll *xpoll)
{
	/// @lst: 
	nd_queue_t *q, *next;
	struct gdxq_xpitem *xi;
	struct gdxq_obj *obj;

	XPOLL_REG_LOCK(xpoll);
	while (!nd_queue_is_empty(&xpoll->reg_objs.lst)){
		q = nd_queue_head(&xpoll->reg_objs.lst);
		xi = nd_queue_data(q, struct gdxq_xpitem, xp_qnode);
		nd_queue_remove(q);
		
		obj = xi->obj;
		if (obj) {
			obj->in_xpoll = 0;
		}
		__free_xpitem(xpoll, xi);
	}
	XPOLL_REG_UNLOCK(xpoll);
}

static void
__xpoll_notify(struct qtp_notify_s* nf, struct gdxq_obj *obj, int ev)
{
	struct gdxq_xpoll *xpoll;
	struct gdxq_xpitem *xi;
	xpoll = (struct gdxq_xpoll *)nf->data;

	__XPITEM_EV_LOCK(nf);
	if ((nf->sig_event & ev) == ev ||
		(nf->reg_event & ev) == 0) {
		__XPITEM_EV_UNLOCK(nf);
		return;
	}
	__XPITEM_EV_UNLOCK(nf);


	nd_spinlock_lock(&xpoll->reg_eps.lock);
	xi = nd_queue_data(nf, qtp_xpitem_t, notify);

	if (!xi->in_xpoll || !(xi->notify.reg_event & ev)) {
		nd_spinlock_unlock(&xpoll->reg_eps.lock);
		return;
	}

	__XPITEM_EV_LOCK(nf);
	xi->notify.sig_event |= (xi->notify.reg_event & ev);
	__XPITEM_EV_UNLOCK(nf);

	if (g_qtp_global->log_appcalltm) {
		nd_uint64_t ts;
		ts = nd_get_ts();
		if (xi->notify.sig_event & QTP_IO_READ) xi->last_sig_rd_tm = ts;
		if (xi->notify.sig_event & QTP_IO_WRITE) xi->last_sig_wr_tm = ts;
	}

	nd_mutex_lock(&xpoll->cdt_mutex);

	__XPOLL_RDY_LOCK(xpoll);
	if (xi->notify.sig_event && xi->rdy == 0) {
		nd_queue_insert_tail(&xpoll->rdy_lst, &xi->qnode);
		xi->rdy = 1;
		xpoll->rdy_size++;
	}
	__XPOLL_RDY_UNLOCK(xpoll);

	/// 唤醒wait
	nd_cond_signal(&xpoll->cdt);
	nd_mutex_unlock(&xpoll->cdt_mutex);

	nd_spinlock_unlock(&xpoll->reg_eps.lock);
}

struct gdxq_xpoll*
gdxq_xpoll_create(struct gdxq_env* env, int flag)
{
    struct gdxq_xpoll *xpoll;

	if (flag != 0) {
		nd_assert(0);
		return NULL;
	}

	xpoll = gd_quic_calloc(env->pool, sizeof(qtp_xpoll_t));
	if (!xpoll)
		return NULL;

	XPOLL_REG_LOCK_INIT(xpoll);
	nd_queue_init(&xpoll->reg_objs.lst);

	nd_queue_init(&xpoll->rdy_lst);

	nd_mutex_init(&xpoll->cdt_mutex);
	nd_cond_init(&xpoll->cdt, &xpoll->cdt_mutex);

	return xpoll;
}

void 
gdxq_xpoll_close(struct gdxq_xpoll *xpoll)
{
    __xpoll_reg_close(xpoll);
	XPOLL_REG_LOCK_UNINIT(xpoll);

	nd_cond_destroy(&xpoll->cdt);
	nd_mutex_destroy(&xpoll->cdt_mutex);
	gd_quic_free(xpoll);
}

int
gdxq_xpoll_bind(struct gdxq_xpoll *xpoll, struct gdxq_obj *obj)
{

}

int
gdxq_xpoll_unbind(struct gdxq_xpoll *xpoll, struct gdxq_obj *obj)
{

}

int
gdxq_xpoll_add_event(struct gdxq_xpoll *xpoll, struct gdxq_obj *obj, int event, void *udata)
{

}

int
gdxq_xpoll_del_event(struct gdxq_xpoll *xpoll, struct gdxq_obj *obj, int event)
{

}

int
gdxq_xpoll_wait(struct gdxq_xpoll *xpoll, gdxq_xpoll_event *evlst, int size, int msec)
{

}

void
gdxq_xpoll_wakeup(struct gdxq_xpoll *xpoll)
{

}