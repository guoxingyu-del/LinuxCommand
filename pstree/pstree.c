#include <stdio.h>
#include <assert.h>
#include <dirent.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

#define TREE_NODES 1000

typedef struct {
    int pid, ppid, num_children, num_tasks;
    char name[256];
    int children[128];
    int tasks[128];
} Node;

Node tree[TREE_NODES];

int pflag = 0, nflag = 0, Vflag = 0;

/* Function to get the position of current task in tasks */
int get_correct_position(int* pids, int pid, int size) {
    if (nflag) {
        for (int i = 0; i < size; i++) {
            if (pid < pids[i]) {
                return i;
            }
        }
    }
    return size;
}

/* Function to validate the path is a process directory or not */
int is_process(const char* name) {
    size_t len = strlen(name);
    for (size_t i = 0; i < len; i++) {
        if (name[i] < '0' || name[i] > '9') {
            return 0;
        }
    }
    return 1;
}

/* Function to get the process infomation */
void get_process_info(FILE* fp, Node* pnode) {
    char buffer[256];

    while ((fgets(buffer, sizeof(buffer), fp)) != NULL) {
        if (strncmp(buffer, "Name:", strlen("Name:")) == 0) {
            /* +1 means skip the \t after : */
            char* info = buffer + strlen("Name:") + 1;
            strncpy(pnode->name, info, strlen(info) - 1);
        } else if (strncmp(buffer, "PPid:", strlen("PPid:")) == 0) {
            char* info = buffer + strlen("PPid:") + 1;
            pnode->ppid = strtol(info, NULL, 0);
        } else if (strncmp(buffer, "Pid:", strlen("Pid:")) == 0) {
            char* info = buffer + strlen("Pid:") + 1;
            pnode->pid = strtol(info, NULL, 0);
        }
    }
}

/* Function to get tasks information of a process */
void get_tasks_info(DIR* task, Node* pnode) {
    struct dirent* entry;
    while ((entry = readdir(task)) != NULL) {
        int ptask = strtol(entry->d_name, NULL, 0);
        if (ptask == 0 || ptask == pnode->pid) continue;
        int position = get_correct_position(pnode->tasks, ptask, pnode->num_tasks);
        for (int i = pnode->num_tasks; i >= position + 1; i--) {
            pnode->tasks[i] = pnode->tasks[i - 1];
        }
        pnode->tasks[position] = ptask;
        pnode->num_tasks++;
    }
}

/* Function to initialize the root of the process tree */
void init_tree(Node* pnode, int number) {
    for (int i = 0; i < number; i++, pnode++) {
        pnode->pid = 0;
        pnode->num_children = 0;
        pnode->num_tasks = 0;
    }
}

/* Function to get the index in the process tree by pid */
int get_index(Node* pnode, int number, int pid) {
    for (int i = 0; i < number; i++) {
        if (pid == pnode[i].pid) {
            return i;
        }
    }
    return -1;
}

/* Function to get the bits of a number */
int get_bits(int number) {
    int res = 0;
    while (number > 0) {
        number /= 10;
        res++;
    }
    return res;
}

/* Function to print the process tree */
void dfs(Node* pnode, int depth, Node* cur, int number, int* points, int* is_last) {
    int flag = 1;
    for (int i = 0; i < cur->num_children; i++) {
        flag = 0;
        int cpid = cur->children[i];
        /* Print only systemd */
        if (cpid == 2) continue;
        int c_index = get_index(pnode, number, cpid);
        if (i > 0) {
            for (int j = 0; j < depth; j++) {
                for (int k = 0; k < points[j]; k++) {
                    printf(" ");
                }
                if (j == depth - 1) {
                    if (i == cur->num_children - 1) {
                        printf(" \u2514\u2500");
                        is_last[j] = 1;
                    } else {
                        printf(" \u251C\u2500");
                        is_last[j] = 0;
                    }
                } else if (!is_last[j]) {
                    printf(" \u2502 ");
                } else {
                    printf("   ");
                }
            }
        } else if (depth > 0) {
            if (cur->num_children == 1) {
                printf("\u2500\u2500\u2500");
                is_last[depth - 1] = 1;
            } else {
                printf("\u2500\u252C\u2500");
                is_last[depth - 1] = 0;
            }
        }
        if (pflag) {
            printf("%s(%d)", pnode[c_index].name, pnode[c_index].pid);
            points[depth] = strlen(pnode[c_index].name) + 2 + get_bits(pnode[c_index].pid);
        } else {
            printf("%s", pnode[c_index].name);
            points[depth] = strlen(pnode[c_index].name);
        }
        dfs(pnode, depth + 1, &pnode[c_index], number, points, is_last);
    }
    /* The last child process prints the corresponding thread */
    if (cur->num_children == 0 && cur->num_tasks > 0) {
        if (!pflag) {
            printf("\u2500\u2500\u2500");
            if (cur->num_tasks == 1) {
                printf("{%s}", cur->name);
            } else {
                printf("%d*[{%s}]", cur->num_tasks, cur->name);
            }
        } else {
            flag = 0;
            for (int i = 0; i < cur->num_tasks; i++) {
                if (i == 0) {
                    if (cur->num_tasks > 1) {
                        printf("\u2500\u252C\u2500");
                    } else {
                        printf("\u2500\u2500\u2500");
                    }
                } else {
                    for (int j = 0; j < depth; j++) {
                        for (int k = 0; k < points[j]; k++) {
                            printf(" ");
                        }
                        if (j == depth - 1) {
                            if (i == cur->num_tasks - 1) {
                                printf(" \u2514\u2500");
                            } else {
                                printf(" \u251C\u2500");
                            }
                        } else if (!is_last[j]) {
                            printf(" \u2502 ");
                        } else {
                            printf("   ");
                        }
                    }
                }
                printf("{%s}(%d)\n", cur->name, cur->tasks[i]);
            }
        }
    }
    
    if (flag) printf("\n");
}

