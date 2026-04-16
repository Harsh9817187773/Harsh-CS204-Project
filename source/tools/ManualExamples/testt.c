#include <stdlib.h>
#include <stdio.h>

int main() {
    printf("Running target application...\n");
    void* ptr1 = malloc(128); // Leaked
    void* ptr2 = malloc(256); // Freed
    void* ptr3 = malloc(64);  // Leaked
    
    free(ptr2);
    
    printf("Application finished.\n");
    return 0;
}
