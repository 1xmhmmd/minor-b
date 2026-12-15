// ast.h - Abstract Syntax Tree for Minor-B.
// Leaf nodes: literals, Identifier.  Internal nodes: everything else.
// Every node has a source location and a (initially empty) type annotation
// that the semantic analyser (phase 2) will fill in.
#pragma once
#include <memory>
#include <ostream>
#include <string>
#include <utility>
#include <vector>
#include "token.h"
#include "types.h"

struct Symbol;  // defined in symbol_table.h (phase 2)
struct Scope;

enum class NodeKind {
  Program, VarDecl, FuncDecl, Param, TypeSpec,
  BlockStmt, IfStmt, ForStmt, ReturnStmt, PrintStmt, ExprStmt,
  IntLiteral, BoolLiteral, CharLiteral, StringLiteral, Identifier,
  BinaryExpr, UnaryExpr, PostfixExpr, AssignExpr, CallExpr, IndexExpr, ArrayInit,
  Error
};

struct Node;
using NodePtr = std::unique_ptr<Node>;
using Children = std::vector<std::pair<std::string, const Node*>>;

struct Node {
  NodeKind kind;
  SrcLoc loc;                        // line:col of the node's first token
  TypePtr type;                      // computed type; null until semantic analysis (phase 2)
  Node(NodeKind k, SrcLoc l) : kind(k), loc(l) {}
  virtual ~Node() = default;
  virtual std::string label() const = 0;            // one-line description for dumps
  virtual void children(Children&) const {}         // named children, in source order
 protected:
  std::string fmt(const std::string& name, const std::string& attrs = "") const {
    return name + "(" + attrs + (attrs.empty() ? "" : ", ") + "loc=" + loc.pos() + ")" +
           (type ? " : " + type->str() : "");
  }
};

template <class T>
void addChild(Children& c, const char* role, const std::unique_ptr<T>& n) {
  if (n) c.emplace_back(role, n.get());
}
template <class T>
void addAll(Children& c, const char* role, const std::vector<std::unique_ptr<T>>& v) {
  for (size_t i = 0; i < v.size(); i++)
    c.emplace_back(std::string(role) + "[" + std::to_string(i) + "]", v[i].get());
}

// ---- types -------------------------------------------------------------
struct TypeSpec : Node {
  std::string name;                 // integer|boolean|char|string|void|array
  size_t tok = 0;                   // token index of the type keyword
  NodePtr size;                     // array size expression (may be null: "array []")
  std::unique_ptr<TypeSpec> elem;   // element type if name == "array"
  explicit TypeSpec(SrcLoc l) : Node(NodeKind::TypeSpec, l) {}
  std::string label() const override { return fmt("TypeSpec", "name=" + name); }
  void children(Children& c) const override { addChild(c, "size", size); addChild(c, "elem", elem); }
};

// ---- expressions ---------------------------------------------------------
struct IntLiteral : Node {
  unsigned long long value = 0; size_t tok = 0;
  explicit IntLiteral(SrcLoc l) : Node(NodeKind::IntLiteral, l) {}
  std::string label() const override { return fmt("IntLiteral", "value=" + std::to_string(value)); }
};
struct BoolLiteral : Node {
  bool value = false; size_t tok = 0;
  explicit BoolLiteral(SrcLoc l) : Node(NodeKind::BoolLiteral, l) {}
  std::string label() const override { return fmt("BoolLiteral", value ? "value=true" : "value=false"); }
};
std::string escapeForDisplay(const std::string& s);
struct CharLiteral : Node {
  char value = 0; size_t tok = 0;
  explicit CharLiteral(SrcLoc l) : Node(NodeKind::CharLiteral, l) {}
  std::string label() const override { return fmt("CharLiteral", "value='" + escapeForDisplay(std::string(1, value)) + "'"); }
};
struct StringLiteral : Node {
  std::string value; size_t tok = 0;   // value is already unescaped
  explicit StringLiteral(SrcLoc l) : Node(NodeKind::StringLiteral, l) {}
  std::string label() const override { return fmt("StringLiteral", "value=\"" + escapeForDisplay(value) + "\""); }
};
struct Identifier : Node {
  std::string name; size_t tok = 0;
  Symbol* sym = nullptr;            // declaration this name refers to (set by the resolver)
  explicit Identifier(SrcLoc l) : Node(NodeKind::Identifier, l) {}
  std::string label() const override { return fmt("Identifier", "name='" + name + "'"); }
};
struct BinaryExpr : Node {
  std::string op; size_t opTok = 0; NodePtr left, right;
  explicit BinaryExpr(SrcLoc l) : Node(NodeKind::BinaryExpr, l) {}
  std::string label() const override { return fmt("BinaryExpr", "op='" + op + "'"); }
  void children(Children& c) const override { addChild(c, "left", left); addChild(c, "right", right); }
};
struct UnaryExpr : Node {
  std::string op; size_t opTok = 0; NodePtr operand;
  explicit UnaryExpr(SrcLoc l) : Node(NodeKind::UnaryExpr, l) {}
  std::string label() const override { return fmt("UnaryExpr", "op='" + op + "'"); }
  void children(Children& c) const override { addChild(c, "operand", operand); }
};
struct PostfixExpr : Node {   // x++ / x--
  std::string op; size_t opTok = 0; NodePtr operand;
  explicit PostfixExpr(SrcLoc l) : Node(NodeKind::PostfixExpr, l) {}
  std::string label() const override { return fmt("PostfixExpr", "op='" + op + "'"); }
  void children(Children& c) const override { addChild(c, "operand", operand); }
};
struct AssignExpr : Node {
  size_t opTok = 0; NodePtr target, value;
  explicit AssignExpr(SrcLoc l) : Node(NodeKind::AssignExpr, l) {}
  std::string label() const override { return fmt("AssignExpr"); }
  void children(Children& c) const override { addChild(c, "target", target); addChild(c, "value", value); }
};
struct CallExpr : Node {
  std::string callee; size_t calleeTok = 0; std::vector<NodePtr> args;
  Symbol* sym = nullptr;            // called function (set by the resolver)
  explicit CallExpr(SrcLoc l) : Node(NodeKind::CallExpr, l) {}
  std::string label() const override { return fmt("CallExpr", "callee='" + callee + "'"); }
  void children(Children& c) const override { addAll(c, "args", args); }
};
struct IndexExpr : Node {
  NodePtr base, index;
  explicit IndexExpr(SrcLoc l) : Node(NodeKind::IndexExpr, l) {}
  std::string label() const override { return fmt("IndexExpr"); }
  void children(Children& c) const override { addChild(c, "base", base); addChild(c, "index", index); }
};
struct ArrayInit : Node {     // { e1, e2, ... } - only legal as a declaration initialiser
  std::vector<NodePtr> elems;
  explicit ArrayInit(SrcLoc l) : Node(NodeKind::ArrayInit, l) {}
  std::string label() const override { return fmt("ArrayInit"); }
  void children(Children& c) const override { addAll(c, "elems", elems); }
};

