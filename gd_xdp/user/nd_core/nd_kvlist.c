#include "nd_kvlist.h"

#ifdef __ND_WIN32__
#pragma warning(disable:4996)
#endif

nd_kvlist_t*
nd_kvlist_create(int reflock)
{
	nd_kvlist_t *lst = nd_calloc(sizeof(nd_kvlist_t));
	nd_queue_init(&lst->head);
	if (reflock) {
		lst->ref = nd_alloc(sizeof(nd_atom_t));
		if (!lst->ref) {
			nd_free(lst);
			return NULL;
		}
		nd_atom_init(lst->ref, 1);
	}
	lst->eq_chr = ':';
	lst->sep_chr = '\r';
	lst->com_chr = '#';
	return lst;
}

void
nd_kvlist_addref(nd_kvlist_t *lst)
{
	if (lst && lst->ref) {
		nd_atom_inc(lst->ref);
	}
}

void
nd_kvlist_clear(nd_kvlist_t *lst)
{
	if (lst) {
		nd_queue_t *que;
		nd_kvpair_t *p;
		while (!nd_queue_is_empty(&lst->head)) {
			que = nd_queue_head(&lst->head);
			p = nd_queue_data(que, nd_kvpair_t, queue);
			nd_queue_remove(que);
			nd_string_release(&p->k);
			nd_string_release(&p->v);
			nd_free(p);
		}
		lst->size = 0;
	}
}

void
nd_kvlist_destroy(nd_kvlist_t *lst)
{
	if (lst) {
		long ref_count = 1;
		if (lst->ref) {
			ref_count = (long)nd_atom_dec(lst->ref);
		}
		if (ref_count == 1) {
			nd_kvlist_clear(lst);
			if (lst->ref) {
				nd_atom_destroy(lst->ref);
				nd_free(lst->ref);
			}
			nd_free(lst);
		}
	}
}

nd_kvpair_t*
nd_kvlist_find(nd_kvlist_t *lst, const char* key)
{
	if (!lst || !key || nd_queue_is_empty(&lst->head)) {
		return NULL;
	}
	else {
		nd_queue_t *que;
		nd_kvpair_t* p;
		nd_queue_for_each(que, &lst->head)
		{
			p = nd_queue_data(que, nd_kvpair_t, queue);
			if (p->k.len && 0 == strcmp(p->k.data, key)) {
				return p;
			}
		}
		return NULL;
	}
}

const char*
nd_kvlist_get(nd_kvlist_t *lst, const char* key, const char* def)
{
	nd_kvpair_t *p = nd_kvlist_find(lst, key);
	if (!p) return def;
	return p->v.data;
}

nd_uint32_t
nd_kvlist_get_u32(nd_kvlist_t *lst, const char* key, nd_uint32_t def)
{
	const char* v = nd_kvlist_get(lst, key, "");
	if (!v || !v[0])
		return def;
	return atoi(v);
}

nd_uint64_t
nd_kvlist_get_u64(nd_kvlist_t *lst, const char* key, nd_uint64_t def)
{
	const char* v = nd_kvlist_get(lst, key, "");
	if (!v || !v[0])
		return def;
	return nd_atoi64(v);
}

int
nd_kvlist_set(nd_kvlist_t *lst, const char* key, const char* val)
{
	if (!lst || !key || !val)
		return -1;

	return nd_kvlist_setdata(lst, key, (int)strlen(key), val, (int)strlen(val));
}

int
nd_kvlist_set_u32(nd_kvlist_t *lst, const char* key, nd_uint32_t val)
{
	char buf[64];
	if (!lst || !key)
		return -1;

	sprintf(buf, "%u", val);
	return nd_kvlist_setdata(lst, key, (int)strlen(key), buf, (int)strlen(buf));
}

int
nd_kvlist_set_u64(nd_kvlist_t *lst, const char* key, nd_uint64_t val)
{
	char buf[128];
	if (!lst || !key)
		return -1;

	sprintf(buf, "%llu", val);
	return nd_kvlist_setdata(lst, key, (int)strlen(key), buf, (int)strlen(buf));
}

int
nd_kvlist_setdata(nd_kvlist_t *lst, const char* key, int key_len, const char* val, int val_len)
{
	if (!lst || !key || !val)
		return -1;
	else {
		nd_kvpair_t *p = nd_kvlist_find(lst, key);
		if (p) {
			nd_string_assign(&p->v, val, val_len);
		}
		else {
			p = nd_calloc(sizeof(nd_kvpair_t));
			nd_string_init(&p->k);
			nd_string_init(&p->v);
			nd_string_assign(&p->k, key, key_len);
			nd_string_assign(&p->v, val, val_len);
			nd_queue_insert_tail(&lst->head, &p->queue);
			++lst->size;
		}
		return 0;
	}
}

