/*
 * Copyright (C) 2004-2021 Intel Corporation.
 * SPDX-License-Identifier: MIT
 */
 
#include <iostream>
#include <fstream>
#include "pin.H"
 
std::ofstream OutFile;
 
// The running count of instructions is kept here
// make it static to help the compiler optimize docount
static UINT64 icount = 0;
// This function is called before every instruction is executed
VOID docount() { icount++; }
 
 
 
// TODO: Use this for assignment
UINT32 writeCount = 0;
ADDRINT mainLow = 0, mainHigh = 0;
 
/* TODO: Start from here
*/
// Pin calls this function every time a new instruction is encountered
VOID Instruction(INS ins, VOID* v)
{
    // Example of callback: Insert a call to docount before every instruction, no arguments are passed
    INS_InsertCall(ins, IPOINT_BEFORE, (AFUNPTR)docount, IARG_END);
 
    //1. Detect whether instrution is Load or Store
 
    //2. Record memory address and a type of memory access 
    // (IMPORTANT: make sure to trace addresses between mainLow and mainHigh)
 
    //3. Write the trace to output file
}
 
KNOB< std::string > KnobInsCountFile(KNOB_MODE_WRITEONCE, "pintool", "i", "icount.out", "specify output file name");
KNOB< std::string > KnobMmeyAccessCountFile(KNOB_MODE_WRITEONCE, "pintool", "m", "memcount.out", "specify output file name");
 
// This function is called when the application exits
VOID Fini(INT32 code, VOID* v)
{
    // Write to a file since std::cout and std::cerr maybe closed by the application
    OutFile.setf(std::ios::showbase);
    OutFile << "Count " << icount << std::endl;
    OutFile.close();
}
 
/* ===================================================================== */
/* Print Help Message                                                    */
/* ===================================================================== */
 
INT32 Usage()
{
    std::cerr << "This tool counts the number of dynamic instructions executed" << std::endl;
    std::cerr << std::endl << KNOB_BASE::StringKnobSummary() << std::endl;
    return -1;
}
 
// tracking range of main body function to avoid address traffic from runtime libraries
VOID Image(IMG img, VOID *v) {
    if (IMG_IsMainExecutable(img)) {
        mainLow = IMG_LowAddress(img);
        mainHigh = IMG_HighAddress(img);
    }
}
 
 
/* ===================================================================== */
/* Main                                                                  */
/* ===================================================================== */
/*   argc, argv are the entire command line: pin -t <toolname> -- ...    */
/* ===================================================================== */
 
int main(int argc, char* argv[])
{
    // Initialize pin
    if (PIN_Init(argc, argv)) return Usage();
 
    OutFile.open(KnobInsCountFile.Value().c_str());
 
    IMG_AddInstrumentFunction(Image, 0);
 
    // Register Instruction to be called to instrument instructions
    INS_AddInstrumentFunction(Instruction, 0);
 
    // Register Fini to be called when the application exits
    PIN_AddFiniFunction(Fini, 0);
 
    // Start the program, never returns
    PIN_StartProgram();
 
    return 0;
}