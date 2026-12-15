#include "resolver.h"
#include <algorithm>

namespace {
std::string at(const SrcLoc& l) { return "line " + std::to_string(l.line) + ", column " + std::to_string(l.col); }
}  // namespace

void Resolver::report(Severity sev, SrcLoc loc, size_t length, long tokIdx, const std::string& msg) {
  Diagnostic d{"semantic", msg, loc, tokIdx};
  d.severity = sev;
  d.length = length ? length : 1;
  diags_.push_back(d);
}

TypePtr Resolver::typeFromSpec(const TypeSpec* ts) {
  if (!ts) return Type::error();
  if (ts->name == "integer") return Type::integer();
  if (ts->name == "boolean") return Type::boolean();
  if (ts->name == "char") return Type::charT();
  if (ts->name == "string") return Type::string();
  if (ts->name == "void") return Type::voidT();
  if (ts->name == "array") {
    long size = -1;
    if (ts->size && ts->size->kind == NodeKind::IntLiteral)
      size = (long)static_cast<const IntLiteral*>(ts->size.get())->value;
    return Type::array(typeFromSpec(ts->elem.get()), size);
  }
  return Type::error();
}

// ======================================================================= driver
void Resolver::run(Program* prog) {
  st_.setCurrent(st_.global());
  for (auto& d : prog->decls) declareGlobal(d.get());   // pass 1
  for (auto& d : prog->decls) resolveGlobal(d.get());   // pass 2
  reportUnused();
  // keep every symbol's reference list in source order (assignments record the target last)
  for (const Symbol* cs : st_.allSymbols()) {
    auto& refs = const_cast<Symbol*>(cs)->refs;
    std::sort(refs.begin(), refs.end(), locBefore);
  }
}

// ======================================================================= pass 1
void Resolver::declareGlobal(Node* decl) {
  if (decl->kind == NodeKind::FuncDecl) { declareFunction(static_cast<FuncDecl*>(decl)); return; }
  if (decl->kind != NodeKind::VarDecl) return;          // ErrorNode left by the parser
  auto* v = static_cast<VarDecl*>(decl);
  auto sym = std::make_unique<Symbol>();
  sym->name = v->name;
  sym->kind = SymKind::Variable;
  sym->type = typeFromSpec(v->declType.get());
  sym->defLoc = v->loc;
  sym->defTok = v->nameTok;
  sym->decl = v;
  sym->isInitialized = true;  // globals always hold a value (initialiser or default)
  Symbol* added = nullptr;
  if (Symbol* prev = st_.declare(std::move(sym), &added)) {
    report(Severity::Error, v->loc, v->name.size(), (long)v->nameTok,
           "duplicate declaration of '" + v->name + "' (previously declared at " + at(prev->defLoc) + ")");
    return;
  }
  v->sym = added;
}

void Resolver::declareFunction(FuncDecl* fn) {
  std::vector<TypePtr> ptypes;
  std::vector<std::string> pnames;
  for (auto& p : fn->params) {
    ptypes.push_back(typeFromSpec(p->paramType.get()));
    pnames.push_back(p->name);
  }
  TypePtr ftype = Type::function(typeFromSpec(fn->retType.get()), ptypes);

  if (Symbol* prev = st_.global()->lookupLocal(fn->name)) {
    if (prev->kind != SymKind::Function) {
      report(Severity::Error, fn->loc, fn->name.size(), (long)fn->nameTok,
             "duplicate declaration of '" + fn->name + "' (previously declared as a variable at " +
                 at(prev->defLoc) + ")");
      return;
    }
    // Prototype + definition (or two prototypes) of the same function: one symbol,
    // but the signatures must agree exactly.
    if (!sameType(prev->type, ftype)) {
      report(Severity::Error, fn->loc, fn->name.size(), (long)fn->nameTok,
             "conflicting declaration of '" + fn->name + "': '" + ftype->str() +
                 "' does not match the earlier '" + prev->type->str() + "' at " + at(prev->defLoc));
    } else if (fn->body && prev->hasDefinition) {
      report(Severity::Error, fn->loc, fn->name.size(), (long)fn->nameTok,
             "redefinition of function '" + fn->name + "' (first defined at " + at(prev->defLoc) + ")");
    }
    if (fn->body) { prev->hasDefinition = true; prev->paramNames = pnames; }
    else prev->hasPrototype = true;
    fn->sym = prev;
    return;
  }
  auto sym = std::make_unique<Symbol>();
  sym->name = fn->name;
  sym->kind = SymKind::Function;
  sym->type = ftype;
  sym->defLoc = fn->loc;
  sym->defTok = fn->nameTok;
  sym->decl = fn;
  sym->isInitialized = true;
  sym->hasDefinition = fn->body != nullptr;
  sym->hasPrototype = fn->body == nullptr;
  sym->paramNames = pnames;
  Symbol* added = nullptr;
  st_.declare(std::move(sym), &added);
  fn->sym = added;
}

