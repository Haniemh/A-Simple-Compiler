#pragma once
#include <string>
#include "llvm/Support/raw_ostream.h"
#include "llvm/ADT/StringRef.h" 
#include "llvm/Support/MemoryBuffer.h" 
#include <llvm/Support/raw_ostream.h>

struct Error {
    std::string message;
    int line;
    int column;
    std::string snippet;

    void print() const {
        llvm::errs() << "Error at line " << line
                        << ", column " << column << ": " << message << "\n";
        llvm::errs() << snippet << "\n";
        for (int i = 1; i < column; ++i)
            llvm::errs() << " ";
        llvm::errs() << "^\n\n";
    }
};
