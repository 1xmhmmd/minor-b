#include "symbol_table.h"
#include <functional>
#include <set>

const char* symKindName(SymKind k) {
  switch (k) {
    case SymKind::Variable:  return "variable";
    case SymKind::Parameter: return "parameter";
    case SymKind::Function:  return "function";
  }
  return "?";
}

// ------------------------------------------------------------------ Symbol
bool Symbol::isGlobal() const { return scope && scope->kind == Scope::Kind::Global; }

std::string Symbol::signature() const {
  if (kind != SymKind::Function || !type || type->kind != Type::Kind::Function)
    return type ? type->str() : "<error>";
  std::string s = name + "(";
  for (size_t i = 0; i < type->params.size(); i++) {
    if (i) s += ", ";
    if (i < paramNames.size() && !paramNames[i].empty()) s += paramNames[i] + ": ";
    s += type->params[i]->str();
  }
  return s + ") -> " + (type->ret ? type->ret->str() : "<error>");
}

// ------------------------------------------------------------------ Scope
Symbol* Scope::lookupLocal(const std::string& n) const {
  auto it = table.find(n);
  return it == table.end() ? nullptr : it->second;
}

Symbol* Scope::lookup(const std::string& n) const {
  for (const Scope* s = this; s; s = s->parent)
    if (Symbol* sym = s->lookupLocal(n)) return sym;
  return nullptr;
}

bool Scope::contains(int line, int col) const {
  if (kind == Kind::Global) return true;
  SrcLoc p;
  p.line = line;
  p.col = col;
  return !locBefore(p, start) && !locBefore(end, p);
}

Symbol* Scope::enclosingFunction() const {
  for (const Scope* s = this; s; s = s->parent)
    if (s->kind == Kind::Function && s->parent) return s->parent->lookupLocal(s->name);
  return nullptr;
}

// ------------------------------------------------------------------ SymbolTable
SymbolTable::SymbolTable() : global_(std::make_unique<Scope>(Scope::Kind::Global, nullptr)) {
  global_->name = "global";
  current_ = global_.get();
}

Scope* SymbolTable::enterScope(Scope::Kind kind, SrcLoc start, SrcLoc end, const std::string& name) {
  auto s = std::make_unique<Scope>(kind, current_);
  s->start = start;
  s->end = end;
  s->name = name;
  Scope* raw = s.get();
  current_->children.push_back(std::move(s));
  current_ = raw;
  return raw;
}

void SymbolTable::exitScope() {
  if (current_->parent) current_ = current_->parent;
}

Symbol* SymbolTable::declare(std::unique_ptr<Symbol> sym, Symbol** added) {
  if (Symbol* existing = current_->lookupLocal(sym->name)) return existing;
  sym->scope = current_;
  Symbol* raw = sym.get();
  current_->table[raw->name] = raw;
  current_->symbols.push_back(std::move(sym));
  if (added) *added = raw;
  return nullptr;
}

Scope* SymbolTable::scopeAt(int line, int col) const {
  Scope* s = global_.get();
  for (bool descended = true; descended;) {
    descended = false;
    for (auto& c : s->children)
      if (c->contains(line, col)) { s = c.get(); descended = true; break; }
  }
  return s;
}

std::vector<const Symbol*> SymbolTable::visibleAt(int line, int col) const {
  SrcLoc here;
  here.line = line;
  here.col = col;
  std::vector<const Symbol*> out;
  std::set<std::string> seen;  // inner names hide outer ones (shadowing)
  for (const Scope* s = scopeAt(line, col); s; s = s->parent) {
    for (auto& sym : s->symbols) {
      // Locals and globals must be declared before they are used. Functions too, but a
      // function is visible inside its own body (recursion) because its name comes first.
      if (!locBefore(sym->defLoc, here)) continue;
      if (seen.insert(sym->name).second) out.push_back(sym.get());
    }
  }
  return out;
}

std::vector<const Symbol*> SymbolTable::allSymbols() const {
  std::vector<const Symbol*> out;
  std::function<void(const Scope*)> rec = [&](const Scope* s) {
    for (auto& sym : s->symbols) out.push_back(sym.get());
    for (auto& c : s->children) rec(c.get());
  };
  rec(global_.get());
  return out;
}

const Symbol* SymbolTable::symbolAt(int line, int col) const {
  auto hit = [&](const SrcLoc& l, size_t len) {
    return l.line == line && col >= l.col && col < l.col + (int)len;
  };
  for (const Symbol* s : allSymbols()) {
    if (hit(s->defLoc, s->name.size())) return s;
    for (const SrcLoc& r : s->refs)
      if (hit(r, s->name.size())) return s;
  }
  return nullptr;
}

// ------------------------------------------------------------------ dump
namespace {
const char* scopeKindName(Scope::Kind k) {
  switch (k) {
    case Scope::Kind::Global:   return "global";
    case Scope::Kind::Function: return "function";
    case Scope::Kind::Block:    return "block";
  }
  return "?";
}

void dumpScope(const Scope* s, std::ostream& os) {
  std::string ind(s->depth * 2, ' ');
  os << ind << "scope " << scopeKindName(s->kind);
  if (s->kind == Scope::Kind::Function) os << " '" << s->name << "'";
  if (s->kind != Scope::Kind::Global) os << " [" << s->start.pos() << " - " << s->end.pos() << "]";
  os << "\n";
  for (auto& sym : s->symbols) {
    os << ind << "  " << symKindName(sym->kind) << " " << sym->name << " : "
       << (sym->kind == SymKind::Function ? sym->signature() : sym->type ? sym->type->str() : "<error>")
       << "  (declared " << sym->defLoc.pos() << ")";
    if (sym->kind == SymKind::Function)
      os << (sym->hasDefinition ? " defined" : " prototype-only");
    else
      os << (sym->isInitialized ? " initialized" : " uninitialized");
    os << (sym->isUsed ? " used" : " unused");
    if (!sym->refs.empty()) {
      os << "  refs:";
      for (auto& r : sym->refs) os << " " << r.pos();
    }
    os << "\n";
  }
  for (auto& c : s->children) dumpScope(c.get(), os);
}
}  // namespace

void SymbolTable::dump(std::ostream& os) const { dumpScope(global_.get(), os); }
