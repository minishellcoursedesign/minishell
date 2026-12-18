#include "line_editor.h"
#include "shell.h"
#include "signal_env.h"

#include <poll.h>
#include <termios.h>

/* ---------- 历史记录 ---------- */
#define HISTORY_MAX 100

static char *g_history[HISTORY_MAX];
static int g_history_count = 0;
static int g_bash_history_loaded = 0;

/* 把一条命令加入历史：去首尾空白、跳过空行、去连续重复、超出上限淘汰最旧 */
void history_add(const char *line)
{
    if (line == NULL)
        return;

    const char *start = line;
    while (*start != '\0' && isspace((unsigned char)*start))
        start++;
    if (*start == '\0')
        return;

    size_t len = strlen(start);
    while (len > 0 && isspace((unsigned char)start[len - 1]))
        len--;

    char *copy = safe_malloc(len + 1);
    memcpy(copy, start, len);
    copy[len] = '\0';

    if (g_history_count > 0 &&
        strcmp(g_history[g_history_count - 1], copy) == 0) {
        free(copy);
        return;
    }

    if (g_history_count == HISTORY_MAX) {
        free(g_history[0]);
        memmove(&g_history[0], &g_history[1],
                (size_t)(HISTORY_MAX - 1) * sizeof(g_history[0]));
        g_history_count--;
    }

    g_history[g_history_count++] = copy;
}

void history_clear(void)
{
    int i;
    for (i = 0; i < g_history_count; i++)
        free(g_history[i]);
    g_history_count = 0;
}

/* 启动时读取 ~/.bash_history，保留最近的 HISTORY_MAX 条（跳过注释与时间戳行） */
static void history_load_bash(void)
{
    if (g_bash_history_loaded)
        return;
    g_bash_history_loaded = 1;

    const char *home = env_get("HOME");
    if (home == NULL || home[0] == '\0')
        return;

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/.bash_history", home);

    FILE *fp = fopen(path, "r");
    if (fp == NULL)
        return;

    char *buf = NULL;
    size_t cap = 0;
    ssize_t n;
    while ((n = getline(&buf, &cap, fp)) >= 0) {
        while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
            buf[--n] = '\0';
        if (n == 0)
            continue;
        if (buf[0] == '#')
            continue;       /* bash 的历史时间戳 / 注释行 */
        history_add(buf);
    }

    free(buf);
    fclose(fp);
}

/* ---------- 按键读取 ---------- */
enum key_code {
    KEY_NONE = 0x100,
    KEY_EOF,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_HOME,
    KEY_END,
    KEY_DELETE
};

static ssize_t read_plain_line(char **line, size_t *cap)
{
    ssize_t n;
    while ((n = getline(line, cap, stdin)) < 0) {
        if (errno == EINTR)
            continue;
        return -1;
    }
    return n;
}

static int read_byte(void)
{
    unsigned char c;
    ssize_t n;
    do {
        n = read(STDIN_FILENO, &c, 1);
    } while (n < 0 && errno == EINTR);

    if (n <= 0)
        return -1;
    return (int)c;
}

/* 带超时读取一个字节：超时返回 -2，EOF / 出错返回 -1 */
static int read_byte_timeout(int timeout_ms)
{
    struct pollfd pfd;
    int r;

    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    pfd.revents = 0;

    do {
        r = poll(&pfd, 1, timeout_ms);
    } while (r < 0 && errno == EINTR);

    if (r == 0)
        return -2;
    if (r < 0)
        return -1;
    return read_byte();
}

