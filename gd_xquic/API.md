# env 接口
   
    struct gdxq_env* gdxq_api_env_create(struct gdxq_env_param *param)
      功能：
         创建全局env
      参数:
         param: 配置信息
      返回值:
         gdxq_env实例

    void gdxq_api_env_destroy(struct gdxq_env* env)
      功能：
         销毁env
      参数:
         env: 
      返回值:
         无

# instance 接口 

    struct gdxq_ins* gdxq_api_ins_create(struct gdxq_env *env, struct gdxq_ins_group_param *param)
      功能：
         创建instance实例
      参数:
         env: env实例
         param：配置信息
      返回值:
         gdxq_ins实例 

    void gdxq_api_ins_destroy(struct gdxq_ins *ins)
      功能：
         销毁ins
         ins被销毁过程中，所有已打开但未关闭的channel，stream均会被close
      参数:
         ins: ins实例
      返回值:
         无

    int gdxq_api_ins_run(struct gdxq_ins *ins, int msec)
      功能：
         运行instance
         通常一个instance对应一个线程，多个instance可在同一线程运行，但不支持一个instance同时运行在多个线程
      参数:
         ins: ins实例
         msec：超时时间，单位毫秒
      返回值:
         0: 成功
         -1: 失败

    void gdxq_api_ins_set_udata(struct gdxq_ins *ins, void *udata)
      功能：
         设置用户自定义数据
      参数:
         ins: ins实例
         udata：user data
      返回值:
         无

    void* gdxq_api_ins_get_udata(struct gdxq_ins *ins)
      功能：
        获取用户自定义数据
      参数:
        ins: ins实例
      返回值:
        user data

# channel 接口

    struct gdxq_channel* gdxq_api_channel_create(struct gdxq_ins *ins, struct sockaddr_in *peer_addr)
     功能：
        创建channel并建立连接
     参数:
        ins: ins实例
        peer_addr：对端地址
     返回值:
        gdxq_channel实例

    void gdxq_api_channel_close(struct gdxq_channel* ch)
     功能：
        关闭channel，并断开连接
        当channel关闭时，所有在该channel上创建的stream均将被close
     参数:
        ch: channel实例
     返回值:
        无 

    void gdxq_api_channel_set_udata(struct gdxq_channel* ch, void *udata)
     功能：
        设置用户自定义数据
     参数:
        ch: channel实例
        udata：user data
     返回值:
        无

    void* gdxq_api_channel_get_udata(struct gdxq_channel* ch)
     功能：
        获取用户自定义数据
     参数:
        ch: channel实例
     返回值:
        user data


# stream 接口

    struct gdxq_stream* gdxq_api_stream_create(struct gdxq_channel *ch)
     功能：
        在指定channel上创建stream
     参数:
        ch: channel实例
     返回值:
        gdxq_stream实例

    void gdxq_api_stream_close(struct gdxq_stream *st)
     功能：
        关闭stream
     参数:
        st: stream实例
     返回值:
        无 

    void gdxq_api_stream_set_udata(struct gdxq_stream *st, void *udata)
     功能：
        设置用户自定义数据
     参数:
        st: stream实例
        udata：user data
     返回值:
        无

    void* gdxq_api_stream_get_udata(struct gdxq_stream *st)
     功能：
        获取用户自定义数据
     参数:
        st: stream实例
     返回值:
        user data

    int gdxq_api_stream_send(struct gdxq_stream *st, void *data, int len, unsigned char fin)
     功能：
        发送数据
     参数:
        st: stream实例
        data：待发送数据
        len：data长度
        fin：是否发送fin
     返回值:
        >0: 已发数据长度
        =0：@len == 0 
        -2：EAGAIN
        other：失败

    int gdxq_api_stream_recv(struct gdxq_stream *st, void *data, int len, unsigned char fin)
     功能：
        接收数据
     参数:
        st: stream实例
        data：接收缓冲区
        len：接收缓冲区长度
        fin：是否为fin
     返回值:
        >0: 已收数据长度
        =0：@len == 0 
        -2：EAGAIN
        other：失败


# gdxq_callback 回调接口

    void (*on_channel_accept)(struct gdxq_ins *ins, struct gdxq_channel *ch)
     功能：
        channel被动打开
     参数:
        ins: ins实例
        ch: channel实例
     返回值:
        无

    void (*on_channel_connected)(struct gdxq_ins *ins, struct gdxq_channel *ch)
     功能：
        channel连接成功
     参数:
        ins: ins实例
        ch: channel实例
     返回值:
        无

    void (*on_channel_close)(struct gdxq_ins *ins, struct gdxq_channel *ch)
     功能：
        channel关闭
     参数:
        ins: ins实例
        ch: channel实例
     返回值:
        无

    int (*on_stream_read)(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
     功能：
        指示stream可读
        读状态与EPOLL LT模式相同
     参数:
        ins: ins实例
        ch: channel实例
        st: stream实例
     返回值:
        0：成功
        -1：失败，该stream随后将被close


    int (*on_stream_write)(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
     功能：
        指示stream可写
        写状态与EPOLL ET模式相同
     参数:
        ins: ins实例
        ch: channel实例
        st: stream实例
     返回值:
        0：成功
        -1：失败，该stream随后将被close

    void (*on_stream_accept)(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
     功能：
        stream被动打开
     参数:
        ins: ins实例
        ch: channel实例
        st: stream实例
     返回值:
        无

    void (*on_stream_close)(struct gdxq_ins *ins, struct gdxq_channel *ch, struct gdxq_stream *st)
     功能：
        stream关闭
     参数:
        ins: ins实例
        ch: channel实例
        st: stream实例
     返回值:
        无





































