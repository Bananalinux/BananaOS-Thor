// SPDX-License-Identifier: GPL-2.0-only
/* Resolves the non-exported symbols from addresses the loader reads out of
 * /proc/kallsyms (passed as module parameters). Compiled WITHOUT ksyms.h. */
#define BINDER_KSYMS_SHIM
#pragma GCC diagnostic ignored "-Wmissing-prototypes"
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/fdtable.h>
#include <linux/file.h>
#include <linux/list_lru.h>
#include <linux/mm.h>
#include <linux/ipc_namespace.h>
#include <linux/security.h>
#include <linux/task_work.h>
#include <linux/wait.h>

#define KSYM(name) static unsigned long addr_##name; module_param(addr_##name, ulong, 0400)
KSYM(can_nice); KSYM(file_close_fd); KSYM(list_lru_del); KSYM(lock_vma_under_rcu);
KSYM(put_ipc_ns); KSYM(security_binder_set_context_mgr); KSYM(security_binder_transaction);
KSYM(security_binder_transfer_binder); KSYM(security_binder_transfer_file);
KSYM(task_work_add); KSYM(__wake_up_pollfree); KSYM(zap_vma_range); KSYM(init_ipc_ns);

struct ipc_namespace *binder_ks_init_ipc_ns;
#define CALL(name) ((typeof(&name))addr_##name)

bool binder_ks_can_nice(const struct task_struct *p, const int nice) { return CALL(can_nice)(p, nice); }
struct file *binder_ks_file_close_fd(unsigned int fd) { return CALL(file_close_fd)(fd); }
bool binder_ks_list_lru_del(struct list_lru *lru, struct list_head *item, int nid, struct mem_cgroup *memcg)
{ return CALL(list_lru_del)(lru, item, nid, memcg); }
struct vm_area_struct *binder_ks_lock_vma_under_rcu(struct mm_struct *mm, unsigned long address)
{ return CALL(lock_vma_under_rcu)(mm, address); }
void binder_ks_put_ipc_ns(struct ipc_namespace *ns) { CALL(put_ipc_ns)(ns); }
int binder_ks_security_binder_set_context_mgr(const struct cred *mgr) { return CALL(security_binder_set_context_mgr)(mgr); }
int binder_ks_security_binder_transaction(const struct cred *from, const struct cred *to)
{ return CALL(security_binder_transaction)(from, to); }
int binder_ks_security_binder_transfer_binder(const struct cred *from, const struct cred *to)
{ return CALL(security_binder_transfer_binder)(from, to); }
int binder_ks_security_binder_transfer_file(const struct cred *from, const struct cred *to, const struct file *file)
{ return CALL(security_binder_transfer_file)(from, to, file); }
int binder_ks_task_work_add(struct task_struct *task, struct callback_head *twork, enum task_work_notify_mode mode)
{ return CALL(task_work_add)(task, twork, mode); }
void binder_ks___wake_up_pollfree(struct wait_queue_head *wq_head) { CALL(__wake_up_pollfree)(wq_head); }
void binder_ks_zap_vma_range(struct vm_area_struct *vma, unsigned long address, unsigned long size)
{ CALL(zap_vma_range)(vma, address, size); }

int binder_ks_resolve(void)
{
	if (!addr_can_nice || !addr_file_close_fd || !addr_list_lru_del || !addr_lock_vma_under_rcu ||
	    !addr_put_ipc_ns || !addr_security_binder_set_context_mgr || !addr_security_binder_transaction ||
	    !addr_security_binder_transfer_binder || !addr_security_binder_transfer_file ||
	    !addr_task_work_add || !addr___wake_up_pollfree || !addr_zap_vma_range || !addr_init_ipc_ns) {
		pr_err("binder_linux: missing kallsyms address parameter(s)\n");
		return -EINVAL;
	}
	binder_ks_init_ipc_ns = (struct ipc_namespace *)addr_init_ipc_ns;
	return 0;
}
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Out-of-tree Android binder + binderfs (feasibility build)");
