# 1. xdp_project 简介

      基于 **XDP (eBPF) + AF_XDP** 实现的用户态协议栈，并集成了阿里开源的 **xquic**。
      
      ## 主要特点
      
      - XDP 程序完成包解析、过滤与重定向
      - 完整的用户态收发路径（UMEM、多队列、TX/RX API）
      - 支持与 xquic 结合实现高性能 QUIC 传输
      - 提供测试程序与配置示例
      
      ## 相关项目
      
      同时开源了自研可靠 UDP 协议：
      
      → [QTP - Reliable UDP Transport Protocol](https://github.com/359547629/qtp)
      
      ## 仓库地址
      
      https://github.com/359547629/xdp_project


# 2.1 安装环境 (ubuntu)
      $ sudo apt install clang llvm libelf-dev libpcap-dev gcc-multilib build-essential
      $ sudo apt install linux-headers-$(uname -r)
      $ sudo apt install linux-tools-$(uname -r)
  
      ##$ sudo apt install linux-perf
      ##$ sudo apt install linux-tools-common linux-tools-generic

# 2.2 安装环境 (Fedora)
      $ sudo dnf install clang llvm
      $ sudo dnf install elfutils-libelf-devel libpcap-devel perf
      $ sudo dnf install kernel-headers
      ##$ sudo dnf install bpftool

# 2.3 安装环境 (openSUSE)
      $ sudo zypper install clang llvm libelf-devel libpcap-devel perf
      $ sudo zypper install kernel-devel
      ##$ sudo zypper install bpftool
      ##$ sudo zypper install tcpdump

# 3. 编译libbpf(可选)
     cd gd_xdp_project/libbpf/src
     make

# 4. 编译gd_xdp_kern
     cd gd_xdp_project/gd_xdp/kern
     make clean
     make
     ## 编译开启日志版本: make "GD_XDP_FLAGS=-DGD_LOG_ON"
     ## 查看日志: sudo cat /sys/kernel/debug/tracing/trace_pipe

# 5. 编译gd_xdp 用户态lib及test程序
     cd gd_xdp_project
     mkdir build
     cd build
     cmake ../gd_xdp/ 
     ### cmake -DBPF_INC_PATH=${BPF_INC_PATH_STR} -DBPF_LIB_PATH=${BPF_LIB_PATH_STR} -DOBJECT_LIBBPF=${OBJECT_LIBBPF_STR} ../gd_xdp/
     make && make install

# 6. 若编译失败，则需设置以下变量，指定bpf路径，
      ## BPF_INC_PATH 指定bpf头文件目录
      ## BPF_LIB_PATH 指定bpf库文件目录
      ## 以ubuntu为例:

      BPF_INC_PATH=/usr/include  
      #或者直接设置内核源码路径: BPF_INC_PATH=/usr/src/linux-source-5.13.0/tools/lib

      BPF_LIB_PATH=/usr/lib/x86_64-linux-gnu 
      #或者直接设置内核源码路径: BPF_LIB_PATH=/usr/src/linux-source-5.13.0/tools/lib/bpf

      删除build目录，然后重新按步骤5进行编译

# 7. 运行demo
     ## 所有输出文件均在 gd_xdp_project/build/bin目录
        其中，xdp程序需开启root权限

     ## 7.0 本机测试环境设置
          两个XDP程序无法通过本机网卡进行互发数据，原因在于xdp作用于NIC的ingress；但可通过veth解决
               a. 创建veth:
                    ip link add veth0 type veth peer name veth1
                    ip addr add 192.168.1.1/24 dev veth0
                    ip addr add 192.168.1.2/24 dev veth1
                    ip link set veth0 up
                    ip link set veth1 up
               b. ifconfig查看veth0, veth1的MAC地址，将MAC/IP 添加到 gd_xdp/build/bin/config/route.cfg, 如:
                    #veth0
                    192.168.1.1=82:74:ba:d3:5b:2a
                    #veth1
                    192.168.1.2=fe:6d:b7:23:58:9a
               c. gd_xdp/build/bin/config/test_xdp_s.cfg，指定绑定veth0, 如:
                    xdp.if_name_lst=/veth0:1/
               d. 配置发送端: gd_xdp/build/bin/config/test_xdp_c.cfg，指定绑定veth1, 如:
                    xdp.if_name_lst=/veth1:1/

     ## 7.1 test_xdp_s: xdp接收端: 
            a. 输入 ./test_xdp_s -h 获取命令行参数帮助
            b. config/test_xdp_s.cfg 可按需更改配置
            c. route.cfg: 配置[ip, mac]映射表，默认不配置
            d. 运行: ./test_xdp_s -c ./config/test_xdp_s.cfg

     ## 7.2 test_xdp_c: xdp发送端: 
            a. 输入 ./test_xdp_c -h 获取命令行参数帮助
            b. config/test_xdp_c.cfg 可按需更改配置
            c. route.cfg: 配置[ip, mac]映射表，对于发送端，需配置[目的IP, 目的MAC]映射表
            d. 运行: ./test_xdp_c -c ./config/test_xdp_c.cfg -d 100B -a 192.168.1.1:5678 -t 1s
               参数 -a: 表示接收端IP:port
               参数 -d: 表示发送数据长度(B:字节， KB， MB)
               参数 -t：表示发送间隔，若为0，表示无间隔发送(u:微秒， m毫秒， s秒)
               更多参数详见 -h 命令行参数帮助

     ## 以下udp测试程序可用作：
            a. 检测xdp程序收发是否正常
            b. 配合xdp程序进行测试

     ## 7.3 test_udp_s: udp接收端：(您可以使用其它高性能的收包程序)
            a. 输入 ./test_udp_s -h 获取命令行参数帮助
            b. 运行: ./test_udp_s -a 0:5678
               参数 -a: 表示所绑定IP:port
               更多参数详见 -h 命令行参数帮助

     ## 7.4 test_udp_c: udp发包程序：(您可以使用其它高性能的发包程序)
            a. 输入 ./test_udp_c -h 获取命令行参数帮助
            b. 运行: ./test_udp_c -a 192.168.1.1:5678 -d 100B -t 10m
               参数 -a:  表示接收端IP:port
               参数 -d: 表示发送数据长度(B:字节， KB， MB)
               参数 -t：表示发送间隔，若为0，表示无间隔发送(u:微秒， m毫秒， s秒)
               更多参数详见 -h 命令行参数帮助
            
  
  
