# libwspo 项目设计草案

> 本文档整理自开发对话全过程，记录用户提出的所有需求及最终采纳的技术方案。

---

## 一、用户需求总览

### 1.1 核心需求（首次提出）

用户要求构建一个 **完整的 WebSocket 协议库**，具体要求如下：

| 项目 | 要求 |
|------|------|
| 协议标准 | 完整实现 RFC 6455 WebSocket 协议 |
| 语言标准 | C++20 为最低要求，可选 C++23 增强 |
| 跨平台 | Windows、Linux、macOS |
| 构建系统 | CMake（含 CPack 打包和 CTest 测试） |
| 设计理念 | 轻量级、零开销、零拷贝 |
| 内存管理 | 支持 PMR（Polymorphic Memory Resource）分配器 |
| 类型安全 | 强类型枚举、编译期断言 |
| I/O 耦合 | 零 I/O 依赖——纯协议逻辑，不绑定任何传输层 |
| 测试框架 | Catch2 v3 |
| 压缩扩展 | permessage-deflate（RFC 7692），可选依赖 zlib |

### 1.2 审查完善需求（第二轮）

用户要求：**"每个步骤都完成了吗？请检查核对，并完善"**，触发了全面代码审计和缺陷修复流程。

### 1.3 示例程序需求（第三轮）

用户要求：**"添加 examples 文件夹，里面用最简单的 socket API 提供 client 和 server 两个用例"**：

- **用例一（text_greeting）**：演示客户端与服务端互发文本祝福消息
- **用例二（binary_transfer）**：演示客户端将自己的二进制程序（.exe）发送给服务端
- 要求功能完整但代码尽量简洁，能编译通过

### 1.4 文档需求（第四轮）

用户要求：**"将对话历史中我提的所有需求和你最终提的方案整理一个草案文件保存到项目目录中"**——即本文档。

---

## 二、命名演化

在设计阶段，库名经历了多轮讨论与迭代：

| 阶段 | 候选名 | 最终决定 |
|------|--------|---------|
| 初始 | `ws` | 太短，容易冲突 |
| 第二轮 | `libws` | 与现有项目混淆 |
| 第三轮 | `libwsock` | 与 Windows winsock 冲突 |
| **最终** | **`libwspo`** | **W**eb**S**ocket **P**rotocol **O**nly ✓ |

- **CMake target**: `libwspo::libwspo`
- **输出库名**: `wspo`（`libwspo.a` / `wspo.lib`）
- **命名空间**: `libwspo::`

---

## 三、架构设计方案

### 3.1 零开销设计原则

与 C11 等价结构进行了逐字节对比分析后确立的核心设计：

| 设计决策 | 说明 |
|---------|------|
| `frame_header` = 16 字节 | 与 C 结构体等价，`static_assert` 验证 |
| 热路径函数内联 | `parse_frame_header()`, `serialize_frame_header()`, `apply_mask()` 全部 `inline` |
| `std::span` 零拷贝 | 所有 API 使用 `span` 接受输入，不分配内存 |
| 枚举均为 1 字节 | `opcode : uint8_t`, `errc : uint8_t` |
| `parse_result` 平凡可拷贝 | `static_assert(std::is_trivially_copyable_v)` |

### 3.2 模块划分

