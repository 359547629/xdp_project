/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */

#include "gd_xdp_route.h"
#include "nd_core/nd_file.h"

static int
__str_to_mac(unsigned char *mac, const unsigned char *s)
{
    int i = 0, high = 1;
    unsigned char c, cc;

    /// 支持各种MAC地址格式

#define SET_MAC(x) \
            if (high) {\
                high = 0;\
                mac[i] = (x << 4);\
            }\
            else {\
                high = 1;\
                mac[i] |= x;\
                i++;\
            }

    while ((c = *s++) && i < ETH_ALEN) {
        if (c >= 'a' && c <= 'f') {
            cc = c - 'a' + 10;
            SET_MAC(cc);
        }
        else if (c >= 'A' && c <= 'F') {
            cc = c - 'A' + 10;
            SET_MAC(cc);
        }
        else if (c >= '0' && c <= '9') {
            cc = c - '0';
            SET_MAC(cc);
        }
    }

    return (i == ETH_ALEN) ? 0 : -1;
}

struct gd_route* 
gd_route_create()
{
    struct gd_route *r;

    r = calloc(1,sizeof(*r));
    if (!r)
        return NULL;

    nd_rbtree_init(&r->rbtree,
		&r->sentinel,
		nd_rbtree_insert_seq_value);

    return r;
}

void 
gd_route_destroy(struct gd_route *r)
{
    struct route_record *c;
    nd_rbtree_node_t *node;

    while (r->rbtree.root != &r->sentinel) {
        node = nd_rbtree_min(r->rbtree.root, &r->sentinel);
        c = nd_container_of(node, struct route_record, rbnode_in_route);
        nd_rbtree_delete(&r->rbtree, node);
        free(c);
    }
}

static int
__parse_kvlist(struct gd_route *rt, nd_kvlist_t *lst)
{
    struct route_record *c = NULL;
    nd_queue_t *que;
	nd_kvpair_t* p;
    
	nd_queue_for_each(que, &lst->head) {
        if (!c) {
            c = calloc(1, sizeof(*c));
            if (!c)
                break;
        }

        p = nd_queue_data(que, nd_kvpair_t, queue);

        c->ip = inet_addr(p->k.data);
        if (c->ip == INADDR_NONE)
            continue;

        if (0 != __str_to_mac(c->mac, (const unsigned char *)p->v.data))
            continue;

        c->rbnode_in_route.key = c->ip;
        nd_rbtree_insert(&rt->rbtree, &c->rbnode_in_route);
        c = NULL;
	}

    if (c)
        free(c);
    
    return 0;
}

int
gd_route_read_from_file(struct gd_route *rt, const char *route_fn)
{
    nd_kvlist_t *kv = NULL;
    ND_FILE fd = ND_INVALID_FILE;
    char buf[4096];
    size_t len = sizeof(buf);

    fd = open(route_fn, O_RDONLY, 0640);
    if (fd == ND_INVALID_FILE)
        goto out;

    if (0 != nd_file_read(fd, buf, sizeof(buf), &len))
        goto out;

    kv = nd_kvlist_create(0);
    if (!kv)
        goto out;
    
    kv->eq_chr = '=';
    kv->sep_chr = '\r';
	kv->com_chr = '#';

    nd_kvlist_parser(kv, buf, len);

    __parse_kvlist(rt, kv);

    nd_file_close(fd);
    nd_kvlist_destroy(kv);

    return 0;

out:
    if (fd != ND_INVALID_FILE)
        nd_file_close(fd);
    if (kv)
        nd_kvlist_destroy(kv);

    return -1;
}

unsigned char*
gd_route_lookup(struct gd_route *rt, uint32_t ip)
{
    struct route_record *c;
    nd_rbtree_node_t *node;

    node = nd_rbtree_seq_find(&rt->rbtree, &rt->sentinel, ip);
    if (!node)
        return NULL;

    c = nd_container_of(node, struct route_record, rbnode_in_route);
    return c->mac;
}

int
gd_route_add(struct gd_route *rt, uint32_t ip, unsigned char *mac)
{
    struct route_record *c;

    if (nd_rbtree_seq_find(&rt->rbtree, &rt->sentinel, ip))
        return 0;

    c = calloc(1, sizeof(*c));

    c->ip = ip;
    memcpy(c->mac, mac, ETH_ALEN);
    c->rbnode_in_route.key = ip;
    nd_rbtree_insert(&rt->rbtree, &c->rbnode_in_route);

    return 0;
}

static void
__foreach_fun(nd_rbtree_node_t* node, void* arg)
{
    struct route_record *c;
    nd_string_t *str = (nd_string_t *)arg;
    nd_uint8_t* p;

    c = nd_container_of(node, struct route_record, rbnode_in_route);
    p = (nd_uint8_t*)(&c->ip);

    nd_string_append_fmt(str, "ip=%u.%u.%u.%u mac=",
        p[0], p[1], p[2], p[3]);
    
    nd_string_append_hex(str, c->mac, ETH_ALEN);
    nd_string_append(str, "\r\n", ND_STRING_NOLEN);
}

void 
gd_route_dump(struct gd_route *rt, nd_log_info_t *log)
{
    nd_string_t str;

    if (!nd_log_enable(log, ND_LOG_LV_DUMP) ||
        !rt)
        return;

    nd_string_init2(&str, 4096);

    nd_string_append(&str, "route list dump: \r\n", ND_STRING_NOLEN);

    nd_rbtree_foreach(rt->rbtree.root, &rt->sentinel, __foreach_fun, &str);

    nd_log_dump(log, "%s", str.data);
    nd_string_release(&str);
}
