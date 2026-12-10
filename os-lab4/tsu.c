// SPDX-License-Identifier: GPL-2.0
/*
 * TSU lab 4: long-running jobs on a private workqueue.
 * Berserk mode: job status is available in /proc/tsulab.
 * Mad berserk mode: new jobs can be started by writing a command to it:
 *     echo "start <stages> <stage_ms>" > /proc/tsulab
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/workqueue.h>
#include <linux/delay.h>
#include <linux/slab.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/atomic.h>
#include <linux/random.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("TSU student");
MODULE_DESCRIPTION("TSU lab: long jobs on a private workqueue, status in /proc/tsulab");

#define PROC_NAME	"tsulab"
#define WQ_NAME		"tsulab_wq"

/* Parameters of the queue are chosen by the program, not by the user. */
#define WQ_MAX_ACTIVE	2	/* at most 2 jobs run at the same time */
#define JOBS_MIN	4
#define JOBS_MAX	6
#define STAGES_MIN	3
#define STAGES_MAX	6
#define STAGE_MS_MIN	1000	/* every stage lasts at least one second */
#define STAGE_MS_MAX	2000

/* limits for jobs started from /proc */
#define CMD_MAX_JOBS	64
#define CMD_MAX_STAGES	20
#define CMD_MAX_MS	10000

enum job_state { JOB_QUEUED, JOB_RUNNING, JOB_DONE, JOB_CANCELLED };

static const char * const state_names[] = {
	[JOB_QUEUED]    = "queued",
	[JOB_RUNNING]   = "running",
	[JOB_DONE]      = "done",
	[JOB_CANCELLED] = "cancelled",
};

struct job {
	struct work_struct work;
	struct list_head node;
	int id;
	int stages;
	int stage_ms;
	int cur_stage;		/* protected by jobs_lock */
	enum job_state state;	/* protected by jobs_lock */
};

static struct workqueue_struct *tsulab_wq;
static struct proc_dir_entry *tsulab_entry;
static LIST_HEAD(jobs);
static DEFINE_MUTEX(jobs_lock);
static atomic_t stopping = ATOMIC_INIT(0);
static int next_id = 1;		/* protected by jobs_lock */
static int njobs;		/* protected by jobs_lock */

static int rand_range(int min, int max)
{
	return min + get_random_u32() % (max - min + 1);
}

static void job_fn(struct work_struct *w)
{
	struct job *j = container_of(w, struct job, work);
	int s;

	mutex_lock(&jobs_lock);
	j->state = JOB_RUNNING;
	mutex_unlock(&jobs_lock);

	for (s = 1; s <= j->stages; s++) {
		/* module is being unloaded: stop between stages */
		if (atomic_read(&stopping)) {
			mutex_lock(&jobs_lock);
			j->state = JOB_CANCELLED;
			mutex_unlock(&jobs_lock);
			pr_info("tsulab: job %d cancelled before stage %d/%d\n",
				j->id, s, j->stages);
			return;
		}

		mutex_lock(&jobs_lock);
		j->cur_stage = s;
		mutex_unlock(&jobs_lock);

		pr_info("tsulab: job %d: stage %d of %d (%d ms)\n",
			j->id, s, j->stages, j->stage_ms);
		msleep(j->stage_ms);	/* sleeping wait, CPU is not busy */
	}

	mutex_lock(&jobs_lock);
	j->state = JOB_DONE;
	mutex_unlock(&jobs_lock);
	pr_info("tsulab: job %d finished (%d stages)\n", j->id, j->stages);
}

static int tsulab_show(struct seq_file *m, void *v)
{
	struct job *j;

	seq_printf(m, "workqueue: %s, max_active=%d\n", WQ_NAME, WQ_MAX_ACTIVE);
	seq_puts(m, "ID  STATE      STAGE  TOTAL  STAGE_MS\n");

	mutex_lock(&jobs_lock);
	list_for_each_entry(j, &jobs, node)
		seq_printf(m, "%-3d %-10s %-6d %-6d %d\n", j->id,
			   state_names[j->state], j->cur_stage,
			   j->stages, j->stage_ms);
	mutex_unlock(&jobs_lock);
	return 0;
}

