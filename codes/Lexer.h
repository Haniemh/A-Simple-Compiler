#ifndef LEXER_H // conditional compilations(checks whether a macro is not defined)
#define LEXER_H

#include "Error.h"
#include <vector>
#include "llvm/ADT/StringRef.h"        // encapsulates a pointer to a C string and its length
#include "llvm/Support/MemoryBuffer.h" // read-only access to a block of memory, filled with the content of a file

class Lexer;

class Token
{
    friend class Lexer; // Lexer can access private and protected members of Token

public:
    enum TokenKind : unsigned short
    {
        eoi,            // end of input
        unknown,        // in case of error at the lexical level
        ident,          // identifier
        number_int,     // integer literal
        number_float,   // float literal
        arrow,          // ->
        assign,         // =
        eq,             // ==
        neq,            // !=
        gt,             // >
        lt,             // <
        gte,            // >=
        lte,            // <=
        comma,          // ,
        semicolon,      // ;
        colon,          // :
        quote,          // "
        plus,           // +
        plus_plus,      // ++  
        minus_minus,    // --     
        minus,          // -
        star,           // *
        slash,          // /
        mod,            // %
        exp,            // ^
        l_paren,        // (
        r_paren,        // )
        l_brace,        // {      
        r_brace,        // }      
        l_braket,       // [       
        r_braket,       // ]      
        KW_int,         // int
        KW_array,       //array   
        KW_if,          // if     
        KW_else_if,     // else if 
        KW_else,        // else   
        KW_and,         // and
        KW_or,          // or
        KW_to_int,      // to_int            
        KW_to_float,    // to_float          
        KW_to_bool,     // to_bool           
        KW_abs,         // abs               
        KW_length,      // length            
        KW_max,         // max               
        KW_index,       // index             
        KW_find,        // find              
        KW_for ,        //for                
        KW_foreach ,    //foreach            
        KW_in ,         //in                 
        KW_iter,        //iteration          
        KW_print,       //print             
        KW_var,         //var               
        KW_float,       //float             
        KW_bool,        //bool              
        KW_ADD,         //ADD               
        KW_SUB,         //SUB               
        KW_MUL,         //MUL               
        KW_DIV,         //DIV               
        KW_MOD,         //MOD               
        KW_INC,         //INC               
        KW_DEC,         //DEC               
        KW_PLE,         //PLE               
        KW_MIE,         //MIE               
        KW_AND,         //AND               
        KW_OR,          //OR                
        KW_match,       //match                                 
        KW_true,        //true
        KW_false,       //false
    };

private:
    TokenKind Kind;
    llvm::StringRef Text; // points to the start of the text of the token

public:

    int line = 0;         
    int column = 0;   
    std::string lineText;  

    std::string getLineText() const { return lineText; }
    TokenKind getKind() const { return Kind; }
    llvm::StringRef getText() const { return Text; }

