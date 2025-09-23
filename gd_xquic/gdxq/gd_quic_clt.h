#ifndef __GD_QUIC_CLT_H__
#define __GD_QUIC_CLT_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_quic_inc.h"

struct gdxq_ins;
struct gdxq_channel;

struct gd_quic_clt_cfg
{
    nd_uint32_t cong_flags;
    int pacing_on;
    int init_cwnd;
};

struct gd_quic_clt
{
    xqc_engine_t *engine;
    struct gd_quic_clt_cfg cfg;
    struct gdxq_ins *ins;
};

struct gd_quic_clt*
gd_quic_clt_create(struct gdxq_ins *ins);

void
gd_quic_clt_destroy(struct gd_quic_clt* clt);

int
gd_quic_clt_connect(struct gd_quic_clt* clt, struct gdxq_channel *ch, struct sockaddr_in *peer_addr);



#ifdef __cplusplus
}
#endif
#endif /// __GD_QUIC_CLT_H__