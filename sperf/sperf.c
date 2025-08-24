#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <string.h>

char syscalls[128][64];
int syscall_length = 0;
int syscall_time[128];

/* Function to find the index of the system call by name */
int find_position(const char* name) {
    for (int i = 0; i < syscall_length; i++) {
        if (strcmp(name, syscalls[i]) == 0) {
            return i;
        }
    }
    return syscall_length;
}

/* Function to calculate the percentage of time each system call is running */
void compute_percent(int* position) {
    int total_time = 0;
    for (int i = 0; i < syscall_length; i++) {
        total_time += syscall_time[i];
    }
    double result[5];
    for (int i = 0; i < syscall_length; i++) {
        double cur_percent = syscall_time[i] * 100 / total_time;
        for (int j = 0; j < 5; j++) {
            if (cur_percent > result[j]) {
                for (int k = 4; k >= j + 1; k--) {
                    result[k] = result[k - 1];
                    position[k] = position[k - 1];
                }
                result[j] = cur_percent;
                position[j] = i;
                break;
            }
        }
    }
}

int main(int argc, char *argv[]) {
    if (argc <= 1) {
        printf("usage: ./sperf commmand\n");
        exit(1);
    }

    char* exec_argv[argc + 2];
    exec_argv[0] = "strace";
    exec_argv[1] = "-T";
    for (int i = 1; i < argc; i++) {
        exec_argv[i + 1] = argv[i];
    }
    exec_argv[argc + 1] = NULL;
    char *exec_envp[] = { "PATH=/bin", NULL, };

    int fd[2];
    if (pipe(fd) != 0) {
        printf("can not create the pipe\n");
        exit(-1);
    }
    if (fork() == 0) {
        close(STDERR_FILENO);
        dup(fd[1]);
        close(fd[0]);
        close(fd[1]);

        execve("strace",          exec_argv, exec_envp);
        execve("/bin/strace",     exec_argv, exec_envp);
        execve("/usr/bin/strace", exec_argv, exec_envp);
    }
    close(fd[1]);

    char buf;
    /* state = 1: ready to read the name of syscall, read a '(' go to state 2 */
    /* state = 2: finish to read the name, read a '<' go to state 3 */
    /* state = 3: ready to read the second time of syscall, read a '.' go to state 4 */
    /* state = 4: ready to read the microsecond time of syscall, read a '>' go to state 5 */
    /* state = 5: finish to read the time, read a '\n' go to 1 */
    int state = 1;
    char name[128];
    int name_length = 0;
    memset(name, 0, sizeof(name));
    int cur_position = -1;
    int cur_time = 0;
    while (read(fd[0], &buf, 1) > 0) {
        if (state == 1) {
            if (buf == '(') {
                name[name_length] = '\0';
                cur_position = find_position(name);
                if (cur_position == syscall_length) {
                    strcpy(syscalls[cur_position], name);
                    syscall_length++;
                }
                name_length = 0;
                memset(name, 0, sizeof(name));
                state = 2;
            }
            else {
                name[name_length++] = buf;
            }
        }
        else if (state == 2) {
            if (buf == '<') {
                state = 3;
            }
        }
        else if (state == 3) {
            if (buf == '.') {
                name[name_length] = '\0';
                cur_time += atoi(name) * 1000000;
                name_length = 0;
                memset(name, 0, sizeof(name));
                state = 4;
            }
            else {
                name[name_length++] = buf;
            }
        }
        else if (state == 4) {
            if (buf == '>') {
                name[name_length] = '\0';
                cur_time += atoi(name);
                name_length = 0;
                memset(name, 0, sizeof(name));
                syscall_time[cur_position] += cur_time;
                cur_position = -1;
                cur_time = 0;
                state = 5;
            }
            else {
                name[name_length++] = buf;
            }
        }
        else if (state == 5) {
            if (buf == '\n') {
                state = 1;
            }
        }
    }

    wait(NULL);
    int total_time = 0;
    for (int i = 0; i < syscall_length; i++) {
        total_time += syscall_time[i];
    }
    int res[5];
    compute_percent(res);
    for (int i = 0; i < 5; i++) {
        printf("%s (%d%%)\n", syscalls[res[i]], syscall_time[res[i]] * 100 / total_time);
    }
}