/* 解析一次按键：普通字符原样返回，ESC 序列解析为功能键 */
static int read_key(void)
{
    int c = read_byte();
    if (c < 0)
        return KEY_EOF;
    if (c != 0x1b)
        return c;

    int c2 = read_byte_timeout(80);
    if (c2 < 0)
        return KEY_NONE;    /* 单独按 ESC：忽略 */

    if (c2 != '[' && c2 != 'O')
        return KEY_NONE;

    char seq[16];
    size_t len = 0;
    int final = -1;
    while (len < sizeof(seq) - 1) {
        int x = read_byte_timeout(80);
        if (x < 0)
            return KEY_NONE;
        seq[len++] = (char)x;
        if (x >= 0x40 && x <= 0x7e) {
            final = x;
            break;
        }
    }
    if (final < 0)
        return KEY_NONE;
    seq[len] = '\0';

    if (len == 1) {
        switch (final) {
        case 'A': return KEY_UP;
        case 'B': return KEY_DOWN;
        case 'C': return KEY_RIGHT;
        case 'D': return KEY_LEFT;
        case 'H': return KEY_HOME;
        case 'F': return KEY_END;
        default:  return KEY_NONE;
        }
    }

    if (final == '~') {
        int num = atoi(seq);
        switch (num) {
        case 1:
        case 7: return KEY_HOME;
        case 4:
        case 8: return KEY_END;
        case 3: return KEY_DELETE;
        default: return KEY_NONE;
        }
    }

    return KEY_NONE;
}

/* ---------- 行缓冲与重绘 ---------- */
static int ensure_capacity(char **buf, size_t *cap, size_t need)
{
    if (*cap > need)
        return 0;       /* need + 1 <= *cap，已经有结尾 NUL 的空间 */

    size_t newcap = (*cap == 0) ? 128 : *cap;
    while (newcap <= need)
        newcap *= 2;

    char *p = realloc(*buf, newcap);
    if (p == NULL)
        return -1;
    *buf = p;
    *cap = newcap;
    return 0;
}

/* 重绘整行：回到行首 → 打印提示符与内容 → 清掉尾部残余 → 把光标移回 pos */
static void redraw(const char *prompt, const char *buf, size_t len, size_t pos)
{
    fputc('\r', stdout);
    if (prompt != NULL)
        fputs(prompt, stdout);
    fwrite(buf, 1, len, stdout);
    fputs("\x1b[K", stdout);
    if (len > pos)
        fprintf(stdout, "\x1b[%zuD", len - pos);
    fflush(stdout);
}

static int insert_char(char **line, size_t *cap, size_t *len, size_t *pos,
                       char ch)
{
    if (ensure_capacity(line, cap, *len + 1) < 0)
        return -1;

    char *b = *line;
    memmove(b + *pos + 1, b + *pos, *len - *pos + 1);
    b[*pos] = ch;
    (*len)++;
    (*pos)++;
    return 0;
}

static int load_history_entry(int idx, char **line, size_t *cap,
                              size_t *len, size_t *pos, const char *prompt)
{
    const char *s = g_history[idx];
    size_t n = strlen(s);
    if (ensure_capacity(line, cap, n) < 0)
        return -1;

    memcpy(*line, s, n + 1);
    *len = n;
    *pos = n;
    redraw(prompt, *line, *len, *pos);
    return 0;
}

