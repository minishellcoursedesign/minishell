#include "pipeline.h"
#include "executor.h"
#include "builtins.h"
#include "redirect.h"
#include "signal_env.h"

int create_pipes(int (*pipes)[2], int count)
{
    for (int i = 0; i < count; i++) {
        if (pipe(pipes[i]) < 0) {
            fprintf(stderr, "minishell: pipe: %s\n", strerror(errno));
            for (int j = 0; j < i; j++) {
                close(pipes[j][0]);
                close(pipes[j][1]);
            }
            return -1;
        }
    }
    return 0;
}

void close_unused_fds_in_child(int (*pipes)[2], int count)
{
    for (int i = 0; i < count; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }
}

void connect_adjacent_pipes(int idx, int n, int (*pipes)[2])
{
    /* idx 号命令：stdin 接上一个管道的读端，stdout 接下一个管道的写端 */
    if (idx > 0)
        dup2(pipes[idx - 1][0], STDIN_FILENO);
    if (idx < n - 1)
        dup2(pipes[idx][1], STDOUT_FILENO);

    /* 关键：dup2 之后必须关闭所有管道 fd，否则读端永远等不到 EOF，管道会卡死 */
    close_unused_fds_in_child(pipes, n - 1);
}

void close_all_pipe_fds_in_parent(int (*pipes)[2], int count)
{
    close_unused_fds_in_child(pipes, count);
}

int wait_pipeline_children(pid_t *pids, int n)
{
    int last_status = 0;

    for (int i = 0; i < n; i++) {
        int status = 0;
        while (waitpid(pids[i], &status, 0) < 0) {
            if (errno == EINTR)
                continue;
            status = 0;
            break;
        }
        if (i == n - 1)
            last_status = status;
    }
    return status_to_code(last_status);
}

int run_pipeline(struct pipeline *pl)
{
    int n = pl->cmd_count;
    int pipes[MAX_CMDS][2];
    pid_t pids[MAX_CMDS];

    if (create_pipes(pipes, n - 1) < 0)
        return 1;

    fflush(NULL);   /* fork 前刷新缓冲 */

    for (int i = 0; i < n; i++) {
        struct command *cmd = &pl->cmds[i];

        pid_t pid = fork();
        if (pid < 0) {
            fprintf(stderr, "minishell: fork: %s\n", strerror(errno));
            close_all_pipe_fds_in_parent(pipes, n - 1);
            if (i > 0)
                wait_pipeline_children(pids, i);    /* 回收已经起来的子进程 */
            return 1;
        }

        if (pid == 0) {
            /* 子进程：恢复信号默认行为 -> 接管道 -> 接重定向 -> 执行 */
            restore_signal_default();
            connect_adjacent_pipes(i, n, pipes);
            if (setup_redirections(cmd) < 0)
                _exit(1);
            if (cmd->argc == 0 || cmd->argv == NULL)
                _exit(0);

            if (is_builtin(cmd->argv[0])) {
                int st = run_builtin(cmd->argc, cmd->argv);
                /* 子进程用 _exit，需先手动刷新 stdio 缓冲，否则输出（如 env）会丢失 */
                fflush(stdout);
                fflush(stderr);
                _exit(st);
            }

            execvp(cmd->argv[0], cmd->argv);
            int err = errno;
            if (err == ENOENT)
                fprintf(stderr, "minishell: %s: command not found\n", cmd->argv[0]);
            else
                fprintf(stderr, "minishell: %s: %s\n", cmd->argv[0], strerror(err));
            _exit(err == ENOENT ? 127 : 126);
        }

        pids[i] = pid;
    }

    /* 父进程必须关闭所有管道端，子进程才能读到 EOF */
    close_all_pipe_fds_in_parent(pipes, n - 1);
    return wait_pipeline_children(pids, n);
}
