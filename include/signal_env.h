#ifndef SIGNAL_ENV_H
#define SIGNAL_ENV_H

#include "shell.h"

/*
 * 信号处理与环境变量模块
 */

/* 在 shell 启动时调用：父进程忽略 SIGINT / SIGQUIT，Ctrl+C 只杀子进程不杀 shell */
void install_signal_handlers(void);

/* 可选的自定义 SIGINT 处理函数（默认未安装，留给需要打印换行等扩展使用） */
void sigint_handler(int sig);

/* 可选的 SIGCHLD 处理函数（当前同步回收子进程，预留扩展） */
void sigchld_handler_optional(int sig);

/* 在子进程 fork 之后、exec 之前调用：恢复信号的默认行为 */
void restore_signal_default(void);

/* 初始化环境变量：设置 SHELL、PWD */
void init_env(void);

/* 环境变量增删查（包装 getenv / setenv / unsetenv） */
char *env_get(const char *name);
int env_set(const char *name, const char *value);
int env_unset(const char *name);

#endif /* SIGNAL_ENV_H */
