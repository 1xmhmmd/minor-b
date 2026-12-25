// type_checker.cpp - expression and statement type validation for Minor-B.
#include "type_checker.h"
#include "resolver.h"

#include <algorithm>

namespace {
TypePtr errorType() { return Type::error(); }
}

bool TypeChecker::isError(const TypePtr& t) { return !t || t->isError(); }
bool TypeChecker::isInteger(const TypePtr& t) { return t && t->kind == Type::Kind::Integer; }
bool TypeChecker::isBoolean(const TypePtr& t) { return t && t->kind == Type::Kind::Boolean; }
bool TypeChecker::isComparable(const TypePtr& t) {
  return t && (t->kind == Type::Kind::Integer || t->kind == Type::Kind::Boolean ||
               t->kind == Type::Kind::Char || t->kind == Type::Kind::String);
}
bool TypeChecker::isLValue(const Node* n) {
  if (!n) return false;
  if (n->kind == NodeKind::IndexExpr) return true;
  if (n->kind != NodeKind::Identifier) return false;
  const auto* id = static_cast<const Identifier*>(n);
  return id->sym && id->sym->kind != SymKind::Function;
}
std::string TypeChecker::typeName(const TypePtr& t) {
  return t ? t->str() : std::string("<unknown>");
}

long TypeChecker::tokenAt(const SrcLoc& loc) const {
  for (const Token& t : tokens_)
    if (t.loc.line == loc.line && t.loc.col == loc.col) return static_cast<long>(t.index);
  return -1;
}

void TypeChecker::report(const Node* n, const std::string& message) {
  if (!n) return;
  long idx = tokenAt(n->loc);
  size_t len = 1;
  if (idx >= 0 && static_cast<size_t>(idx) < tokens_.size())
    len = tokens_[static_cast<size_t>(idx)].length;
  Diagnostic d{"semantic", message, n->loc, idx};
  d.severity = Severity::Error;
  d.length = len ? len : 1;
  diags_.push_back(d);
}

void TypeChecker::run(Program* prog) {
  diags_.clear();
  if (!prog) return;
  for (auto& decl : prog->decls) {
    if (decl->kind == NodeKind::VarDecl) checkDecl(static_cast<VarDecl*>(decl.get()));
    else if (decl->kind == NodeKind::FuncDecl) checkFunction(static_cast<FuncDecl*>(decl.get()));
  }
}

void TypeChecker::checkTypeSpec(TypeSpec* ts) {
  if (!ts) return;
  if (ts->size) {
    TypePtr sizeType = checkExpr(ts->size.get());
    if (!isError(sizeType) && !isInteger(sizeType))
      report(ts->size.get(), "array size must have type 'integer', got '" + typeName(sizeType) + "'");
  }
  if (ts->elem) checkTypeSpec(ts->elem.get());
}

void TypeChecker::checkDecl(VarDecl* v) {
  if (!v) return;
  checkTypeSpec(v->declType.get());
  TypePtr declared = v->sym ? v->sym->type : Resolver::typeFromSpec(v->declType.get());
  if (!v->init) return;

  if (v->init->kind == NodeKind::ArrayInit) {
    // checkArrayInit assigns either the declared array type or <error>.
    // Do not overwrite <error> after an element-type mismatch.
    checkArrayInit(static_cast<ArrayInit*>(v->init.get()), declared);
    return;
  }
  TypePtr actual = checkExpr(v->init.get(), declared);
  if (!isError(actual) && !isError(declared) && !sameType(actual, declared))
    report(v->init.get(), "initializer has type '" + typeName(actual) +
                              "', but variable '" + v->name + "' has type '" +
                              typeName(declared) + "'");
}

void TypeChecker::checkArrayInit(ArrayInit* init, const TypePtr& expected) {
  if (!init) return;
  if (isError(expected)) {
    for (auto& e : init->elems) checkExpr(e.get());
    init->type = Type::error();
    return;
  }
  if (!expected || expected->kind != Type::Kind::Array) {
    for (auto& e : init->elems) checkExpr(e.get());
    init->type = Type::error();
    report(init, "array initializer requires a variable declared with an array type");
    return;
  }
  bool bad = false;
  for (auto& e : init->elems) {
    TypePtr actual = checkExpr(e.get(), expected->elem);
    if (!isError(actual) && !sameType(actual, expected->elem)) {
      report(e.get(), "array element has type '" + typeName(actual) +
                          "', expected '" + typeName(expected->elem) + "'");
      bad = true;
    }
  }
  init->type = bad ? Type::error() : expected;
}

void TypeChecker::checkFunction(FuncDecl* fn) {
  if (!fn) return;
  checkTypeSpec(fn->retType.get());
  for (auto& p : fn->params) checkTypeSpec(p->paramType.get());
  if (!fn->body) return;

  TypePtr previous = returnType_;
  returnType_ = fn->sym && fn->sym->type ? fn->sym->type->ret
                                         : Resolver::typeFromSpec(fn->retType.get());
  for (auto& stmt : fn->body->stmts) checkStmt(stmt.get());
  returnType_ = previous;
}

