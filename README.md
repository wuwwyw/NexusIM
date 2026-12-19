# NexusIM

NexusIM 是一个用 C++17 编写的即时通信后端。各子服务通过自研的 NexusRPC 调用彼此，使用 Protobuf 定义消息，通过 etcd 注册和发现服务实例。

目前可以独立运行**文件服务**和**语音识别服务**。用户模块已实现用户名注册、登录和搜索索引同步，尚未接入独立的服务启动目标。建议先用文件服务验证从服务发现到 RPC 请求、文件落盘和内容回读的完整流程。

## 实现进度

| 模块 | 已实现 | 入口或测试 |
| --- | --- | --- |
| [NexusRPC](Chat_sys/Code/Server/common/NexusRPC) | TCP 分帧、多 Reactor、工作线程池、连接复用、调用超时、etcd 租约与 Watch | 随子服务构建，另有可选的 Echo 示例 |
| [文件服务](Chat_sys/Code/Server/file) | 单文件与批量上传、下载，文件 ID 校验，批量写入失败时清理本次已写入的文件 | `File_Server`、`File_test` |
| [语音识别](Chat_sys/Code/Server/speech) | 接收 PCM 音频，调用百度短语音识别，返回识别文本 | `Speech_Server`、`Speech_test` |
| [用户服务](Chat_sys/Code/Server/user) | 用户名注册与登录、密码哈希、Redis 会话、MySQL 到 Elasticsearch 的后台同步 | `UserTable_test`、`ESUser_test` 分别测试数据访问和搜索 |
| [其他业务协议](Chat_sys/Code/Server/proto) | 好友、会话、消息、转发和通知的 Protobuf 定义 | 网关、好友及消息服务尚未接入主构建 |

## 一次 RPC 调用

```mermaid
flowchart TD
    Client["调用方 Rpc_user"] -->|"查询实例并订阅变更"| Registry["etcd"]
    Server["服务端 Rpc_server"] -->|"注册实例并续租"| Registry
    Client -->|"选择实例，复用 TCP 连接"| Server
    Server -->|"accept 后通过 eventfd 分发"| Loop["Reactor · epoll"]
    Loop -->|"收齐 RPC 帧"| Worker["工作线程池"]
    Worker -->|"按 service 和 method 分派"| Handler["业务处理函数"]
    Handler -->|"返回序列化响应"| Loop
    Loop -->|"写回响应"| Client
```

- [传输协议](Chat_sys/Code/Server/common/NexusRPC/NexusRPC/Rpc_protocol.hpp)使用 16 字节帧头，依次保存魔数、版本、消息类型、正文长度和请求 ID。当前帧正文上限为 **1 MiB**，包含 RPC 封装和业务消息。批量上传时所有文件共享这个上限。
- [RPC 消息](Chat_sys/Code/Server/common/NexusRPC/NexusRPC/proto/rpc.proto)中的 `payload` 承载业务 Protobuf。调用方先检查 RPC 调用结果和 `status`，再反序列化业务响应并检查 `success`。
- 服务端默认有 4 个 Reactor 和 10 个工作线程。客户端维护本地实例表，按服务名选择实例，业务数据直接通过 TCP 传输。

## 构建

开发环境为 Ubuntu 22.04（WSL 2）、GCC 11、CMake 3.22。以下命令均从仓库根目录执行。

| 用途 | 依赖 |
| --- | --- |
| 工程配置与公共库 | CMake 3.16+、C++17 编译器、Threads、Protobuf 和 `protoc`、spdlog、gflags、etcd-cpp-api、OpenSSL、CPR、nlohmann/json |
| 文件与语音服务 | Boost.UUID、运行中的 etcd。语音服务还需要百度语音识别凭据和网络访问 |
| 用户数据测试 | MySQL 8、ODB 编译器、libodb、libodb-mysql。当前使用 ODB 2.6.0 |
| 用户服务及组件示例 | Redis、redis++、Elasticsearch 与 IK 分词插件、阿里云短信 SDK、RabbitMQ、AMQP-CPP 和 libev，按实际模块启用 |

[ODB 构建脚本](Chat_sys/Code/Server/odb/CMakeLists.txt)使用 `/usr/local/bin/odb` 和 `/usr/local/lib` 下的 `libodb.so`、`libodb-mysql.so`。安装在其他目录时需调整这些路径。项目在配置阶段查找公共依赖，即使只编译文件服务也需满足顶层 CMake 的 `find_package` 检查。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target File_Server File_test -j4
```

构建所有已启用目标可执行 `cmake --build build -j4`。可执行文件在 `build/bin/`，共享库在 `build/lib/`。Protobuf 和 ODB 代码由 CMake 生成。

## 运行文件上传与下载示例

默认使用本机 etcd，文件存储目录为 `./storage`。本例无需 MySQL、Elasticsearch 或云服务密钥。

**终端一**　如果本机还没有运行 etcd，可启动一个开发实例。

```bash
etcd --data-dir ./nexusim.etcd
```

**终端二**　启动文件服务，默认监听 `127.0.0.1:19092`。

```bash
./build/bin/File_Server
```

**终端三**　运行客户端测试。

```bash
./build/bin/File_test
```

测试会执行单文件上传和下载，再批量上传文本、包含空字节的二进制数据和空文件。批量下载按文件 ID 核对内容。测试上传的文件会保留在存储目录中。

## 本地配置

从[配置模板](.env.example)创建根目录下的 `.env`。已有配置时保留原文件。

```bash
cp -n .env.example .env
chmod 600 .env
```

[Config.hpp](Chat_sys/Code/Server/common/Config.hpp) 在进程启动时读取配置，优先级为**环境变量 → 本地配置文件 → 代码默认值**。每行按 `KEY=value` 填写，无需引号或 `export`。以 `#` 开头的整行是注释。修改配置后重启进程即可。

