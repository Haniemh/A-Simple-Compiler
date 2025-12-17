#include "Sema.h"
#include "AST.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Support/raw_ostream.h"

#include <string>
#include <vector>
#include <optional>
#include "Error.h"

using llvm::StringRef;


namespace nms
{
    enum ValueType
    {
      TY_INT,
      TY_FLOAT,
      TY_BOOL,
      TY_ARRAY,
      TY_UNKNOWN
    };

    static ValueType convertDeclType(Declaration::Type T)
    {
      switch (T)
      {
      case Declaration::Type::Int:
        return TY_INT;
      case Declaration::Type::Float:
        return TY_FLOAT;
      case Declaration::Type::Bool:
        return TY_BOOL;
      case Declaration::Type::Array:
        return TY_ARRAY;
      }
      return TY_UNKNOWN;
    }

    static ValueType literalType(Final *F)
    {
      switch (F->getKind())
      {
      case Final::Boolean:
        return TY_BOOL;
      case Final::NumberInt:
        return TY_INT;
      case Final::NumberFloat:
        return TY_FLOAT;
      default:
        return TY_UNKNOWN;
      }
    }

    struct VarInfo
    {
      ValueType type = TY_UNKNOWN;     // TY_ARRAY if array variable
      bool isArray = false;            // convenience
      ValueType elemType = TY_UNKNOWN; // if array, element type (TY_INT/TY_FLOAT/TY_BOOL/UNKNOWN)
    };

    enum ContextKind
    {
      CTX_CONDITION,
      CTX_BLOCK
    };

    /// auto restore context
    struct ContextGuard
    {
      ContextKind &ctx;
      ContextKind old;
      ContextGuard(ContextKind &c, ContextKind newC) : ctx(c), old(c) { ctx = newC; }
      ~ContextGuard() { ctx = old; }
    };

    /// Scope guard for symbol stack
    struct ScopeGuard
    {
      std::vector<llvm::StringMap<VarInfo>> &stack;
      ScopeGuard(std::vector<llvm::StringMap<VarInfo>> &s) : stack(s) { stack.emplace_back(); }
      ~ScopeGuard() { stack.pop_back(); }
    };

    class SemaChecker : public ASTVisitor
    {
      // stack of symbol maps, back() is current scope
      std::vector<llvm::StringMap<VarInfo>> SymStack;

      bool HasError = false;

      ContextKind Ctx = CTX_BLOCK; // default: inside code blocks

      std::vector<Error> Errors;

    void error(const std::string &msg)
    {
        Errors.push_back({msg, 0, 0, ""});
        HasError = true;
    }

    void error(const std::string &msg, StringRef name)
    {
        Errors.push_back({msg + ": " + name.str(), 0, 0, ""});
        HasError = true;
    }

    void error(const std::string &msg, int line, int column, StringRef snippet)
    {
        Errors.push_back({msg, line, column, snippet.str()});
        HasError = true;
    }

      // helper: find VarInfo by searching scopes from top (current) to bottom (global)
      VarInfo *findVar(StringRef name)
      {
        for (int i = (int)SymStack.size() - 1; i >= 0; --i)
        {
          auto &m = SymStack[i];
          auto it = m.find(name);
          if (it != m.end())
            return &it->second;
        }
        return nullptr;
      }

      // helper: add var to current scope. returns false if redeclared in current scope.
      bool addVarInCurrentScope(StringRef name, const VarInfo &info)
      {
        if (SymStack.empty())
          SymStack.emplace_back();
        auto &curr = SymStack.back();
        if (curr.count(name))
          return false;
        curr[name] = info;
        return true;
      }

  public:
    SemaChecker()
    {
      // create global scope
      SymStack.emplace_back();
    }

    void printErrors() const
      {
          for (auto &e : Errors)
              e.print();
      }

    bool hasError() const { return HasError; }

