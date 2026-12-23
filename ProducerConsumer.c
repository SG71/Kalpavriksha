#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int *buffer;
    int capacity;
    int front;
    int rear;
    int count;
    pthread_mutex_t mutex;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;
} CircularBuffer;

typedef struct {
    CircularBuffer *shared;
    const int *values;
    int start;
    int end;
} ProducerArguments;

typedef struct {
    CircularBuffer *shared;
    int total_elements;
    long long *consumed_count;
    long long *consumed_sum;
} ConsumerArguments;

CircularBuffer shared_buffer;
pthread_mutex_t statistics_mutex = PTHREAD_MUTEX_INITIALIZER;

static int initializeBuffer(int capacity) {
    if (capacity < 1) {
        return -1;
    }

    shared_buffer.buffer = (int *)malloc((size_t)capacity * sizeof(int));
    if (shared_buffer.buffer == NULL) {
        return -1;
    }

    shared_buffer.capacity = capacity;
    shared_buffer.front = 0;
    shared_buffer.rear = 0;
    shared_buffer.count = 0;

    if (pthread_mutex_init(&shared_buffer.mutex, NULL) != 0) {
        free(shared_buffer.buffer);
        shared_buffer.buffer = NULL;
        return -1;
    }
    if (pthread_cond_init(&shared_buffer.not_full, NULL) != 0) {
        pthread_mutex_destroy(&shared_buffer.mutex);
        free(shared_buffer.buffer);
        shared_buffer.buffer = NULL;
        return -1;
    }
    if (pthread_cond_init(&shared_buffer.not_empty, NULL) != 0) {
        pthread_cond_destroy(&shared_buffer.not_full);
        pthread_mutex_destroy(&shared_buffer.mutex);
        free(shared_buffer.buffer);
        shared_buffer.buffer = NULL;
        return -1;
    }

    return 0;
}

static void insert(int value) {
    pthread_mutex_lock(&shared_buffer.mutex);
    while (shared_buffer.count == shared_buffer.capacity) {
        pthread_cond_wait(&shared_buffer.not_full, &shared_buffer.mutex);
    }

    shared_buffer.buffer[shared_buffer.rear] = value;
    shared_buffer.rear = (shared_buffer.rear + 1) % shared_buffer.capacity;
    shared_buffer.count++;

    pthread_cond_signal(&shared_buffer.not_empty);
    pthread_mutex_unlock(&shared_buffer.mutex);
}

static void *produce(void *arg) {
    ProducerArguments *arguments = (ProducerArguments *)arg;
    for (int index = arguments->start; index < arguments->end; index++) {
        insert(arguments->values[index]);
    }
    return NULL;
}

static void *consume(void *arg) {
    ConsumerArguments *arguments = (ConsumerArguments *)arg;

    while (1) {
        pthread_mutex_lock(&shared_buffer.mutex);
        while (shared_buffer.count == 0) {
            pthread_mutex_lock(&statistics_mutex);
            int finished = *arguments->consumed_count >= arguments->total_elements;
            pthread_mutex_unlock(&statistics_mutex);

            if (finished) {
                pthread_mutex_unlock(&shared_buffer.mutex);
                return NULL;
            }
            pthread_cond_wait(&shared_buffer.not_empty, &shared_buffer.mutex);
        }

        if (*arguments->consumed_count >= arguments->total_elements) {
            pthread_mutex_unlock(&shared_buffer.mutex);
            return NULL;
        }

        int value = shared_buffer.buffer[shared_buffer.front];
        shared_buffer.front = (shared_buffer.front + 1) % shared_buffer.capacity;
        shared_buffer.count--;

        pthread_mutex_lock(&statistics_mutex);
        (*arguments->consumed_count)++;
        *arguments->consumed_sum += value;
        pthread_mutex_unlock(&statistics_mutex);

        pthread_cond_broadcast(&shared_buffer.not_full);
        if (*arguments->consumed_count >= arguments->total_elements) {
            pthread_cond_broadcast(&shared_buffer.not_empty);
        }
        pthread_mutex_unlock(&shared_buffer.mutex);
    }
}

