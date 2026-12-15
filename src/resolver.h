// resolver.h - builds the symbol table and resolves every name (phase 2, parts 1 + 2).
//
// TWO-PASS STRATEGY (spec section 1-b)
//   Pass 1  Declaration scan : every global variable, prototype and function is entered
//                              into the global scope BEFORE any body is looked at.
//                              Prototype and definition of the same function are merged
//                              into ONE symbol, and their signatures must agree.
//   Pass 2  Resolution pass  : function bodies are walked, a scope is opened for each
//                              function and each nested block, local declarations are
//                              added, and every identifier is linked to its declaration
//                              by searching innermost scope -> global scope.
//
// Because pass 1 already knows every global name, a use that comes too early can be
// reported precisely ("called before it is declared - add a prototype") instead of the
// vague "undefined symbol".
//
// Reported (spec section 5):
//   error   undefined symbol, duplicate declaration in the same scope, use before
//           declaration, prototype/definition mismatch, function redefinition,
//           calling something that is not a function
//   warning a declaration that shadows an outer one, use before initialization
//   info    variable declared but never read
#pragma once
#include <string>
#include <vector>
#include "ast.h"
#include "symbol_table.h"

class Resolver {
 public:
  explicit Resolver(SymbolTable& table) : st_(table) {}
  void run(Program* prog);
  const std::vector<Diagnostic>& diagnostics() const { return diags_; }

  static TypePtr typeFromSpec(const TypeSpec* ts);   // TypeSpec AST node -> Type

 private:
  SymbolTable& st_;
  std::vector<Diagnostic> diags_;

  // pass 1
  void declareGlobal(Node* decl);
  void declareFunction(FuncDecl* fn);
  // pass 2
  void resolveGlobal(Node* decl);
  void resolveFunctionBody(FuncDecl* fn);
  void resolveStmt(Node* n);
  void resolveBlock(BlockStmt* blk);
  void resolveLocalVar(VarDecl* v);
  void resolveExpr(Node* n);
  void resolveIdentifier(Identifier* id, bool isWrite);
  void resolveCall(CallExpr* call);
  // checks at the end
  void reportUnused();

  void report(Severity sev, SrcLoc loc, size_t length, long tokIdx, const std::string& msg);
  void warnIfShadowing(const std::string& name, SrcLoc loc, size_t tok);
};
