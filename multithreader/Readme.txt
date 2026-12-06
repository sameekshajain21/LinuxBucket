SimpleMultithreader: Using Multithreading with Ease

CONTRIBUTION :
    Sameeksha Jain (2024500) - coding and debugging
    Dhairya Bhanderi (2024185) - coding and debugging

INTRODUCTION :
    The simple-multithreader.h header file is designed to simplify the implementation of multithreading using Pthreads and C++11 lambda expressions. This assignment aims to forego the complexities of Pthread-based method of parallelizing the code, offering a convenient interface for parallelizing code.

About "struct thread_args" : 
    -> "low" - Starting index of loop
    -> "high" - Ending index of loop
    -> "func" - Lambda function to be executed on each iteration

About void "*thread_func(void *ptr)" : 
    This function is executed by each pthread. It takes "thread_args" struct as parameter, extracts the loop bounds and lambda function. Then it iterates thorugh the specified range and invokes lambda function for each iteration.

About "void parallel_for(int start,int& size, std::function<void(int)> && arraySum,int& numThread)" : 
    This function is responsible for parallelizing 1-D loops. It divides the loop into chunks based on the number of threads specified (numThread). It assigns each pthread a chunk to execute. The lambda function "arraySum" is applied to each iteration.

About "struct thread_args2" :
    -> "low1" - Starting index of the outer loop
    -> "high1" - Ending index of the outer loop
    -> "low2" - Starting index of the inner loop
    -> "high2" - Ending index of the inner loop
    -> "func" - Lambda function to be applied to each iteration of 2-D loop

About void "*thread_func2(void *ptr)" : 
    This function is executed bu every pthread. It takes "thread_args2" struct as a paarmeter, extracts the loop bounds and lambda function. Then it iterates through the specified ranges and invokes lambda function for each iteration.

About "void parallel_for(int start1,int size1,int start2,int size2,std::function<void(int,int)> && arrayProduct,int numThread)" :
    This function is responsible for parallelizing 2-D loops. It creates pthreads to execute lammbda function "arrayProduct". Loop iterations are divided into chunks similarly based on number of threads specified. Each pthread gets a chunk of 2-D loop. The lambda function is applied to each iteration of loop.

git repository link : 
    https://github.com/sameekshajain21/simpleMultithreader.git

