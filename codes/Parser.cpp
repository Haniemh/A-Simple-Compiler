#include "Parser.h"
#include "AST.h"
#include <chrono>
#include <iostream>
#include <string>
#include <sstream>
#include <fstream>
#include <nlohmann/json.hpp>
#include <vector>


inline thread_local int TRACE_DEPTH = 0;
inline void printIndent() {
    for(int i = 0; i < TRACE_DEPTH; i++)
        std::cout << "  ";
}
class TraceScope {
    public:
        TraceScope(const std::string& name)
            : Name(name), Start(std::chrono::high_resolution_clock::now()) 
        {
            printIndent();
            std::cout << "[ENTER] " << Name << "\n";
            TRACE_DEPTH++;
        }

        ~TraceScope() {
            TRACE_DEPTH--;
            auto End = std::chrono::high_resolution_clock::now();
            auto Duration = std::chrono::duration_cast<std::chrono::microseconds>(End - Start).count();

            printIndent();
            std::cout << "[EXIT] " << Name << " took " << Duration << "us\n";
        }

    private:
        std::string Name;
        std::chrono::high_resolution_clock::time_point Start;
};

#define TRACE_UNIQUE_NAME(base) base##__LINE__
#define TRACE_FUNC() TraceScope TRACE_UNIQUE_NAME(_trace_)(__func__)
#define TRACE_FUNC_MSG(msg) TraceScope TRACE_UNIQUE_NAME(_trace_)(std::string(__func__) << " - " << msg)
#define TRACE_FUNC_TOKEN() \
    std::ostringstream TRACE_UNIQUE_NAME(_oss_); \
    TRACE_UNIQUE_NAME(_oss_) << __func__ << " - Token=[" << Tok.getName() \
                                << "] '" << std::string(Tok.getText()) << "'"; \
    TraceScope TRACE_UNIQUE_NAME(_trace_)(TRACE_UNIQUE_NAME(_oss_).str());

bool haveElse;

void Parser::recover() {
    while (!Tok.isOneOf(Token::semicolon, Token::r_brace, Token::eoi))
        advance();
    
}
struct SyntaxError 
{
    std::string message;
    int line;
    int column;
    std::string snippet;
};
std::vector<SyntaxError> errors;
void Parser::reportError(const std::string &msg, const Token &tok) 
{
    SyntaxError e;
    e.message = msg;
    e.line = tok.line;  
    e.column = tok.column;  
    e.snippet = tok.getLineText(); 
    errors.push_back(e);
}

void Parser::printErrors() const 
{
    for (const auto &e : errors) {
        llvm::errs() << "Syntax Error at line " << e.line 
                        << ", column " << e.column << ": " << e.message << "\n";
        llvm::errs() << e.snippet << "\n";

        for (int i = 1; i < e.column; ++i)
            llvm::errs() << " ";
        llvm::errs() << "^\n\n";
    }
}

Program *Parser::parse()
{
    TRACE_FUNC_TOKEN(); 
    Program *Res = parseProgram();
    if (Res) {
        nlohmann::json j = Res->toJson();
        std::ofstream outJson("/home/hana/compiler404/Compiler-Project-main/ast.json");
        if (!outJson) {
            std::cerr << "Cannot open file for writing AST JSON\n";
        } else {
            outJson << j.dump(4);
            outJson.close();
        }

        std::ofstream outDot("/home/hana/compiler404/Compiler-Project-main/ast.dot");
        if (!outDot) {
            std::cerr << "Cannot open file for writing AST DOT\n";
        } else {
            outDot << "digraph AST {\n";
            Res->toDot(outDot);
            outDot << "}\n";
            outDot.close();
        }
    }
    Res->line = Tok.line;
    Res->column = Tok.column;
    return Res;
}

