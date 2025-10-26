#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <fcntl.h>
#include <unistd.h>

//struct for process
typedef struct {
    char id[3];
    int is_cpu_bound;
    int arrival_time;
    int num_bursts;
    int *cpu_bursts; // array [num_bursts]
    int *io_bursts;  // array [num_bursts-1]
} Process;

//Struct for simulating a process
typedef struct {
    //Holds the id of the process
    char id[3];
    //Holds the arrival time of the process 
    int arrivalTime;

    //CPU and I/O Burst declaration
    int numberOfBursts;
    int *cpuBurstTimes;
    int *ioBurstTimes;

    //0 if it is NOT CPU BOUND
    //1 if it is CPU BOUND
    int cpuBound;


} ProcessKylan;


typedef enum { ARRIVAL, CPU_DONE, IO_DONE, TERMINATE } EventType;

typedef struct {
    int time;
    EventType type;
    int proc_idx;
    int burst_idx;
} Event;

void print_queue(int *queue, int qlen, Process *procs) {
    if (qlen == 0) {
        printf("[Q empty]\n");
        return;
    }
    printf("[Q");
    for (int i = 0; i < qlen; i++) {
        printf(" %s", procs[queue[i]].id);
    }
    printf("]\n");
}

double next_exp(double lambda) {
    double r;
    do {
        r = drand48();
    } while (r == 0.0);
    return -log(r) / lambda;
}

//id gen
void make_id(int idx, char *buf) {
    buf[0] = 'A' + (idx / 10);
    buf[1] = '0' + (idx % 10);
    buf[2] = '\0';
}

//fix rounding
double ceil3(double x) {
    return ceil(x * 1000.0) / 1000.0;
}

//KYLAN RR
//helper function
static void print_queueKylan(ProcessKylan *procs, int *Q, int head, int rq_len, int n);

//Round Robin function
void simulateRR(ProcessKylan *procs, int n, int t_cs, int tSlice);

Process* gen_process(int n, int ncpu, long seed, double lambda, int bound){

    //Setting the seed
    srand48(seed);

    //Creates array of processes
    Process *processes = malloc(n * sizeof(Process));



    //Loop through to handle each process simulation
    for(int i = 0; i < n; i++) {
        Process *p = (processes + i);

        //Get the ID
        char IDletter = 'A' + (i / 10);
        char IDdigit = '0' + (i % 10);
    
        //Input ID info
        p->id[0] = IDletter;
        p->id[1] = IDdigit;
        p->id[2] = '\0';

        //Declares as CPU bound if necessary
        if(i < ncpu)
            p->is_cpu_bound = 1;
        else
            p->is_cpu_bound = 0;

        //Calculating arrival time
        double arrival = floor(next_exp(lambda));
        while(arrival > bound) {
            arrival = floor(next_exp(lambda));
        }
        p->arrival_time = arrival;

        //Defining the number of cpu bursts this process will have
        int bursts = (int)ceil(drand48() * 32);
        if(bursts < 1)
            bursts = 1;
        p->num_bursts= bursts;


        //Allocating space for the arrays for cpu and i/o burst times
        p->cpu_bursts = malloc(bursts * sizeof(int));
        p->io_bursts = malloc( (bursts - 1) * sizeof(int));

        //Generating the burst times
        for(int j = 0; j < bursts; j++) {
            //Generte cpu burst time
            double cpuBurst = ceil(next_exp(lambda));
            while(cpuBurst > bound) {
                cpuBurst = ceil(next_exp(lambda));
            }

            //If cpu bound, multiply accordingly
            if(p->is_cpu_bound)
                cpuBurst *= 4;

            //Assign cpu burst accordingly
            p->cpu_bursts[j] = cpuBurst;

            //I/O times
            //Checking if its not the last burst (no I/O needed)
            double ioburst;
            if(j < p->num_bursts - 1) {
                //Generate I/O burst time
                ioburst = ceil(next_exp(lambda));
                while(ioburst > bound) {
                    ioburst = ceil(next_exp(lambda));
                }

                //If cpu bound, divide/multiply accordingly
                if(!p->is_cpu_bound)
                    ioburst *= 8;

                p->io_bursts[j] = ioburst;
            }
        }
    } //End of for loop
    return processes;
}

int comp_arrival(const void *a, const void *b) {
    const Process *pa = (const Process *)a;
    const Process *pb = (const Process *)b;
    return pa->arrival_time - pb->arrival_time;
}

