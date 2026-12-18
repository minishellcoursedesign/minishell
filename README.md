# minishell

用几百行 C 代码手工实现的迷你版 bash：在终端里运行一个能接收命令、启动程序、连接管道的小 shell。

本项目只保留 shell 最核心的机制，没有脚本语法、通配符展开、命令补全等完整功能，是一个 **“fork、exec、管道、重定向” 的综合大练习**。

## 核心流程（5 步循环）

1. **打印提示符（含当前路径）、读一行输入**（`getline` / `fgets`）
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
├── Makefile                  # 编译规则：gcc -Wall -Wextra -g -O2 -std=gnu11，生成 ./minishell，支持 make clean
├── .gitignore                # 忽略编译产物、编辑器与临时文件
├── README.md                 # 运行方式、支持语法、模块说明
├── project_info.md           # 项目设计文档（架构、数据结构、模块划分）
├── include/                  # 头文件：数据结构与函数声明
│   ├── banner.h              # 启动欢迎横幅与颜色宏
│   ├── shell.h               # 全局宏、结构体、模块接口汇总
│   ├── parser.h              # 命令解析接口
│   ├── executor.h            # 执行与进程管理接口
│   ├── builtins.h            # 内建命令接口
│   ├── redirect.h            # 重定向接口
│   ├── pipeline.h            # 管道接口
│   ├── line_editor.h         # 行编辑与历史记录接口
│   └── signal_env.h          # 信号与环境变量接口
├── src/                      # 源码实现
│   ├── main.c                # 程序入口、初始化、启动主循环
│   ├── banner.c              # 交互模式启动欢迎横幅
│   ├── shell_loop.c          # REPL 主循环：提示符 → 读行 → 分发 → 回收
│   ├── parser.c              # 分词、argv 构建、识别管道 / 重定向
│   ├── executor.c            # 外部命令 fork+execvp、命令分发
│   ├── builtins.c            # cd / exit / export / env 等内建命令
│   ├── redirect.c            # < / > / >> 与 dup2、fd 管理
│   ├── pipeline.c            # 单级 / 多级 pipe 创建与连接
│   ├── line_editor.c         # 方向键行编辑、光标移动、历史记录
│   ├── signal_env.c          # SIGINT / SIGCHLD 处理、环境变量操作
│   └── utils.c               # 错误处理、内存释放、辅助函数
└── tests/                    # 测试脚本与用例
    ├── run_tests.sh
    └── cases.txt
