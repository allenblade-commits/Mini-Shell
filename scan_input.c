/* =============================================================================
 * File        : scan_input.c
 * Author      : Allen Stanley
 * Date        : March 09, 2025
 * Description : Core shell runtime — signal handling, stopped-job list,
 *               pipe execution, and the main read-eval-print loop.
 * ============================================================================= */

#include "minishell.h"

extern char prompt[PROMPT_SIZE];

/* fg_pid is volatile sig_atomic_t because it is written in the main loop
 * and read inside signal_handler() — must be atomically accessible */
static volatile sig_atomic_t fg_pid      = 0;
static volatile sig_atomic_t got_sigint  = 0;
static volatile sig_atomic_t stopped_pid = 0;
static int                   last_status = 0;

/* Stores the running foreground command so SIGTSTP can name it in the SLL */
static char fg_command[INPUT_SIZE] = {0};

/* ---------- Stopped-job SLL ---------- */

static SLL *head = NULL;

static void insert_at_first(int pid, const char *command)
{
    SLL *node = (SLL *)malloc(sizeof(SLL));
    if (node == NULL) { perror("malloc"); return; }
    node->pid = pid;
    strncpy(node->command, command, INPUT_SIZE - 1);
    node->command[INPUT_SIZE - 1] = '\0';
    node->link = head;
    head = node;
}

static void delete_at_first(void)
{
    if (head == NULL) return;
    SLL *tmp = head;
    head = head->link;
    free(tmp);
}

static void print_list(void)
{
    SLL *tmp     = head;
    int  job_num = 1;
    while (tmp != NULL)
    {
        printf("[%d] Stopped\t%s\n", job_num++, tmp->command);
        tmp = tmp->link;
    }
}

/* ---------- Helpers ---------- */

/* Splits input_string by spaces into argv[]; modifies input_string via strtok */
static int parse_args(char *input_string, char **argv, int max_args)
{
    int   i     = 0;
    char *token = strtok(input_string, " ");
    while (token != NULL && i < max_args - 1)
    {
        argv[i++] = token;
        token = strtok(NULL, " ");
    }
    argv[i] = NULL;
    return i;
}

/* ---------- Pipe execution ---------- */

static void n_pipe(char *input_string)
{
    char *commands[MAX_PIPE_CMDS];
    int   num_cmds = 0;

    char *token = strtok(input_string, "|");
    while (token != NULL && num_cmds < MAX_PIPE_CMDS)
    {
        while (*token == ' ') token++;
        commands[num_cmds++] = token;
        token = strtok(NULL, "|");
    }

    if (num_cmds == 0) return;

    /* Heap-allocated to avoid VLA stack overflow with many pipe stages */
    int *pipefds = (int *)malloc(2 * (num_cmds - 1) * sizeof(int));
    if (pipefds == NULL) { perror("malloc"); return; }

    for (int i = 0; i < num_cmds - 1; i++)
    {
        if (pipe(pipefds + i * 2) < 0)
        {
            perror("pipe");
            free(pipefds);
            return;
        }
    }

    for (int i = 0; i < num_cmds; i++)
    {
        char  cmd_copy[INPUT_SIZE];
        strncpy(cmd_copy, commands[i], INPUT_SIZE - 1);
        cmd_copy[INPUT_SIZE - 1] = '\0';

        char *argv[MAX_ARGS];
        parse_args(cmd_copy, argv, MAX_ARGS);

        pid_t cpid = fork();
        if (cpid < 0) { perror("fork"); continue; }

        if (cpid == 0)
        {
            if (i < num_cmds - 1)
                dup2(pipefds[i * 2 + 1], STDOUT_FILENO);
            if (i > 0)
                dup2(pipefds[(i - 1) * 2], STDIN_FILENO);

            for (int j = 0; j < 2 * (num_cmds - 1); j++)
                close(pipefds[j]);

            execvp(argv[0], argv);
            perror("execvp");
            exit(1);
        }
    }

    for (int i = 0; i < 2 * (num_cmds - 1); i++)
        close(pipefds[i]);

    for (int i = 0; i < num_cmds; i++)
        wait(NULL);

    free(pipefds);
}

/* ---------- Signal handler ---------- */

void signal_handler(int signum)
{
    if (signum == SIGINT)
    {
        if (fg_pid == 0)
            got_sigint = 1;
        /* Signal is delivered to the whole foreground process group automatically.
         * The main loop detects got_sigint and reprints the prompt — no printf here. */
    }
    else if (signum == SIGTSTP)
    {
        if (fg_pid > 0)
        {
            /* Record PID for the main loop to insert into SLL (malloc not signal-safe).
             * Clear fg_pid so the main loop knows the child is no longer foreground. */
            stopped_pid = fg_pid;
            fg_pid = 0;
            /* Terminal driver already sent SIGTSTP to the child — no kill() needed.
             * The main loop will reprint the prompt after waitpid() returns. */
        }
    }
    else if (signum == SIGCHLD)
    {
        /* Only reap FINISHED children — no WUNTRACED.
         * Stopped children are collected by waitpid(WUNTRACED) in the main loop. */
        int   st;
        pid_t p;
        while ((p = waitpid(-1, &st, WNOHANG)) > 0)
        {
            (void)p;
            (void)st;
        }
    }
}

/* ---------- Main shell loop ---------- */

