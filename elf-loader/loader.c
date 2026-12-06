#include "loader.h"

Elf32_Ehdr *ehdr;
Elf32_Phdr *phdr;
int fd;
int _start();

/*
 * release memory and other cleanups
 */
void loader_cleanup() {
  close(fd);
  free(ehdr);
  free(phdr);
  }
void error(char *msg) {
  perror(msg);
  loader_cleanup();
  exit(1);
}


/*
 * Load and run the ELF executable file
 */
void load_and_run_elf(char** exe) {
  // opening the file
  fd = open(exe[0], O_RDONLY);

  // allocating memory for ehdr
  ehdr = (Elf32_Ehdr *)malloc(sizeof(Elf32_Ehdr));

  if (ehdr == NULL)
  {
    printf("Unable to allocate memory to ehdr\n");
  }
  //carrying out the necessary checks on elf file
  

  // 1. Load entire binary content into the memory from the ELF file.
  lseek(fd, 0, SEEK_SET);
  // reading the contents of ehdr to iterate through it
  read(fd, ehdr, sizeof(Elf32_Ehdr));

  // allocating memory for phdr
  phdr = (Elf32_Phdr *)malloc(sizeof(Elf32_Phdr) * ehdr->e_phnum);

  if (phdr == NULL)
  {
    printf("Unable to allocate memory to phdr\n");
  }
  // making the pointer point to phdr
  lseek(fd, ehdr->e_phoff, SEEK_SET);
  // 2. Iterate through the PHDR table and find the section of PT_LOAD
  //    type that contains the address of the entrypoint method in fib.c

  // reading the contents of phdr
  read(fd, phdr, sizeof(Elf32_Phdr) * ehdr->e_phnum);

  // finding the PT_LOAD
  void *entry_ptr = NULL;

  for (int i = 0; i < ehdr->e_phnum; i++) {
        if (phdr[i].p_type != PT_LOAD) continue;

        void *virmem = mmap(NULL, phdr[i].p_memsz,
                            PROT_READ | PROT_WRITE | PROT_EXEC,
                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (virmem == MAP_FAILED) {
            error("could not mmap segment");
        }

        // seek to the segment offset
        if (lseek(fd, phdr[i].p_offset, SEEK_SET) == -1) {
            error("could not seek segment data");
        }

        if (read(fd, virmem, phdr[i].p_memsz) < 0) {
            error("could not read segment");
        }

        // check if entrypoint lies inside this segment
        Elf32_Addr seg_start = phdr[i].p_vaddr; //p_vaddr which defines the address at which position-dependent code should exist
        Elf32_Addr seg_end   = phdr[i].p_vaddr + phdr[i].p_memsz; //ending of the header by adding the size to the start

        if (ehdr->e_entry >= seg_start && ehdr->e_entry < seg_end) {
            Elf32_Addr offset = ehdr->e_entry - seg_start;
            entry_ptr = (uint8_t*)virmem + offset;
        }
    }

    if (!entry_ptr) {
        error("entrypoint not found");
    }

    int (*_start)(void) = (int (*)(void))entry_ptr;
    int result = _start();
    printf("User _start return value = %d\n", result);
}
int main(int argc, char **argv)
{
  if (argc != 2)
  {

    printf("Usage: %d <ELF Executible> \n", *argv[0]);
    exit(1);
  }

  load_and_run_elf(&argv[1]);

  loader_cleanup();

  return 0;
}


  
  

