/* =============================================================================
 * File        : minishell.h
 * Author      : Allen Stanley
 * Date        : March 09, 2025
 * Description : Shared constants, macros, data structures, and function
 *               prototypes for the minishell project.
 * ============================================================================= */

#ifndef MAIN_H
#define MAIN_H

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>

/* Buffer sizes */
#define INPUT_SIZE      1024
#define COMMAND_SIZE    256
#define PROMPT_SIZE     256
#define MAX_ARGS        64
#define MAX_PIPE_CMDS   32
#define MAX_LINE_LEN    256

/* Command classification return values for check_command_type() */
#define BUILTIN         1
#define EXTERNAL        2
#define NO_COMMAND      3

/* ANSI terminal colour codes — wrap text, end with RESET */
#define ANSI_COLOR_RED     "\x1b[31m"
#define ANSI_COLOR_GREEN   "\x1b[32m"
#define ANSI_COLOR_YELLOW  "\x1b[33m"
#define ANSI_COLOR_BLUE    "\x1b[34m"
#define ANSI_COLOR_MAGENTA "\x1b[35m"
#define ANSI_COLOR_CYAN    "\x1b[36m"
#define ANSI_COLOR_RESET   "\x1b[0m"

/* Linked list node for tracking stopped (Ctrl+Z) background jobs */
typedef struct linked_list {
    int  pid;
    char command[INPUT_SIZE];
    struct linked_list *link;
} SLL;

/* Function prototypes */
void  scan_input(char *prompt, char *input_string);
char *get_command(char *input_string, char *out_buf, size_t buf_size);
int   check_command_type(char *command);
void  execute_internal_commands(char *input_string);
void  signal_handler(int sig_num);

#endif /* MAIN_H */