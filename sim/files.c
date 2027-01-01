/* files.c - reads the input files and writes the output files */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim.h"

/* Opens a file. Prints an error and exits if it can't be opened. */
FILE *open_file(const char *name, const char *mode)
{
    FILE *f = fopen(name, mode);
    if (f == NULL) {
        printf("Error: can't open file %s\n", name);
        exit(1);
    }
    return f;
}

/* Reads cfg.txt. Every line has the form: parameter = value */
void read_config(const char *name, Config *cfg)
{
    /* the start of the parameter names, in the order of the unit types */
    static const char *types[NUM_TYPES] = { "ld", "st", "add", "sub", "mul", "div" };
    char line[256], param[NAME_LEN], value[NAME_LEN], expected[NAME_LEN];
    int type;
    FILE *f = open_file(name, "r");

    while (fgets(line, sizeof(line), f) != NULL) {
        if (sscanf(line, " %31[^ \t=] = %31s", param, value) != 2)
            continue;
        if (strcmp(param, "trace_unit") == 0)
            strcpy(cfg->trace_unit, value);
        for (type = 0; type < NUM_TYPES; type++) {
            snprintf(expected, NAME_LEN, "%s_nr_units", types[type]);
            if (strcmp(param, expected) == 0)
                cfg->nr_units[type] = atoi(value);
            snprintf(expected, NAME_LEN, "%s_delay", types[type]);
            if (strcmp(param, expected) == 0)
                cfg->delay[type] = atoi(value);
        }
    }
    fclose(f);
}

/* Reads memin.txt: one word in hex per line. Missing lines at the end stay 0. */
void read_memory(const char *name, uint32_t *mem)
{
    int i;
    unsigned int word;
    FILE *f = open_file(name, "r");

    for (i = 0; i < MEM_SIZE && fscanf(f, "%x", &word) == 1; i++)
        mem[i] = word;
    fclose(f);
}

/* Writes memout.txt in the format of memin.txt, without the zeros at the end. */
void write_memory(const char *name, const uint32_t *mem)
{
    int i, count = MEM_SIZE;
    FILE *f = open_file(name, "w");

    while (count > 0 && mem[count - 1] == 0)
        count--;
    for (i = 0; i < count; i++)
        fprintf(f, "%08x\n", (unsigned int)mem[i]);
    fclose(f);
}

/* Writes regout.txt: the value of F0-F15, one register per line. */
void write_registers(const char *name, const float *regs)
{
    int i;
    FILE *f = open_file(name, "w");

    for (i = 0; i < NUM_REGS; i++)
        fprintf(f, "%f\n", regs[i]);
    fclose(f);
}

/* Writes traceinst.txt: one line per instruction, in the order of issue. */
void write_trace_inst(const char *name, const Sim *sim)
{
    int pc;
    FILE *f = open_file(name, "w");

    for (pc = 0; pc < sim->num_issued; pc++) {
        const InstStatus *inst = &sim->inst[pc];
        fprintf(f, "%08x %d %s %d %d %d %d\n", (unsigned int)inst->word, pc,
                sim->units[inst->unit].name, inst->cycle_issued, inst->cycle_read_operands,
                inst->cycle_execute_end, inst->cycle_write_result);
    }
    fclose(f);
}

/* Prints a register name and a space, or "- " if there is no register. */
static void print_register(FILE *f, int reg)
{
    if (reg == NONE)
        fprintf(f, "- ");
    else
        fprintf(f, "F%d ", reg);
}

/* Prints a unit name and a space, or "- " if there is no unit. */
static void print_unit(FILE *f, const Sim *sim, int unit)
{
    if (unit == NONE)
        fprintf(f, "- ");
    else
        fprintf(f, "%s ", sim->units[unit].name);
}

/* Writes one line of traceunit.txt if the traced unit is busy. */
void write_trace_unit_line(FILE *f, const Sim *sim)
{
    const Unit *u;

    if (sim->trace_unit == NONE || !sim->units[sim->trace_unit].busy)
        return;
    u = &sim->units[sim->trace_unit];
    fprintf(f, "%d %s ", sim->cycle, u->name);
    print_register(f, u->fi);
    print_register(f, u->fj);
    print_register(f, u->fk);
    print_unit(f, sim, u->qj);
    print_unit(f, sim, u->qk);
    fprintf(f, "%s %s\n", u->rj ? "Yes" : "No", u->rk ? "Yes" : "No");
}