void simulate_fcfs(int n, int ncpu, long seed, double lambda, int bound, int tSwitch, float alpha, int tSlice) {
    Process *procs = gen_process(n, ncpu, seed, lambda, bound);

    qsort(procs, n, sizeof(Process), comp_arrival);

    int ready_queue[n], rq_len = 0;
    int fin[n];
    memset(fin, 0, sizeof(fin));
    int next_arrival = 0;
    int cpu_busy = 0, cpu_proc = -1;
    int time = 0;
    int io_unblock_time[n];
    for (int i = 0; i < n; i++) io_unblock_time[i] = -1;
    int burst_idx[n];
    for (int i = 0; i < n; i++) burst_idx[i] = 0;
    int cpu_switching_in = 0;
    int cpu_switch_complete_time = -1;
    int cpu_switching_out = 0;
    int cpu_switch_out_complete_time = -1;
    int cpu_burst_end_time = -1;

    //STAT STUFF
    long long cpu_busy_ms = 0;
    long long wait_cpu_sum = 0;
    long long wait_io_sum = 0;

    int wait_cpu_cnt = 0;
    int wait_io_cnt = 0;

    long long tat_cpu_sum = 0;
    long long tat_io_sum = 0;

    int tat_cpu_cnt = 0;
    int tat_io_cnt = 0;

    int ctx_cpu = 0;
    int ctx_io = 0;
    int pre_cpu = 0;
    int pre_io = 0;

    int last_enq_time[n];
    int burst_arrival[n];
    for(int i = 0; i < n; i++) {
        last_enq_time[i] = 0;
        burst_arrival[i] = 0;
    }




    printf("time 0ms: Simulator started for FCFS [Q empty]\n");

    while (1) {
        int event_happened = 0;

        // 1. Handle arrivals at this time
        while (next_arrival < n && procs[next_arrival].arrival_time == time) {
            ready_queue[rq_len++] = next_arrival;

            //STAT STUFF
            last_enq_time[next_arrival] = time;
            burst_arrival[next_arrival] = time;

            printf("time %dms: Process %s arrived; added to ready queue ", time, procs[next_arrival].id);
            print_queue(ready_queue, rq_len, procs);
            next_arrival++;
            event_happened = 1;
        }

        // 2. Handle I/O completions at this time
        for (int i = 0; i < n; i++) {
            if (io_unblock_time[i] == time) {
                io_unblock_time[i] = -1;
                if (!fin[i]) { // Only add back if not finished
                    ready_queue[rq_len++] = i;

                    //STAT STUFF
                    last_enq_time[i] = time;
                    burst_arrival[i] = time;

                    if(time < 9999){
                        printf("time %dms: Process %s completed I/O; added to ready queue ", time, procs[i].id);
                        print_queue(ready_queue, rq_len, procs);
                    }
                }
                event_happened = 1;
            }
        }

        // 3. If CPU is idle and ready queue not empty, start context switch in
        if (!cpu_busy && !cpu_switching_in && !cpu_switching_out && rq_len > 0) {
            cpu_proc = ready_queue[0];
            for (int i = 1; i < rq_len; i++) ready_queue[i-1] = ready_queue[i];
            rq_len--;

            //STAT STUFF
            int w = time - last_enq_time[cpu_proc];
            if(procs[cpu_proc].is_cpu_bound) {
                wait_cpu_sum += w;
                wait_cpu_cnt++;
                ctx_cpu++;
            }
            else {
                wait_io_sum += w;
                wait_io_cnt++;
                ctx_io++;
            }

            cpu_switching_in = 1;
            cpu_switch_complete_time = time + tSwitch / 2;
            event_happened = 1;
        }

        // 3.5. If context switch in completes now, start the burst
        if (cpu_switching_in && time == cpu_switch_complete_time) {
            cpu_switching_in = 0;
            cpu_busy = 1;
            cpu_burst_end_time = time + procs[cpu_proc].cpu_bursts[burst_idx[cpu_proc]];
            if(time<9999){
                printf("time %dms: Process %s started using the CPU for %dms burst ", time, procs[cpu_proc].id, procs[cpu_proc].cpu_bursts[burst_idx[cpu_proc]]);
                print_queue(ready_queue, rq_len, procs);
            }
            event_happened = 1;
        }

        // 3.6. If context switch out completes now, finish the switch
        if (cpu_switching_out && time == cpu_switch_out_complete_time) {
            cpu_switching_out = 0;
            cpu_switch_out_complete_time = -1;
            event_happened = 1;
        }

        // 4. If CPU is busy and burst ends now, process burst completion
        if (cpu_busy && time == cpu_burst_end_time) {
            //STAT STUFF
            int tat = (time + tSwitch/2) - burst_arrival[cpu_proc];
            if(procs[cpu_proc].is_cpu_bound) {
                tat_cpu_sum += tat;
                tat_cpu_cnt++;
            }
            else {
                tat_io_sum += tat;
                tat_io_cnt++;
            }


            int bursts_left = procs[cpu_proc].num_bursts - burst_idx[cpu_proc] - 1;
            if (bursts_left == 0) {
                // Last burst just finished, terminate
                printf("time %dms: Process %s terminated ", time, procs[cpu_proc].id);
                print_queue(ready_queue, rq_len, procs);
                fin[cpu_proc] = 1;
                cpu_busy = 0;
                cpu_proc = -1;
                cpu_burst_end_time = -1;
                event_happened = 1;
                // Check if all processes are done immediately after termination
                int all_done = 1;
                for (int i = 0; i < n; i++) if (!fin[i]) all_done = 0;
                if (all_done) break;
                // Schedule context switch out (optional, but not needed for FCFS termination)
                cpu_switching_out = 1;
                cpu_switch_out_complete_time = time + tSwitch / 2;
                continue;
            } else {
                // More bursts left, schedule I/O
                if(time < 9999){
                    printf("time %dms: Process %s completed a CPU burst; %d burst%s to go ", time, procs[cpu_proc].id, bursts_left, bursts_left==1 ? "": "s");
                    print_queue(ready_queue, rq_len, procs);
                }
                int io_time = procs[cpu_proc].io_bursts[burst_idx[cpu_proc]];
                int io_done = time + (tSwitch / 2) + io_time;  // I/O starts after out-half
                if (time < 9999) {
                    printf("time %dms: Process %s switching out of CPU; blocking on I/O until time %dms ",
                           time, procs[cpu_proc].id, io_done);
                    print_queue(ready_queue, rq_len, procs);
                }
                burst_idx[cpu_proc]++;
                io_unblock_time[cpu_proc] = io_done;
                // schedule context switch out as you already do
                cpu_switching_out = 1;
                cpu_switch_out_complete_time = time + (tSwitch / 2);
                cpu_busy = 0;
                cpu_proc = -1;
                cpu_burst_end_time = -1;
                event_happened = 1;
                continue;
            }
        }

        // 5. If all processes finished, break
        int all_done = 1;
        for (int i = 0; i < n; i++) if (!fin[i]) all_done = 0;
        if (all_done) break;

        // 6. Always advance time to next event if nothing happened at this time
        if (!event_happened) {
            int min_time = -1;
            if (next_arrival < n) min_time = procs[next_arrival].arrival_time;
            for (int i = 0; i < n; i++) {
                if (io_unblock_time[i] != -1 && (min_time == -1 || io_unblock_time[i] < min_time))
                    min_time = io_unblock_time[i];
            }
            if (cpu_switching_in && (min_time == -1 || cpu_switch_complete_time < min_time))
                min_time = cpu_switch_complete_time;
            if (cpu_switching_out && (min_time == -1 || cpu_switch_out_complete_time < min_time))
                min_time = cpu_switch_out_complete_time;
            if (cpu_busy && (min_time == -1 || cpu_burst_end_time < min_time))
                min_time = cpu_burst_end_time;

            if (min_time > time)  {
                //STAT STUFF
                if(cpu_busy) {
                    cpu_busy_ms += (min_time - time);
                }

                time = min_time;
            }
            else break; // No more events
        }
    }

    time += tSwitch/2;
    printf("time %dms: Simulator ended for FCFS [Q empty]\n\n", time);


    // --- File output ---
    FILE *fp = fopen("simout.txt", "a");
    if(!fp) {
        perror("ERROR: fopen() failed\n");
        exit(1);
    }

    //Calculations
    double sim_end = (double)time;
    double cpu_util = sim_end > 0? (100.0 * (double)cpu_busy_ms / sim_end) : 0.0;

    int wait_all_cnt = wait_cpu_cnt + wait_io_cnt;
    double avg_wait_cpu = wait_cpu_cnt? ceil3(wait_cpu_sum /(double)wait_cpu_cnt) : 0.0;
    double avg_wait_io  = wait_io_cnt? ceil3(wait_io_sum /(double)wait_io_cnt ) : 0.0;
    double avg_wait_all = wait_all_cnt? ceil3((wait_cpu_sum + wait_io_sum)/(double)wait_all_cnt) : 0.0;
    int tat_all_cnt = tat_cpu_cnt + tat_io_cnt;
    double avg_tat_cpu = tat_cpu_cnt? ceil3(tat_cpu_sum / (double)tat_cpu_cnt) : 0.0;
    double avg_tat_io  = tat_io_cnt? ceil3(tat_io_sum  / (double)tat_io_cnt ) : 0.0;
    double avg_tat_all = tat_all_cnt? ceil3((tat_cpu_sum + tat_io_sum) / (double)tat_all_cnt) : 0.0;

    int ctx_all = ctx_cpu + ctx_io;
    int pre_all = pre_cpu + pre_io;

    //Printing stats
    fprintf(fp, 
        "\nAlgorithm FCFS\n"
        "-- CPU utilization: %.3f%%\n"
        "-- CPU-bound average wait time: %.3f ms\n"
        "-- I/O-bound average wait time: %.3f ms\n"
        "-- overall average wait time: %.3f ms\n"
        "-- CPU-bound average turnaround time: %.3f ms\n"
        "-- I/O-bound average turnaround time: %.3f ms\n"
        "-- overall average turnaround time: %.3f ms\n"
        "-- CPU-bound number of context switches: %d\n"
        "-- I/O-bound number of context switches: %d\n"
        "-- overall number of context switches: %d\n"
        "-- CPU-bound number of preemptions: %d\n"
        "-- I/O-bound number of preemptions: %d\n"
        "-- overall number of preemptions: %d\n",
        ceil3(cpu_util), ceil3(avg_wait_cpu), ceil3(avg_wait_io), ceil3(avg_wait_all),
        ceil3(avg_tat_cpu), ceil3(avg_tat_io), ceil3(avg_tat_all), ctx_cpu, ctx_io, ctx_all,
        pre_cpu, pre_io, pre_all);

    fclose(fp);

    // --- End file output ---

    // Cleanup
    for (int i = 0; i < n; i++) {
        free(procs[i].cpu_bursts);
        free(procs[i].io_bursts);
    }
    free(procs);
}


// Insert into ready queue sorted by tau
void sjf_insert_rq(int *queue, int *qlen, int proc_idx, int *tau, Process *procs) {
    int t = tau[proc_idx];
    int i = *qlen;
    while (i > 0) {
        int prev = queue[i-1];
        if (tau[prev] > t) {
            queue[i] = queue[i-1];
            i--;
            continue;
        }
        if (tau[prev] == t && strcmp(procs[prev].id, procs[proc_idx].id) > 0) {
            queue[i] = queue[i-1];
            i--;
            continue;
        }
        break;
    }
    queue[i] = proc_idx;
    (*qlen)++;
}

