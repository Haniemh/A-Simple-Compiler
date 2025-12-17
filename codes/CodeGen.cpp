#include "CodeGen.h"
#include "AST.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/GlobalVariable.h"
#include "llvm/IR/Verifier.h"
#include <vector>
#include <cstdint>

using namespace llvm;

namespace ns {

class ToIRVisitor : public ASTVisitor {
  Module *M;
  LLVMContext &Ctx;
  IRBuilder<> Builder;

  Type *Int32Ty;
  Type *Int64Ty;
  Type *FloatTy;
  Type *Int1Ty;
  Type *Int8PtrTy;

  Constant *Int32Zero;
  Constant *Int32One;
  Constant *FloatZero;
  Constant *BoolTrue;
  Constant *BoolFalse;

  Value *V  ;

  StringMap<AllocaInst*> nameMap;
  StringMap<Type*> typeMap;
  StringMap<Type*> elementTypeMap; 
  Type *lastComprehensionElementType = nullptr;


public:
  ToIRVisitor(Module *mod) : M(mod), Ctx(M->getContext()), Builder(Ctx) {
    Int32Ty = Type::getInt32Ty(Ctx);
    Int64Ty = Type::getInt64Ty(Ctx);
    FloatTy = Type::getFloatTy(Ctx);
    Int1Ty = Type::getInt1Ty(Ctx);
    Int8PtrTy = Type::getInt8PtrTy(Ctx);

    Int32Zero = ConstantInt::get(Int32Ty, 0);
    Int32One  = ConstantInt::get(Int32Ty, 1);
    FloatZero = ConstantFP::get(FloatTy, 0.0);
    BoolTrue  = ConstantInt::get(Int1Ty, 1);
    BoolFalse = ConstantInt::get(Int1Ty, 0);
  }
  
  AllocaInst *CreateEntryBlockAlloca(Function *F, Type *Ty, const Twine &Name) {
  IRBuilder<> Tmp(F->getContext());
  Tmp.SetInsertPoint(&F->getEntryBlock(),
                     F->getEntryBlock().begin());
  return Tmp.CreateAlloca(Ty, nullptr, Name);
}

  // array struct { i32 length; i8* data }
  StructType *getArrayStructType() {
    static StructType *Arr = nullptr;
    if (!Arr) {
      Arr = StructType::create(Ctx, "array_struct");
      Arr->setBody({ Int32Ty, Int8PtrTy });
    }
    return Arr;
  }

  uint64_t getTypeAllocSize(Type *Ty) {
    if (M) return M->getDataLayout().getTypeAllocSize(Ty);
    if (Ty->isIntegerTy(32)) return 4;
    if (Ty->isFloatTy()) return 4;
    return 8;
  }

  void run(Program *Tree) {
    FunctionType *MainFty = FunctionType::get(Int32Ty, {}, false);
    Function *MainFn = Function::Create(MainFty, GlobalValue::ExternalLinkage, "main", M);
    llvm::BasicBlock *BB = llvm::BasicBlock::Create(Ctx, "entry", MainFn);
    Builder.SetInsertPoint(BB);

    Tree->accept(*this);

    Builder.CreateRet(Int32Zero);
  }

  virtual void visit(Program &Node) override {
    for (llvm::SmallVector<AST *>::const_iterator I = Node.begin(), E = Node.end(); I != E; ++I){
        (*I)->accept(*this); 
    }
  }

  virtual void visit(STMs &Node) override {
    for (AST *s : Node.getChildren()) if (s) s->accept(*this);
  }

  
  virtual void visit(Declaration &Node) override {
    llvm::StringRef name = Node.getName();
    Declaration::Type vt = Node.getVarType();

    Function *F = Builder.GetInsertBlock()->getParent();

    if (vt == Declaration::Type::Int) {
      AllocaInst *A = CreateEntryBlockAlloca(F, Int32Ty, name);
      nameMap[name] = A;
      typeMap[name] = Int32Ty;

      if (Node.getInitializer()) {
        Node.getInitializer()->accept(*this);
        Builder.CreateStore(V ? V : Int32Zero, A);
      } else {
        Builder.CreateStore(Int32Zero, A);
      }
      return;
    }

    if (vt == Declaration::Type::Float) {
      AllocaInst *A = CreateEntryBlockAlloca(F, FloatTy, name);
      nameMap[name] = A;
      typeMap[name] = FloatTy;

      if (Node.getInitializer()) {
        Node.getInitializer()->accept(*this);
        Builder.CreateStore(V ? V : FloatZero, A);
      } else {
        Builder.CreateStore(FloatZero, A);
      }
      return;
    }

    if (vt == Declaration::Type::Bool) {
      AllocaInst *A = CreateEntryBlockAlloca(F, Int1Ty, name);
      nameMap[name] = A;
      typeMap[name] = Int1Ty;

      if (Node.getInitializer()) {
        Node.getInitializer()->accept(*this);
        Builder.CreateStore(V ? V : BoolFalse, A);
      } else {
        Builder.CreateStore(BoolFalse, A);
      }
      return;
    }

    // -------- Array --------
if (vt == Declaration::Type::Array) {
  StructType *arrTy = getArrayStructType();
  AllocaInst *A = CreateEntryBlockAlloca(F, arrTy, name);
  nameMap[name] = A;
  typeMap[name] = arrTy;

  Type *elemTy = nullptr;


  const auto &init = Node.getArrayInitializer();
  if (!init.empty()) {
    init[0]->accept(*this);
    elemTy = V ? V->getType() : nullptr;
}


  else if (Node.getInitializer()) {
    Node.getInitializer()->accept(*this); // V = outArr
   elemTy = lastComprehensionElementType;

   Builder.CreateStore(V, A);
  }
  

  if (!elemTy) {
   llvm::errs() << "array declaration: cannot infer element type for "<< name << "\n";
}
  
  elementTypeMap[name] = elemTy;
  // default: length = 0, data = null
  Builder.CreateStore( Int32Zero, Builder.CreateStructGEP(arrTy, A, 0));
  Builder.CreateStore(ConstantPointerNull::get(cast<PointerType>(Int8PtrTy)),Builder.CreateStructGEP(arrTy, A, 1));
  return;
}

  }

