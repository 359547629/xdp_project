/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/09/16
 * Note:		
 *
 */

#include "gdxq_env.h"
#include "gd_quic_pool.h"
#include "gdxq_ins.h"
#include "gdxq_notify.h"

static void
__init_log(struct gdxq_env *env)
{
	nd_log_info_t *log;
    const char *s;

    log = calloc(1, sizeof(*log));

    s = nd_kvlist_get(env->kv, "env.log_level", "");
	log->config.level = nd_log_str_to_level(s);

	log->config.opt = nd_kvlist_get_u32(env->kv, "env.log_opt", 3);
	log->config.max_len = nd_kvlist_get_u32(env->kv, "env.log_file_len", 0);
	
    if (log->config.max_len < 1)
        log->config.max_len = 5*1024*1024;

    s = nd_kvlist_get(env->kv, "env.log_fn", "./gdxq.log");
    if (s && s[0])
    	nd_strlcpy(log->config.fn, s, sizeof(log->config.fn));

    nd_log_init(log);

    env->log = log;

	nd_log_debug(log, "gdxq log init");
}

static int
__parse_file(struct gdxq_env *env, const char *fn)
{
    ND_FILE fd = ND_INVALID_FILE;
    char *buf = NULL;
    size_t len = 0, buf_len = 1024*64;
    buf = malloc(buf_len);

    fd = open(fn, O_RDONLY, 0640);
    if (fd == ND_INVALID_FILE)
        goto out;

    if (0 != nd_file_read(fd, buf, buf_len, &len))
        goto out;

    env->kv = nd_kvlist_create(0);
    if (!env->kv)
        goto out;
    
    env->kv->eq_chr = '=';
    env->kv->sep_chr = '\r';
    env->kv->com_chr = '#';

    nd_kvlist_parser(env->kv, buf, len);

    nd_file_close(fd);
    free(buf);

    return 0;

out:
    if (buf)
        free(buf);

    if (fd != ND_INVALID_FILE)
        nd_file_close(fd);

    return -1;
}

static int
__parse_kvlist(struct gdxq_env *env)
{
    const char *s;

    /// xdp_cfg: commen
    env->xdp_cfg.udp_tx_chksum = nd_kvlist_get_u32(env->kv, "xdp.udp_tx_chksum", 0);
    env->xdp_cfg.xdp_flags = nd_kvlist_get_u32(env->kv, "xdp.xdp_flags", 0);

    /// xdp_cfg->umem
    env->xdp_cfg.umem_cfg.frame_len = nd_kvlist_get_u32(env->kv, "xdp.umem.frame_len", 0);
    env->xdp_cfg.umem_cfg.rx_num_frames = nd_kvlist_get_u32(env->kv, "xdp.umem.rx_num_frames", 0);
    env->xdp_cfg.umem_cfg.tx_num_frames = nd_kvlist_get_u32(env->kv, "xdp.umem.tx_num_frames", 0);
    env->xdp_cfg.umem_cfg.fill_size = nd_kvlist_get_u32(env->kv, "xdp.umem.fill_size", 0);
    env->xdp_cfg.umem_cfg.comp_size = nd_kvlist_get_u32(env->kv, "xdp.umem.comp_size", 0);
    env->xdp_cfg.umem_cfg.frame_headroom = nd_kvlist_get_u32(env->kv, "xdp.umem.frame_headroom", 0);
    env->xdp_cfg.umem_cfg.flags = nd_kvlist_get_u32(env->kv, "xdp.umem.flags", 0);

    /// xsk
    env->xsk_cfg.xsk_bind_flags = nd_kvlist_get_u32(env->kv, "xdp.xsk.xsk_bind_flags", 0);
    env->xsk_cfg.xsk_rx_ring_size = nd_kvlist_get_u32(env->kv, "xdp.xsk.xsk_rx_ring_size", 0);
    env->xsk_cfg.xsk_tx_ring_size = nd_kvlist_get_u32(env->kv, "xdp.xsk.xsk_tx_ring_size", 0);

    /// xsk create param
    
    /// xdp.load_param
    env->load_param.bpf_fn = nd_kvlist_get(env->kv, "xdp.load.bpf_fn", "./gd_xdp_kern.o");
    env->load_param.if_name_lst = nd_kvlist_get(env->kv, "xdp.load.if_name_lst", NULL);
    if (!env->load_param.if_name_lst ||
    	env->load_param.if_name_lst[0] == 0) {
        nd_log_err(env->log, "invalid param: if_name_lst");
        return -1;
    }

    env->load_param.route_fn = nd_kvlist_get(env->kv, "xdp.load.route_fn", "");

    /// xdp_cfg->log
    env->xdp_cfg.log_cfg.fn = nd_kvlist_get(env->kv, "xdp.log.log_fn", NULL);
    s = nd_kvlist_get(env->kv, "xdp.log.log_level", "");
    env->xdp_cfg.log_cfg.level = nd_log_str_to_level(s);
    env->xdp_cfg.log_cfg.max_file_len = nd_kvlist_get_u32(env->kv, "xdp.log.log_file_len", 0);
    env->xdp_cfg.log_cfg.opt = nd_kvlist_get_u32(env->kv, "xdp.log.log_opt", 0);

    return 0;
}

