#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <signal.h>
#include <errno.h>  // <-- FIX: Include this for errno, EINVAL, and ESRCH
#include "shared.h"

#define SHM_SIZE 4096 // Increased size to safely accommodate ProcessQueue struct

// Required for semctl
union semun
{
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};
// Function to initialize shared memory and semaphores
int initSharedResources(key_t *shmkey, key_t *semkey, int *shmid, int *semid, struct ProcessQueue **processQueue)
{
    // Create a key for the shared memory segment
    *shmkey = ftok("process_queue_shmkeyfile", 'P'); // Use unique key
    if (*shmkey == (key_t)-1) {
        perror("ftok for shmkey");
        return -1;
    }

    // Create a shared memory segment
    *shmid = shmget(*shmkey, sizeof(struct ProcessQueue), IPC_CREAT | 0666);
    if (*shmid == -1)
    {
        perror("shmget");
        return -1;
    }

    // Attach the shared memory segment
    *processQueue = (struct ProcessQueue *)shmat(*shmid, NULL, 0);
    if (*processQueue == (void *)-1)
    {
        perror("shmat");
        return -1;
    }

    // Create or get the semaphore set
    *semkey = ftok("process_queue_semkeyfile", 'S'); // Use unique key
    if (*semkey == (key_t)-1) {
        perror("ftok for semkey");
        return -1;
    }
    
    *semid = semget(*semkey, 1, IPC_CREAT | 0666);
    if (*semid == -1)
    {
        perror("semget");
        return -1;
    }

    // Initialize the semaphore to 1 (unlocked)
    union semun sem_union;
    sem_union.val = 1;
    if (semctl(*semid, 0, SETVAL, sem_union) == -1)
    {
        perror("semctl SETVAL");
        return -1;
    }

    return 0; // Success
}

// Function to clean up shared resources (used by SimpleShell on exit)
void cleanupSharedResources(int shmid, int semid, struct ProcessQueue *processQueue)
{
    // Detach from shared memory
    if (processQueue != NULL) {
        // ERROR was here: need to check errno after shmdt
        if (shmdt(processQueue) == -1) { 
            if (errno != EINVAL) perror("shmdt");
        }
    }

    // Remove the shared memory segment
    if (shmid != -1) {
        if (shmctl(shmid, IPC_RMID, NULL) == -1) {
            if (errno != EINVAL) perror("shmctl IPC_RMID");
        }
    }
    
    // Remove the semaphores
    if (semid != -1) {
        if (semctl(semid, 0, IPC_RMID) == -1) {
            if (errno != EINVAL) perror("semctl IPC_RMID");
        }
    }
}

// Function to send a signal to a process by its PID
int sendSignalToProcess(int pid, int signal)
{
    if (kill(pid, signal) == -1)
    {
        // ERROR was here: need to check errno after kill
        // Don't print error if process already terminated (ESRCH)
        if (errno != ESRCH) {
            perror("kill");
        }
        return -1;
    }
    return 0; // Success
}

// Initialize signal handling (empty placeholder)
void initializeSignalHandling()
{
}

// Initialize the queue
void initializeQueue(struct ProcessQueue *queue)
{
    queue->front = -1;
    queue->rear = -1;
}

// Check if the queue is empty
int isQueueEmpty(struct ProcessQueue *queue)
{
    return queue->front == -1;
}

// Check if the queue is full
int isQueueFull(struct ProcessQueue *queue)
{
    // Circular queue full condition
    return (queue->rear + 1) % MAX_QUEUE_SIZE == queue->front;
}

// Enqueue a process (currently FIFO, as required by basic Round-Robin)
void enqueue(struct ProcessQueue *queue, struct Process *process)
{
    if (isQueueFull(queue))
    {
        fprintf(stderr, "Queue is full. Cannot enqueue.\n");
        return;
    }

    if (queue->front == -1)
    {
        // If the queue is empty, initialize front and rear
        queue->front = 0;
    }
    
    // Move rear to the next slot (circular)
    queue->rear = (queue->rear + 1) % MAX_QUEUE_SIZE;

    // Enqueue the process
    queue->processes[queue->rear] = *process;
}

// Dequeue a process (FIFO - takes from the front)
struct Process dequeue(struct ProcessQueue *queue)
{
    struct Process emptyProcess = { .pid = -1 };

    if (isQueueEmpty(queue))
    {
        fprintf(stderr, "Queue is empty. Cannot dequeue.\n");
        return emptyProcess;
    }

    struct Process dequeuedProcess = queue->processes[queue->front];

    if (queue->front == queue->rear)
    {
        // If there is only one element in the queue, reset the queue
        queue->front = queue->rear = -1;
    }
    else
    {
        queue->front = (queue->front + 1) % MAX_QUEUE_SIZE;
    }

    return dequeuedProcess;
}

// -----------------------------------------------------------------------------
// Simple SharedData ready-queue helpers (for SimpleShell/SimpleScheduler)
// These operate on the ready_queue stored inside struct SharedData.
// They are intentionally small and don't perform IPC or locking; the
// SimpleShell/SimpleScheduler in this assignment run on the same host and
// coordinate via the shared Data structure. If multi-process synchronization
// is needed, a semaphore should be used (out of scope for this change).
// -----------------------------------------------------------------------------
void enqueue_shared(struct SharedData *sd, pid_t pid)
{
    if (sd == NULL) return;
    if (sd->queue_size >= MAX_JOBS) return;
    sd->ready_queue[sd->queue_rear] = pid;
    sd->queue_rear = (sd->queue_rear + 1) % MAX_JOBS;
    sd->queue_size++;
}

pid_t dequeue_shared(struct SharedData *sd)
{
    if (sd == NULL) return -1;
    if (sd->queue_size == 0) return -1;
    pid_t pid = sd->ready_queue[sd->queue_front];
    sd->queue_front = (sd->queue_front + 1) % MAX_JOBS;
    sd->queue_size--;
    return pid;
}