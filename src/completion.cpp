// completion.cpp - see completion.h.
#include "completion.h"
#include <algorithm>
#include <sstream>
#include "lexer.h"  // isTypeKeyword

namespace {

// ---- positions ------------------------------------------------------------------------
struct Pos { int line, col; };
bool operator<(Pos a, Pos b) { return a.line != b.line ? a.line < b.line : a.col < b.col; }
bool operator<=(Pos a, Pos b) { return !(b < a); }

bool isContinuation(unsigned char c) { return (c & 0xC0) == 0x80; }  // UTF-8 tail byte

// Position just after the token (columns count code points, like the lexer).
Pos endOf(const Token& t) {
  int line = t.loc.line, col = t.loc.col;
  for (unsigned char c : t.lexeme) {
    if (c == '\n') { line++; col = 1; }
    else if (!isContinuation(c)) col++;
  }
  return {line, col};
}

// ---- token predicates -------------------------------------------------------------------
bool isSym(const Token* t, const char* s) {  // delimiter or operator with this spelling
  return t && (t->type == TokType::Delimiter || t->type == TokType::Operator) && t->lexeme == s;
}
bool isKw(const Token* t, const char* s) {
  return t && t->type == TokType::Keyword && t->lexeme == s;
}
bool isWord(const Token& t) {  // something a name can be typed in
  return t.type == TokType::Ident || t.type == TokType::Keyword || t.type == TokType::BoolLit;
}

// Is the cursor inside a comment, string or character literal (including unterminated ones,
// which the lexer reports as INVALID tokens)? Nothing should be suggested there.
bool insideLiteral(const Token& t, Pos cur) {
  const Pos s{t.loc.line, t.loc.col}, e = endOf(t);
  switch (t.type) {
    case TokType::LineComment: return s < cur && cur <= e;
    case TokType::BlockComment:
    case TokType::StringLit:
    case TokType::CharLit: return s < cur && cur < e;
    case TokType::Invalid: {
      const std::string& x = t.lexeme;
      bool open = !x.empty() && (x[0] == '"' || x[0] == '\'' || x.compare(0, 2, "/*") == 0);
      return open && s < cur && cur <= e;
    }
    default: return false;
  }
}

// -1 = no match, 0 = prefix match, 1 = fuzzy (letters appear in order).
int matchTier(const std::string& prefix, const std::string& name, bool fuzzy) {
  if (name.compare(0, prefix.size(), prefix) == 0) return 0;
  if (!fuzzy) return -1;
  size_t i = 0;
  for (char c : name) if (i < prefix.size() && c == prefix[i]) i++;
  return i == prefix.size() ? 1 : -1;
}

}  // namespace

// =========================================================================================
// Step 1: what is the cursor in?
// =========================================================================================
CompletionContext detectContext(const std::vector<Token>& toks, int line, int col) {
  CompletionContext ctx;
  const Pos cur{line, col};

  // (a) Is the cursor in a comment/string, or touching a word / a number / an operator?
  const Token* word = nullptr;
  for (const Token& t : toks) {
    if (t.type == TokType::Eof) continue;
    const Pos s{t.loc.line, t.loc.col};
    if (!(s < cur)) break;  // this token starts at or after the cursor; tokens are in order
    if (insideLiteral(t, cur)) { ctx.kind = CtxKind::None; return ctx; }
    const Pos e = endOf(t);
    if (!(cur <= e)) continue;  // token ends before the cursor
    if (isWord(t)) word = &t;   // "res|" or "re|sult": the typed part is a prefix
    else if (t.type == TokType::IntLit || t.type == TokType::StringLit || t.type == TokType::CharLit ||
             (t.type == TokType::Operator && cur < e)) {
      ctx.kind = CtxKind::None;  // "12|", "\"x\"|", or in the middle of "<="
      return ctx;
    }
  }
  if (word) {  // letters between the start of the word and the cursor (code points)
    size_t n = (size_t)(col - word->loc.col), i = 0, cps = 0;
    const std::string& x = word->lexeme;
    while (i < x.size() && cps < n) {
      i++;
      while (i < x.size() && isContinuation((unsigned char)x[i])) i++;
      cps++;
    }
    ctx.prefix = x.substr(0, i);
  }

  // (b) The significant tokens before the cursor (comments and junk skipped).
  std::vector<const Token*> b;
  for (const Token& t : toks) {
    if (t.type == TokType::Eof || t.type == TokType::LineComment ||
        t.type == TokType::BlockComment || t.type == TokType::Invalid) continue;
    if (word ? &t == word : cur < endOf(t)) break;
    b.push_back(&t);
  }
  const Token* last = b.empty() ? nullptr : b.back();

  // (c) Find the innermost unclosed '(' and count the commas after it. The scan stops at ';',
  //     '{' or '[': an unfinished call must not leak into the next statement.
  long open = -1, commas = 0;
  int depth = 0;
  for (long i = (long)b.size() - 1; i >= 0; i--) {
    const Token* t = b[i];
    if (isSym(t, ")") || isSym(t, "]") || isSym(t, "}")) depth++;
    else if (isSym(t, "(") || isSym(t, "[") || isSym(t, "{")) {
      if (depth > 0) depth--;
      else { if (isSym(t, "(")) open = i; break; }
    }
    else if (depth == 0 && isSym(t, ";")) break;
    else if (depth == 0 && isSym(t, ",")) commas++;
  }

  // (d) A type is expected: "name : |", "function |", "array [..] |".
  if (isSym(last, ":")) {
    ctx.kind = CtxKind::TypeExpected;
    ctx.functionAllowed = open < 0;  // never inside a parameter list; complete() checks the scope
    return ctx;
  }
  if (isKw(last, "function")) {
    ctx.kind = CtxKind::TypeExpected;
    ctx.voidAllowed = true;  // return type
    return ctx;
  }
  if (isSym(last, "]")) {  // "array [5] |" -> element type
    int d = 0;
    for (long i = (long)b.size() - 1; i >= 0; i--) {
      if (isSym(b[i], "]")) d++;
      else if (isSym(b[i], "[") && --d == 0) {
        if (i > 0 && isKw(b[i - 1], "array")) { ctx.kind = CtxKind::TypeExpected; return ctx; }
        break;
      }
    }
  }

  // (e) Inside parentheses.
  if (open >= 0) {
    const Token* before = open > 0 ? b[open - 1] : nullptr;
    if (before && before->type == TokType::Ident) {  // f( ... |   -> a call
      ctx.kind = CtxKind::CallArg;
      ctx.calleeName = before->lexeme;
      ctx.calleeLoc = before->loc;
      ctx.argIndex = (int)commas;
      return ctx;
    }
    if (before && before->type == TokType::Keyword && isTypeKeyword(before->lexeme)) {
      ctx.kind = CtxKind::None;  // "function integer ( |": a NEW parameter name goes here
      return ctx;
    }
  }

  ctx.kind = CtxKind::Expression;  // statement start, "if (", "x = ", "a[", ...
  return ctx;
}

