# minishell 项目设计文档

## 1. 项目概述

minishell 是一个用 C 语言实现的迷你命令解释器（简化版 bash），运行在 Linux 终端中。
它只保留 shell 最核心的机制：**读入命令 → 解析 → fork/exec 执行 → 等待回收**，
并支持管道、输入输出重定向、少量内建命令和基本信号处理。

目标是对“进程管理、进程通信、文件 I/O、信号”这几部分操作系统知识做一次完整串练。

## 2. 功能范围

### 已实现

| 类别 | 内容 |
| --- | --- |
| 简单命令 | 以空白分隔的 argv，支持单引号、双引号、反斜杠转义 |
| 管道 | 任意多级 `cmd1 \| cmd2 \| cmd3 ...`（上限 MAX_CMDS=32） |
| 重定向 | 输入 `<`、输出 `>`、追加 `>>`，可出现在任意命令段，支持词与符号相连（`>out.txt`） |
| 内建命令 | `cd`（含 `cd -`）、`exit`、`export`、`unset`、`env` |
| 信号处理 | 父进程忽略 SIGINT/SIGQUIT，子进程恢复默认；Ctrl+D 退出 |
| 注释 | 词首 `#` 到行尾视为注释 |
| 交互提示 | 终端下打印 `minishell 当前路径> `（`HOME` 下显示为 `~`），管道输入时不打印提示符 |
| 行编辑与历史 | 交互模式下方向键 `↑/↓` 翻阅历史、`←/→` 移动光标；读取 `~/.bash_history` 并记录本次会话命令 |

### 不支持（与 bash 的差异）

`&&` `||` `;` `&` 后台、变量展开 `$VAR`、通配符、命令替换、`2>` 重定向、脚本语法、Tab 补全；历史记录不写回 `~/.bash_history`。

## 3. 总体架构

```text
main.c
  └─ init_shell()            （signal_env.c）
  └─ shell_loop()            （shell_loop.c）
        ├─ build_prompt()           （提示符含当前路径）
        ├─ read_input_line()        （line_editor.c：交互模式逐键编辑 / 非交互 getline）
        │     ├─ 历史：~/.bash_history + 会话记录（↑/↓、←/→）
        │     └─ 终端 termios 进入/退出编辑模式
        ├─ trim_and_skip_empty()
        └─ dispatch_line()
              ├─ parse_line()        （parser.c）
              │     ├─ tokenize()
              │     ├─ parse_pipeline()
              │     ├─ parse_command()
              │     └─ free_token_array()（utils.c）
              └─ execute_pipeline()  （executor.c）
                    ├─ 内建命令 ──> run_builtin()（builtins.c，可临时套重定向）
                    ├─ 单条外部命令 ──> fork + setup_redirections() + execvp + waitpid
                    └─ 多段流水线 ──> run_pipeline()（pipeline.c）
                                        ├─ create_pipes()
                                        ├─ fork × n
                                        │    └─ connect_adjacent_pipes()
                                        │       + setup_redirections() + execvp()
                                        ├─ close_all_pipe_fds_in_parent()
                                        └─ wait_pipeline_children()
```

## 4. 核心数据结构

```c
struct redir {
    int type;              /* REDIR_IN / REDIR_OUT / REDIR_APPEND */
    char *filename;
};

struct command {
    char **argv;           /* execvp 参数数组，argv[argc] == NULL */
    int argc;
    struct redir redirs[MAX_REDIRS];
    int redir_count;
};

struct pipeline {
    struct command cmds[MAX_CMDS];
    int cmd_count;         /* 1 表示无管道，>1 表示多级管道 */
};
```

所有权约定：

- `parse_line()` 成功后，pipeline 内部所有字符串都由解析器分配，调用方用 `free_pipeline()` 统一释放；
- `parse_line()` 失败时 pipeline 已清空，不需要释放；
- `g_last_status` 保存最近一条命令的退出码，供 `exit` 的默认参数和 `main()` 返回值使用。

## 5. 关键流程

### 5.1 输入处理

- `getline()` 动态读入一整行（长度不受限），遇到 EINTR 重试；
- 去除首尾空白，空行、纯注释行直接跳过；
- 只有在 `stdin` 是终端（`isatty`）时才打印提示符，保证管道输入可用于自动化测试。

### 5.2 解析

1. `tokenize()`：逐字符扫描，把 `|` `<` `>` `>>` 切成独立 token（即使与普通词相连，如 `ls|wc`、`>a.txt`），支持 `'...'`、`"..."`（仅 `\" \\ \$ \`` 可转义）、引号外 `\x` 转义，并识别注释；
2. `parse_pipeline()`：按 `|` 把 token 序列切分为若干命令段，空段（`| ls`、`ls |`）报语法错误；
3. `parse_command()`：识别 `<` / `>` / `>>` 及其后紧跟的文件名，其余 token 进入 `argv`；
4. 语法错误统一打印 `minishell: syntax error near unexpected token ...`，退出码置 2。

