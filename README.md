````markdown
# Priority Inheritance Demo — Linux Kernel Module

A **Linux kernel module tutorial and laboratory demonstration of priority inversion and priority inheritance using `rt_mutex`**.

The project is designed for learning Linux kernel scheduling, kernel threads, mutex ownership, real-time scheduling, `rt_mutex`, priority inheritance (PI), module lifecycle management, and kernel debugging through `dmesg`.

> **Target environment:** Ubuntu Linux kernel **5.15.x**  
> **Module type:** Out-of-tree (`.ko`) Linux kernel module  
> **Language:** C  
> **Core primitive:** `rt_mutex`  
> **Primary diagnostic tool:** `dmesg`

---

# 1. What This Project Demonstrates

The fundamental distinction is:

```text
                    ┌─────────────────────────┐
                    │   PRIORITY INVERSION    │
                    │                         │
                    │       A PROBLEM         │
                    └────────────┬────────────┘
                                 │
                                 ▼
                    ┌─────────────────────────┐
                    │ PRIORITY INHERITANCE    │
                    │                         │
                    │       A SOLUTION        │
                    └─────────────────────────┘
````

The demonstration uses three conceptual tasks:

```text
HIGH
  │
  │ wants lock
  ▼
┌──────────────┐
│   rt_mutex   │
└──────────────┘
  ▲
  │ owns lock
  │
LOW

MEDIUM
  │
  └── independent work
```

The classic priority-inversion scenario is:

```text
HIGH priority
     │
     │ needs resource
     ▼
   BLOCKED
     │
     │ resource owned by
     ▼
LOW priority
     │
     │ gets preempted by
     ▼
MEDIUM priority
```

Therefore:

```text
HIGH
  ↓
waiting for LOW
  ↓
LOW cannot run
  ↓
MEDIUM keeps running
  ↓
HIGH waits unnecessarily
```

Priority inheritance changes this behavior.

---

# 2. The Three Tasks

The theoretical model uses:

```text
HIGH    = priority 80
MEDIUM  = priority 50
LOW     = priority 10
```

The relationship is:

```text
        HIGH
          │
          │ wants mutex
          ▼
      ┌─────────┐
      │ MUTEX   │
      └────┬────┘
           │
           │ owned by
           ▼
          LOW

        MEDIUM
           │
           └── competing CPU work
```

## Priority inversion

```text
LOW acquires mutex
       │
       ▼
HIGH attempts mutex
       │
       ▼
HIGH blocks
       │
       ▼
MEDIUM runs
       │
       ▼
MEDIUM preempts LOW
       │
       ▼
LOW cannot release mutex
       │
       ▼
HIGH remains blocked
```

This is **priority inversion**.

The surprising part is:

```text
HIGH > MEDIUM > LOW
```

but HIGH is effectively delayed by MEDIUM because LOW cannot finish the critical section.

---

# 3. Priority Inheritance

Priority inheritance changes the behavior when a higher-priority task waits for a mutex owned by a lower-priority task.

Conceptually:

```text
Before inheritance:

LOW = 10
HIGH = 80

HIGH
  │
  │ waits
  ▼
LOW
```

The kernel detects the dependency:

```text
HIGH
  │
  │ waiting for
  ▼
mutex
  │
  │ owned by
  ▼
LOW
```

The lock owner temporarily inherits HIGH's priority:

```text
LOW original priority = 10

             │
             ▼

LOW inherited priority = 80
```

Now:

```text
HIGH = 80
LOW  = 80 temporarily
MEDIUM = 50
```

Therefore MEDIUM cannot preempt LOW in the same way:

```text
        HIGH
          │
          │ waiting
          ▼
         LOW
      priority 80
          │
          │ critical section
          ▼
    releases mutex
          │
          ▼
         HIGH
```

After LOW releases the mutex:

```text
LOW
 │
 ├── inherited priority removed
 │
 ▼
original priority
```

So the conceptual lifecycle is:

```text
LOW = 10
   │
   │ owns mutex
   ▼
HIGH = 80 waits
   │
   ▼
LOW temporarily inherits 80
   │
   ▼
LOW completes critical section
   │
   ▼
LOW releases mutex
   │
   ▼
