#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>
#include <time.h>

/* Structure to hold memory information */
struct mem_info {
    unsigned long total_mem;
    unsigned long free_mem;
    unsigned long used_mem;
    unsigned long buffers;
    unsigned long cached;
    unsigned long swap_total;
    unsigned long swap_free;
    unsigned long swap_used;
};

/* Structure to hold CPU statistics */
struct cpu_stats {
    unsigned long user;
    unsigned long nice;
    unsigned long system;
    unsigned long idle;
    unsigned long iowait;
    unsigned long irq;
    unsigned long softirq;
};

/* Function to read memory information from /proc/meminfo */
int read_meminfo(struct mem_info *mem) {
    FILE *fp;
    char line[256];
    char key[64];
    unsigned long value;
    
    fp = fopen("/proc/meminfo", "r");
    if (fp == NULL) {
        perror("Failed to open /proc/meminfo");
        return -1;
    }

    memset(mem, 0, sizeof(struct mem_info));
    
    while (fgets(line, sizeof(line), fp)) {
        if (sscanf(line, "%s %lu", key, &value) == 2) {
            if (strcmp(key, "MemTotal:") == 0) {
                mem->total_mem = value;
            } else if (strcmp(key, "MemFree:") == 0) {
                mem->free_mem = value;
            } else if (strcmp(key, "Buffers:") == 0) {
                mem->buffers = value;
            } else if (strcmp(key, "Cached:") == 0) {
                mem->cached = value;
            } else if (strcmp(key, "SwapTotal:") == 0) {
                mem->swap_total = value;
            } else if (strcmp(key, "SwapFree:") == 0) {
                mem->swap_free = value;
            }
        }
    }
    
    fclose(fp);
    
    mem->used_mem = mem->total_mem - mem->free_mem - mem->buffers - mem->cached;
    mem->swap_used = mem->swap_total - mem->swap_free;
    
    return 0;
}

/* Function to read CPU statistics from /proc/stat */
int read_cpu_stats(struct cpu_stats *cpu) {
    FILE *fp;
    char line[256];
    
    fp = fopen("/proc/stat", "r");
    if (fp == NULL) {
        perror("Failed to open /proc/stat");
        return -1;
    }
    
    if (fgets(line, sizeof(line), fp)) {
        sscanf(line, "cpu %lu %lu %lu %lu %lu %lu %lu",
                &cpu->user, &cpu->nice, &cpu->system, &cpu->idle,
                &cpu->iowait, &cpu->irq, &cpu->softirq);
    }
    
    fclose(fp);
    return 0;
}

/* Function to calculate CPU usage percentage between two readings */
void calculate_cpu_usage(struct cpu_stats *prev, struct cpu_stats *curr,
                        int *user_pct, int *sys_pct, int *idle_pct, int *wait_pct) {
    unsigned long prev_total = prev->user + prev->nice + prev->system + 
                                prev->idle + prev->iowait + prev->irq + prev->softirq;
    unsigned long curr_total = curr->user + curr->nice + curr->system + 
                                curr->idle + curr->iowait + curr->irq + curr->softirq;
    
    unsigned long total_diff = curr_total - prev_total;
    
    if (total_diff == 0) {
        *user_pct = *sys_pct = *idle_pct = *wait_pct = 0;
        return;
    }
    
    *user_pct = ((curr->user + curr->nice) - (prev->user + prev->nice)) * 100 / total_diff;
    *sys_pct = (curr->system - prev->system) * 100 / total_diff;
    *idle_pct = (curr->idle - prev->idle) * 100 / total_diff;
    *wait_pct = (curr->iowait - prev->iowait) * 100 / total_diff;
}

/* Function to print header */
void print_header() {
    printf("procs -----------memory---------- ---swap-- -----io---- -system-- ------cpu-----\n");
    printf(" r  b   swpd   free   buff  cache   si   so    bi    bo   in   cs us sy id wa st\n");
}