// ======================================================================= pass 2
void Resolver::resolveGlobal(Node* decl) {
  if (decl->kind == NodeKind::VarDecl) {
    auto* v = static_cast<VarDecl*>(decl);
    if (v->declType && v->declType->size) resolveExpr(v->declType->size.get());
    if (v->init) resolveExpr(v->init.get());
  } else if (decl->kind == NodeKind::FuncDecl) {
    resolveFunctionBody(static_cast<FuncDecl*>(decl));
  }
}

void Resolver::resolveFunctionBody(FuncDecl* fn) {
  if (!fn->body) {  // prototype: only check that parameter names are distinct
    for (size_t i = 0; i < fn->params.size(); i++)
      for (size_t j = 0; j < i; j++)
        if (fn->params[i]->name == fn->params[j]->name)
          report(Severity::Error, fn->params[i]->loc, fn->params[i]->name.size(),
                 (long)fn->params[i]->nameTok, "duplicate parameter '" + fn->params[i]->name + "'");
    return;
  }
  // Function scope = parameters + the body's top-level declarations. Like C, the body's
  // outermost block does NOT open a second scope, so "x: integer" in the body
  // redeclaring parameter x is a duplicate (an error), not a shadowing warning.
  fn->scope = st_.enterScope(Scope::Kind::Function, fn->loc, fn->body->endLoc, fn->name);
  fn->body->scope = fn->scope;
  for (auto& p : fn->params) {
    auto sym = std::make_unique<Symbol>();
    sym->name = p->name;
    sym->kind = SymKind::Parameter;
    sym->type = typeFromSpec(p->paramType.get());
    sym->defLoc = p->loc;
    sym->defTok = p->nameTok;
    sym->decl = p.get();
    sym->isInitialized = true;  // the caller provides the value
    Symbol* added = nullptr;
    if (st_.declare(std::move(sym), &added)) {
      report(Severity::Error, p->loc, p->name.size(), (long)p->nameTok, "duplicate parameter '" + p->name + "'");
      continue;
    }
    p->sym = added;
    warnIfShadowing(p->name, p->loc, p->nameTok);
  }
  for (auto& s : fn->body->stmts) resolveStmt(s.get());
  st_.exitScope();
}

void Resolver::resolveBlock(BlockStmt* blk) {
  blk->scope = st_.enterScope(Scope::Kind::Block, blk->loc, blk->endLoc);
  for (auto& s : blk->stmts) resolveStmt(s.get());
  st_.exitScope();
}

void Resolver::warnIfShadowing(const std::string& name, SrcLoc loc, size_t tok) {
  Scope* outer = st_.current()->parent;
  if (!outer) return;
  if (Symbol* hidden = outer->lookup(name))
    report(Severity::Warning, loc, name.size(), (long)tok,
           "'" + name + "' shadows the " + symKindName(hidden->kind) + " declared at " + at(hidden->defLoc));
}

void Resolver::resolveLocalVar(VarDecl* v) {
  // Initialiser first: in "x: integer = x + 1;" the right-hand x is NOT the new variable.
  if (v->declType && v->declType->size) resolveExpr(v->declType->size.get());
  if (v->init) resolveExpr(v->init.get());
  auto sym = std::make_unique<Symbol>();
  sym->name = v->name;
  sym->kind = SymKind::Variable;
  sym->type = typeFromSpec(v->declType.get());
  sym->defLoc = v->loc;
  sym->defTok = v->nameTok;
  sym->decl = v;
  // arrays are treated as initialised: their elements are written one by one
  sym->isInitialized = v->init != nullptr || sym->type->kind == Type::Kind::Array;
  Symbol* added = nullptr;
  if (Symbol* prev = st_.declare(std::move(sym), &added)) {
    report(Severity::Error, v->loc, v->name.size(), (long)v->nameTok,
           "duplicate declaration of '" + v->name + "' in the same scope (previously declared at " +
               at(prev->defLoc) + ")");
    return;
  }
  v->sym = added;
  warnIfShadowing(v->name, v->loc, v->nameTok);
}