HIGH acquires mutex
   │
   ▼
LOW returns to original priority
```

---

# 4. Priority Inversion vs Priority Inheritance

| Property                      | Priority Inversion                    | Priority Inheritance                   |
| ----------------------------- | ------------------------------------- | -------------------------------------- |
| Nature                        | Problem                               | Solution                               |
| LOW owns mutex                | Yes                                   | Yes                                    |
| HIGH waits                    | Yes                                   | Yes                                    |
| MEDIUM can interfere with LOW | Yes                                   | Reduced/prevented when PI applies      |
| LOW priority changes          | No                                    | Temporarily increases                  |
| Purpose                       | Demonstrates scheduling problem       | Mitigates scheduling problem           |
| Kernel primitive              | Ordinary locking can expose inversion | `rt_mutex` provides PI                 |
| Result                        | HIGH can experience unnecessary delay | Lock owner is boosted so it can finish |

---

# 5. Important Linux Kernel Detail

This project is specifically designed around an Ubuntu **5.15.x** kernel.

The module uses:

```c
#include <linux/rtmutex.h>
```

and:

```c
static struct rt_mutex pi_lock;
```

The lock is initialized with:

```c
rt_mutex_init(&pi_lock);
```

The LOW thread acquires it with:

```c
rt_mutex_lock(&pi_lock);
```

and releases it with:

```c
rt_mutex_unlock(&pi_lock);
```

The important point is:

> `rt_mutex` is the Linux kernel primitive used here for priority inheritance.

---

# 6. Why We Do Not Use `sched_setscheduler_nocheck()`

An earlier implementation attempted to use:

```c
sched_setscheduler_nocheck()
```

to assign arbitrary priorities such as:

```text
LOW    = 10
MEDIUM = 50
HIGH   = 80
```

However, on the Ubuntu 5.15 kernel used for this project, the required scheduler interface is **not exported for an external loadable kernel module**.

This causes a `modpost` failure.

Therefore, an external `.ko` module cannot simply rely on that internal scheduler interface.

The exported helpers available to the module include:

```c
sched_set_fifo_low()
sched_set_fifo()
```

The project therefore uses those exported interfaces.

---

# 7. Actual Scheduling Configuration

The current implementation uses:

```text
LOW
 │
 └── sched_set_fifo_low()

HIGH
 │
 └── sched_set_fifo()

MEDIUM
 │
 └── normal kernel thread
```

In the source:

```c
sched_set_fifo_low(low_task);
sched_set_fifo(high_task);
```

This is important:

> The current module does **not** implement literal arbitrary `10 / 50 / 80` priorities.

The earlier theoretical explanation uses `10 / 50 / 80` to explain the classic priority-inversion concept.

The actual Ubuntu 5.15 module uses the scheduler helpers exported to external modules.

---

# 8. Important Non-PREEMPT_RT Limitation

The Ubuntu kernel used by this project appears to be a standard/non-`PREEMPT_RT` kernel.

That matters.

The textbook three-task priority-inversion demonstration is easiest to observe on an RT-oriented kernel where scheduling behavior is explicitly configured for deterministic real-time experiments.

Therefore:

```text
Standard Ubuntu 5.15
        │
        ▼
rt_mutex provides PI mechanism
        │
        ▼
but textbook timing may not be perfectly deterministic
```

If an assignment specifically requires:

```text
LOW    = 10
MEDIUM = 50
HIGH   = 80
```

with clearly observable scheduler behavior, better approaches include:

```text
1. PREEMPT_RT kernel
        OR
2. user-space pthread priority-inheritance experiment
        OR
3. kernel-integrated experiment rather than an external .ko
```

The current module should therefore be understood primarily as a **Linux kernel `rt_mutex` / PI learning demonstration**, not as a deterministic real-time benchmark.

---

# 9. Source Architecture

The module creates three kernel threads:

```text
                         pi_demo
                           │
             ┌─────────────┼─────────────┐
             │             │             │
             ▼             ▼             ▼
          pi_low        pi_high       pi_medium
             │             │             │
             ▼             ▼             ▼
        LOW thread     HIGH thread   MEDIUM thread
             │             │             │
             └──────┬──────┴─────────────┘
                    │
                    ▼
                rt_mutex
