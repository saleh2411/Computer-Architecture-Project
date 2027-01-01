/* main.c - runs the scoreboard simulator on the files given in the command line */
#include <stdio.h>
#include <stdlib.h>
#include "sim.h"

/* Usage: sim.exe cfg.txt memin.txt memout.txt regout.txt traceinst.txt traceunit.txt */
int main(int argc, char *argv[])
{
    static Sim sim;     /* static: starts with zeros and is too big for the stack */
    FILE *trace_unit_file;

    if (argc != 7) {
        printf("Usage: sim.exe cfg.txt memin.txt memout.txt regout.txt traceinst.txt traceunit.txt\n");
        return 1;
    }

    read_config(argv[1], &sim.cfg);
    read_memory(argv[2], sim.mem);
    init_sim(&sim);

    trace_unit_file = open_file(argv[6], "w");  /* written during the run */
    run(&sim, trace_unit_file);
    fclose(trace_unit_file);

    write_memory(argv[3], sim.mem);
    write_registers(argv[4], sim.regs);
    write_trace_inst(argv[5], &sim);
    free(sim.units);
    return 0;
}