```

## 模块划分

### 1. 初始化模块（`main.c`）

在 `main()` 中调用 `init_shell()` 完成启动准备，打印欢迎横幅后进入 REPL 主循环。

- `init_shell()`：调用 `install_signal_handlers()` 与 `init_env()`
- `print_banner()`：交互模式下打印欢迎横幅（非交互输入时跳过）

### 2. 主循环模块（`shell_loop.c`）

- `build_prompt()`：生成 `minishell 当前路径> ` 形式的提示符
  - 当前目录位于 `HOME` 下时用 `~` 缩写（如 `minishell ~/Desktop> `）
  - 不在 `HOME` 下时显示绝对路径（如 `minishell /tmp> `）
  - 每次循环重新读取 `getcwd()`，`cd` 后提示符立即更新
- `format_prompt_path()`：负责上述路径缩写逻辑
- `trim_and_skip_empty()`：去除首尾空白、跳过空行
- `dispatch_line()`：解析并执行，更新 `g_last_status`（语法错误为 2）

### 2.1 行编辑与历史记录模块（`line_editor.c`）

- `read_input_line()`：交互模式下接管终端逐键读取；非交互输入退化为 `getline`
  - 关闭 `ICANON / ECHO / ISIG / IEXTEN`，逐字节读取按键，返回前恢复终端属性
  - **↑ / ↓**：在当前行填入上一条 / 下一条历史命令；没有下一条历史时不填充
  - **← / →**：在当前行内左右移动光标；字符插入、Backspace / Delete 均在光标处操作
  - 额外支持 Home / End、`Ctrl+A`（行首）、`Ctrl+E`（行尾）、`Ctrl+U / Ctrl+K`（删前后段）、`Ctrl+C`（丢弃当前行）、`Ctrl+D`（空行退出）
  - 重绘整行（`\r` + 提示符 + 内容 + `\x1b[K` + 光标回移）
- `history_add()`：把执行过的命令加入当前会话历史（去连续重复、上限 100 条）
- `history_load_bash()`：启动时读取 `~/.bash_history`（跳过注释 / 时间戳行，保留最近 100 条）
- `history_clear()`：清空历史记录

### 3. 解析模块（`parser.c`）

- `tokenize()`：按空白、引号（`'...'` / `"..."`）、反斜杠转义与元字符切分，`#` 开头的词视为注释
- `parse_pipeline()`：按 `|` 把 token 序列拆成多个命令段
- `parse_command()`：识别 `<`、`>`、`>>` 与文件名，其余 token 构建 `argv`
- `parse_line()`：对外入口，返回 `struct pipeline`
- `free_pipeline()` / `free_command()`：释放解析结果

### 4. 命令分发模块（`executor.c`）

- `execute_pipeline()`：单条命令时区分内建 / 外部命令，多段时交给 `run_pipeline()`
- `is_builtin()`：判断是否为内建命令
- `run_builtin()`：执行内建命令（`run_builtin_command()` 支持为父进程内建命令临时应用并恢复重定向）
- `run_external()`：`fork` → 子进程恢复信号默认行为并通过 `setup_redirections()` 接好重定向 → `execvp()`；父进程 `waitpid` 回收
- `status_to_code()`：把 `waitpid` 的 status 转为退出码（被信号终止则为 `128 + 信号`）

### 5. 管道模块（`pipeline.c`）

- `create_pipes()`：`pipe()` 创建 `n-1` 个管道
- `connect_adjacent_pipes()`：子进程用 `dup2` 连接相邻管道并关闭全部管道 fd
- `close_unused_fds_in_child()`：防止管道卡死的关键步骤
- `close_all_pipe_fds_in_parent()`：父进程关闭所有管道端
- `wait_pipeline_children()`：回收所有子进程，返回最后一个子进程的退出码
- `run_pipeline()`：为每段命令 `fork` 子进程；子进程也可执行内建命令（在子进程中运行，不影响父 shell 状态）

### 6. 重定向模块（`redirect.c`）

- `open_input_file()`：`O_RDONLY` 打开输入文件
- `open_output_file()`：`O_WRONLY|O_CREAT|O_TRUNC` / `O_APPEND` 打开输出文件
- `dup2_redirect()`：`dup2(fd, STDIN_FILENO / STDOUT_FILENO)`
- `close_redirect_fd()`：关闭临时 fd
- `setup_redirections()`：依次应用一条命令的全部重定向

### 7. 信号与环境变量模块（`signal_env.c`）

- `install_signal_handlers()`：父进程忽略 `SIGINT` / `SIGQUIT`，`Ctrl+C` 只终止子进程
- `restore_signal_default()`：子进程 `fork` 后恢复默认信号行为
- `init_env()`：设置 `SHELL`（指向 `/proc/self/exe`）与 `PWD`
- `env_get() / env_set() / env_unset()`：环境变量增删查
- `sigint_handler()` / `sigchld_handler_optional()`：预留扩展接口，当前未启用

### 8. 工具与清理模块（`utils.c`）

- `safe_malloc()` / `safe_realloc()` / `xstrdup()`：带错误检查的内存分配
- `print_error()`：统一错误输出
- `free_token_array()`：释放分词结果
- `shell_cleanup()`：退出前刷新输出缓冲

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
| 行编辑 | 方向键移动光标 / 插入 / 删除 | `←`、`→`、Backspace |
| 历史记录 | `↑` 上一条、`↓` 下一条（无下一条不填充）；会读取 `~/.bash_history` | 运行过 `ls` 后按 `↑` |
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
gcc -Wall -Wextra -g -O2 -std=gnu11 -Iinclude src/*.c -o minishell
```

### 运行示例

```text
$ ./minishell
minishell ~/Desktop> ls -l
minishell ~/Desktop> echo hello world
minishell ~/Desktop> pwd
minishell ~/Desktop> cd /tmp
minishell /tmp> cat a.txt | grep foo | wc -l
minishell /tmp> echo hello > out.txt
minishell /tmp> wc -l < out.txt
minishell /tmp> exit
```

> 提示符会随 `cd` 即时更新：位于 `HOME` 之下时显示为 `minishell ~/相对路径> `，否则显示 `minishell 绝对路径> `。通过管道 / 重定向把命令喂给 minishell 时不打印提示符，便于脚本化测试。
>
> 交互模式下可直接用方向键编辑：`↑/↓` 翻阅历史命令（启动时会加载 `~/.bash_history`，也会记录本次会话执行过的命令），`←/→` 移动光标，Enter 执行当前行。

## 运行时执行流程

```text
[启动 ./minishell]
   │
   ├─→ print_banner()（仅交互模式）
   ├─→ init_shell()
   │      └─ install_signal_handlers() + init_env()
   │
   └─→ while (1)  REPL 主循环
          │
          ├─ 1. build_prompt() + read_input_line()（行编辑 / 历史记录，自动打印提示符）
          │      └─ 空行 / Ctrl+D → 继续或 exit
          │
          ├─ 2. parse_line() → tokenize() → parse_pipeline() → parse_command()
          │      └─ 得到 cmds[0..n-1] 及各自的重定向信息
          │
          ├─ 3. execute_pipeline()
          │      ├─ 有管道 → run_pipeline()
          │      │    └─ create_pipes() → 每段 fork
          │      │         → child: connect_adjacent_pipes() + setup_redirections() → 内建 / execvp
          │      │         → parent: close_all_pipe_fds_in_parent() + wait_pipeline_children()
          │      └─ 无管道：
          │           ├─ 内建命令 → run_builtin()（父进程，重定向临时生效）
          │           └─ 外部命令 → run_external()：fork → child: setup_redirections() + execvp；parent: waitpid
          │
          └─ 4. 更新 $? 退出码，回到提示符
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
- 没有命令补全；历史记录仅支持方向键翻阅（读取 `~/.bash_history` + 会话内记录），不会写回 `~/.bash_history`
- 不支持通配符、命令替换、算术展开
- 不支持后台执行 `&` 与作业控制
- 内建命令集合最小化：`cd`、`exit`、`export`、`unset`、`env`

## 当前开发进度

**全部模块已实现，可直接编译运行：**

- `project_info.md`：完整设计文档（架构、数据结构、关键流程、踩坑点、扩展方向）
- `include/*.h`、`src/*.c`：所有模块均已实现，`make` 无警告编译通过
- `Makefile`：支持 `make` / `make run` / `make test` / `make clean`（`-Wall -Wextra -g -O2 -std=gnu11` 零警告）
- `tests/cases.txt`、`tests/run_tests.sh`：16 条自动化用例，执行 `make test` 或 `bash tests/run_tests.sh` 即可运行（Ubuntu 实测：编译 0 warning，16/16 通过）
- 提示符已支持当前路径：`minishell ~/Desktop> ` / `minishell /tmp> `，`cd` 后即时更新；非交互输入时不打印提示符
- 行编辑与历史记录：`↑/↓` 翻阅历史（加载 `~/.bash_history` + 会话历史）、`←/→` 移动光标，支持 Backspace / Delete 与行内插入
- 工程规范：`.gitignore` 忽略编译产物；`-Wextra` 下保持零警告

### 快速验证

```bash
make            # 编译，生成 ./minishell
make test       # 运行自动化测试
./minishell      # 交互式使用
```
