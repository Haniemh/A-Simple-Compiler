#include "Lexer.h"
#include "llvm/Support/raw_ostream.h"

// classifying characters
namespace charinfo
{
    // ignore whitespaces
    LLVM_READNONE inline bool isWhitespace(char c) {
      return c == ' ' || c == '\t' || c == '\f' || c == '\v' ||
               c == '\r' || c == '\n';
    }

    LLVM_READNONE inline bool isDigit(char c)
    {
        return c >= '0' && c <= '9';
    }

    LLVM_READNONE inline bool isLetter(char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    }

    LLVM_READNONE inline bool isSpecialSign(char c)
    {
        return c == '/' || c == '%' || c == '-' || c == '+' || c == '^'
                || c == '*' || c == '<' || c == '>' || c == '=' || c == '!';
    }
}

void Lexer::next(Token &token)
{
    while (*BufferPtr && charinfo::isWhitespace(*BufferPtr))
    {
        if (*BufferPtr == '\n') {
            CurrentLine++;
            CurrentColumn = 0;
        } else {
            CurrentColumn++;
        }
        ++BufferPtr;
    }
    
    // handle comments /* ... */
    if (*BufferPtr == '/' && *(BufferPtr + 1) == '*')
    {
        BufferPtr += 2; // skip /*
        CurrentColumn += 2;
        while (*BufferPtr)
        {
            if (*BufferPtr == '*' && *(BufferPtr + 1) == '/')
            {
                if (*BufferPtr == '\n') {
                    CurrentLine++;
                    CurrentColumn = 0;
                } else {
                    CurrentColumn++;
                }
                
                CurrentColumn += 2;
                BufferPtr += 2; // skip */
                // recursively call next to get the next token after comment
                return next(token);
            }
            if (*BufferPtr == '\n') {
                CurrentLine++;
                CurrentColumn = 0;
            } else {
                CurrentColumn++;
            }
            ++BufferPtr;
        }
        // if we reach here, comment was not closed
        const char* ErrorPos = BufferPtr;
        reportError(
            "Lexical Error: Unterminated comment\n",
            getLineAt(ErrorPos),
            getColumnAt(ErrorPos),
            getLineTextAt(ErrorPos)
        );
        token.Kind = Token::unknown;
        return;
    }
    
    // make sure we didn't reach the end of input
    if (!*BufferPtr)
    {
        token.Kind = Token::eoi;
        token.Text = llvm::StringRef(BufferPtr, 0);
        return;
    }
    // collect characters and check for keywords or ident
    if (charinfo::isLetter(*BufferPtr))
    {
        const char *end = BufferPtr + 1;
        while (charinfo::isLetter(*end) || charinfo::isDigit(*end) || *end == '_')
            ++end;

        if (*end && !charinfo::isWhitespace(*end) &&
            !charinfo::isSpecialSign(*end) &&
            *end != ';' && *end != ',' && *end != ')' &&
            *end != '(' && *end != '{' && *end != '}' &&
            *end != '[' && *end != ']')
        {
            const char* ErrorPos = BufferPtr;
            reportError(
            "Lexical Error: Invalid identifier '" + llvm::StringRef(ErrorPos, end - ErrorPos).str() + "'\n",
            getLineAt(ErrorPos), 
            getColumnAt(ErrorPos), 
            getLineTextAt(ErrorPos)
            );
        }

        llvm::StringRef Name(BufferPtr, end - BufferPtr);
        Token::TokenKind kind;

        if (Name == "print")
            kind = Token::KW_print;
        else if (Name == "var")
            kind = Token::KW_var;
        else if (Name == "int")
            kind = Token::KW_int;
        else if (Name == "float")
            kind = Token::KW_float;
        else if (Name == "bool")
            kind = Token::KW_bool;
        else if (Name == "array")
            kind = Token::KW_array;
        else if (Name == "ADD")
            kind = Token::KW_ADD;
        else if (Name == "SUB")
            kind = Token::KW_SUB;
        else if (Name == "MUL")
            kind = Token::KW_MUL;
        else if (Name == "DIV")
            kind = Token::KW_DIV;
        else if (Name == "MOD")
            kind = Token::KW_MOD;
        else if (Name == "INC")
            kind = Token::KW_INC;
        else if (Name == "DEC")
            kind = Token::KW_DEC;
        else if (Name == "PLE")
            kind = Token::KW_PLE;
        else if (Name == "MIE")
            kind = Token::KW_MIE;
        else if (Name == "AND")
            kind = Token::KW_AND;
        else if (Name == "OR")
            kind = Token::KW_OR;
        else if (Name == "match")
            kind = Token::KW_match;
        else if (Name == "and")
            kind = Token::KW_and;
        else if (Name == "or")
            kind = Token::KW_or;
        else if (Name == "true")
            kind = Token::KW_true;
        else if (Name == "false")
            kind = Token::KW_false;
        else if (Name == "to_int")
            kind = Token::KW_to_int;
        else if (Name == "to_float")
            kind = Token::KW_to_float;
        else if (Name == "to_bool")
            kind = Token::KW_to_bool;
        else if (Name == "abs")
            kind = Token::KW_abs;
        else if (Name == "length")
            kind = Token::KW_length;
        else if (Name == "max")
            kind = Token::KW_max;
        else if (Name == "index")
            kind = Token::KW_index;
        else if (Name == "find")
            kind = Token::KW_find;
        else if (Name == "for")
            kind = Token::KW_for;
        else if (Name == "iteration")
            kind = Token::KW_iter;
        else if (Name == "foreach")
            kind = Token:: KW_foreach;
        else if (Name == "in")
            kind = Token::KW_in;
        else if (Name == "else"){
            if (*BufferPtr == '\n') {
                CurrentLine++;
                CurrentColumn = 0;
            } else {
                CurrentColumn++;
            }
            const char* temp = BufferPtr + (end - BufferPtr);
            while (charinfo::isWhitespace(*temp)) ++temp;
            
            const char* ifStart = temp;
            const char* ifEnd = ifStart + 2;
            if (*ifStart == 'i' && *(ifStart + 1) == 'f') {
                kind = Token::KW_else_if;
                end = ifEnd; 
            } else {
                kind = Token::KW_else;
            }
        }
        else if (Name == "if")
            kind = Token::KW_if;
        else
            kind = Token::ident;
        // generate the token
        formToken(token, end, kind);
        return;
    }
    // check for numbers
    else if (charinfo::isDigit(*BufferPtr) || ((*BufferPtr == '+' || *BufferPtr == '-') && charinfo::isDigit(*(BufferPtr + 1))))
    {
        const char *start = BufferPtr; 
        const char *end = BufferPtr;

        // skip sign
        if (*end == '+' || *end == '-')
            end++;

        // integer part
        while (charinfo::isDigit(*end))
            end++;

        bool isFloat = false;

        // decimal part
        if (*end == '.' && charinfo::isDigit(*(end + 1))) {
            isFloat = true;
            end++; // skip dot
            while (charinfo::isDigit(*end))
                end++;
        }

        // check for invalid trailing characters
        if (charinfo::isLetter(*end) || *end == '_') {
            const char* ErrorPos = BufferPtr;
            reportError(
                "Lexical Error: Invalid number '" + llvm::StringRef(start, end - start).str() + "'\n",
                getLineAt(start),
                getColumnAt(start),
                getLineTextAt(start)
            );// optionally: skip the invalid token
            BufferPtr = end;
            return;
        }

        // form token
        if (isFloat)
            formToken(token, end, Token::number_float);
        else
            formToken(token, end, Token::number_int);

        CurrentColumn += end - start;
        BufferPtr = end;
        return;
    }
    else if (charinfo::isSpecialSign(*BufferPtr))
    {
        const char *end = BufferPtr + 1;
        while (charinfo::isSpecialSign(*end))
            ++end;
        llvm::StringRef Sign(BufferPtr, end - BufferPtr);
        Token::TokenKind kind;
        if (Sign == "=")
            kind = Token::assign;
        else if (Sign == "==")
            kind = Token::eq;
        else if (Sign == "!=")
            kind = Token::neq;
        else if (Sign == ">")
            kind = Token::gt;
        else if (Sign == "<")
            kind = Token::lt;
        else if (Sign == ">=")
            kind = Token::gte;
        else if (Sign == "<=")
            kind = Token::lte;
        else if (Sign == "+")
            kind = Token::plus;
        else if (Sign == "++")
            kind = Token::plus_plus;
        else if (Sign == "--")
            kind = Token::minus_minus;
        else if (Sign == "->") 
            kind = Token::arrow;
        else if (Sign == "-")
            kind = Token::minus;
        else if (Sign == "*")
            kind = Token::star;
        else if (Sign == "/")
            kind = Token::slash;
        else if (Sign == "%")
            kind = Token::mod;
        else if (Sign == "^")
            kind = Token::exp;
        else {
            const char* ErrorPos = BufferPtr;
            reportError(
            "Lexical Error: Unknown operator '" + Sign.str() + "'\n",
            getLineAt(ErrorPos),
            getColumnAt(ErrorPos),
            getLineTextAt(ErrorPos)
        );
        kind = Token::unknown;
        }
        // generate the token
        formToken(token, end, kind);
        return;
    }
    
    else
    {
        switch (*BufferPtr)
            {
    #define CASE(ch, tok)                         \
        case ch:                                  \
            CurrentColumn++;                      \
            formToken(token, BufferPtr + 1, tok); \
            break
            CASE(';', Token::semicolon);
            CASE(':', Token::colon);
            CASE(',', Token::comma);
            CASE('(', Token::l_paren);
            CASE(')', Token::r_paren);
            CASE('{', Token::l_brace);
            CASE('}', Token::r_brace);
            CASE('[', Token::l_braket);
            CASE(']', Token::r_braket);
            CASE('"', Token::quote);
            #undef CASE
            default:
                    const char* ErrorPos = BufferPtr;
                    reportError(
                        "Lexical Error: Invalid character '" + std::string(1, *BufferPtr) + "'\n",
                        getLineAt(ErrorPos),
                        getColumnAt(ErrorPos),
                        getLineTextAt(ErrorPos)
                    );
                    
                    formToken(token, BufferPtr + 1, Token::unknown);
            }
        return;
    }
}

void Lexer::formToken(Token &Tok, const char *TokEnd, Token::TokenKind Kind)
    {
        Tok.Kind = Kind;
        Tok.Text = llvm::StringRef(BufferPtr, TokEnd - BufferPtr);
        Tok.line = CurrentLine;   
        Tok.column = CurrentColumn; 
        CurrentColumn += TokEnd - BufferPtr; 
        BufferPtr = TokEnd;
    }