void scan_input(char *prompt, char *input_string)
{
    signal(SIGINT,  signal_handler);
    signal(SIGTSTP, signal_handler);
    signal(SIGCHLD, signal_handler);

    char command[COMMAND_SIZE];

    while (1)
    {
        printf("%s ", prompt);
        fflush(stdout);

        /* scanf returns <= 0 when interrupted by a signal (EINTR) or on EOF.
         * In both cases we restart the loop — signals set their flags above,
         * and the loop top will reprint the prompt exactly once. */
        if (scanf(" %1023[^\n]", input_string) != 1)
        {
            if (feof(stdin))
            {
                printf("\n");
                exit(0);
            }
            /* Interrupted by signal — drain any partial input and loop back */
            clearerr(stdin);

            /* If Ctrl+Z stopped a child, insert it into the SLL now */
            if (stopped_pid > 0)
            {
                insert_at_first((int)stopped_pid, fg_command);
                stopped_pid = 0;
                fg_command[0] = '\0';
            }

            /* If Ctrl+C with no child, just reprint prompt (loop does it) */
            got_sigint = 0;
            continue;
        }

        /* PS1= prompt change */
        if (strncmp(input_string, "PS1=", 4) == 0)
        {
            if (input_string[4] != '\0' && input_string[4] != ' ')
            {
                strncpy(prompt, input_string + 4, PROMPT_SIZE - 1);
                prompt[PROMPT_SIZE - 1] = '\0';
            }
            else
            {
                printf("PS1: bad assignment\n");
            }
            continue;
        }

        /* Drain the stopped_pid flag set by SIGTSTP handler */
        if (stopped_pid > 0)
        {
            insert_at_first((int)stopped_pid, fg_command);
            stopped_pid = 0;
            fg_command[0] = '\0';
        }

        get_command(input_string, command, COMMAND_SIZE);

        /* Job control */
        if (strcmp(command, "jobs") == 0)
        {
            print_list();
            continue;
        }
        else if (strcmp(command, "fg") == 0)
        {
            if (head != NULL)
            {
                int resume_pid = head->pid;
                strncpy(fg_command, head->command, INPUT_SIZE - 1);
                delete_at_first();

                /* Block SIGCHLD so the handler cannot reap this child with
                 * WNOHANG before our waitpid(WUNTRACED) below gets to it */
                sigset_t block_chld, prev_mask;
                sigemptyset(&block_chld);
                sigaddset(&block_chld, SIGCHLD);
                sigprocmask(SIG_BLOCK, &block_chld, &prev_mask);

                fg_pid = resume_pid;
                kill(resume_pid, SIGCONT);
                waitpid(resume_pid, &last_status, WUNTRACED);
                fg_pid = 0;

                sigprocmask(SIG_SETMASK, &prev_mask, NULL);

                if (WIFSTOPPED(last_status) && stopped_pid == 0)
                    insert_at_first(resume_pid, fg_command);
            }
            continue;
        }
        else if (strcmp(command, "bg") == 0)
        {
            if (head != NULL)
                kill(head->pid, SIGCONT);
            continue;
        }

        /* Special variable expansions */
        if (strstr(input_string, "echo $?") != NULL)
        {
            printf("%d\n", WEXITSTATUS(last_status));
            continue;
        }
        if (strstr(input_string, "echo $$") != NULL)
        {
            printf("%d\n", (int)getpid());
            continue;
        }
        if (strstr(input_string, "echo $SHELL") != NULL)
        {
            const char *sh = getenv("SHELL");
            if (sh) printf("%s\n", sh);
            continue;
        }

        int command_type = check_command_type(command);

        if (command_type == BUILTIN)
        {
            execute_internal_commands(input_string);
        }
        else if (command_type == EXTERNAL)
        {
            if (strchr(input_string, '|') != NULL)
            {
                /* n_pipe() uses strtok — pass a copy to avoid corrupting input_string */
                char pipe_copy[INPUT_SIZE];
                strncpy(pipe_copy, input_string, INPUT_SIZE - 1);
                pipe_copy[INPUT_SIZE - 1] = '\0';
                n_pipe(pipe_copy);
            }
            else
            {
                pid_t pid = fork();
                if (pid < 0)
                {
                    perror("fork");
                }
                else if (pid == 0)
                {
                    signal(SIGINT,  SIG_DFL);
                    signal(SIGTSTP, SIG_DFL);

                    char  exec_copy[INPUT_SIZE];
                    strncpy(exec_copy, input_string, INPUT_SIZE - 1);
                    exec_copy[INPUT_SIZE - 1] = '\0';

                    char *argv[MAX_ARGS];
                    parse_args(exec_copy, argv, MAX_ARGS);

                    execvp(argv[0], argv);
                    if (errno == ENOENT)
                        fprintf(stderr, "%s: command not found\n", argv[0]);
                    else
                        perror(argv[0]);
                    exit(1);
                }
                else
                {
                    strncpy(fg_command, input_string, INPUT_SIZE - 1);
                    fg_command[INPUT_SIZE - 1] = '\0';

                    /* Block SIGCHLD so the handler cannot reap this child before
                     * our waitpid(WUNTRACED) below does */
                    sigset_t block_chld, prev_mask;
                    sigemptyset(&block_chld);
                    sigaddset(&block_chld, SIGCHLD);
                    sigprocmask(SIG_BLOCK, &block_chld, &prev_mask);

                    fg_pid = pid;
                    waitpid(pid, &last_status, WUNTRACED);
                    fg_pid = 0;

                    sigprocmask(SIG_SETMASK, &prev_mask, NULL);

                    if (WIFSTOPPED(last_status) && stopped_pid == 0)
                        insert_at_first((int)pid, input_string);
                }
            }
        }
        else
        {
            printf("%s: command not found\n", command);
        }
    }
}