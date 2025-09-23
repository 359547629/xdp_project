#include "my_gdxq_framework.h"
#include "my_tools.h"

static void*
__thread_fun(void *arg);

static void
__destroy_thread(my_gdxq_thread_t *t)
{
    if (!t)
        return;

    if (t->ins)
        gdxq_api_ins_destroy(t->ins);

    free(t);
}

static my_gdxq_thread_t*
__create_thread(my_gdxq_context_t *ctx, struct gdxq_ins_group_param *ins_param)
{
    my_gdxq_thread_t *t;

    t = calloc(1, sizeof(my_gdxq_thread_t));
    t->ctx = ctx;

    t->ins = gdxq_api_ins_create(ctx->env, ins_param);
    if (!t->ins) {
        my_log("ins_param unset\n");
        goto out;
    }

    return t;

out:
    __destroy_thread(t);
    return NULL;
}

int
my_gdxq_main(my_gdxq_context_t *ctx, int argc, char **argv)
{
    int i;

    if (ctx->signal_cb) {
        signal(SIGINT, ctx->signal_cb);
        signal(SIGTERM, ctx->signal_cb);
	    signal(SIGABRT, ctx->signal_cb);
    }

    if (!ctx->ins_param) {
        my_log("ins_param unset\n");
        goto out;
    }

    if (!ctx->thread_fun_cb) {
        my_log("thread_fun_cb unset\n");
        goto out;
    }

    if (ctx->ths_cnt < 1) {
        my_log("ths_cnt unset\n");
        goto out;
    }

    ctx->env = gdxq_api_env_create(&ctx->env_param);
    if (!ctx->env) {
        my_log("gdxq_api_env_create failed\n");
        goto out;
    }

    ctx->ths = calloc(ctx->ths_cnt, sizeof(my_gdxq_thread_t *));
    for (i = 0; i < ctx->ths_cnt; i++) {
        ctx->ths[i] = __create_thread(ctx, &ctx->ins_param[i]);
        if (!ctx->ths[i]) {
            my_log("__create_thread failed\n");
            goto out;
        }
    }

    for (i = 0; i < ctx->ths_cnt; i++) {
        pthread_create(&ctx->ths[i]->th, 0, __thread_fun, ctx->ths[i]);
    }

   for (i = 0; i < ctx->ths_cnt; i++) {
		pthread_join(ctx->ths[i]->th, NULL);
    }

out:
    if (ctx->ths) {
        for (i = 0; i < ctx->ths_cnt; i++) {
            __destroy_thread(ctx->ths[i]);
        }
        free(ctx->ths);
    }

    if (ctx->env) {
        gdxq_api_env_destroy(ctx->env);
    }

    return 0;
}

static void*
__thread_fun(void *arg)
{
    my_gdxq_thread_t *t = (my_gdxq_thread_t*)arg;
    t->tid = nd_gettid();

    my_log("enter __thread_fun: tid=%d\n", t->tid);

    t->ctx->thread_fun_cb(t);
    
    my_log("leave __thread_fun: tid=%d\n", t->tid);
  
    return NULL;
}
