# ## gdxq库 
       是封装了xdp及xquic的可靠udp网络协议栈库，其中xquic是阿里巴巴的开源实现

# 1. 編譯xquic
       # 先安装go
           ubuntu: sudo apt-get install golang
           centos: dnf install -y /usr/bin/go libunwind-devel
       # 编译 boringssl
           cd xquic/third_party/boringssl
           mkdir -p build && cd build
           cmake -DBUILD_SHARED_LIBS=0 -DCMAKE_C_FLAGS="-fPIC" -DCMAKE_CXX_FLAGS="-fPIC" ..
           make ssl crypto
           cd ..
           SSL_TYPE_STR="boringssl"
           SSL_PATH_STR="${PWD}"
           SSL_INC_PATH_STR="${PWD}/include"
           SSL_LIB_PATH_STR="${PWD}/build/ssl/libssl.a;${PWD}/build/crypto/libcrypto.a"
           cd ../..

       # 编译 XQUIC
           mkdir -p build
           cd build

           #要链接静态库
           cmake -DCMAKE_BUILD_TYPE=Release -DXQC_SUPPORT_SENDMMSG_BUILD=1 -DXQC_ENABLE_BBR2=1 -DXQC_DISABLE_RENO=0 -DSSL_TYPE=${SSL_TYPE_STR} -DSSL_PATH=${SSL_PATH_STR} -DSSL_INC_PATH=${SSL_INC_PATH_STR} -DSSL_LIB_PATH=${SSL_LIB_PATH_STR} -DCMAKE_C_FLAGS="-fPIC" -DCMAKE_CXX_FLAGS="-fPIC" ..

           make -j

       # 生成ssl证书（以下test程序自带证书）
           openssl req -newkey rsa:2048 -x509 -nodes -keyout "xquic_server.key" -new -out "xquic_server.crt" -subj /CN=greatdb.com

# 2. 编译libevent
       # 若需编译test目录下的tcp 测试程序，则需先编译libevent
       # 编译:
           cd libevent
           mkdir build && cd build
           cmake -DEVENT__DISABLE_OPENSSL=ON -DEVENT__DISABLE_MBEDTLS=ON ..
           make

# 3. 编译gdxq库及test程序:
       # 3.1 先编译gd_xdp库
           参见 gd_xdp_project/README.md

       # 3.2 设置GD_XDP_PROJECT_PATH路径
             cd gd_xdp_project
             GD_XDP_PROJECT_PATH_STR="${PWD}"
        
       # 3.3 编译gdxq库及test程序
             cd ./gd_xquic
             mkdir -p build && cd build
             /// 开启编译BUILD_TCP_TEST，需先编译libevent(参见#2)
             /// 若无需编译BUILD_TCP_TEST, 则去除该选项
             cmake -DXQC_ENABLE_BBR2=1 -DGD_XDP_PROJECT_PATH=${GD_XDP_PROJECT_PATH_STR} -DBUILD_TCP_TEST=1 ..
             make && make install

       # 3.4 所有输出程序均生成在 gd_xdp_project/gd_xquic/build/bin 目录
             需开启root权限

       # 3.5 test_gdxq_c: xquic发送端: 
             a. 输入 ./test_gdxq_c -h 获取命令行参数帮助
             b. config/test_gdxq_c.cfg 可按需更改配置
             c. route.cfg: 配置[ip, mac]映射表，对于发送端，需配置[目的IP, 目的MAC]映射表
             d. 运行: ./test_gdxq_c -c ./config/test_gdxq_c.cfg -a 192.168.189.128:5000 -n 10 -d 64B -k 64B -S 1s -i 1 -b 6000 -p
                 参数 -c: 配置文件
                 参数 -a: 表示接收端IP:port
                 参数 -d: 表示发送数据长度(B:字节， KB， MB)
                 参数 -k: 表示指定应答数据长度(B:字节， KB， MB)
                 参数 -S：表示统计信息打印间隔(u:微秒， m毫秒， s秒)
                 参数 -i：线程数(目前多线程尚有问题，暂支持1线程)
                 参数 -n: 连接数(即stream数量)
                 参数 -C：指定每个连接ping次数(默认无限次)
                 参数 -b：本地绑定udp 端口
                 参数 -p：poll 模式，否则busy poll模式
                 更多参数详见 -h 命令行参数帮助

       # 3.6 test_gdxq_s: xquic接收端: 
             a. 输入 ./test_gdxq_s -h 获取命令行参数帮助
             b. config/test_gdxq_s.cfg 可按需更改配置
             c. route.cfg: 配置[ip, mac]映射表，对于发送端，需配置[目的IP, 目的MAC]映射表
             d. 运行: ./test_gdxq_s -c ./config/test_gdxq_s.cfg -b 5000 -i 1 -p
                 参数 -c: 配置文件
                 参数 -i：线程数(目前多线程尚有问题，暂支持1线程)
                 参数 -b：本地绑定udp 端口
                 参数 -p：poll 模式
                 更多参数详见 -h 命令行参数帮助

       # 3.7 test_tcp_c: tcp发送端: 
             a. 输入 ./test_tcp_c -h 获取命令行参数帮助
             b. 运行: ./test_tcp_c -a 192.168.189.128:5000 -n 10 -i 1 -d 64B -k 64B -S 1s
                 参数 -a: 表示接收端IP:port
                 参数 -d: 表示发送数据长度(B:字节， KB， MB)
                 参数 -k: 表示指定应答数据长度(B:字节， KB， MB)
                 参数 -S：表示统计信息打印间隔(u:微秒， m毫秒， s秒)
                 参数 -i：线程数(线程数 <= 连接数)
                 参数 -n: 连接数
                 参数 -C：指定每个连接ping次数(默认无限次)
                 更多参数详见 -h 命令行参数帮助

       # 3.8 test_tcp_s: tcp接收端: 
             a. 输入 ./test_tcp_s -h 获取命令行参数帮助
             d. 运行: ./test_tcp_s -b 5000 -i 1
                 参数 -i：线程数
                 参数 -b：本地监听端口
                 更多参数详见 -h 命令行参数帮助

       # 3.9 test_mysql_tp_s: 基于mysql threadpool 的tcp接收端(可与test_tcp_c配合使用): 
             a. 输入 ./test_mysql_tp_s -h 获取命令行参数帮助
             d. 运行: ./test_mysql_tp_s -b 5000 -g 2 -o 3 -i 100ms -m 100
                 参数 -b：本地监听端口
                 参数 -g: threadpool_size, 线程池group数量, default 2
                 参数 -m：threadpool_max_threads, 线程池最大线程数，default 100
                 参数 -o：threadpool_oversubscribe, default 3
                 参数 -H：threadpool_high_prio_tickets, default 1000
                 参数 -i：threadpool_idle_timeout, get_event()超时时间, default 100ms
                 参数 -s：threadpool_stall_limit, default 60s(未使用)
                 参数 -B：阻塞模式
                 更多参数详见 -h 命令行参数帮助 

