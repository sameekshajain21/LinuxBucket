# LinuxBucket

A collection of four core operating system components built from scratch in **C/C++**, with Makefile-driven modular builds. Each component targets a fundamental OS abstraction — program loading, process management, scheduling, and threading — implemented at a low level without relying on libc convenience wrappers.

---

## Components

### 1. ELF Loader
Loads and executes **32-bit Linux ELF executables** using a paging-based memory model.

- Parses ELF headers and program headers manually
- Maps loadable segments into memory with correct permissions (R/W/X)
- Sets up the initial stack (argv, envp, auxiliary vectors) per the Linux ABI
- Transfers control to the ELF entry point
- Minimal memory footprint — only pages that are needed are allocated

```
Input: a 32-bit ELF binary
Output: the binary runs, as if exec'd by the kernel
```

---

### 2. Unix Shell
A custom interactive shell supporting a full command execution lifecycle.

**Features:**
- Command parsing and tokenization
- `fork` / `exec` / `wait` for process creation
- I/O redirection (`<`, `>`, `>>`)
- Pipes (`cmd1 | cmd2 | cmd3`)
- Background process execution (`&`)
- Daemon process handling — detaches from terminal, survives shell exit
- Built-in commands: `cd`, `exit`, `jobs`
- Signal handling (`SIGCHLD`, `SIGINT`, `SIGTSTP`)

---

### 3. Process Scheduler
A user-space process scheduler implementing **priority-based preemptive scheduling**.

- Manages a run queue of simulated processes with configurable priorities
- Preempts lower-priority processes when a higher-priority one becomes runnable
- Handles process states: READY, RUNNING, BLOCKED, TERMINATED
- Configurable time quantum for round-robin within the same priority level
- Outputs a scheduling trace showing context switches and turnaround times

---

### 4. Multithreader
A lightweight user-space threading library.

- Thread creation, yield, and join primitives
- Context switching via `ucontext_t` (saves/restores registers and stack)
- Independent stack allocation per thread
- Cooperative scheduling — threads yield explicitly or on blocking calls
- Mutex primitives for basic synchronization

---

## Build System

Each component is built independently using its own `Makefile`:

```bash
# Build a specific component
cd elf-loader && make

# Build all components
make all

# Clean build artifacts
make clean
```

The root `Makefile` orchestrates all four sub-builds, with each component's object files kept isolated to prevent symbol clashes.

---

## Tech Stack

| | |
|---|---|
| **Languages** | C, C++ |
| **Build** | GNU Make (Makefile) |
| **Platform** | Unix/Linux (x86-32 for ELF loader, x86-64 for others) |
| **Key APIs** | `mmap`, `mprotect`, `fork`, `exec`, `wait`, `ucontext_t`, `signal` |
| **Tools** | `readelf`, `objdump`, `strace`, `gdb` |

---

## Project Structure

```
LinuxBucket/
├── elf-loader/
│   ├── loader.c
|   ├── loader.h
│   └── Makefile
├── shell/
│   ├── simpleShell.c
│   ├── myscript.sh
│   └── Makefile
├── scheduler/
│   ├── simpleScheduler.c
|   |── dummy_main.h
│   ├── shared.c
|   |── shared.h
│   └── Makefile
├── multithreader/
│   ├── simple-multithreader.h
│   └── Makefile
```

---

## What I Learned

- How the Linux kernel loads ELF binaries and sets up process memory
- The mechanics of `fork`/`exec`/`wait` and Unix process management
- How preemptive schedulers manage run queues and context switches
- How threading libraries implement context switching in user space without kernel threads
- Writing defensive C — no memory leaks, no undefined behavior, every syscall return checked
