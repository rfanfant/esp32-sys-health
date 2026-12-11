// PC test: the heap figures of sysHealthSample() belong to ONE moment, even when
// another task takes or frees memory between any two heap calls.
// Run: powershell -ExecutionPolicy Bypass -File test\host\run.ps1
//
// Up to v1.0.1 free heap and largest block were two calls. Memory changing in
// between made the fragmentation wrong, up or down, and up to v1.0.0 it could
// read 100 % on a healthy heap (seen on a unit, 2026-12-10). This test fails on
// both; run.ps1 -Ref v1.0.0 shows it.
//
// What it cannot show: that one heap_caps_get_info() call is itself undisturbed
// on the chip. ESP-IDF holds each heap's lock while it fills in that heap.
#include <sys_health.h>

// ---- The fake heap ---------------------------------------------------------
// A state is what the heap really looks like at one moment. Every heap call
// answers from the current state; then "another task" runs, and the next call
// finds the next state.
struct HeapState { uint32_t freeB, largest; };

static const int MAX_STATES = 8;          // more than sysHealthSample() makes calls
static HeapState g_states[MAX_STATES];
static int       g_now;

static HeapState nextState() {
    HeapState s = g_states[g_now];
    if (g_now < MAX_STATES - 1) g_now++;
    return s;
}
size_t heap_caps_get_free_size(uint32_t)          { return nextState().freeB; }
size_t heap_caps_get_largest_free_block(uint32_t) { return nextState().largest; }
size_t heap_caps_get_minimum_free_size(uint32_t)  { nextState(); return 80000; }
void heap_caps_get_info(multi_heap_info_t* info, uint32_t) {
    HeapState s = nextState();
    memset(info, 0, sizeof(*info));
    info->total_free_bytes   = s.freeB;
    info->largest_free_block = s.largest;
    info->minimum_free_bytes = 80000;
}

// ---- The test --------------------------------------------------------------
static int g_checks = 0, g_fail = 0;
static const int SHOW = 5;                // print the first few failures only

static uint8_t trueFrag(const HeapState& s) {
    return (uint8_t)(100 - (uint32_t)((uint64_t)s.largest * 100 / s.freeB));
}

static void checkSample(const char* name) {
    g_now = 0;
    _syshFragWorst = 0;
    SysHealthSample s;
    sysHealthSample(s);
    g_checks++;
    for (int i = 0; i < MAX_STATES; i++) {
        const HeapState& t = g_states[i];
        if (s.freeHeap == t.freeB && s.largestBlock == t.largest &&
            s.fragNow == trueFrag(t) && s.fragWorst == trueFrag(t)) return;
    }
    if (++g_fail <= SHOW)
        printf("FAIL %s: free %lu, largest %lu, frag %u%%, worst %u%%: no moment had these\n", name,
               (unsigned long)s.freeHeap, (unsigned long)s.largestBlock, s.fragNow, s.fragWorst);
}

static void fill(int from, HeapState s) { for (int i = from; i < MAX_STATES; i++) g_states[i] = s; }

static uint32_t rnd() { static uint32_t x = 20261211; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }

int main() {
    const HeapState quiet = { 141520, 126964 };   // a unit's own figures
    const HeapState busy  = { 100560,  86004 };   // 40 KB in use by a secure connection
    const HeapState holed = {  98000,  52000 };   // the same, landed in the middle of the big block

    // No other task: the plain arithmetic.
    fill(0, quiet); checkSample("nothing changes");
    fill(0, holed); checkSample("nothing changes, holed");

    // The change lands after the 1st, 2nd or 3rd heap call.
    for (int k = 1; k <= 3; k++) {
        fill(0, busy);  fill(k, quiet); checkSample("another task frees 40 KB (the false 100%)");
        fill(0, quiet); fill(k, busy);  checkSample("another task takes 40 KB");
        fill(0, quiet); fill(k, holed); checkSample("another task takes 40 KB mid-block");
        fill(0, holed); fill(k, quiet); checkSample("another task frees 40 KB mid-block");
    }

    // The heap different at every call, at random.
    for (int n = 0; n < 20000; n++) {
        for (int i = 0; i < MAX_STATES; i++) {
            g_states[i].freeB   = 30000 + rnd() % 130000;
            g_states[i].largest = 1000 + rnd() % (g_states[i].freeB - 1000);
        }
        checkSample("random");
    }

    // A heap that really is in pieces must still say so.
    fill(0, HeapState{ 100000, 500 }); checkSample("truly shattered");

    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
