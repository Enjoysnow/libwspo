# libwspo 设计文档

> **W**eb**S**ocket **P**rotocol **O**nly — 一个轻量级、零开销的 C++23 WebSocket 协议库。

---

## 一、项目概述

libwspo 是一个**纯 WebSocket 协议库**，完整实现 RFC 6455，不绑定任何传输层或 I/O 框架。用户可根据需要接入 POSIX socket、ASIO、io_uring 等任意 I/O 模型。

采用“只做协议、不带传输”的定位，源于一类典型需求：项目需要同时接入多种协议（如原始 TCP/UDP、WebSocket、HTTP、FIX 等），若每个协议都选用自带 TCP/TLS 与事件循环的第三方库，会引入多套 I/O 与依赖，扩展和维护成本高。更合理的方式是**只实现一次**传输层与事件循环，各协议仅做协议层封装。libwspo 面向的正是这类“统一 I/O + 多协议”的场景，也适用于“任意 C++23 项目想自己接 WebSocket”的轻量使用。对没有自带 TCP/TLS 或事件循环的用户，通过**文档与 examples 中的参考实现**（如 socket_util、text_greeting）提供支持，不增加额外胶水 target 或 I/O 库依赖，以控制复杂度。核心 API 目前仍处演进阶段，后续会考虑冻结，暂不承诺 ABI 稳定。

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

热路径无虚调用，解析与序列化均为值类型与自由函数，便于内联与优化。在保持实现简洁的前提下，对热路径做了若干可落地的优化：`apply_mask` 的 key 按 const 引用传递；`frame_parser::feed` 在首 2 字节一次到位时走 memcpy 快速路径；`generate_masking_key` 使用线程局部 PRNG；解析与状态机分支使用 `[[likely]]` / `[[unlikely]]`。不引入手写 SIMD 或额外依赖，与零开销、可嵌入的定位一致。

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

#### WebSocket 协议步骤与 API 对应

| 阶段 | 说明 | 推荐 API |
|------|------|----------|
| 握手（客户端） | 发 Upgrade 请求、校验 101 响应 | `generate_key`, `build_client_request`, `validate_server_response` |
| 握手（服务端） | 解析请求、回 101 | `parse_client_request`, `build_server_response`, `compute_accept_key` |
| 帧解析 | 从字节流得到帧头与 payload 长度 | `parse_frame_header`, `frame_parser::feed` |
| 掩码 | 客户端发帧掩码、服务端解掩码 | `apply_mask`, `generate_masking_key` |
| 消息分片/重组 | 多帧组成一条消息 | `message_assembler::on_frame`, `message_splitter::next` |
| 关闭握手 | 解析/构造 Close、状态机 | `parse_close_payload`, `serialize_close_payload`, `close_state_machine` |
| Ping/Pong | 控制帧 | 应用层：收到 `opcode::ping` 发 `opcode::pong` |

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
- **使用与性能建议**：`frame_parser::feed()` 可对任意非空 `std::span` 调用；建议上层用不小于 2 字节的块喂入（例如每次 `read_some` 的 buffer），以减少极端情况下的 `need_more` 次数（无硬性要求）。应用层须在收到 `opcode::ping` 时发送 `opcode::pong`，payload 可与 Ping 帧相同（RFC 6455 §5.5.2）。

#### masking.hpp — XOR 掩码

三级处理策略：

1. **8 字节批量** XOR（`uint64_t`）— 主循环，对自动向量化友好
2. **4 字节块**（`uint32_t`）— 处理余下的 4–7 字节
3. **逐字节** — 处理尾部 1–3 字节

密钥生成使用线程局部 PRNG（首次使用时以 `std::random_device` 播种），满足 RFC 对掩码不可预测性的要求且避免重复打开随机设备。

#### message.hpp — 消息组装与拆分

- `message_assembler`：将多个分片帧重组为完整消息，含 UTF-8 增量验证；不缓冲 payload，仅做状态与 UTF-8 校验，payload 由调用方持有或转发，便于零拷贝/按块转发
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
- 支持自定义内存资源，适用于嵌入式/游戏等需要精细内存控制的场景；自定义 `memory_resource` 适用于 per-connection 等场景，可避免默认堆分配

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
| `LIBWSPO_BUILD_FUZZING` | `OFF` | 构建 libFuzzer 目标（仅 Clang） |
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

### 5.3 Fuzzing

libwspo 提供 libFuzzer 入口，用于本地模糊测试（暂不纳入 CI）。需使用 **Clang** 编译器，并开启选项 `-DLIBWSPO_BUILD_FUZZING=ON`。构建时会生成多个 fuzz 可执行文件，与 AddressSanitizer 联用可检测内存错误。

