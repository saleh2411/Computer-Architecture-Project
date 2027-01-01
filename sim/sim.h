/* sim.h - constants, data structures and functions of the scoreboard simulator */
#ifndef SIM_H
#define SIM_H

#include <stdio.h>
#include <stdint.h>

#define MEM_SIZE    4096    /* main memory: number of 32-bit words */
#define NUM_REGS    16      /* registers F0-F15 */
#define QUEUE_SIZE  16      /* places in the instruction queue */
#define NUM_TYPES   6       /* functional unit types: LD, ST, ADD, SUB, MUL, DIV */
#define NAME_LEN    32      /* maximum length of a name */
#define NONE        (-1)    /* "empty": no register, no unit, or no cycle yet */

/* Opcodes. Opcodes 0-5 are also used as the functional unit types. */
enum { OP_LD, OP_ST, OP_ADD, OP_SUB, OP_MULT, OP_DIV, OP_HALT };

/* The parameters from cfg.txt. The arrays are indexed by unit type. */
typedef struct {
    int nr_units[NUM_TYPES];        /* how many units of each type */
    int delay[NUM_TYPES];           /* delay of each type in clock cycles */
    char trace_unit[NAME_LEN];      /* name of the unit written to traceunit.txt */
} Config;

/* One instruction waiting in the instruction queue. */
typedef struct {
    uint32_t word;                  /* the instruction as read from memory */
    int pc;                         /* its address */
} QueueEntry;

/* Functional unit status: one row of the scoreboard's unit table. */
typedef struct {
    char name[NAME_LEN];            /* for example ADD0 */
    int type;                       /* OP_LD ... OP_DIV */
    int busy;                       /* 1 from Issue until Write Result */
    int fi, fj, fk;                 /* destination and source registers, or NONE */
    int qj, qk;                     /* units that will produce Fj and Fk, or NONE */
    int rj, rk;                     /* 1 = the source is ready and not read yet */
    int pc;                         /* pc of the instruction in the unit */
    int address;                    /* memory address of LD and ST, NONE for the others */
    float result;                   /* value to write in Write Result */
    int writes_now;                 /* 1 if the unit does Write Result in this cycle */
} Unit;

/* Instruction status: one line of traceinst.txt. Cycles are NONE until they happen. */
typedef struct {
    uint32_t word;                  /* the instruction as read from memory */
    int unit;                       /* index of the unit that got the instruction */
    int cycle_issued;
    int cycle_read_operands;
    int cycle_execute_end;
    int cycle_write_result;
} InstStatus;

/* The whole state of the simulated processor. */
typedef struct {
    Config cfg;
    uint32_t mem[MEM_SIZE];         /* main memory */
    float regs[NUM_REGS];           /* register values */
    int reg_unit[NUM_REGS];         /* register result status: unit that will write, or NONE */

    QueueEntry queue[QUEUE_SIZE];   /* instruction queue (circular) */
    int queue_head;                 /* index of the first instruction in the queue */
    int queue_count;                /* number of instructions in the queue */

    Unit *units;                    /* all functional units */
    int num_units;
    int trace_unit;                 /* index of the traced unit, or NONE */

    InstStatus inst[MEM_SIZE];      /* indexed by pc: there are no branches, so every
                                       instruction is issued once, in the order of the pc */
    int num_issued;                 /* number of instructions issued so far */

    int pc;                         /* address of the next instruction to fetch */
    int fetch_done;                 /* 1 after HALT was fetched */
    int cycle;                      /* current clock cycle */
} Sim;

/* files.c - input and output files */
FILE *open_file(const char *name, const char *mode);
void read_config(const char *name, Config *cfg);
void read_memory(const char *name, uint32_t *mem);
void write_memory(const char *name, const uint32_t *mem);
void write_registers(const char *name, const float *regs);
void write_trace_inst(const char *name, const Sim *sim);
void write_trace_unit_line(FILE *f, const Sim *sim);

/* scoreboard.c - the simulation */
void init_sim(Sim *sim);
void run(Sim *sim, FILE *trace_unit_file);

#endif
