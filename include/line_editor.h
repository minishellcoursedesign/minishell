#ifndef LINE_EDITOR_H
#define LINE_EDITOR_H

#include <stddef.h>
#include <sys/types.h>

/*
 * 行编辑与历史记录模块
 *
 * - 交互模式下接管终端，支持方向键编辑当前行：
 *     上/下：在历史命令中前后切换（没有下一条时不填充）
 *     左/右：在当前行内左右移动光标
 * - 历史记录来源：当前会话执行过的命令 + 启动时读取 ~/.bash_history
 * - 非交互输入（管道 / 重定向）下退化为 getline 逐行读取，不打印提示符
 */

/* 读取一行命令；成功返回长度（不含结尾 NUL），EOF / 出错返回 -1。
 * 交互模式下会自行打印 prompt（带路径的提示符由 shell_loop.c 通过 build_prompt 生成）。 */
ssize_t read_input_line(char **line, size_t *cap, const char *prompt);

/* 把一条非空命令加入当前会话的历史记录 */
void history_add(const char *line);

/* 清空当前会话的历史记录（读取的 bash 历史也会被清空） */
void history_clear(void);

#endif /* LINE_EDITOR_H */
