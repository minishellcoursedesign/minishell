# minishell项目结构

## 一、工程目录结构树（推荐多文件模块化）

```text
minishell/
├── Makefile                  # 编译规则：gcc -Wall -g，生成 ./minshell，支持 make clean
├── README.md                 # 运行方式、支持语法、分工说明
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
│   ├── shell_loop.c          # REPL 主循环：提示符→读行→分发→回收
│   ├── parser.c              # 分词、argv 构建、识别管道/重定向
│   ├── executor.c            # 外部命令 fork+execvp、命令分发
│   ├── builtins.c            # cd / exit / export / env 等内建命令
│   ├── redirect.c            # < / > / >> 与 dup2、fd 管理
│   ├── pipeline.c            # 单级/多级 pipe 创建与连接
│   ├── signal_env.c          # SIGINT/SIGCHLD 处理、环境变量操作
│   └── utils.c               # 错误处理、内存释放、辅助函数
└── tests/                    # 测试脚本与用例
    ├── run_tests.sh
    └── cases.txt
```

## 二、程序模块与函数调用架构树

```text
minshell (main)
│
├── 1. 初始化模块 (init_shell)
│   ├── install_signal_handlers()      # 处理 SIGINT、SIGCHLD
│   ├── init_env()                     # 继承/维护环境变量
│   └── ignore_sigquit_optional()      # 可选：屏蔽 Ctrl+\ 等
│
├── 2. 主循环模块 (shell_loop)
│   ├── print_prompt()                 # 打印提示符（含 PWD/用户）
│   ├── read_input_line()              # getline / fgets 读取一行
│   ├── trim_and_skip_empty()          # 去空白、空行处理
│   └── dispatch_line()                # 解析并执行，处理返回值
│
├── 3. 解析模块 (parser)
│   ├── tokenize()                     # 按空格/引号/元字符切分
│   ├── parse_pipeline()               # 按 | 拆成多个命令段
│   ├── parse_redirections()           # 识别 < > >>，提取文件名
│   ├── build_argv()                   # 构建 char *argv[]
│   └── free_command()                 # 释放解析结果
│
├── 4. 命令分发模块 (executor)
│   ├── is_builtin(cmd)                # 判断是否内建命令
│   ├── run_builtin()                  # 父进程直接执行
│   │   ├── builtin_cd()
│   │   ├── builtin_exit()
│   │   ├── builtin_export()
│   │   ├── builtin_unset()
│   │   └── builtin_env()
│   │
│   └── run_external()
│       ├── fork_process()             # fork()
│       ├── child_exec()
│       │   ├── setup_redirections()   # dup2 重定向
│       │   ├── connect_pipeline_fd()  # dup2 管道读写端
│       │   ├── restore_signal_default()# 子进程恢复默认信号
│       │   └── execvp() / execve()    # 加载程序
│       └── parent_wait()              # waitpid 回收
│
├── 5. 管道模块 (pipeline)
│   ├── create_pipes()                 # pipe() 创建 n-1 个管道
│   ├── launch_pipeline_children()     # 每段 fork 一个子进程
│   ├── connect_adjacent_pipes()       # dup2(stdin/stdout) + close
│   ├── close_unused_fds_in_child()    # 关键：防止管道卡死
│   ├── close_all_pipe_fds_in_parent() # 父进程关闭所有管道端
│   └── wait_pipeline_children()       # 回收所有子进程
│
├── 6. 重定向模块 (redirect)
│   ├── open_input_file()              # O_RDONLY
│   ├── open_output_file()             # O_WRONLY|O_CREAT|O_TRUNC / O_APPEND
│   ├── dup2_redirect()                # dup2(fd, STDIN/STDOUT)
│   └── close_redirect_fd()            # 关闭临时 fd
│
├── 7. 信号与进程回收模块 (signal_env)
│   ├── sigint_handler()               # 父进程忽略/提示；子进程默认终止
│   ├── sigchld_handler_optional()     # 异步回收或标记
│   ├── wait_all_children()            # waitpid(-1, ..., WNOHANG/0)
│   └── env_get/set/unset()            # 环境变量增删查
│
└── 8. 工具与清理模块 (utils)
    ├── safe_malloc / xstrdup
    ├── print_error(perror/自定义)
    ├── free_token_array()
    └── shell_cleanup()                # 退出前释放资源
```

## 三、运行时执行流程树（5 步循环映射）

```text
[启动 ./minshell]
   │
   ├─→ init_shell()
   │      └─ install_signal_handlers()
   │
   └─→ while (1)  REPL 主循环
          │
          ├─ 1. print_prompt() + read_input_line()
          │      └─ 空行/Ctrl+D → 继续或 exit
          │
          ├─ 2. parse_pipeline() + parse_redirections() + build_argv()
          │      └─ 得到 cmd_seg[0..n-1] 及重定向信息
          │
          ├─ 3. 是否含管道？
          │      ├─ 否：
          │      │    ├─ is_builtin ? → run_builtin()（父进程）
          │      │    └─ 外部命令   ? → fork → child: dup2+execvp / parent: waitpid
          │      │
          │      └─ 是：
          │           └─ create_pipes()
          │              → for each segment: fork
          │                  → child: connect_pipeline_fd + setup_redirections + execvp
          │              → parent: close_all_pipe_fds_in_parent()
          │              → wait_pipeline_children()
          │
          └─ 4. 处理错误/退出码，回到提示符
```

## 四、核心数据结构建议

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

## 五、对应课内知识点的架构映射

| 架构模块 | 对应课内知识点 | 关键系统调用 |
| --- | --- | --- |
| `executor.c` | 进程创建与回收 | `fork`, `execvp`, `waitpid` |
| `pipeline.c` | 管道通信、fd 关闭 | `pipe`, `dup2`, `close` |
| `redirect.c` | 文件描述符与重定向 | `open`, `dup2`, `close` |
| `signal_env.c` | 信号处理、环境变量 | `sigaction/signal`, `getenv/setenv` |
| `shell_loop.c` | 交互式控制流 | `getline`, `write/printf` |