    ValueType inferExpr(Expr *E)
    {
      if (!E)
        return TY_UNKNOWN;
      if (auto *F = dynamic_cast<Final *>(E))
      {
        if (F->getKind() == Final::Ident)
        {
          StringRef name = F->getVal();
          VarInfo *vi = findVar(name);
          if (!vi)
          {
            error("Use of undeclared variable", F->line, F->column, name);
            return TY_UNKNOWN;
          }
          // if it's an array variable, expression that is identifier alone is its base type (array var), not element
          return vi->type;
        }
        return literalType(F);
      }

      if (auto *B = dynamic_cast<BinaryOp *>(E))
      {

        if (Ctx == CTX_BLOCK)
        {
          switch (B->getOperator())
          {
          case BinaryOp::Plus:
          case BinaryOp::Minus:
          case BinaryOp::Mul:
          case BinaryOp::Div:
          case BinaryOp::Mod:
            error("Arithmetic operators (+,-,*,/,%) are not allowed inside blocks. Use ADD/SUB/MUL/DIV/MOD instead", B->line , B->column, "(+,-,*,/,%)");
            break;
          default:
            break;
          }
        }

        ValueType L = inferExpr(B->getLeft());
        ValueType R = inferExpr(B->getRight());

        /// division/mod by zero
        if (B->getOperator() == BinaryOp::Div || B->getOperator() == BinaryOp::Mod)
        {
          if (auto *Rf = dynamic_cast<Final *>(B->getRight()))
          {
            if (Rf->getKind() == Final::NumberInt && Rf->getVal() == "0")
              error("Division by zero", Rf->line, Rf->column, "0.0");
            if (Rf->getKind() == Final::NumberFloat &&
                (Rf->getVal() == "0" || Rf->getVal() == "0.0"))
              error("Division by zero", Rf->line, Rf->column, "0.0");
          }
        }

        /// boolean ops
        if (B->getOperator() == BinaryOp::And || B->getOperator() == BinaryOp::Or)
        {
          if (L != TY_BOOL || R != TY_BOOL)
            error("Logical AND/OR only allowed for bool", B->line, B->column, "not bool");
          return TY_BOOL;
        }

        if (L == TY_FLOAT || R == TY_FLOAT)
          return TY_FLOAT;
        return TY_INT;
      }

      /// Comparison
      if (auto *C = dynamic_cast<Comparison *>(E))
      {
        inferExpr(C->getLeft());
        inferExpr(C->getRight());
        return TY_BOOL;
      }

      /// LogicalExpr
      if (auto *L = dynamic_cast<LogicalExpr *>(E))
      {
        inferExpr(L->getLeft());
        inferExpr(L->getRight());
        return TY_BOOL;
      }

      /// to_int / to_float / to_bool
      if (auto *T = dynamic_cast<ToInt *>(E))
      {
        inferExpr(T->getValue());
        return TY_INT;
      }
      if (auto *T = dynamic_cast<ToFloat *>(E))
      {
        inferExpr(T->getValue());
        return TY_FLOAT;
      }
      if (auto *T = dynamic_cast<ToBool *>(E))
      {
        inferExpr(T->getValue());
        return TY_BOOL;
      }

      if (auto *A = dynamic_cast<Abs*>(E))
      {
          ValueType t = inferExpr(A->getValue());
          if (t != TY_INT && t != TY_FLOAT)
              error("abs() requires numeric type", A->line, A->column, "abs");
          return t;
      }

      if (auto *L = dynamic_cast<Length*>(E))
      {
          ValueType t = inferExpr(L->getArray());
          if (t != TY_ARRAY)
              error("length() requires array", L->line, L->column, "length");
          return TY_INT;
      }

      if (auto *M = dynamic_cast<Max*>(E))
      {
          ValueType t = inferExpr(M->getArray());
          if (t != TY_ARRAY)
              error("max() requires array", M->line, M->column, "max");
          return TY_INT;
      }

      if (auto *I = dynamic_cast<Index*>(E))
      {
          ValueType t = inferExpr(I->getArray());
          inferExpr(I->getPosition());
          if (t != TY_ARRAY)
              error("index() requires array", I->line, I->column, "index");
          return TY_INT;
      }


      /// find(arr, cond)
      if (auto *F = dynamic_cast<Find *>(E))
      {
        if (inferExpr(F->getArray()) != TY_ARRAY)
          error("find() requires array", F->line, F->column, "find");
        inferExpr(F->getCondition());
        return TY_INT;
      }

      return TY_UNKNOWN;
    }

    void visit(Program &Node) override
    {
        for (AST *child : Node.getChildren())
        {
            if (child)
                child->accept(*this);
        }
    }

