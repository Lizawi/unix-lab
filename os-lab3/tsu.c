// SPDX-License-Identifier: GPL-2.0
/*
 * Лабораторная работа: модуль ядра Linux и работа с /proc.
 *
 * При загрузке пишет в dmesg приветствие и создаёт /proc/tsulab,
 * при выгрузке удаляет файл и пишет прощание.
 * Чтение /proc/tsulab показывает, сколько секунд осталось до начала сессии.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/timekeeping.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("TSU student");
MODULE_DESCRIPTION("TSU lab: /proc/tsulab with seconds until the exam session");

#define PROC_NAME "tsulab"

/* Начало сессии: 2026-12-21 00:00:00 по Томску (UTC+7).
 * Посчитано командой: date -d '2026-12-21 00:00 +07' +%s */
#define SESSION_START 1797786000LL

static struct proc_dir_entry *tsulab_entry;

/* Вызывается при каждом чтении /proc/tsulab */
static int tsulab_show(struct seq_file *m, void *v)
{
	time64_t now = ktime_get_real_seconds();
	time64_t left = SESSION_START - now;

	if (left > 0) {
		seq_printf(m, "Seconds until the exam session: %lld\n", left);
		seq_printf(m, "That is %lld days %lld hours %lld minutes %lld seconds\n",
			   left / 86400, (left % 86400) / 3600,
			   (left % 3600) / 60, left % 60);
	} else {
		seq_puts(m, "The exam session has already started. Good luck!\n");
	}
	return 0;
}

static int tsulab_open(struct inode *inode, struct file *file)
{
	return single_open(file, tsulab_show, NULL);
}

static const struct proc_ops tsulab_ops = {
	.proc_open    = tsulab_open,
	.proc_read    = seq_read,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static int __init tsu_init(void)
{
	tsulab_entry = proc_create(PROC_NAME, 0444, NULL, &tsulab_ops);
	if (!tsulab_entry)
		return -ENOMEM;

	pr_info("Welcome to the Tomsk State University\n");
	return 0;
}

static void __exit tsu_exit(void)
{
	proc_remove(tsulab_entry);
	pr_info("Tomsk State University forever!\n");
}

module_init(tsu_init);
module_exit(tsu_exit);
