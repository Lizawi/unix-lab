#include <linux/module.h>
#include <linux/version.h>
#include <linux/blkdev.h>
#include <linux/blk-mq.h>
#include <linux/highmem.h>
#include <linux/workqueue.h>

#define DEV_NAME  "zerodev"

static unsigned long size_mb = 1024;
module_param(size_mb, ulong, 0444);
MODULE_PARM_DESC(size_mb, "Capacity in MiB (default 1024)");

static bool async;
module_param(async, bool, 0444);
MODULE_PARM_DESC(async, "Complete requests from a workqueue (default 0 = sync)");

static int major;
static struct gendisk *disk;
static struct blk_mq_tag_set tag_set;

struct zero_cmd {
	struct work_struct work;
	struct request *rq;
};

static blk_status_t zero_do_request(struct request *rq)
{
	struct req_iterator iter;
	struct bio_vec bv;

	if (req_op(rq) != REQ_OP_READ)
		return BLK_STS_NOTSUPP;

	rq_for_each_segment(bv, rq, iter)
		memzero_page(bv.bv_page, bv.bv_offset, bv.bv_len);

	return BLK_STS_OK;
}

static void zero_work_fn(struct work_struct *work)
{
	struct zero_cmd *cmd = container_of(work, struct zero_cmd, work);

	blk_mq_end_request(cmd->rq, zero_do_request(cmd->rq));
}

static blk_status_t zero_queue_rq(struct blk_mq_hw_ctx *hctx,
				  const struct blk_mq_queue_data *bd)
{
	struct request *rq = bd->rq;

	blk_mq_start_request(rq);

	if (async) {
		struct zero_cmd *cmd = blk_mq_rq_to_pdu(rq);

		cmd->rq = rq;
		INIT_WORK(&cmd->work, zero_work_fn);
		schedule_work(&cmd->work);
		return BLK_STS_OK;
	}

	blk_mq_end_request(rq, zero_do_request(rq));
	return BLK_STS_OK;
}

static const struct blk_mq_ops zero_mq_ops = {
	.queue_rq = zero_queue_rq,
};

static const struct block_device_operations zero_fops = {
	.owner = THIS_MODULE,
};

static int __init zero_init(void)
{
	int ret;

	major = register_blkdev(0, DEV_NAME);
	if (major < 0)
		return major;

	tag_set.ops          = &zero_mq_ops;
	tag_set.nr_hw_queues = 1;
	tag_set.queue_depth  = 128;
	tag_set.numa_node    = NUMA_NO_NODE;
	tag_set.cmd_size     = sizeof(struct zero_cmd);
	tag_set.flags        = 0;

	ret = blk_mq_alloc_tag_set(&tag_set);
	if (ret)
		goto err_blkdev;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 9, 0)
	disk = blk_mq_alloc_disk(&tag_set, NULL, NULL);
#else
	disk = blk_mq_alloc_disk(&tag_set, NULL);
#endif
	if (IS_ERR(disk)) {
		ret = PTR_ERR(disk);
		goto err_tagset;
	}

	disk->major       = major;
	disk->first_minor = 0;
	disk->minors      = 1;
	disk->fops        = &zero_fops;
	snprintf(disk->disk_name, DISK_NAME_LEN, DEV_NAME);
	set_capacity(disk, size_mb * 2048UL);
	set_disk_ro(disk, true);

	ret = add_disk(disk);
	if (ret)
		goto err_disk;

	pr_info(DEV_NAME ": loaded, major=%d, %lu MiB, %s\n",
		major, size_mb, async ? "async" : "sync");
	return 0;

err_disk:
	put_disk(disk);
err_tagset:
	blk_mq_free_tag_set(&tag_set);
err_blkdev:
	unregister_blkdev(major, DEV_NAME);
	return ret;
}

static void __exit zero_exit(void)
{
	del_gendisk(disk);
	put_disk(disk);
	blk_mq_free_tag_set(&tag_set);
	unregister_blkdev(major, DEV_NAME);
	pr_info(DEV_NAME ": unloaded\n");
}

module_init(zero_init);
module_exit(zero_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Block device emulating /dev/zero (read-only, blk-mq)");