static int
__get_nic(struct gdxq_env *env)
{
    struct gd_nic_info *nic_lst, *nic;

    nic_lst = gdapi_xdp_get_nics(env->xdp);
    if (!nic_lst) {
        nd_log_err(env->log, "gdapi_xdp_get_nics failed");
        return -1;
    }

    for (nic = nic_lst; nic; nic = nic->next){
        struct gd_nic_info *c = calloc(1, sizeof(*c));
        memcpy(c, nic, sizeof(*c));
        c->next = env->nic;
        env->nic = c;

        env->total_qcnt += nic->max_que_cnt;
    }

    return 0;
}

static int
__check_param(struct gdxq_env *env, struct gdxq_env_param *param)
{
    if (param->ins_param_cnt == 0) {
        nd_log_err(env->log, "error: param->ins_param_cnt == 0");
        return -1;
    }

    return 0;
}

struct gdxq_env*
gdxq_env_create(struct gdxq_env_param *param)
{
    int r = 0;
    struct gdxq_env *env;

    env = calloc(1, sizeof(*env));
    if (!env) {
        return NULL;
    }

    env->use_udp = param->use_udp;
    nd_mutex_init(&env->cpu_affinity_mutex);
    

    /// @init cct
    gdxq_cct_init(&env->cct);

    if (!param->cfg_fn)
        goto out;

    if (0 != __parse_file(env, param->cfg_fn))
        goto out;

    __init_log(env);

    if (0 != __parse_kvlist(env))
        goto out;

    env->xdp_cfg.total_group_item_cnt = param->max_group_item_cnt;

    /// 校验相关配置参数
    if (0 != __check_param(env, param)) {
        nd_log_err(env->log, "__check_param failed");
        goto out;
    }

    env->pool = gd_quic_pool_create();

    /// 
    env->notify_pool = malloc(sizeof(*env->notify_pool));
    gdxq_notify_pool_init(env->notify_pool);

    if (env->use_udp) {

    }
    else {
        env->xdp = gdapi_xdp_create(&env->xdp_cfg);
        if (NULL == env->xdp) {
            nd_log_err(env->log, "gdapi_xdp_create failed");
            goto out;
        }

        r = gdapi_xdp_load_program(env->xdp, &env->load_param);
        if (0 != r) {
            nd_log_err(env->log, "gdapi_xdp_load_program failed");
            goto out;
        }

        if (0 != __get_nic(env)) {
            nd_log_err(env->log, "__get_nic failed");
            goto out;
        }
    }

    env->ins_mgr = gdxq_ins_mgr_create(env, param->ins_param, param->ins_param_cnt);
    if (!env->ins_mgr) {
        nd_log_err(env->log, "gdxq_ins_mgr_create failed");
        goto out;
    }

    gdxq_ins_mgr_start(env->ins_mgr);

    return env;

out:
    gdxq_env_destroy(env);
    return NULL;
}