    void visit(STMs &Node) override
    {
      // create a new scope per STMs block (so variables declared inside block are scoped)
      ScopeGuard sg(SymStack);
      for (auto *s : Node.getStatements())
      {
        ContextGuard g(Ctx, CTX_BLOCK);
        if (s)
          s->accept(*this);
      }
    }

  void visit(Declaration &Node) override
  {
      StringRef name = Node.getName();
      int line = Node.getLine();
      int column = Node.getColumn();

      // redeclaration check only in current scope
      if (!SymStack.empty() && SymStack.back().count(name))
      {
          error("Variable redeclared", line, column, name);
          return;
      }

      ValueType T = convertDeclType(Node.getVarType());
      VarInfo info;
      info.type = T;
      info.isArray = (T == TY_ARRAY);
      info.elemType = TY_UNKNOWN;

      // analyze initializer to detect element type for arrays
      if (!Node.getArrayInitializer().empty())
      {
          // if array initializer present, set elemType from first element
          Expr *first = Node.getArrayInitializer().front();
          if (auto *F = dynamic_cast<Final *>(first))
          {
              info.elemType = literalType(F);
          }
          // mark as array
          info.type = TY_ARRAY;
          info.isArray = true;
      }
      else if (Node.getInitializer())
      {
          ValueType R = inferExpr(Node.getInitializer());
          // checks for assignment compatibility
          if (T == TY_BOOL && R != TY_BOOL)
              error("Initializer type mismatch for bool", line, column, name);
          if (T == TY_INT && R == TY_FLOAT)
              error("Initializer float → int not allowed", line, column, name);

          // if declared as array but initializer provides single element type, set elemType
          if (T == TY_ARRAY && R != TY_UNKNOWN)
              info.elemType = R;
      }

      // add to current scope
      if (!addVarInCurrentScope(name, info))
      {
          error("Variable redeclared", line, column, name);
          return;
      }
  }

    void visit(Final &Node) override
    {
        int line = Node.getLine();
        int column = Node.getColumn();

        if (Node.getKind() == Final::Ident)
        {
            StringRef name = Node.getVal();
            if (!findVar(name))
                error("Use of undeclared variable", line, column, name);
        }

        /// ++ / --
        if (Node.getKind() == Final::PostfixPlusPlus ||
            Node.getKind() == Final::PostfixMinusMinus ||
            Node.getKind() == Final::PrefixPlusPlus ||
            Node.getKind() == Final::PrefixMinusMinus)
        {
            Expr *inner = Node.getArg1();
            // allow ++ on identifier or array access (Final whose Arg1 is ArrayIteration)
            if (auto *F = dynamic_cast<Final *>(inner))
            {
                // identifier case
                if (F->getKind() == Final::Ident)
                {
                    StringRef name = F->getVal();
                    VarInfo *vi = findVar(name);
                    if (!vi)
                    {
                        error("++/-- on undeclared variable", F->getLine(), F->getColumn(), name);
                        return;
                    }
                    if (vi->type != TY_INT)
                        error("++/-- only valid on int", F->getLine(), F->getColumn(), name);
                    return;
                }

                // array access case: Final with Arg1 being ArrayIteration
                if (F->getArg1())
                {
                    if (auto *AI = dynamic_cast<ArrayIteration *>(F->getArg1()))
                    {
                        StringRef arr = AI->getArrayName();
                        VarInfo *vi = findVar(arr);
                        if (!vi)
                        {
                            error("++/-- on undeclared variable", AI->getLine(), AI->getColumn(), arr);
                            return;
                        }
                        // element type should be int
                        if (vi->elemType != TY_INT && vi->elemType != TY_UNKNOWN)
                            error("++/-- only valid on int array elements", AI->getLine(), AI->getColumn(), arr);
                        return;
                    }
                }
            }

            // also allow ++/-- directly on ArrayIteration (if parser produces that)
            if (auto *AI = dynamic_cast<ArrayIteration *>(inner))
            {
                StringRef arr = AI->getArrayName();
                VarInfo *vi = findVar(arr);
                if (!vi)
                {
                    error("++/-- on undeclared variable", AI->getLine(), AI->getColumn(), arr);
                    return;
                }
                if (vi->elemType != TY_INT && vi->elemType != TY_UNKNOWN)
                    error("++/-- only valid on int array elements", AI->getLine(), AI->getColumn(), arr);
                return;
            }
        }
    }