```
include/libwspo/
├── fwd.hpp            前向声明
├── types.hpp          opcode, status_code, frame_flags, 常量
├── error.hpp          errc 枚举 + expected<T,E> polyfill
├── byte_order.hpp     大端序读写（inline）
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

### 3.3 `expected<T,E>` 策略

- 编译器若支持 `__cpp_lib_expected >= 202211L` → 直接 `using std::expected`
- 否则 → 自带完整 polyfill，含：
  - 受约束的平凡拷贝/移动/析构
  - `and_then()`, `transform()`, `value_or()` 单子操作
  - `unexpect_t` 就地构造

### 3.4 掩码实现

`apply_mask()` 采用三级处理策略：
1. **8 字节批量** XOR（`uint64_t`）— 主循环，对自动向量化友好
2. **4 字节块**（`uint32_t`）— 处理余下的 4-7 字节
3. **逐字节**  — 处理尾部 1-3 字节

---

## 四、构建系统方案

### 4.1 CMake 配置

```cmake
cmake_minimum_required(VERSION 3.21)
project(libwspo VERSION 0.1.0 LANGUAGES CXX)
```

| 选项 | 默认值 | 说明 |
|------|--------|------|
| `LIBWSPO_BUILD_TESTS` | `PROJECT_IS_TOP_LEVEL` | 构建测试 |
| `LIBWSPO_BUILD_EXAMPLES` | `PROJECT_IS_TOP_LEVEL` | 构建示例 |
| `LIBWSPO_ENABLE_DEFLATE` | `ON` | 启用 zlib 压缩扩展 |
| `BUILD_SHARED_LIBS` | `OFF` | 静态库/动态库 |

### 4.2 安装/导出

- `GNUInstallDirs` 标准路径
- `libwspoTargets.cmake` 导出文件
- `libwspoConfig.cmake.in` 模板（条件性 `find_dependency(ZLIB)`）
- CPack: TGZ + ZIP

---

## 五、测试方案

### 5.1 测试框架

- **Catch2 v3.7.1**（通过 `FetchContent` 获取）
- 关键技巧：在 `FetchContent` 之前设置 `CMAKE_CXX_STANDARD=20`，解决 MSVC 2019 下 `StringMaker<std::byte>` 链接问题

### 5.2 测试清单（108 个测试）

| 测试文件 | 覆盖模块 | 测试数 |
|----------|---------|--------|
| `test_frame.cpp` | 帧解析/序列化/状态机/64位载荷往返 | ~20 |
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
| `test_integration.cpp` | 本地 TCP 回环全流程（握手+帧+关闭） | ~2 |

### 5.3 构建命令

```bash
cmake -S . -B build -DLIBWSPO_BUILD_TESTS=ON -DLIBWSPO_ENABLE_DEFLATE=OFF
cmake --build build --config Debug
ctest --test-dir build --config Debug --output-on-failure
```

---

## 六、代码审计与修复

全面审计发现 24 个问题，按严重程度分类并全部修复：

### 6.1 BUG 修复（3 项）

| # | 文件 | 问题 | 修复 |
|---|------|------|------|
| 1 | `src/base64.cpp` | `base64_decode` 未验证第 3/4 位字符（`c`/`d`），无效字符静默通过 | 添加 `c == 255` / `d == 255` 检查 |
| 2 | `src/handshake.cpp` | `compute_accept_key` 中 `char concat[64+36]` 仍可被超长 key 溢出 | 限制 `key_len ≤ 24`，缓冲区缩至 `[24+36]` |
| 3 | `src/utf8.cpp` | 缺少 `#include <cstring>`，部分编译器报错 | 添加 include |

### 6.2 QUALITY 修复（7 项）

| # | 问题 | 修复 |
|---|------|------|
| 1 | `is_valid_close_code` 拒绝 IANA 注册的 1012-1014 | 移除该范围的过滤 |
| 2 | `for_each_token` 和 `trim()` 只处理空格，不处理 `\t`（HTTP OWS） | 添加 `\t` 支持 |
| 3 | `parse_extension_offers` 中未使用的 `idx` 变量 | 移除 |
| 4 | 扩展参数 `=` 两侧的 name/value 未 trim | 添加 trim 逻辑 |
| 5 | base64 错误使用 `errc::invalid_frame` | 新增 `errc::invalid_encoding` |
| 6 | `parse_client_request` 未验证 key 长度 | 添加 `key.size() != 24` 检查 |
| 7 | `build_*_string` 中无限重试循环 | 添加最大重试次数（20 次） |

### 6.3 MINOR 修复

- `.gitignore` 添加 `*.pdb`

### 6.4 新增测试（+10 个，总计 98→108）

- `test_buffer.cpp`（5 个测试）：`frame_buffer` 全面覆盖
- `test_base64.cpp` 新增 4 个无效字符测试
- `test_frame.cpp` 新增 64-bit 载荷往返测试

---

## 七、示例程序方案

### 7.1 共享工具层

[`examples/socket_util.hpp`](examples/socket_util.hpp) — 跨平台 socket 封装：

- `wsa_init` — Windows WSAStartup/Cleanup RAII
- `sock_guard` — RAII socket 句柄
- `send_all()` / `recv_exact()` — 可靠收发
- `ws_send_frame()` / `ws_recv_frame()` — WebSocket 帧级收发
- `ws_send_text()` / `ws_recv_text()` — 文本消息便捷接口
- `ws_client_handshake()` / `ws_server_handshake()` — 握手一行搞定
- `bind_listen()` / `tcp_connect()` — TCP 连接工具

### 7.2 示例一：文本祝福互发

