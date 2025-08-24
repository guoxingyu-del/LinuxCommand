#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>

/* Global flags for command line options */
static int long_format = 0;
static int show_all = 0;
static int show_almost_all = 0;
static int human_readable = 0;
static int recursive = 0;
static int reverse_sort = 0;
static int sort_by_time = 0;
static int sort_by_size = 0;
static int one_per_line = 0;
static int show_inode = 0;

/* Structure to hold file information */
typedef struct {
    char* name;
    char* path;
    struct stat st;
    int is_directory;
} file_info;

/* Function to get human readable size */
void format_size(off_t size, char* buffer, size_t buffer_size) {
    if (!human_readable) {
        snprintf(buffer, buffer_size, "%ld", size);
        return;
    }
    
    const char* units[] = {"B", "K", "M", "G", "T"};
    double dsize = (double)size;
    int unit_index = 0;
    
    while (dsize >= 1024.0 && unit_index < 4) {
        dsize /= 1024.0;
        unit_index++;
    }
    
    if (unit_index == 0) {
        snprintf(buffer, buffer_size, "%ld%s", size, units[unit_index]);
    } else {
        snprintf(buffer, buffer_size, "%.1f%s", dsize, units[unit_index]);
    }
}

/* Function to get file type character for long format */
char get_file_type(mode_t mode) {
    if (S_ISDIR(mode)) return 'd';
    if (S_ISLNK(mode)) return 'l';
    if (S_ISBLK(mode)) return 'b';
    if (S_ISCHR(mode)) return 'c';
    if (S_ISFIFO(mode)) return 'p';
    if (S_ISSOCK(mode)) return 's';
    return '-';
}

/* Function to format permissions */
void format_permissions(mode_t mode, char* buffer) {
    buffer[0] = get_file_type(mode);
    buffer[1] = (mode & S_IRUSR) ? 'r' : '-';
    buffer[2] = (mode & S_IWUSR) ? 'w' : '-';
    buffer[3] = (mode & S_IXUSR) ? 'x' : '-';
    buffer[4] = (mode & S_IRGRP) ? 'r' : '-';
    buffer[5] = (mode & S_IWGRP) ? 'w' : '-';
    buffer[6] = (mode & S_IXGRP) ? 'x' : '-';
    buffer[7] = (mode & S_IROTH) ? 'r' : '-';
    buffer[8] = (mode & S_IWOTH) ? 'w' : '-';
    buffer[9] = (mode & S_IXOTH) ? 'x' : '-';
    buffer[10] = '\0';
}

/* Function to check if file should be shown */
int should_show_file(const char* name) {
    if (show_all) return 1;
    
    if (name[0] != '.') return 1;
    
    if (show_almost_all && strcmp(name, ".") != 0 && strcmp(name, "..") != 0) {
        return 1;
    }
    
    return 0;
}

/* Comparison functions for sorting */
int compare_name(const void* a, const void* b) {
    file_info* fa = (file_info*)a;
    file_info* fb = (file_info*)b;
    int result = strcmp(fa->name, fb->name);
    return reverse_sort ? -result : result;
}

int compare_time(const void* a, const void* b) {
    file_info* fa = (file_info*)a;
    file_info* fb = (file_info*)b;
    int result = (fa->st.st_mtime > fb->st.st_mtime) ? -1 : 
                (fa->st.st_mtime < fb->st.st_mtime) ? 1 : 0;
    return reverse_sort ? -result : result;
}

int compare_size(const void* a, const void* b) {
    file_info* fa = (file_info*)a;
    file_info* fb = (file_info*)b;
    int result = (fa->st.st_size > fb->st.st_size) ? -1 : 
                (fa->st.st_size < fb->st.st_size) ? 1 : 0;
    return reverse_sort ? -result : result;
}

/* Function to sort file array */
void sort_files(file_info* files, int count) {
    if (sort_by_time) {
        qsort(files, count, sizeof(file_info), compare_time);
    } else if (sort_by_size) {
        qsort(files, count, sizeof(file_info), compare_size);
    } else {
        qsort(files, count, sizeof(file_info), compare_name);
    }
}