    void visit(BinaryOp &Node) override
    {
        inferExpr(&Node);
    }

    void visit(Assignment &Node) override 
    {
      Final* L = Node.getLeft();
      int line = L->getLine();
      int column = L->getColumn();
      ValueType LT = TY_UNKNOWN;
      bool isArray = false;

      if (L->getKind() == Final::Ident) {
          VarInfo* vi = findVar(L->getVal());
          if (!vi) {
              error("Assignment to undeclared variable", line, column, L->getVal());
              return;
          }
          isArray = vi->isArray;
          LT = isArray ? vi->elemType : vi->type;
      }

      if (Node.getRight()) {
          ValueType RT = inferExpr(Node.getRight());

          if ((Node.getValueKind() == Assignment::ADD_Assign ||
              Node.getValueKind() == Assignment::SUB_Assign ||
              Node.getValueKind() == Assignment::MUL_Assign ||
              Node.getValueKind() == Assignment::DIV_Assign ||
              Node.getValueKind() == Assignment::MOD_Assign) &&
              (LT == TY_BOOL)) 
          {
              error("Arithmetic operations not allowed on bool", line, column, L->getVal());
          }

          if ((LT == TY_INT && RT == TY_FLOAT) ||
              (LT == TY_BOOL && RT != TY_BOOL)) 
          {
              error("Type mismatch in assignment", line, column, L->getVal());
          }
      }

      if (Node.getRight2()) {
          ValueType R2T = inferExpr(Node.getRight2());

          if ((Node.getValueKind() == Assignment::ADD_Assign ||
              Node.getValueKind() == Assignment::SUB_Assign ||
              Node.getValueKind() == Assignment::MUL_Assign ||
              Node.getValueKind() == Assignment::DIV_Assign ||
              Node.getValueKind() == Assignment::MOD_Assign) &&
              (LT == TY_BOOL)) 
          {
              error("Arithmetic operations not allowed on bool", line, column, L->getVal());
          }
      }

      if (Node.getRight3()) {
          ValueType R3T = inferExpr(Node.getRight3());

          if ((Node.getValueKind() == Assignment::ADD_Assign ||
              Node.getValueKind() == Assignment::SUB_Assign ||
              Node.getValueKind() == Assignment::MUL_Assign ||
              Node.getValueKind() == Assignment::DIV_Assign ||
              Node.getValueKind() == Assignment::MOD_Assign) &&
              (LT == TY_BOOL)) 
          {
              error("Arithmetic operations not allowed on bool", line, column, L->getVal());
          }
      }

      if (Node.getValueKind() == Assignment::DIV_Assign ||
          Node.getValueKind() == Assignment::MOD_Assign)
      {
          auto checkZero = [&](Expr *E)
          {
              if (auto *F = dynamic_cast<Final *>(E))
              {
                  if ((F->getKind() == Final::NumberInt && F->getVal() == "0") ||
                      (F->getKind() == Final::NumberFloat &&
                      (F->getVal() == "0" || F->getVal() == "0.0")))
                  {
                      error("Division by zero", line, column, L->getVal());
                  }
              }
          };

          checkZero(Node.getRight());
          checkZero(Node.getRight2());
          checkZero(Node.getRight3());
      }
    }

    void visit(Comparison &Node) override { inferExpr(&Node); }
    void visit(LogicalExpr &Node) override { inferExpr(&Node); }

    void visit(IfStmt &Node) override
    {
      {
        ContextGuard g(Ctx, CTX_CONDITION);
        inferExpr(Node.getCondition());
      }
      {
        // new scope for if-body
        ScopeGuard sg(SymStack);
        ContextGuard g(Ctx, CTX_BLOCK);
        if (Node.getIfBody())
          Node.getIfBody()->accept(*this);
      }

      for (auto *E : Node.getEleseIfs())
      {
        {
          ContextGuard g(Ctx, CTX_CONDITION);
          inferExpr(E->getCondition());
        }
        {
          ScopeGuard sg(SymStack);
          ContextGuard g(Ctx, CTX_BLOCK);
          if (E->getBody())
            E->getBody()->accept(*this);
        }
      }

      if (Node.getElse())
      {
        ScopeGuard sg(SymStack);
        ContextGuard g(Ctx, CTX_BLOCK);
        Node.getElse()->accept(*this);
      }
    }

