#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <getopt.h>

#define MAX_LINE_LENGTH 4096

static int ignore_case = 0;
static int invert_match = 0;
static int line_numbers = 0;
static int count_only = 0;
static int show_filename = 0;

/* Function to convert string to lowercase for case-insensitive matching */
char* to_lowercase(const char* str) {
    char* lower_str = malloc(strlen(str) + 1);
    if (!lower_str) {
        perror("malloc");
        return NULL;
    }
    
    for (int i = 0; str[i]; i++) {
        lower_str[i] = tolower(str[i]);
    }
    lower_str[strlen(str)] = '\0';
    
    return lower_str;
}

/* Simple pattern matching function */
int pattern_match(const char* text, const char* pattern) {
    const char* search_text = text;
    const char* search_pattern = pattern;
    char* lower_text = NULL;
    char* lower_pattern = NULL;
    
    if (ignore_case) {
        lower_text = to_lowercase(text);
        lower_pattern = to_lowercase(pattern);
        if (!lower_text || !lower_pattern) {
            free(lower_text);
            free(lower_pattern);
            return 0;
        }
        search_text = lower_text;
        search_pattern = lower_pattern;
    }
    
    int match = (strstr(search_text, search_pattern) != NULL);
    
    if (ignore_case) {
        free(lower_text);
        free(lower_pattern);
    }
    
    return match;
}

/* Function to process a single line and check for matches */
int process_line(const char* line, const char* pattern, const char* filename, int line_num) {
    int match = pattern_match(line, pattern);
    
    if (invert_match) {
        match = !match;
    }
    
    if (count_only) {
        return match;
    }
    
    if (match) {
        if (show_filename && filename) {
            printf("%s:", filename);
        }
        
        if (line_numbers) {
            printf("%d:", line_num);
        }
        
        printf("%s\n", line);
    }
    
    return match;
}

/* Function to search pattern in a file */
int search_file(FILE* file, const char* pattern, const char* filename) {
    char line[MAX_LINE_LENGTH];
    int line_num = 0;
    int match_count = 0;
    
    while (fgets(line, sizeof(line), file)) {
        line_num++;
        
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\n') {
            line[len - 1] = '\0';
        }
        
        if (process_line(line, pattern, filename, line_num)) {
            match_count++;
        }
    }
    
    if (count_only) {
        if (show_filename && filename) {
            printf("%s:", filename);
        }
        printf("%d\n", match_count);
    }
    
    return match_count;
}

/* Function to search pattern in multiple files */
int search_files(const char* pattern, char* filenames[], int file_count) {
    int total_matches = 0;
    int files_processed = 0;
    
    show_filename = (file_count > 1);
    
    for (int i = 0; i < file_count; i++) {
        FILE* file;
        int matches;
        
        if (strcmp(filenames[i], "-") == 0) {
            file = stdin;
            filenames[i] = "(standard input)";
        } else {
            file = fopen(filenames[i], "r");
            if (!file) {
                perror(filenames[i]);
                continue;
            }
        }
        
        matches = search_file(file, pattern, show_filename ? filenames[i] : NULL);
        total_matches += matches;
        files_processed++;
        
        if (file != stdin) {
            fclose(file);
        }
    }
    
    return (total_matches > 0) ? 0 : 1;
}

void print_usage(const char* program_name) {
    printf("Usage: %s [OPTIONS] PATTERN [FILE...]\n", program_name);
    printf("Search for PATTERN in each FILE.\n\n");
    printf("OPTIONS:\n");
    printf("  -i    ignore case distinctions in both pattern and input\n");
    printf("  -v    invert match: select non-matching lines\n");
    printf("  -n    print line numbers with output lines\n");
    printf("  -c    print only a count of matching lines per file\n");
    printf("  -h    display this help and exit\n\n");
    printf("If no FILE is given, read standard input.\n");
    printf("If multiple FILEs are given, filenames are shown in output.\n\n");
    printf("Examples:\n");
    printf("  %s \"hello\" file.txt\n", program_name);
    printf("  %s -i \"PATTERN\" file1.txt file2.txt\n", program_name);
    printf("  %s -n \"search\" < input.txt\n", program_name);
    printf("  cat file.txt | %s -v \"exclude\"\n", program_name);
}


int main(int argc, char* argv[]) {
    int opt;
    char* pattern;
    char** filenames;
    int file_count;
    int result;
    
    while ((opt = getopt(argc, argv, "ivnch")) != -1) {
        switch (opt) {
            case 'i':
                ignore_case = 1;
                break;
            case 'v':
                invert_match = 1;
                break;
            case 'n':
                line_numbers = 1;
                break;
            case 'c':
                count_only = 1;
                break;
            case 'h':
                print_usage(argv[0]);
                return 0;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }

    if (optind >= argc) {
        fprintf(stderr, "grep: missing pattern\n");
        print_usage(argv[0]);
        return 1;
    }
    
    pattern = argv[optind];
    
    if (optind + 1 < argc) {
        filenames = &argv[optind + 1];
        file_count = argc - optind - 1;
    } else {
        /* Read from stdin */
        static char* stdin_file = "-";
        filenames = &stdin_file;
        file_count = 1;
    }
    
    result = search_files(pattern, filenames, file_count);
    
    return result;
}