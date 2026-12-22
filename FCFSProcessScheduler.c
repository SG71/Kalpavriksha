#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HASH_SIZE 127
#define NAME_SIZE 50

typedef enum {
    NEW,
    READY,
    RUNNING,
    WAITING,
    TERMINATED,
    KILLED
} ProcessState;

typedef struct PCB {
    char name[NAME_SIZE];
    int pid;
    int burst_time;
    int io_start_time;
    int io_duration;
    int executed_time;
    int io_remaining;
    int io_wait_started_tick;
    int io_started;
    int last_ready_time;
    int ready_wait_time;
    int completion_time;
    ProcessState state;
    struct PCB *hash_next;
    struct PCB *queue_next;
} PCB;

typedef struct {
    PCB *head;
    PCB *tail;
} Queue;

typedef struct {
    PCB *buckets[HASH_SIZE];
} HashMap;

typedef struct KillEvent {
    int pid;
    int time;
    struct KillEvent *next;
} KillEvent;

int hash_pid(int pid) {
    int index = pid % HASH_SIZE;
    if (index < 0)
        index += HASH_SIZE;

    return index;
}

void hashmap_insert(HashMap *map, PCB *pcb) {
    int index = hash_pid(pcb->pid);
    pcb->hash_next = map->buckets[index];
    map->buckets[index] = pcb;
}

PCB *hashmap_get(HashMap *map, int pid) {
    int index = hash_pid(pid);
    PCB *current = map->buckets[index];
    while (current != NULL) {
        if (current->pid == pid)
            return current;
        current = current->hash_next;
    }
    return NULL;
}

void queue_enqueue(Queue *queue, PCB *pcb) {
    pcb->queue_next = NULL;
    if (queue->tail == NULL) {
        queue->head = pcb;
        queue->tail = pcb;
    }
    else {
        queue->tail->queue_next = pcb;
        queue->tail = pcb;
    }
}

PCB *queue_dequeue(Queue *queue) {
    PCB *pcb = queue->head;
    if (pcb == NULL)
        return NULL;
    queue->head = pcb->queue_next;
    if (queue->head == NULL)
        queue->tail = NULL;
    pcb->queue_next = NULL;

    return pcb;
}

void queue_remove(Queue *queue, PCB *target) {
    PCB *previous = NULL;
    PCB *current = queue->head;
    while (current != NULL) {
        if (current == target) {
            if (previous == NULL)
                queue->head = current->queue_next;
            else
                previous->queue_next = current->queue_next;

            if (queue->tail == current)
                queue->tail = previous;

            current->queue_next = NULL;
            return;
        }
        previous = current;
        current = current->queue_next;
    }
}

void kill_event_add(KillEvent **head, int pid, int time) {
    KillEvent *event = (KillEvent *)malloc(sizeof(KillEvent));
    if (event == NULL) {
        printf("Memory allocation failed.\n");
        exit(1);
    }
    event->pid = pid;
    event->time = time;
    event->next = *head;
    *head = event;
}

void kill_event_free(KillEvent *head) {
    while (head != NULL) {
        KillEvent *next = head->next;
        free(head);
        head = next;
    }
}

int apply_kills(int tick, KillEvent *events, HashMap *map, Queue *ready, Queue *waiting, PCB **running) {
    KillEvent *event = events;
    int running_was_killed = 0;
    while (event != NULL) {
        if (event->time == tick) {
            PCB *pcb = hashmap_get(map, event->pid);
            if (pcb != NULL && pcb->state != TERMINATED && pcb->state != KILLED) {
                if (pcb->state == READY)
                    queue_remove(ready, pcb);
                else if (pcb->state == WAITING)
                    queue_remove(waiting, pcb);
                else if (pcb->state == RUNNING &&
                         *running == pcb) {
                    *running = NULL;
                    running_was_killed = 1;
                }
                pcb->state = KILLED;
                pcb->completion_time = tick;
            }
        }
        event = event->next;
    }
    return running_was_killed;
}

void update_waiting(Queue *waiting, Queue *ready, int tick) {
    PCB *current = waiting->head;
    PCB *next;
    Queue completed = {NULL, NULL};
    while (current != NULL) {
        next = current->queue_next;
        if (tick > current->io_wait_started_tick &&
            current->io_remaining > 0) {
            current->io_remaining--;
        }
        if (current->io_remaining == 0) {
            queue_remove(waiting, current);
            queue_enqueue(&completed, current);
        }
        current = next;
    }
    while ((current = queue_dequeue(&completed)) != NULL) {
        current->state = READY;
        queue_enqueue(ready, current);
    }
}