| Fuzz 目标 | 对应 API | 说明 |
|-----------|----------|------|
| `libwspo_fuzz_frame` | `parse_frame_header(span)` | 任意字节输入 |
| `libwspo_fuzz_handshake` | `parse_client_request(string_view)` | 以 data 为 HTTP 请求字符串 |
| `libwspo_fuzz_close` | `parse_close_payload(span)` | payload 最长 125 字节 |
| `libwspo_fuzz_utf8` | `utf8_validator::validate` / `is_valid_utf8` | UTF-8 验证器 |

推荐与 ASan 联用，本地运行示例：

```bash
cmake -S . -B build -DLIBWSPO_BUILD_FUZZING=ON -DCMAKE_CXX_COMPILER=clang++
cmake --build build
./build/tests/fuzz/libwspo_fuzz_frame -runs=100    # 短时试跑
# 或指定 corpus：./build/tests/fuzz/libwspo_fuzz_frame /path/to/corpus
```

不通过 CTest 运行，由用户手动执行，暂不纳入自动化 CI。

单元测试在覆盖各模块主路径与错误码的基础上，对部分边界与 errc 做了补充（如 frame 的 payload_too_large，handshake 的 invalid_key、invalid_http_response、missing_header，close 状态机的 close_already_sent / close_already_received），以便关键分支均有对应用例。

### 5.4 符合性测试与互操作（可选，非强制）

除“用本库测本库”的单元与回环测试外，需要与业界实现或标准行为对照。符合性相关内容统一放在 **examples** 下，不纳入默认构建或 CTest，避免强制依赖 Docker 或浏览器环境。

**Autobahn Testsuite**：业界常用的 WebSocket 协议符合性测试套件（RFC 6455，500+ 用例）。使用方式：

1. 构建并启动基于 libwspo 的 echo 服务：`examples/autobahn_echo_server`（默认端口 9001）。
2. 使用 Docker 运行 Autobahn 的 fuzzingclient，指向该服务，生成 HTML 报告。

示例（需先启动 `autobahn_echo_server`）：

```bash
# 终端 1：启动 echo 服务
./build/examples/autobahn_echo_server 9001

# 终端 2：运行 Autobahn（需 Docker，配置文件需指向 ws://127.0.0.1:9001）
docker run -it --rm --network host \
  -v "${PWD}/examples/autobahn:/config" \
  -v "${PWD}/reports:/reports" \
  crossbario/autobahn-testsuite \
  wstest -m fuzzingclient -s /config/fuzzingclient.json
```

报告生成在挂载的 `reports/` 目录下。仓库已在 `examples/autobahn/fuzzingclient.json` 提供示例配置，目标 URL 为 `ws://127.0.0.1:9001`。

**浏览器互操作**：用浏览器内置 WebSocket 作为“标准实现”参照。提供静态页 `examples/browser/index.html`，页面连接 `ws://127.0.0.1:9001`（可改），发送一条消息并校验回显。使用方式：

1. 启动 echo 服务（同上）或 `text_greeting server`（需指定端口 9001 或与页面中 URL 一致）。
2. 用浏览器打开 `examples/browser/index.html`（file:// 或通过任意 HTTP 服务提供），点击“Run test”，查看控制台或页面上的 pass/fail。

以上均不纳入 CI，由需要时手动执行。

---

## 六、与 I/O 库对接

libwspo 不依赖任何 I/O 库；与 ASIO、libuv、io_uring 等对接时，只需在“读到一段字节”的回调里调用 libwspo 的解析/序列化 API 即可。对“无自带 I/O”的用户，采用**文档 + 现有示例**的支持方式：本节提供 concepts 用法与异步风格示例，examples 下的 socket_util、text_greeting 等作为参考实现，不新增可选胶水 target（如 libwspo_examples_asio）、不引入 ASIO 等依赖，以保持项目简洁。

### 6.1 Concepts 用法示例

任何满足 `libwspo::sync_read_stream` 的类型均可用于“读一帧”的通用逻辑：即提供 `read_some(std::span<std::byte>)` 且返回 `libwspo::expected<std::size_t, libwspo::errc>`。例如包装 POSIX `recv` 的流：

```cpp
struct socket_stream {
    int fd;
    libwspo::expected<std::size_t, libwspo::errc> read_some(std::span<std::byte> buf) noexcept {
        auto n = recv(fd, buf.data(), buf.size(), 0);
        if (n < 0) return libwspo::unexpected(libwspo::errc::handshake_failed);
        return static_cast<std::size_t>(n);
    }
};
```

“读一帧”的模板函数可这样实现（伪代码）：先读至少 2 字节到 buffer，用 `parse_frame_header(span)` 得到 `bytes_consumed` 与 `header`；若返回 `errc::incomplete_data` 则再 `read_some` 补足 header 剩余部分后重试；得到完整 header 后按 `header.payload_length` 读 payload，若 `header.masked()` 则对 payload 调用 `apply_mask`。任何满足 `read_some(span) -> expected<size_t, errc>` 的 Stream 均可复用该模式，参见 [include/libwspo/concepts.hpp](include/libwspo/concepts.hpp) 中的 `sync_read_stream` 定义。

