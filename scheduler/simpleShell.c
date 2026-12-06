#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <time.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/time.h>

#define MAX_COMMAND_LENGTH 1024
#define MAX_JOBS 100

// Structure to store job information
struct JobInfo {
    char name[MAX_COMMAND_LENGTH];
    pid_t pid;
    int completion_time;  // in multiples of TSLICE
    int wait_time;        // in multiples of TSLICE
    struct timeval submit_time;
    struct timeval end_time;
    int completed;
};

// Shared data structure
struct SharedData {
    int NCPU;
    int TSLICE;
    struct JobInfo jobs[MAX_JOBS];
    int job_count;
    pid_t scheduler_pid;
    int ready_queue[MAX_JOBS];
    int queue_front;
    int queue_rear;
    int queue_size;
};

struct SharedData *sharedData = NULL;
int shmid = -1;

// Add job to ready queue
void enqueueJob(pid_t pid) {
    if (sharedData->queue_size >= MAX_JOBS) {
        fprintf(stderr, "Queue is full\n");
        return;
    }
    sharedData->ready_queue[sharedData->queue_rear] = pid;
    sharedData->queue_rear = (sharedData->queue_rear + 1) % MAX_JOBS;
    sharedData->queue_size++;
}

// Submit command handler
void handleSubmit(char *executable) {
    // Validate executable path
    if (access(executable, X_OK) != 0) {
        fprintf(stderr, "Error: Cannot execute %s\n", executable);
        return;
    }

    pid_t pid = fork();
    
    if (pid < 0) {
        perror("Fork failed");
        return;
    }
    else if (pid == 0) {
        // Child process - wait for signal from scheduler before executing
        // The process should stop itself immediately and wait
        raise(SIGSTOP);
        
        // When continued by scheduler, execute the program
        execl(executable, executable, NULL);
        
        // If execl fails
        perror("execl failed");
        exit(1);
    }
    else {
        // Parent process - record job info
        if (sharedData->job_count < MAX_JOBS) {
            struct JobInfo *job = &sharedData->jobs[sharedData->job_count];
            strncpy(job->name, executable, MAX_COMMAND_LENGTH - 1);
            job->name[MAX_COMMAND_LENGTH - 1] = '\0';
            job->pid = pid;
            job->completed = 0;
            gettimeofday(&job->submit_time, NULL);
            job->completion_time = 0;
            job->wait_time = 0;
            
            sharedData->job_count++;
            
            // Add to ready queue
            enqueueJob(pid);
            
            // Signal scheduler that new job is available
            if (sharedData->scheduler_pid > 0) {
                kill(sharedData->scheduler_pid, SIGUSR1);
            }
            
            printf("Job submitted: %s (PID: %d)\n", executable, pid);
        }
        else {
            fprintf(stderr, "Maximum job limit reached\n");
            kill(pid, SIGKILL);
            waitpid(pid, NULL, 0);
        }
    }
}

// Print job statistics on exit
void printJobStats() {
    printf("\n=== Job Statistics ===\n");
    printf("%-30s %-10s %-20s %-20s\n", "Name", "PID", "Completion Time", "Wait Time");
    printf("%-30s %-10s %-20s %-20s\n", "----", "---", "---------------", "---------");
    
    for (int i = 0; i < sharedData->job_count; i++) {
        struct JobInfo *job = &sharedData->jobs[i];
        printf("%-30s %-10d %-20d %-20d\n", 
               job->name, 
               job->pid, 
               job->completion_time, 
               job->wait_time);
    }
    printf("\n");
}

// Cleanup handler
void cleanup() {
    // Wait for all jobs to complete
    printf("Waiting for all jobs to complete...\n");
    
    for (int i = 0; i < sharedData->job_count; i++) {
        if (!sharedData->jobs[i].completed) {
            int status;
            waitpid(sharedData->jobs[i].pid, &status, 0);
        }
    }
    
    // Terminate scheduler
    if (sharedData->scheduler_pid > 0) {
        kill(sharedData->scheduler_pid, SIGTERM);
        waitpid(sharedData->scheduler_pid, NULL, 0);
    }
    
    // Print statistics
    printJobStats();
    
    // Cleanup shared memory
    if (sharedData != NULL) {
        shmdt(sharedData);
    }
    if (shmid != -1) {
        shmctl(shmid, IPC_RMID, NULL);
    }
}