Program *Parser::parseProgram()
{
    TRACE_FUNC();
    llvm::SmallVector<AST *> data;

    while (!Tok.is(Token::eoi))
    {
        switch (Tok.getKind())
        {
        case Token::KW_var:
        case Token::KW_array: {
            Declaration *d = parseDec();
            if (d)
            {
                data.push_back(d);
            }
            if (Tok.is(Token::semicolon)) {
                advance();
                break;
            }
            else{
                reportError( "Syntax Error: Expected ';' , got '" + Tok.getText().str() + "'\n", Tok);
                advance();
                recover();          
            }
        }
        case Token::KW_ADD:
        case Token::KW_SUB:
        case Token::KW_MUL:
        case Token::KW_DIV:
        case Token::KW_MOD:
        case Token::KW_INC:
        case Token::KW_DEC:
        case Token::KW_PLE:
        case Token::KW_MIE:
        case Token::KW_AND:
        case Token::KW_OR: {
            Assignment* a = parseAssign();
            if (a) data.push_back(a);
            if (Tok.is(Token::semicolon)) {
                advance();
                break;
            }
            else{
                reportError( "Syntax Error: Expected ';' , got '" + Tok.getText().str() + "'\n", Tok);
                advance();
                recover();          
            }
        }
        case Token::ident: {
            Assignment* a = parseAssign();
            if (a) data.push_back(a);
            if (Tok.is(Token::semicolon)) {
                advance();
                break;
            }
            else{
                reportError( "Syntax Error: Expected ';' , got '" + Tok.getText().str() + "'\n", Tok);
                advance();
                recover();          
            }
        }
        case Token::KW_if: {
            IfStmt *i = parseIf();
            if (i) data.push_back(i);
            break;
        }
        case Token::KW_for: {
            ForStmt *F = parseFor();
            if (F) data.push_back(F);
            break;
        }
        case Token::KW_foreach: {
            ForeachStmt *fe = parseForeach();
            if (fe) data.push_back(fe);
            break;
        }
        case Token::KW_print: {
            PrintStmt *p = parsePrint();
            if (p) data.push_back(p);
            if (Tok.is(Token::semicolon)) {
                advance();
                break;
            }
            else{
                reportError( "Syntax Error: Expected ';' , got '" + Tok.getText().str() + "'\n", Tok);
                advance();
                recover();          
            }
        }
        case Token::KW_match: {
            MatchStmt *m = parseMatch();
            if (m) data.push_back(m);
            break;
        }
        case Token::KW_to_int:
        case Token::KW_to_float:
        case Token::KW_to_bool:
        case Token::KW_abs: {
            Expr *Res = parseMathFunc();
            if (Res) data.push_back(Res);
            if (Tok.is(Token::semicolon)) {
                advance();
                break;
            }
            else{
                reportError( "Syntax Error: Expected ';' , got '" + Tok.getText().str() + "'\n", Tok);
                advance();
                recover();          
            }
        }
        case Token::KW_length:
        case Token::KW_max:
        case Token::KW_index:
        case Token::KW_find:
        case Token::l_braket: {
            Expr *Res = parseArrayFunc();
            if (Res) data.push_back(Res);
            if (Tok.is(Token::semicolon)) {
                advance();
                break;
            }
            else{
                reportError( "Syntax Error: Expected ';' , got '" + Tok.getText().str() + "'\n", Tok);
                advance();
                recover();          
            }
        }
        default: {
            reportError( "Syntax Error: Unexpected token at top-level, Expected declaration or statement. got '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
            break;
        }
        }
    }

    auto prog = new Program(data);
    prog->line = Tok.line;
    prog->column = Tok.column;
    return prog;
}

Declaration* Parser::parseDec()
{
    TRACE_FUNC_TOKEN(); 
    Declaration::Type VarType;
    llvm::StringRef VarName;
    Expr* Initializer = nullptr;
    std::vector<Expr*> ArrayInitializer;

    if (Tok.is(Token::KW_var)) 
    {
        advance();
        if (!Tok.is(Token::ident)) {
            reportError( "Expected identifier, got '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
        }
        VarName = Tok.getText();
        advance();

        if (Tok.is(Token::KW_int)) VarType = Declaration::Type::Int;
        else if (Tok.is(Token::KW_float)) VarType = Declaration::Type::Float;
        else if (Tok.is(Token::KW_bool)) VarType = Declaration::Type::Bool;
        else {
            reportError( "Expected type (int/float/bool), got '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
        }
        advance();

        if (Tok.is(Token::assign)) {
            advance();
            Initializer = parseExpr();
        }
        auto decl = new Declaration(VarName, VarType, Initializer);
        decl->line = Tok.line;
        decl->column = Tok.column;
        return decl;
    }
    else if (Tok.is(Token::KW_array))
    {
        VarType = Declaration::Type::Array;
        advance();

        if (!Tok.is(Token::ident)) {
            reportError( "Expected identifier after 'array', got '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
        }
        VarName = Tok.getText();
        advance();

        if (Tok.is(Token::assign)) {
            advance();
            if (!Tok.is(Token::l_braket)){
                reportError( "Expected '[', got '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            }
            advance();
            
            Expr* First = parseExpr();

            if (Tok.is(Token::KW_for))
            {
                advance();
                if (!Tok.is(Token::ident)) {
                    reportError( "Expected 'identifier', got '" + Tok.getText().str() + "'\n", Tok);
                    advance();
                    recover();          
                }
                Final* LoopVar = new Final(Final::Ident, Tok.getText());
                advance();

                if (!Tok.is(Token::KW_in)) 
                {
                    reportError( "Expected 'in', got '" + Tok.getText().str() + "'\n", Tok);
                    advance();
                    recover();          
                }
                advance();

                Expr* Source = parseExpr();
                Logic* Cond = nullptr;

                if (Tok.is(Token::KW_if)) {
                    advance();
                    Cond = parseLogic();
                }else{
                    reportError( "Expected 'if', got '" + Tok.getText().str() + "'\n", Tok);
                    advance();
                    recover();          
                }

                if (!Tok.is(Token::r_braket))
                {
                    reportError( "Expected ']', got '" + Tok.getText().str() + "'\n", Tok);
                    advance();
                    recover();          
                }
                advance();

                auto decl = new Declaration(
                        VarName,
                        Declaration::Type::Array,
                        new RangeComprehension(First, LoopVar, Source, Cond)
                );
                decl->line = Tok.line;
                decl->column = Tok.column;
                return decl;
            }

            ArrayInitializer.push_back(First);
            while (!Tok.is(Token::r_braket) && !Tok.is(Token::eoi)) {
                if (Tok.is(Token::comma)) {
                    advance();
                    First = parseExpr();
                }
                else break;
                ArrayInitializer.push_back(First);
            }

            if (!Tok.is(Token::r_braket))
            {
                reportError( "Expected ']', got '" + Tok.getText().str() + "'\n", Tok);
                advance();
                recover();          
            }
            advance();
        }

        auto decl = new Declaration(VarName, ArrayInitializer);
        decl->line = Tok.line;
        decl->column = Tok.column;
        return decl;
    }
    reportError( "Expected 'var' or 'array', got '" + Tok.getText().str() + "'\n", Tok);
    advance();
    recover();  
    return nullptr;        
}

Assignment* Parser::parseAssign()
{
    TRACE_FUNC_TOKEN();
    Expr* E = nullptr;
    Final* F = nullptr;
    Final* F2 = nullptr;
    Final* F3 = nullptr;
    Assignment::AssignKind AK;

    if (Tok.is(Token::KW_ADD) || Tok.is(Token::KW_SUB) || Tok.is(Token::KW_MUL) ||
        Tok.is(Token::KW_DIV) || Tok.is(Token::KW_MOD) || Tok.is(Token::KW_INC) ||
        Tok.is(Token::KW_DEC) || Tok.is(Token::KW_PLE) || Tok.is(Token::KW_MIE) ||
        Tok.is(Token::KW_AND) || Tok.is(Token::KW_OR))
    {
        Token::TokenKind op = Tok.getKind();
        advance();
        F = (Final*)parseFinal();

        if (op == Token::KW_ADD || op == Token::KW_SUB || op == Token::KW_MUL ||
            op == Token::KW_DIV || op == Token::KW_MOD || op == Token::KW_AND || op == Token::KW_OR)
        {
            F2 = (Final*)parseFinal();
            F3 = (Final*)parseFinal();
            Assignment::AssignKind kinds[] = {
                Assignment::ADD_Assign, Assignment::SUB_Assign, Assignment::MUL_Assign,
                Assignment::DIV_Assign, Assignment::MOD_Assign, Assignment::AND_Assign, Assignment::OR_Assign
            };
            int idx = 0;
            switch(op){
                case Token::KW_ADD: idx=0; break;
                case Token::KW_SUB: idx=1; break;
                case Token::KW_MUL: idx=2; break;
                case Token::KW_DIV: idx=3; break;
                case Token::KW_MOD: idx=4; break;
                case Token::KW_AND: idx=5; break;
                case Token::KW_OR:  idx=6; break;
            }
            auto assign = new Assignment(F, F2, F3, kinds[idx]);
            assign->line = Tok.line;
            assign->column = Tok.column;
            return assign;
        }
        else if (op == Token::KW_PLE || op == Token::KW_MIE)
        {
            F2 = (Final*)parseFinal();
            auto assign = new Assignment(F, F2, (op == Token::KW_PLE) ? Assignment::PLE_Assign : Assignment::MIE_Assign);
            assign->line = Tok.line;
            assign->column = Tok.column;
            return assign;
        }
        else if (op == Token::KW_INC || op == Token::KW_DEC)
        {
            auto assign = new Assignment(F, (op == Token::KW_INC) ? Assignment::INC_Assign : Assignment::DEC_Assign);
            assign->line = Tok.line;
            assign->column = Tok.column;
            return assign;
        }
    }

    F = (Final*)parseFinal();

    if (!F)
    {
        reportError( "Expected 'Final', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();          
    }

    if (Tok.is(Token::assign))
        AK = Assignment::Assign;
    else
    {
        reportError( "Expected '=', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();          
    }
    advance();

    if (Tok.is(Token::l_braket))
    {
        advance();
        Expr* Gen = parseExpr();
        if (Tok.is(Token::KW_for))
        {
            advance();
            Final* LoopVar = nullptr;
            if (Tok.is(Token::ident))
            {
                LoopVar = new Final(Final::Ident, Tok.getText());
                advance();
            }

            if (!Tok.is(Token::KW_in))
            {
                reportError( "Expected 'in', got '" + Tok.getText().str() + "'\n", Tok);
                advance();
                recover();          
            }
            advance();

            Expr* Source = parseExpr();
            Logic* Cond = nullptr;
            if (Tok.is(Token::KW_if))
            {
                advance();
                Cond = parseLogic();
            }

            if (!Tok.is(Token::r_braket))
                advance();
            else
                advance();

            auto assign = new Assignment(F, Declaration::Type::Array, new RangeComprehension(Gen, LoopVar, Source, Cond));
            assign->line = Tok.line;
            assign->column = Tok.column;
            return assign;
        }

        std::vector<Expr*> ArrayInitializer;
        ArrayInitializer.push_back(Gen);
        while (Tok.is(Token::comma))
        {
            advance();
            Expr* Next = parseExpr();
            if (Next) ArrayInitializer.push_back(Next);
        }

        if (!Tok.is(Token::r_braket))
            advance();
        else
            advance();

        auto assign = new Assignment(F, Declaration::Type::Array, ArrayInitializer.front());
        assign->line = Tok.line;
        assign->column = Tok.column;
        return assign;
    }

    E = parseExpr();
    if (E) {
        auto assign = new Assignment(F, E, AK);
        assign->line = Tok.line;
        assign->column = Tok.column;
        return assign;
    }

    reportError( "Syntax Error: Invalid assignment syntax near: '" + Tok.getText().str() + "'\n", Tok);
    advance();
    recover();     
    return nullptr;         
}

Expr *Parser::parseExpr()
{
    TRACE_FUNC_TOKEN();
    Expr *Left = parseTerm();
    if (Tok.is(Token::KW_for) || Tok.is(Token::KW_in) || Tok.is(Token::KW_if) || Tok.is(Token::r_braket))
    return Left;
    if (Left == nullptr)
    {
    reportError( "Expected 'Left', skipping token '" + Tok.getText().str() + "'\n", Tok);
    advance();
    recover();
    }

        while (Tok.isOneOf(Token::plus, Token::minus))
        {
            BinaryOp::Operator Op;
            if (Tok.is(Token::plus))
                Op = BinaryOp::Plus;
            else if (Tok.is(Token::minus))
                Op = BinaryOp::Minus;
            else {
                reportError( "Syntax Error: Expected '+' or '-', got '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            }
            advance();
            Expr *Right = parseTerm();
            if (Right == nullptr)
            {
                reportError( "Expected 'Right', skipping token '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
                break;
            }
            auto tmp = new BinaryOp(Op, Left, Right);
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            Left = tmp;
        }
        return Left;
}

Expr *Parser::parseTerm()
{
    TRACE_FUNC_TOKEN();
    Expr* Left = parseFactor();
    if (Left == nullptr)
    {
        reportError( "Expected 'Left', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();
    }
    while (Tok.isOneOf(Token::star, Token::mod, Token::slash))
    {
        BinaryOp::Operator Op;
        if (Tok.is(Token::star))
        Op = BinaryOp::Mul;
        else if (Tok.is(Token::slash))
        Op = BinaryOp::Div;
        else if (Tok.is(Token::mod))
        Op = BinaryOp::Mod;
        else {
        reportError( "Syntax Error: Expected '', '/', or '%' , got '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();
    }
    advance();
    Expr* Right = parseFactor();
    if (Right == nullptr)
    {
        reportError( "Expected 'Right', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();
        break;
    }
        auto tmp = new BinaryOp(Op, Left, Right);
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        Left = tmp;
    }
    return Left;
}

Expr *Parser::parseFactor()
{
    TRACE_FUNC_TOKEN();
    Expr* Left = parseFinal();
    if (Left == nullptr)
    {
    reportError( "Expected 'Left', skipping token '" + Tok.getText().str() + "'\n", Tok);
    advance();
    recover();
    }
    while (Tok.is(Token::exp)) {
    advance();
    Expr* Right = parseFactor();
    if (!Right){
    reportError( "Expected 'Right', skipping token '" + Tok.getText().str() + "'\n", Tok);
    advance();
    recover();
    break;
    }
    auto tmp = new BinaryOp(BinaryOp::Exp, Left, Right);
    tmp->line = Tok.line;
    tmp->column = Tok.column;
    Left = tmp;
    }
    return Left;
}

Expr* Parser::parseFinal()
{
    TRACE_FUNC_TOKEN();
    Expr* core = nullptr;

    if (Tok.is(Token::KW_for) || Tok.is(Token::KW_in) || Tok.is(Token::KW_if) || Tok.is(Token::r_braket)) {
        recover();            
    }

    Final::ValueKind prefix = Final::None;
    if (Tok.is(Token::plus_plus)) {
        prefix = Final::PrefixPlusPlus;
        advance();
    } else if (Tok.is(Token::minus_minus)) {
        prefix = Final::PrefixMinusMinus;
        advance();
    }

    if (Tok.is(Token::number_int)) {
        auto tmp = new Final(Final::NumberInt, Tok.getText());
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        core = tmp;
        advance();
    }
    else if (Tok.is(Token::number_float)) {
        auto tmp = new Final(Final::NumberFloat, Tok.getText());
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        core = tmp;
        advance();
    }
    else if (Tok.is(Token::KW_true) || Tok.is(Token::KW_false)) {
        auto tmp = new Final(Final::Boolean, Tok.getText());
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        core = tmp;
        advance();
    }
    else if (Tok.is(Token::l_paren)) {
        advance();
        Expr* inner = parseExpr();
        if (!consume(Token::r_paren)){
                reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            }
        auto tmp = new Final(inner);
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        core = tmp;
    }
    else if (Tok.isOneOf(Token::KW_abs, Token::KW_to_int,
                        Token::KW_to_float, Token::KW_to_bool))
    {
        core = parseMathFunc();
    }
    else if (Tok.isOneOf(Token::KW_length, Token::KW_max,
                        Token::KW_index, Token::KW_find,
                        Token::l_braket))
    {
        core = parseArrayFunc();
    }
    else if (Tok.is(Token::ident))
    {
        core = parseIdentifierC();
    }
    else {
        reportError( "Syntax Error: Invalid expression or unexpected token, skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    Final::ValueKind postfix = Final::None;
    if (Tok.is(Token::plus_plus)) {
        postfix = Final::PostfixPlusPlus;
        advance();
    } else if (Tok.is(Token::minus_minus)) {
        postfix = Final::PostfixMinusMinus;
        advance();
    }

    if (prefix != Final::None) {
        auto tmp = new Final(prefix, core);
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        return tmp;
    }
    if (postfix != Final::None) {
        auto tmp = new Final(postfix, core);
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        return tmp;
    }

    return core;
}

Expr* Parser::parseIdentifierC()
{
    TRACE_FUNC_TOKEN();
    if (!Tok.is(Token::ident)){
        reportError( "Expected 'identifier', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();
    }
    llvm::StringRef Name = Tok.getText();
    advance(); 

    if (Tok.is(Token::l_braket)) {
        advance(); 
        Expr* idx = parseExpr();
        if (!idx || !Tok.is(Token::r_braket)){
            reportError( "Expected ']', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if(Tok.is(Token::r_braket)) advance(); 
        auto tmp = new ArrayIteration(Name, idx);
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        return tmp;
    }

    auto tmp = new Final(Final::Ident, Name);
    tmp->line = Tok.line;
    tmp->column = Tok.column;
    return tmp;
}

Logic* Parser::parseComparison()
{
    TRACE_FUNC_TOKEN();
    if (Tok.is(Token::l_paren)) {
        advance();  
        Logic* innerLogic = parseLogic();
        if (innerLogic && Tok.is(Token::r_paren)) {
            advance();
            auto tmp = innerLogic;
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            return tmp;
        }

        Expr* innerExpr = parseExpr();
        if (!innerExpr){
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }


        if (!Tok.is(Token::r_paren)){
            reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        advance();
        auto tmp = new Comparison(innerExpr);
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        return tmp;
    }

    Expr* Left = parseExpr();
    if (!Left) {
        reportError( "Expected 'Left', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }
    if (!Tok.isOneOf(Token::eq, Token::neq, Token::gt, Token::lt, Token::gte, Token::lte)) {
        auto tmp = new Comparison(Left); 
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        return tmp;
    }
    Comparison::Operator Op;

    switch (Tok.getKind()) {
        case Token::eq:  Op = Comparison::Equal; break;
        case Token::neq: Op = Comparison::Not_equal; break;
        case Token::gt:  Op = Comparison::Greater; break;
        case Token::lt:  Op = Comparison::Less; break;
        case Token::gte: Op = Comparison::Greater_equal; break;
        case Token::lte: Op = Comparison::Less_equal; break;
        default: {
            auto tmp = new Comparison(Left);
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            return tmp;
        }
    }

    advance(); 

    Expr* Right = parseExpr();
    if (!Right) {
        reportError( "Expected 'Right', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    auto tmp = new Comparison(Left, Right, Op);
    tmp->line = Tok.line;
    tmp->column = Tok.column;
    return tmp;
}

Logic* Parser::parseLogic()
{
    TRACE_FUNC_TOKEN();
    Logic *Left = parseComparison();
    if (Left == nullptr)
    {
    reportError( "Expected 'Left', skipping token '" + Tok.getText().str() + "'\n", Tok);
    advance();
    recover();
    }
    if (!Tok.isOneOf(Token::KW_and, Token::KW_or))
    return Left;
    while (Tok.isOneOf(Token::KW_and, Token::KW_or))
    {
    LogicalExpr::Operator Op;
    if (Tok.is(Token::KW_and))
    Op = LogicalExpr::And;
    else if (Tok.is(Token::KW_or))
    Op = LogicalExpr::Or;
    advance();

        Logic *Right = parseComparison();
        if (Right == nullptr)
        {
            reportError( "Expected 'Right', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }

        auto tmp = new LogicalExpr(Left, Right, Op);
        tmp->line = Tok.line;
        tmp->column = Tok.column;
        Left = tmp;
    }
    return Left;
}

AST* Parser::parseStatement()
{
        TRACE_FUNC();
        if (Tok.is(Token::KW_if)) {
            auto tmp = parseIf();
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            return tmp;
        }
        if (Tok.is(Token::KW_for)) {
            auto tmp = parseFor();
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            return tmp;
        }
        if (Tok.is(Token::KW_foreach)) {
            auto tmp = parseForeach();
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            return tmp;
        }
        if (Tok.is(Token::KW_match)) {
            auto tmp = parseMatch();
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            return tmp;
        }
        if (Tok.is(Token::KW_print)) {
            auto tmp = parsePrint();
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            return tmp;
        }
        if (Tok.is(Token::ident) || Tok.isOneOf(Token::KW_ADD, Token::KW_SUB, Token::KW_MUL, Token::KW_DIV, Token::KW_MOD, Token::KW_INC, Token::KW_DEC, Token::KW_PLE, Token::KW_MIE, Token::KW_AND, Token::KW_OR)) {
            auto tmp = parseAssign();
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            return tmp;
        }
        if (Tok.isOneOf(Token::KW_abs, Token::KW_to_int, Token::KW_to_float, Token::KW_to_bool)) {
            auto tmp = parseMathFunc();
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            return tmp;
        }
        if (Tok.isOneOf(Token::KW_index, Token::KW_find, Token::KW_length, Token::KW_max, Token::l_braket)) {
            auto tmp = parseArrayFunc();
            tmp->line = Tok.line;
            tmp->column = Tok.column;
            return tmp;
        }
        
        reportError( "Syntax Error: Unexpected token  '" + Tok.getText().str() + "' in statement, skipping.\n", Tok);
        advance();
        recover();          
        return nullptr;    
}

STMs* Parser::parseBlock()
{
    TRACE_FUNC_TOKEN();

    if (!Tok.is(Token::l_brace)) {
        reportError( "Expected '{', got '" + Tok.getText().str() + "', auto-recovering\n", Tok);
        recover();          
    }

    advance();

    auto block = new STMs();
    block->line = Tok.line;
    block->column = Tok.column;

    while (!Tok.is(Token::r_brace) && !Tok.is(Token::eoi))
    {
        AST* stmt = parseStatement();

        if (stmt)
            block->add(stmt);
        else {
            reportError( "Skipping invalid statement near: " + Tok.getText().str() + "\n", Tok);
            advance();
            recover();          
        }

        if (Tok.is(Token::semicolon)) 
            advance();
        else{
            reportError( "Syntax Error: Expected ';' , got '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
        }
    }

    if (!Tok.is(Token::r_brace)) {
        reportError( "Expected '}' but got '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();          
    } else {
        advance();
    }

    return block;
}

IfStmt* Parser::parseIf()
{
    TRACE_FUNC();

    if (!Tok.is(Token::KW_if)) {
        reportError( "Expected 'if', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();          
    }
    advance();

    if (!Tok.is(Token::l_paren)) {
        reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();          
    }
    advance();

    Logic* cond = parseLogic();
    if (!cond) {
        reportError( "Failed to parse condition, skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();          
    }

    if (!Tok.is(Token::r_paren)) {
        reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();          
    }
    advance();

    STMs* ifBody = parseBlock();
    if (!ifBody) {
        reportError( "Failed to parse if body, skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();          
    }

    auto ifstmt = new IfStmt(cond, ifBody);
    ifstmt->line = Tok.line;
    ifstmt->column = Tok.column;

    while (Tok.is(Token::KW_else_if))
    {
        advance();
        if (!Tok.is(Token::l_paren)) {
            reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
        }
        advance();
        Logic* elifCond = parseLogic();
        if (!elifCond) {
            reportError( "Failed to parse else-if condition, skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
        }
        if (!Tok.is(Token::r_paren)) {
            reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
        }
        advance();
        STMs* elifBody = parseBlock();
        if (!elifBody) {
            reportError( "Failed to parse else-if body, skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
        }

        auto elifStmt = new ElseIfStmt(elifCond, elifBody);
        elifStmt->line = Tok.line;
        elifStmt->column = Tok.column;
        ifstmt->addElseIf(elifStmt);
    }

    if (Tok.is(Token::KW_else)) {
        advance();
        STMs* elseBody = parseBlock();
        if (!elseBody) {
            reportError( "Failed to parse else body, skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
        }
        ifstmt->setElse(elseBody);
    }

    return ifstmt;
}

ForStmt* Parser::parseFor()
{
    TRACE_FUNC();
    if (!Tok.is(Token::KW_for)){
        reportError( "Expected 'for', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    advance();

    if (!Tok.is(Token::l_paren)){
        reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }
    advance();

    Program* init = nullptr;

    if (!Tok.is(Token::semicolon)) {
        if (Tok.is(Token::KW_int) || Tok.is(Token::KW_float) || Tok.is(Token::KW_bool)) {
            llvm::StringRef name;
            Declaration::Type type;

            if (Tok.is(Token::KW_int)) type = Declaration::Type::Int;
            else if (Tok.is(Token::KW_float)) type = Declaration::Type::Float;
            else if (Tok.is(Token::KW_bool)) type = Declaration::Type::Bool;
            advance();

            if (!Tok.is(Token::ident)){
                reportError( "Expected 'identifier', skipping token '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            }

            name = Tok.getText();
            advance();

            Expr* initExpr = nullptr;
            if (Tok.is(Token::assign)) {
                advance();
                initExpr = parseExpr();
                if (!initExpr){
                    reportError( "Expected '=', skipping token '" + Tok.getText().str() + "'\n", Tok);
                    advance();  
                    recover();          
                }
            }

            if (!Tok.is(Token::semicolon)) {
                reportError( "Expected ';', skipping token '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            } else
                advance();

            auto decl = new Declaration(name, type, initExpr);
            decl->line = Tok.line;
            decl->column = Tok.column;
            init = decl;
        }
        else if (Tok.is(Token::KW_array)) {
            advance();
            if (!Tok.is(Token::ident)){
                reportError( "Expected 'identifier', skipping token '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            }

            llvm::StringRef name = Tok.getText();
            advance();

            std::vector<Expr*> arrayElems;

            if (Tok.is(Token::assign)) {
                advance();
                if (!Tok.is(Token::l_braket)){
                    reportError( "Expected '[', skipping token '" + Tok.getText().str() + "'\n", Tok);
                    advance();  
                    recover();          
                }
                advance();

                while (!Tok.is(Token::r_braket)) 
                {
                    Expr* e = parseExpr();
                    if (!e){
                        reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
                        advance();  
                        recover();          
                    }
                    arrayElems.push_back(e);

                    if (Tok.is(Token::comma)) advance();
                    else break;
                }

                if (!Tok.is(Token::r_braket)){
                    reportError( "Expected ']', skipping token '" + Tok.getText().str() + "'\n", Tok);
                    advance();  
                    recover();          
                }
                advance();
            }

            if (!Tok.is(Token::semicolon)){
                reportError( "Expected ';', skipping token '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            } else
                advance();

            auto decl = new Declaration(name, arrayElems);
            decl->line = Tok.line;
            decl->column = Tok.column;
            init = decl;
        }
        else if (Tok.is(Token::ident)) {
            Final* left = new Final(Final::Ident, Tok.getText());
            left->line = Tok.line;
            left->column = Tok.column;
            advance();

            if (!Tok.is(Token::assign)){
                reportError( "Expected '=', skipping token '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            }

            advance();
            Expr* right = parseExpr();
            if (!right){
                reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            }

            auto assign = new Assignment(left, right, Assignment::Assign);
            assign->line = Tok.line;
            assign->column = Tok.column;
            init = assign;
        }
    }

    Logic* cond = nullptr;
    if (!Tok.is(Token::semicolon)) {
        cond = parseLogic();
        if (!cond){
            reportError( "Expected 'Logic', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
    }

    if (Tok.is(Token::semicolon)) 
        advance();
    else{
        reportError( "Syntax Error: Expected ';' , got '" + Tok.getText().str() + "'\n", Tok);
        advance();
        recover();          
    }

    Assignment* update = nullptr;
    if (!Tok.is(Token::r_paren)) {
        Final* left = nullptr;

        if (Tok.is(Token::plus_plus)) {
            left = new Final(Final::Ident, "");
            left->line = Tok.line;
            left->column = Tok.column;
            advance();
            update = new Assignment(left, Assignment::INC_Assign);
            update->line = Tok.line;
            update->column = Tok.column;
        }
        else if (Tok.is(Token::minus_minus)) {
            left = new Final(Final::Ident, "");
            left->line = Tok.line;
            left->column = Tok.column;
            advance();
            update = new Assignment(left, Assignment::DEC_Assign);
            update->line = Tok.line;
            update->column = Tok.column;
        }
        else if (Tok.is(Token::ident)) {
            left = new Final(Final::Ident, Tok.getText());
            left->line = Tok.line;
            left->column = Tok.column;
            advance();

            if (Tok.is(Token::plus_plus)) {
                advance();
                update = new Assignment(left, Assignment::INC_Assign);
                update->line = Tok.line;
                update->column = Tok.column;
            } else if (Tok.is(Token::minus_minus)) {
                advance();
                update = new Assignment(left, Assignment::DEC_Assign);
                update->line = Tok.line;
                update->column = Tok.column;
            } else if (Tok.is(Token::assign)) {
                advance();
                Expr* right = parseExpr(); 
                if (!right){
                    reportError( "Expected 'Right', skipping token '" + Tok.getText().str() + "'\n", Tok);
                    advance();  
                    recover();          
                }
                update = new Assignment(left, right, Assignment::Assign);
                update->line = Tok.line;
                update->column = Tok.column;
            } else{
                reportError( "Syntax Error: Invalid update expression in 'for' loop, skipping token '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            }

        } else{
            reportError( "Syntax Error: Unexpected token in 'for' update section, skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }

    }

    if (!Tok.is(Token::r_paren)){
        reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    advance();

    STMs* body = parseBlock();
    if (!body){
        reportError( "Expected 'Block', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    auto forstmt = new ForStmt(init, cond, update, body);
    forstmt->line = Tok.line;
    forstmt->column = Tok.column;
    return forstmt;
}

ForeachStmt* Parser::parseForeach()
{
    TRACE_FUNC_TOKEN(); 
    if (!Tok.is(Token::KW_foreach)){
        reportError( "Expected 'foreach', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    advance();

    if (!Tok.is(Token::l_paren)){
        reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    advance();

    if (!Tok.is(Token::ident)){
        reportError( "Expected 'identifier', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    std::string iter = Tok.getText().str();
    advance();

    if (!Tok.is(Token::KW_in)){
        reportError( "Expected 'in', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    advance();

    if (!Tok.is(Token::ident)){
        reportError( "Expected 'identifier', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    std::string arrayName = Tok.getText().str();
    advance();

    if (!Tok.is(Token::r_paren)){
        reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    advance();

    STMs* body = parseBlock();
    if (!body){
        reportError( "Expected 'block', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    auto stmt = new ForeachStmt(iter, arrayName, body);
    stmt->line = Tok.line;
    stmt->column = Tok.column;
    return stmt;
}

Expr *Parser::parseMathFunc()
{
    TRACE_FUNC_TOKEN(); 
    Expr *Arg = nullptr;

    if (Tok.is(Token::KW_to_int))
    {
        advance();
        if (!Tok.is(Token::l_paren)){
            reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        advance();
        Arg = parseExpr();
        if (!Arg) {
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::r_paren)) {
            reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        advance();
        auto func = new ToInt(Arg);
        func->line = Tok.line;
        func->column = Tok.column;
        return func;
    }
    else if (Tok.is(Token::KW_to_float))
    {
        advance();
        if (!Tok.is(Token::l_paren)) {
            reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        advance();
        Arg = parseExpr();
        if (!Arg) {
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::r_paren)) {
            reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        advance();
        auto func = new ToFloat(Arg);
        func->line = Tok.line;
        func->column = Tok.column;
        return func;
    }
    else if (Tok.is(Token::KW_to_bool))
    {
        advance();
        if (!Tok.is(Token::l_paren)){
            reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        advance();
        Arg = parseExpr();
        if (!Arg){
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::r_paren)){
            reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        advance();
        auto func = new ToBool(Arg);
        func->line = Tok.line;
        func->column = Tok.column;
        return func;
    }
    else if (Tok.is(Token::KW_abs))
    {
        advance();
        if (!Tok.is(Token::l_paren)){
            reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        advance();
        Arg = parseExpr();
        if (!Arg){
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::r_paren)){
            reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        advance();
        auto func = new Abs(Arg);
        func->line = Tok.line;
        func->column = Tok.column;
        return func;
    }else{
        reportError( "Syntax Error: Invalid syntax in math function call, skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }
    reportError( "Syntax Error: Expected math function (to_int / to_float / to_bool / abs), skipping token '" + Tok.getText().str() + "'\n", Tok);
    advance();  
    recover();  
    return nullptr;            
}

Expr *Parser::parseArrayFunc()
{
    TRACE_FUNC_TOKEN(); 
    Expr *Arr = nullptr;
    Expr *Pos = nullptr;
    Logic *Cond = nullptr;
    Final *LoopVar = nullptr;
    Expr *GenExpr = nullptr;

    if (Tok.is(Token::KW_length))
    {
        advance();
        if (!Tok.is(Token::l_paren)) {
            reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        Arr = parseExpr();
        if (!Arr) {
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::r_paren)) {
            reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        auto func = new Length(Arr);
        func->line = Tok.line;
        func->column = Tok.column;
        return func;
    }
    else if (Tok.is(Token::KW_max))
    {
        advance();
        if (!Tok.is(Token::l_paren)) {
            reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        Arr = parseExpr();
        if (!Arr) {
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::r_paren)) {
            reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        auto func = new Max(Arr);
        func->line = Tok.line;
        func->column = Tok.column;
        return func;
    }
    else if (Tok.is(Token::KW_index))
    {
        advance();
        if (!Tok.is(Token::l_paren)) {
            reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        Arr = parseExpr();
        if (!Arr) {
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::comma)) {
            reportError( "Expected ',', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        Pos = parseExpr();
        if (!Pos) {
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::r_paren)){
            reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        else
            advance();
        auto func = new Index(Arr, Pos);
        func->line = Tok.line;
        func->column = Tok.column;
        return func;
    }
    else if (Tok.is(Token::KW_find))
    {
        advance();
        if (!Tok.is(Token::l_paren)) {
            reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        Arr = parseExpr();
        if (!Arr) {
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::comma)) {
            reportError( "Expected ',', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        Cond = parseLogic();
        if (!Cond) {
            reportError( "Expected 'Logic', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::r_paren)) {
            reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        auto func = new Find(Arr, Cond);
        func->line = Tok.line;
        func->column = Tok.column;
        return func;
    }
    else if (Tok.is(Token::l_braket))
    {
        advance();
        GenExpr = parseExpr();
        if (!GenExpr) {
            reportError( "Expected 'Expr'', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (!Tok.is(Token::KW_for)) {
            reportError( "Expected 'For', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        if (!Tok.is(Token::ident)) {
            reportError( "Expected 'identifier', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        llvm::StringRef Name = Tok.getText();
        advance();
        LoopVar = new Final(Final::Ident, Name);
        LoopVar->line = Tok.line;
        LoopVar->column = Tok.column;
        if (!Tok.is(Token::KW_in)) {
            reportError( "Expected 'in', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        Arr = parseExpr();
        if (!Arr) {
            reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        if (Tok.is(Token::KW_if))
        {
            advance();
            Cond = parseLogic();
            if (!Cond) {
                reportError( "Expected 'Logic', skipping token '" + Tok.getText().str() + "'\n", Tok);
                advance();  
                recover();          
            }
        }else{
            reportError( "Expected 'If', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();          
        }
        if (!Tok.is(Token::r_braket)) {
            reportError( "Expected ']', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();
        auto func = new RangeComprehension(GenExpr, LoopVar, Arr, Cond);
        func->line = Tok.line;
        func->column = Tok.column;
        return func;
    } else {
        reportError( "Syntax Error: Invalid array expression or range comprehension, skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    reportError( "Syntax Error: Expected array function (index, find, length, max, range comprehensions) , skipping token '" + Tok.getText().str() + "'\n", Tok);
    advance();  
    recover();   
    return nullptr;           
}

PrintStmt *Parser::parsePrint()
{
    TRACE_FUNC();
    if (!Tok.is(Token::KW_print)){
        reportError( "Expected 'print', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }
    advance();

    if (!Tok.is(Token::l_paren)){
        reportError( "Expected '(', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }
    advance();

    Expr* E = parseExpr();
    if (!E){
        reportError( "Expected 'parserExpr', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    if (!Tok.is(Token::r_paren)){
        reportError( "Expected ')', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }
    advance();

    auto stmt = new PrintStmt(E);
    stmt->line = Tok.line;
    stmt->column = Tok.column;
    return stmt;
}

MatchStmt* Parser::parseMatch()
{
    TRACE_FUNC();
    if (!Tok.is(Token::KW_match)){
        reportError( "Expected 'match', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }else
        advance();

    Expr* MatchExpr = parseExpr(); 
    if (!MatchExpr){
        reportError( "Expected 'Expr', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }

    if (!Tok.is(Token::l_brace)){
        reportError( "Expected '{', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }else
        advance();

    llvm::SmallVector<CaseStmt*, 8> Cases;

    while (!Tok.is(Token::r_brace) && !Tok.is(Token::eoi)) {
        Expr* CaseValue = parseExpr();
        if (!CaseValue){
            reportError( "Expected 'Case', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }

        if (!Tok.is(Token::arrow)){
            reportError( "Expected '->', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }else
            advance();

        AST* Body = parseStatement();
        if (!Body){
            reportError( "Expected 'Body', skipping token '" + Tok.getText().str() + "'\n", Tok);
            advance();  
            recover();          
        }
        auto caseStmt = new CaseStmt(CaseValue, Body);
        caseStmt->line = Tok.line;
        caseStmt->column = Tok.column;
        Cases.push_back(caseStmt);

        if (Tok.is(Token::comma)) {
            advance();

            if (!Tok.is(Token::number_int) &&
                !Tok.is(Token::number_float) &&
                !Tok.is(Token::ident))
            {
                reportError("Expected case expression after ',', got '" + Tok.getText().str() + "'\n", Tok);
                recover();
            }
        } else if (!Tok.is(Token::r_brace)) {
            reportError("Expected ','  after case, got '" + Tok.getText().str() + "'\n", Tok);
            advance();
            recover();
        }
    }

    if (!Tok.is(Token::r_brace)){
        reportError( "Expected '}', skipping token '" + Tok.getText().str() + "'\n", Tok);
        advance();  
        recover();          
    }
    advance();

    auto stmt = new MatchStmt(MatchExpr, Cases);
    stmt->line = Tok.line;
    stmt->column = Tok.column;
    return stmt;
}
