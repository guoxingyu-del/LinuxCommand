#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <fcntl.h>
#include <time.h>
#include <pwd.h>
#include <grp.h>
#include <errno.h>
#include <getopt.h>

#define TAR_BLOCK_SIZE 512
#define TAR_NAME_SIZE 100
#define TAR_MODE_SIZE 8
#define TAR_UID_SIZE 8
#define TAR_GID_SIZE 8
#define TAR_SIZE_SIZE 12
#define TAR_MTIME_SIZE 12
#define TAR_CHKSUM_SIZE 8
#define TAR_LINKNAME_SIZE 100

/* TAR header structure */
struct tar_header {
    char name[TAR_NAME_SIZE];           /* File name */
    char mode[TAR_MODE_SIZE];           /* File mode (octal) */
    char uid[TAR_UID_SIZE];             /* User ID (octal) */
    char gid[TAR_GID_SIZE];             /* Group ID (octal) */
    char size[TAR_SIZE_SIZE];           /* File size (octal) */
    char mtime[TAR_MTIME_SIZE];         /* Modification time (octal) */
    char chksum[TAR_CHKSUM_SIZE];       /* Header checksum (octal) */
    char typeflag;                      /* File type flag */
    char linkname[TAR_LINKNAME_SIZE];   /* Link name */
    char magic[6];                      /* "ustar" */
    char version[2];                    /* "00" */
    char uname[32];                     /* User name */
    char gname[32];                     /* Group name */
    char devmajor[8];                   /* Device major number */
    char devminor[8];                   /* Device minor number */
    char prefix[155];                   /* Path prefix */
    char padding[12];                   /* Padding to 512 bytes */
};

/* File type flags */
#define REGTYPE  '0'    /* Regular file */
#define DIRTYPE  '5'    /* Directory */

/* Function to calculate checksum for tar header */
unsigned int calculate_checksum(struct tar_header *header) {
    unsigned int sum = 0;
    char *ptr = (char *)header;
    
    memset(header->chksum, ' ', TAR_CHKSUM_SIZE);
    
    for (int i = 0; i < TAR_BLOCK_SIZE; i++) {
        sum += (unsigned char)ptr[i];
    }
    
    return sum;
}

/* Function to format octal string with proper padding */
void format_octal(char *dest, int dest_size, unsigned long value) {
    snprintf(dest, dest_size, "%0*lo", dest_size - 1, value);
}

/* Function to parse octal string from tar header */
unsigned long parse_octal(const char *str, int size) {
    char buffer[32];
    int len = 0;
    
    for (int i = 0; i < size && str[i] != '\0' && len < sizeof(buffer) - 1; i++) {
        if (str[i] != ' ') {
            buffer[len++] = str[i];
        }
    }
    buffer[len] = '\0';
    
    return strtoul(buffer, NULL, 8);
}

/* Function to create tar header for a file */
int create_tar_header(struct tar_header *header, const char *filename, struct stat *st) {
    memset(header, 0, TAR_BLOCK_SIZE);
    
    strncpy(header->name, filename, TAR_NAME_SIZE - 1);
    
    format_octal(header->mode, TAR_MODE_SIZE, st->st_mode & 07777);
    format_octal(header->uid, TAR_UID_SIZE, st->st_uid);
    format_octal(header->gid, TAR_GID_SIZE, st->st_gid);
    
    format_octal(header->mtime, TAR_MTIME_SIZE, st->st_mtime);
    
    if (S_ISREG(st->st_mode)) {
        header->typeflag = REGTYPE;
        format_octal(header->size, TAR_SIZE_SIZE, st->st_size);
    } else if (S_ISDIR(st->st_mode)) {
        header->typeflag = DIRTYPE;
        format_octal(header->size, TAR_SIZE_SIZE, 0);
    } else {
        /* Skip other file types */
        return -1;
    }
    
    strncpy(header->magic, "ustar", 5);
    strncpy(header->version, "00", 2);
    
    struct passwd *pw = getpwuid(st->st_uid);
    struct group *gr = getgrgid(st->st_gid);
    if (pw) strncpy(header->uname, pw->pw_name, 31);
    if (gr) strncpy(header->gname, gr->gr_name, 31);
    
    unsigned int sum = calculate_checksum(header);
    snprintf(header->chksum, TAR_CHKSUM_SIZE, "%06o", sum);
    
    return 0;
}

