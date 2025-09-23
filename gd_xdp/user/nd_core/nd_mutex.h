/** Copyright (c) All rights reserved.
 * 
 * File:		nd_mutex.h   
 * Version:		1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2016/08/02
 * Note:		
 *
 */
#ifndef __ND_MUTEX_H_20160802__
#define __ND_MUTEX_H_20160802__

#include "nd_typedef.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __ND_WIN32__
	typedef HANDLE					nd_sem_t;
	typedef CRITICAL_SECTION		nd_mutex_t;
#define ND_MUTEXT_STATIC_INIT   {0}
#else
	typedef sem_t					nd_sem_t;
	typedef pthread_mutex_t			nd_mutex_t;
#define ND_MUTEXT_STATIC_INIT   PTHREAD_MUTEX_INITIALIZER	
#endif


static ND_INLINE nd_int_t
nd_mutex_init(nd_mutex_t *m)
{
	if (m) {
#ifdef __ND_WIN32__
		InitializeCriticalSection(m);
#else
		pthread_mutex_init(m, NULL);
#endif
	}
	return ND_RET_OK;
}

static ND_INLINE void
nd_mutex_destroy(nd_mutex_t *m)
{
	if (m) {
#ifdef __ND_WIN32__
		DeleteCriticalSection(m);
#else
		pthread_mutex_destroy(m);
#endif
	}
}

static ND_INLINE nd_int_t
nd_mutex_lock(nd_mutex_t *m)
{
	if (m) {
#ifdef __ND_WIN32__
		EnterCriticalSection(m);
#else
		pthread_mutex_lock(m);
#endif
	}
	return ND_RET_OK;
}

static ND_INLINE void
nd_mutex_unlock(nd_mutex_t * m)
{
	if (m) {
#ifdef __ND_WIN32__
		LeaveCriticalSection(m);
#else
		pthread_mutex_unlock(m);
#endif
	}
}

/* - * - * - * - * - */

#ifdef __ND_WIN32__
typedef CRITICAL_SECTION	nd_spinlock_t;
#else
	#ifdef __ND_NO_SPINLOCK
	typedef pthread_mutex_t nd_spinlock_t;
	#else
	typedef pthread_spinlock_t	nd_spinlock_t;
	#endif
#endif

static ND_INLINE nd_int_t
nd_spinlock_init(nd_spinlock_t *lock)
{
	if (lock) {
#ifdef __ND_WIN32__
		InitializeCriticalSectionAndSpinCount(lock, 4000);
#else
#ifdef __ND_NO_SPINLOCK
		pthread_mutex_init(lock, NULL);
#else
		pthread_spin_init(lock, PTHREAD_PROCESS_PRIVATE);
#endif
#endif
	}
	return ND_RET_OK;
}

static ND_INLINE void
nd_spinlock_destroy(nd_spinlock_t *lock)
{
	if (lock) {
#ifdef __ND_WIN32__
		DeleteCriticalSection(lock);
#else
#ifdef __ND_NO_SPINLOCK
		pthread_mutex_destroy(lock);
#else
		pthread_spin_destroy(lock);
#endif
#endif
	}
}

static ND_INLINE nd_int_t
nd_spinlock_lock(nd_spinlock_t *lock)
{
	if (lock) {
#ifdef __ND_WIN32__
	EnterCriticalSection(lock);
#else
	#ifdef __ND_NO_SPINLOCK
		pthread_mutex_lock(lock);
	#else
		pthread_spin_lock(lock);
	#endif
#endif
	}
	return ND_RET_OK;
}

static ND_INLINE void
nd_spinlock_unlock(nd_spinlock_t *lock)
{
	if (lock) {
#ifdef __ND_WIN32__
	LeaveCriticalSection(lock);
#else
	#ifdef __ND_NO_SPINLOCK
		pthread_mutex_unlock(lock);
	#else
		pthread_spin_unlock(lock);
	#endif
#endif
	}
}

/* - * - * - * - * - */

/// atom

typedef nd_int64_t	nd_atom_val_type;
typedef struct
{
	volatile nd_atom_val_type val;
#ifdef __ND_WIN32__
#elif defined(ND_LINUX_HAS_ATOM)
#else
	nd_spinlock_t	lock;
#endif
}nd_atom_t;

