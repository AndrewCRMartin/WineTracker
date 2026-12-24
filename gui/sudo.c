/**
 * \file   sudo.c
 * \brief  Running commands as root (or another user) with sudo, asking
 *         for the user's password only when sudo wants it.
 *
 * sudo is run on a pseudo-terminal of its own, as some systems only let
 * it run from a terminal (requiretty), and it reads the password from
 * there; the terminal does not echo, so the password is never in what
 * sudo and the command write. When sudo prompts (with a prompt of our
 * own, SUDO_PROMPT), the password is asked for with the function given
 * to SudoSetAsk(), and
 * kept until winemanager ends, so it is only asked for once; if sudo
 * does not accept it, it is asked for again. If sudo does not need it
 * (the rules say NOPASSWD, or it was given recently), nothing is asked.
 *
 * The commands are given no input; anything they need is in files. The
 * environment variable WINEMANAGER_SUDO names a different program to
 * use instead of sudo (for testing).
 */

#include <errno.h>
#include <pty.h>
#include <signal.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <utmp.h>
#include <sys/wait.h>
#include "sudo.h"

/** The prompt sudo is told to use, to tell when it wants the password. */
#define SUDO_PROMPT "[winemanager-sudo-password]"

/** The function that asks for the password. */
static SudoAskFunc gAsk     = NULL;
/** The data given to it. */
static gpointer    gAskData = NULL;

/** The password, once given, or NULL. */
static char *gPassword = NULL;

/**
 * \brief  Sets the function that asks the user for their password.
 * \param[in] ask   The function
 * \param[in] data  Data passed to it
 */
void SudoSetAsk(SudoAskFunc ask, gpointer data)
{
    gAsk     = ask;
    gAskData = data;
}

/**
 * \brief  Wipes and frees a password.
 * \param[in] password  The password (may be NULL)
 */
void SudoFreePassword(char *password)
{
    if(password == NULL)
        return;
    explicit_bzero(password, strlen(password));
    g_free(password);
}

/**
 * \brief  Forgets the password kept, e.g. when sudo did not accept it.
 */
void SudoForget(void)
{
    SudoFreePassword(gPassword);
    gPassword = NULL;
}

/**
 * \brief  Opens a pseudo-terminal that does not echo what is typed, so
 *         that the password never comes back in sudo's output.
 * \param[out] master  The end winemanager reads and writes
 * \param[out] slave   The end sudo is given
 * \return  TRUE if it was opened
 */
static gboolean OpenTerminal(int *master, int *slave)
{
    struct termios settings;

    *master = *slave = -1;
    if(openpty(master, slave, NULL, NULL, NULL) < 0)
        return(FALSE);
    if(tcgetattr(*slave, &settings) == 0)
    {
        settings.c_lflag &= ~(ECHO | ECHONL);
        tcsetattr(*slave, TCSANOW, &settings);
    }
    return(TRUE);
}

/**
 * \brief  Starts sudo on a pseudo-terminal of its own.
 * \param[in]  asUser   User to run the command as, or NULL for root
 * \param[in]  command  The command and its arguments, ending with NULL
 * \param[out] master   The terminal, to read from and write to
 * \param[out] error    Set to the reason if sudo cannot be started
 * \return  sudo's process id, or -1
 */
static pid_t StartSudo(const char *asUser, const char * const *command,
                       int *master, GString *error)
{
    const char *sudo = g_getenv("WINEMANAGER_SUDO");
    GPtrArray  *args = g_ptr_array_new();
    pid_t       pid;
    int         slave = -1;
    int         i;

    g_ptr_array_add(args, (gpointer)(sudo ? sudo : "sudo"));
    g_ptr_array_add(args, "-p");
    g_ptr_array_add(args, SUDO_PROMPT);
    if(asUser != NULL)
    {
        g_ptr_array_add(args, "-u");
        g_ptr_array_add(args, (gpointer)asUser);
    }
    g_ptr_array_add(args, "--");
    for(i = 0; command[i] != NULL; i++)
        g_ptr_array_add(args, (gpointer)command[i]);
    g_ptr_array_add(args, NULL);

    pid = OpenTerminal(master, &slave) ? fork() : -1;
    if(pid == 0)
    {
        close(*master);
        if(login_tty(slave) == 0)
            execvp(args->pdata[0], (char **)args->pdata);
        _exit(127);
    }
    if(pid < 0)
        g_string_printf(error, "Cannot start sudo: %s", g_strerror(errno));
    if(slave >= 0)
        close(slave);
    g_ptr_array_free(args, TRUE);
    return(pid);
}

