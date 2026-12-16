#include "parser.h"

#define MAX_TOKENS 256

static int is_meta_token(const char *tok)
{
    return strcmp(tok, "|") == 0 || strcmp(tok, "<") == 0 ||
           strcmp(tok, ">") == 0 || strcmp(tok, ">>") == 0;
}

static void free_command(struct command *cmd)
{
    if (cmd == NULL)
        return;

    if (cmd->argv != NULL) {
        for (int i = 0; i < cmd->argc; i++)
            free(cmd->argv[i]);
        free(cmd->argv);
        cmd->argv = NULL;
    }
    for (int i = 0; i < cmd->redir_count; i++) {
        free(cmd->redirs[i].filename);
        cmd->redirs[i].filename = NULL;
    }
    cmd->argc = 0;
    cmd->redir_count = 0;
}

void free_pipeline(struct pipeline *pl)
{
    if (pl == NULL)
        return;
    for (int i = 0; i < pl->cmd_count; i++)
        free_command(&pl->cmds[i]);
    pl->cmd_count = 0;
}

/*
 * 把当前缓冲区内容落成一个 token。
 * has_token 单独记录“当前词是否已经开始”，这样 "" / '' 这类空引号参数
 * 也能生成空字符串 token，而不会被当作没有词直接丢掉。
 */
static int flush_token(char **tokens, int *count, int max_tokens,
                       char *buf, int *blen, int *has_token)
{
    if (*has_token == 0)
        return 0;
    if (*count >= max_tokens) {
        fprintf(stderr, "minishell: command has too many tokens\n");
        return -1;
    }
    buf[*blen] = '\0';
    tokens[*count] = xstrdup(buf);
    (*count)++;
    *blen = 0;
    *has_token = 0;
    return 0;
}

static int push_meta(char **tokens, int *count, int max_tokens, const char *meta)
{
    if (*count >= max_tokens) {
        fprintf(stderr, "minishell: command has too many tokens\n");
        return -1;
    }
    tokens[*count] = xstrdup(meta);
    (*count)++;
    return 0;
}

/*
 * 分词：
 *  - 空白分隔 token，支持单引号、双引号、反斜杠转义
 *  - | < > >> 无论是否紧贴其他字符都切成独立 token（如 ls|wc、>out.txt）
 *  - 以 # 开头的词视为注释，忽略到行尾
 * 返回 token 个数；出错返回 -1（已释放内部产生的字符串）。
 */
static int tokenize(const char *line, char **tokens, int max_tokens)
{
    char *buf = safe_malloc(MAX_LINE);
    int blen = 0;
    int has_token = 0;
    int count = 0;
    size_t i = 0;

    while (line[i] != '\0') {
        unsigned char c = (unsigned char)line[i];

        if (isspace(c)) {
            if (flush_token(tokens, &count, max_tokens, buf, &blen, &has_token) < 0)
                goto fail;
            i++;
            continue;
        }

        if (c == '|' || c == '<') {
            if (flush_token(tokens, &count, max_tokens, buf, &blen, &has_token) < 0)
                goto fail;
            if (push_meta(tokens, &count, max_tokens, c == '|' ? "|" : "<") < 0)
                goto fail;
            i++;
            continue;
        }

        if (c == '>') {
            if (flush_token(tokens, &count, max_tokens, buf, &blen, &has_token) < 0)
                goto fail;
            if (line[i + 1] == '>') {
                if (push_meta(tokens, &count, max_tokens, ">>") < 0)
                    goto fail;
                i += 2;
            } else {
                if (push_meta(tokens, &count, max_tokens, ">") < 0)
                    goto fail;
                i++;
            }
            continue;
        }

        if (c == '#' && blen == 0 && has_token == 0)   /* 词首的 # 开始注释 */
            break;

        if (c == '\'') {                /* 单引号：内部完全字面 */
            has_token = 1;
            i++;
            while (line[i] != '\0' && line[i] != '\'') {
                if (blen >= MAX_LINE - 1) {
                    fprintf(stderr, "minishell: token too long\n");
                    goto fail;
                }
                buf[blen++] = line[i++];
            }
            if (line[i] != '\'') {
                fprintf(stderr, "minishell: syntax error: unmatched single quote\n");
                goto fail;
            }
            i++;
            continue;
        }

        if (c == '"') {                 /* 双引号：\" \\ \$ \` 可转义 */
            has_token = 1;
            i++;
            while (line[i] != '\0' && line[i] != '"') {
                if (line[i] == '\\' && line[i + 1] != '\0' &&
                    strchr("\"\\$`", line[i + 1]) != NULL) {
                    i++;
                }
                if (blen >= MAX_LINE - 1) {
                    fprintf(stderr, "minishell: token too long\n");
                    goto fail;
                }
                buf[blen++] = line[i++];
            }
            if (line[i] != '"') {
                fprintf(stderr, "minishell: syntax error: unmatched double quote\n");
                goto fail;
            }
            i++;
            continue;
        }

        if (c == '\\') {                /* 引号外的反斜杠转义下一个字符 */
            i++;
            if (line[i] == '\0')
                break;
            if (blen >= MAX_LINE - 1) {
                fprintf(stderr, "minishell: token too long\n");
                goto fail;
            }
            buf[blen++] = line[i++];
            has_token = 1;
            continue;
        }

        if (blen >= MAX_LINE - 1) {
            fprintf(stderr, "minishell: token too long\n");
            goto fail;
        }
        buf[blen++] = line[i++];
        has_token = 1;
    }

    if (flush_token(tokens, &count, max_tokens, buf, &blen, &has_token) < 0)
        goto fail;

    free(buf);
    return count;

fail:
    free(buf);
    for (int k = 0; k < count; k++)
        free(tokens[k]);
    return -1;
}