/* Function to display file in long format */
void display_long_format(file_info* file) {
    char perms[11];
    char size_str[20];
    char time_str[20];
    char* username = "unknown";
    char* groupname = "unknown";
    struct passwd* pwd;
    struct group* grp;
    
    format_permissions(file->st.st_mode, perms);
    
    pwd = getpwuid(file->st.st_uid);
    if (pwd) username = pwd->pw_name;
    
    grp = getgrgid(file->st.st_gid);
    if (grp) groupname = grp->gr_name;
    
    format_size(file->st.st_size, size_str, sizeof(size_str));
    
    struct tm* tm = localtime(&file->st.st_mtime);
    strftime(time_str, sizeof(time_str), "%b %d %H:%M", tm);
    
    if (show_inode) {
        printf("%8ld ", file->st.st_ino);
    }
    
    printf("%s %3ld %-8s %-8s %8s %s %s",
            perms,
            file->st.st_nlink,
            username,
            groupname,
            size_str,
            time_str,
            file->name);
    
    if (S_ISLNK(file->st.st_mode)) {
        char link_target[1024];
        ssize_t link_len = readlink(file->path, link_target, sizeof(link_target) - 1);
        if (link_len != -1) {
            link_target[link_len] = '\0';
            printf(" -> %s", link_target);
        }
    }
    
    printf("\n");
}

/* Function to display file in short format */
void display_short_format(file_info* file) {
    if (show_inode) {
        printf("%8ld ", file->st.st_ino);
    }
    
    if (file->is_directory) {
        printf("\033[34m%s\033[0m", file->name); /* Blue for directories */
    } else if (file->st.st_mode & S_IXUSR) {
        printf("\033[32m%s\033[0m", file->name); /* Green for executables */
    } else if (S_ISLNK(file->st.st_mode)) {
        printf("\033[36m%s\033[0m", file->name); /* Cyan for symlinks */
    } else {
        printf("%s", file->name);
    }
    
    if (one_per_line || long_format) {
        printf("\n");
    } else {
        printf("  ");
    }
}

/* Function to build full path */
char* build_path(const char* dir, const char* name) {
    size_t dir_len = strlen(dir);
    size_t name_len = strlen(name);
    char* path = malloc(dir_len + name_len + 2);
    
    if (!path) {
        perror("malloc");
        return NULL;
    }
    
    strcpy(path, dir);
    if (dir_len > 0 && dir[dir_len - 1] != '/') {
        strcat(path, "/");
    }
    strcat(path, name);
    
    return path;
}

/* Function to read directory contents */
int read_directory(const char* dir_path, file_info** files, int* count) {
    DIR* dir;
    struct dirent* entry;
    int capacity = 64;
    *count = 0;
    
    *files = malloc(capacity * sizeof(file_info));
    if (!*files) {
        perror("malloc");
        return -1;
    }
    
    dir = opendir(dir_path);
    if (!dir) {
        perror(dir_path);
        free(*files);
        return -1;
    }
    
    while ((entry = readdir(dir)) != NULL) {
        if (!should_show_file(entry->d_name)) {
            continue;
        }
        
        if (*count >= capacity) {
            capacity *= 2;
            file_info* new_files = realloc(*files, capacity * sizeof(file_info));
            if (!new_files) {
                perror("realloc");
                closedir(dir);
                free(*files);
                return -1;
            }
            *files = new_files;
        }
        
        file_info* file = &(*files)[*count];
        file->name = strdup(entry->d_name);
        file->path = build_path(dir_path, entry->d_name);
        
        if (!file->name || !file->path) {
            perror("strdup/build_path");
            continue;
        }
        
        if (lstat(file->path, &file->st) == -1) {
            perror(file->path);
            free(file->name);
            free(file->path);
            continue;
        }
        
        file->is_directory = S_ISDIR(file->st.st_mode);
        (*count)++;
    }
    
    closedir(dir);
    return 0;
}

/* Function to free file array */
void free_files(file_info* files, int count) {
    for (int i = 0; i < count; i++) {
        free(files[i].name);
        free(files[i].path);
    }
    free(files);
}