/* Function to record the child nodes corresponding to the parent node */
void get_children(Node* pnode, int number) {
    Node* cur = pnode + 1;
    for (int i = 1; i < number; i++, cur++) {
        int ppid = cur->ppid;
        int p_index = get_index(pnode, number, ppid);
        int number = pnode[p_index].num_children;
        int position = get_correct_position(pnode[p_index].children, cur->pid, number);
        for (int j = number; j >= position + 1; j--) {
            pnode[p_index].children[j] = pnode[p_index].children[j - 1];
        }
        pnode[p_index].children[position] = cur->pid;
        pnode[p_index].num_children += 1;
    }
}

/* Function to get the status path of a process */
void get_status_path(char* dest, const char* src) {
    strncat(dest, "/proc/", strlen("/proc/"));
    strncat(dest, src, strlen(src));
    strncat(dest, "/status", strlen("/status"));
}

/* Function to get the task path of a process */
void get_task_path(char* dest, const char* src) {
    strncat(dest, "/proc/", strlen("/proc/"));
    strncat(dest, src, strlen(src));
    strncat(dest, "/task", strlen("/task"));
}

int main(int argc, char *argv[]) {
    for (int i = 0; i < argc; i++) {
        assert(argv[i]);
        printf("argv[%d] = %s\n", i, argv[i]);
        if ((strncmp(argv[i], "-p", strlen(argv[i])) == 0) || (strncmp(argv[i], "--show-pids", strlen(argv[i])) == 0)) {
            pflag = 1;
        } else if ((strncmp(argv[i], "-n", strlen(argv[i])) == 0) || (strncmp(argv[i], "--numeric-sort", strlen(argv[i])) == 0)) {
            nflag = 1;
        } else if ((strncmp(argv[i], "-V", strlen(argv[i])) == 0) || (strncmp(argv[i], "--version", strlen(argv[i])) == 0)) {
            Vflag = 1;
        }
    }
    assert(!argv[argc]);

    if (Vflag) {
        char content[256] = "This is my pstree V1.0\n";
        write(STDERR_FILENO, content, strlen(content));
        return 0;
    }

    init_tree(tree, TREE_NODES);

    char status_path[256];
    char task_path[256];
    int total_process = 1;
    FILE* status;
    struct dirent* entry;
    DIR* root, *task;
    root = opendir("/proc");
    assert(root != NULL);
    while ((entry = readdir(root)) != NULL) {
        if (is_process(entry->d_name)) {
            memset(status_path, 0, sizeof(status_path));
            get_status_path(status_path, entry->d_name);
            status = fopen(status_path, "r");
            assert(status != NULL);
            get_process_info(status, &tree[total_process]);
            fclose(status);

            memset(task_path, 0, sizeof(task_path));
            get_task_path(task_path, entry->d_name);
            task = opendir(task_path);
            assert(task != NULL);
            get_tasks_info(task, &tree[total_process]);
            closedir(task);

            total_process++;
        }
    }
    closedir(root);
    get_children(tree, total_process);
    Node* cur = tree;
    int points[16];
    int is_last[16];
    for (int i = 0; i < 16; i++) is_last[i] = 0;
    dfs(tree, 0, cur, total_process, points, is_last);
    return 0;
}
