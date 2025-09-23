#include "nd_string.h"
#include <stdarg.h>

#ifdef __ND_WIN32__
#pragma warning(disable:4996)
#endif

#define ND_STR_MIN_BUF_SIZE		(16)

static ND_INLINE int __nd_vscprintf(const char *format, va_list argptr)
{
#ifdef __ND_WIN32__
	return (_vscprintf(format, argptr));
#else
	return (vsnprintf(0, 0, format, argptr));
#endif
}

static ND_INLINE void __nd_fast_strcpy(char *d, const char *s, nd_size_t s_len)
{
	memcpy(d, s, s_len);
	d[s_len] = ND_STRING_EOF;
}

nd_size_t nd_strlen(const char *s)
{
	if (NULL == s)
		return 0;
	else {
		nd_size_t len = 0;
		const char* p = s;
		while (*p++ != ND_STRING_EOF)
			len++;
		return len;
	}
}

void nd_string_init2(nd_string_t *str, nd_size_t new_size)
{
	nd_string_init(str);
	nd_string_resize(str, new_size);
}

void nd_string_release(nd_string_t *str)
{
	if (str->data) {
		__nd_string_dealloc(str->data);
		str->data = NULL;
	}
	str->len = 0; str->size = 0;
}


static ND_INLINE void __str_resize(nd_string_t *str, nd_size_t new_size)
{
	if (str->size < new_size) {
		if (new_size < ND_STR_MIN_BUF_SIZE) 
			new_size = ND_STR_MIN_BUF_SIZE;
		str->size = new_size;
		__nd_string_dealloc(str->data);
		str->data = __nd_string_alloc(str->size);
	}
}

void 
nd_string_resize(nd_string_t *str, nd_size_t new_size)
{
	if (str->size >= new_size)
		return;
	else {		
		char* p;
		if (new_size < ND_STR_MIN_BUF_SIZE)
			new_size = ND_STR_MIN_BUF_SIZE;
		p = __nd_string_alloc(new_size);
		if (!p) return;
		if (str->len > 0)
			__nd_fast_strcpy(p, str->data, str->len);
		else
			p[0] = ND_STRING_EOF;

		__nd_string_dealloc(str->data);
		str->data = p;
		str->size = new_size;
	}
}

void 
nd_string_attch(nd_string_t *str, char* s, nd_size_t len, nd_size_t size)
{
	if (str->data && str->data == s) {
		nd_assert(0);
		return;
	}

	if (str->data)
		__nd_string_dealloc(str->data);

	str->data = s; 
	str->len = len;
	str->size = size;
}

char* 
nd_string_deattch(nd_string_t *str)
{
	char* p = str->data;
	str->len = 0; str->size = 0; str->data = NULL;
	return p;
}

void 
nd_string_assign(nd_string_t *str, const char* s, nd_size_t len)
{
	nd_string_clear(str);

	if (s && str->data == s) {
		nd_assert(0);
		return;
	}

	if (s && len == ND_STRING_NOLEN) 
		len = strlen(s);

	if (s == NULL || len == 0) {	
		if (str->size == 0){
			__str_resize(str, ND_STR_MIN_BUF_SIZE);
		}
		str->data[0] = ND_STRING_EOF;
		str->len = 0;
		return;
	}

	__str_resize(str, len + 1);

	__nd_fast_strcpy(str->data, s, len);
	str->len = len;
}

void 
nd_string_format(nd_string_t *str, const char* fmt, ...)
{
	int len = 0;

	va_list vl;
	nd_string_clear(str);

	va_start(vl, fmt);
	len = __nd_vscprintf(fmt, vl);
	va_end(vl);

	if (len > 0) {
		int r;
		__str_resize(str, len + 2);
		va_start(vl, fmt);
		r = vsnprintf(str->data, len + 1, fmt, vl);
		va_end(vl);
		if (r >= 0) {
			str->len = r;
			if (str->len >= str->size)
				str->len = str->size - 1;
			str->data[str->len] = ND_STRING_EOF;
		}	
	}
	else {
		if (str->size == 0){
			__str_resize(str, ND_STR_MIN_BUF_SIZE);
			str->data[0] = ND_STRING_EOF;
		}
	}
}

