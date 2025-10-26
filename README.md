**- CPU Scheduling Simulator -**

A systems project that simulates CPU scheduling on a single machine.

Implements *Round Robin (RR)* and other algorithms like (*FCFS, SJF, or SRT*)

Generates a detailed event trace showing arrivals, dispatches, preemptions, and I/O completions.



**\*\* TO RUN \*\***

./scheduler <n> <ncpu> <seed> <lambda> <bound> <tSwitch> <alpha> <tSlice>

n - # of processes to generate

ncpu - # of **CPU-Bound** processes

seed - seed for algorithm

lambda - exponential parameter for arrivals/bursts

bound - upper bound for CPI/IO times (keeps bursts reasonable)

tSwitch - context switch overhead

alpha - smoothing fator

tSlice - RR time slice (quantum)

