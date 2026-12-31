#include <port/PortInterrupt.h>

#include <revolution/OS.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <process.h>

// Threads, mutexes, messages, alarms and interrupts of the Wii SDK.
//
// The Wii has one core, and a thread runs until a more important one is ready.
// The game depends on that: threads share data without a lock, or only disable
// interrupts. So every OSThread has a thread of Windows, but only one of them
// runs at a time, and all others wait for their event.
//
// While a thread waits for the graphics card, a thread of the port keeps its place, so
// that alarms still come in time. See PortInterruptWait.
//
// Difference from the Wii: threads change only inside of the functions below.
// Alarms and other interrupts also run only there, or while all threads wait. A
// loop that waits for an interrupt has to call OSYieldThread.
//
// Only the running thread uses the variables here, so they need no lock. The
// list of posted interrupts is the exception. Nothing here may use operator new,
// because the game replaces it.

int gPortSpeed = 1;

namespace {

// What Windows needs for an OSThread. Not part of it, because the game frees the
// OSThread right after it cancels the thread.
struct Host {
    Host* pNext;
    OSThread* pThread;
    HANDLE event;
    OSThreadFunc pFunc;
    void* pArg;
    bool cancelled;
};

// An interrupt that waits, from PortInterruptPost
struct Post {
    Post* pNext;
    PortInterruptFunc pFunc;
    void* pArg;
};

const s32 MAIN_PRIORITY = 16;
// The stacks of the game are too small for libraries of the PC
const u32 STACK_SIZE_MIN = 1024 * 1024;

thread_local Host* tpSelf;

bool sInitialized;
Host sMainHost;
OSThread sMainThread;

Host* spHosts;
OSThread* spCurrent; // NULL while all threads wait
OSThreadQueue sReadyQueue;
OSSwitchThreadCallback spSwitchCallback;
s32 sSchedulerLock;

bool sInterruptsEnabled = true;
bool sInHandler;
OSContext sHandlerContext;
OSAlarmQueue sAlarms;
HANDLE sAlarmTimer;

SRWLOCK sPostLock = SRWLOCK_INIT;
Post* spFirstPost;
Post* spLastPost;
HANDLE sPostEvent;
std::atomic<bool> sHasPost;

// Keeps the place of the thread that is in PortInterruptWait
OSThread sKeeper;
OSThreadQueue sKeeperQueue;
u32 sKeeperStack[4]; // Only for the mark at its end
OSThread* spOutside;
OSThreadQueue sOutsideQueue;

// An error in the use of the functions. The Wii would hang or crash
void Fail(const char* pMsg) {
    std::fprintf(stderr, "PortThread: %s\n", pMsg);
    std::abort();
}

// Lets one thread go on, and then closes again
HANDLE MakeEvent() {
    HANDLE event = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (event == NULL) {
        Fail("cannot create an event");
    }
    return event;
}

/**
 * Every function of the SDK here starts with this. The first call comes from the
 * main thread.
 */
void Enter() {
    if (tpSelf != NULL) {
        return;
    }

    if (sInitialized) {
        Fail("a thread that is not from the game called the OS, "
             "use PortInterruptPost");
    }
    sInitialized = true;

    ULONG_PTR stackLow, stackHigh;
    GetCurrentThreadStackLimits(&stackLow, &stackHigh);

    sMainThread.state = OS_THREAD_STATE_RUNNING;
    sMainThread.flags = OS_THREAD_DETACHED;
    sMainThread.priority = MAIN_PRIORITY;
    sMainThread.base = MAIN_PRIORITY;
    sMainThread.stackBegin = reinterpret_cast<u32*>(stackHigh);
    sMainThread.stackEnd = reinterpret_cast<u32*>(stackLow);

    sMainHost.pThread = &sMainThread;
    sMainHost.event = MakeEvent();
    spHosts = &sMainHost;
    tpSelf = &sMainHost;
    spCurrent = &sMainThread;

    // The normal timer is late by up to 16 ms. Old versions of Windows have no
    // other one.
    sAlarmTimer = CreateWaitableTimerExW(
        NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (sAlarmTimer == NULL) {
        sAlarmTimer = CreateWaitableTimerExW(NULL, NULL, 0, TIMER_ALL_ACCESS);
    }
    if (sAlarmTimer == NULL) {
        Fail("cannot create a timer");
    }

    AcquireSRWLockExclusive(&sPostLock);
    sPostEvent = MakeEvent();
    ReleaseSRWLockExclusive(&sPostLock);
}

/******************************************************************************
 * Queues
 ******************************************************************************/

// Behind all threads with the same priority
void Enqueue(OSThreadQueue* pQueue, OSThread* pThread) {
    OSThread* pPrev = pQueue->tail;
    while (pPrev != NULL && pPrev->priority > pThread->priority) {
        pPrev = pPrev->prev;
    }

    OSThread* pNext = pPrev != NULL ? pPrev->next : pQueue->head;

    pThread->queue = pQueue;
    pThread->prev = pPrev;
    pThread->next = pNext;
    (pPrev != NULL ? pPrev->next : pQueue->head) = pThread;
    (pNext != NULL ? pNext->prev : pQueue->tail) = pThread;
}

// Takes a thread out of the queue where it waits, if there is one
void Dequeue(OSThread* pThread) {
    OSThreadQueue* pQueue = pThread->queue;
    if (pQueue == NULL) {
        return;
    }

    OSThread* pPrev = pThread->prev;
    OSThread* pNext = pThread->next;

    (pPrev != NULL ? pPrev->next : pQueue->head) = pNext;
    (pNext != NULL ? pNext->prev : pQueue->tail) = pPrev;
    pThread->queue = NULL;
    pThread->prev = NULL;
    pThread->next = NULL;
}

// The thread can run now, but does not yet. See SelectThread
void MakeReady(OSThread* pThread) {
    pThread->state = OS_THREAD_STATE_READY;
    if (pThread->suspend <= 0) {
        Enqueue(&sReadyQueue, pThread);
    }
}

// The caller then has to call Reschedule
void WakeAll(OSThreadQueue* pQueue) {
    while (pQueue->head != NULL) {
        OSThread* pThread = pQueue->head;
        Dequeue(pThread);
        MakeReady(pThread);
    }
}

/**
 * A thread that holds a mutex is as important as the threads that wait for it
 */
void UpdatePriority(OSThread* pThread) {
    while (pThread != NULL) {
        s32 priority = pThread->base;
        for (OSMutex* pIt = pThread->mutexQueue.head; pIt != NULL;
             pIt = pIt->next) {

            if (pIt->queue.head != NULL &&
                pIt->queue.head->priority < priority) {
                priority = pIt->queue.head->priority;
            }
        }

        if (priority == pThread->priority) {
            return;
        }
        pThread->priority = priority;

        OSThreadQueue* pQueue = pThread->queue;
        if (pQueue != NULL) {
            Dequeue(pThread);
            Enqueue(pQueue, pThread);
        }

        pThread = pThread->mutex != NULL ? pThread->mutex->thread : NULL;
    }
}

/******************************************************************************
 * Interrupts
 ******************************************************************************/

// Does nothing if the alarm is not set
void RemoveAlarm(OSAlarm* pAlarm) {
    // An alarm that was never created can hold anything, so look for it
    OSAlarm* pIt = sAlarms.head;
    while (pIt != NULL && pIt != pAlarm) {
        pIt = pIt->next;
    }
    if (pIt == NULL) {
        return;
    }

    (pIt->prev != NULL ? pIt->prev->next : sAlarms.head) = pIt->next;
    (pIt->next != NULL ? pIt->next->prev : sAlarms.tail) = pIt->prev;
    pIt->prev = NULL;
    pIt->next = NULL;
}

// The list has the next alarm first. Alarms of the same time keep their order
void InsertAlarm(OSAlarm* pAlarm) {
    OSAlarm* pPrev = sAlarms.tail;
    while (pPrev != NULL && pPrev->fire > pAlarm->fire) {
        pPrev = pPrev->prev;
    }

    OSAlarm* pNext = pPrev != NULL ? pPrev->next : sAlarms.head;

    pAlarm->prev = pPrev;
    pAlarm->next = pNext;
    (pPrev != NULL ? pPrev->next : sAlarms.head) = pAlarm;
    (pNext != NULL ? pNext->prev : sAlarms.tail) = pAlarm;
}

// The next time of the period. Times that already passed are left out.
void InsertPeriodicAlarm(OSAlarm* pAlarm, OSTime now) {
    pAlarm->fire = pAlarm->start;
    if (pAlarm->fire <= now) {
        pAlarm->fire +=
            ((now - pAlarm->start) / pAlarm->period + 1) * pAlarm->period;
    }
    InsertAlarm(pAlarm);
}

// Whether an interrupt or an alarm waits
bool IsInterruptDue() {
    return sHasPost.load() ||
           (sAlarms.head != NULL && sAlarms.head->fire <= OSGetTime());
}

// NULL if there is none
Post* PopPost() {
    AcquireSRWLockExclusive(&sPostLock);
    Post* pPost = spFirstPost;
    if (pPost != NULL) {
        spFirstPost = pPost->pNext;
    }
    if (spFirstPost == NULL) {
        spLastPost = NULL;
        sHasPost.store(false);
    }
    ReleaseSRWLockExclusive(&sPostLock);
    return pPost;
}

// First the posted interrupts, then the alarms that are due. No thread of the
// game runs in the meantime
void RunInterrupts() {
    const bool enabled = sInterruptsEnabled;
    sInterruptsEnabled = false;
    sInHandler = true;

    while (Post* pPost = PopPost()) {
        pPost->pFunc(pPost->pArg);
        std::free(pPost);
    }

    if (sAlarms.head != NULL) {
        const OSTime now = OSGetTime();

        while (sAlarms.head != NULL && sAlarms.head->fire <= now) {
            OSAlarm* pAlarm = sAlarms.head;
            const OSAlarmHandler pHandler = pAlarm->handler;

            RemoveAlarm(pAlarm);
            if (pAlarm->period > 0) {
                InsertPeriodicAlarm(pAlarm, now);
            } else {
                pAlarm->handler = NULL;
            }

            if (pHandler != NULL) {
                pHandler(pAlarm, &sHandlerContext);
            }
        }
    }

    sInHandler = false;
    sInterruptsEnabled = enabled;
}

// Nothing to do until the next interrupt
void WaitForInterrupt() {
    HANDLE handles[] = {sPostEvent, sAlarmTimer};
    DWORD num = 1;

    if (sAlarms.head != NULL) {
        const s64 ticks = sAlarms.head->fire - OSGetTime();
        if (ticks <= 0) {
            return;
        }

        // Windows counts in steps of 100 ns. Negative means from now on.
        const s64 perSecond = OS_TIME_SPEED;
        const s64 seconds = ticks / perSecond;
        LARGE_INTEGER due;
        due.QuadPart = -((seconds * 10000000 +
                          (ticks % perSecond) * 10000000 / perSecond) /
                             gPortSpeed +
                         1);

        if (!SetWaitableTimer(sAlarmTimer, &due, 0, NULL, NULL, FALSE)) {
            Fail("cannot set the timer");
        }
        num = 2;
    }

    if (WaitForMultipleObjects(num, handles, FALSE, INFINITE) == WAIT_FAILED) {
        Fail("cannot wait for an interrupt");
    }
}

/******************************************************************************
 * Scheduler
 ******************************************************************************/

// The thread of Windows for a thread of the game
Host* FindHost(const OSThread* pThread) {
    for (Host* pIt = spHosts; pIt != NULL; pIt = pIt->pNext) {
        if (pIt->pThread == pThread) {
            return pIt;
        }
    }
    Fail("unknown thread");
    return NULL;
}

// Takes it out of the list. FreeHost then frees it
void UnlinkHost(Host* pHost) {
    Host** ppIt = &spHosts;
    while (*ppIt != pHost) {
        ppIt = &(*ppIt)->pNext;
    }
    *ppIt = pHost->pNext;
}

void FreeHost(Host* pHost) {
    CloseHandle(pHost->event);
    std::free(pHost);
}

// Stops this thread of Windows until the scheduler chooses it. Does not return
// if the thread was cancelled
void WaitForTurn(Host* pSelf) {
    if (WaitForSingleObject(pSelf->event, INFINITE) != WAIT_OBJECT_0) {
        Fail("cannot wait for a turn");
    }
    if (pSelf->cancelled) {
        // Like on the Wii, nothing on the stack is destroyed
        FreeHost(pSelf);
        _endthreadex(0);
    }
}

// Tells the game about the change too, as the Wii does
void SetCurrent(OSThread* pThread) {
    if (spSwitchCallback != NULL) {
        spSwitchCallback(spCurrent, pThread);
    }
    spCurrent = pThread;
}

/**
 * Lets the most important thread run. The state of the calling thread says
 * whether it can go on. Returns when it is the turn of the calling thread, or at
 * once if that thread has ended.
 */
void SelectThread() {
    OSThread* pSelf = spCurrent;

    if (sReadyQueue.head == NULL) {
        SetCurrent(NULL);
        while (sReadyQueue.head == NULL) {
            if (IsInterruptDue()) {
                RunInterrupts();
            } else {
                WaitForInterrupt();
            }
        }
    }

    OSThread* pNext = sReadyQueue.head;
    Dequeue(pNext);
    pNext->state = OS_THREAD_STATE_RUNNING;
    if (pNext != spCurrent) {
        SetCurrent(pNext);
    }
    if (pNext == pSelf) {
        return;
    }

    Host* pHost = tpSelf;
    Host* pNextHost = FindHost(pNext);
    const bool enabled = sInterruptsEnabled;

    // The other thread runs from here on
    if (pSelf->state == OS_THREAD_STATE_MORIBUND ||
        pSelf->state == OS_THREAD_STATE_EXITED) {
        UnlinkHost(pHost);
        SetEvent(pNextHost->event);
        return;
    }
    SetEvent(pNextHost->event);
    WaitForTurn(pHost);
    sInterruptsEnabled = enabled;
}

// Changes the thread if a more important one is ready
void Reschedule() {
    if (sInHandler || sSchedulerLock > 0 || sReadyQueue.head == NULL ||
        sReadyQueue.head->priority >= spCurrent->priority) {
        return;
    }

    MakeReady(spCurrent);
    SelectThread();
}

// Puts the running thread into a queue, and lets another one run. Returns when
// somebody woke it and it is its turn
void SleepOn(OSThreadQueue* pQueue) {
    if (sInHandler) {
        Fail("an interrupt cannot wait");
    }

    spCurrent->state = OS_THREAD_STATE_SLEEPING;
    Enqueue(pQueue, spCurrent);
    if (spCurrent->mutex != NULL) {
        UpdatePriority(spCurrent->mutex->thread);
    }
    SelectThread();
}

// Runs what came while they were off
void EnableInterrupts() {
    sInterruptsEnabled = true;
    if (!sInHandler && IsInterruptDue()) {
        RunInterrupts();
        Reschedule();
    }
}

/**
 * Functions of the SDK disable interrupts until they return
 */
class Lock {
public:
    Lock() {
        Enter();
        mEnabled = sInterruptsEnabled;
        sInterruptsEnabled = false;
    }
    ~Lock() {
        if (mEnabled) {
            EnableInterrupts();
        }
    }

private:
    bool mEnabled;
};

/**
 * Takes a thread out of everything that knows it
 */
void EndThread(OSThread* pThread) {
    Dequeue(pThread);

    if (pThread->mutex != NULL) {
        UpdatePriority(pThread->mutex->thread);
        pThread->mutex = NULL;
    }

    while (pThread->mutexQueue.head != NULL) {
        OSMutex* pMutex = pThread->mutexQueue.head;
        pThread->mutexQueue.head = pMutex->next;
        pMutex->thread = NULL;
        pMutex->lock = 0;
        WakeAll(&pMutex->queue);
    }
    pThread->mutexQueue.tail = NULL;

    // Someone still has to ask for the result of a thread that is not detached
    pThread->state = pThread->flags & OS_THREAD_DETACHED
                         ? OS_THREAD_STATE_EXITED
                         : OS_THREAD_STATE_MORIBUND;
    WakeAll(&pThread->joinQueue);
}

/******************************************************************************
 * Waiting for something outside
 ******************************************************************************/
void ComeBack(void*) {
    spOutside = NULL;
    WakeAll(&sOutsideQueue);
}

// The thread that takes the place of one that waits in PortInterruptWait. It
// runs the interrupts, and less important threads stay stopped
void* KeeperMain(void*) {
    sInterruptsEnabled = false;
    for (;;) {
        if (spOutside == NULL) {
            SleepOn(&sKeeperQueue);
        } else if (IsInterruptDue()) {
            // The interrupt sees the thread that it would have interrupted. It can
            // own a mutex, for example
            spCurrent = spOutside;
            RunInterrupts();
            spCurrent = &sKeeper;
            Reschedule();
        } else {
            WaitForInterrupt();
        }
    }
}

// Each thread of Windows starts here, waits for its first turn, and then runs
// the function of the game
unsigned __stdcall ThreadMain(void* pArg) {
    Host* pSelf = static_cast<Host*>(pArg);
    tpSelf = pSelf;
    WaitForTurn(pSelf);

    sInterruptsEnabled = true;
    void* pResult = pSelf->pFunc(pSelf->pArg);

    sInterruptsEnabled = false;
    OSThread* pThread = pSelf->pThread;
    pThread->val = pResult;
    EndThread(pThread);
    SelectThread();

    FreeHost(pSelf);
    return 0;
}

} // namespace

void PortInterruptPost(PortInterruptFunc pFunc, void* pArg) {
    Post* pPost = static_cast<Post*>(std::calloc(1, sizeof(Post)));
    if (pPost == NULL) {
        Fail("out of memory");
    }
    pPost->pFunc = pFunc;
    pPost->pArg = pArg;

    AcquireSRWLockExclusive(&sPostLock);
    (spLastPost != NULL ? spLastPost->pNext : spFirstPost) = pPost;
    spLastPost = pPost;
    sHasPost.store(true);
    if (sPostEvent != NULL) {
        SetEvent(sPostEvent);
    }
    ReleaseSRWLockExclusive(&sPostLock);
}

void PortInterruptWait(PortInterruptFunc pFunc, void* pArg) {
    Enter();
    if (!sInterruptsEnabled || sInHandler || sSchedulerLock > 0 ||
        spOutside != NULL) {
        pFunc(pArg);
        return;
    }

    if (sKeeper.state == 0 &&
        !OSCreateThread(&sKeeper, KeeperMain, NULL,
                        sKeeperStack + ARRAY_SIZE(sKeeperStack),
                        sizeof(sKeeperStack), OS_PRIORITY_MAX,
                        OS_THREAD_DETACHED)) {
        Fail("cannot create a thread");
    }

    sInterruptsEnabled = false;
    Host* pSelf = tpSelf;
    spOutside = spCurrent;
    spOutside->state = OS_THREAD_STATE_SLEEPING;
    Enqueue(&sOutsideQueue, spOutside);

    // Less important threads have to wait, as if this one was still running
    sKeeper.priority = spOutside->priority;
    sKeeper.base = spOutside->priority;
    sKeeper.suspend = 0;
    sKeeper.state = OS_THREAD_STATE_RUNNING;
    Dequeue(&sKeeper);
    Host* pKeeper = FindHost(&sKeeper);
    SetCurrent(&sKeeper);
    SetEvent(pKeeper->event);

    // From here on, the variables above belong to other threads
    pFunc(pArg);

    PortInterruptPost(ComeBack, NULL);
    WaitForTurn(pSelf);
    EnableInterrupts();
}

/******************************************************************************
 * OSInterrupt
 ******************************************************************************/

// Interrupts run only inside of these functions, so this is just a flag
BOOL OSDisableInterrupts(void) {
    Enter();
    const BOOL enabled = sInterruptsEnabled;
    sInterruptsEnabled = false;
    return enabled;
}

BOOL OSEnableInterrupts(void) {
    return OSRestoreInterrupts(TRUE);
}

BOOL OSRestoreInterrupts(BOOL status) {
    Enter();
    const BOOL enabled = sInterruptsEnabled;
    if (status) {
        EnableInterrupts();
    } else {
        sInterruptsEnabled = false;
    }
    return enabled;
}

/******************************************************************************
 * OSThread
 ******************************************************************************/

OSSwitchThreadCallback
OSSetSwitchThreadCallback(OSSwitchThreadCallback callback) {
    Lock lock;
    const OSSwitchThreadCallback pOld = spSwitchCallback;
    spSwitchCallback = callback;
    return pOld;
}

void OSInitThreadQueue(OSThreadQueue* queue) {
    queue->head = NULL;
    queue->tail = NULL;
}

OSThread* OSGetCurrentThread(void) {
    Enter();
    return spCurrent;
}

BOOL OSIsThreadTerminated(OSThread* thread) {
    return thread->state == OS_THREAD_STATE_EXITED ||
           thread->state == OS_THREAD_STATE_MORIBUND;
}

// These two count, and return the number before the call
s32 OSDisableScheduler(void) {
    Lock lock;
    return sSchedulerLock++;
}

s32 OSEnableScheduler(void) {
    Lock lock;
    return sSchedulerLock--;
}

// Lets threads with the same priority run. Interrupts come here too, so a loop
// that waits for one has to call this
void OSYieldThread(void) {
    Lock lock;
    if (sInHandler || sSchedulerLock > 0) {
        return;
    }
    MakeReady(spCurrent);
    SelectThread();
}

BOOL OSCreateThread(OSThread* thread, OSThreadFunc func, void* funcArg,
                    void* stackBegin, u32 stackSize, s32 prio, u16 flags) {
    Lock lock;

    if (prio < OS_PRIORITY_MIN || prio > OS_PRIORITY_MAX) {
        return FALSE;
    }

    Host* pHost = static_cast<Host*>(std::calloc(1, sizeof(Host)));
    if (pHost == NULL) {
        Fail("out of memory");
    }
    pHost->pThread = thread;
    pHost->event = MakeEvent();
    pHost->pFunc = func;
    pHost->pArg = funcArg;

    const uintptr_t handle = _beginthreadex(
        NULL, stackSize > STACK_SIZE_MIN ? stackSize : STACK_SIZE_MIN,
        ThreadMain, pHost, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (handle == 0) {
        FreeHost(pHost);
        return FALSE;
    }
    CloseHandle(reinterpret_cast<HANDLE>(handle));

    pHost->pNext = spHosts;
    spHosts = pHost;

    *thread = OSThread();
    thread->state = OS_THREAD_STATE_READY;
    thread->flags = flags & OS_THREAD_DETACHED;
    thread->suspend = 1;
    thread->priority = prio;
    thread->base = prio;
    // The game only looks at the size. The thread runs on a stack of Windows.
    thread->stackBegin = static_cast<u32*>(stackBegin);
    thread->stackEnd =
        reinterpret_cast<u32*>(static_cast<u8*>(stackBegin) - stackSize);
    *thread->stackEnd = OS_THREAD_STACK_MAGIC;
    return TRUE;
}

// The thread of Windows ends the next time it would get its turn
void OSCancelThread(OSThread* thread) {
    Lock lock;

    if (OSIsThreadTerminated(thread)) {
        return;
    }
    if (thread == &sMainThread) {
        Fail("the main thread cannot be cancelled");
    }

    EndThread(thread);

    if (thread == spCurrent) {
        if (sInHandler) {
            Fail("an interrupt cannot cancel the running thread");
        }
        SelectThread();
        FreeHost(tpSelf);
        _endthreadex(0);
    }

    Host* pHost = FindHost(thread);
    UnlinkHost(pHost);
    pHost->cancelled = true;
    SetEvent(pHost->event);

    Reschedule();
}

BOOL OSJoinThread(OSThread* thread, void* val) {
    Lock lock;

    if (!(thread->flags & OS_THREAD_DETACHED) &&
        thread->state != OS_THREAD_STATE_MORIBUND &&
        thread->state != OS_THREAD_STATE_EXITED &&
        thread->joinQueue.head == NULL) {

        SleepOn(&thread->joinQueue);
    }

    if (thread->state != OS_THREAD_STATE_MORIBUND) {
        return FALSE;
    }

    if (val != NULL) {
        *static_cast<void**>(val) = thread->val;
    }
    thread->state = OS_THREAD_STATE_EXITED;
    return TRUE;
}

void OSDetachThread(OSThread* thread) {
    Lock lock;

    thread->flags |= OS_THREAD_DETACHED;
    if (thread->state == OS_THREAD_STATE_MORIBUND) {
        thread->state = OS_THREAD_STATE_EXITED;
    }
    WakeAll(&thread->joinQueue);
    Reschedule();
}

// A new thread is stopped until this call. Returns the count before it
s32 OSResumeThread(OSThread* thread) {
    Lock lock;

    const s32 suspend = thread->suspend;
    if (suspend > 0) {
        thread->suspend--;
        if (thread->suspend == 0 && thread->state == OS_THREAD_STATE_READY) {
            MakeReady(thread);
            Reschedule();
        }
    }
    return suspend;
}

void OSSleepThread(OSThreadQueue* queue) {
    Lock lock;
    SleepOn(queue);
}

void OSWakeupThread(OSThreadQueue* queue) {
    Lock lock;
    WakeAll(queue);
    Reschedule();
}

// A small number is more important
BOOL OSSetThreadPriority(OSThread* thread, s32 prio) {
    Lock lock;

    if (prio < OS_PRIORITY_MIN || prio > OS_PRIORITY_MAX) {
        return FALSE;
    }

    thread->base = prio;
    UpdatePriority(thread);
    Reschedule();
    return TRUE;
}

/******************************************************************************
 * OSMutex
 ******************************************************************************/

void OSInitMutex(OSMutex* mutex) {
    OSInitThreadQueue(&mutex->queue);
    mutex->thread = NULL;
    mutex->lock = 0;
}

// The owner gets the priority of the most important thread that waits for it
void OSLockMutex(OSMutex* mutex) {
    Lock lock;
    OSThread* pThread = spCurrent;

    // An interrupt while all threads wait. Nothing can run until it ends.
    if (pThread == NULL && mutex->thread == NULL) {
        return;
    }

    while (mutex->thread != NULL && mutex->thread != pThread) {
        if (sInHandler) {
            Fail("an interrupt cannot wait for a mutex");
        }
        pThread->mutex = mutex;
        SleepOn(&mutex->queue);
        pThread->mutex = NULL;
    }

    if (mutex->lock++ > 0) {
        return;
    }

    mutex->thread = pThread;
    mutex->next = NULL;
    mutex->prev = pThread->mutexQueue.tail;
    (mutex->prev != NULL ? mutex->prev->next : pThread->mutexQueue.head) =
        mutex;
    pThread->mutexQueue.tail = mutex;
}

void OSUnlockMutex(OSMutex* mutex) {
    Lock lock;
    OSThread* pThread = spCurrent;

    if (pThread == NULL || mutex->thread != pThread || --mutex->lock > 0) {
        return;
    }

    OSMutexQueue& rQueue = pThread->mutexQueue;
    (mutex->prev != NULL ? mutex->prev->next : rQueue.head) = mutex->next;
    (mutex->next != NULL ? mutex->next->prev : rQueue.tail) = mutex->prev;

    mutex->thread = NULL;
    UpdatePriority(pThread);
    WakeAll(&mutex->queue);
    Reschedule();
}

/******************************************************************************
 * OSMessage
 ******************************************************************************/

void OSInitMessageQueue(OSMessageQueue* queue, OSMessage* buffer,
                        s32 capacity) {
    OSInitThreadQueue(&queue->sendQueue);
    OSInitThreadQueue(&queue->recvQueue);
    queue->buffer = buffer;
    queue->capacity = capacity;
    queue->front = 0;
    queue->size = 0;
}

// Returns whether the queue has room
static bool WaitForRoom(OSMessageQueue* pQueue, u32 flags) {
    while (pQueue->size >= pQueue->capacity) {
        if (!(flags & OS_MSG_BLOCKING)) {
            return false;
        }
        SleepOn(&pQueue->sendQueue);
    }
    return true;
}

BOOL OSSendMessage(OSMessageQueue* queue, OSMessage mesg, u32 flags) {
    Lock lock;

    if (!WaitForRoom(queue, flags)) {
        return FALSE;
    }

    queue->buffer[(queue->front + queue->size) % queue->capacity] = mesg;
    queue->size++;

    WakeAll(&queue->recvQueue);
    Reschedule();
    return TRUE;
}

// Puts the message in front of the others
BOOL OSJamMessage(OSMessageQueue* queue, OSMessage mesg, u32 flags) {
    Lock lock;

    if (!WaitForRoom(queue, flags)) {
        return FALSE;
    }

    queue->front = (queue->front + queue->capacity - 1) % queue->capacity;
    queue->buffer[queue->front] = mesg;
    queue->size++;

    WakeAll(&queue->recvQueue);
    Reschedule();
    return TRUE;
}

BOOL OSReceiveMessage(OSMessageQueue* queue, OSMessage* mesg, u32 flags) {
    Lock lock;

    while (queue->size == 0) {
        if (!(flags & OS_MSG_BLOCKING)) {
            return FALSE;
        }
        SleepOn(&queue->recvQueue);
    }

    if (mesg != NULL) {
        *mesg = queue->buffer[queue->front];
    }
    queue->front = (queue->front + 1) % queue->capacity;
    queue->size--;

    WakeAll(&queue->sendQueue);
    Reschedule();
    return TRUE;
}

/******************************************************************************
 * OSAlarm
 ******************************************************************************/

void OSCreateAlarm(OSAlarm* alarm) {
    Lock lock;
    RemoveAlarm(alarm);
    alarm->handler = NULL;
    alarm->tag = 0;
    alarm->prev = NULL;
    alarm->next = NULL;
    alarm->period = 0;
}

void OSSetAlarm(OSAlarm* alarm, s64 tick, OSAlarmHandler handler) {
    Lock lock;
    RemoveAlarm(alarm);
    alarm->handler = handler;
    alarm->period = 0;
    alarm->fire = OSGetTime() + tick;
    InsertAlarm(alarm);
}

void OSSetPeriodicAlarm(OSAlarm* alarm, OSTime start, s64 period,
                        OSAlarmHandler handler) {
    Lock lock;
    if (period <= 0) {
        Fail("an alarm has no period");
    }
    RemoveAlarm(alarm);
    alarm->handler = handler;
    alarm->period = period;
    alarm->start = start;
    InsertPeriodicAlarm(alarm, OSGetTime());
}

void OSCancelAlarm(OSAlarm* alarm) {
    Lock lock;
    RemoveAlarm(alarm);
    alarm->handler = NULL;
}

void OSSetAlarmUserData(OSAlarm* alarm, void* userData) {
    alarm->userData = userData;
}

void* OSGetAlarmUserData(const OSAlarm* alarm) {
    return alarm->userData;
}
