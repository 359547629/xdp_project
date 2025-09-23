#ifndef __GDXQ_XPOLL__H__
#define __GDXQ_XPOLL__H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_quic_inc.h"
#include "gd_quic_ch.h"
#include "gdxq_notify.h"

struct gdxq_env;
struct gdxq_xpoll;

struct gdxq_xpitem
{
	struct gdxq_obj *obj;
	/// @rbnode: node in xpoll->reg_objs
	nd_queue_t xp_qnode;
	/// @qnode: node in xpoll->rdlst
	nd_queue_t rdy_qnode;
	struct gdxq_notify_base *notify;
	void *udata;
	struct gdxq_xpoll *xpoll;
    struct {
        volatile nd_uint8_t in_xpoll;
        volatile nd_uint8_t in_rdy;
    }bitset;
};

struct gdxq_xpoll
{
	struct gdxq_env *env;
	/// 注册列表
	struct {
		nd_queue_t lst;
		nd_mutex_t lock;
#define XPOLL_REG_LOCK_INIT(x)	nd_mutex_init(&(x)->reg_objs.lock)
#define XPOLL_REG_LOCK_UNINIT(x)	nd_mutex_destroy(&(x)->reg_objs.lock)
#define XPOLL_REG_LOCK(x)	nd_mutex_lock(&(x)->reg_objs.lock)
#define XPOLL_REG_UNLOCK(x)	nd_mutex_unlock(&(x)->reg_objs.lock)
	}reg_objs;

	/// 就绪ep列表
	nd_queue_t rdy_lst;
	volatile int rdy_size;

	nd_mutex_t cdt_mutex;
	nd_cond_t cdt;
	volatile int wakeup;
	int flag;
};

struct gdxq_xpoll*
gdxq_xpoll_create(struct gdxq_env* env, int flag);

void 
gdxq_xpoll_close(struct gdxq_xpoll *xpoll);

int
gdxq_xpoll_bind(struct gdxq_xpoll *xpoll, struct gdxq_obj *obj);

int
gdxq_xpoll_unbind(struct gdxq_xpoll *xpoll, struct gdxq_obj *obj);

int
gdxq_xpoll_add_event(struct gdxq_xpoll *xpoll, struct gdxq_obj *obj, int event, void *udata);

int
gdxq_xpoll_del_event(struct gdxq_xpoll *xpoll, struct gdxq_obj *obj, int event);

int
gdxq_xpoll_wait(struct gdxq_xpoll *xpoll, gdxq_xpoll_event *evlst, int size, int msec);

void
gdxq_xpoll_wakeup(struct gdxq_xpoll *xpoll);

#ifdef __cplusplus
}
#endif
#endif /// __GDXQ_XPOLL__H__