void simulate_sjf(int n, int ncpu, long seed, double lambda, int bound, int tSwitch, float alpha, int tSlice){
    Process *procs = gen_process(n, ncpu, seed, lambda, bound);

    qsort(procs, n, sizeof(Process), comp_arrival);

    int ready_queue[n], rq_len = 0;
    int fin[n];
    memset(fin, 0, sizeof(fin));
    int next_arrival = 0;
    int cpu_busy = 0, cpu_proc = -1;
    int time = 0;
    int io_unblock_time[n];
    for(int i = 0; i<n; i++) io_unblock_time[i] = -1;
    int burst_idx[n];
    for(int i = 0; i < n; i++) burst_idx[i] = 0;
    int tau[n];
    for (int i = 0; i < n; i++) tau[i] = (int)ceil(1.0 / lambda);
    int cpu_switching_in = 0;
    int cpu_switch_complete_time = -1;
    int cpu_switching_out = 0;
    int cpu_switch_out_complete_time = -1;
    int cpu_burst_end_time = -1;

    // STAT STUFF
    long long cpu_busy_ms = 0;
    long long wait_cpu_sum = 0;
    long long wait_io_sum = 0;
    int wait_cpu_cnt = 0;
    int wait_io_cnt = 0;
    long long tat_cpu_sum = 0;
    long long tat_io_sum = 0;
    int tat_cpu_cnt = 0;
    int tat_io_cnt = 0;
    int ctx_cpu = 0;
    int ctx_io = 0;
    int pre_cpu = 0; // SJF is non-preemptive; remains 0
    int pre_io = 0;  // SJF is non-preemptive; remains 0
    int last_enq_time[n];
    int burst_arrival[n];
    for (int i = 0; i < n; i++) {
        last_enq_time[i] = 0;
        burst_arrival[i] = 0;
    }

    printf("time 0ms: Simulator started for SJF [Q empty]\n");

    while(1){
        int event_happened = 0;

        // Handle arrivals
        while(next_arrival < n && procs[next_arrival].arrival_time == time){
            // STAT STUFF
            last_enq_time[next_arrival] = time;
            burst_arrival[next_arrival] = time;

            sjf_insert_rq(ready_queue, &rq_len, next_arrival, tau, procs);
            if(time<9999){
                printf("time %dms: Process %s (tau %dms) arrived; added to ready queue ", time, procs[next_arrival].id, tau[next_arrival]);
                print_queue(ready_queue, rq_len, procs);
            }
            next_arrival++;
            event_happened = 1;
        }

        // Handle I/O completion
        for(int i = 0; i < n; i++){
            if(io_unblock_time[i] == time){
                io_unblock_time[i] = -1;
                if(!fin[i]){
                    // STAT STUFF
                    last_enq_time[i] = time;
                    burst_arrival[i] = time;

                    sjf_insert_rq(ready_queue, &rq_len, i, tau, procs);
                    if(time<9999){
                        printf("time %dms: Process %s (tau %dms) completed I/O; added to ready queue ", time, procs[i].id, tau[i]);
                        print_queue(ready_queue, rq_len, procs);
                    }
                }
                event_happened = 1;
            }
        }

        // if CPU is idle and ready queue not empty, start context switch in
        if(!cpu_busy && !cpu_switching_in && !cpu_switching_out && rq_len > 0){
            cpu_proc = ready_queue[0];
            for(int i = 1; i< rq_len; i++) ready_queue[i-1] = ready_queue[i];
            rq_len--;

            // STAT STUFF: accrue wait now for this burst and count ctx switch
            int w = time - last_enq_time[cpu_proc];
            if (procs[cpu_proc].is_cpu_bound) {
                wait_cpu_sum += w;
                wait_cpu_cnt++;
                ctx_cpu++;
            } else {
                wait_io_sum += w;
                wait_io_cnt++;
                ctx_io++;
            }

            cpu_switching_in = 1;
            cpu_switch_complete_time = time + tSwitch/2;
            event_happened = 1;
        }

        // if context switch in completes, start the burst
        if(cpu_switching_in && time == cpu_switch_complete_time){
            cpu_switching_in = 0;
            cpu_busy = 1;
            cpu_burst_end_time = time + procs[cpu_proc].cpu_bursts[burst_idx[cpu_proc]];
            if(time < 9999){
                printf("time %dms: Process %s (tau %dms) started using the CPU for %dms burst ", time, procs[cpu_proc].id, tau[cpu_proc], procs[cpu_proc].cpu_bursts[burst_idx[cpu_proc]]);
                print_queue(ready_queue, rq_len, procs);
            }
            event_happened = 1;
        }

        // if context switch out completes, finish the switch
        if (cpu_switching_out && time == cpu_switch_out_complete_time) {
            cpu_switching_out = 0;
            cpu_switch_out_complete_time = -1;
            event_happened = 1;
        }

        // if CPU is busy and burst ends now, process burst completion
        if(cpu_busy && time == cpu_burst_end_time){
            int bursts_left = procs[cpu_proc].num_bursts - burst_idx[cpu_proc] - 1;
            int actual = procs[cpu_proc].cpu_bursts[burst_idx[cpu_proc]];
            int old_tau = tau[cpu_proc];
            int new_tau = (int)ceil(alpha * actual + (1 - alpha) * old_tau);

            // STAT STUFF: turnaround time includes out-half
            int tat = (time + tSwitch/2) - burst_arrival[cpu_proc];
            if (procs[cpu_proc].is_cpu_bound) {
                tat_cpu_sum += tat;
                tat_cpu_cnt++;
            } else {
                tat_io_sum += tat;
                tat_io_cnt++;
            }

            if (bursts_left == 0) {
                // Final burst: terminate immediately (no "completed ...; 0 bursts" or tau print)
                printf("time %dms: Process %s terminated ", time, procs[cpu_proc].id);
                print_queue(ready_queue, rq_len, procs);
                fin[cpu_proc] = 1;
                cpu_busy = 0;
                cpu_proc = -1;
                cpu_burst_end_time = -1;
                event_happened = 1;

                int all_done = 1;
                for (int i = 0; i < n; i++) if (!fin[i]) all_done = 0;
                if (all_done) break;

                cpu_switching_out = 1;
                cpu_switch_out_complete_time = time + tSwitch/2;
                continue;
            } else {
                // Non-final: print completion, recalc tau, then block for I/O
                if (time < 9999) {
                    printf("time %dms: Process %s (tau %dms) completed a CPU burst; %d burst%s to go ",
                           time, procs[cpu_proc].id, old_tau, bursts_left, bursts_left == 1 ? "" : "s");
                    print_queue(ready_queue, rq_len, procs);
                    printf("time %dms: Recalculated tau for process %s: old tau %dms ==> new tau %dms ",
                           time, procs[cpu_proc].id, old_tau, new_tau);
                    print_queue(ready_queue, rq_len, procs);
                }
                tau[cpu_proc] = new_tau;

                int io_time = procs[cpu_proc].io_bursts[burst_idx[cpu_proc]];
                int io_done = time + (tSwitch / 2) + io_time;
                if (time < 9999) {
                    printf("time %dms: Process %s switching out of CPU; blocking on I/O until time %dms ",
                           time, procs[cpu_proc].id, io_done);
                    print_queue(ready_queue, rq_len, procs);
                }
                burst_idx[cpu_proc]++;
                io_unblock_time[cpu_proc] = io_done;
                cpu_switching_out = 1;
                cpu_switch_out_complete_time = time + (tSwitch / 2);
                cpu_busy = 0;
                cpu_proc = -1;
                cpu_burst_end_time = -1;
                event_happened = 1;
                continue;
            }
        }

        int all_done = 1;
        for(int i = 0; i<n;i++) if(!fin[i]) all_done=0;
        if(all_done) break;

        if(!event_happened){
            int min_time = -1;
            if(next_arrival < n) min_time = procs[next_arrival].arrival_time;
            for(int i = 0; i<n; i++){
                if(io_unblock_time[i] != -1 && (min_time == -1 || io_unblock_time[i] < min_time))
                    min_time = io_unblock_time[i];
            }
            if (cpu_switching_in && (min_time == -1 || cpu_switch_complete_time < min_time))
                min_time = cpu_switch_complete_time;
            if (cpu_switching_out && (min_time == -1 || cpu_switch_out_complete_time < min_time))
                min_time = cpu_switch_out_complete_time;
            if (cpu_busy && (min_time == -1 || cpu_burst_end_time < min_time))
                min_time = cpu_burst_end_time;

            if (min_time > time) {
                // STAT STUFF: accrue cpu busy time for the jump
                if (cpu_busy) {
                    cpu_busy_ms += (min_time - time);
                }
                time = min_time;
            } else break;
        }
    }

    time += tSwitch/2;
    printf("time %dms: Simulator ended for SJF [Q empty]\n\n", time);

    // --- File output ---
    FILE *fp = fopen("simout.txt", "a");
    if(!fp) {
        perror("ERROR: fopen() failed\n");
        exit(1);
    }

    double sim_end = (double)time;
    double cpu_util = sim_end > 0 ? (100.0 * (double)cpu_busy_ms / sim_end) : 0.0;

    int wait_all_cnt = wait_cpu_cnt + wait_io_cnt;
    double avg_wait_cpu = wait_cpu_cnt ? ceil3(wait_cpu_sum / (double)wait_cpu_cnt) : 0.0;
    double avg_wait_io  = wait_io_cnt  ? ceil3(wait_io_sum  / (double)wait_io_cnt ) : 0.0;
    double avg_wait_all = wait_all_cnt ? ceil3((wait_cpu_sum + wait_io_sum) / (double)wait_all_cnt) : 0.0;

    int tat_all_cnt = tat_cpu_cnt + tat_io_cnt;
    double avg_tat_cpu = tat_cpu_cnt ? ceil3(tat_cpu_sum / (double)tat_cpu_cnt) : 0.0;
    double avg_tat_io  = tat_io_cnt  ? ceil3(tat_io_sum  / (double)tat_io_cnt ) : 0.0;
    double avg_tat_all = tat_all_cnt ? ceil3((tat_cpu_sum + tat_io_sum) / (double)tat_all_cnt) : 0.0;

    int ctx_all = ctx_cpu + ctx_io;
    int pre_all = pre_cpu + pre_io;

    fprintf(fp,
        "\nAlgorithm SJF\n"
        "-- CPU utilization: %.3f%%\n"
        "-- CPU-bound average wait time: %.3f ms\n"
        "-- I/O-bound average wait time: %.3f ms\n"
        "-- overall average wait time: %.3f ms\n"
        "-- CPU-bound average turnaround time: %.3f ms\n"
        "-- I/O-bound average turnaround time: %.3f ms\n"
        "-- overall average turnaround time: %.3f ms\n"
        "-- CPU-bound number of context switches: %d\n"
        "-- I/O-bound number of context switches: %d\n"
        "-- overall number of context switches: %d\n"
        "-- CPU-bound number of preemptions: %d\n"
        "-- I/O-bound number of preemptions: %d\n"
        "-- overall number of preemptions: %d\n",
        ceil3(cpu_util), ceil3(avg_wait_cpu), ceil3(avg_wait_io), ceil3(avg_wait_all),
        ceil3(avg_tat_cpu), ceil3(avg_tat_io), ceil3(avg_tat_all),
        ctx_cpu, ctx_io, ctx_all,
        pre_cpu, pre_io, pre_all);

    fclose(fp);
    // --- End file output ---

    for (int i = 0; i < n; i++) {
        free(procs[i].cpu_bursts);
        free(procs[i].io_bursts);
    }
    free(procs);
}