# 4. 运行test程序:
       # 4.0 若非本机编译，则需shell设置so库加载目录: export LD_LIBRARY_PATH="${PWD}"
       # 4.1 本机测试环境设置
             两个XDP程序无法通过本机网卡进行互发数据，原因在于xdp作用于NIC的ingress；但可通过veth解决
             a. 创建veth:
                  ip link add veth0 type veth peer name veth1
                  ip addr add 192.168.1.1/24 dev veth0
                  ip addr add 192.168.1.2/24 dev veth1
                  ip link set veth0 up
                  ip link set veth1 up
             b. ifconfig查看veth0, veth1的MAC地址，将MAC/IP 添加到 gd_xquic/build/bin/config/route.cfg, 如:
                  #veth0
                  192.168.1.1=82:74:ba:d3:5b:2a
                  #veth1
                  192.168.1.2=fe:6d:b7:23:58:9a
             c. 配置接收端：gd_xquic/build/bin/config/test_gdxq_mt_c.cfg，指定绑定veth0, 如:
                  xdp.if_name_lst=/veth0:1/
             d. 配置发送端: gd_xquic/build/bin/config/test_gdxq_mt_s.cfg，指定绑定veth1, 如:
                  xdp.if_name_lst=/veth1:1/

        # 4.2 运行gdxq_mt
                发送端: ./test_gdxq_mt_c -c ./config/test_gdxq_mt_c.cfg -b 6000 -I 10 -i 1 -a 192.168.6.68:5000 -n 500 -d 64B -k 64B -S 1s -N -1
                接收端: ./test_gdxq_mt_s -c ./config/test_gdxq_mt_s.cfg -b 5000 -I 10 -i 1
             
        # 4.4 运行tcp
                发送端: ./test_tcp_c -a 192.168.189.128:5000 -n 10 -i 1 -d 64B -k 64B -S 1s
                接收端: ./test_tcp_s -b 5000 -i 1

        # 4.5 运行test_mysql_tp: 
                基于mysql threadpool 的tcp接收端, 发送端使用test_tcp_c
                发送端: ./test_tcp_c -a 192.168.189.128:5000 -n 10 -i 1 -d 64B -k 64B -S 1s
                接收端: ./test_mysql_tp_s -b 5000 -g 2 -o 3 -i 100ms -m 100
