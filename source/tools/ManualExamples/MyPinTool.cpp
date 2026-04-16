#include "pin.H"
#include <stdio.h>

FILE * traceFile;
UINT64 memAccessCount = 0;
const UINT64 THRESHOLD = 100000; 

VOID RecordMemRead(VOID * ip, VOID * addr) {
    if (memAccessCount >= THRESHOLD) {
        PIN_ExitApplication(0); 
    }
    fprintf(traceFile, "%p, Read, %p\n", ip, addr);
    memAccessCount++;
}

VOID RecordMemWrite(VOID * ip, VOID * addr) {
    if (memAccessCount >= THRESHOLD) {
        PIN_ExitApplication(0);
    }
    fprintf(traceFile, "%p, Write, %p\n", ip, addr);
    memAccessCount++;
}

VOID Instruction(INS ins, VOID *v) {
    if (INS_IsMemoryRead(ins)) {
        INS_InsertCall(ins, IPOINT_BEFORE, (AFUNPTR)RecordMemRead,
                       IARG_INST_PTR, IARG_MEMORYREAD_EA, IARG_END);
    }
    if (INS_IsMemoryWrite(ins)) {
        INS_InsertCall(ins, IPOINT_BEFORE, (AFUNPTR)RecordMemWrite,
                       IARG_INST_PTR, IARG_MEMORYWRITE_EA, IARG_END);
    }
}

VOID Fini(INT32 code, VOID *v) {
    fprintf(traceFile, "# eof\n");
    fclose(traceFile);
}

int main(int argc, char * argv[]) {
    if (PIN_Init(argc, argv)) return -1;

    traceFile = fopen("trace.txt", "w");
    if (traceFile == NULL) return -1; 
    
    fprintf(traceFile, "PC, Read/Write, Memory Address\n");

    INS_AddInstrumentFunction(Instruction, 0);
    PIN_AddFiniFunction(Fini, 0);

    PIN_StartProgram();
    return 0;
}
