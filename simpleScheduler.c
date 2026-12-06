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
#include "shared.h"
#include <errno.h>
#include <stdio.h>

// sharedData pointer (attached to shared memory created by SimpleShell)
struct SharedData *sharedData = NULL;
int running_pids[MAX_JOBS];  // Currently running processes
int running_count = 0;
int current_time_slice = 0;  // Track current time slice number
volatile sig_atomic_t new_job_arrived = 0;
volatile sig_atomic_t should_terminate = 0;
volatile sig_atomic_t timer_tick = 0; // set by signal handler, processed in main loop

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
void handle_new_job(int sig) { new_job_arrived = 1; }

// Signal handler for termination
void handle_terminate(int sig) { should_terminate = 1; }

// Timer signal handler - set a flag only (do not perform non-async-signal-safe work in handler)
void handle_timer(int sig) {
    timer_tick = 1;
}

// Perform the scheduling actions that should run at the end of each TSLICE.
// This function is called from the main loop (not from the signal handler).
void perform_timeslice_actions() {
    timer_tick = 0;
    current_time_slice++;

    // Stop all currently running processes
    for (int i = 0; i < running_count; i++) {
        pid_t rpid = running_pids[i];
        if (rpid > 0) {
            // Check if process still exists
            if (kill(rpid, 0) == 0) {
                // send stop
                kill(rpid, SIGSTOP);

                // Update execution slices
                int job_idx = findJobByPid(rpid);
                if (job_idx != -1) {
                    sharedData->jobs[job_idx].executed_slices += 1;
                    // When preempted, set last_ready_time for the requeued job
                    gettimeofday(&sharedData->jobs[job_idx].last_ready_time, NULL);
                    /* preempted: bookkeeping updated */
                }

                // Requeue
                enqueue_shared(sharedData, rpid);
            } else {
                // Process has terminated naturally while running
                int job_idx = findJobByPid(rpid);
                if (job_idx != -1) {
                    // Count this slice too
                    sharedData->jobs[job_idx].executed_slices += 1;
                    sharedData->jobs[job_idx].completed = 1;
                    gettimeofday(&sharedData->jobs[job_idx].end_time, NULL);

                    /* process terminated while running: bookkeeping updated */

                    long sec = sharedData->jobs[job_idx].end_time.tv_sec - sharedData->jobs[job_idx].submit_time.tv_sec;
                    long usec = sharedData->jobs[job_idx].end_time.tv_usec - sharedData->jobs[job_idx].submit_time.tv_usec;
                    long elapsed_ms = sec * 1000 + usec / 1000;
                    int slices = (elapsed_ms + sharedData->TSLICE - 1) / sharedData->TSLICE;
                    if (slices < 1) slices = 1;
                    sharedData->jobs[job_idx].completion_time = slices;
                }
            }
        }
    }

    // Clear running list
    running_count = 0;
    memset(running_pids, 0, sizeof(running_pids));

    // Schedule next set of processes
    for (int i = 0; i < sharedData->NCPU && sharedData->queue_size > 0; i++) {
        pid_t pid = dequeue_shared(sharedData);
        if (pid > 0) {
            // Check if process still exists
            if (kill(pid, 0) == 0) {
                int job_idx = findJobByPid(pid);
                if (job_idx != -1) {
                    // compute waiting time since it was last ready
                    struct timeval now;
                    gettimeofday(&now, NULL);
                    long sec = now.tv_sec - sharedData->jobs[job_idx].last_ready_time.tv_sec;
                    long usec = now.tv_usec - sharedData->jobs[job_idx].last_ready_time.tv_usec;
                    long waited_ms = sec * 1000 + usec / 1000;
                    if (waited_ms < 0) waited_ms = 0;
                    sharedData->jobs[job_idx].total_wait_ms += waited_ms;
                }

                // Send SIGCONT to resume/start the process
                kill(pid, SIGCONT);
                running_pids[running_count++] = pid;
            }
        }
    }
}