// Signal handler for graceful exit
void sigint_handler(int sig) {
    printf("\nReceived interrupt signal. Cleaning up...\n");
    cleanup();
    exit(0);
}

int main(int argc, char *argv[]) {
    int NCPU, TSLICE;
    
    // Parse command line arguments
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <NCPU> <TSLICE_ms>\n", argv[0]);
        fprintf(stderr, "  NCPU: Number of CPU cores\n");
        fprintf(stderr, "  TSLICE_ms: Time slice in milliseconds\n");
        exit(1);
    }
    
    NCPU = atoi(argv[1]);
    TSLICE = atoi(argv[2]);
    
    if (NCPU <= 0 || TSLICE <= 0) {
        fprintf(stderr, "Error: NCPU and TSLICE must be positive integers\n");
        exit(1);
    }
    
    printf("SimpleShell started with NCPU=%d, TSLICE=%d ms\n", NCPU, TSLICE);
    
    // Create shared memory
    key_t shmkey = ftok(".", 'S');
    shmid = shmget(shmkey, sizeof(struct SharedData), IPC_CREAT | 0666);
    
    if (shmid == -1) {
        perror("shmget failed");
        exit(1);
    }
    
    sharedData = (struct SharedData *)shmat(shmid, NULL, 0);
    
    if (sharedData == (void *)-1) {
        perror("shmat failed");
        exit(1);
    }
    
    // Initialize shared data
    memset(sharedData, 0, sizeof(struct SharedData));
    sharedData->NCPU = NCPU;
    sharedData->TSLICE = TSLICE;
    sharedData->job_count = 0;
    sharedData->queue_front = 0;
    sharedData->queue_rear = 0;
    sharedData->queue_size = 0;
    
    // Fork and create SimpleScheduler daemon
    pid_t scheduler_pid = fork();
    
    if (scheduler_pid < 0) {
        perror("Failed to create scheduler");
        cleanup();
        exit(1);
    }
    else if (scheduler_pid == 0) {
        // Child process - execute scheduler
        execl("./SimpleScheduler", "SimpleScheduler", NULL);
        
        // If execl fails
        perror("Failed to execute SimpleScheduler");
        exit(1);
    }
    else {
        // Parent - store scheduler PID
        sharedData->scheduler_pid = scheduler_pid;
        printf("Scheduler daemon started (PID: %d)\n", scheduler_pid);
        
        // Give scheduler time to initialize
        usleep(100000); // 100ms
    }
    
    // Set up signal handler for graceful exit
    signal(SIGINT, sigint_handler);
    
    // Main shell loop
    char input[MAX_COMMAND_LENGTH];
    
    while (1) {
        printf("SimpleShell$ ");
        fflush(stdout);
        
        if (fgets(input, sizeof(input), stdin) == NULL) {
            break;
        }
        
        // Remove trailing newline
        input[strcspn(input, "\n")] = '\0';
        
        // Skip empty input
        if (strlen(input) == 0) {
            continue;
        }
        
        // Handle exit command
        if (strcmp(input, "exit") == 0) {
            cleanup();
            break;
        }
        
        // Handle submit command
        if (strncmp(input, "submit ", 7) == 0) {
            char *executable = input + 7;
            
            // Trim leading spaces
            while (*executable == ' ') {
                executable++;
            }
            
            if (strlen(executable) == 0) {
                fprintf(stderr, "Error: No executable specified\n");
                continue;
            }
            
            handleSubmit(executable);
        }
        else {
            fprintf(stderr, "Error: Unknown command. Use 'submit <executable>' or 'exit'\n");
        }
    }
    
    return 0;
}