void srt_insert_rq(int *queue, int *qlen, int proc_idx, int *rem_tau, Process *procs){
    int t = rem_tau[proc_idx];
    int i = *qlen;
    while (i > 0) {
        int prev = queue[i-1];
        if (rem_tau[prev] > t) {
            queue[i] = prev;
            i--;
            continue;
        }
        // Tie-break: ascending by process ID (e.g., A0 < A1 < ... < A9 < B0 ...)
        if (rem_tau[prev] == t && strcmp(procs[prev].id, procs[proc_idx].id) > 0) {
            queue[i] = prev;
            i--;
            continue;
        }
        break;
    }
    queue[i] = proc_idx;
    (*qlen)++;
}

void simulate_srt(int n, int ncpu, long seed, double lambda, int bound, int tSwitch, float alpha){
    Process *procs = gen_process(n, ncpu, seed, lambda, bound);
    qsort(procs, n, sizeof(Process), comp_arrival);

    
    const int t_cs_half = tSwitch / 2;

    int ready_queue[n], rq_len = 0;
    int fin[n];
    memset(fin, 0, sizeof(fin));
    int next_arrival = 0;
    int cpu_busy = 0, cpu_proc = -1;
    int time = 0;
    int io_unblock_time[n];
    for(int i =0; i<n;i++) io_unblock_time[i] = -1;
    int burst_indx[n];
    for(int i = 0; i<n;i++) burst_indx[i] = 0;
    int tau[n];
    for(int i = 0; i<n;i++) tau[i] = (int)ceil(1.0/lambda);

  
    int burst_remain[n];
    for(int i = 0; i < n; i++) burst_remain[i] = procs[i].cpu_bursts[0];


    int pred_rem[n];
    for (int i = 0; i < n; i++) pred_rem[i] = tau[i];

    int cpu_switching_in = 0;
    int cpu_switch_complete_time = -1;
    int cpu_switching_out = 0;
    int cpu_switch_out_complete_time = -1;
    int cpu_burst_end_time = -1;
    int cpu_burst_start_time = -1;
    int was_preempted[n];
    memset(was_preempted, 0, sizeof(was_preempted));


    //STAT STUFF
    long long cpu_busy_ms = 0;
    long long wait_cpu_sum = 0;
    long long wait_io_sum = 0;

    //wait count
    int wait_cpu_cnt = 0;
    int wait_io_cnt = 0;

    //turnaround time/cnt
    long long tat_cpu_sum = 0;
    long long tat_io_sum = 0;
    int tat_cpu_cnt = 0;
    int tat_io_cnt = 0;

    //context switch
    int ctx_cpu = 0;
    int ctx_io = 0;

    //preempt
    int pre_cpu = 0;
    int pre_io = 0;

    //tinestamps
    int last_enq_time[n];
    int burst_arrival[n];

    for(int i = 0; i < n; i++) {
        last_enq_time[i] = 0;
        burst_arrival[i] = 0;
    }


    int delayed_enqueue_proc = -1;

    int pending_switch_in_proc = -1;

    printf("time 0ms: Simulator started for SRT [Q empty]\n");

    while(1){
        int event_happened = 0;


        while (next_arrival < n && procs[next_arrival].arrival_time == time) {
            int new_proc = next_arrival;


            if (burst_indx[new_proc] < procs[new_proc].num_bursts)
                burst_remain[new_proc] = procs[new_proc].cpu_bursts[burst_indx[new_proc]];
            was_preempted[new_proc] = 0;


            pred_rem[new_proc] = tau[new_proc];
            srt_insert_rq(ready_queue, &rq_len, new_proc, pred_rem, procs);

            //STAT STUFF
            last_enq_time[new_proc] = time;
            burst_arrival[new_proc] = time;
            if(procs[new_proc].is_cpu_bound) {
                wait_cpu_cnt++;
            }
            else {
                wait_io_cnt++;
            }


            if (time < 9999) {
                printf("time %dms: Process %s (tau %dms) arrived; added to ready queue ",
                       time, procs[new_proc].id, tau[new_proc]);
                print_queue(ready_queue, rq_len, procs);
            }

            next_arrival++;
            event_happened = 1;
        }

        // Handle I/O completions (may preempt)
        for(int i = 0; i<n; i++){
            if(io_unblock_time[i] == time){
                io_unblock_time[i] = -1;
                if(!fin[i]){
                    was_preempted[i] = 0;


                    int preempt = 0;
                    int running_pred_rem = -1;
                    if (cpu_busy) {
                        int elapsed = time - cpu_burst_start_time;
                        running_pred_rem = pred_rem[cpu_proc] - elapsed;
                        if (running_pred_rem < 1) running_pred_rem = 1;
                        if (tau[i] < running_pred_rem) preempt = 1;
                    }

                    if (preempt) {
                        pred_rem[i] = tau[i];
                        srt_insert_rq(ready_queue, &rq_len, i, pred_rem, procs);

                        //STAT STUFF
                        last_enq_time[i] = time;
                        burst_arrival[i] = time;
                        if (procs[i].is_cpu_bound) {
                            wait_cpu_cnt++;
                        }
                        else {
                            wait_io_cnt++;
                        }

                        if(time<9999){
                            printf("time %dms: Process %s (tau %dms) completed I/O; preempting %s (predicted remaining time %dms) ",
                                   time, procs[i].id, tau[i], procs[cpu_proc].id, running_pred_rem);
                            print_queue(ready_queue, rq_len, procs);
                        }


                        int elapsed = time - cpu_burst_start_time;

                        //STAT STUFF
                        if(procs[cpu_proc].is_cpu_bound) {
                            pre_cpu++;
                        }
                        else {
                            pre_io++;
                        }

                        burst_remain[cpu_proc] -= elapsed;
                        if (burst_remain[cpu_proc] < 1) burst_remain[cpu_proc] = 1;
                        was_preempted[cpu_proc] = 1;


                        delayed_enqueue_proc = cpu_proc;
                        pred_rem[delayed_enqueue_proc] = running_pred_rem;


                        int pos = -1;
                        for (int k = 0; k < rq_len; k++) { if (ready_queue[k] == i) { pos = k; break; } }
                        if (pos != -1) {
                            for (int k = pos + 1; k < rq_len; k++) ready_queue[k-1] = ready_queue[k];
                            rq_len--;
                        }

                        // schedule switch-out now (first half)
                        pending_switch_in_proc = i;
                        cpu_switching_out = 1;
                        cpu_switch_out_complete_time = time + t_cs_half;

                        // CPU not running during context switch
                        cpu_busy = 0;
                        cpu_burst_end_time = -1;

                        event_happened = 1;
                    } else {
                        // No preemption: just insert the I/O-completed proc by predicted remaining
                        pred_rem[i] = tau[i];
                        srt_insert_rq(ready_queue, &rq_len, i, pred_rem, procs);

                        //STAT STUFF
                        last_enq_time[i] = time;
                        burst_arrival[i] = time;
                        if (procs[i].is_cpu_bound) {
                            wait_cpu_cnt++;
                        }
                        else {
                            wait_io_cnt++;
                        }


                        if(time<9999){
                            printf("time %dms: Process %s (tau %dms) completed I/O; added to ready queue ",
                                   time, procs[i].id, tau[i]);
                            print_queue(ready_queue, rq_len, procs);
                        }
                        event_happened= 1;
                    }
                }
            }
        }

        // If CPU is idle and ready queue not empty, start context switch in
        if(!cpu_busy && !cpu_switching_in && !cpu_switching_out && rq_len>0){
            cpu_proc = ready_queue[0];
            for(int i=1; i<rq_len; i++) ready_queue[i-1] = ready_queue[i];
            rq_len--;

            //STAT STUFF
            int w = time - last_enq_time[cpu_proc];
            if(procs[cpu_proc].is_cpu_bound) {
                wait_cpu_sum += w;
                ctx_cpu++;
            }
            else {
                wait_io_sum += w;
                ctx_io++;
            }



            cpu_switching_in = 1;
            cpu_switch_complete_time = time + t_cs_half; // was tSwitch/2
            event_happened = 1;
        }

        // If context switch out completes, finish the switch
        if(cpu_switching_out && time == cpu_switch_out_complete_time){
            cpu_switching_out = 0;
            cpu_switch_out_complete_time = -1;

            if (pending_switch_in_proc != -1) {
                cpu_proc = pending_switch_in_proc;
                pending_switch_in_proc = -1;

                //STAT STUFF
                int w = time - last_enq_time[cpu_proc];
                if(procs[cpu_proc].is_cpu_bound) {
                    wait_cpu_sum += w;
                    ctx_cpu++;
                }
                else {
                    wait_io_sum += w;
                    ctx_io++;
                }

                if(delayed_enqueue_proc != -1) {
                    last_enq_time[delayed_enqueue_proc] = time;
                }


                cpu_switching_in = 1;
                cpu_switch_complete_time = time + t_cs_half;
                event_happened = 1;
            } else {
                event_happened = 1;
            }
        }

        // If context switch in completes, re-enqueue preempted proc now and start/resume burst
        if(cpu_switching_in && time == cpu_switch_complete_time){
            cpu_switching_in = 0;

            if (delayed_enqueue_proc != -1) {
                srt_insert_rq(ready_queue, &rq_len, delayed_enqueue_proc, pred_rem, procs);
                delayed_enqueue_proc = -1;
            }

            cpu_busy = 1;
            cpu_burst_start_time = time;
            cpu_burst_end_time = time + burst_remain[cpu_proc];
            if(was_preempted[cpu_proc]){
                if(time<9999){
                    printf("time %dms: Process %s (tau %dms) started using the CPU for remaining %dms of %dms burst ",
                           time, procs[cpu_proc].id, tau[cpu_proc], burst_remain[cpu_proc],
                           procs[cpu_proc].cpu_bursts[burst_indx[cpu_proc]]);
                    print_queue(ready_queue, rq_len, procs);
                }
                was_preempted[cpu_proc] = 0;
            } else {
                if(time<9999){
                    printf("time %dms: Process %s (tau %dms) started using the CPU for %dms burst ",
                           time, procs[cpu_proc].id, tau[cpu_proc], burst_remain[cpu_proc]);
                    print_queue(ready_queue, rq_len, procs);
                }
            }
            event_happened = 1;
        }

        // If context switch out completes, finish the switch
        if(cpu_switching_out && time == cpu_switch_out_complete_time){
            cpu_switching_out = 0;
            cpu_switch_out_complete_time = -1;
            event_happened = 1;
        }

        // If CPU is busy and burst ends now, process burst completion
        if(cpu_busy && time == cpu_burst_end_time){
            int bursts_left = procs[cpu_proc].num_bursts - burst_indx[cpu_proc] - 1;
            int actual = procs[cpu_proc].cpu_bursts[burst_indx[cpu_proc]];
            int old_tau = tau[cpu_proc];
            int new_tau = (int)ceil(alpha*actual + (1-alpha) * old_tau);

            // Turnaround time includes out-half
            int tat = (time + t_cs_half) - burst_arrival[cpu_proc];
            if(procs[cpu_proc].is_cpu_bound) { tat_cpu_sum += tat; tat_cpu_cnt++; }
            else { tat_io_sum += tat; tat_io_cnt++; }

            if (bursts_left == 0) {
                // Final burst: no "completed ..." and no tau recalculation print/update
                printf("time %dms: Process %s terminated ", time, procs[cpu_proc].id);
                print_queue(ready_queue, rq_len, procs);
                fin[cpu_proc] = 1;
                cpu_busy = 0;
                cpu_proc = -1;
                cpu_burst_end_time = -1;
                event_happened = 1;

                int all_done = 1;
                for (int i = 0; i < n; i++) if (!fin[i]) all_done = 0;
                if (all_done) break;

                cpu_switching_out = 1;
                cpu_switch_out_complete_time = time + t_cs_half;
                continue;
            } else {
                // Non-final: print completion, recalc tau, then block for I/O
                if(time<9999){
                    printf("time %dms: Process %s (tau %dms) completed a CPU burst; %d burst%s to go ",
                           time, procs[cpu_proc].id, old_tau, bursts_left, bursts_left == 1 ? "" : "s");
                    print_queue(ready_queue, rq_len, procs);
                    printf("time %dms: Recalculated tau for process %s: old tau %dms ==> new tau %dms ",
                           time, procs[cpu_proc].id, old_tau, new_tau);
                    print_queue(ready_queue, rq_len, procs);
                }

                tau[cpu_proc] = new_tau;
                pred_rem[cpu_proc] = new_tau;
                burst_indx[cpu_proc]++;

                int io_time = procs[cpu_proc].io_bursts[burst_indx[cpu_proc]-1];
                int io_done = time + t_cs_half + io_time;
                if (time < 9999) {
                    printf("time %dms: Process %s switching out of CPU; blocking on I/O until time %dms ",
                           time, procs[cpu_proc].id, io_done);
                    print_queue(ready_queue, rq_len, procs);
                }
                io_unblock_time[cpu_proc] = io_done;

                // Prepare next burst's remaining time
                burst_remain[cpu_proc] = procs[cpu_proc].cpu_bursts[burst_indx[cpu_proc]];

                cpu_switching_out = 1;
                cpu_switch_out_complete_time = time + t_cs_half;
                cpu_busy = 0;
                cpu_proc = -1;
                cpu_burst_end_time = -1;
                event_happened = 1;
                continue;
            }
        }

        // check for all_done and advance time
        int all_done = 1;
        for(int i = 0; i<n; i++) if(!fin[i]) all_done = 0;
        if(all_done) break;
        
        if(!event_happened){
            int min_time = -1;
            if(next_arrival < n) min_time = procs[next_arrival].arrival_time;
            for(int i =0; i<n; i++){
                if(io_unblock_time[i]!= -1 && (min_time == -1 || io_unblock_time[i] < min_time))
                    min_time = io_unblock_time[i];
            }
            if(cpu_switching_in && (min_time == -1 || cpu_switch_complete_time < min_time))
                min_time = cpu_switch_complete_time;
            if(cpu_switching_out && (min_time == -1 || cpu_switch_out_complete_time < min_time))
                min_time = cpu_switch_out_complete_time;
            if(cpu_busy && (min_time == -1 || cpu_burst_end_time < min_time))
                min_time = cpu_burst_end_time;
            if(min_time > time) {
                //STAT STUFF
                if(cpu_busy) {
                    cpu_busy_ms += (min_time - time);
                }

                time = min_time;
            }
            else break;
        }      
    }
    time += t_cs_half; 
    printf("time %dms: Simulator ended for SRT [Q empty]\n\n", time);

    // --- FILE OUTPUT ---
    //open simout
    FILE *fp = fopen("simout.txt", "a");
    if(!fp) {
        perror("ERROR: fopen() failed\n");
        exit(1);
    }

    //Calculations
    double sim_end = (double)time;
    double cpu_util = sim_end > 0? (100.0 * (double)cpu_busy_ms / sim_end) : 0.0;

    int wait_all_cnt = wait_cpu_cnt + wait_io_cnt;

    double avg_wait_cpu = wait_cpu_cnt? ceil3((double)wait_cpu_sum / wait_cpu_cnt): 0.0;
    double avg_wait_io = wait_io_cnt? ceil3((double)wait_io_sum / wait_io_cnt ) : 0.0;
    double avg_wait_all = wait_all_cnt? ceil3((double)(wait_cpu_sum + wait_io_sum) / wait_all_cnt) : 0.0;

    int tat_all_cnt = tat_cpu_cnt + tat_io_cnt;
    double avg_tat_cpu = tat_cpu_cnt? ceil3((double)tat_cpu_sum / tat_cpu_cnt) : 0.0;
    double avg_tat_io = tat_io_cnt? ceil3((double)tat_io_sum / tat_io_cnt ) : 0.0;
    double avg_tat_all = tat_all_cnt? ceil3((double)(tat_cpu_sum +tat_io_sum)/ tat_all_cnt) : 0.0;

    int ctx_all = ctx_cpu + ctx_io;
    int pre_all = pre_cpu + pre_io;


    //Printinf output
    fprintf(fp, 
        "\nAlgorithm SRT\n"
    "-- CPU utilization: %.3f%%\n"
    "-- CPU-bound average wait time: %.3f ms\n"
    "-- I/O-bound average wait time: %.3f ms\n"
    "-- overall average wait time: %.3f ms\n"
    "-- CPU-bound average turnaround time: %.3f ms\n"
    "-- I/O-bound average turnaround time: %.3f ms\n"
    "-- overall average turnaround time: %.3f ms\n"
    "-- CPU-bound number of context switches: %d\n"
    "-- I/O-bound number of context switches: %d\n"
    "-- overall number of context switches: %d\n"
    "-- CPU-bound number of preemptions: %d\n"
    "-- I/O-bound number of preemptions: %d\n"
    "-- overall number of preemptions: %d\n",
    ceil3(cpu_util), ceil3(avg_wait_cpu), ceil3(avg_wait_io), ceil3(avg_wait_all), 
    ceil3(avg_tat_cpu), ceil3(avg_tat_io), ceil3(avg_tat_all), ctx_cpu, ctx_io, ctx_all,
    pre_cpu, pre_io, pre_all);

    fclose(fp);
    // --- END FILE OUTPUT ---

    for(int i = 0; i < n; i++){
        free(procs[i].cpu_bursts);
        free(procs[i].io_bursts);
    }
    free(procs);

}