/* Function to print vmstat line */
void print_vmstat_line(struct mem_info *mem, int user_pct, int sys_pct, 
                        int idle_pct, int wait_pct) {
    printf("%2d %2d %6lu %6lu %6lu %6lu %4d %4d %5d %5d %4d %4d %2d %2d %2d %2d %2d\n",
            1,  /* running processes */
            0,  /* blocked processes */
            mem->swap_used,
            mem->free_mem,
            mem->buffers,
            mem->cached,
            0,  /* swap in */
            0,  /* swap out */
            0,  /* blocks in */
            0,  /* blocks out */
            0,  /* interrupts */
            0,  /* context switches */
            user_pct,
            sys_pct,
            idle_pct,
            wait_pct,
            0   /* stolen time */
    );
}

/* Function to print usage information */
void print_usage(const char *prog_name) {
    printf("Usage: %s [options] [delay [count]]\n", prog_name);
    printf("Options:\n");
    printf("  -h, --help     Display this help message\n");
    printf("  -n, --one-header  Display header only once\n");
    printf("  -t, --timestamp   Include timestamp in output\n");
    printf("\nArguments:\n");
    printf("  delay          Delay between updates in seconds\n");
    printf("  count          Number of updates (default: infinite)\n");
    printf("\nExample:\n");
    printf("  %s              # Single snapshot\n", prog_name);
    printf("  %s 2            # Update every 2 seconds\n", prog_name);
    printf("  %s 1 5          # Update every second, 5 times\n", prog_name);
}

int main(int argc, char *argv[]) {
    int opt;
    int one_header = 0;
    int show_timestamp = 0;
    int delay = 0;
    int count = -1; /* -1 means infinite */
    int iteration = 0;
    
    struct mem_info mem;
    struct cpu_stats prev_cpu, curr_cpu;
    int user_pct = 0, sys_pct = 0, idle_pct = 0, wait_pct = 0;
    
    static struct option long_options[] = {
        {"help", no_argument, 0, 'h'},
        {"one-header", no_argument, 0, 'n'},
        {"timestamp", no_argument, 0, 't'},
        {0, 0, 0, 0}
    };
    
    while ((opt = getopt_long(argc, argv, "hnt", long_options, NULL)) != -1) {
        switch (opt) {
            case 'h':
                print_usage(argv[0]);
                return 0;
            case 'n':
                one_header = 1;
                break;
            case 't':
                show_timestamp = 1;
                break;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }
    
    if (optind < argc) {
        delay = atoi(argv[optind]);
        if (delay <= 0) {
            fprintf(stderr, "Invalid delay value\n");
            return 1;
        }
        optind++;
        
        if (optind < argc) {
            count = atoi(argv[optind]);
            if (count <= 0) {
                fprintf(stderr, "Invalid count value\n");
                return 1;
            }
        }
    }
    
    /* Get initial CPU stats for percentage calculation */
    if (read_cpu_stats(&prev_cpu) != 0) {
        return 1;
    }
    
    while (count == -1 || iteration < count) {
        if ((iteration == 0) || (!one_header && iteration % 20 == 0)) {
            if (show_timestamp && iteration > 0) {
                time_t now = time(NULL);
                printf("\n%s", ctime(&now));
            }
            print_header();
        }
        
        if (read_meminfo(&mem) != 0) {
            return 1;
        }
        
        if (read_cpu_stats(&curr_cpu) != 0) {
            return 1;
        }
        
        if (iteration > 0) {
            calculate_cpu_usage(&prev_cpu, &curr_cpu, &user_pct, &sys_pct, &idle_pct, &wait_pct);
        }
        
        print_vmstat_line(&mem, user_pct, sys_pct, idle_pct, wait_pct);
        
        prev_cpu = curr_cpu;
        
        iteration++;
        
        if (delay > 0 && (count == -1 || iteration < count)) {
            sleep(delay);
        } else if (delay == 0) {
            /* If no delay specified, just run once */
            break;
        }
    }
    
    return 0;
}