/* Create a job and put it on the queue. Returns 0 or -errno. */
static int add_job(int stages, int stage_ms)
{
	struct job *j;
	int ret = 0;

	j = kzalloc(sizeof(*j), GFP_KERNEL);
	if (!j)
		return -ENOMEM;
	j->stages = stages;
	j->stage_ms = stage_ms;
	j->state = JOB_QUEUED;
	INIT_WORK(&j->work, job_fn);

	mutex_lock(&jobs_lock);
	if (atomic_read(&stopping)) {
		ret = -ESHUTDOWN;
	} else if (njobs >= CMD_MAX_JOBS) {
		ret = -ENOSPC;
	} else {
		j->id = next_id++;
		njobs++;
		list_add_tail(&j->node, &jobs);
		pr_info("tsulab: queued job %d: %d stages x %d ms\n",
			j->id, j->stages, j->stage_ms);
		queue_work(tsulab_wq, &j->work);
	}
	mutex_unlock(&jobs_lock);

	if (ret)
		kfree(j);
	return ret;
}

/* "start <stages> <stage_ms>" */
static ssize_t tsulab_write(struct file *file, const char __user *ubuf,
			    size_t len, loff_t *ppos)
{
	char buf[64];
	int stages, ms, ret;

	if (len == 0 || len >= sizeof(buf))
		return -EINVAL;
	if (copy_from_user(buf, ubuf, len))
		return -EFAULT;
	buf[len] = '\0';

	if (sscanf(buf, "start %d %d", &stages, &ms) != 2) {
		pr_info("tsulab: bad command, use: start <stages> <stage_ms>\n");
		return -EINVAL;
	}
	if (stages < 1 || stages > CMD_MAX_STAGES ||
	    ms < STAGE_MS_MIN || ms > CMD_MAX_MS) {
		pr_info("tsulab: stages must be 1..%d, stage_ms %d..%d\n",
			CMD_MAX_STAGES, STAGE_MS_MIN, CMD_MAX_MS);
		return -EINVAL;
	}

	ret = add_job(stages, ms);
	return ret ? ret : len;
}

static int tsulab_open(struct inode *inode, struct file *file)
{
	return single_open(file, tsulab_show, NULL);
}

static const struct proc_ops tsulab_ops = {
	.proc_open    = tsulab_open,
	.proc_read    = seq_read,
	.proc_write   = tsulab_write,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static void free_jobs(void)
{
	struct job *j, *tmp;

	list_for_each_entry_safe(j, tmp, &jobs, node) {
		list_del(&j->node);
		kfree(j);
	}
}

static int __init tsu_init(void)
{
	int i, n;

	tsulab_wq = alloc_workqueue(WQ_NAME, WQ_UNBOUND, WQ_MAX_ACTIVE);
	if (!tsulab_wq)
		return -ENOMEM;

	n = rand_range(JOBS_MIN, JOBS_MAX);
	for (i = 0; i < n; i++)
		if (add_job(rand_range(STAGES_MIN, STAGES_MAX),
			    rand_range(STAGE_MS_MIN, STAGE_MS_MAX)))
			goto err;

	tsulab_entry = proc_create(PROC_NAME, 0644, NULL, &tsulab_ops);
	if (!tsulab_entry)
		goto err;

	pr_info("tsulab: loaded, %d jobs queued, init returns immediately\n", n);
	return 0;

err:
	atomic_set(&stopping, 1);
	destroy_workqueue(tsulab_wq);	/* drains pending work (they see stopping) */
	free_jobs();
	return -ENOMEM;
}

static void __exit tsu_exit(void)
{
	struct job *j;
	int done = 0, cancelled = 0;

	atomic_set(&stopping, 1);
	/* waits for running read/write handlers; no new commands after this */
	proc_remove(tsulab_entry);

	/*
	 * Jobs that have not started yet are removed from the queue here;
	 * running jobs are waited for (they stop at the next stage boundary).
	 */
	list_for_each_entry(j, &jobs, node) {
		if (cancel_work_sync(&j->work)) {
			mutex_lock(&jobs_lock);
			j->state = JOB_CANCELLED;
			mutex_unlock(&jobs_lock);
			pr_info("tsulab: job %d removed from queue (never started)\n",
				j->id);
		}
	}

	destroy_workqueue(tsulab_wq);	/* nothing is left to run now */

	list_for_each_entry(j, &jobs, node) {
		if (j->state == JOB_DONE)
			done++;
		else
			cancelled++;
	}
	pr_info("tsulab: unloaded, all jobs accounted for: %d finished, %d cancelled\n",
		done, cancelled);

	free_jobs();
}

module_init(tsu_init);
module_exit(tsu_exit);