| 模块 | 配置项 |
| --- | --- |
| 服务发现与存储 | `NEXUSIM_ETCD_URL` 默认指向 `http://127.0.0.1:2379`，`NEXUSIM_STORAGE_PATH` 指定文件目录 |
| MySQL | `NEXUSIM_DB_HOST`、`NEXUSIM_DB_NAME`、`NEXUSIM_DB_USER`、`NEXUSIM_DB_PASSWORD` |
| Elasticsearch | `NEXUSIM_ES_URL`、`NEXUSIM_ES_USER`、`NEXUSIM_ES_PASSWORD`、`NEXUSIM_ES_CA_FILE` |
| 百度语音 | `NEXUSIM_ASR_KEY`、`NEXUSIM_ASR_SECRET` |
| 其他组件 | Redis、RabbitMQ 和短信示例的配置项见模板。短信示例会向配置的号码发送真实短信 |

CMake 目标默认读取构建时指定的仓库根目录下的 `.env`。手动编译的示例默认读取当前工作目录下的 `.env`。部署到其他位置可通过 `NEXUSIM_ENV_FILE` 指定文件路径。

```bash
NEXUSIM_ENV_FILE=/etc/nexusim/server.env ./build/bin/File_Server
```

只提交空白凭据模板。请将实际配置、证书、测试录音及旧版本的可执行文件留在本地。若从旧版硬编码配置迁移，请重新构建，旧二进制文件仍可能包含凭据。

### 提交前检查

暂存准备提交的文件后，在仓库根目录运行以下命令。

```bash
python3 tools/check_staged.py
```

脚本使用 Python 3 标准库和 Git，只读检查索引中的文件。它会报告被强制加入的忽略文件、与本地凭据值匹配的内容、填入凭据的配置模板和常见私钥标记。检查失败时只显示文件名，退出码为非零。它不检查历史提交，也无法识别所有形式的凭据。

## 其他测试

### 语音识别

配置百度语音凭据并启动 etcd。准备一段可用于测试的短音频，格式为 16 kHz、单声道、16 位小端 PCM。测试客户端固定读取 `Chat_sys/tools/16k.pcm`，服务端会将音频发送给百度识别。

```bash
cmake --build build --target Speech_Server Speech_test -j4
mkdir -p Chat_sys/tools
# 已有符合要求的 PCM 文件时直接放到上述路径即可
ffmpeg -i input.wav -ar 16000 -ac 1 -f s16le Chat_sys/tools/16k.pcm
./build/bin/Speech_Server
```

在另一终端执行 `./build/bin/Speech_test`。服务默认监听 `127.0.0.1:19091`。

### 用户数据与搜索

```bash
cmake --build build --target UserTable_test ESUser_test -j4
```

- **MySQL**　准备独立测试库，按 [user.hxx](Chat_sys/Code/Server/odb/user.hxx) 建立含 `es_synced` 字段的用户表。生成的建表脚本位于 `build/Chat_sys/Code/Server/odb/user_odb/user.sql`。**该脚本含删表语句**，执行前先核对目标库和 SQL，仅用于可重建的测试环境。运行 `./build/bin/UserTable_test` 检查插入、唯一约束、查询和更新，结束时清理本次插入的记录。
- **Elasticsearch**　安装与 ES 版本匹配的 IK 插件，填写 HTTPS 地址、账号、密码及 CA 证书路径。运行 `./build/bin/ESUser_test`，测试会创建随机临时索引，验证中文检索、精确匹配、排除用户、局部更新和覆盖写入，最后删除该索引。重复写入的 HTTP 409 和清理后查询的 HTTP 404 是预期用例。

## 用户服务的数据流

[UserServer](Chat_sys/Code/Server/user/src/User_Server.hpp) 在注册时将用户资料和加盐的密码哈希写入 MySQL。后台线程按主键分批读取尚未同步的用户，用业务用户 ID 覆盖写入 Elasticsearch，成功后标记 `es_synced`。搜索文档只包含用户 ID、昵称、手机号、签名和头像文件 ID，因此新用户从注册到可被搜索之间可能有短暂延迟。

登录时校验密码，通过 Redis Lua 脚本检查并创建会话映射与登录标记。当前会话有效期为 7 天。用户名注册与登录已有处理函数，短信验证、手机号注册登录和资料管理接口仍在开发中。
# NexusIM