/* Function to write padding zeros to align to block boundary */
int write_padding(FILE *tarfile, size_t size) {
    size_t padding = (TAR_BLOCK_SIZE - (size % TAR_BLOCK_SIZE)) % TAR_BLOCK_SIZE;
    for (size_t i = 0; i < padding; i++) {
        if (fputc('\0', tarfile) == EOF) {
            return -1;
        }
    }
    return 0;
}

/* Function to add a file to tar archive */
int add_file_to_tar(FILE *tarfile, const char *filename) {
    struct stat st;
    struct tar_header header;
    FILE *inputfile;
    char buffer[TAR_BLOCK_SIZE];
    size_t bytes_read;
    
    if (lstat(filename, &st) < 0) {
        perror(filename);
        return -1;
    }
    
    if (create_tar_header(&header, filename, &st) < 0) {
        printf("Skipping %s: unsupported file type\n", filename);
        return 0;
    }
    
    if (fwrite(&header, 1, TAR_BLOCK_SIZE, tarfile) != TAR_BLOCK_SIZE) {
        perror("Failed to write tar header");
        return -1;
    }
    
    if (S_ISREG(st.st_mode)) {
        inputfile = fopen(filename, "rb");
        if (!inputfile) {
            perror(filename);
            return -1;
        }
        
        while ((bytes_read = fread(buffer, 1, TAR_BLOCK_SIZE, inputfile)) > 0) {
            if (fwrite(buffer, 1, TAR_BLOCK_SIZE, tarfile) != TAR_BLOCK_SIZE) {
                perror("Failed to write file data");
                fclose(inputfile);
                return -1;
            }
        }
        
        fclose(inputfile);
        
        if (write_padding(tarfile, st.st_size) < 0) {
            perror("Failed to write padding");
            return -1;
        }
    }
    
    printf("Added: %s\n", filename);
    return 0;
}

/* Function to recursively add directory contents to tar */
int add_directory_to_tar(FILE *tarfile, const char *dirname) {
    DIR *dir;
    struct dirent *entry;
    char path[1024];
    
    if (add_file_to_tar(tarfile, dirname) < 0) {
        return -1;
    }
    
    dir = opendir(dirname);
    if (!dir) {
        perror(dirname);
        return -1;
    }
    
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        
        snprintf(path, sizeof(path), "%s/%s", dirname, entry->d_name);
        
        struct stat st;
        if (lstat(path, &st) < 0) {
            perror(path);
            continue;
        }
        
        if (S_ISDIR(st.st_mode)) {
            if (add_directory_to_tar(tarfile, path) < 0) {
                closedir(dir);
                return -1;
            }
        } else {
            if (add_file_to_tar(tarfile, path) < 0) {
                closedir(dir);
                return -1;
            }
        }
    }
    
    closedir(dir);
    return 0;
}

/* Function to create tar archive */
int create_tar_archive(const char *tarname, char **filenames, int file_count) {
    FILE *tarfile;
    struct stat st;
    char end_blocks[TAR_BLOCK_SIZE * 2];
    
    tarfile = fopen(tarname, "wb");
    if (!tarfile) {
        perror(tarname);
        return -1;
    }
    
    for (int i = 0; i < file_count; i++) {
        if (lstat(filenames[i], &st) < 0) {
            perror(filenames[i]);
            continue;
        }
        
        if (S_ISDIR(st.st_mode)) {
            if (add_directory_to_tar(tarfile, filenames[i]) < 0) {
                fclose(tarfile);
                return -1;
            }
        } else {
            if (add_file_to_tar(tarfile, filenames[i]) < 0) {
                fclose(tarfile);
                return -1;
            }
        }
    }
    
    /* Write two blocks of zeros to mark end of archive */
    memset(end_blocks, 0, sizeof(end_blocks));
    if (fwrite(end_blocks, 1, sizeof(end_blocks), tarfile) != sizeof(end_blocks)) {
        perror("Failed to write end blocks");
        fclose(tarfile);
        return -1;
    }
    
    fclose(tarfile);
    printf("Archive created: %s\n", tarname);
    return 0;
}

