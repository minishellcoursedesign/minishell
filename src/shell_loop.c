#include "shell.h"
#include "parser.h"
#include "executor.h"
#include "signal_env.h"

/* 把当前工作目录格式化为提示符路径：HOME 下的路径显示为 ~/... */
static void format_prompt_path(char *out, size_t size)
{
    char cwd[PATH_MAX];
    const char *home;

    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        snprintf(out, size, "?");
        return;
    }

    home = env_get("HOME");
    if (home != NULL && home[0] == '/' && strcmp(home, "/") != 0) {
        size_t hlen = strlen(home);
        while (hlen > 1 && home[hlen - 1] == '/')
            hlen--;
        if (strncmp(cwd, home, hlen) == 0 &&
            (cwd[hlen] == '\0' || cwd[hlen] == '/')) {
            if (cwd[hlen] == '\0')
                snprintf(out, size, "~");
            else
                snprintf(out, size, "~%s", cwd + hlen);
            return;
        }
    }

    snprintf(out, size, "%s", cwd);
}

void print_prompt(void)
{
    /* 非交互输入（管道 / 重定向）时不打印提示符，方便脚本化测试 */
    if (!isatty(STDIN_FILENO))
        return;

    char path[PATH_MAX + 1];
    format_prompt_path(path, sizeof(path));
    printf("%s %s> ", PROMPT, path);
    fflush(stdout);
}

static ssize_t read_input_line(char **line, size_t *cap)
{
    ssize_t n;
    while ((n = getline(line, cap, stdin)) < 0) {
        if (errno == EINTR)
            continue;       /* 被信号打断则重试 */
        return -1;          /* EOF 或真正出错 */
    }
    return n;
}

/* 去除首尾空白（含换行），整行空白则返回 NULL */
static char *trim_and_skip_empty(char *line)
{
    char *p = line;
    while (*p != '\0' && isspace((unsigned char)*p))
        p++;

    char *end = p + strlen(p);
    while (end > p && isspace((unsigned char)end[-1]))
        end--;
    *end = '\0';

    return (*p == '\0') ? NULL : p;
}

static void dispatch_line(char *line)
{
    struct pipeline pl;

    if (parse_line(line, &pl) < 0) {
        g_last_status = 2;      /* 约定：语法错误退出码为 2 */
        return;
    }
    if (pl.cmd_count == 0) {
        free_pipeline(&pl);
        return;
    }

    g_last_status = execute_pipeline(&pl);
    free_pipeline(&pl);
}

void init_shell(void)
{
    install_signal_handlers();
    init_env();
}

/* REPL 主循环：提示符 -> 读行 -> 解析执行 -> 循环 */
void shell_loop(void)
{
    char *line = NULL;
    size_t cap = 0;

    while (1) {
        print_prompt();

        ssize_t n = read_input_line(&line, &cap);
        if (n < 0) {
            if (isatty(STDIN_FILENO))
                putchar('\n');      /* Ctrl+D 退出时补一个换行 */
            break;
        }

        char *cmdline = trim_and_skip_empty(line);
        if (cmdline == NULL)
            continue;

        dispatch_line(cmdline);
    }

    free(line);
}
