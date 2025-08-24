#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>

static int recursive_flag = 0;
static int force_flag = 0;

/* Function to build full path by combining directory and filename */
char* build_path(const char* dir, const char* name) {
    size_t dir_len = strlen(dir);
    size_t name_len = strlen(name);
    char* path = malloc(dir_len + name_len + 2); /* +2 for '/' and '\0' */
    
    if (path == NULL) {
        if (!force_flag) {
            perror("malloc");
        }
        return NULL;
    }
    
    strcpy(path, dir);
    if (dir_len > 0 && dir[dir_len - 1] != '/') {
        strcat(path, "/");
    }
    strcat(path, name);
    
    return path;
}

/* Forward declaration for recursive function */
int remove_item(const char* path);

/* Function to remove directory and all its contents recursively */
int remove_directory(const char* path) {
    DIR* dir;
    struct dirent* entry;
    char* item_path;
    int result = 0;
    
    dir = opendir(path);
    if (dir == NULL) {
        if (!force_flag) {
            perror(path);
        }
        return -1;
    }
    
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        
        item_path = build_path(path, entry->d_name);
        if (item_path == NULL) {
            result = -1;
            continue;
        }
        
        if (remove_item(item_path) == -1) {
            result = -1;
        }
        
        free(item_path);
    }
    
    closedir(dir);
    
    if (rmdir(path) == -1) {
        if (!force_flag) {
            perror(path);
        }
        result = -1;
    }
    
    return result;
}

/* Function to prompt user for confirmation */
int prompt_user(const char* path, const char* type) {
    char response;
    
    if (force_flag) {
        return 1;
    }
    
    printf("rm: remove %s '%s'? ", type, path);
    fflush(stdout);
    
    response = getchar();
    
    if (response != '\n') {
        int c;
        while ((c = getchar()) != '\n' && c != EOF);
    }
    
    return (response == 'y' || response == 'Y');
}

/* Function to check if file is write-protected */
int is_write_protected(const char* path) {
    struct stat st;
    
    if (stat(path, &st) == -1) {
        return 0;
    }
    
    return !(st.st_mode & S_IWUSR);
}

/* Main function to remove a single item (file or directory) */
int remove_item(const char* path) {
    struct stat st;
    int result;
    
    if (lstat(path, &st) == -1) {
        if (!force_flag) {
            perror(path);
        }
        return -1;
    }
    
    if (S_ISDIR(st.st_mode)) {
        /* Directory */
        if (!recursive_flag) {
            if (!force_flag) {
                fprintf(stderr, "rm: cannot remove '%s': Is a directory\n", path);
            }
            return -1;
        }
        
        /* Prompt for directory removal if not in force mode */
        if (!prompt_user(path, "directory")) {
            return 0;
        }
        
        return remove_directory(path);
        
    } else {
        /* Regular file, symbolic link, or other file types */
        
        /* Check if file is write-protected and prompt if necessary */
        if (is_write_protected(path)) {
            if (!prompt_user(path, "write-protected file")) {
                return 0;
            }
        } else if (!force_flag && isatty(STDIN_FILENO)) {
            if (!prompt_user(path, "file")) {
                return 0;
            }
        }
        
        result = unlink(path);
        if (result == -1) {
            if (!force_flag) {
                perror(path);
            }
            return -1;
        }
    }
    
    return 0;
}

/* Function to validate path to prevent accidental removal of important directories */
int is_dangerous_path(const char* path) {
    if (strcmp(path, "/") == 0) {
        return 1;
    }
    
    if (strcmp(path, ".") == 0) {
        return 1;
    }
    
    if (strcmp(path, "..") == 0) {
        return 1;
    }
    
    const char* dangerous_paths[] = {
        "/bin", "/boot", "/dev", "/etc", "/lib", "/lib64",
        "/proc", "/sbin", "/sys", "/usr", "/var"
    };
    
    for (int i = 0; i < sizeof(dangerous_paths) / sizeof(dangerous_paths[0]); i++) {
        if (strcmp(path, dangerous_paths[i]) == 0) {
            return 1;
        }
    }
    
    return 0;
}

void print_usage(const char* program_name) {
    printf("Usage: %s [OPTION]... FILE...\n", program_name);
    printf("Remove (unlink) the FILE(s).\n\n");
    printf("  -f    ignore nonexistent files and arguments, never prompt\n");
    printf("  -r    remove directories and their contents recursively\n");
    printf("  -rf   combine recursive and force options\n");
    printf("\nWARNING: This program can permanently delete files and directories.\n");
    printf("Use with caution, especially with the -rf options.\n");
}

int main(int argc, char* argv[]) {
    int opt;
    int overall_result = 0;
    
    while ((opt = getopt(argc, argv, "rf")) != -1) {
        switch (opt) {
            case 'r':
                recursive_flag = 1;
                break;
            case 'f':
                force_flag = 1;
                break;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }
    
    if (optind >= argc) {
        if (!force_flag) {
            fprintf(stderr, "rm: missing operand\n");
            print_usage(argv[0]);
            return 1;
        }
        return 0;
    }
    
    for (int i = optind; i < argc; i++) {
        const char* path = argv[i];
        
        if (is_dangerous_path(path)) {
            if (!force_flag) {
                fprintf(stderr, "rm: refusing to remove '%s' for safety reasons\n", path);
                fprintf(stderr, "Use absolute path if you really want to remove this\n");
                overall_result = 1;
                continue;
            }
            
            if (strcmp(path, "/") == 0) {
                fprintf(stderr, "rm: it is dangerous to operate recursively on '/'\n");
                fprintf(stderr, "rm: use --no-preserve-root to override this failsafe\n");
                overall_result = 1;
                continue;
            }
        }
        
        struct stat st;
        if (lstat(path, &st) == -1) {
            if (!force_flag) {
                fprintf(stderr, "rm: cannot remove '%s': %s\n", path, strerror(errno));
                overall_result = 1;
            }
            continue;
        }
        
        if (remove_item(path) == -1) {
            overall_result = 1;
        }
    }
    
    return overall_result;
}