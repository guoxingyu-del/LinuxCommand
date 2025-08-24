#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>
#include <libgen.h>
#include <time.h>
#include <utime.h>
#include <getopt.h>

#define BUFFER_SIZE 4096

/* Global flag for recursive copy */
static int recursive_flag = 0;

/* Function to copy file attributes (permissions, timestamps) */
int copy_attributes(const char* src_path, const char* dest_path) {
    struct stat src_stat;
    struct utimbuf times;
    
    if (stat(src_path, &src_stat) == -1) {
        perror("stat");
        return -1;
    }
    
    if (chmod(dest_path, src_stat.st_mode) == -1) {
        perror("chmod");
        return -1;
    }
    
    times.actime = src_stat.st_atime;
    times.modtime = src_stat.st_mtime;
    if (utime(dest_path, &times) == -1) {
        perror("utime");
        return -1;
    }
    
    return 0;
}

/* Function to copy a regular file */
int copy_file(const char* src_path, const char* dest_path) {
    int src_fd, dest_fd;
    char buffer[BUFFER_SIZE];
    ssize_t bytes_read, bytes_written;
    struct stat src_stat;
    
    if (stat(src_path, &src_stat) == -1) {
        perror(src_path);
        return -1;
    }
    
    if (!S_ISREG(src_stat.st_mode)) {
        fprintf(stderr, "cp: '%s' is not a regular file\n", src_path);
        return -1;
    }
    
    src_fd = open(src_path, O_RDONLY);
    if (src_fd == -1) {
        perror(src_path);
        return -1;
    }
    
    dest_fd = open(dest_path, O_WRONLY | O_CREAT | O_TRUNC, src_stat.st_mode);
    if (dest_fd == -1) {
        perror(dest_path);
        close(src_fd);
        return -1;
    }
    
    while ((bytes_read = read(src_fd, buffer, BUFFER_SIZE)) > 0) {
        char* write_ptr = buffer;
        ssize_t remaining = bytes_read;
        
        while (remaining > 0) {
            bytes_written = write(dest_fd, write_ptr, remaining);
            if (bytes_written == -1) {
                if (errno == EINTR) {
                    continue; /* Interrupted, try again */
                }
                perror("write");
                close(src_fd);
                close(dest_fd);
                unlink(dest_path);
                return -1;
            }
            remaining -= bytes_written;
            write_ptr += bytes_written;
        }
    }
    
    if (bytes_read == -1) {
        perror("read");
        close(src_fd);
        close(dest_fd);
        unlink(dest_path);
        return -1;
    }
    
    close(src_fd);
    close(dest_fd);
    
    copy_attributes(src_path, dest_path);
    
    return 0;
}

/* Function to create directory path if it doesn't exist */
int create_directory(const char* path, mode_t mode) {
    struct stat st;
    
    if (stat(path, &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            return 0;
        } else {
            fprintf(stderr, "cp: '%s' exists but is not a directory\n", path);
            return -1;
        }
    }
    
    if (mkdir(path, mode) == -1) {
        perror(path);
        return -1;
    }
    
    return 0;
}

/* Function to build destination path */
char* build_dest_path(const char* dest_dir, const char* src_name) {
    size_t dest_len = strlen(dest_dir);
    size_t name_len = strlen(src_name);
    char* dest_path = malloc(dest_len + name_len + 2); /* +2 for '/' and '\0' */
    
    if (dest_path == NULL) {
        perror("malloc");
        return NULL;
    }
    
    strcpy(dest_path, dest_dir);
    if (dest_path[dest_len - 1] != '/') {
        strcat(dest_path, "/");
    }
    strcat(dest_path, src_name);
    
    return dest_path;
}

/* Forward declaration for recursive function */
int copy_directory(const char* src_path, const char* dest_path);