### 6.2 异步风格示例

在异步 I/O 回调中使用 libwspo 时，只需“拿到一块字节就喂给 parser”：

1. 在回调中拿到本次读到的 `std::span<std::byte> buf`。
2. 调用 `frame_parser::feed(buf)`，根据 `state()` 分支：
   - `need_more` → 继续发起读，下次回调再 `feed`；
   - `complete` → 用 `header()` 处理本帧（如根据 opcode 分发），然后 `parser.reset()`；
   - `error` → 用 `last_error()` 处理错误并重置 parser。
3. 不依赖具体事件循环库，只要“有数据就喂给 `frame_parser`”即可与任意异步 I/O 集成。

---

## 七、示例程序

示例既用于快速上手，也用于可选的符合性/互操作验证（Autobahn、浏览器）；均随 `LIBWSPO_BUILD_EXAMPLES=ON` 构建，无强制外部依赖。

### 7.1 共享工具层

`examples/socket_util.hpp` 提供跨平台 socket 封装：

- `wsa_init` — Windows WSAStartup/Cleanup RAII
- `sock_guard` — RAII socket 句柄
- `send_all()` / `recv_exact()` — 可靠收发
- `ws_send_frame()` / `ws_recv_frame()` — WebSocket 帧级收发
- `ws_client_handshake()` / `ws_server_handshake()` — 握手一行搞定
- `bind_listen()` / `tcp_connect()` — TCP 连接工具

### 7.2 text_greeting

客户端与服务端互发文本祝福消息，演示完整的 WebSocket 生命周期：握手 → 文本帧 → Close 握手。

支持三种运行模式：默认双线程单进程 / `server` / `client <port>`。

### 7.3 binary_transfer

使用 `message_splitter` 将大文件按 64 KB 分帧发送，接收端通过 `message_assembler` 重组，传输后自动校验完整性。

### 7.4 autobahn_echo_server

长驻 WebSocket echo 服务，用于 Autobahn Testsuite（fuzzingclient）或浏览器互操作测试。握手后对收到的 text/binary/continuation 帧回显，对 ping 回 pong，对 close 回 close 后断开。默认端口 9001。非强制构建，随 `LIBWSPO_BUILD_EXAMPLES=ON` 一起构建。

### 7.5 浏览器互操作页

`examples/browser/index.html`：静态页面，连接可配置的 WebSocket URL，发送测试消息并校验回显，用于验证与浏览器内置 WebSocket 的互通。需先启动本库的 echo 服务（如 autobahn_echo_server 或 text_greeting server）。

---

## 八、项目结构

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
│   └── fuzz/                    libFuzzer 入口（LIBWSPO_BUILD_FUZZING=ON 时构建）
└── examples/                    示例程序 + 工具头文件
    ├── socket_util.hpp          跨平台 socket 与 WebSocket 帧收发
    ├── text_greeting.cpp        binary_transfer.cpp  autobahn_echo_server.cpp
    └── browser/index.html       浏览器互操作测试页（可选）
```

---

## 九、关键技术决策

| 决策 | 选择 | 理由 |
|------|------|------|
| C++ 标准 | C++23 | `std::expected`、`std::byteswap`、`std::to_underlying`、`std::unreachable` |
| 错误处理 | `std::expected<T, errc>` | C++23 标准，无需自写 polyfill |
| I/O 分离 | 纯协议库 | 统一 I/O + 多协议时只做协议层，最大灵活性 |
| 帧头结构 | 16 字节定长 | 与 C 结构体零开销等价 |
| 热路径 | `inline` / 头文件内 | 消除函数调用开销 |
| 掩码算法 | 8-byte bulk XOR | 对自动向量化友好 |
| UTF-8 验证 | Höhrmann DFA | 业界最快的标量实现 |
| SHA-1 | 自实现 FIPS 180-4 | 避免 OpenSSL 依赖 |
| PMR | `frame_buffer` + `deflate_extension` | 嵌入式/游戏场景需要自定义分配器 |
| 测试框架 | Catch2 v3 | BDD 风格、CTest 集成、find_package 优先 |
| deflate | 条件编译 `LIBWSPO_HAS_DEFLATE` | zlib 为非必须依赖；当前集成方式保持即可 |
| 无 I/O 用户支持 | 文档 + 现有示例 | 不增加胶水 target 与 ASIO 等依赖，控制复杂度 |
| 符合性测试 | 放 examples、可选 | 不强制 Docker/浏览器，与单测/CTest 分离 |
