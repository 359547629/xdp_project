#ifndef __GD_QUIC_SVR_H__
#define __GD_QUIC_SVR_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_quic_inc.h"

struct gd_quic_svr_cfg
{
    nd_uint32_t cong_flags;
    int pacing_on;
    int init_cwnd;
};

struct gdxq_ins;
struct gdxq_xdp_port;

struct gd_quic_svr
{
    xqc_engine_t *engine;
    struct gd_quic_svr_cfg cfg;
    struct gdxq_ins *ins;
};

struct gd_quic_svr*
gd_quic_svr_create(struct gdxq_ins *ins);

void
gd_quic_svr_destroy(struct gd_quic_svr* svr);

#ifdef __cplusplus
}
#endif
#endif /// __GD_QUIC_SVR_H__