```

Global task objects:

```c
static struct task_struct *low_task;
static struct task_struct *high_task;
static struct task_struct *medium_task;
```

The shared synchronization primitive is:

```c
static struct rt_mutex pi_lock;
```

The module also uses:

```c
static DECLARE_COMPLETION(demo_done);
```

The completion is important for safe module cleanup.

---

# 10. Why `completion` Was Added

An earlier version suffered a crash during:

```bash
sudo rmmod pi_demo
```

The important kernel diagnostic was:

```text
RIP: 0010:kthread_stop+0x54/0x170
```

The problem was in the module cleanup path.

The earlier lifecycle could allow a thread to finish naturally while module removal later attempted to stop it.

That creates unsafe thread lifecycle management.

The current design therefore waits for the HIGH thread to complete the actual demonstration:

```c
if (high_task)
    wait_for_completion(&demo_done);
```

The HIGH thread signals completion with:

```c
complete(&demo_done);
```

This gives the cleanup path a defined synchronization point.

---

# 11. Thread Lifecycle

The overall lifecycle is:

```text
module insertion
       │
       ▼
pi_demo_init()
       │
       ├──────────────┐
       │              │
       ▼              ▼
   create LOW      create HIGH
       │              │
       └──────┬───────┘
              │
              ▼
         create MEDIUM
              │
              ▼
          demo running
              │
              ▼
        HIGH completes
              │
              ▼
      complete(&demo_done)
              │
              ▼
         rmmod requested
              │
              ▼
      wait_for_completion()
              │
              ▼
       stop HIGH thread
              │
              ▼
      stop MEDIUM thread
              │
              ▼
        stop LOW thread
              │
              ▼
       module unloaded
```

---

# 12. LOW Thread

The LOW thread:

```c
static int low_thread(void *data)
```

starts with:

```text
LOW thread started
```

It waits:

```c
msleep(500);
```

Then attempts to acquire the `rt_mutex`:

```c
rt_mutex_lock(&pi_lock);
```

After acquiring the lock:

```text
LOW acquired rt_mutex
```

The module records scheduling information:

```c
print_task_priority("LOW before PI");
```

Then LOW holds the lock long enough for HIGH to attempt to acquire it:

```c
msleep(1200);
```

After HIGH should be blocked, LOW prints:

```c
print_task_priority("LOW with PI");
```

This is where the PI effect is intended to be observed.

LOW then stays inside the critical section:

```c
msleep(2000);
```

Finally:

```c
rt_mutex_unlock(&pi_lock);
```

and prints:

```text
LOW released rt_mutex
```

---

# 13. HIGH Thread

The HIGH thread:

```c
static int high_thread(void *data)
```

starts and waits:

```c
msleep(1000);
```

It then prints:

```text
HIGH before lock
```

and attempts:

```c
rt_mutex_lock(&pi_lock);
```

Because LOW already owns the mutex:

```text
HIGH
  │
  │ rt_mutex_lock()
  ▼
BLOCKED
```

The important event is:

```text
HIGH blocks on mutex
        │
        ▼
LOW owns mutex
        │
        ▼
PI relationship established
```

Once LOW releases the mutex, HIGH proceeds:

```text
HIGH acquired rt_mutex
```

and eventually:

```c
complete(&demo_done);
```

This tells the module cleanup path that the demonstration has completed.

---

# 14. MEDIUM Thread

The MEDIUM thread is intentionally a normal kernel thread:

```c
static int medium_thread(void *data)
```

It starts after the LOW/HIGH interaction has begun:

```c
msleep(1500);
```

Then repeatedly prints:

```text
PI-DEMO: MEDIUM running
```

and sleeps:

```c
msleep(300);
```

The purpose is conceptual:

```text
LOW owns resource
        │
HIGH waits for resource
        │
