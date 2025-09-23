#ifndef __GD_XDP_KERN_USER_DEF_H__
#define __GD_XDP_KERN_USER_DEF_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <linux/types.h>

struct gd_xdp_filter_key
{
    __u16 bind_port;
    __u16 __pad;
};

struct gd_xdp_filter_val
{
    int xsk_key_offset;
    int group_num;
    int group_size;
    int __pad;
};


#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_KERN_USER_DEF_H__