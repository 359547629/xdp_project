#include "nd_allocator.h"

static ND_INLINE void*
__default_alloc(void *arg, size_t size)
{
    return malloc(size);
}

static ND_INLINE void*
__default_calloc(void *arg, size_t size)
{
    void* p;
    p = malloc(size);
    if (p)
        memset(p, 0, size);

    return p;
}

static ND_INLINE void
__default_free(void *arg, void *p)
{
    if (p) free(p);
}

static nd_allocator_t __s_default_allocator = 
{
    .alloc = __default_alloc,
    .calloc = __default_calloc,
    NULL
};

nd_allocator_t*
nd_get_default_allocator()
{
    return &__s_default_allocator;
}
