/* =============================================================================
 * File        : get_command.c
 * Author      : Allen Stanley
 * Date        : March 09, 2025
 * Description : Command parsing and classification. Provides get_command(),
 *               check_command_type(), and execute_internal_commands().
 * ============================================================================= */

#include "minishell.h"

static char *builtins[] = {
    "echo", "cd", "pwd", "exit",
    "printf", "read", "pushd", "popd", "dirs", "let", "eval",
    "set", "unset", "export", "declare", "typeset", "readonly",
    "getopts", "source", "exec", "shopt", "caller", "true",
    "type", "hash", "bind", "help", NULL
};

void execute_internal_commands(char *input_string)
{
    /* Work on a copy — strtok is destructive */
    char  temp[INPUT_SIZE];
    strncpy(temp, input_string, INPUT_SIZE - 1);
    temp[INPUT_SIZE - 1] = '\0';

    char *args[MAX_ARGS];
    int   i = 0;

    char *token = strtok(temp, " ");
    while (token != NULL && i < MAX_ARGS - 1)
    {
        args[i++] = token;
        token = strtok(NULL, " ");
    }
    args[i] = NULL;

    if (args[0] == NULL)
        return;

    if (strcmp(args[0], "exit") == 0)
    {
        printf("Exiting minishell...\n");
        fflush(stdout);
        exit(0);
    }
    else if (strcmp(args[0], "pwd") == 0)
    {
        char buffer[INPUT_SIZE];
        if (getcwd(buffer, sizeof(buffer)) != NULL)
            printf("%s\n", buffer);
        else
            perror("pwd");
    }
    else if (strcmp(args[0], "cd") == 0)
    {
        /* cd with no argument goes to $HOME */
        const char *target = (args[1] != NULL) ? args[1] : getenv("HOME");
        if (target == NULL)
            fprintf(stderr, "cd: HOME not set\n");
        else if (chdir(target) != 0)
            perror("cd");
    }
    else if (strcmp(args[0], "echo") == 0)
    {
        for (int j = 1; args[j] != NULL; j++)
        {
            if (j > 1) putchar(' ');
            printf("%s", args[j]);
        }
        putchar('\n');
    }
    else
    {
        fprintf(stderr, "%s: builtin not yet implemented\n", args[0]);
    }
}

/* Extracts the first word of input_string into out_buf */
char *get_command(char *input_string, char *out_buf, size_t buf_size)
{
    size_t i = 0;

    while (i < buf_size - 1 &&
           input_string[i] != ' '  &&
           input_string[i] != '\0' &&
           input_string[i] != '\n')
    {
        out_buf[i] = input_string[i];
        i++;
    }
    out_buf[i] = '\0';

    return out_buf;
}

int check_command_type(char *command)
{
    for (int i = 0; builtins[i] != NULL; i++)
        if (strcmp(builtins[i], command) == 0)
            return BUILTIN;

    /* Treat everything else as EXTERNAL — execvp() searches $PATH.
     * If the command doesn't exist, the child reports the error and exits. */
    return EXTERNAL;
}