// ---- statements & declarations -------------------------------------------
struct ExprStmt : Node {
  NodePtr expr;
  explicit ExprStmt(SrcLoc l) : Node(NodeKind::ExprStmt, l) {}
  std::string label() const override { return fmt("ExprStmt"); }
  void children(Children& c) const override { addChild(c, "expr", expr); }
};
struct ReturnStmt : Node {
  NodePtr value;  // null for "return;"
  explicit ReturnStmt(SrcLoc l) : Node(NodeKind::ReturnStmt, l) {}
  std::string label() const override { return fmt("ReturnStmt"); }
  void children(Children& c) const override { addChild(c, "value", value); }
};
struct PrintStmt : Node {
  std::vector<NodePtr> args;
  explicit PrintStmt(SrcLoc l) : Node(NodeKind::PrintStmt, l) {}
  std::string label() const override { return fmt("PrintStmt"); }
  void children(Children& c) const override { addAll(c, "args", args); }
};
struct IfStmt : Node {
  NodePtr cond, thenBranch, elseBranch;
  explicit IfStmt(SrcLoc l) : Node(NodeKind::IfStmt, l) {}
  std::string label() const override { return fmt("IfStmt"); }
  void children(Children& c) const override {
    addChild(c, "cond", cond); addChild(c, "then", thenBranch); addChild(c, "else", elseBranch);
  }
};
struct ForStmt : Node {
  NodePtr init, cond, step, body;   // init/cond/step may be null
  explicit ForStmt(SrcLoc l) : Node(NodeKind::ForStmt, l) {}
  std::string label() const override { return fmt("ForStmt"); }
  void children(Children& c) const override {
    addChild(c, "init", init); addChild(c, "cond", cond); addChild(c, "step", step); addChild(c, "body", body);
  }
};
struct BlockStmt : Node {
  std::vector<NodePtr> stmts;
  SrcLoc endLoc;                    // location of the closing '}' (or where parsing stopped)
  Scope* scope = nullptr;           // scope opened by this block (set by the resolver)
  explicit BlockStmt(SrcLoc l) : Node(NodeKind::BlockStmt, l) {}
  std::string label() const override { return fmt("BlockStmt"); }
  void children(Children& c) const override { addAll(c, "stmts", stmts); }
};
struct VarDecl : Node {
  std::string name; size_t nameTok = 0;
  std::unique_ptr<TypeSpec> declType; NodePtr init;  // init may be null
  Symbol* sym = nullptr;            // symbol created for this declaration
  explicit VarDecl(SrcLoc l) : Node(NodeKind::VarDecl, l) {}
  std::string label() const override { return fmt("VarDecl", "name='" + name + "'"); }
  void children(Children& c) const override { addChild(c, "type", declType); addChild(c, "init", init); }
};
struct Param : Node {
  std::string name; size_t nameTok = 0; std::unique_ptr<TypeSpec> paramType;
  Symbol* sym = nullptr;
  explicit Param(SrcLoc l) : Node(NodeKind::Param, l) {}
  std::string label() const override { return fmt("Param", "name='" + name + "'"); }
  void children(Children& c) const override { addChild(c, "type", paramType); }
};
struct FuncDecl : Node {
  std::string name; size_t nameTok = 0;
  std::unique_ptr<TypeSpec> retType; std::vector<std::unique_ptr<Param>> params;
  std::unique_ptr<BlockStmt> body;  // null => prototype only
  Symbol* sym = nullptr;            // the function's symbol (shared by prototype + definition)
  Scope* scope = nullptr;           // parameter scope (encloses the body's block scope)
  explicit FuncDecl(SrcLoc l) : Node(NodeKind::FuncDecl, l) {}
  std::string label() const override {
    return fmt(body ? "FuncDecl" : "FuncPrototype", "name='" + name + "'");
  }
  void children(Children& c) const override {
    addChild(c, "returns", retType); addAll(c, "params", params); addChild(c, "body", body);
  }
};
struct Program : Node {
  std::vector<NodePtr> decls;
  explicit Program(SrcLoc l) : Node(NodeKind::Program, l) {}
  std::string label() const override { return fmt("Program"); }
  void children(Children& c) const override { addAll(c, "decls", decls); }
};
struct ErrorNode : Node {   // placeholder left where the parser recovered from an error
  explicit ErrorNode(SrcLoc l) : Node(NodeKind::Error, l) {}
  std::string label() const override { return fmt("ErrorNode"); }
};

void dumpAst(const Node* n, std::ostream& os);
