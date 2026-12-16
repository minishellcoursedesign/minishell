#ifndef EXECUTOR_H
#define EXECUTOR_H

#include "shell.h"

/*
 * 命令分发与进程管理模块
 */

/* 执行整条解析结果（内建命令 / 外部命令 / 管道），返回退出码 */
int execute_pipeline(struct pipeline *pl);

/* 以 fork + execvp 执行单条外部命令，返回其退出码 */
int run_external(struct command *cmd);

/* 把 waitpid 的 status 转换为 shell 退出码（正常退出 / 被信号终止） */
int status_to_code(int status);

#endif /* EXECUTOR_H */
