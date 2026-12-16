#ifndef REDIRECT_H
#define REDIRECT_H

#include "shell.h"

/*
 * 重定向模块：把 < / > / >> 翻译为 open + dup2
 */

/* 打开输入文件（只读），失败返回 -1 并打印错误 */
int open_input_file(const char *path);

/* 打开输出文件（append 决定追加还是截断），失败返回 -1 并打印错误 */
int open_output_file(const char *path, int append);

/* dup2(fd, target)，失败返回 -1 并打印错误 */
int dup2_redirect(int fd, int target);

/* 关闭临时 fd（fd < 0 时忽略） */
void close_redirect_fd(int fd);

/* 对一条命令依次应用其所有重定向；任一步失败返回 -1（在子进程或临时环境中调用） */
int setup_redirections(const struct command *cmd);

#endif /* REDIRECT_H */
