#ifndef PARSER_H
#define PARSER_H

#include "Error.h"
#include "AST.h"
#include "Lexer.h"
#include "llvm/Support/raw_ostream.h"

class Parser
{
    Lexer &Lex;    // retrieve the next token from the input
    Token Tok;     // stores the next token
    bool HasError; // indicates if an error was detected

    void error()
    {
        llvm::errs() << "Unexpected: " << Tok.getText() << "\n";
        HasError = true;
    }

    // retrieves the next token from the lexer.expect()
    // tests whether the look-ahead is of the expected kind
    void advance() { Lex.next(Tok); }

    bool expect(Token::TokenKind Kind)
    {
        if (Tok.getKind() != Kind)
        {
            error();
            return true;
        }
        return false;
    }

    // retrieves the next token if the look-ahead is of the expected kind
    bool consume(Token::TokenKind Kind)
    {
        if (expect(Kind))
            return true;
        advance();
        return false;
    }

    Program *parseProgram();
    Declaration *parseDec();
    Assignment *parseAssign();
    Expr *parseExpr();
    Expr *parseTerm();
    Expr *parseFinal();
    Expr *parseFactor();
    Expr *parseIdentifierC();
    Logic *parseLogic();
    Logic *parseComparison();
    AST * parseStatement();
    STMs *parseBlock();
    IfStmt *parseIf();                  
    ForStmt  *parseFor();        
    ForeachStmt  *parseForeach();
    Expr *parseMathFunc();     
    Expr *parseArrayFunc();    
    PrintStmt *parsePrint();   
    MatchStmt *parseMatch();   
    void recover();
    void reportError(const std::string &msg, const Token &tok);

public:
    // initializes all members and retrieves the first token
    Parser(Lexer &Lex) : Lex(Lex), HasError(false)
    {
        advance();
    }

    void printErrors() const;

    // get the value of error flag
    bool hasError() { return HasError; }

    Program *parse();
};

#endif