void print_results(PCB **processes, int process_count) {
    printf("\nPID\tName\tCPU\tIO\tStatus\t\tTurnaround\tWaiting\n");
    for (int i = 0; i < process_count; i++) {
        PCB *pcb = processes[i];
        if (pcb->state == KILLED) {
            printf("%d\t%s\t%d\t%d\tKILLED at %d\t-\t\t-\n",
                   pcb->pid,
                   pcb->name,
                   pcb->burst_time,
                   pcb->io_duration,
                   pcb->completion_time);
        }
        else {
            int turnaround = pcb->completion_time;
            int waiting = turnaround - pcb->burst_time;
            if (waiting < 0)
                waiting = 0;
            printf("%d\t%s\t%d\t%d\tOK\t\t%d\t\t%d\n",
                   pcb->pid,
                   pcb->name,
                   pcb->burst_time,
                   pcb->io_duration,
                   turnaround,
                   waiting);
        }
    }
}

int add_process(HashMap *map, Queue *ready,
                PCB **processes, int *process_count, const char *name, int pid, int burst, int io_start, int io_duration) {
    if (*process_count >= 1000) {
        printf("Maximum process limit reached.\n");
        return 0;
    }
    if (hashmap_get(map, pid) != NULL) {
        printf("Duplicate PID %d ignored.\n", pid);
        return 0;
    }
    if (burst < 0 || io_start < 0 || io_duration < 0) {
        printf("Invalid process values for PID %d.\n", pid);
        return 0;
    }
    if (io_duration > 0 && (io_start == 0 || io_start >= burst)) {
        printf("Invalid I/O start time for PID %d.\n", pid);
        return 0;
    }
    PCB *pcb = (PCB *)calloc(1, sizeof(PCB));
    if (pcb == NULL) {
        printf("Memory allocation failed.\n");
        exit(1);
    }
    strncpy(pcb->name, name, NAME_SIZE - 1);
    pcb->pid = pid;
    pcb->burst_time = burst;
    pcb->io_start_time = io_start;
    pcb->io_duration = io_duration;
    pcb->io_remaining = io_duration;
    pcb->state = READY;
    hashmap_insert(map, pcb);
    processes[*process_count] = pcb;
    (*process_count)++;
    queue_enqueue(ready, pcb);
    return 1;
}

int main() {
    HashMap map = {0};
    Queue ready = {NULL, NULL};
    Queue waiting = {NULL, NULL};
    Queue terminated = {NULL, NULL};
    KillEvent *kill_events = NULL;
    PCB *processes[1000];
    int process_count = 0;
    int total_entries;
    PCB *running = NULL;
    int tick = 0;
    printf("Enter total number of entries (Processes + Kill Events): ");
    scanf("%d", &total_entries);
    if (total_entries < 0) {
        printf("Invalid number of entries.\n");
        return 1;
    }
    for (int i = 0; i < total_entries; i++) {
        char type;
        printf("\nEntry %d (P = Process, K = Kill): ", i + 1);
        scanf(" %c", &type);
        if (type == 'P' || type == 'p') {
            char name[NAME_SIZE];
            int pid, burst, io_start, io_duration;
            printf("Enter process name: ");
            scanf("%49s", name);
            printf("Enter PID: ");
            scanf("%d", &pid);
            printf("Enter burst time: ");
            scanf("%d", &burst);
            printf("Enter I/O start time (0 if none): ");
            scanf("%d", &io_start);
            printf("Enter I/O duration (0 if none): ");
            scanf("%d", &io_duration);
            add_process(&map, &ready, processes, &process_count, name, pid, burst, io_start, io_duration);
        }
        else if (type == 'K' || type == 'k') {
            int pid, time;
            printf("Enter PID to kill: ");
            scanf("%d", &pid);
            printf("Enter kill time: ");
            scanf("%d", &time);
            if (time >= 0)
                kill_event_add(&kill_events, pid, time);
            else
                printf("Invalid kill time. Ignored.\n");
        }
        else {
            printf("Invalid entry type. Ignored.\n");
        }
    }
    while (1) {
        int remaining = 0;
        for (int i = 0; i < process_count; i++) {
            if (processes[i]->state != TERMINATED && processes[i]->state != KILLED) {
                remaining++;
            }
        }
        if (remaining == 0)
            break;
        tick++;
        int running_was_killed = apply_kills(tick, kill_events, &map, &ready, &waiting, &running);
        if (running != NULL && running->state == KILLED)
            running = NULL;
        if (running == NULL && !running_was_killed)
            running = queue_dequeue(&ready);
        if (running != NULL) {
            running->state = RUNNING;
            running->executed_time++;
            if (running->burst_time == running->executed_time) {
                running->completion_time = tick;
                running->state = TERMINATED;
                queue_enqueue(&terminated, running);
                running = NULL;
            }
            else if (!running->io_started && running->io_duration > 0 && running->executed_time == running->io_start_time) {
                running->io_started = 1;
                running->io_remaining = running->io_duration;
                running->io_wait_started_tick = tick;
                running->state = WAITING;
                queue_enqueue(&waiting, running);
                running = NULL;
            }
        }
        update_waiting(&waiting, &ready, tick);
    }
    print_results(processes, process_count);
    for (int i = 0; i < process_count; i++) {
        free(processes[i]);
    }
    kill_event_free(kill_events);
    return 0;
}