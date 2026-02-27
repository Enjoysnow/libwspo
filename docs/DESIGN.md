# libwspo 设计文档

> **W**eb**S**ocket **P**rotocol **O**nly — 一个轻量级、零开销的 C++23 WebSocket 协议库。

---

## 一、项目概述

libwspo 是一个纯 WebSocket 协议库，完整实现 RFC 6455，不绑定任何传输层或 I/O 框架。用户可根据需要接入 POSIX socket、ASIO、io_uring 等任意 I/O 模型。

| 属性 | 值 |
|------|-----|
| 协议标准 | RFC 6455 (WebSocket)、RFC 7692 (permessage-deflate) |
| 语言标准 | **C++23**（最低要求） |
| 跨平台 | Windows、Linux、macOS |
| 构建系统 | CMake ≥ 3.21 |
| 测试框架 | Catch2 v3 |
| 许可协议 | MIT |

### 命名约定

| 项目 | 名称 |
|------|------|
| CMake target | `libwspo::libwspo` |
| 输出库名 | `wspo`（`libwspo.a` / `wspo.lib`） |
| C++ 命名空间 | `libwspo::` |

---

## 二、架构设计

### 2.1 零开销设计原则

| 设计决策 | 说明 |
|---------|------|
| `frame_header` = 16 字节 | 与 C 结构体等价，`static_assert` 编译期验证 |
| 热路径函数内联 | `parse_frame_header()`、`serialize_frame_header()`、`apply_mask()` 均为 `inline` |
| `std::span` 零拷贝 | 所有 API 使用 `std::span` 接受输入，不分配内存 |
| 枚举均为 1 字节 | `opcode : uint8_t`、`errc : uint8_t` |
| `parse_result` 平凡可拷贝 | `static_assert(std::is_trivially_copyable_v<parse_result>)` |

### 2.2 模块划分

```
include/libwspo/
├── fwd.hpp            前向声明
├── types.hpp          opcode, status_code, frame_flags, 常量
├── error.hpp          errc 枚举 + std::expected<T,E>
├── byte_order.hpp     大端序读写（inline, std::byteswap）
├── frame.hpp          frame_header + 解析/序列化 + frame_parser 状态机
├── masking.hpp        XOR 掩码（8 字节批量）+ 密钥生成
├── utf8.hpp           UTF-8 验证器（Höhrmann DFA）
├── base64.hpp         Base64 编解码
├── sha1.hpp           SHA-1（FIPS 180-4）
├── handshake.hpp      HTTP Upgrade 握手 + for_each_token
├── message.hpp        message_assembler + message_splitter
├── close.hpp          close_info + close_state_machine
├── extensions.hpp     扩展参数解析 + deflate_extension（条件编译）
├── buffer.hpp         frame_buffer（PMR，零拷贝帧组装）
└── concepts.hpp       I/O 抽象 concepts
```

编译单元（`src/`）：

```
src/
├── utf8.cpp           UTF-8 DFA 状态表
├── base64.cpp         Base64 编解码实现
├── sha1.cpp           SHA-1 哈希（使用 std::rotl）
├── handshake.cpp      HTTP 握手构建/解析/验证
├── message.cpp        消息组装与拆分
├── close.cpp          关闭帧处理与状态机
└── extensions.cpp     扩展参数解析（条件编译）
```

### 2.3 核心模块设计

#### error.hpp — 错误处理

- 使用 C++23 `<expected>` 标准库：`std::expected<T, errc>`
- `errc` 为 `uint8_t` 底层类型的强类型枚举，共 29 个错误码
- `to_string(errc)` 提供人类可读的错误描述，穷举 switch 后以 `std::unreachable()` 结尾
- 通过 `using` 声明将 `std::expected`、`std::unexpected`、`std::unexpect`、`std::unexpect_t` 引入 `libwspo` 命名空间

#### byte_order.hpp — 字节序

- 使用 C++23 `std::byteswap()` 实现 `byte_swap(uint16/32/64)`
- `host_to_network()` / `network_to_host()` 在小端平台调用 `byte_swap`，大端平台直通
- `read_be16()` / `read_be64()` / `write_be16()` / `write_be64()` 通过 `std::memcpy` + 字节序转换实现零对齐要求的大端读写

#### frame.hpp — 帧解析与序列化

- `frame_header`：16 字节定长结构，包含 opcode、flags、payload_length、mask_key
- `parse_frame_header(std::span<const std::byte>)` → `expected<parse_result, errc>`
- `serialize_frame_header(frame_header, std::span<std::byte>)` → `expected<std::size_t, errc>`
- `frame_parser`：增量流式解析状态机，按需喂入字节块
- 使用 `std::to_underlying()` 替代 `static_cast` 进行枚举值提取

#### masking.hpp — XOR 掩码

三级处理策略：