/* Function to create directory if it doesn't exist */
int create_directory_if_needed(const char *path) {
    char *dir_path = strdup(path);
    char *slash = strrchr(dir_path, '/');
    
    if (slash) {
        *slash = '\0';
        struct stat st;
        if (stat(dir_path, &st) < 0) {
            if (mkdir(dir_path, 0755) < 0 && errno != EEXIST) {
                perror(dir_path);
                free(dir_path);
                return -1;
            }
        }
    }
    
    free(dir_path);
    return 0;
}

/* Function to extract files from tar archive */
int extract_tar_archive(const char *tarname) {
    FILE *tarfile;
    struct tar_header header;
    FILE *outputfile;
    char buffer[TAR_BLOCK_SIZE];
    size_t file_size, bytes_to_read, bytes_read;
    
    tarfile = fopen(tarname, "rb");
    if (!tarfile) {
        perror(tarname);
        return -1;
    }
    
    while (fread(&header, 1, TAR_BLOCK_SIZE, tarfile) == TAR_BLOCK_SIZE) {
        /* Check if we've reached end of archive (empty block) */
        if (header.name[0] == '\0') {
            break;
        }
        
        if (strncmp(header.magic, "ustar", 5) != 0) {
            printf("Warning: Invalid magic number in header\n");
        }
        
        file_size = parse_octal(header.size, TAR_SIZE_SIZE);
        
        printf("Extracting: %s (%lu bytes)\n", header.name, file_size);
        
        if (header.typeflag == REGTYPE || header.typeflag == '\0') {
            create_directory_if_needed(header.name);
            
            outputfile = fopen(header.name, "wb");
            if (!outputfile) {
                perror(header.name);
                /* Skip file data */
                size_t blocks_to_skip = (file_size + TAR_BLOCK_SIZE - 1) / TAR_BLOCK_SIZE;
                fseek(tarfile, blocks_to_skip * TAR_BLOCK_SIZE, SEEK_CUR);
                continue;
            }
            
            size_t remaining = file_size;
            while (remaining > 0) {
                bytes_to_read = (remaining < TAR_BLOCK_SIZE) ? remaining : TAR_BLOCK_SIZE;
                bytes_read = fread(buffer, 1, TAR_BLOCK_SIZE, tarfile);
                
                if (bytes_read != TAR_BLOCK_SIZE) {
                    printf("Error reading file data\n");
                    fclose(outputfile);
                    break;
                }
                
                if (fwrite(buffer, 1, bytes_to_read, outputfile) != bytes_to_read) {
                    perror("Failed to write extracted file");
                    fclose(outputfile);
                    break;
                }
                
                remaining -= bytes_to_read;
            }
            
            fclose(outputfile);
            
            /* Set file permissions */
            mode_t mode = parse_octal(header.mode, TAR_MODE_SIZE);
            chmod(header.name, mode);
            
        } else if (header.typeflag == DIRTYPE) {
            /* Directory */
            if (mkdir(header.name, 0755) < 0 && errno != EEXIST) {
                perror(header.name);
            }
            
            mode_t mode = parse_octal(header.mode, TAR_MODE_SIZE);
            chmod(header.name, mode);
            
        } else {
            printf("Skipping unsupported file type: %c\n", header.typeflag);
            if (file_size > 0) {
                size_t blocks_to_skip = (file_size + TAR_BLOCK_SIZE - 1) / TAR_BLOCK_SIZE;
                fseek(tarfile, blocks_to_skip * TAR_BLOCK_SIZE, SEEK_CUR);
            }
        }
    }
    
    fclose(tarfile);
    printf("Extraction completed\n");
    return 0;
}

