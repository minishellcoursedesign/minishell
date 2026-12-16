#ifndef BUILTINS_H
#define BUILTINS_H

#include "shell.h"

/*
 * 内建命令模块
 * 内建命令不 fork，直接在 shell 进程里执行（cd/export/unset 需要修改 shell 自身状态）。
 */

/* 判断命令名是否为内建命令 */
int is_builtin(const char *cmd);

/* 按 argv[0] 分发到对应内建命令，返回退出码 */
int run_builtin(int argc, char **argv);

int builtin_cd(int argc, char **argv);
int builtin_exit(int argc, char **argv);
int builtin_export(int argc, char **argv);
int builtin_unset(int argc, char **argv);
int builtin_env(int argc, char **argv);

#endif /* BUILTINS_H */
