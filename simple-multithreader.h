#include <iostream>
#include <list>
#include <functional>
#include <stdlib.h>
#include <cstring>
#include <pthread.h>
#include <chrono>   // for timing

typedef struct {
    int low;
    int high;
    std::function<void(int)> func;
} thread_args;

void *thread_func(void *ptr) {
    thread_args * t = ((thread_args *) ptr);
    for (int j = t->low; j < t->high; j++) {
        t->func(j);
    }
    return NULL;
}

void parallel_for(int start, int& size,
                  std::function<void(int)> && arraySum,
                  int& numThread) {

    using namespace std::chrono;
    auto t_start = high_resolution_clock::now();  // start timing

    pthread_t tid[numThread];
    thread_args args[numThread];
    int chunk = (size - start) / numThread;

    for (int i = 0; i < numThread; i++) {
        args[i].low  = i * chunk;
        args[i].high = (i + 1) * chunk;
        args[i].func = arraySum;
        pthread_create(&tid[i], NULL, thread_func, (void*) &args[i]);
    }

    for (int i = 0; i < numThread; i++) {
        pthread_join(tid[i], NULL);
    }

    auto t_end = high_resolution_clock::now();    // stop timing
    auto duration_us = duration_cast<microseconds>(t_end - t_start).count();

    std::cout << "[SimpleMultithreader] 1D parallel_for took "
              << duration_us << " microseconds" << std::endl;
}

/* ========================= 2D version ========================= */

typedef struct {
    int low1;
    int high1;
    int low2;
    int high2;
    std::function<void(int,int)> func;
} thread_args2;

void *thread_func2(void *ptr) {
    thread_args2 * t = ((thread_args2 *) ptr);
    for (int i = t->low1; i < t->high1; ++i) {
        for (int j = t->low2; j < t->high2; ++j) {
            t->func(i, j);
        }
    }
    return NULL;
}

void parallel_for(int start1, int size1,
                  int start2, int size2,
                  std::function<void(int,int)> && arrayProduct,
                  int numThread) {

    using namespace std::chrono;
    auto t_start = high_resolution_clock::now();  // start timing

    pthread_t tid[numThread];
    thread_args2 args[numThread];
    int chunk1 = (size1 - start1) / numThread;
    // int chunk2 = (size2 - start2) / numThread; // not used in this design

    for (int i = 0; i < numThread; i++) {
        args[i].low1  = i * chunk1;
        args[i].high1 = (i + 1) * chunk1;
        args[i].low2  = 0;
        args[i].high2 = size2;
        args[i].func  = arrayProduct;
        pthread_create(&tid[i], NULL, thread_func2, (void*) &args[i]);
    }

    for (int i = 0; i < numThread; i++) {
        pthread_join(tid[i], NULL);
    }

    auto t_end = high_resolution_clock::now();    // stop timing
    auto duration_us = duration_cast<microseconds>(t_end - t_start).count();

    std::cout << "[SimpleMultithreader] 2D parallel_for took "
              << duration_us << " microseconds" << std::endl;
}

/* ========================= main / lambda demo ========================= */

int user_main(int argc, char **argv);

/* Demonstration on how to pass lambda as parameter.
 * "&&" means r-value reference. You may read about it online.
 */
void demonstration(std::function<void()> && lambda) {
    lambda();
}

int main(int argc, char **argv) {
    /* 
     * Declaration of a sample C++ lambda function
     * that captures variable 'x' by value and 'y'
     * by reference. Global variables are by default
     * captured by reference and are not to be supplied
     * in the capture list. Only local variables must be 
     * explicity captured if they are used inside lambda.
     */
    int x = 5, y = 1;
    // Declaring a lambda expression that accepts void type parameter
    auto /*name*/ lambda1 = /*capture list*/[/*by value*/ x, /*by reference*/ &y](void) {
        /* Any changes to 'x' will throw compilation error as x is captured by value */
        y = 5;
        std::cout << "====== Welcome to Assignment-" << y
                  << " of the CSE231(A) ======\n";
        /* you can have any number of statements inside this lambda body */
    };
    // Executing the lambda function
    demonstration(lambda1); // the value of x is still 5, but the value of y is now 5

    int rc = user_main(argc, argv);
 
    auto /*name*/ lambda2 = [/*nothing captured*/]() {
        std::cout << "====== Hope you enjoyed CSE231(A) ======\n";
        /* you can have any number of statements inside this lambda body */
    };
    demonstration(lambda2);
    return rc;
}

#define main user_main
