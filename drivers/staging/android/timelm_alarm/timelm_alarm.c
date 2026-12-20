// SPDX-License-Identifier: GPL-2.0
/*
 * Gingerbread /dev/alarm ioctls for ARM32 applications on an ARM64 host.
 * The Android clock is an offset from the PMIC counter. Never program the
 * hardware epoch here. PMIC wake alarms are managed by Linux alarmtimers.
 */
#include <linux/alarmtimer.h>
#include <linux/capability.h>
#include <linux/compat.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/timekeeping.h>
#include <linux/uaccess.h>

enum { RTC_WAKE, RTC_PLAIN, ELAPSED_WAKE, ELAPSED, UPTIME, N_CLOCKS };
struct cm_time {
	s32 sec;
	s32 nsec;
};

struct cm_timer {
	unsigned int index;
	struct alarm wake;
	struct hrtimer plain;
};

static struct cm_timer timers[N_CLOCKS];
static struct wakeup_source *ws;
static DEFINE_MUTEX(clock_lock);
static DECLARE_WAIT_QUEUE_HEAD(queue);
static atomic_t events = ATOMIC_INIT(0);
static struct file *owner;

static bool can_wake(unsigned int clock)
{
	return clock == RTC_WAKE || clock == ELAPSED_WAKE;
}

static void report_event(unsigned int flag)
{
	atomic_or(flag, &events);
	__pm_wakeup_event(ws, 5000);
	wake_up_interruptible(&queue);
}

static enum alarmtimer_restart wake_cb(struct alarm *alarm, ktime_t now)
{
	struct cm_timer *timer = container_of(alarm, struct cm_timer, wake);

	report_event(BIT(timer->index));
	return ALARMTIMER_NORESTART;
}

static enum hrtimer_restart plain_cb(struct hrtimer *hr)
{
	struct cm_timer *timer = container_of(hr, struct cm_timer, plain);

	report_event(BIT(timer->index));
	return HRTIMER_NORESTART;
}

static void cancel(struct cm_timer *timer)
{
	if (can_wake(timer->index))
		alarm_cancel(&timer->wake);
	else
		hrtimer_cancel(&timer->plain);
}

static int cm_release(struct inode *inode, struct file *file)
{
	unsigned int i;

	mutex_lock(&clock_lock);
	if (owner == file) {
		for (i = 0; i < N_CLOCKS; ++i)
			cancel(&timers[i]);
		owner = NULL;
		atomic_set(&events, 0);
	}
	mutex_unlock(&clock_lock);
	return 0;
}

static int read_time(unsigned int index, void __user *arg)
{
	ktime_t now;
	struct timespec64 ts;
	struct cm_time result;

	if (index <= RTC_PLAIN)
		now = ktime_get_real();
	else if (index <= ELAPSED)
		now = ktime_get_boottime();
	else
		now = ktime_get();

	ts = ktime_to_timespec64(now);
	if (ts.tv_sec > S32_MAX)
		return -EOVERFLOW;
	result.sec = ts.tv_sec;
	result.nsec = ts.tv_nsec;
	return copy_to_user(arg, &result, sizeof(result)) ? -EFAULT : 0;
}

static long cm_ioctl(struct file *file, unsigned int cmd, unsigned long value)
{
	void __user *arg = compat_ptr(value);
	unsigned int index = _IOC_NR(cmd) >> 4;
	unsigned int op = _IOC_NR(cmd) & 15;
	struct cm_time input;
	struct cm_timer *timer;
	ktime_t expires = 0;
	int rc;

	if (index >= N_CLOCKS || op > 5 ||
	    ((op == 1 || op == 5) && index != 0))
		return -ENOTTY;
	if (cmd != (op < 2 ? _IO('a', _IOC_NR(cmd)) :
		    _IOW('a', _IOC_NR(cmd), struct cm_time)))
		return -ENOTTY;
	if (op == 4)
		return read_time(index, arg);
	if (!(file->f_mode & FMODE_WRITE))
		return -EPERM;
	if (op >= 2) {
		if (copy_from_user(&input, arg, sizeof(input)))
			return -EFAULT;
		if (input.sec < 0 || input.nsec < 0 || input.nsec >= NSEC_PER_SEC)
			return -EINVAL;
		expires = ktime_set(input.sec, input.nsec);
	}
	if (op == 5) {
		struct timespec64 ts = ktime_to_timespec64(expires);

		if (!capable(CAP_SYS_TIME))
			return -EPERM;
		rc = do_settimeofday64(&ts);
		if (!rc)
			report_event(BIT(16));
		return rc;
	}
	mutex_lock(&clock_lock);
	if (owner && owner != file) {
		mutex_unlock(&clock_lock);
		return -EBUSY;
	}
	owner = file;
	timer = &timers[index];
	if (op != 1) {
		cancel(timer);
		if (!op)
			atomic_andnot(BIT(index), &events);
		else if (can_wake(index))
			alarm_start(&timer->wake, expires);
		else
			hrtimer_start(&timer->plain, expires, HRTIMER_MODE_ABS);
	}
	mutex_unlock(&clock_lock);
	if (op != 1 && op != 3)
		return 0;
	do {
		rc = wait_event_interruptible(queue, atomic_read(&events));
		if (rc)
			return rc;
		rc = atomic_xchg(&events, 0);
	} while (!rc);
	return rc;
}

static const struct file_operations cm_ops = {
	.owner = THIS_MODULE,
	.compat_ioctl = cm_ioctl,
	.release = cm_release,
	.llseek = no_llseek,
};

static struct miscdevice cm_device = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "alarm",
	.fops = &cm_ops,
};

static int __init cm_init(void)
{
	unsigned int i;
	int rc;

	ws = wakeup_source_register(NULL, "timelm-alarm");
	if (!ws)
		return -ENOMEM;
	for (i = 0; i < N_CLOCKS; ++i) {
		struct cm_timer *t = &timers[i];

		t->index = i;
		if (can_wake(i)) {
			alarm_init(&t->wake, i == RTC_WAKE ? ALARM_REALTIME :
				   ALARM_BOOTTIME, wake_cb);
		} else {
			clockid_t clock = i == RTC_PLAIN ? CLOCK_REALTIME :
					  i == ELAPSED ? CLOCK_BOOTTIME : CLOCK_MONOTONIC;

			hrtimer_init(&t->plain, clock, HRTIMER_MODE_ABS);
			t->plain.function = plain_cb;
		}
	}
	rc = misc_register(&cm_device);
	if (rc)
		wakeup_source_unregister(ws);
	return rc;
}

static void __exit cm_exit(void)
{
	misc_deregister(&cm_device);
	wakeup_source_unregister(ws);
}

module_init(cm_init);
module_exit(cm_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("timelm CM7 ARM32 alarm compatibility");
