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
//
// v1.0.3, second part: the worst-since-boot figure never goes down. Two tasks
// sample; one is switched out between "my figure is higher than the worst" and
// storing it, and the other stores a higher figure in that gap. Up to v1.0.2
// the first task then wrote its lower figure over it. The header marks that
// gap with SYSH_TEST_SWITCH(); here it lets the other task run, unless a
// critical section is open, as on the chip. Headers before v1.0.3 have no such
// mark, so this part cannot fail on them; to see it fail, take the two
// critical-section lines out of _syshRaiseWorst().
static void otherTaskWantsToRun();
#define SYSH_TEST_SWITCH() otherTaskWantsToRun()
#include <sys_health.h>
int g_fakeCritDepth = 0;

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

// ---- The other task, for the worst-since-boot part --------------------------
static bool    g_otherArmed = false;
static uint8_t g_otherFrag  = 0;
static void otherTaskRuns() {
    g_otherArmed = false;
    if (g_otherFrag > _syshFragWorst) _syshFragWorst = g_otherFrag;   // its whole sample, in one go
}
static void otherTaskWantsToRun() {
    if (!g_otherArmed || g_fakeCritDepth > 0) return;   // a critical section keeps it out
    otherTaskRuns();
}

// This task samples a heap whose fragmentation is 'mine'; the other task has
// one of 'other' ready. Whatever the order, the worst afterwards is the
// highest of the three.
static void checkWorst(uint8_t before, uint8_t mine, uint8_t other) {
    g_now = 0;
    for (int i = 0; i < MAX_STATES; i++) g_states[i] = HeapState{ 100000, (uint32_t)(100 - mine) * 1000 };
    _syshFragWorst = before;
    g_otherArmed = true;
    g_otherFrag  = other;
    SysHealthSample s;
    sysHealthSample(s);
    if (g_otherArmed) otherTaskRuns();      // it was kept out: it runs when the lock is released
    uint8_t want = before;
    if (mine  > want) want = mine;
    if (other > want) want = other;
    g_checks++;
    if (_syshFragWorst != want || s.fragNow != mine || s.fragWorst < mine || g_fakeCritDepth != 0) {
        if (++g_fail <= SHOW)
            printf("FAIL worst: before %u%%, this task %u%%, other task %u%%: worst is %u%%, should be %u%% (depth %d)\n",
                   before, mine, other, _syshFragWorst, want, g_fakeCritDepth);
    }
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

    // The worst-since-boot figure never goes down (v1.0.3).
    checkWorst(13, 40, 41);                 // the case of the bug: 41 stored in the gap, then 40 over it
    checkWorst(13, 40, 12);
    checkWorst(41, 40, 39);
    checkWorst(0, 0, 0);
    checkWorst(0, 100, 100);
    for (int n = 0; n < 5000; n++) checkWorst(rnd() % 101, rnd() % 101, rnd() % 101);

    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
