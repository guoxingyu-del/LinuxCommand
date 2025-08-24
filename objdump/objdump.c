#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <elf.h>
#include <errno.h>
#include <getopt.h>

static int show_file_header = 0;
static int show_section_headers = 0;
static int show_program_headers = 0;
static int show_symbol_table = 0;
static int disassemble = 0;

/* Structure to hold file information */
typedef struct {
    void* data;           /* Memory mapped file data */
    size_t size;          /* File size */
    Elf64_Ehdr* ehdr;     /* ELF header */
    Elf64_Shdr* shdr;     /* Section headers */
    char* strtab;         /* String table */
} elf_file;

/* Function to get ELF class name */
const char* get_elf_class(unsigned char class) {
    switch (class) {
        case ELFCLASSNONE: return "none";
        case ELFCLASS32: return "ELF32";
        case ELFCLASS64: return "ELF64";
        default: return "unknown";
    }
}

/* Function to get ELF data encoding name */
const char* get_elf_data(unsigned char data) {
    switch (data) {
        case ELFDATANONE: return "none";
        case ELFDATA2LSB: return "2's complement, little endian";
        case ELFDATA2MSB: return "2's complement, big endian";
        default: return "unknown";
    }
}

/* Function to get ELF file type name */
const char* get_elf_type(Elf64_Half type) {
    switch (type) {
        case ET_NONE: return "NONE (None)";
        case ET_REL: return "REL (Relocatable file)";
        case ET_EXEC: return "EXEC (Executable file)";
        case ET_DYN: return "DYN (Shared object file)";
        case ET_CORE: return "CORE (Core file)";
        default: return "unknown";
    }
}

/* Function to get ELF machine type name */
const char* get_elf_machine(Elf64_Half machine) {
    switch (machine) {
        case EM_NONE: return "None";
        case EM_386: return "Intel 80386";
        case EM_X86_64: return "Advanced Micro Devices X86-64";
        case EM_ARM: return "ARM";
        case EM_AARCH64: return "AArch64";
        default: return "unknown";
    }
}

/* Function to get section type name */
const char* get_section_type(Elf64_Word type) {
    switch (type) {
        case SHT_NULL: return "NULL";
        case SHT_PROGBITS: return "PROGBITS";
        case SHT_SYMTAB: return "SYMTAB";
        case SHT_STRTAB: return "STRTAB";
        case SHT_RELA: return "RELA";
        case SHT_HASH: return "HASH";
        case SHT_DYNAMIC: return "DYNAMIC";
        case SHT_NOTE: return "NOTE";
        case SHT_NOBITS: return "NOBITS";
        case SHT_REL: return "REL";
        case SHT_DYNSYM: return "DYNSYM";
        default: return "unknown";
    }
}

/* Function to get program header type name */
const char* get_program_type(Elf64_Word type) {
    switch (type) {
        case PT_NULL: return "NULL";
        case PT_LOAD: return "LOAD";
        case PT_DYNAMIC: return "DYNAMIC";
        case PT_INTERP: return "INTERP";
        case PT_NOTE: return "NOTE";
        case PT_SHLIB: return "SHLIB";
        case PT_PHDR: return "PHDR";
        case PT_GNU_EH_FRAME: return "GNU_EH_FRAME";
        case PT_GNU_STACK: return "GNU_STACK";
        case PT_GNU_RELRO: return "GNU_RELRO";
        default: return "unknown";
    }
}

/* Function to get symbol binding */
const char* get_symbol_bind(unsigned char bind) {
    switch (bind) {
        case STB_LOCAL: return "LOCAL";
        case STB_GLOBAL: return "GLOBAL";
        case STB_WEAK: return "WEAK";
        default: return "unknown";
    }
}

/* Function to get symbol type */
const char* get_symbol_type(unsigned char type) {
    switch (type) {
        case STT_NOTYPE: return "NOTYPE";
        case STT_OBJECT: return "OBJECT";
        case STT_FUNC: return "FUNC";
        case STT_SECTION: return "SECTION";
        case STT_FILE: return "FILE";
        default: return "unknown";
    }
}

