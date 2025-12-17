#include "Parser.h"
#include "Lexer.h"
#include "Sema.h"
#include "CodeGen.h"

#include <llvm/Support/raw_ostream.h>
#include <fstream>
#include <sstream>
#include <string>

int main(int argc, const char **argv)
{
    if (argc < 2)
    {
        llvm::errs() << "Usage: ./compiler <input_file>\n";
        return 1;
    }

    std::ifstream file(argv[1]);
    if (!file.is_open())
    {
        llvm::errs() << "Error: Cannot open file.\n";
        return 1;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string Input = buffer.str();

    Lexer Lex(Input);
    // Token Tok;           
    // while (true)
    // {
    //     Lex.next(Tok);

    //     llvm::outs() << "TokenKind = " << Tok.getName()
    //                     << " , Text = \"" << Tok.getText() << "\"\n";

    //     if (Tok.getKind() == Token::eoi)
    //         break;
    // }

    Parser P(Lex);

    Program *Tree = P.parse();
    
    Lex.printErrors();
    P.printErrors();

    if (!Tree || P.hasError())
    {
        llvm::errs() << "Syntax errors occurred\n";
        return 1;
    }

    Sema Semantic;
    if (!Semantic.semantic(Tree)) {
        llvm::errs() << "Semantic errors occurred\n";
        return 1;
    }

    CodeGen CodeGenerator;
    CodeGenerator.compile(Tree);

    return 0;
}