MEDIUM represents competing work
```

This models the classic priority-inversion structure.

However, because this experiment is being run on a standard/non-`PREEMPT_RT` Ubuntu kernel, MEDIUM should not be interpreted as a deterministic real-time scheduler benchmark.

---

# 15. Module Initialization

The module entry point is:

```c
static int __init pi_demo_init(void)
```

First:

```c
rt_mutex_init(&pi_lock);
```

Then LOW is created:

```c
low_task = kthread_run(low_thread, NULL, "pi_low");
```

and configured:

```c
sched_set_fifo_low(low_task);
```

HIGH is then created:

```c
high_task = kthread_run(high_thread, NULL, "pi_high");
```

and configured:

```c
sched_set_fifo(high_task);
```

Finally MEDIUM is created:

```c
medium_task = kthread_run(medium_thread, NULL, "pi_medium");
```

The module then reports:

```text
PI-DEMO: Demo started
```

---

# 16. Error Handling During Initialization

The module checks whether `kthread_run()` failed.

For example:

```c
if (IS_ERR(low_task)) {
    ret = PTR_ERR(low_task);
    low_task = NULL;
    ...
    return ret;
}
```

If HIGH cannot be created, LOW is stopped:

```c
kthread_stop(low_task);
```

If MEDIUM cannot be created, both HIGH and LOW are stopped.

This is important for kernel code.

A kernel module should not assume that every resource allocation or thread creation succeeds.

---

# 17. Module Cleanup

The module exit function is:

```c
static void __exit pi_demo_exit(void)
```

The first important operation is:

```c
wait_for_completion(&demo_done);
```

This prevents cleanup from racing ahead of the demonstration.

Then the threads are stopped in a controlled order:

```text
HIGH
  ↓
MEDIUM
  ↓
LOW
```

The implementation:

```c
if (high_task) {
    kthread_stop(high_task);
    high_task = NULL;
}

if (medium_task) {
    kthread_stop(medium_task);
    medium_task = NULL;
}

if (low_task) {
    kthread_stop(low_task);
    low_task = NULL;
}
```

Finally:

```text
PI-DEMO: module unloaded cleanly
```

---

# 18. Build

From the project directory:

```bash
make
```

The expected output is the creation of:

```text
pi_demo.ko
```

Check it:

```bash
ls -lh pi_demo.ko
```

---

# 19. Module Signing

If Secure Boot/module-signing requirements apply to the system, the module can be signed with the local Machine Owner Key.

The project notes use:

```bash
sudo /usr/src/linux-headers-$(uname -r)/scripts/sign-file \
    sha256 \
    ~/kernel_keys/MOK.key \
    ~/kernel_keys/MOK.crt \
    pi_demo.ko
```

Check the module:

```bash
ls -lh pi_demo.ko
```

> Do not sign blindly. First make sure the module builds and loads correctly on the target kernel.

---

# 20. Reboot / Clean-State Check

If the module was previously loaded, reboot:

```bash
sudo reboot
```

After reboot:

```bash
lsmod | grep pi_demo
```

The expected result before loading the module is:

```text
no output
```

Then enter the project:

```bash
cd ~/linux_kernel_priority_inheritance
```

Check the module:

```bash
ls -lh pi_demo.ko
```

---

# 21. Insert the Module

Load it with:

```bash
sudo insmod ./pi_demo.ko
```

Then inspect the demonstration:

```bash
sudo dmesg | grep PI-DEMO
```

For live kernel messages:

```bash
sudo dmesg -w
```

This is particularly useful because the threads execute over time.

---

# 22. Remove the Module

After the demonstration has completed, remove it:

```bash
sudo rmmod pi_demo
```

Then inspect recent kernel messages:

```bash
sudo dmesg | tail -30
```

Or filter specifically for this project:

```bash
sudo dmesg | grep -A80 -B20 "PI-DEMO"
```

---

# 23. Check Whether the Module Is Loaded

Use:

```bash
lsmod | grep pi_demo
```

After successful removal, there should normally be no matching module entry.

---

# 24. Check for Kernel Problems

For debugging:

```bash
sudo dmesg | grep -E \
"BUG:|Oops:|WARNING:|PI-DEMO|kthread_stop" | tail -100
```

This is useful when investigating:

```text
kernel Oops
BUG
WARNING
thread lifecycle problems
kthread_stop()
module cleanup
```

---

# 25. Expected Conceptual Execution

The intended sequence is approximately:

```text
MODULE LOAD
    │
    ▼
LOW started
    │
    ▼
HIGH started
    │
    ▼
