#include "redirect.h"

int open_input_file(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        fprintf(stderr, "minishell: %s: %s\n", path, strerror(errno));
    return fd;
}

int open_output_file(const char *path, int append)
{
    int flags = O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC);
    int fd = open(path, flags, 0644);
    if (fd < 0)
        fprintf(stderr, "minishell: %s: %s\n", path, strerror(errno));
    return fd;
}

int dup2_redirect(int fd, int target)
{
    if (dup2(fd, target) < 0) {
        fprintf(stderr, "minishell: dup2: %s\n", strerror(errno));
        return -1;
    }
    return 0;
}

void close_redirect_fd(int fd)
{
    if (fd >= 0)
        close(fd);
}

int setup_redirections(const struct command *cmd)
{
    if (cmd == NULL)
        return 0;

    for (int i = 0; i < cmd->redir_count; i++) {
        const struct redir *r = &cmd->redirs[i];
        int fd;

        if (r->type == REDIR_IN) {
            fd = open_input_file(r->filename);
            if (fd < 0)
                return -1;
            if (dup2_redirect(fd, STDIN_FILENO) < 0) {
                close_redirect_fd(fd);
                return -1;
            }
        } else {
            fd = open_output_file(r->filename, r->type == REDIR_APPEND);
            if (fd < 0)
                return -1;
            if (dup2_redirect(fd, STDOUT_FILENO) < 0) {
                close_redirect_fd(fd);
                return -1;
            }
        }
        close_redirect_fd(fd);
    }
    return 0;
}