void
nd_kvlist_remove(nd_kvlist_t *lst, const char* key)
{
	if (!lst || !key || nd_queue_is_empty(&lst->head)) {
		return;
	}
	else {
		nd_kvpair_t* p;
		nd_queue_t *que;
		nd_queue_for_each(que, &lst->head)
		{
			p = nd_queue_data(que, nd_kvpair_t, queue);
			if (p->k.len && 0 == strcmp(p->k.data, key)) {
				nd_queue_remove(que);
				nd_string_release(&p->k);
				nd_string_release(&p->v);
				nd_free(p);
				lst->size--;
				return;
			}
		}
	}
}

nd_kvlist_t*
nd_kvlist_clone(nd_kvlist_t *lst, int reflock)
{
	nd_queue_t *que;
	nd_kvpair_t *src, *dest;
	nd_kvlist_t *new_kvlst = nd_kvlist_create(reflock);
	if (!new_kvlst)
		return NULL;

	nd_queue_for_each(que, &lst->head)
	{
		src = nd_queue_data(que, nd_kvpair_t, queue);
		dest = nd_calloc(sizeof(nd_kvpair_t));
		nd_string_init(&dest->k);
		nd_string_init(&dest->v);
		nd_string_assign(&dest->k, src->k.data, src->k.len);
		nd_string_assign(&dest->v, src->v.data, src->v.len);
		nd_queue_insert_tail(&new_kvlst->head, &dest->queue);
		++new_kvlst->size;
	}
	return new_kvlst;
}

int
nd_kvlist_build(nd_kvlist_t *lst, nd_string_t *text)
{
	nd_queue_t *que;
	nd_kvpair_t* p;
	nd_queue_for_each(que, &lst->head)
	{
		p = nd_queue_data(que, nd_kvpair_t, queue);
		if (p->k.len > 0) {
			nd_string_append(text, p->k.data, p->k.len);
			nd_string_append_chr(text, lst->eq_chr);
			nd_string_append(text, p->v.data, p->v.len);
			nd_string_append_chr(text, lst->sep_chr);
		}
	}
	return 0;
}

int 
nd_kvlist_parser(nd_kvlist_t *kvlst, const char *text, int text_len)
{
#define ST_FIND_NULL	0
#define ST_FIND_KEY		1
#define ST_FIND_VAL		2
#define ST_FIND_COMMENT	3

	int i, status;
	nd_string_t key, val;

	i = 0; 
	status = ST_FIND_NULL;
	nd_string_init(&key);
	nd_string_init(&val);

	nd_string_resize(&key, 256);
	nd_string_resize(&val, 256);

	for (; i < text_len && text[i]; i++)
	{
		if (text[i] == kvlst->eq_chr) {
			if (status == ST_FIND_NULL) {
				status = ST_FIND_VAL;
				nd_string_clear(&val);
			}
			else if (status == ST_FIND_KEY) {
				status = ST_FIND_VAL;
				nd_string_clear(&val);
			}
			else if (status == ST_FIND_VAL) {
				nd_string_append_chr(&val, text[i]);
			}
		}
		else if (text[i] == kvlst->sep_chr || 
			((kvlst->sep_chr == '\r' || kvlst->sep_chr == '\n') && (text[i] == '\r' || text[i] == '\n'))) {
			if (status == ST_FIND_VAL) {
				if (key.len > 0)
					nd_kvlist_setdata(kvlst, nd_string_cstr(&key), (int)key.len, nd_string_cstr(&val), (int)val.len);
			}
			nd_string_clear(&key);
			nd_string_clear(&val);
			status = ST_FIND_NULL;
		}
		else {
			if (status == ST_FIND_NULL) {
				if (text[i] == kvlst->com_chr) {
					status = ST_FIND_COMMENT;
				}
				else {
					status = ST_FIND_KEY;
					nd_string_clear(&key);
					nd_string_append_chr(&key, text[i]);
				}
			}
			else if (status == ST_FIND_KEY) {
				nd_string_append_chr(&key, text[i]);
			}
			else if (status == ST_FIND_VAL) {
				nd_string_append_chr(&val, text[i]);
			}
		}
	}

	if (status == ST_FIND_VAL) {
		if (key.len > 0)
			nd_kvlist_setdata(kvlst, nd_string_cstr(&key), (int)key.len, nd_string_cstr(&val), (int)val.len);
	}

	nd_string_release(&key);
	nd_string_release(&val);
	return 0;
}

#ifdef __ND_WIN32__
#pragma warning(default:4996)
#endif