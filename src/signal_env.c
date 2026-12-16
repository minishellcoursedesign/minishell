#include "signal_env.h"

/*
 * 可选的自定义 SIGINT 处理函数。
 * 默认安装的是 SIG_IGN（见 install_signal_handlers），如果改成安装本函数，
 * Ctrl+C 时 shell 会打印一个换行并重新显示提示符。
 */
void sigint_handler(int sig)
{
    (void)sig;
    if (write(STDOUT_FILENO, "\n", 1) < 0) {
        /* ignore */
    }
}

/*
 * 可选的 SIGCHLD 处理函数。
 * 当前实现是在 parent_wait / wait_pipeline_children 里同步 waitpid 回收子进程，
 * 所以不启用异步回收（避免和同步 waitpid 抢同一个子进程）。
 * 如果将来要做后台作业（&），可以改为在 handler 里 waitpid(-1, ..., WNOHANG)。
 */
void sigchld_handler_optional(int sig)
{
    (void)sig;
}

void install_signal_handlers(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = SIG_IGN;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    /* 父进程忽略 Ctrl+C / Ctrl+\：终端发给前台进程组时只有子进程会死 */
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGQUIT, &sa, NULL);
}

void restore_signal_default(void)
{
    /* 子进程 exec 之前必须恢复，否则子进程也会忽略 Ctrl+C */
    signal(SIGINT, SIG_DFL);
    signal(SIGQUIT, SIG_DFL);
}

void init_env(void)
{
    char exe[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) {
        exe[n] = '\0';
        env_set("SHELL", exe);
    } else {
        env_set("SHELL", "./minishell");
    }

    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)) != NULL)
        env_set("PWD", cwd);
}

char *env_get(const char *name)
{
    return getenv(name);
}

int env_set(const char *name, const char *value)
{
    return setenv(name, value, 1);
}

int env_unset(const char *name)
{
    return unsetenv(name);
}
