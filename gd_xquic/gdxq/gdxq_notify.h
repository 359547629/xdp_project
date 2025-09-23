#ifndef __GDXQ_NOTIFY__H__
#define __GDXQ_NOTIFY__H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_quic_inc.h"

#define GDXQ_EVENT_SIG	(1 << 0)

struct gdxq_notify_base{
	nd_queue_t		qnode;
	void(*notify)(struct gdxq_notify_base* nf, int ev);
	void			*data;
	/// 
	volatile int	reg_event;
	/// @signal_ev: 通知的事件
	volatile int	sig_event;
};

struct gdxq_notify{
	struct gdxq_notify_base	base;
	nd_mutex_t		mutex;
	nd_cond_t		cdt;
	struct gdxq_notify *next;
};

int
gdxq_notify_init(struct gdxq_notify *sn, int reg_event);

int
gdxq_notify_recycle(struct gdxq_notify *sn, int reg_event);

void
gdxq_notify_destroy(struct gdxq_notify *sn);

int 
gdxq_notify_wait(struct gdxq_notify *sn, int msec, int *out_sig_event);

struct gdxq_notify_pool
{
	struct gdxq_notify *lst;
	nd_spinlock_t lock;
};

int
gdxq_notify_pool_init(struct gdxq_notify_pool *pool);

void
gdxq_notify_pool_uninit(struct gdxq_notify_pool *pool);

struct gdxq_notify*
gdxq_notify_pool_pop(struct gdxq_notify_pool *pool);

void
gdxq_notify_pool_put(struct gdxq_notify_pool *pool, struct gdxq_notify *nf);

/// lock pool

typedef union gdxq_lock_s
{
    struct gdxq_lock *next;
    nd_mutex_t lock;
}gdxq_lock_t;

struct gdxq_lock_pool
{
	nd_spinlock_t lock;
	gdxq_lock_t *lst;
};

int
gdxq_lock_pool_init(struct gdxq_lock_pool *pool);

void
gdxq_lock_pool_uninit(struct gdxq_lock_pool *pool);

void
gdxq_lock_pool_put(struct gdxq_lock_pool *pool, gdxq_lock_t *k);

gdxq_lock_t*
gdxq_lock_pool_get(struct gdxq_lock_pool *pool);

#ifdef __cplusplus
}
#endif
#endif /// __GDXQ_NOTIFY__H__