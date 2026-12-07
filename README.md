# Kalpavriksha

## FCFS Process Scheduling Simulator

Compile and run:

```sh
gcc -std=c11 -Wall -Wextra -pedantic FCFSProcessScheduler.c -o FCFSProcessScheduler.exe
FCFSProcessScheduler.exe
```

Input format:

```text
<process_name> <pid> <burst_time> <io_start_time|-> <io_duration|->
KILL <pid> <kill_time>
DONE
```