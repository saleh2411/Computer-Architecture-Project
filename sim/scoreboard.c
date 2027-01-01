/* scoreboard.c - simulates the processor, one clock cycle at a time */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim.h"

/* Sets the registers and builds the table of functional units from the configuration. */
void init_sim(Sim *sim)
{
    /* unit names, in the order of the unit types */
    static const char *names[NUM_TYPES] = { "LD", "ST", "ADD", "SUB", "MUL", "DIV" };
    int type, i, n = 0;

    for (i = 0; i < NUM_REGS; i++) {
        sim->regs[i] = (float)i;        /* F0 = 0.0, F1 = 1.0, ... */
        sim->reg_unit[i] = NONE;
    }

    for (type = 0; type < NUM_TYPES; type++)
        sim->num_units += sim->cfg.nr_units[type];
    sim->units = calloc(sim->num_units, sizeof(Unit));
    if (sim->units == NULL) {
        printf("Error: can't allocate the functional units\n");
        exit(1);
    }

    sim->trace_unit = NONE;
    for (type = 0; type < NUM_TYPES; type++) {
        for (i = 0; i < sim->cfg.nr_units[type]; i++) {
            Unit *u = &sim->units[n];
            snprintf(u->name, NAME_LEN, "%s%d", names[type], i);
            u->type = type;
            if (strcmp(u->name, sim->cfg.trace_unit) == 0)
                sim->trace_unit = n;
            n++;
        }
    }
}

/* WAR: returns 1 if another unit still has to read the old value of u's destination. */
static int has_war_hazard(const Sim *sim, const Unit *u)
{
    int i;

    if (u->fi == NONE)
        return 0;
    for (i = 0; i < sim->num_units; i++) {
        const Unit *f = &sim->units[i];
        if (f->busy && ((f->fj == u->fi && f->rj) || (f->fk == u->fi && f->rk)))
            return 1;
    }
    return 0;
}

/* Returns 1 if an earlier LD or ST to the same address is not finished.
   Two LDs never conflict. */
static int has_memory_conflict(const Sim *sim, const Unit *u)
{
    int i;

    if (u->address == NONE)
        return 0;
    for (i = 0; i < sim->num_units; i++) {
        const Unit *f = &sim->units[i];
        if (f->busy && f->pc < u->pc && f->address == u->address &&
            (f->type == OP_ST || u->type == OP_ST))
            return 1;
    }
    return 0;
}

/* Marks the units that will do Write Result in this cycle: execution ended
   in an earlier cycle and there is no WAR hazard. */
static void check_write(Sim *sim)
{
    int i;

    for (i = 0; i < sim->num_units; i++) {
        Unit *u = &sim->units[i];
        const InstStatus *inst = &sim->inst[u->pc];
        u->writes_now = u->busy && inst->cycle_execute_end != NONE &&
                        sim->cycle > inst->cycle_execute_end && !has_war_hazard(sim, u);
    }
}

/* Reads the operands of unit u and computes its result.
   The result is written only in Write Result. */
static void compute_result(Sim *sim, Unit *u)
{
    const float *regs = sim->regs;

    switch (u->type) {
    case OP_LD:   memcpy(&u->result, &sim->mem[u->address], sizeof(float)); break;
    case OP_ST:   u->result = regs[u->fk]; break;
    case OP_ADD:  u->result = regs[u->fj] + regs[u->fk]; break;
    case OP_SUB:  u->result = regs[u->fj] - regs[u->fk]; break;
    case OP_MULT: u->result = regs[u->fj] * regs[u->fk]; break;
    case OP_DIV:  u->result = regs[u->fj] / regs[u->fk]; break;
    }
}

/* Read Operands: every unit whose sources are ready reads them and starts to
   execute. This cycle is also the first cycle of the execution. */
static void read_operands(Sim *sim)
{
    int i;

    for (i = 0; i < sim->num_units; i++) {
        Unit *u = &sim->units[i];
        if (u->busy && u->rj && u->rk && !has_memory_conflict(sim, u)) {
            InstStatus *inst = &sim->inst[u->pc];
            compute_result(sim, u);
            u->rj = 0;
            u->rk = 0;
            inst->cycle_read_operands = sim->cycle;
            inst->cycle_execute_end = sim->cycle + sim->cfg.delay[u->type] - 1;
        }
    }
}

/* Returns the index of the first free unit of this type, or NONE. */
static int find_free_unit(const Sim *sim, int type)
{
    int i;

    for (i = 0; i < sim->num_units; i++)
        if (sim->units[i].type == type && !sim->units[i].busy)
            return i;
    return NONE;
}

/* Removes the first instruction from the queue. */
static void remove_from_queue(Sim *sim)
{
    sim->queue_head = (sim->queue_head + 1) % QUEUE_SIZE;
    sim->queue_count--;
}

