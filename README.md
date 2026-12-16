# minishell

用几百行 C 代码手工实现的迷你版 bash：在终端里运行一个能接收命令、启动程序、连接管道的小 shell。

本项目只保留 shell 最核心的机制，没有脚本语法、通配符展开、命令补全等完整功能，是一个 **“fork、exec、管道、重定向” 的综合大练习**。

## 核心流程（5 步循环）

1. **打印提示符、读一行输入**（`getline` / `fgets`）
2. **拆分命令 → `argv[]`**（分词、识别管道与重定向）
3. **内建命令（`cd` / `exit` / `export` / `unset` / `env`）自己处理，其余 `fork` + `execvp` 起来**
4. **有管道 / 重定向就用 `pipe` / `dup2` 接好**
5. **`waitpid` 等子进程结束，回到第 1 步**

## 绑定的课内知识点

| 模块 | 对应知识点 | 关键系统调用 |
| --- | --- | --- |
| `executor.c` | 进程创建与回收 | `fork`, `execvp`, `waitpid` |
| `pipeline.c` | 管道通信、fd 关闭 | `pipe`, `dup2`, `close` |
| `redirect.c` | 文件描述符与重定向 | `open`, `dup2`, `close` |
| `signal_env.c` | 信号处理、环境变量 | `sigaction/signal`, `getenv/setenv` |
| `shell_loop.c` | 交互式控制流 | `getline`, `write/printf` |

## 开发与运行环境

- 系统：Ubuntu 24.04（或 WSL2 下的 Ubuntu）
- 编译器：`gcc`
- 构建工具：`make`
- 终端：支持 POSIX 的 shell

## 目录结构

```text
minishell/
├── Makefile                  # 编译规则：gcc -Wall -g，生成 ./minishell，支持 make clean
├── README.md                 # 运行方式、支持语法、模块说明
├── project_info.md           # 项目设计文档（架构、数据结构、模块划分）
├── include/                  # 头文件：数据结构与函数声明
│   ├── shell.h               # 全局宏、结构体、模块接口汇总
│   ├── parser.h              # 命令解析接口
│   ├── executor.h            # 执行与进程管理接口
│   ├── builtins.h            # 内建命令接口
│   ├── redirect.h            # 重定向接口
│   ├── pipeline.h            # 管道接口
│   └── signal_env.h          # 信号与环境变量接口
├── src/                      # 源码实现
│   ├── main.c                # 程序入口、初始化、启动主循环
│   ├── shell_loop.c          # REPL 主循环：提示符 → 读行 → 分发 → 回收
│   ├── parser.c              # 分词、argv 构建、识别管道 / 重定向
│   ├── executor.c            # 外部命令 fork+execvp、命令分发
│   ├── builtins.c            # cd / exit / export / env 等内建命令
│   ├── redirect.c            # < / > / >> 与 dup2、fd 管理
│   ├── pipeline.c            # 单级 / 多级 pipe 创建与连接
│   ├── signal_env.c          # SIGINT / SIGCHLD 处理、环境变量操作
│   └── utils.c               # 错误处理、内存释放、辅助函数
└── tests/                    # 测试脚本与用例
    ├── run_tests.sh
    └── cases.txt
```

## 模块划分

### 1. 初始化模块（`main.c`）

在 `main()` 中调用 `init_shell()` 完成启动准备，然后进入 REPL 主循环。

- `install_signal_handlers()`：安装 `SIGINT`、`SIGCHLD` 处理
- `init_env()`：继承 / 维护环境变量
- `ignore_sigquit_optional()`：可选，屏蔽 `Ctrl+\` 等信号

### 2. 主循环模块（`shell_loop.c`）

- `print_prompt()`：打印提示符（可含用户 / PWD 信息）
- `read_input_line()`：读取一行输入
- `trim_and_skip_empty()`：去除首尾空白、跳过空行
- `dispatch_line()`：解析并执行，处理返回值

### 3. 解析模块（`parser.c`）

- `tokenize()`：按空格、引号、元字符切分
- `parse_pipeline()`：按 `|` 拆成多个命令段
- `parse_redirections()`：识别 `<`、`>`、`>>` 并提取文件名
- `build_argv()`：构建 `char *argv[]`
- `free_command()`：释放解析结果

### 4. 命令分发模块（`executor.c`）

- `is_builtin(cmd)`：判断是否为内建命令
- `run_builtin()`：在父进程中直接执行内建命令
- `run_external()`：
  - `fork_process()`：`fork()` 创建子进程
  - `child_exec()`：`setup_redirections()` → `connect_pipeline_fd()` → `restore_signal_default()` → `execvp()/execve()`
  - `parent_wait()`：`waitpid` 回收子进程

### 5. 管道模块（`pipeline.c`）

- `create_pipes()`：`pipe()` 创建 `n-1` 个管道
- `launch_pipeline_children()`：为每个命令段 `fork` 一个子进程
- `connect_adjacent_pipes()`：`dup2` 连接 stdin/stdout 并关闭多余端
- `close_unused_fds_in_child()`：防止管道卡死的关键步骤
- `close_all_pipe_fds_in_parent()`：父进程关闭所有管道端
- `wait_pipeline_children()`：回收所有子进程

### 6. 重定向模块（`redirect.c`）

- `open_input_file()`：`O_RDONLY` 打开输入文件
- `open_output_file()`：`O_WRONLY|O_CREAT|O_TRUNC` / `O_APPEND` 打开输出文件
- `dup2_redirect()`：`dup2(fd, STDIN_FILENO / STDOUT_FILENO)`
- `close_redirect_fd()`：关闭临时 fd

### 7. 信号与进程回收模块（`signal_env.c`）

- `sigint_handler()`：父进程忽略 / 提示；子进程恢复默认终止行为
- `sigchld_handler_optional()`：异步回收或标记子进程状态
- `wait_all_children()`：`waitpid(-1, ..., WNOHANG/0)` 回收子进程
- `env_get() / env_set() / env_unset()`：环境变量增删查

### 8. 工具与清理模块（`utils.c`）

- `safe_malloc()` / `xstrdup()`：带错误检查的内存分配
- `print_error()`：统一错误输出（`perror` / 自定义信息）
- `free_token_array()`：释放分词结果
- `shell_cleanup()`：退出前释放资源

## 核心数据结构

```c
struct redir {
    int type;          // REDIR_IN / REDIR_OUT / REDIR_APPEND
    char *filename;
};

