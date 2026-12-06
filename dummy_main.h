#ifndef DUMMY_MAIN_H
#define DUMMY_MAIN_H

#include <stdio.h>
#include <signal.h>
#include <unistd.h>

int dummy_main(int argc, char **argv);
int main(int argc, char **argv)
{
    /* You can add any code here you want to support your SimpleScheduler implementation*/
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* Stop ourselves immediately so scheduler can control first resume.
       This is useful if the shell doesn't stop the child before execing, or
       if you want the job to always wait for the scheduler. */
    raise(SIGSTOP);
    int ret = dummy_main(argc, argv);
    return ret;
}
#define main dummy_main

#endif