/* Function to validate ELF file */
int validate_elf(elf_file* elf) {
    if (elf->size < sizeof(Elf64_Ehdr)) {
        fprintf(stderr, "File too small to be ELF\n");
        return -1;
    }
    
    if (memcmp(elf->ehdr->e_ident, ELFMAG, SELFMAG) != 0) {
        fprintf(stderr, "Not an ELF file\n");
        return -1;
    }
    
    if (elf->ehdr->e_ident[EI_CLASS] != ELFCLASS64) {
        fprintf(stderr, "Only 64-bit ELF files are supported\n");
        return -1;
    }
    
    return 0;
}

/* Function to initialize ELF file structure */
int init_elf_file(elf_file* elf) {
    elf->ehdr = (Elf64_Ehdr*)elf->data;
    
    if (validate_elf(elf) != 0) {
        return -1;
    }
    
    if (elf->ehdr->e_shoff != 0) {
        elf->shdr = (Elf64_Shdr*)((char*)elf->data + elf->ehdr->e_shoff);
        
        /* Find string table */
        if (elf->ehdr->e_shstrndx != SHN_UNDEF) {
            Elf64_Shdr* strtab_hdr = &elf->shdr[elf->ehdr->e_shstrndx];
            elf->strtab = (char*)elf->data + strtab_hdr->sh_offset;
        }
    }
    
    return 0;
}

/* Function to display file header */
void display_file_header(elf_file* elf, const char* filename) {
    Elf64_Ehdr* ehdr = elf->ehdr;
    
    printf("%s:     file format elf64-x86-64\n\n", filename);
    printf("ELF Header:\n");
    printf("  Magic:   ");
    for (int i = 0; i < EI_NIDENT; i++) {
        printf("%02x ", ehdr->e_ident[i]);
    }
    printf("\n");
    
    printf("  Class:                             %s\n", get_elf_class(ehdr->e_ident[EI_CLASS]));
    printf("  Data:                              %s\n", get_elf_data(ehdr->e_ident[EI_DATA]));
    printf("  Version:                           %d (current)\n", ehdr->e_ident[EI_VERSION]);
    printf("  Type:                              %s\n", get_elf_type(ehdr->e_type));
    printf("  Machine:                           %s\n", get_elf_machine(ehdr->e_machine));
    printf("  Version:                           0x%x\n", ehdr->e_version);
    printf("  Entry point address:               0x%lx\n", ehdr->e_entry);
    printf("  Start of program headers:          %ld (bytes into file)\n", ehdr->e_phoff);
    printf("  Start of section headers:          %ld (bytes into file)\n", ehdr->e_shoff);
    printf("  Flags:                             0x%x\n", ehdr->e_flags);
    printf("  Size of this header:               %d (bytes)\n", ehdr->e_ehsize);
    printf("  Size of program headers:           %d (bytes)\n", ehdr->e_phentsize);
    printf("  Number of program headers:         %d\n", ehdr->e_phnum);
    printf("  Size of section headers:           %d (bytes)\n", ehdr->e_shentsize);
    printf("  Number of section headers:         %d\n", ehdr->e_shnum);
    printf("  Section header string table index: %d\n", ehdr->e_shstrndx);
    printf("\n");
}

/* Function to display section headers */
void display_section_headers(elf_file* elf) {
    if (elf->ehdr->e_shoff == 0) {
        printf("There are no section headers in this file.\n");
        return;
    }
    
    printf("Sections:\n");
    printf("Idx Name          Size      VMA               LMA               File off  Algn\n");
    
    for (int i = 0; i < elf->ehdr->e_shnum; i++) {
        Elf64_Shdr* shdr = &elf->shdr[i];
        const char* name = "";
        
        if (elf->strtab && shdr->sh_name != 0) {
            name = elf->strtab + shdr->sh_name;
        }
        
        printf("%3d %-13s %08lx  %016lx  %016lx  %08lx  2**%ld\n",
                i,
                name,
                shdr->sh_size,
                shdr->sh_addr,
                shdr->sh_addr,
                shdr->sh_offset,
                __builtin_ctzl(shdr->sh_addralign ? shdr->sh_addralign : 1));
        
        printf("                  ");
        if (shdr->sh_flags & SHF_ALLOC) printf("ALLOC ");
        if (shdr->sh_flags & SHF_EXECINSTR) printf("EXEC ");
        if (shdr->sh_flags & SHF_WRITE) printf("WRITE ");
        if (shdr->sh_type == SHT_PROGBITS) printf("CONTENTS ");
        if (shdr->sh_type == SHT_NOBITS) printf("BSS ");
        printf("\n");
    }
    printf("\n");
}