/* 核心编辑循环：当前行以 buf / len / pos 维护，历史位置用 hist_pos 记录 */
static ssize_t edit_line(const char *prompt, char **line, size_t *cap)
{
    if (ensure_capacity(line, cap, 0) < 0)
        return -1;

    char *buf = *line;
    size_t len = 0;
    size_t pos = 0;
    int hist_pos = g_history_count;     /* == count 表示正在编辑新行 */

    buf[0] = '\0';
    redraw(prompt, buf, len, pos);

    while (1) {
        int key = read_key();

        switch (key) {
        case KEY_EOF:
            if (len == 0)
                return -1;
            if (pos < len) {
                memmove(buf + pos, buf + pos + 1, len - pos);
                len--;
                redraw(prompt, buf, len, pos);
            }
            break;

        case '\r':
        case '\n':
            buf[len] = '\0';
            if (write(STDOUT_FILENO, "\r\n", 2) < 0) {
                /* 输出失败时忽略 */
            }
            return (ssize_t)len;

        case 0x03:      /* Ctrl+C：丢弃当前行 */
            buf[0] = '\0';
            if (write(STDOUT_FILENO, "^C\r\n", 4) < 0) {
                /* 输出失败时忽略 */
            }
            return 0;

        case 0x04:      /* Ctrl+D：空行表示 EOF，否则删除光标处字符 */
            if (len == 0)
                return -1;
            if (pos < len) {
                memmove(buf + pos, buf + pos + 1, len - pos);
                len--;
                redraw(prompt, buf, len, pos);
            }
            break;

        case 0x7f:      /* Backspace */
        case 0x08:
            if (pos > 0) {
                memmove(buf + pos - 1, buf + pos, len - pos + 1);
                pos--;
                len--;
                redraw(prompt, buf, len, pos);
            }
            break;

        case KEY_LEFT:
            if (pos > 0) {
                pos--;
                redraw(prompt, buf, len, pos);
            }
            break;

        case KEY_RIGHT:
            if (pos < len) {
                pos++;
                redraw(prompt, buf, len, pos);
            }
            break;

        case KEY_HOME:
        case 0x01:      /* Ctrl+A */
            if (pos != 0) {
                pos = 0;
                redraw(prompt, buf, len, pos);
            }
            break;

        case KEY_END:
        case 0x05:      /* Ctrl+E */
            if (pos != len) {
                pos = len;
                redraw(prompt, buf, len, pos);
            }
            break;

        case KEY_DELETE:
            if (pos < len) {
                memmove(buf + pos, buf + pos + 1, len - pos);
                len--;
                redraw(prompt, buf, len, pos);
            }
            break;

        case KEY_UP:
            if (g_history_count > 0 && hist_pos > 0) {
                hist_pos--;
                if (load_history_entry(hist_pos, line, cap, &len, &pos,
                                       prompt) < 0)
                    return -1;
                buf = *line;
            }
            break;

        case KEY_DOWN:
            /* 没有下一条历史时不填充（保持当前显示不变） */
            if (hist_pos < g_history_count - 1) {
                hist_pos++;
                if (load_history_entry(hist_pos, line, cap, &len, &pos,
                                       prompt) < 0)
                    return -1;
                buf = *line;
            }
            break;

        case 0x15:      /* Ctrl+U：删除光标前的整段 */
            if (pos > 0) {
                memmove(buf, buf + pos, len - pos + 1);
                len -= pos;
                pos = 0;
                redraw(prompt, buf, len, pos);
            }
            break;

        case 0x0b:      /* Ctrl+K：删除光标后的整段 */
            if (pos < len) {
                len = pos;
                buf[len] = '\0';
                redraw(prompt, buf, len, pos);
            }
            break;

        default:
            if (key >= 0x20 && key < 0x7f) {
                if (insert_char(line, cap, &len, &pos, (char)key) < 0)
                    return -1;
                buf = *line;
                redraw(prompt, buf, len, pos);
            }
            break;
        }
    }
}

/* 交互模式下关闭行缓冲与回显，读取一行后恢复原终端属性（子进程因此看到原始终端） */
static ssize_t read_raw_line(char **line, size_t *cap, const char *prompt)
{
    struct termios orig;
    struct termios raw;

    if (tcgetattr(STDIN_FILENO, &orig) < 0) {
        fputs(prompt, stdout);
        fflush(stdout);
        return read_plain_line(line, cap);
    }

    raw = orig;
    raw.c_lflag &= (tcflag_t)~(ICANON | ECHO | ISIG | IEXTEN);
    raw.c_iflag &= (tcflag_t)~(IXON);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) < 0) {
        fputs(prompt, stdout);
        fflush(stdout);
        return read_plain_line(line, cap);
    }

    ssize_t result = edit_line(prompt, line, cap);
    tcsetattr(STDIN_FILENO, TCSANOW, &orig);
    return result;
}

ssize_t read_input_line(char **line, size_t *cap, const char *prompt)
{
    if (!isatty(STDIN_FILENO))
        return read_plain_line(line, cap);

    history_load_bash();
    return read_raw_line(line, cap, prompt != NULL ? prompt : "");
}
