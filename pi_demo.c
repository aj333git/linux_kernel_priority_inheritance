
/*
 * Priority Inheritance Demo
 * Compatible with Ubuntu Linux 5.15.x
 *
 * Uses:
 *   rt_mutex              -> priority inheritance
 *   sched_set_fifo_low()  -> low RT priority
 *   sched_set_fifo()      -> normal RT priority
 *
 * Threads:
 *
 *   LOW  -> owns rt_mutex
 *   HIGH -> tries to acquire rt_mutex
 *
 * When HIGH blocks on the rt_mutex owned by LOW,
 * rt_mutex priority inheritance temporarily boosts LOW.
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include <linux/sched.h>
#include <linux/sched/rt.h>
#include <linux/rtmutex.h>
#include <linux/completion.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("OEM");
MODULE_DESCRIPTION("Priority Inheritance demonstration using rt_mutex");
MODULE_VERSION("1.0");

static struct task_struct *low_task;
static struct task_struct *high_task;
static struct task_struct *medium_task;

static struct rt_mutex pi_lock;

/*
 * HIGH completes the critical PI demonstration.
 * Module removal waits for this completion before
 * stopping the threads.
 */
static DECLARE_COMPLETION(demo_done);


/*
 * Print the actual scheduling information.
 */
static void print_task_priority(const char *name)
{
    pr_info("PI-DEMO: %-12s PID=%d policy=%d prio=%d normal_prio=%d\n",
            name,
            current->pid,
            current->policy,
            current->prio,
            current->normal_prio);
}


/*
 * LOW priority thread
 */
static int low_thread(void *data)
{
    pr_info("PI-DEMO: LOW thread started\n");

    /*
     * Give HIGH time to start.
     */
    msleep(500);

    if (kthread_should_stop())
        return 0;

    pr_info("PI-DEMO: LOW trying to acquire rt_mutex\n");

    rt_mutex_lock(&pi_lock);

    pr_info("PI-DEMO: LOW acquired rt_mutex\n");

    print_task_priority("LOW before PI");

    /*
     * HIGH will attempt to acquire the mutex after
     * approximately 1 second.
     */
    msleep(1200);

    /*
     * HIGH should now be blocked.
     *
     * rt_mutex should have inherited HIGH's priority
     * to LOW.
     */
    print_task_priority("LOW with PI");

    pr_info("PI-DEMO: LOW holding mutex while HIGH waits\n");

    /*
     * Critical section.
     */
    msleep(2000);

    print_task_priority("LOW before unlock");

    rt_mutex_unlock(&pi_lock);

    pr_info("PI-DEMO: LOW released rt_mutex\n");

    /*
     * Priority inheritance should disappear after unlock.
     */
    print_task_priority("LOW after unlock");

    /*
     * Keep thread alive until module removal.
     */
    while (!kthread_should_stop())
        msleep(100);

    pr_info("PI-DEMO: LOW exiting\n");

    return 0;
}


/*
 * HIGH priority thread
 */
static int high_thread(void *data)
{
    pr_info("PI-DEMO: HIGH thread started\n");

    /*
     * LOW gets the mutex first.
     */
    msleep(1000);

    if (kthread_should_stop())
        return 0;

    print_task_priority("HIGH before lock");

    pr_info("PI-DEMO: HIGH trying to acquire rt_mutex\n");

    /*
     * HIGH blocks here because LOW owns the mutex.
     *
     * rt_mutex priority inheritance should boost LOW.
     */
    rt_mutex_lock(&pi_lock);

    pr_info("PI-DEMO: HIGH acquired rt_mutex\n");

    print_task_priority("HIGH after lock");

    rt_mutex_unlock(&pi_lock);

    pr_info("PI-DEMO: HIGH released rt_mutex\n");

    /*
     * Tell module cleanup that the demonstration
     * has completed.
     */
    complete(&demo_done);

    /*
     * Stay alive until rmmod.
     */
    while (!kthread_should_stop())
        msleep(100);

    pr_info("PI-DEMO: HIGH exiting\n");

    return 0;
}