static ND_INLINE nd_int_t nd_atom_init(nd_atom_t *a, nd_atom_val_type init_cnt)
{
	a->val = init_cnt;
#ifdef __ND_WIN32__
#elif defined(ND_LINUX_HAS_ATOM)
#else
	nd_spinlock_init(&a->lock);
#endif
	return ND_RET_OK;
}
static ND_INLINE void nd_atom_destroy(nd_atom_t *a)
{
#ifdef __ND_WIN32__
#elif defined(ND_LINUX_HAS_ATOM)
#else
	nd_spinlock_destroy(&a->lock);
#endif
}
static ND_INLINE nd_atom_val_type nd_atom_add(nd_atom_t *a, long add)
{
	nd_atom_val_type c;
#ifdef __ND_WIN32__
	c = InterlockedExchangeAdd64(&a->val, add);
#elif defined(ND_LINUX_HAS_ATOM)
	c = __sync_fetch_and_add((&a->val), (add));
#else
	nd_spinlock_lock(&a->lock);
	c = a->val;
	a->val += add;
	nd_spinlock_unlock(&a->lock);
#endif
	return c;
}
static ND_INLINE nd_atom_val_type nd_atom_inc(nd_atom_t *a)
{
	nd_atom_val_type c;

#ifdef __ND_WIN32__
	c = InterlockedExchangeAdd64(&a->val, 1);
#elif defined(ND_LINUX_HAS_ATOM)
	c = __sync_fetch_and_add((&a->val), 1);
#else
	nd_spinlock_lock(&a->lock);
	c = a->val++;
	nd_spinlock_unlock(&a->lock);
#endif
	return c;
}
static ND_INLINE nd_atom_val_type nd_atom_dec(nd_atom_t *a)
{
	nd_atom_val_type c;
#ifdef __ND_WIN32__
	c = InterlockedExchangeAdd64(&a->val, -1);
#elif defined(ND_LINUX_HAS_ATOM)
	c = __sync_fetch_and_sub((&a->val), 1);
#else
	nd_spinlock_lock(&a->lock);
	c = a->val--;
	nd_spinlock_unlock(&a->lock);
#endif
	return c;
}
static ND_INLINE nd_atom_val_type nd_atom_sub(nd_atom_t *a, long sub)
{
	nd_atom_val_type c;
#ifdef __ND_WIN32__
	c = InterlockedExchangeAdd64(&a->val, -sub);
#elif defined(ND_LINUX_HAS_ATOM)
	c = __sync_fetch_and_sub((&a->val), sub);
#else
	nd_spinlock_lock(&a->lock);
	c = a->val;
	a->val -= sub;
	nd_spinlock_unlock(&a->lock);
#endif
	return c;
}
static ND_INLINE nd_atom_val_type nd_atom_set(nd_atom_t *a, long val)
{
	nd_atom_val_type c;
#ifdef __ND_WIN32__
	c = InterlockedExchange64(&a->val, val);
#elif defined(ND_LINUX_HAS_ATOM)
	c = __sync_lock_test_and_set((&a->val), val);
#else
	nd_spinlock_lock(&a->lock);
	c = a->val;
	a->val = val;
	nd_spinlock_unlock(&a->lock);
#endif
	return c;
}

static ND_INLINE nd_atom_val_type nd_atom_get(nd_atom_t *a)
{
	return nd_atom_add(a, 0);
}

/* - * - * - * - * - */

nd_int_t 
nd_sem_init(nd_sem_t *s, nd_long_t init, nd_long_t max);

void
nd_sem_destroy(nd_sem_t *s);

void
nd_sem_post(nd_sem_t *s);

void
nd_sem_post_n(nd_sem_t *s, nd_long_t n);

nd_int_t
nd_sem_wait(nd_sem_t *s);

nd_int_t
nd_sem_time_wait(nd_sem_t *s, nd_milli_sec_t msec);

/* - * - * - * - * - */

#ifdef __ND_WIN32__
	typedef struct 
	{
		volatile nd_long_t	waiters;
		nd_mutex_t		waiters_mutex;
		nd_sem_t		sem;
		HANDLE			waiters_done;
		size_t			was_broadcast;
		nd_mutex_t		*mutex;
	}nd_cond_t;
#else
	typedef struct 
	{
		nd_mutex_t		*mutex;
		pthread_cond_t	cond;
#ifdef __ND_USE_CLOCK_MONOTONIC__
		pthread_condattr_t attr;
#endif
	}nd_cond_t;
#endif

nd_int_t
nd_cond_init(nd_cond_t *c, nd_mutex_t *mu);

void
nd_cond_destroy(nd_cond_t *c);

nd_int_t
nd_cond_wait(nd_cond_t *c);

nd_int_t
nd_cond_time_wait(nd_cond_t *c, nd_milli_sec_t msec);

nd_int_t
nd_cond_time_wait_us(nd_cond_t *c, nd_uint64_t us);

void
nd_cond_signal(nd_cond_t *c);

nd_int_t 
nd_cond_broadcast(nd_cond_t *c);

#ifdef __cplusplus
}
#endif

#endif /// __ND_MUTEX_H_20160802__
