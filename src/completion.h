// completion.h - context-aware auto-completion and symbol hover (phase 2, part 4).
//
// Pipeline for  ./minorb --complete file.b LINE:COL
//   1. detectContext()  looks at the TOKENS before the cursor (never at the AST, so it keeps
//                       working on unfinished code) and decides what kind of suggestion fits.
//   2. complete()       asks the SymbolTable what is visible at the cursor (visibleAt), filters
//                       by the typed prefix and ranks by the expected parameter type.
// ./minorb --hover file.b LINE:COL  is hoverInfo(): it prints what symbolAt() finds.
#pragma once
#include <string>
#include <vector>
#include "symbol_table.h"
#include "token.h"

struct Suggestion {
  std::string label;   // text to insert
  std::string kind;    // variable | parameter | function | type
  std::string detail;  // the symbol's type (empty for the built-in type names)
};

enum class CtxKind {
  None,          // inside a comment/string/number, or where no name can start: suggest nothing
  Expression,    // start of a statement or expression: everything visible
  TypeExpected,  // after "name :", after "function", after "array [..]": type names
  CallArg        // inside the parentheses of a call: visible symbols, matching type first
};

struct CompletionContext {
  CtxKind kind = CtxKind::Expression;
  std::string prefix;          // the letters typed right before the cursor ("" if none)
  bool voidAllowed = false;    // TypeExpected: "void" is a valid suggestion (function return type)
  bool functionAllowed = false;  // TypeExpected: "function" is a valid suggestion
  // CallArg only:
  std::string calleeName;
  SrcLoc calleeLoc;            // where the callee's name is written
  int argIndex = -1;           // 0-based index of the argument the cursor is in
};

// Cursor = LINE:COL, both 1-based; COL is the column of the character right after the cursor.
CompletionContext detectContext(const std::vector<Token>& tokens, int line, int col);

// Suggestions for the cursor position, best first. `fuzzy` additionally accepts names that
// contain the typed letters in order (they are ranked after the prefix matches).
std::vector<Suggestion> complete(const SymbolTable& table, const std::vector<Token>& tokens,
                                 int line, int col, bool fuzzy = false);

// One output line:  label <TAB> kind [<TAB> detail]
std::string formatSuggestion(const Suggestion& s);

// Multi-line description of the symbol at the cursor (name, kind, type, declared at,
// signature for functions) or "no symbol at L:C".
std::string hoverInfo(const SymbolTable& table, int line, int col);
