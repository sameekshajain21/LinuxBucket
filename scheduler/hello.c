#include <stdio.h>
// Required header for SimpleScheduler compatibility
#include "dummy_main.h" 

// The actual entry point function used by the scheduler's wrapper
int main(int argc, char **argv) {
    
    // The core task: printing "Hello, World!"
    printf("Hello, World!\n");
    int sum=0;
    
    // Optional: Add a simple loop for CPU bound work to demonstrate scheduling
    // This loop prevents the job from terminating too quickly, making preemption testable.
    unsigned long long i;
    unsigned long long limit = 500000000; // Adjust this number to control runtime duration
    for (i = 0; i < limit; i++) { 
        sum+=i;
    }
    
    printf("Job (PID %d) finished execution.\n", getpid());

    return 0; // Program terminates successfully
}