/* Function to list contents of tar archive */
int list_tar_archive(const char *tarname) {
    FILE *tarfile;
    struct tar_header header;
    
    tarfile = fopen(tarname, "rb");
    if (!tarfile) {
        perror(tarname);
        return -1;
    }
    
    printf("Contents of %s:\n", tarname);
    printf("%-10s %-8s %-8s %-10s %-20s %s\n", 
            "Mode", "Owner", "Group", "Size", "Date", "Name");
    printf("---------------------------------------------------------------------\n");
    
    while (fread(&header, 1, TAR_BLOCK_SIZE, tarfile) == TAR_BLOCK_SIZE) {
        if (header.name[0] == '\0') break;
        
        unsigned long file_size = parse_octal(header.size, TAR_SIZE_SIZE);
        unsigned long mtime = parse_octal(header.mtime, TAR_MTIME_SIZE);
        
        time_t time = (time_t)mtime;
        char *date_str = ctime(&time);
        if (date_str) {
            date_str[strlen(date_str) - 1] = '\0'; /* Remove newline */
        }
        
        printf("%-10s %-8s %-8s %-10lu %-20s %s\n",
                header.mode, header.uname, header.gname, file_size,
                date_str ? date_str : "Unknown", header.name);
        
        if (file_size > 0) {
            size_t blocks_to_skip = (file_size + TAR_BLOCK_SIZE - 1) / TAR_BLOCK_SIZE;
            fseek(tarfile, blocks_to_skip * TAR_BLOCK_SIZE, SEEK_CUR);
        }
    }
    
    fclose(tarfile);
    return 0;
}

/* Function to print usage information */
void print_usage(const char *program_name) {
    printf("Usage: %s [options] archive [files...]\n", program_name);
    printf("Options:\n");
    printf("  -c  Create archive\n");
    printf("  -x  Extract archive\n");
    printf("  -t  List archive contents\n");
    printf("  -f  Archive filename (required)\n");
    printf("  -v  Verbose mode\n");
    printf("  -h  Show help\n");
    printf("\nExamples:\n");
    printf("  %s -cf archive.tar file1 file2 dir1    # Create archive\n", program_name);
    printf("  %s -xf archive.tar                     # Extract archive\n", program_name);
    printf("  %s -tf archive.tar                     # List contents\n", program_name);
}

int main(int argc, char *argv[]) {
    char *archive_name = NULL;
    int create_mode = 0, extract_mode = 0, list_mode = 0;
    int verbose = 0;
    int opt;
    
    while ((opt = getopt(argc, argv, "cxtf:vh")) != -1) {
        switch (opt) {
            case 'c':
                create_mode = 1;
                break;
            case 'x':
                extract_mode = 1;
                break;
            case 't':
                list_mode = 1;
                break;
            case 'f':
                archive_name = optarg;
                break;
            case 'v':
                verbose = 1;
                break;
            case 'h':
                print_usage(argv[0]);
                return 0;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }
    
    if (!archive_name) {
        fprintf(stderr, "Error: Archive filename required (-f option)\n");
        print_usage(argv[0]);
        return 1;
    }
    
    int mode_count = create_mode + extract_mode + list_mode;
    if (mode_count != 1) {
        fprintf(stderr, "Error: Exactly one of -c, -x, or -t must be specified\n");
        print_usage(argv[0]);
        return 1;
    }
    
    if (create_mode) {
        if (optind >= argc) {
            fprintf(stderr, "Error: No files specified for archive creation\n");
            return 1;
        }
        return create_tar_archive(archive_name, &argv[optind], argc - optind);
        
    } else if (extract_mode) {
        return extract_tar_archive(archive_name);
        
    } else if (list_mode) {
        return list_tar_archive(archive_name);
    }
    
    return 0;
}