static void destroyBuffer(void) {
    pthread_cond_destroy(&shared_buffer.not_empty);
    pthread_cond_destroy(&shared_buffer.not_full);
    pthread_mutex_destroy(&shared_buffer.mutex);
    free(shared_buffer.buffer);
    shared_buffer.buffer = NULL;
}

int main(void) {
    int element_count;
    int producer_count;
    int consumer_count;
    int capacity;

    if (scanf("%d %d %d %d",
              &element_count,
              &producer_count,
              &consumer_count,
              &capacity) != 4) {
        fprintf(stderr, "Invalid input\n");
        return 1;
    }

    if (element_count < 1 || element_count > 100000 ||
        producer_count < 1 || producer_count > 10 ||
        consumer_count < 1 || consumer_count > 10 ||
        capacity < 1 || capacity > 1000) {
        fprintf(stderr, "Invalid input constraints\n");
        return 1;
    }

    int *values = (int *)malloc((size_t)element_count * sizeof(int));
    if (values == NULL) {
        fprintf(stderr, "Memory allocation failed\n");
        return 1;
    }

    for (int index = 0; index < element_count; index++) {
        if (scanf("%d", &values[index]) != 1 || values[index] <= 0) {
            fprintf(stderr, "Invalid input values\n");
            free(values);
            return 1;
        }
    }

    if (initializeBuffer(capacity) != 0) {
        fprintf(stderr, "Buffer initialization failed\n");
        free(values);
        return 1;
    }

    pthread_t *producer_threads =
        (pthread_t *)malloc((size_t)producer_count * sizeof(pthread_t));
    pthread_t *consumer_threads =
        (pthread_t *)malloc((size_t)consumer_count * sizeof(pthread_t));
    ProducerArguments *producer_arguments =
        (ProducerArguments *)malloc((size_t)producer_count *
                                    sizeof(ProducerArguments));

    if (producer_threads == NULL || consumer_threads == NULL ||
        producer_arguments == NULL) {
        fprintf(stderr, "Thread allocation failed\n");
        free(producer_arguments);
        free(consumer_threads);
        free(producer_threads);
        free(values);
        destroyBuffer();
        return 1;
    }

    long long consumed_count = 0;
    long long consumed_sum = 0;
    ConsumerArguments consumer_arguments = {
        &shared_buffer,
        element_count,
        &consumed_count,
        &consumed_sum
    };

    int elements_per_producer = element_count / producer_count;
    int remaining_elements = element_count % producer_count;
    int start = 0;

    for (int index = 0; index < producer_count; index++) {
        int assigned_count = elements_per_producer +
                             (index < remaining_elements ? 1 : 0);
        producer_arguments[index].shared = &shared_buffer;
        producer_arguments[index].values = values;
        producer_arguments[index].start = start;
        producer_arguments[index].end = start + assigned_count;
        start += assigned_count;

        if (pthread_create(&producer_threads[index],
                           NULL,
                           produce,
                           &producer_arguments[index]) != 0) {
            fprintf(stderr, "Failed to create producer thread\n");
            free(producer_arguments);
            free(consumer_threads);
            free(producer_threads);
            free(values);
            destroyBuffer();
            return 1;
        }
    }

    for (int index = 0; index < consumer_count; index++) {
        if (pthread_create(&consumer_threads[index],
                           NULL,
                           consume,
                           &consumer_arguments) != 0) {
            fprintf(stderr, "Failed to create consumer thread\n");
            for (int joined = 0; joined < index; joined++) {
                pthread_join(consumer_threads[joined], NULL);
            }
            for (int joined = 0; joined < producer_count; joined++) {
                pthread_join(producer_threads[joined], NULL);
            }
            free(producer_arguments);
            free(consumer_threads);
            free(producer_threads);
            free(values);
            destroyBuffer();
            return 1;
        }
    }

    for (int index = 0; index < producer_count; index++) {
        pthread_join(producer_threads[index], NULL);
    }
    for (int index = 0; index < consumer_count; index++) {
        pthread_join(consumer_threads[index], NULL);
    }

    printf("Total elements consumed: %lld\n", consumed_count);
    printf("Sum of elements: %lld\n", consumed_sum);

    free(producer_arguments);
    free(consumer_threads);
    free(producer_threads);
    free(values);
    destroyBuffer();
    pthread_mutex_destroy(&statistics_mutex);
    return 0;
}