/* Function to display program headers */
void display_program_headers(elf_file* elf) {
    if (elf->ehdr->e_phoff == 0) {
        printf("There are no program headers in this file.\n");
        return;
    }
    
    Elf64_Phdr* phdr = (Elf64_Phdr*)((char*)elf->data + elf->ehdr->e_phoff);
    
    printf("Program Headers:\n");
    printf("  Type           Offset             VirtAddr           PhysAddr\n");
    printf("                 FileSiz            MemSiz              Flags  Align\n");
    
    for (int i = 0; i < elf->ehdr->e_phnum; i++) {
        printf("  %-14s 0x%016lx 0x%016lx 0x%016lx\n",
                get_program_type(phdr[i].p_type),
                phdr[i].p_offset,
                phdr[i].p_vaddr,
                phdr[i].p_paddr);
        
        printf("                 0x%016lx 0x%016lx  ",
                phdr[i].p_filesz,
                phdr[i].p_memsz);
        
        printf("%c%c%c    ",
                (phdr[i].p_flags & PF_R) ? 'R' : ' ',
                (phdr[i].p_flags & PF_W) ? 'W' : ' ',
                (phdr[i].p_flags & PF_X) ? 'E' : ' ');
        
        printf("0x%lx\n", phdr[i].p_align);
    }
    printf("\n");
}

/* Function to display symbol table */
void display_symbol_table(elf_file* elf) {
    Elf64_Shdr* symtab_hdr = NULL;
    Elf64_Shdr* strtab_hdr = NULL;
    
    for (int i = 0; i < elf->ehdr->e_shnum; i++) {
        if (elf->shdr[i].sh_type == SHT_SYMTAB) {
            symtab_hdr = &elf->shdr[i];
            /* Get associated string table */
            if (symtab_hdr->sh_link < elf->ehdr->e_shnum) {
                strtab_hdr = &elf->shdr[symtab_hdr->sh_link];
            }
            break;
        }
    }
    
    if (!symtab_hdr) {
        printf("No symbol table found.\n");
        return;
    }
    
    Elf64_Sym* symtab = (Elf64_Sym*)((char*)elf->data + symtab_hdr->sh_offset);
    char* sym_strtab = (char*)elf->data + strtab_hdr->sh_offset;
    int sym_count = symtab_hdr->sh_size / sizeof(Elf64_Sym);
    
    printf("SYMBOL TABLE:\n");
    
    for (int i = 0; i < sym_count; i++) {
        Elf64_Sym* sym = &symtab[i];
        const char* name = "";
        
        if (sym->st_name != 0) {
            name = sym_strtab + sym->st_name;
        }
        
        printf("%016lx %c%c%c%c%c%c %08lx ",
                sym->st_value,
                (ELF64_ST_BIND(sym->st_info) == STB_LOCAL) ? 'l' : 'g',
                (ELF64_ST_BIND(sym->st_info) == STB_WEAK) ? 'w' : ' ',
                (ELF64_ST_TYPE(sym->st_info) == STT_FUNC) ? 'F' : ' ',
                (ELF64_ST_TYPE(sym->st_info) == STT_OBJECT) ? 'O' : ' ',
                (sym->st_shndx == SHN_UNDEF) ? 'U' : ' ',
                ' ',
                sym->st_size);
        
        if (sym->st_shndx == SHN_UNDEF) {
            printf("*UND*");
        } else if (sym->st_shndx == SHN_ABS) {
            printf("*ABS*");
        } else if (sym->st_shndx < elf->ehdr->e_shnum) {
            const char* section_name = "";
            if (elf->strtab && elf->shdr[sym->st_shndx].sh_name != 0) {
                section_name = elf->strtab + elf->shdr[sym->st_shndx].sh_name;
            }
            printf("%-10s", section_name);
        }
        
        printf("\t%s\n", name);
    }
    printf("\n");
}

