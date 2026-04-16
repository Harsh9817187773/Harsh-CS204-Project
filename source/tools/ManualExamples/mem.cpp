#include "pin.H"
#include <iostream>
#include <fstream>
#include <map>
#include <string>

using namespace std;

// This is where we'll dump our final memory report when the program finishes.
ofstream OutFile;

// A little package to remember the details of every piece of memory we hand out.
struct AllocNode {
    size_t size;           // How many bytes they asked for
    ADDRINT callerIp;      // The raw memory address of the code that asked for it
    string funcName;       // The name of the function
};

// A scorecard for each function. Tracks what it took vs. what it gave back.
struct FuncStats {
    size_t totalAllocated;
    size_t totalFreed;
    FuncStats() : totalAllocated(0), totalFreed(0) {} 
};

// The leak watch-list. Every time memory is allocated, it goes here. 
// If it's still here when the program ends, it's officially a leak.
// Map to track active memory allocations for leak detection (Address -> AllocNode)
map<ADDRINT, AllocNode> activeAllocations;

// The scoreboard keeping track of every function's lifetime stats.
map<string, FuncStats> functionStats;

// without multi-threaded programs accidentally overwriting each other's data.
struct ThreadState {
    size_t pendingSize;
    ADDRINT pendingIp;
};
map<THREADID, ThreadState> tlsState;

// Keeps threads from crashing into each other when updating our global maps.
PIN_LOCK pinLock;



// Intel Pin calls this right BEFORE the real malloc runs.
// We grab the lock, stash the requested size and the caller's address in our 
// thread-safe holding cell, and then let go so malloc can do its thing.
VOID BeforeMalloc(ADDRINT size, ADDRINT ip, THREADID tid) {
    PIN_GetLock(&pinLock, tid + 1);
    tlsState[tid].pendingSize = size;
    tlsState[tid].pendingIp = ip;
    PIN_ReleaseLock(&pinLock);
}

// Intel Pin calls this right AFTER the real malloc finishes.
// Now we have the actual memory address it handed out (retVal). 
// We grab our stashed info, figure out the function's name, and record the transaction.
VOID AfterMalloc(ADDRINT retVal, THREADID tid) {
    PIN_GetLock(&pinLock, tid + 1);
    
    // Only track it if malloc actually gave us memory (didn't return NULL)
    if (retVal != 0) {
        size_t size = tlsState[tid].pendingSize;
        ADDRINT ip = tlsState[tid].pendingIp;
        string funcName = "Unknown_Function";

        // Translate that raw hex instruction pointer into a readable function name
        PIN_LockClient();
        RTN rtn = RTN_FindByAddress(ip);
        if (RTN_Valid(rtn)) {
            funcName = RTN_Name(rtn);
        }
        PIN_UnlockClient();

        // Add this specific chunk of memory to our leak watch-list
        activeAllocations[retVal] = {size, ip, funcName};
        
        // Add these bytes to the function's running total of allocated memory
        functionStats[funcName].totalAllocated += size;
    }
    PIN_ReleaseLock(&pinLock);
}


// If they are freeing a valid address, we look it up in our watch-list. 
// If we find it, we credit the original function for giving it back, and cross it off the list.
VOID BeforeFree(ADDRINT addr, THREADID tid) {
    if (addr == 0) return; // Ignore free(NULL)

    PIN_GetLock(&pinLock, tid + 1);
    
    // Search for the memory address in our active allocations
    auto it = activeAllocations.find(addr);
    if (it != activeAllocations.end()) {
        
        // Find out who originally asked for this memory and how big it was
        size_t freedSize = it->second.size;
        string allocatingFunc = it->second.funcName;
        
        // Give that function credit for giving the memory back
        functionStats[allocatingFunc].totalFreed += freedSize;
        
        // Cross it off the leak watch-list since it was safely freed
        activeAllocations.erase(it);
    }
    PIN_ReleaseLock(&pinLock);
}

// Pin calls this every time a new chunk of code (like a shared library) loads into memory.
// We search it for "malloc" and "free". If we find them, we inject our interceptors.
VOID ImageLoad(IMG img, VOID *v) {
    
    // Hunt down malloc and attach our Before and After hooks
    RTN mallocRtn = RTN_FindByName(img, "malloc");
    if (RTN_Valid(mallocRtn)) {
        RTN_Open(mallocRtn);
        
        RTN_InsertCall(mallocRtn, IPOINT_BEFORE, (AFUNPTR)BeforeMalloc,
                       IARG_FUNCARG_ENTRYPOINT_VALUE, 0, 
                       IARG_RETURN_IP,                   
                       IARG_THREAD_ID,
                       IARG_END);

        RTN_InsertCall(mallocRtn, IPOINT_AFTER, (AFUNPTR)AfterMalloc,
                       IARG_FUNCRET_EXITPOINT_VALUE,     
                       IARG_THREAD_ID,
                       IARG_END);
        RTN_Close(mallocRtn);
    }

    // Hunt down free and attach our Before hook
    RTN freeRtn = RTN_FindByName(img, "free");
    if (RTN_Valid(freeRtn)) {
        RTN_Open(freeRtn);
        
        RTN_InsertCall(freeRtn, IPOINT_BEFORE, (AFUNPTR)BeforeFree,
                       IARG_FUNCARG_ENTRYPOINT_VALUE, 0, 
                       IARG_THREAD_ID,                   
                       IARG_END);
        RTN_Close(freeRtn);
    }
}

// Pin runs this right before the program dies. Time to print the receipts.
VOID Fini(INT32 code, VOID *v) {
    OutFile << "========================================\n";
    OutFile << "   MemGuard Mid-Term Diagnostic Report  \n";
    OutFile << "========================================\n\n";

    // First, print the scorecard for each function
    OutFile << "--- Memory Lifecycle by Function ---\n";
    for (auto const& [func, stats] : functionStats) {
        OutFile << "Function: " << func 
                << "\n    -> Allocated: " << stats.totalAllocated << " bytes"
                << "\n    -> Freed:     " << stats.totalFreed << " bytes"
                << "\n    -> Net Leaked: " << (stats.totalAllocated - stats.totalFreed) << " bytes\n\n";
    }

    // Next, name and shame the remaining leaks left in our watch-list
    OutFile << "--- Active Leak Details ---\n";
    size_t totalLeakedBytes = 0;
    if (activeAllocations.empty()) {
        OutFile << "Status: Clean. No leaks detected.\n";
    } else {
        for (auto const& [addr, node] : activeAllocations) {
            OutFile << "[LEAK] " << node.size << " bytes at 0x" << hex << addr << dec 
                    << " (Origin: " << node.funcName << ")\n";
            totalLeakedBytes += node.size;
        }
    }
    
    OutFile << "----------------------------------------\n";
    OutFile << "Total Un-freed Memory: " << totalLeakedBytes << " bytes\n";
    OutFile << "========================================\n";
    OutFile.close();
}

// The starting line. We initialize Pin, set up our output file and lock, 
// plug in our hooks, and let it rip.
int main(int argc, char *argv[]) {
    PIN_InitSymbols(); // Turn on symbol reading so we get real function names
    
    if (PIN_Init(argc, argv)) {
        cerr << "Initialization failed" << endl;
        return -1;
    }
    
    OutFile.open("memguard_report.txt");
    PIN_InitLock(&pinLock);

    IMG_AddInstrumentFunction(ImageLoad, 0);
    PIN_AddFiniFunction(Fini, 0);

    PIN_StartProgram();
    return 0;
}