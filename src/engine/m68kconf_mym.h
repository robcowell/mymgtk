/* Musashi's configuration for mymgtk (passed as MUSASHI_CNF in place of Musashi's m68kconf.h): a plain 68000,
 * with the interrupt acknowledge (the MFP's vectors) and TRAP (GEMDOS, done in C) handled by st.c, and an
 * instruction hook that rounds each instruction to the ST's 4-cycle bus slots. */
#ifndef M68KCONF__HEADER
#define M68KCONF__HEADER

#define M68K_OPT_OFF             0
#define M68K_OPT_ON              1
#define M68K_OPT_SPECIFY_HANDLER 2

#define M68K_COMPILE_FOR_MAME      M68K_OPT_OFF
#define M68K_EMULATE_010           M68K_OPT_OFF
#define M68K_EMULATE_EC020         M68K_OPT_OFF
#define M68K_EMULATE_020           M68K_OPT_OFF
#define M68K_EMULATE_030           M68K_OPT_OFF
#define M68K_EMULATE_040           M68K_OPT_OFF
#define M68K_SEPARATE_READS        M68K_OPT_OFF
#define M68K_SIMULATE_PD_WRITES    M68K_OPT_OFF

int st_int_ack(int level);
int st_trap(int trap);
#define M68K_EMULATE_INT_ACK       M68K_OPT_SPECIFY_HANDLER
#define M68K_INT_ACK_CALLBACK(A)   st_int_ack(A)
#define M68K_TRAP_HAS_CALLBACK     M68K_OPT_SPECIFY_HANDLER
#define M68K_TRAP_CALLBACK(t)      st_trap(t)

#define M68K_EMULATE_BKPT_ACK      M68K_OPT_OFF
#define M68K_BKPT_ACK_CALLBACK()
#define M68K_EMULATE_TRACE         M68K_OPT_OFF
#define M68K_EMULATE_RESET         M68K_OPT_OFF
#define M68K_RESET_CALLBACK()
#define M68K_CMPILD_HAS_CALLBACK   M68K_OPT_OFF
#define M68K_CMPILD_CALLBACK(v, r)
#define M68K_RTE_HAS_CALLBACK      M68K_OPT_OFF
#define M68K_RTE_CALLBACK()
#define M68K_TAS_HAS_CALLBACK      M68K_OPT_OFF
#define M68K_TAS_CALLBACK()
#define M68K_ILLG_HAS_CALLBACK     M68K_OPT_OFF
#define M68K_ILLG_CALLBACK(opcode) 0
#define M68K_EMULATE_FC            M68K_OPT_OFF
#define M68K_SET_FC_CALLBACK(A)
#define M68K_MONITOR_PC            M68K_OPT_OFF
#define M68K_SET_PC_CALLBACK(A)
void st_instr_hook(unsigned int pc);
#define M68K_INSTRUCTION_HOOK      M68K_OPT_SPECIFY_HANDLER
#define M68K_INSTRUCTION_CALLBACK(pc) st_instr_hook(pc)
#define M68K_EMULATE_PREFETCH      M68K_OPT_OFF
#define M68K_EMULATE_ADDRESS_ERROR M68K_OPT_OFF
#define M68K_LOG_ENABLE            M68K_OPT_OFF
#define M68K_LOG_1010_1111         M68K_OPT_OFF
#define M68K_LOG_TRAP              M68K_OPT_OFF
#define M68K_LOG_FILEHANDLE        stderr
#define M68K_EMULATE_PMMU          M68K_OPT_OFF
#define M68K_USE_64_BIT            M68K_OPT_ON

#endif
