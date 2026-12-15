// symbol_table.h - hierarchical symbol table for Minor-B (phase 2).
//
// Scopes form a TREE that mirrors the block structure of the program:
//
//   Global scope                      (globals, prototypes, functions)
//    └─ Function scope "main"         (parameters + the body's top-level locals)
//        └─ Block scope               (one per nested { ... })
//
// Each Scope remembers its source range [start, end], so we can ask
// "which scope is the cursor in?" and "what is visible at line:col?" -
// that is what the auto-completion and hover engine (phase 2, part 4) use.
//
// Name lookup goes from the innermost scope outwards (lexical scoping).
#pragma once
#include <map>
#include <memory>
#include <ostream>
#include <string>
#include <vector>
#include "token.h"
#include "types.h"

struct Node;
struct Scope;

enum class SymKind { Variable, Parameter, Function };
const char* symKindName(SymKind k);

// One declared name. Fields follow the table in the phase-2 specification.
struct Symbol {
  std::string name;                 // the identifier string
  SymKind kind = SymKind::Variable; // variable, parameter or function
  TypePtr type;                     // declared type (a type expression)
  Scope* scope = nullptr;           // enclosing scope
  SrcLoc defLoc;                    // where it is declared (file, line, column)
  size_t defTok = 0;                // token index of the declaring name
  std::vector<SrcLoc> refs;         // every place it is used
  bool isInitialized = false;       // assigned before use (variables); always true for params
  bool isUsed = false;              // read somewhere
  const Node* decl = nullptr;       // VarDecl / Param / FuncDecl node that declared it

  // functions only
  bool hasDefinition = false;       // a body has been seen
  bool hasPrototype = false;        // a prototype has been seen
  std::vector<std::string> paramNames;

  bool isGlobal() const;
  std::string signature() const;    // "factorial(n: integer) -> integer" for functions, type otherwise
};

struct Scope {
  enum class Kind { Global, Function, Block };

  Kind kind;
  Scope* parent = nullptr;
  int depth = 0;                    // 0 = global
  std::string name;                 // function name for Function scopes
  SrcLoc start, end;                // source range covered by the scope
  std::vector<std::unique_ptr<Scope>> children;
  std::vector<std::unique_ptr<Symbol>> symbols;   // in declaration order
  std::map<std::string, Symbol*> table;           // name -> symbol (this scope only)

  Scope(Kind k, Scope* p) : kind(k), parent(p), depth(p ? p->depth + 1 : 0) {}

  Symbol* lookupLocal(const std::string& n) const;  // this scope only
  Symbol* lookup(const std::string& n) const;       // this scope, then the parents
  bool contains(int line, int col) const;           // is line:col inside [start, end]?
  Symbol* enclosingFunction() const;                // symbol of the function we are in (or null)
};

// Compare two source positions.
inline bool locBefore(const SrcLoc& a, const SrcLoc& b) {
  return a.line != b.line ? a.line < b.line : a.col < b.col;
}

class SymbolTable {
 public:
  SymbolTable();

  Scope* global() const { return global_.get(); }
  Scope* current() const { return current_; }

  // --- building (used by the resolver while it walks the AST)
  Scope* enterScope(Scope::Kind kind, SrcLoc start, SrcLoc end, const std::string& name = "");
  void exitScope();
  void setCurrent(Scope* s) { current_ = s; }
  // Adds the symbol to the CURRENT scope. Returns the already existing symbol with the same
  // name in this scope (a duplicate) and does not add anything in that case; null on success.
  Symbol* declare(std::unique_ptr<Symbol> sym, Symbol** added = nullptr);

  // --- queries
  Symbol* lookup(const std::string& name) const { return current_->lookup(name); }
  Scope* scopeAt(int line, int col) const;            // innermost scope containing line:col
  // Everything visible at line:col, innermost scope first. A shadowed outer name is hidden,
  // and a local variable only becomes visible after its declaration.
  std::vector<const Symbol*> visibleAt(int line, int col) const;
  // The symbol whose declaration or one of whose uses is at line:col (for hover).
  const Symbol* symbolAt(int line, int col) const;
  std::vector<const Symbol*> allSymbols() const;

  void dump(std::ostream& os) const;                  // human-readable tree (for --symbols)

 private:
  std::unique_ptr<Scope> global_;
  Scope* current_;
};
