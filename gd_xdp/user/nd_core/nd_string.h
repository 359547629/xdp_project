/** Copyright (c) All rights reserved.
 * 
 * File:		nd_string.h   
 * Version：	1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2018/05/25
 * Note:		
 *
 */
#ifndef __ND_STRING_H_20180525__
#define __ND_STRING_H_20180525__

#include "nd_typedef.h"
#include "nd_pool.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ND_STRING_EOF	('\0')
#define ND_STRING_NOLEN	((nd_size_t)-1)

typedef struct {
	char *data;
	nd_size_t len;
	nd_size_t size;
}nd_string_t;

nd_size_t nd_strlen(const char *s);

#define nd_to_lower(c)      (nd_uint8_t) ((c >= 'A' && c <= 'Z') ? (c | 0x20) : c)
#define nd_to_upper(c)      (nd_uint8_t) ((c >= 'a' && c <= 'z') ? (c & ~0x20) : c)

static ND_INLINE void 
nd_strlcpy(char *dst, const char *src, size_t sz)
{
	size_t i;

	if (sz == 0)
		return;

	sz--;
	for (i = 0; i < sz && src[i]; i++)
		dst[i] = src[i];
	dst[i] = '\0';
}

static ND_INLINE char* __nd_string_alloc(nd_size_t size){
	return (char*)nd_alloc(size);
}

static ND_INLINE void __nd_string_dealloc(void* p){
	if (p) nd_free(p);
}

static ND_INLINE void nd_string_init(nd_string_t *str)
{
	str->data = NULL;
	str->len = 0;
	str->size = 0;
}

void nd_string_init2(nd_string_t *str, nd_size_t new_size);

static ND_INLINE void nd_string_clear(nd_string_t *str)
{ 
	str->len = 0; 
	if (str->size > 0) str->data[0] = ND_STRING_EOF; 
}

static ND_INLINE const char* nd_string_cstr(nd_string_t *str)
{
	if (str->len == 0)
		return "";
	else
		return str->data;
}

void nd_string_release(nd_string_t *str);

void nd_string_resize(nd_string_t *str, nd_size_t new_size);

void nd_string_attch(nd_string_t *str, char* s, nd_size_t len, nd_size_t size);

char* nd_string_deattch(nd_string_t *str);

void nd_string_assign(nd_string_t *str, const char* s, nd_size_t len);

void nd_string_format(nd_string_t *str, const char* fmt, ...);

void nd_string_append(nd_string_t *str, const char* s, nd_size_t len);

void nd_string_append_chr(nd_string_t *str, char c);

void nd_string_append_hex(nd_string_t *str, const unsigned char *buf, int buf_len);

void nd_string_append_fmt(nd_string_t *str, const char* fmt, ...);

void nd_string_replace_chr(nd_string_t *str, char find, char rep);

char* nd_string_find_chr(nd_string_t *str, char find);

char* nd_string_rfind_chr(nd_string_t *str, char find);

char* nd_string_rfind_chr_until(nd_string_t *str, char find, char not_find);

int nd_string_cut(nd_string_t *str, char *pos);

wchar_t* nd_str_utf8_to_wcs(const char *s);

#ifdef __cplusplus
}
#endif

#endif /// __ND_STRING_H_20180525__
