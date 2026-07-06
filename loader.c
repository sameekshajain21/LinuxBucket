#include "loader.h"
#include <signal.h>
int _start();

int segment_number = 0;
Elf32_Phdr *phdr;
Elf32_Ehdr *ehdr;

struct sigaction sa;

int page_faults = 0;
int page_allocations = 0;
int internal_fragmentation = 0;

int fd;

static void my_handler(int signum, siginfo_t *info, void *context)
{
    static int counter = 0;
    if (signum == SIGSEGV)
    {
        char buff1[100] = "\nCaught SIGSEV signal\n";
        ssize_t bytes_written = write(STDOUT_FILENO, buff1, sizeof(buff1));

        // Check for errors in the write operation
        if (bytes_written == -1)
        {
            perror("write");
            exit(1);
        }

        printf("Faulting address: %p\n", info->si_addr);

        
        // Increment internal fragmentation counter
        

        for (int i = 0; i < ehdr->e_phnum; i++)
        {
            if ((uintptr_t)info->si_addr >= phdr[i].p_vaddr &&
                (uintptr_t)info->si_addr < (phdr[i].p_vaddr + phdr[i].p_memsz))
            {
                printf("Segment found in phdr[%d]\n", i);
                segment_number = i;
                int q = phdr[segment_number].p_memsz / 4096;
        	int r = phdr[segment_number].p_memsz % 4096;
        	if (r > 0)
        	{
            	q = q + 1;
        	}

        	void *virtual_mem = mmap(info->si_addr,4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, 0, 0);
        	if (virtual_mem == NULL)
        	{
            	printf("Unable to allocate memory using mmap\n");
        	}
        	page_faults+=1;
        	page_allocations += 1;
                internal_fragmentation = (( q*4096) - phdr[segment_number].p_memsz);
                if (lseek(fd, phdr[segment_number].p_offset, SEEK_SET) == -1)
                {
                    perror("lseek");
                    exit(1);
                }
                ssize_t bytes_read = read(fd, virtual_mem, phdr[segment_number].p_filesz);
                if (bytes_read == -1)
                {
                    perror("read");
                    free(virtual_mem); // Release allocated memory before exiting
                    exit(1);
                }
                break;
            }
        }
    }
}

/*
 * Load and run the ELF executable file
 */
void load_and_run_elf(char *exe)
{
    void *virtual_mem;

    // opening the file
    fd = open(exe, O_RDONLY);
    if (fd == -1)
    {
        perror("open");
        exit(1);
    }

    // allocating memory for ehdr
    ehdr = (Elf32_Ehdr *)malloc(sizeof(Elf32_Ehdr));

    if (ehdr == NULL)
    {
        printf("Unable to allocate memory to ehdr\n");
    }

    // 1. Load entire binary content into the memory from the ELF file.
    if (lseek(fd, 0, SEEK_SET) == -1)
    {
        perror("lseek");
        exit(1);
    }
    // reading the contents of ehdr to iterate through it
    ssize_t bytes_read1 = read(fd, ehdr, sizeof(Elf32_Ehdr));
    if (bytes_read1 == -1)
    {
        perror("read");
        free(ehdr); // Release allocated memory before exiting
        exit(1);
    }

    // allocating memory for phdr
    phdr = (Elf32_Phdr *)malloc(sizeof(Elf32_Phdr) * ehdr->e_phnum);

    if (phdr == NULL)
    {
        printf("Unable to allocate memory to phdr\n");
    }
    // making the pointer point to phdr
    if (lseek(fd, ehdr->e_phoff, SEEK_SET) == -1)
    {
        perror("lseeek");
        exit(1);
    }

    // reading the contents of phdr
    ssize_t bytes_read2 = read(fd, phdr, sizeof(Elf32_Phdr) * ehdr->e_phnum);
    if (bytes_read2 == -1)
    {
        perror("read");
        free(phdr);
        exit(1);
    }
    // finding the PT_LOAD
    Elf32_Addr virtual_addr = 0;

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_flags = SA_SIGINFO;
    sa.sa_sigaction = my_handler;
    if (sigaction(SIGSEGV, &sa, NULL) == -1)
    {
        perror("sigaction");
        exit(1);
    }

    // signal(SIGSEGV, my_handler)

    // 5. Typecast the address to that of function pointer matching "_start" method.

    int (*_start)() = (int (*)())((ehdr->e_entry));

    // 6. Call the "_start" method and print the value returned from the "_start"
    int result = _start();
    printf("User _start return value = %d\n", result);
    printf("Page Faults: %d\n", page_faults);
    printf("Page Allocations: %d\n", page_allocations);
    printf("Internal Fragmentation: %d bytes\n", internal_fragmentation);
}

void loader_cleanup()
{
    munmap(ehdr, sizeof(Elf32_Ehdr));
    munmap(phdr, sizeof(Elf32_Phdr) * ehdr->e_phnum);
    close(fd);
    free(ehdr);
    free(phdr);
}

int main(int argc, char **argv)
{
    if (argc != 2)
    {

        printf("Usage: %d <ELF Executible> \n", *argv[0]);
        exit(1);
    }

    load_and_run_elf(argv[1]);

    loader_cleanup();

    return 0;
}