/* Issue: decodes the first instruction in the queue and gives it to a free unit,
   if there is no structural hazard and no WAW hazard. */
static void issue(Sim *sim)
{
    uint32_t word;
    int opcode, dst, src0, src1, imm, pc, unit;
    Unit *u;
    InstStatus *inst;

    if (sim->queue_count == 0)
        return;
    word = sim->queue[sim->queue_head].word;
    pc = sim->queue[sim->queue_head].pc;
    opcode = (word >> 24) & 0xF;
    dst = (word >> 20) & 0xF;
    src0 = (word >> 16) & 0xF;
    src1 = (word >> 12) & 0xF;
    imm = word & 0xFFF;

    if (opcode == OP_HALT) {            /* HALT doesn't use a unit */
        remove_from_queue(sim);
        return;
    }

    unit = find_free_unit(sim, opcode);
    if (unit == NONE)                   /* structural hazard */
        return;
    if (opcode != OP_ST && sim->reg_unit[dst] != NONE)      /* WAW hazard */
        return;
    remove_from_queue(sim);

    /* fill the unit's row */
    u = &sim->units[unit];
    u->busy = 1;
    u->pc = pc;
    u->address = (opcode == OP_LD || opcode == OP_ST) ? imm : NONE;
    u->fi = (opcode == OP_ST) ? NONE : dst;
    u->fj = (opcode == OP_LD || opcode == OP_ST) ? NONE : src0;
    u->fk = (opcode == OP_LD) ? NONE : src1;
    u->qj = (u->fj == NONE) ? NONE : sim->reg_unit[u->fj];
    u->qk = (u->fk == NONE) ? NONE : sim->reg_unit[u->fk];
    u->rj = (u->qj == NONE);
    u->rk = (u->qk == NONE);
    if (u->fi != NONE)
        sim->reg_unit[u->fi] = unit;

    inst = &sim->inst[pc];
    inst->word = word;
    inst->unit = unit;
    inst->cycle_issued = sim->cycle;
    inst->cycle_read_operands = NONE;
    inst->cycle_execute_end = NONE;
    inst->cycle_write_result = NONE;
    sim->num_issued++;
}

/* Write Result: the marked units write their result, tell the units that wait
   for it, and become free. */
static void write_result(Sim *sim)
{
    int i, j;

    for (i = 0; i < sim->num_units; i++) {
        Unit *u = &sim->units[i];
        if (!u->writes_now)
            continue;

        if (u->type == OP_ST) {
            memcpy(&sim->mem[u->address], &u->result, sizeof(float));
        } else {
            sim->regs[u->fi] = u->result;
            sim->reg_unit[u->fi] = NONE;
        }

        for (j = 0; j < sim->num_units; j++) {
            Unit *f = &sim->units[j];
            if (f->busy && f->qj == i) {
                f->qj = NONE;
                f->rj = 1;
            }
            if (f->busy && f->qk == i) {
                f->qk = NONE;
                f->rk = 1;
            }
        }

        u->busy = 0;
        u->writes_now = 0;
        sim->inst[u->pc].cycle_write_result = sim->cycle;
    }
}

/* Fetch: reads the next instruction from memory into the queue, if there is room.
   Nothing is fetched after HALT. */
static void fetch(Sim *sim)
{
    QueueEntry *entry;

    if (sim->fetch_done || sim->queue_count == QUEUE_SIZE)
        return;
    entry = &sim->queue[(sim->queue_head + sim->queue_count) % QUEUE_SIZE];
    entry->word = sim->mem[sim->pc];
    entry->pc = sim->pc;
    sim->queue_count++;
    sim->pc++;
    if (((entry->word >> 24) & 0xF) == OP_HALT || sim->pc == MEM_SIZE)
        sim->fetch_done = 1;
}

/* Returns 1 when everything was issued, including HALT, and all the units are free. */
static int is_finished(const Sim *sim)
{
    int i;

    if (!sim->fetch_done || sim->queue_count > 0)
        return 0;
    for (i = 0; i < sim->num_units; i++)
        if (sim->units[i].busy)
            return 0;
    return 1;
}

/* Runs the program, one clock cycle at a time.
   The order matters: the hazards are checked before the results are written, so a
   result can be used only in the next cycle. Write Result comes after Issue, so an
   instruction that is issued in this cycle also learns about results written now. */
void run(Sim *sim, FILE *trace_unit_file)
{
    while (!is_finished(sim)) {
        write_trace_unit_line(trace_unit_file, sim);    /* state at the start of the cycle */
        check_write(sim);
        read_operands(sim);
        issue(sim);
        write_result(sim);
        fetch(sim);
        sim->cycle++;
    }
}