//Generates the processes and their stats
ProcessKylan* gen_processKylan(int n, int ncpu, int s, float l, int bound) {
    //Assigning input values
    int numProcesses = n;
    int numCPUBound = ncpu;
    int seed = s;
    float lambda = l;
    int upperBound = bound;


    //Setting the seed
    srand48(seed);

    //Creates array of processes
    ProcessKylan *processes = malloc(numProcesses * sizeof(ProcessKylan));

    //Statistics for file output
    //Average CPU Burst times
    int CPtotalCPU = 0;
    int IOtotalCPU = 0;
    //Average I/O Burst times
    int CPtotalIO = 0;
    int IOtotalIO = 0;
    //Total cpu bursts
    int totalBursts = 0;
    int CPburstCount = 0;
    int IOburstCount = 0;
    int CPioCount = 0;
    int IOioCount = 0;


    //Loop through to handle each process simulation
    for(int i = 0; i < numProcesses; i++) {
        ProcessKylan *p = (processes + i);

        //Get the ID
        char IDletter = 'A' + (i / 10);
        char IDdigit = '0' + (i % 10);
    
        //Input ID info
        p->id[0] = IDletter;
        p->id[1] = IDdigit;
        p->id[2] = '\0';

        //Declares as CPU bound if necessary
        if(i < numCPUBound)
            p->cpuBound = 1;
        else
            p->cpuBound = 0;

        //Calculating arrival time
        double arrival = floor(next_exp(lambda));
        while(arrival > upperBound) {
            arrival = floor(next_exp(lambda));
        }
        p->arrivalTime = arrival;

        //Defining the number of cpu bursts this process will have
        int bursts = (int)ceil(drand48() * 32);
        if(bursts < 1)
            bursts = 1;
        p->numberOfBursts = bursts;

        //File stats
        totalBursts += bursts;

        //Allocating space for the arrays for cpu and i/o burst times
        p->cpuBurstTimes = malloc(bursts * sizeof(int));
        p->ioBurstTimes = malloc( (bursts - 1) * sizeof(int));

        //Generating the burst times
        for(int j = 0; j < bursts; j++) {
            //Generte cpu burst time
            double cpuBurst = ceil(next_exp(lambda));
            while(cpuBurst > upperBound) {
                cpuBurst = ceil(next_exp(lambda));
            }

            //If cpu bound, multiply accordingly
            if(p->cpuBound)
                cpuBurst *= 4;

            //Assign cpu burst accordingly
            p->cpuBurstTimes[j] = cpuBurst;

            //I/O times
            //Checking if its not the last burst (no I/O needed)
            double ioburst;
            if(j < p->numberOfBursts - 1) {
                //Generate I/O burst time
                ioburst = ceil(next_exp(lambda));
                while(ioburst > upperBound) {
                    ioburst = ceil(next_exp(lambda));
                }

                //If cpu bound, divide/multiply accordingly
                if(!p->cpuBound)
                    ioburst *= 8;

                p->ioBurstTimes[j] = ioburst;
            }

            //Recording file statistics
            if(p->cpuBound) {
                CPtotalCPU += cpuBurst;
                CPburstCount++;
                if (j < p->numberOfBursts - 1) {
                    CPtotalIO += ioburst;
                    CPioCount++;
                }

            }
            else {
                IOtotalCPU += cpuBurst;
                IOburstCount++;
                if (j < p->numberOfBursts - 1) {
                    IOtotalIO += ioburst;
                    IOioCount++;
                }
            }
        }
    } //End of for loop

    //Average values
    double CPaverageCPU = (double)CPtotalCPU / CPburstCount;
    double IOaverageCPU = (double)IOtotalCPU / IOburstCount;
    double overalAverageCPU = (double)(CPtotalCPU + IOtotalCPU) / (CPburstCount + IOburstCount);

    double CPaverageIO = (double)CPtotalIO / CPioCount;
    double IOaverageIO= (double)IOtotalIO / IOioCount;
    double overalAverageIO = (double)(CPtotalIO + IOtotalIO) / (CPioCount + IOioCount);

    //Open/create file
    int fd = open("simout.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if(fd == -1) {
        perror("ERROR: open() failed");
        exit(1);
    }

    //Writing to file
    char buffer[128];
    int len = snprintf(buffer, sizeof(buffer), "-- number of processes: %d\n", numProcesses);
    write(fd, buffer, len);

    len = snprintf(buffer, sizeof(buffer), "-- number of CPU-bound processes: %d\n", numCPUBound);
    write(fd, buffer, len);

    len = snprintf(buffer, sizeof(buffer), "-- number of I/O-bound processes: %d\n", numProcesses - numCPUBound);
    write(fd, buffer, len);

    len = snprintf(buffer, sizeof(buffer), "-- CPU-bound average CPU burst time: %.3f ms\n", ceil3(CPaverageCPU));
    write(fd, buffer, len);

    len = snprintf(buffer, sizeof(buffer), "-- I/O-bound average CPU burst time: %.3f ms\n", ceil3(IOaverageCPU));
    write(fd, buffer, len);

    len = snprintf(buffer, sizeof(buffer), "-- overall average CPU burst time: %.3f ms\n", ceil3(overalAverageCPU));
    write(fd, buffer, len);

    len = snprintf(buffer, sizeof(buffer), "-- CPU-bound average I/O burst time: %.3f ms\n", ceil3(CPaverageIO));
    write(fd, buffer, len);

    len = snprintf(buffer, sizeof(buffer), "-- I/O-bound average I/O burst time: %.3f ms\n", ceil3(IOaverageIO));
    write(fd, buffer, len);

    len = snprintf(buffer, sizeof(buffer), "-- overall average I/O burst time: %.3f ms\n", ceil3(overalAverageIO));
    write(fd, buffer, len);

    close(fd);



    return processes;
}