void
gdxq_env_destroy(struct gdxq_env *env)
{
    if (!env)
        return;

    nd_mutex_destroy(&env->cpu_affinity_mutex);
    gdxq_cct_uninit(&env->cct);

    /// stop 
    if (env->ins_mgr) {
        gdxq_ins_mgr_stop_and_wait(env->ins_mgr);
    }

    /// destroy 
    if (env->ins_mgr) {
        gdxq_ins_mgr_destroy(env->ins_mgr);
    }
    
    if (env->nic) {
        struct gd_nic_info *nic, *next;
        for (nic = env->nic; nic;){
            next = nic->next;
            free(nic);
            nic = next;
        }
        env->nic = NULL;
    }

    if (env->xdp)
        gdapi_xdp_close(env->xdp);

    if (env->notify_pool) {
        gdxq_notify_pool_uninit(env->notify_pool);
        free(env->notify_pool);
    }

    if (env->log) {
        nd_log_uninit(env->log);
        free(env->log);
    }

    if (env->pool) {
        gd_quic_pool_destroy(env->pool);
    }

    free(env);
}

int
gdxq_addr_to_str(char* buf, struct sockaddr *addr, int socklen)
{
	buf[0] = 0;

	if (!addr) return -1;

	if (socklen == sizeof(struct sockaddr_in)) {
		nd_uint32_t ip = ((struct sockaddr_in*)addr)->sin_addr.s_addr;
		int port = ntohs(((struct sockaddr_in*)addr)->sin_port);
		nd_uint8_t* p = (nd_uint8_t*)(&ip);

		sprintf(buf, "%d.%d.%d.%d:%d",
			p[0], p[1], p[2], p[3],
			port);
		return 0;
	}

	nd_assert(0);
	return -1;
}

int
gdxq_cct_choose(struct gdxq_env *env, struct gdxq_ins **ins, struct sockaddr_in *local_addr)
{
    struct gdxq_client_choose_txport *cct = &env->cct;
    struct gdxq_ins *new_ins;

    int i, tid, b = 0;
    int ins_idx = 0;
    char addr_buf[64];

    tid = nd_gettid();

    nd_spinlock_lock(&cct->lock);

    if (tid) {
        for (i = 0; i < env->ins_mgr->ins_lst_cnt; i++) {
            new_ins = env->ins_mgr->ins_lst[i];
            if (new_ins->tid == tid && !new_ins->group->ins_param.is_svr) {
                b = 1;
                *ins = new_ins;
                memcpy(local_addr, &new_ins->local_addr, sizeof(struct sockaddr_in));
                nd_spinlock_unlock(&cct->lock);
                goto out;
            }
        }
    }

    for (i = 0; i < env->ins_mgr->ins_lst_cnt; i++) {

        ins_idx = cct->ins_idx % env->ins_mgr->ins_lst_cnt;
        cct->ins_idx++;
        if (cct->ins_idx >= env->ins_mgr->ins_lst_cnt)
            cct->ins_idx = 0;

        new_ins = env->ins_mgr->ins_lst[ins_idx];
        if (new_ins->group->ins_param.is_svr)
            continue;

        b = 1;
        *ins = new_ins;
        memcpy(local_addr, &new_ins->local_addr, sizeof(struct sockaddr_in));
        break;
    }

    nd_spinlock_unlock(&cct->lock);

out:
    if (!b) {
        nd_log_err(env->log, "error: no ins");
        return -1;
    }

    gdxq_addr_to_str(addr_buf, (struct sockaddr *)local_addr, sizeof(*local_addr));

    nd_log_debug(env->log, "choose: local_addr=%s, ins=%p, ins_idx=%d",
        addr_buf, new_ins, new_ins->idx);

    return 0;
}

#include <stdio.h>
#include <sched.h>
#include <pthread.h>

void 
env_set_cpu(struct gdxq_env *env)
{
    pthread_mutex_lock(&env->cpu_affinity_mutex);
    static int core=0;
    int num_cores = sysconf(_SC_NPROCESSORS_ONLN);
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(core, &cpuset);
    if (pthread_setaffinity_np(pthread_self(),
                               sizeof(cpu_set_t), &cpuset) != 0) {
        nd_log_err(env->log, "can't set thread CPU affinity");
    }
    nd_log_debug(env->log, "set thread %u affinity to core %d",
              pthread_self(), core);
    core = (core + 1) % num_cores;
    pthread_mutex_unlock(&env->cpu_affinity_mutex);
}

xqc_usec_t xqc_timestamp()
{
	return nd_get_ts();
}