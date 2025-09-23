#include "gd_xdp_group.h"
#include "gd_xdp_user.h"
#include "../kern/gd_xdp_kern_user_def.h"
#include "../kern/gd_xdp_proto_parse.h"
#include "gd_xdp_api_def.h"
#include "gd_xdp_if.h"
#include "gd_xdp_xsk.h"
#include "gd_xdp_tx.h"
#include "gd_xdp_rx.h"
#include "gd_xdp_umem.h"

struct gd_xdp_xsk_group_ctx*
gd_xdp_group_ctx_create(struct gd_xdp_s *xdp, struct gd_xdp_xsk_group_create_param *param, 
    struct gd_xdp_xsk_config *gd_xsk_cfg)
{
    struct gd_xdp_xsk_group_ctx *ctx;
    int if_idx;

    ctx = calloc(1, sizeof(*ctx));
    if (!ctx)
        return NULL;

    ctx->xdp = xdp;
    ctx->group_num = param->group_num;
    ctx->udp_bind_port = param->udp_bind_port;

    memcpy(&ctx->xsk_cfg, gd_xsk_cfg, sizeof(ctx->xsk_cfg));

    if_idx = if_nametoindex(param->if_name);
    if (if_idx < 0) {
        nd_log_err(xdp->log, "if_nametoindex() failed, if_name=%s",
            param->if_name);
        goto out;
    }

    /// 获取对应的nic信息
    ctx->nic = xdp_nic_find(xdp->nic_lst, if_idx);
    if (!ctx->nic) {
        nd_log_err(xdp->log, 
            "xdp_nic_find() failed, if_name=%s, if_idx=%d",
            param->if_name, if_idx);
        goto out;
    }

    nd_mutex_lock(&xdp->xsksmap_lock);
    ctx->xsk_key_offset = xdp->xsksmap_key;
    xdp->xsksmap_key += ctx->group_num * ctx->nic->max_que_cnt;
    nd_mutex_unlock(&xdp->xsksmap_lock);

    return ctx;

out:
    free(ctx);
    return NULL;
}

void
gd_xdp_group_ctx_destroy(struct gd_xdp_xsk_group_ctx *ctx)
{
    if (ctx) free(ctx);
}

static int 
__xsks_map_update_group_ctx(struct gd_xdp_xsk_group_ctx *ctx, int cnt)
{
    struct gd_xdp_filter_key fi;
    struct gd_xdp_filter_val fv;
    struct gd_xdp_s *xdp = ctx->xdp;

    nd_mutex_lock(&xdp->xsksmap_lock);

    fi.bind_port = ctx->udp_bind_port;
    fi.__pad = -1;

    fv.xsk_key_offset = ctx->xsk_key_offset;
    fv.group_num = cnt;
    fv.group_size = ctx->nic->max_que_cnt;
    fv.__pad = 0;

    if (cnt == 0) {
        bpf_map_delete_elem(xdp->filter_map_fd, &fi);
        nd_mutex_unlock(&xdp->xsksmap_lock);
        return 0;
    }

    if (bpf_map_update_elem(xdp->filter_map_fd, &fi, &fv, 0)) {
        nd_log_err(xdp->log, "bpf_map_update_elem(filter_map_fd) failed, "
            "if_idx=%d, xsk_key_offset=%d, udp_bind_port=%d",
            ctx->nic->if_idx, fv.xsk_key_offset, 
            ctx->udp_bind_port);
        goto out;
    }

    nd_mutex_unlock(&xdp->xsksmap_lock);

    nd_log_debug(xdp->log, "ok, "
            "group_cnt=%d, if_idx=%d, udp_bind_port=%d",
            cnt, ctx->nic->if_idx, ctx->udp_bind_port);

    return 0;

out:
    nd_mutex_unlock(&xdp->xsksmap_lock);
    return -1;
}