1. **8 字节批量** XOR（`uint64_t`）— 主循环，对自动向量化友好
2. **4 字节块**（`uint32_t`）— 处理余下的 4–7 字节
3. **逐字节** — 处理尾部 1–3 字节

密钥生成使用 `std::random_device`。

#### message.hpp — 消息组装与拆分

- `message_assembler`：将多个分片帧重组为完整消息，含 UTF-8 增量验证
- `message_splitter`：将大消息按指定大小拆分为标准帧序列

#### close.hpp — 关闭握手

- `close_info`：close 帧的解析与序列化（状态码 + 可选原因文本）
- `close_state_machine`：管理 open → sent/received → closed 四状态转换
- 使用 `std::to_underlying()` 序列化状态码，`std::unreachable()` 标记不可达分支

#### handshake.hpp — HTTP Upgrade 握手

- `build_client_request()` / `build_server_response()`：构建握手 HTTP 报文
- `parse_client_request()` / `parse_server_response()`：解析握手头部
- `compute_accept_key()`：SHA-1 + Base64 计算 `Sec-WebSocket-Accept`
- `for_each_token()`：逗号分隔的 HTTP 头部值迭代器

#### extensions.hpp — 扩展框架

- `extension_param`：扩展参数（name + key-value pairs）
- `parse_extension_offers()`：解析 `Sec-WebSocket-Extensions` 头部
- `deflate_extension`：permessage-deflate (RFC 7692) 实现，条件编译 `LIBWSPO_HAS_DEFLATE`

#### buffer.hpp — PMR 帧缓冲区

- `frame_buffer`：基于 `std::pmr::polymorphic_allocator<std::byte>` 的帧组装缓冲区
- 支持自定义内存资源，适用于嵌入式/游戏等需要精细内存控制的场景

#### concepts.hpp — I/O 抽象

- `sync_read_stream`、`sync_write_stream`、`byte_buffer` 概念
- 用户实现这些 concept 即可接入任意传输层

#### utf8.hpp — UTF-8 验证

- Höhrmann DFA 算法，业界最快的标量 UTF-8 验证器
- 支持增量验证（流式数据分块喂入）

#### sha1.hpp — SHA-1 哈希

- FIPS 180-4 标准实现，使用 C++20 `std::rotl()` 位旋转
- 仅用于握手时计算 `Sec-WebSocket-Accept`，避免引入 OpenSSL 依赖

#### base64.hpp — Base64 编解码

- RFC 4648 标准 Base64 编码/解码
- 解码时严格验证无效字符，返回 `errc::invalid_encoding`

---

## 三、C++23 特性使用

libwspo 要求 C++23 编译器，充分利用以下标准库特性：

| 特性 | 头文件 | 用途 |
|------|--------|------|
| `std::expected<T,E>` | `<expected>` | 所有可能失败的操作的返回类型 |
| `std::unexpected` | `<expected>` | 构造错误值 |
| `std::byteswap()` | `<bit>` | 网络字节序与主机字节序转换 |
| `std::to_underlying()` | `<utility>` | 安全地将枚举转换为底层类型 |
| `std::unreachable()` | `<utility>` | 标记穷举 switch 之后的不可达代码 |
| `std::rotl()` | `<bit>` | SHA-1 循环左移 |
| `std::span` | `<span>` | 零拷贝数据视图（C++20） |
| Concepts | `<concepts>` | I/O 抽象约束（C++20） |
| `std::byte` | `<cstddef>` | 类型安全的字节表示（C++17） |
| `std::endian` | `<bit>` | 编译期字节序检测（C++20） |

---

## 四、构建系统

### 4.1 CMake 配置

```cmake
cmake_minimum_required(VERSION 3.21)
project(libwspo VERSION 0.1.0 LANGUAGES CXX)
```

编译标准：

```cmake
CXX_STANDARD 23
CXX_STANDARD_REQUIRED ON
CXX_EXTENSIONS OFF
target_compile_features(libwspo PUBLIC cxx_std_23)
```

### 4.2 构建选项

| 选项 | 默认值 | 说明 |
|------|--------|------|
| `LIBWSPO_BUILD_TESTS` | `PROJECT_IS_TOP_LEVEL` | 构建测试 |
| `LIBWSPO_BUILD_EXAMPLES` | `PROJECT_IS_TOP_LEVEL` | 构建示例 |
| `LIBWSPO_ENABLE_DEFLATE` | `ON` | 启用 permessage-deflate（依赖 zlib） |
| `BUILD_SHARED_LIBS` | `OFF` | 静态库 / 动态库 |

### 4.3 编译器警告

通过 `cmake/CompilerWarnings.cmake` 统一配置：

