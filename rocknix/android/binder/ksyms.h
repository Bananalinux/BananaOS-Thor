/* Renames the non-exported kernel symbols binder needs to wrappers in deps.c.
 * Force-included before any header (ccflags -include), so the kernel headers'
 * prototypes are renamed too. */
#ifndef BINDER_KSYMS_SHIM
#define can_nice binder_ks_can_nice
#define file_close_fd binder_ks_file_close_fd
#define list_lru_del binder_ks_list_lru_del
#define lock_vma_under_rcu binder_ks_lock_vma_under_rcu
#define put_ipc_ns binder_ks_put_ipc_ns
#define security_binder_set_context_mgr binder_ks_security_binder_set_context_mgr
#define security_binder_transaction binder_ks_security_binder_transaction
#define security_binder_transfer_binder binder_ks_security_binder_transfer_binder
#define security_binder_transfer_file binder_ks_security_binder_transfer_file
#define task_work_add binder_ks_task_work_add
#define __wake_up_pollfree binder_ks___wake_up_pollfree
#define zap_vma_range binder_ks_zap_vma_range
#define init_ipc_ns (*binder_ks_init_ipc_ns)
#endif