/*
 * 解析一个命令段（两个 | 或 | 与行尾之间）：
 * 识别 < > >> 与文件名，其余 token 作为 argv。
 */
static int parse_command(char **tokens, int start, int end, struct command *cmd)
{
    memset(cmd, 0, sizeof(*cmd));

    int cap = 8;
    cmd->argv = safe_malloc(sizeof(char *) * (size_t)cap);
    cmd->argc = 0;
    cmd->redir_count = 0;

    for (int i = start; i < end; i++) {
        char *tok = tokens[i];

        if (strcmp(tok, "<") == 0 || strcmp(tok, ">") == 0 || strcmp(tok, ">>") == 0) {
            if (i + 1 >= end || is_meta_token(tokens[i + 1])) {
                fprintf(stderr, "minishell: syntax error near unexpected token `%s'\n", tok);
                goto fail;
            }
            if (cmd->redir_count >= MAX_REDIRS) {
                fprintf(stderr, "minishell: too many redirections (max %d)\n", MAX_REDIRS);
                goto fail;
            }
            struct redir *r = &cmd->redirs[cmd->redir_count];
            if (tok[0] == '<')
                r->type = REDIR_IN;
            else if (tok[1] == '>')
                r->type = REDIR_APPEND;
            else
                r->type = REDIR_OUT;
            r->filename = xstrdup(tokens[i + 1]);
            cmd->redir_count++;
            i++;
            continue;
        }

        if (cmd->argc + 1 >= cap) {
            cap *= 2;
            cmd->argv = safe_realloc(cmd->argv, sizeof(char *) * (size_t)cap);
        }
        if (cmd->argc + 1 >= MAX_ARGS) {
            fprintf(stderr, "minishell: too many arguments (max %d)\n", MAX_ARGS - 1);
            goto fail;
        }
        cmd->argv[cmd->argc++] = xstrdup(tok);
    }

    cmd->argv[cmd->argc] = NULL;
    return 0;

fail:
    free_command(cmd);
    return -1;
}

/* 按 | 把 token 序列切成若干命令段 */
static int parse_pipeline(char **tokens, int ntok, struct pipeline *pl)
{
    memset(pl, 0, sizeof(*pl));

    int start = 0;
    for (int i = 0; i <= ntok; i++) {
        if (i != ntok && strcmp(tokens[i], "|") != 0)
            continue;

        if (i == start) {
            fprintf(stderr, "minishell: syntax error near unexpected token `|'\n");
            goto fail;
        }
        if (pl->cmd_count >= MAX_CMDS) {
            fprintf(stderr, "minishell: too many commands in pipeline (max %d)\n", MAX_CMDS);
            goto fail;
        }
        if (parse_command(tokens, start, i, &pl->cmds[pl->cmd_count]) < 0)
            goto fail;
        pl->cmd_count++;
        start = i + 1;
    }
    return 0;

fail:
    free_pipeline(pl);
    return -1;
}

int parse_line(char *line, struct pipeline *pl)
{
    memset(pl, 0, sizeof(*pl));

    char **tokens = safe_malloc(sizeof(char *) * MAX_TOKENS);
    int ntok = tokenize(line, tokens, MAX_TOKENS);
    if (ntok < 0) {
        /* tokenize 已释放它产生过的字符串，这里只还数组本身 */
        free(tokens);
        return -1;
    }
    if (ntok == 0) {
        free(tokens);
        return 0;
    }

    int rc = parse_pipeline(tokens, ntok, pl);
    free_token_array(tokens, ntok);
    return rc;
}