| 编译器 | 选项 |
|--------|------|
| MSVC | `/W4 /permissive- /Zc:__cplusplus /Zc:preprocessor` |
| GCC/Clang | `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wcast-align -Wunused -Wnull-dereference -Wdouble-promotion -Wformat=2 -Wimplicit-fallthrough` |

### 4.4 安装与导出

- `GNUInstallDirs` 标准目录布局
- `libwspoTargets.cmake` 导出文件
- `libwspoConfig.cmake.in` 配置模板（条件性 `find_dependency(ZLIB)`）
- CPack：生成 TGZ + ZIP 发行包

### 4.5 Catch2 获取策略

```cmake
find_package(Catch2 3 QUIET)        # 优先使用系统安装
# 未找到则 FetchContent 回退到 v3.7.1
```

---

## 五、测试体系

### 5.1 测试清单（108 个测试）

| 测试文件 | 覆盖模块 | 测试数 |
|----------|---------|--------|
| `test_frame.cpp` | 帧解析/序列化/状态机/64 位载荷往返 | ~20 |
| `test_masking.cpp` | XOR 掩码、偏移、空数据 | ~8 |
| `test_utf8.cpp` | UTF-8 验证器（有效/无效/增量） | ~10 |
| `test_handshake.cpp` | HTTP 握手构建/解析/验证 | ~12 |
| `test_sha1.cpp` | SHA-1 哈希（NIST 向量） | ~4 |
| `test_base64.cpp` | RFC 4648 向量 + 无效字符检测 | ~15 |
| `test_message.cpp` | 分片组装/拆分/UTF-8 校验 | ~10 |
| `test_close.cpp` | 关闭帧解析/状态机 | ~8 |
| `test_byte_order.cpp` | 字节序转换往返 | ~6 |
| `test_buffer.cpp` | frame_buffer PMR + masking | ~5 |
| `test_extensions.cpp` | 扩展参数解析（条件编译） | — |
| `test_integration.cpp` | 本地 TCP 回环全流程（握手 + 帧 + 关闭） | ~2 |

### 5.2 构建与运行

```bash
cmake -S . -B build -DLIBWSPO_BUILD_TESTS=ON -DLIBWSPO_ENABLE_DEFLATE=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

---

## 六、示例程序

### 6.1 共享工具层

`examples/socket_util.hpp` 提供跨平台 socket 封装：

- `wsa_init` — Windows WSAStartup/Cleanup RAII
- `sock_guard` — RAII socket 句柄
- `send_all()` / `recv_exact()` — 可靠收发
- `ws_send_frame()` / `ws_recv_frame()` — WebSocket 帧级收发
- `ws_client_handshake()` / `ws_server_handshake()` — 握手一行搞定
- `bind_listen()` / `tcp_connect()` — TCP 连接工具

### 6.2 text_greeting

客户端与服务端互发文本祝福消息，演示完整的 WebSocket 生命周期：握手 → 文本帧 → Close 握手。

支持三种运行模式：默认双线程单进程 / `server` / `client <port>`。

### 6.3 binary_transfer

使用 `message_splitter` 将大文件按 64 KB 分帧发送，接收端通过 `message_assembler` 重组，传输后自动校验完整性。

---

## 七、项目结构

```
libwspo/
├── CMakeLists.txt
├── README.md
├── LICENSE
├── .gitignore
├── cmake/
│   ├── CompilerWarnings.cmake
│   └── libwspoConfig.cmake.in
├── docs/
│   └── DESIGN.md               ← 本文档
├── include/
│   ├── libwspo.hpp              聚合头文件
│   └── libwspo/                 15 个模块头文件
├── src/                         7 个编译单元
├── tests/                       12 个测试文件（108 个测试）
└── examples/                    2 个示例程序 + 1 个工具头文件
```

---

## 八、关键技术决策

| 决策 | 选择 | 理由 |
|------|------|------|
| C++ 标准 | C++23 | `std::expected`、`std::byteswap`、`std::to_underlying`、`std::unreachable` |
| 错误处理 | `std::expected<T, errc>` | C++23 标准，无需自写 polyfill |
| I/O 分离 | 纯协议库 | "自带传输层"设计，最大灵活性 |
| 帧头结构 | 16 字节定长 | 与 C 结构体零开销等价 |
| 热路径 | `inline` / 头文件内 | 消除函数调用开销 |
| 掩码算法 | 8-byte bulk XOR | 对自动向量化友好 |
| UTF-8 验证 | Höhrmann DFA | 业界最快的标量实现 |
| SHA-1 | 自实现 FIPS 180-4 | 避免 OpenSSL 依赖 |
| PMR | `frame_buffer` + `deflate_extension` | 嵌入式/游戏场景需要自定义分配器 |
| 测试框架 | Catch2 v3 | BDD 风格、CTest 集成、find_package 优先 |
| deflate | 条件编译 `LIBWSPO_HAS_DEFLATE` | zlib 为非必须依赖 |
