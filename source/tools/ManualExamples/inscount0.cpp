#include "pin.H"
#include <fstream>
#include <iostream>
#include <unordered_map> // For frequency tracking
#include <queue>         // For std::priority_queue
#include <vector>        // Required backing container for priority_queue


using std::ofstream;
using std::endl;

ofstream TraceFile;

std::unordered_map<VOID*, UINT64> loopFrequencies;

std::unordered_map<VOID*, UINT64> reuse;

UINT64 sum = 0;
UINT64 ccount = 0;

// Instruction counter (to limit trace size)
UINT64 icount = 0;
UINT64 MAX_INS = 100000; // change if needed

// Function to record memory READ
VOID RecordMemRead(VOID *ip, VOID *addr)
{
    if (icount >= MAX_INS) return;

    if(loopFrequencies.find(addr)==loopFrequencies.end()){
        TraceFile << ip << ", Read, " << addr << ", "<< -1 << ", " << 0 << endl;
    }
    else{
        TraceFile << ip << ", Read, " << addr << ", " << icount-loopFrequencies[addr] << ", " << reuse[addr] << endl;
        sum += icount - loopFrequencies[addr];
        ccount++;
    }

    loopFrequencies[addr] = icount;
    reuse[addr]++;

    
}

// Function to record memory WRITE
VOID RecordMemWrite(VOID *ip, VOID *addr)
{
    if (icount >= MAX_INS) return;

    if(loopFrequencies.find(addr)==loopFrequencies.end()){
        TraceFile << ip << ", Write, " << addr << ", "<< -1 <<", "<< 0 << endl;
    }
    else{
        TraceFile << ip << ", Write, " << addr << ", " << icount-loopFrequencies[addr] << ", " << reuse[addr] << endl;
        sum += icount - loopFrequencies[addr];
        ccount++;
    }

    loopFrequencies[addr] = icount;
    reuse[addr]++;
}


// Instruction callback
VOID Instruction(INS ins, VOID *v)
{
    // Count instructions
    INS_InsertCall(ins, IPOINT_BEFORE, (AFUNPTR)+[](){
        icount++;
        if (icount >= MAX_INS)
        {
            PIN_ExitApplication(0);
        }
    }, IARG_END);

    // Memory READ
    if (INS_IsMemoryRead(ins))
    {
        INS_InsertCall(
            ins, IPOINT_BEFORE,
            (AFUNPTR)RecordMemRead,
            IARG_INST_PTR,
            IARG_MEMORYREAD_EA,
            IARG_END
        );
    }

    // Memory WRITE
    if (INS_IsMemoryWrite(ins))
    {
        INS_InsertCall(
            ins, IPOINT_BEFORE,
            (AFUNPTR)RecordMemWrite,
            IARG_INST_PTR,
            IARG_MEMORYWRITE_EA,
            IARG_END
        );
    }

    // Handle instructions with 2 memory reads (rare but important)
    if (INS_HasMemoryRead2(ins))
    {
        INS_InsertCall(
            ins, IPOINT_BEFORE,
            (AFUNPTR)RecordMemRead,
            IARG_INST_PTR,
            IARG_MEMORYREAD2_EA,
            IARG_END
        );
    }
}

// Finalization
VOID Fini(INT32 code, VOID *v)
{
   // TraceFile << sum/ccount << endl;
 std::cout << "Average Reuse Distance: " << (ccount > 0 ? static_cast<double>(sum) / ccount : 0) << endl;
    std::priority_queue< std::pair<UINT64, VOID*> > maxHeap;

    
    for (auto const& pair : reuse) {
        // pair.second is the count, pair.first is the address.
        maxHeap.push({pair.second, pair.first});
    }

    std::cout << "--- TOP 5 BUSIEST MEMORY ADDRESSES ---\n";

    for (int i = 1; i <= 5 && !maxHeap.empty(); i++) {


        std::pair<UINT64, VOID*> topElement = maxHeap.top();


        std::cout << "Rank " << i << ": Address " << topElement.second << std::endl;
        maxHeap.pop();
    }
    TraceFile.close();
}

// Main
int main(int argc, char *argv[])
{
    if (PIN_Init(argc, argv))
    {
        std::cerr << "PIN Init Failed\n";
        return 1;
    }

    TraceFile.open("memtrace.out");

    INS_AddInstrumentFunction(Instruction, 0);
    PIN_AddFiniFunction(Fini, 0);

    PIN_StartProgram();

    return 0;
}