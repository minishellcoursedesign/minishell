#include "executor.h"
#include "builtins.h"
#include "redirect.h"
#include "pipeline.h"
#include "signal_env.h"

int status_to_code(int status)
{
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return 1;
}

/*
 * 在父进程里执行内建命令。
 * 若带重定向（如 env > out.txt），先保存 stdin/stdout，临时 dup2 到目标文件，
 * 执行完再恢复，避免污染 shell 自身。
 */
static int run_builtin_command(struct command *cmd)
{
    int saved_in = -1;
    int saved_out = -1;

    if (cmd->redir_count > 0) {
        fflush(stdout);
        saved_in = dup(STDIN_FILENO);
        saved_out = dup(STDOUT_FILENO);
        if (saved_in < 0 || saved_out < 0) {
            fprintf(stderr, "minishell: dup: %s\n", strerror(errno));
            if (saved_in >= 0)
                close(saved_in);
            if (saved_out >= 0)
                close(saved_out);
            return 1;
        }
        if (setup_redirections(cmd) < 0) {
            dup2(saved_in, STDIN_FILENO);
            close(saved_in);
            dup2(saved_out, STDOUT_FILENO);
            close(saved_out);
            return 1;
        }
    }

    int status = run_builtin(cmd->argc, cmd->argv);

    if (cmd->redir_count > 0) {
        fflush(stdout);
        fflush(stderr);
        dup2(saved_in, STDIN_FILENO);
        close(saved_in);
        dup2(saved_out, STDOUT_FILENO);
        close(saved_out);
    }
    return status;
}

int run_external(struct command *cmd)
{
    fflush(NULL);   /* fork 前刷新输出缓冲，避免子进程重复输出 */

    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "minishell: fork: %s\n", strerror(errno));
        return 1;
    }

    if (pid == 0) {
        /* 子进程：恢复信号默认行为，接好重定向，然后 exec */
        restore_signal_default();
        if (setup_redirections(cmd) < 0)
            _exit(1);
        if (cmd->argc == 0 || cmd->argv == NULL)
            _exit(0);       /* 只有重定向、没有命令，如 "> file" */
        execvp(cmd->argv[0], cmd->argv);

        int err = errno;
        if (err == ENOENT)
            fprintf(stderr, "minishell: %s: command not found\n", cmd->argv[0]);
        else
            fprintf(stderr, "minishell: %s: %s\n", cmd->argv[0], strerror(err));
        _exit(err == ENOENT ? 127 : 126);
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR)
            continue;
        fprintf(stderr, "minishell: waitpid: %s\n", strerror(errno));
        return 1;
    }
    return status_to_code(status);
}

int execute_pipeline(struct pipeline *pl)
{
    if (pl == NULL || pl->cmd_count <= 0)
        return 0;

    if (pl->cmd_count == 1) {
        struct command *cmd = &pl->cmds[0];
        if (cmd->argc > 0 && is_builtin(cmd->argv[0]))
            return run_builtin_command(cmd);
        return run_external(cmd);
    }

    return run_pipeline(pl);
}