    void visit(ElseIfStmt &Node) override
    {
      {
        ContextGuard g(Ctx, CTX_CONDITION);
        inferExpr(Node.getCondition());
      }
      {
        ScopeGuard sg(SymStack);
        ContextGuard g(Ctx, CTX_BLOCK);
        if (Node.getBody())
          Node.getBody()->accept(*this);
      }
    }

    void visit(ElseStmt &Node) override
    {
      ScopeGuard sg(SymStack);
      ContextGuard g(Ctx, CTX_BLOCK);
      if (Node.getBody())
        Node.getBody()->accept(*this);
    }

    void visit(ForStmt &Node) override
    {
      // For introduces its own scope (so loop variable names don't leak)
      ScopeGuard sg(SymStack);

      if (Node.getInit())
      {
        ContextGuard g(Ctx, CTX_BLOCK);
        Node.getInit()->accept(*this);
      }

      {
        ContextGuard g(Ctx, CTX_CONDITION);
        inferExpr(Node.getCondition());
      }

      {
        ContextGuard g(Ctx, CTX_BLOCK);
        if (Node.getUpdate())
          Node.getUpdate()->accept(*this);
        if (Node.getBody())
          Node.getBody()->accept(*this);
      }
    }


    void visit(ForeachStmt &Node) override
    {
        std::string arrNameStr = Node.getArray();
        llvm::StringRef arrName(arrNameStr);

        std::string iterNameStr = Node.getIterator();
        llvm::StringRef iterName(iterNameStr);

        VarInfo *arrVi = findVar(arrName);
        int line = Node.getLine();
        int column = Node.getColumn();

        if (!arrVi)
        {
            error("Foreach on undeclared variable", line, column, arrName);
            return;
        }
        if (!arrVi->isArray)
        {
            error("Foreach target must be array", line, column, arrName);
            return;
        }
        ScopeGuard sg(SymStack);
        auto *itInfoPtr = new VarInfo();
        itInfoPtr->type = arrVi->elemType;
        itInfoPtr->isArray = false;
        itInfoPtr->elemType = TY_UNKNOWN;

        addVarInCurrentScope(iterName, *itInfoPtr);

        ContextGuard g(Ctx, CTX_BLOCK);
        if (Node.getBody())
            Node.getBody()->accept(*this);
    }


    void visit(ArrayIteration &Node) override
    {
        StringRef arr = Node.getArrayName();
        VarInfo *vi = findVar(arr);
        int line = Node.getLine();
        int column = Node.getColumn();

        if (!vi)
            error("Array access on undeclared variable", line, column, arr);
        else if (!vi->isArray)
            error("Variable is not an array", line, column, arr);

        inferExpr(Node.getIndexExpr());
    }

    void visit(PrintStmt &Node) override
    {
      inferExpr(Node.getValue());
    }

    void visit(RangeComprehension &Node) override
    {
      inferExpr(Node.getGeneratorExpr());
      inferExpr(Node.getArray());
      if (Node.getCondition())
        inferExpr(Node.getCondition());
    }

    void visit(Max &Node) override { inferExpr(&Node); }
    void visit(Index &Node) override { inferExpr(&Node); }
    void visit(Find &Node) override
    {
      inferExpr(Node.getArray());
      inferExpr(Node.getCondition());
    }
    void visit(Length &Node) override { inferExpr(&Node); }

    void visit(MatchStmt &Node) override
    {
      inferExpr(Node.getCondition());
      for (auto *C : Node.getCases())
        if (C)
          C->accept(*this);
    }

    void visit(CaseStmt &Node) override
    {
      if (Node.getBody())
        Node.getBody()->accept(*this);
    }

    void visit(ToInt &Node) override { inferExpr(&Node); }
    void visit(ToFloat &Node) override { inferExpr(&Node); }
    void visit(ToBool &Node) override { inferExpr(&Node); }
    void visit(Abs &Node) override { inferExpr(&Node); }

  };

} 


bool Sema::semantic(Program *Tree)
{
    if (!Tree)
        return false;

    nms::SemaChecker checker;
    Tree->accept(checker);

    if (checker.hasError())
    {
        checker.printErrors();
        return false;
    }

    return true;
}