MEDIUM started
    │
    ▼
LOW acquires rt_mutex
    │
    ▼
HIGH attempts rt_mutex
    │
    ▼
HIGH BLOCKS
    │
    ▼
PI relationship exists
    │
    ▼
LOW continues critical section
    │
    ▼
LOW releases rt_mutex
    │
    ▼
HIGH acquires rt_mutex
    │
    ▼
HIGH releases rt_mutex
    │
    ▼
HIGH signals completion
    │
    ▼
MODULE REMOVAL
    │
    ▼
threads stopped
    │
    ▼
MODULE UNLOADED
```

---

# 26. Example `dmesg` Investigation

Run:

```bash
sudo dmesg | grep PI-DEMO
```

The source is designed to produce messages similar in structure to:

```text
PI-DEMO: ================================
PI-DEMO: Priority Inheritance Demo
PI-DEMO: Kernel: 5.15 compatible version
PI-DEMO: ================================

PI-DEMO: LOW configured with sched_set_fifo_low()
PI-DEMO: HIGH configured with sched_set_fifo()
PI-DEMO: MEDIUM running as normal kernel thread
PI-DEMO: Demo started

PI-DEMO: LOW thread started
PI-DEMO: HIGH thread started
PI-DEMO: MEDIUM thread started

PI-DEMO: LOW trying to acquire rt_mutex
PI-DEMO: LOW acquired rt_mutex

PI-DEMO: HIGH before lock
PI-DEMO: HIGH trying to acquire rt_mutex

PI-DEMO: LOW with PI
PI-DEMO: LOW holding mutex while HIGH waits

PI-DEMO: LOW released rt_mutex
PI-DEMO: HIGH acquired rt_mutex
PI-DEMO: HIGH released rt_mutex

PI-DEMO: demonstration completed
PI-DEMO: module unloaded cleanly
```

The exact scheduler values and ordering should be treated as runtime observations rather than guaranteed output.

---

# 27. Why `dmesg` Matters

Kernel modules do not behave like normal user-space programs.

Instead of:

```c
printf(...)
```

kernel code commonly uses:

```c
pr_info(...)
pr_err(...)
```

The messages enter the kernel log.

For example:

```c
pr_info("PI-DEMO: HIGH acquired rt_mutex\n");
```

can be viewed with:

```bash
sudo dmesg | grep PI-DEMO
```

For live observation:

```bash
sudo dmesg -w
```

Conceptually:

```text
Kernel Module
     │
     │ pr_info()
     ▼
Kernel log buffer
     │
     │ dmesg
     ▼
Terminal
```

---

# 28. Why Kernel Threads Are Used

The module uses:

```c
kthread_run()
```

rather than creating normal user-space processes.

The result is a set of kernel threads:

```text
pi_low
pi_high
pi_medium
```

Each thread executes a kernel C function:

```c
low_thread()
high_thread()
medium_thread()
```

This makes the demonstration useful for learning:

* kernel threads
* `task_struct`
* kernel scheduling
* kernel synchronization
* `rt_mutex`
* module lifecycle
* kernel logging
* thread cleanup

---

# 29. `task_struct`

The module stores each kernel thread in:

```c
struct task_struct *
```

For example:

```c
static struct task_struct *low_task;
```

The module can therefore maintain references to the threads it created.

The diagnostic function:

```c
print_task_priority()
```

uses the current task:

```c
current
```

and prints:

```c
current->pid
current->policy
current->prio
current->normal_prio
```

The conceptual relationship is:

```text
current
  │
  └── current task_struct
          │
          ├── PID
          ├── policy
          ├── prio
          └── normal_prio
```

---

# 30. Effective Priority vs Requested Priority

This project exposes an important kernel-scheduling lesson.

The theoretical example says:

```text
LOW    = 10
MEDIUM = 50
HIGH   = 80
```

But the actual module previously produced output such as:

```text
LOW  before HIGH waits: prio=49
HIGH before lock:       prio=49
LOW  while HIGH waits:  prio=49
```

This demonstrated that the actual scheduler state did **not** match the conceptual 10/80 example.

The reason was that:

```c
sched_set_fifo()
```

does not provide arbitrary numeric priorities.

The lesson is:

> Never assume that the priority value described in a comment or tutorial is the same as the actual scheduler state of a Linux task.

Always inspect the real state.

---

# 31. Why `sched_set_fifo()` Is Not the Same as Arbitrary Priority Assignment

The module uses:

```c
sched_set_fifo()
```

and:

```c
sched_set_fifo_low()
```

These are exported kernel helpers available to the external module.

They are not equivalent to:

```text
set arbitrary priority = 10
set arbitrary priority = 50
set arbitrary priority = 80
```

Therefore:

```text
Theory:
10 < 50 < 80

