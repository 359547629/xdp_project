/** Copyright (c) All rights reserved.
 * 
 * File:		nd_log.h   
 * Version：	1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2016/08/02
 * Note:
 *
 */
#ifndef __ND_LOG_H_20160802__
#define __ND_LOG_H_20160802__

#include "nd_typedef.h"
#include "nd_mutex.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ND_LOG_OPT_CONSOLE		(0x01)
#define ND_LOG_OPT_FILE			(0x02)

#define ND_LOG_LV_PRINT			(0x0001 << 2)
#define ND_LOG_LV_BUG			(0x0001 << 3)
#define ND_LOG_LV_ERROR			(0x0001 << 4)
#define ND_LOG_LV_WARN			(0x0001 << 5)
#define ND_LOG_LV_INFO			(0x0001 << 6)
#define ND_LOG_LV_DEBUG			(0x0001 << 7)
#define ND_LOG_LV_DUMP			(0x0001 << 8)
#define ND_LOG_LV_TRACE			(0x0001 << 9)

typedef struct
{
	struct {
		int			opt;
		int			level;
		int			max_len;
		char		fn[256];
	}config;

	int			wt_len;
	FILE		*f;
	nd_mutex_t	lock;
}nd_log_info_t;

nd_int_t
nd_log_init(nd_log_info_t *log);

void
nd_log_uninit(nd_log_info_t *log);

void
nd_log(nd_log_info_t *log, int level, int pre_tag, const char *func, const char *fmt, ...);

void
nd_logx(const char *fmt, ...);

static ND_INLINE nd_bool_t
nd_log_enable(nd_log_info_t *log, int level) {
	if (log && (log->config.level & level) && log->config.opt)
		return 1;
	else
		return 0;
}

int
nd_log_str_to_level(const char *s);

#define nd_log_trace(log, fmt, ...) \
	if (log && (log->config.level & ND_LOG_LV_TRACE) && log->config.opt) \
		nd_log(log, ND_LOG_LV_TRACE, 1, __FUNCTION__, (fmt), ## __VA_ARGS__);

#define nd_log_debug(log, fmt, ...) \
	if (log && (log->config.level & ND_LOG_LV_DEBUG) && log->config.opt) \
		nd_log(log, ND_LOG_LV_DEBUG, 1, __FUNCTION__, (fmt), ## __VA_ARGS__);

#define nd_log_warn(log, fmt, ...) \
	if (log && (log->config.level & ND_LOG_LV_WARN) && log->config.opt) \
		nd_log(log, ND_LOG_LV_WARN, 1, __FUNCTION__, (fmt), ## __VA_ARGS__);

#define nd_log_err(log, fmt, ...) \
	if (log && (log->config.level & ND_LOG_LV_ERROR) && log->config.opt) \
		nd_log(log, ND_LOG_LV_ERROR, 1, __FUNCTION__, (fmt), ## __VA_ARGS__);

#define nd_log_bug(log, fmt, ...) \
	if (log && (log->config.level & ND_LOG_LV_BUG) && log->config.opt) \
		nd_log(log, ND_LOG_LV_BUG, 1, __FUNCTION__, (fmt), ## __VA_ARGS__);

#define nd_log_dump(log, fmt, ...) \
	if (log && (log->config.level & ND_LOG_LV_DUMP) && log->config.opt) \
		nd_log(log, ND_LOG_LV_DUMP, 1, __FUNCTION__, (fmt), ## __VA_ARGS__);

#ifdef __cplusplus
}
#endif

#endif /// __ND_LOG_H_20160802__