  virtual void visit(ArrayIteration &Node) override {
    llvm::StringRef arrName = Node.getArrayName();
    Expr *idxExpr = Node.getIndexExpr();
    AllocaInst *A = nameMap.lookup(arrName);
    StructType *arrStructTy = getArrayStructType();
    idxExpr->accept(*this);
    Value *idx = V;
    Value *dataPtr = Builder.CreateLoad(Int8PtrTy, Builder.CreateInBoundsGEP(arrStructTy, A, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,1) }));
    Type *elemTy = elementTypeMap.lookup(arrName);
    Value *base = Builder.CreateBitCast(dataPtr, PointerType::getUnqual(elemTy));
    Value *eltPtr = Builder.CreateInBoundsGEP(elemTy, base, { idx });
    V = Builder.CreateLoad(elemTy, eltPtr);
  }

  virtual void visit(Final &Node) override {
    switch (Node.getKind()) {
      case Final::Ident: {
        llvm::StringRef nm = Node.getVal();
        AllocaInst *A = nameMap.lookup(nm);
        Type *allocTy = A->getAllocatedType();
        StructType *arrStructTy = getArrayStructType();
        if (allocTy == arrStructTy) { V = A; return; }
        V = Builder.CreateLoad(allocTy, A, nm + ".val");
        return;
      }
      case Final::NumberInt: {
        int intval = 0; Node.getVal().getAsInteger(10, intval);
        V = ConstantInt::get(Int32Ty, intval, true); return;
      }
      case Final::NumberFloat: {
        float f = strtof(Node.getVal().str().c_str(), nullptr);
        V = ConstantFP::get(FloatTy, (double)f); return;
      }
      case Final::Boolean: {
        llvm::StringRef s = Node.getVal(); V = (s == "true") ? BoolTrue : BoolFalse; return;
      }
      case Final::Paren: {
        if (Node.getArg1()) Node.getArg1()->accept(*this);
        return;
      }
    }
  }

  virtual void visit(BinaryOp &Node) override {
    Node.getLeft()->accept(*this); Value *L = V;
    Node.getRight()->accept(*this); Value *R = V;
    Type *t = L->getType();
    switch (Node.getOperator()) {
      case BinaryOp::Plus: V = (t==Int32Ty)? Builder.CreateNSWAdd(L,R) : Builder.CreateFAdd(L,R); break;
      case BinaryOp::Minus: V = (t==Int32Ty)? Builder.CreateNSWSub(L,R) : Builder.CreateFSub(L,R); break;
      case BinaryOp::Mul: V = (t==Int32Ty)? Builder.CreateNSWMul(L,R) : Builder.CreateFMul(L,R); break;
      case BinaryOp::Div: V = (t==Int32Ty)? Builder.CreateSDiv(L,R) : Builder.CreateFDiv(L,R); break;
      case BinaryOp::Mod: if (t==Int32Ty) V = Builder.CreateSRem(L,R);
    }
  }

  virtual void visit(Assignment &Node) override {
    Final *LHS = Node.getLeft();
    llvm::StringRef nm = LHS->getVal();

    AllocaInst *A = nameMap.lookup(nm);
    Type *declTy = typeMap.lookup(nm);

    if (!A || !declTy) {
      llvm::errs() << "Assignment to undeclared variable: " << nm << "\n";
      return;
    }

    // -------- simple assignment: x = expr --------
    if (Node.getValueKind() == Assignment::Assign) {
      Expr *RHS = Node.getRight();
      if (!RHS) {
        llvm::errs() << "Assignment RHS is null for variable: " << nm << "\n";
        return;
      }

      RHS->accept(*this);
      if (!V) {
        llvm::errs() << "Assignment RHS value is null for variable: " << nm << "\n";
        return;
      }

      Builder.CreateStore(V, A);
      return;
    }

    // -------- compound assignment --------
    Value *old = Builder.CreateLoad(declTy, A);
    Value *rhs1 = nullptr;
    Value *rhs2 = nullptr;
    Value *res = nullptr;

    if (Node.getRight2()) {
      Node.getRight2()->accept(*this);
      rhs1 = V;
    }

    if (Node.getRight3()) {
      Node.getRight3()->accept(*this);
      rhs2 = V;
    }

    if (Node.getRight()) {
      Node.getRight()->accept(*this);
      rhs1 = V;
    }

    if (!rhs1 && Node.getValueKind() != Assignment::INC_Assign &&
                Node.getValueKind() != Assignment::DEC_Assign) {
      llvm::errs() << "Assignment operand is null for variable: " << nm << "\n";
      return;
    }
      
    switch (Node.getValueKind()) {

      case Assignment::ADD_Assign:
        if (declTy == Int32Ty)
          res = Builder.CreateNSWAdd(old, rhs1);
        else
          res = Builder.CreateFAdd(old, rhs1);
        break;

      case Assignment::SUB_Assign:
        if (declTy == Int32Ty)
          res = Builder.CreateNSWSub(old, rhs1);
        else
          res = Builder.CreateFSub(old, rhs1);
        break;

      case Assignment::MUL_Assign:
        if (declTy == Int32Ty)
          res = Builder.CreateNSWMul(old, rhs1);
        else
          res = Builder.CreateFMul(old, rhs1);
        break;

      case Assignment::DIV_Assign:
        if (declTy == Int32Ty)
          res = Builder.CreateSDiv(old, rhs1);
        else
          res = Builder.CreateFDiv(old, rhs1);
        break;

      case Assignment::MOD_Assign:
        if (declTy == Int32Ty)
          res = Builder.CreateSRem(old, rhs1);
        else {
          llvm::errs() << "Modulo only valid for int\n";
          return;
        }
        break;

      case Assignment::INC_Assign:
        if (declTy == Int32Ty)
          res = Builder.CreateNSWAdd(old, Int32One);
        else {
          llvm::errs() << "Increment only valid for int\n";
          return;
        }
        break;

      case Assignment::DEC_Assign:
        if (declTy == Int32Ty)
          res = Builder.CreateNSWSub(old, Int32One);
        else {
          llvm::errs() << "Decrement only valid for int\n";
          return;
        }
        break;

      default:
        llvm::errs() << "Unknown assignment operator\n";
        return;
    }

    if (!res) {
      llvm::errs() << "Assignment result is null for variable: " << nm << "\n";
      return;
    }

    Builder.CreateStore(res, A);

  }

  virtual void visit(LogicalExpr &Node) override {
    if (Node.isSingle()) { Node.getLeft()->accept(*this); return; }
    Node.getLeft()->accept(*this); Value *L=V; Node.getRight()->accept(*this); Value *R=V;
    V = (Node.getOperator()==LogicalExpr::And)? Builder.CreateAnd(L,R) : Builder.CreateOr(L,R);
  }

  virtual void visit(Comparison &Node) override {
    if (Node.isSingle()) { Node.getLeft()->accept(*this); return; }
    Node.getLeft()->accept(*this); Value *L=V; Node.getRight()->accept(*this); Value *R=V;
    if (L->getType()==Int32Ty) {
      switch (Node.getOperator()) {
        case Comparison::Equal: V=Builder.CreateICmpEQ(L,R); break;
        case Comparison::Not_equal: V=Builder.CreateICmpNE(L,R); break;
        case Comparison::Less: V=Builder.CreateICmpSLT(L,R); break;
        case Comparison::Greater: V=Builder.CreateICmpSGT(L,R); break;
        case Comparison::Less_equal: V=Builder.CreateICmpSLE(L,R); break;
        case Comparison::Greater_equal: V=Builder.CreateICmpSGE(L,R); break;
        default: break;
      }
    } else if (L->getType()==FloatTy) {
      switch (Node.getOperator()) {
        case Comparison::Equal: V=Builder.CreateFCmpUEQ(L,R); break;
        case Comparison::Not_equal: V=Builder.CreateFCmpUNE(L,R); break;
        case Comparison::Less: V=Builder.CreateFCmpULT(L,R); break;
        case Comparison::Greater: V=Builder.CreateFCmpUGT(L,R); break;
        case Comparison::Less_equal: V=Builder.CreateFCmpULE(L,R); break;
        case Comparison::Greater_equal: V=Builder.CreateFCmpUGE(L,R); break;
        default: break;
      }
    } 
  }

  virtual void visit(ForStmt &Node) override {
    if (Node.getInit()) Node.getInit()->accept(*this);
    Function *F = Builder.GetInsertBlock()->getParent();
    llvm::BasicBlock *CondBB = llvm::BasicBlock::Create(Ctx, "for.cond", F);
    llvm::BasicBlock *BodyBB = llvm::BasicBlock::Create(Ctx, "for.body", F);
    llvm::BasicBlock *AfterBB = llvm::BasicBlock::Create(Ctx, "for.after", F);
    Builder.CreateBr(CondBB);
    Builder.SetInsertPoint(CondBB);
    if (Node.getCondition()) { Node.getCondition()->accept(*this); Builder.CreateCondBr(V, BodyBB, AfterBB); }
    else Builder.CreateBr(BodyBB);
    Builder.SetInsertPoint(BodyBB);
    if (Node.getBody()) Node.getBody()->accept(*this);
    if (Node.getUpdate()) Node.getUpdate()->accept(*this);
    Builder.CreateBr(CondBB);
    Builder.SetInsertPoint(AfterBB);
  }

  virtual void visit(ForeachStmt &Node) override {
    llvm::StringRef arrName = Node.getArray();

  
    std::string iterNameStr = Node.getIterator();
    llvm::StringRef iterName(iterNameStr);

    AllocaInst *ArrA = nameMap.lookup(arrName);
    StructType *arrStructTy = getArrayStructType();
    Type *elemTy = elementTypeMap.lookup(arrName);

    // load len & data
      Value *len = Builder.CreateLoad(Int32Ty, Builder.CreateInBoundsGEP( arrStructTy, ArrA,
        {ConstantInt::get(Int32Ty, 0), ConstantInt::get(Int32Ty, 0)}));

      Value *raw = Builder.CreateLoad( Int8PtrTy, Builder.CreateInBoundsGEP(arrStructTy, ArrA,
        {ConstantInt::get(Int32Ty, 0), ConstantInt::get(Int32Ty, 1)}));

    // create iterator var
      Function *F = Builder.GetInsertBlock()->getParent();

      AllocaInst *iterAlloca = CreateEntryBlockAlloca(F, elemTy, iterNameStr.c_str());

      nameMap[iterName] = iterAlloca;
      typeMap[iterName] = elemTy;

      std::string idxNameStr = iterNameStr + ".idx";
      AllocaInst *idxA = CreateEntryBlockAlloca(F, Int32Ty, idxNameStr.c_str());
      Builder.CreateStore(Int32Zero, idxA);

      llvm::BasicBlock *CondBB = llvm::BasicBlock::Create(Ctx, "foreach.cond", F);
      llvm::BasicBlock *BodyBB = llvm::BasicBlock::Create(Ctx, "foreach.body", F);
      llvm::BasicBlock *AfterBB = llvm::BasicBlock::Create(Ctx, "foreach.after", F);
    
      Builder.CreateBr(CondBB);
      Builder.SetInsertPoint(CondBB);

      Value *idx = Builder.CreateLoad(Int32Ty, idxA);
      Value *cmp = Builder.CreateICmpSLT(idx, len);
      Builder.CreateCondBr(cmp, BodyBB, AfterBB);

      Builder.SetInsertPoint(BodyBB);

      Value *base = Builder.CreateBitCast(raw, PointerType::getUnqual(elemTy));
      Value *eltPtr = Builder.CreateInBoundsGEP(elemTy, base, idx);
      Value *elt = Builder.CreateLoad(elemTy, eltPtr);

      Builder.CreateStore(elt, iterAlloca);

      if (Node.getBody()) Node.getBody()->accept(*this);

      Value *next = Builder.CreateNSWAdd(idx, ConstantInt::get(Int32Ty, 1));
      Builder.CreateStore(next, idxA);

      Builder.CreateBr(CondBB);
      Builder.SetInsertPoint(AfterBB);

      nameMap.erase(iterName);
      typeMap.erase(iterName);
  }

  virtual void visit(ElseIfStmt &Node) override { if (Node.getBody()) Node.getBody()->accept(*this); }
  virtual void visit(ElseStmt &Node) override { if (Node.getBody()) Node.getBody()->accept(*this); }

  virtual void visit(IfStmt &Node) override {
    Function *F = Builder.GetInsertBlock()->getParent();
    std::vector<Logic*> conds; std::vector<STMs*> bodies;
    conds.push_back(Node.getCondition()); bodies.push_back(Node.getIfBody());
    for (ElseIfStmt* ei : Node.getEleseIfs()) {
        conds.push_back(ei->getCondition()); 
        bodies.push_back(ei->getBody());
    }
    STMs *elseBody = Node.getElse();

    llvm::BasicBlock *afterBB = llvm::BasicBlock::Create(Ctx, "if.after", F);
    // evaluate first condition
    conds[0]->accept(*this);
    
    // prepare blocks
    std::vector<llvm::BasicBlock*> bodyBBs; std::vector<llvm::BasicBlock*> condBBs;
    for (size_t i=0;i<conds.size();++i) { 
      bodyBBs.push_back(llvm::BasicBlock::Create(Ctx, "if.body", F)); 
      if (i+1<conds.size()) condBBs.push_back(llvm::BasicBlock::Create(Ctx, "if.elif.cond", F));
    }
    llvm::BasicBlock *elseBB = elseBody? llvm::BasicBlock::Create(Ctx, "if.else", F) : nullptr;
    Builder.CreateCondBr(V, bodyBBs[0], condBBs.empty() ? (elseBB? elseBB: afterBB) : condBBs[0]);
    for (size_t i=0;i<bodyBBs.size();++i) {
      Builder.SetInsertPoint(bodyBBs[i]);
      if (bodies[i]) bodies[i]->accept(*this); 
      Builder.CreateBr(afterBB);
    }
    if (elseBB) {
       Builder.SetInsertPoint(elseBB);
       elseBody->accept(*this); 
       Builder.CreateBr(afterBB); }
    Builder.SetInsertPoint(afterBB);
  }

  virtual void visit(PrintStmt &Node) override {
    if (!Node.getValue()) return; Node.getValue()->accept(*this);
    if (V->getType()==Int32Ty) {
      Constant *fmt = ConstantDataArray::getString(Ctx, "%d", true);
      GlobalVariable *gv = new GlobalVariable(*M, fmt->getType(), true, GlobalValue::PrivateLinkage, fmt, ".fmt_i");
      Value *fmtPtr = Builder.CreateInBoundsGEP(gv->getValueType(), gv, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) });
      FunctionType *printfTy = FunctionType::get(Int32Ty, { Int8PtrTy }, true);
      Function *printfFn = cast<Function>(M->getOrInsertFunction("printf", printfTy).getCallee());
      Builder.CreateCall(printfFn, { fmtPtr, V });
    } 
    else if (V->getType()==FloatTy) {
      Value *dbl = Builder.CreateFPExt(V, Type::getDoubleTy(Ctx));
      Constant *fmt = ConstantDataArray::getString(Ctx, "%f", true);
      GlobalVariable *gv = new GlobalVariable(*M, fmt->getType(), true, GlobalValue::PrivateLinkage, fmt, ".fmt_f");
      Value *fmtPtr = Builder.CreateInBoundsGEP(gv->getValueType(), gv, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) });
      FunctionType *printfTy = FunctionType::get(Int32Ty, { Int8PtrTy }, true);
      Function *printfFn = cast<Function>(M->getOrInsertFunction("printf", printfTy).getCallee());
      Builder.CreateCall(printfFn, { fmtPtr, dbl });
    } 
    else if (V->getType()==Int1Ty) {
      Value *asInt = Builder.CreateZExt(V, Int32Ty);
      Constant *fmt = ConstantDataArray::getString(Ctx, "%d", true);
      GlobalVariable *gv = new GlobalVariable(*M, fmt->getType(), true, GlobalValue::PrivateLinkage, fmt, ".fmt_b");
      Value *fmtPtr = Builder.CreateInBoundsGEP(gv->getValueType(), gv, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) });
      FunctionType *printfTy = FunctionType::get(Int32Ty, { Int8PtrTy }, true);
      Function *printfFn = cast<Function>(M->getOrInsertFunction("printf", printfTy).getCallee());
      Builder.CreateCall(printfFn, { fmtPtr, asInt });
    }
     else if (PointerType *pt = dyn_cast<PointerType>(V->getType())) {
      if (pt->getElementType()==getArrayStructType()) {
        Value *len = Builder.CreateLoad(Int32Ty, Builder.CreateInBoundsGEP(pt->getElementType(), V, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) }));
        Constant *fmt = ConstantDataArray::getString(Ctx, "<array len=%d>", true);
        GlobalVariable *gv = new GlobalVariable(*M, fmt->getType(), true, GlobalValue::PrivateLinkage, fmt, ".fmt_arr");
        Value *fmtPtr = Builder.CreateInBoundsGEP(gv->getValueType(), gv, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) });
        FunctionType *printfTy = FunctionType::get(Int32Ty, { Int8PtrTy }, true);
        Function *printfFn = cast<Function>(M->getOrInsertFunction("printf", printfTy).getCallee());
        Builder.CreateCall(printfFn, { fmtPtr, len });
      }   
    }
  }

  virtual void visit(MatchStmt &Node) override {
    Node.getCondition()->accept(*this);
    Value *matchVal = V;
    const auto &cases = Node.getCases();
    Function *F = Builder.GetInsertBlock()->getParent();
    llvm::BasicBlock *afterBB = llvm::BasicBlock::Create(Ctx, "match.after", F);
    std::vector<llvm::BasicBlock*> caseBBs;
    for (size_t i = 0; i < cases.size(); ++i)
        caseBBs.push_back(llvm::BasicBlock::Create(Ctx, "match.case", F));
    llvm::BasicBlock *curCond = llvm::BasicBlock::Create(Ctx, "match.cond0", F);
    Builder.CreateBr(curCond);

    for (size_t i = 0; i < cases.size(); ++i) {
        Builder.SetInsertPoint(curCond);
        CaseStmt *cs = cases[i];
        Value *cmp = nullptr;

        switch (cs->getType()) {
            case CaseStmt::ValueType::Int:
                cmp = Builder.CreateICmpEQ(matchVal, ConstantInt::get(Int32Ty, cs->getIntValue()));
                break;
            case CaseStmt::ValueType::Float:
                cmp = Builder.CreateFCmpUEQ(matchVal, ConstantFP::get(FloatTy, cs->getFloatValue()));
                break;
            case CaseStmt::ValueType::Bool:
                cmp = Builder.CreateICmpEQ(matchVal, ConstantInt::get(Int1Ty, cs->getBoolValue()));
                break;
            case CaseStmt::ValueType::Identifier: {
                auto varName = cs->getIdentifier();
                Value *varVal = nameMap[varName];
                if (!varVal) break;
                if (varVal->getType()->isFloatTy())
                    cmp = Builder.CreateFCmpUEQ(matchVal, varVal);
                else
                    cmp = Builder.CreateICmpEQ(matchVal, varVal);
                break;
            }
        }
        llvm::BasicBlock *nextCond =
          (i + 1 < cases.size())
          ? llvm::BasicBlock::Create(Ctx, "match.cond.next", F)
          : afterBB;

        Builder.CreateCondBr(cmp, caseBBs[i], nextCond);
        Builder.SetInsertPoint(caseBBs[i]);
        if (cs->getBody()) cs->getBody()->accept(*this);
        Builder.CreateBr(afterBB);
        if ((i + 1) < cases.size()) curCond = llvm::BasicBlock::Create(Ctx, "match.cond.next", F);
        Builder.SetInsertPoint(curCond);
    }

    Builder.SetInsertPoint(afterBB);
  }


  virtual void visit(ToInt &Node) override {
     Node.getValue()->accept(*this);
  }
  virtual void visit(ToFloat &Node) override {
     Node.getValue()->accept(*this);
   }
  virtual void visit(ToBool &Node) override { 
    Node.getValue()->accept(*this); 
  }
  virtual void visit(Abs &Node) override {
     Node.getValue()->accept(*this); 
  }

  virtual void visit(Length &Node) override {
    Expr *arr = Node.getArray();
    if (Final *f = dynamic_cast<Final*>(arr)) {
      llvm::StringRef nm = f->getVal(); AllocaInst *A = nameMap.lookup(nm);
      StructType *arrStructTy = getArrayStructType(); 
      V = Builder.CreateLoad(Int32Ty, Builder.CreateInBoundsGEP(arrStructTy, A, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) })); 
      return;
    }
    arr->accept(*this);
    if (PointerType *pt = dyn_cast<PointerType>(V->getType())) {
       if (pt->getElementType()==getArrayStructType()) { 
        V = Builder.CreateLoad(Int32Ty, Builder.CreateInBoundsGEP(pt->getElementType(), V, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) }));
         return;
        } 
      }
  }

 virtual void visit(Max &Node) override {
  Expr *arrExpr = Node.getArray();

  if (Final *f = dynamic_cast<Final*>(arrExpr)) {
    llvm::StringRef nm = f->getVal();
    AllocaInst *A = nameMap.lookup(nm);
    if (!A) {
      llvm::errs() << "max(): unknown array " << nm << "\n";
      return;
    }

    StructType *arrStructTy = getArrayStructType();

    Type *elemTy = elementTypeMap.lookup(nm);
    if (!elemTy) {
      elemTy = Int32Ty;
    }

    Function *F = Builder.GetInsertBlock()->getParent();

    AllocaInst *idxA =CreateEntryBlockAlloca(F, Int32Ty, "max.idx");
    Builder.CreateStore(Int32Zero, idxA);

    AllocaInst *maxA =CreateEntryBlockAlloca(F, elemTy, "max.val");

    Value *len = Builder.CreateLoad(Int32Ty, Builder.CreateInBoundsGEP( arrStructTy, A, { ConstantInt::get(Int32Ty,0),
      ConstantInt::get(Int32Ty,0) }));

    Value *raw = Builder.CreateLoad(Int8PtrTy,Builder.CreateInBoundsGEP( arrStructTy, A, { ConstantInt::get(Int32Ty,0),
      ConstantInt::get(Int32Ty,1) }));

    Value *base =Builder.CreateBitCast(raw, PointerType::getUnqual(elemTy));

    Value *firstPtr = Builder.CreateInBoundsGEP(elemTy, base,{ ConstantInt::get(Int32Ty,0) });

    Value *first =Builder.CreateLoad(elemTy, firstPtr);

    Builder.CreateStore(first, maxA);

    llvm::BasicBlock *cond =llvm::BasicBlock::Create(Ctx, "max.cond", F);
    llvm::BasicBlock *body =llvm::BasicBlock::Create(Ctx, "max.body", F);
    llvm::BasicBlock *after =llvm::BasicBlock::Create(Ctx, "max.after", F);

    Builder.CreateBr(cond);
    Builder.SetInsertPoint(cond);

    Value *i = Builder.CreateLoad(Int32Ty, idxA);
    Value *cmp = Builder.CreateICmpSLT(i, len);
    Builder.CreateCondBr(cmp, body, after);

    Builder.SetInsertPoint(body);

    Value *ptr =Builder.CreateInBoundsGEP(elemTy, base, { i });
    Value *cur =Builder.CreateLoad(elemTy, ptr);

    Value *curMax =Builder.CreateLoad(elemTy, maxA);

    Value *gt =(elemTy == Int32Ty) ? Builder.CreateICmpSGT(cur, curMax) : Builder.CreateFCmpUGT(cur, curMax);

    Value *nmv =Builder.CreateSelect(gt, cur, curMax);

    Builder.CreateStore(nmv, maxA);

    Value *inc = Builder.CreateNSWAdd(i, ConstantInt::get(Int32Ty,1));
    Builder.CreateStore(inc, idxA);

    Builder.CreateBr(cond);

    Builder.SetInsertPoint(after);

    V = Builder.CreateLoad(elemTy, maxA);
    return;
  }

  llvm::errs() << "max(): unsupported array expression\n";
}

