#include "nd_log.h"
#include "nd_core.h"

#ifdef __ND_WIN32__
#pragma warning(disable:4996)
#endif

nd_int_t
nd_log_init(nd_log_info_t *log)
{
	if (!log)
		return -1;

	nd_mutex_init(&log->lock);

	if (log->config.level == 0 || log->config.opt == 0)
		return 0;

	if (log->config.opt & ND_LOG_OPT_FILE) {
		if (log->config.fn[0]) {
			nd_mutex_lock(&log->lock);
			log->f = fopen(log->config.fn, "wb+");
			nd_mutex_unlock(&log->lock);
		}
	}

	return 0;
}

void
nd_log_uninit(nd_log_info_t *log)
{
	nd_mutex_lock(&log->lock);
	if (log && log->f) {
		fclose(log->f);
		log->f = NULL;
	}
	nd_mutex_unlock(&log->lock);

	nd_mutex_destroy(&log->lock);
}

static const char*
__nd_log_get_level_str(int level)
{
	switch (level)
	{
	case ND_LOG_LV_PRINT:
		return "PRINT";
	case ND_LOG_LV_BUG:
		return "BUG";
	case ND_LOG_LV_ERROR:
		return "ERROR";
	case ND_LOG_LV_WARN:
		return "WARN";
	case ND_LOG_LV_INFO:
		return "INFO ";
	case ND_LOG_LV_DEBUG:
		return "DEBUG";
	case ND_LOG_LV_DUMP:
		return "DUMP";
	case ND_LOG_LV_TRACE:
		return "TRACE";
	default:
		break;
	}

	return "UNKNOW";
}

int 
nd_log_str_to_level(const char *s)
{
	int v = 0;
	if (!s || s[0] == 0)
		return 0;

	if (strstr(s, "ALL")) return 0xffff;

	if (strstr(s, "/PRINT/")) v |= ND_LOG_LV_PRINT;
	if (strstr(s, "/BUG/")) v |= ND_LOG_LV_BUG;
	if (strstr(s, "/ERROR/")) v |= ND_LOG_LV_ERROR;
	if (strstr(s, "/WARN/")) v |= ND_LOG_LV_WARN;
	if (strstr(s, "/INFO/")) v |= ND_LOG_LV_INFO;
	if (strstr(s, "/DEBUG/")) v |= ND_LOG_LV_DEBUG;
	if (strstr(s, "/DUMP/")) v |= ND_LOG_LV_DUMP;
	if (strstr(s, "/TRACE/")) v |= ND_LOG_LV_TRACE;

	return v;
}

void
nd_log(nd_log_info_t *log, int level, int pre_tag, const char *func, const char *fmt, ...)
{
	if (log && (level & log->config.level) && log->config.opt) {

		char buf[1024 * 4];
		int pos, n;
		va_list vl;
		pos = 0; n = 0;

		if (pre_tag) {
#ifdef __ND_WIN32__
			SYSTEMTIME tm;
			GetLocalTime(&tm);

			n = nd_snprintf(buf, sizeof(buf) - 1, "[%02d-%02d %02d:%02d:%02d.%03d]",
				tm.wMonth, tm.wDay, tm.wHour, tm.wMinute, tm.wSecond, tm.wMilliseconds);
#else
			struct timeval tv;
			gettimeofday(&tv, NULL);
			struct tm *tp = localtime(&(tv.tv_sec));
            long ms = tv.tv_usec / 1000;

			n = snprintf(buf, sizeof(buf) - 1, "[%02d-%02d %02d:%02d:%02d.%03ld]",
				tp->tm_mon + 1, tp->tm_mday, tp->tm_hour, tp->tm_min, tp->tm_sec, ms);
#endif


			if (n >= 0) {
				pos += n;
#ifdef __ND_WIN32__
				n = nd_snprintf(buf + pos, sizeof(buf) - pos - 1, "[#%d]", GetCurrentThreadId());
#else
				n = nd_snprintf(buf + pos, sizeof(buf) - pos - 1, "[#%d]", nd_gettid());
#endif
			}

			if (n >= 0) {
				pos += n;
				n = nd_snprintf(buf + pos, sizeof(buf) - pos - 1, "[%s]", __nd_log_get_level_str(level));
			}

			if (n >= 0) {
				pos += n;
				n = nd_snprintf(buf + pos, sizeof(buf) - pos - 1, "[%s]", func);
			}

			if (n < 0) return;

			pos += n;
		}

		va_start(vl, fmt);
		vsnprintf(buf + pos, sizeof(buf) - pos - 1, fmt, vl);
		va_end(vl);
		buf[sizeof(buf) - 1] = 0;

		if (log->config.opt & ND_LOG_OPT_CONSOLE)
			printf("%s\r\n", buf);

		if (log->config.opt & ND_LOG_OPT_FILE) {
			nd_mutex_lock(&log->lock);
			if (log->f) {
				int w = fprintf(log->f, "%s\r\n", buf);
				if (w > 0) {
					log->wt_len += w;
					if (log->wt_len > log->config.max_len) {
						fclose(log->f);
						log->f = fopen(log->config.fn, "wb+");
						log->wt_len = 0;
					}
				}
				//fflush(g_global_mgr->log.f);
			}
			nd_mutex_unlock(&log->lock);
		}
	}
}

void
nd_logx(const char *fmt, ...)
{
	if (1) {

		char buf[1024 * 4];
		int pos, n;
		va_list vl;
		pos = 0; n = 0;

		if (1) {
#ifdef __ND_WIN32__
			SYSTEMTIME tm;
			GetLocalTime(&tm);

			n = nd_snprintf(buf, sizeof(buf) - 1, "[%02d-%02d %02d:%02d:%02d.%03d]",
				tm.wMonth, tm.wDay, tm.wHour, tm.wMinute, tm.wSecond, tm.wMilliseconds);
#else
			struct timeval tv;
			gettimeofday(&tv, NULL);
			struct tm *tp = localtime(&(tv.tv_sec));
            long ms = tv.tv_usec / 1000;

			n = snprintf(buf, sizeof(buf) - 1, "[%02d-%02d %02d:%02d:%02d.%03ld]",
				tp->tm_mon + 1, tp->tm_mday, tp->tm_hour, tp->tm_min, tp->tm_sec, ms);
#endif


			if (n >= 0) {
				pos += n;
#ifdef __ND_WIN32__
				n = nd_snprintf(buf + pos, sizeof(buf) - pos - 1, "[#%d]", GetCurrentThreadId());
#else
				n = nd_snprintf(buf + pos, sizeof(buf) - pos - 1, "[#%d]", nd_gettid());
#endif
			}

			if (n < 0) return;

			pos += n;
		}

		va_start(vl, fmt);
		vsnprintf(buf + pos, sizeof(buf) - pos - 1, fmt, vl);
		va_end(vl);
		buf[sizeof(buf) - 1] = 0;

		printf("%s\r\n", buf);
	}
}

#ifdef __ND_WIN32__
#pragma warning(default:4996)
#endif
