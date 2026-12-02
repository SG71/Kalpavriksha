#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TABLE_SIZE 2001
#define DATA_SIZE 100

typedef struct Node {
    int key;
    char data[DATA_SIZE];
    struct Node *previous;
    struct Node *next;
} Node;

typedef struct HashEntry {
    int key;
    Node *node;
    struct HashEntry *next;
} HashEntry;

typedef struct HashMap {
    HashEntry *buckets[TABLE_SIZE];
} HashMap;

typedef struct LRUCache {
    int capacity;
    int size;
    Node *head;
    Node *tail;
    HashMap map;
} LRUCache;

unsigned int hashKey(int key) {
    return (unsigned int)key % TABLE_SIZE;
}

void addHashEntry(HashMap *map, int key, Node *node) {
    unsigned int bucket = hashKey(key);
    HashEntry *entry = malloc(sizeof(HashEntry));
    if (entry == NULL) {
        return;
    }
    entry->key = key;
    entry->node = node;
    entry->next = map->buckets[bucket];
    map->buckets[bucket] = entry;
}

Node *findNode(HashMap *map, int key) {
    unsigned int bucket = hashKey(key);
    HashEntry *entry = map->buckets[bucket];
    while (entry != NULL) {
        if (entry->key == key) {
            return entry->node;
        }
        entry = entry->next;
    }
    return NULL;
}

void removeHashEntry(HashMap *map, int key) {
    unsigned int bucket = hashKey(key);
    HashEntry *entry = map->buckets[bucket];
    HashEntry *previous = NULL;
    while (entry != NULL) {
        if (entry->key == key) {
            if (previous == NULL) {
                map->buckets[bucket] = entry->next;
            } else {
                previous->next = entry->next;
            }
            free(entry);
            return;
        }
        previous = entry;
        entry = entry->next;
    }
}

void moveToHead(LRUCache *cache, Node *node) {
    if (cache->head == node) {
        return;
    }
    if (node->previous != NULL) {
        node->previous->next = node->next;
    }
    if (node->next != NULL) {
        node->next->previous = node->previous;
    }
    if (cache->tail == node) {
        cache->tail = node->previous;
    }
    node->previous = NULL;
    node->next = cache->head;
    if (cache->head != NULL) {
        cache->head->previous = node;
    }
    cache->head = node;
}

void initializeCache(LRUCache *cache, int capacity) {
    cache->capacity = capacity;
    cache->size = 0;
    cache->head = NULL;
    cache->tail = NULL;
    for (int i = 0; i < TABLE_SIZE; i++) {
        cache->map.buckets[i] = NULL;
    }
}

char *lruGet(LRUCache *cache, int key) {
    Node *node = findNode(&cache->map, key);
    if (node == NULL) {
        return NULL;
    }
    moveToHead(cache, node);

    return node->data;
}

void lruPut(LRUCache *cache, int key, const char *value) {
    if (strlen(value) >= DATA_SIZE) {
        return;
    }
    Node *node = findNode(&cache->map, key);
    if (node != NULL) {
        strcpy(node->data, value);
        moveToHead(cache, node);
        return;
    }
    node = malloc(sizeof(Node));
    if (node == NULL) {
        return;
    }
    node->key = key;
    strcpy(node->data, value);
    node->previous = NULL;
    node->next = cache->head;
    if (cache->head != NULL) {
        cache->head->previous = node;
    }
    cache->head = node;
    if (cache->tail == NULL) {
        cache->tail = node;
    }
    addHashEntry(&cache->map, key, node);
    cache->size++;
    if (cache->size > cache->capacity) {
        Node *leastRecentlyUsed = cache->tail;
        cache->tail = leastRecentlyUsed->previous;
        if (cache->tail != NULL) {
            cache->tail->next = NULL;
        } else {
            cache->head = NULL;
        }
        removeHashEntry(&cache->map, leastRecentlyUsed->key);
        free(leastRecentlyUsed);
        cache->size--;
    }
}

void clearCache(LRUCache *cache) {
    Node *node = cache->head;
    while (node != NULL) {
        Node *next = node->next;
        free(node);
        node = next;
    }
    for (int i = 0; i < TABLE_SIZE; i++) {
        HashEntry *entry = cache->map.buckets[i];
        while (entry != NULL) {
            HashEntry *next = entry->next;
            free(entry);
            entry = next;
        }
        cache->map.buckets[i] = NULL;
    }
    cache->head = NULL;
    cache->tail = NULL;
    cache->size = 0;
}

int main() {
    LRUCache cache;
    cache.capacity = 0;
    cache.size = 0;
    cache.head = NULL;
    cache.tail = NULL;
    for (int i = 0; i < TABLE_SIZE; i++) {
        cache.map.buckets[i] = NULL;
    }
    int cacheCreated = 0;
    char command[32];
    while (scanf("%31s", command) == 1) {
        if (strcmp(command, "exit") == 0) {
            break;
        }
        if (strcmp(command, "createCache") == 0) {
            int capacity;
            if (scanf("%d", &capacity) != 1 ||
                capacity < 1 || capacity > 1000) {
                printf("Invalid capacity\n");
                continue;
            }
            if (cacheCreated) {
                clearCache(&cache);
            }
            initializeCache(&cache, capacity);
            cacheCreated = 1;
        }
        else if (strcmp(command, "put") == 0) {
            int key;
            char value[DATA_SIZE];
            if (scanf("%d", &key) != 1) {
                continue;
            }
            if (scanf(" %99s", value) != 1) {
                continue;
            }
            if (cacheCreated) {
                lruPut(&cache, key, value);
            }
        }
        else if (strcmp(command, "get") == 0) {
            int key;
            if (scanf("%d", &key) != 1) {
                continue;
            }
            if (cacheCreated) {
                char *value = lruGet(&cache, key);
                printf("%s\n", value != NULL ? value : "NULL");
            }
        }
    }
    if (cacheCreated) {
        clearCache(&cache);
    }
    return 0;
}