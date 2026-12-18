#include "shell.h"
#include "parser.h"
#include "executor.h"
#include "signal_env.h"
#include "line_editor.h"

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

void build_prompt(char *out, size_t size)
{
    char path[PATH_MAX + 1];

    if (out == NULL || size == 0)
        return;
    format_prompt_path(path, sizeof(path));
    snprintf(out, size, "%s %s> ", PROMPT, path);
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
    char prompt[PATH_MAX + 64];

    while (1) {
        /* 每次循环重新生成提示符（cd 后路径立即更新）；
         * 交互模式下由 read_input_line() 负责输出提示符并在编辑时重绘 */
        build_prompt(prompt, sizeof(prompt));

        ssize_t n = read_input_line(&line, &cap, prompt);
        if (n < 0) {
            if (isatty(STDIN_FILENO))
                putchar('\n');      /* Ctrl+D 退出时补一个换行 */
            break;
        }

        char *cmdline = trim_and_skip_empty(line);
        if (cmdline == NULL)
            continue;

        history_add(cmdline);
        dispatch_line(cmdline);
    }

    free(line);
}