[`examples/text_greeting.cpp`](examples/text_greeting.cpp)

```
[流程]
Client                          Server
  │──── WebSocket Handshake ────→│
  │──── "Hello! Best wishes" ───→│
  │←── "Happy New Year" ────────│
  │──── Close(1000, "bye") ─────→│
  │←── Close(echo) ─────────────│
```

- 支持三种运行模式：默认双线程单进程 / `server` / `client <port>`
- 客户端按 RFC 要求掩码，服务端不掩码
- 完整的 close 握手

### 7.3 示例二：二进制文件传输

[`examples/binary_transfer.cpp`](examples/binary_transfer.cpp)

```
[流程]
Client                          Server
  │──── WebSocket Handshake ────→│
  │──── Binary frames (64KB) ───→│  (message_splitter 分帧)
  │     ···多帧···               │  (message_assembler 重组)
  │←── "OK 381440 bytes" ───────│
  │──── Close ──────────────────→│
  │←── Close ───────────────────│
  └── verify: files match ──────┘
```

- 使用 `message_splitter` 将大文件按 64KB 分帧发送
- 使用 `message_assembler` 在接收端重组
- 传输结束后自动比对原始文件与接收文件，验证一致性
- 默认发送自身可执行文件，也可指定任意文件

---

## 八、最终项目结构

```
libwspo/
├── CMakeLists.txt              主构建文件
├── README.md                   项目说明
├── DESIGN.md                   本文档
├── LICENSE                     MIT 许可
├── .gitignore
├── cmake/
│   ├── CompilerWarnings.cmake  编译器警告配置
│   └── libwspoConfig.cmake.in  find_package 配置模板
├── include/
│   ├── libwspo.hpp              聚合头文件
│   └── libwspo/                 15 个模块头文件
│       ├── fwd.hpp
│       ├── types.hpp
│       ├── error.hpp
│       ├── byte_order.hpp
│       ├── frame.hpp
│       ├── masking.hpp
│       ├── utf8.hpp
│       ├── base64.hpp
│       ├── sha1.hpp
│       ├── handshake.hpp
│       ├── message.hpp
│       ├── close.hpp
│       ├── extensions.hpp
│       ├── buffer.hpp
│       └── concepts.hpp
├── src/                         7 个编译单元
│   ├── utf8.cpp
│   ├── base64.cpp
│   ├── sha1.cpp
│   ├── handshake.cpp
│   ├── message.cpp
│   ├── close.cpp
│   └── extensions.cpp
├── tests/                       12 个测试文件 (108 tests)
│   ├── CMakeLists.txt
│   ├── test_frame.cpp
│   ├── test_masking.cpp
│   ├── test_utf8.cpp
│   ├── test_handshake.cpp
│   ├── test_sha1.cpp
│   ├── test_base64.cpp
│   ├── test_message.cpp
│   ├── test_close.cpp
│   ├── test_byte_order.cpp
│   ├── test_buffer.cpp
│   ├── test_extensions.cpp
│   └── test_integration.cpp
└── examples/                    示例程序
    ├── CMakeLists.txt
    ├── socket_util.hpp
    ├── text_greeting.cpp
    └── binary_transfer.cpp
```

**统计**: 共 42 个源文件，108 个测试用例全部通过，2 个示例程序编译运行验证通过。

---

## 九、关键技术决策记录

| 决策 | 选择 | 理由 |
|------|------|------|
| C++ 标准 | C++20（最低） | `std::span`, `concepts`, `constexpr`, `std::byte` |
| expected 策略 | polyfill + 条件编译 | 兼容 MSVC 2019（无 `<expected>`） |
| I/O 分离 | 纯协议库 | "带你自己的传输层"，最大灵活性 |
| 帧头结构 | 16 字节定长 | 与 C 结构体零开销等价 |
| 热路径 | `inline`/头文件内 | 消除函数调用开销 |
| 掩码算法 | 8-byte bulk XOR | 自动向量化友好 |
| UTF-8 验证 | Höhrmann DFA | 业界最快的标量实现 |
| SHA-1 | 自实现 FIPS 180-4 | 避免 OpenSSL 依赖 |
| PMR | `frame_buffer` + `deflate_extension` | 嵌入式/游戏场景需要自定义分配 |
| 测试框架 | Catch2 v3 | 头文件友好、BDD 风格、CTest 集成 |
| deflate | 条件编译 `LIBWSPO_HAS_DEFLATE` | zlib 非必须依赖 |
