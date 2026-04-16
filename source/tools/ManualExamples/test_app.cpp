#include <iostream>
using namespace std;

void func() {
        int sum = 0;
    for (int i = 0; i < 10; ++i) {
        sum = i;
    }
}

int main() {
    cout << "--- Starting test program ---" << endl;
    
   func();
    
    cout << "--- Test program finished ---" << endl;
    return 0;
}