/* Simplified disassembly function - just shows hex bytes */
void display_disassembly(elf_file* elf) {
    /* Find .text section */
    Elf64_Shdr* text_hdr = NULL;
    
    for (int i = 0; i < elf->ehdr->e_shnum; i++) {
        if (elf->strtab && elf->shdr[i].sh_name != 0) {
            const char* name = elf->strtab + elf->shdr[i].sh_name;
            if (strcmp(name, ".text") == 0) {
                text_hdr = &elf->shdr[i];
                break;
            }
        }
    }
    
    if (!text_hdr) {
        printf("No .text section found for disassembly.\n");
        return;
    }
    
    printf("Disassembly of section .text:\n\n");
    
    unsigned char* text_data = (unsigned char*)elf->data + text_hdr->sh_offset;
    size_t text_size = text_hdr->sh_size;
    
    /* Display hex dump with addresses */
    for (size_t i = 0; i < text_size; i += 16) {
        printf("%08lx: ", text_hdr->sh_addr + i);
        
        for (int j = 0; j < 16 && i + j < text_size; j++) {
            printf("%02x ", text_data[i + j]);
        }
        
        for (int j = text_size - i; j < 16; j++) {
            printf("   ");
        }
        
        printf(" ");
        
        /* Print ASCII representation */
        for (int j = 0; j < 16 && i + j < text_size; j++) {
            unsigned char c = text_data[i + j];
            printf("%c", (c >= 32 && c < 127) ? c : '.');
        }
        
        printf("\n");
    }
    printf("\n");
}

void print_usage(const char* program_name) {
    printf("Usage: %s [OPTIONS] file...\n", program_name);
    printf("Display information from object files.\n\n");
    printf("OPTIONS:\n");
    printf("  -f    Display the contents of the overall file header\n");
    printf("  -h    Display the contents of the section headers\n");
    printf("  -l    Display the contents of the program headers\n");
    printf("  -t    Display the contents of the symbol table(s)\n");
    printf("  -d    Display assembler contents of executable sections (hex dump)\n");
    printf("  -a    Equivalent to: -f -h -l -t\n");
}

/* Function to process a single file */
int process_file(const char* filename) {
    int fd;
    struct stat st;
    elf_file elf = {0};
    int result = 0;
    
    fd = open(filename, O_RDONLY);
    if (fd == -1) {
        perror(filename);
        return 1;
    }
    
    if (fstat(fd, &st) == -1) {
        perror("fstat");
        close(fd);
        return 1;
    }
    
    elf.size = st.st_size;
    
    elf.data = mmap(NULL, elf.size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (elf.data == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return 1;
    }
    
    if (init_elf_file(&elf) != 0) {
        result = 1;
        goto cleanup;
    }
    
    if (show_file_header) {
        display_file_header(&elf, filename);
    }
    
    if (show_section_headers) {
        display_section_headers(&elf);
    }
    
    if (show_program_headers) {
        display_program_headers(&elf);
    }
    
    if (show_symbol_table) {
        display_symbol_table(&elf);
    }
    
    if (disassemble) {
        display_disassembly(&elf);
    }
    
cleanup:
    munmap(elf.data, elf.size);
    close(fd);
    
    return result;
}

int main(int argc, char* argv[]) {
    int opt;
    int show_all = 0;
    
    while ((opt = getopt(argc, argv, "fhltda")) != -1) {
        switch (opt) {
            case 'f':
                show_file_header = 1;
                break;
            case 'h':
                show_section_headers = 1;
                break;
            case 'l':
                show_program_headers = 1;
                break;
            case 't':
                show_symbol_table = 1;
                break;
            case 'd':
                disassemble = 1;
                break;
            case 'a':
                show_all = 1;
                break;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }
    
    if (optind >= argc) {
        fprintf(stderr, "objdump: no input files specified\n");
        print_usage(argv[0]);
        return 1;
    }
    
    if (show_all) {
        show_file_header = show_section_headers = show_program_headers = show_symbol_table = 1;
    } else if (!show_file_header && !show_section_headers && !show_program_headers &&
                !show_symbol_table && !disassemble) {
        show_file_header = show_section_headers = show_program_headers = show_symbol_table = 1;
    }
    
    int overall_result = 0;
    for (int i = optind; i < argc; i++) {
        if (process_file(argv[i]) != 0) {
            overall_result = 1;
        }
    }
    
    return overall_result;
}