/* Function to display directory contents */
int list_directory(const char* dir_path, int is_multiple_dirs) {
    file_info* files;
    int count;
    
    if (is_multiple_dirs || recursive) {
        printf("%s:\n", dir_path);
    }
    
    if (read_directory(dir_path, &files, &count) == -1) {
        return -1;
    }
    
    sort_files(files, count);
    
    if (long_format) {
        long total_blocks = 0;
        for (int i = 0; i < count; i++) {
            total_blocks += files[i].st.st_blocks;
        }
        printf("total %ld\n", total_blocks / 2); /* Convert to 1K blocks */
        
        for (int i = 0; i < count; i++) {
            display_long_format(&files[i]);
        }
    } else {
        for (int i = 0; i < count; i++) {
            display_short_format(&files[i]);
        }
        if (!one_per_line) {
            printf("\n");
        }
    }
    
    if (recursive) {
        for (int i = 0; i < count; i++) {
            if (files[i].is_directory && 
                strcmp(files[i].name, ".") != 0 && 
                strcmp(files[i].name, "..") != 0) {
                printf("\n");
                list_directory(files[i].path, 1);
            }
        }
    }
    
    free_files(files, count);
    return 0;
}

/* Function to list single file */
int list_file(const char* file_path) {
    struct stat st;
    file_info file;
    
    if (lstat(file_path, &st) == -1) {
        perror(file_path);
        return -1;
    }
    
    file.name = strdup(file_path);
    file.path = strdup(file_path);
    file.st = st;
    file.is_directory = S_ISDIR(st.st_mode);
    
    if (!file.name || !file.path) {
        perror("strdup");
        return -1;
    }
    
    if (long_format) {
        display_long_format(&file);
    } else {
        display_short_format(&file);
        if (!one_per_line) {
            printf("\n");
        }
    }
    
    free(file.name);
    free(file.path);
    return 0;
}

/* Function to display usage */
void print_usage(const char* program_name) {
    printf("Usage: %s [OPTIONS] [FILE...]\n", program_name);
    printf("List information about the FILEs (the current directory by default).\n\n");
    printf("OPTIONS:\n");
    printf("  -a    do not ignore entries starting with .\n");
    printf("  -A    do not list implied . and ..\n");
    printf("  -l    use a long listing format\n");
    printf("  -h    with -l, print sizes in human readable format (e.g., 1K 234M 2G)\n");
    printf("  -r    reverse order while sorting\n");
    printf("  -R    list subdirectories recursively\n");
    printf("  -t    sort by modification time, newest first\n");
    printf("  -S    sort by file size, largest first\n");
    printf("  -1    list one file per line\n");
    printf("  -i    print the index number of each file\n");
}

int main(int argc, char* argv[]) {
    int opt;
    int result = 0;
    
    while ((opt = getopt(argc, argv, "aAlhrRtS1i")) != -1) {
        switch (opt) {
            case 'a':
                show_all = 1;
                break;
            case 'A':
                show_almost_all = 1;
                break;
            case 'l':
                long_format = 1;
                break;
            case 'h':
                human_readable = 1;
                break;
            case 'r':
                reverse_sort = 1;
                break;
            case 'R':
                recursive = 1;
                break;
            case 't':
                sort_by_time = 1;
                break;
            case 'S':
                sort_by_size = 1;
                break;
            case '1':
                one_per_line = 1;
                break;
            case 'i':
                show_inode = 1;
                break;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }
    
    /* If no files specified, list current directory */
    if (optind >= argc) {
        result = list_directory(".", 0);
    } else {
        int is_multiple = (argc - optind > 1);
        
        for (int i = optind; i < argc; i++) {
            struct stat st;
            
            if (lstat(argv[i], &st) == -1) {
                perror(argv[i]);
                result = 1;
                continue;
            }
            
            if (S_ISDIR(st.st_mode)) {
                if (list_directory(argv[i], is_multiple) == -1) {
                    result = 1;
                }
                
                if (is_multiple && i < argc - 1) {
                    printf("\n");
                }
            } else {
                if (list_file(argv[i]) == -1) {
                    result = 1;
                }
            }
        }
    }
    
    return result;
}