virtual void visit(Index &Node) override {
  Node.getPosition()->accept(*this);
  Value *pos = V;
  if (!pos) {
    llvm::errs() << "index(): position is null\n";
    return;
  }

  // only support array identifier
  if (Final *f = dynamic_cast<Final*>(Node.getArray())) {
    StringRef nm = f->getVal();

    AllocaInst *A = nameMap.lookup(nm);
    if (!A) {
      llvm::errs() << "index(): unknown array " << nm << "\n";
      return;
    }

    StructType *arrStructTy = getArrayStructType();
    Type *elemTy = elementTypeMap.lookup(nm);

    if (!elemTy) {
      llvm::errs() << "index(): element type unknown for array " << nm << "\n";
      return;
    }

    Value *raw = Builder.CreateLoad(  Int8PtrTy,  Builder.CreateInBoundsGEP(arrStructTy,A,{ ConstantInt::get(Int32Ty,0),
      ConstantInt::get(Int32Ty,1) } ) );

    Value *base = Builder.CreateBitCast(raw, PointerType::getUnqual(elemTy));

    Value *eltPtr = Builder.CreateInBoundsGEP(elemTy, base, { pos });

    V = Builder.CreateLoad(elemTy, eltPtr);
    return;
  }
  
  llvm::errs() << "index(): unsupported array expression\n";
}

 virtual void visit(Find &Node) override {
  Expr *arrE = Node.getArray();
  Logic *cond = Node.getCondition();

  Final *f = dynamic_cast<Final*>(arrE);
  if (!f) {
    return;
  }

  llvm::StringRef nm = f->getVal();
  AllocaInst *A = nameMap.lookup(nm);
  if (!A) {
      return;
  }

  StructType *arrStructTy = getArrayStructType();

  // ✅ فقط یک بار تعریف
  Type *elemTy = elementTypeMap.lookup(nm);
  if (!elemTy) {
    llvm::errs() << "find(): element type unknown for array " << nm << "\n";
    return;
  }

  Value *len = Builder.CreateLoad(
    Int32Ty,
    Builder.CreateInBoundsGEP(arrStructTy, A,
      { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) })
  );

  Value *raw = Builder.CreateLoad(
    Int8PtrTy,
    Builder.CreateInBoundsGEP(arrStructTy, A,
      { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,1) })
  );

  Value *base = Builder.CreateBitCast(
    raw, PointerType::getUnqual(elemTy)
  );

  Function *F = Builder.GetInsertBlock()->getParent();

  AllocaInst *idxA = CreateEntryBlockAlloca(F, Int32Ty, "find.idx");
  Builder.CreateStore(Int32Zero, idxA);

  BasicBlock *condBB  = BasicBlock::Create(Ctx, "find.cond", F);
  BasicBlock *bodyBB  = BasicBlock::Create(Ctx, "find.body", F);
  BasicBlock *nextBB  = BasicBlock::Create(Ctx, "find.next", F);
  BasicBlock *afterBB = BasicBlock::Create(Ctx, "find.after", F);

  Builder.CreateBr(condBB);

  // cond
  Builder.SetInsertPoint(condBB);
  Value *i = Builder.CreateLoad(Int32Ty, idxA);
  Value *cmp = Builder.CreateICmpSLT(i, len);
  Builder.CreateCondBr(cmp, bodyBB, afterBB);

  // body
  Builder.SetInsertPoint(bodyBB);
  Value *eltPtr = Builder.CreateInBoundsGEP(elemTy, base, { i });
  Value *elt = Builder.CreateLoad(elemTy, eltPtr);

  AllocaInst *tmp = CreateEntryBlockAlloca(F, elemTy, "_find_val");
  Builder.CreateStore(elt, tmp);

  nameMap["_find_val"] = tmp;
  typeMap["_find_val"] = elemTy;

  cond->accept(*this);
  Value *condV = V;

  nameMap.erase("_find_val");
  typeMap.erase("_find_val");

  Builder.CreateCondBr(condV, afterBB, nextBB);

  // next
  Builder.SetInsertPoint(nextBB);
  Value *inc = Builder.CreateNSWAdd(i, ConstantInt::get(Int32Ty, 1));
  Builder.CreateStore(inc, idxA);
  Builder.CreateBr(condBB);

  // after
  Builder.SetInsertPoint(afterBB);
  V = elt;   // نتیجه find
}


  virtual void visit(RangeComprehension &Node) override {
    Expr *src = Node.getArray();
    Final *loopVar = Node.getLoopVar(); 
    Expr *gen = Node.getGeneratorExpr(); 
    Logic *cond = Node.getCondition();
    Final *srcF = dynamic_cast<Final*>(src); 
    llvm::StringRef srcName = srcF->getVal();
    AllocaInst *srcA = nameMap.lookup(srcName); 
    StructType *arrStructTy = getArrayStructType();
    Type *elemTy = elementTypeMap.lookup(srcName);
    Value *srcLen = Builder.CreateLoad(Int32Ty, Builder.CreateInBoundsGEP(arrStructTy, srcA, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) }));
    Value *srcRaw = Builder.CreateLoad(Int8PtrTy, Builder.CreateInBoundsGEP(arrStructTy, srcA, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,1) }));
    Value *srcBase = Builder.CreateBitCast(srcRaw, PointerType::getUnqual(elemTy));
   
    Value *cap64 = Builder.CreateSExt(srcLen, Int64Ty);
    uint64_t elemSize = getTypeAllocSize(elemTy);
    Value *bytes = Builder.CreateMul(cap64, ConstantInt::get(Int64Ty, (uint64_t)elemSize));
    FunctionType *mallocTy = FunctionType::get(Int8PtrTy, { Int64Ty }, false);
    Function *mallocFn = cast<Function>(M->getOrInsertFunction("malloc", mallocTy).getCallee());
    Value *tmpRaw = Builder.CreateCall(mallocFn, { bytes }, "compr.tmp");
    Value *tmpBase = Builder.CreateBitCast(tmpRaw, PointerType::getUnqual(elemTy));
    // create out array struct on stack
    Function *F = Builder.GetInsertBlock()->getParent(); 
    AllocaInst *outArr = CreateEntryBlockAlloca(F, arrStructTy, "compr.out");
    Builder.CreateStore(Int32Zero, Builder.CreateInBoundsGEP(arrStructTy, outArr, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) }));
    Builder.CreateStore(tmpRaw, Builder.CreateInBoundsGEP(arrStructTy, outArr, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,1) }));
    // create loop over source
    AllocaInst *idxA = CreateEntryBlockAlloca(F, Int32Ty, "compr.idx"); 
    Builder.CreateStore(Int32Zero, idxA);
    llvm::BasicBlock *condBB = llvm::BasicBlock::Create(Ctx, "compr.cond", F);
    llvm:: BasicBlock *bodyBB = llvm::BasicBlock::Create(Ctx, "compr.body", F); 
    llvm::BasicBlock *afterBB = llvm::BasicBlock::Create(Ctx, "compr.after", F);
    Builder.CreateBr(condBB); 
    Builder.SetInsertPoint(condBB);
    Value *i = Builder.CreateLoad(Int32Ty, idxA);
    Value *cmp = Builder.CreateICmpSLT(i, srcLen);
    Builder.CreateCondBr(cmp, bodyBB, afterBB);
   
    AllocaInst *loopAlloca = CreateEntryBlockAlloca(F, elemTy, loopVar->getVal()); 

    AllocaInst *oldB = nameMap.lookup(loopVar->getVal()); 
    Type *oldT = typeMap.lookup(loopVar->getVal()); 
    nameMap[loopVar->getVal()] = loopAlloca; 
    typeMap[loopVar->getVal()] = elemTy;
    Builder.SetInsertPoint(bodyBB);
    Value *srcEltPtr = Builder.CreateInBoundsGEP(elemTy, srcBase, { i });
    Value *srcElt = Builder.CreateLoad(elemTy, srcEltPtr);
    Builder.CreateStore(srcElt, loopAlloca);
   
    bool hasCond = (cond!=nullptr);
    Value *condV = nullptr;
    if (hasCond) {
       cond->accept(*this); 
       condV = V;
     }
    else condV = BoolTrue;
    llvm::BasicBlock *appendBB = llvm::BasicBlock::Create(Ctx, "compr.append", F); 
    llvm::BasicBlock *contBB = llvm::BasicBlock::Create(Ctx, "compr.cont", F);
    Builder.CreateCondBr(condV, appendBB, contBB);
   
    Builder.SetInsertPoint(appendBB);
    gen->accept(*this);

    Type *outElemTy = V ? V->getType() : nullptr;
    if (!outElemTy) {
      llvm::errs() << "comprehension: generator returned null\n";
      return;
    }
    lastComprehensionElementType = outElemTy;
 
    Value *outLenPtr = Builder.CreateInBoundsGEP(arrStructTy, outArr, { ConstantInt::get(Int32Ty,0), ConstantInt::get(Int32Ty,0) });
    Value *curLen = Builder.CreateLoad(Int32Ty, outLenPtr);
    Value *destPtr = Builder.CreateInBoundsGEP(elemTy, tmpBase, { curLen }); Builder.CreateStore(V, destPtr);
    Builder.CreateStore(Builder.CreateNSWAdd(curLen, ConstantInt::get(Int32Ty,1)), outLenPtr);
    Builder.CreateBr(contBB);
    Builder.SetInsertPoint(contBB);
 
    Builder.CreateStore(Builder.CreateNSWAdd(i, ConstantInt::get(Int32Ty,1)), idxA);
    Builder.CreateBr(condBB);
    Builder.SetInsertPoint(afterBB);
    
    V = outArr;
    if (oldB) { 
      nameMap[loopVar->getVal()] = oldB;
      typeMap[loopVar->getVal()] = oldT;
    } 
    else { 
      nameMap.erase(loopVar->getVal()); 
      typeMap.erase(loopVar->getVal());
     }
  }

  virtual void visit(CaseStmt &Node) {
    if (Node.getBody()) {
        Node.getBody()->accept(*this);
    }
  }
}; 

} 

void CodeGen::compile(Program *Tree) {
  LLVMContext Ctx;
  Module *M = new Module("simple-compiler", Ctx);
  ns::ToIRVisitor ToIR(M);
  ToIR.run(Tree);
  M->print(outs(), nullptr);
}