Actual external-module interface:
fixed exported FIFO helpers
```

This distinction is essential when studying Linux scheduler internals.

---

# 32. `rt_mutex` vs Ordinary Mutex

The project specifically uses:

```c
struct rt_mutex
```

rather than treating an ordinary mutex as the PI demonstration primitive.

The important concept is:

```text
ordinary synchronization
        ≠
priority-inheritance synchronization
```

For this project:

```text
rt_mutex
   │
   └── PI-aware locking mechanism
```

The critical operations are:

```c
rt_mutex_lock(&pi_lock);
rt_mutex_unlock(&pi_lock);
```

---

# 33. Critical Section

The region between:

```c
rt_mutex_lock(&pi_lock);
```

and:

```c
rt_mutex_unlock(&pi_lock);
```

is the protected critical section.

Conceptually:

```text
                CRITICAL SECTION
        ┌─────────────────────────────┐
        │                             │
LOCK ──►│ LOW executes protected work │
        │                             │
        └─────────────────────────────┘
                         │
                         ▼
                       UNLOCK
```

HIGH cannot enter the protected section until LOW releases the mutex.

---

# 34. Why HIGH Blocks

The sequence is:

```text
LOW:
    rt_mutex_lock()
          │
          ▼
    owns mutex

HIGH:
    rt_mutex_lock()
          │
          ▼
    mutex already owned
          │
          ▼
       BLOCK
```

The important synchronization relationship is:

```text
HIGH waiting
      │
      ▼
mutex
      │
      ▼
LOW owner
```

This dependency is what allows priority inheritance to become relevant.

---

# 35. Priority Inheritance as a Dependency

A useful way to understand PI is as a dependency graph:

```text
HIGH
  │
  │ blocked by
  ▼
MUTEX
  │
  │ owned by
  ▼
LOW
```

Therefore:

```text
HIGH depends on LOW
```

If LOW is prevented from running:

```text
HIGH waits longer
```

PI effectively communicates the urgency of HIGH's wait to LOW.

Conceptually:

```text
HIGH priority
     │
     │ dependency
     ▼
LOW owner
     │
     │ temporary priority boost
     ▼
finish critical section faster
```

---

# 36. Why MEDIUM Is Important

Without MEDIUM, the problem is easier to misunderstand.

The classic problem requires:

```text
HIGH
  │
  │ waits for
  ▼
LOW
```

while:

```text
MEDIUM
  │
  └── competes with LOW
```

The problematic scheduling chain is:

```text
HIGH waits
   │
   ▼
LOW should run
   │
   ▼
MEDIUM gets CPU
   │
   ▼
LOW delayed
   │
   ▼
HIGH delayed
```

Therefore HIGH indirectly suffers because MEDIUM interferes with the LOW task holding the required resource.

---

# 37. Important Practical Limitation of This Demo

This project should not be interpreted as:

```text
"Three kernel threads always execute in the exact textbook
10 / 50 / 80 priority order."
```

It should instead be interpreted as:

```text
"Demonstrate Linux rt_mutex priority inheritance and
study the interaction between locking and scheduling."
```

The exact timing depends on:

* kernel configuration
* scheduler behavior
* CPU topology
* system load
* kernel preemption model
* whether the kernel is `PREEMPT_RT`
* task scheduling policy
* timing of `msleep()`

Therefore the demonstration is educational rather than a deterministic benchmark.

---

# 38. Previous Crash: What Happened?

An earlier version produced a kernel Oops during module removal.

The key line was:

```text
RIP: 0010:kthread_stop+0x54/0x170
```

This indicated that the cleanup path was problematic.

The lesson is extremely important for kernel programming:

```text
Creating a kernel thread
        ≠
