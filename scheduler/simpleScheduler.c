#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <sys/time.h>

#define MAX_JOBS 100

// Job information structure (must match SimpleShell)
struct JobInfo {
    char name[1024];
    pid_t pid;
    int completion_time;  // in multiples of TSLICE
    int wait_time;        // in multiples of TSLICE
    struct timeval submit_time;
    struct timeval end_time;
    int completed;
};

// Shared data structure (must match SimpleShell)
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
int running_pids[MAX_JOBS];  // Currently running processes
int running_count = 0;
int current_time_slice = 0;  // Track current time slice number
volatile sig_atomic_t new_job_arrived = 0;
volatile sig_atomic_t should_terminate = 0;

// Dequeue a process from ready queue
pid_t dequeueJob() {
    if (sharedData->queue_size == 0) {
        return -1;
    }
    
    pid_t pid = sharedData->ready_queue[sharedData->queue_front];
    sharedData->queue_front = (sharedData->queue_front + 1) % MAX_JOBS;
    sharedData->queue_size--;
    return pid;
}

// Enqueue a process to ready queue (back)
void enqueueJob(pid_t pid) {
    if (sharedData->queue_size >= MAX_JOBS) {
        return;
    }
    
    sharedData->ready_queue[sharedData->queue_rear] = pid;
    sharedData->queue_rear = (sharedData->queue_rear + 1) % MAX_JOBS;
    sharedData->queue_size++;
}

// Find job index by PID
int findJobByPid(pid_t pid) {
    for (int i = 0; i < sharedData->job_count; i++) {
        if (sharedData->jobs[i].pid == pid && !sharedData->jobs[i].completed) {
            return i;
        }
    }
    return -1;
}

// Signal handler for new job arrival
void handle_new_job(int sig) {
    new_job_arrived = 1;
}

// Signal handler for termination
void handle_terminate(int sig) {
    should_terminate = 1;
}

// Timer signal handler - runs at end of each TSLICE
void handle_timer(int sig) {
    current_time_slice++;
    
    // Stop all currently running processes
    for (int i = 0; i < running_count; i++) {
        if (running_pids[i] > 0) {
            // Check if process still exists
            if (kill(running_pids[i], 0) == 0) {
                kill(running_pids[i], SIGSTOP);
                
                // Add back to ready queue
                enqueueJob(running_pids[i]);
            } else {
                // Process has terminated naturally
                int job_idx = findJobByPid(running_pids[i]);
                if (job_idx != -1) {
                    sharedData->jobs[job_idx].completed = 1;
                    gettimeofday(&sharedData->jobs[job_idx].end_time, NULL);
                    
                    // Calculate completion time in multiples of TSLICE
                    sharedData->jobs[job_idx].completion_time = current_time_slice;
                }
            }
        }
    }
    
    // Clear running list
    running_count = 0;
    memset(running_pids, 0, sizeof(running_pids));
    
    // Schedule next set of processes
    for (int i = 0; i < sharedData->NCPU && sharedData->queue_size > 0; i++) {
        pid_t pid = dequeueJob();
        if (pid > 0) {
            // Check if process still exists
            if (kill(pid, 0) == 0) {
                // Update wait time
                int job_idx = findJobByPid(pid);
                if (job_idx != -1) {
                    // Wait time = current_time_slice - (time when job was submitted)
                    // For simplicity, we'll calculate it at the end
                }
                
                // Send SIGCONT to resume/start the process
                kill(pid, SIGCONT);
                running_pids[running_count++] = pid;
            }
        }
    }
}

// Check for completed processes
void check_completed_processes() {
    for (int i = 0; i < running_count; i++) {
        if (running_pids[i] > 0) {
            int status;
            pid_t result = waitpid(running_pids[i], &status, WNOHANG);
            
            if (result > 0) {
                // Process has terminated
                int job_idx = findJobByPid(running_pids[i]);
                if (job_idx != -1 && !sharedData->jobs[job_idx].completed) {
                    sharedData->jobs[job_idx].completed = 1;
                    gettimeofday(&sharedData->jobs[job_idx].end_time, NULL);
                    
                    // Completion time in multiples of TSLICE
                    sharedData->jobs[job_idx].completion_time = current_time_slice;
                }
                running_pids[i] = 0;
            }
        }
    }
}

// Calculate wait times for all jobs
void calculate_wait_times() {
    for (int i = 0; i < sharedData->job_count; i++) {
        if (sharedData->jobs[i].completed) {
            // Wait time = Completion time - Execution time
            // For simplicity, assuming each job runs for some time slices
            // Wait time = Total time slices - actual execution time slices
            // Since we don't track actual execution, we'll use completion_time as proxy
            sharedData->jobs[i].wait_time = sharedData->jobs[i].completion_time;
        }
    }
}

int main() {
    // Attach to shared memory created by SimpleShell
    key_t shmkey = ftok(".", 'S');
    int shmid = shmget(shmkey, sizeof(struct SharedData), 0666);
    
    if (shmid == -1) {
        perror("Scheduler: shmget failed");
        exit(1);
    }
    
    sharedData = (struct SharedData *)shmat(shmid, NULL, 0);
    
    if (sharedData == (void *)-1) {
        perror("Scheduler: shmat failed");
        exit(1);
    }
    
    // Store scheduler PID in shared memory
    sharedData->scheduler_pid = getpid();
    
    // Set up signal handlers
    signal(SIGUSR1, handle_new_job);    // New job arrival
    signal(SIGTERM, handle_terminate);  // Termination signal
    signal(SIGALRM, handle_timer);      // Timer expiration
    
    // Set up interval timer for TSLICE
    struct itimerval timer;
    timer.it_value.tv_sec = sharedData->TSLICE / 1000;
    timer.it_value.tv_usec = (sharedData->TSLICE % 1000) * 1000;
    timer.it_interval.tv_sec = sharedData->TSLICE / 1000;
    timer.it_interval.tv_usec = (sharedData->TSLICE % 1000) * 1000;
    
    if (setitimer(ITIMER_REAL, &timer, NULL) == -1) {
        perror("Scheduler: setitimer failed");
        exit(1);
    }
    
    // Initialize running processes array
    memset(running_pids, 0, sizeof(running_pids));
    running_count = 0;
    current_time_slice = 0;
    
    // Main scheduling loop - daemon runs only when needed
    while (!should_terminate) {
        // Check for completed processes
        check_completed_processes();
        
        // Check if all jobs are completed
        int all_completed = 1;
        for (int i = 0; i < sharedData->job_count; i++) {
            if (!sharedData->jobs[i].completed) {
                all_completed = 0;
                break;
            }
        }
        
        // If no jobs in queue and all completed, wait for new jobs or termination
        if (sharedData->queue_size == 0 && running_count == 0 && all_completed && sharedData->job_count > 0) {
            // All jobs done, can terminate
            break;
        }
        
        // Sleep to minimize CPU usage - daemon should use bare minimum CPU cycles
        usleep(10000); // 10ms sleep
    }
    
    // Calculate wait times before exit
    calculate_wait_times();
    
    // Stop the timer
    timer.it_value.tv_sec = 0;
    timer.it_value.tv_usec = 0;
    timer.it_interval.tv_sec = 0;
    timer.it_interval.tv_usec = 0;
    setitimer(ITIMER_REAL, &timer, NULL);
    
    // Detach from shared memory
    shmdt(sharedData);
    
    return 0;
} 