int main(int argc, char *argv[]) {
    if (argc != 9) {
        fprintf(stderr, "ERROR: Invalid number of arguments\n");
        return 1;
    }

    int n = atoi(argv[1]);
    int ncpu = atoi(argv[2]);
    long seed = atol(argv[3]);
    double lambda = atof(argv[4]);
    int bound = atoi(argv[5]);
    int tSwitch = atoi(argv[6]);
    float alpha = atof(argv[7]);
    int tSlice = atoi(argv[8]);

    if (n <= 0 || ncpu < 0 || ncpu > n || lambda <= 0 || bound <= 0 || tSwitch < 0 ||
         tSwitch % 2 != 0 || alpha < 0 || alpha > 1 || tSlice <= 0) {
        fprintf(stderr, "ERROR: Invalid argument values\n");
        return 1;
    }

    printf("<<< PROJECT PART I\n");
    printf("<<< -- process set (n=%d) with %d CPU-bound process%s\n", n, ncpu, ncpu==1?"":"es");
    printf("<<< -- seed=%ld; lambda=%.6f; bound=%d\n", seed, lambda, bound);

    // Print process set and burst info
    Process *procs = gen_process(n, ncpu, seed, lambda, bound);
    for (int i = 0; i < n; i++) {
        Process *p = &procs[i];
        printf("%s process %s: arrival time %dms; %d CPU burst%s\n",
            p->is_cpu_bound ? "CPU-bound" : "I/O-bound",
            p->id, p->arrival_time, p->num_bursts, p->num_bursts == 1 ? "" : "s");
    }
    // Free the generated processes (simulate_fcfs will generate again)
    for (int i = 0; i < n; i++) {
        free(procs[i].cpu_bursts);
        free(procs[i].io_bursts);
    }
    free(procs);

    printf("\n<<< PROJECT PART II\n<<< -- t_cs=%dms; alpha=%.2f; t_slice=%dms\n", tSwitch, alpha, tSlice);

    ProcessKylan *processes = gen_processKylan(n, ncpu, seed, lambda, bound);
    //simulate_fcfs(n, ncpu, seed, lambda, bound, tSwitch, alpha, tSlice);
    //simulate_sjf(n, ncpu, seed, lambda, bound, tSwitch, alpha, tSlice);
    //simulate_srt(n, ncpu, seed, lambda, bound, tSwitch, alpha);

    //Round robin   
    //Execute Round Robin simulation
    simulateRR(processes, n, tSwitch, tSlice);

    return 0;
}




// ADDED CODE FROM KYLAN ----------------------------------------


//Helper function for printing the queue
static void print_queueKylan(ProcessKylan *procs, int *Q, int head, int rq_len, int n) {
    printf("[Q");
    if(rq_len == 0) {
        printf(" empty");
    }
    else {
        for(int i = 0; i < rq_len; i++) {
            int index = Q[(head + i) % n];
            printf(" %s", procs[index].id);
        }
    }
    printf("]\n");
}


