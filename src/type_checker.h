// type_checker.h - static type checking for Minor-B (phase 2).
#pragma once

#include <string>
#include <vector>
#include "ast.h"
#include "symbol_table.h"

class TypeChecker {
 public:
  explicit TypeChecker(const std::vector<Token>& tokens) : tokens_(tokens) {}
  void run(Program* prog);
  const std::vector<Diagnostic>& diagnostics() const { return diags_; }

 private:
  const std::vector<Token>& tokens_;
  std::vector<Diagnostic> diags_;
  TypePtr returnType_;

  TypePtr checkExpr(Node* n, const TypePtr& expected = nullptr);
  void checkStmt(Node* n);
  void checkDecl(VarDecl* v);
  void checkFunction(FuncDecl* fn);
  void checkTypeSpec(TypeSpec* ts);
  void checkArrayInit(ArrayInit* init, const TypePtr& expected);
  void report(const Node* n, const std::string& message);
  long tokenAt(const SrcLoc& loc) const;
  static bool isInteger(const TypePtr& t);
  static bool isBoolean(const TypePtr& t);
  static bool isComparable(const TypePtr& t);
  static bool isLValue(const Node* n);
  static bool isError(const TypePtr& t);
  static std::string typeName(const TypePtr& t);
};
