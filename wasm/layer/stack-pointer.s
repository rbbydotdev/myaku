# The shadow stack pointer of the instance, for the stack switch of stacks.c. C has no name for it.
	.globaltype	__stack_pointer, i32

	.globl	blood_sp_get
	.type	blood_sp_get,@function
blood_sp_get:
	.functype	blood_sp_get () -> (i32)
	global.get	__stack_pointer
	end_function

	.globl	blood_sp_set
	.type	blood_sp_set,@function
blood_sp_set:
	.functype	blood_sp_set (i32) -> ()
	local.get	0
	global.set	__stack_pointer
	end_function
