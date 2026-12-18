#ifndef SHELL_H
#define SHELL_H

/*
 * minishell 全局定义：公共头文件、宏、数据结构、全局变量。
 * 所有模块都直接或间接包含本文件。
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* ---------- 常量 ---------- */
#define MAX_LINE    4096   /* 单行输入 / 单个 token 上限 */
#define MAX_ARGS    128    /* 单条命令参数个数上限 */
#define MAX_REDIRS  8      /* 单条命令重定向上限 */
#define MAX_CMDS    32     /* 一条流水线中命令段上限 */
#define PROMPT      "minishell"   /* 提示符前缀，实际输出形如 "minishell ~/Desktop> " */

/* ---------- 重定向类型 ---------- */
enum redir_type {
    REDIR_IN = 0,   /* <  file */
    REDIR_OUT,      /* >  file */
    REDIR_APPEND    /* >> file */
};

struct redir {
    int type;           /* enum redir_type */
    char *filename;
};

struct command {
    char **argv;                    /* execvp 参数，argv[argc] == NULL */
    int argc;
    struct redir redirs[MAX_REDIRS];
    int redir_count;
};

struct pipeline {
    struct command cmds[MAX_CMDS];
    int cmd_count;                  /* 1 表示无管道；>1 表示多级管道 */
};

/* ---------- 全局变量 ---------- */
extern int g_last_status;           /* 上一条命令的退出码，供 exit 默认值等使用 */
extern char **environ;

/* ---------- utils.c ---------- */
void *safe_malloc(size_t size);
void *safe_realloc(void *ptr, size_t size);
char *xstrdup(const char *s);
void print_error(const char *msg);
void free_token_array(char **tokens, int count);
void shell_cleanup(void);

/* ---------- shell_loop.c ---------- */
void init_shell(void);
void shell_loop(void);
void build_prompt(char *out, size_t size);

#endif /* SHELL_H */