void TypeChecker::checkStmt(Node* n) {
  if (!n) return;
  switch (n->kind) {
    case NodeKind::BlockStmt:
      for (auto& s : static_cast<BlockStmt*>(n)->stmts) checkStmt(s.get());
      break;
    case NodeKind::VarDecl:
      checkDecl(static_cast<VarDecl*>(n));
      break;
    case NodeKind::IfStmt: {
      auto* s = static_cast<IfStmt*>(n);
      TypePtr cond = checkExpr(s->cond.get());
      if (!isError(cond) && !isBoolean(cond))
        report(s->cond.get(), "if condition must have type 'boolean', got '" + typeName(cond) + "'");
      checkStmt(s->thenBranch.get());
      checkStmt(s->elseBranch.get());
      break;
    }
    case NodeKind::ForStmt: {
      auto* s = static_cast<ForStmt*>(n);
      checkExpr(s->init.get());
      if (s->cond) {
        TypePtr cond = checkExpr(s->cond.get());
        if (!isError(cond) && !isBoolean(cond))
          report(s->cond.get(), "for condition must have type 'boolean', got '" + typeName(cond) + "'");
      }
      checkExpr(s->step.get());
      checkStmt(s->body.get());
      break;
    }
    case NodeKind::ReturnStmt: {
      auto* s = static_cast<ReturnStmt*>(n);
      if (!returnType_) {
        if (s->value) checkExpr(s->value.get());
        break;
      }
      if (returnType_->kind == Type::Kind::Void) {
        if (s->value) {
          TypePtr actual = checkExpr(s->value.get());
          if (!isError(actual))
            report(s->value.get(), "void function must not return a value");
        }
      } else if (!s->value) {
        report(s, "non-void function must return a value of type '" + typeName(returnType_) + "'");
      } else {
        TypePtr actual = checkExpr(s->value.get(), returnType_);
        if (!isError(actual) && !sameType(actual, returnType_))
          report(s->value.get(), "return value has type '" + typeName(actual) +
                                     "', expected '" + typeName(returnType_) + "'");
      }
      break;
    }
    case NodeKind::PrintStmt:
      for (auto& a : static_cast<PrintStmt*>(n)->args) checkExpr(a.get());
      break;
    case NodeKind::ExprStmt:
      checkExpr(static_cast<ExprStmt*>(n)->expr.get());
      break;
    case NodeKind::Error:
      n->type = Type::error();
      break;
    default:
      break;
  }
}