/*
 * MEDIUM priority thread
 *
 * This thread demonstrates the classic priority
 * inversion scenario. It is intentionally a normal
 * kernel thread rather than an RT thread because
 * sched_setscheduler_nocheck() is unavailable to
 * an external module on this Ubuntu kernel.
 */
static int medium_thread(void *data)
{
    pr_info("PI-DEMO: MEDIUM thread started\n");

    /*
     * Start after LOW owns the mutex and HIGH is
     * approaching the mutex.
     */
    msleep(1500);

    while (!kthread_should_stop()) {

        pr_info("PI-DEMO: MEDIUM running\n");

        /*
         * Simulate work.
         */
        msleep(300);
    }

    pr_info("PI-DEMO: MEDIUM exiting\n");

    return 0;
}


/*
 * Module initialization
 */
static int __init pi_demo_init(void)
{
    int ret;

    pr_info("PI-DEMO: ================================\n");
    pr_info("PI-DEMO: Priority Inheritance Demo\n");
    pr_info("PI-DEMO: Kernel: 5.15 compatible version\n");
    pr_info("PI-DEMO: ================================\n");

    rt_mutex_init(&pi_lock);

    /*
     * LOW thread
     */
    low_task = kthread_run(low_thread, NULL, "pi_low");

    if (IS_ERR(low_task)) {
        ret = PTR_ERR(low_task);
        low_task = NULL;

        pr_err("PI-DEMO: failed to create LOW: %d\n", ret);
        return ret;
    }

    /*
     * Use exported kernel helper.
     */
    sched_set_fifo_low(low_task);

    pr_info("PI-DEMO: LOW configured with sched_set_fifo_low()\n");


    /*
     * HIGH thread
     */
    high_task = kthread_run(high_thread, NULL, "pi_high");

    if (IS_ERR(high_task)) {
        ret = PTR_ERR(high_task);
        high_task = NULL;

        kthread_stop(low_task);
        low_task = NULL;

        pr_err("PI-DEMO: failed to create HIGH: %d\n", ret);
        return ret;
    }

    /*
     * Use exported kernel helper.
     */
    sched_set_fifo(high_task);

    pr_info("PI-DEMO: HIGH configured with sched_set_fifo()\n");


    /*
     * MEDIUM thread
     */
    medium_task = kthread_run(medium_thread, NULL, "pi_medium");

    if (IS_ERR(medium_task)) {
        ret = PTR_ERR(medium_task);
        medium_task = NULL;

        kthread_stop(high_task);
        kthread_stop(low_task);

        high_task = NULL;
        low_task = NULL;

        pr_err("PI-DEMO: failed to create MEDIUM: %d\n", ret);
        return ret;
    }

    pr_info("PI-DEMO: MEDIUM running as normal kernel thread\n");

    pr_info("PI-DEMO: Demo started\n");

    return 0;
}


/*
 * Module cleanup
 */
static void __exit pi_demo_exit(void)
{
    pr_info("PI-DEMO: module removal requested\n");

    /*
     * Wait until HIGH has completed the actual PI test.
     *
     * This prevents the old kthread_stop() crash that occurred
     * when the previous version was unloaded after its threads
     * had already exited.
     */
    if (high_task)
        wait_for_completion(&demo_done);

    pr_info("PI-DEMO: demonstration completed\n");

    /*
     * Stop HIGH first.
     */
    if (high_task) {
        kthread_stop(high_task);
        high_task = NULL;
    }

    /*
     * Stop MEDIUM.
     */
    if (medium_task) {
        kthread_stop(medium_task);
        medium_task = NULL;
    }

    /*
     * Stop LOW last.
     */
    if (low_task) {
        kthread_stop(low_task);
        low_task = NULL;
    }

    pr_info("PI-DEMO: module unloaded cleanly\n");
}


module_init(pi_demo_init);
module_exit(pi_demo_exit);


