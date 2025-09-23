/** Copyright (c) All rights reserved.
 * 
 * File:		nd_typedef.h   
 * Version:		1.0
 * Author:		Fantaotao
 * Email:	    359547629@qq.com
 * Date:		2016/08/02
 * Note:
 */

#ifndef __ND_TYPEDEF_H_20160802__
#define __ND_TYPEDEF_H_20160802__


#define __ND_NO_FEATURE

/// 是否支持组播
//#define QTP_HAS_MCAST

#ifdef QTP_NO_MCAST
#undef QTP_HAS_MCAST
#endif

/// 是否支持不可靠传输
//#define QTP_HAS_UNRELIABLE

#ifdef QTP_NO_UNRELIABLE
#undef QTP_HAS_UNRELIABLE
#endif

#define __ND_USE_CLOCK_MONOTONIC__

#ifdef WIN32
#define __ND_WIN32__
#endif

#if defined(__GNUC__) && ( defined(__APPLE_CPP__) || defined(__APPLE_CC__) || defined(__MACOS_CLASSIC__) ) 
#define __ND_IOS
#endif

#if defined(__ANDROID__)
#define __ND_ANDROID
//#pragma message("--- ANDROID ---")
#endif

#if defined(__ND_IOS) || defined(__ND_ANDROID) || defined (__ND_OPENWRT)
#define __ND_NO_SPINLOCK
#define __ND_NO_FEATURE
#endif

#define	ND_XMMSG_MAX_SIZE		1024


#if (!defined (__ND_WIN32__)) && (!defined (__ND_NO_FEATURE))
#define __ND_HAS_OS_IO_XMMSG

#ifdef __ND_HAS_OS_IO_XMMSG
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <features.h>
#ifndef __USE_GNU // GNU扩展选项
#error "nd_core: __USE_GNU undef"
#endif
#endif

#if (!defined (ND_NOATOM))
#define ND_LINUX_HAS_ATOM
#endif

#endif

#ifdef ND_NOATOM
#undef ND_LINUX_HAS_ATOM
#endif

#define ND_MEM_ALIGN					(sizeof(void*))

#ifdef __ND_WIN32__
	#define nd_gettid() GetCurrentThreadId()
#elif defined(__ND_ANDROID) || defined(__ND_IOS) || defined(__ND_OPENWRT)
	#define nd_gettid() (0)
#elif defined (__linux__)
	#include <sys/syscall.h>
    #define nd_gettid() syscall(__NR_gettid)
#else
	#define nd_gettid() (0)
#endif

#include "nd_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __ND_WIN32__
	#define WIN32_LEAN_AND_MEAN
	#include <Windows.h>
	#include <WinSock2.h>
	#include <ws2tcpip.h>
	#include <errno.h>
	#include <assert.h>
	#include <stdlib.h>
	#include <stdio.h>
	#include <stddef.h>
	#include <time.h>
	#pragma comment(lib, "ws2_32.lib")

	/// for timeBeginPeriod(), timeEndPeriod()
	#include <MMSystem.h>
	#pragma comment(lib,"winmm.lib")

	typedef UINT8			nd_uint8_t;
	typedef UINT16			nd_uint16_t;
	typedef UINT32			nd_uint32_t;
	typedef UINT64			nd_uint64_t;

	typedef INT8			nd_int8_t;
	typedef INT16			nd_int16_t;
	typedef INT32			nd_int32_t;
	typedef INT64			nd_int64_t;

	typedef WPARAM			nd_wparam_t;
	typedef LPARAM			nd_lparam_t;
	typedef INT_PTR			nd_int_ptr;
	typedef UINT_PTR		nd_uint_ptr;
	typedef LONG_PTR		nd_long_ptr;

	typedef int				nd_socklen_t;
	typedef SOCKET			ND_SOCKET;

	#define ND_INVALID_SOCKET	INVALID_SOCKET
	#define ND_CALL_PRO			
	#define ND_THREAD_CALL_PRO	WINAPI
	#define ND_INLINE			__inline

	#define nd_set_last_error(x)	do{errno = x;}while(0)
	#define nd_get_last_error()	errno
	#define nd_get_socket_err_no()		WSAGetLastError()
	#define nd_snprintf		_snprintf

	#ifdef _DEBUG
		#define ND_DEBUG
	#endif
	//#define EWOULDBLOCK         WSAEWOULDBLOCK
	//#define ETIMEDOUT           WSAETIMEDOUT
	//#define EINPROGRESS         WSAEINPROGRESS