// =========================================================================================
// Step 2: ask the symbol table, filter, rank.
// =========================================================================================
std::vector<Suggestion> complete(const SymbolTable& table, const std::vector<Token>& toks,
                                 int line, int col, bool fuzzy) {
  CompletionContext ctx = detectContext(toks, line, col);
  std::vector<Suggestion> out;
  if (ctx.kind == CtxKind::None) return out;

  // --- a type name is expected
  if (ctx.kind == CtxKind::TypeExpected) {
    if (ctx.functionAllowed) {  // functions can only be declared at global level
      const Scope* sc = table.scopeAt(line, col);
      ctx.functionAllowed = !sc || sc->kind == Scope::Kind::Global;
    }
    std::vector<std::string> names = {"integer", "boolean", "char", "string", "array"};
    if (ctx.voidAllowed) names.push_back("void");
    if (ctx.functionAllowed) names.push_back("function");
    for (const std::string& n : names)
      if (matchTier(ctx.prefix, n, fuzzy) == 0) out.push_back({n, "type", ""});
    return out;
  }

  // --- inside a call: which type does this argument have to be?
  TypePtr expected;
  if (ctx.kind == CtxKind::CallArg) {
    const Symbol* callee = table.symbolAt(ctx.calleeLoc.line, ctx.calleeLoc.col);
    if (!callee || callee->kind != SymKind::Function) {
      callee = nullptr;
      for (const Symbol* s : table.visibleAt(line, col))
        if (s->name == ctx.calleeName && s->kind == SymKind::Function) { callee = s; break; }
    }
    if (!callee) {  // e.g. the call is not resolved yet: look the name up globally
      const Symbol* g = table.global()->lookupLocal(ctx.calleeName);
      if (g && g->kind == SymKind::Function) callee = g;
    }
    if (callee && callee->type && callee->type->kind == Type::Kind::Function &&
        (size_t)ctx.argIndex < callee->type->params.size())
      expected = callee->type->params[ctx.argIndex];
  }

  // --- everything visible at the cursor (this is where the scope rules come from)
  struct Cand { Suggestion s; int typeRank; int tier; };
  std::vector<Cand> cands;
  for (const Symbol* sym : table.visibleAt(line, col)) {
    int tier = matchTier(ctx.prefix, sym->name, fuzzy);
    if (tier < 0) continue;
    const TypePtr& t = sym->type;
    bool match = false;
    if (expected && !expected->isError() && t && !t->isError()) {
      // a function call is an expression whose type is the return type
      const TypePtr& cmp = (sym->kind == SymKind::Function && t->kind == Type::Kind::Function) ? t->ret : t;
      match = cmp && !cmp->isError() && sameType(cmp, expected);
    }
    cands.push_back({{sym->name, symKindName(sym->kind), t ? t->str() : ""}, match ? 0 : 1, tier});
  }
  // stable: inside one group the order of visibleAt (innermost scope first) is kept
  std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
    return a.typeRank != b.typeRank ? a.typeRank < b.typeRank : a.tier < b.tier;
  });
  for (Cand& c : cands) out.push_back(std::move(c.s));
  return out;
}

std::string formatSuggestion(const Suggestion& s) {
  return s.label + "\t" + s.kind + (s.detail.empty() ? "" : "\t" + s.detail);
}

// =========================================================================================
// Hover
// =========================================================================================
std::string hoverInfo(const SymbolTable& table, int line, int col) {
  std::ostringstream os;
  const Symbol* s = table.symbolAt(line, col);
  if (!s) {
    os << "no symbol at " << line << ":" << col << "\n";
    return os.str();
  }
  os << "name: " << s->name << "\n"
     << "kind: " << symKindName(s->kind) << "\n"
     << "type: " << (s->type ? s->type->str() : "?") << "\n"
     << "declared at: " << s->defLoc.pos() << "\n";
  if (s->kind == SymKind::Function) os << "signature: " << s->signature() << "\n";
  return os.str();
}