void 
nd_string_append(nd_string_t *str, const char* s, nd_size_t len)
{
	if (s && len == ND_STRING_NOLEN) len = strlen(s);
	if (NULL == s || len == 0){
		if (str->size == 0) {
			__str_resize(str, ND_STR_MIN_BUF_SIZE);
			str->data[0] = ND_STRING_EOF;
		}
		return;
	}
	nd_string_resize(str, str->len + len + 1);
	__nd_fast_strcpy(str->data + str->len, s, len);
	str->len += len;
}

void 
nd_string_append_chr(nd_string_t *str, char c)
{
	nd_string_resize(str, str->len + 1 + 1);
	str->data[str->len++] = c;
	str->data[str->len] = ND_STRING_EOF;
}

void
nd_string_append_hex(nd_string_t *str, const unsigned char *buf, int buf_len)
{
	int i;
	unsigned char c, ci;
	static char tb[] = {
		'0', '1', '2', '3', '4',
		'5', '6', '7', '8', '9',
		'a', 'b', 'c', 'd', 'e',
		'f'
	};

	for (i = 0; i < buf_len; i++) {
		c = buf[i];

		ci = ((c & 0xf0) >> 4);
		nd_string_append_chr(str, tb[ci]);

		ci = (c & 0x0f);
		nd_string_append_chr(str, tb[ci]);
	}
}

void
nd_string_append_fmt(nd_string_t *str, const char* fmt, ...)
{
	int len = 0;

	va_list vl;
	va_start(vl, fmt);
	len = __nd_vscprintf(fmt, vl);
	va_end(vl);

	if (len > 0) {
		int r;
		nd_string_resize(str, str->len + len + 2);
		va_start(vl, fmt);
		r = vsnprintf(str->data + str->len, len + 1, fmt, vl);
		va_end(vl);
		if (r >= 0) {
			str->len += r;
			if (str->len >= str->size)
				str->len = str->size - 1;
			str->data[str->len] = ND_STRING_EOF;
		}
		else {
			str->data[str->len] = ND_STRING_EOF;
		}
	}
	else {
		if (str->size == 0){
			__str_resize(str, ND_STR_MIN_BUF_SIZE);
			str->data[0] = ND_STRING_EOF;
		}
	}
}

void 
nd_string_replace_chr(nd_string_t *str, char find, char rep)
{
	nd_size_t i;
	for (i = 0; i < str->len; i++) {
		if (str->data[i] == find)
			str->data[i] = rep;
	}
}

char*
nd_string_find_chr(nd_string_t *str, char find)
{
	nd_size_t i;
	for (i = 0; i < str->len; i++) {
		if (str->data[i] == find)
			return str->data + i;
	}
	return NULL;
}

char*
nd_string_rfind_chr(nd_string_t *str, char find)
{
	int i;
	if (str->len > 0) {
		for (i = (int)str->len - 1; i >= 0; i--) {
			if (str->data[i] == find)
				return str->data + i;
		}
	}
	return NULL;
}

char*
nd_string_rfind_chr_until(nd_string_t *str, char find, char not_find)
{
	int i;
	if (str->len > 0) {
		for (i = (int)str->len - 1; i >= 0; i--) {
			if (str->data[i] == not_find)
				return NULL;
			if (str->data[i] == find)
				return str->data + i;
		}
	}
	return NULL;
}

int 
nd_string_cut(nd_string_t *str, char *pos)
{
	if (!pos)
		return -1;
	else {
		int len = (int)(pos - str->data);
		if (len < 0 || len > (int)str->len)
			return -1;
		str->len = len;
		str->data[len] = ND_STRING_EOF;
		return 0;
	}
}

wchar_t* nd_str_utf8_to_wcs(const char *s)
{
	wchar_t *news;
	int r;
	nd_size_t len, new_len;
	if (s) {
		len = strlen(s);

#ifdef __ND_WIN32__
		new_len = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
		if (new_len <= 0)
			return NULL;
#else
		new_len = mbstowcs(NULL, s, 0);
		if (new_len < 0)
			return NULL;
#endif

		news = (wchar_t*)nd_calloc((new_len + 1) * sizeof(wchar_t));
		if (!news)
			return NULL;

#ifdef __ND_WIN32__
		r = MultiByteToWideChar(CP_UTF8, 0, s, -1, news, (int)new_len);
		if (r <= 0) {
			nd_free(news);
			return NULL;
		}
#else
		r = mbstowcs(news, s, len);
		if (r < 0) {
			nd_free(news);
			return NULL;
		}
#endif
	
		news[new_len] = 0;
		return news;
	}
	return NULL;
}

#ifdef __ND_WIN32__
#pragma warning(default:4996)
#endif
