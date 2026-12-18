#include "Process.h"
#include <iostream>

int main(){


    Process srv({JOMAD, "-p","0"});
    std::cout << srv.read_line();
}