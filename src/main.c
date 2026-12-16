#include "shell.h"
#include "banner.h"

int main(void)
{
    init_shell();       /* 安装信号处理、初始化环境变量 */
    print_banner();      /* 打印欢迎横幅 */
    shell_loop();       /* REPL 主循环，EOF / exit 时返回 */
    shell_cleanup();    /* 退出前清理 */
    return g_last_status;
}