Correctly managing its entire lifecycle
```

You must reason about:

```text
creation
   ↓
execution
   ↓
blocking
   ↓
natural termination
   ↓
kthread_stop()
   ↓
module unload
```

A race in any of these stages can crash the kernel.

---

# 39. Why `rmmod` Is Dangerous During Kernel Development

A normal user-space application crashing generally terminates the application.

A kernel module bug can cause:

```text
kernel Oops
kernel WARNING
kernel panic
system instability
```

Therefore:

```text
sudo rmmod pi_demo
```

should only be executed when the module's cleanup logic is known to be safe.

If the module is already in a bad state after an Oops, do not repeatedly attempt:

```bash
sudo rmmod pi_demo
```

without understanding the module state.

A reboot is often the safest way to return to a known state during an educational experiment.

---

# 40. Recommended Debugging Workflow

Use:

```bash
make
```

Then:

```bash
sudo insmod ./pi_demo.ko
```

Then:

```bash
sudo dmesg | grep PI-DEMO
```

For live output:

```bash
sudo dmesg -w
```

After the demonstration:

```bash
sudo rmmod pi_demo
```

Then:

```bash
sudo dmesg | tail -30
```

Finally:

```bash
lsmod | grep pi_demo
```

For serious diagnostics:

```bash
sudo dmesg | grep -E \
"BUG:|Oops:|WARNING:|PI-DEMO|kthread_stop" | tail -100
```

---

# 41. Full Command Sequence

A typical laboratory session:

```bash
cd ~/linux_kernel_priority_inheritance

make

ls -lh pi_demo.ko

sudo insmod ./pi_demo.ko

sudo dmesg | grep PI-DEMO

sudo dmesg -w
```

After the demonstration:

```bash
sudo rmmod pi_demo

sudo dmesg | tail -30

lsmod | grep pi_demo
```

For a focused investigation:

```bash
sudo dmesg | grep -A80 -B20 "PI-DEMO"
```

For kernel warnings/errors:

```bash
sudo dmesg | grep -E \
"BUG:|Oops:|WARNING:|PI-DEMO|kthread_stop" | tail -100
```

---

# 42. Clean-State Procedure

If you previously had a failed module unload or kernel Oops:

```text
Stop experimenting
       │
       ▼
Check system state
       │
       ▼
Reboot if necessary
       │
       ▼
Verify module absent
       │
       ▼
Rebuild module
       │
       ▼
Load fresh module
       │
       ▼
Observe dmesg
```

After reboot:

```bash
lsmod | grep pi_demo
```

Expected:

```text
no output
```

Then:

```bash
cd ~/linux_kernel_priority_inheritance
make
sudo insmod ./pi_demo.ko
```

---

# 43. What You Should Learn From This Project

This small module touches several important Linux kernel concepts.

## Kernel programming

```text
module_init()
module_exit()
MODULE_LICENSE()
MODULE_AUTHOR()
MODULE_DESCRIPTION()
MODULE_VERSION()
```

## Kernel threads

```text
kthread_run()
kthread_stop()
kthread_should_stop()
struct task_struct
```

## Synchronization

```text
rt_mutex_init()
rt_mutex_lock()
rt_mutex_unlock()
```

## Completion

```text
DECLARE_COMPLETION()
complete()
wait_for_completion()
```

## Scheduling

```text
sched_set_fifo()
sched_set_fifo_low()
current->policy
current->prio
current->normal_prio
```

## Kernel logging

```text
pr_info()
pr_err()
dmesg
```

## Kernel debugging

```text
BUG
Oops
WARNING
RIP
kthread_stop()
```

## Module management

```text
make
insmod
rmmod
lsmod
```

---

# 44. Conceptual Summary

The entire project can be reduced to this:

```text
                 PRIORITY INVERSION

       HIGH
         │
         │ needs resource
         ▼
      BLOCKED
         │
         │ resource owned by
         ▼
        LOW
         ▲
         │
         │ preempted/interfered with by
         │
      MEDIUM