//RR Function
void simulateRR(ProcessKylan *procs, int n, int t_cs, int tSlice) {
    //Ready queue of size (number of processes)
    int *rq = malloc(n * sizeof(int));
    int rq_head = 0; //, rq_tail = 0;
    int rq_len = 0; //Number of elements currently in rq

    int *in_ready = calloc(n, sizeof(int));
    int *arrived_once = calloc(n, sizeof(int));

    // --- Queue helper functions ---
    void rq_push(int pid) {
        if(in_ready[pid]) return;
        if (rq_len >= n) { perror("rq overflow"); exit(1); }
        int tail = (rq_head + rq_len) % n;
        rq[tail] = pid;
        rq_len++;
        in_ready[pid] = 1;
    }

    int rq_pop(void) {
        if (rq_len <= 0) { 
            perror("rq underflow"); 
        }
        int pid = rq[rq_head];
        rq_head = (rq_head + 1) % n;
        rq_len--;
        in_ready[pid] = 0;
        return pid;
    }

    int rq_empty(void) {
        return rq_len == 0;
    }
    // --- End helper functions ---

    //Keeps track of which CPU burst each process is currently on or ready to be on
    int *bursts_index = calloc(n, sizeof(int));
    //Keeps track of each processes remaining time on their current burst
    //Used if a process is kicked off CPU mid burst
    int *burst_remaining = calloc(n, sizeof(int));

    //Holds info on IO status (If in I/O and when I/O burst was completed)
    int *io_pending = calloc(n, sizeof(int));
    int *io_done_at = malloc(n * sizeof(int));
    for(int i = 0; i < n; i++) {
        io_done_at[i] = -1;
    }


    //Arrival order of processes (and sorting them)
    int *ord = malloc(n * sizeof(int));
    for(int i = 0; i < n; i++) {
        ord[i] = i;
    }
    //Sorting
    for (int i = 0; i < n - 1; i++) {
        for (int j = i + 1; j < n; j++) {
            ProcessKylan *a = &procs[ord[i]];
            ProcessKylan *b = &procs[ord[j]];
            if (a->arrivalTime > b->arrivalTime ||
               (a->arrivalTime == b->arrivalTime && strcmp(a->id, b->id) > 0)) {
                int tmp = ord[i]; ord[i] = ord[j]; ord[j] = tmp;
            }
        }
    }
    //Index of next process arriving
    int next_arrival = 0;


    //Program state variables
    int time = 0; //Current time
    int finished = 0; //Number of processes finihed
    int running = -1; //Process that is currently on the CPU
    int slice_end = -1; //Time when current timeslice ends for running process

    int deferred_push = 1;

    //Context switch info
    int cs_in_progress = 0; //1 When we are in the middle of a context switch
    int cs_end_time = -1;
    int cs_in_pid = -1; //Process that enters cpu after in-half (incoming)
    int cs_out_pid = -1; //Process that was just removed (out half)

    //buffer to sort I/O completions
    int *io_batch = malloc(n * sizeof(int));

    // --- Stats for file output --- STAT STUFF
    long long cpu_busy_ms = 0; //Total cpu time
    long long sim_end_time = 0; //Time when simulation ends

    //Context switchs and preemptions for CPU and IO
    int ctx_cpu = 0;
    int ctx_io = 0;
    int pre_cpu = 0;
    int pre_io = 0;

    //Sum of wait times and bursts measured
    long long wait_cpu_sum = 0;
    long long wait_io_sum = 0;
    long long wait_cpu_cnt = 0;
    long long wait_io_cnt = 0;

    //Sum of turnaround times and bursts measred
    long long tat_cpu_sum = 0;
    long long tat_io_sum = 0;
    long long tat_cpu_cnt = 0;
    long long tat_io_cnt = 0;

    //helpers
    int *last_enq_time = calloc(n, sizeof(int));
    int *burst_arrival = calloc(n, sizeof(int));
    int *burst_len = calloc(n, sizeof(int));
    int within_cpu_cnt = 0;
    int within_io_cnt = 0;
    int total_cpu_bursts = 0;
    int total_io_bursts = 0;

    printf("time 0ms: Simulator started for RR [Q empty]\n");

    //Start the simulation
    while(finished < n || cs_in_progress) {
        int did_event = 0;

        //CPU Burst completion
        if(running != -1 && burst_remaining[running] == 0) {
            int pid = running;
            running = -1;

            //Finished this cpu burst
            bursts_index[pid]++;
            int bursts_left = procs[pid].numberOfBursts - bursts_index[pid];

            //STAT STUFF
            int tat = (time + t_cs/2) - burst_arrival[pid];
            if(procs[pid].cpuBound) {
                tat_cpu_sum += tat;
                tat_cpu_cnt++;
            }
            else {
                tat_io_sum += tat;
                tat_io_cnt++;
            }

            if(burst_len[pid] <= tSlice) {
                if(procs[pid].cpuBound) {
                    within_cpu_cnt++;
                }
                else {
                    within_io_cnt++;
                }
            }

            //Print message  
            if(bursts_left > 0) {
                if(time < 10000) {
                    printf("time %dms: Process %s completed a CPU burst; %d burst%s to go ",
                        time, procs[pid].id, bursts_left, bursts_left == 1 ? "" : "s");
                    print_queueKylan(procs, rq, rq_head, rq_len, n);
                }
            }
            else {
                printf("time %dms: Process %s terminated ", time, procs[pid].id);
                print_queueKylan(procs, rq, rq_head, rq_len, n);
            }   

            if(bursts_left > 0) {
                int ioMS = procs[pid].ioBurstTimes[bursts_index[pid] - 1];
                io_done_at[pid] = time + (t_cs/2) + ioMS;
                io_pending[pid] = 1;

                if(time < 10000) {
                    printf("time %dms: Process %s switching out of CPU; blocking on I/O until time %dms ",
                            time, procs[pid].id, io_done_at[pid]);
                    print_queueKylan(procs, rq, rq_head, rq_len, n);
                }
            }

            //Start out-half
            cs_in_progress = 1;
            cs_out_pid = pid;
            cs_end_time = time + t_cs/2;

            if(bursts_left == 0)
                finished++;

            //if(did_event) continue;
            did_event = 1;
            continue;
        } // --- End CPU Burst completion check ---



        // --- C1 ---
        //Out-half just finished
        if(cs_in_progress && cs_out_pid != -1 && cs_end_time == time) {
            //Update state variables
            int pid = cs_out_pid;
            cs_in_progress = 0;
            cs_out_pid = -1;

            //Preempt
            if(burst_remaining[pid] > 0) {
                deferred_push = pid;
            }

/*
            if(running == -1 && !rq_empty()) {
                int npid = rq_pop();
                //int npid = rq[rq_head++];

                //STAT STUFF
                if(procs[npid].cpuBound) {
                    wait_cpu_sum += (long long)(time - last_enq_time[npid]);
                    ctx_cpu++;
                }
                else {
                    wait_io_sum += (long long)(time - last_enq_time[npid]);
                    ctx_io++;
                }

                cs_in_progress = 1;
                cs_in_pid = npid;
                cs_end_time = time + t_cs/2;
            }
*/
            did_event = 1;
        } // --- End out half response ---



        // --- C2 --- 
        //Deal with I/O tasks and completions
        int io_count = 0;
        //For each process, if it is in I/O and it completed, add to io_batch
        for(int i = 0; i < n; i++) {
            if(io_pending[i] && io_done_at[i] == time)
                io_batch[io_count++] = i;
        }
        //If there are processes completed in I/O
        if(io_count) {
            //Sort processes by PID into io_batch
            for(int i = 0; i < io_count - 1; i++) {
                for(int j = i + 1; j < io_count; j++) {
                    if(strcmp(procs[io_batch[i]].id, procs[io_batch[j]].id) > 0) {
                        int t = io_batch[i];
                        io_batch[i] = io_batch[j];
                        io_batch[j] = t;
                    }
                }
            }

            //Go through each one to update the I/O status
            for(int i = 0; i < io_count; i++) {
                int pid = io_batch[i];
                io_pending[pid] = 0; //Reset pending val
                io_done_at[pid] = -1; //Reset done at val
                rq_push(pid);
                //rq[rq_tail++] = pid; //Update queue tail

                //STAT STUFF
                last_enq_time[pid] = time;
                burst_arrival[pid] = time;
                burst_len[pid] = procs[pid].cpuBurstTimes[bursts_index[pid]];
                if(procs[pid].cpuBound) {
                    total_cpu_bursts++;
                }
                else {
                    total_io_bursts++;
                }

                //Print process complete message (if under 10k ms)
                if(time < 10000) {
                    printf("time %dms: Process %s completed I/O; added to ready queue ",
                           time, procs[pid].id);
                    print_queueKylan(procs, rq, rq_head, rq_len, n);
                }
            }

            did_event = 1;
        } // --- End of I/O completion (C2) --- 




        // --- C3 ---
        //Deals with new arrivals
        while(next_arrival < n && procs[ord[next_arrival]].arrivalTime == time) {
            //Holds current arrival pid
            int pid = ord[next_arrival++];

            if(!arrived_once[pid]) {
                rq_push(pid);
                arrived_once[pid] = 1;

                //STAT STUFF
                last_enq_time[pid] = time;
                burst_arrival[pid] = time;
                burst_len[pid] = procs[pid].cpuBurstTimes[bursts_index[pid]];
                if(procs[pid].cpuBound) {
                    total_cpu_bursts++;
                }
                else {
                    total_io_bursts++;
                }

                //Print process arrival message (if under 10k ms)
                if(time < 10000) {
                    printf("time %dms: Process %s arrived; added to ready queue ",
                           time, procs[pid].id);
                    print_queueKylan(procs, rq, rq_head, rq_len, n);
                }
                did_event = 1;
            }

        } // --- End of new arrivals (C3) ---


        if(deferred_push != -1) {
            int pid = deferred_push;
            deferred_push = -1;

            rq_push(pid);
            last_enq_time[deferred_push] = time;
            did_event = 1;
        }

        //CPU is idle with no context switch happening
        if(running == -1 && !cs_in_progress && !rq_empty()) {
            //Update state variables
            int pid = rq_pop();
            //int pid = rq[rq_head++];

            //STAT STUFF
            if(procs[pid].cpuBound) {
                wait_cpu_sum += (long long)(time - last_enq_time[pid]);
                wait_cpu_cnt++;
            }
            else {
                wait_io_sum += (long long)(time - last_enq_time[pid]);
                wait_io_cnt++;
            }

            cs_in_progress = 1;
            cs_in_pid = pid;
            cs_end_time = time + t_cs/2;

            if(procs[pid].cpuBound) {
                ctx_cpu++;
            }
            else {
                ctx_io++;
            }

            did_event = 1;
        } // --- End Idle CPU check ---



        //If there is a context switch IN that completed (matches time)
        if(cs_in_progress && cs_in_pid != -1 && cs_end_time == time) {
            //Hold old pid value
            int pid = cs_in_pid;
            //Rest cs in state
            cs_in_progress = 0;
            //Reset cs in pid
            cs_in_pid = -1;

            //Initialize new burst_remaining value (incoming process)
            if(burst_remaining[pid] == 0) {
                //Initialize to total burst time
                burst_remaining[pid] = procs[pid].cpuBurstTimes[bursts_index[pid]];
            }

            //Set correct running process 
            running = pid;
            //Determine burst time based off of slice limit
            int run_slice = burst_remaining[pid] < tSlice ? burst_remaining[pid] : tSlice;
            slice_end = time + run_slice;

            //Print the process that is now on CPU (if under 10k ms)
            if(time < 10000) {
                int full = procs[pid].cpuBurstTimes[bursts_index[pid]];
                int rem = burst_remaining[pid];
                if(rem == full) {
                    printf("time %dms: Process %s started using the CPU for %dms burst ",
                            time, procs[pid].id, full);
                }
                else {
                    printf("time %dms: Process %s started using the CPU for remaining %dms of %dms burst ",
                            time, procs[pid].id, rem, full);
                }
                print_queueKylan(procs, rq, rq_head, rq_len, n);
            }

            //Did an event
            did_event = 1;
        } // --- End context switch check (C1) --- 



        // Time slice expiry (after arrivals for potential preemption)
        if(running != -1 && slice_end == time && burst_remaining[running] > 0) {
            //True if the queue is empty (keep running current process)
            if(rq_empty()) {
                int run_slice = burst_remaining[running] < tSlice ? burst_remaining[running] : tSlice;
                slice_end = time + run_slice;
                did_event = 1;

                //Print message
                if(time < 10000) {
                    printf("time %dms: Time slice expired; no preemption because ready queue is empty [Q empty]\n", time);
                }
            } // --- End special check ---
            //Preempt current and put in back of queue
            else {
                int pid = running;

                //Print message
                if(time < 10000) {
                    printf("time %dms: Time slice expired; preempting process %s with %dms remaining ",
                           time, procs[running].id, burst_remaining[running]);
                    print_queueKylan(procs, rq, rq_head, rq_len, n);
                }

                //STAT STUFF
                if(procs[pid].cpuBound) {
                    pre_cpu++;
                }
                else {
                    pre_io++;
                }

                //Update state variables
                running = -1;
                cs_in_progress = 1;
                cs_out_pid = pid;
                cs_end_time = time + t_cs/2;
                did_event = 1;
            } // --- End else branch ---
        } // --- End splice check ---





        if(did_event)
            continue;


        //Add time to skip to next event
        int next_t = -1;

        //End of context switch half
        if(cs_in_progress && cs_end_time != -1)
            next_t = cs_end_time;

        //Running process burst end and slice end
        if(running != -1) {
            int burst_end = time + burst_remaining[running];
            if(next_t == -1 || burst_end < next_t)
                next_t = burst_end;
            if(slice_end != -1 && (next_t == -1 || slice_end < next_t))
                next_t = slice_end;
        }   

        //I/O completion
        for(int i = 0; i < n; i++) {
            if(io_pending[i] && (next_t == -1 || io_done_at[i] < next_t))
                next_t = io_done_at[i];
        }

        //New arrival
        if(next_arrival < n) {
            int t_arrival = procs[ord[next_arrival]].arrivalTime;
            if(next_t == -1 || t_arrival < next_t)
                next_t = t_arrival;
        }

        //Done checking for events
        if(next_t == -1)
            break;

        //If running, adjust remaing time
        if(running != -1) {
            int delta = next_t - time;
            burst_remaining[running] -= delta;

            //STAT STUFF
            cpu_busy_ms += delta;
        }
        time = next_t;


    } //End while loop

    printf("time %dms: Simulator ended for RR [Q empty]\n", time);



    // --- PRINTING TO FILE ---
    //total time for simulation
    sim_end_time = time;

    //Open file
    int fd = open("simout.txt", O_WRONLY | O_APPEND);
    if (fd == - 1) {
        perror("ERROR: open() failed");
        exit(1);
    }

    //Calculations for stats

    double cpu_util = (sim_end_time > 0) ? (100.0 * (double)cpu_busy_ms / (double)sim_end_time) : 0.0;

    double avg_wait_cpu = (total_cpu_bursts ? ceil(( (wait_cpu_sum / (double)total_cpu_bursts)) * 1000.0) / 1000.0 : 0.0);
    double avg_wait_io = (total_io_bursts ? ceil(( (wait_io_sum / (double)total_io_bursts)) * 1000.0) / 1000.0 : 0.0);
    int total_bursts = total_cpu_bursts + total_io_bursts;
    double avg_wait_all = (total_bursts ? ceil(( ((wait_cpu_sum + wait_io_sum) / (double)total_bursts)) * 1000.0) / 1000.0 : 0.0);


    double avg_tat_cpu = (tat_cpu_cnt ? ceil((tat_cpu_sum / (double)tat_cpu_cnt)* 1000.0) / 1000.0 : 0.0);
    
    double avg_tat_io  = (tat_io_cnt  ? ceil((tat_io_sum  / (double)tat_io_cnt) * 1000.0) / 1000.0 : 0.0);
    
    double avg_tat_all = ((tat_cpu_cnt + tat_io_cnt) ?
                         ceil(((tat_cpu_sum + tat_io_sum) / (double)(tat_cpu_cnt + tat_io_cnt)) * 1000.0) /1000.0 : 0.0);

    int ctx_all = ctx_cpu + ctx_io;
    
    int pre_all = pre_cpu + pre_io;

    double within_cpu = (total_cpu_bursts ? (100.0 * within_cpu_cnt/ (double)total_cpu_bursts) : 0.0);
    double within_io  = (total_io_bursts  ? (100.0 * within_io_cnt  / (double)total_io_bursts ) : 0.0);
    double within_all = ((total_cpu_bursts + total_io_bursts) ?
                        (100.0 * (within_cpu_cnt + within_io_cnt) / (double)(total_cpu_bursts + total_io_bursts)) : 0.0);

    char buf[256];

    //Build string
    int len = snprintf(buf, sizeof(buf), "\nAlgorithm RR\n");
    write(fd, buf, len);

    //Cpu usage
    len = snprintf(buf, sizeof(buf), "-- CPU utilization: %.3f%%\n", ceil3(cpu_util));
    write(fd, buf, len);

    //Average wait times
    len = snprintf(buf, sizeof(buf), "-- CPU-bound average wait time: %.3f ms\n", ceil3(avg_wait_cpu)); 
    write(fd, buf, len);

    len = snprintf(buf, sizeof(buf), "-- I/O-bound average wait time: %.3f ms\n", ceil3(avg_wait_io));  
    write(fd, buf, len);

    len = snprintf(buf, sizeof(buf), "-- overall average wait time: %.3f ms\n", ceil3(avg_wait_all));  
    write(fd, buf, len);

    //Average turnaround times
    len = snprintf(buf, sizeof(buf), "-- CPU-bound average turnaround time: %.3f ms\n", ceil3(avg_tat_cpu)); 
    write(fd, buf, len);

    len = snprintf(buf, sizeof(buf), "-- I/O-bound average turnaround time: %.3f ms\n", ceil3(avg_tat_io));  
    write(fd, buf, len);

    len = snprintf(buf, sizeof(buf), "-- overall average turnaround time: %.3f ms\n", ceil3(avg_tat_all)); 
    write(fd, buf, len);


    //Context switches
    len = snprintf(buf, sizeof(buf), "-- CPU-bound number of context switches: %d\n", ctx_cpu); 
    write(fd, buf, len);

    len = snprintf(buf, sizeof(buf), "-- I/O-bound number of context switches: %d\n", ctx_io);  
    write(fd, buf, len);

    len = snprintf(buf, sizeof(buf), "-- overall number of context switches: %d\n", ctx_all); 
    write(fd, buf, len);

    //Preemptions
    len = snprintf(buf, sizeof(buf), "-- CPU-bound number of preemptions: %d\n", pre_cpu); 
    write(fd, buf, len);

    len = snprintf(buf, sizeof(buf), "-- I/O-bound number of preemptions: %d\n", pre_io);  
    write(fd, buf, len);

    len = snprintf(buf, sizeof(buf), "-- overall number of preemptions: %d\n", pre_all); 
    write(fd, buf, len);

    //percentage completed within a tslice
    len = snprintf(buf, sizeof(buf), "-- CPU-bound percentage of CPU bursts completed within one time slice: %.3f%%\n", ceil3(within_cpu));
    write(fd, buf, len);

    len = snprintf(buf, sizeof(buf), "-- I/O-bound percentage of CPU bursts completed within one time slice: %.3f%%\n", ceil3(within_io));
    write(fd, buf, len);

    len = snprintf(buf, sizeof(buf), "-- overall percentage of CPU bursts completed within one time slice: %.3f%%\n", ceil3(within_all)); 
    write(fd, buf, len);

    close(fd);

    // --- END PRINT TO FILE ---

    //Free memory
    free(rq);
    free(bursts_index);
    free(burst_remaining);
    free(io_pending);
    free(io_done_at);
    free(ord);
    free(io_batch);
    free(in_ready);
    free(arrived_once);
} //End RR Simulation


