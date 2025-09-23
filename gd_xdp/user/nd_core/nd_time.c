#include "nd_time.h"

#ifdef __ND_WIN32__
#pragma warning(disable:4996)
#endif

char* nd_get_time_str(char *buf, int len)
{
#ifdef __ND_WIN32__
	SYSTEMTIME tm;
	GetLocalTime(&tm);

	_snprintf(buf, len - 1, "%02d-%02d %02d:%02d:%02d.%03d",
		tm.wMonth, tm.wDay, tm.wHour, tm.wMinute, tm.wSecond, tm.wMilliseconds);
#else
	time_t timep;
	struct tm *tp;
	time(&timep);
	tp = localtime(&timep);

	snprintf(buf, len - 1, "%02d-%02d %02d:%02d:%02d.%03d",
		tp->tm_mon + 1, tp->tm_mday, tp->tm_hour, tp->tm_min, tp->tm_sec, 0);
#endif
	return buf;
}

#ifdef __ND_WIN32__
#pragma warning(default:4996)
#endif

#ifdef __ND_WIN32__
static nd_uint64_t 
__nd_get_tickcount_us()
{
	static nd_uint64_t freq = 0;
	LARGE_INTEGER cnt;

	if (freq == 0) {
		QueryPerformanceFrequency((LARGE_INTEGER*)&freq);
		if (freq == 0) {
			nd_assert(0);
			return nd_get_timeofday();
		}
	}

	if (QueryPerformanceCounter(&cnt)) {
		return (cnt.QuadPart * 1000000ULL / freq);
	}

	return nd_get_timeofday();
}
#else
static nd_uint64_t
__nd_get_tickcount_us()
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (nd_uint64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}
#endif

nd_uint64_t nd_get_timeofday()
{
	nd_uint64_t time;
#ifdef __ND_WIN32__
	FILETIME filetime;
	
	GetSystemTimeAsFileTime(&filetime);

	time = 0;
	time |= filetime.dwHighDateTime;
	time <<= 32;
	time |= filetime.dwLowDateTime;

	time /= 10;
	time -= 11644473600000000LL;

	return time;
#else
	struct timeval t;
	gettimeofday(&t, 0);
	time = t.tv_sec;
	return time * 1000000ULL + t.tv_usec;
#endif
}

nd_uint64_t nd_get_ts()
{
#ifdef __ND_USE_CLOCK_MONOTONIC__
	return __nd_get_tickcount_us();
#else
	return nd_get_timeofday();
#endif
}

/// 返回毫秒数
nd_uint64_t nd_get_ms()
{
	nd_uint64_t us = nd_get_ts();
	return (us / 1000);
}

void nd_sleep(nd_milli_sec_t msec)
{
#ifdef __ND_WIN32__
	//timeBeginPeriod(1);
	Sleep(msec);
	//timeEndPeriod(1);
#else
#if (0)
	usleep(msec * 1000);
#else
	struct timeval delay;
	if (msec < 1)
		msec = 1;
	delay.tv_sec = msec / 1000;
	delay.tv_usec =(msec % 1000) * 1000;
	select(0, NULL, NULL, NULL, &delay);
#endif
#endif
}

