#include <linux/atomic.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/random.h>
#include <linux/slab.h>
#include <linux/workqueue.h>

#define MAX_WORKS 64

static unsigned int works_count;
static unsigned int max_active;
static unsigned int stages;
static unsigned int stage_ms;

module_param(works_count, uint, 0444);
MODULE_PARM_DESC(works_count, "Number of works (1..64, 0 = random 3..6)");
module_param(max_active, uint, 0444);
MODULE_PARM_DESC(max_active, "Max concurrently running works (0 = random 1..3)");
module_param(stages, uint, 0444);
MODULE_PARM_DESC(stages, "Stages per work (0 = random 2..5)");
module_param(stage_ms, uint, 0444);
MODULE_PARM_DESC(stage_ms, "Stage duration in ms, >= 1000 (0 = random 1000/1500)");

struct lab_work {
  struct work_struct work;
  unsigned int id;
  unsigned int stages;
  unsigned int stage_ms;
};

static struct workqueue_struct *tsulab_wq;
static struct lab_work *works;
static unsigned int total_works;
static atomic_t finished_works = ATOMIC_INIT(0);

static unsigned int rand_range(unsigned int lo, unsigned int hi)
{
  return lo + get_random_u32() % (hi - lo + 1);
}

static void lab_work_handler(struct work_struct *work)
{
  struct lab_work *item = container_of(work, struct lab_work, work);
  unsigned int stage;

  for (stage = 1; stage <= item->stages; ++stage) {
    pr_info("tsulab: work %u: stage %u/%u\n",
      item->id, stage, item->stages);
    msleep(item->stage_ms);
  }

  atomic_inc(&finished_works);
  pr_info("tsulab: work %u finished (%u/%u stages)\n",
    item->id, item->stages, item->stages);
}

static int __init tsulab_init(void)
{
  unsigned int i, active;

  total_works = works_count ? min(works_count, (unsigned int)MAX_WORKS)
                            : rand_range(3, 6);
  active = max_active ? max_active : rand_range(1, 3);

  works = kcalloc(total_works, sizeof(*works), GFP_KERNEL);
  if (!works)
    return -ENOMEM;

  tsulab_wq = alloc_workqueue("tsulab_queue", WQ_UNBOUND, active);
  if (!tsulab_wq) {
    kfree(works);
    return -ENOMEM;
  }

  pr_info("Welcome to the Tomsk State University\n");
  pr_info("tsulab: queue max_active=%u, works=%u\n", active, total_works);

  for (i = 0; i < total_works; ++i) {
    works[i].id = i + 1;
    works[i].stages = stages ? stages : rand_range(2, 5);
    works[i].stage_ms = stage_ms ? max(stage_ms, 1000u)
                                 : 1000 + (get_random_u32() % 2) * 500;
    INIT_WORK(&works[i].work, lab_work_handler);
    queue_work(tsulab_wq, &works[i].work);
  }

  return 0;
}

static void __exit tsulab_exit(void)
{
  unsigned int done;

  flush_workqueue(tsulab_wq);
  destroy_workqueue(tsulab_wq);

  done = atomic_read(&finished_works);
  pr_info("tsulab: %u of %u works finished, %u cancelled\n",
    done, total_works, total_works - done);
  kfree(works);
  pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Long works in a custom Linux workqueue");
