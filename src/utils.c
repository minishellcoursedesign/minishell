#include "shell.h"

/* 最近一条命令的退出码，初始为 0 */
int g_last_status = 0;

void *safe_malloc(size_t size)
{
    void *p = malloc(size == 0 ? 1 : size);
    if (p == NULL) {
        fprintf(stderr, "minishell: out of memory\n");
        exit(1);
    }
    return p;
}

void *safe_realloc(void *ptr, size_t size)
{
    void *p = realloc(ptr, size == 0 ? 1 : size);
    if (p == NULL) {
        fprintf(stderr, "minishell: out of memory\n");
        exit(1);
    }
    return p;
}

char *xstrdup(const char *s)
{
    if (s == NULL)
        return NULL;
    size_t len = strlen(s) + 1;
    char *p = safe_malloc(len);
    memcpy(p, s, len);
    return p;
}

void print_error(const char *msg)
{
    if (msg != NULL)
        fprintf(stderr, "minishell: %s\n", msg);
}

/*
 * 释放 token 数组：逐个释放字符串，最后释放数组本身。
 * 调用方必须保证 tokens 是通过 safe_malloc / malloc 分配的数组。
 */
void free_token_array(char **tokens, int count)
{
    if (tokens == NULL)
        return;
    for (int i = 0; i < count; i++)
        free(tokens[i]);
    free(tokens);
}

void shell_cleanup(void)
{
    fflush(stdout);
    fflush(stderr);
}
