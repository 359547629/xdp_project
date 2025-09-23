#include "nd_hash.h"

int
nd_hash_init(nd_hash_table_t *hash_tab,  nd_allocator_t *a, size_t bucket_num, int has_lock)
{
    size_t i;

    hash_tab->a = a;
    hash_tab->bkt = a->calloc(a->arg, sizeof(nd_hash_bucket) * bucket_num);
    if (hash_tab->bkt == NULL) {
        return -1;
    }

    hash_tab->cnt = bucket_num;
    for (i = 0; i < bucket_num; i++) {
        nd_hash_bucket *bkt = &hash_tab->bkt[i];
        if (has_lock) {
            bkt->lock = a->alloc(a->arg, sizeof(*bkt->lock));
            ND_HASH_BKT_LOCK_INIT(bkt);
        }
    }
    return 0;
}

void
nd_hash_release(nd_hash_table_t *hash_tab)
{
    nd_allocator_t *a = hash_tab->a;

    for (size_t i = 0; i < hash_tab->cnt; ++i) {
        nd_hash_bucket *bkt = &hash_tab->bkt[i];

        ND_HASH_BKT_LOCK(bkt);
        while (bkt->lst) {
            nd_hash_node_t *p = bkt->lst;
            bkt->lst = bkt->lst->next;
            a->free(a->arg, p);
        }
        ND_HASH_BKT_UNLOCK(bkt);

        ND_HASH_BKT_LOCK_DESTROY(bkt);

        if (bkt->lock)
            a->free(a->arg, bkt->lock);
    }

    a->free(a->arg, hash_tab->bkt);
}

int
nd_hash_find(nd_hash_table_t *hash_tab, nd_uint64_t hash, nd_hash_key_t *key, nd_hash_val_t *val)
{
    nd_uint64_t index = hash % hash_tab->cnt;
    nd_hash_bucket *bkt = &hash_tab->bkt[index];
    nd_hash_node_t *node;

    ND_HASH_BKT_LOCK(bkt);
    node = bkt->lst;
    while (node) {
        if (node->hash == hash && 
            __nd_hash_key_equal(key, &node->k)) {

            if (val) {
                *val = node->v;
            }

            ND_HASH_BKT_UNLOCK(bkt);
            return 0;
        }
        node = node->next;
    }

    ND_HASH_BKT_UNLOCK(bkt);
    return -1;
}

int
nd_hash_add(nd_hash_table_t *hash_tab, nd_uint64_t hash, nd_hash_key_t *key, nd_hash_val_t val)
{
    nd_uint64_t index = hash % hash_tab->cnt;
    nd_allocator_t *a = hash_tab->a;
    nd_hash_bucket *bkt = &hash_tab->bkt[index];
    nd_hash_node_t *node = a->calloc(a->arg, sizeof(nd_hash_node_t));
    if (node == NULL) {
        return -1;
    }

    node->hash = hash;
    node->v = val;

    node->k.data = a->alloc(a->arg, key->len);
    if (node->k.data == NULL) {
        a->free(a->arg, node);
        return -1;
    }
    memcpy(node->k.data, key->data, key->len);
    node->k.len = key->len;
    
    ND_HASH_BKT_LOCK(bkt);
    node->next = bkt->lst;
    bkt->lst = node;
    ND_HASH_BKT_UNLOCK(bkt);

    return 0;
}

int
nd_hash_del(nd_hash_table_t *hash_tab, nd_uint64_t hash, nd_hash_key_t *key, nd_hash_val_t *val)
{
    nd_uint64_t index = hash % hash_tab->cnt;
    nd_allocator_t *a = hash_tab->a;
    nd_hash_bucket *bkt = &hash_tab->bkt[index];

    nd_hash_node_t **pp, *node;

    ND_HASH_BKT_LOCK(bkt);
    pp = &bkt->lst;
    node = bkt->lst;

    while (node) {
        if (node->hash == hash && __nd_hash_key_equal(key, &node->k)) {
            if (val) {
                *val = node->v;
            }
            *pp = node->next;
            ND_HASH_BKT_UNLOCK(bkt);
            a->free(a->arg, node->k.data);
            a->free(a->arg, node);
            return 0;
        }

        pp = &node->next;
        node = node->next;
    }

    ND_HASH_BKT_UNLOCK(bkt);

    return -1;
}