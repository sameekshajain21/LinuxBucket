#ifndef SHARED_H
#define SHARED_H

#include <sys/time.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>

// Define custom signals for preemption (optimal signal choice, Section 1-h)
#define SIG_START_EXECUTION (SIGRTMIN + 1)
#define SIG_STOP_EXECUTION (SIGRTMIN + 2)

#define MAX_QUEUE_SIZE 100
#define MAX_HISTORY_SIZE 100
#define MAX_COMMAND_LENGTH 1024

// Process Status for the scheduler to track state
#define STATUS_READY 0
#define STATUS_RUNNING 1
#define STATUS_TERMINATED 2

// Data structure for Command History (Section 1-n)
struct CommandHistory
{
    char commands[MAX_HISTORY_SIZE][MAX_COMMAND_LENGTH];
    int count;
    // Time tracking with millisecond precision
    struct timeval arrival_time[MAX_HISTORY_SIZE];      // Time job was submitted
    struct timeval finish_time[MAX_HISTORY_SIZE];       // Time job naturally terminated
    double total_execution_time[MAX_HISTORY_SIZE];      // Total time job spent running on CPU (in ms)
    double total_waiting_time[MAX_HISTORY_SIZE];        // Total time job spent in Ready Queue (in ms)
    int pids[MAX_HISTORY_SIZE];
    int priorities[MAX_HISTORY_SIZE];                   // For Advanced Functionality (Section 1-a/b)
};

// Data structure to represent a job or process
struct Process
{
    pid_t pid;                        // Process ID
    char command[MAX_COMMAND_LENGTH]; // Command to execute
    int priority;                     // Priority value (1-4, default 1)
    int status;                       // Current state (READY/RUNNING/TERMINATED)
    
    // Time accounting fields for preemption/scheduling
    struct timeval last_start_time;       // Time when process was last placed in Ready Queue or started running
    double accumulated_execution_time;    // Total time spent running (in ms)
    double accumulated_waiting_time;      // Total time spent waiting/preempted (in ms)
};

// Data structure to represent a process queue
struct ProcessQueue
{
    struct Process processes[MAX_QUEUE_SIZE];
    int front; // Index of the front element
    int rear;  // Index of the rear element
};

// Extern declarations for global shared memory pointers
extern struct ProcessQueue *sharedQueue;
extern struct CommandHistory *history;

// IPC and Cleanup
int initSharedResources(key_t *shmkey, key_t *semkey, int *shmid, int *semid, struct ProcessQueue **processQueue);
void cleanupSharedResources(int shmid, int semid, struct ProcessQueue *processQueue);

// Queue utility functions (Processes are added to rear, taken from front - Section 1-h)
void initializeQueue(struct ProcessQueue *queue);
int isQueueEmpty(struct ProcessQueue *queue);
int isQueueFull(struct ProcessQueue *queue);
void enqueue(struct ProcessQueue *queue, struct Process *process);
struct Process dequeue(struct ProcessQueue *queue);

// Process signaling
int sendSignalToProcess(int pid, int signal);

// Placeholder for signal handling (if needed)
void initializeSignalHandling();

#endif