#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <signal.h>
#include <errno.h>
#include <getopt.h>

#define PACKET_SIZE 64
#define PING_SLEEP_RATE 1000000
#define MAX_WAIT_TIME 5          // Maximum wait time for reply in seconds

/* Global variables for statistics */
static int packets_sent = 0;
static int packets_received = 0;
static double total_time = 0.0;
static double min_time = 999999999.0;
static double max_time = 0.0;
static volatile int keep_running = 1;

/* Structure for ping packet */
struct ping_packet {
    struct icmphdr hdr;
    char data[PACKET_SIZE - sizeof(struct icmphdr)];
};

/* Function to calculate checksum for ICMP packet */
unsigned short checksum(void *data, int len) {
    unsigned short *ptr = (unsigned short *)data;
    unsigned long sum = 0;
    
    while (len > 1) {
        sum += *ptr++;
        len -= 2;
    }
    
    if (len > 0) {
        sum += *(unsigned char*)ptr << 8;
    }
    
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    
    return ~sum;
}

/* Signal handler for Ctrl+C */
void signal_handler(int sig) {
    keep_running = 0;
}

/* Function to resolve hostname to IP address */
char* resolve_hostname(const char* hostname, char* ip_str) {
    struct hostent* host_entry;
    struct in_addr addr;
    
    if (inet_aton(hostname, &addr)) {
        strcpy(ip_str, hostname);
        return ip_str;
    }
    
    host_entry = gethostbyname(hostname);
    if (host_entry == NULL) {
        return NULL;
    }
    
    strcpy(ip_str, inet_ntoa(*((struct in_addr*)host_entry->h_addr_list[0])));
    return ip_str;
}

/* Function to get current time in milliseconds */
double get_time_ms() {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)(tv.tv_sec * 1000.0) + (double)(tv.tv_usec / 1000.0);
}

/* Function to send ping packet */
int send_ping(int sockfd, struct sockaddr_in* addr, int seq) {
    struct ping_packet packet;
    double start_time;
    
    /* Initialize ICMP header */
    memset(&packet, 0, sizeof(packet));
    packet.hdr.type = ICMP_ECHO;
    packet.hdr.code = 0;
    packet.hdr.un.echo.id = getpid();
    packet.hdr.un.echo.sequence = seq;
    
    /* Fill data with timestamp */
    start_time = get_time_ms();
    memcpy(packet.data, &start_time, sizeof(start_time));
    
    packet.hdr.checksum = 0;
    packet.hdr.checksum = checksum(&packet, sizeof(packet));
    
    if (sendto(sockfd, &packet, sizeof(packet), 0, 
                (struct sockaddr*)addr, sizeof(*addr)) <= 0) {
        perror("sendto failed");
        return -1;
    }
    
    packets_sent++;
    return 0;
}

/* Function to receive and process ping reply */
int receive_ping(int sockfd, struct sockaddr_in* addr, int seq) {
    char buffer[1024];
    struct sockaddr_in recv_addr;
    socklen_t addr_len = sizeof(recv_addr);
    ssize_t bytes_received;
    struct iphdr* ip_hdr;
    struct icmphdr* icmp_hdr;
    double current_time, sent_time, rtt;
    
    bytes_received = recvfrom(sockfd, buffer, sizeof(buffer), 0,
                                (struct sockaddr*)&recv_addr, &addr_len);
    
    if (bytes_received < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            printf("Request timeout for icmp_seq=%d\n", seq);
            return -1;
        }
        perror("recvfrom failed");
        return -1;
    }
    
    current_time = get_time_ms();
    
    /* Parse IP header */
    ip_hdr = (struct iphdr*)buffer;
    icmp_hdr = (struct icmphdr*)(buffer + (ip_hdr->ihl * 4));
    
    if (icmp_hdr->type == ICMP_ECHOREPLY && 
        icmp_hdr->un.echo.id == getpid() &&
        icmp_hdr->un.echo.sequence == seq) {
        
        char* data = (char*)icmp_hdr + sizeof(struct icmphdr);
        memcpy(&sent_time, data, sizeof(sent_time));
        
        rtt = current_time - sent_time;
        
        packets_received++;
        total_time += rtt;
        if (rtt < min_time) min_time = rtt;
        if (rtt > max_time) max_time = rtt;
        
        printf("64 bytes from %s: icmp_seq=%d ttl=%d time=%.3f ms\n",
                inet_ntoa(recv_addr.sin_addr), seq, ip_hdr->ttl, rtt);
        
        return 0;
    }
    
    return -1;
}

/* Function to print statistics */
void print_statistics(const char* hostname, const char* ip_addr) {
    double packet_loss = 0.0;
    double avg_time = 0.0;
    
    if (packets_sent > 0) {
        packet_loss = ((double)(packets_sent - packets_received) / packets_sent) * 100.0;
    }
    
    if (packets_received > 0) {
        avg_time = total_time / packets_received;
    }
    
    printf("\n--- %s ping statistics ---\n", hostname);
    printf("%d packets transmitted, %d received, %.0f%% packet loss\n",
            packets_sent, packets_received, packet_loss);
    
    if (packets_received > 0) {
        printf("rtt min/avg/max = %.3f/%.3f/%.3f ms\n",
                min_time, avg_time, max_time);
    }
}

void print_usage(const char* program_name) {
    printf("Usage: %s [-c count] destination\n", program_name);
    printf("  -c count    stop after sending count packets\n");
    printf("  destination hostname or IP address to ping\n");
    printf("\nNote: This program requires root privileges to create raw sockets.\n");
}

int main(int argc, char* argv[]) {
    int sockfd;
    struct sockaddr_in addr;
    char ip_str[INET_ADDRSTRLEN];
    char* hostname;
    int count = -1;  // -1 means ping indefinitely
    int opt;
    int seq = 1;
    struct timeval timeout; 
    
    while ((opt = getopt(argc, argv, "c:")) != -1) {
        switch (opt) {
            case 'c':
                count = atoi(optarg);
                if (count <= 0) {
                    fprintf(stderr, "Invalid count: %s\n", optarg);
                    return 1;
                }
                break;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }
    
    if (optind >= argc) {
        print_usage(argv[0]);
        return 1;
    }
    
    hostname = argv[optind];
    
    if (resolve_hostname(hostname, ip_str) == NULL) {
        fprintf(stderr, "ping: cannot resolve %s: Unknown host\n", hostname);
        return 1;
    }
    
    sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (sockfd < 0) {
        perror("socket failed - need root privileges");
        return 1;
    }
    
    timeout.tv_sec = MAX_WAIT_TIME;
    timeout.tv_usec = 0;
    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
        perror("setsockopt failed");
        close(sockfd);
        return 1;
    }
    
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    inet_aton(ip_str, &addr.sin_addr);
    
    signal(SIGINT, signal_handler);
    
    printf("PING %s (%s) 56(84) bytes of data.\n", hostname, ip_str);
    
    while (keep_running && (count < 0 || seq <= count)) {
        if (send_ping(sockfd, &addr, seq) == 0) {
            receive_ping(sockfd, &addr, seq);
        }
        
        seq++;
        
        if (keep_running && (count < 0 || seq <= count)) {
            usleep(PING_SLEEP_RATE);
        }
    }
    
    print_statistics(hostname, ip_str);
    
    close(sockfd);
    return 0;
}