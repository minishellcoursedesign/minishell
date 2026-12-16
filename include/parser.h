#ifndef PARSER_H
#define PARSER_H

#include "shell.h"

/*
 * 命令解析模块
 * 输入一行文本，输出 struct pipeline（可能包含多个命令段、管道和重定向）。
 * 返回 0 成功；-1 语法错误（此时 pipeline 已清空，可直接 free_pipeline）。
 */
int parse_line(char *line, struct pipeline *pl);

/* 释放 pipeline 内部所有动态内存（argv 字符串、重定向文件名等） */
void free_pipeline(struct pipeline *pl);

#endif /* PARSER_H */