/**
 * \brief  Answers sudo's prompt with the password, asking the user for
 *         it if it is not known, or again if sudo did not accept it.
 * \param[in]  master  sudo's terminal
 * \param[in]  again   TRUE if sudo has prompted before
 * \param[out] error   Set to the reason if there is no password
 * \return  TRUE if the password was given to sudo
 */
static gboolean AnswerPrompt(int master, gboolean again, GString *error)
{
    if(again)
        SudoForget();
    if((gPassword == NULL) && (gAsk != NULL))
        gPassword = gAsk(again, gAskData);
    if(gPassword == NULL)
    {
        g_string_printf(error, "Your password is needed (for sudo) to do "
                        "that.");
        return(FALSE);
    }
    if((write(master, gPassword, strlen(gPassword)) < 0) ||
       (write(master, "\n", 1) != 1))
    {
        g_string_printf(error, "Cannot give sudo the password.");
        return(FALSE);
    }
    return(TRUE);
}

/**
 * \brief  Reads what sudo and the command write, answering sudo's
 *         prompts, until they finish.
 * \param[in]  master  sudo's terminal
 * \param[out] output  What was written after the last prompt
 * \param[out] error   Set to the reason if the password was not given
 * \return  TRUE unless the password was not given
 */
static gboolean Converse(int master, GString *output, GString *error)
{
    char     buffer[4096];
    int      prompts = 0;
    ssize_t  n;

    while(((n = read(master, buffer, sizeof(buffer))) > 0) ||
          ((n < 0) && (errno == EINTR)))
    {
        if(n < 0)
            continue;
        g_string_append_len(output, buffer, n);
        if(g_str_has_suffix(output->str, SUDO_PROMPT))
        {
            g_string_truncate(output, 0);   /* drop sudo's lecture etc. */
            if(!AnswerPrompt(master, prompts++ > 0, error))
                return(FALSE);
        }
    }
    return(TRUE);
}

/**
 * \brief  Runs a command with sudo, as root or another user. The user's
 *         password is asked for only if sudo wants it.
 * \param[in]  asUser   User to run it as, or NULL for root
 * \param[in]  command  The command and its arguments, ending with NULL
 * \param[out] error    Set to the reason (with what the command said)
 *                      if it did not work
 * \return  TRUE if the command ran and succeeded
 */
gboolean SudoRun(const char *asUser, const char * const *command,
                 GString *error)
{
    GString *output = g_string_new(NULL);
    int      master = -1;
    int      status = 0;
    pid_t    pid    = StartSudo(asUser, command, &master, error);
    gboolean ok     = (pid > 0);

    if(ok && !(ok = Converse(master, output, error)))
        kill(pid, SIGTERM);
    /* wait before closing the terminal: closing it hangs up on a command
       that has closed its output but not yet finished */
    if(pid > 0)
        waitpid(pid, &status, 0);
    if(master >= 0)
        close(master);

    if(ok && !(WIFEXITED(status) && (WEXITSTATUS(status) == 0)))
    {
        ok = FALSE;
        g_strdelimit(output->str, "\r", ' ');
        g_strstrip(output->str);
        if(strstr(output->str, "incorrect password") != NULL)
            SudoForget();
        g_string_printf(error, "%s failed%s%s", command[0],
                        *output->str ? ": " : ".", output->str);
    }
    g_string_free(output, TRUE);
    return(ok);
}