void Resolver::resolveStmt(Node* n) {
  if (!n) return;
  switch (n->kind) {
    case NodeKind::BlockStmt: resolveBlock(static_cast<BlockStmt*>(n)); break;
    case NodeKind::VarDecl:   resolveLocalVar(static_cast<VarDecl*>(n)); break;
    case NodeKind::IfStmt: {
      auto* s = static_cast<IfStmt*>(n);
      resolveExpr(s->cond.get());
      resolveStmt(s->thenBranch.get());
      resolveStmt(s->elseBranch.get());
      break;
    }
    case NodeKind::ForStmt: {
      auto* s = static_cast<ForStmt*>(n);
      resolveExpr(s->init.get());
      resolveExpr(s->cond.get());
      resolveExpr(s->step.get());
      resolveStmt(s->body.get());
      break;
    }
    case NodeKind::ReturnStmt: resolveExpr(static_cast<ReturnStmt*>(n)->value.get()); break;
    case NodeKind::PrintStmt:
      for (auto& a : static_cast<PrintStmt*>(n)->args) resolveExpr(a.get());
      break;
    case NodeKind::ExprStmt: resolveExpr(static_cast<ExprStmt*>(n)->expr.get()); break;
    default: break;  // ErrorNode: the parser already reported it
  }
}

void Resolver::resolveExpr(Node* n) {
  if (!n) return;
  switch (n->kind) {
    case NodeKind::Identifier: resolveIdentifier(static_cast<Identifier*>(n), false); break;
    case NodeKind::CallExpr:   resolveCall(static_cast<CallExpr*>(n)); break;
    case NodeKind::AssignExpr: {
      auto* a = static_cast<AssignExpr*>(n);
      resolveExpr(a->value.get());  // read the right side first: "x = x + 1" reads x
      if (a->target && a->target->kind == NodeKind::Identifier)
        resolveIdentifier(static_cast<Identifier*>(a->target.get()), true);
      else
        resolveExpr(a->target.get());
      break;
    }
    default: {  // operators, index, literals, array initialisers: just visit the children
      Children ch;
      n->children(ch);
      for (auto& [role, c] : ch) resolveExpr(const_cast<Node*>(c));
    }
  }
}

void Resolver::resolveIdentifier(Identifier* id, bool isWrite) {
  Symbol* sym = st_.lookup(id->name);
  if (!sym) {
    report(Severity::Error, id->loc, id->name.size(), (long)id->tok, "undefined symbol '" + id->name + "'");
    id->type = Type::error();  // lets the type checker stay silent about this expression
    return;
  }
  id->sym = sym;
  sym->refs.push_back(id->loc);
  // Globals are all known after pass 1, but they still have to be declared before use.
  if (sym->isGlobal() && locBefore(id->loc, sym->defLoc)) {
    report(Severity::Error, id->loc, id->name.size(), (long)id->tok,
           "'" + id->name + "' is used before its declaration at " + at(sym->defLoc));
  }
  if (isWrite) {
    sym->isInitialized = true;
    return;
  }
  sym->isUsed = true;
  if (!sym->isInitialized && sym->kind == SymKind::Variable)
    report(Severity::Warning, id->loc, id->name.size(), (long)id->tok,
           "'" + id->name + "' is used before it is initialized");
}

void Resolver::resolveCall(CallExpr* call) {
  for (auto& a : call->args) resolveExpr(a.get());
  Symbol* sym = st_.lookup(call->callee);
  if (!sym) {
    report(Severity::Error, call->loc, call->callee.size(), (long)call->calleeTok,
           "undefined function '" + call->callee + "'");
    call->type = Type::error();
    return;
  }
  call->sym = sym;
  sym->refs.push_back(call->loc);
  sym->isUsed = true;
  if (sym->kind != SymKind::Function) {
    report(Severity::Error, call->loc, call->callee.size(), (long)call->calleeTok,
           "'" + call->callee + "' is a " + symKindName(sym->kind) + ", not a function");
    call->type = Type::error();
    return;
  }
  if (locBefore(call->loc, sym->defLoc))
    report(Severity::Error, call->loc, call->callee.size(), (long)call->calleeTok,
           "function '" + call->callee + "' is called before it is declared at " + at(sym->defLoc) +
               " (add a prototype above this point)");
}

// ======================================================================= final checks
void Resolver::reportUnused() {
  for (const Symbol* s : st_.allSymbols())
    if (s->kind == SymKind::Variable && !s->isUsed)
      report(Severity::Info, s->defLoc, s->name.size(), (long)s->defTok,
             "variable '" + s->name + "' is declared but never read");
}