#else /// __ND_WIN32__
	#define ND_CALL_PRO

	#include <stdlib.h>
	#include <stdio.h>
	#include <sys/time.h>
	#include <sys/types.h>
	#include <pthread.h>
	#include <semaphore.h>
	#include <sys/socket.h>
	#include <netinet/in.h>
	#include <arpa/inet.h>
	#include <unistd.h>
	#include <string.h>
	#include <netdb.h>
	#include <ctype.h>
	#include <fcntl.h>
	#include <errno.h>
	#include <assert.h>
	#include <signal.h>
	#include <stdarg.h>
	#include <stdint.h>
	#include <net/if.h>
	#include <sys/ioctl.h>

#ifdef __ND_IOS
	#include <ifaddrs.h>
	#include <net/if_dl.h>
#endif

	typedef uint8_t			nd_uint8_t;
	typedef uint16_t		nd_uint16_t;
	typedef uint32_t		nd_uint32_t;
	typedef uint64_t		nd_uint64_t;

	typedef int8_t			nd_int8_t;
	typedef int16_t			nd_int16_t;
	typedef int32_t			nd_int32_t;
	typedef int64_t			nd_int64_t;

	typedef intptr_t		nd_int_ptr;
	typedef uintptr_t		nd_uint_ptr;
	typedef nd_int_ptr		nd_long_ptr;
	typedef nd_long_ptr		nd_wparam_t;
	typedef nd_long_ptr		nd_lparam_t;
	
	typedef socklen_t		nd_socklen_t;
	typedef int				ND_SOCKET;

	#define ND_INVALID_SOCKET (-1)
	#define ND_CALL_PRO
	#define ND_THREAD_CALL_PRO
	#define ND_INLINE		inline

	#define nd_set_last_error(x)	do{errno = x;}while(0)
	#define nd_get_last_error()	errno
	#define nd_get_socket_err_no() errno
	#define nd_snprintf	snprintf

#endif /// __ND_WIN32__

/// 平台无关

#ifndef NULL
	#ifdef __cplusplus
		#define NULL    0
	#else
		#define NULL    ((void *)0)
	#endif
#endif

#define ND_TRUE			1
#define ND_FALSE		0

#ifndef MAX_PATH
#define MAX_PATH        260
#endif

typedef long			nd_long_t;
typedef int				nd_int_t;
typedef int				nd_err_t;
typedef int				nd_bool_t;
typedef unsigned long   nd_ulong_t;
typedef unsigned int	nd_uint_t;
typedef size_t			nd_size_t;

typedef void (ND_THREAD_CALL_PRO *ND_THREAD_FUN)(void*);


#define nd_thread_volatile				volatile
#define nd_assert						assert
#define __nd_sys_malloc(size)			malloc(size)//_aligned_malloc( (size), ND_MEM_ALIGN )
#define __nd_sys_free(p)				free(p)//_aligned_free((p))
#define nd_mem_align_ptr(ptr)			(char *) (((nd_uint_ptr)(ptr) + ((nd_uint_ptr)ND_MEM_ALIGN - 1)) & ~((nd_uint_ptr)ND_MEM_ALIGN - 1))
#define nd_uper_align_n(val, n)			(nd_uint_t) (((nd_uint_t)(val) + ((nd_uint_t)(n) - 1)) & ~((nd_uint_t)(n) - 1))

#define nd_min(a,b)						(((a) < (b)) ? (a) : (b))
#define nd_max(a,b)						(((a) > (b)) ? (a) : (b))
#define nd_bound(val, minv, maxv)		( ((val) < (minv)) ? (minv) : (((val) > (maxv)) ? (maxv) : (val)) )

#define nd_offsetof(s,m)   (size_t)&(((s *)0)->m)
#define nd_container_of(ptr, type, field)   (type *) ((nd_uint8_t *)(ptr) - nd_offsetof(type, field))
#define nd_vsizeof(v)	sizeof(v) / sizeof((v)[0])

typedef nd_ulong_t		nd_milli_sec_t;

