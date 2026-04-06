/* =============================================================================
 * File        : minishell.c
 * Author      : Allen Stanley
 * Date        : March 09, 2025
 * Description : Entry point. Initialises the prompt and hands control to the
 *               main shell loop in scan_input.c.
 * ============================================================================= */

#include "minishell.h"

/* Global prompt — also accessed by signal_handler() in scan_input.c */
char prompt[PROMPT_SIZE] = "minishell$:";

int main(void)
{
    char input_str[INPUT_SIZE];

    system("clear");
    scan_input(prompt, input_str);

    return 0;
}