    // to test if the token is of a certain kind
    bool is(TokenKind K) const { return Kind == K; }
    bool isOneOf(TokenKind K1, TokenKind K2) const
    {
        return is(K1) || is(K2);
    }
    template <typename... Ts>
    bool isOneOf(TokenKind K1, TokenKind K2, Ts... Ks)
        const { return is(K1) || isOneOf(K2, Ks...); }
    const char* getName() const {
    switch (Kind) {
        case eoi: return "EOI";
        case unknown: return "Unknown";
        case ident: return "Identifier";
        case number_int: return "NumberInteger";
        case number_float: return "NumberFloat";
        case assign: return "Assign";
        case eq: return "Equal";
        case neq: return "NotEqual";
        case gt: return "Greater";
        case lt: return "Less";
        case gte: return "GreaterEqual";
        case lte: return "LessEqual";
        case comma: return "Comma";
        case semicolon: return "Semicolon";
        case colon: return "Colon";
        case arrow: return "Arrow";
        case plus: return "Plus";
        case plus_plus: return "PlusPlus";
        case minus: return "Minus";
        case minus_minus: return "MinusMinus";
        case star: return "Star";
        case slash: return "Slash";
        case mod: return "Mod";
        case exp: return "Exp";
        case l_paren: return "LeftParen";
        case r_paren: return "RightParen";
        case l_brace: return "LeftBrace";
        case r_brace: return "RightBrace";
        case l_braket: return "LeftBracket";
        case r_braket: return "RightBracket";
        case KW_int: return "KW_int";
        case KW_array: return "KW_array";
        case KW_if: return "KW_if";
        case KW_else_if: return "KW_else_if";
        case KW_else: return "KW_else";
        case KW_and: return "KW_and";
        case KW_or: return "KW_or";
        case KW_to_int: return "KW_to_int";
        case KW_to_float: return "KW_to_float";
        case KW_to_bool: return "KW_to_bool";
        case KW_abs: return "KW_abs";
        case KW_length: return "KW_length";
        case KW_max: return "KW_max";
        case KW_index: return "KW_index";
        case KW_find: return "KW_find";
        case KW_for: return "KW_for";
        case KW_foreach: return "KW_foreach";
        case KW_in: return "KW_in";
        case KW_iter: return "KW_iteration";
        case KW_print: return "KW_print";
        case KW_var: return "KW_var";
        case KW_float: return "KW_float";
        case KW_bool: return "KW_bool";
        case KW_ADD: return "KW_ADD";
        case KW_SUB: return "KW_SUB";
        case KW_MUL: return "KW_MUL";
        case KW_DIV: return "KW_DIV";
        case KW_MOD: return "KW_MOD";
        case KW_INC: return "KW_INC";
        case KW_DEC: return "KW_DEC";
        case KW_PLE: return "KW_PLE";
        case KW_MIE: return "KW_MIE";
        case KW_AND: return "KW_AND";
        case KW_OR: return "KW_OR";
        case KW_match: return "KW_match";
        case KW_true: return "KW_true";
        case KW_false: return "KW_false";
        case quote: return "Quote";
        default: return "UnknownToken";
    }
}

};

class Lexer 
{
private:
    std::string Buffer; 
    const char* BufferStart;  
    const char* BufferPtr;  
    unsigned CurrentLine = 1;  
    unsigned CurrentColumn = 0; 

    std::vector<Error> errors;

public:
    Lexer(const llvm::StringRef &Input)
        : Buffer(Input.str()), BufferStart(Buffer.c_str()), BufferPtr(Buffer.c_str())
    {}

    bool hasError() const { return !errors.empty(); }
    void printErrors() const { for (auto &e : errors) e.print(); }

    void next(Token &token); 

    private:
    void reportError(const std::string &msg, int line, int column, const std::string &snippet) {
        errors.push_back({msg, line, column, snippet});
    }

    int getCurrentLine() const {
        int line = 1;
        for (const char* p = BufferStart; p < BufferPtr; ++p)
            if (*p == '\n') ++line;
        return line;
    }

    int getCurrentColumn() const {
        int col = 1;
        const char* p = BufferPtr - 1;
        while (p >= BufferStart && *p != '\n') { ++col; --p; }
        return col;
    }

    std::string getCurrentLineText() const {
        const char* end = BufferPtr;
        while (end < BufferStart + Buffer.size() && *end != '\n') ++end;

        const char* start = BufferPtr;
        while (start > BufferStart && *(start-1) != '\n') --start;

        return std::string(start, end);
    }

    int getLineAt(const char* Pos) const {
        int line = 1;
        for (const char* p = BufferStart; p < Pos; ++p) {
            if (*p == '\n') ++line;
        }
        return line;
    }

    int getColumnAt(const char* Pos) const {
        int col = 1;
        const char* p = Pos - 1;
        while (p >= BufferStart && *p != '\n') { ++col; --p; }
        return col;
    }

    std::string getLineTextAt(const char* Pos) const {
        const char* start = Pos;
        while (start > BufferStart && *(start-1) != '\n') --start;
        const char* end = Pos;
        while (*end && *end != '\n') ++end;
        return std::string(start, end);
    }


    void formToken(Token &Tok, const char *TokEnd, Token::TokenKind Kind);

};

#endif