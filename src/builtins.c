#include "builtins.h"
#include "signal_env.h"

int is_builtin(const char *cmd)
{
    if (cmd == NULL)
        return 0;
    return strcmp(cmd, "cd") == 0 || strcmp(cmd, "exit") == 0 ||
           strcmp(cmd, "export") == 0 || strcmp(cmd, "unset") == 0 ||
           strcmp(cmd, "env") == 0;
}

int builtin_cd(int argc, char **argv)
{
    const char *dir = NULL;

    if (argc < 2) {
        dir = env_get("HOME");
        if (dir == NULL) {
            fprintf(stderr, "minishell: cd: HOME not set\n");
            return 1;
        }
    } else if (strcmp(argv[1], "-") == 0) {
        dir = env_get("OLDPWD");
        if (dir == NULL) {
            fprintf(stderr, "minishell: cd: OLDPWD not set\n");
            return 1;
        }
        printf("%s\n", dir);
    } else {
        dir = argv[1];
    }

    char oldpwd[PATH_MAX];
    if (getcwd(oldpwd, sizeof(oldpwd)) == NULL)
        oldpwd[0] = '\0';

    if (chdir(dir) != 0) {
        fprintf(stderr, "minishell: cd: %s: %s\n", dir, strerror(errno));
        return 1;
    }

    char newpwd[PATH_MAX];
    if (getcwd(newpwd, sizeof(newpwd)) != NULL) {
        if (oldpwd[0] != '\0')
            env_set("OLDPWD", oldpwd);
        env_set("PWD", newpwd);
    }
    return 0;
}

/* 合法环境变量名：首字符为字母或下划线，其余为字母、数字或下划线 */
static int is_valid_identifier(const char *s, size_t len)
{
    if (len == 0)
        return 0;
    if (!(isalpha((unsigned char)s[0]) || s[0] == '_'))
        return 0;
    for (size_t i = 1; i < len; i++) {
        if (!(isalnum((unsigned char)s[i]) || s[i] == '_'))
            return 0;
    }
    return 1;
}

int builtin_exit(int argc, char **argv)
{
    int code = g_last_status;

    if (argc > 2) {
        fprintf(stderr, "minishell: exit: too many arguments\n");
        return 1;
    }
    if (argc == 2) {
        char *end = NULL;
        errno = 0;
        long v = strtol(argv[1], &end, 10);
        if (argv[1][0] == '\0' || end == argv[1] || *end != '\0' || errno == ERANGE) {
            fprintf(stderr, "minishell: exit: %s: numeric argument required\n", argv[1]);
            code = 2;
        } else {
            code = (int)(v & 0xFF);
        }
    }

    fflush(NULL);
    exit(code);
    return 0;   /* 不会执行到这里 */
}

int builtin_export(int argc, char **argv)
{
    int status = 0;

    if (argc < 2) {
        /* export 不带参数：列出当前环境变量 */
        for (char **e = environ; *e != NULL; e++)
            printf("%s\n", *e);
        return 0;
    }

    for (int i = 1; i < argc; i++) {
        char *arg = argv[i];
        char *eq = strchr(arg, '=');
        size_t namelen = (eq != NULL) ? (size_t)(eq - arg) : strlen(arg);

        if (!is_valid_identifier(arg, namelen)) {
            fprintf(stderr, "minishell: export: `%s': not a valid identifier\n", arg);
            status = 1;
            continue;
        }
        if (eq == NULL) {
            /* export NAME：确保变量存在（已存在则保持原值） */
            if (env_get(arg) == NULL && env_set(arg, "") != 0) {
                fprintf(stderr, "minishell: export: %s: %s\n", arg, strerror(errno));
                status = 1;
            }
            continue;
        }
        *eq = '\0';
        if (env_set(arg, eq + 1) != 0) {
            fprintf(stderr, "minishell: export: %s: %s\n", arg, strerror(errno));
            status = 1;
        }
        *eq = '=';
    }
    return status;
}

int builtin_unset(int argc, char **argv)
{
    int status = 0;
    for (int i = 1; i < argc; i++) {
        if (env_unset(argv[i]) != 0) {
            fprintf(stderr, "minishell: unset: %s: %s\n", argv[i], strerror(errno));
            status = 1;
        }
    }
    return status;
}

int builtin_env(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    for (char **e = environ; *e != NULL; e++)
        printf("%s\n", *e);
    return 0;
}

int run_builtin(int argc, char **argv)
{
    if (argv == NULL || argv[0] == NULL)
        return 0;
    if (strcmp(argv[0], "cd") == 0)
        return builtin_cd(argc, argv);
    if (strcmp(argv[0], "exit") == 0)
        return builtin_exit(argc, argv);
    if (strcmp(argv[0], "export") == 0)
        return builtin_export(argc, argv);
    if (strcmp(argv[0], "unset") == 0)
        return builtin_unset(argc, argv);
    if (strcmp(argv[0], "env") == 0)
        return builtin_env(argc, argv);
    return 0;
}