```

With priority inheritance:

```text
                 PRIORITY INHERITANCE

       HIGH
         │
         │ waits for mutex
         ▼
       MUTEX
         │
         │ owned by
         ▼
        LOW
         │
         │ inherits HIGH's priority
         ▼
   LOW runs promptly
         │
         ▼
   releases mutex
         │
         ▼
       HIGH
```

The core idea is:

```text
PRIORITY INVERSION
        =
HIGH waits for LOW while MEDIUM interferes

PRIORITY INHERITANCE
        =
LOW temporarily inherits HIGH's priority
so LOW can finish the critical section
and release the resource sooner
```

---

# 45. Kernel-Level Mental Model

When studying this project, think in terms of:

```text
                 CPU SCHEDULER
                      │
                      ▼
              ┌──────────────┐
              │   TASKS      │
              └──────┬───────┘
                     │
          ┌──────────┼──────────┐
          │          │          │
          ▼          ▼          ▼
        LOW        MEDIUM      HIGH
          │                     │
          │ owns                │ waits
          ▼                     ▼
             ┌────────────┐
             │ rt_mutex   │
             └────────────┘
                    │
                    ▼
            PRIORITY INHERITANCE
```

The important relationship is not merely:

```text
HIGH > LOW
```

It is:

```text
HIGH
  │
  │ waits for resource
  ▼
LOW
  │
  │ owns resource
  ▼
rt_mutex
```

That resource dependency is what makes priority inheritance relevant.

---

# 46. Final Takeaway

This project demonstrates an important real-time operating-system concept directly inside the Linux kernel:

```text
                ┌────────────────────┐
                │  Shared Resource   │
                └─────────┬──────────┘
                          │
                    rt_mutex
                          │
              ┌───────────┴───────────┐
              │                       │
             LOW                    HIGH
              │                       │
           owns lock               waits
              │                       │
              └──────────┬────────────┘
                         │
                         ▼
               Priority Inheritance
                         │
                         ▼
              LOW temporarily gets
              HIGH's effective priority
                         │
                         ▼
               LOW finishes work
                         │
                         ▼
                  LOW unlocks
                         │
                         ▼
                   HIGH runs
```

The most important engineering lesson is that **the synchronization primitive, scheduler interface, kernel configuration, and thread lifecycle all matter simultaneously**.

This is why the project deliberately documents both:

1. the textbook `10 / 50 / 80` priority-inversion model, and
2. the actual limitations of an external module on a standard Ubuntu 5.15 kernel.

For a strict textbook real-time experiment, use a **PREEMPT_RT kernel**, user-space POSIX priority-inheritance threads, or a kernel-integrated implementation where the required scheduler controls are available.

For learning Linux kernel internals, however, this module provides a useful hands-on laboratory for:

```text
kernel threads
      +
scheduler state
      +
rt_mutex
      +
priority inheritance
      +
completion
      +
module lifecycle
      +
dmesg debugging
      =
Linux kernel synchronization laboratory
```

---

# 47. Repository Quick Start

```bash
git clone <YOUR-REPOSITORY-URL>

cd linux_kernel_priority_inheritance

make

ls -lh pi_demo.ko

sudo insmod ./pi_demo.ko

sudo dmesg | grep PI-DEMO

sudo rmmod pi_demo

sudo dmesg | tail -30
```

Check module state:

```bash
lsmod | grep pi_demo
```

Check for kernel problems:

```bash
sudo dmesg | grep -E \
"BUG:|Oops:|WARNING:|PI-DEMO|kthread_stop" | tail -100
```

---

# 48. Project Structure

A minimal repository can be organized as:

```text
linux_kernel_priority_inheritance/
│
├── Makefile
├── pi_demo.c
├── pi_demo.ko
└── README.md
```

The source contains:

```text
pi_demo.c
   │
   ├── module metadata
   │
   ├── task_struct pointers
   │
   ├── rt_mutex
   │
   ├── completion
   │
   ├── LOW thread
   │
   ├── HIGH thread
   │
   ├── MEDIUM thread
   │
   ├── module initialization
   │
   └── module cleanup
```

---

# 49. One-Line Definition

> **Priority inversion is a scheduling problem in which a high-priority task is indirectly delayed by a lower-priority task holding a required resource; priority inheritance mitigates the problem by temporarily boosting the lock owner's priority.**

---

```
```