struct command {
    char **argv;       // execvp 参数
    int argc;
    struct redir redirs[MAX_REDIRS];
    int redir_count;
};

struct pipeline {
    struct command cmds[MAX_CMDS];
    int cmd_count;     // 1 表示无管道；>1 表示多级管道
};
```

## 支持的语法

| 语法 | 说明 | 示例 |
| --- | --- | --- |
| 简单命令 | `argv` 以空格分隔，支持双引号 / 单引号 | `ls -l` |
| 输入重定向 | `< file` | `wc -l < input.txt` |
| 输出重定向 | `> file`、`>> file` | `echo hi > out.txt`、`echo hi >> out.txt` |
| 管道 | 单级 / 多级 `cmd1 \| cmd2 \| cmd3` | `cat a.txt \| grep foo \| wc -l` |
| 管道 + 重定向 | 每段命令可各自带重定向 | `grep foo < a.txt \| sort > b.txt` |
| 内建命令 | `cd`、`exit`、`export`、`unset`、`env` | `cd ..`、`export FOO=bar` |
| 空行 / 空白 | 忽略并重新显示提示符 | 直接回车 |
| `Ctrl+D` | EOF，退出 shell | — |

> 暂不支持：`&&` / `||` / `;` / `&`（后台）、变量展开 `$VAR`、通配符 `*`、命令替换、重定向的 `2>`、脚本文件执行、Tab 补全等。

## 构建与运行

```bash
# 克隆仓库
git clone https://github.com/minishellcoursedesign/minishell.git
cd minishell

# 编译（生成 ./minishell）
make

# 运行
./minishell

# 清理构建产物
make clean
```

需要其他构建方式时，也可以直接调用 `gcc`（以实际 `Makefile` 为准）：

```bash
gcc -Wall -g -Iinclude src/*.c -o minishell
```

### 运行示例

```text
$ ./minishell
minishell> ls -l
minishell> echo hello world
minishell> pwd
minishell> cd /tmp
minishell> cat a.txt | grep foo | wc -l
minishell> echo hello > out.txt
minishell> wc -l < out.txt
minishell> exit
```

## 运行时执行流程

```text
[启动 ./minishell]
   │
   ├─→ init_shell()
   │      └─ install_signal_handlers()
   │
   └─→ while (1)  REPL 主循环
          │
          ├─ 1. print_prompt() + read_input_line()
          │      └─ 空行 / Ctrl+D → 继续或 exit
          │
          ├─ 2. parse_pipeline() + parse_redirections() + build_argv()
          │      └─ 得到 cmd_seg[0..n-1] 及重定向信息
          │
          ├─ 3. 是否含管道？
          │      ├─ 否：
          │      │    ├─ is_builtin ? → run_builtin()（父进程）
          │      │    └─ 外部命令   ? → fork → child: dup2 + execvp / parent: waitpid
          │      │
          │      └─ 是：
          │           └─ create_pipes()
          │              → for each segment: fork
          │                  → child: connect_pipeline_fd + setup_redirections + execvp
          │              → parent: close_all_pipe_fds_in_parent()
          │              → wait_pipeline_children()
          │
          └─ 4. 处理错误 / 退出码，回到提示符
```

## 测试

测试脚本与用例位于 `tests/` 目录：

```bash
cd tests
bash run_tests.sh
```

`tests/cases.txt` 中记录测试用例，`run_tests.sh` 负责批量运行并比对结果。

## 与 bash 的差别

本项目只保留核心机制，不追求与 bash 兼容：

- 没有脚本语法（if / for / while / 函数 / 变量赋值语法）
- 没有命令补全、历史记录（可后续扩展）
- 不支持通配符、命令替换、算术展开
- 不支持后台执行 `&` 与作业控制
- 内建命令集合最小化：`cd`、`exit`、`export`、`unset`、`env`

## 当前开发进度

**全部模块已实现，可直接编译运行：**

- `project_info.md`：完整设计文档（架构、数据结构、关键流程、踩坑点、扩展方向）
- `include/*.h`、`src/*.c`：所有模块均已实现，`make` 无警告编译通过
- `Makefile`：支持 `make` / `make run` / `make test` / `make clean`
- `tests/cases.txt`、`tests/run_tests.sh`：16 条自动化用例，执行 `make test` 或 `bash tests/run_tests.sh` 即可运行（Ubuntu 实测：编译 0 warning，16/16 通过）

### 快速验证

```bash
make            # 编译，生成 ./minishell
make test       # 运行自动化测试
./minishell      # 交互式使用
```