/* Function to copy a single item (file or directory) */
int copy_item(const char* src_path, const char* dest_path) {
    struct stat src_stat;
    
    if (lstat(src_path, &src_stat) == -1) {
        perror(src_path);
        return -1;
    }
    
    if (S_ISREG(src_stat.st_mode)) {
        /* Regular file */
        return copy_file(src_path, dest_path);
    } else if (S_ISDIR(src_stat.st_mode)) {
        /* Directory */
        if (!recursive_flag) {
            fprintf(stderr, "cp: -r not specified; omitting directory '%s'\n", src_path);
            return -1;
        }
        return copy_directory(src_path, dest_path);
    } else if (S_ISLNK(src_stat.st_mode)) {
        /* Symbolic link */
        char link_target[1024];
        ssize_t link_len;
        
        link_len = readlink(src_path, link_target, sizeof(link_target) - 1);
        if (link_len == -1) {
            perror("readlink");
            return -1;
        }
        link_target[link_len] = '\0';
        
        if (symlink(link_target, dest_path) == -1) {
            perror("symlink");
            return -1;
        }
        
        return 0;
    } else {
        fprintf(stderr, "cp: '%s' has unsupported file type\n", src_path);
        return -1;
    }
}

/* Function to copy directory recursively */
int copy_directory(const char* src_path, const char* dest_path) {
    DIR* dir;
    struct dirent* entry;
    struct stat src_stat;
    char* src_item_path;
    char* dest_item_path;
    int result = 0;
    
    if (stat(src_path, &src_stat) == -1) {
        perror(src_path);
        return -1;
    }
    
    if (create_directory(dest_path, src_stat.st_mode) == -1) {
        return -1;
    }
    
    dir = opendir(src_path);
    if (dir == NULL) {
        perror(src_path);
        return -1;
    }
    
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        
        src_item_path = build_dest_path(src_path, entry->d_name);
        dest_item_path = build_dest_path(dest_path, entry->d_name);
        
        if (src_item_path == NULL || dest_item_path == NULL) {
            result = -1;
            break;
        }
        
        if (copy_item(src_item_path, dest_item_path) == -1) {
            result = -1;
        }
        
        free(src_item_path);
        free(dest_item_path);
    }
    
    closedir(dir);
    
    if (result == 0) {
        copy_attributes(src_path, dest_path);
    }
    
    return result;
}

/* Function to check if destination is a directory */
int is_directory(const char* path) {
    struct stat st;
    return (stat(path, &st) == 0 && S_ISDIR(st.st_mode));
}

/* Function to display usage information */
void print_usage(const char* program_name) {
    printf("Usage: %s [-r] source... destination\n", program_name);
    printf("  -r    copy directories recursively\n");
    printf("\nCopy SOURCE to DEST, or multiple SOURCE(s) to DIRECTORY.\n");
    printf("When copying directories, use -r to copy recursively.\n");
}

int main(int argc, char* argv[]) {
    int opt;
    int src_count;
    char** src_paths;
    char* dest_path;
    int i;
    int overall_result = 0;
    
    while ((opt = getopt(argc, argv, "r")) != -1) {
        switch (opt) {
            case 'r':
                recursive_flag = 1;
                break;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }
    
    if (optind + 1 >= argc) {
        print_usage(argv[0]);
        return 1;
    }
    
    src_count = argc - optind - 1;
    src_paths = &argv[optind];
    dest_path = argv[argc - 1];
    
    if (src_count > 1) {
        if (!is_directory(dest_path)) {
            fprintf(stderr, "cp: target '%s' is not a directory\n", dest_path);
            return 1;
        }
        
        for (i = 0; i < src_count; i++) {
            char* src_basename = basename(src_paths[i]);
            char* full_dest_path = build_dest_path(dest_path, src_basename);
            
            if (full_dest_path == NULL) {
                overall_result = 1;
                continue;
            }
            
            printf("Copying '%s' to '%s'\n", src_paths[i], full_dest_path);
            if (copy_item(src_paths[i], full_dest_path) == -1) {
                overall_result = 1;
            }
            
            free(full_dest_path);
        }
    } else {
        /* Single source */
        if (is_directory(dest_path)) {
            char* src_basename = basename(src_paths[0]);
            char* full_dest_path = build_dest_path(dest_path, src_basename);
            
            if (full_dest_path == NULL) {
                return 1;
            }
            
            printf("Copying '%s' to '%s'\n", src_paths[0], full_dest_path);
            overall_result = copy_item(src_paths[0], full_dest_path);
            free(full_dest_path);
        } else {
            printf("Copying '%s' to '%s'\n", src_paths[0], dest_path);
            overall_result = copy_item(src_paths[0], dest_path);
        }
    }
    
    return (overall_result == 0) ? 0 : 1;
}