static int 
__xsks_map_add_group(struct gd_xdp_xsk_group_ctx *ctx, struct gd_xdp_xsk_group *g)
{
    int key, fd, i;
    gd_xdp_t *xdp = ctx->xdp;
    struct gd_xdp_xsk_link *lnk;
    struct xsk_socket_info *xsk;

    i = 0;
    nd_mutex_lock(&xdp->xsksmap_lock);
    
    for (lnk = g->lst; lnk; lnk = lnk->next, i++) {
        /// 添加xsk socket
        xsk = lnk->s;
        fd = xsk_socket__fd(xsk->xsk);
        key = ctx->xsk_key_offset + g->idx * ctx->nic->max_que_cnt + i;
        if (bpf_map_update_elem(xdp->xsks_map_fd, &key, &fd, 0)) {
            nd_log_err(xdp->log, "bpf_map_update_elem(xsks_map) failed, "
                "fd=%d, if_idx=%d, qid=%d, key=%d, udp_bind_port=%d",
                fd, ctx->nic->if_idx, i, key, 
                ctx->udp_bind_port);
            goto out;
        }

        xsk->in_xsks_map = 1;
        xsk->xsksmap_key = key;
    }

    nd_mutex_unlock(&xdp->xsksmap_lock);

    nd_log_debug(xdp->log, "ok, "
            "group_idx=%d, if_idx=%d, udp_bind_port=%d",
            g->idx, ctx->nic->if_idx, ctx->udp_bind_port);

    return 0;

out:
    nd_mutex_unlock(&xdp->xsksmap_lock);
    return -1;
}

static void 
__xsks_map_del(gd_xdp_t *xdp, struct xsk_socket_info *xsk)
{
    nd_mutex_lock(&xdp->xsksmap_lock);
    if (xsk->in_xsks_map) {
        bpf_map_delete_elem(xdp->xsks_map_fd, &xsk->xsksmap_key);
        xsk->in_xsks_map = 0;
    }
    nd_mutex_unlock(&xdp->xsksmap_lock);
}

struct gd_xdp_xsk_group*
gd_xdp_group_create(struct gd_xdp_xsk_group_ctx *ctx, int idx)
{
    struct gd_xdp_xsk_group *g;
    int i;

    g = calloc(1, sizeof(*g));
    if (!g)
        return NULL;

    g->idx = idx;

    if (1) {
        struct xsk_socket_info *xsk;
        int qid = ctx->xdp->tx_idx % ctx->nic->max_que_cnt;
        ctx->xdp->tx_idx++;
        xsk = xdp_xsk_create(ctx->xdp, ctx->nic, qid, 0, 1, &ctx->xsk_cfg);
        g->tx = xsk;
    }

    for (i = ctx->nic->max_que_cnt - 1; i >= 0; i--) {
        struct gd_xdp_xsk_link *lnk = calloc(1, sizeof(*lnk));
        struct xsk_socket_info *xsk;

        xsk = xdp_xsk_create(ctx->xdp, ctx->nic, i, 1, 0, &ctx->xsk_cfg);

        if (!xsk) {
            nd_log_err(ctx->xdp->log, 
                "xdp_xsk_create() failed, if_name=%s, qid=%d",
                ctx->nic->if_name, i);
            goto out;
        }

        lnk->s = xsk;
        lnk->next = g->lst;
        g->lst = lnk;
    }

    if (0 != __xsks_map_add_group(ctx, g)) {
        goto out;
    }

    if (0 != __xsks_map_update_group_ctx(ctx, ctx->group_create_num + 1)) {
        goto out;
    }

    ctx->group_create_num++;

    return g;

out:
    gd_xdp_group_destroy(ctx, g);
    return NULL;
}

void
gd_xdp_group_destroy(struct gd_xdp_xsk_group_ctx *ctx, struct gd_xdp_xsk_group *g)
{
    struct gd_xdp_xsk_link *lnk, *next;

    if (!g) return;

    for (lnk = g->lst; lnk;) {
        next = lnk->next;
        if (lnk->s) {
            __xsks_map_del(ctx->xdp, lnk->s);
            xdp_xsk_destroy(lnk->s);
        }
        free(lnk);

        lnk = next;
    }

    if (ctx->group_create_num > 0) {
        ctx->group_create_num--;
    }
    else {
        nd_log_err(ctx->xdp->log, "ctx->group_create_num error");
        nd_assert(0);
    }

    __xsks_map_update_group_ctx(ctx, ctx->group_create_num);
}