TypePtr TypeChecker::checkExpr(Node* n, const TypePtr& expected) {
  if (!n) return Type::error();
  switch (n->kind) {
    case NodeKind::IntLiteral: {
      const auto* literal = static_cast<const IntLiteral*>(n);
      constexpr unsigned long long minMagnitude = 1ULL << 63;
      if (literal->value == minMagnitude) {
        report(n, "positive integer literal does not fit in signed 64 bits");
        n->type = Type::error();
      } else if (literal->value > minMagnitude) {
        // The lexer already reports literals larger than 2^63. Mark the node
        // erroneous here without emitting a duplicate diagnostic.
        n->type = Type::error();
      } else {
        n->type = Type::integer();
      }
      break;
    }
    case NodeKind::BoolLiteral: n->type = Type::boolean(); break;
    case NodeKind::CharLiteral: n->type = Type::charT(); break;
    case NodeKind::StringLiteral: n->type = Type::string(); break;
    case NodeKind::Error: n->type = Type::error(); break;
    case NodeKind::Identifier: {
      auto* id = static_cast<Identifier*>(n);
      n->type = id->type && id->type->isError() ? Type::error()
                                                : (id->sym ? id->sym->type : Type::error());
      break;
    }
    case NodeKind::BinaryExpr: {
      auto* e = static_cast<BinaryExpr*>(n);
      TypePtr lhs = checkExpr(e->left.get());
      TypePtr rhs = checkExpr(e->right.get());
      if (isError(lhs) || isError(rhs)) { n->type = Type::error(); break; }
      const std::string& op = e->op;
      if (op == "+" || op == "-" || op == "*" || op == "/" || op == "%" || op == "^") {
        if (!isInteger(lhs) || !isInteger(rhs)) {
          report(n, "operator '" + op + "' requires integer operands, got '" +
                        typeName(lhs) + "' and '" + typeName(rhs) + "'");
          n->type = Type::error();
        } else n->type = Type::integer();
      } else if (op == "&&" || op == "||") {
        if (!isBoolean(lhs) || !isBoolean(rhs)) {
          report(n, "operator '" + op + "' requires boolean operands, got '" +
                        typeName(lhs) + "' and '" + typeName(rhs) + "'");
          n->type = Type::error();
        } else n->type = Type::boolean();
      } else if (op == "<" || op == "<=" || op == ">" || op == ">=") {
        if (!isInteger(lhs) || !isInteger(rhs)) {
          report(n, "operator '" + op + "' requires integer operands, got '" +
                        typeName(lhs) + "' and '" + typeName(rhs) + "'");
          n->type = Type::error();
        } else n->type = Type::boolean();
      } else if (op == "==" || op == "!=") {
        if (!isComparable(lhs) || !isComparable(rhs) || !sameType(lhs, rhs)) {
          report(n, "operator '" + op + "' requires operands of the same comparable type, got '" +
                        typeName(lhs) + "' and '" + typeName(rhs) + "'");
          n->type = Type::error();
        } else n->type = Type::boolean();
      } else n->type = Type::error();
      break;
    }
    case NodeKind::UnaryExpr: {
      auto* e = static_cast<UnaryExpr*>(n);
      // The magnitude 2^63 is only representable as the operand of unary minus,
      // yielding the minimum signed 64-bit integer (-2^63).
      if (e->op == "-" && e->operand && e->operand->kind == NodeKind::IntLiteral &&
          static_cast<const IntLiteral*>(e->operand.get())->value == (1ULL << 63)) {
        e->operand->type = Type::integer();
        n->type = Type::integer();
        break;
      }
      TypePtr operand = checkExpr(e->operand.get());
      if (isError(operand)) n->type = Type::error();
      else if (e->op == "-" && isInteger(operand)) n->type = Type::integer();
      else if (e->op == "!" && isBoolean(operand)) n->type = Type::boolean();
      else {
        const char* required = e->op == "-" ? "integer" : "boolean";
        report(n, "operator '" + e->op + "' requires an operand of type '" +
                      required + "', got '" + typeName(operand) + "'");
        n->type = Type::error();
      }
      break;
    }
    case NodeKind::PostfixExpr: {
      auto* e = static_cast<PostfixExpr*>(n);
      TypePtr operand = checkExpr(e->operand.get());
      if (!isError(operand) && (!isInteger(operand) || !isLValue(e->operand.get()))) {
        report(n, "operator '" + e->op + "' requires an integer variable or array element");
        n->type = Type::error();
      } else n->type = isError(operand) ? Type::error() : Type::integer();
      break;
    }
    case NodeKind::AssignExpr: {
      auto* e = static_cast<AssignExpr*>(n);
      TypePtr target = checkExpr(e->target.get());
      TypePtr value = checkExpr(e->value.get(), target);
      if (isError(target) || isError(value)) n->type = Type::error();
      else if (!isLValue(e->target.get())) {
        // The parser catches syntactically invalid targets (for example, 1 = 2).
        // An identifier that resolves to a function is syntactically an identifier,
        // but it is not a writable variable and needs a semantic diagnostic.
        if (e->target && e->target->kind == NodeKind::Identifier) {
          const auto* id = static_cast<const Identifier*>(e->target.get());
          if (id->sym && id->sym->kind == SymKind::Function)
            report(e->target.get(), "cannot assign to function '" + id->name + "'");
        }
        n->type = Type::error();
      }
      else if (!sameType(target, value)) {
        report(e->value.get(), "cannot assign value of type '" + typeName(value) +
                                   "' to target of type '" + typeName(target) + "'");
        n->type = Type::error();
      } else n->type = target;
      break;
    }
    case NodeKind::CallExpr: {
      auto* e = static_cast<CallExpr*>(n);
      TypePtr ftype = e->sym ? e->sym->type : Type::error();
      if (isError(ftype) || ftype->kind != Type::Kind::Function) {
        for (auto& a : e->args) checkExpr(a.get());
        n->type = Type::error();
        break;
      }
      const auto& params = ftype->params;
      for (size_t i = 0; i < e->args.size(); ++i) {
        TypePtr exp = i < params.size() ? params[i] : nullptr;
        TypePtr actual = checkExpr(e->args[i].get(), exp);
        if (i < params.size() && !isError(actual) && !sameType(actual, params[i]))
          report(e->args[i].get(), "argument " + std::to_string(i + 1) + " of '" + e->callee +
                                      "' has type '" + typeName(actual) + "', expected '" +
                                      typeName(params[i]) + "'");
      }
      if (e->args.size() != params.size())
        report(e, "function '" + e->callee + "' expects " + std::to_string(params.size()) +
                      " argument(s), got " + std::to_string(e->args.size()));
      n->type = ftype->ret ? ftype->ret : Type::error();
      break;
    }
    case NodeKind::IndexExpr: {
      auto* e = static_cast<IndexExpr*>(n);
      TypePtr base = checkExpr(e->base.get());
      TypePtr index = checkExpr(e->index.get());
      if (isError(base) || isError(index)) n->type = Type::error();
      else {
        if (!isInteger(index))
          report(e->index.get(), "array index must have type 'integer', got '" + typeName(index) + "'");
        if (base->kind != Type::Kind::Array) {
          report(e->base.get(), "indexing requires an array, got '" + typeName(base) + "'");
          n->type = Type::error();
        } else n->type = isInteger(index) ? base->elem : Type::error();
      }
      break;
    }
    case NodeKind::ArrayInit: {
      auto* init = static_cast<ArrayInit*>(n);
      if (expected) checkArrayInit(init, expected);
      else {
        for (auto& e : init->elems) checkExpr(e.get());
        n->type = Type::error();
        report(n, "array initializer is only valid as an array declaration initializer");
      }
      break;
    }
    default:
      n->type = Type::error();
      break;
  }
  return n->type ? n->type : errorType();
}
