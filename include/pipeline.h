#ifndef PIPELINE_H
#define PIPELINE_H

#include "shell.h"

/*
 * 管道模块：为 n 条命令段创建 n-1 个管道，fork 子进程并连接相邻管道，
 * 父进程关闭全部管道端并回收所有子进程。
 */

/* 创建 count 个管道（用于 count+1 条命令），失败返回 -1 并关闭已创建的部分 */
int create_pipes(int (*pipes)[2], int count);

/* 在子进程中：把 idx 号命令的 stdin/stdout 接到相邻管道上，并关闭全部管道 fd */
void connect_adjacent_pipes(int idx, int n, int (*pipes)[2]);

/* 关闭所有管道端（子进程用） */
void close_unused_fds_in_child(int (*pipes)[2], int count);

/* 父进程关闭所有管道端（避免管道读端一直等待 EOF 而卡死） */
void close_all_pipe_fds_in_parent(int (*pipes)[2], int count);

/* 回收 n 个子进程，返回最后一个子进程的退出码 */
int wait_pipeline_children(pid_t *pids, int n);

/* 执行整条流水线（cmd_count >= 2 时由 executor 调用），返回退出码 */
int run_pipeline(struct pipeline *pl);

#endif /* PIPELINE_H */
