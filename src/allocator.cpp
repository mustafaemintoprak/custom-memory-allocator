#include <iostream>
#include <cstdint>
#include <cstddef>

constexpr size_t HEAP_SIZE   = 64 * 1024;
constexpr size_t ALIGNMENT   = alignof(std::max_align_t);
constexpr uint32_t MAGIC     = 0xC0FFEE01u;

struct Block {
    uint32_t magic;   // header sanity check
    size_t   size;    // payload size in bytes
    bool     free;
    Block*   next;
    Block*   prev;
};

alignas(Block) static uint8_t heap[HEAP_SIZE];
static Block* head = nullptr;

static bool in_heap(void* p) {
    auto addr = reinterpret_cast<uint8_t*>(p);
    return addr >= heap && addr < heap + HEAP_SIZE;
}

static size_t align_up(size_t n) {
    return (n + (ALIGNMENT - 1)) & ~(ALIGNMENT - 1);
}

static void* block_to_payload(Block* b) {
    return reinterpret_cast<void*>(
        reinterpret_cast<uint8_t*>(b) + sizeof(Block)
    );
}

static Block* payload_to_block(void* p) {
    return reinterpret_cast<Block*>(
        reinterpret_cast<uint8_t*>(p) - sizeof(Block)
    );
}

static bool are_adjacent(Block* a, Block* b) {
    return reinterpret_cast<uint8_t*>(a) + sizeof(Block) + a->size
        == reinterpret_cast<uint8_t*>(b);
}

void init_heap() {
    head = reinterpret_cast<Block*>(heap);

    head->magic = MAGIC;
    head->size  = HEAP_SIZE - sizeof(Block);
    head->free  = true;
    head->next  = nullptr;
    head->prev  = nullptr;
}

static Block* find_free_block(size_t size) {
    Block* current = head;
    while (current) {
        if (current->magic != MAGIC) {
            std::cerr << "find_free_block: heap corruption (bad magic)\n";
            return nullptr;
        }
        if (current->free && current->size >= size)
            return current;
        current = current->next;
    }
    return nullptr;
}

static void split_block(Block* block, size_t size) {
    // block is assumed large enough
    size_t remaining = block->size - size;

    // if we can’t fit a new header + at least one aligned chunk, don’t split
    if (remaining <= sizeof(Block) + ALIGNMENT)
        return;

    Block* new_block = reinterpret_cast<Block*>(
        reinterpret_cast<uint8_t*>(block) + sizeof(Block) + size
    );

    new_block->magic = MAGIC;
    new_block->size  = remaining - sizeof(Block);
    new_block->free  = true;
    new_block->next  = block->next;
    new_block->prev  = block;

    if (block->next)
        block->next->prev = new_block;

    block->next = new_block;
    block->size = size;
}

static void coalesce_with_next(Block* block) {
    Block* nxt = block->next;
    if (!nxt || !nxt->free) return;
    if (block->magic != MAGIC || nxt->magic != MAGIC) return;
    if (!are_adjacent(block, nxt)) return;

    block->size += sizeof(Block) + nxt->size;
    block->next = nxt->next;

    if (block->next)
        block->next->prev = block;
}

static Block* coalesce_with_prev(Block* block) {
    Block* prv = block->prev;
    if (!prv || !prv->free) return block;
    if (prv->magic != MAGIC || block->magic != MAGIC) return block;
    if (!are_adjacent(prv, block)) return block;

    prv->size += sizeof(Block) + block->size;
    prv->next = block->next;

    if (block->next)
        block->next->prev = prv;

    return prv;
}

void* my_malloc(size_t size) {
    if (size == 0) return nullptr;

    size = align_up(size);

    Block* block = find_free_block(size);
    if (!block) return nullptr;

    split_block(block, size);
    block->free = false;

    return block_to_payload(block);
}

void my_free(void* ptr) {
    if (!ptr) return;

    if (!in_heap(ptr)) {
        std::cerr << "my_free: pointer not in heap!\n";
        return;
    }

    Block* block = payload_to_block(ptr);

    if (!in_heap(block)) {
        std::cerr << "my_free: invalid header location!\n";
        return;
    }

    if (block->magic != MAGIC) {
        std::cerr << "my_free: corrupted header (bad magic)!\n";
        return;
    }

    if (block->free) {
        std::cerr << "my_free: double free detected!\n";
        return;
    }

    block->free = true;

    // coalesce (order matters)
    coalesce_with_next(block);
    block = coalesce_with_prev(block);
    coalesce_with_next(block);
}

static void dump_heap() {
    std::cout << "---- HEAP DUMP ----\n";
    Block* cur = head;
    int i = 0;
    while (cur) {
        std::cout << "[" << i++ << "] "
                  << "addr=" << (void*)cur
                  << " size=" << cur->size
                  << " free=" << cur->free
                  << " next=" << (void*)cur->next
                  << " prev=" << (void*)cur->prev
                  << " magic=" << std::hex << cur->magic << std::dec
                  << "\n";
        cur = cur->next;
    }
}

int main() {
    init_heap();
    dump_heap();

    void* p1 = my_malloc(24);
    std::cout << "p1=" << p1 << "\n";
    dump_heap();

    void* p2 = my_malloc(100);
    std::cout << "p2=" << p2 << "\n";
    dump_heap();

    void* p3 = my_malloc(1);
    std::cout << "p3=" << p3 << "\n";
    dump_heap();

    std::cout << "\n--- FREE p2 ---\n";
    my_free(p2);
    dump_heap();

    std::cout << "\n--- FREE p1 ---\n";
    my_free(p1);
    dump_heap();

    std::cout << "\n--- FREE p3 ---\n";
    my_free(p3);
    dump_heap();

    std::cout << "\n--- ALLOC AGAIN 200 ---\n";
    void* p4 = my_malloc(200);
    std::cout << "p4=" << p4 << "\n";
    dump_heap();

    my_free(p4);
    std::cout << "\n--- AFTER FREE p4 ---\n";
    dump_heap();

    return 0;
}
