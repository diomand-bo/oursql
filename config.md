# OurSQL 运行环境配置

## 操作系统

- 推荐环境：Ubuntu 22.04 / WSL Ubuntu 22.04
- 开发环境：Windows + WSL/Linux

## 编译环境

- C++ 标准：C++20
- 编译器：g++ 11.4.0 或更高版本
- 构建工具：CMake 3.16 或更高版本

## 构建方式

```bash
cmake -S . -B build
cmake --build build
```

## 运行方式

启动服务器：

```bash
./build/oursql_server
```

指定端口启动服务器：

```bash
./build/oursql_server 9000
```

启动客户端：

```bash
./build/oursql_client
```

指定端口启动客户端：

```bash
./build/oursql_client 9000
```

查看 JSON 通信内容：

```bash
./build/oursql_server 9000 --debug-json
./build/oursql_client 9000 --debug-json
```

## 网络配置

- 通信方式：TCP/IP
- 默认地址：`127.0.0.1`
- 默认端口：`9000`
- 消息传输：长度前缀 + JSON 内容

## 数据存储路径

```text
data/<database>/
```

每张表可能包含：

```text
<table>.schema
<table>.rows
<table>.PRIMARY.idx
```

## 测试方式

运行单元测试：

```bash
ctest --test-dir build --output-on-failure
```

运行客户端/服务器烟测：

```bash
tests/smoke_cs.sh 9028
```
