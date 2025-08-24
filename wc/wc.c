#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <getopt.h>

/* Structure to hold count statistics */
typedef struct {
    long lines;
    long words; 
    long chars;
} count_stats;

/* Function to count lines, words, and characters in a file */
count_stats count_file(FILE *file) {
    count_stats stats = {0, 0, 0};
    int ch;
    int in_word = 0; // Flag to track if we're currently inside a word
    
    while ((ch = fgetc(file)) != EOF) {
        stats.chars++;
        
        if (ch == '\n') {
            stats.lines++;
        }
        
        if (isspace(ch) || ch == '\n') {
            if (in_word) {
                stats.words++;
                in_word = 0;
            }
        } else {
            in_word = 1;
        }
    }
    
    if (in_word) {
        stats.words++;
        stats.lines++;
    }
    
    return stats;
}

/* Function to print statistics based on enabled flags */
void print_stats(count_stats stats, int show_lines, int show_words, int show_chars, const char *filename) {
    if (show_lines) {
        printf("%8ld", stats.lines);
    }
    if (show_words) {
        printf("%8ld", stats.words);
    }
    if (show_chars) {
        printf("%8ld", stats.chars);
    }
    
    if (filename) {
        printf(" %s", filename);
    }
    printf("\n");
}

/* Function to display usage information */
void print_usage(const char *program_name) {
    printf("Usage: %s [-l] [-w] [-c] [file...]\n", program_name);
    printf("  -l    count lines\n");
    printf("  -w    count words\n");
    printf("  -c    count characters\n");
    printf("  If no options are specified, all counts are displayed\n");
    printf("  If no file is specified, reads from standard input\n");
    printf("\n");
}

int main(int argc, char *argv[]) {
    print_usage(argv[0]);
    int opt;
    int show_lines = 0, show_words = 0, show_chars = 0;
    int total_files = 0;
    count_stats total_stats = {0, 0, 0};
    
    while ((opt = getopt(argc, argv, "lwc")) != -1) {
        switch (opt) {
            case 'l':
                show_lines = 1;
                break;
            case 'w':
                show_words = 1;
                break;
            case 'c':
                show_chars = 1;
                break;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }
    
    if (!show_lines && !show_words && !show_chars) {
        show_lines = show_words = show_chars = 1;
    }
    
    // If no files specified, read from stdin
    if (optind >= argc) {
        count_stats stats = count_file(stdin);
        print_stats(stats, show_lines, show_words, show_chars, NULL);
    } else {
        for (int i = optind; i < argc; i++) {
            FILE *file = fopen(argv[i], "r");
            if (file == NULL) {
                perror(argv[i]);
                continue;
            }
            
            count_stats stats = count_file(file);
            print_stats(stats, show_lines, show_words, show_chars, argv[i]);
            
            total_stats.lines += stats.lines;
            total_stats.words += stats.words;
            total_stats.chars += stats.chars;
            total_files++;
            
            fclose(file);
        }
        
        if (total_files > 1) {
            print_stats(total_stats, show_lines, show_words, show_chars, "total");
        }
    }
    
    return 0;
}