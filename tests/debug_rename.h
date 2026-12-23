/* The engine's tests compile the engine files they look into a second time, under other names
   (tests/test_text_rope.c's way), beside the copy every test links: a test includes this first, then
   the files, and makes up what they call that it does not include (a target, an answer, a module). */
#define target_open t_target_open
#define target_resume t_target_resume
#define target_swallow t_target_swallow
#define target_wait t_target_wait
#define target_halt t_target_halt
#define target_read t_target_read
#define target_write t_target_write
#define target_regs t_target_regs
#define target_threads t_target_threads
#define target_close t_target_close
#define engine_open t_engine_open
#define engine_module t_engine_module
#define engine_unwind t_engine_unwind
#define engine_past_prologue t_engine_past_prologue
#define engine_function t_engine_function
#define engine_entry t_engine_entry
#define engine_run t_engine_run
#define engine_close t_engine_close
#define session_start t_session_start
#define ask_answer t_ask_answer
#define ask_zero t_ask_zero
#define ask_say t_ask_say
#define eval t_eval
#define eval_as t_eval_as
#define eval_load t_eval_load
#define eval_locals t_eval_locals
#define eval_members t_eval_members
#define eval_has t_eval_has
#define eval_registers t_eval_registers
#define eval_shape t_eval_shape
#define view_parts t_view_parts
#define view_rows t_view_rows
#define view_stack t_view_stack
#define view_type t_view_type
#define view_value t_view_value