typedef struct
{
	nd_long_t sec;
	nd_long_t usec;
}nd_time_t;

typedef struct
{
	/// host byte order
	nd_uint32_t ip;
	nd_uint16_t port;
}nd_inet_addr_t;

typedef struct nd_link_s		nd_link_t;
struct nd_link_s
{
	struct nd_link_s *next;
};

#define nd_htons		htons
#define nd_htonl		htonl
#define nd_ntohs		ntohs
#define nd_ntohl		ntohl

static ND_INLINE int __nd_is_big_endian()
{
	/// 如果低地址存储高位数据，则是big_endian;
	unsigned short i = 0x1122;
	return (*((unsigned char*)(&i)) == 0x11) ? 1 : 0;
}

static ND_INLINE
nd_uint64_t nd_ntohll(nd_uint64_t val)
{
	if (!__nd_is_big_endian())
		return (((nd_uint64_t)ntohl((int)((val << 32) >> 32))) << 32) | (unsigned int)ntohl((int)(val >> 32));
	else
		return val;
}

static ND_INLINE
nd_uint64_t nd_htonll(nd_uint64_t val)
{
	if (!__nd_is_big_endian())
		return (((nd_uint64_t )htonl((int)((val << 32) >> 32))) << 32) | (unsigned int)htonl((int)(val >> 32));
	else
		return val;
}

/// safe cdr: 某些情况下，内存字节未对齐时使用

static ND_INLINE nd_uint16_t nd_cdr_read_u16(const void *p) {
	nd_uint16_t aligned;
	memcpy(&aligned, p, sizeof(nd_uint16_t));
	return nd_ntohs(aligned);
}

static ND_INLINE nd_uint32_t nd_cdr_read_u32(const void *p) {
	nd_uint32_t aligned;
	memcpy(&aligned, p, sizeof(nd_uint32_t));
	return nd_ntohl(aligned);
}

static ND_INLINE nd_uint64_t nd_cdr_read_u64(const void *p) {
	nd_uint64_t aligned;
	memcpy(&aligned, p, sizeof(nd_uint64_t));
	return nd_ntohll(aligned);
}

static ND_INLINE void nd_cdr_write_u16(void *p, nd_uint16_t v) {
	v = nd_htons(v);
	memcpy(p, &v, sizeof(nd_uint16_t));
}

static ND_INLINE void nd_cdr_write_u32(void *p, nd_uint32_t v) {
	v = nd_htonl(v);
	memcpy(p, &v, sizeof(nd_uint32_t));
}

static ND_INLINE void nd_cdr_write_u64(void *p, nd_uint64_t v) {
	v = nd_htonll(v);
	memcpy(p, &v, sizeof(nd_uint64_t));
}

/// 

static ND_INLINE nd_uint64_t nd_atoi64(const char *str)
{
#ifdef __ND_WIN32__
	return _atoi64(str);
#else
	return strtoll(str, NULL, 10);
#endif
}

static ND_INLINE void nd_bzero(void *dst, nd_size_t size)
{
	memset(dst, 0, size);
}

/* - * - * - * - * - * - * - * - * - * - * - * - * - * - * - * - * - * - * - * - * - */

typedef struct
{
	nd_uint32_t		chunk_size_lst_num;
	nd_uint32_t*	chunk_size_lst;
	nd_uint32_t		large_page_size;
	nd_uint64_t		low_water;
	nd_uint64_t		high_water;
	nd_bool_t		lock;
	nd_uint8_t*		idx;
	nd_uint32_t		idx_num;
	nd_uint64_t		up_limit;
}nd_pool_init_param_t;

typedef union {
	nd_int8_t	i8;
	nd_uint8_t	u8;
	nd_int16_t	i16;
	nd_uint16_t	u16;
	nd_int32_t	i32;
	nd_uint32_t	u32;
	nd_int64_t	i64;
	nd_uint64_t	u64;
	void		*ptr;
}nd_val_t;

typedef struct nd_iovec_s
{
	void			*iov_base;
	size_t			iov_len;
}nd_iovec_t;

typedef struct nd_iovec_pos_s
{
	int				idx;
	int				pos;
}nd_iovec_pos_t;

#ifdef __cplusplus
}
#endif
#endif /// __ND_TYPEDEF_H_20160802__