### 5.3 执行

- **内建命令**（单段、无管道）：在父进程中直接执行，使 `cd`、`export`、`unset` 能改变 shell 自身状态。若带重定向，先 `dup` 保存 stdin/stdout，`setup_redirections()` 临时改变 fd，执行完再 `dup2` 恢复；
- **外部命令**：`fork()` 后子进程依次 `restore_signal_default()` → `setup_redirections()` → `execvp()`，失败时区分 ENOENT（打印 command not found，退出码 127）与其他错误（退出码 126）；父进程 `waitpid()` 并转换状态；
- **管道**：n 条命令创建 n-1 个 pipe，每段 fork 一个子进程：
  - 第 i 段：`stdin` 接 `pipes[i-1][0]`（i>0），`stdout` 接 `pipes[i][1]`（i<n-1），然后关闭全部 pipe fd；
  - 子进程若命中内建命令（如 `env | grep`），在子进程内执行内建命令，刷新 stdio 后 `_exit`；
  - 父进程关闭全部 pipe fd 后回收所有子进程，返回最后一段的退出码。

## 6. 容易踩的坑（设计要点）

1. **子进程必须恢复信号默认处理**：父进程忽略 SIGINT 后，子进程会继承“忽略”，不恢复的话 Ctrl+C 杀不死正在运行的前台程序；
2. **管道 fd 必须关干净**：子进程做完 `dup2` 后要关闭所有原始管道 fd，父进程也要关闭全部管道端，否则读端永远等不到 EOF，`cat a | wc -l` 之类会卡死；
3. **内建命令在管道中要放进子进程**：否则 `cd` 之类的状态修改会发生在父 shell；子进程用 `_exit()` 不会刷新 stdio 缓冲，所以内建命令输出后必须手动 `fflush`；
4. **内建命令重定向要还原 fd**：否则 `env > out.txt` 之后整个 shell 的 stdout 都被指向文件；
5. **fork 前 `fflush(NULL)`**：避免父进程缓冲区里的内容在子进程里被再输出一遍；
6. **只有重定向没有命令**（如 `> newfile`）：`argv` 为空，子进程应用重定向后直接 `_exit(0)`，用于创建/截断文件。

## 7. 测试方案

- `tests/cases.txt`：16 条用例，每个测试在独立临时目录中运行，格式 `名称 @@ 输入 @@ 期望输出`；
- `tests/run_tests.sh`：逐条把输入通过管道喂给 `./minishell`，比对 stdout，统计 PASS/FAIL；
- 覆盖范围：引号、注释空行、单级/多级管道、三种重定向及组合、带空格文件名、cd/pwd、export/env/unset、未知命令后继续执行、exit 终止。

## 8. 可扩展方向

- 后台执行 `&` 与作业控制（`jobs`/`fg`/`bg`），配合 SIGCHLD 异步回收；
- Tab 补全；
- 变量展开 `$VAR` 与通配符 `*`；
- `&&` `||` `;` 逻辑连接符；
- 错误重定向 `2>`、`2>&1`。

## 9. 文件清单

| 文件 | 职责 |
| --- | --- |
| `include/shell.h` | 公共头文件、宏、数据结构、全局声明 |
| `include/parser.h` | 解析模块接口 |
| `include/executor.h` | 分发与进程管理接口 |
| `include/builtins.h` | 内建命令接口 |
| `include/redirect.h` | 重定向接口 |
| `include/pipeline.h` | 管道接口 |
| `include/line_editor.h` | 行编辑与历史接口 |
| `include/signal_env.h` | 信号与环境变量接口 |
| `src/main.c` | 程序入口 |
| `src/shell_loop.c` | REPL 主循环 |
| `src/line_editor.c` | 方向键行编辑、光标移动、历史记录 |
| `src/parser.c` | 词法/语法解析 |
| `src/executor.c` | 命令分发、fork/execvp/waitpid |
| `src/builtins.c` | cd/exit/export/unset/env |
| `src/redirect.c` | open/dup2 重定向 |
| `src/pipeline.c` | 管道创建、连接、回收 |
| `src/signal_env.c` | 信号处理、环境变量封装 |
| `src/utils.c` | 内存与错误处理辅助 |
| `Makefile` | 构建规则 |
| `tests/run_tests.sh`、`tests/cases.txt` | 自动化测试 |