// Schedule up to NCPU jobs from ready queue (used when new jobs arrive or to fill idle CPUs)
void schedule_available() {
    // Fill CPUs up to NCPU
    for (int i = running_count; i < sharedData->NCPU && sharedData->queue_size > 0; ) {
        pid_t pid = dequeue_shared(sharedData);
        if (pid <= 0) break;

        if (kill(pid, 0) == 0) {
            int job_idx = findJobByPid(pid);
            if (job_idx != -1) {
                // account waiting since last_ready_time
                struct timeval now;
                gettimeofday(&now, NULL);
                long sec = now.tv_sec - sharedData->jobs[job_idx].last_ready_time.tv_sec;
                long usec = now.tv_usec - sharedData->jobs[job_idx].last_ready_time.tv_usec;
                long waited_ms = sec * 1000 + usec / 1000;
                if (waited_ms > 0) sharedData->jobs[job_idx].total_wait_ms += waited_ms;
            }

            kill(pid, SIGCONT);
            running_pids[running_count++] = pid;
            /* scheduled pid */
        }
        else {
            // process doesn't exist; continue
            continue;
        }
    }
}

// Check for completed processes using kill(pid, 0) because scheduler is not the parent
void check_completed_processes() {
    for (int i = 0; i < sharedData->job_count; i++) {
        pid_t pid = sharedData->jobs[i].pid;
        if (pid <= 0) continue;
        if (sharedData->jobs[i].completed) continue;

        int dead_or_zombie = 0;

        // First, if kill(pid,0) returns -1 with ESRCH, process is gone (reaped)
    int kret = kill(pid, 0);
    if (kret == -1) {
            if (errno == ESRCH) {
                dead_or_zombie = 1;
            }
        } else {
            // Process exists; check /proc/<pid>/stat to see if it's a zombie (state 'Z')
            char statpath[128];
            snprintf(statpath, sizeof(statpath), "/proc/%d/stat", pid);
            FILE *f = fopen(statpath, "r");
            if (f) {
                // /proc/<pid>/stat format: pid (comm) state ... We need the state char after the second field
                int readpid;
                char comm[256];
                char state;
                if (fscanf(f, "%d %255s %c", &readpid, comm, &state) == 3) {
                    if (state == 'Z') dead_or_zombie = 1;
                }
                fclose(f);
            }
        }

        if (dead_or_zombie) {
            sharedData->jobs[i].completed = 1;
            gettimeofday(&sharedData->jobs[i].end_time, NULL);

            long sec = sharedData->jobs[i].end_time.tv_sec - sharedData->jobs[i].submit_time.tv_sec;
            long usec = sharedData->jobs[i].end_time.tv_usec - sharedData->jobs[i].submit_time.tv_usec;
            long elapsed_ms = sec * 1000 + usec / 1000;
            int slices = (elapsed_ms + sharedData->TSLICE - 1) / sharedData->TSLICE; // ceil
            if (slices < 1) slices = 1;
            sharedData->jobs[i].completion_time = slices;

            /* detected termination (proc state) */

            for (int r = 0; r < running_count; r++) {
                if (running_pids[r] == pid) running_pids[r] = 0;
            }
        }
    }
}

// Calculate wait times for all jobs
void calculate_wait_times() {
    for (int i = 0; i < sharedData->job_count; i++) {
        if (sharedData->jobs[i].completed) {
            // Ensure completion_time is set (recompute from timestamps if needed)
            if (sharedData->jobs[i].completion_time == 0) {
                long sec = sharedData->jobs[i].end_time.tv_sec - sharedData->jobs[i].submit_time.tv_sec;
                long usec = sharedData->jobs[i].end_time.tv_usec - sharedData->jobs[i].submit_time.tv_usec;
                long elapsed_ms = sec * 1000 + usec / 1000;
                int slices = (elapsed_ms + sharedData->TSLICE - 1) / sharedData->TSLICE; // ceil
                if (slices < 1) slices = 1;
                sharedData->jobs[i].completion_time = slices;
            }

            // Wait time = Completion time (slices) - executed_slices
            int wt = sharedData->jobs[i].completion_time - sharedData->jobs[i].executed_slices;
            if (wt < 0) wt = 0;
            sharedData->jobs[i].wait_time = wt;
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
        // Process timer tick (end of TSLICE)
        if (timer_tick) {
            perform_timeslice_actions();
        }

        // If new job arrived, try to schedule immediately (don't wait for next timer)
        if (new_job_arrived) {
            new_job_arrived = 0;
            schedule_available();
        }

        // Check for completed processes (non-blocking)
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