#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <vector>

// Record stored in data file
// Format: key[64] | value[4] | next[4] | deleted[1]
// Total: 73 bytes
struct Record {
    char key[64];
    int value;
    int next;      // next record offset in chain (-1 = end)
    char deleted;  // 0 = active, 1 = deleted
} __attribute__((packed));

constexpr int RECORD_SIZE = 73;
constexpr int HASH_BUCKETS = 65521;
constexpr int HASH_OFFSET_SIZE = 4;

static FILE* data_file = nullptr;
static FILE* index_file = nullptr;

// In-memory hash table heads (262 KB, required for every operation)
static int* hash_heads = nullptr;

static void ensure_files_open() {
    if (data_file) return;

    data_file = fopen("data.bin", "rb+");
    index_file = fopen("index.bin", "rb+");

    if (!data_file || !index_file) {
        if (data_file) { fclose(data_file); data_file = nullptr; }
        if (index_file) { fclose(index_file); index_file = nullptr; }

        data_file = fopen("data.bin", "wb+");
        index_file = fopen("index.bin", "wb+");

        hash_heads = new int[HASH_BUCKETS]();
        for (int i = 0; i < HASH_BUCKETS; i++) {
            hash_heads[i] = -1;
        }
        fwrite(hash_heads, HASH_OFFSET_SIZE, HASH_BUCKETS, index_file);
        fflush(index_file);
    } else {
        hash_heads = new int[HASH_BUCKETS];
        fread(hash_heads, HASH_OFFSET_SIZE, HASH_BUCKETS, index_file);
    }
}

static unsigned int hash_key(const char* key) {
    unsigned int h = 0;
    while (*key) {
        h = h * 131 + (unsigned char)(*key);
        key++;
    }
    return h % HASH_BUCKETS;
}

// Write a single hash bucket head to the index file
static void write_hash_head(int bucket) {
    fseek(index_file, bucket * HASH_OFFSET_SIZE, SEEK_SET);
    fwrite(&hash_heads[bucket], HASH_OFFSET_SIZE, 1, index_file);
    fflush(index_file);
}

static void op_insert(const char* key, int value) {
    ensure_files_open();

    unsigned int bucket = hash_key(key);
    int head = hash_heads[bucket];

    // Check for duplicate (key, value) pair
    int curr = head;
    while (curr != -1) {
        Record rec;
        fseek(data_file, curr, SEEK_SET);
        if (fread(&rec, RECORD_SIZE, 1, data_file) != 1) break;
        if (!rec.deleted && strcmp(rec.key, key) == 0 && rec.value == value) {
            return; // duplicate, do nothing
        }
        curr = rec.next;
    }

    // Append new record at end of file
    fseek(data_file, 0, SEEK_END);
    int offset = (int)ftell(data_file);

    Record rec;
    memset(&rec, 0, sizeof(rec));
    strncpy(rec.key, key, 63);
    rec.key[63] = '\0';
    rec.value = value;
    rec.next = head;
    rec.deleted = 0;

    fwrite(&rec, RECORD_SIZE, 1, data_file);
    fflush(data_file);

    // Update hash table head (in memory and on disk)
    hash_heads[bucket] = offset;
    write_hash_head(bucket);
}

static void op_delete(const char* key, int value) {
    ensure_files_open();

    unsigned int bucket = hash_key(key);
    int curr = hash_heads[bucket];

    while (curr != -1) {
        Record rec;
        fseek(data_file, curr, SEEK_SET);
        if (fread(&rec, RECORD_SIZE, 1, data_file) != 1) break;
        int next = rec.next;
        if (!rec.deleted && strcmp(rec.key, key) == 0 && rec.value == value) {
            rec.deleted = 1;
            fseek(data_file, curr, SEEK_SET);
            fwrite(&rec, RECORD_SIZE, 1, data_file);
            fflush(data_file);
            return;
        }
        curr = next;
    }
}

static void op_find(const char* key) {
    ensure_files_open();

    unsigned int bucket = hash_key(key);
    int curr = hash_heads[bucket];

    std::vector<int> values;

    while (curr != -1) {
        Record rec;
        fseek(data_file, curr, SEEK_SET);
        if (fread(&rec, RECORD_SIZE, 1, data_file) != 1) break;
        if (!rec.deleted && strcmp(rec.key, key) == 0) {
            values.push_back(rec.value);
        }
        curr = rec.next;
    }

    if (values.empty()) {
        fputs("null\n", stdout);
    } else {
        std::sort(values.begin(), values.end());
        for (size_t i = 0; i < values.size(); i++) {
            if (i > 0) fputc(' ', stdout);
            fprintf(stdout, "%d", values[i]);
        }
        fputc('\n', stdout);
    }
}

static void cleanup() {
    if (hash_heads) {
        // Flush entire hash table to index file
        if (index_file) {
            fseek(index_file, 0, SEEK_SET);
            fwrite(hash_heads, HASH_OFFSET_SIZE, HASH_BUCKETS, index_file);
            fflush(index_file);
        }
        delete[] hash_heads;
        hash_heads = nullptr;
    }
    if (data_file) { fclose(data_file); data_file = nullptr; }
    if (index_file) { fclose(index_file); index_file = nullptr; }
}

int main() {
    atexit(cleanup);

    int n;
    scanf("%d", &n);

    char cmd[16];
    char key[128];
    int value;

    for (int i = 0; i < n; i++) {
        scanf("%s", cmd);
        if (cmd[0] == 'i') {
            scanf("%s %d", key, &value);
            op_insert(key, value);
        } else if (cmd[0] == 'd') {
            scanf("%s %d", key, &value);
            op_delete(key, value);
        } else if (cmd[0] == 'f') {
            scanf("%s", key);
            op_find(key);
        }
    }

    return 0;
}
